import sys,subprocess,re
muts = {
 "M1 stop(): no explicit delete of mappings": ("src/torrent/libtorrent_backend.cpp","        port_mappings_.stop();\n","        // port_mappings_.stop();\n"),
 "M2 portmap_alert ignored": ("src/torrent/libtorrent_backend.cpp","port_mappings_.mapped(static_cast<int>(mapping->mapping), mapping->external_port);","static_cast<void>(mapping);"),
 "M3 UPnP always on": ("src/torrent/network_settings.hpp","settings.set_bool(lt::settings_pack::enable_upnp, config.enable_port_mapping);","settings.set_bool(lt::settings_pack::enable_upnp, true);"),
 "M4 lease never rejects": ("src/torrent/port_mapping.hpp","if (!active_.insert(key_).second)","if (!active_.insert(key_).second && false)"),
 "M5 stop_stream warms torrent with other streams alive": ("src/torrent/libtorrent_backend.cpp","if (!torrent_id.empty() && !stream_bridge_->has_stream_for_torrent(torrent_id)) {","if (!torrent_id.empty()) {"),
 "M6 reset_deadline restores low_priority instead of dont_download": ("src/torrent/libtorrent_stream_bridge.cpp","wanted == combined.end() ? lt::dont_download\n","wanted == combined.end() ? lt::low_priority\n"),
 "M7 invalid explicit index accepted": ("src/torrent/file_selection.cpp","if (requested_index && *requested_index >= files.size()) {","if (false) {"),
 "M8 subtitles not demoted": ("src/scheduler/stream_demand_plan.cpp","piece.priority = PriorityClass::readahead;\n                }\n                plan.deadline_order.clear();","\n                }\n                "),
 "M9 extra prepare keeps upload_mode": ("src/torrent/libtorrent_backend.cpp","            torrent->second.unset_flags(lt::torrent_flags::upload_mode);\n            queued_events_.push_back(prepared_event(torrent->second, id, prepare));","            queued_events_.push_back(prepared_event(torrent->second, id, prepare));"),
 "M10 remove_torrent leaves anchors of other streams": ("src/torrent/libtorrent_stream_bridge.cpp","std::erase_if(anchors, [&](const auto& entry) { return entry.second.route.torrent_id == id; });","anchors.erase(id);"),
 "M11 corrupt saved port falls through": ("src/torrent/port_mapping.hpp","throw std::runtime_error(\"invalid persisted BitTorrent listen port\");","return choose();"),
 "M12 port bind retries on": ("src/torrent/network_settings.hpp","settings.set_int(lt::settings_pack::max_retry_port_bind, 0);","settings.set_int(lt::settings_pack::max_retry_port_bind, 10);"),
}
name=sys.argv[1]
f,a,b=muts[name]
s=open(f).read()
assert s.count(a)==1,(name,s.count(a))
open(f,"w").write(s.replace(a,b))
