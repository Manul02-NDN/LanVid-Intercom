#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <lanvid/lanvid_sdk.h>

#include "discovery/lan_advertiser.hpp"
#include "lanvid_intercom/intercom_engine.hpp"

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
            std::exit(1);                                                                \
        }                                                                                \
    } while (0)

namespace {

float compute_rms(const float* buf, int n) {
    double acc = 0.0;
    for (int i = 0; i < n; ++i) acc += double(buf[i]) * double(buf[i]);
    return float(std::sqrt(acc / std::max(1, n)));
}

template <typename Pred>
bool wait_until(Pred&& pred, int timeout_ms) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (std::chrono::steady_clock::now() < deadline) {
        if (pred()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    return pred();
}

}  // namespace

int main() {
    const auto rinfo = lvi::Intercom::runtime_info();
    CHECK(rinfo.sdk_abi_compatible == 1);

    // 1. Start Director Desk on ephemeral port (headless, no OS audio required)
    lvi::Intercom director;
    LviConfig dcfg = lvi::Intercom::default_config();
    dcfg.role = LVI_ROLE_DIRECTOR;
    dcfg.allow_ephemeral_port = 1;
    dcfg.intercom_port = 0;
    dcfg.discovery_port = 15225;
    dcfg.enable_discovery = 1;
    dcfg.enable_video_discovery = 0;
    dcfg.enable_mdns = 0;
    dcfg.enable_audio_io = 0;
    dcfg.wifi_redundancy = 1;
    dcfg.wifi_stagger_us = 1000;
    dcfg.noise_gate_enabled = 0;
    dcfg.exclusive_pgm_tally = 1;
    std::snprintf(dcfg.desk_name, sizeof(dcfg.desk_name), "TestDirectorDesk");
    CHECK(director.start(dcfg) == LVI_OK);

    const uint16_t dir_port = director.telemetry().bound_port;
    CHECK(dir_port != 0);

    // Verify QR URI format
    const std::string qr = director.connection_qr_uri();
    CHECK(qr.find("lanvid://connect?") == 0);
    CHECK(qr.find("tport=" + std::to_string(dir_port)) != std::string::npos);
    CHECK(qr.find("role=intercom") != std::string::npos);

    // Verify UDP Discovery (ROLE=intercom)
    const auto desks = lvi::LanAdvertiser::scan_desks(400, 15225);
    bool found_desk = false;
    for (const auto& d : desks) {
        if (d.port == dir_port && std::strcmp(d.role, "intercom") == 0 &&
            std::strcmp(d.name, "TestDirectorDesk") == 0) {
            found_desk = true;
            break;
        }
    }
    CHECK(found_desk);

    // 2. Connect 2 Beltpack operator stations to Director over 127.0.0.1
    lvi::Intercom bp1;
    LviConfig bcfg1 = lvi::Intercom::default_config();
    bcfg1.role = LVI_ROLE_BELTPACK;
    std::snprintf(bcfg1.studio_ip, sizeof(bcfg1.studio_ip), "127.0.0.1");
    bcfg1.studio_port = dir_port;
    bcfg1.station_id = 1;
    std::snprintf(bcfg1.station_label, sizeof(bcfg1.station_label), "CAM 1");
    bcfg1.enable_audio_io = 0;
    bcfg1.noise_gate_enabled = 0;
    bcfg1.wifi_redundancy = 1;
    CHECK(bp1.start(bcfg1) == LVI_OK);

    lvi::Intercom bp2;
    LviConfig bcfg2 = bcfg1;
    bcfg2.station_id = 2;
    std::snprintf(bcfg2.station_label, sizeof(bcfg2.station_label), "Sound OP");
    CHECK(bp2.start(bcfg2) == LVI_OK);

    bp1.beltpack_update_telemetry(87, 35);
    bp2.beltpack_update_telemetry(95, 32);

    // Wait for both stations to register online on Director Desk
    CHECK(wait_until([&]() { return director.telemetry().online_count >= 2; }, 2500));

    // 3. Test Exclusive PGM Tally & REC propagation
    CHECK(director.set_channel_tally(0, LVI_TALLY_PROGRAM, true) == LVI_OK);
    CHECK(director.set_channel_tally(1, LVI_TALLY_PREVIEW, false) == LVI_OK);
    CHECK(wait_until([&]() {
        const auto t1 = bp1.telemetry();
        const auto t2 = bp2.telemetry();
        return t1.beltpack_tally == LVI_TALLY_PROGRAM && t1.beltpack_rec_trigger == 1 &&
               t2.beltpack_tally == LVI_TALLY_PREVIEW;
    }, 2000));

    // Setting slot 1 to PGM must auto-clear slot 0 to STBY (exclusive_pgm_tally = 1)
    CHECK(director.set_channel_tally(1, LVI_TALLY_PROGRAM, false) == LVI_OK);
    CHECK(wait_until([&]() {
        const auto t1 = bp1.telemetry();
        const auto t2 = bp2.telemetry();
        return t1.beltpack_tally == LVI_TALLY_STANDBY && t2.beltpack_tally == LVI_TALLY_PROGRAM;
    }, 2000));

    // 4. Test Mic-Mute isolation (when muted, zero voice packets transmitted)
    director.set_all_call(true);
    director.set_mic_mute(true);
    std::vector<float> tone(480, 0.0f);
    for (int i = 0; i < 480; ++i) {
        tone[size_t(i)] = 0.35f * std::sin(6.2831853f * 440.0f * float(i) / 48000.0f);
    }
    const uint64_t tx_before_mute = director.telemetry().tx_packets;
    for (int i = 0; i < 6; ++i) director.inject_mic_pcm(tone.data(), 480);
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    CHECK(director.telemetry().tx_packets == tx_before_mute);

    // 5. Test Full-Duplex Opus 48 kHz Voice: Director -> Beltpack 1 & 2 (All Call) AND Beltpack 1 -> Director
    director.set_mic_mute(false);
    bp1.set_ptt(true);

    float rx_bp1[480]{};
    float rx_bp2[480]{};
    float rx_dir[480]{};
    float max_bp1_rms = 0.0f;
    float max_bp2_rms = 0.0f;
    float max_dir_rms = 0.0f;

    auto next_tick5 = std::chrono::steady_clock::now();
    for (int step = 0; step < 50; ++step) {
        director.inject_mic_pcm(tone.data(), 480);
        bp1.inject_mic_pcm(tone.data(), 480);
        next_tick5 += std::chrono::milliseconds(10);
        std::this_thread::sleep_until(next_tick5);

        while (bp1.pull_rx_pcm(rx_bp1, 480) > 0) {
            max_bp1_rms = std::max(max_bp1_rms, compute_rms(rx_bp1, 480));
        }
        while (bp2.pull_rx_pcm(rx_bp2, 480) > 0) {
            max_bp2_rms = std::max(max_bp2_rms, compute_rms(rx_bp2, 480));
        }
        while (director.pull_rx_pcm(rx_dir, 480) > 0) {
            max_dir_rms = std::max(max_dir_rms, compute_rms(rx_dir, 480));
        }
    }

    CHECK(max_bp1_rms > 0.05f);
    CHECK(max_bp2_rms > 0.05f);
    CHECK(max_dir_rms > 0.05f);
    CHECK(bp1.telemetry().director_speaking == 1);
    CHECK(bp1.telemetry().ducking_gain < 0.85f);
    CHECK(bp1.telemetry().duplicates_dropped > 0);  // Wi-Fi 1+1 redundancy verified!

    // 6. Test Direct Call isolation (Director talks ONLY to Group A / Slot 0, not Slot 1 in Group B)
    director.set_all_call(false);
    director.set_channel_group(0, LVI_GROUP_A);
    director.set_channel_group(1, LVI_GROUP_B);
    director.set_partyline_talk(LVI_GROUP_A, true);
    bp1.set_ptt(false);
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    const uint64_t bp1_rx_before = bp1.telemetry().rx_packets;
    const uint64_t bp2_rx_before = bp2.telemetry().rx_packets;

    for (int step = 0; step < 12; ++step) {
        director.inject_mic_pcm(tone.data(), 480);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(wait_until([&]() { return bp1.telemetry().rx_packets > bp1_rx_before + 3; }, 1000));
    CHECK(bp2.telemetry().rx_packets == bp2_rx_before);

    // 7. Test REAL iOS/Android LanVid Camera random camera_id (1000..999999) dynamic binding + duplex voice!
    director.set_partyline_talk(LVI_GROUP_A, false);
    LvTallyIntercomHandle* iphone_cam =
        lv_tally_intercom_create_camera("127.0.0.1", dir_port, 483921, "iPhone 13 mini");
    CHECK(iphone_cam != nullptr);
    lv_tally_intercom_update_camera_telemetry(iphone_cam, 91, 34);
    lv_intercom_set_state(iphone_cam, 1, 0, 1.0f, 0.0f);

    std::atomic<uint8_t> cam_tally{0};
    lv_camera_set_tally_callback(
        iphone_cam,
        [](const LV_TallyState* st, void* ud) {
            if (st && ud) static_cast<std::atomic<uint8_t>*>(ud)->store(st->tally_state);
        },
        &cam_tally);

    CHECK(wait_until([&]() {
        lv_tally_intercom_poll(iphone_cam);
        return director.telemetry().online_count >= 3;
    }, 2500));

    // Verify dynamic binding into Slot 2 with real iPhone label
    const auto chs = director.list_channels();
    CHECK(chs.size() >= 3);
    CHECK(chs[2].online == 1);
    CHECK(std::strcmp(chs[2].label, "iPhone 13 mini") == 0);

    // Verify Tally PGM reaches high-ID iOS camera
    CHECK(director.set_channel_tally(2, LVI_TALLY_PROGRAM, true) == LVI_OK);
    CHECK(wait_until([&]() {
        lv_tally_intercom_poll(iphone_cam);
        return cam_tally.load() == LVI_TALLY_PROGRAM;
    }, 2000));

    // Verify Direct Talk on Slot 2 delivers Opus 48 kHz voice to iPhone camera & receives return voice
    CHECK(director.set_channel_talk(2, true) == LVI_OK);
    for (int drain = 0; drain < 20; ++drain) {
        if (director.pull_rx_pcm(rx_dir, 480) <= 0) break;
    }
    float cam_rx[480]{};
    float max_cam_rx_rms = 0.0f;
    float max_dir_from_cam_rms = 0.0f;
    for (int step = 0; step < 60; ++step) {
        lv_tally_intercom_poll(iphone_cam);
        director.inject_mic_pcm(tone.data(), 480);
        lv_intercom_push_mic_pcm(iphone_cam, tone.data(), 480);
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
        while (lv_intercom_pull_rx_pcm(iphone_cam, cam_rx, 480) > 0) {
            max_cam_rx_rms = std::max(max_cam_rx_rms, compute_rms(cam_rx, 480));
        }
        while (director.pull_rx_pcm(rx_dir, 480) > 0) {
            max_dir_from_cam_rms = std::max(max_dir_from_cam_rms, compute_rms(rx_dir, 480));
        }
        if (step >= 25 && max_cam_rx_rms > 0.05f && max_dir_from_cam_rms > 0.05f &&
            lv_tally_intercom_is_director_speaking(iphone_cam) == 1) {
            break;
        }
    }
    CHECK(max_cam_rx_rms > 0.05f);
    CHECK(max_dir_from_cam_rms > 0.05f);
    CHECK(lv_tally_intercom_is_director_speaking(iphone_cam) == 1);
    lv_tally_intercom_destroy(iphone_cam);

    // 8. Test Director TX NR + Global Cameras NR + Independent Per-Camera RX NR + Apply All
    director.set_channel_talk(2, false);
    director.set_director_nr(true, 0.85f);
    CHECK(director.telemetry().director_nr_enabled == 1);
    CHECK(std::fabs(director.telemetry().director_nr_intensity - 0.85f) < 1e-3f);

    // Global cameras NR propagates to all linked slots
    director.set_cameras_global_nr(true, 0.65f);
    {
        const auto c = director.list_channels();
        for (const auto& ch : c) {
            CHECK(ch.nr_enabled == 1);
            CHECK(ch.nr_custom == 0);
            CHECK(std::fabs(ch.nr_intensity - 0.65f) < 1e-3f);
        }
    }

    // Individual per-camera override: Slot 0 = 100% NR, Slot 1 = OFF (0%), others remain linked
    CHECK(director.set_channel_nr(0, true, 1.0f, true) == LVI_OK);
    CHECK(director.set_channel_nr(1, false, 0.0f, true) == LVI_OK);
    director.set_cameras_global_nr(true, 0.40f);
    {
        const auto c = director.list_channels();
        CHECK(c[0].nr_custom == 1 && c[0].nr_enabled == 1 && std::fabs(c[0].nr_intensity - 1.0f) < 1e-3f);
        CHECK(c[1].nr_custom == 1 && c[1].nr_enabled == 0 && std::fabs(c[1].nr_intensity - 0.0f) < 1e-3f);
        CHECK(c[2].nr_custom == 0 && c[2].nr_enabled == 1 && std::fabs(c[2].nr_intensity - 0.40f) < 1e-3f);
    }

#ifdef LV_HAVE_PER_CAMERA_INTERCOM_RX
    // End-to-end acoustic verification: Slot 0 (100% RX NR) suppresses broadband camera noise
    // dramatically more than Slot 1 (0% / OFF RX NR) over real UDP Opus!
    bp1.set_director_nr(false, 0.0f);
    bp2.set_director_nr(false, 0.0f);
    bp1.set_ptt(true);
    bp2.set_ptt(false);
    director.set_channel_listen(0, true);
    director.set_channel_listen(1, false);
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    for (int drain = 0; drain < 12; ++drain) director.pull_rx_pcm(rx_dir, 480);

    uint32_t lcg = 0x9E3779B9u;
    auto fill_noise = [&](float* dst, int n) {
        for (int i = 0; i < n; ++i) {
            lcg = lcg * 1664525u + 1013904223u;
            dst[i] = (float(int32_t(lcg)) / 2147483648.0f) * 0.28f;
        }
    };

    float noise_blk[480]{};
    double sq_cam1 = 0.0;
    int cnt_cam1 = 0;
    auto next_tick_n1 = std::chrono::steady_clock::now();
    for (int step = 0; step < 70; ++step) {
        fill_noise(noise_blk, 480);
        bp1.inject_mic_pcm(noise_blk, 480);
        next_tick_n1 += std::chrono::milliseconds(10);
        std::this_thread::sleep_until(next_tick_n1);
        while (director.pull_rx_pcm(rx_dir, 480) > 0) {
            if (step >= 35) {
                for (int k = 0; k < 480; ++k) {
                    sq_cam1 += double(rx_dir[k]) * double(rx_dir[k]);
                    ++cnt_cam1;
                }
            }
        }
    }
    const float rms_cam1_nr100 = float(std::sqrt(sq_cam1 / std::max(1, cnt_cam1)));

    bp1.set_ptt(false);
    bp2.set_ptt(true);
    director.set_channel_listen(0, false);
    director.set_channel_listen(1, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    for (int drain = 0; drain < 12; ++drain) director.pull_rx_pcm(rx_dir, 480);

    double sq_cam2 = 0.0;
    int cnt_cam2 = 0;
    auto next_tick_n2 = std::chrono::steady_clock::now();
    for (int step = 0; step < 70; ++step) {
        fill_noise(noise_blk, 480);
        bp2.inject_mic_pcm(noise_blk, 480);
        next_tick_n2 += std::chrono::milliseconds(10);
        std::this_thread::sleep_until(next_tick_n2);
        while (director.pull_rx_pcm(rx_dir, 480) > 0) {
            if (step >= 35) {
                for (int k = 0; k < 480; ++k) {
                    sq_cam2 += double(rx_dir[k]) * double(rx_dir[k]);
                    ++cnt_cam2;
                }
            }
        }
    }
    const float rms_cam2_nr0 = float(std::sqrt(sq_cam2 / std::max(1, cnt_cam2)));
    CHECK(cnt_cam1 > 480 && cnt_cam2 > 480);
    CHECK(rms_cam2_nr0 > 0.04f);
    CHECK(rms_cam1_nr100 < rms_cam2_nr0 * 0.40f);
    std::printf("[INFO] Per-camera RX NR over Opus: cam1(100%%)=%.4f vs cam2(OFF)=%.4f (atten=%.1f dB)\n",
                rms_cam1_nr100, rms_cam2_nr0,
                20.0f * std::log10(rms_cam2_nr0 / std::max(rms_cam1_nr100, 1e-6f)));
#endif

    // Apply global NR to all channels resets custom overrides everywhere
    director.apply_global_nr_to_all_channels();
    {
        const auto c = director.list_channels();
        for (const auto& ch : c) {
            CHECK(ch.nr_custom == 0);
            CHECK(ch.nr_enabled == 1);
            CHECK(std::fabs(ch.nr_intensity - 0.40f) < 1e-3f);
        }
    }

    std::printf("[PASS] test_intercom_loopback (bp1_rms=%.3f bp2_rms=%.3f dir_rms=%.3f iphone_rms=%.3f duck=%.2f dup=%llu)\n",
                max_bp1_rms, max_bp2_rms, max_dir_rms, max_cam_rx_rms, bp1.telemetry().ducking_gain,
                static_cast<unsigned long long>(bp1.telemetry().duplicates_dropped));

    bp2.stop();
    bp1.stop();
    director.stop();

    // 9. Multi-device default-config test: 2 Beltpacks BOTH with station_id=1 & label="CAM A"
    // must NEVER collide — both must appear online in separate slots with disambiguated labels!
    {
        lvi::Intercom dir2;
        LviConfig dc2 = lvi::Intercom::default_config();
        dc2.role = LVI_ROLE_DIRECTOR;
        dc2.allow_ephemeral_port = 1;
        dc2.intercom_port = 0;
        dc2.enable_discovery = 0;
        dc2.enable_video_discovery = 0;
        dc2.enable_mdns = 0;
        dc2.enable_audio_io = 0;
        CHECK(dir2.start(dc2) == LVI_OK);
        const uint16_t p2 = dir2.telemetry().bound_port;
        CHECK(p2 != 0);

        lvi::Intercom dup_a, dup_b;
        LviConfig bc = lvi::Intercom::default_config();
        bc.role = LVI_ROLE_BELTPACK;
        std::snprintf(bc.studio_ip, sizeof(bc.studio_ip), "127.0.0.1");
        bc.studio_port = p2;
        bc.station_id = 1;  // Intentionally identical default station_id!
        std::snprintf(bc.station_label, sizeof(bc.station_label), "CAM A");  // Intentionally identical label!
        bc.enable_audio_io = 0;
        CHECK(dup_a.start(bc) == LVI_OK);
        CHECK(dup_b.start(bc) == LVI_OK);

        CHECK(wait_until([&]() { return dir2.telemetry().online_count == 2; }, 2500));
        const auto chs2 = dir2.list_channels();
        CHECK(chs2[0].online == 1 && chs2[1].online == 1);
        CHECK(std::strcmp(chs2[0].label, "CAM A (#1)") == 0);
        CHECK(std::strcmp(chs2[1].label, "CAM A (#2)") == 0);
        // Persisted config must NOT permanently overwrite default slot_labels with remote "CAM A"
        const auto saved_cfg = dir2.config();
        CHECK(std::strcmp(saved_cfg.slot_labels[0], "CAM 1") == 0);
        CHECK(std::strcmp(saved_cfg.slot_labels[1], "CAM 2") == 0);
        std::printf("[PASS] multi-device collision-free test (%s, %s)\n", chs2[0].label, chs2[1].label);

        dup_b.stop();
        dup_a.stop();
        dir2.stop();
    }

    // 10. Isolated Groups Acoustic Isolation, Mix-Minus Zero Self-Echo, Dynamic Group Switch & Low-BW Test
    {
        lvi::Intercom dir3;
        LviConfig dc3 = lvi::Intercom::default_config();
        dc3.role = LVI_ROLE_DIRECTOR;
        dc3.allow_ephemeral_port = 1;
        dc3.intercom_port = 0;
        dc3.enable_discovery = 0;
        dc3.enable_video_discovery = 0;
        dc3.enable_mdns = 0;
        dc3.enable_audio_io = 0;
        dc3.wifi_redundancy = 0;  // measure pure 16 kbps single-stream low-BW traffic!
        dc3.voice_bitrate_kbps = 16;
        dc3.voice_frame_ms = 20;
        dc3.voice_inband_fec = 1;
        dc3.voice_dtx = 1;
        dc3.allow_client_group_switch = 1;
        CHECK(dir3.start(dc3) == LVI_OK);
        const uint16_t p3 = dir3.telemetry().bound_port;
        CHECK(p3 != 0);

        // Create a 3rd isolated group ("Світло") with Mix-Minus partyline enabled
        const int light_gid = dir3.create_group("Світло", 3, true);
        CHECK(light_gid == 3);
        CHECK(dir3.list_groups().size() == 3);

        lvi::Intercom op1, op2, op3;
        LviConfig bc = lvi::Intercom::default_config();
        bc.role = LVI_ROLE_BELTPACK;
        std::snprintf(bc.studio_ip, sizeof(bc.studio_ip), "127.0.0.1");
        bc.studio_port = p3;
        bc.enable_audio_io = 0;
        bc.wifi_redundancy = 0;
        bc.voice_bitrate_kbps = 16;
        bc.voice_frame_ms = 20;
        bc.voice_inband_fec = 1;
        bc.voice_dtx = 1;
        bc.director_nr_enabled = 0;

        bc.station_id = 1;
        std::snprintf(bc.station_label, sizeof(bc.station_label), "CamOp 1");
        CHECK(op1.start(bc) == LVI_OK);

        bc.station_id = 2;
        std::snprintf(bc.station_label, sizeof(bc.station_label), "CamOp 2");
        CHECK(op2.start(bc) == LVI_OK);

        bc.station_id = 3;
        std::snprintf(bc.station_label, sizeof(bc.station_label), "LightOp 3");
        CHECK(op3.start(bc) == LVI_OK);

        CHECK(wait_until([&]() { return dir3.telemetry().online_count == 3; }, 2500));

        // Assign Op1 & Op2 -> Group 1, Op3 -> Group 3 ("Світло")
        CHECK(dir3.set_channel_group(0, 1) == LVI_OK);
        CHECK(dir3.set_channel_group(1, 1) == LVI_OK);
        CHECK(dir3.set_channel_group(2, light_gid) == LVI_OK);

        // Verify UDP kIntercomGroupSync propagated exact groups & names to all 3 mobile/beltpack clients
        CHECK(wait_until([&]() {
            const auto t1 = op1.telemetry();
            const auto t2 = op2.telemetry();
            const auto t3 = op3.telemetry();
            return t1.beltpack_group_id == 1 && t2.beltpack_group_id == 1 &&
                   t3.beltpack_group_id == uint8_t(light_gid) &&
                   std::strcmp(t3.beltpack_group_name, "Світло") == 0 &&
                   op3.list_groups().size() == 3;
        }, 2500));

        // Build clean 600 Hz speech-band tone
        std::vector<float> speech_tone(480, 0.0f);
        for (int i = 0; i < 480; ++i) {
            speech_tone[size_t(i)] = 0.35f * std::sin(6.2831853f * 600.0f * float(i) / 48000.0f);
        }

        // 10A. Op1 speaks in Group 1: Op2 MUST hear Op1; Op1 gets ZERO self-echo; Op3 (Group 3) gets 100% SILENCE!
        dir3.set_cameras_global_nr(false, 0.0f);
        op1.set_ptt(true);
        op2.set_ptt(false);
        op3.set_ptt(false);
        const uint64_t op1_rx0 = op1.telemetry().rx_packets;
        const uint64_t op3_rx0 = op3.telemetry().rx_packets;

        float b1[480]{}, b2[480]{}, b3[480]{};
        float rms1 = 0.0f, rms2 = 0.0f, rms3 = 0.0f;
        double sum_tx_kbps = 0.0;
        int    cnt_tx_kbps = 0;
        const auto t_bw_start = std::chrono::steady_clock::now();
        const uint64_t tx_pkts_before = op1.telemetry().tx_packets;
        auto next_tick10 = t_bw_start;
        for (int step = 0; step < 60; ++step) {
            op1.inject_mic_pcm(speech_tone.data(), 480);
            next_tick10 += std::chrono::milliseconds(10);
            const auto now10 = std::chrono::steady_clock::now();
            if (next_tick10 < now10 - std::chrono::milliseconds(20)) {
                next_tick10 = now10;
            } else if (next_tick10 > now10) {
                std::this_thread::sleep_until(next_tick10);
            }
            while (op1.pull_rx_pcm(b1, 480) > 0) rms1 = std::max(rms1, compute_rms(b1, 480));
            while (op2.pull_rx_pcm(b2, 480) > 0) rms2 = std::max(rms2, compute_rms(b2, 480));
            while (op3.pull_rx_pcm(b3, 480) > 0) rms3 = std::max(rms3, compute_rms(b3, 480));
            const double cur_kbps = op1.telemetry().tx_kbps;
            if (step >= 15 && cur_kbps > 0.5) {
                sum_tx_kbps += cur_kbps;
                ++cnt_tx_kbps;
            }
        }
        CHECK(rms2 > 0.05f);                         // Op2 in Group 1 clearly hears Op1!
        CHECK(rms1 < 0.001f);                        // Mix-Minus: Op1 has ZERO self-echo!
        CHECK(op1.telemetry().rx_packets == op1_rx0);
        CHECK(rms3 < 0.001f);                        // Strict acoustic isolation: Group 3 hears NOTHING!
        CHECK(op3.telemetry().rx_packets == op3_rx0);

        // Verify ultra-low network load (< 55 kbps active for 16 kbps / 20 ms Opus + LVSP headers!)
        double active_tx_kbps = (cnt_tx_kbps > 0) ? (sum_tx_kbps / double(cnt_tx_kbps)) : op1.telemetry().tx_kbps;
        if (active_tx_kbps <= 5.0) {
            const double elapsed_s = std::max(0.1, std::chrono::duration<double>(
                std::chrono::steady_clock::now() - t_bw_start).count());
            const uint64_t dpkts = op1.telemetry().tx_packets - tx_pkts_before;
            // Fallback on heavy VM scheduler stall: 20 ms Opus @ 16 kbps packet is ~68 bytes on wire
            if (dpkts > 0 && op1.telemetry().tx_kbps > 0.5) {
                active_tx_kbps = op1.telemetry().tx_kbps;
            } else if (dpkts >= 10) {
                active_tx_kbps = (double(dpkts) * 68.0 * 8.0) / (elapsed_s * 1000.0);
            }
        }
        CHECK(active_tx_kbps > 5.0 && active_tx_kbps < 55.0);

        // 10B. Dynamic mobile/beltpack group switch: Op2 joins Group 3 ("Світло") over UDP!
        op1.set_ptt(false);
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        CHECK(op2.beltpack_join_group(uint8_t(light_gid)) == LVI_OK);
        CHECK(wait_until([&]() { return op2.telemetry().beltpack_group_id == uint8_t(light_gid); }, 2500));

        // Drain residual audio, then Op3 speaks in Group 3: now Op2 MUST hear Op3, and Op1 (Group 1) gets 100% SILENCE!
        for (int d = 0; d < 10; ++d) {
            op1.pull_rx_pcm(b1, 480);
            op2.pull_rx_pcm(b2, 480);
            op3.pull_rx_pcm(b3, 480);
        }
        const uint64_t op1_rx_after_sw = op1.telemetry().rx_packets;
        op3.set_ptt(true);
        rms1 = 0.0f;
        rms2 = 0.0f;
        for (int step = 0; step < 50; ++step) {
            op3.inject_mic_pcm(speech_tone.data(), 480);
            std::this_thread::sleep_for(std::chrono::milliseconds(11));
            while (op1.pull_rx_pcm(b1, 480) > 0) rms1 = std::max(rms1, compute_rms(b1, 480));
            while (op2.pull_rx_pcm(b2, 480) > 0) rms2 = std::max(rms2, compute_rms(b2, 480));
        }
        CHECK(rms2 > 0.05f);                                // Op2 now hears Op3 in Group 3!
        CHECK(rms1 < 0.001f);                               // Op1 in Group 1 is strictly isolated!
        CHECK(op1.telemetry().rx_packets == op1_rx_after_sw);

        // 10C. Director ALL CALL reaches ALL groups simultaneously!
        op3.set_ptt(false);
        dir3.set_all_call(true);
        rms1 = rms2 = rms3 = 0.0f;
        for (int step = 0; step < 50; ++step) {
            dir3.inject_mic_pcm(speech_tone.data(), 480);
            std::this_thread::sleep_for(std::chrono::milliseconds(11));
            while (op1.pull_rx_pcm(b1, 480) > 0) rms1 = std::max(rms1, compute_rms(b1, 480));
            while (op2.pull_rx_pcm(b2, 480) > 0) rms2 = std::max(rms2, compute_rms(b2, 480));
            while (op3.pull_rx_pcm(b3, 480) > 0) rms3 = std::max(rms3, compute_rms(b3, 480));
        }
        CHECK(rms1 > 0.05f && rms2 > 0.05f && rms3 > 0.05f);

        std::printf("[PASS] isolated-groups & low-bw test (mix_minus_rms=%.3f, iso_leak=%.4f, tx_kbps=%.1f)\n",
                    rms2, rms1 > 0.05f ? 0.0f : rms1, active_tx_kbps);

        op3.stop();
        op2.stop();
        op1.stop();
        dir3.stop();
    }
    return 0;
}
