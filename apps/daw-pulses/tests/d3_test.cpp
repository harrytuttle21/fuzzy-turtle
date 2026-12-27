// D3 (27/12) : Convert to WAV : bouton, fenetre, qualite, place, conversion par le (faux) moteur, echange des fichiers dans le
// projet, Cmd+Z, annulation en route, erreurs, moteur muet, lecture en cours, projet jamais enregistre.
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

FT_TEST_MAIN ("d3_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    w->resize (1440, 850);
    auto& st = w->state;
    const auto file = [&] (const QString& name, const QByteArray& text = "x") { const QString p = tmp.path() + "/" + name; QDir().mkpath (QFileInfo (p).absolutePath()); QFile f (p); f.open (QIODevice::WriteOnly); f.write (text); return p; };
    const QString mp3 = file ("Kung Fu.mp3");
    const QString flac = file ("Guitar.flac", "autre contenu");
    const QString other = file ("short.wav");
    // Ce que dit le moteur : un vrai message, comme lui
    QUdpSocket talk;
    const auto toApp = [&] (const QByteArray& m) { talk.writeDatagram (m, QHostAddress::LocalHost, EngineLink::kReplyPort); ft::wait (60); };
    const auto packed = [&] (const QStringList& files) { QStringList l; for (const auto& f : files) l << f + "\t" + QString::number (240 * 44100 * 2); toApp (fuzzy::osc::message ("/fuzzy/proto/disk", { 0, 0.0f, 0, QString(), l.join ("\n") })); };
    const auto says = [&] (int id, int stage, float p, float peak, const QString& error) { toApp (fuzzy::osc::message ("/fuzzy/proto/convert", { id, stage, p, peak, error })); };
    const auto asked = [&] { ft::wait (40); std::vector<ft::OscMessage> l; for (const auto& m : fake.only ("/fuzzy/proto/convert")) if (m.arg (0) > 0) l.push_back (m); return l; };
    const auto stops = [&] { ft::wait (40); int n = 0; for (const auto& m : fake.only ("/fuzzy/proto/convert")) n += m.arg (0) == 0 ? 1 : 0; return n; };
    const auto done = [&] (const ft::OscMessage& m, float peak = 0.9f) { QFile f (m.args[2].toString()); f.open (QIODevice::WriteOnly); f.write ("RIFF....WAVE" + m.args[4].toString().toUtf8()); f.resize (44 + (qint64) 240 * 44100 * 2 * m.arg (3) / 8); f.close(); says (m.arg (0), 2, 1.0f, peak, {}); };

    // Deux blocs audio du meme MP3, un FLAC ; le MP3 aussi sur un pad Audio SP et sur un pad One-shot
    session::MultiTrack t;
    t.name = "Track 1";
    for (const auto& [f, at] : std::vector<std::pair<QString, double>> { { mp3, 0.0 }, { mp3, 300.0 }, { flac, 600.0 }, { other, 900.0 } })
    {
        session::Clip c;
        c.file = f; c.start = at; c.length = 240; c.fileIn = 12.5; c.keep = 100;
        t.clips.append (c);
    }
    st.multi = { t };
    w->selectGroup (0);
    st.samples[0] = mp3;
    st.samples[1] = mp3;
    st.playMode[0] = session::State::AudioSP;
    st.playMode[1] = session::State::OneShot;
    QSettings().setValue ("audio/diskStream", true);

    ft::section ("1. Le bouton dans Settings > Audio");
    SettingsDialog s (*w->engine, w.get());
    bool playing = false;
    int clicks = 0;
    s.isPlaying = [&] { return playing; };
    s.convertAsked = [&] { ++clicks; w->openConvert (&s); };
    auto* button = s.findChild<QPushButton*> ("convertToWav");
    auto* info = s.findChild<QLabel*> ("longFilesInfo");
    s.refreshDisk();
    ft::check (button->isHidden(), "aucun long fichier compresse : pas de bouton");
    packed ({ mp3, flac });
    ft::check (! button->isHidden() && button->isEnabled() && info->text().contains ("Kung Fu.mp3, Guitar.flac") && ! info->text().contains (tmp.path()), "bouton la, fichiers nommes sans leur dossier : " + info->text());
    playing = true;
    s.refreshDisk();
    ft::check (! button->isEnabled() && button->text().contains ("press Stop first") && button->toolTip().contains ("only when playback is stopped"), "grise pendant la lecture, et le bouton dit pourquoi");
    if (qEnvironmentVariableIsSet ("SHOT_DIR")) { s.resize (720, 700); if (auto* tabs = s.findChild<QTabWidget*>()) for (int i = 0; i < tabs->count(); ++i) if (tabs->tabText (i) == "Audio") tabs->setCurrentIndex (i); ft::wait (50); s.grab().save (qEnvironmentVariable ("SHOT_DIR") + "/d3-settings.png"); }
    playing = false;
    QSettings().setValue ("audio/diskStream", false);
    s.refreshDisk();
    ft::check (button->isHidden(), "reglage sur In memory : pas de bouton");
    QSettings().setValue ("audio/diskStream", true);
    s.refreshDisk();

    ft::section ("2. Projet jamais enregistre");
    w->project.file.clear();
    QTimer::singleShot (100, [] { if (auto* b = qobject_cast<QMessageBox*> (QApplication::activeModalWidget())) b->button (QMessageBox::Cancel)->click(); });
    button->click();
    ft::check (clicks == 1 && s.findChild<QDialog*> ("convertDialog") == nullptr, "l'enregistrer d'abord ; Cancel : rien");
    const QString folder = tmp.path() + "/Live.fuzzy";
    file ("Live.fuzzy/project.json", "{}");
    w->project.file = folder + "/project.json";
    // Sauf demande, chaque section repart sans les WAV des sections d'avant (la D3a les reutiliserait)
    const auto tidy = [&] { for (const auto& i : QDir (folder + "/samples").entryInfoList ({ "Guitar*.wav", "Kung Fu (*).wav" })) QFile::remove (i.filePath()); };
    const auto open = [&] (bool keep = false) { if (! keep) tidy(); fake.clear(); button->click(); ft::wait (60); return s.findChild<QDialog*> ("convertDialog"); };

    ft::section ("3. La fenetre");
    QPointer<QDialog> d = open();
    ft::check (d != nullptr, "ouverte");
    auto* list = d->findChild<QListWidget*> ("convertList");
    auto* quality = d->findChild<QComboBox*> ("convertQuality");
    auto* place = d->findChild<QLabel*> ("convertPlace");
    auto* go = d->findChild<QPushButton*> ("convertGo");
    ft::check (list->count() == 2 && quality->currentData().toInt() == 24 && list->item (0)->text().contains ("64 MB") && place->text().contains ("128 MB"), "24 bits au depart ; place : " + list->item (0)->text() + " / " + place->text());
    if (qEnvironmentVariableIsSet ("SHOT_DIR")) d->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/d3-convert.png");
    quality->setCurrentIndex (0);
    emit quality->activated (0);
    ft::check (place->text().contains ("85 MB") && QSettings().value ("audio/convertBits").toInt() == 16, "16 bits : plus petit, et garde pour la prochaine fois : " + place->text());
    quality->setCurrentIndex (1);
    emit quality->activated (1);
    list->item (0)->setCheckState (Qt::Unchecked);
    ft::check (place->text().contains ("64 MB"), "un fichier decoche ne compte plus");
    list->item (1)->setCheckState (Qt::Unchecked);
    ft::check (! go->isEnabled(), "rien de coche : pas de Convert");
    list->item (0)->setCheckState (Qt::Checked);
    list->item (1)->setCheckState (Qt::Checked);

    ft::section ("4. Convertir");
    file ("Live.fuzzy/samples/kung fu.wav");          // un autre fichier, deja la
    const bool caseBlind = QFileInfo::exists (folder + "/samples/Kung Fu.wav");
    if (! caseBlind) file ("Live.fuzzy/samples/Kung Fu.wav");
    go->click();
    auto m = asked();
    ft::check (m.size() == 1 && m[0].args[1].toString() == mp3 && m[0].args[2].toString() == folder + "/samples/Kung Fu (2).wav" && m[0].arg (3) == 24, "le premier part, jamais sur un fichier deja la : " + (m.empty() ? QString() : m[0].args[2].toString()));
    ft::check (! go->isEnabled() && ! list->isEnabled(), "pendant ce temps, rien a cliquer sauf Cancel");
    says (m[0].arg (0), 1, 0.5f, 0.5f, {});
    ft::check (d->findChild<QProgressBar*> ("convertBar")->value() == 250, "la barre avance");
    says (m[0].arg (0) + 50, 2, 1.0f, 0.5f, {});
    ft::check (asked().size() == 1 && st.multi[0].clips[0].file == mp3, "la nouvelle d'une autre conversion est ignoree ; le projet n'a pas bouge");
    done (m[0], 1.12f);
    m = asked();
    ft::check (m.size() == 2 && m[1].args[1].toString() == flac, "puis le suivant");
    says (m[0].arg (0), 2, 1.0f, 1.12f, {});          // la fin est redite par le moteur
    ft::check (asked().size() == 2, "une fin redite ne compte pas deux fois");
    fake.clear();
    done (m[1]);
    const QString wav = folder + "/samples/Kung Fu (2).wav", wav2 = folder + "/samples/Guitar.wav";
    const auto& clips = st.multi[0].clips;
    ft::check (clips[0].file == wav && clips[1].file == wav && clips[2].file == wav2 && clips[3].file == other, "les blocs utilisent les WAV ; l'autre fichier ne change pas");
    ft::check (clips[1].start == 300 && clips[1].fileIn == 12.5 && clips[1].keep == 100, "place et rognage gardes");
    ft::check (st.samples[0] == wav && st.samples[1] == mp3, "pad Audio SP : le WAV ; pad One-shot : son MP3");
    ft::check (QFileInfo::exists (mp3) && QFileInfo::exists (flac), "les originaux sont toujours la");
    ft::check (stops() == 1, "le moteur sait que c'est fini");
    ft::check (place->text().contains ("2 file(s)") && place->text().contains ("Save the project") && place->text().contains ("in the main window") && place->text().contains ("Kung Fu.mp3 (+1.0 dB)") && place->text().contains ("32-bit"), "dit a la fin : " + place->text().replace ("\n", " "));
    if (qEnvironmentVariableIsSet ("SHOT_DIR")) d->grab().save (qEnvironmentVariable ("SHOT_DIR") + "/d3-done.png");
    d->reject();
    ft::wait (50);
    ft::check (d == nullptr && QFileInfo::exists (wav) && clips[0].file == wav, "Close : tout reste");

    ft::section ("5. Cmd+Z et Cmd+Shift+Z");
    w->undo (false);
    ft::check (clips[0].file == mp3 && clips[2].file == flac && st.samples[0] == mp3 && QFileInfo::exists (wav), "Undo : les originaux reviennent, les WAV restent dans le dossier");
    w->undo (true);
    ft::check (clips[1].file == wav && clips[2].file == wav2 && st.samples[0] == wav && st.samples[1] == mp3, "Redo : les WAV");
    w->undo (false);

    ft::section ("6. Cancel en route : rien ne change");
    d = open();
    d->findChild<QPushButton*> ("convertGo")->click();
    m = asked();
    done (m[0]);
    const QString first = m[0].args[2].toString();
    ft::check (QFileInfo::exists (first) && asked().size() == 2, "le premier est fait");
    fake.clear();
    d->reject();
    ft::check (stops() == 1 && ! QFileInfo::exists (first) && clips[0].file == mp3 && clips[2].file == flac && QFileInfo::exists (folder + "/samples/Kung Fu.wav"), "moteur arrete, son WAV efface, projet pareil ; les autres WAV restent");

    ft::section ("7. Un fichier rate, un moteur muet");
    d = open();
    d->findChild<QPushButton*> ("convertGo")->click();
    m = asked();
    says (m[0].arg (0), 3, 1.0f, 0.0f, "cannot read this file");
    m = asked();
    done (m[1]);
    ft::check (clips[0].file == mp3 && clips[2].file != flac && d->findChild<QLabel*> ("convertPlace")->text().contains ("Kung Fu.mp3 (cannot read this file)"), "l'autre est converti, le rate est nomme");
    d->reject();
    w->undo (false);
    ft::wait (50);
    w->convertPatience = 300;
    d = open();
    d->findChild<QPushButton*> ("convertGo")->click();
    ft::wait (1300);
    ft::check (d->findChild<QLabel*> ("convertPlace")->text().contains ("no answer") && clips[0].file == mp3, "moteur muet : dit, rien ne change");
    d->reject();
    ft::wait (50);
    w->convertPatience = 15000;

    ft::section ("8. Lecture lancee depuis la Maschine, autre projet ouvert");
    d = open();
    d->findChild<QPushButton*> ("convertGo")->click();
    m = asked();
    done (m[0]);
    w->transport->play();
    m = asked();
    done (m[1]);
    ft::check (w->transport->playing() && clips[0].file == mp3 && d->findChild<QLabel*> ("convertPlace")->text().contains ("next Stop"), "en lecture : la musique continue, on attend Stop");
    w->transport->stop();
    ft::wait (30);
    ft::check (clips[0].file != mp3 && clips[2].file != flac, "Stop : les WAV");
    w->transport->play();
    w->transport->stop();
    d->reject();
    w->undo (false);
    ft::wait (30);
    ft::check (clips[0].file == mp3, "un seul Undo suffit");
    d = open();
    d->findChild<QPushButton*> ("convertGo")->click();
    m = asked();
    done (m[0]);
    w->project.file = tmp.path() + "/Autre.fuzzy/project.json";
    m = asked();
    done (m[1]);
    ft::wait (50);
    ft::check (d == nullptr && clips[0].file == mp3 && ! QFileInfo::exists (m[1].args[2].toString()), "autre projet ouvert : rien n'est change, les WAV sont effaces");

    ft::section ("9. D3a : le WAV deja fait sert encore");
    w->project.file = folder + "/project.json";
    const auto wavs = [&] { return QDir (folder + "/samples").entryList ({ "*.wav" }, QDir::Files, QDir::Name); };
    const auto text = [&] { return d->findChild<QLabel*> ("convertPlace")->text(); };
    const auto pick = [&] (int bits) { auto* q = d->findChild<QComboBox*> ("convertQuality"); q->setCurrentIndex (q->findData (bits)); emit q->activated (q->currentIndex()); };
    const auto convert = [&] { d->findChild<QPushButton*> ("convertGo")->click(); };
    d = open();
    convert();
    m = asked();
    ft::check (m[0].args[4].toString().contains ("Kung Fu.mp3 [fz1:") && m[0].args[4].toString().endsWith (":24]"), "le WAV dit d'ou il vient : " + m[0].args[4].toString());
    done (m[0]);
    done (asked()[1]);
    d->reject();
    w->undo (false);
    const QStringList once = wavs();
    d = open (true);
    ft::check (d->findChild<QListWidget*> ("convertList")->item (0)->text().endsWith ("already converted") && text().contains ("Needs 0 MB"), "apres Undo : « already converted », aucune place demandee");
    convert();
    ft::check (asked().empty() && wavs() == once && clips[0].file == wav && clips[2].file == wav2 && text().contains ("already converted before"), "meme qualite : tout de suite, pas de copie, meme WAV : " + text());
    d->reject();
    w->undo (false);

    QFile::rename (mp3, tmp.path() + "/Autre nom.mp3");
    const QString renamed = tmp.path() + "/Autre nom.mp3";
    st.multi[0].clips[0].file = st.multi[0].clips[1].file = renamed;
    packed ({ renamed, flac });
    d = open (true);
    ft::check (d->findChild<QListWidget*> ("convertList")->item (0)->text().endsWith ("already converted"), "MP3 renomme ou deplace : reconnu");
    d->reject();

    ft::section ("10. D3a : autre qualite");
    d = open (true);
    pick (32);
    ft::check (d->findChild<QListWidget*> ("convertList")->item (1)->text().contains ("replaces the 24-bit WAV"), "dit avant : " + d->findChild<QListWidget*> ("convertList")->item (1)->text());
    convert();
    m = asked();
    ft::check (m[0].args[2].toString() != wav && QFileInfo::exists (wav), "le nouveau s'ecrit a cote : l'ancien reste jusqu'a la fin");
    done (m[0]);
    d->reject();
    ft::check (wavs() == once && MainWindow::convertedIn (folder + "/samples", MainWindow::fileMark (renamed), 240 * 44100 * 2).value (0).bits == 24, "Cancel : l'ancien WAV est toujours la");
    ft::wait (50);
    d = open (true);
    pick (32);
    convert();
    done (asked()[0]);
    done (asked()[1]);
    ft::check (wavs() == once && clips[0].file == wav && clips[2].file == wav2 && MainWindow::convertedIn (folder + "/samples", MainWindow::fileMark (renamed), 240 * 44100 * 2).value (0).bits == 32, "fini : le meme nom, la nouvelle qualite, pas de copie : " + wavs().join (", "));
    d->reject();
    w->undo (false);
    ft::wait (50);

    ft::section ("11. D3a : ce qui est a lui n'est pas touche");
    { QFile f (wav2); f.open (QIODevice::ReadWrite); f.resize (f.size() / 2); }   // raccourci dans un autre logiciel
    const qint64 his = QFileInfo (wav2).size();
    d = open (true);
    pick (24);
    convert();
    m = asked();
    done (m[0]);
    m = asked();
    done (m[1]);
    ft::check (QFileInfo (wav2).size() == his && clips[2].file == folder + "/samples/Guitar (2).wav", "WAV converti puis raccourci par lui : garde, un autre a cote");
    ft::check (QFileInfo (folder + "/samples/Kung Fu.wav").size() == 1, "son propre Kung Fu.wav : jamais touche");
    d->reject();
    w->undo (false);
    ft::wait (50);
    const QString twin = tmp.path() + "/ailleurs/Kung Fu.mp3";
    file ("ailleurs/Kung Fu.mp3");
    { QFile a (renamed); a.open (QIODevice::WriteOnly); a.write ("meme contenu"); QFile b (twin); b.open (QIODevice::WriteOnly); b.write ("meme contenu"); }
    st.multi[0].clips[1].file = twin;
    packed ({ renamed, twin });
    d = open();
    convert();
    m = asked();
    done (m[0]);
    ft::check (asked().size() == 1 && clips[0].file == clips[1].file && clips[0].file.endsWith (".wav"), "le meme MP3 a deux endroits : un seul WAV");
    d->reject();
    w->undo (false);
    ft::check (clips[0].file != clips[1].file, "Undo : chacun reprend le sien");
})
