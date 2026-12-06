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


MIN_FREE_GIB = 20


def disk_guard(path):
    if shutil.disk_usage(path).free < MIN_FREE_GIB * 1024**3:
        raise RuntimeError(f"Less than {MIN_FREE_GIB} GiB free on {path}; stop and investigate")


def git_state():
    """Commit and tree state the artifacts were built from (copytree takes the working tree)."""
    def git(*args):
        return subprocess.check_output(["git", "-C", str(ROOT), *args], text=True).strip()
    try:
        return {"commit": git("rev-parse", "HEAD"), "dirty": bool(git("status", "--porcelain"))}
    except (OSError, subprocess.CalledProcessError):
        return {"commit": None, "dirty": None}


def run_with_retries(command, cwd, env, guard_path, attempts=3, delay=90):
    """Dependency resolution hits Maven Central/Google rate limits (HTTP 429) on shared CI networks."""
    for attempt in range(1, attempts + 1):
        try:
            return run(command, cwd, env, guard_path)
        except subprocess.CalledProcessError:
            if attempt == attempts:
                raise
            print(f"::warning::{command[0]} failed (attempt {attempt}/{attempts}); retrying in {delay}s", flush=True)
            time.sleep(delay)


def run(command, cwd, env, guard_path=ROOT):
    disk_guard(guard_path)
    process = subprocess.Popen(command, cwd=cwd, env=env, start_new_session=True)
    try:
        while process.poll() is None:
            disk_guard(guard_path)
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
    parser.add_argument("--output", type=Path, default=ROOT / "build/reproducible-aar")
    parser.add_argument("--work", type=Path, default=ROOT / ".deps/reproducible-android",
                        help="Scratch directory for source copies and build trees (about 15 GiB)")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 2))
    parser.add_argument("--all-cpus", action="store_true",
                        help="Allow --jobs up to the CPU count (dedicated CI runners)")
    parser.add_argument("--min-free-gib", type=int, default=20,
                        help="Stop when the scratch file system has less free space")
    parser.add_argument("--require-clean", action="store_true",
                        help="Refuse to build from a tree with uncommitted changes")
    parser.add_argument("--resume-first", action="store_true",
                        help="Verify retained first AAR and run only the second clean source build")
    args = parser.parse_args()
    cpu_limit = (os.cpu_count() or 2) if args.all_cpus else max(1, (os.cpu_count() or 2) - 2)
    if not 1 <= args.jobs <= cpu_limit:
        parser.error("--jobs must leave at least two CPUs available (or use --all-cpus)")
    global MIN_FREE_GIB
    MIN_FREE_GIB = args.min_free_gib
    source = git_state()
    if args.require_clean and (source["dirty"] or source["commit"] is None):
        parser.error("working tree is not a clean Git checkout")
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
    work = args.work.resolve()
    if work.exists():
        parser.error(f"Remove previous build workspace explicitly: {work}")
    env = os.environ.copy()
    env.update(SOURCE_DATE_EPOCH="1795478400", TZ="UTC", LC_ALL="C",
               ANDROID_HOME=str(sdk), ANDROID_SDK_ROOT=str(sdk),
               # CI images preset these to another NDK; the verifier and Gradle must use the pin.
               ANDROID_NDK_HOME=str(sdk / f"ndk/{NDK}"), ANDROID_NDK_ROOT=str(sdk / f"ndk/{NDK}"),
               NUVIO_BUILD_JOBS=str(args.jobs),
               CMAKE_BUILD_PARALLEL_LEVEL=str(args.jobs))
    env.setdefault("GRADLE_OPTS", "-Dorg.gradle.internal.repository.max.retries=10 "
                   "-Dorg.gradle.internal.repository.initial.backoff=2000")
    env["PATH"] = str(sdk / f"cmake/{CMAKE}/bin") + os.pathsep + env["PATH"]
    results = []
    if args.resume_first:
        aar = args.output / "nuvio-engine-android-build1.aar"
        if not aar.is_file():
            parser.error("--resume-first requires the retained first AAR")
        run([str(ROOT / "scripts/verify-android-aar.sh"), str(aar)], ROOT, env, work.parent)
        results.append(artifact_result(aar))
    work.mkdir(parents=True)
    work_guard = work
    try:
        downloads = work / "downloads"
        downloads.mkdir()
        for name, (url, expected) in INPUTS.items():
            archive = downloads / name
            run(["curl", "--fail", "--location", "--retry", "3", "--output", str(archive), url],
                ROOT, env, work_guard)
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
            run_with_retries(["./gradlew", "--no-daemon", "--no-build-cache", "--max-workers=1",
                              ":engine:compileReleaseKotlin", ":engine:assembleRelease"],
                             tree / "platform/android", env, work_guard)
            original = tree / "platform/android/engine/build/outputs/aar/engine-release.aar"
            aar = args.output / f"nuvio-engine-android-build{number}.aar"
            aar.write_bytes(canonical_zip(original.read_bytes()))
            run([str(tree / "scripts/verify-android-aar.sh"), str(aar)], tree, env, work_guard)
            results.append(artifact_result(aar))
            write_results(args.output, source, results)
            shutil.rmtree(tree)
        write_results(args.output, source, results)
        if results[0]["sha256"] != results[1]["sha256"]:
            raise RuntimeError("AAR builds differ; inspect retained artifacts")
        print(json.dumps({"source": source, "builds": results}, indent=2))
    finally:
        # Even on failure remove expensive intermediate source/build trees.
        shutil.rmtree(work)


def write_results(output, source, results):
    identical = len(results) == 2 and results[0]["sha256"] == results[1]["sha256"]
    (output / "build-results.json").write_text(json.dumps(
        {"source": source, "identical": identical, "builds": results}, indent=2) + "\n")


def artifact_result(aar):
    with zipfile.ZipFile(aar) as package:
        sizes = {i.filename: {"bytes": i.file_size,
                 "sha256": hashlib.sha256(package.read(i)).hexdigest()}
                 for i in package.infolist() if i.filename.endswith(".so")}
    return {"aar": str(aar), "sha256": digest(aar),
            "bytes": aar.stat().st_size, "libraries": sizes}


if __name__ == "__main__":
    main()
