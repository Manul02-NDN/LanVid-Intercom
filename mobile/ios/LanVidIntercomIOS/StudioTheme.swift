import SwiftUI

enum AppThemeMode: String, CaseIterable {
    case dark
    case light
}

enum AppLang: String, CaseIterable {
    case uk
    case en
}

struct StudioPalette {
    let canvas: Color
    let surface: Color
    let card: Color
    let cardElevated: Color
    let border: Color
    let pillTrack: Color
    let textPrimary: Color
    let textSecondary: Color
    let textMuted: Color

    let blue: Color
    let green: Color
    let purple: Color
    let amber: Color
    let red: Color

    static let dark = StudioPalette(
        canvas: Color(hex: 0x1A1A1D),
        surface: Color(hex: 0x1F1F23),
        card: Color(hex: 0x26262B),
        cardElevated: Color(hex: 0x303036),
        border: Color(hex: 0x383840),
        pillTrack: Color(hex: 0x2F2F36),
        textPrimary: Color(hex: 0xF2F2F7),
        textSecondary: Color(hex: 0xAEAEB8),
        textMuted: Color(hex: 0x7A7A86),
        blue: Color(hex: 0x6490E2),
        green: Color(hex: 0x68CE67),
        purple: Color(hex: 0xA46CF5),
        amber: Color(hex: 0xE5A043),
        red: Color(hex: 0xF25F5C)
    )

    static let light = StudioPalette(
        canvas: Color(hex: 0xF3F3F6),
        surface: Color(hex: 0xECECF1),
        card: Color(hex: 0xFFFFFF),
        cardElevated: Color(hex: 0xF7F7FA),
        border: Color(hex: 0xDCDCE2),
        pillTrack: Color(hex: 0xE6E6EE),
        textPrimary: Color(hex: 0x1C1C21),
        textSecondary: Color(hex: 0x52525E),
        textMuted: Color(hex: 0x848494),
        blue: Color(hex: 0x3B70D8),
        green: Color(hex: 0x2EA64A),
        purple: Color(hex: 0x864AE2),
        amber: Color(hex: 0xCC7B14),
        red: Color(hex: 0xDC3E3B)
    )

    static func forMode(_ mode: AppThemeMode) -> StudioPalette {
        mode == .dark ? .dark : .light
    }

    func groupColor(_ colorIdx: UInt8) -> Color {
        switch colorIdx % 8 {
        case 0: return blue
        case 1: return green
        case 2: return purple
        case 3: return amber
        case 4: return red
        case 5: return Color(hex: 0x2EC7C7)  // Teal
        case 6: return Color(hex: 0xEB6BAE)  // Pink
        default: return Color(hex: 0x7A8FF5) // Indigo
        }
    }
}

extension Color {
    init(hex: UInt32, alpha: Double = 1.0) {
        let r = Double((hex >> 16) & 0xFF) / 255.0
        let g = Double((hex >> 8) & 0xFF) / 255.0
        let b = Double(hex & 0xFF) / 255.0
        self.init(.sRGB, red: r, green: g, blue: b, opacity: alpha)
    }
}

enum L10n {
    static func t(_ lang: AppLang, uk: String, en: String) -> String {
        lang == .uk ? uk : en
    }
}
