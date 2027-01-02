// Fuzzy Quick Audio Editor — la fenetre : gestes, reglages, lecture, export (l'habillage est dans editor_look.cpp). Licence : GPLv3.
#include "editor_window.h"
#include "audio_dialog.h"
#include "desk.h"
#include "export_dialog.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimer>
#include <fuzzy/look.h>
#include "style.h"

namespace T = fuzzy::theme;
using edit::Frames;

EditorWindow::EditorWindow()
{
    ask = [this] (const QString& t, const QString& text, const QStringList& names)
    {
        QMessageBox box (this);
        box.setWindowTitle (t);
        box.setText (text);
        QList<QPushButton*> list;
        for (int i = 0; i < names.size(); ++i)
            list << box.addButton (names[i], i == 0 ? QMessageBox::AcceptRole : i == names.size() - 1 ? QMessageBox::RejectRole
                                             : names[i].startsWith (tr ("Discard")) ? QMessageBox::DestructiveRole : QMessageBox::ActionRole);
        box.setDefaultButton (list.front());
        box.setEscapeButton (list.back());
        box.exec();
        return (int) list.indexOf (static_cast<QPushButton*> (box.clickedButton()));
    };
    runPlugins = [] (PluginDialog& d) { d.exec(); return d.rulesChanged; };
    runExport = [] (ExportDialog& d) { return d.exec() == QDialog::Accepted; };
    askName = [this] (const QString& t, const QString& was) -> QString
    {
        QInputDialog d (this);
        d.setWindowTitle (t);
        d.setLabelText (tr ("Name"));
        d.setTextValue (was);
        d.resize (380, d.sizeHint().height());
        return d.exec() == QDialog::Accepted ? d.textValue().trimmed() : QString();
    };
    askSounds = [this] (const QString& title, bool projects)
    {
        const QString sounds = "*.wav *.aif *.aiff *.mp3 *.flac *.ogg *.m4a *.aac *.caf";
        const QStringList f = QFileDialog::getOpenFileNames (this, title, QSettings().value ("openFolder").toString(),
                                                             (projects ? tr ("Sounds and projects (project.json %1)") : tr ("Sounds (%1)")).arg (sounds) + ";;" + tr ("All files (*)"));
        if (! f.isEmpty()) QSettings().setValue ("openFolder", QFileInfo (projectfile::folderOf (f.front())).absolutePath());
        return f;
    };
    askProject = [this] (const QString& proposed)
    {
        return QFileDialog::getSaveFileName (this, tr ("Save Project"), proposed, tr ("Fuzzy project (*.fuzzy)"), nullptr, QFileDialog::DontConfirmOverwrite);
    };
    askSound = [this] (const QString& lost)
    {
        return QFileDialog::getOpenFileName (this, tr ("Where is “%1”?").arg (QFileInfo (lost).fileName()), QFileInfo (lost).absolutePath(), tr ("All files (*)"));
    };
    AudioDialog::load (player);
    pluginRules();
    auto* pluginTimer = new QTimer (this);
    connect (pluginTimer, &QTimer::timeout, this, &EditorWindow::pluginTick);
    pluginTimer->start (40);
    if (const QString f = QSettings().value ("takeRunning").toString(); ! f.isEmpty())
    {
        QSettings().remove ("takeRunning");
        if (QFileInfo (f).size() > 1000) QTimer::singleShot (0, this, [this, f] { say (tr ("The app stopped during a recording. The take is kept: %1").arg (QDir::toNativeSeparators (f)), 60000); });
    }
    clickOf = ClickSettings::load();
    theme = T::choiceFrom (QSettings().value ("theme").toString());
    T::tellSystem (theme);
    wearTheme();
    build();
    T::follow (this, [this] { return theme; }, [this] { wearTheme(); });
    timer = new QTimer (this);
    connect (timer, &QTimer::timeout, this, &EditorWindow::tick);
    timer->start (30);
    rescueTimer = new QTimer (this);
    rescueTimer->setSingleShot (true);
    rescueTimer->setInterval (1000);
    connect (rescueTimer, &QTimer::timeout, this, &EditorWindow::saveRescue);
    turnTimer = new QTimer (this);
    turnTimer->setSingleShot (true);
    turnTimer->setInterval (1000);
    connect (turnTimer, &QTimer::timeout, this, [this] { freshen(); refresh(); });
    audio::PluginDock::get().locate = [] (const edit::Plug& p) { return plugins::locate (QString::fromStdString (p.xml), QString::fromStdString (p.maker)).toStdString(); };
    connect (&job, &Job::changed, this, &EditorWindow::refresh);
    fillEmpty();
    refresh();
}
// AE5a : deplacer, ou choisir une partie. Retenu
void EditorWindow::setMouse (WaveView::Mode m)
{
    (m == WaveView::move ? act.move : act.range)->setChecked (true);
    wave->setMode (m);
    QSettings().setValue ("mouseMode", m == WaveView::move ? "move" : "select");
    refresh();
}
void EditorWindow::setTheme (T::Choice c)
{
    theme = c;
    QSettings().setValue ("theme", T::choiceName (c));
    for (QAction* a : themeActions->actions()) a->setChecked (a->data().toString() == T::choiceName (c));
    T::tellSystem (c);
    wearTheme();
}
void EditorWindow::wearTheme()
{
    T::wear (T::lookOf (theme), editorStyle);
    emit themeChanged();
}
EditorWindow::~EditorWindow()
{
    job.disconnect (this);
    job.stop();
    player.stop();
    audio::PluginDock::get().shutDown();
}

// ------------------------------------------------------------------------------------------------ ouvrir, quitter
void EditorWindow::leave (std::function<void()> then)
{
    freshen();
    if (! unsaved()) return then();
    const auto drop = [&] { pluginsTurned = false; savedId = history[now].id; rescueTimer->stop(); rescue.clear(); then(); };
    if (! projectFolder.isEmpty())
    {
        const int answer = ask (tr ("Save the project?"), tr ("“%1” has edits that are not saved. Leaving loses them.").arg (name),
                                { tr ("Save"), tr ("Discard Edits"), tr ("Cancel") });
        if (answer == 0) saveProject (then);
        else if (answer == 1) drop();
        return;
    }
    const int answer = ask (tr ("Not saved yet"), tr ("The edits of “%1” are not in a project and not exported. Leaving loses them.").arg (name),
                            { tr ("Save Project…"), tr ("Export…"), tr ("Discard Edits"), tr ("Cancel") });
    if (answer == 0) saveProject (then);
    else if (answer == 1) exportSound (then);
    else if (answer == 2) drop();
}
void EditorWindow::openFile (const QString& file)
{
    if (job.running() || recording()) return;
    closePanel();
    leave ([this, file] { projectfile::isProject (file) || file.endsWith (".fuzzy") ? loadProject (projectfile::folderOf (file)) : load_ (file); });
}
void EditorWindow::load_ (const QString& file)
{
    stopPlaying();
    auto result = std::make_shared<std::shared_ptr<edit::Source>>();
    const std::string from = QFileInfo (file).absoluteFilePath().toStdString(), work = rescue.workFile().toStdString();
    const int before = hasSound() ? 1 : 0;
    busyText->setText (tr ("Opening “%1”").arg (QFileInfo (file).fileName()));
    pages->setCurrentIndex (2);
    job.start ([=] (const Job::GoOn& goOn) { return audio::open (from, work, *result, goOn); }, [=, this] (QString error)
    {
        pages->setCurrentIndex (before);
        if (! error.isEmpty()) return say (tr ("“%1” cannot be opened: %2").arg (QFileInfo (file).fileName(), error), 15000);
        begin (edit::single (edit::fromSource (*result)), QFileInfo (file).fileName(), 0);
        remember (QString::fromStdString (from), (double) (*result)->frames / (*result)->rate);
        if ((*result)->cutShort) say (tr ("“%1” stops before its announced end: the file may be damaged").arg (name), 20000);
    });
}
// AE2a : un projet. Un son qui a bouge est cherche a cote, puis demande ; rien n'est ferme avant que tout soit trouve
void EditorWindow::loadProject (const QString& folder)
{
    stopPlaying();
    const QString shownName = QFileInfo (folder).fileName();
    auto p = std::make_shared<projectfile::Loaded>();
    if (const QString error = projectfile::load (folder, *p); ! error.isEmpty()) return say (tr ("“%1” cannot be opened: %2").arg (shownName, error), 15000);
    bool moved = false;
    QString lastPlace;
    for (projectfile::Media& m : p->media)
    {
        const QString wanted = m.path, file = QFileInfo (wanted).fileName();
        while (! QFileInfo (m.path).isFile())
        {
            m.path = wanted;
            QString found = projectfile::findNear (m, folder);
            if (const QFileInfo same (lastPlace + "/" + file); found.isEmpty() && ! lastPlace.isEmpty() && same.isFile() && same.size() == m.size) found = same.absoluteFilePath();
            if (found.isEmpty())
            {
                const int answer = ask (tr ("Where is the original sound?"),
                                        tr ("“%1” uses a sound that has moved, or its disk is not connected.\n\n%2\nLast seen in %3  ·  %4")
                                            .arg (shownName, file, QDir::toNativeSeparators (QFileInfo (wanted).absolutePath()), clockText (m.frames, m.rate > 0 ? m.rate : 44100, false)),
                                        { tr ("Locate…"), tr ("Try Again"), tr ("Cancel") });
                if (answer == 1) continue;
                if (answer != 0) return;
                found = askSound (wanted);
                if (found.isEmpty()) continue;
                if (QFileInfo (found).size() != m.size
                    && ask (tr ("Another sound?"), tr ("“%1” is not the same file as the one in the project. The edits may not fall in the right place.").arg (QFileInfo (found).fileName()),
                            { tr ("Choose Another"), tr ("Use It Anyway"), tr ("Cancel") }) != 1) continue;
                lastPlace = QFileInfo (found).absolutePath();
            }
            m.path = found;
            moved = true;
        }
    }
    auto sources = std::make_shared<std::vector<edit::SourcePtr>> (p->media.size());
    std::vector<std::string> work;
    for (size_t i = 0; i < p->media.size(); ++i) work.push_back (rescue.workFile().toStdString());
    const int before = hasSound() ? 1 : 0;
    busyText->setText (tr ("Opening “%1”").arg (shownName));
    pages->setCurrentIndex (2);
    job.start ([=] (const Job::GoOn& goOn) -> std::string
    {
        for (size_t i = 0; i < p->media.size(); ++i)
        {
            std::shared_ptr<edit::Source> one;
            const std::string file = p->media[i].path.toStdString();
            if (const auto e = audio::open (file, work[i], one, [&] (double x) { return goOn (((double) i + x) / (double) p->media.size()); }, p->media[i].converted); ! e.empty())
                return e == audio::kStopped ? e : "“" + p->media[i].path.section ('/', -1).toStdString() + "”: " + e;
            if (p->media[i].rate > 0 && std::abs (one->nativeRate - p->media[i].rate) > 0.5) return "“" + one->name + "” is not at the same sample rate as before";
            (*sources)[i] = one;
        }
        return {};
    }, [=, this] (QString error)
    {
        pages->setCurrentIndex (before);
        edit::Song s;
        if (error.isEmpty() && ! projectfile::songFromJson (p->montage, *sources, s)) error = tr ("it is damaged");
        if (! error.isEmpty()) return say (tr ("“%1” cannot be opened: %2").arg (shownName, error), 15000);
        projectData = p->data;
        begin (s, shownName, 0, folder);
        remember (folder, (double) s.length() / s.rate());
        bool different = false;
        for (size_t i = 0; i < sources->size(); ++i)
        {
            const bool same = QFileInfo (p->media[i].path).size() == p->media[i].size;
            different |= ! same;
            if (same) hashes[p->media[i].path] = p->media[i].sha256;
        }
        if (moved) writeProject (folder, false, {});  // la prochaine fois, il sera trouve tout de suite
        else if (different) say (tr ("The original sound has changed since this project was saved: check the edits"), 20000);
    });
}
void EditorWindow::begin (const edit::Song& s, const QString& n, int edits, const QString& project_)
{
    name = n;
    projectFolder = project_;
    message.clear();
    if (projectFolder.isEmpty()) projectData = {};
    history.clear();
    active = armed = 0;
    fxOpen = noFx;
    if (! s.mixing) mixerOn = false;
    history.push_back ({ s, 0, ++nextCut, 0, 0, 0, {}, nextId++, {} });
    act.allTracks->setChecked (false);
    picked.clear();
    aimed = false;
    wave->forgetHeights();
    now = 0;
    pluginsTurned = false;
    audio::PluginDock::get().closeAll();
    audio::PluginDock::get().follow (s);
    editsBefore = edits;
    savedId = edits > 0 ? 0 : history[0].id;          // restaure : pas encore exporte
    for (const edit::Track& t : s.tracks) for (const edit::Piece& p : t.sound.pieces)
        if (p.source != nullptr) originals.insert (QFileInfo (QString::fromStdString (p.source->original)).canonicalFilePath());
    wave->select (0, 0);
    wave->setCursor (0);
    pages->setCurrentIndex (1);
    showSound();
    wave->showAll();
    wave->setFocus();
    refresh();
}
void EditorWindow::restore (const QString& folder)
{
    if (job.running()) return;
    auto s = std::make_shared<edit::Song>();
    auto sources = std::make_shared<std::vector<std::shared_ptr<edit::Source>>>();
    QString n, project_;
    int edits = 0;
    if (! Rescue::load (folder, *s, *sources, n, edits, project_)) return say (tr ("This rescue copy cannot be read."), 15000);
    busyText->setText (tr ("Restoring “%1”").arg (n));
    pages->setCurrentIndex (2);
    job.start ([=] (const Job::GoOn& goOn) -> std::string
    {
        for (size_t i = 0; i < sources->size(); ++i)
        {
            edit::Source& one = *(*sources)[i];
            const Frames before = one.frames;
            if (const auto e = audio::reopen (one, [&] (double p) { return goOn (((double) i + p) / (double) sources->size()); }); ! e.empty())
                return e == audio::kStopped ? e : "“" + one.name + "” is missing or cannot be read (" + one.path + ")";
            if (one.frames != before) return "“" + one.name + "” has changed since";
        }
        return {};
    }, [=, this] (QString error)
    {
        if (! error.isEmpty())                        // la copie reste : le disque est peut-etre seulement debranche
        {
            pages->setCurrentIndex (0);
            return say (tr ("Not restored: %1").arg (error), 20000);
        }
        rescue.adopt (folder);
        projectfile::Loaded was;                      // les blocs des autres applis, s'il etait dans un projet
        projectData = ! project_.isEmpty() && projectfile::load (project_, was).isEmpty() ? was.data : QJsonObject();
        begin (*s, n, std::max (1, edits), project_);
        rescueTimer->start();
    });
}
void EditorWindow::closeEvent (QCloseEvent* e)
{
    if (recording()) { e->ignore(); return finishRecording (tr ("The take is finished and kept. Close again to leave.")); }
    if (! closing) freshen();
    if (closing || ! unsaved()) { if (mixerPlace == away) QSettings().setValue ("mixer/place", mixerWindow->saveGeometry()); mixerWindow->hide(); stopPlaying(); job.stop(); e->accept(); return; }
    e->ignore();
    closePanel();
    leave ([this] { closing = true; QTimer::singleShot (0, this, &QWidget::close); });
}
void EditorWindow::dragEnterEvent (QDragEnterEvent* e) { if (! recording() && e->mimeData()->hasUrls() && e->mimeData()->urls().front().isLocalFile()) e->acceptProposedAction(); }
// AE2b, 5a : un son ouvert, un fichier son au-dessus de l'onde : un trait montre ou il va entrer
static QStringList soundsIn (const QMimeData* m)
{
    QStringList list;
    for (const QUrl& u : m->urls()) if (u.isLocalFile()) list << u.toLocalFile();
    return list;
}
static bool isAnyProject (const QString& f) { return projectfile::isProject (f) || f.endsWith (".fuzzy", Qt::CaseInsensitive); }
// AE4f : Option (Alt ailleurs) tenue, l'ancienne facon : bout a bout. Pendant un glisser du Finder, l'evenement ne le dit pas toujours : on demande aussi au clavier
static bool endToEnd (const QDropEvent* e) { return ((e->modifiers() | QGuiApplication::queryKeyboardModifiers()) & Qt::AltModifier) != 0; }
void EditorWindow::dragMoveEvent (QDragMoveEvent* e)
{
    const QStringList files = soundsIn (e->mimeData());
    if (files.isEmpty()) return;
    e->acceptProposedAction();
    if (pages->currentIndex() != 1 || std::any_of (files.begin(), files.end(), isAnyProject)) return;
    const QPoint p = wave->mapFrom (this, e->position().toPoint());
    const bool above = wave->rect().contains (p);
    int lane = active;
    if (above && song().mixing)
    {
        lane = std::max (0, wave->laneAt (p.y()));
        if (lane >= edit::kTracks) lane = edit::kTracks - 1;
    }
    if (files.size() > 1 && ! endToEnd (e))
    {
        const int room = edit::kTracks - (int) song().tracks.size();
#ifdef Q_OS_MACOS
        const QString other = tr ("Option: one after the other");
#else
        const QString other = tr ("Alt: one after the other");
#endif
        wave->setDrop (above ? wave->at (p.x()) : wave->cursorAt(), files.size() <= room ? tr ("%1 new tracks").arg (files.size()) + "  (" + other + ")" : tr ("%1 tracks at most: room for %2").arg (edit::kTracks).arg (std::max (0, room)), wave->laneCount());
        return;
    }
    wave->setDrop (above ? wave->at (p.x()) : wave->cursorAt(),
                   files.size() == 1 ? (lane >= wave->laneCount() ? tr ("New track with “%1”") : song().mixing ? tr ("Put “%1” here") : tr ("Insert “%1” here")).arg (QFileInfo (files.front()).fileName())
                                        : (song().mixing ? tr ("Put %1 sounds here") : tr ("Insert %1 sounds here")).arg (files.size()), lane);
}
void EditorWindow::dragLeaveEvent (QDragLeaveEvent*) { wave->setDrop (-1, {}); }
void EditorWindow::dropEvent (QDropEvent* e)
{
    const QStringList files = soundsIn (e->mimeData());
    const Frames at = wave->dropAt() >= 0 ? wave->dropAt() : wave->cursorAt();
    const int lane = wave->dropAt() >= 0 ? wave->dropLane() : active;
    wave->setDrop (-1, {});
    if (files.isEmpty()) return;
    e->acceptProposedAction();
    const bool joined = endToEnd (e);
    QTimer::singleShot (0, this, [=, this]
    {
        if (const auto project = std::find_if (files.begin(), files.end(), isAnyProject); project != files.end()) return openFile (*project);
        const bool open = pages->currentIndex() == 1;
        if (files.size() == 1) open ? insertFiles (files, at, lane) : openFile (files.front());
        else joined ? insertFiles (files, open ? at : 0, lane) : insertTracks (files, open ? at : 0);
    });
}
// Plusieurs sons lus d'un coup ; un son illisible est saute, et nomme a la fin. room : au-dela, ils ne sont pas lus
struct EditorWindow::Loaded { QStringList files; std::vector<std::shared_ptr<edit::Source>> sounds; std::vector<std::string> errors; int room = 0; };
void EditorWindow::loadSounds (const QStringList& files, int room, std::function<void (const Loaded&)> done, bool fresh)
{
    closePanel();
    stopPlaying();
    auto all = std::make_shared<Loaded>();
    std::vector<std::string> from, work;
    for (const QString& f : files)
    {
        all->files << QFileInfo (f).absoluteFilePath();
        from.push_back (all->files.back().toStdString());
        work.push_back (rescue.workFile().toStdString());
    }
    all->sounds.resize (from.size());
    all->errors.resize (from.size());
    all->room = room;
    const double wanted = hasSound() && ! fresh ? song().rate() : 0;                     // rien d'ouvert : la frequence du premier son lu
    const int before = hasSound() ? 1 : 0;
    busyText->setText (files.size() == 1 ? tr ("Inserting “%1”").arg (QFileInfo (files.front()).fileName()) : tr ("Opening %1 sounds").arg (files.size()));
    pages->setCurrentIndex (2);
    job.start ([=] (const Job::GoOn& goOn) -> std::string
    {
        double rate = wanted;
        int read = 0;
        for (size_t k = 0; k < from.size() && read < room; ++k)
        {
            all->errors[k] = audio::open (from[k], work[k], all->sounds[k], [&] (double p) { return goOn (((double) k + p) / (double) from.size()); }, rate);
            if (all->errors[k] == audio::kStopped) return audio::kStopped;
            if (! all->errors[k].empty()) { all->sounds[k] = nullptr; continue; }
            ++read;
            if (rate <= 0) rate = all->sounds[k]->rate;
        }
        return {};
    }, [=, this] (QString error)
    {
        pages->setCurrentIndex (before);
        if (error.isEmpty()) done (*all);
    });
}
// Ce qui n'est pas entre, et pourquoi ; puis ce qui a ete converti
void EditorWindow::sayLoaded (const Loaded& all)
{
    QStringList bad, late, cut, converted;
    double from = 0;
    for (size_t k = 0; k < all.sounds.size(); ++k)
    {
        const QString shown = tr ("“%1”").arg (QFileInfo (all.files[(qsizetype) k]).fileName());
        if (const auto& s = all.sounds[k]; s != nullptr)
        {
            if (s->cutShort) cut << shown;
            if (std::abs (s->nativeRate - s->rate) > 0.5) { converted << shown; from = s->nativeRate; }
        }
        else if (all.errors[k].empty()) late << shown;
        else bad << (all.files.size() == 1 ? shown : shown + " (" + QString::fromStdString (all.errors[k]) + ")");
    }
    const auto names = [] (const QStringList& l) { return l.size() <= 3 ? l.join (", ") : tr ("%1 and %2 more").arg (QStringList (l.mid (0, 3)).join (", ")).arg (l.size() - 3); };
    QStringList words;
    if (! bad.isEmpty()) words << (all.files.size() == 1 ? tr ("%1 cannot be inserted: %2").arg (bad.front(), QString::fromStdString (all.errors.front())) : tr ("Not added: %1").arg (names (bad)));
    if (! late.isEmpty()) words << tr ("%1 tracks at most, not added: %2").arg (edit::kTracks).arg (names (late));
    if (! cut.isEmpty()) words << tr ("Stops before its announced end, the file may be damaged: %1").arg (names (cut));
    if (converted.size() == 1) words << tr ("%1 was converted from %2 to %3 kHz").arg (converted.front()).arg (from / 1000).arg (song().rate() / 1000);
    else if (! converted.isEmpty()) words << tr ("%1 sounds were converted to %2 kHz").arg (converted.size()).arg (song().rate() / 1000);
    if (! words.isEmpty()) say (words.join (".  "), bad.isEmpty() && late.isEmpty() && cut.isEmpty() ? 10000 : 20000);
}
// L'un apres l'autre sur une piste. track : -1, celle choisie ; apres la derniere : une piste neuve
void EditorWindow::insertFiles (const QStringList& files, Frames at, int track_)
{
    if (files.isEmpty() || job.running() || recording()) return;
    const int to = ! hasSound() ? 0 : track_ < 0 ? active : std::min (track_, (int) song().tracks.size());
    if (hasSound() && to >= edit::kTracks) return say (tr ("%1 tracks at most").arg (edit::kTracks));
    loadSounds (files, (int) files.size(), [=, this] (const Loaded& all)
    {
        const bool open = hasSound();
        const int was = active;
        edit::Song s = open ? song() : edit::Song {};
        Frames next = at;
        int lane = to;
        for (size_t k = 0; k < all.sounds.size(); ++k)
        {
            if (all.sounds[k] == nullptr) continue;
            const QFileInfo file (all.files[(qsizetype) k]);
            const std::string label = file.completeBaseName().toStdString();
            edit::Pieces what = edit::fromSource (all.sounds[k]).pieces;
            const Frames n = edit::lengthOf (what);
            if (s.tracks.empty())                     // rien d'ouvert : le premier ouvre le montage
            {
                s = edit::single (edit::fromSource (all.sounds[k]));
                s.tracks[0].sound.pieces.front().label = label;
                next = n;
                continue;
            }
            if (lane >= (int) s.tracks.size()) lane = edit::addTrack (s, label, baseName().toStdString());
            edit::Sound& t = s.tracks[(size_t) lane].sound;
            edit::join (t, what, all.sounds[k]->channels);
            if (s.mixing) { what.front().split = true; what.front().label = label; edit::cover (t, next, what); }        // 7a : recouvre
            else edit::insertPart (t, next, std::move (what), label);
            originals.insert (file.canonicalFilePath());
            next += n;
        }
        if (! s.tracks.empty() && next > at)
        {
            if (! open) begin (s, tr ("Mix"), 0);
            else
            {
                const bool fresh = s.tracks.size() > song().tracks.size();
                active = lane;
                commit (tr ("Insert"), std::move (s), at, next, at);
                if (fresh) history[now - 1].track = was;
                wave->reveal (at, next);
            }
        }
        sayLoaded (all);
    });
}
// L'ordre des noms, comme dans le Finder : « 2 Kick » avant « 10 Bass », sans regarder les majuscules (QCollator ne sait pas compter dans toutes les langues)
static bool nameBefore (const QString& a, const QString& b)
{
    const auto digit = [] (QChar c) { return c >= '0' && c <= '9'; };
    qsizetype i = 0, k = 0;
    while (i < a.size() && k < b.size())
    {
        if (digit (a[i]) && digit (b[k]))
        {
            const auto number = [&] (const QString& s, qsizetype& at) { while (at < s.size() && s[at] == '0') ++at; const qsizetype from = at; while (at < s.size() && digit (s[at])) ++at; return s.mid (from, at - from); };
            const QString x = number (a, i), y = number (b, k);
            if (x.size() != y.size()) return x.size() < y.size();
            if (x != y) return x < y;
            continue;
        }
        if (const int d = QString::localeAwareCompare (a.mid (i, 1).toCaseFolded(), b.mid (k, 1).toCaseFolded()); d != 0) return d < 0;
        ++i;
        ++k;
    }
    return a.size() - i < b.size() - k;
}
// AE4f : chacun sa piste, toujours neuve, et tous au meme endroit (les pistes separees d'un morceau)
void EditorWindow::openFiles (const QStringList& files)
{
    if (files.isEmpty() || job.running() || recording()) return;
    if (const auto project = std::find_if (files.begin(), files.end(), isAnyProject); project != files.end()) return openFile (*project);
    if (files.size() == 1) return openFile (files.front());
    if (! hasSound()) return insertTracks (files, 0);
    const int answer = ask (tr ("Open %1 sounds").arg (files.size()), tr ("Add them to “%1” as new tracks, or open them on their own?").arg (baseName()), { tr ("Add as Tracks"), tr ("Open New"), tr ("Cancel") });
    if (answer == 0) insertTracks (files, 0);
    else if (answer == 1) leave ([this, files] { insertTracks (files, 0, -1, true); });
}
void EditorWindow::openHere (int lane, Frames at)
{
    if (! hasSound() || job.running() || recording()) return;
    const QStringList files = askSounds (tr ("Sound to put here (several: one track each)"), false);
    files.size() == 1 ? insertFiles (files, at, lane) : insertTracks (files, at, lane < (int) song().tracks.size() ? lane : -1);
}
// onto : le premier son va sur cette piste-la ; fresh : un nouveau montage, meme si un autre est ouvert
void EditorWindow::insertTracks (QStringList files, Frames at, int onto, bool fresh)
{
    if (files.isEmpty() || job.running() || recording()) return;
    const int room = edit::kTracks - (hasSound() && ! fresh ? (int) song().tracks.size() : 0) + (onto >= 0 ? 1 : 0);
    if (room <= 0) return say (tr ("%1 tracks at most").arg (edit::kTracks));
    std::stable_sort (files.begin(), files.end(), [] (const QString& a, const QString& b) { return nameBefore (QFileInfo (a).fileName(), QFileInfo (b).fileName()); });
    loadSounds (files, room, [=, this] (const Loaded& all)
    {
        const bool open = hasSound() && ! fresh, mixing = open && song().mixing;
        const int was = active;
        edit::Song s = open ? song() : edit::Song {};
        QString only;
        int first = -1;
        Frames end = at;
        for (size_t k = 0; k < all.sounds.size(); ++k)
        {
            if (all.sounds[k] == nullptr) continue;
            const QFileInfo file (all.files[(qsizetype) k]);
            const std::string label = file.completeBaseName().toStdString();
            if (s.tracks.empty())                     // rien d'ouvert : la premiere piste
            {
                s = edit::single (edit::fromSource (all.sounds[k]));
                only = file.fileName();
                first = 0;
                continue;
            }
            const int lane = onto >= 0 && first < 0 ? onto : edit::addTrack (s, label, (open ? baseName() : QFileInfo (only).completeBaseName()).toStdString());
            if (first < 0) first = lane;
            edit::Pieces what = edit::fromSource (all.sounds[k]).pieces;
            end = std::max (end, at + edit::lengthOf (what));
            edit::Sound& t = s.tracks[(size_t) lane].sound;
            edit::join (t, what, all.sounds[k]->channels);
            what.front().split = true;
            what.front().label = label;
            edit::cover (t, at, what);
            originals.insert (file.canonicalFilePath());
        }
        if (first >= 0 && ! open) begin (s, s.mixing ? tr ("Mix") : only, 0);
        else if (first >= 0)
        {
            active = first;
            commit (tr ("Add Tracks"), std::move (s), at, at, at);
            history[now - 1].track = was;
            if (mixing) { down->setValue (down->maximum()); wave->reveal (at, end); }
            else wave->showAll();
        }
        sayLoaded (all);
    }, fresh);
}
void EditorWindow::paste()
{
    closePanel();
    if (clipboard.empty() || ! hasSound() || job.running()) return;
    if (std::abs (clipboardRate - song().rate()) < 0.5) return pasteNow();
    stopPlaying();                                    // une autre frequence : les sons copies sont convertis d'abord
    auto pairs = std::make_shared<std::vector<std::pair<edit::SourcePtr, edit::SourcePtr>>>();
    std::vector<std::string> work;
    for (const edit::Copied& c : clipboard) for (const edit::Piece& p : c.pieces)
        if (p.source != nullptr && std::none_of (pairs->begin(), pairs->end(), [&] (const auto& x) { return x.first == p.source; }))
        {
            pairs->push_back ({ p.source, nullptr });
            work.push_back (rescue.workFile().toStdString());
        }
    const double rate = song().rate(), was = clipboardRate;
    busyText->setText (tr ("Converting from %1 to %2 kHz").arg (was / 1000).arg (rate / 1000));
    pages->setCurrentIndex (2);
    job.start ([=] (const Job::GoOn& goOn) -> std::string
    {
        for (size_t i = 0; i < pairs->size(); ++i)
        {
            std::shared_ptr<edit::Source> one;
            if (const auto e = audio::convert (*(*pairs)[i].first, rate, work[i], one, [&] (double p) { return goOn (((double) i + p) / (double) pairs->size()); }); ! e.empty()) return e;
            (*pairs)[i].second = one;
        }
        return {};
    }, [=, this] (QString error)
    {
        pages->setCurrentIndex (1);
        if (! error.isEmpty()) return say (tr ("Not pasted: %1").arg (error), 15000);
        for (edit::Copied& c : clipboard) c.pieces = edit::rescaled (c.pieces, *pairs);                       // la prochaine fois, c'est deja fait
        clipboardRate = rate;
        pasteNow();
    });
}
void EditorWindow::pasteNow()
{
    edit::Song s = song();
    const Frames at = wave->hasSelection() ? wave->selectionStart() : on ? player.position() : wave->cursorAt();
    if (wave->hasSelection()) for (size_t i : targets()) edit::remove (s, i, everywhere(), at, wave->selectionEnd());
    edit::paste (s, (size_t) active, everywhere(), at, clipboard);                    // une piste : pousse la suite ; plusieurs : recouvre
    Frames n = 0;
    for (const edit::Copied& c : clipboard) n = std::max (n, edit::lengthOf (c.pieces));
    commit (tr ("Paste"), std::move (s), 0, 0, at + n);
}
bool EditorWindow::eventFilter (QObject* o, QEvent* e)
{
    if (o == mixerWindow && e->type() == QEvent::Close && mixerPlace == away)         // fermer la fenetre : le Mixer revient a sa place, les ondes restent devant
    {
        mixerAway = false;
        QSettings().setValue ("mixer/detached", false);
        showMixer (false);
        e->ignore();
        return true;
    }
    if (o == pan && e->type() == QEvent::MouseButtonDblClick) { pan->setValue (0); return true; }
    return QMainWindow::eventFilter (o, e);
}
void EditorWindow::remember (const QString& file, double length)
{
    QStringList list = QSettings().value ("recent").toStringList();
    list.removeIf ([&] (const QString& l) { return l.section ('\t', 0, 0) == file; });
    list.prepend (file + '\t' + QString::number (length) + '\t' + QDate::currentDate().toString (Qt::ISODate));
    QSettings().setValue ("recent", QStringList (list.mid (0, 12)));
    fillRecent();
}
// File > Open Recent (AE7a1) : la liste de la page de depart. Un fichier absent (disque debranche) n'est pas montre, mais reste retenu
void EditorWindow::fillRecent()
{
    recentMenu->clear();
    QStringList files, names;
    for (const QString& l : QSettings().value ("recent").toStringList())
        if (const QString file = l.section ('\t', 0, 0); files.size() < 10 && QFileInfo::exists (file)) { files << file; names << QFileInfo (file).fileName(); }
    for (qsizetype i = 0; i < files.size(); ++i)
    {
        QString words = names[i];
        if (names.count (words) > 1) words += " — " + QFileInfo (QFileInfo (files[i]).absolutePath()).fileName();             // deux fois le meme nom : avec le dossier
        recentMenu->addAction (words.replace ('&', "&&"), this, [this, file = files[i]] { openFile (file); })->setToolTip (QDir::toNativeSeparators (files[i]));
    }
    if (files.isEmpty()) recentMenu->addAction (tr ("(nothing yet)"))->setEnabled (false);
    recentMenu->addSeparator();
    recentMenu->addAction (tr ("Clear Menu"), this, [this] { QSettings().remove ("recent"); fillEmpty(); QTimer::singleShot (0, this, &EditorWindow::fillRecent); })->setEnabled (! files.isEmpty());
}

// ------------------------------------------------------------------------------------------------ l'historique
bool EditorWindow::everywhere() const { return hasSound() && song().mixing && act.allTracks->isChecked(); }
std::pair<Frames, Frames> EditorWindow::playRange() const
{
    return wave->hasSelection() ? std::pair { wave->selectionStart(), wave->selectionEnd() } : std::pair { Frames (0), song().length() };
}
std::pair<Frames, Frames> EditorWindow::range() const { return rangeOf ((size_t) active); }
std::pair<Frames, Frames> EditorWindow::rangeOf (size_t i) const
{
    return wave->hasSelection() || ! song().mixing || everywhere() ? playRange() : edit::content (song().tracks[i].sound);
}
// « All Tracks » : une seule fois, les gestes de song.h s'en occupent
std::vector<size_t> EditorWindow::targets() const
{
    if (! several()) return { (size_t) active };
    std::vector<size_t> list;
    for (size_t i = 0; i < song().tracks.size(); ++i) if (picked.contains (song().tracks[i].id)) list.push_back (i);
    return list;
}
void EditorWindow::changeEach (const QString& what, const std::function<void (edit::Sound&)>& how)
{
    changeSong (what, [&] (edit::Song& s) { for (size_t i : targets()) how (s.tracks[i].sound); });
}
void EditorWindow::commit (const QString& label, edit::Song s, Frames a, Frames b, Frames cursor)
{
    freshen();
    audio::PluginDock::get().capture (s);             // elle a ete copiee juste avant
    State& before = history[now];
    before.a = wave->selectionStart();
    before.b = wave->selectionEnd();
    before.cursor = wave->cursorAt();
    if (before.song.tracks.size() == s.tracks.size()) before.track = active;
    history.resize (now + 1);
    history.push_back ({ std::move (s), active, ++nextCut, a, b, cursor, label, nextId++, {} });
    go (now + 1);
}
void EditorWindow::commit (const QString& label, edit::Sound one, Frames a, Frames b, Frames cursor)
{
    edit::Song s = song();
    if (s.mixing) edit::settle (one);
    s.tracks[(size_t) active].sound = std::move (one);
    commit (label, std::move (s), a, b, cursor);
}
// Un reglage du mixage : dans l'historique, mais la lecture continue
void EditorWindow::setMix (const QString& label, const std::function<void (edit::Song&)>& how)
{
    if (! hasSound() || (job.running() && ! measures())) return;
    edit::Song s = song();
    how (s);
    if (edit::sameMix (s, song())) return player.setMix (s);
    closePanel();
    freshen();
    audio::PluginDock::get().capture (s);
    State next = history[now];
    next.song = std::move (s);
    next.track = active;
    next.a = wave->selectionStart();
    next.b = wave->selectionEnd();
    next.cursor = wave->cursorAt();
    next.label = label;
    next.id = nextId++;
    history.resize (now + 1);
    history.push_back (std::move (next));
    go (now + 1);
}
void EditorWindow::go (size_t to)
{
    bringBack (to);
    const bool same = history[to].cut == history[now].cut, playing = on && ! same;                   // seul le mixage change : rien ne s'arrete
    if (playing) { player.stop(); on = false; }
    now = to;
    const State& s = history[now];
    audio::PluginDock::get().follow (s.song);
    active = std::clamp (s.track, 0, (int) s.song.tracks.size() - 1);
    std::erase_if (picked, [&s] (int id) { return std::none_of (s.song.tracks.begin(), s.song.tracks.end(), [id] (const edit::Track& t) { return t.id == id; }); });
    if (picked.size() < 2 || ! picked.contains (s.song.tracks[(size_t) active].id)) picked.clear();
    shown = none;
    strip->hide();
    wave->setFade ({});
    showSound();
    if (same)
    {
        player.setMix (song());
        if (on && ! recording() && ! player.reaches (song())) restartHere();                              // une sortie de plus a ouvrir
    }
    else
    {
        wave->select (s.a, s.b);
        wave->setCursor (s.cursor, true);
    }
    unsaved() ? rescueTimer->start() : rescue.clear();
    if (playing && song().length() > 0) playFrom (s.cursor);
    refresh();
}
void EditorWindow::changeSong (const QString& what, const std::function<void (edit::Song&)>& how)
{
    closePanel();
    edit::Song s = song();
    how (s);
    commit (what, std::move (s), wave->selectionStart(), wave->selectionEnd(), on ? player.position() : wave->cursorAt());
}
void EditorWindow::change (const QString& what, const std::function<void (edit::Sound&)>& how)
{
    closePanel();
    edit::Sound s = sound();
    how (s);
    commit (what, std::move (s), wave->selectionStart(), wave->selectionEnd(), on ? player.position() : wave->cursorAt());
}
void EditorWindow::showSound()
{
    const edit::Song& s = heard();
    const std::set<int> together = several() ? picked : std::set<int>();
    wave->setSong (s, active, everywhere(), together);
    overview->setSound (s.tracks.front().sound);
    overview->setVisible (! s.mixing);
    pages->widget (1)->layout()->setContentsMargins (s.mixing ? 0 : 24, s.mixing ? 0 : 12, s.mixing ? 0 : 24, 0);       // les pistes prennent toute la largeur
    foot->layout()->setContentsMargins (s.mixing ? 24 : 0, 0, s.mixing ? 24 : 0, 0);
    heads->setVisible (s.mixing);
    master->setVisible (s.mixing);
    acrossRow->setVisible (s.mixing);
    heightBox->setVisible (s.mixing);
    for (QAction* a : { act.shortTracks, act.tallTracks }) a->setEnabled (s.mixing);
    if (s.mixing) { heads->setSong (s, active, armed, fxOpen == trackFx, together, aimed); master->setLevel (s.master); master->setEffects ((int) s.masterFx.size(), fxOpen == masterFx); }
    if ((fxOpen == masterFx || fxOpen == busFx) && ! s.mixing) fxOpen = noFx;
    placeMixer();
    const bool fxHere = fxOpen != noFx && mixerPlace != away;                         // sinon, dans la fenetre du Mixer
    fxPanel->setVisible (fxOpen != noFx);
    if (fxOpen != noFx) fxPanel->show_ (s, fxChain());
    foot->setVisible (! s.mixing || ! fxHere);
    setMinimumHeight (fxHere ? 700 : 560);
    mixerWindow->setMinimumSize (mixer->busesSeen() ? 760 : 620, fxOpen != noFx ? 560 : 340);
    tellMixer();
    down->setVisible (s.mixing && wave->scrollMost() > 0);
}

// ------------------------------------------------------------------------------------------------ les pistes (AE4b1)
void EditorWindow::chooseTrack (int n)
{
    if (! hasSound() || recording() || n == active || n < 0 || n >= (int) song().tracks.size()) return;
    if (shown != none && ! everywhere()) closePanel();
    active = n;
    aimed = false;
    if (! picked.contains (song().tracks[(size_t) n].id)) picked.clear();
    showSound();
    refresh();
}
void EditorWindow::pickTrack (int n, Qt::KeyboardModifiers keys)
{
    if (! hasSound() || recording() || n < 0 || n >= (int) song().tracks.size()) return;
    const auto& all = song().tracks;
    const auto placeOf = [&all] (int id) { for (size_t i = 0; i < all.size(); ++i) if (all[i].id == id) return (int) i; return -1; };
    const bool more = keys & (Qt::ControlModifier | Qt::ShiftModifier);
    if (shown != none && (more || ! picked.empty())) closePanel();
    if (more && act.allTracks->isChecked()) act.allTracks->setChecked (false);
    int next = n;
    if (keys & Qt::ShiftModifier)
    {
        const int from = placeOf (pickAnchor) >= 0 ? placeOf (pickAnchor) : active;
        picked.clear();
        for (int i = std::min (from, n); i <= std::max (from, n); ++i) picked.insert (all[(size_t) i].id);
    }
    else
    {
        pickAnchor = all[(size_t) n].id;
        if (! more) picked.clear();
        else
        {
            if (picked.empty()) picked.insert (all[(size_t) active].id);
            if (! picked.insert (all[(size_t) n].id).second && picked.size() > 1)                 // deja choisie : retiree
            {
                picked.erase (all[(size_t) n].id);
                next = n == active ? placeOf (*picked.begin()) : active;
            }
        }
    }
    if (picked.size() < 2) picked.clear();
    if (next != active) { if (shown != none && ! everywhere()) closePanel(); active = next; }
    aimed = true;
    showSound();
    refresh();
}
// AE7a1, son choix 1a : le dernier clic decide de ce que supprime Backspace. Un nom de piste ou sa voie : la piste ; les ondes : le son choisi
void EditorWindow::aim (bool tracks)
{
    if (aimed == tracks) return;
    aimed = tracks;
    if (hasSound()) showSound();
    refresh();
}
void EditorWindow::eraseTracks()
{
    if (! aimed || ! hasSound() || ! song().mixing || job.running() || recording()) return;
    const auto list_ = targets();
    const auto& all = song().tracks;
    if (list_.size() >= all.size()) return say (tr ("One track at least has to stay"));
    const auto full = std::count_if (list_.begin(), list_.end(), [&all] (size_t i) { const auto c = edit::clips (all[i].sound); return std::any_of (c.begin(), c.end(), [] (const edit::Clip& k) { return ! k.empty; }); });
    if (full > 0)                                     // 2b : seulement s'il y a du son dessus
    {
        const QString n = QString::fromStdString (all[list_.front()].name);
        if (ask (list_.size() > 1 ? tr ("Delete %1 tracks?").arg (list_.size()) : tr ("Delete “%1”?").arg (n),
                 list_.size() > 1 ? tr ("Delete these %1 tracks? %2 of them have sounds. Undo brings them back.").arg (list_.size()).arg (full) : tr ("Delete the track “%1” and its sounds? Undo brings them back.").arg (n),
                 { list_.size() > 1 ? tr ("Delete %1 Tracks").arg (list_.size()) : tr ("Delete Track"), tr ("Cancel") }) != 0) return;
    }
    removeTrack();
}
void EditorWindow::copyEffects()
{
    if (! several() || job.running()) return;
    freshen();
    const size_t from = (size_t) active;
    const auto to = targets();
    changeSong (tr ("Copy Effects"), [&] (edit::Song& s)
    {
        for (size_t i : to)
        {
            if (i == from) continue;
            s.tracks[i].fx.clear();
            for (edit::Effect e : s.tracks[from].fx)
            {
                e.id = edit::newEffect (s);
                if (e.key == s.tracks[i].id) e.key = 0;                 // une piste ne se commande pas elle-meme
                s.tracks[i].fx.push_back (e);
            }
        }
    });
    say (tr ("Effects of “%1” copied to %2 track(s). Undo brings theirs back.").arg (QString::fromStdString (song().tracks[from].name)).arg (to.size() - 1));
}
void EditorWindow::showFx (Fx f, int bus)
{
    if (! hasSound() || recording() || ((f == masterFx || f == busFx) && ! song().mixing)) return;
    fxOpen = f;
    fxBus = bus;
    showSound();
    if (f != noFx && mixerPlace == away) mixerWindow->raise();                            // c'est la qu'il s'ouvre (6a)
    refresh();
}
void EditorWindow::setTempo (double bpm, int time_)
{
    bpm = std::clamp (bpm, 20.0, 300.0);
    if (! hasSound()) { blankTempo = bpm; blankTime = time_; refresh(); return; }
    setMix (std::abs (bpm - song().tempo) > 1e-9 ? tr ("Tempo") : tr ("Time Signature"), [=] (edit::Song& s) { s.tempo = bpm; s.time = time_; });
}
void EditorWindow::setClick (const ClickSettings& c)
{
    clickOf = c;
    clickOf.save();
    act.click->setChecked (c.on);
    syncClick (recording());
    if (on && ! recording() && ! player.reaches (song())) restartHere();
    refresh();
}
void EditorWindow::syncClick (bool taking) { player.setClick (clickOf.on && (clickOf.always || taking), (float) (clickOf.volume * clickOf.volume), clickOf.out); }
void EditorWindow::arm (int n, bool yes)
{
    if (! hasSound() || recording() || n < 0 || n >= (int) song().tracks.size()) return;
    armed = yes ? song().tracks[(size_t) n].id : 0;
    showSound();
}
void EditorWindow::addTrack()
{
    if (! hasSound() || job.running() || recording()) return;
    if ((int) song().tracks.size() >= edit::kTracks) return say (tr ("%1 tracks at most").arg (edit::kTracks));
    closePanel();
    edit::Song s = song();
    const auto used = [&] (const std::string& n) { return std::any_of (s.tracks.begin(), s.tracks.end(), [&] (const edit::Track& t) { return t.name == n; }); };
    std::string n;
    for (size_t i = s.tracks.size() + 1; n.empty() || used (n); ++i) n = tr ("Track %1").arg (i).toStdString();
    const int was = active, fresh = edit::addTrack (s, n, baseName().toStdString());
    active = fresh;
    commit (tr ("Add Track"), std::move (s), wave->selectionStart(), wave->selectionEnd(), on ? player.position() : wave->cursorAt());
    history[now - 1].track = was;
    down->setValue (down->maximum());
    if (song().tracks.size() == 2) wave->showAll();
}
// ------------------------------------------------------------------------------------------------ les plugins (AE6a)
void EditorWindow::pluginRules()
{
    std::vector<std::string> inside;
    for (const QString& n : QSettings().value (plugins::kInside).toStringList()) inside.push_back (n.toStdString());
    const QString helper = plugins::helper();
    audio::PluginDock::get().setRules (helper.toStdString(), plugins::ownProcess() && ! helper.isEmpty(), inside);
}
void EditorWindow::freshen()
{
    if (! hasSound()) return;
    turnTimer->stop();
    turning.invalidate();
    auto& dock = audio::PluginDock::get();
    edit::Song s = song();
    std::map<int, std::shared_ptr<const std::string>> before;
    edit::eachChain (std::as_const (s), [&] (const std::vector<edit::Effect>& l) { for (const edit::Effect& e : l) if (e.isPlugin()) before[e.id] = e.state; });
    if (before.empty()) { pluginsTurned = false; return; }
    const bool any = dock.capture (s);
    std::set<int> turned;
    QString who;
    bool quiet = false;
    edit::Song& here = history[now].song;
    edit::eachChain (std::as_const (s), [&] (const std::vector<edit::Effect>& l)
    {
        for (const edit::Effect& e : l)
        {
            if (! e.isPlugin()) continue;
            const auto& was = before[e.id];
            const bool mine = dock.takeTurned (e.id), other = any && e.state != nullptr && (was == nullptr || *was != *e.state);
            if (! other) continue;
            if (mine && was != nullptr && ! recording()) { turned.insert (e.id); who = effectName (e); continue; }
            quiet = true;                             // il n'a rien annonce (un preset, sa page ouverte...) : garde, sans etape
            edit::eachChain (here, [&] (std::vector<edit::Effect>& x) { for (edit::Effect& y : x) if (y.id == e.id) y.state = e.state; });
        }
    });
    if (quiet) history[now].id = nextId++;            // plus ce qui est enregistre
    pluginsTurned = false;
    if (turned.empty()) return;
    State next = history[now];
    next.song = std::move (s);
    next.track = active;
    next.a = wave->selectionStart();
    next.b = wave->selectionEnd();
    next.cursor = wave->cursorAt();
    next.label = turned.size() > 1 ? tr ("Settings of %1 Plugins").arg (turned.size()) : tr ("Settings of “%1”").arg (who);
    next.id = nextId++;
    next.turned = turned;
    history.resize (now + 1);
    history.push_back (std::move (next));
    ++now;
}
// Un reglage vient de bouger. Sans fin (un plugin qui annonce sans cesse) : toutes les dix secondes
void EditorWindow::pluginTurned()
{
    if (! turning.isValid()) turning.start();
    if (turning.elapsed() < 10000) turnTimer->start();
    rescueTimer->start();
    if (! pluginsTurned) { pluginsTurned = true; refresh(); }
}
// Undo ou Redo d'un reglage : le plugin le recoit, sans se fermer. Pour les autres etapes, il garde ceux qu'il a
void EditorWindow::bringBack (size_t to)
{
    std::set<int> turned;
    for (size_t k = std::min (now, to) + 1; k <= std::max (now, to); ++k) turned.insert (history[k].turned.begin(), history[k].turned.end());
    std::map<int, std::shared_ptr<const std::string>> live;
    edit::eachChain (song(), [&] (const std::vector<edit::Effect>& l) { for (const edit::Effect& e : l) if (e.isPlugin()) live[e.id] = e.state; });
    auto& dock = audio::PluginDock::get();
    edit::eachChain (history[to].song, [&] (std::vector<edit::Effect>& l)
    {
        for (edit::Effect& e : l)
        {
            if (! e.isPlugin()) continue;
            if (turned.contains (e.id)) dock.setState (e.id, e.state);
            else if (const auto i = live.find (e.id); i != live.end() && i->second != nullptr) e.state = i->second;
        }
    });
}
void EditorWindow::useTwin (int effect)
{
    if (! hasSound() || recording() || job.running()) return;
    plugins::Info twin;
    edit::eachChain (song(), [&] (const std::vector<edit::Effect>& l) { for (const edit::Effect& e : l) if (e.id == effect && e.isPlugin()) twin = plugins::twin (QString::fromStdString (e.plug->name), QString::fromStdString (e.plug->maker), QString::fromStdString (e.plug->format)); });
    if (twin.name.isEmpty()) return;
    changeSong (tr ("Use the %1 Version").arg (twin.short_()), [&] (edit::Song& s)
    {
        const int id = edit::newEffect (s);
        edit::eachChain (s, [&] (std::vector<edit::Effect>& l)
        {
            for (edit::Effect& e : l)
                if (e.id == effect) e = { id, edit::kPlugin, {}, e.on, 0, std::make_shared<const edit::Plug> (edit::Plug { twin.name.toStdString(), twin.maker.toStdString(), twin.format.toStdString(), twin.xml.toStdString() }), nullptr };
        });
    });
}
std::string EditorWindow::windowTitle_ (int effect) const
{
    for (const edit::Track& t : song().tracks) for (const edit::Effect& e : t.fx) if (e.id == effect) return song().mixing ? t.name : baseName().toStdString();
    for (size_t b = 0; b < edit::kBuses; ++b) for (const edit::Effect& e : song().buses[b].fx) if (e.id == effect) return edit::busTitle (song().buses[b].name, b);
    return "Master";
}
void EditorWindow::addEffect (const QString& label, const std::function<edit::Effect (int)>& make)
{
    if (! hasSound() || job.running()) return;
    fxPanel->adding();
    changeSong (tr ("Add %1").arg (label), [&] (edit::Song& s)
    {
        auto& list = effects (s);
        if (list.size() >= edit::kEffects) return;
        edit::Effect e = make (edit::newEffect (s));
        if (const fzfx::Spec* spec = fzfx::find (e.kind); fxOpen == busFx && spec != nullptr && spec->mix >= 0 && spec->mix < (int) e.values.size())
            e.values[(size_t) spec->mix] = 1;         // Reverb, Delay sur un bus : l'echo seul ; le son direct est deja dans la piste
        list.push_back (std::move (e));
    });
}
void EditorWindow::addPlugin (const plugins::Info& p)
{
    int id_ = 0;
    addEffect (p.name, [&] (int id)
    {
        id_ = id;
        return edit::Effect { id, edit::kPlugin, {}, true, 0, std::make_shared<const edit::Plug> (edit::Plug { p.name.toStdString(), p.maker.toStdString(), p.format.toStdString(), p.xml.toStdString() }), nullptr };
    });
    if (id_ != 0) audio::PluginDock::get().showWindow (id_, windowTitle_ (id_));                   // 5a : des qu'il est ouvert
}
void EditorWindow::pluginSettings()
{
    if (recording() || job.running()) return;
    stopPlaying();
    PluginDialog d (pluginSearch, this);
    if (! runPlugins (d)) return;
    freshen();
    pluginRules();
    audio::PluginDock::get().openAgain();
    if (fxOpen != noFx) showSound();
}
void EditorWindow::pluginTick()
{
    using Dock = audio::PluginDock;
    bool again = false, shown_ = false;
    for (const auto& n : Dock::get().tick())
    {
        again |= n.what == Dock::opened || n.what == Dock::moved;
        shown_ |= n.what != Dock::touched && n.what != Dock::moved && n.what != Dock::settled;
        if (n.what == Dock::touched) pluginTurned();
        if (n.what == Dock::settled) for (State& h : history) Dock::get().settle (h.song);
        QString who;
        if (hasSound())
        {
            edit::eachChain (song(), [&] (const std::vector<edit::Effect>& l) { for (const edit::Effect& e : l) if (e.id == n.effect) who = effectName (e); });
        }
        if (n.what == Dock::stopped && ! who.isEmpty()) say (tr ("“%1” stopped working. The sound goes on without it. FX > Restart brings it back.").arg (who), 20000);
        if (n.what == Dock::notOpened && ! who.isEmpty()) say (tr ("“%1” did not open. The sound goes on without it.").arg (who), 15000);
    }
    if (shown_ && fxOpen != noFx) showSound();
    if (again && on && ! recording() && ! job.running()) restartHere();              // il entre dans le son, son retard compte
}
void EditorWindow::withPlugins (std::function<void()> then)
{
    using Dock = audio::PluginDock;
    if (! hasSound() || ! edit::hasPlugins (song())) return then();
    if (Dock::get().opening_())
    {
        say (tr ("Waiting for the plugins to open…"), 60000);
        QTimer::singleShot (100, this, [this, then] { withPlugins (then); });
        return;
    }
    message.clear();
    QStringList out;
    const auto look = [&] (const std::vector<edit::Effect>& l) { for (const edit::Effect& e : l) if (e.isPlugin() && e.on && Dock::get().state (e.id) != Dock::ready) out << tr ("“%1”").arg (effectName (e)); };
    edit::eachChain (song(), look);
    out.removeDuplicates();
    if (! out.isEmpty() && ask (tr ("Export without a plugin?"), tr ("%1 is not working here: the file will not have its effect.").arg (out.join (", ")), { tr ("Export Anyway"), tr ("Cancel") }) != 0) return refresh();
    then();
}
void EditorWindow::removeTrack()
{
    if (! hasSound() || ! song().mixing || song().tracks.size() < 2 || job.running()) return;
    const int was = active;
    edit::Song s = song();
    const auto list_ = targets();
    if (list_.size() >= s.tracks.size()) return say (tr ("One track at least has to stay"));
    std::set<int> gone;
    for (size_t i : list_) gone.insert (s.tracks[i].id);
    std::erase_if (s.tracks, [&gone] (const edit::Track& t) { return gone.contains (t.id); });
    const auto free = [&gone] (std::vector<edit::Effect>& list) { for (edit::Effect& e : list) if (gone.contains (e.key)) e.key = 0; };         // plus personne ne commande
    edit::eachChain (s, free);
    active = std::min ((int) list_.front(), (int) s.tracks.size() - 1);
    aimed = false;                                    // un second appui ne supprime pas la suivante
    const QString n = QString::fromStdString (song().tracks[(size_t) was].name);
    closePanel();
    commit (list_.size() > 1 ? tr ("Delete Tracks") : tr ("Delete Track"), std::move (s), wave->selectionStart(), wave->selectionEnd(), on ? player.position() : wave->cursorAt());
    history[now - 1].track = was;
    say (list_.size() > 1 ? tr ("%1 tracks are deleted. Undo brings them back.").arg (list_.size()) : tr ("“%1” is deleted. Undo brings it back.").arg (n));
}
void EditorWindow::renameTrack()
{
    if (! hasSound() || ! song().mixing || job.running()) return;
    const QString was = QString::fromStdString (song().tracks[(size_t) active].name), now_ = askName (tr ("Rename Track"), was);
    if (now_.isEmpty() || now_ == was) return;
    changeSong (tr ("Rename Track"), [&] (edit::Song& s) { s.tracks[(size_t) active].name = now_.toStdString(); });
}
void EditorWindow::copyTrack()
{
    if (! hasSound() || ! song().mixing || job.running()) return;
    if ((int) song().tracks.size() >= edit::kTracks) return say (tr ("%1 tracks at most").arg (edit::kTracks));
    freshen();
    changeSong (tr ("Duplicate Track"), [this] (edit::Song& s)
    {
        const size_t from = (size_t) active;
        const int n = edit::addTrack (s, s.tracks[from].name + " 2", {});
        edit::Track t = s.tracks[from];
        t.id = s.tracks[(size_t) n].id;
        t.name = s.tracks[(size_t) n].name;
        t.color = s.tracks[(size_t) n].color;
        for (edit::Effect& e : t.fx) { e.id = edit::newEffect (s); s.tracks[(size_t) n].fx.push_back (e); }
        s.tracks.pop_back();
        s.tracks.insert (s.tracks.begin() + active + 1, t);
    });
}
void EditorWindow::moveTrack (int by)
{
    if (! hasSound() || ! song().mixing || job.running()) return;
    const int to = active + by, was = active;
    if (to < 0 || to >= (int) song().tracks.size()) return;
    closePanel();
    edit::Song s = song();
    std::swap (s.tracks[(size_t) active], s.tracks[(size_t) to]);
    active = to;
    commit (tr ("Move Track"), std::move (s), wave->selectionStart(), wave->selectionEnd(), on ? player.position() : wave->cursorAt());
    history[now - 1].track = was;
}
void EditorWindow::trackMenu (QPoint where)
{
    QMenu m (this);
    if (several()) { m.addActions ({ act.fadeIn, act.fadeOut, act.volume, act.normalize, act.reverse }); m.addSeparator(); }
    else if (sound().length() == 0) { m.addAction (tr ("Open Sound Here…"), this, [this] { openHere (active, 0); }); m.addSeparator(); }
    m.addAction (act.copyFx);
    m.addSeparator();
    m.addActions ({ act.renameTrack, act.copyTrack, act.trackUp, act.trackDown });
    m.addSeparator();
    outMenu (*m.addMenu (several() ? tr ("Output of the %1 Tracks").arg (targets().size()) : tr ("Output")), song().tracks[(size_t) active].out, [this] (int out)
    {
        setMix (tr ("Output"), [&] (edit::Song& s) { for (size_t i : targets()) s.tracks[i].out = out; });
    });
    m.addSeparator();
    m.addAction (act.removeTrack);
    m.exec (where);
}
template <typename Head> void EditorWindow::linkTrack (Head* h, int n)
{
    const size_t i = (size_t) n;
    connect (h, &Head::chosen, this, [=, this] (Qt::KeyboardModifiers k) { pickTrack (n, k); });
    connect (h, &Head::rename, this, [this] { renameTrack(); });
    connect (h, &Head::menu, this, [=, this] (QPoint p) { if (! recording()) { chooseTrack (n); aim (true); trackMenu (p); } });
    connect (h, &Head::armed, this, [=, this] (bool yes) { arm (n, yes); });
    connect (h, &Head::muted, this, [=, this] (bool yes) { setMix (yes ? tr ("Mute") : tr ("Mute Off"), [=] (edit::Song& s) { s.tracks[i].mute = yes; }); });
    connect (h, &Head::soloed, this, [=, this] (bool yes) { setMix (yes ? tr ("Solo") : tr ("Solo Off"), [=] (edit::Song& s) { s.tracks[i].solo = yes; }); });
    connect (h, &Head::moving, this, [=, this] (double db, double pan_) { edit::Song s = song(); s.tracks[i].volume = db; s.tracks[i].pan = pan_; player.setMix (s); });
    connect (h, &Head::moved, this, [=, this] (double db, double pan_)
    {
        const bool volume_ = std::abs (song().tracks[i].volume - db) > 1e-9;
        setMix (volume_ ? tr ("Track Volume") : tr ("Track Pan"), [=] (edit::Song& s) { s.tracks[i].volume = db; s.tracks[i].pan = pan_; });
    });
}
void EditorWindow::linkHead (TrackHead* h, int n)
{
    linkTrack (h, n);
    connect (h, &TrackHead::effects, this, [=, this]
    {
        const bool shut = fxOpen == trackFx && active == n;
        chooseTrack (n);
        aim (false);
        showFx (shut ? noFx : trackFx);
    });
}

// ------------------------------------------------------------------------------------------------ la vue Mixer (AE7a)
void EditorWindow::linkStrip (MixerStrip* s, int n)
{
    linkTrack (s, n);
    connect (s, &MixerStrip::slotClicked, this, [=, this] (int slot) { openSlot (n, slot, s->slots_[(size_t) slot]); });
    const size_t i = (size_t) n;
    connect (s, &MixerStrip::sending, this, [=, this] (int b, float x) { edit::Song g = song(); g.tracks[i].sends[(size_t) b] = x; player.setMix (g); });
    connect (s, &MixerStrip::sent, this, [=, this] (int b, float x) { setMix (tr ("Send to %1").arg (QString::fromStdString (edit::busTitle (song().buses[(size_t) b].name, (size_t) b))), [=] (edit::Song& g) { g.tracks[i].sends[(size_t) b] = x; }); });
    connect (s, &MixerStrip::outWanted, this, [=, this]
    {
        QMenu m (this);
        outMenu (m, song().tracks[i].out, [=, this] (int out) { setMix (tr ("Output"), [=] (edit::Song& g) { g.tracks[i].out = out; }); });
        m.exec (s->out->mapToGlobal (QPoint (0, s->out->height() + 2)));
    });
}
void EditorWindow::linkBus (MixerStrip* s, int n)
{
    const size_t b = (size_t) n;
    connect (s, &MixerStrip::chosen, this, [this] { aim (false); });
    connect (s, &MixerStrip::rename, this, [=, this] { renameBus (n); });
    connect (s, &MixerStrip::slotClicked, this, [=, this] (int slot) { openSlot (-10 - n, slot, s->slots_[(size_t) slot]); });
    connect (s, &MixerStrip::muted, this, [=, this] (bool yes) { setMix (yes ? tr ("Mute") : tr ("Mute Off"), [=] (edit::Song& g) { g.buses[b].mute = yes; }); });
    connect (s, &MixerStrip::soloed, this, [=, this] (bool yes) { setMix (yes ? tr ("Solo") : tr ("Solo Off"), [=] (edit::Song& g) { g.buses[b].solo = yes; }); });
    connect (s, &MixerStrip::moving, this, [=, this] (double db, double pan_) { edit::Song g = song(); g.buses[b].volume = db; g.buses[b].pan = pan_; player.setMix (g); });
    connect (s, &MixerStrip::moved, this, [=, this] (double db, double pan_)
    {
        const bool volume_ = std::abs (song().buses[b].volume - db) > 1e-9;
        setMix (volume_ ? tr ("Bus Volume") : tr ("Bus Pan"), [=] (edit::Song& g) { g.buses[b].volume = db; g.buses[b].pan = pan_; });
    });
    const auto out = [=, this] (QMenu& m) { outMenu (m, song().buses[b].out, [=, this] (int o) { setMix (tr ("Output"), [=] (edit::Song& g) { g.buses[b].out = o; }); }); };
    connect (s, &MixerStrip::outWanted, this, [=, this] { QMenu m (this); out (m); m.exec (s->out->mapToGlobal (QPoint (0, s->out->height() + 2))); });
    connect (s, &MixerStrip::menu, this, [=, this] (QPoint p)
    {
        if (recording()) return;
        QMenu m (this);
        m.addAction (tr ("Rename Bus…"), this, [=, this] { renameBus (n); });
        m.addSeparator();
        out (*m.addMenu (tr ("Output")));
        m.exec (p);
    });
}
void EditorWindow::renameBus (int n)
{
    if (! hasSound() || recording() || job.running()) return;
    const size_t b = (size_t) n;
    const QString was = QString::fromStdString (edit::busTitle (song().buses[b].name, b)), now_ = askName (tr ("Rename Bus"), was);
    if (now_.isEmpty() || now_ == was) return;
    setMix (tr ("Rename Bus"), [&] (edit::Song& s) { s.buses[b].name = now_ == QString::fromStdString (edit::busTitle ({}, b)) ? std::string() : now_.toStdString(); });
}

// ------------------------------------------------------------------------------------------------ les sorties (AE7b)
static QString pairName (int pair) { return QString ("%1-%2").arg (2 * pair + 1).arg (2 * pair + 2); }
MixerPanel::OutName EditorWindow::outName (int out, bool all)
{
    const int main = player.outputFirst() / 2, pair = edit::pairOf (out);
    if (all) return { tr ("Out  %1").arg (pairName (main)), tr ("Output of the Master: %1. The same setting as in Audio Settings.").arg (pairName (main)), false, false };
    if (pair < 0) return { tr ("Out  Master"), tr ("Goes to the Master. Click to choose another output."), false, false };
    const bool both = out > edit::kBoth, missing = pair >= player.outputPairs();
    return { both ? tr ("Master + %1").arg (pairName (pair)) : tr ("%1 only").arg (pairName (pair)),
             missing ? tr ("This sound card has no outputs %1: it plays on the Master.").arg (pairName (pair))
             : both ? tr ("Goes to the Master, and also to outputs %1, without the volume and effects of the Master.").arg (pairName (pair))
                    : tr ("Goes to outputs %1 only, without the volume and effects of the Master.").arg (pairName (pair)), true, missing };
}
void EditorWindow::outMenu (QMenu& m, int now_, const std::function<void (int)>& set)
{
    const int main = player.outputFirst() / 2, have = player.outputPairs();
    const auto add = [&] (const QString& words, int out)
    {
        const bool missing = edit::pairOf (out) >= have;
        QAction* a = m.addAction (missing ? tr ("%1 (not on this sound card)").arg (words) : words, this, [set, out] { set (out); });
        a->setCheckable (true);
        a->setChecked (out == now_);
        a->setEnabled (! missing || out == now_);
    };
    add (tr ("Master (%1)").arg (pairName (main)), 0);
    for (int p = 0; p < std::clamp (std::max ({ 2, have, edit::pairOf (now_) + 1 }), 2, edit::kPairs); ++p)
    {
        if (p == main && p != edit::pairOf (now_)) continue;
        add (tr ("%1 only").arg (pairName (p)), p + 1);
        add (tr ("Master + %1").arg (pairName (p)), edit::kBoth + p + 1);
    }
    m.addSeparator();
    m.addAction (tr ("Outside the Master: without its volume and effects"))->setEnabled (false);
}
void EditorWindow::mainOutMenu (QMenu& m)
{
    const int main = player.outputFirst() / 2, have = player.outputPairs();
    for (int p = 0; p < std::max (main + 1, std::clamp (have, 2, 8)); ++p)               // une carte virtuelle peut en annoncer cent
    {
        QAction* a = m.addAction (p < have ? pairName (p) : tr ("%1 (not on this sound card)").arg (pairName (p)), this, [this, p] { setMainOut (2 * p); });
        a->setCheckable (true);
        a->setChecked (p == main);
        a->setEnabled (p < have);
    }
    m.addSeparator();
    m.addAction (tr ("Audio Settings…"), this, [this] { audioSettings(); });
}
void EditorWindow::setMainOut (int first)
{
    if (recording() || first == player.outputFirst()) return;
    const bool was = on;
    const Frames at = was ? player.position() : 0;
    player.setOutput (player.output(), first);
    on = false;
    QSettings().setValue ("outputFirst", first);
    if (was) playFrom (at);
    tellMixer();
    refresh();
}
QString EditorWindow::lostOutputs()
{
    if (! hasSound() || ! song().mixing) return {};
    QStringList who, where;
    const auto look = [&] (int out, const std::string& n)
    {
        if (edit::pairOf (out) < 0 || edit::pairOf (out) < player.outputPairs()) return;
        who << tr ("“%1”").arg (QString::fromStdString (n));
        if (const QString p = pairName (edit::pairOf (out)); ! where.contains (p)) where << p;
    };
    for (const edit::Track& t : song().tracks) look (t.out, t.name);
    for (size_t b = 0; b < edit::kBuses; ++b) look (song().buses[b].out, edit::busTitle (song().buses[b].name, b));
    return who.isEmpty() ? QString() : tr ("This sound card has no outputs %1. Playing on the Master: %2").arg (where.join (", "), who.join (", "));
}
void EditorWindow::restartHere()
{
    const Frames at = player.position();
    player.stop();
    on = false;
    playFrom (at);
}
void EditorWindow::openSlot (int track, int slot, QWidget* near)
{
    if (! hasSound() || recording() || job.running()) return;
    const int bus = track <= -10 ? -10 - track : 0;
    const Fx kind = track <= -10 ? busFx : track < 0 ? masterFx : trackFx;
    const bool same = fxOpen == kind && (kind != busFx || fxBus == bus) && (track < 0 || active == track) && fxPanel->chosen() == slot;
    if (track >= 0) chooseTrack (track);
    aim (false);                                      // le clic etait pour un effet
    const auto& list = kind == busFx ? song().buses[(size_t) bus].fx : kind == masterFx ? song().masterFx : song().tracks[(size_t) track].fx;
    if (same && slot < (int) list.size()) return showFx (noFx);                          // une seconde fois : ferme
    showFx (kind, bus);
    if (slot < (int) list.size()) { fxPanel->choose (slot); tellMixer(); }
    else if (fxPanel->pick) fxPanel->pick (near);
}
void EditorWindow::showMixer (bool on_)
{
    if (on_ && (! hasSound() || ! song().mixing)) return;
    if (on_ && shown != none) closePanel();
    mixerOn = on_;
    showSound();
    if (on_ && mixerPlace == away) { mixerWindow->raise(); mixerWindow->activateWindow(); }
    refresh();
}
void EditorWindow::detachMixer (bool out)
{
    mixerAway = out;
    QSettings().setValue ("mixer/detached", out);
    showMixer (true);
}
void EditorWindow::placeMixer()
{
    const Place to = ! mixerShown() ? nowhere : mixerAway ? away : inside;
    if (to == mixerPlace) return;
    auto* page = static_cast<QVBoxLayout*> (pages->widget (1)->layout());
    const Place was = std::exchange (mixerPlace, to);
    if (was == away) QSettings().setValue ("mixer/place", mixerWindow->saveGeometry());
    mixer->setDetached (to == away);
    if (to == away)
    {
        mixerWindow->layout()->addWidget (mixer);
        mixer->hold (fxPanel);                        // 6a
        mixer->show();
        if (! mixerWindow->restoreGeometry (QSettings().value ("mixer/place").toByteArray())) mixerWindow->resize (960, 560);
        mixerWindow->show();
    }
    else
    {
        page->insertWidget (1, mixer);
        page->addWidget (fxPanel);
        mixer->setVisible (to == inside);
        mixerWindow->hide();
    }
    waves->setVisible (to != inside);
    tools->setVisible (to != inside);
}
void EditorWindow::tellMixer()
{
    if (! mixerShown()) return;
    mixer->setSong (song(), active, armed, several() ? picked : std::set<int>(), aimed, fxChain(), fxPanel->chosen());
    mixerWindow->setWindowTitle (tr ("Mixer") + " · " + name);
}
void EditorWindow::saveRescue()
{
    freshen();
    if (! unsaved()) return;
    if (! rescue.write (song(), name, editsBefore + (int) now, projectFolder)) say (tr ("The rescue copy cannot be written: is the disk full?"), 15000);
}

// ------------------------------------------------------------------------------------------------ les reglages : fondus, normaliser
void EditorWindow::openPanel (Panel p)
{
    if (! hasSound() || job.running()) return;
    if (mixerPlace == inside) showMixer (false);      // ces reglages se voient sur les ondes
    { bool any = false; for (size_t i : targets()) any |= song().tracks[i].sound.length() > 0; if (! any) return; }
    if (shown == p) return closePanel();
    if (shown != none) closePanel();
    shown = p;
    preview = song();
    stripTitle = p == fadeIn ? tr ("Fade In") : p == fadeOut ? tr ("Fade Out") : p == volume ? tr ("Volume") : tr ("Normalize");
    fadeBox->setVisible (p == fadeIn || p == fadeOut);
    normalBox->setVisible (p == normalize);
    volumeBox->setVisible (p == volume);
    if (p == volume)
    {
        const QSignalBlocker q1 (gain), q2 (pan);     // on repart de zero : ce reglage s'ajoute au precedent
        gain->setValue (0);
        pan->setValue (0);
    }
    strip->show();
    selectionChanged();
}
void EditorWindow::closePanel()
{
    if (shown == none) return;
    if (job.running()) job.stop();                    // la mesure
    const Frames at = on ? player.position() : 0;
    const bool playing = on;
    if (playing) { player.stop(); on = false; }
    shown = none;
    strip->hide();
    wave->setFade ({});
    showSound();
    if (playing) playFrom (at);
    refresh();
}
void EditorWindow::selectionChanged()
{
    if (! hasSound()) return;
    if (measures()) measure();
    else if (shown != none)
    {
        double longest = 0;                           // la plus longue des pistes
        for (size_t i : targets()) { const auto [a, b] = rangeOf (i); longest = std::max (longest, (double) (b - a) / sound().rate); }
        const QSignalBlocker quiet (seconds);
        seconds->setRange (std::min (0.01, longest), longest);
        seconds->setValue (wave->hasSelection() ? longest : std::min (2.0, longest));
        updatePanel();
    }
    if (on)                                           // une nouvelle selection pendant la lecture : on y va
    {
        player.stop();
        on = false;
        playFrom (wave->cursorAt());
    }
    refresh();
}
void EditorWindow::measure()
{
    known = false;
    updatePanel();
    auto result = std::make_shared<std::map<size_t, audio::Level>>();
    struct One { size_t track; edit::Sound sound; Frames a, b; };
    std::vector<One> list;
    for (size_t i : targets()) { const auto [a, b] = rangeOf (i); list.push_back ({ i, song().tracks[i].sound, a, std::min (b, song().tracks[i].sound.length()) }); }
    job.start ([list, result] (const Job::GoOn& goOn) -> std::string
    {
        for (size_t k = 0; k < list.size(); ++k)
        {
            audio::Level& l = (*result)[list[k].track];                       // une piste vide la : silence
            if (list[k].b <= list[k].a) continue;
            if (const auto e = audio::measure (list[k].sound, list[k].a, list[k].b, l, [&] (double p) { return goOn (((double) k + p) / (double) list.size()); }); ! e.empty()) return e;
        }
        return {};
    }, [this, result] (QString error)
    {
        if (! measures()) return;
        if (! error.isEmpty()) { closePanel(); return say (tr ("This sound cannot be measured: %1").arg (error)); }
        levels = *result;
        level = levels.contains ((size_t) active) ? levels[(size_t) active] : audio::Level {};
        known = true;
        updatePanel();
    });
}
static double decibelsOf (double x) { return 20 * std::log10 (std::max (1e-10, x)); }
static QString signedText (double v) { return (v >= 0 ? "+" : "") + QString::number (v, 'f', 1); }
void EditorWindow::updatePanel()
{
    if (shown == none) return;
    preview = song();
    const auto [a, b] = range();
    const bool many = several();
    const auto list = many ? targets() : edit::scope (preview, (size_t) active, everywhere());
    stripName->setText (stripTitle + (many ? " · " + tr ("%1 tracks").arg (list.size()) : QString()));
    const auto bold = [] (const QString& t) { return QString ("<b style='color:%1'>%2</b>").arg (T::css (T::text), t); };
    const auto warn = [] (const QString& t) { return QString ("<span style='color:%1'>%2</span>").arg (T::css (T::orangeText), t); };
    bool ready = true;
    if (shown == normalize)
    {
        const bool loud = ways->checkedId() == 1;
        decibels->setVisible (! loud);
        lufs->setVisible (loud);
        const QString part = wave->hasSelection() ? tr ("Selection") : song().mixing ? tr ("Whole track") : tr ("Whole sound");
        ready = known && level.peak() > 1e-5f && (! loud || level.lufs > -100);
        QString text;
        if (! known) text = tr ("Measuring…");
        else if (! ready) text = tr ("Only silence here: nothing to normalize");
        else
        {
            const double peak = decibelsOf (level.peak()), most = -1 - peak;            // les cretes ne depassent pas -1 dB (3a : pas de limiteur)
            double by = loud ? lufs->value() - level.lufs : decibels->value() - peak;
            const bool held = loud && by > most + 0.05;
            if (held) by = most;
            text = tr ("Now %1 · Gain %2").arg (bold (loud ? tr ("%1 LUFS").arg (level.lufs, 0, 'f', 1) : tr ("%1 dB").arg (peak, 0, 'f', 1)), bold (signedText (by) + " dB")) + " · "
                 + (held ? warn (tr ("Stops at %1 LUFS, so peaks stay under -1 dB").arg (level.lufs + by, 0, 'f', 1)) : part);
            if (! many) edit::gain (preview.tracks[list.front()].sound, a, b, std::pow (10.0, by / 20));
        }
        if (known && many)                            // chacune a son gain
        {
            double low = 1e9, high = -1e9;
            int silent = 0, held = 0;
            for (size_t i : list)
            {
                const audio::Level& l = levels[i];
                if (l.peak() <= 1e-5f || (loud && l.lufs <= -100)) { ++silent; continue; }
                const double peak = decibelsOf (l.peak()), most = -1 - peak;
                double by = loud ? lufs->value() - l.lufs : decibels->value() - peak;
                if (loud && by > most + 0.05) { by = most; ++held; }
                low = std::min (low, by);
                high = std::max (high, by);
                const auto [x, y] = rangeOf (i);
                edit::gain (preview.tracks[i].sound, x, std::min (y, preview.tracks[i].sound.length()), std::pow (10.0, by / 20));
            }
            ready = high > -1e8;
            text = ! ready ? tr ("Only silence here: nothing to normalize") : tr ("Each track on its own · Gain %1").arg (bold (high - low < 0.05 ? signedText (high) + " dB" : tr ("%1 to %2 dB").arg (signedText (low), signedText (high))))
                 + (held > 0 ? " · " + warn (tr ("%1 held, so peaks stay under -1 dB").arg (held)) : QString()) + (silent > 0 ? " · " + tr ("%1 silent").arg (silent) : QString());
        }
        measureText->setText (text);
    }
    else if (shown == volume)
    {
        const double by = std::pow (10.0, gain->value() / 20), side = pan->value() / 100.0;
        ready = std::abs (gain->value()) > 0.04 || pan->value() != 0;
        panText->setText (pan->value() == 0 ? tr ("Center") : QString ("%1 %2").arg (std::abs (pan->value())).arg (pan->value() < 0 ? "L" : "R"));
        if (ready) for (size_t i : list)
        {
            const auto [x, y] = many ? rangeOf (i) : std::pair { a, b };
            if (const Frames end = many ? std::min (y, preview.tracks[i].sound.length()) : y; end > x) edit::volume (preview.tracks[i].sound, x, end, by, side);
        }
        const edit::Mix m = edit::panOf (side);
        float loudest = 0;                            // la plus forte des pistes
        for (size_t i : list) if (const auto l = levels.find (i); l != levels.end()) loudest = std::max ({ loudest, (float) (l->second.left * m.ll), (float) (l->second.right * m.rr) });
        const double after = decibelsOf (by * loudest);
        afterText->setText (! known ? tr ("Measuring…") : loudest < 1e-5f ? tr ("Only silence here")
                            : after > 0.04 ? warn (tr ("Peak after %1 dB: too loud, it will clip").arg (signedText (after))) : tr ("Peak after %1").arg (bold (QString::number (after, 'f', 1) + " dB")));
    }
    else
    {
        const auto lineOf = [&] (Frames x, Frames y)
        {
            const Frames n = std::clamp<Frames> (std::llround (seconds->value() * sound().rate), 1, std::max<Frames> (1, y - x)), from = shown == fadeIn ? x : y - n;
            return FadeLine { from, from + n, shown == fadeOut, curves->checkedId() };
        };
        fadeWhere->setText (many && ! wave->hasSelection() ? (shown == fadeIn ? tr ("At the start of each track") : tr ("At the end of each track")) : QString());
        const auto draw = [&] (size_t i, const FadeLine& f) { edit::fade (preview.tracks[i].sound, f.a, f.b, f.out, f.curve); };
        if (! many || wave->hasSelection())
        {
            const FadeLine f = lineOf (a, b);
            for (size_t i : list) draw (i, f);
            wave->setFade (f);
        }
        else                                          // chacune a son debut, ou a sa fin
        {
            std::map<int, FadeLine> lines;
            for (size_t i : list)
                if (const auto [x, y] = rangeOf (i); y > x) { lines[(int) i] = lineOf (x, y); draw (i, lines[(int) i]); }
            wave->setFades (lines);
        }
    }
    applyButton->setEnabled (ready);
    act.apply->setEnabled (ready);
    showSound();
    if (on)
    {
        const Frames at = player.position();
        player.stop();
        on = false;
        playFrom (at);
    }
    refresh();
}
void EditorWindow::applyPanel()
{
    if (shown == none || ! applyButton->isEnabled()) return;
    const QString label = stripName->text();
    commit (label, preview, wave->selectionStart(), wave->selectionEnd(), on ? player.position() : wave->cursorAt());
}

// ------------------------------------------------------------------------------------------------ la lecture
void EditorWindow::playFrom (Frames at)
{
    if (! hasSound() || (job.running() && ! measures())) return;
    const edit::Song& s = heard();
    const auto [a, b] = playRange();
    if (b <= a) return;
    if (at < a || at >= b) at = a;
    syncClick (false);
    const std::string error = player.play (s, at, a, b, act.loop->isChecked());
    if (! error.empty()) return say (tr ("Nothing to hear: %1").arg (QString::fromStdString (error)));
    on = true;
    if (const QString lost = lostOutputs(); lost != toldOutputs) { toldOutputs = lost; if (! lost.isEmpty()) say (lost, 15000); }
    master->restart();
    startedAt = at;
    playEnd = b;
    refresh();
}
void EditorWindow::togglePlay()
{
    if (recording()) return finishRecording();        // Espace finit la prise
    if (on) return stopPlaying();
    playFrom (wave->cursorAt());
}
void EditorWindow::hearPanel()
{
    if (on) return stopPlaying();
    const auto [a, b] = range();
    playFrom (shown == fadeOut ? std::max (a, b - (Frames) ((seconds->value() + 2) * sound().rate)) : a);
}
void EditorWindow::stopPlaying()
{
    if (! on) return;
    const Frames at = player.position();
    player.stop();
    on = false;
    wave->setCursor (at);                             // le curseur reste ou on s'arrete : S separe ici
    refresh();
}
void EditorWindow::tick()
{
    if (recording()) tickTake();
    if (hasSound() && song().mixing)
    {
        const auto m = player.meter();
        master->showMeter (m.left, m.right, m.lufs, on || recording());
        if (mixerPlace != nowhere) mixer->showMeters (player.trackMeters(), player.busMeters(), m.left, m.right, master->words());
    }
    if (on)
    {
        const Frames at = player.position();
        if (player.playing()) wave->setCursor (at, true);
        else
        {
            player.stop();
            on = false;
            wave->setCursor (startedAt, true);        // arrive au bout : retour au depart
            if (at < playEnd - (Frames) (0.3 * sound().rate)) say (tr ("The sound output stopped. Is the audio interface still connected?"));
            refresh();
        }
    }
    if (hasSound() && ! recording()) clock->setText (clockText (wave->cursorAt(), sound().rate));
    if (pages->currentIndex() == 2) bar->setValue ((int) (1000 * job.progress()));

    if (! statsAge.isValid() || statsAge.elapsed() > 2000)
    {
        statsAge.start();
        stats.update();
        const double ram = stats.memTotalGB() > 0 ? 100 * stats.memUsedGB() / stats.memTotalGB() : 0;
        const auto part = [] (const QString& n, double v)
        {
            const QColor c = v > 90 ? T::alert : v > 70 ? T::orangeText : T::soft;
            return QString ("<span style='color:%1'>%2 %3%</span>").arg (T::css (c), n).arg (v, 0, 'f', 0);
        };
        load->setText (part ("CPU", stats.cpuPercent()) + " · " + part ("RAM", ram));
    }
    QString text;
    if (! message.isEmpty() && messageAge.elapsed() < messageTime) text = message;
    else if (! hasSound()) text = tr ("Ready");
    else
    {
        text = tr ("Original file untouched");
        if (! projectFolder.isEmpty() && ! unsaved()) text += " · " + tr ("Project saved");
        if (const QDateTime t = rescue.written(); t.isValid() && unsaved())
        {
            const qint64 s = t.secsTo (QDateTime::currentDateTime());
            text += " · " + (s < 60 ? tr ("Rescue copy saved %1 s ago").arg (s) : tr ("Rescue copy saved %1 min ago").arg (s / 60));
        }
    }
    status->setText (status->fontMetrics().elidedText (text, Qt::ElideRight, std::max (200, width() - 560)));
    status->setToolTip (text == message ? message : QString());
}
// ------------------------------------------------------------------------------------------------ enregistrer (AE4a)
void EditorWindow::audioSettings()
{
    if (recording() || job.running()) return;
    stopPlaying();
    AudioDialog d (player, this);
    d.exec();
    if (hasSound()) tellMixer();                      // les sorties ont pu changer
    refresh();
}
// Une prise n'est jamais dans un dossier provisoire : dans le projet, ou dans Musique
QString EditorWindow::takesFolder() const
{
    return ! projectFolder.isEmpty() ? projectFolder + "/media/audio" : QStandardPaths::writableLocation (QStandardPaths::MusicLocation) + "/Fuzzy Recordings";
}
void EditorWindow::toggleRecord() { recording() ? finishRecording() : startRecording(); }
void EditorWindow::startRecording()
{
    if (job.running() || recording()) return;
    closePanel();
    stopPlaying();
    if (hasSound() && armed != 0)
        for (size_t i = 0; i < song().tracks.size(); ++i) if (song().tracks[i].id == armed) chooseTrack ((int) i);
    const QString folder = takesFolder();
    std::vector<edit::Part> used;
    if (hasSound()) for (const edit::Track& t : song().tracks) for (const edit::Part& p : edit::parts (t.sound)) used.push_back (p);
    for (int i = 1; ; ++i)
    {
        takeName = tr ("Take %1").arg (i);
        const std::string n = takeName.toStdString();
        if (std::none_of (used.begin(), used.end(), [&] (const edit::Part& p) { return p.name == n; })) break;
    }
    const QString stem = folder + "/" + (hasSound() ? baseName() + " - " : QString()) + takeName + QDateTime::currentDateTime().toString (" yyyy-MM-dd HH.mm.ss");
    takeFile = stem + ".wav";
    for (int i = 2; QFileInfo::exists (takeFile); ++i) takeFile = stem + QString (" (%1).wav").arg (i);
    if (! QDir().mkpath (folder)) return say (tr ("Not recording: the folder of the takes cannot be written (%1)").arg (folder), 15000);
    if (QStorageInfo (folder).bytesAvailable() < 200'000'000) return say (tr ("Not recording: the disk is almost full"), 15000);
    if (const std::string e = player.record (takeFile.toStdString()); ! e.empty()) return say (tr ("Not recording: %1").arg (QString::fromStdString (e)), 15000);
    player.setMonitor (act.monitor->isChecked());      // la sortie a pu etre fermee depuis
    QSettings().setValue ("takeRunning", takeFile);   // efface a la fin : s'il reste, l'appli a plante pendant une prise
    takeAt = hasSound() ? wave->cursorAt() : 0;
    // 3a : les autres pistes jouent ; ce qui est sous la prise se tait. AE4c : le metronome, et son decompte
    takeAlong = takeCut = false;
    takeCount = 0;
    edit::Song others = hasSound() && song().mixing ? song() : edit::single ({ {}, hasSound() ? song().rate() : player.inputRate(), 1, {} });
    others.tempo = tempo();
    others.time = time();
    if (others.mixing)
    {
        others.tracks[(size_t) active].mute = true;
        for (size_t i = 0; i < others.tracks.size(); ++i) takeAlong |= edit::audible (others, i) && others.tracks[i].sound.length() > takeAt;
    }
    syncClick (true);
    if (takeAlong || clickOf.on)
    {
        takeAlong = true;
        const Frames count = clickOf.on ? std::llround (clickOf.bars * beats::bar (tempo(), time(), others.rate())) : 0;                       // 5a
        takeCount = (double) count / others.rate();
        if (const std::string e = player.playAlong (others, takeAt, count); ! e.empty())
        {
            player.stopRecording();
            player.stop();
            QSettings().remove ("takeRunning");
            QFile::remove (takeFile);
            return say (tr ("Not recording: the click or the other tracks cannot be played (%1)").arg (QString::fromStdString (e)), 15000);
        }
    }
    master->restart();
    takeLow.clear();
    takeHigh.clear();
    takeHeld = 0;
    takeSilent = 0;
    spaceAge.invalidate();
    message.clear();
    takeTitle->setText (tr ("Recording %1").arg (takeName));
    const auto& in = player.input();
    takeFrom->setText (QString::fromStdString (player.inputInUse()) + " · " + (in.channels > 1 ? QString ("%1-%2").arg (in.first + 1).arg (in.first + 2) : QString::number (in.first + 1)));
    takeStrip->show();
    if (! hasSound()) wave->setSong (edit::single ({ {}, player.inputRate(), 1, {} }));
    pages->setCurrentIndex (1);
    wave->select (0, 0);
    wave->setTake (takeAt, 0, player.inputRate(), &takeLow, &takeHigh);
    refresh();
}
void EditorWindow::tickTake()
{
    player.takePeaks (takeLow, takeHigh);
    const double rate = player.inputRate(), peak = player.inputPeak();
    const std::optional<double> lead = player.takeLead();
    const Frames early = lead ? std::llround (*lead * rate) : player.recorded(), n = std::max<Frames> (0, player.recorded() - early);
    const double left_ = ! takeAlong || takeCut || rate <= 0 ? 0 : lead ? (double) (early - player.recorded()) / rate : takeCount;       // avant que la prise commence
    const bool counting = takeCount > 0 && left_ > 0;
    countLabel->setVisible (counting);
    for (QWidget* w : { (QWidget*) takeTime, (QWidget*) takeFrom }) w->setVisible (! counting);
    takeTitle->setText ((counting ? tr ("%1 starts in") : tr ("Recording %1")).arg (takeName));
    if (counting)
    {
        const double size = beats::beat (tempo(), time(), 1);
        const int per = beats::of (time()).count, togo = std::max (1, (int) std::ceil (left_ / size)), in = (togo - 1) % per + 1;
        QString t;
        for (int k = per; k > 0; --k) t += k == in ? QString ("<span style='background:#e5383b; color:white'>&nbsp;%1&nbsp;</span> ").arg (k) : QString ("<span style='color:%1'>&nbsp;%2&nbsp;</span> ").arg (T::css (T::pick ({ 185, 128, 136 }, { 150, 80, 88 }, { 255, 200, 200 }))).arg (k);
        countLabel->setText (t);
    }
    if (! takeCut && lead && n > 0)                   // ce qui est entre avant que les pistes partent ne compte pas
    {
        const auto bins = std::min ((std::ptrdiff_t) takeLow.size(), (std::ptrdiff_t) std::max<Frames> (0, early / edit::Peaks::kBin));
        takeLow.erase (takeLow.begin(), takeLow.begin() + bins);
        takeHigh.erase (takeHigh.begin(), takeHigh.begin() + bins);
        takeCut = true;
    }
    if (rate > 0)
    {
        wave->setTake (takeAt, n, rate, &takeLow, &takeHigh);
        takeTime->setText (clockText (n, rate));
        clock->setText (clockText (takeAt + (hasSound() ? std::llround ((double) n * sound().rate / rate) : n), hasSound() ? sound().rate : rate));
    }
    takeHeld = std::max (peak, takeHeld * 0.88);
    showLevel (takeLevel, takeDb, takeHeld);
    takeSilent = peak > 0 ? 0 : takeSilent + 1;
    if (takeSilent == 100) say (tr ("Only silence from the input. On a Mac, allow the microphone in System Settings > Privacy & Security."), 12000);
    if (! spaceAge.isValid() || spaceAge.elapsed() > 5000)
    {
        spaceAge.start();
        const qint64 left = QStorageInfo (QFileInfo (takeFile).absolutePath()).bytesAvailable();
        const double hours = left / (std::max (8000.0, rate) * 3 * player.input().channels * 3600);
        selectionText->setText (tr ("Space or Stop ends the take. %1 GB free, about %2.").arg (left / 1e9, 0, 'f', 0).arg (hours < 2 ? tr ("%1 min").arg (hours * 60, 0, 'f', 0) : tr ("%1 hours").arg (hours, 0, 'f', 0)));
        if (left < 100'000'000) return finishRecording (tr ("The disk is almost full: the recording was stopped, the take is kept"));
        if ((double) n / std::max (1.0, rate) > 6 * 3600) return finishRecording (tr ("Six hours: the recording was stopped, the take is kept"));       // un WAV a une taille limite
    }
    if (! player.listening()) finishRecording (tr ("The input stopped: the take is kept up to here. Is the audio interface still connected?"));
}
void EditorWindow::finishRecording (const QString& why)
{
    if (! recording()) return;
    const audio::Player::Take t = player.stopRecording();
    player.stop();                                    // les autres pistes
    syncClick (false);
    QSettings().remove ("takeRunning");
    takeStrip->hide();
    wave->setTake (0, -1, 0, nullptr, nullptr);
    if (! hasSound()) pages->setCurrentIndex (0);
    refresh();
    if (! t.error.empty()) return say (tr ("The take could not be written: %1").arg (QString::fromStdString (t.error)), 20000);
    if ((double) t.frames / std::max (1.0, t.rate) - std::max (0.0, t.lead) < 0.05)          // un appui par erreur
    {
        QFile::remove (takeFile);
        return say (why.isEmpty() ? tr ("Nothing was recorded") : why, 12000);
    }
    const QString lost = t.lost > 0 ? tr ("The disk was too slow: %1 s are missing in the take").arg ((double) t.lost / t.rate, 0, 'f', 2) : QString();
    addTake (takeFile, takeName, t.rate, ! lost.isEmpty() ? lost : why, t.lead);
}
void EditorWindow::addTake (const QString& file, const QString& part, double, const QString& note, double skip)
{
    auto result = std::make_shared<std::shared_ptr<edit::Source>>();
    const std::string from = file.toStdString(), work = rescue.workFile().toStdString();
    const double rate = hasSound() ? sound().rate : 0;
    const int before = hasSound() ? 1 : 0;
    busyText->setText (tr ("Adding “%1”").arg (part));
    pages->setCurrentIndex (2);
    job.start ([=] (const Job::GoOn& goOn) { return audio::open (from, work, *result, goOn, rate); }, [=, this] (QString error)
    {
        pages->setCurrentIndex (before);
        if (! error.isEmpty()) return say (tr ("The take is kept in “%1”, but cannot be added: %2").arg (file, error), 30000);
        edit::Pieces what = edit::fromSource (*result).pieces;
        const double by = (*result)->rate;
        what = edit::part (std::move (what), std::max<Frames> (0, std::llround (skip * by)), (*result)->frames);
        const Frames n = edit::lengthOf (what), at = takeAt + std::max<Frames> (0, std::llround (-skip * by));
        if (n <= 0) return say (tr ("Nothing was recorded"));
        if (! hasSound())                             // rien d'ouvert : la prise est le son
        {
            edit::Sound s = edit::fromSource (*result);
            s.pieces.front().label = part.toStdString();
            edit::Song first = edit::single (s);
            first.tempo = blankTempo;
            first.time = blankTime;
            begin (first, part, 1);
            wave->setCursor (n);
            rescueTimer->start();
        }
        else
        {
            edit::Sound s = sound();
            edit::join (s, what, (*result)->channels);
            if (song().mixing)                        // sur la piste choisie ; ce qui est dessous est recouvert (3a)
            {
                what.front().split = true;
                what.front().label = part.toStdString();
                edit::cover (s, at, what);
            }
            else edit::insertPart (s, takeAt, std::move (what), part.toStdString());
            originals.insert (QFileInfo (file).canonicalFilePath());
            commit (tr ("Record"), std::move (s), 0, 0, takeAt + n);                    // le curseur a la fin : R de nouveau enchaine
            wave->reveal (takeAt, takeAt + n);
        }
        say (! note.isEmpty() ? note : tr ("“%1” is recorded. Its file: %2").arg (part, QDir::toNativeSeparators (file)), note.isEmpty() ? 10000 : 20000);
        refresh();
    });
}

void EditorWindow::say (const QString& t, int ms) { message = t; messageTime = ms; messageAge.start(); }

// ------------------------------------------------------------------------------------------------ les parties et les reperes
void EditorWindow::addMarker()
{
    if (! hasSound() || job.running() || song().length() == 0) return;
    const Frames at = on ? player.position() : wave->cursorAt();
    QString n;
    for (int i = 1; n.isEmpty(); ++i)                 // le premier numero libre
    {
        const std::string one = tr ("Marker %1").arg (i).toStdString();
        if (std::none_of (song().markers().begin(), song().markers().end(), [&] (const edit::Marker& m) { return m.name == one; })) n = QString::fromStdString (one);
    }
    edit::Sound held;
    held.markers = song().markers();
    if (! edit::mark (held, at, n.toStdString())) return say (tr ("There is already a marker here"));
    changeSong (tr ("Marker"), [&] (edit::Song& s) { s.markers() = held.markers; });
}
void EditorWindow::renamePart (int n)
{
    const auto all = edit::parts (sound());
    if (n < 0 || n >= (int) all.size()) return;
    const QString was = song().mixing && all[(size_t) n].name.empty() ? QString::fromStdString (song().tracks[(size_t) active].name) : partName (all[(size_t) n], (size_t) n), now_ = askName (tr ("Rename Part"), was);
    if (now_.isEmpty() || now_ == was) return;
    change (tr ("Rename Part"), [&] (edit::Sound& s) { edit::rename (s, all[(size_t) n].a, now_.toStdString()); });
}
void EditorWindow::renameMarker (int n)
{
    if (n < 0 || n >= (int) song().markers().size()) return;
    const QString was = QString::fromStdString (song().markers()[(size_t) n].name), now_ = askName (tr ("Rename Marker"), was);
    if (now_.isEmpty() || now_ == was) return;
    changeSong (tr ("Rename Marker"), [&] (edit::Song& s) { s.markers()[(size_t) n].name = now_.toStdString(); });
}
// Clic droit dans un vide : poser un son la
void EditorWindow::emptyMenu (int lane, Frames at, QPoint where)
{
    if (job.running() || recording()) return;
    const bool here = lane < (int) song().tracks.size();
    QMenu m (this);
    QAction* open = m.addAction (here ? tr ("Open Sound Here…") : tr ("Open Sound on a New Track…"), this, [=, this] { openHere (lane, at); });
    open->setEnabled (here || act.addTrack->isEnabled());
    if (here)
    {
        QAction* p = m.addAction (tr ("Paste"), this, [=, this] { wave->select (0, 0); wave->setCursor (at); paste(); });
        p->setEnabled (! clipboard.empty());
        m.addAction (tr ("Record on This Track"), this, [=, this]
        {
            stopPlaying();
            wave->select (0, 0);
            wave->setCursor (at);
            if (armed != 0 && armed != song().tracks[(size_t) lane].id) arm (lane, true);
            startRecording();
        });
    }
    m.exec (where);
}
void EditorWindow::partMenu (int part, Frames split, QPoint where)
{
    if (job.running()) return;
    QMenu m (this);
    const auto all = edit::parts (sound());
    if (part >= (int) all.size()) return;
    QAction* title_ = m.addAction (song().mixing && all[(size_t) part].name.empty() ? QString::fromStdString (song().tracks[(size_t) active].name) : partName (all[(size_t) part], (size_t) part));
    title_->setEnabled (false);
    m.addSeparator();
    m.addAction (tr ("Rename Part…"), this, [=, this] { renamePart (part); });
    QAction* off = m.addAction (tr ("Remove Split"), this, [=, this] { change (tr ("Remove Split"), [&] (edit::Sound& s) { edit::unsplit (s, split); }); });
    off->setEnabled (split > 0 && ! (song().mixing && edit::inHole (sound(), split - 1)));
    off->setToolTip (tr ("Joins this part to the one on its left, which keeps its name"));
    if (! song().mixing)
    {
    QAction* out = m.addAction (tr ("Export This Part…"), this, [=, this] { exportPart (part); });
    out->setEnabled (all.size() > 1);
    }
    m.exec (where);
}
void EditorWindow::markerMenu (int marker, QPoint where)
{
    if (job.running()) return;
    QMenu m (this);
    m.addAction (tr ("Rename Marker…"), this, [=, this] { renameMarker (marker); });
    m.addAction (tr ("Delete Marker"), this, [=, this] { changeSong (tr ("Delete Marker"), [&] (edit::Song& s) { s.markers().erase (s.markers().begin() + marker); }); });
    m.exec (where);
}

// ------------------------------------------------------------------------------------------------ le projet
QString EditorWindow::baseName() const { return QFileInfo (name).completeBaseName(); }

void EditorWindow::saveProject (std::function<void()> then)
{
    if (! hasSound() || job.running()) return;
    if (projectFolder.isEmpty()) return saveProjectAs (std::move (then));
    closePanel();
    writeProject (projectFolder, false, std::move (then));
}
void EditorWindow::saveProjectAs (std::function<void()> then)
{
    if (! hasSound() || job.running() || song().length() == 0) return;
    closePanel();
    QSettings settings;
    QString place = projectFolder.isEmpty() ? settings.value ("projectPlace").toString() : QFileInfo (projectFolder).absolutePath();
    if (place.isEmpty() || ! QFileInfo (place).isDir()) place = QStandardPaths::writableLocation (QStandardPaths::MusicLocation);
    QString folder = askProject (place + "/" + baseName() + ".fuzzy");
    if (folder.isEmpty()) return;
    if (! folder.endsWith (".fuzzy", Qt::CaseInsensitive)) folder += ".fuzzy";
    folder = QDir::cleanPath (folder);
    if (folder != projectFolder && QFileInfo::exists (folder))
    {
        const QString kind = projectfile::kindOf (folder), n = QFileInfo (folder).fileName();
        if (kind == "fuzzy-proto") return say (tr ("Not saved: “%1” is a DAW Pulses project. Choose another name.").arg (n), 15000);
        if (kind != "fuzzy-project" && (QFileInfo (folder).isFile() || ! QDir (folder).isEmpty())) return say (tr ("Not saved: “%1” already exists and is not a project. Choose another name.").arg (n), 15000);
        if (kind == "fuzzy-project" && ask (tr ("Replace?"), tr ("The project “%1” already exists.").arg (n), { tr ("Replace"), tr ("Cancel") }) != 0) return;
    }
    settings.setValue ("projectPlace", QFileInfo (folder).absolutePath());
    writeProject (folder, folder != projectFolder, std::move (then));
}
void EditorWindow::writeProject (const QString& folder, bool fresh, std::function<void()> then)
{
    // AE4a : les prises gardees dans un autre projet (Save As) ou dans Musique sont copiees dans celui-ci
    auto copies = std::make_shared<std::map<QString, QString>>();
    const QString inside = QDir::cleanPath (folder) + "/", loose = QStandardPaths::writableLocation (QStandardPaths::MusicLocation) + "/Fuzzy Recordings/";
    for (const edit::Track& t : song().tracks) for (const edit::Piece& p : t.sound.pieces)
        if (p.source != nullptr)
            if (const QString f = QString::fromStdString (p.source->original); ! f.startsWith (inside) && (f.contains (".fuzzy/media/") || f.startsWith (loose)))
                (*copies)[f] = folder + "/media/audio/" + QFileInfo (f).fileName();
    auto missing = std::make_shared<std::map<QString, std::string>>();
    for (const edit::Track& t : song().tracks) for (const edit::Piece& p : t.sound.pieces)
        if (p.source != nullptr)
            if (const QString f = QString::fromStdString (p.source->original); ! hashes.contains (f)) (*missing)[f] = {};
    const auto finish = [=, this]
    {
        QJsonObject data = projectData;
        if (fresh) data.remove ("meta");              // un autre projet : son propre numero
        freshen();
        const QString error = projectfile::save (folder, data, song(), [this] (const QString& f) { return hashes[f]; }, *copies);
        if (! error.isEmpty()) return say (tr ("Not saved: %1").arg (error), 20000);
        projectData = data;
        projectFolder = folder;
        name = QFileInfo (folder).fileName();
        savedId = history[now].id;
        pluginsTurned = false;
        rescueTimer->stop();
        rescue.clear();
        remember (folder, (double) song().length() / song().rate());
        say (tr ("“%1” is saved").arg (name), 6000);
        refresh();
        if (then) then();
    };
    if (missing->empty() && copies->empty()) return finish();
    say (tr ("Saving…"), 600000);                     // la premiere fois : l'empreinte du son, pour le retrouver s'il bouge
    job.start ([missing, copies] (const Job::GoOn& goOn) -> std::string
    {
        for (const auto& [from, to] : *copies)
        {
            if (QFileInfo (to).isFile() && QFileInfo (to).size() == QFileInfo (from).size()) continue;                       // deja fait
            if (! QDir().mkpath (QFileInfo (to).absolutePath()) || QFileInfo::exists (to) || ! QFile::copy (from, to)) return "cannot copy the take " + from.toStdString();
        }
        for (auto& [file, hash] : *missing)
            if (const auto e = projectfile::sha256 (file.toStdString(), hash, goOn); ! e.empty()) return e;
        return {};
    }, [=, this] (QString error)
    {
        if (! error.isEmpty()) return say (tr ("Not saved: %1").arg (error), 20000);
        for (const auto& [file, hash] : *missing) hashes[file] = QString::fromStdString (hash);
        finish();
    });
}

// ------------------------------------------------------------------------------------------------ exporter
void EditorWindow::exportSound (std::function<void()> then) { exportWith (-1, std::move (then)); }
void EditorWindow::exportPart (int n) { exportWith (n, {}); }
void EditorWindow::exportWith (int part, std::function<void()> then)
{
    if (! hasSound() || job.running() || song().length() == 0) return;
    closePanel();
    stopPlaying();
    QSettings settings;
    QString folder = settings.value ("exportFolder").toString();
    if (folder.isEmpty() || ! QFileInfo (folder).isDir())
    {
        for (const edit::Track& t : song().tracks) for (const edit::Piece& p : t.sound.pieces)
            if (p.source != nullptr) { folder = QFileInfo (QString::fromStdString (p.source->original)).absolutePath(); break; }
        if (! QFileInfo (folder).isWritable()) folder = QStandardPaths::writableLocation (QStandardPaths::MusicLocation);
    }
    std::vector<ExportDialog::Part> cut;
    const bool mixing = song().mixing;
    const auto all = edit::parts (sound());
    if (mixing) for (const edit::Track& t : song().tracks) cut.push_back ({ QString::fromStdString (t.name), 0, song().length() });
    else for (size_t k = 0; k < all.size(); ++k) cut.push_back ({ partName (all[k], k), all[k].a, all[k].b });
    ExportDialog d (baseName(), folder, song().rate(), song().channels(), song().length(), wave->selectionEnd() - wave->selectionStart(), cut, this);
    if (mixing)
    {
        QStringList off, only;
        std::vector<bool> ready;
        for (const edit::Track& t : song().tracks)
        {
            const QString n = tr ("“%1”").arg (QString::fromStdString (t.name));
            if (t.solo && ! t.mute) only << n;
            else if (t.mute) off << n;
            ready.push_back (! t.mute && t.sound.length() > 0);
        }
        for (size_t b = 0; b < edit::kBuses; ++b) if (song().buses[b].solo && ! song().buses[b].mute && edit::feeds (song(), b)) only << tr ("“%1”").arg (QString::fromStdString (edit::busTitle (song().buses[b].name, b)));
        d.setTracks (ready, ! only.isEmpty() ? tr ("Solo is on: the file will hold only %1.").arg (only.join (", ")) : edit::anySolo (song()) ? tr ("Solo is on, on muted tracks: the file will be silent.")
                            : off.isEmpty() ? QString() : off.size() == 1 ? tr ("%1 is muted: it will not be in the file.").arg (off.front()) : tr ("%1 are muted: they will not be in the file.").arg (off.join (", ")));
    }
    if (mixing)
    {
        std::vector<std::pair<int, QString>> full;    // 3a : ceux qui recoivent du son
        QStringList dry;
        for (size_t b = 0; b < edit::kBuses; ++b)
        {
            const QString n = QString::fromStdString (edit::busTitle (song().buses[b].name, b));
            const bool any = std::any_of (song().tracks.begin(), song().tracks.end(), [b] (const edit::Track& t) { return t.sends[b] > 0 && ! t.mute && t.sound.length() > 0; });
            any ? full.push_back ({ (int) b, QString::fromStdString (song().buses[b].name) }) : void (dry << n);
        }
        d.setBuses (full, dry, settings.value ("exportBuses", true).toBool());
    }
    d.setSelection (wave->selectionStart(), wave->selectionEnd());
    d.artist->setText (settings.value ("tagArtist").toString());
    d.album->setText (settings.value ("tagAlbum").toString());
    if (part >= 0) d.pickPart (part);
    d.isOriginal = [this] (const QString& f) { return originals.count (QFileInfo (f).canonicalFilePath()) > 0; };
    d.mayReplace = [this] (const QStringList& f)
    {
        return ask (tr ("Replace?"), f.size() == 1 ? tr ("“%1” already exists.").arg (QFileInfo (f.front()).fileName()) : tr ("%1 of these files already exist.").arg (f.size()),
                    { tr ("Replace"), tr ("Cancel") }) == 0;
    };
    if (! runExport (d)) return;
    settings.setValue ("exportFolder", d.folder());
    if (d.chosen() == ExportDialog::eachPart && d.busBox != nullptr && d.busBox->isVisibleTo (&d)) settings.setValue ("exportBuses", d.busBox->isChecked());
    if (d.tagged()) { settings.setValue ("tagArtist", d.artist->text().trimmed()); settings.setValue ("tagAlbum", d.album->text().trimmed()); }
    std::vector<Out> files;
    if (d.chosen() == ExportDialog::eachPart) for (const auto& t : d.targets()) files.push_back ({ t.file, t.a, t.b, t.title, t.track, mixing && t.bus < 0 ? t.track - 1 : -1, mixing, t.bus });
    else if (d.chosen() == ExportDialog::selectionOnly) files.push_back ({ d.file(), wave->selectionStart(), wave->selectionEnd(), {}, 0 });
    else files.push_back ({ d.file(), 0, song().length(), {}, 0, -1, true });
    withPlugins ([this, files, format = d.format(), everything = d.chosen() == ExportDialog::wholeSound, then] { startExport (files, format, everything, then); });
}
void EditorWindow::startExport (std::vector<Out> files, audio::Format format, bool everything, std::function<void()> then)
{
    const QString first = QFileInfo (files.front().file).fileName();
    const int count = (int) files.size();
    auto* progress = new QProgressDialog (count == 1 ? tr ("Exporting “%1”").arg (first) : tr ("Exporting %1 files").arg (count), tr ("Cancel"), 0, 1000, this);
    progress->setWindowModality (Qt::WindowModal);
    progress->setMinimumDuration (400);
    progress->setAutoClose (false);
    progress->setAutoReset (false);
    auto* watch = new QTimer (progress);
    connect (watch, &QTimer::timeout, progress, [this, progress] { progress->setValue ((int) (999 * job.progress())); });
    watch->start (60);
    auto loudest = std::make_shared<float> (0.0f);
    auto done = std::make_shared<std::atomic<int>> (0);
    const int id = history[now].id;
    connect (progress, &QProgressDialog::canceled, this, [=, this]
    {
        job.stop();
        progress->deleteLater();
        say (*done == 0 ? tr ("Export cancelled: nothing was written") : tr ("Export cancelled: %1 of %2 files were written").arg (done->load()).arg (count), 15000);
    });
    double total = 0;
    for (const Out& f : files) total += (double) (f.b - f.a);
    job.start ([s = song(), files, format, loudest, done, total] (const Job::GoOn& goOn) -> std::string
    {
        double before = 0;
        const auto version = [&] (const Out& f) { edit::Song one = s; one.only = f.only; one.onlyBus = f.bus; if (f.only >= 0 || f.bus >= 0) { one.master = 0; one.masterFx.clear(); } return one; };          // une piste : ses effets, son volume, son pan (8a)
        Frames tail = 0;                              // 2a : les echos finissent ; « Each track » : tous la meme longueur
        for (const Out& f : files) if (f.tail) { if (! goOn (0)) return audio::kStopped; tail = std::max (tail, audio::tailOf (version (f))); }
        for (const Out& f : files)
        {
            float peak = 0;
            const double n = (double) (f.b - f.a);
            audio::Format one = format;
            if (f.track > 0) { one.tags.title = f.title.toStdString(); one.tags.track = f.track; }                 // 8a
            const edit::Song out = version (f);
            if (const auto e = audio::save (out, f.a, f.b, f.file.toStdString(), one, peak, [&] (double p) { return goOn ((before + p * n) / total); }, f.tail ? tail : 0); ! e.empty()) return e;
            *loudest = std::max (*loudest, peak);
            before += n;
            ++*done;
        }
        return {};
    }, [=, this] (QString error)
    {
        progress->disconnect (this);
        progress->hide();
        progress->deleteLater();
        if (! error.isEmpty())
        {
            say (count == 1 ? tr ("Not exported: %1").arg (error) : tr ("%1 of %2 files exported, then: %3").arg (done->load()).arg (count).arg (error), 20000);
            return;
        }
        if (everything && projectFolder.isEmpty())    // des parties seulement : le reste n'est pas a l'abri. Un projet : c'est lui qui compte
        {
            savedId = id;
            pluginsTurned = false;
            if (! unsaved()) { rescueTimer->stop(); rescue.clear(); }
        }
        const QString what = count == 1 ? tr ("“%1” is exported").arg (first) : tr ("%1 files are exported").arg (count);
        if (*loudest > 1.0f && ! format.whole())
            say (tr ("%1, but the loudest peaks (+%2 dB) were clipped. Normalize first, or choose WAV 32-bit float.").arg (what).arg (20 * std::log10 ((double) *loudest), 0, 'f', 1), 20000);
        else say (what, 10000);
        refresh();
        if (then) then();
    });
}
