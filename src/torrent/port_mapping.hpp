#ifndef NUVIO_ENGINE_PORT_MAPPING_HPP
#define NUVIO_ENGINE_PORT_MAPPING_HPP

#include "storage/atomic_file.hpp"
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

namespace nuvio::torrent {
// A replacement session cannot map a new port until the old session has
// completed shutdown and its libtorrent session has been destroyed.
class PortSessionLease {
public:
    explicit PortSessionLease(const std::filesystem::path& directory)
        : key_(std::filesystem::weakly_canonical(std::filesystem::absolute(directory)).string()) {
        std::lock_guard lock(mutex_);
        if (!active_.insert(key_).second)
            throw std::runtime_error("close the previous engine before changing its listen port");
    }
    ~PortSessionLease() {
        std::lock_guard lock(mutex_);
        active_.erase(key_);
    }
    PortSessionLease(const PortSessionLease&) = delete;
    PortSessionLease& operator=(const PortSessionLease&) = delete;
private:
    std::string key_;
    inline static std::mutex mutex_;
    inline static std::set<std::string> active_;
};

// Fail closed on corrupt state: silently choosing another port would leak rules.
inline std::uint16_t persistent_listen_port(
    const std::filesystem::path& path, std::uint16_t requested,
    const std::function<std::uint16_t()>& choose
) {
    if (requested == 0) {
        if (const auto bytes = storage::read_bounded_file(path, 16)) {
            unsigned value = 0;
            const auto result = std::from_chars(bytes->data(), bytes->data() + bytes->size(), value);
            if (result.ec != std::errc{} || result.ptr != bytes->data() + bytes->size() ||
                value == 0 || value > 65535) {
                throw std::runtime_error("invalid persisted BitTorrent listen port");
            }
            return static_cast<std::uint16_t>(value);
        }
        requested = choose();
        if (requested == 0) throw std::runtime_error("failed to choose BitTorrent port");
    }
    std::filesystem::create_directories(path.parent_path());
    const auto text = std::to_string(requested);
    storage::write_file_atomically(path, text);
    return requested;
}

// Observed libtorrent automatic mappings. Deletion applies to every mapper with
// this index (session_handle API); late successes during shutdown are deleted too.
class PortMappingLifecycle {
public:
    explicit PortMappingLifecycle(std::function<void(int)> remove) : remove_(std::move(remove)) {}
    void mapped(int handle, int external_port) {
        if (external_port == 0) { handles_.erase(handle); return; }
        if (stopping_) { remove_(handle); return; }
        handles_.insert(handle);
    }
    void stop() {
        if (stopping_) return;
        stopping_ = true;
        for (int handle : handles_) remove_(handle);
        handles_.clear();
    }
private:
    std::function<void(int)> remove_;
    std::set<int> handles_;
    bool stopping_ = false;
};
}
#endif
