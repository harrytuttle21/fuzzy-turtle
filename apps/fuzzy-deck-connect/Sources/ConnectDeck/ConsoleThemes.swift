import SwiftUI
import AppKit

/// Modèles de couleurs « rétro » pour les consoles SSH et les panneaux de fichiers.
struct ConsoleTheme: Identifiable, Hashable {
    let id: String
    let name: String
    let fg: UInt32
    let bg: UInt32
    let cursor: UInt32
    let selection: UInt32

    var fgNS: NSColor { NSColor(hex: fg) }
    var bgNS: NSColor { NSColor(hex: bg) }
    var cursorNS: NSColor { NSColor(hex: cursor) }
    var selectionNS: NSColor { NSColor(hex: selection) }
    var fgColor: Color { Color(hex: fg) }
    var bgColor: Color { Color(hex: bg) }
    var selectionColor: Color { Color(hex: selection) }

    /// Fond sombre ? (sert à choisir le jeu de couleurs système des listes)
    var isDark: Bool {
        let r = Double((bg >> 16) & 0xFF), g = Double((bg >> 8) & 0xFF), b = Double(bg & 0xFF)
        return (0.299 * r + 0.587 * g + 0.114 * b) < 128
    }
}

extension NSColor {
    convenience init(hex: UInt32) {
        self.init(srgbRed: CGFloat((hex >> 16) & 0xFF) / 255,
                  green: CGFloat((hex >> 8) & 0xFF) / 255,
                  blue: CGFloat(hex & 0xFF) / 255, alpha: 1)
    }
}

extension Color {
    /// « RRGGBB » en sRGB.
    var hexString: String {
        let c = NSColor(self).usingColorSpace(.sRGB) ?? .black
        return String(format: "%02X%02X%02X",
                      Int((c.redComponent * 255).rounded()),
                      Int((c.greenComponent * 255).rounded()),
                      Int((c.blueComponent * 255).rounded()))
    }
}

enum ConsoleThemes {
    static let presets: [ConsoleTheme] = [
        ConsoleTheme(id: "ibm", name: "IBM", fg: 0x33FF33, bg: 0x000000, cursor: 0x33FF33, selection: 0x0B5D0B),
        ConsoleTheme(id: "amstrad", name: "Amstrad", fg: 0xFFFF55, bg: 0x000080, cursor: 0xFFFF55, selection: 0x3A3AB0),
        ConsoleTheme(id: "crt", name: "CRT", fg: 0xFFB000, bg: 0x000000, cursor: 0xFFB000, selection: 0x6B4A00),
        ConsoleTheme(id: "amiga", name: "Amiga", fg: 0xFFFFFF, bg: 0x0055AA, cursor: 0xFF8800, selection: 0x2A7BD0),
        ConsoleTheme(id: "bw", name: "B&W", fg: 0x000000, bg: 0xFFFFFF, cursor: 0x000000, selection: 0x9CC4FF),
    ]

    static var custom: ConsoleTheme {
        let d = UserDefaults.standard
        func hex(_ key: String, _ def: UInt32) -> UInt32 {
            d.string(forKey: key).flatMap { UInt32($0, radix: 16) } ?? def
        }
        return ConsoleTheme(id: "custom", name: tr("Personnalisé"),
                            fg: hex("customFg", 0xE6E6E6), bg: hex("customBg", 0x1C1C1E),
                            cursor: hex("customCursor", 0xFFFFFF), selection: hex("customSel", 0x3A5F9A))
    }

    /// Choix proposés dans les menus (id, libellé).
    static var choices: [(id: String, name: String)] {
        [("default", tr("Défaut (thème de l'appli)"))] + presets.map { ($0.id, $0.name) } + [("custom", tr("Personnalisé"))]
    }

    static var globalID: String { UserDefaults.standard.string(forKey: "consoleTheme") ?? "default" }

    /// nil = couleurs par défaut (suivent le thème clair/sombre de l'appli).
    static func theme(for id: String?) -> ConsoleTheme? {
        guard let id, id != "default", id != "wb" else { return nil }      // « wb » : ancien modèle supprimé
        if id == "custom" { return custom }
        return presets.first { $0.id == id }
    }

    /// Priorité : choix de l'onglet > choix de la connexion > réglage global.
    static func effective(connection: String?, override: String?) -> ConsoleTheme? {
        theme(for: override ?? connection ?? globalID)
    }
}
