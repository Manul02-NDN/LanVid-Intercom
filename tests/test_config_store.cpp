#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

#include "config/config_store.hpp"
#include "core/intercom_engine.hpp"

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
            std::exit(1);                                                                \
        }                                                                                \
    } while (0)

int main() {
    LviConfig orig{};
    lvi::IntercomEngine::default_config(orig);
    orig.role = LVI_ROLE_BELTPACK;
    std::snprintf(orig.desk_name, sizeof(orig.desk_name), "Studio A \"Main\"");
    std::snprintf(orig.bind_ip, sizeof(orig.bind_ip), "192.168.10.20");
    orig.intercom_port = 5024;
    orig.discovery_port = 5025;
    std::snprintf(orig.studio_ip, sizeof(orig.studio_ip), "192.168.10.5");
    orig.studio_port = 5022;
    orig.station_id = 4;
    std::snprintf(orig.station_label, sizeof(orig.station_label), "Sound Desk");
    orig.wifi_redundancy = 1;
    orig.wifi_stagger_us = 2250;
    orig.mic_gain = 1.35f;
    orig.rx_volume = 0.85f;
    orig.sidetone_gain = 0.25f;
    orig.auto_ducking_db = -15.0f;
    orig.noise_gate_enabled = 1;
    orig.noise_gate_db = -38.0f;
    orig.director_nr_enabled = 1;
    orig.director_nr_intensity = 0.72f;
    orig.cameras_nr_enabled = 1;
    orig.cameras_nr_intensity = 0.45f;
    orig.voice_bitrate_kbps = 12;
    orig.voice_frame_ms = 20;
    orig.voice_inband_fec = 1;
    orig.voice_dtx = 1;
    orig.speech_clarity_boost = 1;
    orig.allow_client_group_switch = 0;
    orig.group_count = 3;
    orig.groups[0].id = 1;
    orig.groups[0].color_idx = 2;
    orig.groups[0].partyline_enabled = 1;
    orig.groups[0].isolated = 1;
    std::snprintf(orig.groups[0].name, sizeof(orig.groups[0].name), "Камери");
    orig.groups[1].id = 2;
    orig.groups[1].color_idx = 3;
    orig.groups[1].partyline_enabled = 1;
    orig.groups[1].isolated = 1;
    std::snprintf(orig.groups[1].name, sizeof(orig.groups[1].name), "Світло");
    orig.groups[2].id = 4;
    orig.groups[2].color_idx = 1;
    orig.groups[2].partyline_enabled = 0;
    orig.groups[2].isolated = 1;
    std::snprintf(orig.groups[2].name, sizeof(orig.groups[2].name), "Звук");
    std::snprintf(orig.slot_labels[0], sizeof(orig.slot_labels[0]), "CAM 1 Wide");
    std::snprintf(orig.slot_labels[2], sizeof(orig.slot_labels[2]), "Lighting");
    orig.slot_groups[0] = 1;
    orig.slot_groups[2] = 4;
    orig.slot_nr_enabled[1] = 1;
    orig.slot_nr_intensity[1] = 0.90f;
    orig.slot_nr_custom[1] = 1;
    orig.slot_nr_enabled[3] = 0;
    orig.slot_nr_intensity[3] = 0.15f;
    orig.slot_nr_custom[3] = 1;

    const std::string json = lvi::ConfigStore::serialize_json(orig);
    LviConfig parsed{};
    lvi::IntercomEngine::default_config(parsed);
    CHECK(lvi::ConfigStore::deserialize_json(json, parsed));

    CHECK(parsed.role == orig.role);
    CHECK(std::strcmp(parsed.desk_name, orig.desk_name) == 0);
    CHECK(std::strcmp(parsed.bind_ip, orig.bind_ip) == 0);
    CHECK(parsed.intercom_port == orig.intercom_port);
    CHECK(std::strcmp(parsed.studio_ip, orig.studio_ip) == 0);
    CHECK(parsed.studio_port == orig.studio_port);
    CHECK(parsed.station_id == orig.station_id);
    CHECK(std::strcmp(parsed.station_label, orig.station_label) == 0);
    CHECK(parsed.wifi_redundancy == orig.wifi_redundancy);
    CHECK(parsed.wifi_stagger_us == orig.wifi_stagger_us);
    CHECK(std::fabs(parsed.mic_gain - orig.mic_gain) < 1e-3f);
    CHECK(std::fabs(parsed.rx_volume - orig.rx_volume) < 1e-3f);
    CHECK(std::fabs(parsed.sidetone_gain - orig.sidetone_gain) < 1e-3f);
    CHECK(std::fabs(parsed.noise_gate_db - orig.noise_gate_db) < 1e-3f);
    CHECK(std::strcmp(parsed.slot_labels[0], "CAM 1 Wide") == 0);
    CHECK(std::strcmp(parsed.slot_labels[2], "Lighting") == 0);
    CHECK(parsed.slot_groups[0] == 1);
    CHECK(parsed.slot_groups[2] == 4);
    CHECK(parsed.voice_bitrate_kbps == 12);
    CHECK(parsed.voice_frame_ms == 20);
    CHECK(parsed.voice_inband_fec == 1);
    CHECK(parsed.voice_dtx == 1);
    CHECK(parsed.speech_clarity_boost == 1);
    CHECK(parsed.allow_client_group_switch == 0);
    CHECK(parsed.group_count == 3);
    CHECK(parsed.groups[0].id == 1 && std::strcmp(parsed.groups[0].name, "Камери") == 0);
    CHECK(parsed.groups[1].id == 2 && std::strcmp(parsed.groups[1].name, "Світло") == 0);
    CHECK(parsed.groups[2].id == 4 && parsed.groups[2].partyline_enabled == 0 &&
          std::strcmp(parsed.groups[2].name, "Звук") == 0);
    CHECK(parsed.director_nr_enabled == 1);
    CHECK(std::fabs(parsed.director_nr_intensity - 0.72f) < 1e-3f);
    CHECK(parsed.cameras_nr_enabled == 1);
    CHECK(std::fabs(parsed.cameras_nr_intensity - 0.45f) < 1e-3f);
    CHECK(parsed.slot_nr_custom[1] == 1);
    CHECK(parsed.slot_nr_enabled[1] == 1);
    CHECK(std::fabs(parsed.slot_nr_intensity[1] - 0.90f) < 1e-3f);
    CHECK(parsed.slot_nr_custom[3] == 1);
    CHECK(parsed.slot_nr_enabled[3] == 0);
    CHECK(std::fabs(parsed.slot_nr_intensity[3] - 0.15f) < 1e-3f);
    CHECK(parsed.slot_nr_custom[0] == 0);

    // Atomic disk save/load round-trip
    namespace fs = std::filesystem;
    const fs::path tmp_path = fs::temp_directory_path() / "lanvid_intercom_test_cfg.json";
    std::error_code ec;
    fs::remove(tmp_path, ec);

    CHECK(lvi::ConfigStore::save(tmp_path.string(), orig));
    LviConfig loaded{};
    lvi::IntercomEngine::default_config(loaded);
    CHECK(lvi::ConfigStore::load(tmp_path.string(), loaded));
    CHECK(std::strcmp(loaded.desk_name, orig.desk_name) == 0);
    CHECK(loaded.intercom_port == 5024);
    CHECK(std::fabs(loaded.director_nr_intensity - 0.72f) < 1e-3f);
    CHECK(std::fabs(loaded.cameras_nr_intensity - 0.45f) < 1e-3f);
    CHECK(loaded.slot_nr_custom[1] == 1);
    CHECK(std::fabs(loaded.slot_nr_intensity[1] - 0.90f) < 1e-3f);
    fs::remove(tmp_path, ec);

    std::printf("[PASS] test_config_store\n");
    return 0;
}
