#include "discovery/lan_advertiser.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <lanvid/lanvid_sdk.h>

#include "common/util.hpp"
#include "discovery/nic_manager.hpp"

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace lvi {

namespace {

#if defined(_WIN32)
using RawSock = SOCKET;
constexpr RawSock kInvalidSock = INVALID_SOCKET;
void ensure_wsa() {
    static struct Once {
        Once() {
            WSADATA wd{};
            WSAStartup(MAKEWORD(2, 2), &wd);
        }
    } once;
    (void)once;
}
void close_sock(RawSock s) {
    if (s != INVALID_SOCKET) closesocket(s);
}
#else
using RawSock = int;
constexpr RawSock kInvalidSock = -1;
void ensure_wsa() {}
void close_sock(RawSock s) {
    if (s >= 0) ::close(s);
}
#endif

constexpr const char* kProbePrefix = "LVDS_PRB|";
constexpr const char* kRespPrefix = "LVDS_RSP|";

std::string sanitize_field(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        out.push_back((c == '|' || c == '\r' || c == '\n') ? '_' : c);
    }
    return out;
}

RawSock bind_discovery_socket(uint16_t port, const std::string& bind_ip) {
    if (port == 0) return kInvalidSock;
    RawSock s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == kInvalidSock) return kInvalidSock;

    int reuse = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
#if !defined(_WIN32) && defined(SO_REUSEPORT)
    setsockopt(s, SOL_SOCKET, SO_REUSEPORT, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
#endif

    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = INADDR_ANY;
    if (!bind_ip.empty() && bind_ip != "0.0.0.0" && bind_ip != "auto") {
        in_addr mif{};
        if (inet_pton(AF_INET, bind_ip.c_str(), &mif) == 1) {
            (void)setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<const char*>(&mif),
                             sizeof(mif));
        }
    }
    sa.sin_port = htons(port);
    if (::bind(s, reinterpret_cast<const sockaddr*>(&sa), sizeof(sa)) != 0) {
        close_sock(s);
        return kInvalidSock;
    }
    return s;
}

std::vector<std::string> split_pipe(const std::string& s) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= s.size()) {
        const size_t pos = s.find('|', start);
        if (pos == std::string::npos) {
            parts.push_back(s.substr(start));
            break;
        }
        parts.push_back(s.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

std::string compute_broadcast(const std::string& ip, const std::string& mask) {
    in_addr a{}, m{};
    if (inet_pton(AF_INET, ip.c_str(), &a) != 1 || inet_pton(AF_INET, mask.c_str(), &m) != 1) {
        return "255.255.255.255";
    }
    in_addr b{};
    b.s_addr = (a.s_addr & m.s_addr) | (~m.s_addr);
    char out[INET_ADDRSTRLEN]{};
    if (!inet_ntop(AF_INET, &b, out, sizeof(out))) return "255.255.255.255";
    return out;
}

}  // namespace

LanAdvertiser::~LanAdvertiser() { stop(); }

bool LanAdvertiser::start(uint16_t intercom_port, const std::string& desk_name,
                          uint16_t primary_discovery_port, uint16_t secondary_discovery_port,
                          const std::string& bind_ip) {
    stop();
    ensure_wsa();

    std::vector<RawSock> sockets;
    if (primary_discovery_port != 0) {
        RawSock s = bind_discovery_socket(primary_discovery_port, bind_ip);
        if (s != kInvalidSock) sockets.push_back(s);
    }
    if (secondary_discovery_port != 0 && secondary_discovery_port != primary_discovery_port) {
        RawSock s = bind_discovery_socket(secondary_discovery_port, bind_ip);
        if (s != kInvalidSock) sockets.push_back(s);
    }
    if (sockets.empty()) return false;

    const std::string clean_name =
        sanitize_field(desk_name.empty() ? "LanVid Intercom" : desk_name);
    const char* simd_raw = lv_get_cpu_simd_info();
    const std::string simd = sanitize_field((simd_raw && *simd_raw) ? simd_raw : "Scalar");
    const std::string resp_base = std::string(kRespPrefix) + std::to_string(intercom_port) + "|" +
                                  detail::current_platform_os() + "|" + simd + "|" + clean_name +
                                  "|ROLE=intercom";

    stop_.store(false, std::memory_order_release);
    running_.store(true, std::memory_order_release);

    thread_ = std::thread([this, sockets = std::move(sockets), resp_base]() {
        char buf[512];
        while (!stop_.load(std::memory_order_acquire)) {
#if defined(_WIN32)
            fd_set readfds;
            FD_ZERO(&readfds);
            for (RawSock s : sockets) FD_SET(s, &readfds);
            timeval tv{};
            tv.tv_sec = 0;
            tv.tv_usec = 80000;
            const int ready = ::select(0, &readfds, nullptr, nullptr, &tv);
            if (ready <= 0) continue;
            for (RawSock s : sockets) {
                if (!FD_ISSET(s, &readfds)) continue;
                sockaddr_in peer{};
                int plen = sizeof(peer);
                const int n = int(::recvfrom(s, buf, int(sizeof(buf) - 1), 0,
                                             reinterpret_cast<sockaddr*>(&peer), &plen));
                if (n <= 0) continue;
                buf[n] = '\0';
                if (std::strncmp(buf, kProbePrefix, std::strlen(kProbePrefix)) != 0) continue;
                const std::string nonce = sanitize_field(buf + std::strlen(kProbePrefix));
                const std::string reply = resp_base + "|" + nonce;
                ::sendto(s, reply.data(), int(reply.size()), 0,
                         reinterpret_cast<const sockaddr*>(&peer), sizeof(peer));
            }
#else
            std::vector<pollfd> pfds;
            pfds.reserve(sockets.size());
            for (RawSock s : sockets) pfds.push_back({s, POLLIN, 0});
            const int ready = ::poll(pfds.data(), nfds_t(pfds.size()), 80);
            if (ready <= 0) continue;
            for (size_t i = 0; i < pfds.size(); ++i) {
                if (!(pfds[i].revents & POLLIN)) continue;
                sockaddr_in peer{};
                socklen_t plen = sizeof(peer);
                const int n = int(::recvfrom(sockets[i], buf, sizeof(buf) - 1, 0,
                                             reinterpret_cast<sockaddr*>(&peer), &plen));
                if (n <= 0) continue;
                buf[n] = '\0';
                if (std::strncmp(buf, kProbePrefix, std::strlen(kProbePrefix)) != 0) continue;
                const std::string nonce = sanitize_field(buf + std::strlen(kProbePrefix));
                const std::string reply = resp_base + "|" + nonce;
                ::sendto(sockets[i], reply.data(), reply.size(), 0,
                         reinterpret_cast<const sockaddr*>(&peer), sizeof(peer));
            }
#endif
        }
        for (RawSock s : sockets) close_sock(s);
        running_.store(false, std::memory_order_release);
    });

    return true;
}

void LanAdvertiser::stop() {
    stop_.store(true, std::memory_order_release);
    if (thread_.joinable()) thread_.join();
    running_.store(false, std::memory_order_release);
}

std::vector<LviDiscoveredDesk> LanAdvertiser::scan_desks(int timeout_ms, uint16_t discovery_port) {
    ensure_wsa();
    std::vector<LviDiscoveredDesk> out;

    RawSock s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == kInvalidSock) return out;

    int bcast = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&bcast), sizeof(bcast));

    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = INADDR_ANY;
    local.sin_port = 0;
    if (::bind(s, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) != 0) {
        close_sock(s);
        return out;
    }

    std::vector<uint16_t> ports;
    if (discovery_port != 0) {
        ports.push_back(discovery_port);
    } else {
        ports = {5025, 5023, 5099};
    }

    std::set<std::string> targets = {"255.255.255.255", "127.0.0.1"};
    for (const auto& nic : NicManager::list_interfaces(false)) {
        if (nic.is_up && nic.ipv4[0] != '\0' && nic.subnet_mask[0] != '\0') {
            targets.insert(compute_broadcast(nic.ipv4, nic.subnet_mask));
        }
    }

    std::random_device rd;
    const uint32_t nonce_num = rd() ^ uint32_t(detail::now_steady_us());
    const std::string nonce = std::to_string(nonce_num);
    const std::string probe = std::string(kProbePrefix) + nonce;

    const uint64_t t0 = detail::now_steady_us();
    for (const auto& ip : targets) {
        sockaddr_in dst{};
        dst.sin_family = AF_INET;
        if (inet_pton(AF_INET, ip.c_str(), &dst.sin_addr) != 1) continue;
        for (uint16_t p : ports) {
            dst.sin_port = htons(p);
            ::sendto(s, probe.data(), int(probe.size()), 0, reinterpret_cast<const sockaddr*>(&dst),
                     sizeof(dst));
        }
    }

    const uint64_t deadline = t0 + uint64_t(std::clamp(timeout_ms, 50, 3000)) * 1000ull;
    std::set<std::string> seen_keys;
    char buf[512];

    while (detail::now_steady_us() < deadline) {
        const uint64_t rem_us = deadline - detail::now_steady_us();
        const int wait_ms = std::max(1, int(std::min<uint64_t>(rem_us / 1000ull, 50ull)));
#if defined(_WIN32)
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(s, &rfds);
        timeval tv{};
        tv.tv_sec = 0;
        tv.tv_usec = wait_ms * 1000;
        if (::select(0, &rfds, nullptr, nullptr, &tv) <= 0) continue;
        sockaddr_in peer{};
        int plen = sizeof(peer);
        const int n = int(::recvfrom(s, buf, int(sizeof(buf) - 1), 0,
                                     reinterpret_cast<sockaddr*>(&peer), &plen));
#else
        pollfd pfd{s, POLLIN, 0};
        if (::poll(&pfd, 1, wait_ms) <= 0 || !(pfd.revents & POLLIN)) continue;
        sockaddr_in peer{};
        socklen_t plen = sizeof(peer);
        const int n = int(::recvfrom(s, buf, sizeof(buf) - 1, 0,
                                     reinterpret_cast<sockaddr*>(&peer), &plen));
#endif
        if (n <= 0) continue;
        buf[n] = '\0';
        if (std::strncmp(buf, kRespPrefix, std::strlen(kRespPrefix)) != 0) continue;

        const auto parts = split_pipe(buf);
        if (parts.size() < 5) continue;

        char ip_str[INET_ADDRSTRLEN]{};
        if (!inet_ntop(AF_INET, &peer.sin_addr, ip_str, sizeof(ip_str))) continue;

        const uint16_t advertised_port = uint16_t(std::clamp(std::atoi(parts[1].c_str()), 1, 65535));
        std::string role;
        for (size_t i = 5; i < parts.size(); ++i) {
            if (parts[i].rfind("ROLE=", 0) == 0) {
                role = parts[i].substr(5);
            }
        }
        // If a pure Video receiver responded with video port (e.g. 5006), its Tally/Intercom port is 5022.
        const uint16_t connect_port = (role == "video" && advertised_port == 5006) ? 5022 : advertised_port;

        const std::string key = std::string(ip_str) + ":" + std::to_string(connect_port) + ":" + role;
        if (!seen_keys.insert(key).second) continue;

        LviDiscoveredDesk d{};
        detail::copy_cstr(d.ip, ip_str);
        d.port = connect_port;
        d.rtt_ms = uint32_t((detail::now_steady_us() - t0) / 1000ull);
        detail::copy_cstr(d.os, parts[2]);
        detail::copy_cstr(d.name, parts[4]);
        detail::copy_cstr(d.role, role.empty() ? "studio" : role);
        out.push_back(d);
    }

    close_sock(s);
    // Prioritize ROLE=intercom desks first, then lowest RTT
    std::sort(out.begin(), out.end(), [](const LviDiscoveredDesk& a, const LviDiscoveredDesk& b) {
        const bool ai = (std::strcmp(a.role, "intercom") == 0);
        const bool bi = (std::strcmp(b.role, "intercom") == 0);
        if (ai != bi) return ai;
        return a.rtt_ms < b.rtt_ms;
    });
    return out;
}

}  // namespace lvi
