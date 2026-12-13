import AVFoundation
import SwiftUI

struct ConnectDeskSheet: View {
    @ObservedObject var engine: IntercomClientEngine
    @Environment(\.dismiss) private var dismiss

    @State private var manualIp: String = ""
    @State private var manualPort: String = "5024"
    @State private var showQrScanner = false

    private var pal: StudioPalette { StudioPalette.forMode(engine.themeMode) }

    var body: some View {
        NavigationStack {
            ZStack {
                pal.canvas.ignoresSafeArea()
                ScrollView {
                    VStack(spacing: 16) {
                        // Active connection card
                        if engine.isConnected {
                            HStack {
                                VStack(alignment: .leading, spacing: 3) {
                                    Text(engine.connectedDeskName)
                                        .font(.system(size: 15, weight: .bold))
                                        .foregroundColor(pal.textPrimary)
                                    Text("\(engine.connectedIp):\(engine.connectedPort)")
                                        .font(.system(size: 12, design: .monospaced))
                                        .foregroundColor(pal.green)
                                }
                                Spacer()
                                Button {
                                    engine.disconnect()
                                } label: {
                                    Text(L10n.t(engine.lang, uk: "Відключити", en: "Disconnect"))
                                        .font(.system(size: 13, weight: .semibold))
                                        .foregroundColor(pal.red)
                                        .padding(.horizontal, 12)
                                        .padding(.vertical, 7)
                                        .background(pal.red.opacity(0.15))
                                        .cornerRadius(9)
                                }
                            }
                            .padding(14)
                            .background(pal.card)
                            .overlay(RoundedRectangle(cornerRadius: 14).stroke(pal.green.opacity(0.5), lineWidth: 1))
                            .cornerRadius(14)
                        }

                        // Discovered LAN Desks
                        VStack(alignment: .leading, spacing: 10) {
                            HStack {
                                Text(L10n.t(engine.lang, uk: "Знайдені пульти у Wi-Fi / LAN",
                                            en: "Discovered Desks on Wi-Fi / LAN"))
                                    .font(.system(size: 13, weight: .bold))
                                    .foregroundColor(pal.textSecondary)
                                Spacer()
                                Button {
                                    engine.discovery.refresh()
                                } label: {
                                    Label(L10n.t(engine.lang, uk: "Оновити", en: "Scan"),
                                          systemImage: "arrow.clockwise")
                                        .font(.system(size: 12, weight: .semibold))
                                        .foregroundColor(pal.blue)
                                }
                            }

                            if engine.discovery.desks.isEmpty {
                                Text(L10n.t(engine.lang,
                                            uk: "Пульти не знайдено. Переконайтесь, що телефон і ПК в одній Wi-Fi мережі, або введіть IP нижче.",
                                            en: "No desks found yet. Ensure phone and computer are on the same Wi-Fi, or enter IP below."))
                                    .font(.system(size: 12))
                                    .foregroundColor(pal.textMuted)
                                    .padding(.vertical, 8)
                            } else {
                                ForEach(engine.discovery.desks) { desk in
                                    Button {
                                        engine.connect(ip: desk.ip, port: desk.port, deskName: desk.name)
                                        dismiss()
                                    } label: {
                                        HStack {
                                            VStack(alignment: .leading, spacing: 3) {
                                                HStack(spacing: 6) {
                                                    Text(desk.name)
                                                        .font(.system(size: 15, weight: .semibold))
                                                        .foregroundColor(pal.textPrimary)
                                                    Text(desk.role == "intercom" ? "INTERCOM" : "OBS/VIDEO")
                                                        .font(.system(size: 10, weight: .bold))
                                                        .foregroundColor(desk.role == "intercom" ? pal.green : pal.amber)
                                                        .padding(.horizontal, 6)
                                                        .padding(.vertical, 2)
                                                        .background((desk.role == "intercom" ? pal.green : pal.amber).opacity(0.16))
                                                        .cornerRadius(5)
                                                }
                                                Text("\(desk.ip):\(desk.port) · \(desk.source)")
                                                    .font(.system(size: 12, design: .monospaced))
                                                    .foregroundColor(pal.textSecondary)
                                            }
                                            Spacer()
                                            Text(L10n.t(engine.lang, uk: "Підключити", en: "Connect"))
                                                .font(.system(size: 13, weight: .bold))
                                                .foregroundColor(.white)
                                                .padding(.horizontal, 12)
                                                .padding(.vertical, 7)
                                                .background(pal.blue)
                                                .cornerRadius(9)
                                        }
                                        .padding(12)
                                        .background(pal.cardElevated)
                                        .cornerRadius(12)
                                    }
                                    .buttonStyle(.plain)
                                }
                            }
                        }
                        .padding(14)
                        .background(pal.card)
                        .overlay(RoundedRectangle(cornerRadius: 14).stroke(pal.border, lineWidth: 1))
                        .cornerRadius(14)

                        // Manual IP:Port & QR Scan
                        VStack(alignment: .leading, spacing: 10) {
                            Text(L10n.t(engine.lang, uk: "Ручне підключення або QR-код",
                                        en: "Manual IP:Port or QR Code"))
                                .font(.system(size: 13, weight: .bold))
                                .foregroundColor(pal.textSecondary)

                            HStack(spacing: 8) {
                                TextField("198.51.100.10", text: $manualIp)
                                    .keyboardType(.numbersAndPunctuation)
                                    .textInputAutocapitalization(.never)
                                    .autocorrectionDisabled()
                                    .padding(10)
                                    .background(pal.cardElevated)
                                    .foregroundColor(pal.textPrimary)
                                    .cornerRadius(10)

                                TextField("5024", text: $manualPort)
                                    .keyboardType(.numberPad)
                                    .frame(width: 78)
                                    .padding(10)
                                    .background(pal.cardElevated)
                                    .foregroundColor(pal.textPrimary)
                                    .cornerRadius(10)
                            }

                            HStack(spacing: 10) {
                                Button {
                                    let p = UInt16(manualPort) ?? 5024
                                    engine.connect(ip: manualIp, port: p)
                                    dismiss()
                                } label: {
                                    Text(L10n.t(engine.lang, uk: "Підключити", en: "Connect Now"))
                                        .font(.system(size: 14, weight: .bold))
                                        .foregroundColor(.white)
                                        .frame(maxWidth: .infinity)
                                        .padding(.vertical, 11)
                                        .background(pal.blue)
                                        .cornerRadius(11)
                                }
                                .disabled(manualIp.trimmingCharacters(in: .whitespaces).isEmpty)

                                Button {
                                    showQrScanner = true
                                } label: {
                                    Label("QR", systemImage: "qrcode.viewfinder")
                                        .font(.system(size: 14, weight: .bold))
                                        .foregroundColor(pal.textPrimary)
                                        .padding(.horizontal, 16)
                                        .padding(.vertical, 11)
                                        .background(pal.cardElevated)
                                        .overlay(RoundedRectangle(cornerRadius: 11).stroke(pal.border, lineWidth: 1))
                                        .cornerRadius(11)
                                }
                            }
                        }
                        .padding(14)
                        .background(pal.card)
                        .overlay(RoundedRectangle(cornerRadius: 14).stroke(pal.border, lineWidth: 1))
                        .cornerRadius(14)
                    }
                    .padding(16)
                }
            }
            .navigationTitle(L10n.t(engine.lang, uk: "Підключення", en: "Connect Desk"))
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) {
                    Button(L10n.t(engine.lang, uk: "Готово", en: "Done")) { dismiss() }
                        .foregroundColor(pal.blue)
                }
            }
            .onAppear {
                manualIp = engine.lastStudioIp.isEmpty ? "127.0.0.1" : engine.lastStudioIp
                manualPort = "\(engine.lastStudioPort > 0 ? engine.lastStudioPort : 5024)"
                engine.discovery.refresh()
            }
            .sheet(isPresented: $showQrScanner) {
                QrScannerView { scanned in
                    showQrScanner = false
                    if let parsed = QrUriParser.parse(scanned) {
                        engine.connect(ip: parsed.ip, port: parsed.port, deskName: parsed.name)
                        dismiss()
                    }
                }
            }
        }
    }
}

struct QrScannerView: UIViewControllerRepresentable {
    let onCode: (String) -> Void

    func makeUIViewController(context: Context) -> QrScannerController {
        let vc = QrScannerController()
        vc.onCode = onCode
        return vc
    }
    func updateUIViewController(_ uiViewController: QrScannerController, context: Context) {}
}

final class QrScannerController: UIViewController, AVCaptureMetadataOutputObjectsDelegate {
    var onCode: ((String) -> Void)?
    private let session = AVCaptureSession()
    private var delivered = false

    override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = .black
        guard let dev = AVCaptureDevice.default(for: .video),
              let input = try? AVCaptureDeviceInput(device: dev),
              session.canAddInput(input) else { return }
        session.addInput(input)

        let output = AVCaptureMetadataOutput()
        if session.canAddOutput(output) {
            session.addOutput(output)
            output.setMetadataObjectsDelegate(self, queue: .main)
            output.metadataObjectTypes = [.qr]
        }

        let preview = AVCaptureVideoPreviewLayer(session: session)
        preview.frame = view.layer.bounds
        preview.videoGravity = .resizeAspectFill
        view.layer.addSublayer(preview)

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            self?.session.startRunning()
        }
    }

    override func viewWillDisappear(_ animated: Bool) {
        super.viewWillDisappear(animated)
        if session.isRunning { session.stopRunning() }
    }

    func metadataOutput(_ output: AVCaptureMetadataOutput,
                        didOutput metadataObjects: [AVMetadataObject],
                        from connection: AVCaptureConnection) {
        guard !delivered,
              let obj = metadataObjects.first as? AVMetadataMachineReadableCodeObject,
              let val = obj.stringValue else { return }
        delivered = true
        session.stopRunning()
        onCode?(val)
    }
}
