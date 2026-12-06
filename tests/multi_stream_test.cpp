#include "test_support.hpp"
#include "torrent/libtorrent_stream_bridge.hpp"

#include <libtorrent/session.hpp>
#include <libtorrent/settings_pack.hpp>
#include <libtorrent/create_torrent.hpp>
#include <libtorrent/torrent_info.hpp>
#include <libtorrent/torrent_handle.hpp>
#include <libtorrent/torrent_status.hpp>
#include <libtorrent/add_torrent_params.hpp>
#include <libtorrent/alert_types.hpp>
#include <libtorrent/hasher.hpp>
#include <libtorrent/hex.hpp>

#include <filesystem>
#include <fstream>
#include <future>
#include <thread>

NUVIO_TEST("two loopback Range clients read separate files of one local torrent") {
    namespace lt = libtorrent;
    using namespace std::chrono_literals;
    const auto root = std::filesystem::temp_directory_path() /
        ("nuvio-multi-stream-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        std::filesystem::path root;
        ~Cleanup() { std::error_code error; std::filesystem::remove_all(root, error); }
    } cleanup{root};
    std::filesystem::create_directories(root / "bundle");
    const std::string video(32768, 'V');
    const std::string subtitle = "1\n00:00:00,000 --> 00:00:01,000\nSubtitle\n";
    std::ofstream(root / "bundle/video.mkv", std::ios::binary) << video;
    std::ofstream(root / "bundle/subtitle.srt", std::ios::binary) << subtitle;
    lt::file_storage files;
    files.add_file("bundle/video.mkv", static_cast<std::int64_t>(video.size()));
    files.add_file("bundle/subtitle.srt", static_cast<std::int64_t>(subtitle.size()));
    lt::create_torrent creator(files, 16384, lt::create_torrent::v1_only);
    lt::set_piece_hashes(creator, root.string());
    auto metadata = std::make_shared<lt::torrent_info>(creator.generate());
    lt::settings_pack settings;
    settings.set_str(lt::settings_pack::listen_interfaces, "127.0.0.1:0");
    settings.set_bool(lt::settings_pack::enable_dht, false);
    settings.set_bool(lt::settings_pack::enable_lsd, false);
    settings.set_bool(lt::settings_pack::enable_upnp, false);
    settings.set_bool(lt::settings_pack::enable_natpmp, false);
    settings.set_int(lt::settings_pack::alert_mask, lt::alert_category::all);
    lt::session session(settings);
    lt::add_torrent_params params;
    params.ti = metadata;
    params.save_path = root.string();
    params.flags |= lt::torrent_flags::seed_mode;
    params.flags &= ~lt::torrent_flags::paused;
    params.flags &= ~lt::torrent_flags::auto_managed;
    auto handle = session.add_torrent(params);
    const auto id = lt::aux::to_hex(metadata->info_hashes().v1);
    nuvio::torrent::LibtorrentStreamBridge bridge(0, 1024 * 1024, 0, 30s, false);
    const auto first = bridge.register_stream(handle, id, 0,
        {"bundle/video.mkv", 0, video.size()});
    const auto second = bridge.register_stream(handle, id, 1,
        {"bundle/subtitle.srt", video.size(), subtitle.size()});
    NUVIO_EXPECT_TRUE(first.url != second.url);
    NUVIO_EXPECT_EQ(bridge.statistics().active_streams, std::uint32_t(2));
    const auto request = [](const std::string& url, const std::string& range) {
        const auto slash = url.find('/', 17);
        const auto port = static_cast<std::uint16_t>(std::stoi(url.substr(17, slash - 17)));
        return nuvio::test::send_http_request(port, "GET " + url.substr(slash) +
            " HTTP/1.1\r\nHost: 127.0.0.1\r\nRange: bytes=" + range + "\r\n\r\n");
    };
    auto a = std::async(std::launch::async, request, first.url, "100-199");
    auto b = std::async(std::launch::async, request, second.url, "0-");
    const auto pump = [&] {
        bridge.poll();
        std::vector<lt::alert*> alerts;
        session.pop_alerts(&alerts);
        for (const auto* alert : alerts) {
            if (const auto* read = lt::alert_cast<lt::read_piece_alert>(alert)) {
                bridge.handle_read_piece(*read);
            }
        }
    };
    for (int attempt = 0; attempt < 1000; ++attempt) {
        pump();
        if (a.wait_for(0s) == std::future_status::ready &&
            b.wait_for(0s) == std::future_status::ready) { break; }
        std::this_thread::sleep_for(5ms);
    }
    const auto response_a = a.get();
    const auto response_b = b.get();
    NUVIO_EXPECT_TRUE(response_a.starts_with("HTTP/1.1 206"));
    NUVIO_EXPECT_TRUE(response_b.starts_with("HTTP/1.1 206"));
    NUVIO_EXPECT_EQ(response_a.substr(response_a.find("\r\n\r\n") + 4), video.substr(100, 100));
    NUVIO_EXPECT_EQ(response_b.substr(response_b.find("\r\n\r\n") + 4), subtitle);
    NUVIO_EXPECT_EQ(bridge.stop_stream(first.stream_id), id);
    NUVIO_EXPECT_EQ(bridge.statistics().active_streams, std::uint32_t(1));
    auto remaining = std::async(std::launch::async, request, second.url, "1-3");
    for (int attempt = 0; attempt < 1000 && remaining.wait_for(0s) != std::future_status::ready; ++attempt) {
        pump();
        std::this_thread::sleep_for(5ms);
    }
    const auto response = remaining.get();
    NUVIO_EXPECT_TRUE(response.starts_with("HTTP/1.1 206"));
    NUVIO_EXPECT_EQ(response.substr(response.find("\r\n\r\n") + 4), subtitle.substr(1, 3));
    NUVIO_EXPECT_EQ(bridge.stop_stream(second.stream_id), id);
    NUVIO_EXPECT_EQ(bridge.statistics().active_streams, std::uint32_t(0));

    // An incomplete copy verifies download priorities, rather than only the
    // HTTP routing of an already seeded torrent.
    lt::session downloader(settings);
    params.save_path = (root / "empty").string();
    params.flags &= ~lt::torrent_flags::seed_mode;
    auto downloading = downloader.add_torrent(params);
    for (int attempt = 0; attempt < 1000; ++attempt) {
        if (downloading.status().state == lt::torrent_status::downloading) { break; }
        std::this_thread::sleep_for(5ms);
    }
    nuvio::torrent::LibtorrentStreamBridge pending(0, 1024 * 1024, 0, 30s, false);
    const auto pending_video = pending.register_stream(downloading, id, 0,
        {"bundle/video.mkv", 0, video.size()});
    const auto pending_subtitle = pending.register_stream(downloading, id, 1,
        {"bundle/subtitle.srt", video.size(), subtitle.size()});
    const auto both_priorities = downloading.get_piece_priorities();
    NUVIO_EXPECT_EQ(both_priorities.size(), std::size_t(3));
    NUVIO_EXPECT_TRUE(both_priorities[0] > both_priorities[2]);
    NUVIO_EXPECT_TRUE(both_priorities[2] != lt::dont_download);
    NUVIO_EXPECT_EQ(pending.stop_stream(pending_video.stream_id), id);
    const auto subtitle_only = downloading.get_piece_priorities();
    NUVIO_EXPECT_EQ(subtitle_only[0], lt::dont_download);
    NUVIO_EXPECT_EQ(subtitle_only[1], lt::dont_download);
    NUVIO_EXPECT_EQ(subtitle_only[2], both_priorities[2]);
    NUVIO_EXPECT_EQ(pending.stop_stream(pending_subtitle.stream_id), id);
    for (const auto priority : downloading.get_piece_priorities()) {
        NUVIO_EXPECT_EQ(priority, lt::dont_download);
    }
}

namespace {
// Registers one file of a fresh incomplete torrent and returns the priority the
// bridge gives its first piece.
lt::download_priority_t first_piece_priority_for(const std::string& name) {
    using namespace std::chrono_literals;
    namespace lt = libtorrent;
    const auto root = std::filesystem::temp_directory_path() /
        ("nuvio-media-class-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        std::filesystem::path root;
        ~Cleanup() { std::error_code error; std::filesystem::remove_all(root, error); }
    } cleanup{root};
    std::filesystem::create_directories(root / "disc");
    const std::string payload(65536, 'M');
    std::ofstream(root / "disc" / name, std::ios::binary) << payload;
    lt::file_storage files;
    files.add_file("disc/" + name, static_cast<std::int64_t>(payload.size()));
    lt::create_torrent creator(files, 16384, lt::create_torrent::v1_only);
    lt::set_piece_hashes(creator, root.string());
    auto metadata = std::make_shared<lt::torrent_info>(creator.generate());
    lt::settings_pack settings;
    settings.set_str(lt::settings_pack::listen_interfaces, "127.0.0.1:0");
    settings.set_bool(lt::settings_pack::enable_dht, false);
    settings.set_bool(lt::settings_pack::enable_lsd, false);
    settings.set_bool(lt::settings_pack::enable_upnp, false);
    settings.set_bool(lt::settings_pack::enable_natpmp, false);
    lt::session session(settings);
    lt::add_torrent_params params;
    params.ti = metadata;
    params.save_path = (root / "empty").string();
    params.flags &= ~lt::torrent_flags::paused;
    params.flags &= ~lt::torrent_flags::auto_managed;
    auto handle = session.add_torrent(params);
    const auto id = lt::aux::to_hex(metadata->info_hashes().v1);
    nuvio::torrent::LibtorrentStreamBridge bridge(0, 1024 * 1024, 0, 30s, false);
    const auto stream = bridge.register_stream(handle, id, 0,
        {"disc/" + name, 0, payload.size()});
    const auto priority = handle.get_piece_priorities().at(0);
    bridge.stop_stream(stream.stream_id);
    return priority;
}
}

NUVIO_TEST("a single explicitly prepared stream gets the full plan whatever its extension") {
    namespace lt = libtorrent;
    NUVIO_EXPECT_EQ(first_piece_priority_for("00000.m2ts"), lt::top_priority);
    NUVIO_EXPECT_EQ(first_piece_priority_for("VTS_01_1.vob"), lt::top_priority);
    NUVIO_EXPECT_EQ(first_piece_priority_for("00000.unknownext"), lt::top_priority);
    NUVIO_EXPECT_EQ(first_piece_priority_for("movie.srt"), lt::low_priority);
}

NUVIO_TEST("removing a torrent drops the anchors of all its live streams") {
    namespace lt = libtorrent;
    using namespace std::chrono_literals;
    const auto root = std::filesystem::temp_directory_path() /
        ("nuvio-remove-anchors-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        std::filesystem::path root;
        ~Cleanup() { std::error_code error; std::filesystem::remove_all(root, error); }
    } cleanup{root};
    std::filesystem::create_directories(root / "set");
    const std::string first_file(32768, 'A');
    const std::string second_file(32768, 'B');
    std::ofstream(root / "set/a.mkv", std::ios::binary) << first_file;
    std::ofstream(root / "set/b.mkv", std::ios::binary) << second_file;
    lt::file_storage files;
    files.add_file("set/a.mkv", static_cast<std::int64_t>(first_file.size()));
    files.add_file("set/b.mkv", static_cast<std::int64_t>(second_file.size()));
    lt::create_torrent creator(files, 16384, lt::create_torrent::v1_only);
    lt::set_piece_hashes(creator, root.string());
    auto metadata = std::make_shared<lt::torrent_info>(creator.generate());
    lt::settings_pack settings;
    settings.set_str(lt::settings_pack::listen_interfaces, "127.0.0.1:0");
    settings.set_bool(lt::settings_pack::enable_dht, false);
    settings.set_bool(lt::settings_pack::enable_lsd, false);
    settings.set_bool(lt::settings_pack::enable_upnp, false);
    settings.set_bool(lt::settings_pack::enable_natpmp, false);
    lt::session session(settings);
    lt::add_torrent_params params;
    params.ti = metadata;
    params.save_path = (root / "empty").string();
    params.flags &= ~lt::torrent_flags::paused;
    params.flags &= ~lt::torrent_flags::auto_managed;
    auto handle = session.add_torrent(params);
    const auto id = lt::aux::to_hex(metadata->info_hashes().v1);
    nuvio::torrent::LibtorrentStreamBridge bridge(0, 1024 * 1024, 0, 30s, false);
    static_cast<void>(bridge.register_stream(handle, id, 0,
        {"set/a.mkv", 0, first_file.size()}));
    static_cast<void>(bridge.register_stream(handle, id, 1,
        {"set/b.mkv", first_file.size(), second_file.size()}));
    // Both live streams hold their own window: first piece top, rest of the file default.
    NUVIO_EXPECT_EQ(handle.get_piece_priorities(), (std::vector<lt::download_priority_t>{
        lt::top_priority, lt::default_priority, lt::top_priority, lt::default_priority}));
    bridge.remove_torrent(id);
    NUVIO_EXPECT_EQ(bridge.statistics().active_streams, std::uint32_t(0));
    // The torrent comes back and only one file is prepared: the removed streams'
    // anchors must not resurrect demand for the other file.
    static_cast<void>(bridge.register_stream(handle, id, 0,
        {"set/a.mkv", 0, first_file.size()}));
    NUVIO_EXPECT_EQ(handle.get_piece_priorities(), (std::vector<lt::download_priority_t>{
        lt::top_priority, lt::default_priority, lt::dont_download, lt::dont_download}));
}
