import SwiftUI
import AppKit

/// Touche de fonction F1…F12 pour les raccourcis clavier.
private func fkey(_ n: Int) -> KeyEquivalent {
    KeyEquivalent(Character(UnicodeScalar(UInt32(0xF704 + n - 1))!))
}

private func sizeText(_ n: Int64) -> String {
    ByteCountFormatter.string(fromByteCount: n, countStyle: .file)
}

private func dateText(_ d: Date?) -> String {
    guard let d else { return "" }
    return d.formatted(date: .numeric, time: .shortened)
}

// MARK: - Vue double panneau

struct DualPaneView: View {
    @ObservedObject var model: FilesModel
    @ObservedObject var session: Session
    // Lus pour rafraîchir la vue quand le thème de console change.
    @AppStorage("consoleTheme") private var globalTheme = "default"
    @AppStorage("customFg") private var cFg = "E6E6E6"
    @AppStorage("customBg") private var cBg = "1C1C1E"
    @AppStorage("customCursor") private var cCur = "FFFFFF"
    @AppStorage("customSel") private var cSel = "3A5F9A"
    @FocusState private var focused: Side?

    private var theme: ConsoleTheme? {
        _ = (globalTheme, cFg, cBg, cCur, cSel)
        return session.theme
    }

    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: 1) {
                PaneView(pane: model.left, model: model, theme: theme, focused: $focused)
                Divider()
                PaneView(pane: model.right, model: model, theme: theme, focused: $focused)
            }
            QueuePanel(model: model)
            FKeyBar(model: model, theme: theme)
        }
        .sheet(item: $model.dialog) { d in DialogView(model: model, dialog: d) }
        .onAppear { focused = model.active }
        .onChange(of: focused) { _, new in if let new { model.active = new } }
        .onChange(of: model.active) { _, new in focused = new }
    }
}

// MARK: - Un panneau

struct PaneView: View {
    @ObservedObject var pane: PaneModel
    @ObservedObject var model: FilesModel
    let theme: ConsoleTheme?
    var focused: FocusState<Side?>.Binding
    @EnvironmentObject var store: Store
    @State private var password = ""
    @Environment(\.colorScheme) private var scheme

    private var isActive: Bool { model.active == pane.side }
    private var fgStyle: AnyShapeStyle { theme.map { AnyShapeStyle($0.fgColor) } ?? AnyShapeStyle(HierarchicalShapeStyle.primary) }

    var body: some View {
        VStack(spacing: 0) {
            header
            ZStack {
                table
                if pane.loading { ProgressView().controlSize(.small).padding(8).background(.regularMaterial, in: Capsule()) }
                if pane.needsPassword { passwordPrompt }
            }
            statusBar
        }
        .overlay(Rectangle().stroke(isActive ? Color.accentColor : Color.clear, lineWidth: 2))
        .dropDestination(for: String.self) { items, _ in model.handleDrop(items, onto: pane) }
        .dropDestination(for: URL.self) { urls, _ in model.handleFileURLs(urls, onto: pane) }
    }

    // En-tête : source, dossier parent, chemin, actualiser, fichiers cachés
    private var header: some View {
        HStack(spacing: 6) {
            Menu {
                Button(tr("Local")) { Task { await pane.openSource(.local, store: store) } }
                Divider()
                ForEach(store.items.filter { [.ssh, .sftp, .ftp].contains($0.proto) }) { c in
                    Button(c.name.isEmpty ? c.host : c.name) {
                        Task { await pane.openSource(.connection(c.id), store: store, startPath: c.remotePath) }
                    }
                }
            } label: {
                Label(pane.sourceLabel, systemImage: (pane.backend?.isLocal ?? true) ? "internaldrive" : "network")
            }
            .menuStyle(.borderlessButton).fixedSize()

            Button { Task { await pane.up() } } label: { Image(systemName: "arrow.up") }
                .help(tr("Dossier parent"))
            TextField(tr("Chemin"), text: $pane.pathText)
                .textFieldStyle(.roundedBorder)
                .onSubmit { Task { await pane.cd(pane.pathText) } }
            Button { Task { await pane.reload() } } label: { Image(systemName: "arrow.clockwise") }
                .help(tr("Actualiser"))
            Button { pane.showHidden.toggle() } label: {
                Image(systemName: pane.showHidden ? "eye.fill" : "eye")
                    .foregroundStyle(pane.showHidden ? Color.accentColor : Color.primary)
            }
            .help(pane.showHidden ? tr("Masquer les fichiers cachés") : tr("Afficher les fichiers cachés"))
        }
        .padding(6)
        .background(.bar)
    }

    private var table: some View {
        Table(of: FileEntry.self, selection: $pane.selection, sortOrder: $pane.sortOrder) {
            TableColumn(tr("Nom"), value: \.name) { e in
                HStack(spacing: 6) {
                    Image(systemName: e.isDir ? "folder.fill" : (e.isLink ? "link" : "doc"))
                        .foregroundStyle(theme?.fgColor ?? (e.isDir ? Color(hex: 0x4AA3FF) : Color.secondary))
                    Text(e.name).lineLimit(1)
                }
            }
            TableColumn(tr("Taille"), value: \.size) { e in
                Text(e.name == ".." ? "" : (e.isDir ? "<DIR>" : sizeText(e.size)))
                    .monospacedDigit()
                    .frame(maxWidth: .infinity, alignment: .trailing)
            }
            .width(min: 60, ideal: 80, max: 120)
            TableColumn(tr("Type"), value: \.ext) { e in Text(e.ext) }
                .width(min: 40, ideal: 60, max: 90)
            TableColumn(tr("Date"), value: \.modifiedSort) { e in Text(dateText(e.modified)) }
                .width(min: 90, ideal: 125, max: 160)
        } rows: {
            ForEach(pane.visible) { e in
                TableRow(e).draggable(model.dragPayload(for: e, in: pane))
            }
        }
        .contextMenu(forSelectionType: String.self) { _ in
            Button(tr("Copier") + "  F5") { model.active = pane.side; model.copySelected(move: false) }
            Button(tr("Déplacer") + "  F6") { model.active = pane.side; model.copySelected(move: true) }
            Divider()
            Button(tr("Nouveau dossier") + "  F7") { model.active = pane.side; model.dialog = .mkdir }
            Button(tr("Renommer") + "  F2") { model.active = pane.side; model.askRename() }
            Button(tr("Supprimer") + "  F8", role: .destructive) { model.active = pane.side; model.askDelete() }
        } primaryAction: { ids in
            guard let n = ids.first else { return }
            let e = n == ".." ? FileEntry(name: "..", isDir: true) : pane.entries.first { $0.name == n }
            if let e { Task { await pane.enter(e) } }
        }
        .focused(focused, equals: pane.side)
        .onKeyPress(.return) {
            guard let n = pane.selection.first else { return .ignored }
            let e = n == ".." ? FileEntry(name: "..", isDir: true) : pane.entries.first { $0.name == n }
            if let e { Task { await pane.enter(e) } }
            return .handled
        }
        .onKeyPress(.tab) { model.switchPane(); return .handled }
        .onKeyPress(.delete) { Task { await pane.up() }; return .handled }
        .alternatingRowBackgrounds(.disabled)
        .scrollContentBackground(.hidden)
        .background(theme?.bgColor ?? Color.clear)
        .foregroundStyle(fgStyle)
        .tint(theme?.selectionColor)
        .environment(\.colorScheme, theme.map { $0.isDark ? .dark : .light } ?? scheme)
    }

    private var passwordPrompt: some View {
        VStack(spacing: 8) {
            Text(String(format: tr("Mot de passe requis pour %@"), pane.sourceLabel)).font(.headline)
            SecureField(tr("Mot de passe"), text: $password).frame(width: 220).onSubmit(submit)
            Button(tr("Se connecter"), action: submit).buttonStyle(.borderedProminent)
        }
        .padding(16)
        .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 10))
    }

    private func submit() {
        let pw = password
        password = ""
        Task { await pane.retry(password: pw, store: store) }
    }

    // Barre d'état
    private var statusBar: some View {
        let count = pane.visible.filter { $0.name != ".." }.count
        let sel = pane.selectedEntries
        let bytes = sel.filter { !$0.isDir }.reduce(Int64(0)) { $0 + $1.size }
        return HStack {
            Text(String(format: tr("%d élément(s) · %d sélectionné(s) · %@"), count, sel.count, sizeText(bytes)))
            Spacer()
            if let e = pane.error { Text(e).foregroundStyle(.red).lineLimit(1) }
        }
        .font(.caption)
        .padding(.horizontal, 6).padding(.vertical, 3)
        .background(.bar)
    }
}

// MARK: - File d'attente de transferts

struct QueuePanel: View {
    @ObservedObject var model: FilesModel

    var body: some View {
        if !model.jobs.isEmpty {
            VStack(alignment: .leading, spacing: 4) {
                HStack {
                    Text(tr("Transferts")).font(.caption.bold())
                    Spacer()
                    Button(tr("Effacer les terminés")) { model.clearFinished() }
                        .buttonStyle(.link).font(.caption)
                }
                ForEach(model.jobs.suffix(5)) { j in JobRow(job: j) }
            }
            .padding(6)
            .background(.bar)
        }
    }
}

struct JobRow: View {
    @ObservedObject var job: TransferJob

    var body: some View {
        HStack(spacing: 8) {
            Text(job.title).lineLimit(1).frame(width: 220, alignment: .leading)
            Text(job.detail).lineLimit(1).foregroundStyle(.secondary).frame(width: 160, alignment: .leading)
            Group {
                switch job.state {
                case .running:
                    if let p = job.progress { ProgressView(value: p) } else { ProgressView().progressViewStyle(.linear) }
                case .waiting: Text(tr("En attente")).foregroundStyle(.secondary)
                case .done: Text(tr("Terminé")).foregroundStyle(.green)
                case .cancelled: Text(tr("Annulé")).foregroundStyle(.secondary)
                case .failed(let m): Text(String(format: tr("Échec : %@"), m)).foregroundStyle(.red).lineLimit(1)
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            if job.state == .running || job.state == .waiting {
                Button { job.cancel() } label: { Image(systemName: "xmark.circle") }
                    .buttonStyle(.borderless).help(tr("Annuler"))
            }
        }
        .font(.caption)
    }
}

// MARK: - Barre des touches de fonction

struct FKeyBar: View {
    @ObservedObject var model: FilesModel
    let theme: ConsoleTheme?

    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: 6) {
                key(2, tr("Renommer")) { model.askRename() }
                key(5, tr("Copier")) { model.copySelected(move: false) }
                key(6, tr("Déplacer")) { model.copySelected(move: true) }
                key(7, tr("Dossier")) { model.dialog = .mkdir }
                key(8, tr("Supprimer")) { model.askDelete() }
                Spacer()
                Text("⇥ " + tr("Changer de panneau")).font(.caption).foregroundStyle(.secondary)
            }
            .padding(6)
            Text(model.logLines.last ?? " ")
                .font(.system(.caption, design: .monospaced))
                .lineLimit(1)
                .foregroundStyle(theme?.fgColor ?? Color.secondary)
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(.horizontal, 6).padding(.vertical, 2)
                .background(theme?.bgColor ?? Color.clear)
        }
        .background(.bar)
    }

    private func key(_ n: Int, _ label: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            HStack(spacing: 4) {
                Text("F\(n)").bold().monospaced()
                Text(label)
            }
        }
        .keyboardShortcut(fkey(n), modifiers: [])
    }
}

// MARK: - Boîtes de dialogue (dossier, renommer, supprimer)

struct DialogView: View {
    @ObservedObject var model: FilesModel
    let dialog: FileDialog
    @State private var text = ""
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            switch dialog {
            case .mkdir:
                Text(tr("Nouveau dossier")).font(.headline)
                TextField(tr("Nom du dossier"), text: $text).onSubmit(confirm)
            case .rename:
                Text(tr("Renommer")).font(.headline)
                TextField(tr("Nouveau nom"), text: $text).onSubmit(confirm)
            case .delete(let items):
                Text(String(format: tr("Supprimer %d élément(s) ?"), items.count)).font(.headline)
                Text(items.prefix(6).map(\.name).joined(separator: ", ") + (items.count > 6 ? "…" : ""))
                    .foregroundStyle(.secondary).lineLimit(2)
                Text(tr("Cette action est irréversible.")).font(.caption).foregroundStyle(.secondary)
            }
            HStack {
                Spacer()
                Button(tr("Annuler"), role: .cancel) { dismiss() }.keyboardShortcut(.cancelAction)
                Button(confirmTitle, role: isDelete ? .destructive : nil, action: confirm)
                    .keyboardShortcut(.defaultAction)
            }
        }
        .padding(20)
        .frame(width: 400)
        .onAppear { if case .rename(let e) = dialog { text = e.name } }
    }

    private var isDelete: Bool { if case .delete = dialog { return true }; return false }
    private var confirmTitle: String {
        switch dialog {
        case .mkdir: return tr("Créer")
        case .rename: return tr("Renommer")
        case .delete: return tr("Supprimer")
        }
    }

    private func confirm() {
        let t = text.trimmingCharacters(in: .whitespaces)
        switch dialog {
        case .mkdir: Task { await model.makeFolder(t) }
        case .rename(let e): Task { await model.rename(e, to: t) }
        case .delete(let items): Task { await model.delete(items) }
        }
        dismiss()
    }
}
