// SWS1 (27/12) : « Save With Samples » copie aussi les fichiers des pistes audio ; « Save As » demande pour ceux de l'ancien
// dossier. Cancel, fichier absent, disque refuse, lecture en cours, meme fichier deux fois, projet deplace.
#include <functional>
#include <memory>
#include <vector>
#include <QtWidgets>
#include "harness.h"
#include "transport.h"

namespace
{
// Remplit la boite d'enregistrement, puis repond aux questions, dans l'ordre, par le texte des boutons
struct Answers
{
    QString file;
    QStringList buttons;
    QStringList seen;                                // textes des fenetres
    int bars = 0;
    bool cancelBar = false;
    bool over = false;
};
void answer (const std::shared_ptr<Answers>& a)
{
    auto poll = std::make_shared<std::function<void()>>();
    auto tries = std::make_shared<int> (0);
    *poll = [a, poll, tries]
    {
        if (a->over)
            return;
        QWidget* m = QApplication::activeModalWidget();
        if (auto* dlg = qobject_cast<QFileDialog*> (m); dlg && ! a->file.isEmpty())
        {
            const QString file = std::exchange (a->file, {});
            QTimer::singleShot (150, dlg, [dlg, file]
            {
                dlg->setDirectory (QFileInfo (file).absolutePath());
                if (auto* edit = dlg->findChild<QLineEdit*> ("fileNameEdit")) edit->setText (QFileInfo (file).fileName());
                QTimer::singleShot (100, dlg, [dlg] { QMetaObject::invokeMethod (dlg, "accept"); });
            });
        }
        else if (auto* box = qobject_cast<QMessageBox*> (m); box && ! box->property ("seen").toBool())
        {
            box->setProperty ("seen", true);
            a->seen << box->text();
            const QString want = a->buttons.isEmpty() ? QString() : a->buttons.takeFirst();
            QAbstractButton* hit = nullptr;
            for (auto* b : box->buttons()) if (b->text().remove ('&') == want) hit = b;
            hit ? hit->click() : box->reject();
        }
        else if (auto* bar = qobject_cast<QProgressDialog*> (m); bar && a->cancelBar)
        {
            ++a->bars;
            a->cancelBar = false;
            bar->findChild<QPushButton*>()->click();
        }
        if (! a->over && ++*tries < 1500)
            QTimer::singleShot (10, *poll);
    };
    QTimer::singleShot (10, *poll);
}
}

FT_TEST_MAIN ("sws1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    const QString root = tmp.path();
    const auto file = [&] (const QString& name, const QByteArray& text) { const QString p = root + "/" + name; QDir().mkpath (QFileInfo (p).absolutePath()); QFile f (p); f.open (QIODevice::WriteOnly); f.write (text); return p; };
    const auto read = [] (const QString& p) { QFile f (p); f.open (QIODevice::ReadOnly); return f.readAll(); };
    const auto names = [] (const QString& dir) { return QDir (dir).entryList (QDir::Files, QDir::Name); };
    auto w = ft::makeWindow();
    auto& st = w->state;
    QDir().mkpath (root + "/P");
    QSettings().setValue ("projectsDir", root + "/P");
    const QString kick = file ("lib/kick.wav", "kick");
    const QString voice = file ("audio/voice.wav", "voice");
    const QString voice2 = file ("other/voice.wav", "another voice");
    const QString guitar = file ("audio/guitar.mp3", "guitar");
    const QString sfz = file ("inst/Piano.sfz", "<region>");
    const auto clip = [] (const QString& f, double start) { session::Clip c; c.file = f; c.start = start; c.length = 200; c.fileIn = 3.5; c.keep = 20; return c; };
    session::MultiTrack t;
    t.name = "T1";
    t.clips = { clip (voice, 0), clip (voice, 30), clip (voice2, 60), clip (guitar, 90) };
    st.multi = { t };
    st.samples[0] = kick;
    st.samples[1] = voice;
    st.samples[2] = sfz;
    const auto& clips = st.multi[0].clips;
    // Une etape de Cmd+Z qui parle d'un fichier (Convert to WAV)
    { MainWindow::UndoStep step; step.label = "x"; step.files.append ({ 0, 3, guitar, root + "/audio/guitar-original.mp3" }); w->undoStack.push_back (step); }
    ft::wait (100);
    const auto save = [&] (const QString& name, bool with, QStringList buttons, bool cancel = false)
    {
        auto a = std::make_shared<Answers>();
        a->file = root + "/P/" + name + ".fuzzy";
        a->buttons = buttons;
        a->cancelBar = cancel;
        answer (a);
        const bool ok = w->saveProjectAs (with);
        a->over = true;
        return std::pair<bool, std::shared_ptr<Answers>> (ok, a);
    };

    // Dans un dossier qui existe deja (la boite de Qt y entrerait, sans ecran) : la copie seule
    const auto into = [&] (const QString& folder, bool with, QStringList buttons, QStringList* failed = nullptr)
    {
        auto a = std::make_shared<Answers>();
        a->buttons = buttons;
        answer (a);
        MainWindow::SampleCopies copies;
        QStringList bad;
        const bool ok = w->copyIntoProject (folder, with, copies, bad);
        a->over = true;
        if (failed) *failed = bad;
        return std::pair<bool, std::shared_ptr<Answers>> (ok, a);
    };

    ft::section ("1. Save With Samples : Cancel, puis oui");
    const QString one = root + "/P/ONE.fuzzy";
    auto [no, a0] = save ("ONE", true, { "Cancel" });
    ft::check (! no && ! QFileInfo::exists (one) && clips[0].file == voice && st.samples[0] == kick, "Cancel : rien d'ecrit, pas de dossier vide, projet pareil");
    ft::check (a0->seen.value (0).contains ("4 file(s)") && a0->seen.value (0).contains ("not moved or changed"), "la question : " + a0->seen.value (0));
    fake.clear();
    auto [yes, a1] = save ("ONE", true, { "Copy and Save", "OK" });
    ft::check (yes && names (one + "/samples") == QStringList { "guitar.mp3", "kick.wav", "voice (2).wav", "voice.wav" }, "4 fichiers, un seul par fichier d'origine : " + names (one + "/samples").join (", "));
    ft::check (clips[0].file == one + "/samples/voice.wav" && clips[1].file == clips[0].file && clips[2].file == one + "/samples/voice (2).wav" && clips[3].file == one + "/samples/guitar.mp3", "les blocs utilisent les copies");
    ft::check (read (clips[0].file) == "voice" && read (clips[2].file) == "another voice" && st.samples[1] == clips[0].file && st.samples[0] == one + "/samples/kick.wav", "le bon contenu, pads compris");
    ft::check (clips[2].start == 60 && clips[2].fileIn == 3.5 && clips[2].keep == 20, "place et rognage gardes");
    ft::check (read (voice) == "voice" && read (guitar) == "guitar", "les originaux sont toujours la");
    ft::check (st.samples[2] == sfz && a1->seen.value (1).contains ("Piano.sfz"), "l'instrument n'est pas copie, et c'est dit : " + a1->seen.value (1).replace ("\n", " "));
    ft::check (w->undoStack.back().files[0].from == clips[3].file, "Cmd+Z suit la copie");
    ft::check (names (one + "/samples").filter (".part").isEmpty(), "aucun reste");

    ft::section ("2. Le dossier emporte ailleurs, sans les originaux");
    QDir().rename (one, root + "/USB.fuzzy");
    QFile::rename (voice, root + "/audio/gone.wav");
    ft::check (w->openProjectFile (root + "/USB.fuzzy/project.json", true), "ouvert");
    ft::check (clips[0].file == root + "/USB.fuzzy/samples/voice.wav" && QFileInfo::exists (clips[3].file) && st.samples[0] == root + "/USB.fuzzy/samples/kick.wav", "tout est retrouve dans le dossier");
    QFile::rename (root + "/audio/gone.wav", voice);
    QDir().rename (root + "/USB.fuzzy", one);
    w->openProjectFile (one + "/project.json", true);

    ft::section ("3. Encore une fois");
    auto [again, a2] = into (one, true, {});
    ft::check (again && names (one + "/samples").size() == 4 && a2->seen.isEmpty(), "tout est deja dans le projet : pas de question, pas de copie");
    st.multi[0].clips[0].file = voice;               // remis a la main sur l'original
    auto [same, a3] = into (one, true, {});
    ft::check (same && names (one + "/samples").size() == 4 && clips[0].file == one + "/samples/voice.wav", "le meme contenu deja copie : repris, pas de « (2) » de plus");

    ft::section ("4. Save As : fichiers de l'ancien dossier (3a)");
    const QString two = root + "/P/TWO.fuzzy";
    auto [stopped, b0] = save ("TWO", false, { "Cancel" });
    ft::check (! stopped && ! QFileInfo::exists (two) && w->project.file.startsWith (one), "Cancel : rien");
    ft::check (b0->seen.value (0).contains ("ONE.fuzzy") && b0->seen.value (0).contains ("do not delete"), "la question : " + b0->seen.value (0).replace ("\n", " "));
    auto [left, b1] = save ("TWO", false, { "Leave them there" });
    ft::check (left && ! QFileInfo::exists (two + "/samples") && clips[0].file.startsWith (one) && w->project.file.startsWith (two), "Leave : comme avant");
    w->openProjectFile (one + "/project.json", true);
    const QString three = root + "/P/THREE.fuzzy";
    st.samples[3] = file ("lib/snare.wav", "snare");
    auto [copied, b2] = save ("THREE", false, { "Copy them" });
    ft::check (copied && names (three + "/samples").size() == 4 && clips[0].file.startsWith (three) && st.samples[0].startsWith (three) && st.samples[3] == root + "/lib/snare.wav", "Copy : ceux de l'ancien dossier seulement ; les autres restent chez eux");
    auto [plain, b3] = into (three, false, {});
    ft::check (plain && b3->seen.isEmpty(), "Save As sur lui-meme : pas de question");

    ft::section ("5. Fichier absent, disque refuse");
    st.multi[0].clips[1].file = root + "/audio/lost.wav";
    auto [lost, c0] = save ("FOUR", true, { "Copy and Save", "OK" });
    ft::check (lost && c0->seen.value (1).contains ("Not copied:\nlost.wav") && clips[1].file == root + "/audio/lost.wav", "le fichier introuvable est nomme, le reste est copie");
    st.multi[0].clips.removeAt (1);
    {   // la copie echoue : un dossier porte deja le nom provisoire
        const QString five = root + "/P/FIVE.fuzzy";
        QDir().mkpath (five + "/samples/voice.wav.part/x");
        const QString was = clips[0].file;
        QStringList bad;
        auto [some, c1] = into (five, true, { "Copy and Save" }, &bad);
        ft::check (some && bad.join (" ").contains ("voice.wav (cannot write") && clips[0].file == was, "copie impossible : dit, et ce bloc garde son fichier");
    }

    ft::section ("6. Pendant la lecture");
    w->openProjectFile (one + "/project.json", true);
    ft::wait (100);
    w->transport->play();
    ft::wait (100);
    fake.clear();
    auto [live, d0] = save ("LIVE", true, { "Copy and Save", "OK" });
    ft::wait (100);
    ft::check (live && w->transport->playing() && clips[0].file.startsWith (root + "/P/LIVE.fuzzy") && fake.count ("/fuzzy/proto/clip/load") == 0, "la musique continue : le moteur garde ses fichiers");
    w->transport->stop();
    ft::wait (100);
    bool all = true;
    int loads = 0;
    for (const auto& m : fake.only ("/fuzzy/proto/clip/load")) { ++loads; all &= m.args[1].toString().startsWith (root + "/P/LIVE.fuzzy"); }
    ft::check (loads == clips.size() && all, QString ("au Stop : les copies (%1)").arg (loads));

    ft::section ("7. Cancel pendant la copie");
    const QString big = root + "/audio/big.wav";
    { QFile f (big); f.open (QIODevice::WriteOnly); f.resize (5000ll << 20); }
    st.multi[0].clips.append (clip (big, 200));
    const QString before = w->project.file;
    auto [cut, e0] = save ("CUT", true, { "Copy and Save" }, true);
    ft::check (! cut && e0->bars == 1 && clips.last().file == big && w->project.file == before, QString ("barre montree, Cancel : projet pareil (%1, %2)").arg (e0->bars).arg (cut));
    ft::check (! QFileInfo::exists (root + "/P/CUT.fuzzy"), "aucune copie, aucun dossier ne reste");
})
