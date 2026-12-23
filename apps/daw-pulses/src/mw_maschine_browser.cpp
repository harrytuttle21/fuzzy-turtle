// Fuzzy John DAW Pulses — fenetre principale : mode BROWSER de la Maschine (RC6a), comme le navigateur du pilote
// (mk3_live.py, V6v → V6v8) : choisir un sample ou un instrument et le poser sur le son vise (le son choisi).
// Ecran gauche : les 16 pads du groupe ; ecran droit : racines, dossiers et fichiers.
// 4D tourne / haut-bas / encodeur 5 : choisir ; 4D droite : entrer ; clic : entrer, ou LOAD sur un fichier (RC6a1) ; 4D gauche ou < : remonter ; Shift + < : racines.
// 5 PREHEAR (essai sur le son vise, puis une note), 6 LOAD (Shift + LOAD : instrument en kit), 7 CANCEL (remet les
// essais et ferme), 8 PIN / UNPIN (favoris) ; encodeur 6 : volume de la pre-ecoute. SoundFont : la liste de ses
// instruments. Reglages de l'appli (choix 2a, 3c) : QSettings browser/prehear, prehearVolume, pins, dir.
// Licence : GPLv3.
#include "maschine_draw.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <filesystem>

using namespace maschinedraw;

namespace
{
constexpr int kBrRows = 7;                          // 7 lignes : l'aide et les encodeurs restent visibles
constexpr qint64 kTryDelay = 250, kPlayDelay = 120;  // ms sur un fichier avant l'essai ; entre l'essai et la note
constexpr int kGateMs = 1500;                        // duree de la note de pre-ecoute
const QStringList kAudioExt { "wav", "aif", "aiff", "flac", "ogg", "mp3", "m4a", "aac", "caf" };
const QStringList kInstExt { "sfz", "dspreset", "sf2", "sf3" };

QString same (const QString& path) { return QDir::cleanPath (path).normalized (QString::NormalizationForm_C); }
bool isInstrument (const QString& path) { return kInstExt.contains (QFileInfo (path.section ('#', 0, 0)).suffix().toLower()); }
bool isSoundFont (const QString& path)
{
    const QString s = QFileInfo (path).suffix().toLower();
    return s == "sf2" || s == "sf3";
}
bool longToLoad (const QString& path)                // plugin ou instrument sur le pad : pas d'essai (rechargement long)
{
    return plugins::isPluginSound (path) || isInstrument (path);
}

QString plain (const QString& text)                  // les ecrans n'ont que l'alphabet simple
{
    QString out;
    for (const QChar c : text.normalized (QString::NormalizationForm_D))
        if (c.unicode() >= 32 && c.unicode() < 127)
            out += c;
        else if (c.category() != QChar::Mark_NonSpacing)
            out += c == QChar (0x2019) ? QChar ('\'') : QChar ('?');
    return out;
}
QString shortText (const QString& text, int n) { return text.size() <= n ? text : text.left (n - 2) + ".."; }
}

// ------------------------------------------------------------------------------ reglages

QString MainWindow::browserDriverSettings()
{
    const QString env = qEnvironmentVariable ("FUZZY_DRIVER_SETTINGS");
    if (! env.isEmpty())
        return env;
    const QString projects = Project::repoDir();     // prototypes/maschine-hid/projects
    return projects.isEmpty() ? QString() : QFileInfo (projects).absolutePath() + "/fuzzy_settings.json";
}

bool MainWindow::prehearOn() const { return QSettings().value ("browser/prehear", true).toBool(); }
int MainWindow::prehearVolume() const { return std::clamp (QSettings().value ("browser/prehearVolume", 10).toInt(), 0, 100); }
QStringList MainWindow::browserPins() const { return QSettings().value ("browser/pins").toStringList(); }

// ------------------------------------------------------------------------------ la liste

QList<MainWindow::BrItem> MainWindow::browserRoots() const
{
    QList<BrItem> out;
    auto add = [&out] (const QString& label, const QString& path, const QString& kind)
    {
        if (path.isEmpty() || ! QFileInfo (path).isDir())
            return;
        for (const BrItem& i : std::as_const (out))
            if (same (i.path) == same (path))
                return;
        out << BrItem { label, QDir::cleanPath (path), kind, true };
    };
    add ("Samples Folder", QSettings().value ("general/samplesDir").toString(), "samples");
    for (const QString& p : browserPins())
        add (QDir (p).dirName().isEmpty() ? p : QDir (p).dirName(), p, "pinned");
    if (! project.file.isEmpty())
        add ("Project samples (" + plain (project.name) + ")", QFileInfo (project.file).absolutePath() + "/samples", "project");
    for (const QString& d : diskList())
        add ("Disk " + (QDir (d).dirName() == "mmcblk0p1" ? QString ("SD card") : QDir (d).dirName()), d, "disk");
    QStringList kitBases;                            // comme listKits : prototypes/kits (ou celui de l'appli), Fuzzy Kits
    for (const QString& k : listKits())
        if (! kitBases.contains (QFileInfo (k).absolutePath()))
            kitBases << QFileInfo (k).absolutePath();
    add ("Fuzzy Kits", kitsDir(), "kits");
    for (const QString& b : std::as_const (kitBases))
        add ("Test kits", b, "kits");
    add ("Music", QDir::homePath() + "/Music", "music");
    return out;
}

void MainWindow::browserList (const QString& select)
{
    brError.clear();
    brItems.clear();
    if (brDir.isEmpty())
        brItems = browserRoots();
    else
    {
        std::error_code ec;                          // QDir ne dit pas pourquoi un dossier est vide
        std::filesystem::directory_iterator probe (std::filesystem::path (brDir.toStdU16String()), ec);
        if (ec)
            brError = QFileInfo (brDir).exists() ? "Cannot read this folder (macOS rights?)" : "Folder or disk not found";
        const QDir dir (brDir);
        const auto sort = QDir::Name | QDir::IgnoreCase | QDir::LocaleAware;
        for (const QString& name : dir.entryList (QDir::Dirs | QDir::NoDotAndDotDot, sort))
            if (! name.endsWith (".app"))
                brItems << BrItem { name, dir.filePath (name), {}, true };
        for (const QString& name : dir.entryList (QDir::Files, sort))
            if (const QString s = QFileInfo (name).suffix().toLower(); kAudioExt.contains (s) || kInstExt.contains (s))
                brItems << BrItem { name, dir.filePath (name), {}, false };
    }
    brSel = std::clamp (brSel, 0, std::max (0, (int) brItems.size() - 1));
    for (int k = 0; k < brItems.size() && ! select.isEmpty(); ++k)
        if (same (brItems[k].path) == same (select))
        {
            brSel = k;
            break;
        }
}

// ------------------------------------------------------------------------------ ouvrir, fermer

void MainWindow::browserPressed()
{
    if (maschineMode == ModeBrowser)
    {
        const int view = std::exchange (brDrums, kNotDrums);
        setMaschineMode (view == kNotDrums ? ModeNone : ModeDrums, true);   // browserClose remet les essais
        if (view != kNotDrums)                       // C2 : ouvert depuis DRUMS : retour a DRUMS, sur le son qu'on vient de charger
        {
            viewBefore = view;
            drumsView->selectedPad = state.sound;
            drumsView->update();
            refreshMaschine();
        }
        return;
    }
    brDrums = kNotDrums;
    if (maschineMode == ModeDrums)                   // C2b : bouton BROWSER ou Shift + LOAD : le son de la ligne choisie
    {
        brDrums = viewBefore;
        selectSound (drumsView->selectedPad);
    }
    brTrial.clear();
    brDueMs = brPlayMs = 0;
    brSounding = -1;
    brKnobAcc = brVolAcc = 0;
    brPresetFile.clear();
    brTarget = { state.group, state.sound.load() };
    brDir = QSettings().value ("browser/dir").toString();
    bool known = false;                              // le dernier dossier, s'il est encore dans une racine
    for (const BrItem& r : browserRoots())
        known |= ! brDir.isEmpty() && (same (brDir) == same (r.path) || same (brDir).startsWith (same (r.path) + "/"));
    if (! known || ! QFileInfo (brDir).isDir())
        brDir.clear();
    brSel = 0;
    browserList();
    brAskPins.clear();                               // choix 2a : les favoris du pilote, proposes une seule fois
    if (! QSettings().value ("browser/driverPinsAsked").toBool())
    {
        QFile f (browserDriverSettings());
        if (f.open (QIODevice::ReadOnly))
        {
            const QStringList mine = browserPins();
            for (const auto v : QJsonDocument::fromJson (f.readAll()).object().value ("browser").toObject().value ("pins").toArray())
                if (const QString p = v.toString(); QFileInfo (p).isDir() && ! mine.contains (p) && ! brAskPins.contains (p))
                    brAskPins << p;
        }
        if (brAskPins.isEmpty())
            QSettings().setValue ("browser/driverPinsAsked", true);
    }
    if (! brTimer)
    {
        brTimer = new QTimer (this);
        brTimer->setInterval (40);
        connect (brTimer, &QTimer::timeout, this, [this] { browserTick (QDateTime::currentMSecsSinceEpoch()); });
    }
    brTimer->start();
    setMaschineMode (ModeBrowser);
    toast ("BROWSER: SOUND " + QString::number (brTarget.second).rightJustified (2, '0'));
}

void MainWindow::browserClose()
{
    browserCut();
    browserUndoTrial();
    brPresetFile.clear();
    brAskPins.clear();
    brDueMs = brPlayMs = 0;
    if (brTimer)
        brTimer->stop();
    QSettings().setValue ("browser/dir", brDir);
}

void MainWindow::browserCut()
{
    if (brSounding >= 0)                             // la pre-ecoute qui joue encore s'arrete
        engine->cut (brSounding % 16 + 1, brSounding / 16);
    brSounding = -1;
}

void MainWindow::browserUndoTrial()
{
    if (brTrial.isEmpty())
        return;
    for (auto it = brTrial.cbegin(); it != brTrial.cend(); ++it)
        state.samples[(size_t) it.key()] = it.value();
    brTrial.clear();
    syncSamples();
    refreshMaschine();
}

// ------------------------------------------------------------------------------ se deplacer

void MainWindow::browserSchedule()
{
    const BrItem item = brItems.value (brSel);
    brDueMs = 0;
    if (! item.path.isEmpty() && ! item.folder && prehearOn() && prehearVolume() > 0 && ! isInstrument (item.path))
    {
        brDuePath = item.path;                       // un instrument n'est pas essaye (long a charger)
        brDueMs = QDateTime::currentMSecsSinceEpoch() + kTryDelay;
    }
}

void MainWindow::browserMove (int n)
{
    if (! brPresetFile.isEmpty())                    // instruments d'un SoundFont ; Shift : banque suivante / precedente
    {
        if (brPresets.isEmpty() || ! n)
            return;
        if (! maschineShift)
            brPresetSel = std::clamp (brPresetSel + n, 0, (int) brPresets.size() - 1);
        else if (n > 0)
        {
            const int bank = brPresets[brPresetSel].bank;
            for (int k = 0; k < brPresets.size(); ++k)
                if (brPresets[k].bank > bank)
                {
                    brPresetSel = k;
                    break;
                }
        }
        else
        {
            int target = brPresets[brPresetSel].bank;
            for (const BrPreset& p : std::as_const (brPresets))
                if (p.bank < brPresets[brPresetSel].bank)
                    target = p.bank;                 // la derniere banque plus petite
            for (int k = 0; k < brPresets.size(); ++k)
                if (brPresets[k].bank == target)
                {
                    brPresetSel = k;
                    break;
                }
        }
        refreshMaschine();
        return;
    }
    if (! n || brItems.isEmpty() || ! brAskPins.isEmpty())
        return;
    const int sel = std::clamp (brSel + n, 0, (int) brItems.size() - 1);
    if (sel != brSel)
    {
        brSel = sel;
        browserCut();                                // autre fichier : l'ancien s'arrete
        browserSchedule();
    }
    refreshMaschine();
}

void MainWindow::browserEnter()
{
    if (const BrItem item = brItems.value (brSel); item.folder && ! item.path.isEmpty())
    {
        brDir = item.path;
        brSel = 0;
        brDueMs = 0;
        browserList();
    }
}

void MainWindow::browserBack (bool roots)
{
    if (brDir.isEmpty())
        return;
    const QString came = brDir;
    const QList<BrItem> all = browserRoots();
    bool inside = false;                             // dans une racine (hors favoris) : on remonte d'un dossier
    for (const BrItem& r : all)
        inside |= r.kind != "pinned" && same (came).startsWith (same (r.path) + "/");
    brDir = roots || ! inside ? QString() : QFileInfo (came).absolutePath();
    brSel = 0;
    brDueMs = 0;
    QString select = came;
    if (brDir.isEmpty())                             // racines : celle qui contenait le dossier
        for (const BrItem& r : all)
            if (same (came) == same (r.path) || same (came).startsWith (same (r.path) + "/"))
            {
                select = r.path;
                if (same (came) == same (r.path))
                    break;
            }
    browserList (select);
}

// ------------------------------------------------------------------------------ charger, favoris

void MainWindow::browserLoad (bool kit)
{
    if (! brPresetFile.isEmpty())                    // un instrument du SoundFont
    {
        if (const BrPreset p = brPresets.value (brPresetSel); ! brPresets.isEmpty())
            browserInstrument (brPresetFile + QString ("#preset=%1:%2").arg (p.bank).arg (p.program), kit);
        return;
    }
    const BrItem item = brItems.value (brSel);
    if (item.path.isEmpty() || item.folder)
    {
        toast ("Choose an audio file (4D right opens a folder)");
        return;
    }
    if (isInstrument (item.path))
    {
        if (! isSoundFont (item.path))
        {
            browserInstrument (item.path, kit);
            return;
        }
        brPresets.clear();
        for (const auto& p : fzinst::listPresets (item.path.toStdString()))
            brPresets << BrPreset { p.bank, p.program, QString::fromStdString (p.name) };
        if (brPresets.isEmpty())
            toast (shortText (plain (item.label), 24) + ": not a readable SoundFont");
        else if (brPresets.size() == 1)
            browserInstrument (item.path + QString ("#preset=%1:%2").arg (brPresets[0].bank).arg (brPresets[0].program), kit);
        else
        {
            brPresetFile = item.path;
            brPresetSel = 0;
            brDueMs = 0;
        }
        return;
    }
    const auto [g, s] = brTarget;
    const int i = state.index (g, s);
    if (brTrial.contains (i))                        // l'annulation (UNDO) remet le son d'avant l'essai
        state.samples[(size_t) i] = brTrial.take (i);
    brDueMs = 0;
    setPadSample (g, s, item.path);                  // annulable, comme un sample charge a la souris
    toast (QString ("Sound %1: %2").arg (s, 2, 10, QChar ('0')).arg (shortText (plain (item.label), 30)));
}

void MainWindow::browserInstrument (const QString& path, bool kit)
{
    browserCut();
    browserUndoTrial();                              // un essai en cours est d'abord remis
    brPresetFile.clear();
    const fzinst::Instrument inst = fzinst::load (path.toStdString());
    QString name = path.contains ("#preset=") ? QString::fromStdString (inst.name) : QString();
    if (name.isEmpty())                              // (SoundFont illisible : pas de nom d'instrument)
        name = QFileInfo (path.section ('#', 0, 0)).completeBaseName();
    if (inst.empty())
    {
        toast (shortText (plain (name), 20) + ": " + QString::fromStdString (inst.error).left (30));
        return;
    }
    const std::vector<int> keys = inst.keys();
    const bool has36 = std::find (keys.begin(), keys.end(), 36) != keys.end();
    if (state.group != brTarget.first)
        return;
    placeInstrument (path, inst, plain (name), brTarget.second, kit, has36 ? 36 : keys.front());
}

bool MainWindow::browserPinTarget (QString* folder, bool* pinned) const
{
    // 8 PIN / UNPIN : dans un dossier, ce dossier ; dans les racines, seulement un favori (UNPIN)
    if (! brDir.isEmpty())
    {
        *folder = brDir;
        *pinned = browserPins().contains (brDir);
        return true;
    }
    const BrItem item = brItems.value (brSel);
    if (item.kind != "pinned")
        return false;
    *folder = item.path;
    *pinned = true;
    return true;
}

void MainWindow::browserPin()
{
    QString folder;
    bool pinned = false;
    if (! browserPinTarget (&folder, &pinned))
        return;
    QStringList pins = browserPins();
    if (pinned)
        pins.removeAll (folder);
    else
        pins << folder;
    QSettings().setValue ("browser/pins", pins);
    toast ((pinned ? "Unpinned: " : "Pinned: ") + shortText (plain (QDir (folder).dirName()), 30));
    if (brDir.isEmpty())
        browserList();                               // la liste des racines change
}

// ------------------------------------------------------------------------------ pre-ecoute

void MainWindow::browserTick (qint64 now)
{
    if (maschineMode != ModeBrowser)
        return;
    const std::pair<int, int> cur { state.group, state.sound.load() };
    if (cur != brTarget)                             // autre son vise (pad, groupe) : l'essai de l'ancien est remis
    {
        browserCut();
        browserUndoTrial();
        brTarget = cur;
        brDueMs = brPlayMs = 0;
        refreshMaschine();
    }
    const auto [g, s] = brTarget;
    const int i = state.index (g, s);
    if (brDueMs && now >= brDueMs)                   // le fichier choisi est essaye sur le son vise
    {
        brDueMs = 0;
        const QString before = brTrial.value (i, state.samples[(size_t) i]);
        if (longToLoad (before))
        {
            toast ("Plugin or instrument on this pad: LOAD to replace");
            refreshMaschine();
            return;
        }
        if (! brTrial.contains (i))
            brTrial.insert (i, state.samples[(size_t) i]);
        state.samples[(size_t) i] = brDuePath;
        syncSamples();
        brPlayMs = now + kPlayDelay;
        refreshMaschine();
    }
    if (brPlayMs && now >= brPlayMs)                 // puis une note, au volume de la pre-ecoute
    {
        brPlayMs = 0;
        if (! prehearOn() || prehearVolume() <= 0 || ! brTrial.contains (i))
            return;
        if (! state.audible (g, s))
        {
            toast ("Sound muted: no prehear");
            return;
        }
        const int vel = std::clamp ((int) std::lround (127.0 * prehearVolume() / 100.0), 1, 127);
        engine->hit (s, vel, state.pitched (g, s, state.padNote (g, s)), g, state.held (g, s), state.releaseMs[(size_t) i],
                     kGateMs, state.effSynth (g, s), state.pan (g, s), state.poly (g, s));   // pas enregistree (REC)
        brSounding = i;
    }
}

// ------------------------------------------------------------------------------ boutons, encodeurs

bool MainWindow::browserModeButton (const QString& name)
{
    if (! name.startsWith ("screen_") && ! name.startsWith ("nav_"))
        return false;
    if (! brAskPins.isEmpty())                       // les favoris du pilote : 5 YES, 7 NO
    {
        if (name == "screen_5" || name == "screen_7")
        {
            if (name == "screen_5")
            {
                QStringList pins = browserPins();
                pins << brAskPins;
                QSettings().setValue ("browser/pins", pins);
                toast (QString ("%1 FAVORITE FOLDER%2 ADDED").arg (brAskPins.size()).arg (brAskPins.size() > 1 ? "S" : ""));
            }
            QSettings().setValue ("browser/driverPinsAsked", true);
            brAskPins.clear();
            browserList();
        }
        refreshMaschine();
        return true;
    }
    if (! brPresetFile.isEmpty())                    // instruments d'un SoundFont
    {
        if (name == "screen_6" || name == "nav_click")   // RC6a1 : le clic du 4D = LOAD
            browserLoad (maschineShift);
        else if (name == "screen_7" || name == "nav_left" || name == "nav_prev")
            brPresetFile.clear();                    // retour a la liste des fichiers
        else if (name == "nav_up" || name == "nav_down")
            browserMove (name == "nav_down" ? 1 : -1);
        refreshMaschine();
        return true;
    }
    if (name == "screen_5")                          // PREHEAR marche / arret (garde : choix 3c)
    {
        QSettings().setValue ("browser/prehear", ! prehearOn());
        brDueMs = 0;
        if (prehearOn())
            browserSchedule();
        else
            browserCut();
        toast (prehearOn() ? "PREHEAR ON" : "PREHEAR OFF");
    }
    else if (name == "screen_6")
        browserLoad (maschineShift);
    else if (name == "screen_7")                     // CANCEL : les essais sont remis, on ferme
    {
        setMaschineMode (ModeNone, true);
        return true;
    }
    else if (name == "screen_8")
        browserPin();
    else if (name == "nav_up" || name == "nav_down")
        browserMove (name == "nav_down" ? 1 : -1);
    else if (name == "nav_right")
        browserEnter();
    else if (name == "nav_click")                    // RC6a1 : clic du 4D : dossier = ouvrir ; fichier = LOAD (Shift : kit)
    {
        if (brItems.value (brSel).folder)
            browserEnter();
        else
            browserLoad (maschineShift);
    }
    else if (name == "nav_left")
        browserBack (false);
    else if (name == "nav_prev")                     // < : dossier du dessus ; Shift + < : racines
        browserBack (maschineShift);
    refreshMaschine();
    return true;                                     // > et les autres boutons d'ecran : rien
}

bool MainWindow::browserKnob (int index, int delta)
{
    // Encodeur 5 : choisir ; encodeur 6 : volume de la pre-ecoute (0-100 %, pas de 10). Les autres : le son, comme avant
    if (maschineMode != ModeBrowser || (index != 4 && index != 5))
        return false;
    int& acc = index == 4 ? brKnobAcc : brVolAcc;
    acc += delta;
    const int n = acc / 12;
    acc %= 12;
    if (! n)
        return true;
    if (index == 4)
        browserMove (n);
    else
    {
        const int vol = std::clamp (prehearVolume() + 10 * n, 0, 100);
        QSettings().setValue ("browser/prehearVolume", vol);
        if (vol == 0)
        {
            brDueMs = brPlayMs = 0;
            browserCut();
        }
        refreshMaschine();
    }
    return true;
}

// ------------------------------------------------------------------------------ lumieres, ecrans

void MainWindow::paintBrowserLights (fc::Mk3Lights& l) const
{
    QString folder;
    bool pinned = false;
    const bool ask = ! brAskPins.isEmpty(), presets = ! brPresetFile.isEmpty();
    l.setButton ("browser", fc::Shade::Bright);
    l.setButton ("screen_5", ask ? fc::Shade::Dim : presets ? fc::Shade::Off : prehearOn() ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_6", ask ? fc::Shade::Off : fc::Shade::Dim);
    l.setButton ("screen_7", fc::Shade::Dim);
    l.setButton ("screen_8", ! ask && ! presets && browserPinTarget (&folder, &pinned) ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("nav_prev", ! ask && (presets || ! brDir.isEmpty()) ? fc::Shade::Dim : fc::Shade::Off);
}

void MainWindow::paintBrowserLeft (fc::Canvas& c, const QColor& acc) const
{
    const auto [g, target] = brTarget;
    header (c, "BROWSER  Group " + groupTitle (state, g), QString ("Sound %1").arg (target, 2, 10, QChar ('0')), acc);
    for (int p = 1; p <= 16; ++p)                    // comme les pads : 13-16 en haut
    {
        const int x = 8 + (p - 1) % 4 * 118, y = 34 + (3 - (p - 1) / 4) * 50;
        const bool chosen = p == target;
        const QColor own = state.padColor (g, p);
        const int i = state.index (g, p);
        c.fillRect (x, y, 110, 44, chosen ? rgb (own) : fc::Rgb { 26, 26, 34 });
        c.frameRect (x, y, 110, 44, rgb (own.darker (150)));
        const bool silent = ! state.audible (g, p) || ! state.hasInstrument[(size_t) i];
        const fc::Rgb ink = chosen ? fc::kBlack : silent ? fc::Rgb { 110, 110, 110 } : fc::kWhite;
        const QString src = state.samples[(size_t) i];
        const QString what = plugins::isPluginSound (src) ? QString ("plugin")
                           : isInstrument (src) ? QFileInfo (src.section ('#', 0, 0)).fileName()
                           : ! src.isEmpty() ? QFileInfo (src).completeBaseName()
                           : state.effSynth (g, p) != 0 ? QString ("synth") : QString ("-");
        centered (c, x, 110, y + 4, shortText (QString ("%1 %2").arg (p, 2, 10, QChar ('0')).arg (plain (padLabel (p)).simplified()), 13), ink);
        centered (c, x, 110, y + 23, shortText ((brTrial.contains (i) ? "TRY " : "") + plain (what), 13),
                  chosen ? fc::kBlack : brTrial.contains (i) ? kAmber : kSoft);
    }
    c.text (8, 240, padKeyboard ? "SELECT + pad: choose the sound" : "Pads: choose the sound", kSoft);
}

void MainWindow::paintBrowserRight (fc::Canvas& c, const QColor& acc) const
{
    const auto toastLine = [&]
    {
        if (QDateTime::currentMSecsSinceEpoch() < toastUntil)   // message de 2 s
        {
            c.fillRect (0, 244, 480, 28, fc::Rgb { 30, 30, 38 });
            c.text (8, 250, toastText.left (58).toStdString(), rgb (acc));
        }
    };
    if (! brAskPins.isEmpty())                       // choix 2a : une seule fois
    {
        bar (c, "", "", { "YES", "", "NO", "" }, 0, acc);
        centered (c, 0, 480, 60, QString ("The driver has %1 favorite folder%2:").arg (brAskPins.size()).arg (brAskPins.size() > 1 ? "s" : ""), fc::kWhite);
        for (int k = 0; k < std::min ((int) brAskPins.size(), 5); ++k)
            centered (c, 0, 480, 86 + k * 20, shortText (plain (QDir (brAskPins[k]).dirName()), 50), rgb (acc));
        centered (c, 0, 480, 200, brAskPins.size() > 1 ? "Add them to the BROWSER of the app?" : "Add it to the BROWSER of the app?", fc::kWhite);
        centered (c, 0, 480, 222, "5 YES    7 NO  (asked only once)", kSoft);
        toastLine();
        return;
    }
    if (! brPresetFile.isEmpty())                    // instruments d'un SoundFont
    {
        bar (c, "", "", { "", "LOAD", "CANCEL", "" }, 0, acc);
        c.text (8, 31, shortText ("SoundFont " + plain (QFileInfo (brPresetFile).fileName()), 58).toStdString(), rgb (acc));
        const int top = std::max (0, std::min (brPresetSel - kBrRows / 2, (int) brPresets.size() - kBrRows));
        for (int k = 0; k < kBrRows && top + k < brPresets.size(); ++k)
        {
            const BrPreset& p = brPresets[top + k];
            const int y = 50 + k * 21;
            const bool chosen = top + k == brPresetSel;
            if (chosen)
                c.fillRect (4, y - 1, 472, 20, rgb (acc));
            const fc::Rgb ink = chosen ? fc::kBlack : fc::kWhite;
            c.text (12, y + 1, QString ("%1  %2").arg (p.program + 1, 3, 10, QChar ('0')).arg (shortText (plain (p.name), 38)).toStdString(), ink);
            const std::string tag = (p.bank == 128 ? QString ("Drums") : p.bank ? QString ("Bank %1").arg (p.bank) : QString()).toStdString();
            c.text (468 - fc::Canvas::textWidth (tag), y + 1, tag, chosen ? fc::kBlack : kSoft);
        }
        c.text (8, 202, QString ("%1 / %2 instruments. Shift + 4D: next bank").arg (brPresetSel + 1).arg (brPresets.size()).toStdString(), kSoft);
        c.text (8, 218, "LOAD or click: one sound. Shift: drum kit", kSoft);
        toastLine();
        return;
    }
    QString folder;
    bool pinned = false;
    const QString pin = browserPinTarget (&folder, &pinned) ? (pinned ? "UNPIN" : "PIN") : QString();
    bar (c, "", "", { "PREHEAR", "LOAD", "CANCEL", pin }, prehearOn() ? 1 : 0, acc);
    QString path = brDir.isEmpty() ? QString ("Roots") : brDir;
    if (path.startsWith (QDir::homePath() + "/"))
        path = "~" + path.mid (QDir::homePath().size());
    path = plain (path);
    c.text (8, 31, (path.size() <= 58 ? path : ".." + path.right (56)).toStdString(), rgb (acc));
    if (! brError.isEmpty())
        c.text (12, 52, brError.toStdString(), fc::Rgb { 240, 100, 100 });
    else if (brItems.isEmpty())
        c.text (12, 52, brDir.isEmpty() ? "No folder found." : "No audio file or instrument here.", fc::kWhite);
    const int top = std::max (0, std::min (brSel - kBrRows / 2, (int) brItems.size() - kBrRows));
    for (int k = 0; k < kBrRows && top + k < brItems.size(); ++k)
    {
        const BrItem& item = brItems[top + k];
        const int y = 50 + k * 21;
        const bool chosen = top + k == brSel;
        if (chosen)
            c.fillRect (4, y - 1, 472, 20, rgb (acc));
        const fc::Rgb ink = chosen ? fc::kBlack : item.folder ? fc::kWhite : fc::Rgb { 210, 210, 210 }, soft = chosen ? fc::kBlack : kSoft;
        if (item.folder)                             // petit dossier
        {
            c.fillRect (12, y + 3, 8, 3, soft);
            c.fillRect (12, y + 5, 17, 10, soft);
        }
        c.text (36, y + 1, shortText (plain (item.label), 44).toStdString(), ink);
        const QString info = brDir.isEmpty() ? (item.kind == "pinned" || item.kind == "disk" ? item.kind : QString ("folder"))
                           : item.folder ? QString ("folder") : isInstrument (item.path) ? QString ("INST") : QFileInfo (item.path).suffix().toUpper();
        c.text (468 - fc::Canvas::textWidth (info.toStdString()), y + 1, info.toStdString(), soft);
    }
    const BrItem chosen = brItems.value (brSel);
    if (! chosen.folder && isInstrument (chosen.path))
        c.text (8, 202, isSoundFont (chosen.path) ? "Instrument: LOAD lists its sounds (Shift: kit)" : "Instrument: LOAD one sound, Shift + LOAD kit", kAmber);
    else
        c.text (8, 202, "4D: turn choose, right open, click open / LOAD", kSoft);
    c.text (8, 218, "4D left or < : back. Shift + < : roots", kSoft);
    const QString vol = prehearVolume() == 0 ? QString ("muted") : QString ("%1 %").arg (prehearVolume());
    centered (c, 0, 120, 236, "Choose", kSoft);      // sous les encodeurs 5 et 6
    centered (c, 120, 120, 236, "Prehear " + vol, prehearOn() ? kSoft : kGrey);
    toastLine();
}
