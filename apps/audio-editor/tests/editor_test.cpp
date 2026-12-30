// Fuzzy Quick Audio Editor — AE1 : le montage echantillon par echantillon, les fichiers, la fenetre, la copie de secours.
// Sans carte son, sans toucher aux vrais reglages. Licence : GPLv3.
#include "editor_window.h"
#include "export_dialog.h"
#include "style.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCryptographicHash>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QCheckBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <cstdio>
#include <cstring>

using edit::Frames;

namespace
{
int checks = 0, failures = 0;
void check (bool ok, const QString& what) { ++checks; failures += ok ? 0 : 1; std::printf ("  %s  %s\n", ok ? "OK   " : "ECHEC", what.toUtf8().constData()); std::fflush (stdout); }
void section (const char* t) { std::printf ("\n-- %s\n", t); }
QByteArray hashOf (const QString& f) { QFile x (f); return x.open (QIODevice::ReadOnly) ? QCryptographicHash::hash (x.readAll(), QCryptographicHash::Sha256) : QByteArray(); }

// Un WAV 32 bits flottants, valeur donnee par f (place, cote)
QString writeWav (const QString& path, Frames n, int channels, int rate, const std::function<float (Frames, int)>& f)
{
    QByteArray data;
    for (Frames i = 0; i < n; ++i) for (int c = 0; c < channels; ++c) { const float v = f (i, c); data.append ((const char*) &v, 4); }
    const auto u32 = [] (quint32 v) { return QByteArray ((const char*) &v, 4); };
    const auto u16 = [] (quint16 v) { return QByteArray ((const char*) &v, 2); };
    QByteArray h = "RIFF" + u32 ((quint32) (36 + data.size())) + "WAVEfmt " + u32 (16) + u16 (3) + u16 ((quint16) channels) + u32 ((quint32) rate)
                 + u32 ((quint32) (rate * channels * 4)) + u16 ((quint16) (channels * 4)) + u16 (32) + "data" + u32 ((quint32) data.size());
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile file (path);
    if (file.open (QIODevice::WriteOnly)) file.write (h + data);
    return path;
}
bool all (double) { return true; }
edit::SourcePtr source (const QString& f)
{
    std::shared_ptr<edit::Source> s;
    const auto e = audio::open (f.toStdString(), (f + ".work.wav").toStdString(), s, all);
    if (! e.empty()) std::printf ("       %s\n", e.c_str());
    return s;
}
std::vector<float> samples (const edit::Sound& s, int side = 0, int block = 1000)
{
    audio::Reader r (s);
    std::vector<float> l ((size_t) s.length()), rr (l.size());
    for (Frames at = 0; at < s.length(); at += block) r.read (l.data() + at, rr.data() + at, at, (int) std::min<Frames> (block, s.length() - at));
    return side == 0 ? l : rr;
}
bool near (double a, double b, double e = 1e-4) { return std::abs (a - b) <= e; }
void pick (EditorWindow& w, Frames a, Frames b) { w.wave->select (a, b); emit w.wave->selected(); }     // comme a la souris
bool until (const std::function<bool()>& f, int ms = 8000) { return QTest::qWaitFor (f, ms); }
}

int main (int argc, char** argv)
{
    QTemporaryDir tmp;
    qputenv ("HOME", tmp.path().toUtf8());
    qputenv ("XDG_CONFIG_HOME", (tmp.path() + "/config").toUtf8());
    qputenv ("XDG_DATA_HOME", (tmp.path() + "/data").toUtf8());
    QStandardPaths::setTestModeEnabled (true);
    QSettings::setDefaultFormat (QSettings::IniFormat);              // sur un Mac aussi : jamais ses vrais reglages
    QSettings::setPath (QSettings::IniFormat, QSettings::UserScope, tmp.path() + "/config");
    QApplication app (argc, argv);
    QApplication::setOrganizationName ("Fuzzy Turtle Software");
    QApplication::setApplicationName ("Fuzzy Quick Audio Editor test");
    app.setStyleSheet (editorStyle());
    audio::Player::silentForTests = true;
    const QString shots = qEnvironmentVariable ("SHOT_DIR", tmp.path()), sounds = QFileInfo (__FILE__).absolutePath() + "/sounds";
    QDir().mkpath (shots);
    QDir (Rescue::root()).removeRecursively();

    section ("Le montage, a l'echantillon pres");
    // Une rampe : chaque echantillon dit sa place dans le fichier
    const auto slope = [] (Frames i, int c) { return (float) i / 20000.0f * (c == 0 ? 1.0f : -1.0f); };
    const auto src = source (writeWav (tmp.path() + "/slope.wav", 10000, 2, 10000, slope));
    check (src != nullptr && src->frames == 10000 && src->channels == 2 && near (src->rate, 10000), "WAV ouvert : duree, stereo, frequence");
    const edit::Sound whole = edit::fromSource (src);
    const auto at = [] (Frames i) { return (double) i / 20000; };
    {
        const auto l = samples (whole), r = samples (whole, 1);
        bool same = true;
        for (Frames i = 0; i < 10000; ++i) same = same && near (l[(size_t) i], at (i)) && near (r[(size_t) i], -at (i));
        check (same, "sans modification : identique au fichier, des deux cotes");
    }
    {
        edit::Sound s = whole;
        edit::remove (s, 4000, 6000);
        const auto l = samples (s);
        check (s.length() == 8000, "Delete : la duree baisse");
        check (near (l[3999], at (3999)) && near (l[4100], at (6100)), "Delete : la suite est raccordee a sa place");
        double jump = 0;
        for (size_t i = 3990; i < 4050; ++i) jump = std::max (jump, (double) std::abs (l[i + 1] - l[i]));
        check (jump < 0.005, QString ("Delete : pas de saut au raccord (0,1 sans fondu ; %1)").arg (jump));
        const auto small = samples (s, 0, 7);
        check (small == l, "meme resultat par petits morceaux de 7 echantillons");
    }
    {
        edit::Sound s = whole;
        edit::split (s, 5000);
        check (samples (s) == samples (whole), "Split : le son ne change pas du tout");
        check (edit::splits (s) == std::vector<Frames> { 5000 } && ! edit::split (s, 5000) && ! edit::split (s, 0) && ! edit::split (s, 10000), "Split : note une seule fois, jamais aux bords");
        check (edit::pieceAround (s, 6000) == std::pair<Frames, Frames> (5000, 10000) && edit::pieceAround (s, 4999) == std::pair<Frames, Frames> (0, 5000), "double-clic : le morceau entre deux separations");
        edit::remove (s, 5000, 6000);
        check (edit::splits (s) == std::vector<Frames> { 5000 }, "la separation reste quand on enleve ce qui la suit");
    }
    {
        edit::Sound s = whole;
        edit::insert (s, 1000, edit::part (whole.pieces, 8000, 9000));
        const auto l = samples (s);
        check (s.length() == 11000 && near (l[1500], at (8500)) && near (l[2500], at (1500)), "Paste : insere et pousse la suite (7a)");
        edit::Sound d = whole;
        edit::duplicate (d, 2000, 3000);
        const auto k = samples (d);
        check (d.length() == 11000 && near (k[2500], at (2500)) && near (k[3500], at (2500)) && near (k[4500], at (3500)), "Duplicate : juste apres, pousse la suite (8a)");
        edit::Sound q = whole;
        edit::silence (q, 2000, 3000);
        const auto m = samples (q);
        check (q.length() == 10000 && m[2500] == 0 && near (m[3500], at (3500)) && near (m[1999], at (1999)), "Silence : muet, meme duree (6a)");
        edit::Sound t = whole;
        edit::trim (t, 2000, 3000);
        const auto n = samples (t);
        check (t.length() == 1000 && near (n[500], at (2500)) && near (n[0], 0) && near (n[999], 0), "Trim : garde la selection, bords adoucis");
    }
    {
        edit::Sound s = whole;
        edit::split (s, 4000);
        edit::reverse (s, 2000, 8000);
        const auto l = samples (s);
        check (s.length() == 10000 && near (l[3000], at (6999)) && near (l[7000], at (2999)) && near (l[9000], at (9000)), "Reverse : la zone a l'envers");
        check (edit::splits (s) == std::vector<Frames> { 6000 }, "Reverse : la separation suit le son");
        edit::reverse (s, 2000, 8000);
        const auto b = samples (s), w = samples (whole);
        double most = 0;
        for (size_t i = 0; i < b.size(); ++i) most = std::max (most, (double) std::abs (b[i] - w[i]));
        check (most < 1e-6, "Reverse deux fois : retour exact");
    }
    {
        const auto flat = source (writeWav (tmp.path() + "/flat.wav", 10000, 1, 10000, [] (Frames, int) { return 0.5f; }));
        edit::Sound s = edit::fromSource (flat);
        check (s.channels == 1, "mono reste mono");
        edit::fade (s, 0, 1000, false, edit::linear);
        edit::fade (s, 8000, 10000, true, edit::smooth);
        const auto l = samples (s);
        check (near (l[0], 0) && near (l[500], 0.25, 1e-3) && near (l[1000], 0.5), "Fade In lineaire");
        check (near (l[7999], 0.5) && near (l[9000], 0.5 * std::sin (3.14159265 / 4), 1e-3) && near (l[9999], 0), "Fade Out doux, jusqu'a zero");
        edit::Sound cut = s;
        edit::remove (cut, 8500, 8600);
        const auto k = samples (cut);
        check (near (k[8900], l[9000], 1e-3), "couper dans un fondu : le reste du fondu ne bouge pas");
        edit::Sound back = s;
        edit::reverse (back, 0, 10000);
        const auto r = samples (back);
        double most = 0;
        for (size_t i = 0; i < r.size(); ++i) most = std::max (most, (double) std::abs (r[i] - l[r.size() - 1 - i]));
        check (most < 1e-3, "Reverse apres des fondus : ils se retournent aussi");
        float p = 0;
        check (audio::peak (s, 0, 10000, p, all).empty() && near (p, 0.5), "mesure de la crete");
        edit::gain (s, 0, 10000, 0.8912509 / p);
        audio::peak (s, 0, 10000, p, all);
        check (near (p, 0.8912509, 1e-4), "Normalize : crete a -1 dB");
        edit::Sound mixed = edit::fromSource (flat);
        edit::insert (mixed, 5000, whole.pieces);
        check (near (samples (mixed)[7000], 0), "un son stereo colle dans un mono : les deux cotes reunis");
    }

    section ("AE2a : les parties et les reperes");
    {
        const auto names = [] (const edit::Sound& s) { QString t; for (const auto& p : edit::parts (s)) t += QString ("%1-%2:%3 ").arg (p.a).arg (p.b).arg (QString::fromStdString (p.name)); return t.trimmed(); };
        edit::Sound s = whole;
        edit::split (s, 2000);
        edit::split (s, 5000);
        edit::rename (s, 0, "A");
        edit::rename (s, 2000, "B");
        edit::rename (s, 5000, "C");
        check (names (s) == "0-2000:A 2000-5000:B 5000-10000:C" && samples (s) == samples (whole), "trois parties nommees, le son ne change pas");
        edit::mark (s, 1000, "m1");
        edit::mark (s, 6000, "m3");
        edit::mark (s, 3000, "m2");
        check (s.markers.size() == 3 && s.markers[1].name == "m2" && ! edit::mark (s, 3000, "x"), "reperes ranges dans l'ordre, jamais deux au meme endroit");
        const edit::Sound base = s;
        edit::moveSplit (s, 2000, 2500);
        check (names (s) == "0-2500:A 2500-5000:B 5000-10000:C" && samples (s) == samples (whole), "deplacer un trait : les noms suivent");
        edit::moveSplit (s, 2500, 9000);
        check (names (s) == "0-4999:A 4999-5000:B 5000-10000:C", "un trait ne passe pas par-dessus son voisin");
        s = base;
        edit::unsplit (s, 2000);
        check (names (s) == "0-5000:A 5000-10000:C", "retirer un trait : la partie de gauche garde son nom (5a)");
        s = base;
        edit::remove (s, 2000, 5000);
        check (names (s) == "0-2000:A 2000-7000:C" && s.markers.size() == 2 && s.markers[1].at == 3000, "effacer une partie : ses voisines gardent leur nom, son repere part avec elle (6a)");
        s = base;
        edit::remove (s, 1500, 6500);
        check (names (s) == "0-5000:A", "effacer a cheval : la partie de gauche reste");
        s = base;
        edit::remove (s, 2000, 6500);
        check (names (s) == "0-2000:A 2000-5500:C", "effacer depuis un trait jusque dans C : le reste s'appelle C");
        s = base;
        edit::remove (s, 0, 2500);
        check (names (s) == "0-2500:B 2500-7500:C", "effacer le debut : B devient la premiere, avec son nom");
        s = base;
        edit::trim (s, 2500, 6000);
        check (names (s) == "0-2500:B 2500-3500:C" && s.markers.size() == 1 && s.markers[0].at == 500, "Trim : noms et reperes gardes");
        s = base;
        edit::duplicate (s, 2000, 5000);
        check (names (s) == "0-2000:A 2000-5000:B 5000-8000:B 8000-13000:C" && s.markers.back().at == 9000, "dupliquer une partie : une vraie partie de plus");
        s = base;
        edit::duplicate (s, 0, 2000);
        check (names (s) == "0-2000:A 2000-4000:A 4000-7000:B 7000-12000:C", "la premiere aussi");
        s = base;
        edit::insert (s, 0, edit::copy (base, 5000, 10000));
        check (names (s) == "0-5000:C 5000-7000:A 7000-10000:B 10000-15000:C", "coller une partie tout au debut");
        s = base;
        edit::insert (s, 0, edit::copy (base, 3000, 3500));
        check (names (s) == "0-2500:A 2500-5500:B 5500-10500:C" && s.markers[0].at == 1500, "coller un bout au debut : il entre dans la premiere partie");
        s = base;
        edit::reverse (s, 0, 10000);
        check (names (s) == "0-5000:C 5000-8000:B 8000-10000:A" && s.markers[0].name == "m3" && s.markers[0].at == 3999, "Reverse : l'ordre, les noms et les reperes se retournent");
        s = base;
        edit::silence (s, 0, 10000);
        check (names (s) == names (base) && s.markers.size() == 3, "Silence : tout reste");
        edit::Sound plain = whole;
        edit::duplicate (plain, 0, 1000);
        check (edit::parts (plain).size() == 1, "sans separation, Duplicate n'en cree pas");
        std::vector<edit::SourcePtr> used;
        const QJsonObject o = projectfile::soundToJson (base, used);
        edit::Sound back;
        check (projectfile::soundFromJson (o, used, back) && names (back) == names (base) && back.markers.size() == 3 && samples (back) == samples (base), "ecrit puis relu : identique");
    }

    section ("La forme d'onde");
    {
        const auto big = source (writeWav (tmp.path() + "/wave.wav", 100000, 2, 44100, [] (Frames i, int c) { return c == 0 ? (i / 50000 == 0 ? 0.2f : 0.8f) : 0.1f; }));
        edit::Sound s = edit::fromSource (big);
        auto far = audio::columns (s, 0, 1000, 120, nullptr);
        check (near (far[10].high[0], 0.2) && near (far[90].high[0], 0.8) && near (far[90].high[1], 0.1) && ! far[110].any, "de loin : les crêtes du fichier, rien apres la fin");
        audio::Reader r (s);
        auto close = audio::columns (s, 49990, 1, 20, &r);
        check (near (close[2].high[0], 0.2) && near (close[15].high[0], 0.8), "de pres : les echantillons");
        edit::gain (s, 0, 50000, 2);
        edit::reverse (s, 0, 100000);
        far = audio::columns (s, 0, 1000, 100, nullptr);
        check (near (far[10].high[0], 0.8) && near (far[90].high[0], 0.4), "volume et Reverse se voient");
        edit::silence (s, 0, 50000);
        check (near (audio::columns (s, 0, 1000, 100, nullptr)[10].high[0], 0), "Silence se voit");
    }

    section ("Les fichiers");
    for (const char* kind : { "mp3", "flac", "ogg" })
    {
        const QString copy = tmp.path() + "/tone." + kind;
        QFile::copy (sounds + "/tone." + kind, copy);
        const auto s = source (copy);
        float p = 0;
        if (s != nullptr) audio::peak (edit::fromSource (s), 5000, 30000, p, all);
        check (s != nullptr && ! s->cutShort && s->path != s->original && near (p, 0.5, 0.03) && near ((double) s->frames / s->rate, 1, 0.08), QString ("%1 ouvert, par un WAV de travail").arg (kind));
    }
    {
        std::shared_ptr<edit::Source> none;
        QFile bad (tmp.path() + "/bad.wav");
        if (bad.open (QIODevice::WriteOnly)) bad.write ("not a sound");
        bad.close();
        check (! audio::open (bad.fileName().toStdString(), "", none, all).empty() && none == nullptr, "un faux fichier est refuse");
        edit::Sound s = whole;
        edit::remove (s, 4000, 6000);
        for (const audio::Format f : { audio::Format { false, 24 }, { false, 16 }, { false, 32 }, { true, 24 }, { true, 16 } })
        {
            const QString out = tmp.path() + QString ("/out%1%2").arg (f.bits).arg (f.aiff ? ".aiff" : ".wav");
            float p = 0;
            const auto e = audio::save (s, 0, s.length(), out.toStdString(), f, p, all);
            if (! e.empty()) std::printf ("       %s\n", e.c_str());
            const auto back = e.empty() ? source (out) : nullptr;
            double most = 1;
            if (back != nullptr && back->frames == 8000)
            {
                const auto a = samples (s), b = samples (edit::fromSource (back));
                most = 0;
                for (size_t i = 0; i < a.size(); ++i) most = std::max (most, (double) std::abs (a[i] - b[i]));
            }
            check (most < 1e-4, QString ("export %1 %2 bits, relu identique").arg (f.aiff ? "AIFF" : "WAV").arg (f.bits));
        }
        float p = 0;
        const QString stop = tmp.path() + "/stop.wav";
        check (audio::save (s, 0, s.length(), stop.toStdString(), {}, p, [] (double) { return false; }) == audio::kStopped
                   && ! QFile::exists (stop) && ! QFile::exists (stop + ".part"), "export arrete : rien ne reste");
        check (! audio::save (s, 0, s.length(), "/proc/nothing/x.wav", {}, p, all).empty(), "dossier interdit : une erreur, pas un silence");
    }

    section ("La fenetre : le critere du cahier des charges");
    const QString take = writeWav (tmp.path() + "/music/Rehearsal take 3.wav", 44100 * 60, 2, 44100, [] (Frames i, int c)
    {
        const double t = (double) i / 44100, beat = std::fmod (t * 2, 1.0);
        return (float) ((0.12 + 0.4 * std::exp (-beat * 5)) * std::sin (t * 2 * 3.14159265 * (c == 0 ? 110 : 165)) * (0.7 + 0.3 * std::sin (t / 3)));
    });
    const QByteArray before = hashOf (take);
    QString crashed;
    {
        EditorWindow w;
        QStringList asked;
        int answer = 0;
        w.ask = [&] (const QString& t, const QString&, const QStringList&) { asked << t; return answer; };
        w.resize (1280, 720);
        w.show();
        check (w.act.open->isEnabled() && ! w.act.cut->isEnabled() && ! w.act.play->isEnabled() && ! w.act.exportIt->isEnabled(), "vide : seulement Open");
        check (! w.banner->isVisibleTo (&w), "pas de copie de secours : pas de bandeau");
        w.grab().save (shots + "/empty.png");
        w.openFile (take);
        check (until ([&] { return w.hasSound(); }) && w.pages->currentIndex() == 1, "son ouvert");
        check (! w.unsaved() && ! w.act.cut->isEnabled() && w.act.normalize->isEnabled(), "rien a exporter encore ; Cut attend une selection");
        const Frames second = 44100, full = 60 * second;
        const int y = w.wave->height() / 2;
        const auto x = [&] (double s) { return QPoint ((int) std::lround (w.wave->xOf ((Frames) (s * 44100))), y); };
        QTest::mousePress (w.wave, Qt::LeftButton, {}, x (20));
        QTest::mouseMove (w.wave, x (25));
        QTest::mouseMove (w.wave, x (30));
        QTest::mouseRelease (w.wave, Qt::LeftButton, {}, x (30));
        check (w.wave->hasSelection() && std::abs (w.wave->selectionEnd() - w.wave->selectionStart() - 10 * second) < 2 * w.wave->framesPerPixel() && w.act.cut->isEnabled(), "glisser : 10 s selectionnees");
        pick (w, 20 * second, 30 * second);
        w.wave->zoom (0.4);
        w.togglePlay();
        QTest::qWait (120);
        w.stopPlaying();
        w.grab().save (shots + "/selection.png");
        w.act.del->trigger();
        check (w.sound().length() == 50 * second && w.unsaved() && ! w.wave->hasSelection() && w.wave->cursorAt() == 20 * second, "Delete : 10 s de moins, curseur au raccord");
        w.wave->showAll();
        pick (w, 45 * second, 50 * second);
        w.act.fadeOut->trigger();
        check (w.panel() == EditorWindow::fadeOut && near (w.seconds->value(), 5) && w.sound().pieces.back().ramps.empty(), "Fade Out : la longueur de la selection, rien d'applique encore");
        w.grab().save (shots + "/fade.png");
        QTest::keyClick (&w, Qt::Key_Return);
        check (w.panel() == EditorWindow::none && ! w.sound().pieces.back().ramps.empty(), "Entree : applique");
        const QString out = tmp.path() + "/music/Rehearsal take 3 - edited.wav";
        w.runExport = [&] (ExportDialog& d)
        {
            d.show();
            d.grab().save (shots + "/export.png");
            check (d.file() == out && d.chosen() == ExportDialog::wholeSound && d.format().bits == 24, "Export : nom propose, 24 bits, tout le son");
            d.kinds->button (1)->click();
            check (! d.qualities->button (2)->isEnabled() && d.file().endsWith (".aiff"), "AIFF : 32 bits grise");
            d.kinds->button (0)->click();
            d.name->setText ("Rehearsal take 3");
            d.accept();
            check (d.result() != QDialog::Accepted && ! d.problem->isHidden(), "ecraser l'original : refuse");
            d.name->setText ("Rehearsal take 3 - edited");
            d.accept();
            return d.result() == QDialog::Accepted;
        };
        w.exportSound();
        check (until ([&] { return ! w.unsaved(); }) && QFile::exists (out), "exporte");
        const auto back = source (out);
        check (back != nullptr && back->frames == 50 * second, "le WAV exporte dure 50 s");
        if (back != nullptr)
        {
            const auto l = samples (edit::fromSource (back));
            double jump = 0;
            for (size_t i = (size_t) (20 * second) - 300; i < (size_t) (20 * second) + 300; ++i) jump = std::max (jump, (double) std::abs (l[i + 1] - l[i]));
            check (jump < 0.03 && near (l.back(), 0, 1e-3), "sans clic au raccord, et la fin arrive a zero");
        }
        check (hashOf (take) == before, "l'original n'a pas change d'un octet");

        section ("Les gestes dans la fenetre");
        w.activateWindow();
        QTest::qWait (50);
        w.act.undo->trigger();
        w.act.undo->trigger();
        check (w.sound().length() == full && w.wave->selectionStart() == 20 * second && w.wave->selectionEnd() == 30 * second && ! w.act.undo->isEnabled(), "Undo deux fois : tout revient, la selection aussi");
        w.act.redo->trigger();
        check (w.sound().length() == 50 * second, "Redo");
        w.act.undo->trigger();
        w.act.copy->trigger();
        w.act.none->trigger();
        w.wave->setCursor (0);
        w.act.paste->trigger();
        check (w.sound().length() == 70 * second && w.wave->cursorAt() == 10 * second, "Copy, Paste au curseur");
        pick (w, 0, 10 * second);
        w.act.paste->trigger();
        check (w.sound().length() == 70 * second, "Paste sur une selection : la remplace");
        pick (w, 0, second);
        w.act.duplicate->trigger();
        check (w.sound().length() == 71 * second && w.wave->selectionStart() == second && w.wave->selectionEnd() == 2 * second, "Duplicate : la copie est selectionnee, on peut recommencer");
        w.act.none->trigger();
        w.wave->setCursor (40 * second);
        w.wave->setFocus();
        QTest::keyClick (w.wave, Qt::Key_S);
        check (edit::splits (w.sound()) == std::vector<Frames> { 40 * second } && w.sound().length() == 71 * second, "touche S : separe, sans rien enlever");
        w.wave->showAll();
        QTest::mouseDClick (w.wave, Qt::LeftButton, {}, x (50));
        check (w.wave->selectionStart() == 40 * second && w.wave->selectionEnd() == 71 * second, "double-clic : le morceau");
        w.act.normalize->trigger();
        check (until ([&] { return w.applyButton->isEnabled(); }) && w.measureText->text().contains ("Gain +"), "Normalize : mesure, puis propose un gain");
        QTest::qWait (50);
        w.grab().save (shots + "/normalize.png");
        const size_t pieces = w.sound().pieces.size();
        w.act.none->trigger();
        check (w.panel() == EditorWindow::none && w.sound().pieces.size() == pieces, "Echap : rien d'applique");
        w.act.normalize->trigger();
        until ([&] { return w.applyButton->isEnabled(); });
        w.act.apply->trigger();
        float p = 0;
        audio::peak (w.sound(), 40 * second, 71 * second, p, all);
        check (near (p, 0.8912509, 1e-3), "Apply : crete a -1 dB");
        w.act.fadeIn->trigger();
        w.seconds->setValue (3);
        w.act.normalize->trigger();
        check (w.panel() == EditorWindow::normalize, "passer d'un reglage a l'autre");
        w.act.all->trigger();
        w.act.del->trigger();
        check (w.sound().length() == 0 && ! w.act.exportIt->isEnabled() && w.act.undo->isEnabled(), "tout effacer : pas de plantage, Undo possible");
        w.grab();
        w.act.undo->trigger();
        check (w.sound().length() == 71 * second, "et tout revient");

        section ("La lecture");
        w.act.none->trigger();
        w.wave->setCursor (5 * second);
        QTest::keyClick (w.wave, Qt::Key_Space);
        QTest::qWait (300);
        const Frames heard = w.wave->cursorAt();
        check (w.player.playing() && heard > 5 * second && heard < 7 * second, "Espace : lit depuis le curseur");
        QTest::keyClick (w.wave, Qt::Key_Space);
        check (! w.player.playing() && w.wave->cursorAt() >= heard, "Espace : s'arrete, le curseur reste la");
        pick (w, 10 * second, 10 * second + 8820);
        w.wave->setCursor (10 * second);
        w.togglePlay();
        QTest::qWait (400);
        check (! w.player.playing() && w.wave->cursorAt() == 10 * second, "une selection : lue une fois, retour au debut");
        w.act.loop->trigger();
        w.togglePlay();
        QTest::qWait (500);
        check (w.player.playing() && w.wave->cursorAt() >= 10 * second && w.wave->cursorAt() < 10 * second + 8820, "Loop : tourne dans la selection");
        w.act.reverse->trigger();
        check (w.player.playing(), "modifier pendant la lecture ne l'arrete pas");
        w.stopPlaying();

        section ("Ne rien perdre");
        QTest::qWait (1200);
        crashed = w.rescue.folder();
        check (QFile::exists (crashed + "/rescue.json"), "la copie de secours est ecrite");
        answer = 3;
        asked.clear();
        w.close();
        check (w.isVisible() && asked.size() == 1, "fermer sans exporter : une question, Cancel garde tout");
        w.openFile (tmp.path() + "/slope.wav");
        check (asked.size() == 2 && w.sound().length() == 71 * second, "ouvrir un autre son : la meme question");
        // Un plantage : ce que l'appli laisse derriere elle
        QDir().mkpath (Rescue::root() + "/crash");
        QFile::copy (crashed + "/rescue.json", Rescue::root() + "/crash/rescue.json");
        answer = 2;
        w.close();
        check (until ([&] { return ! w.isVisible(); }), "Discard Edits : la fenetre se ferme");
    }
    check (! QDir (crashed).exists(), "fin normale : rien ne reste");
    {
        EditorWindow w;
        w.ask = [] (const QString&, const QString&, const QStringList& b) { return (int) b.indexOf ("Discard Edits"); };
        w.resize (1280, 720);
        w.show();
        check (w.banner->isVisibleTo (&w), "apres un plantage : le bandeau propose la copie");
        w.grab().save (shots + "/rescue.png");
        w.restore (Rescue::root() + "/crash");
        check (until ([&] { return w.hasSound(); }) && w.sound().length() == 71 * 44100 && w.unsaved(), "Restore : le montage revient, pas encore exporte");
        check (edit::splits (w.sound()).size() == 1, "avec ses separations");
        QTest::qWait (1200);
        check (! QFile::exists (Rescue::root() + "/crash/rescue.json") && QFile::exists (w.rescue.folder() + "/rescue.json"), "une seule copie : la nouvelle");
        const QString other = writeWav (tmp.path() + "/other.wav", 48000, 1, 48000, [] (Frames, int) { return 0.1f; });
        pick (w, 0, 1000);
        w.act.copy->trigger();
        w.openFile (other);
        until ([&] { return w.sound().length() == 48000; });
        w.act.paste->trigger();
        check (w.sound().length() == 48000, "coller un son d'une autre frequence : refuse, et dit");
        w.openFile (tmp.path() + "/bad.wav");
        until ([&] { return ! w.job.running(); });
        check (w.sound().length() == 48000 && w.pages->currentIndex() == 1, "un mauvais fichier : le son ouvert reste");
        w.close();
    }

    section ("AE2a dans la fenetre");
    const QString home = tmp.path() + "/projects";
    QDir().mkpath (home);
    const QString folder = home + "/Rehearsal June.fuzzy";
    {
        EditorWindow w;
        QStringList asked;
        w.ask = [&] (const QString& t, const QString&, const QStringList&) { asked << t; return 0; };
        QString typed;
        w.askName = [&] (const QString&, const QString&) { return typed; };
        w.askProject = [&] (const QString&) { return home + "/Rehearsal June"; };
        w.resize (1280, 720);
        w.show();
        w.openFile (take);
        until ([&] { return w.hasSound(); });
        w.activateWindow();
        const Frames second = 44100;
        for (int at : { 10, 25, 40 }) { w.wave->setCursor (at * second); QTest::keyClick (&w, Qt::Key_S); }
        check (edit::parts (w.sound()).size() == 4, "S trois fois : quatre parties");
        w.wave->setCursor (30 * second);
        QTest::keyClick (&w, Qt::Key_M);
        check (w.sound().markers.size() == 1 && w.sound().markers[0].name == "Marker 1" && w.sound().markers[0].at == 30 * second, "touche M : un repere au curseur");
        const auto x = [&] (double s) { return (int) std::lround (w.wave->xOf ((Frames) (s * 44100))); };
        const int band = 28 + 14, inWave = 200;
        QTest::mouseClick (w.wave, Qt::LeftButton, {}, { x (15), band });
        check (w.wave->selectionStart() == 10 * second && w.wave->selectionEnd() == 25 * second, "clic sur le nom : la partie est selectionnee");
        typed = "Night drive";
        QTest::mouseDClick (w.wave, Qt::LeftButton, {}, { x (15), band });
        check (edit::parts (w.sound())[1].name == "Night drive", "double-clic sur le nom : renommee");
        typed = QString();
        QTest::mouseDClick (w.wave, Qt::LeftButton, {}, { x (30), band });
        check (edit::parts (w.sound())[2].name.empty(), "nom annule : rien ne change");
        typed = "Good solo";
        QTest::mouseDClick (w.wave, Qt::LeftButton, {}, { x (30) + 12, w.wave->height() - 20 });
        check (w.sound().markers[0].name == "Good solo", "double-clic sur un repere : renomme");
        const auto drag = [&] (QPoint from, QPoint to)
        {
            QTest::mousePress (w.wave, Qt::LeftButton, {}, from);
            QTest::mouseMove (w.wave, (from + to) / 2);
            QTest::mouseMove (w.wave, to);
            QTest::mouseRelease (w.wave, Qt::LeftButton, {}, to);
        };
        drag ({ x (40), inWave }, { x (45), inWave });
        check (std::abs (edit::parts (w.sound())[3].a - 45 * second) < 2 * w.wave->framesPerPixel(), "glisser un trait");
        drag ({ x (30) + 10, w.wave->height() - 20 }, { x (35), w.wave->height() - 20 });
        check (std::abs (w.sound().markers[0].at - 35 * second) < 2 * w.wave->framesPerPixel(), "glisser un repere");
        QTest::mouseClick (w.wave, Qt::LeftButton, {}, { x (45), inWave });
        check (std::abs (w.wave->cursorAt() - 45 * second) < 2 * w.wave->framesPerPixel() && edit::parts (w.sound()).size() == 4, "simple clic sur un trait : le curseur seulement");
        QTest::mouseClick (w.wave, Qt::LeftButton, {}, { x (15), band });
        QTest::qWait (80);
        w.grab().save (shots + "/parts.png");

        // Un fichier par partie
        const QString out = tmp.path() + "/parts";
        QDir().mkpath (out);
        w.runExport = [&] (ExportDialog& d)
        {
            d.show();
            d.setFolder (out);
            d.what->button (ExportDialog::eachPart)->click();
            d.boxes[0]->setChecked (false);
            QTest::qWait (30);
            d.grab().save (shots + "/export_parts.png");
            check (d.targets().size() == 3 && d.targets()[0].file == out + "/Rehearsal take 3 - 02 Night drive.wav" && d.ok->text() == "Export 3 Files", "Each part : noms et numeros");
            d.accept();
            return d.result() == QDialog::Accepted;
        };
        w.exportSound();
        check (until ([&] { return ! w.job.running() && QDir (out).entryList (QDir::Files).size() == 3; }), "trois fichiers ecrits");
        const auto one = source (out + "/Rehearsal take 3 - 02 Night drive.wav");
        check (one != nullptr && one->frames == 15 * second && w.unsaved(), "la bonne duree ; le montage n'est pas compte comme a l'abri");
        asked.clear();
        w.runExport = [&] (ExportDialog& d) { d.setFolder (out); check (d.targets().size() == 1 && d.chosen() == ExportDialog::eachPart, "Export This Part : elle seule cochee"); d.accept(); return false; };
        w.exportWith (1, {});
        check (asked == QStringList { "Replace?" }, "un fichier deja la : question");

        // Le projet
        w.activateWindow();
        QTest::qWait (50);
        QTest::keyClick (&w, Qt::Key_S, Qt::ControlModifier);
        check (until ([&] { return ! w.unsaved(); }) && QFile::exists (folder + "/project.json") && w.project() == folder, "Cmd+S : projet enregistre");
        QFile f (folder + "/project.json");
        if (f.open (QIODevice::ReadOnly))
        {
            const QJsonObject o = QJsonDocument::fromJson (f.readAll()).object(), m = o["media"].toArray()[0].toObject();
            check (o["format"].toString() == "fuzzy-project" && m["path"].toString() == take && m["embedded"].toBool (true) == false
                       && m["sha256"].toString().toLatin1() == before.toHex() && (qint64) m["size"].toDouble() == QFileInfo (take).size(), "format commun, chemin et empreinte du son ; le son n'est pas copie");
        }
        check (QDir (folder).entryList (QDir::Files).size() == 1, "le projet est tout petit : un seul fichier");
        asked.clear();
        w.close();
        check (asked.isEmpty() && ! w.isVisible(), "ferme sans question : le projet est a l'abri (7a)");
    }
    {
        // Une autre appli a ajoute son bloc
        QFile f (folder + "/project.json");
        QJsonObject o;
        if (f.open (QIODevice::ReadOnly)) o = QJsonDocument::fromJson (f.readAll()).object();
        f.close();
        QJsonObject apps = o["apps"].toObject();
        apps["vjing"] = QJsonObject { { "banks", 3 } };
        o["apps"] = apps;
        QJsonArray media = o["media"].toArray();
        media.append (QJsonObject { { "id", "v1" }, { "kind", "video" }, { "path", "media/x.mp4" } });
        o["media"] = media;
        if (f.open (QIODevice::WriteOnly)) f.write (QJsonDocument (o).toJson());
        f.close();

        EditorWindow w;
        QStringList asked;
        int answer = 0;
        w.ask = [&] (const QString& t, const QString&, const QStringList&) { asked << t; return answer; };
        w.show();
        w.openFile (folder + "/project.json");
        check (until ([&] { return w.hasSound(); }) && edit::parts (w.sound()).size() == 4 && edit::parts (w.sound())[1].name == "Night drive" && w.sound().markers.size() == 1 && ! w.unsaved(), "projet rouvert : parties et repere");
        w.wave->setCursor (5 * 44100);
        w.act.split->trigger();
        check (w.unsaved(), "une modification");
        answer = 2;
        w.close();
        check (asked == QStringList { "Save the project?" } && w.isVisible(), "la fermer demande d'enregistrer");
        // Exporter ne suffit pas : c'est le projet qui compte
        w.startExport ({ { tmp.path() + "/all.wav", 0, w.sound().length() } }, {}, true);
        until ([&] { return ! w.job.running(); });
        check (w.unsaved(), "exporter ne remplace pas l'enregistrement du projet");
        answer = 0;
        w.close();
        check (until ([&] { return ! w.isVisible(); }), "Save : enregistre puis ferme");
        if (f.open (QIODevice::ReadOnly)) o = QJsonDocument::fromJson (f.readAll()).object();
        f.close();
        check (o["apps"].toObject()["vjing"].toObject()["banks"].toInt() == 3 && o["media"].toArray().size() == 2 && QFile::exists (folder + "/project.bak.json"), "le bloc de l'autre appli est garde, l'ancien fichier aussi");
    }
    {
        // Le son a bouge
        const QString away = tmp.path() + "/far/away";
        QDir().mkpath (away);
        QFile::rename (take, away + "/Rehearsal take 3.wav");
        EditorWindow w;
        QStringList asked;
        std::vector<int> answers { 2 };
        size_t n = 0;
        w.ask = [&] (const QString& t, const QString&, const QStringList&) { asked << t; return n < answers.size() ? answers[n++] : 2; };
        w.askSound = [&] (const QString&) { return away + "/Rehearsal take 3.wav"; };
        w.show();
        w.openFile (folder);
        check (asked == QStringList { "Where is the original sound?" } && ! w.hasSound(), "son introuvable : question ; Cancel n'ouvre rien");
        n = 0;
        answers = { 1, 0 };
        asked.clear();
        w.openFile (folder);
        check (until ([&] { return w.hasSound() && ! w.job.running(); }) && asked.size() == 2, "Try Again, puis Locate : ouvert");
        w.close();
        EditorWindow again;
        again.ask = [&] (const QString& t, const QString&, const QStringList&) { asked << t; return 2; };
        asked.clear();
        again.show();
        again.openFile (folder);
        check (until ([&] { return again.hasSound(); }) && asked.isEmpty(), "la fois d'apres : trouve tout seul");
        QDir().mkpath (home + "/Sounds");
        again.close();
        QFile::rename (away + "/Rehearsal take 3.wav", home + "/Sounds/Rehearsal take 3.wav");
        EditorWindow near_;
        near_.ask = again.ask;
        near_.show();
        near_.openFile (folder);
        check (until ([&] { return near_.hasSound(); }) && asked.isEmpty(), "range dans un dossier voisin : trouve sans question");
        until ([&] { return ! near_.job.running(); });

        // DAW Pulses
        const QString daw = home + "/Song.fuzzy";
        QDir().mkpath (daw);
        QFile d (daw + "/project.json");
        if (d.open (QIODevice::WriteOnly)) d.write ("{ \"format\": \"fuzzy-proto\", \"version\": 3 }");
        d.close();
        const QByteArray song = hashOf (daw + "/project.json");
        near_.openFile (daw);
        check (! near_.job.running() && near_.project() == folder, "un projet de DAW Pulses : refuse, le son ouvert reste");
        near_.askProject = [&] (const QString&) { return daw; };
        near_.saveProjectAs();
        check (hashOf (daw + "/project.json") == song && near_.project() == folder, "et jamais ecrase par Save As");

        // Un plantage dans un projet
        near_.wave->setCursor (3 * 44100);
        near_.act.split->trigger();
        QTest::qWait (1200);
        QDir().mkpath (Rescue::root() + "/crash2");
        QFile::copy (near_.rescue.folder() + "/rescue.json", Rescue::root() + "/crash2/rescue.json");
        near_.ask = [] (const QString&, const QString&, const QStringList&) { return 1; };
        near_.close();
        EditorWindow back;
        back.show();
        back.restore (Rescue::root() + "/crash2");
        check (until ([&] { return back.hasSound(); }) && back.project() == folder && back.unsaved() && edit::parts (back.sound()).size() == 6, "copie de secours : retrouve aussi son projet");
        back.ask = near_.ask;
        back.close();
        QFile::rename (home + "/Sounds/Rehearsal take 3.wav", take);
    }
    check (QDir (Rescue::root()).entryList (QDir::Dirs | QDir::NoDotAndDotDot).isEmpty(), "a la fin, le dossier de secours est vide");
    check (hashOf (take) == before, "apres tout cela, l'original est intact");

    std::printf ("\n%s (%d verifications, %d echecs)\n", failures == 0 ? "Tous les tests OK" : "DES TESTS ECHOUENT", checks, failures);
    return failures == 0 ? 0 : 1;
}
