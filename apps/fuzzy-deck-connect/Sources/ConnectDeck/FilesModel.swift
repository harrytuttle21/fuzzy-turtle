import SwiftUI
import AppKit

enum Side {
    case left, right
    var other: Side { self == .left ? .right : .left }
    var tag: String { self == .left ? "L" : "R" }
}

enum PaneSource: Hashable {
    case local
    case connection(UUID)
}

enum FileDialog: Identifiable {
    case mkdir
    case rename(FileEntry)
    case delete([FileEntry])
    var id: String {
        switch self {
        case .mkdir: return "mkdir"
        case .rename(let e): return "rename-" + e.name
        case .delete: return "delete"
        }
    }
}

// MARK: - Un panneau (local ou distant)

@MainActor
final class PaneModel: ObservableObject {
    let side: Side
    weak var owner: FilesModel?

    @Published var source: PaneSource = .local
    @Published var sourceLabel = tr("Local")
    @Published var path = "/"
    @Published var pathText = "/"
    @Published var entries: [FileEntry] = []
    @Published var selection = Set<String>()
    @Published var loading = false
    @Published var error: String?
    @Published var showHidden = false
    @Published var needsPassword = false
    @Published var sortOrder: [KeyPathComparator<FileEntry>] = [KeyPathComparator(\FileEntry.name)]

    private(set) var backend: FileBackend?
    private var pendingSource: PaneSource?
    private var pendingStart: String?

    init(side: Side) { self.side = side }

    var visible: [FileEntry] {
        let list = entries.filter { showHidden || !$0.name.hasPrefix(".") }
        var out = list.filter { $0.isDir }.sorted(using: sortOrder) + list.filter { !$0.isDir }.sorted(using: sortOrder)
        if path != "/" { out.insert(FileEntry(name: "..", isDir: true), at: 0) }
        return out
    }

    var selectedEntries: [FileEntry] { entries.filter { selection.contains($0.name) } }

    // MARK: Ouverture d'une source

    func openSource(_ src: PaneSource, store: Store, startPath: String? = nil, password: String? = nil) async {
        loading = true; error = nil; needsPassword = false
        if let old = backend, !old.isLocal { await old.disconnect() }
        backend = nil; entries = []; selection = []
        source = src

        switch src {
        case .local:
            backend = LocalBackend()
            sourceLabel = tr("Local")
            await cd(startPath ?? NSHomeDirectory(), fallback: NSHomeDirectory())

        case .connection(let id):
            guard let c = store.items.first(where: { $0.id == id }) else { loading = false; return }
            let r = store.resolved(c)
            sourceLabel = c.name.isEmpty ? c.host : c.name
            let pw = password ?? store.password(for: r.credentialID)
            let b: FileBackend
            var env: [String: String] = [:]
            if r.proto == .ftp { b = FTPBackend(conn: r, password: pw ?? "") }
            else { b = SFTPBackend(conn: r); env = Launcher.askpassEnvironment(password: pw) }
            do {
                try await b.connect(env: env)
                backend = b
                let home = try await b.home()
                owner?.log(String(format: tr("Connecté à %@"), sourceLabel))
                var wanted = (startPath ?? r.remotePath)?.trimmingCharacters(in: .whitespaces) ?? ""
                if wanted.hasPrefix("~") { wanted = home + wanted.dropFirst() }
                await cd(wanted.isEmpty ? home : wanted, fallback: home)
            } catch {
                let e = error as? FSError
                if e?.authFailed == true && password == nil {
                    pendingSource = src; pendingStart = startPath; needsPassword = true
                }
                self.error = error.localizedDescription
                owner?.log(String(format: tr("Erreur : %@"), error.localizedDescription))
            }
        }
        loading = false
    }

    func retry(password: String, store: Store) async {
        guard let s = pendingSource else { return }
        await openSource(s, store: store, startPath: pendingStart, password: password)
    }

    // MARK: Navigation

    func cd(_ p: String, fallback: String? = nil) async {
        guard let b = backend else { return }
        loading = true
        do {
            let list = try await b.list(p)
            path = p; pathText = p; entries = list; selection = []; error = nil
        } catch {
            if let fb = fallback, fb != p {
                owner?.log(String(format: tr("Dossier %@ introuvable, dossier par défaut conservé."), p))
                await cd(fb)
                return
            }
            self.error = error.localizedDescription
            pathText = path
            owner?.log(String(format: tr("Erreur : %@"), error.localizedDescription))
        }
        loading = false
    }

    func reload() async { if backend != nil { await cd(path) } }
    func up() async { await cd(PathUtil.parent(path)) }

    func enter(_ e: FileEntry) async {
        if e.name == ".." { await up(); return }
        let p = PathUtil.join(path, e.name)
        if e.isDir { await cd(p) }
        else if backend?.isLocal == true { NSWorkspace.shared.open(URL(fileURLWithPath: p)) }
    }
}

// MARK: - File d'attente de transferts

final class CancelFlag: @unchecked Sendable {
    private let lock = NSLock()
    private var v = false
    var value: Bool { lock.lock(); defer { lock.unlock() }; return v }
    func set() { lock.lock(); v = true; lock.unlock() }
}

@MainActor
final class TransferJob: ObservableObject, Identifiable {
    enum State: Equatable { case waiting, running, done, failed(String), cancelled }

    let id = UUID()
    let title: String
    let entries: [FileEntry]
    let src: FileBackend, dst: FileBackend
    let srcDir: String, dstDir: String
    let move: Bool
    @Published var state: State = .waiting
    @Published var progress: Double? = 0
    @Published var detail = ""
    /// Drapeau d'annulation lisible depuis les tâches de transfert (hors thread principal).
    let flag = CancelFlag()
    var cancelled: Bool { flag.value }

    init(title: String, entries: [FileEntry], src: FileBackend, dst: FileBackend, srcDir: String, dstDir: String, move: Bool) {
        self.title = title; self.entries = entries; self.src = src; self.dst = dst
        self.srcDir = srcDir; self.dstDir = dstDir; self.move = move
    }

    func cancel() {
        flag.set()
        if state == .waiting { state = .cancelled }
        src.cancelCurrent(); dst.cancelCurrent()
    }
}

/// Opérations récursives, indépendantes de l'interface.
enum Transfer {
    static func copy(_ e: FileEntry, from src: FileBackend, srcDir: String, to dst: FileBackend, dstDir: String,
                     report: @escaping @Sendable (String, Double?) -> Void,
                     cancelled: @escaping @Sendable () -> Bool) async throws {
        if cancelled() { throw CancellationError() }
        let sp = PathUtil.join(srcDir, e.name)
        let dp = PathUtil.join(dstDir, e.name)
        if e.isDir {
            report(e.name, nil)
            if dst.isLocal { try? FileManager.default.createDirectory(atPath: dp, withIntermediateDirectories: true) }
            else { try? await dst.mkdir(dp) }          // le dossier existe peut-être déjà
            for c in try await src.list(sp) {
                try await copy(c, from: src, srcDir: sp, to: dst, dstDir: dp, report: report, cancelled: cancelled)
            }
            return
        }
        report(e.name, 0)
        switch (src.isLocal, dst.isLocal) {
        case (true, true):
            try? FileManager.default.removeItem(atPath: dp)
            try FileManager.default.copyItem(atPath: sp, toPath: dp)
        case (false, true):
            try await src.download(sp, to: URL(fileURLWithPath: dp), size: e.size) { report(e.name, $0) }
        case (true, false):
            try await dst.upload(URL(fileURLWithPath: sp), to: dp) { report(e.name, $0) }
        case (false, false):
            let tmp = FileManager.default.temporaryDirectory.appendingPathComponent("cd-xfer-" + UUID().uuidString)
            defer { try? FileManager.default.removeItem(at: tmp) }
            try await src.download(sp, to: tmp, size: e.size) { report(e.name, ($0 ?? 0) / 2) }
            try await dst.upload(tmp, to: dp) { report(e.name, 0.5 + ($0 ?? 0) / 2) }
        }
    }

    static func remove(_ e: FileEntry, in b: FileBackend, dir: String) async throws {
        let p = PathUtil.join(dir, e.name)
        if e.isDir && !e.isLink {
            for c in try await b.list(p) { try await remove(c, in: b, dir: p) }
            try await b.removeDir(p)
        } else {
            try await b.removeFile(p)
        }
    }
}

// MARK: - Modèle de l'onglet « Fichiers »

@MainActor
final class FilesModel: ObservableObject {
    let connection: Connection
    let left = PaneModel(side: .left)
    let right = PaneModel(side: .right)
    @Published var active: Side = .left
    @Published var jobs: [TransferJob] = []
    @Published var logLines: [String] = []
    @Published var dialog: FileDialog?

    private let store = Store.shared
    private var runner: Task<Void, Never>?

    init(connection: Connection) {
        self.connection = connection
        left.owner = self
        right.owner = self
    }

    var activePane: PaneModel { active == .left ? left : right }
    var otherPane: PaneModel { active == .left ? right : left }
    func pane(_ s: Side) -> PaneModel { s == .left ? left : right }

    func log(_ s: String) {
        logLines.append(s)
        if logLines.count > 200 { logLines.removeFirst(logLines.count - 200) }
    }

    func start() async {
        await left.openSource(.local, store: store)
        await right.openSource(.connection(connection.id), store: store, startPath: connection.remotePath)
    }

    func shutdown() {
        let l = left.backend, r = right.backend
        Task { await l?.disconnect(); await r?.disconnect() }
    }

    func switchPane() { active = active.other }

    // MARK: Copier / déplacer

    func copySelected(move: Bool) {
        let items = activePane.selectedEntries
        guard !items.isEmpty else { return }
        enqueue(items, from: activePane, to: otherPane, move: move)
    }

    func enqueue(_ items: [FileEntry], from src: PaneModel, to dst: PaneModel, move: Bool) {
        guard let sb = src.backend, !items.isEmpty else { return }
        enqueue(items, srcBackend: sb, srcDir: src.path, dst: dst, move: move)
    }

    func enqueue(_ items: [FileEntry], srcBackend: FileBackend, srcDir: String, dst: PaneModel, move: Bool) {
        guard let db = dst.backend else { return }
        let first = items[0].name + (items.count > 1 ? " (+\(items.count - 1))" : "")
        let title = String(format: tr(move ? "Déplacement : %@" : "Copie : %@"), first)
        jobs.append(TransferJob(title: title, entries: items, src: srcBackend, dst: db,
                                srcDir: srcDir, dstDir: dst.path, move: move))
        pump()
    }

    private func pump() {
        guard runner == nil else { return }
        runner = Task { [weak self] in
            while let self, let job = self.jobs.first(where: { $0.state == .waiting }) {
                await self.run(job)
            }
            self?.runner = nil
        }
    }

    private func run(_ job: TransferJob) async {
        job.state = .running
        let total = job.entries.count
        do {
            for (i, e) in job.entries.enumerated() {
                let report: @Sendable (String, Double?) -> Void = { name, frac in
                    Task { @MainActor in
                        job.detail = name
                        job.progress = (Double(i) + (frac ?? 0)) / Double(total)
                    }
                }
                let flag = job.flag
                let cancelled: @Sendable () -> Bool = { flag.value }
                try await Transfer.copy(e, from: job.src, srcDir: job.srcDir, to: job.dst, dstDir: job.dstDir,
                                        report: report, cancelled: cancelled)
                if job.move { try await Transfer.remove(e, in: job.src, dir: job.srcDir) }
            }
            job.progress = 1
            job.state = .done
            log(job.title + " ✓")
        } catch {
            if job.cancelled || error is CancellationError { job.state = .cancelled }
            else { job.state = .failed(error.localizedDescription) }
            log(String(format: tr("Erreur : %@"), error.localizedDescription))
        }
        await left.reload()
        await right.reload()
    }

    func clearFinished() {
        jobs.removeAll { if case .waiting = $0.state { return false }; if case .running = $0.state { return false }; return true }
    }

    // MARK: Dossier / renommer / supprimer

    func askDelete() {
        let items = activePane.selectedEntries
        if !items.isEmpty { dialog = .delete(items) }
    }

    func askRename() {
        if let e = activePane.selectedEntries.first { dialog = .rename(e) }
    }

    func makeFolder(_ name: String) async {
        let p = activePane
        guard let b = p.backend, !name.isEmpty else { return }
        do { try await b.mkdir(PathUtil.join(p.path, name)); await p.reload() }
        catch { p.error = error.localizedDescription; log(String(format: tr("Erreur : %@"), error.localizedDescription)) }
    }

    func rename(_ e: FileEntry, to newName: String) async {
        let p = activePane
        guard let b = p.backend, !newName.isEmpty, newName != e.name else { return }
        do { try await b.rename(PathUtil.join(p.path, e.name), PathUtil.join(p.path, newName)); await p.reload() }
        catch { p.error = error.localizedDescription; log(String(format: tr("Erreur : %@"), error.localizedDescription)) }
    }

    func delete(_ items: [FileEntry]) async {
        let p = activePane
        guard let b = p.backend else { return }
        p.loading = true
        do { for e in items { try await Transfer.remove(e, in: b, dir: p.path) } }
        catch { p.error = error.localizedDescription; log(String(format: tr("Erreur : %@"), error.localizedDescription)) }
        p.loading = false
        await p.reload()
    }

    // MARK: Glisser-déposer

    private static let dragPrefix = "connectdeck-files:"

    func dragPayload(for e: FileEntry, in pane: PaneModel) -> String {
        let names = pane.selection.contains(e.name) ? Array(pane.selection) : [e.name]
        return Self.dragPrefix + pane.side.tag + ":" + names.filter { $0 != ".." }.joined(separator: "\n")
    }

    /// Dépôt d'éléments venant de l'autre panneau.
    func handleDrop(_ payloads: [String], onto dst: PaneModel) -> Bool {
        var done = false
        for p in payloads where p.hasPrefix(Self.dragPrefix) {
            let rest = p.dropFirst(Self.dragPrefix.count)
            guard let colon = rest.firstIndex(of: ":") else { continue }
            let tag = String(rest[..<colon])
            let names = Set(rest[rest.index(after: colon)...].split(separator: "\n").map(String.init))
            let srcPane = tag == "L" ? left : right
            guard srcPane !== dst else { continue }
            let items = srcPane.entries.filter { names.contains($0.name) }
            if !items.isEmpty { enqueue(items, from: srcPane, to: dst, move: false); done = true }
        }
        return done
    }

    /// Dépôt de fichiers depuis le Finder.
    func handleFileURLs(_ urls: [URL], onto dst: PaneModel) -> Bool {
        let local = LocalBackend()
        var groups: [String: [FileEntry]] = [:]
        for u in urls where u.isFileURL {
            let v = try? u.resourceValues(forKeys: [.isDirectoryKey, .fileSizeKey])
            groups[u.deletingLastPathComponent().path, default: []]
                .append(FileEntry(name: u.lastPathComponent, isDir: v?.isDirectory ?? false, size: Int64(v?.fileSize ?? 0)))
        }
        for (dir, items) in groups { enqueue(items, srcBackend: local, srcDir: dir, dst: dst, move: false) }
        return !groups.isEmpty
    }
}
