// RC1 (15/12) : le moteur range dans l'appli est trouve en premier ; kit range dans l'appli copie dans un
// endroit stable ; projets par defaut dans Documents/Fuzzy Projects (j2), File > Open propose les anciens.
#include "harness.h"

namespace {
void touch (const QString& path, const char* text = "x", bool exe = false)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (text);
    f.close();
    if (exe)
        f.setPermissions (f.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
}
} // namespace

FT_TEST_MAIN ("rc1_test", {
    QTemporaryDir home;
    qputenv ("HOME", home.path().toUtf8());
    qunsetenv ("XDG_DATA_HOME");
    qunsetenv ("FUZZY_ENGINE");
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    const QString here = QCoreApplication::applicationDirPath();

    ft::section ("1. Le moteur range dans l'appli");
    const QString engine = here + "/helpers/fuzzy_pad_sound";
    touch (engine, "#!/bin/sh\n", true);
    ft::check (EngineLink::findEngine() == engine, "trouve en premier : " + EngineLink::findEngine());
    qputenv ("FUZZY_ENGINE", "/bin/ls");
    ft::check (EngineLink::findEngine() == "/bin/ls", "FUZZY_ENGINE reste prioritaire");
    qunsetenv ("FUZZY_ENGINE");
    QDir (here + "/helpers").removeRecursively();
    ft::check (! EngineLink::findEngine().startsWith (here), "sans lui : celui du depot (ou rien)");

    ft::section ("2. Kit range dans l'appli");
    touch (here + "/kits/Essai/01 Kick.wav", "kick");
    touch (here + "/kits/Essai/02 Snare.wav", "snare");
    ft::check (MainWindow::bundledKitsDir() == here + "/kits", "dossier trouve");
    w->loadKit (here + "/kits/Essai");
    const QString sample = w->state.samples[0];
    ft::check (sample.startsWith (home.path()) && sample.endsWith ("/Fuzzy Turtle Software/kits/Essai/01 Kick.wav"), "le projet pointe hors de l'appli : " + sample);
    QDir (here + "/kits").removeRecursively();       // l'appli est effacee ou deplacee
    QFile f (sample);
    ft::check (f.open (QIODevice::ReadOnly) && f.readAll() == "kick", "le son reste la");
    touch (home.path() + "/Music/Fuzzy Kits/Mien/a.wav");
    w->loadKit (home.path() + "/Music/Fuzzy Kits/Mien");
    ft::check (w->state.samples[0] == home.path() + "/Music/Fuzzy Kits/Mien/a.wav", "tes kits : utilises sur place");

    ft::section ("3. Dossier des projets");
    const QString docs = QStandardPaths::writableLocation (QStandardPaths::DocumentsLocation) + "/Fuzzy Projects";
    ft::check (w->projectsDir() == docs && docs.startsWith (home.path()), "par defaut : " + docs);
    // (ce dossier peut etre absent du depot : les projets ont ete ranges ailleurs le 15/12)
    const QString old = QDir::cleanPath (here + "/../../../../prototypes/maschine-hid/projects");
    const bool made = ! QDir (old).exists() && QDir().mkpath (old);
    ft::check (Project::repoDir().endsWith ("prototypes/maschine-hid/projects"), "anciens projets : " + Project::repoDir());
    ft::check (QSettings().value ("general/repoProjectsDir").toString() == Project::repoDir(), "leur dossier est retenu");
    ft::check (w->openStartDir() == Project::repoDir(), "Open : les anciens tant que le nouveau dossier est vide");
    touch (docs + "/NEUF.fuzzy/project.json");
    ft::check (w->openStartDir() == docs, "puis le nouveau dossier");
    QSettings().setValue ("projectsDir", home.path());
    ft::check (w->projectsDir() == home.path(), "un dossier choisi dans Preferences reste choisi");
    if (made)
        QDir().rmdir (old);
})
