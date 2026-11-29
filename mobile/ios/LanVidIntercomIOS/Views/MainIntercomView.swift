import SwiftUI
import UIKit

struct MainIntercomView: View {
    @ObservedObject var engine: IntercomClientEngine
    @Environment(\.scenePhase) private var scenePhase
    @Environment(\.verticalSizeClass) private var verticalSizeClass
    @State private var showConnectSheet = false
    @State private var showSettingsSheet = false

    private var pal: StudioPalette { StudioPalette.forMode(engine.themeMode) }

    var body: some View {
        ZStack(alignment: .bottom) {
            pal.canvas.ignoresSafeArea()

            if verticalSizeClass == .compact {
                // Landscape layout: left studio status & groups, right giant tactile PTT deck
                HStack(spacing: 12) {
                    VStack(spacing: 10) {
                        topStatusBar
                        tallyAndIfbCard
                        isolatedGroupCard
                        noiseSuppressorBar
                    }
                    .frame(maxWidth: .infinity)

                    pttDeckCard(compact: true)
                        .frame(maxWidth: 320)
                }
                .padding(.horizontal, 14)
                .padding(.vertical, 8)
            } else {
                VStack(spacing: 12) {
                    topStatusBar
                    tallyAndIfbCard
                    isolatedGroupCard
                    pttDeckCard(compact: false)
                    noiseSuppressorBar
                }
                .padding(.horizontal, 16)
                .padding(.top, 8)
                .padding(.bottom, 12)
            }

            if let toast = engine.toastMessage {
                Text(toast)
                    .font(.system(size: 13, weight: .semibold))
                    .foregroundColor(pal.textPrimary)
                    .padding(.horizontal, 16)
                    .padding(.vertical, 10)
                    .background(pal.cardElevated)
                    .overlay(RoundedRectangle(cornerRadius: 12).stroke(pal.blue, lineWidth: 1))
                    .cornerRadius(12)
                    .shadow(color: .black.opacity(0.35), radius: 10, y: 4)
                    .padding(.bottom, 20)
                    .transition(.move(edge: .bottom).combined(with: .opacity))
            }
        }
        .animation(.easeInOut(duration: 0.2), value: engine.toastMessage)
        // Safety release: never allow PTT to stay stuck ON across rotation, backgrounding, or sheets
        .onChange(of: verticalSizeClass) { _ in
            if engine.pttHeld { engine.setPtt(false) }
        }
        .onChange(of: scenePhase) { phase in
            if phase != .active && engine.pttHeld { engine.setPtt(false) }
        }
        .onChange(of: showConnectSheet) { shown in
            if shown && engine.pttHeld { engine.setPtt(false) }
        }
        .onChange(of: showSettingsSheet) { shown in
            if shown && engine.pttHeld { engine.setPtt(false) }
        }
        .onReceive(NotificationCenter.default.publisher(for: UIApplication.willResignActiveNotification)) { _ in
            if engine.pttHeld { engine.setPtt(false) }
        }
        .onDisappear {
            if engine.pttHeld { engine.setPtt(false) }
        }
        .sheet(isPresented: $showConnectSheet) {
            ConnectDeskSheet(engine: engine)
        }
        .sheet(isPresented: $showSettingsSheet) {
            MobileSettingsSheet(engine: engine)
        }
    }

    // MARK: - Top Studio Bar
    private var topStatusBar: some View {
        HStack(spacing: 10) {
            // Connection pill (taps open Connect Desk sheet)
            Button {
                showConnectSheet = true
            } label: {
                HStack(spacing: 8) {
                    Circle()
                        .fill(engine.isConnected ? (engine.deskConfirmed ? pal.green : pal.amber) : pal.textMuted)
                        .frame(width: 9, height: 9)
                    VStack(alignment: .leading, spacing: 1) {
                        Text(engine.isConnected ? engine.connectedDeskName
                             : L10n.t(engine.lang, uk: "Підключити пульт", en: "Connect Desk"))
                            .font(.system(size: 14, weight: .semibold))
                            .foregroundColor(pal.textPrimary)
                            .lineLimit(1)
                        Text(engine.isConnected
                             ? (engine.deskConfirmed
                                ? "\(engine.connectedIp):\(engine.connectedPort) · \(engine.bitrateKbps)k \(engine.frameMs)ms FEC"
                                : "\(engine.connectedIp):\(engine.connectedPort) · " + L10n.t(engine.lang, uk: "очікування пульта…", en: "waiting for desk…"))
                             : L10n.t(engine.lang, uk: "Натисніть для пошуку в Wi-Fi", en: "Tap to discover on Wi-Fi"))
                            .font(.system(size: 11, weight: .medium, design: .monospaced))
                            .foregroundColor(engine.isConnected && !engine.deskConfirmed ? pal.amber : pal.textSecondary)
                            .lineLimit(1)
                    }
                    Image(systemName: "chevron.down")
                        .font(.system(size: 11, weight: .semibold))
                        .foregroundColor(pal.textMuted)
                }
                .padding(.horizontal, 12)
                .padding(.vertical, 8)
                .background(pal.card)
                .overlay(RoundedRectangle(cornerRadius: 12).stroke(
                    engine.isConnected ? pal.green.opacity(0.45) : pal.border, lineWidth: 1))
                .cornerRadius(12)
            }

            Spacer(minLength: 4)

            // Speaker / Earpiece toggle
            Button {
                engine.toggleSpeakerOutput()
            } label: {
                Image(systemName: engine.speakerOut ? "speaker.wave.2.fill" : "ear.fill")
                    .font(.system(size: 15, weight: .semibold))
                    .foregroundColor(engine.speakerOut ? pal.blue : pal.textSecondary)
                    .frame(width: 40, height: 40)
                    .background(engine.speakerOut ? pal.blue.opacity(0.16) : pal.card)
                    .overlay(RoundedRectangle(cornerRadius: 11).stroke(pal.border, lineWidth: 1))
                    .cornerRadius(11)
            }

            // Settings button
            Button {
                showSettingsSheet = true
            } label: {
                Image(systemName: "slider.horizontal.3")
                    .font(.system(size: 16, weight: .semibold))
                    .foregroundColor(pal.textPrimary)
                    .frame(width: 40, height: 40)
                    .background(pal.card)
                    .overlay(RoundedRectangle(cornerRadius: 11).stroke(pal.border, lineWidth: 1))
                    .cornerRadius(11)
            }
        }
    }

    // MARK: - Broadcast Tally Banner + Director IFB Meter
    private var tallyAndIfbCard: some View {
        let isPgm = engine.tallyState == .program
        let isPvw = engine.tallyState == .preview
        let bannerBg = isPgm ? pal.red : (isPvw ? pal.green : pal.card)
        let bannerFg: Color = (isPgm || isPvw) ? .white : pal.textPrimary
        let title = isPgm
            ? L10n.t(engine.lang, uk: "В ЕФІРІ · ON AIR", en: "PROGRAM · ON AIR")
            : (isPvw ? L10n.t(engine.lang, uk: "ПРЕВ'Ю · PVW", en: "PREVIEW · PVW")
                     : L10n.t(engine.lang, uk: "ОЧІКУВАННЯ · STBY", en: "STANDBY · STBY"))

        return VStack(spacing: 10) {
            HStack {
                VStack(alignment: .leading, spacing: 2) {
                    Text(title)
                        .font(.system(size: 18, weight: .heavy, design: .rounded))
                        .foregroundColor(bannerFg)
                    HStack(spacing: 6) {
                        Text(engine.assignedLabel.isEmpty ? engine.stationLabel : engine.assignedLabel)
                            .font(.system(size: 12, weight: .semibold))
                            .foregroundColor((isPgm || isPvw) ? .white.opacity(0.9) : pal.textSecondary)
                        if engine.recTrigger {
                            Text("● REC")
                                .font(.system(size: 11, weight: .bold))
                                .foregroundColor(.white)
                                .padding(.horizontal, 6)
                                .padding(.vertical, 2)
                                .background(Color.black.opacity(0.35))
                                .cornerRadius(5)
                        }
                    }
                }
                Spacer()
                // Live IFB speaking pill
                HStack(spacing: 6) {
                    Circle()
                        .fill(engine.directorSpeaking ? pal.amber : pal.textMuted)
                        .frame(width: 8, height: 8)
                    Text(engine.directorSpeaking
                         ? L10n.t(engine.lang, uk: "IFB АКТИВНИЙ", en: "IFB ACTIVE")
                         : L10n.t(engine.lang, uk: "ТИША", en: "IDLE"))
                        .font(.system(size: 11, weight: .bold))
                        .foregroundColor(engine.directorSpeaking ? pal.amber : ((isPgm || isPvw) ? .white.opacity(0.85) : pal.textSecondary))
                }
                .padding(.horizontal, 10)
                .padding(.vertical, 6)
                .background((isPgm || isPvw) ? Color.black.opacity(0.45) : pal.pillTrack)
                .cornerRadius(8)
            }

            // Live RX IFB VU bar
            VuMeterBar(
                dbfs: engine.listenMuted ? -120.0 : engine.rxPeakDbfs,
                tint: engine.directorSpeaking ? pal.amber : pal.green,
                track: (isPgm || isPvw) ? Color.black.opacity(0.28) : pal.pillTrack
            )
            .frame(height: 7)
        }
        .padding(14)
        .background(bannerBg)
        .overlay(RoundedRectangle(cornerRadius: 16).stroke(
            isPgm ? pal.red : (isPvw ? pal.green : (engine.directorSpeaking ? pal.amber : pal.border)),
            lineWidth: (isPgm || isPvw || engine.directorSpeaking) ? 1.8 : 1.0
        ))
        .cornerRadius(16)
    }

    // MARK: - Isolated Group Selector Card
    private var isolatedGroupCard: some View {
        let activeGrp = engine.activeGroup
        let accent = activeGrp != nil ? pal.groupColor(activeGrp!.colorIdx) : pal.textMuted

        return VStack(alignment: .leading, spacing: 10) {
            HStack {
                HStack(spacing: 7) {
                    Circle().fill(accent).frame(width: 9, height: 9)
                    Text(L10n.t(engine.lang, uk: "ІЗОЛЬОВАНА ГРУПА", en: "ISOLATED GROUP"))
                        .font(.system(size: 11, weight: .bold))
                        .foregroundColor(pal.textSecondary)
                }
                Spacer()
                Text(activeGrp != nil
                     ? (engine.groupPartylineEnabled
                        ? L10n.t(engine.lang, uk: "Ізоляція · Mix-Minus", en: "Isolated · Mix-Minus")
                        : L10n.t(engine.lang, uk: "Лише Режисер", en: "Director Only"))
                     : L10n.t(engine.lang, uk: "Лише Режисер", en: "Director Only"))
                    .font(.system(size: 11, weight: .medium))
                    .foregroundColor(activeGrp != nil ? accent : pal.textMuted)
            }

            if engine.groups.isEmpty {
                Text(engine.isConnected
                     ? L10n.t(engine.lang, uk: "Очікування списку груп від пульта режисера…",
                              en: "Syncing isolated groups from Director Desk…")
                     : L10n.t(engine.lang, uk: "Підключіться до пульта, щоб обрати ізольовану групу.",
                              en: "Connect to Director Desk to join an isolated group."))
                    .font(.system(size: 12))
                    .foregroundColor(pal.textMuted)
            } else {
                ScrollView(.horizontal, showsIndicators: false) {
                    HStack(spacing: 8) {
                        groupChip(
                            id: 0,
                            title: L10n.t(engine.lang, uk: "Без групи", en: "No Group"),
                            color: pal.textSecondary,
                            selected: engine.assignedGroupId == 0
                        )
                        ForEach(engine.groups) { grp in
                            groupChip(
                                id: grp.id,
                                title: "\(grp.name) (\(grp.memberCount))",
                                color: pal.groupColor(grp.colorIdx),
                                selected: engine.assignedGroupId == grp.id
                            )
                        }
                    }
                }
            }
        }
        .padding(14)
        .background(pal.card)
        .overlay(RoundedRectangle(cornerRadius: 15).stroke(
            activeGrp != nil ? accent.opacity(0.55) : pal.border, lineWidth: 1))
        .cornerRadius(15)
    }

    private func groupChip(id: UInt8, title: String, color: Color, selected: Bool) -> some View {
        Button {
            if engine.allowGroupSwitch {
                engine.joinGroup(id)
            } else {
                engine.showToast(L10n.t(engine.lang, uk: "Групу призначає режисер",
                                        en: "Group assigned by Director"))
            }
        } label: {
            HStack(spacing: 6) {
                Circle()
                    .fill(selected ? Color.white : color)
                    .frame(width: 7, height: 7)
                Text(title)
                    .font(.system(size: 13, weight: .semibold))
                    .foregroundColor(selected ? .white : color)
            }
            .padding(.horizontal, 12)
            .padding(.vertical, 8)
            .background(selected ? color : color.opacity(0.15))
            .overlay(RoundedRectangle(cornerRadius: 10).stroke(color.opacity(selected ? 1.0 : 0.45), lineWidth: 1))
            .cornerRadius(10)
        }
        .buttonStyle(.plain)
    }

    // MARK: - Giant Tactile PTT & Latch Deck
    private func pttDeckCard(compact: Bool) -> some View {
        let tx = engine.isTransmitting
        let pttColor = engine.micMuted ? pal.textMuted : (tx ? pal.red : pal.blue)
        let outerSize: CGFloat = compact ? 164 : 224
        let innerSize: CGFloat = compact ? 140 : 192

        return VStack(spacing: compact ? 10 : 14) {
            Spacer(minLength: compact ? 2 : 6)

            // Giant circular tactile PTT pad with native UIKit touch tracking
            // (handles touchesEnded, touchesCancelled, and window removal — never sticks ON!)
            ZStack {
                Circle()
                    .fill(pttColor.opacity(tx ? 0.22 : 0.11))
                    .frame(width: outerSize, height: outerSize)
                    .scaleEffect(tx ? 1.05 : 1.0)
                    .animation(.easeOut(duration: 0.15), value: tx)

                Circle()
                    .fill(tx ? pal.red : pal.cardElevated)
                    .frame(width: innerSize, height: innerSize)
                    .overlay(
                        Circle().stroke(tx ? pal.red : pttColor.opacity(0.80), lineWidth: tx ? 4 : 2.5)
                    )
                    .shadow(color: pttColor.opacity(tx ? 0.45 : 0.18), radius: tx ? 20 : 10)

                VStack(spacing: compact ? 4 : 7) {
                    Image(systemName: engine.micMuted ? "mic.slash.fill" : "mic.fill")
                        .font(.system(size: compact ? 30 : 40, weight: .bold))
                        .foregroundColor(tx ? .white : (engine.micMuted ? pal.red : pal.textPrimary))
                    Text(engine.micMuted
                         ? L10n.t(engine.lang, uk: "МІК ВИМК", en: "MIC MUTED")
                         : (tx ? L10n.t(engine.lang, uk: "ПЕРЕДАЧА", en: "LIVE TX")
                               : L10n.t(engine.lang, uk: "ТРИМАЙТЕ PTT", en: "HOLD TO TALK")))
                        .font(.system(size: compact ? 13 : 15, weight: .heavy, design: .rounded))
                        .foregroundColor(tx ? .white : pal.textPrimary)
                    if let grp = engine.activeGroup {
                        Text(grp.name)
                            .font(.system(size: compact ? 11 : 12, weight: .semibold))
                            .foregroundColor(tx ? .white.opacity(0.92) : pal.groupColor(grp.colorIdx))
                    }
                }
                .allowsHitTesting(false)

                PttTouchOverlay { pressed in
                    engine.setPtt(pressed)
                }
                .frame(width: outerSize, height: outerSize)
            }
            .frame(width: outerSize, height: outerSize)

            Spacer(minLength: compact ? 2 : 6)

            // Live TX VU meter bar
            VuMeterBar(
                dbfs: engine.micMuted ? -120.0 : engine.txPeakDbfs,
                tint: tx ? pal.red : pal.blue,
                track: pal.pillTrack
            )
            .frame(height: 6)
            .padding(.horizontal, 6)

            // 4 broadcast action keys: LATCH | CHIME | MIC MUTE | IFB MUTE
            HStack(spacing: 8) {
                actionButton(
                    icon: "lock.fill",
                    label: L10n.t(engine.lang, uk: "LATCH", en: "LATCH"),
                    active: engine.latchActive,
                    accent: pal.blue
                ) { engine.toggleLatch() }

                actionButton(
                    icon: "bell.fill",
                    label: L10n.t(engine.lang, uk: "ВИКЛИК", en: "CHIME"),
                    active: engine.chimeActive,
                    accent: pal.amber
                ) { engine.triggerCallChime() }

                actionButton(
                    icon: engine.micMuted ? "mic.slash.fill" : "mic.fill",
                    label: L10n.t(engine.lang, uk: "МІК", en: "MIC"),
                    active: engine.micMuted,
                    accent: pal.red
                ) { engine.toggleMicMute() }

                actionButton(
                    icon: engine.listenMuted ? "speaker.slash.fill" : "headphones",
                    label: L10n.t(engine.lang, uk: "ІФБ", en: "IFB"),
                    active: engine.listenMuted,
                    accent: pal.red
                ) { engine.toggleListenMute() }
            }
        }
        .padding(16)
        .background(pal.card)
        .overlay(RoundedRectangle(cornerRadius: 18).stroke(tx ? pal.red.opacity(0.6) : pal.border, lineWidth: 1))
        .cornerRadius(18)
    }

    private func actionButton(icon: String, label: String, active: Bool, accent: Color,
                              action: @escaping () -> Void) -> some View {
        Button(action: action) {
            VStack(spacing: 5) {
                Image(systemName: icon)
                    .font(.system(size: 16, weight: .semibold))
                Text(label)
                    .font(.system(size: 11, weight: .bold))
            }
            .foregroundColor(active ? .white : pal.textSecondary)
            .frame(maxWidth: .infinity)
            .frame(height: 54)
            .background(active ? accent : pal.pillTrack)
            .overlay(RoundedRectangle(cornerRadius: 12).stroke(active ? accent : pal.border, lineWidth: 1))
            .cornerRadius(12)
        }
        .buttonStyle(.plain)
    }

    // MARK: - Bottom STFT Noise Suppressor & Low-BW Telemetry Strip
    private var noiseSuppressorBar: some View {
        VStack(spacing: 8) {
            HStack(spacing: 8) {
                Button {
                    engine.nrEnabled.toggle()
                    engine.applyAudioAndVoiceConfig()
                } label: {
                    Text(engine.nrEnabled ? "NR \(Int(engine.nrIntensity * 100))%" : "NR OFF")
                        .font(.system(size: 11, weight: .bold, design: .monospaced))
                        .foregroundColor(engine.nrEnabled ? pal.purple : pal.textMuted)
                        .padding(.horizontal, 9)
                        .padding(.vertical, 5)
                        .background(engine.nrEnabled ? pal.purple.opacity(0.18) : pal.pillTrack)
                        .overlay(RoundedRectangle(cornerRadius: 7).stroke(
                            engine.nrEnabled ? pal.purple.opacity(0.6) : pal.border, lineWidth: 1))
                        .cornerRadius(7)
                }
                .buttonStyle(.plain)

                Slider(value: $engine.nrIntensity, in: 0...1) { _ in
                    engine.nrEnabled = engine.nrIntensity > 0.01
                    engine.applyAudioAndVoiceConfig()
                }
                .tint(pal.purple)

                Text(String(format: "↑%.0f ↓%.0f kbps", engine.stats.txKbps, engine.stats.rxKbps))
                    .font(.system(size: 11, weight: .semibold, design: .monospaced))
                    .foregroundColor(pal.textSecondary)
                    .lineLimit(1)
            }
        }
        .padding(.horizontal, 14)
        .padding(.vertical, 10)
        .background(pal.card)
        .overlay(RoundedRectangle(cornerRadius: 14).stroke(pal.border, lineWidth: 1))
        .cornerRadius(14)
    }
}

struct VuMeterBar: View {
    let dbfs: Float
    let tint: Color
    let track: Color

    private var norm: CGFloat {
        let clamped = max(-60.0, min(0.0, Double(dbfs)))
        return CGFloat((clamped + 60.0) / 60.0)
    }

    var body: some View {
        GeometryReader { geo in
            ZStack(alignment: .leading) {
                Capsule().fill(track)
                Capsule()
                    .fill(tint)
                    .frame(width: max(0, geo.size.width * norm))
                    .animation(.linear(duration: 0.06), value: norm)
            }
        }
    }
}

/// Native UIKit circular touch tracker for Push-to-Talk.
/// Unlike SwiftUI `DragGesture` (which silently drops `.onEnded` on rotation, Notification/Control
/// Center, or system gesture interruption), UIKit ALWAYS delivers `touchesEnded`, `touchesCancelled`,
/// or `willMove(toWindow: nil)` so PTT can never remain stuck ON.
private struct PttTouchOverlay: UIViewRepresentable {
    let onPressChanged: (Bool) -> Void

    func makeUIView(context: Context) -> PttTouchView {
        let v = PttTouchView()
        v.onPressChanged = onPressChanged
        return v
    }

    func updateUIView(_ uiView: PttTouchView, context: Context) {
        uiView.onPressChanged = onPressChanged
    }

    final class PttTouchView: UIView {
        var onPressChanged: ((Bool) -> Void)?
        private var activeTouches = Set<UITouch>()
        private var isPressed = false

        override init(frame: CGRect) {
            super.init(frame: frame)
            backgroundColor = .clear
            isMultipleTouchEnabled = false
            isExclusiveTouch = true
        }

        required init?(coder: NSCoder) {
            fatalError("init(coder:) has not been implemented")
        }

        override func point(inside point: CGPoint, with event: UIEvent?) -> Bool {
            let r = min(bounds.width, bounds.height) * 0.5
            let dx = point.x - bounds.midX
            let dy = point.y - bounds.midY
            return (dx * dx + dy * dy) <= (r * r)
        }

        private func updatePressedState() {
            let nowPressed = !activeTouches.isEmpty
            if nowPressed != isPressed {
                isPressed = nowPressed
                onPressChanged?(nowPressed)
            }
        }

        override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
            activeTouches.formUnion(touches)
            updatePressedState()
        }

        override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
            activeTouches.subtract(touches)
            updatePressedState()
        }

        override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
            activeTouches.subtract(touches)
            updatePressedState()
        }

        override func layoutSubviews() {
            super.layoutSubviews()
            if !activeTouches.isEmpty {
                activeTouches = activeTouches.filter { $0.phase != .ended && $0.phase != .cancelled }
                updatePressedState()
            }
        }

        override func willMove(toWindow newWindow: UIWindow?) {
            super.willMove(toWindow: newWindow)
            if newWindow == nil && !activeTouches.isEmpty {
                activeTouches.removeAll()
                updatePressedState()
            }
        }
    }
}
