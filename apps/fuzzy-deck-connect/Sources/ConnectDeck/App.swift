import SwiftUI

@main
struct ConnectDeckApp: App {
    @StateObject private var store = Store.shared
    @StateObject private var sessions = Sessions()
    @AppStorage("appearance") private var appearance = Appearance.system.rawValue
    @AppStorage("language") private var language = "auto"

    private var scheme: ColorScheme? { (Appearance(rawValue: appearance) ?? .system).scheme }

    init() {
        signal(SIGPIPE, SIG_IGN)
        if UserDefaults.standard.string(forKey: "consoleTheme") == "wb" {
            UserDefaults.standard.set("default", forKey: "consoleTheme")   // ancien modèle supprimé
        }
        AutoLock.shared.start()       // écriture sur un processus déjà terminé : pas de plantage
        NotificationCenter.default.addObserver(forName: NSApplication.willTerminateNotification,
                                               object: nil, queue: nil) { _ in
            SFTPBackend.shutdownAll()  // ferme les connexions SFTP maîtres
        }
    }

    var body: some Scene {
        WindowGroup {
            RootView()
                .environmentObject(store)
                .environmentObject(sessions)
                .frame(minWidth: 820, minHeight: 520)
                .preferredColorScheme(scheme)
                .id(language)                       // reconstruit l'interface au changement de langue
        }
        .commands {
            CommandGroup(replacing: .appInfo) {
                Button(tr("À propos de Fuzzy Deck Connect")) { AppInfo.showAbout() }
            }
            CommandMenu(tr("Coffre")) {
                Button(tr("Verrouiller")) { store.lock() }
                    .keyboardShortcut("l", modifiers: [.command, .shift])
                    .disabled(store.state != .unlocked)
            }
            CommandMenu(tr("Onglets")) {
                Button(tr("Fermer l'onglet")) { if let s = sessions.current { sessions.close(s) } }
                    .keyboardShortcut("w", modifiers: [.command, .option])
                Button(tr("Onglet suivant")) { sessions.step(1) }
                    .keyboardShortcut("]", modifiers: [.command, .shift])
                Button(tr("Onglet précédent")) { sessions.step(-1) }
                    .keyboardShortcut("[", modifiers: [.command, .shift])
                Button(tr("Liste des connexions")) { sessions.selected = nil }
                    .keyboardShortcut("0", modifiers: .command)
            }
        }

        Settings {
            SettingsView()
                .preferredColorScheme(scheme)
                .id(language)
        }
    }
}

/// Synchronise thème clair/sombre et préférences souris avec les terminaux ouverts.
struct ThemeSync: View {
    @Environment(\.colorScheme) private var scheme
    @EnvironmentObject var sessions: Sessions
    @AppStorage("copyOnSelect") private var copyOnSelect = true
    @AppStorage("mouseSelectsText") private var mouseSelects = true
    @AppStorage("consoleTheme") private var consoleTheme = "default"
    @AppStorage("customFg") private var cFg = "E6E6E6"
    @AppStorage("customBg") private var cBg = "1C1C1E"
    @AppStorage("customCursor") private var cCur = "FFFFFF"
    @AppStorage("customSel") private var cSel = "3A5F9A"

    var body: some View {
        Color.clear
            .allowsHitTesting(false)
            .onChange(of: scheme, initial: true) { _, s in
                sessions.isDark = (s == .dark)
                sessions.applyPrefs()
            }
            .onChange(of: copyOnSelect) { _, _ in sessions.applyPrefs() }
            .onChange(of: mouseSelects) { _, _ in sessions.applyPrefs() }
            .onChange(of: consoleTheme) { _, _ in sessions.applyPrefs() }
            .onChange(of: cFg) { _, _ in sessions.applyPrefs() }
            .onChange(of: cBg) { _, _ in sessions.applyPrefs() }
            .onChange(of: cCur) { _, _ in sessions.applyPrefs() }
            .onChange(of: cSel) { _, _ in sessions.applyPrefs() }
    }
}

struct RootView: View {
    @EnvironmentObject var store: Store
    @EnvironmentObject var sessions: Sessions

    var body: some View {
        Group {
            switch store.state {
            case .needsSetup: SetupView()
            case .locked: UnlockView()
            case .unlocked: mainContent
            }
        }
        .background(ThemeSync())
        .onAppear {
            Launcher.cleanupSecrets()
            if let img = AppIconData.image { NSApplication.shared.applicationIconImage = img }
        }
    }

    private var mainContent: some View {
        VStack(spacing: 0) {
            if let e = store.saveError {
                Text(e).font(.caption).foregroundStyle(.white)
                    .frame(maxWidth: .infinity).padding(4).background(Color.red)
            }
            if !sessions.list.isEmpty {
                TabBar()
                Divider()
            }
            if let s = sessions.current {
                TerminalPage(session: s).id(s.id)
            } else {
                ConnectionsView()
            }
        }
    }
}
