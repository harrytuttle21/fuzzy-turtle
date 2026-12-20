import SwiftUI
import AppKit

struct ConnectionsView: View {
    private static let dragPrefix = "connectdeck-connection:"

    @EnvironmentObject var store: Store
    @EnvironmentObject var sessions: Sessions
    @State private var selection: UUID?
    @State private var search = ""
    @State private var editing: Connection?
    @State private var showAccounts = false
    @State private var showChangePw = false

    private var filtered: [Connection] {
        guard !search.isEmpty else { return store.items }
        return store.items.filter { c in
            [c.name, c.host, c.username, c.group].contains { $0.localizedCaseInsensitiveContains(search) }
        }
    }
    private var groups: [String] { Array(Set(filtered.map(\.group))).sorted() }
    private func item(_ id: UUID) -> Connection? { store.items.first { $0.id == id } }
    private func connect(_ c: Connection) {
        let r = store.resolved(c)
        switch r.proto {
        case .ssh: sessions.open(r)
        case .sftp, .ftp: sessions.openFiles(r)      // client double panneau
        default: Launcher.connect(r)
        }
    }

    /// Glisser-déposer / menu « Déplacer vers » : change le groupe d'une connexion.
    @discardableResult
    private func move(_ payloads: [String], to group: String) -> Bool {
        var moved = false
        for p in payloads where p.hasPrefix(Self.dragPrefix) {
            let raw = String(p.dropFirst(Self.dragPrefix.count))
            if let id = UUID(uuidString: raw),
               let i = store.items.firstIndex(where: { $0.id == id }),
               store.items[i].group != group {
                store.items[i].group = group
                moved = true
            }
        }
        return moved
    }

    var body: some View {
        NavigationSplitView {
            List(selection: $selection) {
                ForEach(groups, id: \.self) { g in
                    Section {
                        ForEach(filtered.filter { $0.group == g }) { c in
                            let r = store.resolved(c)
                            Label {
                                VStack(alignment: .leading, spacing: 2) {
                                    Text(c.name.isEmpty ? c.host : c.name)
                                    Text("\(c.proto.label) · \(r.username.isEmpty ? "" : r.username + "@")\(c.host)")
                                        .font(.caption).foregroundStyle(.secondary)
                                }
                            } icon: { ProtoIcon(proto: c.proto) }
                            .tag(c.id)
                            .draggable(Self.dragPrefix + c.id.uuidString)
                            .dropDestination(for: String.self) { dropped, _ in move(dropped, to: g) }
                        }
                    } header: {
                        Text(g.isEmpty ? tr("Sans groupe") : g)
                            .frame(maxWidth: .infinity, alignment: .leading)
                            .contentShape(Rectangle())
                            .dropDestination(for: String.self) { dropped, _ in move(dropped, to: g) }
                    }
                }
            }
            .contextMenu(forSelectionType: UUID.self) { ids in
                if let id = ids.first, let c = item(id) {
                    Button(tr("Connecter")) { connect(c) }
                    if c.proto == .ssh {
                        Button(tr("Gestionnaire de fichiers (SFTP)")) { sessions.openFiles(store.resolved(c)) }
                    }
                    if c.proto == .sftp {
                        Button(tr("Ouvrir un terminal sftp")) { sessions.open(store.resolved(c)) }
                    }
                    if c.proto == .ssh || c.proto == .sftp {
                        Button(tr("Ouvrir dans Terminal.app")) { Launcher.openInTerminalApp(store.resolved(c)) }
                    }
                    Button(tr("Modifier…")) { editing = c }
                    Button(tr("Dupliquer")) {
                        var d = c; d.id = UUID(); d.name += " " + tr("(copie)")
                        store.upsert(d, password: c.accountID == nil ? (store.password(for: c.id) ?? "") : nil)
                    }
                    Menu(tr("Déplacer vers")) {
                        Button(tr("Sans groupe")) { move([Self.dragPrefix + c.id.uuidString], to: "") }
                        ForEach(store.groups, id: \.self) { g in
                            Button(g) { move([Self.dragPrefix + c.id.uuidString], to: g) }
                        }
                    }
                    Divider()
                    Button(tr("Supprimer"), role: .destructive) { store.remove(c) }
                }
            } primaryAction: { ids in          // double-clic = connexion
                if let id = ids.first, let c = item(id) { connect(c) }
            }
            .searchable(text: $search, placement: .sidebar, prompt: tr("Rechercher"))
            .navigationSplitViewColumnWidth(min: 250, ideal: 300)
            .toolbar {
                ToolbarItem {
                    SettingsLink { Label(tr("Réglages"), systemImage: "gearshape") }
                        .help(tr("Réglages"))
                }
                ToolbarItem {
                    Menu {
                        Button(tr("Verrouiller le coffre")) { store.lock() }
                        Button(tr("Changer le mot de passe maître…")) { showChangePw = true }
                        Button(tr("Changer l'emplacement du coffre…")) { VaultUI.moveVault(store) }
                        Button(tr("Afficher le coffre dans le Finder")) {
                            NSWorkspace.shared.activateFileViewerSelecting([store.vaultURL])
                        }
                    } label: { Label(tr("Coffre"), systemImage: "lock.shield") }
                    .help(tr("Coffre chiffré : verrouillage, mot de passe maître, emplacement"))
                }
                ToolbarItem {
                    Button { showAccounts = true } label: { Label(tr("Comptes"), systemImage: "person.2") }
                        .help(tr("Gérer les comptes (utilisateurs et mots de passe)"))
                }
                ToolbarItem {
                    Button { editing = Connection() } label: {
                        Label(tr("Nouvelle connexion"), systemImage: "plus")
                    }
                }
            }
        } detail: {
            if let id = selection, let c = item(id) {
                DetailView(c: store.resolved(c),
                           accountName: store.account(c.accountID)?.name,
                           connect: { connect(c) },
                           edit: { editing = c },
                           delete: { store.remove(c); selection = nil })
            } else {
                VStack(spacing: 24) {
                    ContentUnavailableView(tr("Aucune connexion sélectionnée"),
                                           systemImage: "network",
                                           description: Text(tr("Choisissez une connexion ou créez-en une avec +")))
                        .frame(maxHeight: 220)
                    PublisherLogo(size: 150)
                }
                .frame(maxWidth: .infinity, maxHeight: .infinity)
            }
        }
        .sheet(item: $editing) { c in
            EditorView(draft: c, groups: store.groups, accounts: store.accounts) { saved, pw in
                store.upsert(saved, password: pw)
                selection = saved.id
            }
        }
        .sheet(isPresented: $showAccounts) { AccountsView() }
        .sheet(isPresented: $showChangePw) { ChangePasswordView() }
    }
}

struct DetailView: View {
    let c: Connection
    let accountName: String?
    let connect: () -> Void
    let edit: () -> Void
    let delete: () -> Void

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            HStack(spacing: 12) {
                ProtoIcon(proto: c.proto, size: 32)
                VStack(alignment: .leading) {
                    Text(c.name.isEmpty ? c.host : c.name).font(.title.bold())
                    Text(c.proto.label).foregroundStyle(.secondary)
                }
            }
            Grid(alignment: .leading, horizontalSpacing: 16, verticalSpacing: 8) {
                row(tr("Hôte"), c.host)
                row(tr("Port"), String(c.port))
                row(tr("Utilisateur"), c.username)
                if let accountName { row(tr("Compte"), accountName) }
                if !c.group.isEmpty { row(tr("Groupe"), c.group) }
                if let rp = c.remotePath, !rp.isEmpty { row(tr("Dossier distant"), rp) }
                if !c.keyPath.isEmpty { row(tr("Clé"), c.keyPath) }
                if !c.notes.isEmpty { row(tr("Notes"), c.notes) }
            }
            HStack {
                Button(action: connect) { Label(tr("Connecter"), systemImage: "bolt.fill") }
                    .buttonStyle(.borderedProminent)
                Button { Launcher.copyPassword(c) } label: { Label(tr("Copier le mot de passe"), systemImage: "key") }
                Button(tr("Modifier…"), action: edit)
                Button(tr("Supprimer"), role: .destructive, action: delete)
            }
            Spacer()
        }
        .padding(24)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
    }

    @ViewBuilder private func row(_ k: String, _ v: String) -> some View {
        GridRow {
            Text(k).foregroundStyle(.secondary).gridColumnAlignment(.trailing)
            Text(v.isEmpty ? "—" : v).textSelection(.enabled)
        }
    }
}

// MARK: - Formulaire de connexion

struct EditorView: View {
    private static let newGroupTag = "\u{1}new-group"
    @EnvironmentObject var store: Store

    @State var draft: Connection
    @State private var password = ""
    @State private var showPw = false
    @State private var groupChoice: String
    @State private var newGroupName = ""
    let groups: [String]
    let accounts: [Account]
    let onSave: (Connection, String?) -> Void
    @Environment(\.dismiss) private var dismiss

    init(draft: Connection, groups: [String], accounts: [Account],
         onSave: @escaping (Connection, String?) -> Void) {
        _draft = State(initialValue: draft)
        _groupChoice = State(initialValue: draft.group)
        self.groups = groups
        self.accounts = accounts
        self.onSave = onSave
    }

    private var finalGroup: String {
        groupChoice == Self.newGroupTag ? newGroupName.trimmingCharacters(in: .whitespaces) : groupChoice
    }

    var body: some View {
        VStack(spacing: 0) {
            Form {
                TextField(tr("Nom"), text: $draft.name)
                Picker(tr("Protocole"), selection: $draft.proto) {
                    ForEach(ConnProtocol.allCases) { Text($0.label).tag($0) }
                }
                .onChange(of: draft.proto) { old, new in
                    if draft.port == old.defaultPort { draft.port = new.defaultPort }
                }
                TextField(tr("Hôte"), text: $draft.host)
                TextField(tr("Port"), value: $draft.port, format: .number.grouping(.never))

                Picker(tr("Compte"), selection: $draft.accountID) {
                    Text(tr("Identifiants propres")).tag(UUID?.none)
                    ForEach(accounts) { Text("\($0.name) (\($0.username))").tag(UUID?.some($0.id)) }
                }
                if draft.accountID == nil {
                    TextField(tr("Utilisateur"), text: $draft.username)
                    HStack {
                        if showPw { TextField(tr("Mot de passe"), text: $password) }
                        else { SecureField(tr("Mot de passe"), text: $password) }
                        Button { showPw.toggle() } label: { Image(systemName: showPw ? "eye.slash" : "eye") }
                            .buttonStyle(.borderless)
                    }
                }
                if draft.proto == .ssh || draft.proto == .sftp {
                    HStack {
                        TextField(tr("Clé privée (optionnel)"), text: $draft.keyPath)
                        Button(tr("Choisir…")) {
                            let p = NSOpenPanel()
                            p.showsHiddenFiles = true
                            p.directoryURL = FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent(".ssh")
                            if p.runModal() == .OK, let u = p.url { draft.keyPath = u.path }
                        }
                    }
                }
                if draft.proto == .ssh || draft.proto == .sftp || draft.proto == .ftp {
                    TextField(tr("Dossier distant par défaut"),
                              text: Binding(get: { draft.remotePath ?? "" },
                                            set: { draft.remotePath = $0.isEmpty ? nil : $0 }),
                              prompt: Text("/home/user/projects"))
                    Text(tr("Si ce dossier n'existe pas, la connexion s'ouvre dans le dossier par défaut du serveur."))
                        .font(.caption).foregroundStyle(.secondary)
                }

                if draft.proto == .ssh || draft.proto == .sftp || draft.proto == .ftp {
                    Picker(tr("Thème de console"), selection: $draft.consoleTheme) {
                        Text(tr("Global (Réglages)")).tag(String?.none)
                        ForEach(ConsoleThemes.choices, id: \.id) { Text($0.name).tag(String?.some($0.id)) }
                    }
                }

                Picker(tr("Groupe"), selection: $groupChoice) {
                    Text(tr("Sans groupe")).tag("")
                    ForEach(groups, id: \.self) { Text($0).tag($0) }
                    Divider()
                    Text(tr("Nouveau groupe…")).tag(Self.newGroupTag)
                }
                if groupChoice == Self.newGroupTag {
                    TextField(tr("Nom du nouveau groupe"), text: $newGroupName)
                }
                TextField(tr("Notes"), text: $draft.notes, axis: .vertical).lineLimit(2...5)
            }
            .formStyle(.grouped)

            HStack {
                Spacer()
                Button(tr("Annuler"), role: .cancel) { dismiss() }.keyboardShortcut(.cancelAction)
                Button(tr("Enregistrer")) {
                    if draft.name.isEmpty { draft.name = draft.host }
                    draft.group = finalGroup
                    onSave(draft, draft.accountID == nil ? password : nil)
                    dismiss()
                }
                .keyboardShortcut(.defaultAction)
                .disabled(draft.host.trimmingCharacters(in: .whitespaces).isEmpty
                          || (groupChoice == Self.newGroupTag && finalGroup.isEmpty))
            }
            .padding()
        }
        .frame(width: 500)
        .onAppear { password = store.password(for: draft.id) ?? "" }
    }
}

// MARK: - Gestionnaire de comptes

struct AccountsView: View {
    @EnvironmentObject var store: Store
    @Environment(\.dismiss) private var dismiss
    @State private var editing: Account?
    @State private var toDelete: Account?

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                Text(tr("Comptes")).font(.title2.bold())
                Spacer()
                Button { editing = Account() } label: { Label(tr("Nouveau compte"), systemImage: "plus") }
            }
            Text(tr("Un compte regroupe un nom d'utilisateur et un mot de passe réutilisables par plusieurs connexions."))
                .font(.caption).foregroundStyle(.secondary)

            if store.accounts.isEmpty {
                Spacer()
                Text(tr("Aucun compte pour l'instant.")).foregroundStyle(.secondary).frame(maxWidth: .infinity)
                Spacer()
            } else {
                List {
                    ForEach(store.accounts) { a in
                        HStack {
                            Image(systemName: "person.crop.circle")
                            VStack(alignment: .leading, spacing: 2) {
                                Text(a.name.isEmpty ? a.username : a.name).bold()
                                Text(String(format: tr("%@ · %d connexion(s)"), a.username, store.usage(of: a)))
                                    .font(.caption).foregroundStyle(.secondary)
                            }
                            Spacer()
                            Button(tr("Modifier")) { editing = a }
                            Button(role: .destructive) { toDelete = a } label: { Image(systemName: "trash") }
                        }
                    }
                }
            }
            HStack { Spacer(); Button(tr("Fermer")) { dismiss() }.keyboardShortcut(.defaultAction) }
        }
        .padding()
        .frame(width: 540, height: 420)
        .sheet(item: $editing) { a in
            AccountEditor(draft: a) { acc, pw in store.upsertAccount(acc, password: pw) }
        }
        .confirmationDialog(tr("Supprimer ce compte ?"),
                            isPresented: Binding(get: { toDelete != nil }, set: { if !$0 { toDelete = nil } }),
                            presenting: toDelete) { a in
            Button(tr("Supprimer"), role: .destructive) { store.removeAccount(a) }
        } message: { _ in
            Text(tr("Les connexions qui l'utilisent conservent son nom d'utilisateur et son mot de passe."))
        }
    }
}

struct AccountEditor: View {
    @EnvironmentObject var store: Store
    @State var draft: Account
    @State private var password = ""
    @State private var showPw = false
    let onSave: (Account, String) -> Void
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        VStack(spacing: 0) {
            Form {
                TextField(tr("Libellé"), text: $draft.name, prompt: Text(tr("ex. Admin serveurs")))
                TextField(tr("Utilisateur"), text: $draft.username)
                HStack {
                    if showPw { TextField(tr("Mot de passe"), text: $password) }
                    else { SecureField(tr("Mot de passe"), text: $password) }
                    Button { showPw.toggle() } label: { Image(systemName: showPw ? "eye.slash" : "eye") }
                        .buttonStyle(.borderless)
                }
            }
            .formStyle(.grouped)
            HStack {
                Spacer()
                Button(tr("Annuler"), role: .cancel) { dismiss() }.keyboardShortcut(.cancelAction)
                Button(tr("Enregistrer")) {
                    if draft.name.isEmpty { draft.name = draft.username }
                    onSave(draft, password)
                    dismiss()
                }
                .keyboardShortcut(.defaultAction)
                .disabled(draft.username.trimmingCharacters(in: .whitespaces).isEmpty)
            }
            .padding()
        }
        .frame(width: 440)
        .onAppear { password = store.password(for: draft.id) ?? "" }
    }
}
