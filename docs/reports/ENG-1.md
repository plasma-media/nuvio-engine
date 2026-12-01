# ENG-1: reproducible Android AAR

Date: 2026-12-01. Source fork: plasma-media/nuvio-engine; base commit
`371c9fa4f57cd8f025f3fec69d609fb44fee41c6`.

## Scope

Android dependency update and reproducible source build only; multiple-stream and
UPnP/NAT-PMP changes (patches 1 and 3) are excluded. The existing 16 integration patches
were rebased into a contextual 2.0.16 patch and checked after extracting the
verified release tree. The initial compile caught incorrect placement when
applying old zero-context hunks; the contextual rebase fixes this and adjusts
the settings table context for the new upstream peer fingerprint.
The next link caught host pkg-config OpenSSL dependencies (brotli/zstd); Android
now disables host PkgConfig discovery and uses only the pinned private archives.
A later Kotlin compile caught inherited JVM target 21 versus explicit Java 17;
Kotlin now explicitly targets 17, and the runner compiles Kotlin before native
code for early validation on JDK 21. All four native ABIs had linked successfully
before that wrapper configuration failure.
Other platform pins remain unchanged.

## Locked inputs

- NDK r29 `29.0.14206865`, CMake `4.1.2`, SDK 36, build tools `36.0.0`, minimum API 24.
- Boost `1.86.0`, SHA-256 `1bed88e40401b2cb7a1f76d4bab499e352fa4d0c5f31c0dbae64e24d34d7513b`.
- libtorrent `v2.0.16`, commit `0a49da5d07a961b8f3e423a3a2ca83517ad8b37d`,
  release archive SHA-256 `8463b8d786141c3923dbf54ab34e5c3312af9913b591239cb0e30f66ead34b9b`.
  This includes the try_signal source and license.
- OpenSSL `3.5.9` LTS, archive SHA-256
  `603f5602e2eef00d77fbd429d34dcd5822bb301757a1bc9cdb24c670f1eb859a`.
- Text::Template `1.61` build input, SHA-256
  `a295ea7d1ef241ae2640c1f7864b628f8e6f99ec14fb1da781b2f5f2168dcf09`.
- Gradle `8.13` (wrapper checksum), AGP `8.13.2`, Kotlin `2.3.0`.

Primary sources checked: [libtorrent v2.0.16](https://github.com/arvidn/libtorrent/releases/tag/v2.0.16)
(released 2026-11-23; newest 2.0.x in releases API),
[OpenSSL 3.5.9](https://github.com/openssl/openssl/releases/tag/openssl-3.5.9)
(released 2026-09-29), [OpenSSL supported downloads](https://openssl-library.org/source/)
(3.5 is the supported 3.x LTS line).

## Recipe and evidence

Run `python3 scripts/build-android-aar.py --jobs 6`; see `BUILD.md` for setup.
Host: Linux x86_64, Arch OpenJDK `21.0.13.1+2`, Python `3.14.10`, 12 logical CPUs;
parallelism limited to six native compile jobs and one Gradle worker.
NDK and CMake were installed with coordinator approval via sdkmanager.

Two independently located clean trees compile all sources, including OpenSSL
and libtorrent; Gradle build cache is disabled and no native artifacts are shared.
`SOURCE_DATE_EPOCH=1795478400`, C locale, UTC, file/debug prefix maps, deterministic
ZIP/JAR entry metadata and ordering are applied. OpenSSL buildinfo removes
path-mapping flag operands from its embedded compiler description, preventing
the flags themselves from leaking host paths back into the binary.

The first full AAR build passed; canonical ZIP directory permissions were
corrected to 0755 and that archive was re-normalized (native payload unchanged)
and fully verified. The second full source build uses `--resume-first`, which
re-verifies that retained first AAR and compares it against a new run-2 tree.

Canonical ZIP check (different order and compression) and OpenSSL buildinfo
check (different build paths) passed. The contextual libtorrent rebase preserves
every added and removed line from the original 16 patches. Both complete AARs
passed verification: four ABIs, 16 KiB LOAD alignment, expected C/JNI exports,
private OpenSSL linkage, allowed system-library dependencies, pinned version
strings and complete bundled licenses. `git diff --check` and shell syntax
checks passed. Native/Kotlin compilation completed; no device runtime test was
requested or performed.

The workflow is manual-only, read-only, with no upload/publication step; it has
not been run or published. GPL-3.0-or-later, libtorrent BSD/bundled notices,
try_signal BSD, OpenSSL Apache-2.0, Boost license and third-party notices are
packaged inside classes.jar/META-INF.

## Measured artifacts

Both clean source builds produced identical AARs, including all four native
payloads. Their AGP build hashes differed (`4n2h6w61` and `3k4z5s16`); the fixed
debug compilation directory prevents that difference affecting ELF build IDs.
The successful Gradle builds took 7m 22s and 6m 13s respectively.

| Build | Bytes | SHA-256 |
| --- | ---: | --- |
| 1 | 41606977 | `026562a1a953049722e730d5e26b8145475466e87b01e49c1328943800327bd7` |
| 2 | 41606977 | `026562a1a953049722e730d5e26b8145475466e87b01e49c1328943800327bd7` |

| ABI (.so inside AAR, stripped) | Bytes | MiB | SHA-256 (same in both builds) |
| --- | ---: | ---: | --- |
| arm64-v8a | 11157400 | 10.64 | `19dea0cde71634102ffaec6c017c27a9bd3081e79b70f39449837e86c24135d6` |
| armeabi-v7a | 7626184 | 7.27 | `d37bba2355549b68c518842ae4790b7ff1743fa17420451ac514abe353d7d3a4` |
| x86 | 10939868 | 10.43 | `3e93987f93f0b98a986447cd74eab661ea8db07fb8accd02770d413fdd377c25` |
| x86_64 | 11647024 | 11.11 | `a34f2b6dd5e6a2c3ccbce3da9a177bf25108c9ffa3de260f26ff352a2f843408` |

AAR uses stored ZIP entries for reproducibility; container size is not an APK
size measurement. Artifacts are ignored by Git and are retained only here:

- `/home/alternativ/orca/workspaces/nuvio-engine/eng-1/docs/reports/ENG-1-artifacts/nuvio-engine-android-eng1-run1.aar`
- `/home/alternativ/orca/workspaces/nuvio-engine/eng-1/docs/reports/ENG-1-artifacts/nuvio-engine-android-eng1-run2.aar`

Machine-readable measurements: `docs/reports/ENG-1-artifacts/build-results.json`.
Full successful build logs: `docs/reports/ENG-1-artifacts/run1-build.log` and
`run2-build.log`. All intermediate Boost/OpenSSL/libtorrent source and build
trees were deleted after measurement; installed SDK/NDK/CMake remain. Free space
on /home stayed above the 20 GiB stop threshold (observed >=58 GiB).

The reproducibility claim covers the recorded host/toolchain; cross-host
identity is not claimed. CI workflow was written but never dispatched, and no
artifact was published or pushed.
