import AppKit

enum AppInfo {
    static let publisher = "Fuzzy Turtle Software"
    static let copyright = "© 2026 Fuzzy Turtle Software"
    static let fallbackVersion = "1.7.1"
    static var version: String {
        Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? fallbackVersion
    }
    static var build: String {
        Bundle.main.infoDictionary?["CFBundleVersion"] as? String ?? "8"
    }

    @MainActor static func showAbout() {
        let credits = NSAttributedString(
            string: tr("Gestionnaire de connexions SSH, SFTP, FTP, VNC et RDP.\nCoffre local chiffré (AES-256).") + "\n" + publisher,
            attributes: [.font: NSFont.systemFont(ofSize: 11), .foregroundColor: NSColor.secondaryLabelColor])
        NSApp.orderFrontStandardAboutPanel(options: [
            .applicationName: "Fuzzy Deck Connect",
            .applicationVersion: version,
            .version: build,
            .credits: credits,
            NSApplication.AboutPanelOptionKey(rawValue: "Copyright"): copyright
        ])
    }
}
