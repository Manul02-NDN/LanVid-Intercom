// Headless LanVid Intercom CLI (Director Server / Beltpack Client / Diagnostics)

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include "lanvid_intercom/intercom_engine.hpp"

namespace {

std::atomic<bool> g_stop{false};
void on_signal(int) { g_stop.store(true, std::memory_order_release); }

void print_usage() {
    std::printf(
        "LanVid Intercom CLI v%s\n"
        "Usage:\n"
        "  lanvid_intercom_cli --runtime-info\n"
        "  lanvid_intercom_cli --list-nics\n"
        "  lanvid_intercom_cli --list-audio\n"
        "  lanvid_intercom_cli --scan-desks\n"
        "  lanvid_intercom_cli --director [--port 5022] [--name \"Desk\"] [--no-audio]\n"
        "  lanvid_intercom_cli --beltpack --host <ip> [--port 5022] [--id 1] [--name \"OP 1\"] [--no-audio]\n",
        LVI_VERSION_STRING);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage();
        return 0;
    }

    LviConfig cfg = lvi::Intercom::default_config();
    bool run_engine = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_usage();
            return 0;
        } else if (arg == "--runtime-info") {
            const auto info = lvi::Intercom::runtime_info();
            std::printf("App Version : %s\n", info.app_version);
            std::printf("Platform OS : %s\n", info.platform_os);
            std::printf("LanVid SDK  : %s (ABI %s)\n", info.sdk_version,
                        info.sdk_abi_compatible ? "OK" : "MISMATCH");
            std::printf("CPU SIMD    : %s\n", info.simd_info);
            return 0;
        } else if (arg == "--list-nics") {
            for (const auto& n : lvi::Intercom::list_network_interfaces(true)) {
                std::printf("[%s] %-22s  %-15s  (%s)\n", n.is_up ? "UP" : "DN", n.friendly_name,
                            n.ipv4, n.system_name);
            }
            return 0;
        } else if (arg == "--list-audio") {
            for (const auto& d : lvi::Intercom::list_audio_devices()) {
                std::printf("[%s]%s %-40s (%d Hz, %d ch) id=%s\n", d.is_input ? "MIC" : "OUT",
                            d.is_default ? "*" : " ", d.name, d.sample_rate, d.channels, d.id);
            }
            return 0;
        } else if (arg == "--scan-desks") {
            const auto desks = lvi::Intercom::scan_lan_desks(450, 0);
            if (desks.empty()) {
                std::printf("No LanVid Intercom / Studio desks discovered on LAN.\n");
            } else {
                for (const auto& d : desks) {
                    std::printf("%-24s  %s:%u  role=%-10s os=%-8s rtt=%u ms\n", d.name, d.ip,
                                unsigned(d.port), d.role, d.os, unsigned(d.rtt_ms));
                }
            }
            return 0;
        } else if (arg == "--director") {
            cfg.role = LVI_ROLE_DIRECTOR;
            run_engine = true;
        } else if (arg == "--beltpack") {
            cfg.role = LVI_ROLE_BELTPACK;
            run_engine = true;
        } else if (arg == "--host" && i + 1 < argc) {
            std::snprintf(cfg.studio_ip, sizeof(cfg.studio_ip), "%s", argv[++i]);
        } else if (arg == "--port" && i + 1 < argc) {
            const uint16_t p = uint16_t(std::atoi(argv[++i]));
            cfg.intercom_port = p;
            cfg.studio_port = p;
        } else if (arg == "--id" && i + 1 < argc) {
            cfg.station_id = uint32_t(std::atoi(argv[++i]));
        } else if (arg == "--name" && i + 1 < argc) {
            const char* nm = argv[++i];
            std::snprintf(cfg.desk_name, sizeof(cfg.desk_name), "%s", nm);
            std::snprintf(cfg.station_label, sizeof(cfg.station_label), "%s", nm);
        } else if (arg == "--no-audio") {
            cfg.enable_audio_io = 0;
        }
    }

    if (!run_engine) {
        print_usage();
        return 0;
    }

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);

    lvi::Intercom ic;
    if (ic.start(cfg) != LVI_OK) {
        std::fprintf(stderr, "Failed to start LanVid Intercom.\n");
        return 1;
    }

    const auto tel0 = ic.telemetry();
    if (cfg.role == LVI_ROLE_DIRECTOR) {
        std::printf("Director Desk '%s' listening on UDP :%u\nQR URI: %s\n", cfg.desk_name,
                    unsigned(tel0.bound_port), ic.connection_qr_uri().c_str());
    } else {
        std::printf("Beltpack #%u ('%s') connected to %s:%u (local UDP :%u)\n",
                    unsigned(cfg.station_id), cfg.station_label, cfg.studio_ip,
                    unsigned(cfg.studio_port), unsigned(tel0.bound_port));
    }

    while (!g_stop.load(std::memory_order_acquire)) {
        const auto t = ic.telemetry();
        std::printf("\r[state=%d online=%u speaking=%u tx=%.1fkbps rx=%.1fkbps pkts=%llu/%llu]   ",
                    t.state, unsigned(t.online_count), unsigned(t.speaking_count), t.tx_kbps,
                    t.rx_kbps, static_cast<unsigned long long>(t.tx_packets),
                    static_cast<unsigned long long>(t.rx_packets));
        std::fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    std::printf("\nStopping...\n");
    ic.stop();
    return 0;
}
