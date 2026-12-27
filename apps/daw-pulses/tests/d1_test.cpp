// D1 (26/12) : longs fichiers audio lus depuis le disque, cote appli : reglage (eteint au depart), ce qui part au moteur, endroit
// d'ou Play partirait, changement pendant la lecture (au prochain Stop), alertes, texte des fichiers compresses, aide.
#include <functional>
#include <map>
#include <vector>
#include <QtWidgets>
#define private public
#define protected public
#include "settings_dialog.h"
#undef private
#undef protected
#include "harness.h"
#include "transport.h"

FT_TEST_MAIN ("d1_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    w->resize (1440, 850);
    w->selectGroup (0);
    ft::giveInstruments (*w, 0);
    auto& st = w->state;
    const auto sets = [&] { ft::wait (40); QStringList l; for (const auto& m : fake.only ("/fuzzy/proto/disk/set")) l << QString ("%1 %2").arg (m.arg (0)).arg (m.arg (1)); fake.clear(); return l; };
    const auto cue = [&] { ft::wait (220); const auto all = fake.only ("/fuzzy/proto/clip/cue"); QStringList l; if (! all.empty()) for (const auto& a : all.back().args) l << QString::number (a.toDouble(), 'f', 2); return l.join (" "); };
    const auto says = [&] (int files, double mb, int late, const QString& lost, const QString& packed) { w->engine->disk = { files, mb, late, lost.split ('\n', Qt::SkipEmptyParts), packed.split ('\n', Qt::SkipEmptyParts) }; emit w->engine->diskChanged(); };
    {
        seq::Pattern p;
        p.length = 16;
        p.rows[0][0].note = 36;
        w->sequencer.setPatternAt (0, 0, p);
        seq::Scene sc;
        sc.used = true;
        sc.pattern[0] = 0;
        w->sequencer.setScene (0, sc);
        w->sequencer.setSong ({ { 0, 8, 4 } });
    }

    ft::section ("1. Eteint au depart (choix 1a)");
    w->syncFx (true);
    ft::check (! streamFromDisk() && sets() == QStringList ("0 32") && ! w->diskTimer.isActive(), "le moteur garde tout en memoire");
    ft::check (cue().isEmpty(), "rien d'autre ne part");

    ft::section ("2. Settings > Audio");
    SettingsDialog d (*w->engine, w.get());
    d.diskChosen = [&] (bool) { w->applyDiskStream(); };
    auto* box = d.findChild<QComboBox*> ("longFiles");
    auto* info = d.findChild<QLabel*> ("longFilesInfo");
    ft::check (box->currentText() == "In memory" && info->text().contains ("safest"), "au depart : " + info->text());
    ft::check (box->toolTip().contains ("MP3, AAC, FLAC") && box->toolTip().contains ("WAV") && box->toolTip().contains ("32 MB"), "l'info-bulle explique les fichiers compresses et la limite");
    fake.clear();
    box->setCurrentIndex (1);
    emit box->activated (1);
    ft::check (streamFromDisk() && sets() == QStringList ("1 32") && w->diskTimer.isActive(), "From disk : tout de suite, a l'arret");
    says (3, 412, 0, "", "Vocals.mp3\nGuitar.flac");
    ft::check (info->text().contains ("3") && info->text().contains ("412 MB") && info->text().contains ("Vocals.mp3, Guitar.flac") && info->text().contains ("WAV"), "les MP3 et FLAC longs sont nommes : " + info->text());
    if (qEnvironmentVariableIsSet ("SHOT_DIR"))
    {
        d.resize (900, 640);
        d.show();
        ft::wait (60);
        d.grab().save (qEnvironmentVariable ("SHOT_DIR") + "/d1-settings.png");
        d.hide();
    }

    ft::section ("3. L'endroit d'ou Play partirait");
    w->diskCue.clear();
    ft::check (cue().startsWith ("0.00"), "le debut est toujours pret");
    fake.clear();
    w->setSongMode (false);
    w->transport->setMultiSeconds (42.5);
    ft::check (cue().contains ("42.50"), "tete de Multi Audio a 42,5 s : " + cue());
    w->setSongMode (true);
    w->sequencer.songSeekRow (40);
    ft::check (cue().contains (QString::number (40 * w->transport->rowSeconds(), 'f', 2)), "curseur du morceau : " + cue());
    fake.clear();
    ft::check (cue().isEmpty(), "rien n'est renvoye pour rien");

    ft::section ("4. Change pendant la lecture : au prochain Stop");
    w->transport->play();
    ft::wait (100);
    fake.clear();
    box->setCurrentIndex (0);
    emit box->activated (0);
    ft::check (sets().isEmpty() && w->diskWaits && w->statusBar()->currentMessage().contains ("next Stop"), "en lecture : on attend");
    w->transport->stop();
    ft::check (sets() == QStringList ("0 32") && ! w->diskWaits && ! w->diskTimer.isActive(), "Stop : applique");
    box->setCurrentIndex (1);
    emit box->activated (1);

    ft::check (box->toolTip().contains ("pads in Audio or Audio SP mode") && box->toolTip().contains ("Pads with Reverse"), "D2 : l'info-bulle parle des pads");

    ft::section ("5. En haut : Disk, DISK LATE, DISK LOST");
    says (3, 412, 0, "", "");
    ft::check (w->statsLabel->text().contains ("Disk 3"), "trois fichiers lus depuis le disque");
    if (qEnvironmentVariableIsSet ("SHOT_DIR")) w->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/d1-haut.png");
    says (3, 412, 9, "", "");
    ft::check (! w->statsLabel->text().contains ("LATE"), "un saut (9 ms) : pas d'alerte");
    says (3, 412, 60, "", "");
    says (3, 412, 140, "", "");
    ft::check (w->statsLabel->text().contains ("DISK LATE") && w->statusBar()->currentMessage().contains ("In memory"), "disque trop lent : " + w->statusBar()->currentMessage());
    w->diskAlertUntil = 0;
    says (3, 412, 140, "long.wav", "");
    ft::check (w->statsLabel->text().contains ("DISK LOST") && w->statusBar()->currentMessage().contains ("long.wav") && info->text().contains ("long.wav"), "disque debranche : " + w->statusBar()->currentMessage());
    says (0, 0, 0, "", "");
    ft::check (! w->statsLabel->text().contains ("Disk") && ! w->statsLabel->text().contains ("DISK"), "plus de long fichier : plus rien en haut");

    ft::section ("6. Moteur relance, demarrage suivant");
    fake.clear();
    w->syncFx (true);
    ft::check (sets() == QStringList ("1 32") && cue().startsWith ("0.00"), "le moteur relance recoit le reglage et les endroits");
    auto again = ft::makeWindow (false);
    ft::check (again->diskTimer.isActive(), "garde au demarrage suivant");
    ft::check (st.multi.isEmpty(), "le projet n'est pas touche");
})
