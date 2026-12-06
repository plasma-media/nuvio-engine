#include "nuvio_engine/nuvio_engine.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <filesystem>
int main(int argc, char** argv) {
    auto root = std::filesystem::temp_directory_path() / ("closetime-" + std::to_string(getpid()));
    std::filesystem::create_directories(root / "data"); std::filesystem::create_directories(root / "cache");
    auto d = (root/"data").string(), c = (root/"cache").string();
    nuvio_engine_config cfg; nuvio_engine_config_init(&cfg);
    cfg.data_directory = d.c_str(); cfg.cache_directory = c.c_str();
    cfg.enable_port_mapping = argc > 1 ? std::atoi(argv[1]) : 0;
    nuvio_engine* e = nullptr;
    auto st = nuvio_engine_create(&cfg, &e);
    std::printf("create status=%d\n", (int)st);
    auto t0 = std::chrono::steady_clock::now(); nuvio_engine_destroy(e); auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-t0).count(); std::printf("destroy ms=%lld mapping=%u\n", (long long)ms, cfg.enable_port_mapping); std::filesystem::remove_all(root);
}
