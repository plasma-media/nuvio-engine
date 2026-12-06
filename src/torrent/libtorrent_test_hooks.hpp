#ifndef NUVIO_ENGINE_LIBTORRENT_TEST_HOOKS_HPP
#define NUVIO_ENGINE_LIBTORRENT_TEST_HOOKS_HPP

#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#include <libtorrent/alert.hpp>

namespace nuvio::torrent {

// Test seam for LibtorrentBackend. A real router is not available to unit tests,
// so a test injects the alerts libtorrent would post and observes the session
// calls the backend makes in response. Production code never sets it.
struct LibtorrentTestHooks {
    std::mutex mutex;
    // Dispatched by the backend's next pop_events() exactly like session alerts.
    std::vector<std::unique_ptr<libtorrent::alert>> injected_alerts;
    // Mapping indexes passed to session_handle::delete_port_mapping, in order.
    std::vector<int> deleted_port_mappings;
    // Called on every iteration of the shutdown wait for router replies.
    std::function<void()> during_port_mapping_shutdown;
};

}

#endif
