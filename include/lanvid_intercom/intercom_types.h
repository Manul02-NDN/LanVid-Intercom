#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LVI_VERSION_MAJOR 3
#define LVI_VERSION_MINOR 1
#define LVI_VERSION_PATCH 0
#define LVI_VERSION_STRING "3.1.0"

#define LVI_MAX_CHANNELS 16
#define LVI_MAX_GROUPS 8

typedef enum LviErrorCode {
    LVI_OK = 0,
    LVI_ERR_INVALID_ARG = -1,
    LVI_ERR_NOT_RUNNING = -2,
    LVI_ERR_ALREADY_RUNNING = -3,
    LVI_ERR_SDK_INIT = -4,
    LVI_ERR_SDK_ABI = -5,
    LVI_ERR_SOCKET = -6,
    LVI_ERR_AUDIO = -7,
    LVI_ERR_CONFIG_IO = -8,
    LVI_ERR_INTERNAL = -99,
} LviErrorCode;

typedef enum LviRole {
    LVI_ROLE_DIRECTOR = 0,  /* Studio Director Intercom Server (up to 16 operators/cameras) */
    LVI_ROLE_BELTPACK = 1,  /* Operator Beltpack Client connecting to a Director / Studio Desk */
} LviRole;

typedef enum LviState {
    LVI_STATE_STOPPED = 0,
    LVI_STATE_STARTING = 1,
    LVI_STATE_LISTENING = 2,
    LVI_STATE_CONNECTED = 3,
    LVI_STATE_ERROR = 4,
} LviState;

typedef enum LviTallyState {
    LVI_TALLY_STANDBY = 0,
    LVI_TALLY_PREVIEW = 1,  /* Green (PVW) */
    LVI_TALLY_PROGRAM = 2,  /* Red (PGM / ON AIR) */
} LviTallyState;

typedef enum LviPartylineGroup {
    LVI_GROUP_NONE = 0,
    LVI_GROUP_A = 1,
    LVI_GROUP_B = 2,
} LviPartylineGroup;

typedef struct LviGroupInfo {
    uint8_t id;                /* 1..LVI_MAX_GROUPS (0 = unused) */
    uint8_t color_idx;         /* 0..7 Studio accent palette index */
    uint8_t partyline_enabled; /* 1 = members in this group hear each other (Mix-Minus, zero self-echo) */
    uint8_t isolated;          /* 1 = strictly acoustically isolated from all other groups */
    uint8_t talk_active;       /* 1 = Director is currently talking to this group */
    uint8_t member_count;      /* Channels assigned to this group */
    uint8_t speaking_count;    /* Online channels in this group currently speaking */
    uint8_t reserved;
    char name[24];             /* UTF-8 group name (e.g. "Камери", "Світло", "Звук") */
} LviGroupInfo;

typedef enum LviEventType {
    LVI_EVENT_STATE_CHANGED = 1,
    LVI_EVENT_CHANNEL_CONNECTED = 2,
    LVI_EVENT_CHANNEL_DISCONNECTED = 3,
    LVI_EVENT_TALLY_CHANGED = 4,
    LVI_EVENT_AUDIO_CHANGED = 5,
    LVI_EVENT_ERROR = 6,
    LVI_EVENT_GROUPS_CHANGED = 7,
} LviEventType;

typedef enum LviNetIfaceType {
    LVI_NET_IFACE_UNKNOWN = 0,
    LVI_NET_IFACE_ETHERNET = 1,
    LVI_NET_IFACE_WIFI = 2,
    LVI_NET_IFACE_USB_ETHERNET = 3,
    LVI_NET_IFACE_LOOPBACK = 4,
    LVI_NET_IFACE_VIRTUAL = 5,
    LVI_NET_IFACE_OTHER = 6,
} LviNetIfaceType;

typedef struct LviConfig {
    int32_t role;                        /* LviRole (0=Director, 1=Beltpack) */
    char desk_name[64];                  /* Advertised Director desk name */
    char bind_ip[64];                    /* "0.0.0.0" or specific NIC IPv4 */
    uint16_t intercom_port;              /* Default 5022 (auto-fallback 5024 if busy) */
    uint16_t discovery_port;             /* Default 5025 (ROLE=intercom) */
    uint16_t video_discovery_port;       /* Optional 5023 responder so LanVid Camera auto-discovers */
    int32_t allow_ephemeral_port;        /* 1 = allow port 0 (tests / ephemeral) */
    int32_t enable_discovery;            /* 1 = UDP LVDS_PRB/LVDS_RSP responder */
    int32_t enable_video_discovery;      /* 1 = also answer on :5023 for mobile camera pairing */
    int32_t enable_mdns;                 /* 1 = mDNS _lanvid._udp */

    /* Beltpack client connection settings */
    char studio_ip[64];                  /* Target Director/Studio IPv4 */
    uint16_t studio_port;                /* Target Director/Studio UDP port (default 5022) */
    uint32_t station_id;                 /* 1..16 */
    char station_label[32];              /* e.g. "OP 1" / "Звук" */

    /* Protocol reliability & broadcast workflow */
    int32_t wifi_redundancy;             /* 1 = staggered +1.5ms duplicate UDP packets */
    uint32_t wifi_stagger_us;            /* 250..10000 us (default 1500) */
    int32_t exclusive_pgm_tally;         /* 1 = setting PGM clears previous PGM to STBY */
    int32_t chime_enabled;               /* 1 = play/send call chime */

    /* Full-duplex 48 kHz voice I/O */
    int32_t enable_audio_io;             /* 1 = open OS mic + headphones */
    char mic_device_id[128];             /* "" = OS default microphone */
    char headphones_device_id[128];      /* "" = OS default headphones */
    float mic_gain;                      /* 0.0..2.0 (default 1.0) */
    float rx_volume;                     /* 0.0..2.0 (default 1.0) */
    float sidetone_gain;                 /* 0.0..1.0 (default 0.0) */
    float auto_ducking_db;               /* -24.0..0.0 dB (default -12.0) */
    int32_t noise_gate_enabled;          /* 1 = suppress background room noise below threshold */
    float noise_gate_db;                 /* -70.0..-10.0 dBFS (default -48.0) */
    int32_t mic_muted;                   /* 0/1 */
    int32_t listen_muted;                /* 0/1 */

    /* Spectral Noise Suppressor (48 kHz real-time STFT) */
    int32_t director_nr_enabled;         /* 1 = Director (or Beltpack) TX mic NR active */
    float director_nr_intensity;         /* 0.0..1.0 (0%..100%, default 0.50) */
    int32_t cameras_nr_enabled;          /* 1 = Global default RX NR for all cameras */
    float cameras_nr_intensity;          /* 0.0..1.0 (0%..100%, default 0.50) */

    /* Ultra-low-bandwidth, high-intelligibility speech codec & isolated groups */
    int32_t voice_bitrate_kbps;          /* 8..64 kbps Opus VOIP (default 16) */
    int32_t voice_frame_ms;              /* 10 or 20 ms (default 20) */
    int32_t voice_inband_fec;            /* 1 = Opus In-Band FEC enabled (default 1) */
    int32_t voice_dtx;                   /* 1 = Opus DTX silence suppression (default 1) */
    int32_t speech_clarity_boost;        /* 1 = 160 Hz HPF + 2.8 kHz speech presence EQ (default 1) */
    int32_t allow_client_group_switch;   /* 1 = phones & beltpacks may switch isolated groups */
    int32_t group_count;                 /* 0..LVI_MAX_GROUPS active isolated groups */
    LviGroupInfo groups[LVI_MAX_GROUPS]; /* Dynamic isolated group definitions */

    /* Per-channel labels, isolated group ID (0=none, 1..8), and independent noise suppressor */
    char slot_labels[LVI_MAX_CHANNELS][32];
    int32_t slot_groups[LVI_MAX_CHANNELS];          /* 0 = none/director-only, 1..8 = isolated group ID */
    int32_t slot_nr_enabled[LVI_MAX_CHANNELS];      /* 0/1 effective per-camera NR enable */
    float slot_nr_intensity[LVI_MAX_CHANNELS];      /* 0.0..1.0 effective per-camera NR intensity */
    int32_t slot_nr_custom[LVI_MAX_CHANNELS];       /* 0 = linked to global cameras NR, 1 = custom override */

    /* Optional config path override ("none" disables disk I/O) */
    char config_path[256];
} LviConfig;

typedef struct LviChannelInfo {
    uint32_t slot_index;         /* 0..15 */
    uint32_t camera_id;          /* 1..16 */
    char label[64];
    char address[64];
    uint8_t tally_state;         /* LviTallyState */
    uint8_t rec_trigger;         /* 0/1 */
    uint8_t talk_to_op;          /* 0/1 latched talk route */
    uint8_t talk_momentary;      /* 0/1 momentary direct PTT */
    uint8_t listen_from_op;      /* 0/1 */
    int32_t group;               /* LviPartylineGroup */
    uint8_t battery_pct;         /* 0..100 */
    int8_t temp_c;
    uint8_t online;              /* 0/1 */
    uint8_t operator_speaking;   /* 0/1 */
    float voice_peak_dbfs;
    uint64_t tally_tx_count;
    uint64_t intercom_rx_pkts;
    uint64_t intercom_tx_pkts;
    uint8_t assigned_cam_number;
    uint8_t config_synced;
    char assigned_cam_tag[16];
    uint8_t nr_enabled;          /* 0/1 per-camera RX noise suppressor active */
    uint8_t nr_custom;           /* 0 = follows global cameras NR, 1 = custom per-camera override */
    float nr_intensity;          /* 0.0..1.0 (0%..100%) */
    float nr_reduction_db;       /* Live smoothed gain reduction in dB (>= 0.0) */
} LviChannelInfo;

typedef struct LviTelemetry {
    int32_t state;               /* LviState */
    int32_t role;                /* LviRole */
    uint16_t bound_port;
    uint32_t online_count;
    uint32_t speaking_count;

    uint8_t talk_transmitting;   /* 1 when mic voice is actively being encoded/transmitted */
    uint8_t ptt_held;
    uint8_t latch_active;
    uint8_t all_call;
    uint8_t group_a_talk;
    uint8_t group_b_talk;
    uint8_t mic_muted;
    uint8_t listen_muted;
    uint8_t mic_gate_open;
    uint8_t chime_active;

    uint8_t director_speaking;   /* Beltpack side: director IFB active */
    uint8_t wifi_redundancy;
    float ducking_gain;          /* 0.25..1.0 */
    float tx_peak_dbfs;
    float rx_peak_dbfs;

    /* Beltpack tally & isolated group feedback from studio */
    uint8_t beltpack_tally;      /* LviTallyState */
    uint8_t beltpack_rec_trigger;
    uint32_t beltpack_tally_rev;
    char beltpack_assigned_label[32];
    uint8_t beltpack_group_id;             /* 0 = ungrouped/director-only, 1..8 = isolated group */
    uint8_t beltpack_allow_group_switch;   /* 1 = Director allows mobile/beltpack switching */
    uint8_t beltpack_group_partyline;      /* 1 = current group has in-group partyline */
    uint8_t beltpack_group_count;          /* Available isolated groups synced from Director */
    char beltpack_group_name[24];

    /* Network, voice codec & audio counters */
    uint64_t tx_packets;
    uint64_t rx_packets;
    uint64_t duplicates_dropped;
    uint64_t fec_recovered;
    uint64_t plc_concealed;
    int32_t voice_bitrate_kbps;
    int32_t voice_frame_ms;
    double tx_kbps;
    double rx_kbps;
    uint8_t audio_input_active;
    uint8_t audio_output_active;
    uint64_t uptime_ms;

    /* Real-time Spectral Noise Suppressor telemetry */
    uint8_t director_nr_enabled;
    float director_nr_intensity;
    float director_nr_reduction_db;
    uint8_t cameras_nr_enabled;
    float cameras_nr_intensity;
} LviTelemetry;

typedef struct LviAudioDevice {
    char id[128];
    char name[128];
    int32_t is_input;            /* 1 = microphone, 0 = headphones/output */
    int32_t is_default;
    int32_t sample_rate;
    int32_t channels;
} LviAudioDevice;

typedef struct LviNetInterface {
    char id[64];
    char system_name[64];
    char friendly_name[128];
    char ipv4[48];
    char subnet_mask[48];
    char mac[32];
    uint8_t type;
    uint8_t is_up;
    uint32_t link_speed_mbps;
    uint32_t if_index;
} LviNetInterface;

typedef struct LviDiscoveredDesk {
    char ip[48];
    uint16_t port;
    uint32_t rtt_ms;
    char name[64];
    char os[32];
    char role[32];               /* "intercom", "video", or "" */
} LviDiscoveredDesk;

typedef struct LviRuntimeInfo {
    char app_version[32];
    char sdk_version[32];
    int32_t sdk_abi_compatible;
    char simd_info[64];
    char platform_os[32];
} LviRuntimeInfo;

typedef struct LviEvent {
    int32_t type;                /* LviEventType */
    int32_t state;               /* LviState */
    int32_t error_code;          /* LviErrorCode */
    uint32_t camera_id;
    uint64_t timestamp_us;
    char message[160];
} LviEvent;

typedef void (*LviEventCallback)(const LviEvent* event, void* user_data);

#ifdef __cplusplus
}
#endif
