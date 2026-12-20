import SwiftUI
import AppKit
import SwiftTerm

/// Terminal avec copier/coller à la souris : copie à la sélection, clic du milieu = coller, menu contextuel.
final class ConnectTerminalView: LocalProcessTerminalView {
    var copyOnSelect = true

    override func mouseUp(with event: NSEvent) {
        super.mouseUp(with: event)
        guard copyOnSelect else { return }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) { [weak self] in
            guard let self, let s = self.getSelection(), !s.isEmpty else { return }
            let pb = NSPasteboard.general
            pb.clearContents()
            pb.setString(s, forType: .string)
        }
    }

    override func otherMouseDown(with event: NSEvent) {
        if event.buttonNumber == 2 { paste(self) } else { super.otherMouseDown(with: event) }
    }

    override func menu(for event: NSEvent) -> NSMenu? {
        let m = NSMenu()
        let items: [(String, Selector)] = [
            (tr("Copier"), #selector(copy(_:))),
            (tr("Coller"), #selector(paste(_:))),
            (tr("Tout sélectionner"), #selector(selectAll(_:)))
        ]
        for (title, action) in items {
            let item = NSMenuItem(title: title, action: action, keyEquivalent: "")
            item.target = self
            m.addItem(item)
        }
        return m
    }
}

/// Un onglet = un processus ssh/sftp dans un pseudo-terminal, conservé tant que l'onglet existe.
@MainActor
final class Session: NSObject, ObservableObject, Identifiable, LocalProcessTerminalViewDelegate {
    let id = UUID()
    enum Kind { case terminal, files }

    let connection: Connection
    let view: ConnectTerminalView
    let kind: Kind
    let files: FilesModel?
    @Published var themeOverride: String?
    @Published var ended = false
    @Published var exitCode: Int32?
    @Published var hostKeyChanged = false
    @Published var fingerprint: String?
    @Published var forgetError: String?

    var title: String {
        let base = connection.name.isEmpty ? connection.host : connection.name
        return kind == .files ? base + " · " + tr("Fichiers") : base
    }

    /// Modèle de couleurs effectif : onglet > connexion > réglage global (nil = couleurs de l'appli).
    var theme: ConsoleTheme? {
        ConsoleThemes.effective(connection: connection.consoleTheme, override: themeOverride)
    }

    /// Onglet « Fichiers » (double panneau FTP/SFTP).
    init(files connection: Connection) {
        self.connection = connection
        self.kind = .files
        self.files = FilesModel(connection: connection)
        self.view = ConnectTerminalView(frame: .zero)      // inutilisé pour ce type d'onglet
        super.init()
        let model = files
        Task { await model?.start() }
    }

    init(_ connection: Connection) {
        self.connection = connection
        self.kind = .terminal
        self.files = nil
        self.view = ConnectTerminalView(frame: NSRect(x: 0, y: 0, width: 900, height: 560))
        super.init()
        view.processDelegate = self
        view.font = NSFont.monospacedSystemFont(ofSize: 13, weight: .regular)
        let inv = Launcher.sshInvocation(connection)
        view.startProcess(executable: inv.exe, args: inv.args, environment: inv.env)
        scheduleSFTPChdir()
    }

    func applyPrefs(dark: Bool, copyOnSelect: Bool, mouseSelects: Bool) {
        guard kind == .terminal else { return }
        TerminalTheme.apply(view, dark: dark, theme: theme)
        view.copyOnSelect = copyOnSelect
        view.allowMouseReporting = !mouseSelects
    }

    func close() {
        if kind == .files { files?.shutdown() } else { view.terminate() }
    }

    private func bufferText() -> String? {
        String(data: view.getTerminal().getBufferAsData(), encoding: .utf8)
    }

    /// SFTP : une fois le prompt « sftp> » affiché, on tape `cd <dossier>`.
    /// Si le dossier n'existe pas, sftp affiche une erreur et reste dans le dossier par défaut.
    private func scheduleSFTPChdir() {
        guard connection.proto == .sftp,
              let rp = connection.remotePath?.trimmingCharacters(in: .whitespaces), !rp.isEmpty else { return }
        let escaped = rp.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"")
        Task { @MainActor in
            for _ in 0..<300 {                       // ~90 s max (le temps de saisir un mot de passe)
                try? await Task.sleep(nanoseconds: 300_000_000)
                if self.ended { return }
                if let text = self.bufferText(), text.contains("sftp>") {
                    self.view.send(txt: "cd \"\(escaped)\"\r")
                    return
                }
            }
        }
    }

    func forgetKeyAndReconnect(_ sessions: Sessions) {
        let r = Launcher.forgetHostKey(host: connection.host, port: connection.port)
        if r.ok { sessions.reconnect(self) } else { forgetError = r.output }
    }

    /// Détecte l'avertissement « REMOTE HOST IDENTIFICATION HAS CHANGED » dans la sortie ssh.
    private func inspectOutput() {
        guard let text = bufferText(), text.contains("HOST IDENTIFICATION HAS CHANGED") else { return }
        hostKeyChanged = true
        if let r = text.range(of: "SHA256:[A-Za-z0-9+/=]+", options: .regularExpression) {
            fingerprint = String(text[r])
        }
    }

    // MARK: LocalProcessTerminalViewDelegate
    nonisolated func sizeChanged(source: LocalProcessTerminalView, newCols: Int, newRows: Int) {}
    nonisolated func setTerminalTitle(source: LocalProcessTerminalView, title: String) {}
    nonisolated func hostCurrentDirectoryUpdate(source: TerminalView, directory: String?) {}
    nonisolated func processTerminated(source: TerminalView, exitCode: Int32?) {
        Task { @MainActor in
            self.exitCode = exitCode
            self.ended = true
            self.inspectOutput()
        }
    }
}

@MainActor
final class Sessions: ObservableObject {
    @Published var list: [Session] = []
    @Published var selected: UUID?          // nil = page « Connexions »
    var isDark = true

    var current: Session? { list.first { $0.id == selected } }

    private func prefs() -> (copy: Bool, mouse: Bool) {
        let d = UserDefaults.standard
        return (d.object(forKey: "copyOnSelect") as? Bool ?? true,
                d.object(forKey: "mouseSelectsText") as? Bool ?? true)
    }

    func applyPrefs() {
        let p = prefs()
        for s in list { s.applyPrefs(dark: isDark, copyOnSelect: p.copy, mouseSelects: p.mouse) }
    }

    private func make(_ c: Connection) -> Session {
        let s = Session(c)
        let p = prefs()
        s.applyPrefs(dark: isDark, copyOnSelect: p.copy, mouseSelects: p.mouse)
        return s
    }

    func open(_ c: Connection) {
        let s = make(c)
        list.append(s)
        selected = s.id
    }

    func openFiles(_ c: Connection) {
        let s = Session(files: c)
        list.append(s)
        selected = s.id
    }

    func close(_ s: Session) {
        s.close()
        let idx = list.firstIndex { $0.id == s.id } ?? 0
        list.removeAll { $0.id == s.id }
        if selected == s.id { selected = list.isEmpty ? nil : list[min(idx, list.count - 1)].id }
    }

    func reconnect(_ s: Session) {
        guard let idx = list.firstIndex(where: { $0.id == s.id }) else { return }
        let new = make(s.connection)
        s.close()
        list[idx] = new
        selected = new.id
    }

    func step(_ delta: Int) {
        guard !list.isEmpty else { return }
        let i = list.firstIndex { $0.id == selected } ?? (delta > 0 ? -1 : list.count)
        selected = list[((i + delta) % list.count + list.count) % list.count].id
    }
}

/// Affiche la vue terminal persistante d'une session.
struct TerminalContainer: NSViewRepresentable {
    let session: Session
    func makeNSView(context: Context) -> ConnectTerminalView { session.view }
    func updateNSView(_ v: ConnectTerminalView, context: Context) {
        DispatchQueue.main.async { v.window?.makeFirstResponder(v) }
    }
}

struct TerminalPage: View {
    @EnvironmentObject var sessions: Sessions
    @ObservedObject var session: Session

    var body: some View {
        if session.kind == .files, let files = session.files {
            DualPaneView(model: files, session: session)
        } else {
            terminalBody
        }
    }

    private var terminalBody: some View {
        ZStack {
            TerminalContainer(session: session)
            if session.hostKeyChanged {
                VStack(alignment: .leading, spacing: 12) {
                    Label(tr("L'empreinte du serveur a changé"), systemImage: "exclamationmark.shield.fill")
                        .font(.headline).foregroundStyle(.orange)
                    Text(String(format: tr("ssh a refusé la connexion à %@ : la clé enregistrée dans known_hosts ne correspond plus. C'est normal si le serveur a été réinstallé ou si son adresse a été réattribuée à un autre appareil. Si vous n'avez rien changé côté serveur, ne continuez pas : cela peut être une interception."), session.connection.host))
                        .fixedSize(horizontal: false, vertical: true)
                    if let fp = session.fingerprint {
                        Text(String(format: tr("Nouvelle empreinte : %@"), fp))
                            .font(.system(.caption, design: .monospaced)).textSelection(.enabled)
                    }
                    if let e = session.forgetError { Text(e).foregroundStyle(.red).font(.caption) }
                    HStack {
                        Button(tr("Remplacer l'ancienne clé et reconnecter")) { session.forgetKeyAndReconnect(sessions) }
                            .buttonStyle(.borderedProminent)
                        Button(tr("Fermer l'onglet")) { sessions.close(session) }
                    }
                }
                .padding(24).frame(maxWidth: 520)
                .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 12))
            } else if session.ended {
                VStack(spacing: 12) {
                    Text(tr("Session terminée")).font(.headline)
                    if let code = session.exitCode {
                        Text(String(format: tr("Code de sortie : %d"), Int(code))).foregroundStyle(.secondary)
                    }
                    HStack {
                        Button(tr("Reconnecter")) { sessions.reconnect(session) }
                            .buttonStyle(.borderedProminent)
                        Button(tr("Fermer l'onglet")) { sessions.close(session) }
                    }
                }
                .padding(24)
                .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 12))
            }
        }
    }
}

struct TabBar: View {
    @EnvironmentObject var sessions: Sessions

    var body: some View {
        HStack(spacing: 4) {
            Button { sessions.selected = nil } label: {
                Label(tr("Connexions"), systemImage: "list.bullet")
            }
            .buttonStyle(.plain)
            .padding(.horizontal, 10).padding(.vertical, 4)
            .background(sessions.selected == nil ? Color.accentColor.opacity(0.25) : Color.clear,
                        in: RoundedRectangle(cornerRadius: 6))
            ForEach(sessions.list) { s in SessionTab(session: s) }
            Spacer()
            if let s = sessions.current { ConsoleThemeMenu(session: s) }
            SettingsLink { Image(systemName: "gearshape") }
                .buttonStyle(.plain).help(tr("Réglages"))
        }
        .padding(.horizontal, 8).padding(.vertical, 5)
        .background(.bar)
    }
}

struct SessionTab: View {
    @EnvironmentObject var sessions: Sessions
    @ObservedObject var session: Session

    var body: some View {
        HStack(spacing: 6) {
            if session.ended { Image(systemName: "bolt.slash").foregroundStyle(.secondary) }
            else { ProtoIcon(proto: session.connection.proto) }
            Text(session.title).lineLimit(1)
            Button { sessions.close(session) } label: { Image(systemName: "xmark").font(.caption2) }
                .buttonStyle(.borderless)
        }
        .padding(.horizontal, 10).padding(.vertical, 4)
        .background(sessions.selected == session.id ? Color.accentColor.opacity(0.25) : Color.clear,
                    in: RoundedRectangle(cornerRadius: 6))
        .contentShape(Rectangle())
        .onTapGesture { sessions.selected = session.id }
    }
}

/// Sélecteur de modèle de couleurs propre à l'onglet courant.
struct ConsoleThemeMenu: View {
    @EnvironmentObject var sessions: Sessions
    @ObservedObject var session: Session

    var body: some View {
        Menu {
            Button { set(nil) } label: {
                if session.themeOverride == nil { Label(tr("Global (Réglages)"), systemImage: "checkmark") }
                else { Text(tr("Global (Réglages)")) }
            }
            Divider()
            ForEach(ConsoleThemes.choices, id: \.id) { c in
                Button { set(c.id) } label: {
                    if session.themeOverride == c.id { Label(c.name, systemImage: "checkmark") }
                    else { Text(c.name) }
                }
            }
        } label: { Image(systemName: "paintpalette") }
        .menuStyle(.borderlessButton).fixedSize()
        .help(tr("Thème de console"))
    }

    private func set(_ id: String?) {
        session.themeOverride = id
        sessions.applyPrefs()
    }
}
