// Drums 3 (22/12) : ordre des kits (MC-101, Kick en pad 1), notes par role, .fzdrum, MIDI, dossiers.
#include "harness.h"
#include "drum_file.h"
#include "drum_styles.h"
#include "drums_view.h"
#include "midi_import.h"

#include <QStatusBar>

namespace
{
QString kitNamed (const char* name)
{
    for (const QString& k : MainWindow::listKits())
        if (QFileInfo (k).fileName() == name)
            return k;
    return {};
}
void put (const QString& path, const QByteArray& text)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (text);
}
int count (const seq::Pattern& p, int pad)
{
    int n = 0;
    for (int r = 0; r < p.length; ++r)
        n += ! p.rows[(size_t) r][(size_t) pad - 1].empty();
    return n;
}
}

FT_TEST_MAIN ("drums3_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    QTemporaryDir dir;
    QSettings().setValue ("general/drumsDir", dir.path() + "/Drums");
    QDir().mkpath (dir.path() + "/Drums");
    const auto file = [&] (int p) { return QFileInfo (w->state.samples[(size_t) session::State::index (0, p)]).fileName(); };
    const auto slotOf = [&] (const char* name)
    {
        for (int i = 0; i < seq::kPatternSlots; ++i)
            if (w->sequencer.hasPattern (0, i) && w->sequencer.patternName (0, i) == name)
                return i;
        return -1;
    };
    static const char* const mc[16] { "Kick", "Snare", "Closed HH", "Open HH", "Rim", "Clap", "Low Tom", "Mid Tom", "High Tom", "Crash", "Ride", "Tambourine", "Cowbell", "Perc", "Conga Hi", "Conga Lo" };
    static const int notes[16] { 36, 38, 42, 46, 37, 39, 41, 45, 48, 49, 51, 54, 56, 62, 63, 64 };

    ft::section ("1. Ordre des kits et notes MIDI");
    ft::check (w->engine->drumNote (0, 5) == 39 && w->engine->drumNote (0, 6) == 37 && w->engine->drumNote (0, 12) == 56 && w->engine->drumNote (0, 16) == 62, "sans kit (roles d'avant) : la note du role");
    w->loadKit (kitNamed ("Fuzzy Boom"));
    {
        bool roles = true, sent = true;
        for (int p = 1; p <= 16; ++p)
        {
            roles = roles && w->drumsRole (p) == mc[p - 1] && file (p).mid (3).chopped (4) == mc[p - 1];
            sent = sent && w->engine->drumNote (0, p) == notes[p - 1];
        }
        ft::check (roles, "Fuzzy Boom : Kick, Snare, CH, OH, Rim, Clap...");
        ft::check (sent, "les 16 notes de la MC-101, dans l'ordre");
    }
    ft::check (w->padName (0, 5) == "Rim" && w->padName (0, 3) == "03 Closed HH", "nom du pad : pas le numero d'un autre pad");
    ft::check (session::State::hasBit (w->state.cutMask[2], 3), "Closed HH coupe Open HH");
    const auto n = drumfile::notesOf ({ "Kick", "Kick 2", "Zap", "", "Clap" });
    ft::check (n[0] == 36 && n[1] == 36 && n[2] == 42 && n[4] == 39 && QSet<int> (n.begin() + 2, n.end()).size() == 14, "noms inconnus : les notes restantes, toutes differentes");

    ft::section ("2. Les notes suivent leur instrument (style, puis autre kit)");
    w->state.groupPads[0].roleNames.clear();
    for (int p = 1; p <= 16; ++p)
        w->emptySound (0, p);
    w->refreshAll();
    w->drumsLoadStyle (drumstyles::find ("Disco"));
    {
        int clap = 0;
        for (int i = 0; i < 26 && clap == 0; ++i)        // un style qui a du Clap
        {
            w->drumsLoadStyle (i);
            clap = count (w->sequencer.pattern (0), 5);
        }
        const seq::Pattern old = w->sequencer.pattern (0);
        ft::check (clap > 0 && count (old, 6) == 0, "sans kit : Clap sur le pad 5");
        w->state.soundVolume[4] = 77;
        w->loadKit (kitNamed ("Fuzzy Punch"));
        const seq::Pattern now = w->sequencer.pattern (0);
        ft::check (count (now, 6) == clap && count (now, 5) == 0, "kit charge : le Clap est joue par le pad 6");
        bool same = true;
        for (int r = 0; r < now.length; ++r)
            if (const auto& c = now.rows[(size_t) r][5]; ! c.empty())
                same = same && c.note == w->state.padNote (0, 6) && c.velocity == old.rows[(size_t) r][4].velocity;
        ft::check (same, "note du nouveau pad, meme force");
        ft::check (w->state.soundVolume[5] == 77 && w->state.soundVolume[4] == 100, "le volume du Clap le suit");
        w->undo (false);
        ft::check (w->sequencer.pattern (0) == old && w->state.soundVolume[4] == 77 && w->drumsRole (5) == "Clap", "Undo : notes, volume et roles d'avant");
        w->undo (true);
        w->loadKit (kitNamed ("Fuzzy Box"));
        ft::check (w->sequencer.pattern (0) == now, "kit du meme ordre : rien ne bouge");
        const auto to = drumfile::follow (MainWindow::fixedRoles(), { "Zap" });
        ft::check (QSet<int> (to.begin(), to.end()).size() == 16, "toujours une permutation");
    }

    ft::section ("3. Ancien projet : sons et ordre d'avant gardes");
    {
        const QString kit = kitNamed ("Fuzzy Box");
        const QStringList old { "01 Kick.wav", "02 Snare.wav", "03 Closed HH.wav", "04 Open HH.wav", "05 Clap.wav", "06 Rim.wav" };
        for (int p = 1; p <= old.size(); ++p)
            w->state.samples[(size_t) session::State::index (1, p)] = kit + "/" + old[p - 1];
        w->state.groupPads[1].roleNames.clear();
        w->state.group = 1;
        w->refreshAll();
        ft::check (QFileInfo (w->state.samples[16 + 4]).isFile() && w->drumsRole (5) == "Clap" && w->engine->drumNote (1, 5) == 39, "les fichiers existent toujours, Clap au pad 5, note 39");
        w->state.group = 0;
        w->refreshAll();
    }

    ft::section ("4. Export et import .fzdrum");
    w->drumsLoadStyle (drumstyles::find ("Funk"));
    const seq::Pattern a = w->sequencer.patternAt (0, slotOf ("Funk A")), b = w->sequencer.patternAt (0, slotOf ("Funk B")), f = w->sequencer.patternAt (0, slotOf ("Funk Fill"));
    ft::check (w->exportDrumPatternTo (dir.path() + "/Drums/Funk.fzdrum").isEmpty() && w->exportDrumPatternTo (dir.path() + "/ailleurs/Mon Funk.fzdrum") != "", "ecrit ; dossier absent : erreur");
    w->drumsReadOwn();
    ft::check (w->drumsStyleCount() == 27 && w->drumsStyleInfo (26).name == "Funk 2" && w->drumsStyleInfo (26).own, "dans la liste, apres les 26 styles ; nom deja pris : Funk 2");
    ft::check (w->drumsStyle->findText ("Funk 2") > 26 && w->drumsStyle->itemData (w->drumsStyle->findText ("Funk 2")).toInt() == 26, "onglet Drums");
    w->drumsLoadStyle (26);
    ft::check (slotOf ("Funk 2 A") >= 0 && w->sequencer.patternAt (0, slotOf ("Funk 2 A")) == a && w->sequencer.patternAt (0, slotOf ("Funk 2 B")) == b
               && w->sequencer.patternAt (0, slotOf ("Funk 2 Fill")) == f, "recharge : A, B et Fill identiques");
    ft::check (w->drumsStyle->currentText() == "Funk 2" && slotOf ("Funk A") < 0, "liste a jour, l'essai d'avant retire");
    put (dir.path() + "/x/Main.fzdrum", R"({"format":"fuzzy-drums","bpm":93,"signature":"6/8","patterns":{"A":{"length":12,"lines":{"Kick":[1,[7,90]],"BD":[4],"Triangle":[2],"Snare":[[4,127,3,2,-5],[99],[0]]}}}})");
    ft::check (w->importDrumPatternFrom (dir.path() + "/x/Main.fzdrum") && QFile::exists (dir.path() + "/Drums/Main.fzdrum"), "importe : copie dans le dossier");
    {
        const seq::Pattern p = w->sequencer.pattern (0);
        ft::check (w->sequencer.patternName (0, w->drumsShownPattern()) == "Main A" && p.length == 12 && p.meter == seq::kMeter68, "ecrit a la main : 6/8, sans B ni Fill");
        ft::check (count (p, 1) == 3 && p.rows[6][0].velocity == 90 && count (p, 2) == 1 && p.rows[3][1].offset == 3 && p.rows[3][1].length == 2 && p.rows[3][1].note == w->state.padNote (0, 2) - 5, "force, decalage, duree, hauteur ; pas hors du pattern ignores");
        ft::check (w->statusBar()->currentMessage().contains ("Triangle"), w->statusBar()->currentMessage());
        ft::check (slotOf ("Main B") < 0 && ! w->drumsVariantButtons[2]->isEnabled(), "FILL eteint");
        w->drumsLoadStyle (drumstyles::find ("Rock"));
        ft::check (slotOf ("Main A") < 0, "essai non modifie retire, meme sans B ni Fill");
    }
    ft::check (w->importDrumPatternFrom (dir.path() + "/x/Main.fzdrum") && ! QFile::exists (dir.path() + "/Drums/Main 2.fzdrum"), "le meme fichier : pas de double");
    {
        QString error;
        put (dir.path() + "/x/Faux.fzdrum", "{\n\"format\": \"fuzzy-drums\",\n oups }");
        drumfile::read (dir.path() + "/x/Faux.fzdrum", error);
        ft::check (error.startsWith ("line 3"), error);
        put (dir.path() + "/Drums/Faux.fzdrum", "rien");
        w->drumsReadOwn();
        ft::check (w->drumsStyleCount() == 28, "fichier illisible : pas dans la liste");
    }

    ft::section ("5. Export et import MIDI");
    for (const char* style : { "Funk", "Shuffle", "Ballad", "Jazz 5/4" })
    {
        w->state.swing = 0;
        w->drumsLoadStyle (drumstyles::find (style));
        const seq::Pattern p = w->sequencer.pattern (0);
        QString error;
        const QString path = dir.path() + "/Un.mid";
        ft::check (w->exportDrumMidiTo (path, false, error).size() == 1 && error.isEmpty(), QString (style) + " : ecrit");
        const midi::File m = midi::read (path);
        ft::check (m.error.isEmpty() && std::abs (m.bpm - w->bpmBox->value()) < 0.01 && m.signature == seq::kMeters[(size_t) p.meter].name && m.notes.first().channel == 9, "tempo, signature, canal 10");
        w->importDrumMidi (m, "Retour");
        const seq::Pattern q = w->sequencer.pattern (0);
        bool same = q.length == p.length && q.meter == p.meter;
        for (int r = 0; r < p.length; ++r)
            for (size_t t = 0; t < 16; ++t)
            {
                const auto &x = p.rows[(size_t) r][t], &y = q.rows[(size_t) r][t];
                same = same && x.note == y.note && (x.empty() || (x.velocity == y.velocity && x.offset == y.offset));
            }
        ft::check (same && w->sequencer.patternName (0, w->drumsShownPattern()) == "Retour", "relu : memes notes, forces, decalages, longueur");
        w->undo (false);
        ft::check (slotOf ("Retour") < 0, "un seul Undo");
    }
    {
        seq::Pattern p;
        p.rows[1][0] = { 36, 100, 1, 0 };
        put (dir.path() + "/s.mid", drumfile::toMidi (p, w->engine->drumNote (0, 1) == 36 ? drumfile::notesOf (w->drumsRoles (0)) : std::array<int, 16> {}, "s", 120, 50));
        const midi::File m = midi::read (dir.path() + "/s.mid");
        ft::check (m.notes.size() == 1 && m.notes[0].tick == 150, "Shuffle 50 % : le pas 2 un quart de pas plus tard");
        QString error;
        w->drumsLoadStyle (drumstyles::find ("Rock"));
        const QStringList three = w->exportDrumMidiTo (dir.path() + "/Rock.mid", true, error);
        ft::check (three.size() == 3 && QFile::exists (dir.path() + "/Rock Fill.mid"), "A, B et Fill : 3 fichiers");
        midi::File other;
        other.division = 96;
        for (const int note : { 35, 40, 44, 43, 57, 81, 10 })
            other.notes.append ({ 96, 20, note, 90, 9, 0 });
        other.notes.append ({ 0, 20, 60, 90, 0, 0 });
        midi::Placed placed;
        const seq::Pattern o = midi::drums (other, [&] (int note) { const int role = drumfile::roleOfNote (note); return role ? w->drumsPadOf (role) : 0; }, [] (int) { return 40; }, placed);
        ft::check (o.length == 16 && ! o.rows[4][0].empty() && ! o.rows[4][1].empty() && ! o.rows[4][2].empty() && ! o.rows[4][6].empty() && ! o.rows[4][9].empty() && placed.notes == 6 && placed.skipped == 1,
                   "notes voisines (35, 40, 44...) ; autres canaux ignores ; mesure entiere");
    }

    ft::section ("6. Reception : Play the drums");
    w->midiPadsMode = w->midiDrumKeys = true;
    w->midiChannel = 0;
    fake.clear();
    w->onMidiNote (1, 39, 100, "MC-101");
    w->onMidiNote (1, 39, 0, "MC-101");
    ft::wait (60);
    ft::check (fake.hits (6).size() == 1 && w->state.sound == 6 && w->midiDrumDown.isEmpty(), "39 : le Clap (pad 6)");
    fake.clear();
    w->onMidiNote (1, 35, 100, "x");
    w->onMidiNote (1, 35, 0, "x");
    w->onMidiNote (1, 100, 100, "x");
    ft::wait (60);
    ft::check (fake.hits (1).size() == 1 && fake.hits().size() == 1, "35 : Kick ; 100 : rien");
    w->midiDrumKeys = false;

    ft::section ("7. Dossiers");
    ft::check (MainWindow::kitsDir() == QDir::homePath() + "/Music/Fuzzy Kits" && MainWindow::folderShown (MainWindow::kitsDir()) == "Music/Fuzzy Kits", "Kits : dossier de depart");
    put (dir.path() + "/MesKits/Perso/01 Kick.wav", "x");
    QSettings().setValue ("general/kitsDir", dir.path() + "/MesKits");
    ft::check (MainWindow::ownKits().size() == 1 && MainWindow::listKits().size() == 8, "Kits Folder : lu a la place, les 7 kits de l'appli restent");
    QSettings().remove ("general/kitsDir");
    QDir().mkpath (dir.path() + "/Groupes");
    QSettings().setValue ("general/groupsDir", dir.path() + "/Groupes");
    ft::check (w->groupStartDir() == dir.path() + "/Groupes", "Groups Folder");
    QSettings().setValue ("general/groupsDir", dir.path() + "/Absent");
    ft::check (w->groupStartDir() != dir.path() + "/Absent", "dossier absent : le dernier utilise");
    {
        std::unique_ptr<QWidget> page (w->prefGeneral());
        page->resize (640, page->sizeHint().height());
        page->grab().save ("drums3_settings.png");
    }

    ft::section ("8. Appli hors du depot : la copie d'un kit d'avant recoit le nouvel ordre");
    {
        const QString app = QCoreApplication::applicationDirPath() + "/kits/Fuzzy Essai";
        const QString copy = QStandardPaths::writableLocation (QStandardPaths::GenericDataLocation) + "/Fuzzy Turtle Software/kits/Fuzzy Essai";
        QDir (copy).removeRecursively();
        for (const QString& k : { app, copy })
            for (const char* s : { "01 Kick.wav", "05 Clap.wav", "06 Rim.wav" })
                put (k + "/" + s, "x");
        put (app + "/kit.json", R"({"format":"fuzzy-kit","version":1,"pads":["01 Kick.wav","","","","06 Rim.wav","05 Clap.wav"]})");
        put (copy + "/kit.json", R"({"format":"fuzzy-kit","version":1,"sounds":{"1":{"volume":90}}})");
        put (copy + "/roles.txt", "01 Boum\n05 Mon Clap\n06 Rim\n");
        if (MainWindow::bundledKitsDir() == QFileInfo (app).absolutePath())
        {
            ft::check (MainWindow::stableKit (app) == copy, "la copie des donnees");
            const QStringList pads = MainWindow::kitPads (copy), roles = MainWindow::drumsReadRoles (copy);
            ft::check (QFileInfo (pads.value (4)).fileName() == "06 Rim.wav" && QFileInfo (pads.value (5)).fileName() == "05 Clap.wav" && pads.value (1).isEmpty(), "ordre des pads");
            ft::check (roles.value (0) == "Boum" && roles.value (4) == "Rim" && roles.value (5) == "Mon Clap", "les roles modifies suivent leurs sons");
            ft::check (MainWindow::kitSettings (copy)["1"].toObject()["volume"].toInt() == 90, "ses reglages restent");
        }
        else
            ft::check (false, "dossier de l'appli : " + MainWindow::bundledKitsDir());
        QDir (QCoreApplication::applicationDirPath() + "/kits").removeRecursively();
        QDir (copy).removeRecursively();
    }

    ft::section ("9. Ecrans");
    w->showLeftTab (8);
    w->setMaschineMode (MainWindow::ModeDrums);
    w->onMaschineButton ("screen_8", true);
    w->drumsStyleSel = 26;
    w->refreshMaschine();
    ft::wait (60);
    ft::check (w->drumsStyleList, "liste ouverte");
    ft::screens (*w).save ("drums3_maschine.png");
    w->drumsMove (99);
    ft::check (w->drumsStyleSel == w->drumsStyleCount() - 1, "4D : jusqu'au dernier rythme");
    w->grab().save ("drums3_tab.png");
})
