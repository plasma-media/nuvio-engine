#include "test_support.hpp"
#include "torrent/port_mapping.hpp"
#include <chrono>
#include <map>

namespace {
struct PortState {
    std::filesystem::path root = std::filesystem::temp_directory_path() /
        ("nuvio-port-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    ~PortState() { std::filesystem::remove_all(root); }
};
}
NUVIO_TEST("saved listen port reuses the router rule across sessions") {
    PortState state;
    int choices = 0;
    const auto choose = [&]() -> std::uint16_t { ++choices; return 45001; };
    std::map<int, int> router;
    int distinct_rules = 0;
    auto run = [&] {
        const int port = nuvio::torrent::persistent_listen_port(state.root / "listen-port", 0, choose);
        // Router rule identity is protocol + external port, not a process ID.
        if (router.emplace(port, port).second) ++distinct_rules;
        return port;
    };
    NUVIO_EXPECT_EQ(run(), 45001);
    NUVIO_EXPECT_EQ(run(), 45001);
    NUVIO_EXPECT_EQ(choices, 1);
    NUVIO_EXPECT_EQ(distinct_rules, 1);
}
NUVIO_TEST("shutdown explicitly deletes mappings and late successes exactly once") {
    std::vector<int> deleted;
    nuvio::torrent::PortMappingLifecycle mappings([&](int id) { deleted.push_back(id); });
    mappings.mapped(0, 45001);
    mappings.mapped(0, 45001); // repeated renewal alert
    mappings.mapped(1, 45001);
    mappings.stop();
    mappings.stop();
    NUVIO_EXPECT_EQ(deleted, (std::vector<int>{0, 1}));
    mappings.mapped(2, 45001); // discovery completed during shutdown
    mappings.mapped(2, 0); // deletion acknowledgement
    NUVIO_EXPECT_EQ(deleted, (std::vector<int>{0, 1, 2}));
}
NUVIO_TEST("changing a pinned port removes the old rule before the new session maps") {
    PortState state;
    std::vector<int> operations;
    auto choose = []() -> std::uint16_t { return 45001; };
    const int old_port = nuvio::torrent::persistent_listen_port(state.root / "listen-port", 0, choose);
    nuvio::torrent::PortMappingLifecycle old([&](int id) { operations.push_back(-id); });
    old.mapped(old_port, old_port);
    old.stop(); // application closes old engine before creating its replacement
    const int new_port = nuvio::torrent::persistent_listen_port(state.root / "listen-port", 45002, choose);
    operations.push_back(new_port);
    NUVIO_EXPECT_EQ(operations, (std::vector<int>{-45001, 45002}));
    NUVIO_EXPECT_EQ(nuvio::torrent::persistent_listen_port(state.root / "listen-port", 0, choose), 45002);
}
NUVIO_TEST("corrupt saved port fails instead of silently choosing another port") {
    PortState state;
    std::filesystem::create_directories(state.root);
    const std::string invalid = "0";
    nuvio::storage::write_file_atomically(state.root / "listen-port", invalid);
    bool failed = false;
    try {
        nuvio::torrent::persistent_listen_port(state.root / "listen-port", 0, [] { return std::uint16_t{45001}; });
    } catch (const std::runtime_error&) { failed = true; }
    NUVIO_EXPECT_TRUE(failed);
}

NUVIO_TEST("replacement session waits for old session lifetime to end") {
    PortState state;
    {
        nuvio::torrent::PortSessionLease old(state.root);
        bool rejected = false;
        try { nuvio::torrent::PortSessionLease replacement(state.root); }
        catch (const std::runtime_error&) { rejected = true; }
        NUVIO_EXPECT_TRUE(rejected);
    }
    nuvio::torrent::PortSessionLease replacement(state.root);
}
