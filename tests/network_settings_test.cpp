#include "test_support.hpp"
#include "torrent/network_settings.hpp"
#include <chrono>

NUVIO_TEST("port mapping toggle controls both libtorrent protocols and preserves wildcard listening") {
    namespace lt = libtorrent;
    auto root = std::filesystem::temp_directory_path() /
        ("nuvio-network-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    nuvio::torrent::ProtocolBackendConfig config{};
    config.state_directory = root.string();
    config.listen_port = 45003;
    for (bool enabled : {false, true}) {
        config.enable_port_mapping = enabled;
        lt::settings_pack settings;
        nuvio::torrent::configure_port_mapping(settings, config);
        NUVIO_EXPECT_EQ(settings.get_bool(lt::settings_pack::enable_upnp), enabled);
        NUVIO_EXPECT_EQ(settings.get_bool(lt::settings_pack::enable_natpmp), enabled);
        NUVIO_EXPECT_EQ(settings.get_str(lt::settings_pack::listen_interfaces), "0.0.0.0:45003,[::]:45003");
        NUVIO_EXPECT_EQ(settings.get_int(lt::settings_pack::max_retry_port_bind), 0);
        NUVIO_EXPECT_TRUE(!settings.get_bool(lt::settings_pack::listen_system_port_fallback));
    }
    std::filesystem::remove_all(root);
}
