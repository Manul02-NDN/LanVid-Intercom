#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <string_view>

namespace lvi::detail {

inline uint64_t now_steady_us() noexcept {
    using namespace std::chrono;
    return uint64_t(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}

template <size_t N>
inline void copy_cstr(char (&dst)[N], std::string_view src) noexcept {
    static_assert(N > 0);
    const size_t n = std::min(src.size(), N - 1);
    if (n > 0) std::memcpy(dst, src.data(), n);
    dst[n] = '\0';
}

inline const char* current_platform_os() noexcept {
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#elif defined(__linux__)
    return "linux";
#else
    return "unknown";
#endif
}

inline float linear_to_dbfs(float peak) noexcept {
    if (peak <= 1e-6f) return -120.0f;
    return std::max(-120.0f, 20.0f * std::log10(peak));
}

inline float db_to_linear(float db) noexcept {
    if (db <= -119.5f) return 0.0f;
    return std::pow(10.0f, db / 20.0f);
}

inline std::string url_encode(std::string_view in) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(in.size() + 8);
    for (unsigned char c : in) {
        const bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                                (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
        if (unreserved) {
            out.push_back(char(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0xF]);
            out.push_back(kHex[c & 0xF]);
        }
    }
    return out;
}

inline std::string build_intercom_qr_uri(const std::string& host_ip, uint16_t intercom_port,
                                         const std::string& desk_name) {
    std::ostringstream os;
    os << "lanvid://connect?host=" << url_encode(host_ip)
       << "&ihost=" << url_encode(host_ip)
       << "&iport=" << intercom_port
       << "&tport=" << intercom_port
       << "&role=intercom";
    if (!desk_name.empty()) {
        os << "&name=" << url_encode(desk_name);
    }
    return os.str();
}

}  // namespace lvi::detail
