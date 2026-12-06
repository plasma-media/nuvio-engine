#include "scheduler/stream_demand_plan.hpp"
#include "nuvio_engine/file_selection.hpp"
#include <cstdio>
#include <map>
using namespace nuvio::scheduler;
int main() {
    for (const char* name : {"movie.mkv", "BDMV/STREAM/00000.m2ts", "VIDEO_TS/VTS_01_1.VOB", "disc.iso", "track.m4a", "clip.3gp"})
        std::printf("%-26s is_playable_media_path=%d\n", name, (int)nuvio::torrent::is_playable_media_path(name));
    StreamWindow w{8u<<20, 16, 32u<<20, 160u<<20, 2u<<20};
    for (bool media : {true, false}) {
        StreamDemand d{1, 0, 4ull<<30, 4u<<20, {0, (1u<<20)-1}, DemandKind::reader, false, "s1", media};
        auto plan = build_stream_demand_plan({d}, w);
        std::map<int,int> hist; for (auto& p : plan.pieces) hist[(int)p.priority]++;
        std::printf("media=%d deadline_order=%zu  blocking=%d critical=%d playback=%d tail=%d readahead=%d\n", media, plan.deadline_order.size(), hist[0],hist[1],hist[2],hist[3],hist[4]);
    }
}
