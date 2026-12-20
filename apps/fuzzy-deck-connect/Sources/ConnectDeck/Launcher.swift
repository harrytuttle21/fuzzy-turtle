import AppKit
import SwiftTerm

/// Lance chaque protocole avec l'outil le plus adapté.
@MainActor
enum Launcher {
    struct Invocation { let exe: String; let args: [String]; let env: [String] }

    /// SSH et SFTP sont gérés dans l'appli (onglets) ; les autres protocoles via l'outil système.
    static func connect(_ c: Connection) {
        switch c.proto {
        case .ssh, .sftp: openInTerminalApp(c)
        case .vnc: openVNC(c)
        case .rdp: openRDP(c)
        case .ftp: openFTP(c)
        }
    }

    // MARK: Commande ssh / sftp (utilisée par les onglets intégrés)
    static func sshInvocation(_ c: Connection) -> Invocation {
        let isSFTP = c.proto == .sftp
        var args = ["-o", "StrictHostKeyChecking=accept-new", isSFTP ? "-P" : "-p", String(c.port)]
        if !c.keyPath.isEmpty { args += ["-i", c.keyPath] }
        args.append(c.username.isEmpty ? c.host : "\(c.username)@\(c.host)")

        // SSH : cd vers le dossier voulu ; s'il n'existe pas, on reste dans le dossier par défaut.
        if !isSFTP, let rp = c.remotePath?.trimmingCharacters(in: .whitespaces), !rp.isEmpty {
            let notFound = tr("Fuzzy Deck Connect : dossier introuvable, répertoire par défaut conservé.")
            let cmd = "cd \(remoteQuote(rp)) 2>/dev/null || echo \(q(notFound)); exec $SHELL -l"
            args.insert("-t", at: 0)
            args.append(cmd)
        }

        var env = Terminal.getEnvironmentVariables(termName: "xterm-256color")
        env.append("PATH=/usr/bin:/bin:/usr/sbin:/sbin:/usr/local/bin:/opt/homebrew/bin")
        if let sock = ProcessInfo.processInfo.environment["SSH_AUTH_SOCK"] {
            env.append("SSH_AUTH_SOCK=\(sock)")
        }
        if let pw = Store.shared.password(for: c.credentialID), !pw.isEmpty,
           let script = askpassScript(), let file = secretFile(pw) {
            env += ["CD_PWFILE=\(file)", "SSH_ASKPASS=\(script)", "SSH_ASKPASS_REQUIRE=force"]
        }
        return Invocation(exe: isSFTP ? "/usr/bin/sftp" : "/usr/bin/ssh", args: args, env: env)
    }

    // MARK: Mot de passe fourni à ssh sans Trousseau
    // ssh appelle SSH_ASKPASS ; le script relit un fichier temporaire (0600) effacé après 30 s.
    private static var runDir: URL {
        FileManager.default.temporaryDirectory.appendingPathComponent("connectdeck-\(getuid())", isDirectory: true)
    }

    /// Variables d'environnement permettant à ssh d'obtenir le mot de passe sans terminal.
    static func askpassEnvironment(password: String?) -> [String: String] {
        guard let pw = password, !pw.isEmpty, let script = askpassScript(), let file = secretFile(pw) else { return [:] }
        return ["CD_PWFILE": file, "SSH_ASKPASS": script, "SSH_ASKPASS_REQUIRE": "force"]
    }

    static func cleanupSecrets() { try? FileManager.default.removeItem(at: runDir) }

    private static func askpassScript() -> String? {
        let dir = Store.appSupportDir
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        let path = dir.appendingPathComponent("askpass.sh").path
        do {
            try "#!/bin/sh\ncat \"$CD_PWFILE\"\n".write(toFile: path, atomically: true, encoding: .utf8)
            try FileManager.default.setAttributes([.posixPermissions: 0o700], ofItemAtPath: path)
            return path
        } catch { return nil }
    }

    private static func secretFile(_ pw: String) -> String? {
        try? FileManager.default.createDirectory(at: runDir, withIntermediateDirectories: true,
                                                 attributes: [.posixPermissions: 0o700])
        let path = runDir.appendingPathComponent(UUID().uuidString).path
        guard FileManager.default.createFile(atPath: path, contents: Data(pw.utf8),
                                             attributes: [.posixPermissions: 0o600]) else { return nil }
        DispatchQueue.main.asyncAfter(deadline: .now() + 30) { try? FileManager.default.removeItem(atPath: path) }
        return path
    }

    // MARK: Option : ouvrir SSH/SFTP dans Terminal.app
    static func openInTerminalApp(_ c: Connection) {
        let inv = sshInvocation(c)
        let envPart = inv.env.filter { $0.hasPrefix("CD_PWFILE=") || $0.hasPrefix("SSH_ASKPASS") }
            .map { name -> String in
                let parts = name.split(separator: "=", maxSplits: 1).map(String.init)
                return "\(parts[0])=\(q(parts[1]))"
            }.joined(separator: " ")
        var cmd = ([envPart, q(inv.exe)] + inv.args.map(q)).filter { !$0.isEmpty }.joined(separator: " ")
        if c.proto == .sftp, let rp = c.remotePath, !rp.isEmpty {
            let hint = String(format: tr("Dossier distant par défaut : tapez cd %@ dans sftp."), rp)
            cmd = "echo \(q(hint)); " + cmd
        }
        let escaped = cmd.replacingOccurrences(of: "\\", with: "\\\\")
                         .replacingOccurrences(of: "\"", with: "\\\"")
        let src = "tell application \"Terminal\"\nactivate\ndo script \"clear; \(escaped)\"\nend tell"
        var err: NSDictionary?
        NSAppleScript(source: src)?.executeAndReturnError(&err)
        if let err { alert(tr("Impossible d'ouvrir Terminal"), "\(err)") }
    }

    // MARK: Clé d'hôte modifiée : supprimer l'ancienne entrée de known_hosts
    static func forgetHostKey(host: String, port: Int) -> (ok: Bool, output: String) {
        let spec = port == 22 ? host : "[\(host)]:\(port)"
        let p = Process()
        p.executableURL = URL(fileURLWithPath: "/usr/bin/ssh-keygen")
        p.arguments = ["-R", spec]
        let pipe = Pipe()
        p.standardOutput = pipe; p.standardError = pipe
        do { try p.run() } catch { return (false, error.localizedDescription) }
        p.waitUntilExit()
        let out = String(data: pipe.fileHandleForReading.readDataToEndOfFile(), encoding: .utf8) ?? ""
        return (p.terminationStatus == 0, out)
    }

    // MARK: VNC via Partage d'écran
    private static func openVNC(_ c: Connection) {
        var u = URLComponents()
        u.scheme = "vnc"; u.host = c.host; u.port = c.port
        if !c.username.isEmpty { u.user = c.username }
        if let pw = Store.shared.password(for: c.credentialID), !pw.isEmpty { u.password = pw }
        if let url = u.url { NSWorkspace.shared.open(url) }
    }

    // MARK: RDP via fichier .rdp (Windows App / Microsoft Remote Desktop)
    private static func openRDP(_ c: Connection) {
        let content = """
        full address:s:\(c.host):\(c.port)
        username:s:\(c.username)
        prompt for credentials:i:0
        """
        let file = FileManager.default.temporaryDirectory
            .appendingPathComponent("\(c.name.isEmpty ? c.host : c.name).rdp")
        do {
            try content.write(to: file, atomically: true, encoding: .utf8)
            copyPassword(c)
            NSWorkspace.shared.open(file)
        } catch { alert(tr("Erreur RDP"), error.localizedDescription) }
    }

    // MARK: FTP via le gestionnaire ftp:// par défaut
    private static func openFTP(_ c: Connection) {
        var u = URLComponents()
        u.scheme = "ftp"; u.host = c.host; u.port = c.port
        if !c.username.isEmpty { u.user = c.username }
        if let rp = c.remotePath?.trimmingCharacters(in: .whitespaces), !rp.isEmpty {
            u.path = rp.hasPrefix("/") ? rp : "/" + rp
        }
        copyPassword(c)
        if let url = u.url { NSWorkspace.shared.open(url) }
    }

    // MARK: Presse-papiers temporaire
    static func copyPassword(_ c: Connection, seconds: Double = 45) {
        guard let pw = Store.shared.password(for: c.credentialID), !pw.isEmpty else { return }
        let pb = NSPasteboard.general
        pb.clearContents()
        pb.setString(pw, forType: .string)
        pb.setString("", forType: NSPasteboard.PasteboardType("org.nspasteboard.ConcealedType"))
        let count = pb.changeCount
        DispatchQueue.main.asyncAfter(deadline: .now() + seconds) {
            if pb.changeCount == count { pb.clearContents() }
        }
    }

    // MARK: Utilitaires
    private static func q(_ s: String) -> String {
        "'" + s.replacingOccurrences(of: "'", with: "'\\''") + "'"
    }

    /// Protège le chemin tout en gardant l'expansion de `~`.
    private static func remoteQuote(_ p: String) -> String {
        if p == "~" { return "~" }
        if p.hasPrefix("~/") { return "~/" + q(String(p.dropFirst(2))) }
        return q(p)
    }

    private static func alert(_ title: String, _ text: String) {
        let a = NSAlert()
        a.messageText = title
        a.informativeText = text
        a.runModal()
    }
}
