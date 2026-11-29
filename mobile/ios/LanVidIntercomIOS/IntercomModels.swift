import Darwin
import Foundation

enum TallyState: UInt8 {
    case standby = 0
    case preview = 1
    case program = 2
}

struct IsolatedGroup: Identifiable, Equatable, Hashable {
    let id: UInt8
    let colorIdx: UInt8
    let memberCount: UInt8
    let speakingCount: UInt8
    let name: String
}

struct DiscoveredDesk: Identifiable, Equatable, Hashable {
    var id: String { "\(ip):\(port)" }
    let ip: String
    let port: UInt16
    let name: String
    let role: String
    let source: String  // "mDNS" or "LAN"
}

struct MobileVoiceStats: Equatable {
    var txKbps: Double = 0.0
    var rxKbps: Double = 0.0
    var txPackets: UInt64 = 0
    var rxPackets: UInt64 = 0
    var fecRecovered: UInt64 = 0
    var plcConcealed: UInt64 = 0
    var duplicatesDropped: UInt64 = 0
    var bitrateKbps: Int = 16
    var frameMs: Int = 20
}

enum QrUriParser {
    static func isValidIPv4(_ s: String) -> Bool {
        var addr = in_addr()
        return inet_pton(AF_INET, s, &addr) == 1
    }

    /// Parses desktop QR URIs (`lanvid://connect?host=192.168.50.109&ihost=...&iport=5024&tport=5024&name=...`)
    /// as well as `lanvid://intercom?ip=...&port=...` or plain `192.168.50.109:5024`.
    static func parse(_ raw: String) -> (ip: String, port: UInt16, name: String?)? {
        let trimmed = raw.trimmingCharacters(in: .whitespacesAndNewlines)
        if trimmed.lowercased().hasPrefix("lanvid://"),
           let comps = URLComponents(string: trimmed) {
            let items = comps.queryItems ?? []
            func q(_ keys: [String]) -> String? {
                for k in keys {
                    if let v = items.first(where: { $0.name.lowercased() == k })?.value,
                       !v.trimmingCharacters(in: .whitespaces).isEmpty {
                        return v.trimmingCharacters(in: .whitespaces)
                    }
                }
                return nil
            }
            var ip = q(["ihost", "host", "ip"]) ?? ""
            if ip.isEmpty, let h = comps.host, h.lowercased() != "connect", h.lowercased() != "intercom" {
                ip = h
            }
            let portStr = q(["iport", "tport", "port"]) ?? ""
            let port = UInt16(portStr) ?? UInt16(comps.port ?? 5024)
            let name = q(["name"])
            if !ip.isEmpty {
                return (ip, port > 0 ? port : 5024, name)
            }
        }
        // Fallback: `IP:PORT` or `IP`
        let parts = trimmed.split(separator: ":")
        if let first = parts.first, !first.isEmpty {
            let ip = String(first)
            let port: UInt16 = parts.count >= 2 ? (UInt16(parts[1]) ?? 5024) : 5024
            return (ip, port, nil)
        }
        return nil
    }
}
