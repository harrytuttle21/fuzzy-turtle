import SwiftUI
import AppKit
import SwiftTerm

/// SwiftTerm définit aussi un type `Color` : on fixe celui de SwiftUI pour tout le module.
typealias Color = SwiftUI.Color

enum Appearance: String, CaseIterable, Identifiable {
    case system, light, dark
    var id: String { rawValue }
    var label: String {
        switch self {
        case .system: return tr("Système")
        case .light: return tr("Clair")
        case .dark: return tr("Sombre")
        }
    }
    var scheme: ColorScheme? {
        switch self {
        case .system: return nil
        case .light: return .light
        case .dark: return .dark
        }
    }
}

extension Color {
    init(hex: UInt32) {
        self.init(.sRGB,
                  red: Double((hex >> 16) & 0xFF) / 255,
                  green: Double((hex >> 8) & 0xFF) / 255,
                  blue: Double(hex & 0xFF) / 255,
                  opacity: 1)
    }
}

/// Couleurs des protocoles, ajustées pour rester lisibles en thème clair comme en thème sombre.
extension ConnProtocol {
    func color(_ scheme: ColorScheme) -> Color {
        let dark = scheme == .dark
        switch self {
        case .ssh:  return dark ? Color(hex: 0x4CD964) : Color(hex: 0x1E8E3E)   // vert
        case .sftp: return dark ? Color(hex: 0xC99A06) : Color(hex: 0x8F6B00)   // jaune foncé
        case .ftp:  return dark ? Color(hex: 0xFFE066) : Color(hex: 0xCFA000)   // jaune clair
        case .vnc:  return dark ? Color(hex: 0x7FD4FF) : Color(hex: 0x1FA0E0)   // bleu clair
        case .rdp:  return dark ? Color(hex: 0x4D7CFF) : Color(hex: 0x1C3FA8)   // bleu foncé
        }
    }
}

struct ProtoIcon: View {
    @Environment(\.colorScheme) private var scheme
    let proto: ConnProtocol
    var size: CGFloat? = nil

    var body: some View {
        Image(systemName: proto.icon)
            .foregroundStyle(proto.color(scheme))
            .font(size.map { Font.system(size: $0) })
    }
}

enum TerminalTheme {
    static func apply(_ v: LocalProcessTerminalView, dark: Bool, theme: ConsoleTheme?) {
        if let t = theme {
            v.nativeBackgroundColor = t.bgNS
            v.nativeForegroundColor = t.fgNS
            v.caretColor = t.cursorNS
            v.selectedTextBackgroundColor = t.selectionNS
            return
        }
        v.caretColor = NSColor.controlAccentColor
        v.selectedTextBackgroundColor = NSColor.selectedTextBackgroundColor
        v.nativeBackgroundColor = dark ? NSColor(srgbRed: 0.11, green: 0.11, blue: 0.12, alpha: 1)
                                       : NSColor(srgbRed: 0.99, green: 0.99, blue: 0.99, alpha: 1)
        v.nativeForegroundColor = dark ? NSColor(white: 0.90, alpha: 1) : NSColor(white: 0.10, alpha: 1)
    }
}
