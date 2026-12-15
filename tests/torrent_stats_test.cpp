#include "test_support.hpp"

#include "nuvio_engine/nuvio_engine.h"

#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/create_torrent.hpp>
#include <libtorrent/hex.hpp>
#include <libtorrent/session.hpp>
#include <libtorrent/settings_pack.hpp>
#include <libtorrent/torrent_info.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>

namespace {

namespace lt = libtorrent;
using namespace std::chrono_literals;

class TorrentStatsTempDir {
public:
    TorrentStatsTempDir() {
        static std::uint64_t next_id = 1;
        const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
        root_ = std::filesystem::temp_directory_path() /
            ("nuvio-torrent-stats-" + std::to_string(nonce) + "-" +
             std::to_string(next_id++));
        data_ = (root_ / "data").string();
        cache_ = (root_ / "cache").string();
        std::filesystem::create_directories(data_);
        std::filesystem::create_directories(cache_);
    }

    ~TorrentStatsTempDir() {
        std::error_code ignored;
        std::filesystem::remove_all(root_, ignored);
    }

    void apply(nuvio_engine_config& config) const {
        config.data_directory = data_.c_str();
        config.cache_directory = cache_.c_str();
    }

    [[nodiscard]] const std::filesystem::path& root() const {
        return root_;
    }

private:
    std::filesystem::path root_;
    std::string data_;
    std::string cache_;
};

using EnginePtr = std::unique_ptr<nuvio_engine, decltype(&nuvio_engine_destroy)>;

EnginePtr create_test_engine(const TorrentStatsTempDir& dirs) {
    nuvio_engine_config config{};
    nuvio_engine_config_init(&config);
    dirs.apply(config);
    config.enable_port_mapping = 0;
    config.upload_mode = NUVIO_ENGINE_UPLOAD_DISABLED;
    config.warm_torrent_timeout_milliseconds = 0;
    nuvio_engine* raw = nullptr;
    NUVIO_EXPECT_EQ(nuvio_engine_create(&config, &raw), NUVIO_ENGINE_STATUS_OK);
    return EnginePtr(raw, nuvio_engine_destroy);
}

nuvio_engine_event wait_for_event(
    nuvio_engine* const engine,
    const nuvio_engine_event_type expected_type,
    const std::uint64_t request_id = 0,
    const std::chrono::milliseconds timeout = 15s
) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        nuvio_engine_event event{};
        nuvio_engine_event_init(&event);
        const auto status = nuvio_engine_poll_event(engine, &event);
        if (status == NUVIO_ENGINE_STATUS_OK) {
            if (event.type == expected_type &&
                (request_id == 0 || event.request_id == request_id)) {
                return event;
            }
            if (event.type == NUVIO_ENGINE_EVENT_TORRENT_ERROR &&
                request_id != 0 && event.request_id == request_id) {
                throw std::runtime_error(
                    std::string("unexpected torrent error: ") + event.message
                );
            }
            continue;
        }
        std::this_thread::sleep_for(10ms);
    }
    throw std::runtime_error("timed out waiting for engine event");
}

struct SeededTorrent {
    std::string info_hash;
    std::shared_ptr<lt::torrent_info> ti;
    std::filesystem::path save_path;
};

SeededTorrent make_seeded_torrent(
    const std::filesystem::path& base_dir,
    const std::string& name,
    const char fill
) {
    const auto save_dir = base_dir / name;
    std::filesystem::create_directories(save_dir);
    const std::string payload(65536, fill);
    const std::string filename = name + ".bin";
    std::ofstream(save_dir / filename, std::ios::binary) << payload;

    lt::file_storage files;
    files.add_file(filename, static_cast<std::int64_t>(payload.size()));
    lt::create_torrent creator(files, 16384, lt::create_torrent::v1_only);
    lt::set_piece_hashes(creator, save_dir.string());
    auto ti = std::make_shared<lt::torrent_info>(creator.generate());
    return {lt::aux::to_hex(ti->info_hashes().v1), std::move(ti), save_dir};
}

struct LocalSeeder {
    std::unique_ptr<lt::session> session;
    std::uint16_t port = 0;
};

LocalSeeder start_seeder(const SeededTorrent& torrent) {
    lt::settings_pack settings;
    settings.set_str(lt::settings_pack::listen_interfaces, "127.0.0.1:0");
    settings.set_bool(lt::settings_pack::enable_dht, false);
    settings.set_bool(lt::settings_pack::enable_lsd, false);
    settings.set_bool(lt::settings_pack::enable_upnp, false);
    settings.set_bool(lt::settings_pack::enable_natpmp, false);
    settings.set_bool(lt::settings_pack::allow_multiple_connections_per_ip, true);
    settings.set_int(lt::settings_pack::alert_mask, 0);

    auto session = std::make_unique<lt::session>(settings);
    lt::add_torrent_params params;
    params.ti = torrent.ti;
    params.save_path = torrent.save_path.string();
    params.flags |= lt::torrent_flags::seed_mode;
    params.flags &= ~lt::torrent_flags::paused;
    params.flags &= ~lt::torrent_flags::auto_managed;
    session->add_torrent(params);

    const auto port = static_cast<std::uint16_t>(session->listen_port());
    NUVIO_EXPECT_TRUE(port > 0);
    return {std::move(session), port};
}

}

NUVIO_TEST("torrent stats validate arguments and reject unknown info hashes") {
    TorrentStatsTempDir dirs;
    auto engine = create_test_engine(dirs);

    nuvio_engine_torrent_stats stats{};
    nuvio_engine_torrent_stats_init(&stats);
    NUVIO_EXPECT_EQ(stats.struct_size, sizeof(nuvio_engine_torrent_stats));

    const char* valid_v1 = "0123456789abcdef0123456789abcdef01234567";
    const char* valid_v1_upper = "0123456789ABCDEF0123456789ABCDEF01234567";
    const char* valid_v2 =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

    NUVIO_EXPECT_EQ(
        nuvio_engine_get_torrent_stats(nullptr, valid_v1, &stats),
        NUVIO_ENGINE_STATUS_INVALID_ARGUMENT
    );
    NUVIO_EXPECT_EQ(
        nuvio_engine_get_torrent_stats(engine.get(), valid_v1, nullptr),
        NUVIO_ENGINE_STATUS_INVALID_ARGUMENT
    );
    NUVIO_EXPECT_EQ(
        nuvio_engine_get_torrent_stats(engine.get(), nullptr, &stats),
        NUVIO_ENGINE_STATUS_INVALID_ARGUMENT
    );
    NUVIO_EXPECT_EQ(
        nuvio_engine_get_torrent_stats(engine.get(), "not-a-hash", &stats),
        NUVIO_ENGINE_STATUS_INVALID_ARGUMENT
    );

    nuvio_engine_torrent_stats small{};
    small.struct_size = sizeof(std::uint32_t);
    NUVIO_EXPECT_EQ(
        nuvio_engine_get_torrent_stats(engine.get(), valid_v1, &small),
        NUVIO_ENGINE_STATUS_INCOMPATIBLE_ABI
    );

    NUVIO_EXPECT_EQ(
        nuvio_engine_get_torrent_stats(engine.get(), valid_v1, &stats),
        NUVIO_ENGINE_STATUS_NOT_FOUND
    );
    NUVIO_EXPECT_EQ(
        nuvio_engine_get_torrent_stats(engine.get(), valid_v1_upper, &stats),
        NUVIO_ENGINE_STATUS_NOT_FOUND
    );
    NUVIO_EXPECT_EQ(
        nuvio_engine_get_torrent_stats(engine.get(), valid_v2, &stats),
        NUVIO_ENGINE_STATUS_NOT_FOUND
    );
}

NUVIO_TEST("torrent stats work before stream preparation during metadata fetch") {
    TorrentStatsTempDir dirs;
    auto engine = create_test_engine(dirs);

    const std::string hash = "fedcba9876543210fedcba9876543210fedcba98";
    const std::string magnet = "magnet:?xt=urn:btih:" + hash;

    nuvio_engine_torrent_request request{};
    nuvio_engine_torrent_request_init(&request);
    request.source_type = NUVIO_ENGINE_TORRENT_SOURCE_MAGNET;
    request.magnet_uri = magnet.c_str();
    std::uint64_t add_request_id = 0;
    NUVIO_EXPECT_EQ(
        nuvio_engine_add_torrent(engine.get(), &request, &add_request_id),
        NUVIO_ENGINE_STATUS_OK
    );

    const auto added = wait_for_event(
        engine.get(),
        NUVIO_ENGINE_EVENT_TORRENT_ADDED,
        add_request_id
    );
    NUVIO_EXPECT_EQ(std::string(added.torrent_id), hash);

    std::string upper_hash = hash;
    std::ranges::transform(upper_hash, upper_hash.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });

    nuvio_engine_torrent_stats stats{};
    nuvio_engine_torrent_stats_init(&stats);
    NUVIO_EXPECT_EQ(
        nuvio_engine_get_torrent_stats(engine.get(), upper_hash.c_str(), &stats),
        NUVIO_ENGINE_STATUS_OK
    );
    NUVIO_EXPECT_EQ(stats.has_metadata, std::uint8_t(0));
    NUVIO_EXPECT_EQ(
        stats.state,
        static_cast<nuvio_engine_torrent_state>(
            NUVIO_ENGINE_TORRENT_STATE_DOWNLOADING_METADATA
        )
    );

    std::uint64_t remove_request_id = 0;
    NUVIO_EXPECT_EQ(
        nuvio_engine_remove_torrent(engine.get(), hash.c_str(), &remove_request_id),
        NUVIO_ENGINE_STATUS_OK
    );
    wait_for_event(engine.get(), NUVIO_ENGINE_EVENT_TORRENT_REMOVED, remove_request_id);

    NUVIO_EXPECT_EQ(
        nuvio_engine_get_torrent_stats(engine.get(), hash.c_str(), &stats),
        NUVIO_ENGINE_STATUS_NOT_FOUND
    );
}

NUVIO_TEST("two torrents report separate stats that sum to global engine stats") {
    TorrentStatsTempDir dirs;
    auto engine = create_test_engine(dirs);

    const auto torrent_a = make_seeded_torrent(dirs.root(), "alpha", 'A');
    const auto torrent_b = make_seeded_torrent(dirs.root(), "beta", 'B');

    auto seeder_a = start_seeder(torrent_a);
    auto seeder_b = start_seeder(torrent_b);

    const std::string magnet_a = "magnet:?xt=urn:btih:" + torrent_a.info_hash +
        "&x.pe=127.0.0.1:" + std::to_string(seeder_a.port);
    const std::string magnet_b = "magnet:?xt=urn:btih:" + torrent_b.info_hash +
        "&x.pe=127.0.0.1:" + std::to_string(seeder_b.port);

    nuvio_engine_torrent_request req_a{};
    nuvio_engine_torrent_request_init(&req_a);
    req_a.source_type = NUVIO_ENGINE_TORRENT_SOURCE_MAGNET;
    req_a.magnet_uri = magnet_a.c_str();
    std::uint64_t req_a_id = 0;
    NUVIO_EXPECT_EQ(
        nuvio_engine_add_torrent(engine.get(), &req_a, &req_a_id),
        NUVIO_ENGINE_STATUS_OK
    );
    wait_for_event(engine.get(), NUVIO_ENGINE_EVENT_TORRENT_METADATA_READY, req_a_id);

    // Prepare a stream on torrent A and read its payload so torrent A stays active
    // and accumulates distinct payload download stats compared to torrent B.
    nuvio_engine_stream_request stream_req{};
    nuvio_engine_stream_request_init(&stream_req);
    stream_req.torrent_id = torrent_a.info_hash.c_str();
    stream_req.file_index = 0;
    std::uint64_t prep_id = 0;
    NUVIO_EXPECT_EQ(
        nuvio_engine_prepare_stream(engine.get(), &stream_req, &prep_id),
        NUVIO_ENGINE_STATUS_OK
    );
    const auto prepared = wait_for_event(
        engine.get(),
        NUVIO_ENGINE_EVENT_STREAM_PREPARED,
        prep_id
    );
    const std::string stream_url(prepared.stream_url);
    const auto port_pos = stream_url.find(':', std::string_view("http://").size());
    const auto path_pos = stream_url.find('/', port_pos);
    NUVIO_EXPECT_TRUE(port_pos != std::string::npos && path_pos != std::string::npos);
    const auto http_port = static_cast<std::uint16_t>(
        std::stoi(stream_url.substr(port_pos + 1, path_pos - port_pos - 1))
    );
    const auto response = nuvio::test::send_http_request(
        http_port,
        "GET " + stream_url.substr(path_pos) +
            " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=0-65535\r\nConnection: close\r\n\r\n"
    );
    NUVIO_EXPECT_TRUE(response.starts_with("HTTP/1.1 206"));

    nuvio_engine_torrent_request req_b{};
    nuvio_engine_torrent_request_init(&req_b);
    req_b.source_type = NUVIO_ENGINE_TORRENT_SOURCE_MAGNET;
    req_b.magnet_uri = magnet_b.c_str();
    std::uint64_t req_b_id = 0;
    NUVIO_EXPECT_EQ(
        nuvio_engine_add_torrent(engine.get(), &req_b, &req_b_id),
        NUVIO_ENGINE_STATUS_OK
    );
    wait_for_event(engine.get(), NUVIO_ENGINE_EVENT_TORRENT_METADATA_READY, req_b_id);

    bool matched = false;
    nuvio_engine_torrent_stats stats_a{};
    nuvio_engine_torrent_stats stats_b{};
    nuvio_engine_stats global{};
    const auto deadline = std::chrono::steady_clock::now() + 15s;
    while (std::chrono::steady_clock::now() < deadline) {
        nuvio_engine_torrent_stats_init(&stats_a);
        nuvio_engine_torrent_stats_init(&stats_b);
        nuvio_engine_stats_init(&global);
        NUVIO_EXPECT_EQ(
            nuvio_engine_get_torrent_stats(engine.get(), torrent_a.info_hash.c_str(), &stats_a),
            NUVIO_ENGINE_STATUS_OK
        );
        NUVIO_EXPECT_EQ(
            nuvio_engine_get_torrent_stats(engine.get(), torrent_b.info_hash.c_str(), &stats_b),
            NUVIO_ENGINE_STATUS_OK
        );
        NUVIO_EXPECT_EQ(nuvio_engine_get_stats(engine.get(), &global), NUVIO_ENGINE_STATUS_OK);

        const bool distinct_per_torrent =
            stats_a.has_metadata == 1 &&
            stats_b.has_metadata == 1 &&
            stats_a.total_payload_download_bytes >= 65536 &&
            stats_b.total_payload_download_bytes == 0 &&
            stats_b.connected_peers >= 1 &&
            stats_b.connected_seeds >= 1;
        const bool sums_match =
            global.active_torrents == 2 &&
            stats_a.connected_peers + stats_b.connected_peers == global.connected_peers &&
            stats_a.connected_seeds + stats_b.connected_seeds == global.connected_seeds &&
            stats_a.known_peers + stats_b.known_peers == global.known_peers &&
            stats_a.connect_candidates + stats_b.connect_candidates == global.connect_candidates &&
            stats_a.download_rate_bytes_per_second + stats_b.download_rate_bytes_per_second ==
                global.download_rate_bytes_per_second &&
            stats_a.upload_rate_bytes_per_second + stats_b.upload_rate_bytes_per_second ==
                global.upload_rate_bytes_per_second &&
            stats_a.total_payload_download_bytes + stats_b.total_payload_download_bytes ==
                global.total_payload_download_bytes &&
            stats_a.total_payload_upload_bytes + stats_b.total_payload_upload_bytes ==
                global.total_payload_upload_bytes;

        if (distinct_per_torrent && sums_match) {
            matched = true;
            break;
        }
        std::this_thread::sleep_for(50ms);
    }

    NUVIO_EXPECT_TRUE(matched);

    nuvio_engine_torrent_stats unknown{};
    nuvio_engine_torrent_stats_init(&unknown);
    NUVIO_EXPECT_EQ(
        nuvio_engine_get_torrent_stats(
            engine.get(),
            "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
            &unknown
        ),
        NUVIO_ENGINE_STATUS_NOT_FOUND
    );
}
