// Fuzzy Quick Audio Editor — AE1 : le montage echantillon par echantillon, les fichiers, la fenetre, la copie de secours.
// Sans carte son, sans toucher aux vrais reglages. Licence : GPLv3.
#include "alignment.h"
#include "audio_dialog.h"
#include "desk.h"
#include "editor_window.h"
#include "export_dialog.h"
#include "style.h"

#include <QAction>
#include <QActionGroup>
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
#include <QMimeData>
#include <QComboBox>
#include <QProgressBar>
#include <QSlider>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QMenu>
#include <QTimer>
#include <set>
#include <QTest>
#include <QCheckBox>
#include <QListWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QTableWidget>

#include <cstdio>
#include <cstring>

using edit::Frames;
// Une seule piste, comme avant les pistes
namespace projectfile
{
QJsonObject soundToJson (const edit::Sound& s, std::vector<edit::SourcePtr>& used) { return songToJson (edit::single (s), used); }
bool soundFromJson (const QJsonObject& o, const std::vector<edit::SourcePtr>& used, edit::Sound& s)
{
    edit::Song g;
    if (! songFromJson (o, used, g) || g.mixing) return false;
    s = g.tracks.front().sound;
    return true;
}
}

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

void fakePlugins();                                   // fake_plugins.cpp

int main (int argc, char** argv)
{
    QTemporaryDir tmp;
    qputenv ("HOME", tmp.path().toUtf8());
    qputenv ("XDG_CONFIG_HOME", (tmp.path() + "/config").toUtf8());
    qputenv ("XDG_DATA_HOME", (tmp.path() + "/data").toUtf8());
    QStandardPaths::setTestModeEnabled (true);
    qputenv ("FUZZY_THEME_FILE", (tmp.path() + "/shared/theme.json").toUtf8());                 // jamais le vrai fichier du Hub
    QSettings::setDefaultFormat (QSettings::IniFormat);              // sur un Mac aussi : jamais ses vrais reglages
    QSettings::setPath (QSettings::IniFormat, QSettings::UserScope, tmp.path() + "/config");
    QApplication app (argc, argv);
    QApplication::setOrganizationName ("Fuzzy Turtle Software");
    QApplication::setApplicationName ("Fuzzy Quick Audio Editor test");
    audio::Player::silentForTests = true;
    const QString shots = qEnvironmentVariable ("SHOT_DIR", tmp.path()), sounds = QFileInfo (__FILE__).absolutePath() + "/sounds";
    QDir().mkpath (shots);
    QDir (Rescue::root()).removeRecursively();
    QSettings().setValue ("mouseMode", "select");     // les anciens controles de souris sont ceux du mode Select ; Move a les siens (AE5a)
    qputenv ("FUZZY_DAW_PLUGINS", "/nowhere/plugins.xml");              // jamais la vraie liste de cet ordinateur
    QSettings().setValue ("theme", qEnvironmentVariable ("SHOT_THEME", "dark"));                // SHOT_THEME=light : toutes les captures en clair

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
        for (const audio::Format f : { audio::Format { audio::wav, 24 }, { audio::wav, 16 }, { audio::wav, 32 }, { audio::aiff, 24 }, { audio::aiff, 16 } })
        {
            const QString out = tmp.path() + QString ("/out%1%2").arg (f.bits).arg (audio::extensionOf (f.kind));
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
            check (most < 1e-4, QString ("export %1 %2 bits, relu identique").arg (audio::extensionOf (f.kind)).arg (f.bits));
        }
        float p = 0;
        const QString stop = tmp.path() + "/stop.wav";
        check (audio::save (s, 0, s.length(), stop.toStdString(), {}, p, [] (double) { return false; }) == audio::kStopped
                   && ! QFile::exists (stop) && ! QFile::exists (stop + ".part"), "export arrete : rien ne reste");
        check (! audio::save (s, 0, s.length(), "/proc/nothing/x.wav", {}, p, all).empty(), "dossier interdit : une erreur, pas un silence");
    }

    section ("AE2b : volume, pan, canaux");
    {
        const auto st = source (writeWav (tmp.path() + "/sides.wav", 10000, 2, 10000, [] (Frames, int c) { return c == 0 ? 0.4f : 0.2f; }));
        const edit::Sound base = edit::fromSource (st);
        const auto both = [] (const edit::Sound& s, size_t i) { return std::pair { samples (s)[i], samples (s, 1)[i] }; };
        edit::Sound s = base;
        edit::volume (s, 2000, 4000, 2, 0);
        check (near (both (s, 3000).first, 0.8) && near (both (s, 1000).first, 0.4) && near (both (s, 3000).second, 0.4), "Gain : seulement la selection");
        s = base;
        edit::volume (s, 0, 10000, 1, -1);
        check (near (both (s, 3000).first, 0.4) && near (both (s, 3000).second, 0), "Pan tout a gauche : la gauche intacte, la droite muette");
        s = base;
        edit::volume (s, 0, 10000, 1, 0.5);
        check (near (both (s, 3000).first, 0.4 * std::cos (3.14159265 / 4), 1e-3) && near (both (s, 3000).second, 0.2), "Pan a moitie a droite");
        const auto col = audio::columns (s, 0, 1000, 5, nullptr);
        check (near (col[3].high[0], 0.4 * std::cos (3.14159265 / 4), 1e-3) && near (col[3].high[1], 0.2), "la forme d'onde le montre");
        s = base;
        edit::toMono (s, edit::kMono);
        check (s.channels == 1 && near (both (s, 3000).first, 0.3) && near (audio::columns (s, 0, 1000, 5, nullptr)[3].high[0], 0.3), "Mix to Mono");
        edit::toStereo (s);
        check (s.channels == 2 && near (both (s, 3000).first, 0.3) && near (both (s, 3000).second, 0.3), "Mono to Stereo : le son reste le meme");
        s = base;
        edit::toMono (s, edit::kRight);
        check (near (both (s, 3000).first, 0.2) && near (both (s, 3000).second, 0.2), "Keep Right Only");
        s = base;
        edit::mixAll (s.pieces, edit::kSwap);
        check (near (both (s, 3000).first, 0.2) && near (both (s, 3000).second, 0.4), "Swap");
        edit::volume (s, 0, 10000, 1, -1);
        check (near (both (s, 3000).first, 0.2) && near (both (s, 3000).second, 0), "Pan apres Swap : dans le bon ordre");
        std::vector<edit::SourcePtr> used;
        edit::Sound back;
        check (projectfile::soundFromJson (projectfile::soundToJson (s, used), used, back) && samples (back) == samples (s) && samples (back, 1) == samples (s, 1), "garde dans le projet");
    }

    section ("AE2b : LUFS et changement de frequence");
    {
        // Norme : un sinus de 997 Hz a -23 dBFS des deux cotes fait -23 LUFS
        const auto sine = [&] (int rate, int channels, double db, double seconds) { return source (writeWav (tmp.path() + QString ("/sine%1_%2_%3.wav").arg (rate).arg (channels).arg (-db), (Frames) (rate * seconds), channels, rate,
            [=] (Frames i, int) { return (float) (std::pow (10, db / 20) * std::sin (2 * 3.14159265358979 * 997 * (double) i / rate)); })); };
        audio::Level v;
        for (int rate : { 44100, 48000, 96000 })
        {
            const auto t = sine (rate, 2, -23, 5);
            audio::measure (edit::fromSource (t), 0, t->frames, v, all);
            check (near (v.lufs, -23, 0.05), QString ("-23 dBFS a %1 Hz : %2 LUFS").arg (rate).arg (v.lufs, 0, 'f', 2));
        }
        const auto mono = sine (44100, 1, -23, 5);
        audio::measure (edit::fromSource (mono), 0, mono->frames, v, all);
        check (near (v.lufs, -23, 0.05), "mono : compte comme joue des deux cotes");
        edit::Sound gap = edit::fromSource (sine (44100, 2, -23, 5));
        edit::Piece quiet;
        quiet.length = 44100 * 20;
        edit::insert (gap, gap.length(), { quiet });
        audio::measure (gap, 0, gap.length(), v, all);
        check (near (v.lufs, -23, 0.3), "un long silence ne fausse pas la mesure");
        audio::measure (edit::fromSource (mono), 0, 4410, v, all);
        check (v.lufs > -30 && v.lufs < -15, "un dixieme de seconde : mesure quand meme");

        for (const auto& [from, to] : { std::pair { 48000, 44100 }, { 44100, 48000 }, { 96000, 44100 } })
        {
            const auto t = sine (from, 2, -6, 2);
            std::shared_ptr<edit::Source> c;
            const auto e = audio::open (t->original, (tmp.path() + "/conv.wav").toStdString(), c, all, to);
            double worst = 1;
            if (e.empty() && c != nullptr)
            {
                const auto l = samples (edit::fromSource (c));
                worst = 0;
                for (size_t i = 2000; i + 2000 < l.size(); ++i) worst = std::max (worst, std::abs (l[i] - std::pow (10, -0.3) * std::sin (2 * 3.14159265358979 * 997 * (double) i / to)));
            }
            check (c != nullptr && c->frames == to * 2 && near (c->nativeRate, from) && worst < 2e-4, QString ("%1 vers %2 Hz : exact a %3 pres").arg (from).arg (to).arg (worst));
        }
        // Au-dessus de la limite : doit disparaitre, pas se replier
        const auto high = source (writeWav (tmp.path() + "/high.wav", 96000, 1, 96000, [] (Frames i, int) { return (float) (0.5 * std::sin (2 * 3.14159265358979 * 30000 * (double) i / 96000)); }));
        std::shared_ptr<edit::Source> c;
        audio::convert (*high, 44100, (tmp.path() + "/high.work.wav").toStdString(), c, all);
        float p = 1;
        if (c != nullptr) audio::peak (edit::fromSource (c), 2000, 42000, p, all);
        check (p < 1e-3, "30 kHz vers 44,1 kHz : pas de sifflement ajoute");
    }

    section ("AE2b : MP3, FLAC, OGG et tags");
    {
        const auto song = source (writeWav (tmp.path() + "/song.wav", 44100 * 3, 2, 44100, [] (Frames i, int c) { return (float) (0.5 * std::sin (2 * 3.14159265358979 * (c == 0 ? 440 : 660) * (double) i / 44100)); }));
        const edit::Sound s = edit::fromSource (song);
        const auto bytes = [] (const QString& f) { QFile x (f); return x.open (QIODevice::ReadOnly) ? x.readAll() : QByteArray(); };
        for (const audio::Kind k : { audio::flac, audio::mp3, audio::ogg })
            for (bool words : { true, false })
            {
                audio::Format f;
                f.kind = k;
                if (words) f.tags = { "Été électrique", "Mundi", "", 2 };
                const QString out = shots + QString ("/tag_%1").arg (words) + audio::extensionOf (k);
                float p = 0;
                const auto e = audio::save (s, 0, s.length(), out.toStdString(), f, p, all);
                const auto back = e.empty() ? source (out) : nullptr;
                float level = 0;
                if (back != nullptr) audio::peak (edit::fromSource (back), 20000, 100000, level, all);
                check (back != nullptr && near (level, 0.5, 0.03) && near ((double) back->frames, 44100 * 3, 3000), QString ("%1%2 : ecrit et relu").arg (audio::extensionOf (k), words ? " avec tags" : " sans tag") + (e.empty() ? QString() : " " + QString::fromStdString (e)));
                const QByteArray b = bytes (out).left (4000) + bytes (out).right (4000);
                if (words) check (k == audio::mp3 ? b.startsWith ("ID3") && b.contains ("TIT2") && b.contains ("TPE1") && b.contains ("TRCK") && ! b.contains ("TALB")
                                                  : b.toUpper().contains ("TITLE=") && b.contains ("Été électrique") && b.toUpper().contains ("TRACKNUMBER=2") && ! b.toUpper().contains ("ALBUM="), "les champs remplis, pas les vides");
                else check (! b.contains ("ID3") && ! b.toUpper().contains ("TITLE="), "rien de rempli : rien d'ecrit");
            }
        for (int rate : { 96000, 22050 })
        {
            const auto odd = source (writeWav (tmp.path() + "/odd.wav", rate, 1, rate, [=] (Frames i, int) { return (float) (0.5 * std::sin (2 * 3.14159265358979 * 440 * (double) i / rate)); }));
            float p = 0;
            const QString out = tmp.path() + "/odd.mp3";
            const auto e = audio::save (edit::fromSource (odd), 0, odd->frames, out.toStdString(), { audio::mp3, 24, 320, {} }, p, all);
            const auto back = e.empty() ? source (out) : nullptr;
            check (back != nullptr && near ((double) back->frames / back->rate, 1, 0.12), QString ("MP3 depuis %1 Hz, mono").arg (rate));
        }
        float p = 0;
        const QString stop = tmp.path() + "/stop.mp3";
        check (audio::save (s, 0, s.length(), stop.toStdString(), { audio::mp3, 24, 320, {} }, p, [] (double x) { return x < 0.3; }) == audio::kStopped && ! QFile::exists (stop) && ! QFile::exists (stop + ".part"), "MP3 arrete : rien ne reste");
    }

    section ("AE2b : inserer un son");
    {
        const auto names = [] (const edit::Sound& s) { QStringList t; for (const auto& p : edit::parts (s)) t << QString::fromStdString (p.name) + ":" + QString::number (p.b - p.a); return t.join (' '); };
        edit::Sound s = whole;
        edit::split (s, 4000);
        edit::rename (s, 0, "Intro");
        edit::rename (s, 4000, "Red dust");
        const edit::Sound base = s;
        const edit::Pieces voice = edit::part (whole.pieces, 0, 500);
        edit::insertPart (s, 6000, voice, "Voice");
        check (names (s) == "Intro:4000 Red dust:2000 Voice:500 Red dust 2:4000", "au milieu : la suite devient « Red dust 2 » (6a)");
        edit::insertPart (s, 7500, voice, "Voice");
        check (names (s) == "Intro:4000 Red dust:2000 Voice:500 Red dust 2:1000 Voice:500 Red dust 3:3000", "encore : « Red dust 3 »");
        s = base;
        edit::insertPart (s, 4000, voice, "Voice");
        check (names (s) == "Intro:4000 Voice:500 Red dust:6000", "sur une separation : rien n'est coupe");
        s = base;
        edit::insertPart (s, 0, voice, "Voice");
        check (names (s) == "Voice:500 Intro:4000 Red dust:6000", "au debut");
        s = base;
        edit::insertPart (s, 10000, voice, "Voice");
        check (names (s) == "Intro:4000 Red dust:6000 Voice:500", "a la fin");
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
        check (until ([&] { return w.applyButton->isEnabled(); }) && w.measureText->text().contains (">+"), "Normalize : mesure, puis propose un gain");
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
        check (until ([&] { return ! w.job.running() && w.sound().length() == 48000 + 1088; }) && w.sound().channels == 2, "coller un son d'une autre frequence : converti ; stereo dans un mono : le montage devient stereo (7a)");
        w.act.undo->trigger();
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
    section ("AE2b dans la fenetre");
    {
        EditorWindow w;
        w.ask = [] (const QString&, const QString&, const QStringList& b) { return std::max (0, (int) b.indexOf ("Discard Edits")); };
        w.resize (1280, 720);
        w.show();
        w.openFile (take);
        until ([&] { return w.hasSound(); });
        const Frames second = 44100;
        pick (w, 10 * second, 25 * second);
        w.act.volume->trigger();
        check (until ([&] { return ! w.job.running(); }) && ! w.applyButton->isEnabled() && w.afterText->text().contains ("Peak after"), "Volume : rien a appliquer tant que rien n'est change");
        w.gain->setValue (3);
        w.pan->setValue (-20);
        QTest::qWait (50);
        check (w.applyButton->isEnabled() && w.panText->text() == "20 L" && w.afterText->text().contains ("-"), "Gain et Pan : crete annoncee");
        w.grab().save (shots + "/volume.png");
        w.gain->setValue (20);
        check (w.afterText->text().contains ("too loud"), "trop fort : prevenu avant Apply");
        QTest::mouseDClick (w.pan, Qt::LeftButton);
        check (w.pan->value() == 0, "double-clic sur Pan : au centre");
        w.gain->setValue (3);
        w.applyPanel();
        check (w.panel() == EditorWindow::none && near (w.sound().pieces[1].gain, std::pow (10, 0.15), 1e-6), "Apply");
        check (w.act.mono->isEnabled() && ! w.act.stereo->isEnabled(), "Channels : « Mono to Stereo » grise sur un son stereo");
        w.act.mono->trigger();
        check (w.sound().channels == 1 && ! w.act.mono->isEnabled() && w.act.stereo->isEnabled() && w.details->text().contains ("Mono"), "Mix to Mono");
        w.act.undo->trigger();
        check (w.sound().channels == 2, "Undo : de nouveau stereo");
        w.act.none->trigger();
        w.act.normalize->trigger();
        w.ways->button (1)->click();
        check (until ([&] { return w.applyButton->isEnabled(); }) && w.lufs->isVisibleTo (&w) && ! w.decibels->isVisibleTo (&w), "Normalize : Loudness");
        w.lufs->setValue (-6);
        QTest::qWait (50);
        w.grab().save (shots + "/loudness.png");
        check (w.measureText->text().contains ("Stops at"), "les cretes arretent le gain, et c'est dit (3a)");
        w.applyPanel();
        audio::Level v;
        audio::measure (w.sound(), 0, w.sound().length(), v, all);
        check (near (v.peak(), 0.8912509, 2e-3), "crete a -1 dB, pas plus");
        w.act.normalize->trigger();
        until ([&] { return w.applyButton->isEnabled(); });
        w.lufs->setValue (-20);
        w.applyPanel();
        audio::measure (w.sound(), 0, w.sound().length(), v, all);
        check (near (v.lufs, -20, 0.1), "Loudness a -20 LUFS : atteint");
        check (QSettings().value ("normalizeWay").toInt() == 1, "le dernier choix est retenu");

        // Deposer un fichier a 48 kHz, mono, sur l'onde
        const QString voice = writeWav (tmp.path() + "/Voice intro.wav", 96000, 1, 48000, [] (Frames, int) { return 0.1f; });
        QMimeData mime;
        mime.setUrls ({ QUrl::fromLocalFile (voice) });
        const QPoint where = w.wave->mapTo (&w, QPoint ((int) w.wave->xOf (30 * second), 200));
        QDragEnterEvent enter (where, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (&w, &enter);
        QDragMoveEvent move (where, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (&w, &move);
        w.grab().save (shots + "/drop.png");
        check (std::abs (w.wave->dropAt() - 30 * second) < 2 * w.wave->framesPerPixel(), "au-dessus de l'onde : le trait suit la souris");
        QDropEvent drop (where, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent (&w, &drop);
        const Frames was = w.sound().length();
        check (until ([&] { return ! w.job.running() && w.sound().length() == was + 2 * second; }) && edit::parts (w.sound()).size() == 3 && edit::parts (w.sound())[1].name == "Voice intro" && w.wave->dropAt() < 0, "depose : converti, insere, une partie a son nom");
        const QString p = home + "/Mixed.fuzzy";
        w.askProject = [&] (const QString&) { return p; };
        w.saveProject();
        until ([&] { return ! w.unsaved(); });
        const auto l = samples (w.sound());
        EditorWindow again;
        again.show();
        again.openFile (p);
        check (until ([&] { return again.hasSound(); }) && samples (again.sound()) == l && again.sound().channels == 2, "projet rouvert : le son converti est refait a l'identique");
        again.close();

        // Tags
        QString mp3;
        w.act.none->trigger();
        const QString out = tmp.path() + "/tags";
        QDir().mkpath (out);
        w.runExport = [&] (ExportDialog& d)
        {
            d.show();
            d.setFolder (out);
            check (! d.tagBox->isVisibleTo (&d) && d.format().kind == audio::wav, "WAV : pas de tags");
            d.kinds->button (audio::mp3)->click();
            check (d.tagBox->isVisibleTo (&d) && d.file().endsWith (".mp3") && d.format().kbps == 320 && d.title->text() == "Mixed" && d.artist->text().isEmpty(), "MP3 : 320, titre propose");
            QTest::qWait (30);
            d.grab().save (shots + "/export_mp3.png");
            d.title->clear();
            d.accept();
            check (d.result() == QDialog::Accepted, "tous les tags vides : l'export part quand meme");
            mp3 = d.file();
            return true;
        };
        w.exportSound();
        check (until ([&] { return ! w.job.running() && QFile::exists (mp3); }), "MP3 exporte");
        w.runExport = [&] (ExportDialog& d)
        {
            d.show();
            d.kinds->button (audio::flac)->click();
            d.what->button (ExportDialog::eachPart)->click();
            d.artist->setText ("Mundi Ruptor");
            check (d.targets().size() == 3 && d.targets()[1].track == 2 && d.targets()[1].title == "Voice intro" && ! d.title->isVisibleTo (&d), "Each part : titre et numero de piste de chaque partie (8a)");
            QTest::qWait (30);
            d.grab().save (shots + "/export_parts_tags.png");
            d.accept();
            return true;
        };
        w.exportSound();
        const QString flac = out + "/Mixed - 02 Voice intro.flac";
        check (until ([&] { return ! w.job.running() && QDir (out).entryList ({ "*.flac" }).size() == 3; }), "trois FLAC");
        QFile x (flac);
        const QByteArray b = x.open (QIODevice::ReadOnly) ? x.read (3000) : QByteArray();
        check (b.contains ("TITLE=Voice intro") && b.contains ("ARTIST=Mundi Ruptor") && b.contains ("TRACKNUMBER=2") && QSettings().value ("tagArtist").toString() == "Mundi Ruptor", "les bons tags ; l'artiste est retenu");
        w.close();
    }
    section ("Enregistrer (AE4a)");
    {
        const QString music = QStandardPaths::writableLocation (QStandardPaths::MusicLocation) + "/Fuzzy Recordings";
        check (music.startsWith (tmp.path()), "les prises du test vont dans un dossier de test");
        {
            audio::Player p;
            AudioDialog d (p, nullptr);
            d.show();
            check (d.output->count() == 2 && d.pair->count() == 2 && d.input->count() == 2 && d.channel->count() == 4, "reglages : appareils, paires 1-2 et 3-4, entrees 1 a 4");
            check (! p.listening() && ! d.check->isChecked(), "l'entree reste fermee tant qu'on ne demande rien");
            d.pair->setCurrentIndex (1);
            emit d.pair->activated (1);
            check (p.outputFirst() == 2, "sortie 3-4");
            d.channel->setCurrentIndex (2);
            emit d.channel->activated (2);
            check (p.input().first == 2 && p.input().channels == 1, "entree 3, mono");
            d.wide->button (1)->click();
            check (d.channel->count() == 2 && p.input().channels == 2 && p.input().first == 2, "Stereo : la paire 3-4");
            d.check->click();
            QTest::qWait (200);
            check (p.listening() && d.level->value() > 400, "Check Input : le niveau bouge");
            d.grab().save (shots + "/audio_settings.png");
            audio::Player q;
            AudioDialog::load (q);
            check (q.outputFirst() == 2 && q.input().first == 2 && q.input().channels == 2, "les choix sont retenus");
            d.wide->button (0)->click();
            d.channel->setCurrentIndex (0);
            emit d.channel->activated (0);
            d.pair->setCurrentIndex (0);
            emit d.pair->activated (0);
            d.close();
        }
        EditorWindow w;
        w.show();
        w.activateWindow();
        QTest::qWait (80);
        w.grab().save (shots + "/record_empty.png");
        QTest::keyClick (&w, Qt::Key_R);
        check (w.recording(), "R : l'enregistrement part, sans rien d'ouvert");
        QTest::qWait (700);
        w.grab().save (shots + "/record_first.png");
        check (! w.act.save->isEnabled() && ! w.act.undo->isEnabled() && w.act.play->isEnabled(), "pendant la prise : le reste est grise, Play l'arrete");
        QTest::keyClick (&w, Qt::Key_Space);
        check (! w.recording() && until ([&] { return w.hasSound() && ! w.job.running(); }), "Espace : la prise s'ouvre");
        check (w.hasSound() && edit::parts (w.sound()).front().name == "Take 1" && near (w.sound().length() / 48000.0, 0.75, 0.3) && w.sound().channels == 1, "elle s'appelle Take 1, mono, bonne duree");
        check (w.unsaved(), "elle compte comme non enregistree");
        check (QDir (music).entryList ({ "Take 1*.wav" }).size() == 1, "son fichier est dans Musique/Fuzzy Recordings");
        const Frames one = w.sound().length();

        // au milieu
        w.wave->setCursor (one / 2);
        w.toggleRecord();
        QTest::qWait (400);
        w.grab().save (shots + "/record_middle.png");
        w.toggleRecord();
        check (until ([&] { return ! w.job.running() && w.sound().length() > one; }), "deuxieme prise");
        const auto got = edit::parts (w.sound());
        check (got.size() == 3 && got[1].name == "Take 2" && got[1].a == one / 2 && w.wave->cursorAt() == got[1].b, "Take 2 est au curseur, la suite est poussee, le curseur est a la fin");
        w.act.undo->trigger();
        check (w.sound().length() == one, "Undo retire la prise");
        check (QDir (music).entryList ({ "*.wav" }).size() == 2, "mais son fichier reste");
        w.act.redo->trigger();

        // un appui par erreur
        const int files = (int) QDir (music).entryList ({ "*.wav" }).size();
        const Frames now = w.sound().length();
        w.toggleRecord();
        w.toggleRecord();
        QTest::qWait (50);
        check (w.sound().length() == now && QDir (music).entryList ({ "*.wav" }).size() == files, "une prise vide ne laisse rien");

        // projet : les prises sont copiees dedans
        const QString p = tmp.path() + "/Takes.fuzzy";
        w.askProject = [&] (const QString&) { return p; };
        const auto l = samples (w.sound());
        w.saveProject();
        check (until ([&] { return ! w.unsaved() && ! w.job.running(); }) && QDir (p + "/media/audio").entryList ({ "*.wav" }).size() == 2, "projet : les deux prises sont dedans");
        w.wave->setCursor (0);
        w.toggleRecord();
        QTest::qWait (300);
        w.close();
        check (w.isVisible() && ! w.recording() && until ([&] { return ! w.job.running() && w.unsaved(); }), "fermer pendant une prise : elle est finie et gardee, la fenetre reste");
        check (QDir (p + "/media/audio").entryList ({ "*.wav" }).size() == 3, "avec un projet, la prise va dans le projet");
        w.act.undo->trigger();
        QDir (music).removeRecursively();
        {
            EditorWindow again;
            again.show();
            again.openFile (p);
            check (until ([&] { return again.hasSound(); }) && samples (again.sound()) == l, "projet rouvert sans le dossier Musique : le son est la");
            again.close();
        }
        // un son a une autre frequence : la prise est convertie
        EditorWindow v;
        v.show();
        v.openFile (writeWav (tmp.path() + "/low.wav", 44100, 2, 44100, [] (Frames, int) { return 0.1f; }));
        until ([&] { return v.hasSound(); });
        v.wave->setCursor (44100);
        v.toggleRecord();
        QTest::qWait (500);
        v.toggleRecord();
        until ([&] { return ! v.job.running() && v.sound().length() > 44100; });
        QDir d (music);
        const double seconds = (d.entryInfoList ({ "low - Take 1*.wav" }).value (0).size() - 80) / 3.0 / 48000;
        check (near ((v.sound().length() - 44100) / 44100.0, seconds, 0.01) && near (v.sound().rate, 44100), QString ("montage a 44,1 kHz, carte a 48 : meme duree (%1 s)").arg (seconds));
        w.act.redo->trigger();
        w.ask = v.ask = [] (const QString&, const QString&, const QStringList& b) { return (int) b.indexOf ("Discard Edits"); };
        v.close();
        w.close();

        QSettings().setValue ("takeRunning", p + "/project.json");
        EditorWindow after;
        after.show();
        QTest::qWait (120);
        check (after.messageNow().contains ("The take is kept"), "apres un plantage pendant une prise : l'appli dit ou elle est");
        after.close();
    }
    section ("Les pistes, calculs (AE4b1)");
    {
        const auto level = [&] (const QString& n, float v, Frames frames, int channels = 1) { return source (writeWav (tmp.path() + "/" + n + ".wav", frames, channels, 1000, [v] (Frames, int) { return v; })); };
        const auto a = level ("a", 0.5f, 10000), b = level ("b", 0.25f, 4000);
        edit::Song s = edit::single (edit::fromSource (a));
        edit::mark (s.tracks[0].sound, 7000, "M");
        const int two = edit::addTrack (s, "Guitar", "Voice");
        check (two == 1 && s.mixing && s.tracks[0].name == "Voice" && s.markers().size() == 1 && s.tracks[0].sound.markers.empty() && s.tracks[0].color != s.tracks[1].color, "+ Track : la premiere prend le nom du son, les reperes sont communs");
        edit::Pieces take = edit::fromSource (b).pieces;
        take.front().label = "Take 1";
        edit::cover (s.tracks[1].sound, 3000, take);
        const auto shape = [] (const edit::Sound& x) { QString t; for (const auto& c : edit::clips (x)) t += QString ("%1%2-%3 ").arg (c.empty ? "_" : QString::fromStdString (c.part.name) + ":").arg (c.part.a).arg (c.part.b); return t.trimmed(); };
        check (shape (s.tracks[1].sound) == "_0-3000 Take 1:3000-7000", "un son pose a 3 s : un vide avant lui (" + shape (s.tracks[1].sound) + ")");
        edit::remove (s, 1, false, 4000, 5000);
        check (shape (s.tracks[1].sound) == "_0-3000 Take 1:3000-4000 _4000-5000 Take 1:5000-7000", "Delete laisse un vide, rien ne bouge (6a) : " + shape (s.tracks[1].sound));
        check (s.markers()[0].at == 7000 && s.length() == 10000, "ni les reperes, ni la duree");
        {
            const auto l = samples (s.tracks[1].sound);
            check (near (l[3500], 0.25) && near (l[4500], 0) && near (l[5500], 0.25) && near (l[2999], 0), "le son est a sa place");
        }
        edit::Song every = s;
        edit::remove (every, 0, true, 3500, 4500);
        check (shape (every.tracks[1].sound) == "_0-3000 Take 1:3000-3500 _3500-4000 Take 1:4000-6000" && every.length() == 9000 && every.markers()[0].at == 6000, "All Tracks : tout se rapproche, reperes compris : " + shape (every.tracks[1].sound));
        edit::Song mid = s;
        edit::remove (mid, 0, true, 5500, 6000);
        check (edit::parts (mid.tracks[0].sound).size() == 1 && mid.tracks[0].sound.length() == 9500, "All Tracks : couper au milieu d'un son ne le separe pas");
        edit::Song c = s;
        edit::cover (c.tracks[1].sound, 3500, take);
        check (shape (c.tracks[1].sound) == "Take 1" || shape (c.tracks[1].sound) == "_0-3000 Take 1:3000-3500 Take 1:3500-7500", "poser recouvre ce qui est dessous (7a) : " + shape (c.tracks[1].sound));
        edit::Song d = s;
        edit::remove (d, 1, false, 0, 20000);
        check (d.tracks[1].sound.pieces.empty() && d.length() == 10000, "tout effacer : piste vide, le morceau garde sa duree");
        edit::Song t = s;
        edit::trim (t, 1, false, 3200, 3800);
        check (shape (t.tracks[1].sound) == "_0-3200 Take 1:3200-3800" && t.length() == 10000, "Trim d'une piste : reste a sa place");
        t = s;
        edit::trim (t, 1, true, 2500, 6000);
        check (t.length() == 3500 && shape (t.tracks[1].sound) == "_0-500 Take 1:500-1500 _1500-2500 Take 1:2500-3500", "Trim sur All Tracks : " + shape (t.tracks[1].sound));
        t = s;
        check (! edit::split (t, 1, false, 1000) && edit::split (t, 1, false, 3500) && edit::parts (t.tracks[1].sound)[2].name == "Take 1" && t.tracks[0].sound.pieces.size() == 1, "Split : rien dans un vide, une seule piste separee");
        t = s;
        const auto copied = edit::copy (t, 1, false, 3500, 4500);
        edit::paste (t, 1, false, 8000, copied);
        check (shape (t.tracks[1].sound).endsWith ("_7000-8000 Take 1:8000-8500"), "Copy et Paste sur une piste : " + shape (t.tracks[1].sound));
        t = s;
        edit::paste (t, 0, true, 2000, edit::copy (t, 0, true, 3000, 4000));
        check (t.length() == 11000 && near (samples (t.tracks[1].sound)[2500], 0.25) && t.markers()[0].at == 8000, "All Tracks : Paste insere partout");
        t = s;
        edit::reverse (t, 1, false, 3000, 7000);
        check (shape (t.tracks[1].sound) == "_0-3000 Take 1:3000-5000 _5000-6000 Take 1:6000-7000", "Reverse : les sons et le vide se retournent : " + shape (t.tracks[1].sound));

        // le mixage
        const auto mix = [] (const edit::Song& x, Frames p) { audio::SongReader r (x); std::vector<float> l (200), rr (200); r.read (l.data(), rr.data(), p, 200); return std::pair (l[100], rr[100]); };
        check (near (mix (s, 3400).first, 0.75) && near (mix (s, 1000).first, 0.5), "les deux pistes ensemble");
        s.tracks[1].volume = -6.0206;
        s.tracks[1].pan = 1;
        check (near (mix (s, 3400).first, 0.5) && near (mix (s, 3400).second, 0.625), "volume et pan : la gauche ne l'entend plus");
        s.tracks[0].mute = true;
        check (near (mix (s, 3400).second, 0.125) && near (mix (s, 1000).second, 0), "Mute");
        s.tracks[0].mute = false;
        s.tracks[0].solo = true;
        check (near (mix (s, 3400).second, 0.5), "Solo");
        s.tracks[0].solo = false;
        s.master = -6.0206;
        check (near (mix (s, 3400).second, 0.3125), "Master");
        s.master = -60;
        check (near (mix (s, 3400).second, 0), "tout en bas : silence");
        s.master = 0;
        {
            const edit::Song one = edit::single (edit::fromSource (src));
            audio::SongReader r (one);
            std::vector<float> l (10000), rr (10000);
            r.read (l.data(), rr.data(), 0, 10000);
            check (l == samples (edit::fromSource (src)) && rr == samples (edit::fromSource (src), 1), "une seule piste : au bit pres comme avant");
        }
        // garder, relire
        std::vector<edit::SourcePtr> used;
        s.tracks[1].mute = true;
        const QJsonObject o = projectfile::songToJson (s, used);
        edit::Song back;
        check (projectfile::songFromJson (o, used, back) && back.mixing && back.tracks.size() == 2 && back.tracks[1].name == "Guitar" && back.tracks[1].mute && near (back.tracks[1].volume, -6.0206) && near (back.tracks[1].pan, 1) && shape (back.tracks[1].sound) == shape (s.tracks[1].sound) && back.markers()[0].at == 7000 && used.size() == 2, "ecrit puis relu : identique");
        check (o["pieces"].toArray().isEmpty(), "une version d'avant refuse ce projet, elle ne l'abime pas");
        // exporter : le fichier est ce qu'on entend
        float loud = 0;
        const std::string out = (tmp.path() + "/mix.wav").toStdString();
        s.tracks[1].mute = false;
        const auto e = audio::save (s, 0, s.length(), out, { audio::wav, 32, 320, {} }, loud, all);
        const auto file = source (QString::fromStdString (out));
        check (e.empty() && file != nullptr && file->frames == 10000 && file->channels == 2 && near (samples (edit::fromSource (file), 1)[3400], 0.625), "export du mix : stereo, bonne duree, bon niveau");
    }
    section ("Les pistes, la fenetre (AE4b1)");
    {
        QStringList asked;
        EditorWindow w;
        w.ask = [&] (const QString& t, const QString&, const QStringList& b) { asked << t; return (int) std::max<qsizetype> (0, b.indexOf ("Discard Edits")); };
        w.show();
        w.openFile (writeWav (tmp.path() + "/Song/Voice.wav", 96000, 1, 48000, [] (Frames i, int) { return 0.4f * std::sin (0.05f * (float) i); }));
        check (until ([&] { return w.hasSound(); }) && ! w.heads->isVisible() && ! w.master->isVisible() && w.overview->isVisible() && w.newTrack->isVisible(), "une piste : la fenetre est comme avant, avec + Track");
        w.act.addTrack->trigger();
        check (w.song().tracks.size() == 2 && w.track() == 1 && w.heads->isVisible() && w.master->isVisible() && ! w.overview->isVisible(), "+ Track : le mixage apparait, la piste neuve est choisie");
        check (w.unsaved(), "a enregistrer");
        w.act.undo->trigger();
        check (! w.song().mixing && ! w.heads->isVisible() && w.track() == 0, "Undo : une piste, comme avant");
        w.act.redo->trigger();
        const QString guitar = writeWav (tmp.path() + "/Song/Guitar.wav", 48000, 2, 48000, [] (Frames i, int c) { return (c == 0 ? 0.3f : 0.2f) * std::sin (0.02f * (float) i); });
        w.insertFiles ({ guitar }, 24000, 1);
        check (until ([&] { return ! w.job.running() && w.song().tracks[1].sound.length() == 72000; }), "un son depose sur une piste, la ou il est lache");
        w.insertFiles ({ guitar, guitar }, 0, 99);
        check (until ([&] { return ! w.job.running() && w.song().tracks.size() == 3 && w.song().tracks[2].sound.length() == 96000; }) && w.song().tracks[2].name == "Guitar", "sous la derniere : une piste a son nom, les fichiers l'un apres l'autre");
        QTest::qWait (30);
        const auto press = [&] (double x, int lane) { return QPoint ((int) x, (int) (w.wave->laneTop (lane) + w.wave->laneHeight() - 20)); };
        QTest::mouseClick (w.wave, Qt::LeftButton, {}, press (w.wave->xOf (12000), 0));
        check (w.track() == 0 && std::abs (w.wave->cursorAt() - 12000) < 400, "un clic dans une piste la choisit et place le curseur");
        QTest::mouseClick (w.wave, Qt::LeftButton, {}, QPoint ((int) w.wave->xOf (24000) + 14, (int) w.wave->laneTop (1) + 16));
        check (w.track() == 1 && w.wave->selectionStart() == 24000 && w.wave->selectionEnd() == 72000, "un clic sur le nom choisit tout le son");
        w.grab().save (shots + "/tracks.png");
        pick (w, 30000, 40000);
        w.act.del->trigger();
        check (w.song().tracks[1].sound.length() == 72000 && w.song().tracks[0].sound.length() == 96000 && edit::clips (w.sound()).size() == 4, "Delete : un vide, le reste ne bouge pas");
        w.act.undo->trigger();
        w.act.allTracks->trigger();
        pick (w, 30000, 40000);
        check (! w.act.volume->isEnabled() && w.act.fadeIn->isEnabled(), "All Tracks : Volume et Normalize attendent");
        QTest::qWait (20);
        w.grab().save (shots + "/tracks_all.png");
        w.act.del->trigger();
        check (w.song().tracks[0].sound.length() == 86000 && w.song().tracks[1].sound.length() == 62000 && w.song().tracks[2].sound.length() == 86000, "All Tracks : les trois se raccourcissent ensemble");
        w.act.undo->trigger();
        w.act.none->trigger();
        w.openPanel (EditorWindow::fadeOut);
        w.seconds->setValue (0.5);
        w.applyPanel();
        check (! w.song().tracks[0].sound.pieces.back().ramps.empty() && ! w.song().tracks[2].sound.pieces.back().ramps.empty(), "Fade Out de tout le morceau");
        w.act.undo->trigger();
        w.act.allTracks->trigger();
        // le mixage pendant la lecture
        w.act.loop->trigger();
        w.togglePlay();
        QTest::qWait (300);
        const Frames before_ = w.player.position();
        w.heads->heads[0]->mute->click();
        check (w.song().tracks[0].mute && w.player.playing() && w.player.position() >= before_, "Mute pendant la lecture : elle ne s'arrete pas");
        w.heads->heads[1]->volume->setValue (-60);
        check (near (w.song().tracks[1].volume, -6) && w.player.playing(), "volume : -6 dB");
        QTest::qWait (100);
        w.grab().save (shots + "/tracks_play.png");
        w.act.undo->trigger();
        w.act.undo->trigger();
        check (! w.song().tracks[0].mute && near (w.song().tracks[1].volume, 0) && w.player.playing(), "Undo d'un reglage : la lecture continue");
        w.stopPlaying();
        w.act.loop->trigger();
        // une prise sur la piste choisie
        w.chooseTrack (0);
        w.act.none->trigger();
        w.wave->setCursor (20000);
        w.toggleRecord();
        QTest::qWait (300);
        w.grab().save (shots + "/tracks_record.png");
        w.toggleRecord();
        check (until ([&] { return ! w.job.running() && edit::clips (w.song().tracks[0].sound).size() == 3; }) && w.song().tracks[0].sound.length() == 96000, "une prise recouvre ce qui est dessous, sur la piste choisie (3a)");
        // enregistrer, rouvrir
        w.setMix ("x", [] (edit::Song& s) { s.tracks[2].pan = -0.5; s.master = -3; s.tracks[2].solo = true; });
        const QString p = tmp.path() + "/Three.fuzzy";
        w.askProject = [&] (const QString&) { return p; };
        w.saveProject();
        check (until ([&] { return ! w.unsaved() && ! w.job.running(); }), "projet enregistre");
        {
            EditorWindow v;
            v.show();
            v.openFile (p);
            check (until ([&] { return v.hasSound(); }) && v.song().tracks.size() == 3 && near (v.song().master, -3) && near (v.song().tracks[2].pan, -0.5) && samples (v.song().tracks[0].sound) == samples (w.song().tracks[0].sound) && v.heads->isVisible(), "rouvert : pistes, sons et mixage");
            v.close();
        }
        // exporter
        const QString out = tmp.path() + "/three";
        QDir().mkpath (out);
        QString mixFile;
        w.runExport = [&] (ExportDialog& d)
        {
            d.show();
            d.setFolder (out);
            QTest::qWait (20);
            d.grab().save (shots + "/export_mix.png");
            check (d.soloText().contains ("Solo") && d.soloText().contains ("Guitar"), "l'export previent : Solo (3a)");
            mixFile = d.file();
            d.accept();
            return true;
        };
        w.exportSound();
        check (until ([&] { return ! w.job.running() && QFile::exists (mixFile); }), "mix exporte");
        const auto m1 = source (mixFile);
        check (m1 != nullptr && m1->frames == 96000 && m1->channels == 2 && near (samples (edit::fromSource (m1), 1)[1000], 0.2 * std::sin (20.0) * std::cos (0.5 * 1.5707963) * std::pow (10.0, -0.15), 2e-4), "il contient ce qu'on entend : la piste en Solo, son pan, le Master");
        w.setMix ("x", [] (edit::Song& s) { s.tracks[2].solo = false; s.tracks[1].mute = true; });
        w.runExport = [&] (ExportDialog& d)
        {
            d.show();
            check (d.soloText().contains ("is muted"), "l'export previent : Mute (3a)");
            d.what->button (ExportDialog::eachPart)->click();
            check (d.targets().size() == 2 && d.targets()[1].track == 3, "un fichier par piste ; la piste muette n'est pas cochee");
            d.boxes[1]->setChecked (true);
            QTest::qWait (20);
            d.grab().save (shots + "/export_tracks.png");
            d.accept();
            return true;
        };
        w.exportSound();
        check (until ([&] { return ! w.job.running() && QDir (out).entryList ({ "Three - 0*.wav" }).size() == 3; }), "trois fichiers");
        const auto m2 = source (out + "/Three - 02 Track 2.wav");
        check (m2 != nullptr && m2->frames == 96000 && near (samples (edit::fromSource (m2))[23000], 0) && samples (edit::fromSource (m2))[24100] != 0, "chaque fichier a la duree du morceau : ils se recalent tout seuls");
        // pistes : dupliquer, deplacer, effacer
        w.chooseTrack (1);
        w.act.copyTrack->trigger();
        check (w.song().tracks.size() == 4 && w.song().tracks[2].name == "Track 2 2" && w.song().tracks[2].mute, "Duplicate Track");
        w.act.trackUp->trigger();
        check (w.track() == 0 && w.song().tracks[1].name == "Voice", "Move Track Up");
        w.act.removeTrack->trigger();
        check (w.song().tracks.size() == 3 && w.song().tracks[0].name == "Voice", "Delete Track");
        w.act.undo->trigger();
        check (w.song().tracks.size() == 4 && w.track() == 0, "Undo la ramene");
        while (w.act.addTrack->isEnabled()) w.act.addTrack->trigger();
        check (w.song().tracks.size() == 16 && w.wave->scrollMost() > 0 && w.down->isVisible(), "16 pistes au plus, avec un ascenseur");
        QTest::qWait (30);
        w.grab().save (shots + "/tracks16.png");
        w.resize (1200, 560);
        QTest::qWait (30);
        w.grab().save (shots + "/tracks_small.png");
        w.close();
    }
    section ("Le recalage (AE4b2)");
    {
        for (const double rate : { 44100.0, 48000.0, 96000.0 })
            for (const double late : { -0.02, 0.0, 0.0137, 0.2 })
            {
                const auto s = alignment::signal (48000);
                const auto c = alignment::chirp (rate);
                const double start = 0.31 * rate;
                std::vector<float> take ((size_t) (start + rate * (alignment::kTotal + 0.5)));
                std::srand (3);
                for (float& x : take) x = 0.01f * ((float) std::rand() / (float) RAND_MAX - 0.5f);             // du souffle
                for (int k = 1; k <= alignment::kTimes; ++k) for (size_t i = 0; i < c.size(); ++i) take[(size_t) std::llround (start + (k * alignment::kEvery + late) * rate) + i] -= 0.3f * c[i];      // moins fort, a l'envers
                const auto found = alignment::delay (take, rate, start);
                check (found && std::abs (*found - late) < 0.00005, QString ("%1 Hz, %2 ms de retard : retrouve").arg (rate).arg (late * 1000));
                if (rate > 50000) break;
            }
        std::vector<float> none (200000), noise (200000);
        for (float& x : noise) x = (float) std::rand() / (float) RAND_MAX - 0.5f;
        check (! alignment::delay (none, 48000, 1000) && ! alignment::delay (noise, 48000, 1000), "rien ne revient, ou du bruit : pas de fausse mesure");
        audio::Player p;
        AudioDialog d (p, nullptr);
        d.show();
        d.align->setValue (12.5);
        QTest::qWait (20);
        d.grab().save (shots + "/audio_alignment.png");
        audio::Player q;
        AudioDialog::load (q);
        check (near (p.alignment(), 12.5) && near (q.alignment(), 12.5), "Alignment est retenu");
        QString said;
        d.ready = [&] (const QString& t) { said = t; return true; };
        d.measure->click();
        check (! d.measure->isEnabled() && p.recording() && said.contains ("output 1 to input 1"), "Measure : dit quel cable brancher, puis mesure");
        check (until ([&] { return d.measure->isEnabled(); }) && near (d.align->value(), 12.5) && d.card->text().contains ("did not come back"), "rien n'est revenu : le reglage ne change pas");
        d.align->setValue (0);
    }
    section ("Jouer par-dessus, glisser un son (AE4b2)");
    {
        EditorWindow w;
        w.ask = [&] (const QString&, const QString&, const QStringList& b) { return (int) std::max<qsizetype> (0, b.indexOf ("Discard Edits")); };
        w.show();
        w.openFile (writeWav (tmp.path() + "/Song/Base.wav", 240000, 1, 48000, [] (Frames i, int) { return 0.2f * std::sin (0.05f * (float) i); }));
        until ([&] { return w.hasSound(); });
        w.act.addTrack->trigger();
        w.heads->heads[1]->arm->click();
        check (w.armedTrack() == w.song().tracks[1].id && w.heads->heads[1]->arm->isChecked() && ! w.heads->heads[0]->arm->isChecked(), "R arme une piste");
        w.chooseTrack (0);
        w.act.none->trigger();
        w.wave->setCursor (48000);
        w.toggleRecord();
        check (w.track() == 1 && w.recording() && w.player.playing(), "la prise va sur la piste armee, les autres jouent");
        QTest::qWait (600);
        w.grab().save (shots + "/along.png");
        const auto lead = w.player.takeLead();
        const double long_ = (double) w.player.recorded() / 48000;
        w.toggleRecord();
        check (! w.player.playing() && until ([&] { return ! w.job.running() && edit::clips (w.song().tracks[1].sound).size() == 2; }), "Stop arrete aussi les autres pistes");
        const auto c = edit::clips (w.song().tracks[1].sound);
        check (c[1].part.a == 48000 && lead && near ((double) (c[1].part.b - c[1].part.a) / 48000, long_ - *lead, 0.05) && w.song().tracks[1].sound.pieces.back().from == 2400, "ce qui est entre avant le depart des pistes est saute (50 ms ici)");
        check (w.song().tracks[0].sound.length() == 240000, "l'autre piste n'a pas bouge");
        w.heads->heads[1]->arm->click();
        check (w.armedTrack() == 0, "R une seconde fois : plus armee");

        // glisser
        w.act.none->trigger();
        w.wave->showAll();
        w.wave->setCursor (0);
        const Frames size = c[1].part.b - c[1].part.a;
        const auto tag = [&] (int lane, Frames a) { return QPoint ((int) w.wave->xOf (a) + 14, (int) w.wave->laneTop (lane) + 16); };
        const auto drag = [&] (QPoint a, QPoint b, bool shot = false)
        {
            QTest::mousePress (w.wave, Qt::LeftButton, {}, a);
            QMouseEvent m (QEvent::MouseMove, b, w.wave->mapToGlobal (b), Qt::NoButton, Qt::LeftButton, Qt::ControlModifier);
            QApplication::sendEvent (w.wave, &m);
            if (shot) w.grab().save (shots + "/drag.png");
            QTest::mouseRelease (w.wave, Qt::LeftButton, {}, b);
        };
        const auto by = [&] (double seconds) { return (int) (seconds * 48000 / w.wave->framesPerPixel()); };
        drag (tag (1, 48000), tag (1, 48000) + QPoint (by (2), 0), true);
        const auto moved_ = edit::clips (w.sound());
        check (moved_.size() == 2 && std::abs (moved_[1].part.a - 144000) < 600 && moved_[1].part.b - moved_[1].part.a == size && moved_[1].part.name == "Take 1", "glisse de 2 s vers la droite");
        check (w.wave->selectionStart() == moved_[1].part.a, "il reste choisi");
        drag (tag (1, moved_[1].part.a), tag (0, moved_[1].part.a));
        check (w.track() == 0 && edit::clips (w.song().tracks[0].sound).size() == 3 && w.song().tracks[1].sound.pieces.empty() && w.song().tracks[0].sound.length() == 240000, "vers une autre piste : il recouvre (7a), l'ancienne est vide");
        w.act.undo->trigger();
        check (w.track() == 1 && edit::clips (w.sound()).size() == 2, "Undo le remet");
        drag (tag (1, moved_[1].part.a), QPoint (tag (1, moved_[1].part.a).x(), (int) w.wave->laneTop (2) + 16));
        check (w.song().tracks.size() == 3 && w.song().tracks[2].name == "Take 1" && w.track() == 2, "sous la derniere piste : une piste neuve a son nom");
        w.act.undo->trigger();
        // colle au bord voisin sans Cmd
        QTest::mousePress (w.wave, Qt::LeftButton, {}, tag (1, moved_[1].part.a));
        const QPoint close = tag (1, moved_[1].part.a) + QPoint ((int) ((240000 - moved_[1].part.a) / w.wave->framesPerPixel()) - 3, 0);
        QMouseEvent m (QEvent::MouseMove, close, w.wave->mapToGlobal (close), Qt::NoButton, Qt::LeftButton, {});
        QApplication::sendEvent (w.wave, &m);
        QTest::mouseRelease (w.wave, Qt::LeftButton, {}, close);
        check (edit::clips (w.sound())[1].part.a == 240000, "pres d'un bord, il s'y colle exactement");
        // l'effacement d'une piste armee
        w.arm (1, true);
        w.chooseTrack (1);
        w.act.removeTrack->trigger();
        w.wave->setCursor (0);
        w.toggleRecord();
        check (w.recording() && w.track() == 0, "piste armee effacee : la prise va sur la piste choisie");
        QTest::qWait (200);
        w.toggleRecord();
        until ([&] { return ! w.job.running(); });
        w.close();
    }
    section ("Les effets, calculs (AE4c)");
    {
        const auto burst = [&] (const QString& n, Frames from, Frames to, Frames size, float v) { return source (writeWav (tmp.path() + "/" + n + ".wav", size, 1, 48000, [=] (Frames i, int) { return i >= from && i < to ? v * std::sin (0.06f * (float) i) : 0.0f; })); };
        const auto render = [] (const edit::Song& x, Frames from, Frames n, int block = 1000)
        {
            audio::SongReader r (x);
            std::vector<float> l ((size_t) n), rr ((size_t) n);
            for (Frames at = 0; at < n; at += block) r.read (l.data() + at, rr.data() + at, from + at, (int) std::min<Frames> (block, n - at));
            return std::pair (l, rr);
        };
        const auto loud = [] (const std::vector<float>& v, Frames a, Frames b) { double t = 0; for (Frames i = a; i < b; ++i) t += v[(size_t) i] * v[(size_t) i]; return std::sqrt (t / (double) (b - a)); };
        const auto far = [] (const std::vector<float>& a, const std::vector<float>& b) { double t = 0; for (size_t i = 0; i < a.size(); ++i) t = std::max (t, (double) std::abs (a[i] - b[i])); return t; };
        const auto one = burst ("fx1", 0, 48000, 96000, 0.3f), two = burst ("fx2", 24000, 30000, 96000, 0.8f);
        edit::Song dry = edit::single (edit::fromSource (one)), wet = dry;
        wet.tracks[0].fx = { freshEffect ("fuzzy.reverb", 1) };
        const auto d = render (dry, 0, 96000), w = render (wet, 0, 96000);
        check (far (d.first, w.first) > 0.01 && loud (w.first, 49000, 60000) > 0.001 && near (loud (d.first, 49000, 60000), 0), "Reverb sur un son seul : elle resonne apres lui");
        check (wet.channels() == 2 && far (w.first, w.second) > 0.001, "un son mono devient stereo");
        check (far (render (wet, 0, 96000, 333).first, w.first) < 2e-3, QString ("meme son par petits blocs (%1)").arg (far (render (wet, 0, 96000, 333).first, w.first)));
        wet.tracks[0].fx[0].on = false;
        check (render (wet, 0, 96000).first == d.first, "Bypass : le son d'origine, au bit pres");
        wet.tracks[0].fx = { freshEffect ("fuzzy.maximizer", 1) };
        const auto x = render (wet, 0, 96000);
        double start_ = 0, middle_ = 0;               // au tout debut il s'installe, et un son coupe net oscille un peu dans son filtre
        for (size_t i = 0; i < 47900; ++i) (i < 1000 ? start_ : middle_) = std::max (i < 1000 ? start_ : middle_, (double) std::abs (x.first[i] - d.first[i]));
        check (middle_ < 0.002 && start_ < 0.01, QString ("Maximizer au repos : son retard de 2 ms est compense (ecart %1, au debut %2)").arg (middle_).arg (start_));
        wet.tracks[0].fx[0].on = false;
        check (render (wet, 0, 96000).first == d.first, "coupe : au bit pres aussi, et a sa place");
        for (const auto& spec : fzfx::all())
            if (! spec.instrument)
                for (const auto& preset : spec.presets)
                {
                    edit::Effect e = freshEffect (spec.id, 1);
                    e.values = preset.values;
                    wet.tracks[0].fx = { e };
                    const auto y = render (wet, 0, 60000);
                    bool fine = true;
                    for (float v : y.first) fine = fine && std::isfinite (v) && std::abs (v) < 8;
                    if (! fine) check (false, QString ("%1 / %2 : son valide").arg (spec.name, preset.name));
                }
        check (true, "tous les presets des 7 effets donnent un son valide");

        // side-chain
        edit::Song duo = edit::single (edit::fromSource (one));
        const int v = edit::addTrack (duo, "Voice", "Music");
        duo.tracks[(size_t) v].sound = edit::fromSource (two);
        const auto before_ = render (duo, 0, 48000);
        edit::Effect c = freshEffect ("fuzzy.compressor", 1);
        for (const auto& preset : fzfx::find ("fuzzy.compressor")->presets) if (std::string (preset.name) == "Hard Pump") c.values = preset.values;
        c.key = duo.tracks[(size_t) v].id;
        duo.tracks[0].fx = { c };
        duo.only = 0;
        const auto music = render (duo, 0, 48000).first;
        check (loud (music, 26000, 30000) < 0.5 * loud (music, 10000, 20000), "side-chain : quand Voice sonne, Music baisse");
        check (near (loud (music, 10000, 20000), loud (d.first, 10000, 20000), 0.002), "sinon, elle ne change pas");
        duo.tracks[(size_t) v].mute = true;
        const auto free = render (duo, 0, 48000).first;
        check (near (loud (free, 26000, 30000), loud (free, 10000, 20000), 0.003), "Voice muette : elle ne commande plus");
        duo.tracks[(size_t) v].mute = false;
        duo.only = -1;

        // tempo du Delay
        const auto tick_ = burst ("fx3", 0, 200, 96000, 0.8f);
        edit::Song echo = edit::single (edit::fromSource (tick_));
        edit::Effect dl = freshEffect ("fuzzy.delay", 1);
        dl.values[0] = 8.0f / 13;                     // 1/4
        dl.values[4] = 0;
        echo.tracks[0].fx = { dl };
        const auto first = [&] (double bpm) { echo.tempo = bpm; const auto y = render (echo, 0, 96000); for (size_t i = 2000; i < y.first.size(); ++i) if (std::abs (y.first[i]) + std::abs (y.second[i]) > 0.02f) return (double) i / 48000; return -1.0; };
        check (near (first (120), 0.5, 0.004) && near (first (90), 0.6667, 0.004), QString ("Delay : 1/4 suit le tempo (%1 s a 120, %2 s a 90)").arg (first (120)).arg (first (90)));

        // la fin de l'echo
        wet.tracks[0].fx = { freshEffect ("fuzzy.reverb", 1) };
        wet.tracks[0].sound = edit::fromSource (one);
        edit::trim (wet.tracks[0].sound, 0, 48000);
        const Frames tail = audio::tailOf (wet);
        check (tail > 9600 && tail < 480000 && audio::tailOf (dry) == 0, QString ("fin de la Reverb : %1 s ; sans effet : 0").arg ((double) tail / 48000));
        float peak_ = 0;
        const std::string out = (tmp.path() + "/tail.wav").toStdString();
        check (audio::save (wet, 0, 48000, out, { audio::wav, 24, 320, {} }, peak_, all, tail).empty(), "export");
        const auto f = source (QString::fromStdString (out));
        check (f != nullptr && f->frames == 48000 + tail && loud (samples (edit::fromSource (f)), f->frames - 200, f->frames) < 0.0004, "le fichier dure jusqu'au silence (2a)");
        wet.tracks[0].fx[0].values[9] = 1;            // Freeze : sans fin
        wet.tracks[0].fx[0].values[1] = 1;
        check (audio::tailOf (wet) <= 480000, "un echo sans fin : 10 s au plus");

        // garder, relire
        duo.masterFx = { freshEffect ("fuzzy.maximizer", 5), freshEffect ("fuzzy.eq", 6) };
        duo.masterFx[1].on = false;
        duo.tempo = 97.5;
        duo.time = 1;
        std::vector<edit::SourcePtr> used;
        const QJsonObject o = projectfile::songToJson (duo, used);
        edit::Song back;
        check (projectfile::songFromJson (o, used, back) && near (back.tempo, 97.5) && back.time == 1 && back.tracks[0].fx.size() == 1 && back.tracks[0].fx[0].values == duo.tracks[0].fx[0].values && back.tracks[0].fx[0].key == back.tracks[1].id && back.masterFx.size() == 2 && ! back.masterFx[1].on && render (back, 0, 48000).first == render (duo, 0, 48000).first, "projet : effets, side-chain, Master et tempo relus, meme son");
        check (o["tracks"].toArray().isEmpty() && o["pieces"].toArray().isEmpty() && ! projectfile::empty (o), "une 0.6.0 refuse ce projet au lieu de perdre les effets");

        // metronome
        int ticks = 0;
        bool still = true;
        for (Frames p = -96000; p < 96000; ++p)
        {
            const float y = beats::click (p, 120, 0, 48000);
            if (((p % 24000) + 24000) % 24000 == 3) ticks += std::abs (y) > 0;
            if (((p % 24000) + 24000) % 24000 > 2500) still = still && ! (std::abs (y) > 0);
        }
        check (ticks == 8 && still && near (beats::bar (120, 0, 48000), 96000) && near (beats::bar (120, 1, 48000), 72000) && near (beats::bar (120, 2, 48000), 72000), "metronome : un clic par temps, aussi avant 0:00 (decompte)");
        const auto high = [] (Frames p) { double t = 0; for (Frames i = 0; i < 1000; ++i) t += std::abs (beats::click (p + i, 120, 0, 48000)); return t; };
        check (high (0) > high (24000) * 1.2 && near (high (0), high (96000), 0.01) && near (high (-96000), high (0), 0.01), "le premier temps est plus fort, toutes les 4 noires");
    }
    section ("Les effets et le metronome, la fenetre (AE4c)");
    {
        EditorWindow w;
        w.ask = [&] (const QString&, const QString&, const QStringList& b) { return (int) std::max<qsizetype> (0, b.indexOf ("Discard Edits")); };
        w.show();
        w.openFile (writeWav (tmp.path() + "/Song/Solo.wav", 96000, 1, 48000, [] (Frames i, int) { return 0.3f * std::sin (0.05f * (float) i); }));
        until ([&] { return w.hasSound(); });
        check (! w.fxPanel->isVisible() && w.act.fx->isEnabled(), "FX marche sans les pistes");
        w.act.fx->trigger();
        int pickNext = 0;
        QStringList seen;
        w.fxPanel->menu = [&] (QWidget*, const QStringList& n, int) { seen = n; return pickNext; };
        check (w.fxPanel->isVisible() && w.fxPanel->slots_[0]->isEnabled() && ! w.fxPanel->slots_[1]->isEnabled(), "le panneau s'ouvre, quatre emplacements");
        const auto add = [&] (int slot, int row) { w.fxPanel->slots_[(size_t) slot]->click(); w.picker->showTab (PluginPicker::fuzzy); const int n = w.picker->count(); w.picker->take (row); return n; };
        check (add (0, 4) == 7 && w.song().tracks[0].fx.size() == 1 && w.song().tracks[0].fx[0].kind == "fuzzy.reverb" && w.fxButton->text() == "FX 1", "7 effets ; Reverb ajoutee");
        QTest::qWait (30);
        w.grab().save (shots + "/fx_one.png");
        auto* mixKnob = static_cast<QSlider*> (w.fxPanel->knobs[7].set);
        w.togglePlay();
        QTest::qWait (100);
        mixKnob->setValue (800);
        check (near (w.song().tracks[0].fx[0].values[7], 0.8) && w.player.playing(), "un reglage : en direct, la lecture continue");
        w.act.undo->trigger();
        check (near (w.song().tracks[0].fx[0].values[7], 0.25) && mixKnob->value() == 250 && w.player.playing(), "Undo le ramene");
        w.stopPlaying();
        w.fxPanel->bypass->click();
        check (! w.song().tracks[0].fx[0].on, "Bypass");
        w.fxPanel->bypass->click();
        w.fxPanel->pickPreset (3);
        check (w.fxPanel->preset->text().contains ("Bright Plate"), "preset");
        add (1, 6);
        check (w.song().tracks[0].fx.size() == 2 && w.fxPanel->chosen() == 1 && w.fxPanel->knobs.size() == 13, "EQ : ses 13 reglages");
        QTest::qWait (30);
        w.grab().save (shots + "/fx_eq.png");
        emit w.fxPanel->moved (1, 0);
        check (w.song().tracks[0].fx[0].kind == "fuzzy.eq", "l'ordre change");

        // pistes, Master, side-chain
        w.act.addTrack->trigger();
        check (w.song().tracks[0].fx.size() == 2 && w.song().tracks[1].fx.empty() && w.fxShown() == EditorWindow::trackFx, "+ Track : les effets restent sur la premiere piste");
        add (0, 0);
        check (w.fxPanel->key->isVisible() && w.song().tracks[1].fx[0].kind == "fuzzy.compressor", "Compressor sur la seconde");
        pickNext = 1;
        w.fxPanel->key->click();
        check (seen.size() == 2 && w.song().tracks[1].fx[0].key == w.song().tracks[0].id && w.fxPanel->key->text().contains ("Solo"), "side-chain : la piste Solo commande");
        QTest::qWait (30);
        w.grab().save (shots + "/fx_side.png");
        w.chooseTrack (0);
        w.act.removeTrack->trigger();
        check (w.song().tracks[0].fx[0].key == 0, "la piste qui commande est effacee : le side-chain s'arrete");
        w.act.undo->trigger();
        w.master->fx->click();
        add (0, 5);
        check (w.fxShown() == EditorWindow::masterFx && w.song().masterFx.size() == 1 && w.master->fx->text() == "FX 1", "un Maximizer sur le Master");
        w.fxPanel->drop->click();
        check (w.song().masterFx.empty(), "Remove");
        w.act.undo->trigger();
        w.heads->heads[0]->fx->click();
        check (w.fxShown() == EditorWindow::trackFx && w.track() == 0, "FX d'une piste : la choisit et montre les siens");
        w.heads->heads[0]->fx->click();
        check (w.fxShown() == EditorWindow::noFx && ! w.fxPanel->isVisible(), "une seconde fois : ferme");

        // export de chaque piste : meme longueur, avec la fin de la Reverb
        const QString out = tmp.path() + "/fxout";
        QDir().mkpath (out);
        w.insertFiles ({ tmp.path() + "/fx2.wav" }, 0, 1);
        until ([&] { return ! w.job.running() && w.song().tracks[1].sound.length() > 0; });
        w.runExport = [&] (ExportDialog& d) { d.show(); d.setFolder (out); d.what->button (ExportDialog::eachPart)->click(); d.accept(); return true; };
        w.exportSound();
        check (until ([&] { return ! w.job.running() && QDir (out).entryList ({ "*.wav" }).size() == 2; }), "Each track avec effets");
        const auto a1 = source (out + "/" + QDir (out).entryList ({ "*.wav" }).value (0)), a2 = source (out + "/" + QDir (out).entryList ({ "*.wav" }).value (1));
        check (a1 && a2 && a1->frames == a2->frames && a1->frames > 96000 + 4800, QString ("meme longueur, echo compris (%1 s)").arg (a1 ? (double) a1->frames / 48000 : 0));

        // tempo
        w.setTempo (90, 1);
        check (near (w.song().tempo, 90) && w.song().time == 1 && w.tempoButton->text().startsWith ("90 BPM"), "tempo et mesure, dans le projet");
        w.act.undo->trigger();
        check (near (w.song().tempo, 120), "Undo");
        w.tempoPanel->show_ (120, 0, w.clickSettings());
        for (qint64 t : { 1000, 1500, 2000, 2500, 3000 }) w.tempoPanel->tapAt (t * 6 / 5);
        check (near (w.song().tempo, 100), QString ("Tap : 600 ms entre deux coups = 100 BPM (%1)").arg (w.song().tempo));
        w.tempoPanel->show_ (w.tempo(), w.time(), w.clickSettings());
        w.tempoPanel->show();
        QTest::qWait (30);
        w.tempoPanel->grab().save (shots + "/tempo.png");
        w.tempoPanel->hide();
        // decompte
        w.setTempo (240, 0);
        w.act.click->trigger();
        check (w.clickSettings().on && ClickSettings::load().on && w.clickSettings().bars == 1, "Click s'allume et est retenu, une mesure de decompte");
        w.chooseTrack (1);
        w.act.none->trigger();
        w.wave->setCursor (0);
        w.toggleRecord();
        QTest::qWait (400);
        w.grab().save (shots + "/count.png");
        check (w.recording() && w.countText()->isVisible(), "R : le decompte d'abord");
        w.toggleRecord();
        check (! w.recording() && ! w.job.running() && w.messageNow().contains ("Nothing was recorded"), "arreter pendant le decompte : rien n'est garde");
        w.toggleRecord();
        QTest::qWait (1500);
        check (! w.countText()->isVisible(), "puis la prise commence");
        w.toggleRecord();
        until ([&] { return ! w.job.running(); });
        const auto k = edit::clips (w.song().tracks[1].sound);
        check (k[0].part.name.starts_with ("Take") && near ((double) k[0].part.b / 48000, 0.45, 0.25), QString ("la prise ne contient pas le decompte (%1 s)").arg ((double) k[0].part.b / 48000));
        w.close();
        // sans rien d'ouvert
        EditorWindow v;
        v.ask = w.ask;
        v.show();
        v.setTempo (240, 1);
        v.toggleRecord();
        QTest::qWait (1200);
        v.toggleRecord();
        check (until ([&] { return v.hasSound() && ! v.job.running(); }) && near (v.song().tempo, 240) && v.song().time == 1, "premiere prise au metronome : le tempo reste avec elle");
        v.act.click->trigger();
        check (! ClickSettings::load().on, "Click eteint");
        v.close();
    }
    section ("Les icones des outils (31/12)");
    {
        EditorWindow w;
        w.ask = [&] (const QString&, const QString&, const QStringList& b) { return (int) std::max<qsizetype> (0, b.indexOf ("Discard Edits")); };
        w.show();
        w.openFile (writeWav (tmp.path() + "/Song/Icons.wav", 96000, 2, 48000, [] (Frames i, int) { return 0.4f * std::sin (0.0003f * (float) i) * std::sin (0.05f * (float) i); }));
        until ([&] { return w.hasSound(); });
        const auto find = [&] (const QString& n) { QPushButton* f = nullptr; for (auto* b : w.findChildren<QPushButton*>()) if (b->property ("tool").toBool() && b->accessibleName() == n) f = b; return f; };
        bool bare = true, words = true, tips = true;
        for (const char* n : { "Cut", "Copy", "Paste", "Delete", "Duplicate", "Fade In", "Fade Out", "Volume" }) { auto* b = find (n); bare = bare && b != nullptr && b->text().isEmpty() && ! b->icon().isNull(); tips = tips && b != nullptr && b->toolTip().contains (QString ("<b>%1</b>").arg (n)); }
        for (const char* n : { "Trim", "Split", "Marker", "Silence", "Reverse", "Channels", "Normalize" }) { auto* b = find (n); words = words && b != nullptr && b->text().startsWith (n) && ! b->icon().isNull(); tips = tips && b != nullptr && b->toolTip().contains (n); }
        check (bare, "8 gestes connus : une icone seule");
        check (words, "les 7 autres : l'icone et le mot");
        check (tips && ! find ("Copy")->isEnabled() && find ("Split")->toolTip().contains ("Separate"), "info-bulles : le nom et l'explication, aussi sur un bouton grise");
        pick (w, 20000, 60000);
        w.act.fadeIn->trigger();
        QTest::qWait (30);
        w.resize (1280, 720);
        QTest::qWait (30);
        w.grab().save (shots + "/icons.png");
        check (find ("Fade In")->isChecked(), "Fade In ouvert : son bouton est allume");
        w.resize (w.minimumWidth(), 720);
        QTest::qWait (30);
        w.grab().save (shots + "/icons_small.png");
        w.close();
    }
    section ("Deposer plusieurs fichiers (AE4f)");
    {
        const auto tone = [&] (const char* n, Frames frames, int channels, int rate) { return writeWav (tmp.path() + "/Stems/" + n + ".wav", frames, channels, rate, [f = 0.01f + 0.003f * (float) QString (n).size()] (Frames i, int) { return 0.4f * std::sin (f * (float) i) * std::sin (0.0004f * (float) i); }); };
        const QString kick = tone ("2 Kick", 96000, 1, 48000), bass = tone ("10 Bass", 72000, 2, 48000), voice = tone ("1 Voice", 44100, 1, 44100);
        QFile broken (tmp.path() + "/Stems/3 Broken.wav");
        if (broken.open (QIODevice::WriteOnly)) broken.write ("rien a lire ici");
        broken.close();
        EditorWindow w;
        w.ask = [&] (const QString&, const QString&, const QStringList& b) { return (int) std::max<qsizetype> (0, b.indexOf ("Discard Edits")); };
        w.show();
        // Un vrai depot : entrer, bouger, lacher
        const auto dropOn = [&] (EditorWindow& to, const QStringList& files, QPoint where, Qt::KeyboardModifiers keys = Qt::NoModifier, const char* shot = nullptr)
        {
            QMimeData mime;
            QList<QUrl> urls;
            for (const QString& f : files) urls << QUrl::fromLocalFile (f);
            mime.setUrls (urls);
            QDragEnterEvent enter (where, Qt::CopyAction, &mime, Qt::LeftButton, keys);
            QApplication::sendEvent (&to, &enter);
            QDragMoveEvent move (where, Qt::CopyAction, &mime, Qt::LeftButton, keys);
            QApplication::sendEvent (&to, &move);
            if (shot != nullptr) { QTest::qWait (20); to.grab().save (shots + "/" + shot); }
            QDropEvent drop (where, Qt::CopyAction, &mime, Qt::LeftButton, keys);
            QApplication::sendEvent (&to, &drop);
            QTest::qWait (20);
            return until ([&] { return ! to.job.running(); });
        };
        const auto tracks = [] (const EditorWindow& x) { QStringList l; for (const auto& t : x.song().tracks) l << QString::fromStdString (t.name); return l.join (" | "); };
        w.grab().save (shots + "/empty_drop.png");

        dropOn (w, { bass, broken.fileName(), kick, voice }, { 400, 300 });
        check (w.hasSound() && tracks (w) == "1 Voice | 2 Kick | 10 Bass", "rien d'ouvert : une piste par fichier lisible, dans l'ordre des noms (" + (w.hasSound() ? tracks (w) : QString()) + ")");
        check (w.song().rate() == 44100 && w.song().tracks[0].sound.length() == 44100 && std::abs (w.song().tracks[1].sound.length() - 88200) <= 2 && w.song().tracks[2].sound.channels == 2, "la frequence du premier, les autres convertis, tous a 0:00");
        check (w.messageNow().contains ("Not added") && w.messageNow().contains ("3 Broken.wav") && w.messageNow().contains ("2 sounds were converted to 44.1 kHz"), "le fichier illisible est nomme : " + w.messageNow());
        check (! w.unsaved() && ! w.act.undo->isEnabled(), "comme un son ouvert : rien a annuler, rien a enregistrer");
        QTest::qWait (30);
        w.grab().save (shots + "/drop_opened.png");

        // Sur une piste qui existe : rien n'est recouvert
        const auto voiceBefore = samples (w.song().tracks[0].sound);
        const double y = w.wave->laneTop (0) + 30;
        const QPoint where = w.wave->mapTo (&w, QPoint ((int) w.wave->xOf (22050), (int) y));
        dropOn (w, { kick, bass }, where, {}, "drop_tracks.png");
        const Frames at = [&] { const auto c = edit::clips (w.song().tracks[3].sound); return c.size() == 2 && c[0].empty ? c[1].part.a : -1; }();
        check (tracks (w) == "1 Voice | 2 Kick | 10 Bass | 2 Kick | 10 Bass" && samples (w.song().tracks[0].sound) == voiceBefore, "laches sur une piste : deux pistes neuves en bas, elle n'a pas change");
        check (std::abs (at - 22050) < 2 * w.wave->framesPerPixel() && edit::clips (w.song().tracks[4].sound).back().part.a == at && w.track() == 3 && w.unsaved(), "les deux commencent la ou on a lache");
        w.act.undo->trigger();
        check (tracks (w) == "1 Voice | 2 Kick | 10 Bass" && w.track() == 0 && ! w.unsaved(), "un seul Undo pour tout le depot");
        w.act.redo->trigger();
        check (w.song().tracks.size() == 5, "Redo");
        w.act.undo->trigger();

        // Option : l'ancienne facon, sur la piste visee
        dropOn (w, { kick, voice }, w.wave->mapTo (&w, QPoint ((int) w.wave->xOf (0), (int) w.wave->laneTop (1) + 30)), Qt::AltModifier, "drop_option.png");
        check (w.song().tracks.size() == 3 && w.track() == 1 && std::abs (w.song().tracks[1].sound.length() - 88200 - 44100) <= 2 + 2 * w.wave->framesPerPixel() && edit::clips (w.song().tracks[1].sound).back().part.name == "1 Voice", "Option : bout a bout sur la piste, comme avant");
        w.act.undo->trigger();
        check (std::abs (w.song().tracks[1].sound.length() - 88200) <= 2, "un seul Undo aussi");

        // Seize pistes au plus
        QStringList many;
        for (int i = 1; i <= 15; ++i) many << writeWav (tmp.path() + QString ("/Many/Part %1.wav").arg (i), 4410, 1, 44100, [] (Frames, int) { return 0.1f; });
        dropOn (w, many, where, {}, "drop_many.png");
        check (w.song().tracks.size() == 16 && w.song().tracks[15].name == "Part 13" && w.messageNow().contains ("16 tracks at most") && w.messageNow().contains ("Part 14.wav") && w.messageNow().contains ("Part 15.wav"), "trop de fichiers : 16 pistes, les autres sont nommes : " + w.messageNow());
        QTest::qWait (30);
        w.grab().save (shots + "/drop_full.png");
        dropOn (w, { kick, voice }, where, {}, "drop_none.png");
        check (w.song().tracks.size() == 16 && w.messageNow().contains ("16 tracks at most"), "plus de place : dit, rien ne change");
        const QString p = home + "/Stems.fuzzy";
        w.askProject = [&] (const QString&) { return p; };
        w.saveProject();
        until ([&] { return ! w.unsaved(); });
        EditorWindow v;
        v.show();
        dropOn (v, { kick, p }, { 400, 300 });
        check (v.hasSound() && tracks (v) == tracks (w) && samples (v.song().tracks[1].sound) == samples (w.song().tracks[1].sound), "un projet parmi les fichiers : il s'ouvre, identique");
        v.close();
        w.close();

        // Un son ouvert, sans piste ajoutee
        EditorWindow one;
        one.ask = w.ask;
        one.show();
        dropOn (one, { voice }, { 400, 300 });
        check (one.hasSound() && ! one.song().mixing && one.windowTitle().contains ("1 Voice"), "un seul fichier, rien d'ouvert : comme avant");
        dropOn (one, { kick, bass }, one.wave->mapTo (&one, QPoint ((int) one.wave->xOf (0) + 1, 200)), {}, "drop_first.png");
        check (tracks (one) == "1 Voice | 2 Kick | 10 Bass" && one.heads->isVisible(), "un son ouvert : il devient la premiere piste");
        one.act.undo->trigger();
        check (! one.song().mixing && ! one.heads->isVisible(), "Undo : le son seul, comme avant");
        one.close();
        EditorWindow line;
        line.ask = w.ask;
        line.show();
        dropOn (line, { kick, voice }, { 400, 300 }, Qt::AltModifier);
        check (line.hasSound() && ! line.song().mixing && line.sound().length() == 96000 + 48000 && edit::parts (line.sound()).size() == 2 && edit::parts (line.sound())[0].name == "2 Kick" && edit::parts (line.sound())[1].name == "1 Voice", "Option, rien d'ouvert : une piste, deux parties a leur nom");
        line.close();
        EditorWindow bad;
        bad.show();
        dropOn (bad, { broken.fileName(), broken.fileName() }, { 400, 300 });
        check (! bad.hasSound() && bad.pages->currentIndex() == 0 && bad.messageNow().contains ("Not added"), "que des fichiers illisibles : dit, la page de depart reste");
        bad.close();
        QSettings().remove ("projectPlace");
    }
    section ("La souris et les tailles (AE5a)");
    {
        QSettings().remove ("mouseMode");
        QSettings().remove ("trackHeight");
        const auto tone = [&] (const char* n, Frames frames) { return writeWav (tmp.path() + "/Mouse/" + n + ".wav", frames, 1, 48000, [] (Frames i, int) { return 0.4f * std::sin (0.02f * (float) i) * std::sin (0.0001f * (float) i); }); };
        EditorWindow w;
        w.ask = [&] (const QString&, const QString&, const QStringList& b) { return (int) std::max<qsizetype> (0, b.indexOf ("Discard Edits")); };
        w.resize (1280, 720);
        w.show();
        check (w.act.move->isChecked() && w.wave->mode() == WaveView::move, "au depart : le mode Move");
        w.openFile (tone ("Solo", 480000));
        until ([&] { return w.hasSound(); });
        QTest::qWait (30);
        const auto drag = [&] (QPoint a, QPoint b, Qt::KeyboardModifiers keys = {})
        {
            const auto send = [&] (QEvent::Type t, QPoint p, Qt::MouseButton one, Qt::MouseButtons held) { QMouseEvent e (t, p, w.wave->mapToGlobal (p), one, held, keys); QApplication::sendEvent (w.wave, &e); };
            send (QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
            if (b != a) for (int i = 1; i <= 4; ++i) send (QEvent::MouseMove, a + (b - a) * i / 4, Qt::NoButton, Qt::LeftButton);
            send (QEvent::MouseButtonRelease, b, Qt::LeftButton, {});
            QTest::qWait (10);
        };
        const auto wheel = [&] (QWidget* to, QPoint p, QPoint turn, Qt::KeyboardModifiers keys = {})
        {
            QWheelEvent e (p, to->mapToGlobal (p), {}, turn, {}, keys, Qt::NoScrollPhase, false);
            QApplication::sendEvent (to, &e);
            QTest::qWait (5);
        };

        // Un son seul
        drag ({ 300, 200 }, { 600, 200 });
        check (! w.wave->hasSelection() && w.wave->cursorAt() == 0, "un son seul, glisser : rien n'est choisi");
        drag ({ 300, 200 }, { 300, 200 });
        check (! w.wave->hasSelection() && std::abs (w.wave->cursorAt() - w.wave->at (300)) < 2, "un clic : le curseur");
        drag ({ 400, 200 }, { 700, 200 }, Qt::ShiftModifier);
        check (std::abs (w.wave->selectionStart() - w.wave->at (400)) < 2 && std::abs (w.wave->selectionEnd() - w.wave->at (700)) < 2, "Shift + glisser : une partie, depuis l'endroit du clic");
        drag ({ 900, 200 }, { 900, 200 }, Qt::ShiftModifier);
        check (std::abs (w.wave->selectionStart() - w.wave->at (400)) < 2 && std::abs (w.wave->selectionEnd() - w.wave->at (900)) < 2, "Shift + clic : la selection va jusque-la");
        drag ({ 200, 200 }, { 200, 200 });
        const double wide = w.wave->framesPerPixel();
        wheel (w.wave, { 600, 200 }, { 0, 240 });
        check (w.wave->framesPerPixel() == wide, "la molette ne change plus la largeur");
        const double under = w.wave->at (600);
        wheel (w.wave, { 600, 200 }, { 0, 480 }, Qt::ControlModifier);
        check (std::abs (w.wave->framesPerPixel() - wide / 4) < 0.01 && std::abs (w.wave->at (600) - under) < 2 * wide, "Cmd + molette : la largeur, autour de la souris");
        check (w.zoomH->value() > 0 && std::abs (w.zoomH->value() / 1000.0 - w.wave->zoomed()) < 0.002, "le curseur Zoom H suit");
        double place = w.wave->viewFrom();
        wheel (w.wave, { 600, 200 }, { 0, -120 });
        check (w.wave->viewFrom() > place, "un son seul : la molette avance dans le temps");
        place = w.wave->viewFrom();
        drag ({ 600, 200 }, { 500, 200 });
        check (std::abs (w.wave->viewFrom() - place - 100 * w.wave->framesPerPixel()) < 2 * w.wave->framesPerPixel() && ! w.wave->hasSelection(), "glisser : la vue suit la main");
        w.zoomH->setValue (0);
        check (std::abs (w.wave->framesPerPixel() - wide) < 0.01 && ! w.heightBox->isVisible() && ! w.acrossRow->isVisible(), "Zoom H a gauche : tout se voit ; pas de hauteur sans piste");
        w.zoomH->setValue (1000);
        check (w.wave->framesPerPixel() < 1.01, "a droite : au plus pres");
        w.act.showAll->trigger();
        w.grab().save (shots + "/mouse_one.png");
        QTest::keyClick (&w, Qt::Key_A);
        check (w.act.range->isChecked() && w.wave->mode() == WaveView::range && QSettings().value ("mouseMode").toString() == "select", "A : le mode Select, retenu");
        drag ({ 400, 200 }, { 700, 200 });
        check (std::abs (w.wave->selectionStart() - w.wave->at (400)) < 2 && std::abs (w.wave->selectionEnd() - w.wave->at (700)) < 2, "glisser choisit une partie, comme avant");
        QTest::keyClick (&w, Qt::Key_V);
        check (w.act.move->isChecked() && w.wave->mode() == WaveView::move, "V : le mode Move");
        w.act.none->trigger();

        // Plusieurs pistes
        QStringList more;
        for (int i = 1; i <= 7; ++i) more << tone (qPrintable (QString ("Part %1").arg (i)), 96000);
        w.insertTracks (more, 48000);
        until ([&] { return ! w.job.running() && w.song().tracks.size() == 8; });
        QTest::qWait (30);
        check (w.acrossRow->isVisible() && w.heightBox->isVisible() && w.down->isVisible(), "avec des pistes : la barre du temps, la hauteur, la barre de droite");
        const double tall = w.wave->laneHeight();
        check (w.zoomV->value() == (int) std::lround (tall) && w.wave->commonHeight() == 0, "la hauteur automatique, montree par Zoom V");
        wheel (w.wave, { 500, 200 }, { 0, -120 });
        check (w.wave->scrollNow() == 60 && w.down->value() == 60 && w.wave->framesPerPixel() > 1, "la molette descend dans les pistes");
        check (std::abs (w.heads->heads[1]->y() + WaveView::kHead - w.wave->laneTop (1)) <= 1, "les tetes suivent");
        wheel (w.heads, { 100, 200 }, { 0, 1200 });
        check (w.wave->scrollNow() == 0, "sur les noms aussi");
        wheel (w.wave, { 500, 200 }, { 0, 480 }, Qt::ControlModifier);
        place = w.wave->viewFrom();
        wheel (w.wave, { 500, 200 }, { 0, -120 }, Qt::ShiftModifier);
        check (w.wave->viewFrom() > place && w.wave->scrollNow() == 0 && w.across->value() == w.wave->timePlace(), "Shift + molette : le temps, et la barre du bas suit");
        place = w.wave->viewFrom();
        wheel (w.wave, { 500, 200 }, { -120, 0 });
        check (w.wave->viewFrom() > place, "deux doigts de cote : le temps");
        w.across->setValue (0);
        check (w.wave->viewFrom() == 0, "la barre du bas deplace la vue");
        w.across->setValue (w.across->maximum());
        check (w.wave->at (w.wave->width()) >= w.song().length(), "jusqu'au bout");
        w.act.showAll->trigger();
        check (w.across->maximum() == 0, "tout se voit : rien a faire defiler");
        const double before = (200 - w.wave->laneTop (1)) / w.wave->laneHeight (1);
        wheel (w.wave, { 500, 200 }, { 0, 240 }, Qt::AltModifier);
        check (w.wave->laneHeight() > tall * 1.3 && std::abs ((200 - w.wave->laneTop (1)) / w.wave->laneHeight (1) - before) < 0.03, "Option + molette : la hauteur, autour de la souris");
        wheel (w.wave, { 500, 200 }, { 240, 0 }, Qt::AltModifier);
        check (w.wave->laneHeight() > tall * 1.8, "meme si le systeme echange les axes");
        w.zoomV->setValue (90);
        check (w.wave->laneHeight (0) == 90 && w.wave->laneHeight (7) == 90 && QSettings().value ("trackHeight").toInt() == 90, "Zoom V : toutes les pistes, retenu");
        {
            TrackHead* h = w.heads->heads[1];
            const int x = h->width() / 2, y = h->height() - 3;
            QTest::mousePress (h, Qt::LeftButton, {}, { x, y });
            QMouseEvent m (QEvent::MouseMove, QPointF (x, y + 60), h->mapToGlobal (QPointF (x, y + 60)), Qt::NoButton, Qt::LeftButton, {});
            QApplication::sendEvent (h, &m);
            QTest::mouseRelease (h, Qt::LeftButton, {}, { x, y + 60 });
            check (std::abs (w.wave->laneHeight (1) - 150) <= 2 && w.wave->laneHeight (0) == 90 && w.wave->laneHeight (2) == 90 && std::abs (h->height() - 150) <= 2, "tirer le bas d'un nom : cette piste seule");
        }
        const double mine = w.wave->laneHeight (1);
        w.grab().save (shots + "/mouse_heights.png");
        w.chooseTrack (1);
        w.act.trackDown->trigger();
        check (w.wave->laneHeight (2) == mine && w.wave->laneHeight (1) == 90, "deplacee, elle garde sa hauteur");
        w.act.undo->trigger();
        w.act.shortTracks->trigger();
        QTest::qWait (20);
        check (w.wave->laneHeight (1) == WaveView::kShortest && w.act.shortTracks->isChecked() && ! w.heads->heads[0]->volume->isVisible() && w.heads->heads[0]->mute->isVisible() && QSettings().value ("trackHeight").toInt() == 90, "toutes petites : nom, R, M, S et FX");
        w.grab().save (shots + "/mouse_short.png");
        w.act.tallTracks->trigger();
        check (w.wave->laneHeight (0) == WaveView::kTallest && w.act.tallTracks->isChecked() && ! w.act.shortTracks->isChecked(), "toutes grandes");
        w.act.tallTracks->trigger();
        check (w.wave->laneHeight (1) == mine && w.wave->laneHeight (0) == 90 && ! w.act.tallTracks->isChecked() && w.heads->heads[0]->volume->isVisibleTo (w.heads->heads[0]), "une deuxieme fois : les hauteurs d'avant");

        // Deplacer un son en le tenant n'importe ou
        w.wave->setScroll (0);
        w.heads->place();
        w.act.showAll->trigger();
        w.wave->setCursor (24000);
        const auto spot = [&] (int lane, Frames a) { return QPoint ((int) w.wave->xOf (a), (int) (w.wave->laneTop (lane) + w.wave->laneHeight (lane) - 20)); };
        const auto startOf = [&] (size_t i) { const auto c = edit::clips (w.song().tracks[i].sound); return c.front().empty ? c[1].part.a : (Frames) 0; };
        drag (spot (2, 90000), spot (2, 90000));
        check (w.track() == 2 && ! w.wave->hasSelection() && std::abs (w.wave->cursorAt() - 90000) < 2 * w.wave->framesPerPixel(), "un clic sur un son : sa piste, le curseur, aucune partie choisie");
        const Frames here = w.wave->cursorAt();
        drag (spot (2, 90000), spot (2, 250000));
        check (std::abs (startOf (2) - (48000 + 160000)) < 3 * w.wave->framesPerPixel() && ! w.wave->hasSelection() && w.wave->cursorAt() == here, "glisser par le milieu : le son bouge, rien n'est choisi, le curseur reste");
        w.act.undo->trigger();
        check (startOf (2) == 48000, "Undo");
        drag (spot (1, 90000), spot (3, 400000));
        check (edit::clips (w.song().tracks[3].sound).size() >= 4 && w.track() == 3, "vers une autre piste");
        w.act.undo->trigger();
        drag (spot (2, 90000), spot (2, 130000), Qt::ShiftModifier);
        check (w.wave->hasSelection() && std::abs (w.wave->selectionStart() - 90000) < 2 * w.wave->framesPerPixel() && startOf (2) == 48000, "Shift + glisser : une partie du son");
        drag (spot (2, 300000), spot (2, 300000));
        wheel (w.wave, { 500, 200 }, { 0, 480 }, Qt::ControlModifier);
        place = w.wave->viewFrom();
        const int low = w.wave->scrollNow();
        drag ({ 900, 300 }, { 800, 260 });
        check (w.wave->viewFrom() > place && w.wave->scrollNow() == low + 40 && w.song().tracks.size() == 8, "glisser dans le vide : la vue suit la main, dans les deux sens");
        check (w.wave->cursorAt() != w.wave->at (900), "sans bouger le curseur");

        // Vu par lui le 1er janvier : une partie choisie sur un son qui commence a 0:00 cachait tout ce qui est avant
        w.act.showAll->trigger();
        w.wave->setScroll (0);
        w.heads->place();
        w.act.none->trigger();
        for (const bool range : { true, false })
        {
            (range ? w.act.range : w.act.move)->trigger();
            const auto start = [&] { QTest::qWait (20); return w.wave->grab (QRect ((int) w.wave->xOf (20000), (int) w.wave->laneTop (0) + 30, (int) (w.wave->xOf (180000) - w.wave->xOf (20000)), (int) w.wave->laneHeight (0) - 40)).toImage(); };
            drag (spot (0, 440000), spot (0, 440000));
            const QImage whole = start();
            const auto kept = samples (w.song().tracks[0].sound);
            drag (spot (0, 200000), spot (0, 300000), range ? Qt::NoModifier : Qt::ShiftModifier);
            check (w.wave->hasSelection() && start() == whole, QString (range ? "Select" : "Shift + glisser") + " sur la premiere piste : le debut du son reste affiche");
            check (samples (w.song().tracks[0].sound) == kept, "et le son n'a pas change");
            w.act.none->trigger();
        }
        w.resize (w.minimumSize());
        QTest::qWait (40);
        w.grab().save (shots + "/mouse_small.png");
        {
            bool cut = false;
            int words = 0;
            for (auto* b : w.findChildren<QPushButton*>()) if (b->property ("tool").toBool() && b->isVisible() && ! b->text().isEmpty()) { cut = cut || b->width() < b->sizeHint().width(); words += b->text() == "Reverse" || b->text() == "Normalize"; }
            check (! cut && words == 1, "fenetre etroite : un outil perd son mot, aucun n'est coupe");
        }
        w.close();
        EditorWindow v;
        check (v.wave->commonHeight() == 90 && v.wave->mode() == WaveView::move, "hauteur et mode retenus a l'ouverture suivante");
        QSettings().remove ("trackHeight");
        QSettings().setValue ("mouseMode", "select");
    }
    section ("Les plugins VST3 et AU (AE6a), avec de faux plugins");
    {
        using Dock = audio::PluginDock;
        auto& dock = Dock::get();
        fakePlugins();
        qputenv ("FUZZY_PLUGIN_HELPER", (QCoreApplication::applicationDirPath() + "/fake_helper").toUtf8());
        const auto line = [] (const QString& n, const QString& m, const QString& f = "Fake", int instrument = 0)
        { return QString ("<PLUGIN name=\"%1\" descriptiveName=\"%1\" format=\"%3\" category=\"Fx\" manufacturer=\"%2\" version=\"1.0\" file=\"%1\" uniqueId=\"1\" uid=\"1\" isInstrument=\"%4\" numInputs=\"2\" numOutputs=\"2\"/>").arg (n, m, f).arg (instrument); };
        QString fakes = "<KNOWNPLUGINS>";
        for (const char* n : { "Gain", "Late", "Echo", "Beat", "Bomb", "Mono", "Broken", "Slow", "Locked" }) fakes += line (n, n[0] < 'F' ? "North Audio" : "Old Mill");
        fakes += line ("Big Synth", "North Audio", "Fake", 1) + "</KNOWNPLUGINS>";
        const QString dawList = tmp.path() + "/daw/plugins.xml";
        const auto put = [] (const QString& f, const QString& text) { QDir().mkpath (QFileInfo (f).absolutePath()); QFile o (f); if (o.open (QIODevice::WriteOnly)) o.write (text.toUtf8()); };
        qputenv ("FUZZY_DAW_PLUGINS", dawList.toUtf8());

        // D'ou vient la liste (3)
        check (plugins::inUse() == plugins::own && ! plugins::known() && plugins::usable().isEmpty(), "pas de liste de DAW Pulses : la notre, vide");
        {
            put (tmp.path() + "/scan.xml", "<KNOWNPLUGINS>" + line ("Echo", "Old Mill") + line ("Late", "Old Mill", "VST3") + "<BLACKLISTED id=\"/Library/Old Flanger.vst3\"/></KNOWNPLUGINS>");
            qputenv ("FUZZY_FAKE_SCAN", (tmp.path() + "/scan.xml").toUtf8());
            plugins::Search s;
            QStringList said;
            QString error = "?";
            QObject::connect (&s, &plugins::Search::progress, &s, [&] (const QString& x) { said << x; });
            QObject::connect (&s, &plugins::Search::done, &s, [&] (const QString& e) { error = e; });
            s.start();
            check (until ([&] { return ! s.running(); }) && error.isEmpty() && said.join (" ").contains ("Old Flanger") && said.join (" ").contains ("crashed"), "un plugin plante pendant la recherche : elle continue");
            check (plugins::usable().size() == 2 && plugins::crashed().size() == 1, "deux effets, un mis de cote");
            check (plugins::forgetCrash ("/Library/Old Flanger.vst3") && plugins::crashed().isEmpty() && plugins::usable().size() == 2, "Try Again l'enleve de la liste noire, rien d'autre");
            qunsetenv ("FUZZY_FAKE_SCAN");
        }
        put (dawList, fakes);
        const auto before = hashOf (dawList);
        check (plugins::inUse() == plugins::daw && plugins::usable().size() == 9, "Automatic : la liste de DAW Pulses, sans l'instrument (2a)");
        plugins::setSource (plugins::own);
        check (plugins::usable().size() == 2, "Own search : force la notre");
        plugins::put (plugins::kFormatsOff, "VST3", true);
        check (plugins::usable().size() == 1, "VST3 decoche");
        plugins::put (plugins::kFormatsOff, "VST3", false);
        plugins::setSource (plugins::automatic);

        // Le son, sans la fenetre
        const auto info = [] (const QString& n) { for (const auto& p : plugins::usable()) if (p.name == n) return p; return plugins::Info(); };
        const auto plug = [&] (const QString& n, int id)
        {
            const auto p = info (n);
            return edit::Effect { id, edit::kPlugin, {}, true, 0, std::make_shared<const edit::Plug> (edit::Plug { p.name.toStdString(), p.maker.toStdString(), p.format.toStdString(), p.xml.toStdString() }), nullptr };
        };
        const auto wait = [&] { return until ([&] { dock.tick(); return ! dock.opening_(); }); };
        const auto render = [] (const edit::Song& s, Frames a, Frames n)
        {
            audio::SongReader r (s);
            std::vector<float> l ((size_t) n), y ((size_t) n);
            bool good = true;
            for (Frames at = 0; at < n; at += 1000) good &= r.read (l.data() + at, y.data() + at, a + at, (int) std::min<Frames> (1000, n - at));
            if (! good) l.clear();
            return std::pair { l, y };
        };
        const auto far = [] (const std::vector<float>& a, const std::vector<float>& b, float by = 1) { float m = a.size() == b.size() && ! a.empty() ? 0.0f : 9.0f; for (size_t i = 0; i < a.size() && m < 9; ++i) m = std::max (m, std::abs (a[i] - b[i] * by)); return m; };
        edit::Song dry = edit::single ({ { edit::Piece {} }, 48000, 2, {} });
        {
            const auto src = source (writeWav (tmp.path() + "/plug.wav", 48000, 2, 48000, [] (Frames i, int c) { return 0.3f * std::sin ((c == 0 ? 0.031f : 0.017f) * (float) i); }));
            edit::Piece p;
            p.source = src;
            p.length = src->frames;
            dry = edit::single ({ { p }, 48000, 2, {} });
        }
        const auto [dl, dr] = render (dry, 0, 20000);
        for (const bool own : { true, false })
        {
            const QString how = own ? " (a part)" : " (dans l'appli)";
            dock.shutDown();
            dock.setRules (plugins::helper().toStdString(), own, {});
            edit::Song s = dry;
            const auto with = [&] (std::vector<edit::Effect> fx) { s.tracks[0].fx = std::move (fx); dock.follow (s); wait(); return render (s, 0, 20000); };
            auto [l, r] = with ({ plug ("Gain", 101) });
            check (dock.state (101) == Dock::ready && far (l, dl) < 1e-6f && far (r, dr) < 1e-6f, "Gain a 50 % : le son sort pareil, des le premier echantillon" + how);
            dock.setParam (101, 0, 1.0f);
            check (far (render (s, 0, 20000).first, dl, 2) < 1e-6f, "son reglage a 100 % : deux fois plus fort" + how);
            Dock::Param p;
            check (dock.params (101) == 10 && dock.param (101, 1, p) && p.name == "Warm" && p.text == "On" && p.steps == 2, "ses reglages se lisent" + how);
            check (dock.capture (s) && s.tracks[0].fx[0].state != nullptr && ! dock.capture (s), "ses reglages vont dans le montage, une fois" + how);
            const auto full = s.tracks[0].fx[0].state;
            dock.setParam (101, 0, 0.25f);
            dock.capture (s);
            const bool less = far (render (s, 0, 20000).first, dl, 0.5f) < 1e-6f;
            dock.takeTurned (101);
            dock.setState (101, full);
            for (int k = 0; k < 5; ++k) { dock.tick(); QTest::qWait (20); }
            check (less && dock.state (101) == Dock::ready && dock.param (101, 0, p) && near (p.value, 1, 1e-3) && far (render (s, 0, 20000).first, dl, 2) < 1e-6f && ! dock.takeTurned (101), "des reglages d'avant, sans le fermer ; ce n'est pas un geste" + how);
            s.tracks[0].fx.push_back (plug ("Late", 102));
            dock.follow (s);
            wait();
            check (far (render (s, 0, 20000).first, dl, 2) < 1e-6f, "un plugin qui retarde de 300 : compense, a l'echantillon pres" + how);
            edit::Song two = s;
            two.mixing = true;
            two.tracks.push_back (dry.tracks[0]);
            two.tracks[1].id = 7;
            check (far (render (two, 0, 20000).first, dl, 3) < 1e-5f, "une autre piste reste en place" + how);
            const auto e1 = with ({ plug ("Echo", 103) }).first;
            check (far (e1, dl) > 0.1f && far (render (s, 0, 20000).first, e1) < 1e-6f, "Echo : deux exports pareils, le premier ne laisse rien dans le second" + how);
            s.tempo = 90;
            const auto [b1, b2] = with ({ plug ("Beat", 104) });
            check (near (b1[5000], 0.09, 1e-4) && near (b2[19999] * 100, 19968 / 48000.0 * 1.5, 0.01), "il connait le tempo et la place" + how);
            s.tempo = 120;
            const auto m1 = with ({ plug ("Mono", 105) });
            check (far (m1.first, m1.second) < 1e-6f && far (m1.first, dl) < 0.5f, "un plugin mono sort des deux cotes" + how);
            const auto n1 = with ({ plug ("Broken", 106) }).first;
            check (! n1.empty() && far (n1, std::vector<float> (20000, 0.0f)) < 1e-9f, "un plugin qui rend n'importe quoi : silence, pas de bruit" + how);
            const auto lock = with ({ plug ("Locked", 107) }).first;
            check (dock.state (107) == Dock::failed && dock.error (107) == "no licence" && far (lock, dl) < 1e-6f, "un plugin qui ne s'ouvre pas : on sait pourquoi, et le son passe" + how);
            s.tracks[0].fx = { plug ("Gain", 101) };
            dock.follow (s);
            check (dock.state (101) == Dock::ready && far (render (s, 0, 20000).first, dl, 2) < 1e-6f, "retire puis remis (Undo) : il est encore ouvert, avec son reglage" + how);
            // Une autre frequence
            edit::Song slow = s;
            for (auto& x : slow.tracks) x.sound.rate = 44100;
            dock.follow (slow);
            check (! render (slow, 0, 5000).first.empty(), "une autre frequence" + how);
            dock.closeAll();
        }
        dock.setRules (plugins::helper().toStdString(), true, { "Fake|Gain" });
        {
            edit::Song s = dry;
            s.tracks[0].fx = { plug ("Gain", 201), plug ("Bomb", 202) };
            dock.follow (s);
            wait();
            check (far (render (s, 0, 20000).first, dl) < 1e-6f, "l'un dans l'appli, l'autre a part");
            dock.crashForTests (202);
            check (until ([&] { dock.tick(); return dock.state (202) == Dock::crashed; }) && dock.state (201) == Dock::ready, "un plugin plante : les autres continuent");
            check (far (render (s, 0, 20000).first, dl) < 1e-6f, "le son passe sans lui");
            dock.again (202);
            wait();
            check (dock.state (202) == Dock::ready, "Restart");
            edit::Song loud = s;
            loud.tracks[0].volume = 0;
            dock.setParam (201, 0, 1.0f);                                       // 0,6 : pas encore
            audio::Format f;
            float peak = 0;
            check (audio::save (loud, 0, 48000, (tmp.path() + "/calm.wav").toStdString(), f, peak, [] (double) { return true; }).empty(), "l'export passe");
            loud.tracks[0].fx = { plug ("Gain", 201), plug ("Gain", 203), plug ("Bomb", 202) };
            dock.follow (loud);
            wait();
            dock.setParam (203, 0, 1.0f);                                       // 1,2 : Bomb plante
            const auto error = audio::save (loud, 0, 48000, (tmp.path() + "/boom.wav").toStdString(), f, peak, [] (double) { return true; });
            check (QString::fromStdString (error).contains ("Bomb") && ! QFile::exists (tmp.path() + "/boom.wav"), "il plante pendant l'export : pas de fichier faux, et on dit qui : " + QString::fromStdString (error));
            until ([&] { dock.tick(); return dock.state (202) == Dock::crashed; });
            dock.closeAll();
        }
        check (hashOf (dawList) == before, "la liste de DAW Pulses n'a pas change");

        // La fenetre
        QSettings().remove ("plugins/ownProcess");
        const QString folder = tmp.path() + "/Plug.fuzzy";
        int id = 0;
#ifdef Q_OS_MACOS
        const bool screen = true;
#else
        const bool screen = qEnvironmentVariableIsSet ("DISPLAY");
#endif
        {
            EditorWindow w;
            QString asked;
            int answer = 0;
            w.ask = [&] (const QString& t, const QString& x, const QStringList& l) { asked = t + " / " + x; const auto lost = l.indexOf ("Discard Edits"); return lost >= 0 ? (int) lost : answer; };
            w.resize (1280, 720);
            w.show();
            w.openFile (tmp.path() + "/plug.wav");
            until ([&] { return w.hasSound(); });
            w.act.fx->trigger();
            w.fxPanel->slots_[0]->click();
            w.picker->showTab (PluginPicker::others);
            check (w.picker->isVisible() && w.picker->count() == 9 && w.picker->from->text().contains ("DAW Pulses"), "la liste : " + w.picker->from->text());
            w.picker->search->setText ("mill ga");
            check (w.picker->count() == 1, "chercher par nom et par marque");
            const auto row = w.picker->list->visualItemRect (w.picker->list->currentItem());
            QTest::mouseClick (w.picker->list->viewport(), Qt::LeftButton, {}, { row.left() + 18, row.center().y() });
            check (w.picker->isVisible() && plugins::has (plugins::kFavorites, info ("Gain").key()), "l'etoile : un favori, la liste reste ouverte");
            w.picker->search->clear();
            QTest::qWait (30);
            w.picker->grab().save (shots + "/plugin_pick.png");
            w.picker->showTab (PluginPicker::favorites);
            check (w.picker->count() == 1, "Favorites");
            w.picker->take (0);
            id = w.song().tracks[0].fx.empty() ? 0 : w.song().tracks[0].fx[0].id;
            check (id != 0 && w.fxButton->text() == "FX 1" && w.act.undo->isEnabled(), "ajoute, avec Undo");
            check (until ([&] { return dock.state (id) == Dock::ready; }) && until ([&] { return w.fxPanel->knobs.size() == 8; }), "ouvert ; ses 8 premiers reglages (4a)");
            if (screen) check (until ([&] { return dock.windowOpen (id); }, 3000), "sa fenetre s'ouvre toute seule (5a)");
            QTest::qWait (300);
            w.grab().save (shots + "/plugin_panel.png");
            auto* gain = static_cast<QSlider*> (w.fxPanel->knobs[0].set);
            gain->setValue (800);
            Dock::Param p;
            check (dock.param (id, 0, p) && near (p.value, 0.8, 1e-3) && w.fxPanel->knobs[0].value->text() == "80 %", "un curseur regle le plugin");
            static_cast<QPushButton*> (w.fxPanel->knobs[1].set)->click();
            check (dock.param (id, 1, p) && p.value < 0.5f, "un bouton aussi");
            w.fxPanel->bypass->click();
            check (! w.song().tracks[0].fx[0].on && dock.state (id) == Dock::ready, "Bypass : il reste ouvert");
            w.fxPanel->bypass->click();
            check (w.song().tracks[0].fx[0].state != nullptr && QString::fromStdString (*w.song().tracks[0].fx[0].state).size() > 3, "chaque geste emporte ses reglages");
            w.fxPanel->drop->click();
            w.act.undo->trigger();
            check (w.song().tracks[0].fx.size() == 1 && dock.state (id) == Dock::ready && dock.param (id, 0, p) && near (p.value, 0.8, 1e-3), "Remove puis Undo : il revient tel quel");

            // AE6b : chaque reglage a son Undo (1a), et le plugin ne se ferme pas
            const auto gainNow = [&] { Dock::Param q; return dock.param (id, 0, q) ? std::round (q.value * 1000) / 1000 : -1.0; };
            const auto tip = [&] { return w.act.undo->toolTip(); };
            auto* turn = [&] { until ([&] { return w.fxPanel->knobs.size() == 8; }); return static_cast<QSlider*> (w.fxPanel->knobs[0].set); }();
            QTest::qWait (1100);
            turn->setValue (700);
            QTest::qWait (300);
            turn->setValue (650);
            check (w.unsaved() && ! tip().contains ("Settings of"), "pendant qu'on tourne : pas encore d'etape");
            check (until ([&] { return tip().contains (QString::fromUtf8 ("Settings of “Gain”")); }, 3000), "une seconde sans bouger : une etape : " + tip());
            turn->setValue (400);
            until ([&] { return ! w.act.redo->isEnabled() && tip().contains ("Settings of"); });
            QTest::qWait (1300);
            turn->setValue (300);
            w.act.undo->trigger();
            check (near (gainNow(), 0.4) && dock.state (id) == Dock::ready, QString ("Undo juste apres le geste : il compte deja (%1)").arg (gainNow()));
            w.act.undo->trigger();
            check (near (gainNow(), 0.65), QString ("encore (%1)").arg (gainNow()));
            w.act.undo->trigger();
            check (near (gainNow(), 0.8), QString ("et avant (%1)").arg (gainNow()));
            QTest::qWait (1500);
            check (w.act.redo->isEnabled(), "Undo n'est pas pris pour un geste");
            w.act.redo->trigger();
            w.act.redo->trigger();
            check (near (gainNow(), 0.4), QString ("Redo (%1)").arg (gainNow()));
            w.act.undo->trigger();
            w.act.undo->trigger();
            check (near (gainNow(), 0.8), "retour");
            {
                // Annuler autre chose ne touche pas aux reglages du plugin
                until ([&] { return w.fxPanel->knobs.size() == 8; });
                w.fxPanel->bypass->click();
                static_cast<QSlider*> (w.fxPanel->knobs[0].set)->setValue (500);
                QTest::qWait (1200);
                w.act.undo->trigger();
                check (near (gainNow(), 0.8) && ! w.song().tracks[0].fx[0].on, "Undo : d'abord le reglage");
                w.act.undo->trigger();
                check (near (gainNow(), 0.8) && w.song().tracks[0].fx[0].on, "puis Bypass");
                // Les deux d'un coup : le reglage en attente a son etape, avant l'autre
                static_cast<QSlider*> (w.fxPanel->knobs[0].set)->setValue (500);
                w.fxPanel->bypass->click();
                w.act.undo->trigger();
                check (near (gainNow(), 0.5) && w.song().tracks[0].fx[0].on && tip().contains ("Settings of"), "un reglage puis Bypass aussitot : deux etapes");
                w.act.undo->trigger();
                check (near (gainNow(), 0.8), "dans le bon ordre");
            }
            {
                // Et le son suit
                edit::Song g = w.song();
                check (far (render (g, 0, 20000).first, dl, 1.6f) < 1e-3f, "le son est bien celui du reglage retrouve");
            }

            // Dupliquer la piste, copier les effets
            w.act.addTrack->trigger();
            w.chooseTrack (0);
            w.act.copyTrack->trigger();
            const int twin = w.song().tracks[1].fx.empty() ? 0 : w.song().tracks[1].fx[0].id;
            until ([&] { return dock.state (twin) == Dock::ready; });
            check (twin != 0 && twin != id && dock.param (twin, 0, p) && near (p.value, 0.8, 1e-3), "Duplicate Track : un autre plugin, memes reglages");
            w.act.undo->trigger();
            w.act.undo->trigger();

            // Enregistrer
            w.askProject = [&] (const QString&) { return folder; };
            w.saveProject();
            until ([&] { return ! w.job.running() && ! w.unsaved(); });
            check (QFile::exists (folder + "/project.json") && ! w.unsaved(), "enregistre");
            QTest::qWait (150);
            check (! w.unsaved(), "et il le reste");
            until ([&] { return w.fxPanel->knobs.size() == 8; });
            static_cast<QSlider*> (w.fxPanel->knobs[0].set)->setValue (600);
            check (w.unsaved() && w.windowTitle().contains ("not saved"), "un reglage du plugin compte comme une modification");
            w.saveProject();
            until ([&] { return ! w.job.running() && ! w.unsaved(); });

            // Plante, pendant que la fenetre est ouverte
            dock.crashForTests (id);
            check (until ([&] { return w.fxPanel->retry != nullptr && dock.state (id) == Dock::crashed; }) && w.messageNow().contains ("“Gain” stopped working"), "plante : " + w.messageNow());
            QTest::qWait (30);
            w.grab().save (shots + "/plugin_stopped.png");
            check (w.fxPanel->slots_[0]->text().contains ("stopped"), "la case le dit");
            answer = 1;
            w.runExport = [&] (ExportDialog& d) { d.setFolder (tmp.path() + "/plugout"); d.accept(); return true; };
            QDir().mkpath (tmp.path() + "/plugout");
            w.exportSound();
            check (asked.contains ("“Gain” is not working") && ! w.job.running() && QDir (tmp.path() + "/plugout").entryList (QDir::Files).isEmpty(), "exporter sans lui : demande d'abord");
            w.fxPanel->retry->click();
            check (until ([&] { return dock.state (id) == Dock::ready; }) && dock.param (id, 0, p) && near (p.value, 0.6, 1e-3), "Restart : ses derniers reglages");
            w.exportSound();
            check (until ([&] { return ! w.job.running() && QDir (tmp.path() + "/plugout").entryList (QDir::Files).size() == 1; }), "l'export, avec lui");
            const auto made = source (tmp.path() + "/plugout/" + QDir (tmp.path() + "/plugout").entryList (QDir::Files).value (0));
            edit::Song again = dry;
            if (made) again.tracks[0].sound.pieces[0].source = made;
            check (made && far (render (again, 0, 20000).first, dl, 1.2f) < 1e-4f, "et c'est bien son son dans le fichier");

            // Plugin Settings
            w.runPlugins = [&] (PluginDialog& d)
            {
                d.show();
                QTest::qWait (30);
                d.grab().save (shots + "/plugin_settings.png");
                check (d.table->rowCount() == 9 && d.now->text().contains ("The list of DAW Pulses: 9 effects") && ! d.find->isEnabled(), "Plugin Settings : " + d.now->text());
                auto* use = d.table->cellWidget (0, 0)->findChild<QCheckBox*>();
                use->click();
                check (plugins::usable().size() == 8, "decoche : il sort de la liste");
                use->click();
                d.source->button (plugins::own)->click();
                check (d.find->isEnabled() && d.table->rowCount() == 2, "Own search : notre liste");
                d.source->button (plugins::automatic)->click();
                d.own->click();
                return d.rulesChanged;
            };
            w.act.plugins->trigger();
            check (! plugins::ownProcess() && until ([&] { return dock.state (id) == Dock::ready; }) && dock.anyInside() && dock.param (id, 0, p) && near (p.value, 0.6, 1e-3), "« Each in its own process » eteint : il passe dans l'appli, memes reglages");
            plugins::setOwnProcess (true);
            w.close();
        }
        // Rouvrir ; puis sur un ordinateur ou il n'est pas
        {
            EditorWindow w;
            w.ask = [] (const QString&, const QString&, const QStringList& l) { return (int) std::max<qsizetype> (0, l.indexOf ("Discard Edits")); };
            w.resize (1280, 720);
            w.show();
            w.openFile (folder);
            until ([&] { return w.hasSound() && ! w.song().tracks[0].fx.empty() && dock.state (w.song().tracks[0].fx[0].id) == Dock::ready; });
            Dock::Param p;
            check (w.hasSound() && dock.param (w.song().tracks[0].fx[0].id, 0, p) && near (p.value, 0.6, 1e-3) && ! w.unsaved(), "le projet rouvert : le plugin revient avec ses reglages");
            QFile f (folder + "/project.json");
            f.open (QIODevice::ReadOnly);
            QByteArray text = f.readAll();
            f.close();
            check (text.contains ("\"montage\"") && ! text.contains ("\"song\""), "une 0.11.0 refuse ce projet au lieu de perdre le plugin");
            text.replace ("name=\\\"Gain", "name=\\\"Gone").replace ("format=\\\"Fake", "format=\\\"VST3").replace ("file=\\\"Gain", "file=\\\"/nowhere/Gain.vst3").replace ("\"format\": \"Fake\"", "\"format\": \"VST3\"");
            put (folder + "/project.json", QString::fromUtf8 (text));
            w.openFile (folder);
            until ([&] { return ! w.job.running() && w.hasSound() && dock.state (w.song().tracks[0].fx[0].id) == Dock::failed; });
            w.act.fx->trigger();
            QTest::qWait (350);
            w.grab().save (shots + "/plugin_missing.png");
            QString words;
            for (auto* l : w.fxPanel->findChildren<QLabel*>()) if (l->isVisible()) words += l->text() + " ";
            check (words.contains ("is not on this computer") && w.song().tracks[0].fx[0].state != nullptr, "absent : c'est dit, et ses reglages restent dans le projet");

            // AE6b, 2a : pas de VST3 ici (il a change de nom), mais l'autre format
            text.replace ("name=\\\"Gone", "name=\\\"Gain");
            put (folder + "/project.json", QString::fromUtf8 (text));
            w.openFile (folder);
            until ([&] { return ! w.job.running() && w.hasSound() && dock.state (w.song().tracks[0].fx[0].id) == Dock::failed; });
            w.showFx (EditorWindow::trackFx);
            QTest::qWait (350);
            w.grab().save (shots + "/plugin_twin.png");
            const int old = w.song().tracks[0].fx[0].id;
            check (w.fxPanel->other != nullptr && w.fxPanel->other->text() == "Use the Fake Version" && w.song().tracks[0].fx[0].plug->format == "VST3", "le meme dans l'autre format : un bouton, rien tout seul");
            if (w.fxPanel->other != nullptr) w.fxPanel->other->click();
            const int fresh = w.song().tracks[0].fx[0].id;
            check (fresh != old && w.song().tracks[0].fx[0].plug->format == "Fake" && until ([&] { return dock.state (fresh) == Dock::ready; }), "un clic : il s'ouvre");
            w.act.undo->trigger();
            check (w.song().tracks[0].fx[0].id == old && w.song().tracks[0].fx[0].plug->format == "VST3" && w.song().tracks[0].fx[0].state != nullptr, "Undo : l'ancien, avec ses reglages");
            w.close();
        }
        {
            // Le meme format, range ailleurs
            const QString real = tmp.path() + "/Plug-Ins/Gain.vst3";
            put (real, "x");
            const auto at = [] (const QString& n, const QString& file, const QString& uid, const QString& maker) { return QString ("<PLUGIN name=\"%1\" format=\"Fake\" manufacturer=\"%4\" file=\"%2\" uniqueId=\"%3\" isInstrument=\"0\"/>").arg (n, file, uid, maker); };
            put (dawList, "<KNOWNPLUGINS>" + at ("Gain", tmp.path() + "/gone/Gain.vst3", "7a", "North Audio") + at ("Gain", real, "7a", "North Audio") + at ("Warm", real, "1", "Old Mill") + "</KNOWNPLUGINS>");
            const QString lost = at ("Gain", "/nowhere/Gain.vst3", "7a", "North Audio");
            check (plugins::locate (lost, "North Audio").contains (real), "un plugin range ailleurs est retrouve");
            check (plugins::locate (at ("Warm", "/nowhere/Warm.vst3", "99", "Old Mill"), "Old Mill").contains (real), "une autre version : par son nom et sa marque");
            const QString other = at ("Warm", "/nowhere/Warm.vst3", "99", "Zed");
            check (plugins::locate (other, "Zed") == other, "le meme nom d'une autre marque : non");
            const QString here = at ("Gain", real, "55", "North Audio"), unit = at ("Gain", "AudioUnit:Effects/aufx,gain,nrth", "55", "North Audio");
            check (plugins::locate (here, "North Audio") == here && plugins::locate (unit, "North Audio") == unit, "s'il est la, ou un AU : rien ne change");
            put (dawList, "<KNOWNPLUGINS><PLUGIN name=\"FabFilter Pro-Q 3\" format=\"VST3\" manufacturer=\"FabFilter\" file=\"/a\" isInstrument=\"0\"/><PLUGIN name=\"Pro-Q 2\" format=\"AudioUnit\" manufacturer=\"FabFilter\" file=\"/b\" isInstrument=\"0\"/></KNOWNPLUGINS>");
            check (plugins::twin ("Pro-Q 3", "FabFilter", "AudioUnit").format == "VST3" && plugins::twin ("Pro-Q 3", "FabFilter", "VST3").name.isEmpty() && plugins::twin ("Pro-Q 4", "FabFilter", "AudioUnit").name.isEmpty(), "l'autre format : meme nom, a la marque pres");
            put (dawList, "<KNOWNPLUGINS>" + at ("Gain", real, "7a", "North Audio") + "</KNOWNPLUGINS>");
            edit::Song s = dry;
            s.tracks[0].fx = { { 900, edit::kPlugin, {}, true, 0, std::make_shared<const edit::Plug> (edit::Plug { "Gain", "North Audio", "Fake", lost.toStdString() }), nullptr } };
            EditorWindow keeper;                      // c'est la fenetre qui dit ou chercher
            dock.follow (s);
            wait();
            check (dock.state (900) == Dock::ready && s.tracks[0].fx[0].plug->xml == lost.toStdString(), "il s'ouvre, et le projet ne change pas");
            edit::Song none = dry;
            dock.follow (none);
        }
        for (const char* k : { "plugins/favorites", "plugins/tab", "plugins/source" }) QSettings().remove (k);
        qunsetenv ("FUZZY_PLUGIN_HELPER");
        qputenv ("FUZZY_DAW_PLUGINS", (tmp.path() + "/none.xml").toUtf8());
    }
    section ("La vue Mixer (AE7a)");
    {
        bool smooth = true;
        for (double db = -59.9; db <= 6; db += 0.1) smooth = smooth && near (faderLevel (faderPlace (db)), db, 1e-6) && faderPlace (db) > faderPlace (db - 0.1);
        check (smooth && near (faderPlace (-60), 0) && near (faderPlace (6), 1) && faderPlace (0) > 0.8, "la course du fader : aller et retour exacts, plus large pres de 0 dB");
        {
            // Le vumetre d'une piste, apres son volume et son pan
            edit::Song s = edit::single ({ { edit::Piece {} }, 48000, 2, {} });
            s.mixing = true;
            s.tracks.push_back (s.tracks[0]);
            s.tracks.push_back (s.tracks[0]);
            for (int i = 0; i < 3; ++i) s.tracks[(size_t) i].id = i + 1;
            s.tracks[1].volume = -6;
            s.tracks[1].pan = 1;
            s.tracks[2].mute = true;
            Desk desk (s);
            float l[kChunk], r[kChunk];
            desk.run (l, r, kChunk, 0, [] (size_t, float* x, float* y, int n) { for (int i = 0; i < n; ++i) x[i] = y[i] = i == 7 ? -0.5f : 0.1f; });
            const auto a = desk.peak (0), b = desk.peak (1), c = desk.peak (2);
            check (near (a.first, 0.5, 1e-6) && near (b.first, 0) && near (b.second, 0.5 * edit::gainOf (-6), 1e-4) && near (c.first, 0), "la crete de chaque piste : volume, pan et Mute compris");
            check (near (desk.peak (0).first, 0) && near (desk.peak (9).first, 0), "elle repart de zero a chaque lecture");
        }
        QSettings().remove ("mixer/detached");
        QSettings().remove ("mixer/place");
        const auto tone = [&] (const char* n) { return writeWav (tmp.path() + "/Mixer/" + n + ".wav", 96000, 1, 48000, [] (Frames i, int) { return 0.4f * std::sin (0.02f * (float) i); }); };
        EditorWindow w;
        w.ask = [] (const QString&, const QString&, const QStringList& l) { return (int) std::max<qsizetype> (0, l.indexOf ("Discard Edits")); };
        w.resize (1280, 720);
        w.show();
        w.openFile (tone ("1 Voice"));
        until ([&] { return w.hasSound(); });
        w.act.mixer->trigger();
        check (! w.mixerShown() && ! w.act.mixer->isEnabled() && w.waves->isVisible(), "un son seul : pas de Mixer");
        w.insertTracks ({ tone ("2 Guest"), tone ("3 Music") }, 0);
        until ([&] { return ! w.job.running() && w.song().tracks.size() == 3; });
        QTest::qWait (30);
        check (w.mixerButton->isVisible() && w.mixerButton->y() < 10 && w.mixerButton->x() > 150 && w.mixerButton->mapTo (w.heads, QPoint (w.mixerButton->width(), 0)).x() <= w.heads->width(), "le bouton Mixer est a cote de + Track et All Tracks");
        w.grab().save (shots + "/mixer_button.png");
        w.mixerButton->click();
        QTest::qWait (30);
        check (w.mixerShown() && w.mixer->isVisible() && ! w.waves->isVisible() && ! w.tools->isVisible() && w.mixer->strips.size() == 3, "le Mixer prend la place des ondes et des outils (1a)");
        const auto strip = [&] (size_t i) { return w.mixer->strips[i]; };
        check (w.mixer->waves->x() < w.mixer->here->x() && w.mixer->here->x() < w.mixer->detach->x() && w.mixer->detach->x() < w.mixer->add->x(), "Waves, Mixer, Detach, puis + Track");
        check (strip (1)->name == "2 Guest" && near (strip (1)->volume->value(), 1000 * faderPlace (0), 1), "une voie par piste");

        // Le fader : en direct, puis une etape d'Undo
        strip (1)->volume->setSliderDown (true);
        strip (1)->volume->setValue (500);
        check (strip (1)->value->text() == "-12.0 dB" && near (w.song().tracks[1].volume, 0), "pendant le geste : affiche, pas encore dans l'historique");
        strip (1)->volume->setSliderDown (false);
        check (near (w.song().tracks[1].volume, -12) && near (w.heads->heads[1]->volume->value(), -120), "lache : -12 dB, aussi sur la tete de la piste");
        w.act.undo->trigger();
        check (near (w.song().tracks[1].volume, 0) && near (strip (1)->volume->value(), 1000 * faderPlace (0), 1), "Undo : le fader revient");
        w.setMix ("x", [] (edit::Song& s) { s.tracks[1].volume = -7.3; });
        emit strip (1)->volume->sliderReleased();
        check (near (w.song().tracks[1].volume, -7.3) && strip (1)->value->text() == "-7.3 dB", "toucher un fader sans le bouger garde la valeur exacte");
        QTest::mouseDClick (strip (1)->volume, Qt::LeftButton, {}, { strip (1)->volume->width() / 2, 10 });
        check (near (w.song().tracks[1].volume, 0), "double-clic : 0 dB");
        strip (2)->pan->setValue (40);
        check (near (w.song().tracks[2].pan, 0.4), "pan");
        strip (0)->mute->click();
        strip (2)->solo->click();
        strip (1)->arm->click();
        check (w.song().tracks[0].mute && w.song().tracks[2].solo && strip (1)->arm->isChecked() && w.heads->heads[1]->arm->isChecked(), "M, S et R");
        strip (0)->mute->click();
        strip (2)->solo->click();
        strip (1)->arm->click();
        w.mixer->master->volume->setValue ((int) std::lround (1000 * faderPlace (-3)));
        check (near (w.song().master, -3, 0.11), "le fader du Master");

        // Choisir, renommer, plusieurs pistes
        QTest::mouseClick (strip (0), Qt::LeftButton, {}, { 20, 14 });
        QTest::mouseClick (strip (2), Qt::LeftButton, Qt::ShiftModifier, { 20, 14 });
        check (w.several() && w.targets().size() == 3, "Shift + clic sur un nom : plusieurs pistes");
        QTest::mouseClick (strip (0), Qt::LeftButton, {}, { 20, 14 });
        w.askName = [] (const QString&, const QString&) { return QString ("Lead"); };
        QTest::mouseDClick (strip (0), Qt::LeftButton, {}, { 20, 14 });
        check (w.song().tracks[0].name == "Lead" && strip (0)->name == "Lead", "double-clic : Rename");

        // Les effets, depuis une case
        strip (1)->slots_[0]->click();
        check (w.picker->isVisible() && w.fxShown() == EditorWindow::trackFx && w.track() == 1, "une case vide ouvre la liste des effets");
        w.picker->showTab (PluginPicker::fuzzy);
        w.picker->take (0);
        strip (1)->slots_[1]->click();
        w.picker->showTab (PluginPicker::fuzzy);
        w.picker->take (4);
        check (w.song().tracks[1].fx.size() == 2 && strip (1)->slots_[0]->text() == "Compressor" && strip (1)->slots_[1]->text() == "Reverb" && w.fxPanel->chosen() == 1, "deux effets, dans leurs cases");
        w.mixer->master->slots_[0]->click();
        w.picker->showTab (PluginPicker::fuzzy);
        w.picker->take (5);
        check (w.song().masterFx.size() == 1 && w.fxShown() == EditorWindow::masterFx, "le Master aussi");
        strip (1)->slots_[0]->click();
        check (w.fxShown() == EditorWindow::trackFx && w.fxPanel->chosen() == 0 && w.fxPanel->isVisible(), "une case pleine montre ses reglages");
        w.togglePlay();
        QTest::qWait (120);
        check (strip (1)->meter->level (0) > 0.1 && w.mixer->master->meter->level (0) > 0.1, "les vumetres bougent");
        w.grab().save (shots + "/mixer_fx.png");
        w.stopPlaying();
        check (strip (1)->volume->height() > 60, QString ("avec le panneau des effets, il reste %1 points de fader").arg (strip (1)->volume->height()));
        strip (1)->slots_[0]->click();
        check (w.fxShown() == EditorWindow::noFx, "une seconde fois : ferme");
        QTest::qWait (30);
        w.grab().save (shots + "/mixer.png");

        // Un reglage de fondu : les ondes reviennent
        w.act.fadeOut->trigger();
        check (! w.mixerShown() && w.waves->isVisible() && w.tools->isVisible(), "Fade Out revient aux ondes");
        w.act.fadeOut->trigger();

        // Detache
        w.showMixer (true);
        w.mixer->detach->click();
        QTest::qWait (50);
        check (w.mixerShown() && w.mixerWindow->isVisible() && w.waves->isVisible() && w.tools->isVisible() && w.mixer->window() == w.mixerWindow, "Detach : sa fenetre, et les ondes reviennent");
        check (QSettings().value ("mixer/detached").toBool() && ! w.mixer->waves->isVisible() && w.mixer->detach->text() == "Put Back", "c'est retenu");
        strip (1)->slots_[1]->click();
        QTest::qWait (50);
        check (w.fxPanel->isVisible() && w.fxPanel->QWidget::window() == w.mixerWindow, "les effets s'ouvrent dans la fenetre du Mixer (6a)");
        w.mixerWindow->grab().save (shots + "/mixer_window.png");
        bool space = false;
        for (QAction* a : w.mixerWindow->actions()) space |= a == w.act.play;
        check (space && w.mixerWindow->actions().contains (w.act.undo), "Espace et Undo marchent aussi dans cette fenetre");
        w.act.mixer->trigger();
        check (! w.mixerWindow->isVisible() && w.fxPanel->QWidget::window() == &w, "X la cache ; le panneau des effets revient dans la fenetre principale");
        w.act.mixer->trigger();
        check (w.mixerWindow->isVisible(), "X : elle revient detachee");
        w.mixerWindow->close();
        QTest::qWait (20);
        check (! w.mixerWindow->isVisible() && ! w.mixerShown() && w.mixer->window() == &w && w.waves->isVisible() && ! QSettings().value ("mixer/detached").toBool(), "fermer la fenetre : le Mixer revient a sa place");
        w.act.mixer->trigger();
        check (w.mixerShown() && ! w.waves->isVisible() && ! w.mixerWindow->isVisible(), "et X l'ouvre de nouveau a la place des ondes");
        w.mixer->detach->click();
        w.mixer->detach->click();
        check (w.mixerShown() && ! w.mixerWindow->isVisible() && w.mixer->isVisible() && ! w.waves->isVisible(), "Put Back");

        // Seize pistes : le Master reste visible
        while (w.song().tracks.size() < 16) w.mixer->add->click();
        QTest::qWait (50);
        const QRect m = { w.mixer->master->mapTo (&w, QPoint()), w.mixer->master->size() };
        check (w.mixer->strips.size() == 16 && w.rect().contains (m) && w.mixer->room->horizontalScrollBar()->maximum() > 0, "16 pistes : elles defilent, le Master reste a droite");
        const QRect last { strip (15)->mapTo (w.mixer->room->viewport(), QPoint()), strip (15)->size() };
        check (w.track() == 15 && w.mixer->room->viewport()->rect().contains (last.center()), "la piste choisie est amenee a l'ecran");
        w.grab().save (shots + "/mixer_16.png");
        w.wave->select (0, 0);
        w.openFile (tone ("4 Alone"));
        until ([&] { return w.song().tracks.size() == 1; });
        check (! w.mixerShown() && w.waves->isVisible() && w.tools->isVisible(), "un autre son, seul : les ondes");
        w.close();
    }
    section ("Backspace sur les pistes, Open Recent (AE7a1)");
    {
        QSettings().remove ("mixer/detached");
        QSettings().remove ("recent");
        const auto tone = [&] (const QString& n) { return writeWav (tmp.path() + "/Erase/" + n + ".wav", 96000, 1, 48000, [] (Frames i, int) { return 0.4f * std::sin (0.02f * (float) i); }); };
        EditorWindow w;
        QString asked, text;
        QStringList buttons;
        int answer = 1, times = 0;
        const auto question = [&] (const QString& t, const QString& x, const QStringList& l) { asked = t; text = x; buttons = l; ++times; return answer; };
        w.ask = question;
        w.resize (1280, 720);
        w.show();
        w.activateWindow();
        const auto recent = [&] { w.fillRecent(); QStringList l; for (QAction* a : w.recentMenu->actions()) if (! a->isSeparator()) l << a->text(); return l; };
        check (recent() == QStringList ({ "(nothing yet)", "Clear Menu" }) && ! w.recentMenu->actions().last()->isEnabled(), "Open Recent, vide");
        w.openFile (tone ("1 Voice"));
        until ([&] { return w.hasSound(); });
        const auto back = [&] { QTest::keyClick (&w, Qt::Key_Backspace); QTest::qWait (5); };
        back();
        check (w.song().length() == 96000, "un son seul, rien de choisi : Backspace ne fait rien");
        w.insertTracks ({ tone ("2 Guest"), tone ("3 Music"), tone ("4 Noise") }, 0);
        until ([&] { return ! w.job.running() && w.song().tracks.size() == 4; });
        QTest::qWait (30);
        const auto names = [&] { QString n; for (const auto& t : w.song().tracks) n += QString::fromStdString (t.name).left (1); return n; };
        const auto head = [&] (size_t i, Qt::KeyboardModifiers k = {}) { QTest::mouseClick (w.heads->heads[i], Qt::LeftButton, k, { 20, 12 }); };
        const auto inWave = [&] (int lane, double at) { return QPoint ((int) w.wave->xOf (at), (int) (w.wave->laneTop (lane) + w.wave->laneHeight (lane) * 0.7)); };
        back();
        check (names() == "1234" && ! w.act.del->isEnabled() && times == 0, "aucun nom clique : rien");

        // Une piste avec du son : une question
        head (1);
        check (w.aimsAtTracks() && w.act.del->isEnabled() && w.act.del->text() == "Delete Track", "un clic sur le nom : Backspace vise la piste");
        w.grab().save (shots + "/erase_one.png");
        back();
        check (names() == "1234" && times == 1 && asked == QString::fromUtf8 ("Delete “2 Guest”?") && buttons == QStringList ({ "Delete Track", "Cancel" }), "du son dessus : une question, Cancel ne change rien (2b)");
        answer = 0;
        back();
        check (names() == "134" && times == 2 && ! w.aimsAtTracks(), "Delete Track : supprimee");
        back();
        check (names() == "134" && times == 2, "un second appui ne supprime pas la suivante");
        w.act.undo->trigger();
        check (names() == "1234", "Undo la ramene");

        // Plusieurs
        head (1);
        head (3, Qt::ControlModifier);
        w.grab().save (shots + "/erase_two.png");
        back();
        check (names() == "13" && asked == "Delete 2 tracks?" && times == 3, "deux pistes choisies : une seule question, les deux partent");
        w.act.undo->trigger();
        check (names() == "1234", "un seul Undo");

        // Le dernier clic decide (1a)
        w.act.range->trigger();
        head (2);
        QTest::mousePress (w.wave, Qt::LeftButton, {}, inWave (2, 20000));
        QTest::mouseMove (w.wave, inWave (2, 50000));
        QTest::mouseRelease (w.wave, Qt::LeftButton, {}, inWave (2, 50000));
        check (! w.aimsAtTracks() && w.wave->hasSelection() && w.act.del->text() == "Delete", "une partie choisie dans les ondes : Backspace la vise");
        const int before = times;
        back();
        check (names() == "1234" && times == before && edit::clips (w.song().tracks[2].sound).size() == 3, "elle seule est effacee, sans question");
        back();
        check (names() == "1234" && times == before, "encore Backspace : jamais la piste");
        w.act.undo->trigger();
        check (w.wave->hasSelection(), "la partie est de nouveau choisie");
        head (2);
        check (w.aimsAtTracks(), "puis un clic sur le nom : la piste");
        QTest::mouseClick (w.wave, Qt::LeftButton, {}, inWave (2, 70000));
        check (! w.aimsAtTracks(), "un clic dans les ondes : plus la piste");
        head (2);
        w.act.none->trigger();
        check (! w.aimsAtTracks(), "Esc aussi");
        w.act.range->setChecked (false);
        w.act.move->trigger();

        // Une piste vide : sans question ; toutes : refuse
        w.addTrack();
        check (! w.aimsAtTracks(), "une piste ajoutee n'est pas visee");
        head (4);
        const int quiet = times;
        QTest::keyClick (&w, Qt::Key_Delete);
        check (names() == "1234" && times == quiet, "une piste vide : sans question, la touche Suppr aussi");
        head (0);
        head (3, Qt::ShiftModifier);
        back();
        check (names() == "1234" && times == quiet && w.messageNow().contains ("One track at least"), "toutes : il en reste toujours une");
        w.act.none->trigger();

        // Dans le Mixer
        head (0);
        w.wave->select (1000, 9000);
        w.aim (false);
        w.showMixer (true);
        QTest::qWait (20);
        check (! w.act.del->isEnabled(), "dans le Mixer, Backspace n'efface pas un son qu'on ne voit pas");
        QTest::mouseClick (w.mixer->strips[1], Qt::LeftButton, {}, { 20, 14 });
        check (w.aimsAtTracks() && w.act.del->isEnabled(), "un clic sur une voie");
        w.grab().save (shots + "/erase_mixer.png");
        w.mixer->strips[1]->slots_[0]->click();
        w.picker->hide();
        w.activateWindow();
        QTest::qWait (30);
        check (! w.aimsAtTracks(), "un clic sur une case d'effet : plus la piste");
        QTest::mouseClick (w.mixer->strips[1], Qt::LeftButton, {}, { 20, 14 });
        QTest::mouseClick (w.mixer->master, Qt::LeftButton, {}, { 20, 14 });
        back();
        check (names() == "1234", "le Master ne se supprime pas, et ne supprime rien");
        w.showFx (EditorWindow::noFx);
        QTest::mouseClick (w.mixer->strips[1], Qt::LeftButton, {}, { 20, 14 });
        back();
        check (names() == "134" && w.mixer->strips.size() == 3, QString ("Backspace dans le Mixer : %1, visee %2, fenetre active %3").arg (names()).arg (w.aimsAtTracks()).arg (w.isActiveWindow()));
        w.act.undo->trigger();
        w.detachMixer (true);
        QTest::qWait (50);
        w.mixerWindow->activateWindow();
        QTest::mouseClick (w.mixer->strips[2], Qt::LeftButton, {}, { 20, 14 });
        QTest::keyClick (w.mixerWindow, Qt::Key_Backspace);
        QTest::qWait (5);
        check (names() == "124", "et dans sa fenetre, detache : " + names());
        w.detachMixer (false);
        w.showMixer (false);

        // Open Recent
        w.ask = [] (const QString&, const QString&, const QStringList& l) { return (int) std::max<qsizetype> (0, l.indexOf ("Discard Edits")); };
        const QString first = tone ("1 Voice"), same = tone ("other/1 Voice"), amp = tone ("Drum & Bass");
        for (const QString& f : { amp, same })
        {
            w.openFile (f);
            until ([&] { return ! w.job.running() && w.hasSound() && w.windowTitle().contains (QFileInfo (f).fileName()); });
        }
        check (recent() == QStringList ({ QString::fromUtf8 ("1 Voice.wav — other"), "Drum && Bass.wav", QString::fromUtf8 ("1 Voice.wav — Erase"), "Clear Menu" }), "les derniers d'abord ; deux fois le meme nom : avec le dossier : " + recent().join (" | "));
        QFile::rename (amp, amp + ".away");
        check (! recent().join ("|").contains ("Drum"), "un fichier absent n'est pas montre");
        QFile::rename (amp + ".away", amp);
        recent();
        w.recentMenu->actions()[1]->trigger();
        until ([&] { return ! w.job.running() && w.windowTitle().contains ("Drum"); });
        check (w.windowTitle().startsWith ("Drum & Bass.wav") && recent().front() == "Drum && Bass.wav", "il s'ouvre, et passe en tete");
        for (int i = 0; i < 12; ++i) QSettings().setValue ("recent", QStringList (QSettings().value ("recent").toStringList()) + QStringList (tone (QString ("n%1").arg (i)) + "\t2\t2027-01-01"));
        check (recent().size() == 11, "dix au plus");
        w.recentMenu->actions().last()->trigger();
        QTest::qWait (20);
        check (recent().front() == "(nothing yet)", "Clear Menu");
        w.close();
    }
    section ("Les bus et les sorties : le calcul (AE7b)");
    {
        // Trois pistes de son constant (0.5, 0.25, 0.125), a 48 kHz
        edit::Song s = edit::single ({ { edit::Piece {} }, 48000, 2, {} });
        s.mixing = true;
        s.tracks.push_back (s.tracks[0]);
        s.tracks.push_back (s.tracks[0]);
        for (int i = 0; i < 3; ++i) s.tracks[(size_t) i].id = i + 1;
        const auto flat = [] (size_t i, float* x, float* y, int n) { std::fill (x, x + n, i == 0 ? 0.5f : i == 1 ? 0.25f : 0.125f); std::copy (x, x + n, y); };
        float l[kChunk], r[kChunk];
        const auto once = [&] (Desk& d) { d.run (l, r, kChunk, 0, flat); return (double) l[kChunk - 1]; };
        const auto first = [&] (const edit::Song& g, bool offline = false) { Desk d (g, offline, { 2, 0 }); return once (d); };
        check (near (first (s), 0.875, 1e-6), "sans envoi : la somme des pistes");
        s.tracks[0].sends[0] = 0.5f;
        s.tracks[1].sends[0] = 1;
        s.buses[0].volume = -6;
        const double six = edit::gainOf (-6);
        check (near (first (s), 0.875 + 0.5 * six, 1e-5), "un bus sans effet : ses envois, a son volume, en plus du son direct");
        s.tracks[0].volume = -6;
        check (near (first (s), 0.5 * six + 0.375 + (0.25 * six + 0.25) * six, 1e-5), "l'envoi suit le volume de la piste");
        s.tracks[0].mute = true;
        check (near (first (s), 0.375 + 0.25 * six, 1e-5), "une piste muette n'envoie rien");
        s.tracks[0].mute = false;
        s.tracks[0].volume = 0;
        s.tracks[1].solo = true;
        check (near (first (s), 0.25 + 0.25 * six, 1e-5), "une piste en Solo : elle, et ce qu'elle envoie");
        s.tracks[1].solo = false;
        s.buses[0].solo = true;
        check (near (first (s), 0.5 * six, 1e-5), "un bus en Solo : lui seul, avec ce que toutes lui envoient");
        s.buses[0].solo = false;
        s.buses[0].mute = true;
        check (near (first (s), 0.875, 1e-5), "un bus muet");
        s.buses[0].mute = false;
        {
            Desk d (s);
            once (d);
            check (near (d.busPeak (0).first, 0.5 * six, 1e-5) && near (d.busPeak (0).first, 0) && near (d.busPeak (1).first, 0), "le vumetre d'un bus");
        }
        // Les fichiers de l'export, mis ensemble, redonnent le mix
        double all = 0;
        for (int i = 0; i < 3; ++i) { edit::Song one = s; one.only = i; one.master = 0; all += first (one, true); }
        edit::Song bus = s;
        bus.onlyBus = 0;
        bus.master = 0;
        check (near (first (bus, true), 0.5 * six, 1e-5) && near (all + first (bus, true), first (s, true), 1e-5), "un fichier par piste, plus un par bus = le mix");

        // Les sorties
        s.buses[0] = {};
        for (auto& t : s.tracks) t.sends = {};
        s.master = -6;
        s.tracks[1].out = 2;
        s.tracks[2].out = edit::kBoth + 2;
        {
            Desk d (s, false, { 2, 0 });
            const double main = once (d);
            check (near (main, 0.625 * six, 1e-5) && near (d.pairs[1].l[9], 0.375, 1e-5) && d.pairs[1].used && ! d.pairs[0].used, "3-4 only et Master + 3-4 ; 3-4 sans le volume du Master");
            s.tracks[1].out = 0;
            d.set (s);
            const double step = d.pairs[1].l[0];
            d.run (l, r, kChunk, 0, flat);
            check (d.pairs[1].l[0] > 0.3 && d.pairs[1].l[kChunk - 1] < 0.13f && step > 0, "changer de sortie pendant la lecture : en fondu");
            check (near (once (d), 0.875 * six, 1e-5), "puis tout dans le Master");
            s.tracks[1].out = 2;
        }
        {
            Desk one (s, false, { 1, 0 }), same (s, false, { 2, 1 });
            check (near (once (one), 0.875 * six, 1e-5) && ! one.pairs[1].used, "une carte sans 3-4 : tout dans le Master");
            check (near (once (same), 0.625 * six, 1e-5) && near (same.pairs[1].l[9], 0.25, 1e-5), "le Master deja sur 3-4 : pas deux fois la meme piste");
            check (near (first (s, true), 0.875 * six, 1e-5), "l'export du mix contient toutes les pistes");
        }
        check (edit::validOut (7) == 0 && edit::validOut (104) == 104 && edit::validOut (105) == 0 && edit::validOut (-3) == 0, "une sortie inconnue : le Master");

        // Les retards : une impulsion sort partout au meme instant
        for (auto& t : s.tracks) { t.out = 0; t.sends = {}; }
        s.master = 0;
        int id = 50;
        const auto fx = [&] (const char* kind) { return freshEffect (kind, ++id); };
        const int late = [&] { edit::Song g = s; g.masterFx = { fx ("fuzzy.maximizer") }; return Desk (g).latency(); }();
        s.tracks[0].sends[1] = 1;
        s.buses[1].fx = { fx ("fuzzy.maximizer") };
        s.buses[1].fx[0].on = false;
        s.tracks[1].out = 2;
        s.masterFx = { fx ("fuzzy.maximizer") };
        s.masterFx[0].on = false;
        {
            Desk d (s, false, { 2, 0 });
            check (late > 0 && d.latency() == 2 * late, QString ("le retard d'un bus compte : %1 + %1").arg (late));
            d.reset();
            std::vector<float> main, side;
            for (int k = 0; k < 8; ++k)
            {
                d.run (l, r, kChunk, 0, [k] (size_t i, float* x, float* y, int n) { std::fill (x, x + n, 0.0f); if (k == 0 && i < 2) x[0] = i == 0 ? 0.25f : 0.125f; std::copy (x, x + n, y); });
                main.insert (main.end(), l, l + kChunk);
                side.insert (side.end(), d.pairs[1].l.begin(), d.pairs[1].l.end());
            }
            const auto at = [] (const std::vector<float>& v) { return (int) (std::max_element (v.begin(), v.end()) - v.begin()); };
            check (at (main) == 2 * late && near (main[(size_t) at (main)], 0.5, 1e-4) && at (side) == 2 * late && near (side[(size_t) at (side)], 0.125, 1e-5), "direct, bus et 3-4 arrivent ensemble");
        }
        // Une reverb sur un bus : sa queue finit quand la piste se tait
        s = edit::single ({ { edit::Piece {} }, 48000, 2, {} });
        s.mixing = true;
        s.tracks[0].sends[0] = 1;
        s.buses[0].fx = { fx ("fuzzy.reverb") };
        {
            Desk d (s);
            for (int k = 0; k < 100; ++k) d.run (l, r, kChunk, 0, [k] (size_t, float* x, float* y, int n) { for (int i = 0; i < n; ++i) x[i] = y[i] = 0.4f * std::sin (0.05f * (float) (k * n + i)); });
            s.tracks[0].mute = true;
            d.set (s);
            d.run (l, r, kChunk, 0, flat);
            d.run (l, r, kChunk, 0, flat);
            float loud = 0;
            for (float x : l) loud = std::max (loud, std::abs (x));
            check (loud > 0.001f, "piste muette : l'echo du bus finit");
            for (int k = 0; k < 3000; ++k) d.run (l, r, kChunk, 0, flat);
            loud = 0;
            for (float x : l) loud = std::max (loud, std::abs (x));
            check (loud < 0.0001f, "et rien de neuf n'y entre");
        }
        check (edit::hasEffects (s) && edit::needsDesk (s) && edit::routed (s), "un bus avec effet compte comme un effet");

        // Le projet
        s.tracks[0].mute = false;
        s.tracks[0].out = 102;
        s.tracks[0].sends = { 0.35f, 0, 0.12f, 1 };
        s.tracks[0].sound.pieces = { edit::hole (1000) };
        s.buses[2] = { "Echo", -3.5, -0.25, true, false, {}, 2 };
        std::vector<edit::SourcePtr> sources;
        const QJsonObject o = projectfile::songToJson (s, sources);
        edit::Song back;
        check (o.size() == 1 && o["desk"].isObject() && ! projectfile::empty (o) && projectfile::songFromJson (o, sources, back), "le projet : dans une cle que la 0.13 ne connait pas");
        const float sent = back.tracks[0].sends[0];
        check (back.buses[2] == s.buses[2] && back.tracks[0].out == 102 && near (sent, 0.35, 1e-4) && near (back.tracks[0].sends[2], 0.12, 1e-4) && back.buses[0].fx.size() == 1 && back.buses[0].fx[0].kind == "fuzzy.reverb", "bus, envois et sorties relus");
        s.tracks[0].sends = {};
        s.tracks[0].out = 0;
        s.buses = {};
        check (! projectfile::songToJson (s, sources).contains ("desk"), "sans bus ni sortie : le format d'avant");
    }
    section ("Les bus et les sorties : la fenetre (AE7b)");
    {
        QSettings().remove ("mixer/detached");
        QSettings().remove ("mixer/buses");
        QSettings().remove ("clickOut");
        const auto tone = [&] (const char* n) { return writeWav (tmp.path() + "/Buses/" + n + ".wav", 96000, 1, 48000, [] (Frames i, int) { return 0.2f * std::sin (0.02f * (float) i); }); };
        EditorWindow w;
        w.ask = [] (const QString&, const QString&, const QStringList& l) { return (int) std::max<qsizetype> (0, l.indexOf ("Discard Edits")); };
        w.resize (1280, 720);
        w.show();
        w.insertTracks ({ tone ("1 Voice"), tone ("2 Guest"), tone ("3 Music"), tone ("4 Noises") }, 0);
        until ([&] { return ! w.job.running() && w.hasSound(); });
        w.showMixer (true);
        QTest::qWait (30);
        const auto strip = [&] (size_t i) { return w.mixer->strips[i]; };
        const auto bus = [&] (size_t i) { return w.mixer->buses[i]; };
        check (w.mixer->buses.size() == 4 && bus (0)->isVisible() && bus (3)->name == "Bus 4" && bus (3)->mapTo (w.mixer, QPoint()).x() < w.mixer->master->x() && strip (0)->sends.size() == 4 && strip (0)->sends[3]->isVisible(), "quatre bus, visibles au depart (5a), entre les pistes et le Master");

        // Tirer un envoi
        const auto drag = [&] (SendBar* b, int from, int to) { QTest::mousePress (b, Qt::LeftButton, {}, { from, 8 }); QTest::mouseMove (b, { (from + to) / 2, 8 }); QTest::mouseMove (b, { to, 8 }); QTest::mouseRelease (b, Qt::LeftButton, {}, { to, 8 }); };
        const int wide = strip (0)->sends[0]->width();
        drag (strip (0)->sends[0], 0, wide / 2);
        check (near (w.song().tracks[0].sends[0], 0.5, 0.02) && w.act.undo->toolTip().contains ("Send to Bus 1"), "tirer la barre : la moitie");
        QTest::mouseClick (strip (0)->sends[0], Qt::LeftButton, {}, { 3, 8 });
        check (near (w.song().tracks[0].sends[0], 0.5, 0.02), "un simple clic ne change rien");
        drag (strip (0)->sends[0], 5, 5 - wide);
        check (near (w.song().tracks[0].sends[0], 0), "jusqu'a zero");
        w.act.undo->trigger();
        check (near (w.song().tracks[0].sends[0], 0.5, 0.02) && near (strip (0)->sends[0]->amount(), 0.5, 0.02), "un Undo par geste");
        QTest::mouseDClick (strip (0)->sends[0], Qt::LeftButton, {}, { 10, 8 });
        check (near (w.song().tracks[0].sends[0], 0), "double-clic : rien");
        drag (strip (0)->sends[0], 0, (int) (wide * 0.35));
        drag (strip (0)->sends[2], 0, (int) (wide * 0.12));
        drag (strip (1)->sends[0], 0, (int) (wide * 0.35));
        drag (strip (3)->sends[0], 0, (int) (wide * 0.2));
        drag (strip (3)->sends[1], 0, (int) (wide * 0.4));

        // Un bus : nom, effets, volume, Mute
        w.askName = [] (const QString&, const QString& was) { return was == "Bus 1" ? QString ("Reverb") : QString ("Echo"); };
        QTest::mouseDClick (bus (0), Qt::LeftButton, {}, { 20, 14 });
        QTest::mouseDClick (bus (1), Qt::LeftButton, {}, { 20, 14 });
        check (w.song().buses[0].name == "Reverb" && bus (1)->name == "Echo" && strip (0)->sends[0]->toolTip().contains ("Reverb"), "double-clic : Rename Bus");
        const auto add = [&] (size_t b, size_t slot, int kind) { bus (b)->slots_[slot]->click(); w.picker->showTab (PluginPicker::fuzzy); w.picker->take (kind); };
        add (0, 0, 4);
        check (w.song().buses[0].fx.size() == 1 && bus (0)->slots_[0]->text() == "Reverb" && w.fxShown() == EditorWindow::busFx && w.fxChain() == -10 && w.fxPanel->isVisible(), "un effet sur un bus, ses reglages en bas");
        const auto wet = [&] { const auto& e = w.song().buses[0].fx[0]; return (double) e.values[(size_t) fzfx::find (e.kind)->mix]; };
        check (near (wet(), 1), "une reverb sur un bus : Mix a 100 %, le son direct est deja dans la piste");
        w.fxPanel->pickPreset (1);
        check (near (wet(), 1), "un preset n'y touche pas");
        add (1, 0, 3);
        check (w.song().buses[1].fx.size() == 1 && w.fxChain() == -11, "sur un autre");
        bus (0)->slots_[0]->click();
        check (w.fxChain() == -10 && w.fxPanel->chosen() == 0, "un clic sur une case pleine passe a celui-la");
        QTest::qWait (30);
        check (strip (0)->sends[1]->y() == strip (0)->sends[0]->y() && ! strip (0)->out->isVisible() && strip (0)->volume->height() > 40, QString ("voie basse : envois sur deux colonnes, fader de %1 points").arg (strip (0)->volume->height()));
        w.grab().save (shots + "/buses_fx.png");
        bus (0)->slots_[0]->click();
        check (w.fxShown() == EditorWindow::noFx, "une seconde fois : ferme");
        bus (0)->volume->setValue ((int) std::lround (1000 * faderPlace (-2.6)));
        check (near (w.song().buses[0].volume, -2.6, 0.11), "le fader d'un bus");
        bus (1)->pan->setValue (-20);
        bus (2)->mute->click();
        check (near (w.song().buses[1].pan, -0.2) && w.song().buses[2].mute, "pan et Mute d'un bus");
        bus (2)->mute->click();
        QTest::mouseClick (strip (0), Qt::LeftButton, {}, { 20, 14 });
        QTest::mouseClick (bus (0), Qt::LeftButton, {}, { 20, 14 });
        check (! w.aimsAtTracks(), "apres un clic sur un bus, Backspace ne vise plus la piste");

        // Les sorties, par le menu
        QString menu;
        const auto pick = [&] (QPushButton* b, const QString& wanted)
        {
            QTimer::singleShot (40, &w, [&]
            {
                auto* m = qobject_cast<QMenu*> (QApplication::activePopupWidget());
                if (m == nullptr) return;
                QStringList l;
                QAction* hit = nullptr;
                for (QAction* a : m->actions()) { if (a->isSeparator()) continue; l << a->text() + (a->isChecked() ? " *" : "") + (a->isEnabled() ? "" : " (off)"); if (a->text() == wanted) hit = a; }
                menu = l.join (" | ");
                m->grab().save (shots + "/out_menu.png");
                m->close();
                if (hit != nullptr) hit->trigger();
            });
            b->click();
        };
        check (strip (0)->out->text() == "Out  Master" && w.mixer->master->out->text() == "Out  1-2", "les cases Out");
        w.togglePlay();
        pick (strip (1)->out, "Master + 3-4");
        check (menu == "Master (1-2) * | 3-4 only | Master + 3-4 | Outside the Master: without its volume and effects (off)", "le menu : " + menu);
        check (w.song().tracks[1].out == 102 && strip (1)->out->text() == "Master + 3-4" && w.player.playing(), "Master + 3-4, la lecture continue");
        pick (strip (3)->out, "3-4 only");
        check (w.song().tracks[3].out == 2 && strip (3)->out->text() == "3-4 only", "3-4 only");
        pick (bus (1)->out, "3-4 only");
        check (w.song().buses[1].out == 2, "un bus aussi");
        w.act.undo->trigger();
        QTest::qWait (60);
        check (w.song().buses[1].out == 0 && bus (0)->meter->level (0) > 0.02, "Undo ; le vumetre d'un bus bouge");
        w.grab().save (shots + "/buses.png");
        pick (w.mixer->master->out, "3-4");
        check (w.player.outputFirst() == 2 && w.mixer->master->out->text() == "Out  3-4" && QSettings().value ("outputFirst").toInt() == 2 && w.player.playing(), "le Master sur 3-4, la lecture reprend");
        pick (strip (0)->out, "");
        check (menu.startsWith ("Master (3-4) * | 1-2 only | Master + 1-2 | "), "alors les pistes peuvent aller sur 1-2 : " + menu);
        pick (w.mixer->master->out, "1-2");
        w.stopPlaying();

        // Une carte sans 3-4
        audio::Player::testPairs = 1;
        w.tellMixer();
        check (strip (3)->out->toolTip().contains ("no outputs 3-4") && w.lostOutputs() == QString::fromUtf8 ("This sound card has no outputs 3-4. Playing on the Master: “2 Guest”, “4 Noises”"), "une carte sans 3-4 : " + w.lostOutputs());
        w.togglePlay();
        check (w.messageNow().contains ("no outputs 3-4"), "c'est dit a la lecture");
        w.stopPlaying();
        pick (strip (0)->out, "");
        check (menu.contains ("3-4 only (not on this sound card) (off)"), "et grise dans le menu");
        audio::Player::testPairs = 2;
        w.tellMixer();

        // Plusieurs pistes, par le clic droit
        QTest::mouseClick (strip (0), Qt::LeftButton, {}, { 20, 14 });
        QTest::mouseClick (strip (2), Qt::LeftButton, Qt::ControlModifier, { 20, 14 });
        {
            QMenu m;
            w.outMenu (m, 0, [&] (int out) { w.setMix ("Output", [&] (edit::Song& s) { for (size_t i : w.targets()) s.tracks[i].out = out; }); });
            m.actions()[1]->trigger();
        }
        check (w.song().tracks[0].out == 2 && w.song().tracks[2].out == 2, "deux pistes choisies : les deux");
        w.act.undo->trigger();
        check (w.song().tracks[0].out == 0 && w.song().tracks[2].out == 0, "un seul Undo");
        w.act.none->trigger();

        // Le metronome (2a)
        ClickSettings c = ClickSettings::load();
        c.out = 2;
        w.setClick (c);
        check (ClickSettings::load().out == 2, "la sortie du metronome est retenue");
        w.tempoButton->click();
        QTest::qWait (30);
        check (w.tempoPanel->out->text().startsWith ("3-4 only"), "et montree : " + w.tempoPanel->out->text());
        w.tempoPanel->grab().save (shots + "/click_out.png");
        w.tempoPanel->hide();
        c.out = 0;
        w.setClick (c);

        // Cacher les bus
        w.mixer->busButton->click();
        check (! bus (0)->isVisible() && ! strip (0)->sends[0]->isVisible() && ! QSettings().value ("mixer/buses").toBool() && w.song().buses[0].fx.size() == 1, "Buses les cache, ils marchent toujours");
        w.mixer->busButton->click();
        check (bus (0)->isVisible() && strip (0)->sends[0]->isVisible(), "et les remontre");

        // Detache
        w.detachMixer (true);
        QTest::qWait (60);
        w.mixerWindow->grab().save (shots + "/buses_window.png");
        check (w.mixerWindow->minimumWidth() == 760 && bus (0)->isVisible(), "dans sa fenetre aussi");
        check (bus (0)->height() == strip (0)->height(), QString ("la barre de defilement n'ote pas de hauteur aux pistes seules : %1 et %2").arg (bus (0)->height()).arg (strip (0)->height()));
        w.detachMixer (false);

        // L'export
        QStringList names;
        bool seen = false;
        const QString to = tmp.path() + "/BusesOut";
        QDir().mkpath (to);
        w.runExport = [&] (ExportDialog& d)
        {
            d.setFolder (to);
            d.qualities->button (2)->setChecked (true);
            check (! d.busBox->isVisibleTo (&d), "Mix : pas de case pour les bus");
            d.what->button (ExportDialog::eachPart)->setChecked (true);
            seen = d.busBox->isVisibleTo (&d) && d.busBox->isChecked();
            d.show();
            QTest::qWait (20);
            d.grab().save (shots + "/export_buses.png");
            for (const auto& t : d.targets()) names << QFileInfo (t.file).fileName();
            return true;
        };
        w.exportSound();
        until ([&] { return ! w.job.running() && QFile::exists (to + "/" + names.value (names.size() - 1)); });
        QTest::qWait (50);
        check (seen && names.size() == 7 && names[4] == "Mix - Bus 1 Reverb.wav" && names[5] == "Mix - Bus 2 Echo.wav" && names[6] == "Mix - Bus 3.wav", "un fichier par bus qui recoit du son : " + names.join (", "));
        std::vector<float> sum;
        bool whole = true;
        Frames size = -1;
        const auto readAll = [&] (const QString& f)
        {
            std::shared_ptr<edit::Source> src;
            whole = whole && audio::open (f.toStdString(), (tmp.path() + "/bus.work").toStdString(), src, [] (double) { return true; }).empty();
            std::vector<float> x ((size_t) (whole ? src->frames : 0)), y (x.size());
            if (whole) { audio::Reader rd (edit::fromSource (src)); rd.read (x.data(), y.data(), 0, (int) x.size()); whole = size < 0 || size == src->frames; size = src->frames; }
            return x;
        };
        for (const QString& n : names) { const auto x = readAll (to + "/" + n); sum.resize (x.size()); for (size_t i = 0; i < x.size(); ++i) sum[i] += x[i]; }
        size = -1;
        w.runExport = [&] (ExportDialog& d) { d.setFolder (to); d.qualities->button (2)->setChecked (true); d.what->button (ExportDialog::wholeSound)->setChecked (true); d.name->setText ("Together"); return true; };
        w.exportSound();
        until ([&] { return ! w.job.running() && QFile::exists (to + "/Together.wav"); });
        QTest::qWait (50);
        const auto mix = readAll (to + "/Together.wav");
        double worst = 0;
        for (size_t i = 0; i < std::min ({ mix.size(), sum.size(), (size_t) 96000 }); ++i) worst = std::max (worst, (double) std::abs (mix[i] - sum[i]));
        check (whole && mix.size() > 96000 && worst < 1e-4, QString ("tous ensemble, ils redonnent le mix (ecart %1, %2 et %3, %4)").arg (worst).arg (mix.size()).arg (sum.size()).arg (w.messageNow()));
        w.wave->select (0, 0);
        w.close();
    }
    section ("Plusieurs pistes choisies, Open (AE5b)");
    {
        QSettings().remove ("mouseMode");
        const auto tone = [&] (const char* n, Frames frames, float loud = 0.4f) { return writeWav (tmp.path() + "/Group/" + n + ".wav", frames, 1, 48000, [loud] (Frames i, int) { return loud * std::sin (0.02f * (float) i); }); };
        const QString a = tone ("1 Voice", 96000), b = tone ("2 Guest", 144000, 0.2f), c = tone ("3 Music", 192000, 0.1f), d = tone ("4 Noise", 48000);
        const auto names = [] (const EditorWindow& x) { QStringList l; for (const auto& t : x.song().tracks) l << QString::fromStdString (t.name); return l.join (" | "); };
        QString asked;
        QStringList buttons, chosen;
        int answer = 0;
        EditorWindow w;
        w.ask = [&] (const QString& t, const QString& text, const QStringList& l) { asked = t + " / " + text; buttons = l; const auto lost = l.indexOf ("Discard Edits"); return lost >= 0 ? (int) lost : answer; };
        w.askSounds = [&] (const QString&, bool) { return chosen; };
        w.resize (1280, 720);
        w.show();
        const auto open = [&] (const QStringList& f) { chosen = f; w.act.open->trigger(); return until ([&] { return ! w.job.running(); }); };
        open ({ c, a, b });
        check (names (w) == "1 Voice | 2 Guest | 3 Music" && asked.isEmpty() && ! w.unsaved(), "Open, trois sons, rien d'ouvert : une piste chacun, sans question");
        QTest::qWait (30);

        // Choisir : un vrai clic sur les noms
        const auto click = [&] (int n, Qt::KeyboardModifiers keys = {}) { QTest::mouseClick (w.heads->heads[(size_t) n], Qt::LeftButton, keys, { 12, 12 }); };
        const auto group = [&] { QString l; for (size_t i : w.targets()) l += QString::number (i); return l; };
        click (0);
        check (! w.several() && group() == "0", "un clic : cette piste seule");
        click (2, Qt::ControlModifier);
        check (w.several() && group() == "02" && w.track() == 2, "Cmd + clic : ajoutee");
        click (1, Qt::ControlModifier);
        check (group() == "012", "et une autre");
        click (1, Qt::ControlModifier);
        check (group() == "02" && w.track() == 0, "Cmd + clic encore : retiree");
        click (0, Qt::ControlModifier);
        check (! w.several() && w.track() == 2, "la piste choisie retiree : il reste l'autre");
        click (0);
        click (2, Qt::ShiftModifier);
        check (group() == "012", "Shift + clic : toutes celles entre les deux");
        click (1, Qt::ShiftModifier);
        check (group() == "01", "Shift + clic plus pres : depuis la meme piste");
        QTest::keyClick (&w, Qt::Key_Escape);
        w.act.allTracks->setChecked (true);
        click (0);
        click (2, Qt::ShiftModifier);
        check (group() == "012" && ! w.act.allTracks->isChecked(), "All Tracks s'eteint quand on en choisit plusieurs");

        // Le fondu : chacune a sa fin
        const auto sums = [&] { std::vector<std::vector<float>> l; for (const auto& t : w.song().tracks) l.push_back (samples (t.sound)); return l; };
        const auto plain = sums();
        w.seconds->setValue (0.5);
        w.act.fadeOut->trigger();
        w.seconds->setValue (0.5);
        check (w.stripName->text() == "Fade Out · 3 tracks" && w.fadeWhere->text() == "At the end of each track", "la bande le dit : " + w.stripName->text());
        QTest::qWait (30);
        w.grab().save (shots + "/group_fade.png");
        w.act.apply->trigger();
        const auto faded = sums();
        bool good = true;
        for (size_t i = 0; i < 3; ++i)
        {
            const size_t n = plain[i].size(), from = n - 24000;
            good &= faded[i].size() == n && std::equal (plain[i].begin(), plain[i].begin() + (std::ptrdiff_t) from, faded[i].begin());
            float end = 0, start = 0;
            for (size_t k = n - 400; k < n; ++k) end = std::max (end, std::abs (faded[i][k]));
            for (size_t k = from; k < from + 400; ++k) start = std::max (start, std::abs (faded[i][k]));
            good &= end < 0.01f && start > 0.08f;
        }
        check (good, "Fade Out : chaque piste finit en douceur a sa propre fin, le reste est intact");
        check (group() == "012", "elles restent choisies apres l'outil");
        w.act.undo->trigger();
        check (sums() == plain && ! w.unsaved(), "un seul Undo pour les trois");

        // Une zone : la meme sur chacune, meme au-dela de la fin de l'une
        pick (w, 72000, 120000);
        w.act.fadeIn->trigger();
        w.seconds->setValue (1);
        w.act.apply->trigger();
        const auto zone = sums();
        const auto quiet = [&] (size_t k) { float m = 0, n = 0; for (size_t x = 72500; x < 73000; ++x) { m = std::max (m, std::abs (zone[k][x])); n = std::max (n, std::abs (plain[k][x])); } return m < n * 0.05f; };   // passe le fondu anti-clic de la coupe
        check (zone[0].size() == 96000 && zone[1].size() == 144000 && std::equal (plain[2].begin(), plain[2].begin() + 72000, zone[2].begin()) && std::equal (plain[2].begin() + 120000, plain[2].end(), zone[2].begin() + 120000)
               && quiet (0) && quiet (1) && quiet (2) && zone[2] != plain[2], "avec une zone : la meme sur chacune, la piste courte garde sa longueur");
        w.act.undo->trigger();
        check (sums() == plain, "Undo");

        // Normalize et Volume : chacune est mesuree
        pick (w, 0, 0);
        w.ways->button (0)->click();
        w.act.normalize->trigger();
        until ([&] { return ! w.job.running(); });
        w.decibels->setValue (-1);
        QTest::qWait (20);
        check (w.measureText->text().contains ("Each track on its own") && w.applyButton->isEnabled(), "Normalize : " + w.measureText->text());
        w.grab().save (shots + "/group_normalize.png");
        w.act.apply->trigger();
        const auto top = [] (const std::vector<float>& l) { float m = 0; for (float x : l) m = std::max (m, std::abs (x)); return 20 * std::log10 (m); };
        const auto even = sums();
        check (std::abs (top (even[0]) + 1) < 0.02 && std::abs (top (even[1]) + 1) < 0.02 && std::abs (top (even[2]) + 1) < 0.02, "les trois pistes arrivent a -1 dB, chacune avec son gain");
        w.act.undo->trigger();
        w.act.volume->trigger();
        until ([&] { return ! w.job.running(); });
        w.gain->setValue (-6);
        QTest::qWait (20);
        check (w.afterText->text().contains ("-14.0 dB"), "Volume : la crete de la plus forte, " + w.afterText->text());
        w.act.apply->trigger();
        const auto low = sums();
        check (std::abs (top (low[0]) - top (plain[0]) + 6) < 0.01 && std::abs (top (low[1]) - top (plain[1]) + 6) < 0.01 && std::abs (top (low[2]) - top (plain[2]) + 6) < 0.01, "Volume : -6 dB sur chacune");
        w.act.undo->trigger();
        w.act.reverse->trigger();
        const auto back = sums();
        good = true;
        for (size_t i = 0; i < 3; ++i) good &= std::equal (plain[i].rbegin(), plain[i].rend(), back[i].begin(), back[i].end());
        check (good, "Reverse : chacune sur sa longueur");
        w.act.undo->trigger();
        w.act.stereo->trigger();
        check (w.song().tracks[0].sound.channels == 2 && w.song().tracks[2].sound.channels == 2, "Mono to Stereo : les trois");
        w.act.undo->trigger();
        check (sums() == plain && ! w.unsaved(), "tout est revenu");

        // Copier, couper, coller : chacune sur la sienne
        click (0);
        click (1, Qt::ControlModifier);
        pick (w, 0, 24000);
        w.act.cut->trigger();
        check (w.song().tracks[0].sound.length() == 96000 && edit::inHole (w.song().tracks[0].sound, 100) && edit::inHole (w.song().tracks[1].sound, 100) && ! edit::inHole (w.song().tracks[2].sound, 100), "Cut : un vide sur les deux, la troisieme n'a pas change");
        pick (w, 0, 0);
        w.wave->setCursor (0);
        w.act.paste->trigger();
        check (sums() == plain, "Paste : chacune retrouve le sien");
        while (w.act.undo->isEnabled()) w.act.undo->trigger();

        // 6a : les effets
        edit::Song s = w.song();
        click (1);
        emit w.picker->fuzzyChosen ("fuzzy.eq");
        click (0);
        emit w.picker->fuzzyChosen ("fuzzy.reverb");
        emit w.picker->fuzzyChosen ("fuzzy.compressor");
        const int key = w.song().tracks[2].id;
        w.setMix ("Key", [&] (edit::Song& x) { x.tracks[0].fx[1].key = key; });
        click (1, Qt::ControlModifier);
        click (2, Qt::ControlModifier);
        click (0, Qt::ControlModifier);
        click (0, Qt::ControlModifier);                                     // la derniere cliquee commande
        check (group() == "012", "trois pistes");
        w.chooseTrack (0);
        check (group() == "012" && w.track() == 0, "cliquer dans une piste choisie : les trois le restent");
        QTest::qWait (60);
        w.grab().save (shots + "/group_picked.png");
        check (w.act.copyFx->isEnabled(), "Copy Effects possible");
        w.act.copyFx->trigger();
        const auto& g = w.song().tracks;
        std::set<int> ids;
        for (const auto& t : g) for (const auto& e : t.fx) ids.insert (e.id);
        check (g[1].fx.size() == 2 && g[1].fx[0].kind == g[0].fx[0].kind && g[1].fx[1].kind == g[0].fx[1].kind && g[2].fx.size() == 2 && ids.size() == 6, "les effets de la premiere remplacent ceux des autres (6a), chacun a son numero");
        check (g[1].fx[1].key == key && g[2].fx[1].key == 0, "une piste ne se commande pas elle-meme");
        w.act.undo->trigger();
        check (w.song().tracks[1].fx.size() == 1 && w.song().tracks[1].fx[0].kind == "fuzzy.eq" && w.song().tracks[2].fx.empty(), "Undo remet les leurs");

        // Les menus, avec de vrais clics droits
        QString menu;
        const auto popup = [&] (QWidget* on, QPoint p, const QString& pick, const char* shot)
        {
            menu.clear();
            QTimer::singleShot (60, &w, [&, pick, shot]
            {
                auto* m = qobject_cast<QMenu*> (QApplication::activePopupWidget());
                if (m == nullptr) return;
                QStringList l;
                QAction* hit = nullptr;
                for (QAction* x : m->actions()) if (! x->isSeparator()) { l << x->text() + (x->isEnabled() ? "" : " (off)"); if (x->text() == pick) hit = x; }
                menu = l.join (" | ");
                m->grab().save (shots + "/" + shot);
                m->close();
                if (hit != nullptr) hit->trigger();
            });
            QContextMenuEvent e (QContextMenuEvent::Mouse, p, on->mapToGlobal (p));
            QApplication::sendEvent (on, &e);
            QTest::qWait (100);
            return until ([&] { return ! w.job.running(); });
        };
        popup (w.heads->heads[1], { 12, 12 }, {}, "menu_group.png");
        check (menu.startsWith ("Fade In | Fade Out | ") && menu.contains ("Copy Effects to Selected Tracks") && menu.contains ("Rename") && menu.contains ("Duplicate Track") && menu.contains ("Delete 3 Tracks (off)") && group() == "012", "clic droit sur une piste choisie : " + menu);
        w.act.addTrack->trigger();
        check (! w.several(), "une piste ajoutee : elle seule");
        popup (w.heads->heads[1], { 12, 12 }, {}, "menu_one.png");
        check (group() == "1" && ! menu.contains ("Fade") && menu.contains ("Delete Track") && menu.contains ("Copy Effects to Selected Tracks (off)"), "sur une piste pas choisie : elle seule");

        // Dans le vide : Open Sound Here
        chosen = { d };
        const QPoint empty ((int) w.wave->xOf (96000), (int) (w.wave->laneTop (3) + w.wave->laneHeight (3) / 2));
        popup (w.wave, empty, "Open Sound Here…", "menu_empty.png");
        const auto start = [&] (size_t t) { return edit::content (w.song().tracks[t].sound).first; };
        check (menu.startsWith ("Open Sound Here… | Paste") && menu.endsWith ("Record on This Track") && w.song().tracks.size() == 4 && std::abs (start (3) - 96000) < 2 * w.wave->framesPerPixel() && w.song().tracks[3].sound.length() == start (3) + 48000, "le son commence a l'endroit du clic : " + menu);
        QTest::qWait (30);
        w.grab().save (shots + "/open_here.png");
        w.act.undo->trigger();
        chosen = { d, a };
        popup (w.wave, empty, "Open Sound Here…", "menu_empty.png");
        check (w.song().tracks.size() == 5 && std::abs (start (3) - 96000) < 2 * w.wave->framesPerPixel() && start (4) == start (3) && edit::parts (w.song().tracks[3].sound).back().name == "1 Voice" && w.song().tracks[4].name == "4 Noise", "deux sons : le premier ici, l'autre sur une piste neuve");
        w.act.undo->trigger();
        check (w.song().tracks.size() == 4 && w.song().tracks[3].sound.length() == 0, "un seul Undo");
        popup (w.wave, { (int) w.wave->xOf (150000), (int) w.wave->laneTop (0) + 30 }, "Paste", "menu_after.png");
        check (std::abs (edit::clips (w.song().tracks[0].sound).back().part.a - 150000) < 2 * w.wave->framesPerPixel() || w.song().tracks[0].sound.length() > 150000, "Paste apres la fin d'une piste : a l'endroit du clic");
        w.act.undo->trigger();
        popup (w.wave, { (int) w.wave->xOf (1000), (int) w.wave->laneTop (0) + 30 }, {}, "menu_part.png");
        check (menu.contains ("Rename Part") && ! menu.contains ("Open Sound"), "sur un son : le menu d'avant");

        // Supprimer plusieurs pistes
        click (1);
        click (2, Qt::ControlModifier);
        check (w.act.removeTrack->text() == "Delete 2 Tracks", "le menu compte");
        w.act.removeTrack->trigger();
        check (w.song().tracks.size() == 2 && w.song().tracks[0].fx[1].key == 0 && w.messageNow().contains ("2 tracks are deleted"), "Delete 2 Tracks ; un effet qui ecoutait une des deux est libere");
        w.act.undo->trigger();
        check (w.song().tracks.size() == 4 && w.song().tracks[0].fx[1].key == key, "un seul Undo");

        // Open a plusieurs sons, un montage ouvert : 3a
        answer = 2;
        open ({ a, d });
        check (asked.startsWith ("Open 2 sounds") && buttons == QStringList ({ "Add as Tracks", "Open New", "Cancel" }) && w.song().tracks.size() == 4, "la question ; Cancel ne change rien");
        answer = 0;
        open ({ a, d });
        check (w.song().tracks.size() == 6 && w.song().tracks[5].name == "4 Noise", "Add as Tracks : deux pistes de plus");
        w.act.undo->trigger();
        answer = 1;
        open ({ d, a });
        check (names (w) == "1 Voice | 4 Noise" && ! w.act.undo->isEnabled(), "Open New : un nouveau montage, deux pistes");
        asked.clear();
        open ({ b });
        check (! w.song().mixing && w.windowTitle().contains ("2 Guest"), "un seul son : comme avant");
        w.act.addTrack->trigger();
        QTest::qWait (50);
        check (w.selectionText->text().contains ("is empty"), "une piste vide : le bas dit quoi faire : " + w.selectionText->text());
        w.close();
    }
    section ("Les themes (31/12)");
    {
        namespace T = fuzzy::theme;
        const auto light = [] (const QColor& c) { const auto k = [] (double v) { return v <= 0.03928 ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); }; return 0.2126 * k (c.redF()) + 0.7152 * k (c.greenF()) + 0.0722 * k (c.blueF()); };
        const auto apart = [&] (const QColor& a, const QColor& b) { const double x = light (a), y = light (b); return (std::max (x, y) + 0.05) / (std::min (x, y) + 0.05); };       // 4,5 : un texte se lit bien
        T::apply (T::Look::dark);
        const std::vector<QColor> first { T::orangeText, T::bar, T::back, T::panel, T::button, T::buttonOver, T::line, T::text, T::soft, T::dim };
        for (const T::Look l : { T::Look::dark, T::Look::light, T::Look::contrast })
        {
            T::apply (l);
            const QString n = l == T::Look::dark ? "sombre" : l == T::Look::light ? "clair" : "tres contraste";
            double words = 99, quiet = 99, waves = 99;
            for (const QColor& under : { T::bar, T::back, T::panel })
            {
                for (const QColor& c : { T::text, T::soft, T::orangeText, T::alert }) words = std::min (words, apart (c, under));
                quiet = std::min (quiet, apart (T::dim, under));
            }
            words = std::min ({ words, apart (T::text, T::button), apart (T::text, T::buttonOver), apart (T::onOrange, T::orange) });
            for (int i = 0; i < 8; ++i) waves = std::min (waves, apart (trackColor (i), T::panel));
            check (words >= (l == T::Look::contrast ? 6 : 4.5), n + QString (" : les textes se lisent (%1)").arg (words, 0, 'f', 1));
            check (quiet >= 4 && waves >= 3.5, n + QString (" : aide (%1) et couleurs des pistes (%2)").arg (quiet, 0, 'f', 1).arg (waves, 0, 'f', 1));
            check (apart (T::idle, T::back) < apart (T::button, T::back), n + " : un bouton grise ressort moins qu'un bouton actif");
        }
        T::apply (T::Look::dark);
        check (first == std::vector<QColor> { T::orangeText, T::bar, T::back, T::panel, T::button, T::buttonOver, T::line, T::text, T::soft, T::dim }, "retour au sombre : exactement les couleurs de depart");

        QSettings().remove ("theme");
        EditorWindow w;
        w.ask = [&] (const QString&, const QString&, const QStringList& b) { return (int) std::max<qsizetype> (0, b.indexOf ("Discard Edits")); };
        const auto entry = [&] (const char* n) { QAction* f = nullptr; for (auto* a : w.themeActions->actions()) if (a->text() == n) f = a; return f; };
        const auto only = [&] (const char* n) { int k = 0; for (auto* a : w.themeActions->actions()) k += a->isChecked(); return k == 1 && entry (n)->isChecked(); };
        check (w.themeChoice() == T::Choice::dark && T::look == T::Look::dark && only ("Dark"), "rien de choisi : Dark, comme avant");
        w.show();
        w.openFile (writeWav (tmp.path() + "/Song/Theme.wav", 96000, 2, 48000, [] (Frames i, int) { return 0.4f * std::sin (0.0003f * (float) i) * std::sin (0.05f * (float) i); }));
        until ([&] { return w.hasSound(); });
        w.act.addTrack->trigger();
        w.insertFiles ({ writeWav (tmp.path() + "/Song/Theme2.wav", 48000, 1, 48000, [] (Frames i, int) { return 0.3f * std::sin (0.02f * (float) i); }) }, 20000, 1);
        until ([&] { return ! w.job.running() && w.song().tracks[1].sound.length() > 0; });
        w.act.addTrack->trigger();
        w.act.marker->trigger();
        w.chooseTrack (0);
        w.showFx (EditorWindow::trackFx);
        pick (w, 20000, 60000);
        w.act.normalize->trigger();
        until ([&] { return w.measureText->text().contains ("LUFS") || w.measureText->text().contains ("Gain"); });
        const auto still = [&] { w.wave->setCursor (0, true); QTest::qWait (60); w.load->clear(); w.status->clear(); return w.grab().toImage(); };
        const QImage dark = still();
        dark.save (shots + "/theme_D0.png");
        // Aucune couleur du theme quitte ne doit rester : ni dans un style, ni dans un texte
        const auto left = [&] (const QStringList& old)
        {
            QStringList bad;
            for (QWidget* x : QApplication::allWidgets())
            {
                const auto* l = qobject_cast<QLabel*> (x);
                for (const QString& c : old) if (x->styleSheet().contains (c) || (l != nullptr && l->text().contains ("color:" + c))) bad << c + " " + x->styleSheet() + (l != nullptr ? l->text() : QString());
            }
            for (const QString& b : bad) std::printf ("  reste : %s\n", qPrintable (b));
            return bad.isEmpty();
        };
        const auto mine = [] { return QStringList { T::css (T::soft), T::css (T::text), T::css (T::orangeText), T::css (T::back) }; };
        w.act.play->trigger();
        const size_t steps = w.song().tracks.size();
        const int icon = w.act.play->property ("on").toInt();
        QElapsedTimer clock;
        for (const char* n : { "Light", "High Contrast", "Dark", "Light" })
        {
            const QStringList old = mine();
            clock.restart();
            entry (n)->trigger();
            std::printf ("  %s : %d ms\n", n, (int) clock.elapsed());
            check (only (n) && left (old), QString (n) + " : tout suit, aucune couleur de l'ancien theme");
        }
        check (w.act.play->property ("on").toInt() == icon && w.player.playing() && w.song().tracks.size() == steps && w.panel() == EditorWindow::normalize, "la lecture et le reglage ouvert continuent");
        w.stopPlaying();
        w.wave->setCursor (0, true);
        QTest::qWait (60);
        for (const char* n : { "Light", "High Contrast" }) { entry (n)->trigger(); QTest::qWait (30); w.grab().save (shots + QString ("/theme_%1.png").arg (n[0])); }
        QPushButton* cut = nullptr;
        for (auto* b : w.findChildren<QPushButton*>()) if (b->accessibleName() == "Cut") cut = b;
        const auto ink = [&] { const QImage i = cut->icon().pixmap (20, 20).toImage(); int best = 0; QColor c; for (int y = 0; y < i.height(); ++y) for (int x = 0; x < i.width(); ++x) if (const QColor p = i.pixelColor (x, y); p.alpha() > best) { best = p.alpha(); c = p; } return c; };
        check (ink().lightness() > 240, "les icones aussi : claires sur fond noir");
        entry ("Light")->trigger();
        check (ink().lightness() < 40, "et sombres sur fond clair");
        {
            EditorWindow v;
            check (v.themeChoice() == T::Choice::light && T::look == T::Look::light, "le choix est retenu a l'ouverture suivante");
        }
        entry ("System")->trigger();
        check (only ("System") && T::look != T::Look::contrast && QSettings().value ("theme").toString() == "system", "System : clair ou sombre, selon l'ordinateur");
        std::printf ("  System : %s\n", T::look == T::Look::light ? "clair" : "sombre");
#if QT_VERSION >= QT_VERSION_CHECK (6, 8, 0)
        // L'ordinateur change : l'editeur suit tout seul (« offscreen » ne sait pas changer : rien a controler la)
        for (const auto s : { Qt::ColorScheme::Dark, Qt::ColorScheme::Light })
        {
            QGuiApplication::styleHints()->setColorScheme (s);
            if (QGuiApplication::styleHints()->colorScheme() == s) check (T::look == (s == Qt::ColorScheme::Dark ? T::Look::dark : T::Look::light) && w.themeChoice() == T::Choice::system, "l'ordinateur change de theme : l'editeur suit");
        }
#endif
        entry ("Dark")->trigger();
        QTest::qWait (30);
        const QImage again = still();
        int other = 0;
        for (int y = 0; y < dark.height() && dark.size() == again.size(); ++y) for (int x = 0; x < dark.width(); ++x) other += dark.pixel (x, y) != again.pixel (x, y);
        check (dark.size() == again.size() && other == 0, QString ("retour a Dark : la meme image qu'au depart (%1 points)").arg (other));
        again.save (shots + "/theme_D.png");
        // TH1 : comme le Hub
        entry ("Same as Fuzzy Hub")->trigger();
        check (only ("Same as Fuzzy Hub") && T::look == T::Look::dark && QSettings().value ("theme").toString() == "hub", "Same as Fuzzy Hub, le Hub n'a encore rien dit : sombre");
        w.act.play->trigger();
        for (const auto& [c, l, n] : { std::tuple { T::Choice::light, T::Look::light, "Light" }, { T::Choice::contrast, T::Look::contrast, "High Contrast" }, { T::Choice::light, T::Look::light, "encore Light" } })
        {
            T::shareChoice (c);
            check (until ([l = l] { return T::look == l; }), QString ("le Hub choisit %1 : l'editeur suit tout seul").arg (n));
        }
        check (w.player.playing(), "la lecture continue");
        w.stopPlaying();
        { QFile f (T::commonFile()); if (f.open (QIODevice::WriteOnly)) f.write ("{ abime"); }
        check (until ([] { return T::look == T::Look::dark; }), "fichier illisible : sombre");
        T::shareChoice (T::Choice::system);
        check (until ([] { return T::look == T::lookOf (T::Choice::system); }), "System dans le Hub : l'editeur suit l'ordinateur");
        entry ("High Contrast")->trigger();
        T::shareChoice (T::Choice::light);
        QTest::qWait (300);
        check (T::look == T::Look::contrast, "un theme choisi ici : le Hub ne le change plus");
        w.close();
        QSettings().remove ("theme");
    }
    section ("Gestes au hasard sur les pistes");
    {
        std::srand (7);
        const auto r = [] (Frames n) { return n <= 0 ? 0 : (Frames) std::rand() % n; };
        const auto a = source (writeWav (tmp.path() + "/r.wav", 5000, 1, 1000, [] (Frames i, int) { return 0.1f + (float) i * 1e-5f; }));
        bool good = true;
        for (int run = 0; run < 60 && good; ++run)
        {
            edit::Song s = edit::single (edit::fromSource (a));
            edit::addTrack (s, "B", "A");
            edit::addTrack (s, "C", "");
            for (int k = 0; k < 30 && good; ++k)
            {
                const size_t t = (size_t) r (3);
                const bool all_2 = r (3) == 0;
                const Frames x = r (s.length() + 500), y = x + 1 + r (1500), was = s.length();
                const auto others = s;
                switch (r (8))
                {
                    case 0: edit::remove (s, t, all_2, x, y); if (! all_2) good &= s.length() <= was; break;
                    case 1: edit::cover (s.tracks[t].sound, x, edit::part (edit::fromSource (a).pieces, 100, 100 + y - x)); break;
                    case 2: edit::split (s, t, all_2, x); break;
                    case 3: edit::reverse (s, t, all_2, x, y); break;
                    case 4: edit::paste (s, t, all_2, r (s.length() + 1), edit::copy (s, t, all_2, x, y)); break;
                    case 5: edit::duplicate (s, t, all_2, x, y); break;
                    case 6: edit::silence (s, t, all_2, x, y); break;
                    default: if (r (6) == 0) edit::trim (s, t, all_2, x, y); break;
                }
                for (size_t i = 0; i < 3; ++i)
                {
                    const auto& z = s.tracks[i].sound;
                    if (! all_2 && i != t) good &= samples (z) == samples (others.tracks[i].sound);
                    bool before_ = false;
                    for (const auto& c : edit::clips (z)) { good &= c.part.b > c.part.a && ! (c.empty && before_); before_ = c.empty; }
                    good &= ! before_;                // jamais deux vides de suite, ni un vide a la fin
                }
                if (s.length() > 20000) break;
            }
        }
        check (good, "1800 gestes : les autres pistes ne bougent jamais, les vides restent propres");
    }
    check (QDir (Rescue::root()).entryList (QDir::Dirs | QDir::NoDotAndDotDot).isEmpty(), "a la fin, le dossier de secours est vide");
    check (hashOf (take) == before, "apres tout cela, l'original est intact");

    std::printf ("\n%s (%d verifications, %d echecs)\n", failures == 0 ? "Tous les tests OK" : "DES TESTS ECHOUENT", checks, failures);
    return failures == 0 ? 0 : 1;
}
