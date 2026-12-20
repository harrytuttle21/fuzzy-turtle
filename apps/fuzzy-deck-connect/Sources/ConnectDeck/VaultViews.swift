import SwiftUI
import AppKit

/// Boîtes de dialogue communes
@MainActor
enum VaultUI {
    static func chooseFolder(message: String) -> URL? {
        let p = NSOpenPanel()
        p.canChooseDirectories = true
        p.canChooseFiles = false
        p.canCreateDirectories = true
        p.prompt = tr("Choisir")
        p.message = message
        return p.runModal() == .OK ? p.url : nil
    }

    static func chooseVaultFile() -> URL? {
        let p = NSOpenPanel()
        p.canChooseFiles = true
        p.canChooseDirectories = false
        p.message = tr("Choisissez un fichier de coffre Fuzzy Deck Connect (.vault)")
        return p.runModal() == .OK ? p.url : nil
    }

    static func moveVault(_ store: Store) {
        guard let folder = chooseFolder(message: tr("Nouveau dossier pour le coffre")) else { return }
        do { try store.moveVault(toFolder: folder) }
        catch {
            let a = NSAlert()
            a.messageText = tr("Déplacement impossible")
            a.informativeText = error.localizedDescription
            a.runModal()
        }
    }
}

// MARK: - Première utilisation : créer ou ouvrir un coffre

struct SetupView: View {
    @EnvironmentObject var store: Store
    @State private var folder = Store.defaultVaultURL.deletingLastPathComponent()
    @State private var pw = ""
    @State private var pw2 = ""
    @State private var importOld = true
    @State private var error: String?
    @State private var busy = false

    private var valid: Bool { pw.count >= 8 && pw == pw2 }

    var body: some View {
        VStack(spacing: 14) {
            PublisherLogo(size: 130)
            Text(tr("Créer votre coffre Fuzzy Deck Connect")).font(.title2.bold())
            Text(tr("Vos connexions et mots de passe sont chiffrés (AES-256) dans un fichier local protégé par un mot de passe maître. Sans ce mot de passe, il est impossible de les récupérer."))
                .font(.callout).foregroundStyle(.secondary).multilineTextAlignment(.center)
                .fixedSize(horizontal: false, vertical: true)
            Form {
                LabeledContent(tr("Dossier du coffre")) {
                    HStack {
                        Text(folder.path).lineLimit(1).truncationMode(.middle)
                        Button(tr("Choisir…")) {
                            if let f = VaultUI.chooseFolder(message: tr("Où stocker le fichier ConnectDeck.vault ?")) { folder = f }
                        }
                    }
                }
                SecureField(tr("Mot de passe maître (8 caractères min.)"), text: $pw)
                SecureField(tr("Confirmation"), text: $pw2)
                if Store.legacyExists {
                    Toggle(tr("Importer mes connexions existantes (lecture unique du Trousseau)"), isOn: $importOld)
                }
            }
            .formStyle(.grouped)
            if let error { Text(error).foregroundStyle(.red) }
            HStack {
                Button(tr("Ouvrir un coffre existant…")) {
                    if let u = VaultUI.chooseVaultFile() { store.openExistingVault(u) }
                }
                Spacer()
                Button(tr("Créer le coffre")) { create() }
                    .buttonStyle(.borderedProminent)
                    .keyboardShortcut(.defaultAction)
                    .disabled(!valid || busy)
            }
        }
        .padding(28)
        .frame(width: 580)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
    }

    private func create() {
        busy = true; error = nil
        defer { busy = false }
        do {
            try store.createVault(at: folder.appendingPathComponent("ConnectDeck.vault"),
                                  password: pw, importLegacy: Store.legacyExists && importOld)
        } catch { self.error = error.localizedDescription }
    }
}

// MARK: - Déverrouillage

struct UnlockView: View {
    @EnvironmentObject var store: Store
    @State private var pw = ""
    @State private var error: String?

    var body: some View {
        VStack(spacing: 14) {
            PublisherLogo(size: 150)
            Text(tr("Coffre verrouillé")).font(.title2.bold())
            Text(store.vaultURL.path).font(.caption).foregroundStyle(.secondary)
                .lineLimit(1).truncationMode(.middle).frame(maxWidth: 420)
            SecureField(tr("Mot de passe maître"), text: $pw)
                .textFieldStyle(.roundedBorder).frame(width: 280)
                .onSubmit(unlock)
            if let error { Text(error).foregroundStyle(.red).font(.caption) }
            Button(tr("Déverrouiller"), action: unlock)
                .buttonStyle(.borderedProminent)
                .keyboardShortcut(.defaultAction)
                .disabled(pw.isEmpty)
            HStack {
                Button(tr("Ouvrir un autre coffre…")) {
                    if let u = VaultUI.chooseVaultFile() { store.openExistingVault(u); error = nil }
                }
                Button(tr("Créer un nouveau coffre…")) { store.goToSetup() }
            }
            .buttonStyle(.link)
        }
        .padding(28)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
    }

    private func unlock() {
        if let e = store.unlock(password: pw) { error = e.localizedDescription; pw = "" }
    }
}

// MARK: - Changer le mot de passe maître

struct ChangePasswordView: View {
    @EnvironmentObject var store: Store
    @Environment(\.dismiss) private var dismiss
    @State private var current = ""
    @State private var new1 = ""
    @State private var new2 = ""
    @State private var error: String?

    var body: some View {
        VStack(spacing: 0) {
            Form {
                SecureField(tr("Mot de passe actuel"), text: $current)
                SecureField(tr("Nouveau mot de passe (8 caractères min.)"), text: $new1)
                SecureField(tr("Confirmation"), text: $new2)
                if let error { Text(error).foregroundStyle(.red) }
            }
            .formStyle(.grouped)
            HStack {
                Spacer()
                Button(tr("Annuler"), role: .cancel) { dismiss() }.keyboardShortcut(.cancelAction)
                Button(tr("Changer")) {
                    do { try store.changePassword(current: current, new: new1); dismiss() }
                    catch { self.error = error.localizedDescription }
                }
                .keyboardShortcut(.defaultAction)
                .disabled(current.isEmpty || new1.count < 8 || new1 != new2)
            }
            .padding()
        }
        .frame(width: 440)
    }
}
