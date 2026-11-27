#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "lanvid_intercom/intercom_types.h"

namespace lvi {

class LanAdvertiser {
public:
    LanAdvertiser() = default;
    ~LanAdvertiser();

    LanAdvertiser(const LanAdvertiser&) = delete;
    LanAdvertiser& operator=(const LanAdvertiser&) = delete;

    // Responds to LVDS_PRB probes on primary_discovery_port (5025) and optional secondary_port (5023).
    bool start(uint16_t intercom_port, const std::string& desk_name,
               uint16_t primary_discovery_port = 5025, uint16_t secondary_discovery_port = 5023,
               const std::string& bind_ip = "0.0.0.0");
    void stop();
    bool is_running() const noexcept { return running_.load(std::memory_order_acquire); }

    // Scans LAN (and loopback) for Intercom Director Desks & LanVid Studios.
    // If discovery_port == 0, scans 5025 (Intercom), 5023 (Video/Studio), and 5099 (legacy).
    static std::vector<LviDiscoveredDesk> scan_desks(int timeout_ms = 350,
                                                     uint16_t discovery_port = 0);

private:
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> running_{false};
};

}  // namespace lvi
