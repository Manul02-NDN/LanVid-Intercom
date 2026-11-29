import Darwin
import Foundation
import Network

/// Dual-layer IPv4 LAN discovery for LanVid Intercom Director Desks (matching LanVid Camera's DuoSyncBrowser):
/// 1. Bonjour mDNS `_lanvid._udp` with explicit IPv4 resolution (`NWProtocolIP.Options.version = .v4`).
/// 2. Zero-entitlement unicast `/24` LAN sweep on UDP :5025 (and :5023) using exact
///    `LVDS_PRB|<nonce>` -> `LVDS_RSP|<port>|<os>|<simd>|<name>|ROLE=intercom|<nonce>` protocol.
final class LanIntercomDiscovery: ObservableObject {
    @Published private(set) var desks: [DiscoveredDesk] = []
    @Published private(set) var isScanning: Bool = false

    private var browser: NWBrowser?
    private let queue = DispatchQueue(label: "com.lanvid.intercom.discovery", qos: .utility)
    private var resolvedByKey: [String: DiscoveredDesk] = [:]
    private var resolvingByName: [String: NWConnection] = [:]
    private var sweepWork: DispatchWorkItem?

    func start() {
        stop()
        DispatchQueue.main.async { self.isScanning = true }
        startMdnsBrowser()
        runSubnetSweep()
    }

    func refresh() {
        runSubnetSweep()
    }

    func stop() {
        sweepWork?.cancel()
        sweepWork = nil
        browser?.cancel()
        browser = nil
        queue.async { [weak self] in
            guard let self else { return }
            for conn in self.resolvingByName.values { conn.cancel() }
            self.resolvingByName.removeAll()
        }
        DispatchQueue.main.async { self.isScanning = false }
    }

    private func upsertDesk(_ desk: DiscoveredDesk) {
        guard QrUriParser.isValidIPv4(desk.ip) else { return }
        if desk.ip.hasPrefix("169.254.") { return }
        if let own = Self.primaryIPv4Address(), desk.ip == own { return }

        queue.async { [weak self] in
            guard let self else { return }
            // Keep dedicated intercom metadata when both mDNS and LAN sweep find the same endpoint
            if let existing = self.resolvedByKey[desk.id], existing.role == "intercom", desk.role != "intercom" {
                return
            }
            self.resolvedByKey[desk.id] = desk
            let sorted = self.resolvedByKey.values.sorted { a, b in
                if a.role != b.role { return a.role == "intercom" }
                if a.port != b.port { return a.port == 5024 }
                return a.name.localizedCaseInsensitiveCompare(b.name) == .orderedAscending
            }
            DispatchQueue.main.async {
                self.desks = sorted
            }
        }
    }

    // MARK: - Bonjour mDNS (_lanvid._udp, forced IPv4)

    private func startMdnsBrowser() {
        let params = NWParameters.udp
        params.includePeerToPeer = false
        let desc = NWBrowser.Descriptor.bonjourWithTXTRecord(type: "_lanvid._udp", domain: nil)
        let b = NWBrowser(for: desc, using: params)
        b.browseResultsChangedHandler = { [weak self] results, _ in
            guard let self else { return }
            for res in results {
                guard case let .service(name, _, _, _) = res.endpoint else { continue }
                var role = "video"
                var txtIport: UInt16?
                var txtTport: UInt16?
                if case let .bonjour(txt) = res.metadata {
                    if let rv = txt["role"], !rv.isEmpty { role = rv.lowercased() }
                    if let ipStr = txt["iport"], let p = UInt16(ipStr), p > 0 { txtIport = p }
                    if let tpStr = txt["tport"], let p = UInt16(tpStr), p > 0 { txtTport = p }
                    // LanVid Monitor advertises its tally/intercom port as `tally=` instead of `tport=`.
                    if txtTport == nil, let tStr = txt["tally"], let p = UInt16(tStr), p > 0 { txtTport = p }
                }
                if role == "audio" || role == "camera" || role == "duo" { continue }
                let desiredPort: UInt16 = (role == "intercom")
                    ? (txtIport ?? txtTport ?? 5024)
                    : (txtTport ?? 5022)
                self.resolveEndpointIPv4(res.endpoint, serviceName: name, port: desiredPort, role: role)
            }
        }
        b.start(queue: queue)
        self.browser = b
    }

    private func resolveEndpointIPv4(_ endpoint: NWEndpoint, serviceName: String, port: UInt16, role: String) {
        if resolvingByName[serviceName] != nil { return }
        let params = NWParameters.udp
        if let ipOpts = params.defaultProtocolStack.internetProtocol as? NWProtocolIP.Options {
            ipOpts.version = .v4
        }
        let conn = NWConnection(to: endpoint, using: params)
        resolvingByName[serviceName] = conn
        conn.stateUpdateHandler = { [weak self, weak conn] st in
            guard let self else { return }
            switch st {
            case .ready:
                if let inner = conn?.currentPath?.remoteEndpoint,
                   case let .hostPort(host, epPort) = inner {
                    let ip = Self.cleanHostString("\(host)")
                    let finalPort = port > 0 ? port : epPort.rawValue
                    if QrUriParser.isValidIPv4(ip) {
                        self.upsertDesk(DiscoveredDesk(
                            ip: ip,
                            port: finalPort,
                            name: serviceName,
                            role: role,
                            source: "mDNS"
                        ))
                    }
                }
                conn?.cancel()
                self.resolvingByName.removeValue(forKey: serviceName)
            case .failed, .waiting, .cancelled:
                conn?.cancel()
                self.resolvingByName.removeValue(forKey: serviceName)
            default:
                break
            }
        }
        conn.start(queue: queue)
        queue.asyncAfter(deadline: .now() + 4.0) { [weak self, weak conn] in
            guard let self, let conn, self.resolvingByName[serviceName] === conn else { return }
            conn.cancel()
            self.resolvingByName.removeValue(forKey: serviceName)
        }
    }

    private static func cleanHostString(_ raw: String) -> String {
        var s = raw
        if let pct = s.firstIndex(of: "%") { s = String(s[..<pct]) }
        if s.hasPrefix("::ffff:") { s = String(s.dropFirst(7)) }
        return s.trimmingCharacters(in: .whitespacesAndNewlines)
    }

    // MARK: - Unicast /24 LAN Sweep (LVDS_PRB|<nonce> -> LVDS_RSP|<port>|<os>|<simd>|<name>|ROLE=...)

    private func runSubnetSweep() {
        sweepWork?.cancel()
        let work = DispatchWorkItem { [weak self] in
            guard let self else { return }
            let fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
            guard fd >= 0 else { return }
            defer { close(fd) }

            let curFlags = fcntl(fd, F_GETFL, 0)
            _ = fcntl(fd, F_SETFL, curFlags | O_NONBLOCK)

            let nonce = UInt32.random(in: 1...UInt32.max)
            let probe = Array("LVDS_PRB|\(nonce)".utf8)
            let ports: [UInt16] = [5025, 5023]

            var targets: [String] = []
            #if targetEnvironment(simulator)
            targets.append("127.0.0.1")
            #endif
            if let localIp = Self.primaryIPv4Address() {
                let octets = localIp.split(separator: ".").compactMap { Int($0) }
                if octets.count == 4 {
                    let prefix = "\(octets[0]).\(octets[1]).\(octets[2])."
                    let selfOctet = octets[3]
                    for h in 1...254 where h != selfOctet {
                        targets.append("\(prefix)\(h)")
                    }
                }
            }

            func drainReplies() {
                var rxBuf = [UInt8](repeating: 0, count: 512)
                for _ in 0..<32 {
                    var from = sockaddr_in()
                    var flen = socklen_t(MemoryLayout<sockaddr_in>.size)
                    let n = withUnsafeMutablePointer(to: &from) { fptr in
                        fptr.withMemoryRebound(to: sockaddr.self, capacity: 1) { sa in
                            recvfrom(fd, &rxBuf, rxBuf.count, 0, sa, &flen)
                        }
                    }
                    if n <= 0 { break }
                    let str = String(decoding: rxBuf.prefix(Int(n)), as: UTF8.self)
                    var ipBuf = [CChar](repeating: 0, count: Int(INET_ADDRSTRLEN))
                    var addrCopy = from.sin_addr
                    inet_ntop(AF_INET, &addrCopy, &ipBuf, socklen_t(INET_ADDRSTRLEN))
                    let senderIp = String(cString: ipBuf)
                    self.parseLanReply(str, senderIp: senderIp)
                }
            }

            for (idx, ip) in targets.enumerated() {
                var addr = sockaddr_in()
                addr.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
                addr.sin_family = sa_family_t(AF_INET)
                guard inet_pton(AF_INET, ip, &addr.sin_addr) == 1 else { continue }
                for p in ports {
                    addr.sin_port = p.bigEndian
                    _ = probe.withUnsafeBytes { ptr in
                        withUnsafePointer(to: &addr) { aptr in
                            aptr.withMemoryRebound(to: sockaddr.self, capacity: 1) { sa in
                                sendto(fd, ptr.baseAddress, ptr.count, 0, sa,
                                       socklen_t(MemoryLayout<sockaddr_in>.size))
                            }
                        }
                    }
                }
                if idx % 16 == 0 {
                    drainReplies()
                    usleep(4_000)
                }
            }

            for _ in 0..<25 {
                drainReplies()
                usleep(20_000)
            }
        }
        sweepWork = work
        queue.async(execute: work)
    }

    private func parseLanReply(_ text: String, senderIp: String) {
        // Exact LanVid Discovery format:
        // LVDS_RSP|<port>|<os>|<simd>|<device_name>[|ROLE=intercom][|TPORT=5022]|<nonce>
        guard text.hasPrefix("LVDS_RSP|") else { return }
        let parts = text.split(separator: "|", omittingEmptySubsequences: false).map(String.init)
        guard parts.count >= 5, let mainPort = UInt16(parts[1]), mainPort > 0 else { return }
        let devName = parts[4].isEmpty ? "LanVid Intercom" : parts[4]
        var role = "video"
        var tallyPort: UInt16 = 5022
        for extra in parts.dropFirst(5) {
            if extra.hasPrefix("ROLE=") {
                role = String(extra.dropFirst(5)).lowercased()
            } else if extra.hasPrefix("TPORT="), let p = UInt16(extra.dropFirst(6)), p > 0 {
                tallyPort = p
            }
        }
        if role == "audio" { return }
        let connectPort: UInt16 = (role == "intercom") ? mainPort : tallyPort
        upsertDesk(DiscoveredDesk(
            ip: senderIp,
            port: connectPort,
            name: devName,
            role: role,
            source: "LAN"
        ))
    }

    static func primaryIPv4Address() -> String? {
        var ifaddr: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&ifaddr) == 0, let first = ifaddr else { return nil }
        defer { freeifaddrs(ifaddr) }
        var cur: UnsafeMutablePointer<ifaddrs>? = first
        while let ptr = cur {
            let iface = ptr.pointee
            if iface.ifa_addr?.pointee.sa_family == UInt8(AF_INET) {
                let name = String(cString: iface.ifa_name)
                if name == "en0" || name == "en1" || name == "en2" {
                    var addr = [CChar](repeating: 0, count: Int(NI_MAXHOST))
                    getnameinfo(iface.ifa_addr, socklen_t(iface.ifa_addr.pointee.sa_len),
                                &addr, socklen_t(addr.count), nil, 0, NI_NUMERICHOST)
                    let ip = String(cString: addr)
                    if !ip.hasPrefix("127.") && !ip.hasPrefix("169.254.") { return ip }
                }
            }
            cur = iface.ifa_next
        }
        return nil
    }
}
