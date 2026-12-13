#pragma once

#include <stddef.h>
#include <stdint.h>

#include "intercom_export.h"
#include "intercom_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct LviHandle LviHandle;

/* ---- Defaults, Runtime Introspection & System Enumeration ---- */
LVI_API void lvi_config_default(LviConfig* out_cfg);
LVI_API int lvi_get_runtime_info(LviRuntimeInfo* out_info);
LVI_API int lvi_list_network_interfaces(LviNetInterface* out_list, int max_count,
                                        int include_disconnected);
LVI_API int lvi_list_audio_devices(LviAudioDevice* out_list, int max_count);
LVI_API int lvi_scan_lan_desks(int timeout_ms, uint16_t discovery_port,
                               LviDiscoveredDesk* out_desks, int max_desks);

/* ---- Config Persistence ---- */
LVI_API int lvi_load_config(const char* path, LviConfig* inout_cfg);
LVI_API int lvi_save_config(const char* path, const LviConfig* cfg);

/* ---- Lifecycle ---- */
LVI_API LviHandle* lvi_create(void);
LVI_API void lvi_destroy(LviHandle* handle);
LVI_API int lvi_start(LviHandle* handle, const LviConfig* cfg);
LVI_API void lvi_stop(LviHandle* handle);
LVI_API int lvi_is_running(LviHandle* handle);
LVI_API int lvi_get_config(LviHandle* handle, LviConfig* out_cfg);

/* ---- Master Intercom Controls (Director & Beltpack) ---- */
LVI_API void lvi_set_ptt(LviHandle* handle, int held);
LVI_API void lvi_set_latch(LviHandle* handle, int enabled);
LVI_API void lvi_set_mic_mute(LviHandle* handle, int muted);
LVI_API void lvi_set_listen_mute(LviHandle* handle, int muted);
LVI_API void lvi_set_mic_gain(LviHandle* handle, float gain);
LVI_API void lvi_set_rx_volume(LviHandle* handle, float volume);
LVI_API void lvi_set_sidetone_gain(LviHandle* handle, float gain);
LVI_API void lvi_set_noise_gate(LviHandle* handle, int enabled, float threshold_db);
LVI_API void lvi_set_director_nr(LviHandle* handle, int enabled, float intensity);
LVI_API void lvi_set_cameras_global_nr(LviHandle* handle, int enabled, float intensity);
LVI_API void lvi_apply_global_nr_to_all_channels(LviHandle* handle);
LVI_API void lvi_set_auto_ducking_db(LviHandle* handle, float ducking_db);
LVI_API void lvi_set_chime_enabled(LviHandle* handle, int enabled);
LVI_API void lvi_trigger_call_chime(LviHandle* handle);
LVI_API int lvi_set_audio_devices(LviHandle* handle, const char* mic_device_id,
                                  const char* headphones_device_id);
LVI_API void lvi_set_wifi_redundancy(LviHandle* handle, int enabled, uint32_t stagger_us);
LVI_API void lvi_set_exclusive_pgm_tally(LviHandle* handle, int enabled);

/* ---- Director Routing, Isolated Groups & Tally ---- */
LVI_API void lvi_set_all_call(LviHandle* handle, int enabled);
LVI_API void lvi_set_partyline_talk(LviHandle* handle, int group, int enabled);
LVI_API int lvi_list_groups(LviHandle* handle, LviGroupInfo* out_groups, int max_count);
LVI_API int lvi_create_group(LviHandle* handle, const char* name, uint8_t color_idx,
                             int partyline_enabled);
LVI_API int lvi_update_group(LviHandle* handle, uint8_t group_id, const char* name,
                             uint8_t color_idx, int partyline_enabled);
LVI_API int lvi_delete_group(LviHandle* handle, uint8_t group_id);
LVI_API int lvi_set_group_talk(LviHandle* handle, uint8_t group_id, int enabled);
LVI_API void lvi_set_allow_client_group_switch(LviHandle* handle, int allow);
LVI_API void lvi_set_voice_profile(LviHandle* handle, int bitrate_kbps, int frame_ms,
                                   int inband_fec, int dtx, int speech_clarity_boost);
LVI_API int lvi_set_channel_talk(LviHandle* handle, uint32_t slot, int talk_latched);
LVI_API int lvi_set_channel_momentary_talk(LviHandle* handle, uint32_t slot, int held);
LVI_API int lvi_set_channel_listen(LviHandle* handle, uint32_t slot, int listen);
LVI_API int lvi_set_channel_group(LviHandle* handle, uint32_t slot, int group);
LVI_API int lvi_set_channel_label(LviHandle* handle, uint32_t slot, const char* label);
LVI_API int lvi_set_channel_tally(LviHandle* handle, uint32_t slot, uint8_t tally_state,
                                  int rec_trigger);
LVI_API int lvi_set_channel_nr(LviHandle* handle, uint32_t slot, int enabled, float intensity,
                               int is_custom);
LVI_API int lvi_sync_channel_badge(LviHandle* handle, uint32_t slot);

/* ---- Beltpack Telemetry & Group Join ---- */
LVI_API void lvi_beltpack_update_telemetry(LviHandle* handle, uint8_t battery_pct, int8_t temp_c);
LVI_API int lvi_beltpack_join_group(LviHandle* handle, uint8_t group_id);

/* ---- Headless / Test PCM Injection & Pull (48 kHz mono float32) ---- */
LVI_API int lvi_inject_mic_pcm(LviHandle* handle, const float* samples, int frames);
LVI_API int lvi_pull_rx_pcm(LviHandle* handle, float* out_samples, int frames);

/* ---- Introspection, QR Pairing & Events ---- */
LVI_API int lvi_list_channels(LviHandle* handle, LviChannelInfo* out_channels, int max_count);
LVI_API int lvi_get_telemetry(LviHandle* handle, LviTelemetry* out_telemetry);
LVI_API int lvi_get_connection_qr_uri(LviHandle* handle, char* out_buf, size_t cap);
LVI_API void lvi_set_event_callback(LviHandle* handle, LviEventCallback cb, void* user_data);
LVI_API int lvi_poll_event(LviHandle* handle, LviEvent* out_event);

#ifdef __cplusplus
}
#endif
