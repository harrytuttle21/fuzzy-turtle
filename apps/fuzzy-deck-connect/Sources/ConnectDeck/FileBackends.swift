import Foundation

// MARK: - Modèles

struct FileEntry: Identifiable, Hashable {
    var name: String
    var isDir: Bool
    var isLink = false
    var size: Int64 = 0
    var modified: Date?
    var id: String { name }
    /// Clés de tri (KeyPathComparator exige des valeurs Comparable non optionnelles).
    var modifiedSort: Date { modified ?? .distantPast }
    var ext: String {
        guard !isDir, let i = name.lastIndex(of: "."), i != name.startIndex else { return "" }
        return String(name[name.index(after: i)...]).lowercased()
    }
}

struct FSError: LocalizedError {
    var message: String
    var authFailed = false
    var errorDescription: String? { message }
}

enum PathUtil {
    static func join(_ dir: String, _ name: String) -> String {
        dir.hasSuffix("/") ? dir + name : dir + "/" + name
    }
    static func parent(_ p: String) -> String {
        if p == "/" || p.isEmpty { return "/" }
        let t = p.hasSuffix("/") ? String(p.dropLast()) : p
        guard let i = t.lastIndex(of: "/") else { return "/" }
        return i == t.startIndex ? "/" : String(t[..<i])
    }
}

/// Abstraction commune : disque local, SFTP (OpenSSH) ou FTP (curl).
protocol FileBackend: AnyObject, Sendable {
    var isLocal: Bool { get }
    func connect(env: [String: String]) async throws
    func disconnect() async
    func home() async throws -> String
    func list(_ path: String) async throws -> [FileEntry]
    func mkdir(_ path: String) async throws
    func rename(_ from: String, _ to: String) async throws
    func removeFile(_ path: String) async throws
    func removeDir(_ path: String) async throws
    func download(_ remote: String, to local: URL, size: Int64, progress: @escaping @Sendable (Double?) -> Void) async throws
    func upload(_ local: URL, to remote: String, progress: @escaping @Sendable (Double?) -> Void) async throws
    func cancelCurrent()
}

// MARK: - Exécution de processus

final class ProcessBox: @unchecked Sendable {
    private let lock = NSLock()
    private var p: Process?
    func set(_ x: Process?) { lock.lock(); p = x; lock.unlock() }
    func terminate() { lock.lock(); let x = p; lock.unlock(); x?.terminate() }
}

private final class DataBox: @unchecked Sendable {
    private let lock = NSLock()
    private var d = Data()
    func append(_ x: Data) { lock.lock(); d.append(x); lock.unlock() }
    var data: Data { lock.lock(); defer { lock.unlock() }; return d }
}

func runProcess(_ exe: String, _ args: [String], env: [String: String]? = nil, input: String? = nil,
                box: ProcessBox? = nil,
                onStderr: (@Sendable (String) -> Void)? = nil) async throws -> (status: Int32, out: String, err: String) {
    try await withCheckedThrowingContinuation { cont in
        DispatchQueue.global().async {
            let p = Process()
            p.executableURL = URL(fileURLWithPath: exe)
            p.arguments = args
            if let env { p.environment = env }
            let outPipe = Pipe(), errPipe = Pipe(), inPipe = Pipe()
            p.standardOutput = outPipe
            p.standardError = errPipe
            p.standardInput = inPipe
            let errBox = DataBox()
            errPipe.fileHandleForReading.readabilityHandler = { h in
                let d = h.availableData
                if d.isEmpty { return }
                errBox.append(d)
                if let onStderr { onStderr(String(decoding: d, as: UTF8.self)) }
            }
            do { try p.run() } catch { cont.resume(throwing: error); return }
            box?.set(p)
            if let input { try? inPipe.fileHandleForWriting.write(contentsOf: Data(input.utf8)) }
            try? inPipe.fileHandleForWriting.close()
            let out = outPipe.fileHandleForReading.readDataToEndOfFile()
            p.waitUntilExit()
            errPipe.fileHandleForReading.readabilityHandler = nil
            errBox.append(errPipe.fileHandleForReading.readDataToEndOfFile())
            box?.set(nil)
            cont.resume(returning: (p.terminationStatus,
                                    String(decoding: out, as: UTF8.self),
                                    String(decoding: errBox.data, as: UTF8.self)))
        }
    }
}

private func lastLine(_ s: String) -> String {
    s.split(whereSeparator: \.isNewline).map { $0.trimmingCharacters(in: .whitespaces) }
        .last(where: { !$0.isEmpty && !$0.hasPrefix("sftp>") }) ?? ""
}

/// Suit la taille du fichier local pendant un téléchargement.
private func pollSize(_ url: URL, total: Int64, progress: @escaping @Sendable (Double?) -> Void) -> Task<Void, Never> {
    Task.detached {
        while !Task.isCancelled {
            let sz = ((try? FileManager.default.attributesOfItem(atPath: url.path))?[.size] as? NSNumber)?.int64Value ?? 0
            if total > 0 { progress(min(1, Double(sz) / Double(total))) } else { progress(nil) }
            try? await Task.sleep(nanoseconds: 200_000_000)
        }
    }
}

// MARK: - Analyse des listings (ls -l Unix ou format IIS)

enum ListParser {
    private static let unix = try! NSRegularExpression(
        pattern: #"^([\-dlbcpsDLBCPS])([rwxsStTl\-+@.]{9,11})\s+\d+\s+\S+\s+\S+\s+(\d+)\s+([A-Za-z]{3})\s+(\d{1,2})\s+(\d{1,2}:\d{2}|\d{4})\s+(.+)$"#)
    private static let iis = try! NSRegularExpression(
        pattern: #"^(\d{2})-(\d{2})-(\d{2,4})\s+(\d{1,2}):(\d{2})(AM|PM)\s+(<DIR>|\d+)\s+(.+)$"#)

    static func parse(_ text: String) -> [FileEntry] {
        var result: [FileEntry] = []
        for raw in text.split(whereSeparator: \.isNewline) {
            let line = String(raw).trimmingCharacters(in: CharacterSet(charactersIn: "\r"))
            let ns = line as NSString
            let range = NSRange(location: 0, length: ns.length)
            func g(_ m: NSTextCheckingResult, _ i: Int) -> String { ns.substring(with: m.range(at: i)) }
            if let m = unix.firstMatch(in: line, range: range) {
                let kind = g(m, 1).lowercased()
                var name = g(m, 7)
                let isLink = kind == "l"
                if isLink, let r = name.range(of: " -> ") { name = String(name[..<r.lowerBound]) }
                if name == "." || name == ".." { continue }
                result.append(FileEntry(name: name, isDir: kind == "d", isLink: isLink,
                                        size: Int64(g(m, 3)) ?? 0,
                                        modified: date(month: g(m, 4), day: g(m, 5), tail: g(m, 6))))
            } else if let e = lenient(line) {
                result.append(e)
            } else if let m = iis.firstMatch(in: line, range: range) {
                var comps = DateComponents()
                comps.month = Int(g(m, 1)); comps.day = Int(g(m, 2))
                var y = Int(g(m, 3)) ?? 0; if y < 100 { y += 2000 }
                comps.year = y
                var h = (Int(g(m, 4)) ?? 0) % 12; if g(m, 6) == "PM" { h += 12 }
                comps.hour = h; comps.minute = Int(g(m, 5))
                let isDir = g(m, 7) == "<DIR>"
                result.append(FileEntry(name: g(m, 8), isDir: isDir, size: isDir ? 0 : (Int64(g(m, 7)) ?? 0),
                                        modified: Calendar(identifier: .gregorian).date(from: comps)))
            }
        }
        return result
    }

    /// Repli : « permissions liens user group taille <date…> nom », avec date « Mon DD hh:mm/aaaa » ou ISO.
    private static func lenient(_ line: String) -> FileEntry? {
        guard let first = line.first, "-dlbcps".contains(first) else { return nil }
        let parts = line.split(separator: " ", maxSplits: 8, omittingEmptySubsequences: true).map(String.init)
        guard parts.count >= 9, parts[0].count >= 10 else { return nil }
        // Chercher la taille : premier champ numérique après les 2 premiers
        var name = parts[8]
        var size = Int64(parts[4]) ?? 0
        var when: Date? = nil
        if parts[5].contains("-") {                      // 2026-11-16 10:00 nom
            let rest = line.split(separator: " ", maxSplits: 7, omittingEmptySubsequences: true).map(String.init)
            if rest.count >= 8 {
                size = Int64(rest[4]) ?? 0
                let f = DateFormatter(); f.locale = Locale(identifier: "en_US_POSIX"); f.dateFormat = "yyyy-MM-dd HH:mm"
                when = f.date(from: rest[5] + " " + rest[6]); name = rest[7]
            }
        } else {
            when = date(month: parts[5], day: parts[6], tail: parts[7])
        }
        if let r = name.range(of: " -> "), first == "l" { name = String(name[..<r.lowerBound]) }
        if name == "." || name == ".." || name.isEmpty { return nil }
        return FileEntry(name: name, isDir: first == "d", isLink: first == "l", size: size, modified: when)
    }

    private static func date(month: String, day: String, tail: String) -> Date? {
        let months = ["jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"]
        guard let mi = months.firstIndex(of: month.lowercased()), let d = Int(day) else { return nil }
        let cal = Calendar(identifier: .gregorian)
        var c = DateComponents(); c.month = mi + 1; c.day = d
        if tail.contains(":") {
            let p = tail.split(separator: ":")
            c.hour = Int(p[0]); c.minute = Int(p[1])
            let now = Date()
            let year = cal.component(.year, from: now)
            c.year = year
            if let dt = cal.date(from: c), dt > now.addingTimeInterval(86_400) { c.year = year - 1 }
        } else {
            c.year = Int(tail)
        }
        return cal.date(from: c)
    }
}

// MARK: - Disque local

final class LocalBackend: FileBackend, @unchecked Sendable {
    var isLocal: Bool { true }
    func connect(env: [String: String]) async throws {}
    func disconnect() async {}
    func home() async throws -> String { NSHomeDirectory() }

    func list(_ path: String) async throws -> [FileEntry] {
        let keys: [URLResourceKey] = [.isDirectoryKey, .isSymbolicLinkKey, .fileSizeKey, .contentModificationDateKey]
        let urls: [URL]
        do {
            urls = try FileManager.default.contentsOfDirectory(at: URL(fileURLWithPath: path),
                                                               includingPropertiesForKeys: keys, options: [])
        } catch { throw FSError(message: error.localizedDescription) }
        return urls.map { u in
            let v = try? u.resourceValues(forKeys: Set(keys))
            let link = v?.isSymbolicLink ?? false
            var isDir = v?.isDirectory ?? false
            if link { var d: ObjCBool = false; FileManager.default.fileExists(atPath: u.path, isDirectory: &d); isDir = d.boolValue }
            return FileEntry(name: u.lastPathComponent, isDir: isDir, isLink: link,
                             size: Int64(v?.fileSize ?? 0), modified: v?.contentModificationDate)
        }
    }

    private func wrap(_ f: () throws -> Void) throws {
        do { try f() } catch { throw FSError(message: error.localizedDescription) }
    }
    func mkdir(_ path: String) async throws { try wrap { try FileManager.default.createDirectory(atPath: path, withIntermediateDirectories: false) } }
    func rename(_ from: String, _ to: String) async throws { try wrap { try FileManager.default.moveItem(atPath: from, toPath: to) } }
    func removeFile(_ path: String) async throws { try wrap { try FileManager.default.removeItem(atPath: path) } }
    func removeDir(_ path: String) async throws { try wrap { try FileManager.default.removeItem(atPath: path) } }
    func download(_ remote: String, to local: URL, size: Int64, progress: @escaping @Sendable (Double?) -> Void) async throws {}
    func upload(_ local: URL, to remote: String, progress: @escaping @Sendable (Double?) -> Void) async throws {}
    func cancelCurrent() {}
}

// MARK: - SFTP via OpenSSH (connexion maître partagée : un seul mot de passe, opérations rapides)

final class SFTPBackend: FileBackend, @unchecked Sendable {
    private static let lock = NSLock()
    private static var live: [String: String] = [:]    // ControlPath -> cible

    /// À appeler à la fermeture de l'appli : ferme les connexions maîtres restantes.
    static func shutdownAll() {
        lock.lock(); let all = live; live = [:]; lock.unlock()
        for (cp, target) in all {
            let p = Process()
            p.executableURL = URL(fileURLWithPath: "/usr/bin/ssh")
            p.arguments = ["-O", "exit", "-o", "ControlPath=\(cp)", target]
            p.standardOutput = FileHandle.nullDevice; p.standardError = FileHandle.nullDevice
            try? p.run(); p.waitUntilExit()
        }
    }

    private let conn: Connection
    private let cp: String
    private let box = ProcessBox()

    init(conn: Connection) {
        self.conn = conn
        self.cp = "/tmp/cd-" + String(UUID().uuidString.prefix(8)).lowercased()
    }

    var isLocal: Bool { false }
    private var target: String { conn.username.isEmpty ? conn.host : "\(conn.username)@\(conn.host)" }

    private func q(_ s: String) -> String {
        "\"" + s.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"") + "\""
    }

    func connect(env: [String: String]) async throws {
        var args = ["-fN", "-o", "ControlMaster=yes", "-o", "ControlPath=\(cp)", "-o", "ControlPersist=3600",
                    "-o", "StrictHostKeyChecking=accept-new", "-o", "ConnectTimeout=15", "-p", String(conn.port)]
        if env["SSH_ASKPASS"] == nil { args += ["-o", "BatchMode=yes"] }
        if !conn.keyPath.isEmpty { args += ["-i", conn.keyPath] }
        args.append(target)
        var full = ProcessInfo.processInfo.environment
        for (k, v) in env { full[k] = v }
        let errFile = NSTemporaryDirectory() + "cd-err-" + UUID().uuidString
        let status: Int32 = await withCheckedContinuation { cont in
            DispatchQueue.global().async {
                let p = Process()
                p.executableURL = URL(fileURLWithPath: "/usr/bin/ssh")
                p.arguments = args
                p.environment = full
                p.standardInput = FileHandle.nullDevice
                p.standardOutput = FileHandle.nullDevice
                FileManager.default.createFile(atPath: errFile, contents: nil)
                p.standardError = FileHandle(forWritingAtPath: errFile)
                do { try p.run() } catch { cont.resume(returning: -1); return }
                p.waitUntilExit()
                cont.resume(returning: p.terminationStatus)
            }
        }
        let err = (try? String(contentsOfFile: errFile, encoding: .utf8)) ?? ""
        try? FileManager.default.removeItem(atPath: errFile)
        guard status == 0 else {
            if err.contains("Permission denied") { throw FSError(message: lastLine(err), authFailed: true) }
            if err.contains("HOST IDENTIFICATION HAS CHANGED") || err.contains("Host key verification failed") {
                throw FSError(message: String(format: tr("Clé d'hôte modifiée pour %@ : supprimez l'ancienne entrée (ssh-keygen -R) ou utilisez l'onglet terminal."), conn.host))
            }
            throw FSError(message: lastLine(err).isEmpty ? tr("Connexion impossible") : lastLine(err))
        }
        Self.lock.lock(); Self.live[cp] = target; Self.lock.unlock()
    }

    func disconnect() async {
        _ = try? await runProcess("/usr/bin/ssh", ["-O", "exit", "-o", "ControlPath=\(cp)", target])
        Self.lock.lock(); Self.live[cp] = nil; Self.lock.unlock()
    }

    @discardableResult
    private func sftp(_ commands: String) async throws -> String {
        let args = ["-b", "-", "-o", "BatchMode=yes", "-o", "ControlPath=\(cp)", "-P", String(conn.port), target]
        let r = try await runProcess("/usr/bin/sftp", args, input: commands + "\n", box: box)
        if r.status != 0 {
            let msg = lastLine(r.err).isEmpty ? lastLine(r.out) : lastLine(r.err)
            throw FSError(message: msg.isEmpty ? tr("Opération SFTP échouée") : msg)
        }
        return r.out
    }

    func home() async throws -> String {
        let out = try await sftp("pwd")
        for l in out.split(whereSeparator: \.isNewline) {
            if let r = l.range(of: "Remote working directory: ") { return String(l[r.upperBound...]) }
        }
        return "/"
    }
    func list(_ path: String) async throws -> [FileEntry] {
        let out = try await sftp("ls -la \(q(path))")
        let entries = ListParser.parse(out)
        if entries.isEmpty {
            let sample = out.split(whereSeparator: \.isNewline).filter { !$0.hasPrefix("sftp>") }.prefix(3).joined(separator: " | ")
            if !sample.isEmpty { throw FSError(message: String(format: tr("Format de liste non reconnu : %@"), sample)) }
        }
        return entries
    }
    func mkdir(_ path: String) async throws { try await sftp("mkdir \(q(path))") }
    func rename(_ from: String, _ to: String) async throws { try await sftp("rename \(q(from)) \(q(to))") }
    func removeFile(_ path: String) async throws { try await sftp("rm \(q(path))") }
    func removeDir(_ path: String) async throws { try await sftp("rmdir \(q(path))") }

    func download(_ remote: String, to local: URL, size: Int64, progress: @escaping @Sendable (Double?) -> Void) async throws {
        let poll = pollSize(local, total: size, progress: progress)
        defer { poll.cancel() }
        try await sftp("get -p \(q(remote)) \(q(local.path))")
        progress(1)
    }
    func upload(_ local: URL, to remote: String, progress: @escaping @Sendable (Double?) -> Void) async throws {
        progress(nil)
        try await sftp("put -p \(q(local.path)) \(q(remote))")
        progress(1)
    }
    func cancelCurrent() { box.terminate() }
}

// MARK: - FTP via curl (identifiants passés par stdin, jamais dans la ligne de commande)

final class FTPBackend: FileBackend, @unchecked Sendable {
    private let conn: Connection
    private let password: String
    private let box = ProcessBox()

    init(conn: Connection, password: String) { self.conn = conn; self.password = password }
    var isLocal: Bool { false }

    private func esc(_ s: String) -> String {
        s.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"")
    }

    private func url(_ path: String, dir: Bool = false) -> String {
        var p = path.hasPrefix("/") ? path : "/" + path
        if dir && !p.hasSuffix("/") { p += "/" }
        return "ftp://\(conn.host):\(conn.port)" + (p.addingPercentEncoding(withAllowedCharacters: .urlPathAllowed) ?? p)
    }

    @discardableResult
    private func curl(_ url: String, extra: [String] = [], quotes: [String] = [], progressBar: Bool = false,
                      onProgress: (@Sendable (Double) -> Void)? = nil) async throws -> String {
        let user = conn.username.isEmpty ? "anonymous:anonymous@" : "\(conn.username):\(password)"
        let cfg = "url = \"\(esc(url))\"\nuser = \"\(esc(user))\"\n"
        var args = (progressBar ? ["-#"] : ["-sS"]) + ["--connect-timeout", "15", "-K", "-"] + extra
        for qc in quotes { args += ["-Q", qc] }
        let regex = try! NSRegularExpression(pattern: #"(\d{1,3}(?:\.\d)?)%"#)
        let r = try await runProcess("/usr/bin/curl", args, input: cfg, box: box, onStderr: { chunk in
            guard progressBar, let onProgress else { return }
            let ns = chunk as NSString
            if let m = regex.matches(in: chunk, range: NSRange(location: 0, length: ns.length)).last,
               let v = Double(ns.substring(with: m.range(at: 1))) { onProgress(v / 100) }
        })
        if r.status != 0 {
            let msg = lastLine(r.err.replacingOccurrences(of: "\r", with: "\n"))
            let auth = r.status == 67 || r.err.contains(" 530")
            throw FSError(message: msg.isEmpty ? tr("Opération FTP échouée") : msg, authFailed: auth)
        }
        return r.out
    }

    func connect(env: [String: String]) async throws { _ = try await curl(url("/", dir: true), extra: ["-l"]) }
    func disconnect() async {}
    func home() async throws -> String { "/" }
    func list(_ path: String) async throws -> [FileEntry] { ListParser.parse(try await curl(url(path, dir: true))) }
    func mkdir(_ path: String) async throws { try await curl(url("/", dir: true), extra: ["-o", "/dev/null"], quotes: ["MKD \(path)"]) }
    func rename(_ from: String, _ to: String) async throws {
        try await curl(url("/", dir: true), extra: ["-o", "/dev/null"], quotes: ["RNFR \(from)", "RNTO \(to)"])
    }
    func removeFile(_ path: String) async throws { try await curl(url("/", dir: true), extra: ["-o", "/dev/null"], quotes: ["DELE \(path)"]) }
    func removeDir(_ path: String) async throws { try await curl(url("/", dir: true), extra: ["-o", "/dev/null"], quotes: ["RMD \(path)"]) }

    func download(_ remote: String, to local: URL, size: Int64, progress: @escaping @Sendable (Double?) -> Void) async throws {
        let poll = pollSize(local, total: size, progress: progress)
        defer { poll.cancel() }
        try await curl(url(remote), extra: ["-o", local.path])
        progress(1)
    }
    func upload(_ local: URL, to remote: String, progress: @escaping @Sendable (Double?) -> Void) async throws {
        progress(nil)
        try await curl(url(remote), extra: ["-T", local.path], progressBar: true, onProgress: { progress($0) })
        progress(1)
    }
    func cancelCurrent() { box.terminate() }
}
