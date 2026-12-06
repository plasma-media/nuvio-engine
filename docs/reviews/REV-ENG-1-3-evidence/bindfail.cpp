#include <libtorrent/session.hpp>
#include <libtorrent/settings_pack.hpp>
#include <libtorrent/alert_types.hpp>
#include <libtorrent/session_params.hpp>
#include <boost/asio.hpp>
#include <chrono>
#include <cstdio>
namespace lt = libtorrent;
int main() {
    boost::asio::io_context io;
    boost::asio::ip::tcp::acceptor other(io, {boost::asio::ip::tcp::v4(), 0}); // "another app" owning the persisted port
    other.listen();
    auto port = std::to_string(other.local_endpoint().port());
    lt::settings_pack s; // same keys as configure_port_mapping()
    s.set_str(lt::settings_pack::listen_interfaces, "0.0.0.0:" + port + ",[::]:" + port);
    s.set_int(lt::settings_pack::max_retry_port_bind, 0);
    s.set_bool(lt::settings_pack::listen_system_port_fallback, false);
    s.set_bool(lt::settings_pack::enable_upnp, false); s.set_bool(lt::settings_pack::enable_natpmp, false);
    s.set_bool(lt::settings_pack::enable_dht, false); s.set_bool(lt::settings_pack::enable_lsd, false);
    s.set_int(lt::settings_pack::alert_mask, lt::alert_category::error | lt::alert_category::status);
    lt::session ses(s);
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < end) {
        ses.wait_for_alert(std::chrono::milliseconds(200));
        std::vector<lt::alert*> a; ses.pop_alerts(&a);
        for (auto* x : a) if (x->type()==lt::listen_failed_alert::alert_type || x->type()==lt::listen_succeeded_alert::alert_type) std::printf("%s\n", x->message().c_str());
    }
    std::printf("session.listen_port()=%u is_listening=%d (busy port %s)\n", ses.listen_port(), (int)ses.is_listening(), port.c_str());
}
