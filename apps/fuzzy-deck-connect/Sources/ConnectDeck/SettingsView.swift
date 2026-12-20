import SwiftUI

/// Fenêtre Réglages (⌘,) : thème, langue, souris.
struct SettingsView: View {
    @AppStorage("appearance") private var appearance = Appearance.system.rawValue
    @AppStorage("language") private var language = "auto"
    @AppStorage("copyOnSelect") private var copyOnSelect = true
    @AppStorage("mouseSelectsText") private var mouseSelects = true
    @AppStorage("autoLockMinutes") private var autoLock = 0
    @AppStorage("consoleTheme") private var consoleTheme = "default"
    @AppStorage("customFg") private var cFg = "E6E6E6"
    @AppStorage("customBg") private var cBg = "1C1C1E"
    @AppStorage("customCursor") private var cCur = "FFFFFF"
    @AppStorage("customSel") private var cSel = "3A5F9A"

    private func colorBinding(_ s: Binding<String>, _ def: UInt32) -> Binding<Color> {
        Binding(get: { Color(hex: UInt32(s.wrappedValue, radix: 16) ?? def) },
                set: { s.wrappedValue = $0.hexString })
    }

    var body: some View {
        Form {
            Section(tr("Apparence")) {
                Picker(tr("Thème"), selection: $appearance) {
                    ForEach(Appearance.allCases) { Text($0.label).tag($0.rawValue) }
                }
                .pickerStyle(.segmented)
                Picker(tr("Langue"), selection: $language) {
                    Text(tr("Automatique (système)")).tag("auto")
                    ForEach(Lang.allCases) { Text($0.label).tag($0.rawValue) }
                }
            }
            Section(tr("Sécurité")) {
                Picker(tr("Verrouillage automatique"), selection: $autoLock) {
                    Text(tr("Jamais")).tag(0)
                    ForEach([1, 2, 5, 10, 15, 30, 60], id: \.self) { m in
                        Text(String(format: tr("Après %d min d'inactivité"), m)).tag(m)
                    }
                }
                Text(tr("Le coffre se verrouille après ce délai sans clavier ni souris ; les sessions ouvertes restent actives."))
                    .font(.caption).foregroundStyle(.secondary)
            }
            Section(tr("Console (SSH et fichiers)")) {
                Picker(tr("Modèle de couleurs"), selection: $consoleTheme) {
                    ForEach(ConsoleThemes.choices, id: \.id) { Text($0.name).tag($0.id) }
                }
                if consoleTheme == "custom" {
                    ColorPicker(tr("Texte"), selection: colorBinding($cFg, 0xE6E6E6), supportsOpacity: false)
                    ColorPicker(tr("Fond"), selection: colorBinding($cBg, 0x1C1C1E), supportsOpacity: false)
                    ColorPicker(tr("Curseur"), selection: colorBinding($cCur, 0xFFFFFF), supportsOpacity: false)
                    ColorPicker(tr("Sélection"), selection: colorBinding($cSel, 0x3A5F9A), supportsOpacity: false)
                }
                if let t = ConsoleThemes.theme(for: consoleTheme) {
                    Text("user@host:~$ ls -la")
                        .font(.system(.body, design: .monospaced))
                        .foregroundStyle(t.fgColor)
                        .frame(maxWidth: .infinity, alignment: .leading)
                        .padding(8)
                        .background(t.bgColor, in: RoundedRectangle(cornerRadius: 6))
                }
                Text(tr("Chaque connexion ou onglet peut choisir son propre modèle."))
                    .font(.caption).foregroundStyle(.secondary)
            }
            Section(tr("Souris et presse-papiers")) {
                Toggle(tr("Copier automatiquement le texte sélectionné"), isOn: $copyOnSelect)
                Toggle(tr("Sélection à la souris prioritaire (sinon Maj + glisser)"), isOn: $mouseSelects)
                Text(tr("Clic du milieu : coller. Clic droit : menu Copier / Coller."))
                    .font(.caption).foregroundStyle(.secondary)
            }
            Section {
                LabeledContent(tr("Version"), value: "\(AppInfo.version) (\(AppInfo.build))")
            }
        }
        .formStyle(.grouped)
        .frame(width: 520)
        .padding()
    }
}
