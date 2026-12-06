# Evidence scripts for REV-ENG-1-3

Not part of the product build. Built by hand against a host build tree of the engine
(`cmake -S . -B <b> -G Ninja -DNUVIO_ENGINE_ENABLE_LIBTORRENT=ON -DNUVIO_ENGINE_BUILD_TESTS=ON ...`,
libtorrent 2.0.16 with `cmake/patches/libtorrent-2.0.16-nuvio.patch` applied via
`-DFETCHCONTENT_SOURCE_DIR_NUVIO_LIBTORRENT`).

- `close_time.cpp`  - time of `nuvio_engine_destroy` on an empty engine (finding: unconditional 2 s wait). Link with `libnuvio_engine.a`, `libtorrent-rasterbar.a`, OpenSSL 3.
- `media_plan.cpp`  - `build_stream_demand_plan` for a single stream with `media=true/false` and `is_playable_media_path` for `.m2ts/.vob/.iso/.m4a/.3gp`.
- `bindfail.cpp`    - libtorrent session with the exact keys of `configure_port_mapping` while the persisted port is owned by another process.
- `mut.py`, `runmuts.sh` - mutation table (edit paths for your checkout; each run rebuilds and runs `tests/nuvio_engine_tests`, then `git checkout -- src`).
