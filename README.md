# Nuvio Engine

Nuvio Engine is a cross-platform torrent streaming engine built for Nuvio.

> [!IMPORTANT]
> This project is under active development. It is not yet considered production-ready, and APIs or behavior may change without notice.

## Supported platforms

- Android
- iOS
- macOS
- Windows
- Linux

## Overview

Built in C++20 and powered by libtorrent, Nuvio Engine provides a shared native core for torrent playback, including playback-aware piece scheduling, file selection, caching, and local HTTP range streaming.

## Development

Build and run the native test suite with CMake and Ninja:

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

## License

Licensed under the [GNU General Public License v3.0 or later](LICENSE). See [Third-party notices](THIRD_PARTY_NOTICES.md) for dependency licensing.

### BitTorrent port mapping

`enable_port_mapping` (C) / `enablePortMapping` (Kotlin) defaults to true.
Set it to false to disable both UPnP and NAT-PMP in libtorrent. `listen_port` /
`listenPort` now controls the BitTorrent TCP/UDP port, rather than the local HTTP
port. BitTorrent listens on all IPv4/IPv6 interfaces; HTTP still listens only on
127.0.0.1 and selects its own port (use the prepared stream URL).

With port 0, the application wrapper selects a port once, stores it at
`dataDirectory/nuvio-engine-state/listen-port`, and supplies that port on subsequent
starts. The native C backend provides the same persistence for direct C callers.
Keep the data directory across restarts. An explicit nonzero port replaces the
saved choice. Invalid saved state fails initialization instead of silently
selecting another port; occupied ports never fall back to a random port. When
the port is held by another process the engine emits a `torrent_error` event with an
empty torrent id ("BitTorrent listen port N is unavailable: ..."); outbound
downloads keep working but incoming peers cannot connect until the port is free.

Close/destroy the previous engine before creating one with a different port or
mapping setting. Destruction explicitly deletes observed libtorrent mappings,
disables both mapper services (including pending mappings), and waits for router
replies: nothing when port mapping is disabled, otherwise at least 0.2 s, and until
every UPnP deletion was acknowledged, at most two seconds (NAT-PMP never
acknowledges). Unreachable routers cannot block this cleanup indefinitely; router
acknowledgement is best effort. Live port
reconfiguration and concurrent engines sharing a data directory are unsupported.

### Per-torrent statistics

- **C API**: `nuvio_engine_get_torrent_stats(nuvio_engine* engine, const char* info_hash, nuvio_engine_torrent_stats* stats)`
  (initialize `stats` with `nuvio_engine_torrent_stats_init(&stats)`).
  Returns per-torrent telemetry sourced from the same periodic backend snapshot as
  `nuvio_engine_get_stats`, including `state` (`nuvio_engine_torrent_state`),
  `connected_peers`, `connected_seeds`, `known_peers`, `connect_candidates`,
  `download_rate_bytes_per_second`, `upload_rate_bytes_per_second`,
  `total_payload_download_bytes`, `total_payload_upload_bytes`, and `has_metadata`.
  Works as soon as the torrent is added (including during metadata fetch, before any
  stream is prepared). Accepts a 40- or 64-character hex info hash (case-insensitive)
  and returns `NUVIO_ENGINE_STATUS_NOT_FOUND` for unknown or removed torrents.
- **Android Kotlin API**: `suspend fun NuvioEngine.torrentStats(infoHash: String): NuvioTorrentStats`,
  returning `NuvioTorrentStats` (`connectedPeers`, `connectedSeeds`, `knownPeers`,
  `connectCandidates`, `downloadRateBytesPerSecond`, `uploadRateBytesPerSecond`,
  `totalPayloadDownloadBytes`, `totalPayloadUploadBytes`, `hasMetadata`, `state: NuvioTorrentState`).
  Throws `NuvioEngineException` with status `8` (`NUVIO_ENGINE_STATUS_NOT_FOUND`) when
  the torrent is not loaded.
