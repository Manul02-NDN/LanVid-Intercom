import Foundation
import LanVidCore
import SwiftUI
import UIKit

/// Main mobile intercom client engine bridging SwiftUI <-> LanVidCore C ABI (`LVSP v1`).
/// Shares the exact same wire protocol (`kTallyState`, `kIntercomAudio`, `kIntercomGroupSync`)
/// with the macOS / Windows / Linux Desktop Director Desk and Android mobile app.
@MainActor
final class IntercomClientEngine: ObservableObject {
    // Persisted user preferences
    @AppStorage("lvi_station_label") var stationLabel: String = "iPhone OP"
    @AppStorage("lvi_last_ip") var lastStudioIp: String = ""
    @AppStorage("lvi_last_port") var lastStudioPort: Int = 5024
    @AppStorage("lvi_last_desk_name") var lastDeskName: String = "LanVid Intercom"
    @AppStorage("lvi_theme") var themeRaw: String = AppThemeMode.dark.rawValue
    @AppStorage("lvi_lang") var langRaw: String = AppLang.uk.rawValue
    @AppStorage("lvi_nr_enabled") var nrEnabled: Bool = true
    @AppStorage("lvi_nr_intensity_v2") var nrIntensity: Double = 0.30
    @AppStorage("lvi_mic_gain") var micGain: Double = 1.0
    @AppStorage("lvi_rx_volume") var rxVolume: Double = 1.0
    @AppStorage("lvi_speaker_out") var speakerOut: Bool = true
    @AppStorage("lvi_bitrate_kbps") var bitrateKbps: Int = 16
    @AppStorage("lvi_frame_ms") var frameMs: Int = 20
    @AppStorage("lvi_inband_fec") var inbandFec: Bool = true
    @AppStorage("lvi_dtx_v2") var dtxEnabled: Bool = false
    @AppStorage("lvi_speech_clarity") var speechClarity: Bool = true
    @AppStorage("lvi_wifi_redundancy") var wifiRedundancy: Bool = true

    var themeMode: AppThemeMode {
        get { AppThemeMode(rawValue: themeRaw) ?? .dark }
        set { themeRaw = newValue.rawValue; objectWillChange.send() }
    }

    var lang: AppLang {
        get { AppLang(rawValue: langRaw) ?? .uk }
        set { langRaw = newValue.rawValue; objectWillChange.send() }
    }

    // Live intercom state
    @Published var isConnected: Bool = false
    @Published var deskConfirmed: Bool = false
    @Published var connectedIp: String = ""
    @Published var connectedPort: UInt16 = 5024
    @Published var connectedDeskName: String = ""
    @Published var assignedLabel: String = ""
    @Published var tallyState: TallyState = .standby
    @Published var recTrigger: Bool = false
    @Published var directorSpeaking: Bool = false

    @Published var pttHeld: Bool = false
    @Published var latchActive: Bool = false
    @Published var micMuted: Bool = false
    @Published var listenMuted: Bool = false
    @Published var chimeActive: Bool = false

    @Published var txPeakDbfs: Float = -120.0
    @Published var rxPeakDbfs: Float = -120.0
    @Published var nrReductionDb: Float = 0.0

    // Isolated Groups synced from Director Desk
    @Published var assignedGroupId: UInt8 = 0
    @Published var allowGroupSwitch: Bool = true
    @Published var groupPartylineEnabled: Bool = true
    @Published var groups: [IsolatedGroup] = []

    // Live network & speech telemetry
    @Published var stats = MobileVoiceStats()
    @Published var toastMessage: String?

    let discovery = LanIntercomDiscovery()

    // Non-main-actor native handle guarded by sdkLock
    nonisolated(unsafe) private var sdkHandle: OpaquePointer?
    private let sdkLock = NSLock()
    private let pollQueue = DispatchQueue(label: "com.lanvid.intercom.poll", qos: .userInteractive)
    private var pollTimer: DispatchSourceTimer?
    private var uiTimer: Timer?
    private let audio = MobileAudioController()

    private var prevTxBytes: UInt64 = 0
    private var prevRxBytes: UInt64 = 0
    private var prevRateTime = Date()
    private var demoMode = false

    // Atomic mirrors read/written by real-time audio callbacks (zero allocations on audio thread!)
    nonisolated(unsafe) private var talkActiveMirror: Bool = false
    nonisolated(unsafe) private var listenMutedMirror: Bool = false
    nonisolated(unsafe) private var txPeakMirror: Float = -120.0
    nonisolated(unsafe) private var rxPeakMirror: Float = -120.0
    nonisolated(unsafe) private var chimeActiveMirror: Bool = false

    var isTransmitting: Bool {
        !micMuted && (pttHeld || latchActive || chimeActive)
    }

    var activeGroup: IsolatedGroup? {
        groups.first(where: { $0.id == assignedGroupId })
    }

    init() {
        UIDevice.current.isBatteryMonitoringEnabled = true
        _ = lv_init()

        if ProcessInfo.processInfo.arguments.contains("--demo-ui") {
            enableDemoPreview()
        } else {
            discovery.start()
        }
    }

    deinit {
        sdkLock.lock()
        if let h = sdkHandle {
            lv_tally_intercom_destroy(h)
            sdkHandle = nil
        }
        sdkLock.unlock()
    }

    private func enableDemoPreview() {
        demoMode = true
        isConnected = true
        deskConfirmed = true
        connectedIp = "198.51.100.14"
        connectedPort = 5024
        connectedDeskName = "Studio Desk (macOS)"
        assignedLabel = "iPhone 18 · CAM 1"
        tallyState = .preview
        directorSpeaking = true
        txPeakDbfs = -18.0
        rxPeakDbfs = -14.0
        nrReductionDb = 11.4
        assignedGroupId = 1
        allowGroupSwitch = true
        groupPartylineEnabled = true
        groups = [
            IsolatedGroup(id: 1, colorIdx: 2, memberCount: 3, speakingCount: 1, name: "Камери"),
            IsolatedGroup(id: 2, colorIdx: 3, memberCount: 2, speakingCount: 0, name: "Світло"),
            IsolatedGroup(id: 3, colorIdx: 1, memberCount: 2, speakingCount: 0, name: "Звук"),
            IsolatedGroup(id: 4, colorIdx: 0, memberCount: 1, speakingCount: 0, name: "Сцена"),
        ]
        stats = MobileVoiceStats(
            txKbps: 18.4, rxKbps: 24.2, txPackets: 1420, rxPackets: 1890,
            fecRecovered: 3, plcConcealed: 0, duplicatesDropped: 18,
            bitrateKbps: 16, frameMs: 20
        )
    }

    func connect(ip: String, port: UInt16, deskName: String? = nil) {
        demoMode = false
        disconnect()

        let cleanIp = ip.trimmingCharacters(in: .whitespacesAndNewlines)
        guard QrUriParser.isValidIPv4(cleanIp) else {
            showToast(L10n.t(lang, uk: "Некоректна IPv4 адреса: \(cleanIp)",
                             en: "Invalid IPv4 address: \(cleanIp)"))
            return
        }
        let usePort = port > 0 ? port : 5024
        let uniqueId = UInt32.random(in: 100_000...999_999)
        let label = stationLabel.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
            ? UIDevice.current.name : stationLabel

        let handle: OpaquePointer? = cleanIp.withCString { ipPtr in
            label.withCString { lblPtr in
                lv_tally_intercom_create_camera(ipPtr, usePort, uniqueId, lblPtr)
            }
        }
        guard let handle else {
            showToast(L10n.t(lang, uk: "Помилка підключення до \(cleanIp):\(usePort)",
                             en: "Failed to connect to \(cleanIp):\(usePort)"))
            return
        }

        // Configure ultra-low-bandwidth, high-intelligibility speech profile + Wi-Fi 1+1
        lv_intercom_set_voice_profile(
            handle, Int32(bitrateKbps * 1000), Int32(frameMs),
            inbandFec ? 1 : 0, dtxEnabled ? 1 : 0
        )
        lv_tally_intercom_set_wifi_redundancy(handle, wifiRedundancy ? 1 : 0, 1500)

        let rawSelf = Unmanaged.passUnretained(self).toOpaque()
        lv_camera_set_tally_callback(handle, { statePtr, ctx in
            guard let statePtr, let ctx else { return }
            let engine = Unmanaged<IntercomClientEngine>.fromOpaque(ctx).takeUnretainedValue()
            let st = statePtr.pointee
            let labelStr = withUnsafePointer(to: st.camera_label) { ptr in
                ptr.withMemoryRebound(to: CChar.self, capacity: 24) { String(cString: $0) }
            }
            let tally = TallyState(rawValue: st.tally_state) ?? .standby
            let rec = (st.flags & 0x01) != 0
            Task { @MainActor in
                engine.deskConfirmed = true
                engine.tallyState = tally
                engine.recTrigger = rec
                if !labelStr.isEmpty { engine.assignedLabel = labelStr }
            }
        }, rawSelf)

        lv_intercom_set_group_sync_callback(handle, { gsPtr, ctx in
            guard let gsPtr, let ctx else { return }
            let engine = Unmanaged<IntercomClientEngine>.fromOpaque(ctx).takeUnretainedValue()
            let gs = gsPtr.pointee
            let assigned = gs.assigned_group_id
            let allowSw = (gs.flags & UInt8(LV_GROUP_SYNC_FLAG_ALLOW_SWITCH)) != 0
            let partyline = (gs.flags & UInt8(LV_GROUP_SYNC_FLAG_PARTYLINE)) != 0
            let count = min(Int(gs.group_count), Int(LV_MAX_INTERCOM_GROUPS))
            var parsed: [IsolatedGroup] = []
            withUnsafePointer(to: gs.groups) { tuplePtr in
                tuplePtr.withMemoryRebound(to: LV_IntercomGroupEntry.self, capacity: Int(LV_MAX_INTERCOM_GROUPS)) { arr in
                    for i in 0..<count {
                        let e = arr[i]
                        if e.id == 0 { continue }
                        let nm = withUnsafePointer(to: e.name) { np in
                            np.withMemoryRebound(to: CChar.self, capacity: 20) { String(cString: $0) }
                        }
                        parsed.append(IsolatedGroup(
                            id: e.id,
                            colorIdx: e.color_idx,
                            memberCount: e.member_count,
                            speakingCount: e.speaking_count,
                            name: nm.isEmpty ? "Group \(e.id)" : nm
                        ))
                    }
                }
            }
            Task { @MainActor in
                engine.deskConfirmed = true
                engine.assignedGroupId = assigned
                engine.allowGroupSwitch = allowSw
                engine.groupPartylineEnabled = partyline
                engine.groups = parsed
            }
        }, rawSelf)

        sdkLock.lock()
        sdkHandle = handle
        sdkLock.unlock()

        connectedIp = cleanIp
        connectedPort = usePort
        connectedDeskName = deskName?.isEmpty == false ? deskName! : "LanVid Intercom"
        assignedLabel = label
        lastStudioIp = cleanIp
        lastStudioPort = Int(usePort)
        lastDeskName = connectedDeskName
        isConnected = true
        deskConfirmed = false
        discovery.stop()  // suspend active Wi-Fi scanning during live voice for zero radio jitter
        UIApplication.shared.isIdleTimerDisabled = true

        applyAudioAndVoiceConfig()
        startAudioBridge()
        startPollLoop()

        showToast(L10n.t(lang, uk: "Підключено до \(connectedDeskName)",
                         en: "Connected to \(connectedDeskName)"))
    }

    func disconnect() {
        pollTimer?.cancel()
        pollTimer = nil
        uiTimer?.invalidate()
        uiTimer = nil
        audio.stop()

        sdkLock.lock()
        if let h = sdkHandle {
            lv_camera_set_tally_callback(h, nil, nil)
            lv_intercom_set_group_sync_callback(h, nil, nil)
            lv_tally_intercom_destroy(h)
            sdkHandle = nil
        }
        sdkLock.unlock()

        isConnected = false
        deskConfirmed = false
        pttHeld = false
        latchActive = false
        directorSpeaking = false
        tallyState = .standby
        recTrigger = false
        talkActiveMirror = false
        txPeakDbfs = -120.0
        rxPeakDbfs = -120.0
        txPeakMirror = -120.0
        rxPeakMirror = -120.0
        chimeActiveMirror = false
        UIApplication.shared.isIdleTimerDisabled = false
        discovery.start()
    }

    func setPtt(_ held: Bool) {
        if pttHeld == held { return }
        pttHeld = held
        if held {
            UIImpactFeedbackGenerator(style: .medium).impactOccurred()
        } else {
            UIImpactFeedbackGenerator(style: .light).impactOccurred()
        }
        syncIntercomState()
    }

    func toggleLatch() {
        latchActive.toggle()
        UIImpactFeedbackGenerator(style: .medium).impactOccurred()
        syncIntercomState()
    }

    func toggleMicMute() {
        micMuted.toggle()
        syncIntercomState()
    }

    func toggleListenMute() {
        listenMuted.toggle()
        listenMutedMirror = listenMuted
        syncIntercomState()
    }

    func toggleSpeakerOutput() {
        speakerOut.toggle()
        audio.setSpeakerOutput(speakerOut)
    }

    func triggerCallChime() {
        audio.triggerChime()
        chimeActive = true
        UIImpactFeedbackGenerator(style: .rigid).impactOccurred()
        syncIntercomState()
        showToast(L10n.t(lang, uk: "Сигнал виклику надіслано", en: "Call alert chime sent"))
    }

    func joinGroup(_ groupId: UInt8) {
        if demoMode {
            assignedGroupId = groupId
            UIImpactFeedbackGenerator(style: .light).impactOccurred()
            return
        }
        guard allowGroupSwitch else { return }
        sdkLock.lock()
        if let h = sdkHandle {
            lv_intercom_request_group_join(h, groupId)
        }
        sdkLock.unlock()
        assignedGroupId = groupId
        UIImpactFeedbackGenerator(style: .light).impactOccurred()
    }

    func applyAudioAndVoiceConfig() {
        audio.configureDsp(
            micGain: Float(micGain),
            nrEnabled: nrEnabled,
            nrIntensity: Float(nrIntensity),
            speechClarity: speechClarity
        )
        audio.setSpeakerOutput(speakerOut)
        sdkLock.lock()
        if let h = sdkHandle {
            lv_intercom_set_voice_profile(
                h, Int32(bitrateKbps * 1000), Int32(frameMs),
                inbandFec ? 1 : 0, dtxEnabled ? 1 : 0
            )
            lv_tally_intercom_set_wifi_redundancy(h, wifiRedundancy ? 1 : 0, 1500)
        }
        sdkLock.unlock()
        syncIntercomState()
    }

    func handleIncomingUrl(_ url: URL) {
        if let parsed = QrUriParser.parse(url.absoluteString) {
            connect(ip: parsed.ip, port: parsed.port, deskName: parsed.name)
        }
    }

    private func syncIntercomState() {
        let tx = !micMuted && (pttHeld || latchActive || chimeActive)
        talkActiveMirror = tx
        listenMutedMirror = listenMuted
        sdkLock.lock()
        if let h = sdkHandle {
            lv_intercom_set_state(h, tx ? 1 : 0, listenMuted ? 1 : 0, Float(rxVolume), 0.0)
        }
        sdkLock.unlock()
    }

    private func startAudioBridge() {
        audio.onMicSamples = { [weak self] samples, count, peakDb, chimeNow in
            guard let self else { return }
            self.txPeakMirror = peakDb
            self.chimeActiveMirror = chimeNow
            let sendNow = self.talkActiveMirror || chimeNow
            if sendNow {
                self.sdkLock.lock()
                if let h = self.sdkHandle {
                    lv_intercom_push_mic_pcm(h, samples, Int32(count))
                }
                self.sdkLock.unlock()
            }
        }

        audio.onPullRxSamples = { [weak self] outBuf, frames in
            guard let self else { return 0 }
            if self.listenMutedMirror {
                memset(outBuf, 0, frames * MemoryLayout<Float>.size)
                return 0
            }
            self.sdkLock.lock()
            var got: Int32 = 0
            if let h = self.sdkHandle {
                got = lv_intercom_pull_rx_pcm(h, outBuf, Int32(frames))
            }
            self.sdkLock.unlock()
            return Int(got)
        }

        audio.onRxPeakDbfs = { [weak self] db in
            self?.rxPeakMirror = db
        }

        audio.start()
    }

    private func startPollLoop() {
        prevTxBytes = 0
        prevRxBytes = 0
        prevRateTime = Date()

        let timer = DispatchSource.makeTimerSource(queue: pollQueue)
        timer.schedule(deadline: .now(), repeating: .milliseconds(4), leeway: .milliseconds(1))
        timer.setEventHandler { [weak self] in
            guard let self else { return }
            self.sdkLock.lock()
            if let h = self.sdkHandle {
                lv_tally_intercom_poll(h)
            }
            self.sdkLock.unlock()
        }
        timer.resume()
        pollTimer = timer

        uiTimer = Timer.scheduledTimer(withTimeInterval: 0.10, repeats: true) { [weak self] _ in
            Task { @MainActor in
                self?.refreshTelemetryTick()
            }
        }
    }

    private func refreshTelemetryTick() {
        guard isConnected, !demoMode else { return }
        txPeakDbfs = txPeakMirror
        rxPeakDbfs = rxPeakMirror
        if chimeActive && !chimeActiveMirror {
            chimeActive = false
            syncIntercomState()
        }
        var st = LV_IntercomStats()
        var vm = LV_IntercomVoiceMetrics()
        let batt = UIDevice.current.batteryLevel
        let battPct: UInt8 = batt >= 0 ? UInt8(min(100, max(0, Int(batt * 100)))) : 100
        let tempC: Int8 = {
            switch ProcessInfo.processInfo.thermalState {
            case .nominal: return 31
            case .fair: return 37
            case .serious: return 42
            case .critical: return 47
            @unknown default: return 32
            }
        }()

        sdkLock.lock()
        if let h = sdkHandle {
            lv_tally_intercom_update_camera_telemetry(h, battPct, tempC)
            lv_tally_intercom_get_stats(h, &st)
            lv_intercom_get_voice_metrics(h, &vm)
        }
        sdkLock.unlock()

        let now = Date()
        let dt = max(0.05, now.timeIntervalSince(prevRateTime))
        let dtx = vm.tx_bytes >= prevTxBytes ? (vm.tx_bytes - prevTxBytes) : 0
        let drx = vm.rx_bytes >= prevRxBytes ? (vm.rx_bytes - prevRxBytes) : 0
        prevTxBytes = vm.tx_bytes
        prevRxBytes = vm.rx_bytes
        prevRateTime = now

        directorSpeaking = (st.director_speaking != 0)
        nrReductionDb = audio.nrReductionDb()
        stats = MobileVoiceStats(
            txKbps: Double(dtx) * 8.0 / (dt * 1000.0),
            rxKbps: Double(drx) * 8.0 / (dt * 1000.0),
            txPackets: st.tx_packets,
            rxPackets: st.rx_packets,
            fecRecovered: vm.fec_recovered,
            plcConcealed: vm.plc_concealed,
            duplicatesDropped: st.duplicates_dropped,
            bitrateKbps: Int(vm.bitrate_bps / 1000),
            frameMs: Int(vm.frame_ms)
        )
    }

    func showToast(_ msg: String) {
        toastMessage = msg
        DispatchQueue.main.asyncAfter(deadline: .now() + 2.4) { [weak self] in
            if self?.toastMessage == msg { self?.toastMessage = nil }
        }
    }
}
