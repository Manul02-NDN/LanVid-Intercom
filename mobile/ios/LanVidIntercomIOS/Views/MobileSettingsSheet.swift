import SwiftUI

struct MobileSettingsSheet: View {
    @ObservedObject var engine: IntercomClientEngine
    @Environment(\.dismiss) private var dismiss

    private var pal: StudioPalette { StudioPalette.forMode(engine.themeMode) }

    var body: some View {
        NavigationStack {
            Form {
                Section(L10n.t(engine.lang, uk: "Станція оператора", en: "Operator Station")) {
                    TextField(L10n.t(engine.lang, uk: "Ім'я оператора / камери", en: "Operator / Camera Label"),
                              text: $engine.stationLabel)
                }

                Section(L10n.t(engine.lang, uk: "Голосовий профіль (мале навантаження)",
                               en: "Low-Bandwidth Voice Profile")) {
                    Picker(L10n.t(engine.lang, uk: "Бітрейт Opus", en: "Opus Bitrate"),
                           selection: $engine.bitrateKbps) {
                        Text("12 kbps").tag(12)
                        Text("16 kbps (Rec)").tag(16)
                        Text("24 kbps").tag(24)
                    }
                    .pickerStyle(.segmented)
                    .onChange(of: engine.bitrateKbps) { _ in engine.applyAudioAndVoiceConfig() }

                    Picker(L10n.t(engine.lang, uk: "Розмір кадру", en: "Frame Size"),
                           selection: $engine.frameMs) {
                        Text("20 ms (FEC)").tag(20)
                        Text("10 ms").tag(10)
                    }
                    .pickerStyle(.segmented)
                    .onChange(of: engine.frameMs) { _ in engine.applyAudioAndVoiceConfig() }

                    Toggle(L10n.t(engine.lang, uk: "Захист втрат (Opus In-Band FEC)",
                                  en: "Packet Loss Recovery (In-Band FEC)"),
                           isOn: $engine.inbandFec)
                        .onChange(of: engine.inbandFec) { _ in engine.applyAudioAndVoiceConfig() }

                    Toggle(L10n.t(engine.lang, uk: "Тиша 0 кбіт/с у паузах (DTX)",
                                  en: "Zero-Bitrate Silence (DTX)"),
                           isOn: $engine.dtxEnabled)
                        .onChange(of: engine.dtxEnabled) { _ in engine.applyAudioAndVoiceConfig() }

                    Toggle(L10n.t(engine.lang, uk: "Підсилення розбірливості мови",
                                  en: "Speech Clarity Boost (160 Hz + 2.8 kHz)"),
                           isOn: $engine.speechClarity)
                        .onChange(of: engine.speechClarity) { _ in engine.applyAudioAndVoiceConfig() }

                    Toggle(L10n.t(engine.lang, uk: "Wi-Fi 1+1 захист дублюванням",
                                  en: "Wi-Fi 1+1 Duplicate Protection"),
                           isOn: $engine.wifiRedundancy)
                        .onChange(of: engine.wifiRedundancy) { _ in engine.applyAudioAndVoiceConfig() }
                }

                Section(L10n.t(engine.lang, uk: "Аудіо та гучність", en: "Audio & Gains")) {
                    VStack(alignment: .leading) {
                        Text("\(L10n.t(engine.lang, uk: "Мікрофон", en: "Mic Gain")): \(Int(engine.micGain * 100))%")
                            .font(.caption)
                        Slider(value: $engine.micGain, in: 0...2.0) { _ in engine.applyAudioAndVoiceConfig() }
                    }
                    VStack(alignment: .leading) {
                        Text("\(L10n.t(engine.lang, uk: "Гучність IFB", en: "IFB Volume")): \(Int(engine.rxVolume * 100))%")
                            .font(.caption)
                        Slider(value: $engine.rxVolume, in: 0...2.0) { _ in engine.applyAudioAndVoiceConfig() }
                    }
                    Toggle(L10n.t(engine.lang, uk: "Гучномовець (без гарнітури)", en: "Loudspeaker Output"),
                           isOn: $engine.speakerOut)
                        .onChange(of: engine.speakerOut) { _ in engine.applyAudioAndVoiceConfig() }
                }

                Section(L10n.t(engine.lang, uk: "Інтерфейс LanVid Studio", en: "LanVid Studio Interface")) {
                    Picker(L10n.t(engine.lang, uk: "Тема", en: "Theme"), selection: $engine.themeRaw) {
                        Text(L10n.t(engine.lang, uk: "Темна", en: "Dark")).tag(AppThemeMode.dark.rawValue)
                        Text(L10n.t(engine.lang, uk: "Світла", en: "Light")).tag(AppThemeMode.light.rawValue)
                    }
                    .pickerStyle(.segmented)

                    Picker(L10n.t(engine.lang, uk: "Мова", en: "Language"), selection: $engine.langRaw) {
                        Text("Українська").tag(AppLang.uk.rawValue)
                        Text("English").tag(AppLang.en.rawValue)
                    }
                    .pickerStyle(.segmented)
                }

                Section(L10n.t(engine.lang, uk: "Телеметрія мережі", en: "Network Telemetry")) {
                    LabeledContent("TX / RX",
                                   value: String(format: "%.1f / %.1f kbps", engine.stats.txKbps, engine.stats.rxKbps))
                    LabeledContent("FEC / PLC",
                                   value: "\(engine.stats.fecRecovered) / \(engine.stats.plcConcealed)")
                    LabeledContent("NR Attenuation",
                                   value: String(format: "-%.1f dB", engine.nrReductionDb))
                }
            }
            .navigationTitle(L10n.t(engine.lang, uk: "Налаштування", en: "Settings"))
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) {
                    Button(L10n.t(engine.lang, uk: "Готово", en: "Done")) { dismiss() }
                        .foregroundColor(pal.blue)
                }
            }
        }
    }
}
