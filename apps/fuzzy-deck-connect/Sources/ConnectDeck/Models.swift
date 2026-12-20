import Foundation

enum ConnProtocol: String, Codable, CaseIterable, Identifiable {
    case ssh, sftp, ftp, vnc, rdp
    var id: String { rawValue }
    var label: String { rawValue.uppercased() }
    var defaultPort: Int {
        switch self {
        case .ssh, .sftp: 22
        case .ftp: 21
        case .vnc: 5900
        case .rdp: 3389
        }
    }
    var icon: String {
        switch self {
        case .ssh: "terminal"
        case .sftp: "folder"
        case .ftp: "externaldrive"
        case .vnc: "display"
        case .rdp: "desktopcomputer"
        }
    }
}

struct Connection: Identifiable, Codable, Hashable {
    var id = UUID()
    var name = ""
    var proto: ConnProtocol = .ssh
    var host = ""
    var port = 22
    var username = ""
    var group = ""
    var notes = ""
    var keyPath = ""   // clé privée SSH/SFTP (optionnel)
    var consoleTheme: String?   // modèle de couleurs de la console (nil = réglage global)
    var remotePath: String?   // dossier distant par défaut (SSH, SFTP, FTP)
    var accountID: UUID?   // compte partagé (sinon identifiants propres à la connexion)

    /// Identifiant sous lequel le mot de passe est rangé dans le Trousseau.
    var credentialID: UUID { accountID ?? id }
}

/// Compte réutilisable (nom d'utilisateur + mot de passe) partagé entre plusieurs connexions.
struct Account: Identifiable, Codable, Hashable {
    var id = UUID()
    var name = ""
    var username = ""
}
