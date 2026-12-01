#ifndef NUVIO_ENGINE_NETWORK_SETTINGS_HPP
#define NUVIO_ENGINE_NETWORK_SETTINGS_HPP
#include "torrent/protocol_backend.hpp"
#include "torrent/port_mapping.hpp"
#include <boost/asio/ip/tcp.hpp>
#include <libtorrent/settings_pack.hpp>
namespace nuvio::torrent {
inline void configure_port_mapping(libtorrent::settings_pack& settings, const ProtocolBackendConfig& config) {
    namespace lt = libtorrent;
    const auto port = persistent_listen_port(
        std::filesystem::path(config.state_directory) / "nuvio-engine-state" / "listen-port",
        config.listen_port, [] {
            boost::asio::io_context io;
            boost::asio::ip::tcp::acceptor socket(io, {boost::asio::ip::tcp::v4(), 0});
            return socket.local_endpoint().port();
        });
    const auto port_text = std::to_string(port);
    settings.set_str(lt::settings_pack::listen_interfaces,
        "0.0.0.0:" + port_text + ",[::]:" + port_text);
    settings.set_int(lt::settings_pack::max_retry_port_bind, 0);
    settings.set_bool(lt::settings_pack::listen_system_port_fallback, false);
    settings.set_bool(lt::settings_pack::enable_upnp, config.enable_port_mapping);
    settings.set_bool(lt::settings_pack::enable_natpmp, config.enable_port_mapping);
}
}
#endif
