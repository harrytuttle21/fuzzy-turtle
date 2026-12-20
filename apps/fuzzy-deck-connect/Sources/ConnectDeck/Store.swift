import Foundation
import AppKit
import CryptoKit

/// Contenu chiffré du coffre.
struct Database: Codable {
    var connections: [Connection] = []
    var accounts: [Account] = []
    var secrets: [String: String] = [:]      // UUID (connexion ou compte) -> mot de passe
    var seededLocal: Bool?                   // connexion « Local terminal » déjà créée
    var defaultGroupApplied: Bool?           // « Local terminal » rangé dans le groupe « Défaut »
}

/// Enveloppe écrite sur disque (seul `data` est chiffré).
struct VaultFile: Codable {
    var format = "ConnectDeckVault"
    var version = 1
    var kdf = "PBKDF2-HMAC-SHA256"
    var iterations: Int
    var salt: String
    var data: String
}

enum VaultError: LocalizedError {
    case wrongPassword, unreadable, exists, io(String)
    var errorDescription: String? {
        switch self {
        case .wrongPassword: return tr("Mot de passe maître incorrect.")
        case .unreadable: return tr("Fichier de coffre illisible ou corrompu.")
        case .exists: return tr("Un coffre existe déjà à cet emplacement.")
        case .io(let m): return m
        }
    }
}

@MainActor
final class Store: ObservableObject {
    static let shared = Store()
    enum State { case needsSetup, locked, unlocked }

    @Published private(set) var state: State = .needsSetup
    @Published private(set) var vaultURL: URL
    @Published var items: [Connection] = [] { didSet { save() } }
    @Published var accounts: [Account] = [] { didSet { save() } }
    @Published var saveError: String?

    private var secrets: [String: String] = [:]
    private var key: SymmetricKey?
    private var salt = Data()
    private var iterations = VaultCrypto.defaultIterations
    private var loading = false
    private var seededLocal = false
    private var defaultGroupApplied = false
    private static let defaultsKey = "vaultPath"

    static var appSupportDir: URL {
        FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
            .appendingPathComponent("ConnectDeck", isDirectory: true)
    }
    static var defaultVaultURL: URL { appSupportDir.appendingPathComponent("ConnectDeck.vault") }

    private init() {
        // L'identifiant du bundle a changé (com.example… -> com.fuzzyturtle…) : on reprend l'ancien emplacement.
        let saved = UserDefaults.standard.string(forKey: Self.defaultsKey)
            ?? UserDefaults(suiteName: "com.example.connectdeck")?.string(forKey: Self.defaultsKey)
        vaultURL = saved.map { URL(fileURLWithPath: $0) } ?? Self.defaultVaultURL
        state = FileManager.default.fileExists(atPath: vaultURL.path) ? .locked : .needsSetup
    }

    // MARK: - Cycle de vie du coffre

    func createVault(at url: URL, password: String, importLegacy: Bool) throws {
        if FileManager.default.fileExists(atPath: url.path) { throw VaultError.exists }
        do { try FileManager.default.createDirectory(at: url.deletingLastPathComponent(),
                                                     withIntermediateDirectories: true) }
        catch { throw VaultError.io(error.localizedDescription) }
        let newSalt = VaultCrypto.randomBytes(16)
        guard let k = VaultCrypto.deriveKey(password: password, salt: newSalt, iterations: VaultCrypto.defaultIterations)
        else { throw VaultError.unreadable }
        salt = newSalt; key = k; iterations = VaultCrypto.defaultIterations
        setLocation(url)
        loading = true
        items = []; accounts = []; secrets = [:]
        if importLegacy { self.importLegacy() }
        seededLocal = false
        defaultGroupApplied = false
        seedLocalIfNeeded()
        loading = false
        do { try writeVault() } catch { key = nil; throw VaultError.io(error.localizedDescription) }
        state = .unlocked
    }

    /// Retourne nil si le coffre est ouvert, sinon l'erreur.
    func unlock(password: String) -> VaultError? {
        do {
            let r = try readVault(password: password)
            loading = true
            items = r.db.connections; accounts = r.db.accounts; secrets = r.db.secrets
            seededLocal = r.db.seededLocal ?? false
            defaultGroupApplied = r.db.defaultGroupApplied ?? false
            loading = false
            key = r.key; salt = r.salt; iterations = r.iterations
            state = .unlocked
            seedLocalIfNeeded()
            return nil
        } catch let e as VaultError { return e } catch { return .unreadable }
    }

    func lock() {
        key = nil
        loading = true
        items = []; accounts = []; secrets = [:]
        loading = false
        state = .locked
    }

    func openExistingVault(_ url: URL) { setLocation(url); state = .locked }
    func goToSetup() { state = .needsSetup }

    func changePassword(current: String, new: String) throws {
        _ = try readVault(password: current)
        let newSalt = VaultCrypto.randomBytes(16)
        guard let k = VaultCrypto.deriveKey(password: new, salt: newSalt, iterations: VaultCrypto.defaultIterations)
        else { throw VaultError.unreadable }
        salt = newSalt; key = k; iterations = VaultCrypto.defaultIterations
        do { try writeVault() } catch { throw VaultError.io(error.localizedDescription) }
    }

    /// Déplace le fichier du coffre dans un autre dossier.
    func moveVault(toFolder folder: URL) throws {
        let dest = folder.appendingPathComponent(vaultURL.lastPathComponent)
        guard dest.path != vaultURL.path else { return }
        if FileManager.default.fileExists(atPath: dest.path) { throw VaultError.exists }
        let old = vaultURL
        vaultURL = dest
        do { try writeVault() } catch { vaultURL = old; throw VaultError.io(error.localizedDescription) }
        try? FileManager.default.removeItem(at: old)
        UserDefaults.standard.set(dest.path, forKey: Self.defaultsKey)
    }

    private func setLocation(_ url: URL) {
        vaultURL = url
        UserDefaults.standard.set(url.path, forKey: Self.defaultsKey)
    }

    // MARK: - Lecture / écriture chiffrées

    private func readVault(password: String) throws -> (db: Database, key: SymmetricKey, salt: Data, iterations: Int) {
        guard let raw = try? Data(contentsOf: vaultURL),
              let file = try? JSONDecoder().decode(VaultFile.self, from: raw),
              let fileSalt = Data(base64Encoded: file.salt),
              let blob = Data(base64Encoded: file.data),
              let k = VaultCrypto.deriveKey(password: password, salt: fileSalt, iterations: file.iterations)
        else { throw VaultError.unreadable }
        guard let box = try? AES.GCM.SealedBox(combined: blob),
              let plain = try? AES.GCM.open(box, using: k) else { throw VaultError.wrongPassword }
        guard let db = try? JSONDecoder().decode(Database.self, from: plain) else { throw VaultError.unreadable }
        return (db, k, fileSalt, file.iterations)
    }

    private func writeVault() throws {
        guard let key else { return }
        let plain = try JSONEncoder().encode(Database(connections: items, accounts: accounts, secrets: secrets, seededLocal: seededLocal, defaultGroupApplied: defaultGroupApplied))
        let sealed = try AES.GCM.seal(plain, using: key)
        guard let combined = sealed.combined else { throw VaultError.unreadable }
        let file = VaultFile(iterations: iterations, salt: salt.base64EncodedString(), data: combined.base64EncodedString())
        let enc = JSONEncoder()
        enc.outputFormatting = [.prettyPrinted]
        try enc.encode(file).write(to: vaultURL, options: .atomic)
        try? FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: vaultURL.path)
    }

    private func save() {
        guard state == .unlocked, !loading else { return }
        do { try writeVault(); saveError = nil } catch { saveError = String(format: tr("Écriture du coffre impossible : %@"), error.localizedDescription) }
    }

    /// Connexion par défaut « Local terminal » (127.0.0.1, port 22), créée une seule fois.
    private func seedLocalIfNeeded() {
        // Migration : modèle de console « W&B » supprimé
        for i in items.indices where items[i].consoleTheme == "wb" { items[i].consoleTheme = nil }
        if seededLocal && !defaultGroupApplied {
            // Coffres existants : ranger « Local terminal » dans « Défaut » (une seule fois)
            for i in items.indices where items[i].name == "Local terminal" && items[i].host == "127.0.0.1" && items[i].group.isEmpty {
                items[i].group = "Défaut"
            }
            defaultGroupApplied = true
        }
        guard !seededLocal else { return }
        var c = Connection()
        c.name = "Local terminal"
        c.group = "Défaut"
        c.proto = .ssh
        c.host = "127.0.0.1"
        c.port = 22
        c.username = NSUserName()
        items.insert(c, at: 0)
        seededLocal = true
        defaultGroupApplied = true
    }

    // MARK: - Import des anciennes données (JSON + Trousseau)

    static var legacyExists: Bool {
        FileManager.default.fileExists(atPath: appSupportDir.appendingPathComponent("connections.json").path)
    }

    private func importLegacy() {
        let dir = Self.appSupportDir
        let cURL = dir.appendingPathComponent("connections.json")
        let aURL = dir.appendingPathComponent("accounts.json")
        if let d = try? Data(contentsOf: cURL), let v = try? JSONDecoder().decode([Connection].self, from: d) { items = v }
        if let d = try? Data(contentsOf: aURL), let v = try? JSONDecoder().decode([Account].self, from: d) { accounts = v }
        for c in items { if let pw = Keychain.get(for: c.id) { secrets[c.id.uuidString] = pw } }
        for a in accounts { if let pw = Keychain.get(for: a.id) { secrets[a.id.uuidString] = pw } }
        for u in [cURL, aURL] where FileManager.default.fileExists(atPath: u.path) {
            try? FileManager.default.moveItem(at: u, to: u.appendingPathExtension("imported"))
        }
    }

    // MARK: - Mots de passe

    func password(for id: UUID) -> String? { secrets[id.uuidString] }

    func setPassword(_ pw: String?, for id: UUID) {
        if let pw, !pw.isEmpty { secrets[id.uuidString] = pw } else { secrets.removeValue(forKey: id.uuidString) }
        save()
    }

    // MARK: - Données

    var groups: [String] { Array(Set(items.map(\.group)).subtracting([""])).sorted() }

    func account(_ id: UUID?) -> Account? { id.flatMap { id in accounts.first { $0.id == id } } }

    func resolved(_ c: Connection) -> Connection {
        var x = c
        if let a = account(c.accountID) { x.username = a.username } else { x.accountID = nil }
        return x
    }

    /// `password == nil` : la connexion utilise un compte, pas de mot de passe propre.
    func upsert(_ c: Connection, password: String?) {
        if let i = items.firstIndex(where: { $0.id == c.id }) { items[i] = c } else { items.append(c) }
        setPassword(password, for: c.id)
    }

    func remove(_ c: Connection) {
        setPassword(nil, for: c.id)
        items.removeAll { $0.id == c.id }
    }

    func upsertAccount(_ a: Account, password: String) {
        if let i = accounts.firstIndex(where: { $0.id == a.id }) { accounts[i] = a } else { accounts.append(a) }
        setPassword(password, for: a.id)
    }

    func removeAccount(_ a: Account) {
        let pw = password(for: a.id)
        for i in items.indices where items[i].accountID == a.id {
            items[i].accountID = nil
            items[i].username = a.username
            if let pw { secrets[items[i].id.uuidString] = pw }
        }
        setPassword(nil, for: a.id)
        accounts.removeAll { $0.id == a.id }
    }

    func usage(of a: Account) -> Int { items.filter { $0.accountID == a.id }.count }
}
