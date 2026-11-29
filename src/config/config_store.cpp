#include "config/config_store.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <vector>

#include "common/util.hpp"

namespace lvi {

namespace {

std::string json_escape(std::string_view in) {
    std::string out;
    out.reserve(in.size() + 8);
    for (unsigned char c : in) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", unsigned(c));
                    out += buf;
                } else {
                    out.push_back(char(c));
                }
        }
    }
    return out;
}

struct JsonValue {
    enum class Kind { String, Number, Bool, Null } kind = Kind::Null;
    std::string str;
    double num = 0.0;
    bool boolean = false;
};

void skip_ws(const std::string& s, size_t& i) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
}

// Appends code point `cp` as UTF-8.
void append_utf8(std::string& out, unsigned cp) {
    if (cp < 0x80) {
        out.push_back(char(cp));
    } else if (cp < 0x800) {
        out.push_back(char(0xC0 | (cp >> 6)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(char(0xE0 | (cp >> 12)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(char(0xF0 | (cp >> 18)));
        out.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    }
}

// Reads 4 hex digits at s[i..i+4); returns false on malformed input.
bool read_hex4(const std::string& s, size_t i, unsigned& v) {
    if (i + 4 > s.size()) return false;
    v = 0;
    for (size_t k = 0; k < 4; ++k) {
        const char h = s[i + k];
        v <<= 4;
        if (h >= '0' && h <= '9') v |= unsigned(h - '0');
        else if (h >= 'a' && h <= 'f') v |= unsigned(h - 'a' + 10);
        else if (h >= 'A' && h <= 'F') v |= unsigned(h - 'A' + 10);
        else return false;
    }
    return true;
}

bool parse_json_string(const std::string& s, size_t& i, std::string& out) {
    if (i >= s.size() || s[i] != '"') return false;
    ++i;
    out.clear();
    while (i < s.size()) {
        const char c = s[i++];
        if (c == '"') return true;
        if (c == '\\') {
            if (i >= s.size()) return false;
            const char esc = s[i++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    // Previously every non-ASCII \uXXXX (Cyrillic names, emoji) was silently dropped.
                    unsigned v = 0;
                    if (!read_hex4(s, i, v)) return false;
                    i += 4;
                    if (v >= 0xD800 && v <= 0xDBFF && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        unsigned lo = 0;
                        if (read_hex4(s, i + 2, lo) && lo >= 0xDC00 && lo <= 0xDFFF) {
                            v = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00);
                            i += 6;
                        }
                    }
                    append_utf8(out, v);
                    break;
                }
                default: out.push_back(esc); break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

bool parse_flat_object(const std::string& json, std::unordered_map<std::string, JsonValue>& kv) {
    size_t i = 0;
    skip_ws(json, i);
    if (i >= json.size() || json[i] != '{') return false;
    ++i;
    for (;;) {
        skip_ws(json, i);
        if (i >= json.size()) return false;
        if (json[i] == '}') return true;

        std::string key;
        if (!parse_json_string(json, i, key)) return false;
        skip_ws(json, i);
        if (i >= json.size() || json[i] != ':') return false;
        ++i;
        skip_ws(json, i);
        if (i >= json.size()) return false;

        JsonValue val;
        if (json[i] == '"') {
            val.kind = JsonValue::Kind::String;
            if (!parse_json_string(json, i, val.str)) return false;
        } else if (json.compare(i, 4, "true") == 0) {
            val.kind = JsonValue::Kind::Bool;
            val.boolean = true;
            i += 4;
        } else if (json.compare(i, 5, "false") == 0) {
            val.kind = JsonValue::Kind::Bool;
            val.boolean = false;
            i += 5;
        } else if (json.compare(i, 4, "null") == 0) {
            val.kind = JsonValue::Kind::Null;
            i += 4;
        } else {
            const char* start = json.c_str() + i;
            char* end = nullptr;
            const double d = std::strtod(start, &end);
            if (end == start) return false;
            val.kind = JsonValue::Kind::Number;
            val.num = d;
            i = size_t(end - json.c_str());
        }
        kv[std::move(key)] = std::move(val);

        skip_ws(json, i);
        if (i >= json.size()) return false;
        if (json[i] == ',') {
            ++i;
            continue;
        }
        if (json[i] == '}') return true;
        return false;
    }
}

std::vector<std::string> split_pipe(const std::string& s) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos <= s.size()) {
        const size_t next = s.find('|', pos);
        if (next == std::string::npos) {
            out.push_back(s.substr(pos));
            break;
        }
        out.push_back(s.substr(pos, next - pos));
        pos = next + 1;
    }
    return out;
}

}  // namespace

std::string ConfigStore::default_config_path() {
    namespace fs = std::filesystem;
#if defined(_WIN32)
    if (const char* appdata = std::getenv("APPDATA"); appdata && *appdata) {
        return (fs::path(appdata) / "LanVid Intercom" / "config.json").string();
    }
    if (const char* home = std::getenv("USERPROFILE"); home && *home) {
        return (fs::path(home) / "AppData" / "Roaming" / "LanVid Intercom" / "config.json").string();
    }
    return "lanvid_intercom_config.json";
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME"); home && *home) {
        return (fs::path(home) / "Library" / "Application Support" / "LanVid Intercom" / "config.json")
            .string();
    }
    return "lanvid_intercom_config.json";
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) {
        return (fs::path(xdg) / "lanvid-intercom" / "config.json").string();
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        return (fs::path(home) / ".config" / "lanvid-intercom" / "config.json").string();
    }
    return "lanvid_intercom_config.json";
#endif
}

std::string ConfigStore::serialize_json(const LviConfig& cfg) {
    std::ostringstream labels_s;
    std::ostringstream groups_s;
    std::ostringstream nr_en_s;
    std::ostringstream nr_int_s;
    std::ostringstream nr_cust_s;
    for (int i = 0; i < LVI_MAX_CHANNELS; ++i) {
        if (i > 0) {
            labels_s << '|';
            groups_s << '|';
            nr_en_s << '|';
            nr_int_s << '|';
            nr_cust_s << '|';
        }
        std::string lbl = cfg.slot_labels[i];
        std::replace(lbl.begin(), lbl.end(), '|', '/');
        labels_s << lbl;
        groups_s << cfg.slot_groups[i];
        nr_en_s << (cfg.slot_nr_enabled[i] ? 1 : 0);
        char fbuf[16];
        std::snprintf(fbuf, sizeof(fbuf), "%.3f", double(std::clamp(cfg.slot_nr_intensity[i], 0.0f, 1.0f)));
        nr_int_s << fbuf;
        nr_cust_s << (cfg.slot_nr_custom[i] ? 1 : 0);
    }

    std::ostringstream iso_groups_s;
    const int gcnt = std::clamp(cfg.group_count, 0, LVI_MAX_GROUPS);
    for (int i = 0; i < gcnt; ++i) {
        const auto& g = cfg.groups[i];
        if (g.id < 1 || g.id > LVI_MAX_GROUPS) continue;
        if (iso_groups_s.tellp() > 0) iso_groups_s << '|';
        std::string nm = g.name;
        std::replace(nm.begin(), nm.end(), '|', '/');
        std::replace(nm.begin(), nm.end(), '~', '-');
        iso_groups_s << int(g.id) << '~' << int(g.color_idx % 8u) << '~'
                     << (g.partyline_enabled ? 1 : 0) << '~' << nm;
    }

    std::ostringstream os;
    os << "{\n";
    os << "  \"schema_version\": 2,\n";
    os << "  \"role\": " << cfg.role << ",\n";
    os << "  \"desk_name\": \"" << json_escape(cfg.desk_name) << "\",\n";
    os << "  \"bind_ip\": \"" << json_escape(cfg.bind_ip) << "\",\n";
    os << "  \"intercom_port\": " << cfg.intercom_port << ",\n";
    os << "  \"discovery_port\": " << cfg.discovery_port << ",\n";
    os << "  \"video_discovery_port\": " << cfg.video_discovery_port << ",\n";
    os << "  \"enable_discovery\": " << (cfg.enable_discovery ? "true" : "false") << ",\n";
    os << "  \"enable_video_discovery\": " << (cfg.enable_video_discovery ? "true" : "false") << ",\n";
    os << "  \"enable_mdns\": " << (cfg.enable_mdns ? "true" : "false") << ",\n";
    os << "  \"studio_ip\": \"" << json_escape(cfg.studio_ip) << "\",\n";
    os << "  \"studio_port\": " << cfg.studio_port << ",\n";
    os << "  \"station_id\": " << cfg.station_id << ",\n";
    os << "  \"station_label\": \"" << json_escape(cfg.station_label) << "\",\n";
    os << "  \"wifi_redundancy\": " << (cfg.wifi_redundancy ? "true" : "false") << ",\n";
    os << "  \"wifi_stagger_us\": " << cfg.wifi_stagger_us << ",\n";
    os << "  \"exclusive_pgm_tally\": " << (cfg.exclusive_pgm_tally ? "true" : "false") << ",\n";
    os << "  \"chime_enabled\": " << (cfg.chime_enabled ? "true" : "false") << ",\n";
    os << "  \"enable_audio_io\": " << (cfg.enable_audio_io ? "true" : "false") << ",\n";
    os << "  \"mic_device_id\": \"" << json_escape(cfg.mic_device_id) << "\",\n";
    os << "  \"headphones_device_id\": \"" << json_escape(cfg.headphones_device_id) << "\",\n";
    os << "  \"mic_gain\": " << cfg.mic_gain << ",\n";
    os << "  \"rx_volume\": " << cfg.rx_volume << ",\n";
    os << "  \"sidetone_gain\": " << cfg.sidetone_gain << ",\n";
    os << "  \"auto_ducking_db\": " << cfg.auto_ducking_db << ",\n";
    os << "  \"noise_gate_enabled\": " << (cfg.noise_gate_enabled ? "true" : "false") << ",\n";
    os << "  \"noise_gate_db\": " << cfg.noise_gate_db << ",\n";
    os << "  \"mic_muted\": " << (cfg.mic_muted ? "true" : "false") << ",\n";
    os << "  \"listen_muted\": " << (cfg.listen_muted ? "true" : "false") << ",\n";
    os << "  \"director_nr_enabled\": " << (cfg.director_nr_enabled ? "true" : "false") << ",\n";
    os << "  \"director_nr_intensity\": " << cfg.director_nr_intensity << ",\n";
    os << "  \"cameras_nr_enabled\": " << (cfg.cameras_nr_enabled ? "true" : "false") << ",\n";
    os << "  \"cameras_nr_intensity\": " << cfg.cameras_nr_intensity << ",\n";
    os << "  \"voice_bitrate_kbps\": " << cfg.voice_bitrate_kbps << ",\n";
    os << "  \"voice_frame_ms\": " << cfg.voice_frame_ms << ",\n";
    os << "  \"voice_inband_fec\": " << (cfg.voice_inband_fec ? "true" : "false") << ",\n";
    os << "  \"voice_dtx\": " << (cfg.voice_dtx ? "true" : "false") << ",\n";
    os << "  \"speech_clarity_boost\": " << (cfg.speech_clarity_boost ? "true" : "false") << ",\n";
    os << "  \"allow_client_group_switch\": " << (cfg.allow_client_group_switch ? "true" : "false")
       << ",\n";
    os << "  \"isolated_groups\": \"" << json_escape(iso_groups_s.str()) << "\",\n";
    os << "  \"slot_labels\": \"" << json_escape(labels_s.str()) << "\",\n";
    os << "  \"slot_groups\": \"" << json_escape(groups_s.str()) << "\",\n";
    os << "  \"slot_nr_enabled\": \"" << json_escape(nr_en_s.str()) << "\",\n";
    os << "  \"slot_nr_intensity\": \"" << json_escape(nr_int_s.str()) << "\",\n";
    os << "  \"slot_nr_custom\": \"" << json_escape(nr_cust_s.str()) << "\"\n";
    os << "}\n";
    return os.str();
}

bool ConfigStore::deserialize_json(const std::string& json, LviConfig& out_cfg) {
    std::unordered_map<std::string, JsonValue> kv;
    if (!parse_flat_object(json, kv)) return false;

    auto get_int = [&](const char* k, int32_t& dst) {
        auto it = kv.find(k);
        if (it != kv.end() && it->second.kind == JsonValue::Kind::Number) dst = int32_t(it->second.num);
    };
    auto get_u16 = [&](const char* k, uint16_t& dst) {
        auto it = kv.find(k);
        if (it != kv.end() && it->second.kind == JsonValue::Kind::Number) {
            dst = uint16_t(std::clamp(it->second.num, 0.0, 65535.0));
        }
    };
    auto get_u32 = [&](const char* k, uint32_t& dst) {
        auto it = kv.find(k);
        if (it != kv.end() && it->second.kind == JsonValue::Kind::Number && it->second.num >= 0.0) {
            dst = uint32_t(it->second.num);
        }
    };
    auto get_bool = [&](const char* k, int32_t& dst) {
        auto it = kv.find(k);
        if (it == kv.end()) return;
        if (it->second.kind == JsonValue::Kind::Bool) dst = it->second.boolean ? 1 : 0;
        else if (it->second.kind == JsonValue::Kind::Number) dst = (it->second.num != 0.0) ? 1 : 0;
    };
    auto get_float = [&](const char* k, float& dst) {
        auto it = kv.find(k);
        if (it != kv.end() && it->second.kind == JsonValue::Kind::Number) dst = float(it->second.num);
    };

    get_int("role", out_cfg.role);
    if (auto it = kv.find("desk_name"); it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        detail::copy_cstr(out_cfg.desk_name, it->second.str);
    }
    if (auto it = kv.find("bind_ip"); it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        detail::copy_cstr(out_cfg.bind_ip, it->second.str);
    }
    get_u16("intercom_port", out_cfg.intercom_port);
    get_u16("discovery_port", out_cfg.discovery_port);
    get_u16("video_discovery_port", out_cfg.video_discovery_port);
    get_bool("enable_discovery", out_cfg.enable_discovery);
    get_bool("enable_video_discovery", out_cfg.enable_video_discovery);
    get_bool("enable_mdns", out_cfg.enable_mdns);
    if (auto it = kv.find("studio_ip"); it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        detail::copy_cstr(out_cfg.studio_ip, it->second.str);
    }
    get_u16("studio_port", out_cfg.studio_port);
    get_u32("station_id", out_cfg.station_id);
    if (auto it = kv.find("station_label"); it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        detail::copy_cstr(out_cfg.station_label, it->second.str);
    }
    get_bool("wifi_redundancy", out_cfg.wifi_redundancy);
    get_u32("wifi_stagger_us", out_cfg.wifi_stagger_us);
    get_bool("exclusive_pgm_tally", out_cfg.exclusive_pgm_tally);
    get_bool("chime_enabled", out_cfg.chime_enabled);
    get_bool("enable_audio_io", out_cfg.enable_audio_io);
    if (auto it = kv.find("mic_device_id"); it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        detail::copy_cstr(out_cfg.mic_device_id, it->second.str);
    }
    if (auto it = kv.find("headphones_device_id");
        it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        detail::copy_cstr(out_cfg.headphones_device_id, it->second.str);
    }
    get_float("mic_gain", out_cfg.mic_gain);
    get_float("rx_volume", out_cfg.rx_volume);
    get_float("sidetone_gain", out_cfg.sidetone_gain);
    get_float("auto_ducking_db", out_cfg.auto_ducking_db);
    get_bool("noise_gate_enabled", out_cfg.noise_gate_enabled);
    get_float("noise_gate_db", out_cfg.noise_gate_db);
    get_bool("mic_muted", out_cfg.mic_muted);
    get_bool("listen_muted", out_cfg.listen_muted);
    get_bool("director_nr_enabled", out_cfg.director_nr_enabled);
    get_float("director_nr_intensity", out_cfg.director_nr_intensity);
    get_bool("cameras_nr_enabled", out_cfg.cameras_nr_enabled);
    get_float("cameras_nr_intensity", out_cfg.cameras_nr_intensity);
    out_cfg.director_nr_intensity = std::clamp(out_cfg.director_nr_intensity, 0.0f, 1.0f);
    out_cfg.cameras_nr_intensity = std::clamp(out_cfg.cameras_nr_intensity, 0.0f, 1.0f);

    get_int("voice_bitrate_kbps", out_cfg.voice_bitrate_kbps);
    out_cfg.voice_bitrate_kbps =
        std::clamp(out_cfg.voice_bitrate_kbps > 0 ? out_cfg.voice_bitrate_kbps : 16, 8, 64);
    get_int("voice_frame_ms", out_cfg.voice_frame_ms);
    out_cfg.voice_frame_ms = (out_cfg.voice_frame_ms == 10) ? 10 : 20;
    get_bool("voice_inband_fec", out_cfg.voice_inband_fec);
    get_bool("voice_dtx", out_cfg.voice_dtx);
    get_bool("speech_clarity_boost", out_cfg.speech_clarity_boost);
    get_bool("allow_client_group_switch", out_cfg.allow_client_group_switch);

    if (auto it = kv.find("isolated_groups");
        it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        out_cfg.group_count = 0;
        std::memset(out_cfg.groups, 0, sizeof(out_cfg.groups));
        if (!it->second.str.empty()) {
            const auto entries = split_pipe(it->second.str);
            for (const auto& entry : entries) {
                if (out_cfg.group_count >= LVI_MAX_GROUPS) break;
                const size_t t1 = entry.find('~');
                if (t1 == std::string::npos) continue;
                const size_t t2 = entry.find('~', t1 + 1);
                if (t2 == std::string::npos) continue;
                const size_t t3 = entry.find('~', t2 + 1);
                if (t3 == std::string::npos) continue;
                const int gid = std::atoi(entry.substr(0, t1).c_str());
                if (gid < 1 || gid > LVI_MAX_GROUPS) continue;
                auto& dst = out_cfg.groups[out_cfg.group_count++];
                dst.id = uint8_t(gid);
                dst.color_idx = uint8_t(std::clamp(std::atoi(entry.substr(t1 + 1, t2 - t1 - 1).c_str()), 0, 7));
                dst.partyline_enabled =
                    (std::atoi(entry.substr(t2 + 1, t3 - t2 - 1).c_str()) != 0) ? 1 : 0;
                dst.isolated = 1;
                detail::copy_cstr(dst.name, entry.substr(t3 + 1));
            }
        }
    }

    if (auto it = kv.find("slot_labels"); it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        const auto parts = split_pipe(it->second.str);
        for (size_t i = 0; i < parts.size() && i < LVI_MAX_CHANNELS; ++i) {
            if (!parts[i].empty()) detail::copy_cstr(out_cfg.slot_labels[i], parts[i]);
        }
    }
    if (auto it = kv.find("slot_groups"); it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        const auto parts = split_pipe(it->second.str);
        for (size_t i = 0; i < parts.size() && i < LVI_MAX_CHANNELS; ++i) {
            out_cfg.slot_groups[i] = std::clamp(std::atoi(parts[i].c_str()), 0, LVI_MAX_GROUPS);
        }
    }
    if (auto it = kv.find("slot_nr_enabled");
        it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        const auto parts = split_pipe(it->second.str);
        for (size_t i = 0; i < parts.size() && i < LVI_MAX_CHANNELS; ++i) {
            out_cfg.slot_nr_enabled[i] = (std::atoi(parts[i].c_str()) != 0) ? 1 : 0;
        }
    }
    if (auto it = kv.find("slot_nr_intensity");
        it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        const auto parts = split_pipe(it->second.str);
        for (size_t i = 0; i < parts.size() && i < LVI_MAX_CHANNELS; ++i) {
            out_cfg.slot_nr_intensity[i] =
                std::clamp(float(std::strtod(parts[i].c_str(), nullptr)), 0.0f, 1.0f);
        }
    }
    if (auto it = kv.find("slot_nr_custom");
        it != kv.end() && it->second.kind == JsonValue::Kind::String) {
        const auto parts = split_pipe(it->second.str);
        for (size_t i = 0; i < parts.size() && i < LVI_MAX_CHANNELS; ++i) {
            out_cfg.slot_nr_custom[i] = (std::atoi(parts[i].c_str()) != 0) ? 1 : 0;
        }
    }
    return true;
}

bool ConfigStore::load(const std::string& path, LviConfig& out_cfg) {
    const std::string target = path.empty() ? default_config_path() : path;
    if (target == "none") return false;
    std::ifstream in(target, std::ios::binary);
    if (!in.is_open()) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    return deserialize_json(ss.str(), out_cfg);
}

bool ConfigStore::save(const std::string& path, const LviConfig& cfg) {
    const std::string target_str = path.empty() ? default_config_path() : path;
    if (target_str == "none") return true;

    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path target(target_str);
    if (target.has_parent_path()) fs::create_directories(target.parent_path(), ec);

    const fs::path tmp = target.string() + ".tmp";
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    const std::string payload = serialize_json(cfg);
    out.write(payload.data(), std::streamsize(payload.size()));
    out.flush();
    if (!out.good()) {
        out.close();
        fs::remove(tmp, ec);
        return false;
    }
    out.close();

    fs::remove(target, ec);
    ec.clear();
    fs::rename(tmp, target, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

}  // namespace lvi
