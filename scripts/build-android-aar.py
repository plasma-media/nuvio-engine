#!/usr/bin/env python3
"""Two clean Linux builds, checksum-verified inputs and canonical AAR/JAR ZIPs."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import time
import zipfile

ROOT = Path(__file__).resolve().parent.parent
NDK = "29.0.14206865"
CMAKE = "4.1.2"
INPUTS = {
    "boost_1_86_0": (
        "https://archives.boost.io/release/1.86.0/source/boost_1_86_0.tar.bz2",
        "1bed88e40401b2cb7a1f76d4bab499e352fa4d0c5f31c0dbae64e24d34d7513b"),
    "libtorrent-rasterbar-2.0.16": (
        "https://github.com/arvidn/libtorrent/releases/download/v2.0.16/libtorrent-rasterbar-2.0.16.tar.gz",
        "8463b8d786141c3923dbf54ab34e5c3312af9913b591239cb0e30f66ead34b9b"),
}


def digest(path):
    with open(path, "rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def disk_guard(path):
    if shutil.disk_usage(path).free < 20 * 1024**3:
        raise RuntimeError(f"Less than 20 GiB free on {path}; stop and ask coordinator")


def run(command, cwd, env):
    disk_guard(ROOT)
    process = subprocess.Popen(command, cwd=cwd, env=env, start_new_session=True)
    try:
        while process.poll() is None:
            disk_guard(ROOT)
            time.sleep(2)
        if process.returncode:
            raise subprocess.CalledProcessError(process.returncode, command)
    except BaseException:
        import signal
        if process.poll() is None:
            os.killpg(process.pid, signal.SIGTERM)
        process.wait()
        raise


def canonical_zip(data):
    """Stored entries avoid host zlib differences; normalize nested jars too."""
    result = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(data)) as source, zipfile.ZipFile(result, "w") as target:
        names = source.namelist()
        if len(names) != len(set(names)):
            raise ValueError("Duplicate ZIP entries")
        for name in sorted(names):
            payload = source.read(name)
            if name.endswith(".jar"):
                payload = canonical_zip(payload)
            info = zipfile.ZipInfo(name, (2026, 11, 24, 0, 0, 0))
            info.create_system = 3
            info.external_attr = ((0o40755 if name.endswith("/") else 0o100644) << 16)
            info.compress_type = zipfile.ZIP_STORED
            target.writestr(info, payload)
    return result.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "docs/reports/ENG-1-artifacts")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 2))
    parser.add_argument("--resume-first", action="store_true",
                        help="Verify retained first AAR and run only the second clean source build")
    args = parser.parse_args()
    if not 1 <= args.jobs <= max(1, (os.cpu_count() or 2) - 2):
        parser.error("--jobs must leave at least two CPUs available")
    sdk = Path(os.environ.get("ANDROID_HOME", os.environ.get("ANDROID_SDK_ROOT", ""))).resolve()
    for tool in (sdk / f"ndk/{NDK}/source.properties", sdk / f"cmake/{CMAKE}/bin/cmake"):
        if not tool.is_file():
            parser.error(f"Install pinned Android toolchain first: missing {tool}")
    if f"Pkg.Revision = {NDK}" not in (sdk / f"ndk/{NDK}/source.properties").read_text():
        parser.error("NDK revision does not match pin")
    cmake_version = subprocess.check_output([str(sdk / f"cmake/{CMAKE}/bin/cmake"), "--version"], text=True)
    if cmake_version.splitlines()[0] != f"cmake version {CMAKE}":
        parser.error("CMake version does not match pin")
    args.output = args.output.resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    work = ROOT / ".deps/reproducible-android"
    if work.exists():
        parser.error(f"Remove previous build workspace explicitly: {work}")
    env = os.environ.copy()
    env.update(SOURCE_DATE_EPOCH="1795478400", TZ="UTC", LC_ALL="C",
               ANDROID_HOME=str(sdk), NUVIO_BUILD_JOBS=str(args.jobs),
               CMAKE_BUILD_PARALLEL_LEVEL=str(args.jobs))
    env["PATH"] = str(sdk / f"cmake/{CMAKE}/bin") + os.pathsep + env["PATH"]
    results = []
    if args.resume_first:
        aar = args.output / "nuvio-engine-android-eng1-run1.aar"
        if not aar.is_file():
            parser.error("--resume-first requires the retained first AAR")
        run([str(ROOT / "scripts/verify-android-aar.sh"), str(aar)], ROOT, env)
        results.append(artifact_result(aar))
    work.mkdir(parents=True)
    try:
        downloads = work / "downloads"
        downloads.mkdir()
        for name, (url, expected) in INPUTS.items():
            archive = downloads / name
            run(["curl", "--fail", "--location", "--retry", "3", "--output", str(archive), url], ROOT, env)
            if digest(archive) != expected:
                raise RuntimeError(f"Source checksum mismatch: {name}")
        for number in ((2,) if args.resume_first else (1, 2)):
            tree = work / f"run-{number}"
            # Include current tracked edits/new scripts; exclude all generated and local data.
            shutil.copytree(ROOT, tree, ignore=shutil.ignore_patterns(
                ".git", ".deps", ".gradle", ".kotlin", ".cxx", "build", "out", "docs",
                "local.properties", "AGENTS.md", "__pycache__"))
            deps = tree / ".deps/android-sources"
            deps.mkdir(parents=True)
            for name in INPUTS:
                with tarfile.open(downloads / name) as archive:
                    archive.extractall(deps, filter="data")
            env["NUVIO_ANDROID_DEPS_ROOT"] = str(deps)
            run(["./gradlew", "--no-daemon", "--no-build-cache", "--max-workers=1",
                 ":engine:compileReleaseKotlin", ":engine:assembleRelease"], tree / "platform/android", env)
            original = tree / "platform/android/engine/build/outputs/aar/engine-release.aar"
            aar = args.output / f"nuvio-engine-android-eng1-run{number}.aar"
            aar.write_bytes(canonical_zip(original.read_bytes()))
            run([str(tree / "scripts/verify-android-aar.sh"), str(aar)], tree, env)
            results.append(artifact_result(aar))
            (args.output / "build-results.json").write_text(json.dumps(results, indent=2) + "\n")
            shutil.rmtree(tree)
        if results[0]["sha256"] != results[1]["sha256"]:
            raise RuntimeError("AAR builds differ; inspect retained artifacts")
        print(json.dumps(results, indent=2))
    finally:
        # Even on failure remove expensive intermediate source/build trees.
        shutil.rmtree(work)


def artifact_result(aar):
    with zipfile.ZipFile(aar) as package:
        sizes = {i.filename: {"bytes": i.file_size,
                 "sha256": hashlib.sha256(package.read(i)).hexdigest()}
                 for i in package.infolist() if i.filename.endswith(".so")}
    return {"aar": str(aar), "sha256": digest(aar),
            "bytes": aar.stat().st_size, "libraries": sizes}


if __name__ == "__main__":
    main()
