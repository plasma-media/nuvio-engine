# ENG-TORRENT-STATS — Per-Torrent Statistics API

## Summary

Added a per-torrent statistics API to `nuvio-engine` across the C API, libtorrent backend, `EngineRuntime`, Android JNI bridge, and Android Kotlin wrapper, reusing the existing `LibtorrentBackend::telemetry_` map without duplicating telemetry collection.

## Design & Changes

### 1. C API (`include/nuvio_engine/nuvio_engine.h`, `src/core/engine.cpp`)
- Added `nuvio_engine_torrent_state` (`enum nuvio_engine_torrent_state_value`):
  `UNKNOWN`, `CHECKING_FILES`, `DOWNLOADING_METADATA`, `DOWNLOADING`, `FINISHED`, `SEEDING`, `CHECKING_RESUME_DATA`.
- Added `nuvio_engine_torrent_stats` (64 bytes, naturally aligned with `struct_size` and `reserved_0[7]`):
  - `struct_size`, `state`, `connected_peers`, `connected_seeds`, `known_peers`, `connect_candidates`,
  - `download_rate_bytes_per_second`, `upload_rate_bytes_per_second`,
  - `total_payload_download_bytes`, `total_payload_upload_bytes`,
  - `has_metadata` (`0`/`1`), `reserved_0[7]`.
- Added `nuvio_engine_torrent_stats_init_sized` + `nuvio_engine_torrent_stats_init` macro.
- Added `nuvio_engine_get_torrent_stats(nuvio_engine* engine, const char* info_hash, nuvio_engine_torrent_stats* stats)`:
  - Validates pointers, `struct_size >= torrent_stats_v1_size` (`NUVIO_ENGINE_STATUS_INCOMPATIBLE_ABI`), and 40/64-char hex `info_hash` (case-insensitive via `normalize_torrent_id`, else `NUVIO_ENGINE_STATUS_INVALID_ARGUMENT`).
  - Returns `NUVIO_ENGINE_STATUS_NOT_FOUND` for unknown or removed torrents.
- **API version / ABI compatibility**: Kept `NUVIO_ENGINE_API_VERSION` at `3U` because the addition is strictly ABI-additive (existing structs and functions are untouched) and both `platform/apple` (`NuvioEngine.swift:584`) and `platform/jvm` (`NuvioEngineRuntime.kt:33`) enforce an exact `== 3` check; this matches prior additive fork changes (`enable_port_mapping`).
- Updated symbol export lists in `cmake/nuvio-engine-apple.exports` and `cmake/nuvio-engine-windows.def` (Android `exports.map` and Linux `nuvio-engine-linux.map` already match `nuvio_engine_*`).

### 2. Backend & Runtime (`src/torrent/protocol_backend.hpp`, `src/torrent/libtorrent_backend.cpp`, `src/core/engine_runtime.{hpp,cpp}`)
- Extended `BackendStats` with `BackendStats::Torrent` and `std::vector<Torrent> torrents`.
- Reused `LibtorrentBackend::telemetry_` in `LibtorrentBackend::statistics()` inside the exact same loop that computes global totals, so per-torrent snapshots and global sums are always consistent.
- Populated `telemetry.state` and `telemetry.has_metadata` in `handle_added`, `handle_metadata`, and `handle_state_update` so `nuvio_engine_get_torrent_stats` works immediately after `TORRENT_ADDED` (including during metadata fetch, before any stream is prepared).
- Stored `torrent_stats_` in `EngineRuntime` protected by `stats_mutex_` alongside `stats_` and `stream_stats_`, refreshed atomically in `refresh_stats()`.

### 3. Android JNI & Kotlin (`platform/android/engine/...`)
- `jni_bridge.cpp`: added `Java_com_nuvio_engine_internal_NativeBridge_nativeGetTorrentStats` returning an 11-element `jlongArray` (`status` + 10 fields), matching `nativeGetStreamStats`.
- `NativeBridge.kt`: added `external fun nativeGetTorrentStats(handle: Long, infoHash: String): LongArray`.
- `NuvioModels.kt`: added `enum class NuvioTorrentState` and `data class NuvioTorrentStats`.
- `NuvioEngine.kt`: added `suspend fun torrentStats(infoHash: String): NuvioTorrentStats` (with `validateTorrentId`, `nativeLock`, `ensureOpen`, `checkStatus`) and `internal fun parseTorrentStats(values: LongArray)`.

### 4. Tests & Documentation
- `tests/c_api_smoke.c`: smoke coverage for `nuvio_engine_torrent_stats_init`, invalid hash (`INVALID_ARGUMENT`), and unknown hash (`NOT_FOUND`).
- `tests/torrent_stats_test.cpp` (registered in `tests/CMakeLists.txt` under `NUVIO_ENGINE_ENABLE_LIBTORRENT`):
  - argument validation, ABI size check, unknown v1/v2/uppercase hash (`NOT_FOUND`);
  - per-torrent stats during magnet metadata fetch before stream preparation (`has_metadata == 0`, `DOWNLOADING_METADATA`) and `NOT_FOUND` after removal;
  - two concurrent local torrents with separate seeders → distinct per-torrent stats whose sums equal `nuvio_engine_get_stats`, plus unknown hash check.
- `platform/android/engine/src/test/kotlin/com/nuvio/engine/NuvioEngineConfigTest.kt`: JVM unit tests for `NuvioEngine.parseTorrentStats` and `NuvioTorrentState.fromNative`.
- `README.md`: documented both C and Android Kotlin per-torrent statistics APIs.

## Verification

### 1. Host C++ build & tests (libtorrent 2.0.16 + Boost 1.86.0)
- **Commands**:
  ```sh
  cmake -S . -B build/host-lt -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DNUVIO_ENGINE_BUILD_TESTS=ON -DNUVIO_ENGINE_ENABLE_LIBTORRENT=ON \
    -DFETCHCONTENT_SOURCE_DIR_NUVIO_BOOST="$PWD/.deps/host-deps/boost_1_86_0" \
    -DFETCHCONTENT_SOURCE_DIR_NUVIO_LIBTORRENT="$PWD/.deps/host-deps/libtorrent-rasterbar-2.0.16"
  cmake --build build/host-lt -j "$(nproc)"
  ctest --test-dir build/host-lt --output-on-failure --timeout 600
  ```
- **Build**: Exit code `0` (initial full build `1m 13.3s`, incremental rebuild `2.56s`).
- **Tests**: Exit code `0`, wall time `38.45s`:
  - `1/2 Test #1: nuvio_engine_tests ............... Passed 37.99 sec` (all 155 C++ tests passed, including all 3 new `torrent_stats_test.cpp` tests)
  - `2/2 Test #2: nuvio_engine_c_api_smoke ......... Passed 0.45 sec`
  - `100% tests passed out of 2`

### 2. Android dev-AAR build, Kotlin unit tests & AAR verification
- **Commands**:
  ```sh
  export ANDROID_HOME="$HOME/Android/Sdk"
  export ANDROID_NDK_HOME="$ANDROID_HOME/ndk/29.0.14206865"
  export NUVIO_ANDROID_DEPS_ROOT="$PWD/.deps/host-deps"
  export NUVIO_BUILD_JOBS=8
  cd platform/android
  ./gradlew --no-daemon --no-build-cache --max-workers=1 :engine:testReleaseUnitTest :engine:assembleRelease
  cd ../..
  scripts/verify-android-aar.sh platform/android/engine/build/outputs/aar/engine-release.aar
  ```
- **Gradle build & unit tests**: Exit code `0`, wall time `4m 29.5s` (`BUILD SUCCESSFUL in 4m 29s`; initial cold run without `NUVIO_ANDROID_DEPS_ROOT` also succeeded in `39m 30s`, building OpenSSL 3.5.10 for all 4 ABIs and running all Kotlin unit tests; note: without `NUVIO_ANDROID_DEPS_ROOT`, FetchContent unpacks Boost under `.cxx/`, which `verify-android-aar.sh` flags as a `/.cxx/` path, whereas passing `NUVIO_ANDROID_DEPS_ROOT` maps it cleanly under `/usr/src/nuvio-engine/.deps/host-deps/`).
  - Kotlin unit tests: `NuvioEngineConfigTest` 8/8 passed (including 2 new torrent stats tests), `PersistentListenPortTest` 1/1 passed (9/9 total, 0 failures).
- **AAR verification (`scripts/verify-android-aar.sh`)**: Exit code `0`, wall time `0.534s`:
  - Output: `verified four Android ABIs and 16 KiB ELF alignment`
- **Exported symbol check (`llvm-nm -D --defined-only`) across all 4 ABIs (`armeabi-v7a`, `arm64-v8a`, `x86`, `x86_64`)**:
  - `nuvio_engine_get_torrent_stats@@NUVIO_ENGINE_0.1`
  - `nuvio_engine_torrent_stats_init_sized@@NUVIO_ENGINE_0.1`
  - `Java_com_nuvio_engine_internal_NativeBridge_nativeGetTorrentStats@@NUVIO_ENGINE_0.1`
