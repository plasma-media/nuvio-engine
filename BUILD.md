# Reproducible Android AAR

Kotlin and Java both target JVM 17, including when Gradle runs on JDK 21.

Build on Linux x86_64 with Python >=3.12, JDK 21, curl, Git, Perl, GNU make,
tar and the Android SDK. Tested JDK details and measured artifacts are recorded
in `docs/reports/ENG-1.md`. The AAR retains upstream version 0.1.7; the local
artifact name identifies the fork build. Do not substitute the upstream binary.

```sh
export ANDROID_HOME="$HOME/Android/Sdk"
"$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager" \
  'ndk;29.0.14206865' 'cmake;4.1.2' 'platforms;android-36' 'build-tools;36.0.0'
python3 scripts/build-android-aar.py
```

For a single development AAR (without the two-build SHA proof), the same pinned
inputs and toolchain can be built and verified directly:

```sh
export ANDROID_HOME="$HOME/Android/Sdk"
export NUVIO_BUILD_JOBS=4
cd platform/android
./gradlew --no-daemon --no-build-cache --max-workers=1 :engine:testReleaseUnitTest :engine:assembleRelease
cd ../..
scripts/verify-android-aar.sh platform/android/engine/build/outputs/aar/engine-release.aar
```

For a packaging/verification interruption after the first AAR is retained,
`--resume-first` verifies that first artifact and builds only the second tree;
it reuses no compiled native inputs. Start without this option for a fresh
two-build proof. Resume only when the compiled source and toolchain are unchanged.

The command makes two clean source copies in `.deps/reproducible-android`, builds
OpenSSL, libtorrent, the JNI library and Kotlin wrapper in each, verifies each
AAR, then compares the complete AAR SHA-256. It disables Gradle's build cache;
only the Gradle distribution/dependency download cache is shared. No compiled
native inputs are shared. Temporary source/build trees are removed even on
failure. Two AARs and `build-results.json` remain in
`docs/reports/ENG-1-artifacts/` (ignored by Git). Use `--output PATH` to choose
another report directory and `--jobs N` to reduce parallelism. Compilation
defaults to logical CPUs minus two, with one Gradle worker and one native linker.
The runner checks free disk every two seconds and stops below 20 GiB; allow
at least 15 GiB of additional space above that reserve. Investigate a disk stop
before retrying.

| Input | Pin | Integrity |
| --- | --- | --- |
| Android NDK | 29.0.14206865 (r29) | sdkmanager repository checksum; Linux ZIP SHA-1 `87e2bb7e9be5d6a1c6cdf5ec40dd4e0c6d07c30b` |
| Android CMake | 4.1.2 | sdkmanager repository checksum; Linux ZIP SHA-1 `c8c4f1c19b75c56f28b9dcf1af928d25cf1a1471` |
| Boost | 1.86.0 | SHA-256 `1bed88e40401b2cb7a1f76d4bab499e352fa4d0c5f31c0dbae64e24d34d7513b` |
| libtorrent | v2.0.16, commit `0a49da5d07a961b8f3e423a3a2ca83517ad8b37d` | release tarball SHA-256 `8463b8d786141c3923dbf54ab34e5c3312af9913b591239cb0e30f66ead34b9b` |
| OpenSSL | 3.5.10 (security release 2026-12-01), latest 3.5 LTS as checked 2026-12-07 | SHA-256 `809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03` |
| Perl Text::Template (build only) | 1.61 | SHA-256 `a295ea7d1ef241ae2640c1f7864b628f8e6f99ec14fb1da781b2f5f2168dcf09` |
| Gradle | 8.13 | wrapper SHA-256 `20f1b1176237254a6fc204d8434196fa11a4cfb387567519c61556e8710aed78` |
| AGP / Kotlin | 8.13.2 / 2.3.0 | pinned in platform/android/build.gradle.kts |
| SDK / build tools / minimum API | 36 / 36.0.0 / 24 | Gradle configuration |

The [libtorrent releases API](https://api.github.com/repos/arvidn/libtorrent/releases)
identified 2.0.16 as the newest **2.0.x** release; 2.1 is outside this task.
The [OpenSSL download page](https://openssl-library.org/source/) identifies
3.5 as the supported 3.x LTS line. The 16 existing upstream Nuvio integration
patches were rebased with context into `libtorrent-2.0.16-nuvio.patch`. The
2.0.12 patches remain for other platforms; applying their zero-context hunks
directly to 2.0.16 can insert code at incorrect positions. No
multiple-stream or UPnP behavior changes are included. Non-Android builds retain
their original dependency pins.

Android disables host pkg-config lookup so CMake cannot inject host OpenSSL
compression-library dependencies into the cross build.

All four upstream ABIs are included: armeabi-v7a, arm64-v8a, x86_64, and x86.
The verification script checks ELF load alignment (16 KiB), public JNI/C exports,
private OpenSSL linkage, allowed system dependencies, and bundled licenses.
The try_signal submodule is pinned at `105cce59972f925a33aa6b1c3109e4cd3caf583d`
inside the libtorrent release archive. The fork GPL-3.0-or-later, combined libtorrent BSD/bundled notices, try_signal BSD,
OpenSSL Apache-2.0 and Boost license texts are inside `classes.jar/META-INF`.
`THIRD_PARTY_NOTICES.md` is included there too. Source recipients need the fork
source at the corresponding commit and these build instructions.

Reproducibility uses `SOURCE_DATE_EPOCH=1795478400`, UTC, C locale and compiler
`-ffile-prefix-map` / `-fdebug-prefix-map` and a fixed debug compilation directory
(to exclude AGP build-directory hashes) for the independently located source
trees. Gradle archive ordering and timestamps are normalized; the final AAR and
nested JARs use sorted ZIP entries, fixed timestamps/permissions and stored
compression to avoid host zlib differences. Native libraries are never rewritten
by ZIP normalization. OpenSSL compiler buildinfo is patched to remove prefix-map
operands and normalize the NDK path; the original source archive is checksum
verified before this patch is applied. The hash comparison proves two builds on the recorded
host/toolchain; different JDK/compiler/SDK versions require re-verification.

`.github/workflows/android-aar.yml` is a manually dispatched build/check recipe.
It has read-only repository permissions and no release, Maven, upload or publish
step. Creating the file does not run it; it has not been dispatched for ENG-1.
