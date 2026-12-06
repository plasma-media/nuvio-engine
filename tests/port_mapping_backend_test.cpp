#include "test_support.hpp"
#include "torrent/libtorrent_test_hooks.hpp"
#include "torrent/protocol_backend.hpp"

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <libtorrent/alert_types.hpp>
#include <libtorrent/error_code.hpp>
#include <libtorrent/stack_allocator.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

// Backend-level port mapping tests. They exercise the real LibtorrentBackend
// (alert dispatch -> lifecycle -> delete_port_mapping) with router replies
// injected as libtorrent alerts; no real router or network mapping is involved.
namespace {
namespace lt = libtorrent;
using nuvio::torrent::LibtorrentTestHooks;
using Milliseconds = std::chrono::milliseconds;

struct Fixture {
    std::filesystem::path root = std::filesystem::temp_directory_path() /
        ("nuvio-port-backend-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    std::shared_ptr<LibtorrentTestHooks> hooks = std::make_shared<LibtorrentTestHooks>();
    std::unique_ptr<nuvio::torrent::ProtocolBackend> backend;

    explicit Fixture(const bool enable_port_mapping, const std::uint16_t listen_port = 0) {
        nuvio::torrent::ProtocolBackendConfig config{};
        config.upload_mode = NUVIO_ENGINE_UPLOAD_UNLIMITED;
        config.state_directory = (root / "data").string();
        config.download_directory = (root / "cache").string();
        config.memory_cache_capacity_bytes = 1024 * 1024;
        config.disk_cache_capacity_bytes = 16 * 1024 * 1024;
        config.stream_inactivity_timeout_milliseconds = 30000;
        config.warm_torrent_timeout_milliseconds = 30000;
        config.enable_port_mapping = enable_port_mapping;
        config.listen_port = listen_port;
        config.test_hooks = hooks;
        std::filesystem::create_directories(root / "data");
        std::filesystem::create_directories(root / "cache");
        backend = nuvio::torrent::create_protocol_backend(config);
    }
    ~Fixture() {
        backend.reset();
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }

    void inject_mapped(const int mapping, const int port, const lt::portmap_transport transport) {
        lt::aux::stack_allocator allocator;
        const std::lock_guard lock(hooks->mutex);
        hooks->injected_alerts.push_back(std::make_unique<lt::portmap_alert>(
            allocator, lt::port_mapping_t{mapping}, port, transport,
            lt::portmap_protocol::tcp, lt::address{}));
    }
    void inject_failed(const int mapping, const lt::portmap_transport transport) {
        lt::aux::stack_allocator allocator;
        const std::lock_guard lock(hooks->mutex);
        hooks->injected_alerts.push_back(std::make_unique<lt::portmap_error_alert>(
            allocator, lt::port_mapping_t{mapping}, transport,
            lt::error_code(), lt::address{}));
    }
    std::vector<int> deleted() {
        const std::lock_guard lock(hooks->mutex);
        return hooks->deleted_port_mappings;
    }
    // Wall time of shutdown(), which is what close() blocks the caller for.
    Milliseconds shutdown_time() {
        const auto started = std::chrono::steady_clock::now();
        backend->shutdown();
        return std::chrono::duration_cast<Milliseconds>(std::chrono::steady_clock::now() - started);
    }
};
}

NUVIO_TEST("backend shutdown deletes every port mapping reported by libtorrent") {
    Fixture fixture(true);
    fixture.inject_mapped(0, 45001, lt::portmap_transport::upnp);
    fixture.inject_mapped(1, 45001, lt::portmap_transport::natpmp);
    static_cast<void>(fixture.backend->pop_events());
    NUVIO_EXPECT_TRUE(fixture.deleted().empty()); // nothing is removed while running
    fixture.backend->shutdown();
    auto deleted = fixture.deleted();
    std::ranges::sort(deleted);
    NUVIO_EXPECT_EQ(deleted, (std::vector<int>{0, 1}));
}

NUVIO_TEST("backend shutdown deletes a mapping that is still pending in the alert queue") {
    Fixture fixture(true);
    fixture.inject_mapped(3, 45002, lt::portmap_transport::upnp); // no pop_events() before shutdown
    fixture.backend->shutdown();
    NUVIO_EXPECT_EQ(fixture.deleted(), (std::vector<int>{3}));
}

NUVIO_TEST("backend deletes a mapping whose success arrives during shutdown") {
    Fixture fixture(true);
    bool injected = false;
    fixture.hooks->during_port_mapping_shutdown = [&] {
        if (!injected) {
            injected = true;
            fixture.inject_mapped(5, 45003, lt::portmap_transport::upnp);
        }
    };
    fixture.backend->shutdown();
    NUVIO_EXPECT_TRUE(injected);
    NUVIO_EXPECT_EQ(fixture.deleted(), (std::vector<int>{5}));
}

NUVIO_TEST("backend renewal alerts for one mapping produce a single delete") {
    Fixture fixture(true);
    fixture.inject_mapped(2, 45004, lt::portmap_transport::upnp);
    fixture.inject_mapped(2, 45004, lt::portmap_transport::upnp);
    fixture.backend->shutdown();
    NUVIO_EXPECT_EQ(fixture.deleted(), (std::vector<int>{2}));
}

NUVIO_TEST("backend skips the router wait when port mapping is disabled") {
    Fixture fixture(false);
    fixture.inject_mapped(0, 45005, lt::portmap_transport::upnp);
    const auto elapsed = fixture.shutdown_time();
    NUVIO_EXPECT_TRUE(elapsed < Milliseconds(1000));
    NUVIO_EXPECT_TRUE(fixture.deleted().empty());
}

NUVIO_TEST("backend shutdown without any mapping returns after the short settle window") {
    Fixture fixture(true);
    const auto elapsed = fixture.shutdown_time();
    NUVIO_EXPECT_TRUE(elapsed < Milliseconds(1000));
}

NUVIO_TEST("backend leaves early once a UPnP deletion is acknowledged") {
    Fixture fixture(true);
    fixture.inject_mapped(0, 45006, lt::portmap_transport::upnp);
    bool acknowledged = false;
    fixture.hooks->during_port_mapping_shutdown = [&] {
        if (!acknowledged && !fixture.deleted().empty()) {
            acknowledged = true;
            fixture.inject_mapped(0, 0, lt::portmap_transport::upnp); // port 0: deleted
        }
    };
    const auto elapsed = fixture.shutdown_time();
    NUVIO_EXPECT_TRUE(acknowledged);
    NUVIO_EXPECT_TRUE(elapsed < Milliseconds(1200));
}

NUVIO_TEST("backend leaves early when the router answers a deletion with an error") {
    Fixture fixture(true);
    fixture.inject_mapped(0, 45007, lt::portmap_transport::upnp);
    bool failed = false;
    fixture.hooks->during_port_mapping_shutdown = [&] {
        if (!failed && !fixture.deleted().empty()) {
            failed = true;
            fixture.inject_failed(0, lt::portmap_transport::upnp);
        }
    };
    const auto elapsed = fixture.shutdown_time();
    NUVIO_EXPECT_TRUE(failed);
    NUVIO_EXPECT_TRUE(elapsed < Milliseconds(1200));
}

NUVIO_TEST("backend waits at most the budget for a silent router and still returns") {
    Fixture fixture(true);
    fixture.inject_mapped(0, 45008, lt::portmap_transport::upnp); // UPnP never acknowledges here
    const auto elapsed = fixture.shutdown_time();
    NUVIO_EXPECT_TRUE(elapsed >= Milliseconds(1500));
    NUVIO_EXPECT_TRUE(elapsed < Milliseconds(4000));
}

NUVIO_TEST("backend does not wait for NAT-PMP, which never acknowledges a deletion") {
    Fixture fixture(true);
    fixture.inject_mapped(0, 45009, lt::portmap_transport::natpmp);
    const auto elapsed = fixture.shutdown_time();
    NUVIO_EXPECT_EQ(fixture.deleted(), (std::vector<int>{0}));
    NUVIO_EXPECT_TRUE(elapsed < Milliseconds(1000));
}

NUVIO_TEST("backend reports a BitTorrent listen port that another process holds") {
    boost::asio::io_context io;
    boost::asio::ip::tcp::acceptor occupied(io, {boost::asio::ip::tcp::v4(), 0});
    const auto port = occupied.local_endpoint().port();
    Fixture fixture(false, port);
    std::string message;
    for (int attempt = 0; attempt < 100 && message.empty(); ++attempt) {
        for (const auto& event : fixture.backend->pop_events()) {
            if (event.type == nuvio::torrent::BackendEventType::torrent_error &&
                event.torrent_id.empty() &&
                event.message.find("listen port " + std::to_string(port)) != std::string::npos) {
                message = event.message;
            }
        }
        std::this_thread::sleep_for(Milliseconds(50));
    }
    NUVIO_EXPECT_TRUE(!message.empty());
    NUVIO_EXPECT_TRUE(message.find("unavailable") != std::string::npos);
}
