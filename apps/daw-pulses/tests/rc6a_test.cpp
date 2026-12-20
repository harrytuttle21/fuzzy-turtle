// RC6a (19/12) : mode BROWSER de la Maschine dans l'appli, comme le pilote (choix 1a, 2a, 3c, 4a, 5a)
#include "harness.h"

namespace
{
using S = session::State;

void wav (const QString& path)                       // petit WAV valide (16 bits, mono, 100 echantillons)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    QDataStream d (&f);
    d.setByteOrder (QDataStream::LittleEndian);
    const quint32 n = 100;
    f.write ("RIFF");
    d << quint32 (36 + n * 2);
    f.write ("WAVEfmt ");
    d << quint32 (16) << quint16 (1) << quint16 (1) << quint32 (44100) << quint32 (88200) << quint16 (2) << quint16 (16);
    f.write ("data");
    d << quint32 (n * 2);
    for (quint32 i = 0; i < n; ++i)
        d << qint16 (i % 2 ? 8000 : -8000);
}

void text (const QString& path, const QByteArray& data)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (data);
}

int indexOf (MainWindow& w, const QString& label)
{
    for (int k = 0; k < w.brItems.size(); ++k)
        if (w.brItems[k].label == label)
            return k;
    return -1;
}

void choose (MainWindow& w, const QString& label)
{
    const int k = indexOf (w, label);
    if (k >= 0)
        w.browserMove (k - w.brSel);
}

QString lastSample (ft::FakeEngine& fake, int g, int pad)
{
    QString out = "(rien)";
    for (const auto& m : fake.only ("/fuzzy/proto/sample"))
        if (m.arg (0) == g && m.arg (1) == pad)
            out = m.args.value (2).toString();
    return out;
}
}

FT_TEST_MAIN ("rc6a_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    const QString lib = tmp.path() + "/Samples", disk = tmp.path() + "/Volumes/SAMPLES";
    wav (lib + "/Drums/Kick 01.wav");
    wav (lib + "/Drums/Snare 01.wav");
    text (lib + "/Drums/notes.txt", "pas un son");
    wav (lib + "/Keys/piano_c3.wav");
    text (lib + "/Keys/Piano.sfz", "<region> sample=piano_c3.wav lokey=36 hikey=36 pitch_keycenter=36\n");
    wav (disk + "/Loops/loop.wav");
    text (tmp.path() + "/driver.json", QString ("{\"browser\": {\"pins\": [\"%1\", \"/does/not/exist\"]}}").arg (disk + "/Loops").toUtf8());
    qputenv ("FUZZY_DRIVER_SETTINGS", (tmp.path() + "/driver.json").toUtf8());
    auto w = ft::makeWindow();
    QSettings().setValue ("general/samplesDir", lib);
    w->diskList = [disk] { return QStringList { disk }; };
    const QString original = w->state.samples[(size_t) S::index (0, 1)];
    w->selectSound (1);
    const int viewBefore = w->currentView();

    ft::section ("1. BROWSER : les favoris du pilote proposes une fois (choix 2a)");
    ft::press (*w, "browser");
    if (w->brTimer) w->brTimer->stop();              // le test avance le temps lui-meme
    ft::check (w->maschineMode == MainWindow::ModeBrowser, "mode BROWSER");
    ft::check (w->currentView() == viewBefore, "la vue de l'ordinateur ne change pas (choix 5a)");
    ft::check (w->brAskPins == QStringList { disk + "/Loops" }, "question : 1 dossier du pilote (l'absent est ignore) : " + w->brAskPins.join (","));
    ft::screens (*w).save ("rc6a_ask.png");
    ft::press (*w, "screen_5");
    ft::check (w->browserPins() == QStringList { disk + "/Loops" } && w->brAskPins.isEmpty(), "5 YES : favori ajoute");
    ft::press (*w, "screen_7");
    ft::press (*w, "browser");
    if (w->brTimer) w->brTimer->stop();
    ft::check (w->brAskPins.isEmpty(), "pas reposee la fois suivante");

    ft::section ("2. Racines et dossiers");
    ft::check (indexOf (*w, "Samples Folder") >= 0 && indexOf (*w, "Loops") >= 0 && indexOf (*w, "Disk SAMPLES") >= 0,
               "racines : Samples Folder, favori, disque");
    choose (*w, "Samples Folder");
    ft::press (*w, "nav_click");
    ft::check (w->brDir == lib && w->brItems.size() == 2 && w->brItems[0].label == "Drums", "dans le Samples Folder : Drums, Keys");
    ft::press (*w, "nav_right");
    QStringList names;
    for (const auto& i : w->brItems) names << i.label;
    ft::check (names == QStringList { "Kick 01.wav", "Snare 01.wav" }, "Drums : seulement les sons : " + names.join (", "));

    ft::section ("3. Pre-ecoute : essai sur le son vise, puis une note (10 %)");
    const qint64 t0 = QDateTime::currentMSecsSinceEpoch();
    fake.clear();
    w->browserMove (1);
    w->browserMove (-1);                             // Kick choisi
    w->browserTick (t0 + 400);
    ft::check (w->state.samples[(size_t) S::index (0, 1)] == lib + "/Drums/Kick 01.wav" && w->brTrial.contains (S::index (0, 1)), "essai : Kick sur le son 1");
    ft::wait (50);
    ft::check (lastSample (fake, 0, 1) == lib + "/Drums/Kick 01.wav", "envoye au moteur");
    w->browserTick (t0 + 600);
    ft::wait (50);
    const auto hits = fake.hits (1);
    ft::check (! hits.empty() && hits.back().arg (1) == 13, QString ("une note, velocite %1 (10 %)").arg (hits.empty() ? -1 : hits.back().arg (1)));
    ft::screens (*w).save ("rc6a_browser.png");
    fake.clear();
    w->browserMove (1);                              // Snare : la pre-ecoute du Kick est coupee
    ft::wait (50);
    ft::check (fake.count ("/fuzzy/proto/cut") == 1, "autre fichier : l'ancien son est coupe");
    w->browserTick (QDateTime::currentMSecsSinceEpoch() + 400);
    ft::check (w->state.samples[(size_t) S::index (0, 1)] == lib + "/Drums/Snare 01.wav", "essai : Snare");

    ft::section ("4. CANCEL : le son d'avant revient");
    ft::press (*w, "screen_7");
    ft::check (w->maschineMode == MainWindow::ModeNone && w->state.samples[(size_t) S::index (0, 1)] == original && w->brTrial.isEmpty(),
               "ferme, son 1 remis : " + w->state.samples[(size_t) S::index (0, 1)]);

    ft::section ("5. LOAD (rouvre dans le meme dossier) et UNDO");
    ft::press (*w, "browser");
    if (w->brTimer) w->brTimer->stop();
    ft::check (w->brDir == lib + "/Drums", "dernier dossier repris : " + w->brDir);
    choose (*w, "Snare 01.wav");
    w->browserTick (QDateTime::currentMSecsSinceEpoch() + 400);
    ft::press (*w, "screen_6");
    ft::check (w->state.samples[(size_t) S::index (0, 1)] == lib + "/Drums/Snare 01.wav" && w->brTrial.isEmpty(), "LOAD : Snare garde");
    ft::press (*w, "screen_7");
    ft::check (w->state.samples[(size_t) S::index (0, 1)] == lib + "/Drums/Snare 01.wav", "CANCEL apres LOAD : garde");
    w->undo (false);
    ft::check (w->state.samples[(size_t) S::index (0, 1)] == original, "UNDO : le son d'avant (pas l'essai)");

    ft::section ("6. Le son vise suit le son choisi ; l'essai de l'ancien est remis");
    ft::press (*w, "browser");
    if (w->brTimer) w->brTimer->stop();
    choose (*w, "Kick 01.wav");
    w->browserTick (QDateTime::currentMSecsSinceEpoch() + 400);
    w->selectSound (3);
    w->browserTick (QDateTime::currentMSecsSinceEpoch());
    ft::check (w->brTarget.second == 3 && w->state.samples[(size_t) S::index (0, 1)] == original, "son 3 vise, son 1 remis");

    ft::section ("7. PREHEAR (garde, choix 3c) et volume (encodeur 6)");
    ft::press (*w, "screen_5");
    ft::check (! w->prehearOn() && ! QSettings().value ("browser/prehear").toBool(), "PREHEAR OFF, garde");
    choose (*w, "Snare 01.wav");
    w->browserTick (QDateTime::currentMSecsSinceEpoch() + 400);
    ft::check (w->brTrial.isEmpty(), "pre-ecoute eteinte : pas d'essai");
    ft::press (*w, "screen_5");
    w->soundKnob (6, 12);
    w->soundKnob (6, 12);
    ft::check (w->prehearVolume() == 30, "encodeur 6 : 30 % : " + QString::number (w->prehearVolume()));
    const int vol = w->state.soundVolume[(size_t) S::index (0, 3)];
    w->soundKnob (1, 5 * 8);
    ft::check (w->state.soundVolume[(size_t) S::index (0, 3)] != vol, "encodeur 1 : reglage du son, comme avant");

    ft::section ("8. PIN / UNPIN, < et Shift + <");
    ft::press (*w, "screen_8");
    ft::check (w->browserPins().contains (lib + "/Drums"), "PIN : Drums en favori");
    ft::press (*w, "nav_prev");
    ft::check (w->brDir == lib, "< : dossier du dessus");
    ft::press (*w, "nav_right");
    ft::shift (*w, true);
    ft::press (*w, "nav_prev");
    ft::shift (*w, false);
    ft::check (w->brDir.isEmpty() && indexOf (*w, "Drums") >= 0, "Shift + < : racines, avec le favori Drums");
    choose (*w, "Drums");
    ft::check (w->brItems.value (w->brSel).kind == "pinned", "le favori est marque");
    ft::press (*w, "screen_8");
    ft::check (! w->browserPins().contains (lib + "/Drums") && indexOf (*w, "Drums") < 0, "UNPIN dans les racines");
    ft::screens (*w).save ("rc6a_roots.png");

    ft::section ("9. Instrument .sfz : LOAD = un son ; Shift + LOAD = kit");
    choose (*w, "Samples Folder");
    ft::press (*w, "nav_click");
    choose (*w, "Keys");
    ft::press (*w, "nav_click");
    choose (*w, "Piano.sfz");
    w->browserTick (QDateTime::currentMSecsSinceEpoch() + 400);
    ft::check (w->brTrial.isEmpty(), "un instrument n'est pas essaye");
    ft::press (*w, "screen_6");
    const size_t i3 = (size_t) S::index (0, 3);
    ft::check (w->state.samples[i3] == lib + "/Keys/Piano.sfz" && w->state.playMode[i3] == S::Gate, "LOAD : son 3 = Piano.sfz, joue au clavier : " + w->state.samples[i3]);
    ft::shift (*w, true);
    ft::press (*w, "screen_6");
    ft::shift (*w, false);
    ft::check (w->state.samples[(size_t) S::index (0, 1)] == lib + "/Keys/Piano.sfz#key=36", "Shift + LOAD : kit, pad 1 = note 36 : " + w->state.samples[(size_t) S::index (0, 1)]);

    ft::section ("10. Liste des instruments d'un SoundFont (Shift + 4D : banque)");
    w->brPresetFile = lib + "/Keys/GM.sf2";
    w->brPresets = { { 0, 0, "Piano" }, { 0, 1, "Bright" }, { 8, 4, "EPiano" }, { 128, 0, "Standard" } };
    w->brPresetSel = 0;
    ft::shift (*w, true);
    w->browserMove (1);
    ft::check (w->brPresetSel == 2, "Shift + 4D : banque 8");
    w->browserMove (1);
    ft::check (w->brPresetSel == 3, "puis Drums (128)");
    w->browserMove (-1);
    ft::shift (*w, false);
    ft::check (w->brPresetSel == 2, "retour a la banque 8");
    ft::screens (*w).save ("rc6a_presets.png");
    ft::press (*w, "screen_7");
    ft::check (w->brPresetFile.isEmpty() && w->maschineMode == MainWindow::ModeBrowser, "CANCEL : retour a la liste des fichiers");

    ft::section ("12. RC6a1 : clic du 4D = LOAD sur un fichier, ouvrir sur un dossier");
    ft::press (*w, "nav_prev");                      // Keys -> Samples Folder
    choose (*w, "Drums");
    ft::press (*w, "nav_click");
    ft::check (w->brDir == lib + "/Drums", "clic sur un dossier : il s'ouvre");
    choose (*w, "Kick 01.wav");
    w->browserTick (QDateTime::currentMSecsSinceEpoch() + 400);
    ft::press (*w, "nav_click");
    ft::check (w->state.samples[(size_t) S::index (0, 3)] == lib + "/Drums/Kick 01.wav" && w->brTrial.isEmpty(), "clic sur un fichier : LOAD (son 3 = Kick)");
    ft::check (w->maschineMode == MainWindow::ModeBrowser, "le BROWSER reste ouvert");
    w->undo (false);
    ft::check (w->state.samples[(size_t) S::index (0, 3)] == lib + "/Keys/Piano.sfz", "UNDO : le son d'avant");
    w->brPresetFile = lib + "/Keys/GM.sf2";
    w->brPresets = { { 0, 0, "Piano" } };
    ft::press (*w, "nav_click");
    ft::check (w->brPresetFile.isEmpty(), "liste d'un SoundFont : clic = LOAD de l'instrument choisi");
    ft::screens (*w).save ("rc6a1_browser.png");

    ft::section ("11. Un autre mode ferme le BROWSER");
    ft::press (*w, "mixer");
    ft::check (w->maschineMode == MainWindow::ModeMixer, "MIXER");
    ft::press (*w, "mixer");
})
