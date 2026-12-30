// Fuzzy Quick Audio Editor — la fenetre : gestes, reglages, lecture, export (l'habillage est dans editor_look.cpp). Licence : GPLv3.
#include "editor_window.h"
#include "audio_dialog.h"
#include "export_dialog.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimer>
#include <fuzzy/theme.h>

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
    askProject = [this] (const QString& proposed)
    {
        return QFileDialog::getSaveFileName (this, tr ("Save Project"), proposed, tr ("Fuzzy project (*.fuzzy)"), nullptr, QFileDialog::DontConfirmOverwrite);
    };
    askSound = [this] (const QString& lost)
    {
        return QFileDialog::getOpenFileName (this, tr ("Where is “%1”?").arg (QFileInfo (lost).fileName()), QFileInfo (lost).absolutePath(), tr ("All files (*)"));
    };
    AudioDialog::load (player);
    if (const QString f = QSettings().value ("takeRunning").toString(); ! f.isEmpty())
    {
        QSettings().remove ("takeRunning");
        if (QFileInfo (f).size() > 1000) QTimer::singleShot (0, this, [this, f] { say (tr ("The app stopped during a recording. The take is kept: %1").arg (QDir::toNativeSeparators (f)), 60000); });
    }
    build();
    timer = new QTimer (this);
    connect (timer, &QTimer::timeout, this, &EditorWindow::tick);
    timer->start (30);
    rescueTimer = new QTimer (this);
    rescueTimer->setSingleShot (true);
    rescueTimer->setInterval (1000);
    connect (rescueTimer, &QTimer::timeout, this, &EditorWindow::saveRescue);
    connect (&job, &Job::changed, this, &EditorWindow::refresh);
    fillEmpty();
    refresh();
}
EditorWindow::~EditorWindow()
{
    job.disconnect (this);
    job.stop();
    player.stop();
}

// ------------------------------------------------------------------------------------------------ ouvrir, quitter
void EditorWindow::leave (std::function<void()> then)
{
    if (! unsaved()) return then();
    const auto drop = [&] { savedId = history[now].id; rescueTimer->stop(); rescue.clear(); then(); };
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
        begin (edit::fromSource (*result), QFileInfo (file).fileName(), 0);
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
        edit::Sound s;
        if (error.isEmpty() && ! projectfile::soundFromJson (p->montage, *sources, s)) error = tr ("it is damaged");
        if (! error.isEmpty()) return say (tr ("“%1” cannot be opened: %2").arg (shownName, error), 15000);
        projectData = p->data;
        begin (s, shownName, 0, folder);
        remember (folder, (double) s.length() / s.rate);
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
void EditorWindow::begin (const edit::Sound& s, const QString& n, int edits, const QString& project_)
{
    name = n;
    projectFolder = project_;
    if (projectFolder.isEmpty()) projectData = {};
    history.clear();
    history.push_back ({ s, 0, 0, 0, {}, nextId++ });
    now = 0;
    editsBefore = edits;
    savedId = edits > 0 ? 0 : history[0].id;          // restaure : pas encore exporte
    for (const edit::Piece& p : s.pieces)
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
    auto s = std::make_shared<edit::Sound>();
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
    if (closing || ! unsaved()) { stopPlaying(); job.stop(); e->accept(); return; }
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
void EditorWindow::dragMoveEvent (QDragMoveEvent* e)
{
    const QStringList files = soundsIn (e->mimeData());
    if (files.isEmpty()) return;
    e->acceptProposedAction();
    if (pages->currentIndex() != 1 || isAnyProject (files.front())) return;
    const QPoint p = wave->mapFrom (this, e->position().toPoint());
    const bool above = wave->rect().contains (p);
    wave->setDrop (above ? wave->at (p.x()) : wave->cursorAt(),
                   files.size() == 1 ? tr ("Insert “%1” here").arg (QFileInfo (files.front()).fileName()) : tr ("Insert %1 sounds here").arg (files.size()));
}
void EditorWindow::dragLeaveEvent (QDragLeaveEvent*) { wave->setDrop (-1, {}); }
void EditorWindow::dropEvent (QDropEvent* e)
{
    const QStringList files = soundsIn (e->mimeData());
    const Frames at = wave->dropAt() >= 0 ? wave->dropAt() : wave->cursorAt();
    wave->setDrop (-1, {});
    if (files.isEmpty()) return;
    e->acceptProposedAction();
    QTimer::singleShot (0, this, [=, this] { pages->currentIndex() == 1 && ! isAnyProject (files.front()) ? insertFiles (files, at) : openFile (files.front()); });
}
void EditorWindow::insertFiles (const QStringList& files, Frames at)
{
    if (! hasSound() || job.running() || recording()) return;
    closePanel();
    stopPlaying();
    insertNext (std::make_shared<QStringList> (files), at, 0);
}
void EditorWindow::insertNext (std::shared_ptr<QStringList> files, Frames at, size_t done)
{
    if (files->isEmpty()) return;
    const QString file = QFileInfo (files->takeFirst()).absoluteFilePath(), shownName = QFileInfo (file).fileName();
    auto result = std::make_shared<std::shared_ptr<edit::Source>>();
    const std::string from = file.toStdString(), work = rescue.workFile().toStdString();
    const double rate = sound().rate;
    busyText->setText (tr ("Inserting “%1”").arg (shownName));
    pages->setCurrentIndex (2);
    job.start ([=] (const Job::GoOn& goOn) { return audio::open (from, work, *result, goOn, rate); }, [=, this] (QString error)
    {
        pages->setCurrentIndex (1);
        if (! error.isEmpty()) return say (tr ("“%1” cannot be inserted: %2").arg (shownName, error), 15000);
        edit::Pieces what = edit::fromSource (*result).pieces;
        const Frames n = edit::lengthOf (what);
        edit::Sound s = sound();
        edit::join (s, what, (*result)->channels);
        edit::insertPart (s, at, std::move (what), QFileInfo (file).completeBaseName().toStdString());
        originals.insert (QFileInfo (file).canonicalFilePath());
        commit (tr ("Insert"), std::move (s), at, at + n, at);
        wave->reveal (at, at + n);
        if (std::abs ((*result)->nativeRate - rate) > 0.5)
            say (tr ("“%1” was converted from %2 to %3 kHz").arg (shownName).arg ((*result)->nativeRate / 1000).arg (rate / 1000), 10000);
        insertNext (files, at + n, done + 1);
    });
}
void EditorWindow::paste()
{
    closePanel();
    if (clipboard.empty() || ! hasSound() || job.running()) return;
    if (std::abs (clipboardRate - sound().rate) < 0.5) return pasteNow (clipboard);
    stopPlaying();                                    // une autre frequence : les sons copies sont convertis d'abord
    auto pairs = std::make_shared<std::vector<std::pair<edit::SourcePtr, edit::SourcePtr>>>();
    std::vector<std::string> work;
    for (const edit::Piece& p : clipboard)
        if (p.source != nullptr && std::none_of (pairs->begin(), pairs->end(), [&] (const auto& x) { return x.first == p.source; }))
        {
            pairs->push_back ({ p.source, nullptr });
            work.push_back (rescue.workFile().toStdString());
        }
    const double rate = sound().rate, was = clipboardRate;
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
        clipboard = edit::rescaled (clipboard, *pairs);                               // la prochaine fois, c'est deja fait
        clipboardRate = rate;
        pasteNow (clipboard);
    });
}
void EditorWindow::pasteNow (const edit::Pieces& copied)
{
    edit::Sound s = sound();
    edit::Pieces what = copied;
    edit::join (s, what, clipboardChannels);
    const Frames at = wave->hasSelection() ? wave->selectionStart() : on ? player.position() : wave->cursorAt();
    if (wave->hasSelection()) edit::remove (s, at, wave->selectionEnd());
    edit::insert (s, at, what);                       // 7a de l'AE1 : pousse la suite
    commit (tr ("Paste"), std::move (s), 0, 0, at + edit::lengthOf (what));
}
bool EditorWindow::eventFilter (QObject* o, QEvent* e)
{
    if (o == pan && e->type() == QEvent::MouseButtonDblClick) { pan->setValue (0); return true; }
    return QMainWindow::eventFilter (o, e);
}
void EditorWindow::remember (const QString& file, double length)
{
    QStringList list = QSettings().value ("recent").toStringList();
    list.removeIf ([&] (const QString& l) { return l.section ('\t', 0, 0) == file; });
    list.prepend (file + '\t' + QString::number (length) + '\t' + QDate::currentDate().toString (Qt::ISODate));
    QSettings().setValue ("recent", QStringList (list.mid (0, 12)));
}

// ------------------------------------------------------------------------------------------------ l'historique
std::pair<Frames, Frames> EditorWindow::range() const
{
    return wave->hasSelection() ? std::pair { wave->selectionStart(), wave->selectionEnd() } : std::pair { Frames (0), sound().length() };
}
void EditorWindow::commit (const QString& label, edit::Sound s, Frames a, Frames b, Frames cursor)
{
    State& before = history[now];
    before.a = wave->selectionStart();
    before.b = wave->selectionEnd();
    before.cursor = wave->cursorAt();
    history.resize (now + 1);
    history.push_back ({ std::move (s), a, b, cursor, label, nextId++ });
    go (now + 1);
}
void EditorWindow::go (size_t to)
{
    const bool playing = on;
    if (playing) { player.stop(); on = false; }
    now = to;
    const State& s = history[now];
    shown = none;
    strip->hide();
    wave->setFade ({});
    showSound();
    wave->select (s.a, s.b);
    wave->setCursor (s.cursor, true);
    unsaved() ? rescueTimer->start() : rescue.clear();
    if (playing && sound().length() > 0) playFrom (s.cursor);
    refresh();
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
    wave->setSound (heard());
    overview->setSound (heard());
}
void EditorWindow::saveRescue()
{
    if (! unsaved()) return;
    if (! rescue.write (sound(), name, editsBefore + (int) now, projectFolder)) say (tr ("The rescue copy cannot be written: is the disk full?"), 15000);
}

// ------------------------------------------------------------------------------------------------ les reglages : fondus, normaliser
void EditorWindow::openPanel (Panel p)
{
    if (! hasSound() || job.running() || sound().length() == 0) return;
    if (shown == p) return closePanel();
    if (shown != none) closePanel();
    shown = p;
    preview = sound();
    stripName->setText (p == fadeIn ? tr ("Fade In") : p == fadeOut ? tr ("Fade Out") : p == volume ? tr ("Volume") : tr ("Normalize"));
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
        const auto [a, b] = range();
        const double longest = (double) (b - a) / sound().rate;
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
    auto result = std::make_shared<audio::Level>();
    const auto [a, b] = range();
    job.start ([s = sound(), a = a, b = b, result] (const Job::GoOn& goOn) { return audio::measure (s, a, b, *result, goOn); }, [this, result] (QString error)
    {
        if (! measures()) return;
        if (! error.isEmpty()) { closePanel(); return say (tr ("This sound cannot be measured: %1").arg (error)); }
        level = *result;
        known = true;
        updatePanel();
    });
}
static double decibelsOf (double x) { return 20 * std::log10 (std::max (1e-10, x)); }
static QString signedText (double v) { return (v >= 0 ? "+" : "") + QString::number (v, 'f', 1); }
void EditorWindow::updatePanel()
{
    if (shown == none) return;
    preview = sound();
    const auto [a, b] = range();
    const auto bold = [] (const QString& t) { return QString ("<b style='color:%1'>%2</b>").arg (T::css (T::text), t); };
    const auto warn = [] (const QString& t) { return QString ("<span style='color:%1'>%2</span>").arg (T::css (T::orangeText), t); };
    bool ready = true;
    if (shown == normalize)
    {
        const bool loud = ways->checkedId() == 1;
        decibels->setVisible (! loud);
        lufs->setVisible (loud);
        const QString part = wave->hasSelection() ? tr ("Selection") : tr ("Whole sound");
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
            edit::gain (preview, a, b, std::pow (10.0, by / 20));
        }
        measureText->setText (text);
    }
    else if (shown == volume)
    {
        const double by = std::pow (10.0, gain->value() / 20), side = pan->value() / 100.0;
        ready = std::abs (gain->value()) > 0.04 || pan->value() != 0;
        panText->setText (pan->value() == 0 ? tr ("Center") : QString ("%1 %2").arg (std::abs (pan->value())).arg (pan->value() < 0 ? "L" : "R"));
        if (ready) edit::volume (preview, a, b, by, side);
        const edit::Mix m = edit::panOf (side);
        const double after = decibelsOf (by * std::max (level.left * m.ll, level.right * m.rr));
        afterText->setText (! known ? tr ("Measuring…") : level.peak() < 1e-5f ? tr ("Only silence here")
                            : after > 0.04 ? warn (tr ("Peak after %1 dB: too loud, it will clip").arg (signedText (after))) : tr ("Peak after %1").arg (bold (QString::number (after, 'f', 1) + " dB")));
    }
    else
    {
        const Frames n = std::clamp<Frames> (std::llround (seconds->value() * sound().rate), 1, b - a);
        const Frames from = shown == fadeIn ? a : b - n, to = from + n;
        edit::fade (preview, from, to, shown == fadeOut, curves->checkedId());
        wave->setFade ({ from, to, shown == fadeOut, curves->checkedId() });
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
    const edit::Sound& s = heard();
    const auto [a, b] = range();
    if (b <= a) return;
    if (at < a || at >= b) at = a;
    const std::string error = player.play (s, at, a, b, act.loop->isChecked());
    if (! error.empty()) return say (tr ("Nothing to hear: %1").arg (QString::fromStdString (error)));
    on = true;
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
            const QColor c = v > 90 ? QColor (255, 110, 110) : v > 70 ? T::orangeText : T::soft;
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
    const QString folder = takesFolder();
    const auto used = hasSound() ? edit::parts (sound()) : std::vector<edit::Part>();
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
    if (! hasSound()) wave->setSound ({ {}, player.inputRate(), 1, {} });
    pages->setCurrentIndex (1);
    wave->select (0, 0);
    wave->setTake (takeAt, 0, player.inputRate(), &takeLow, &takeHigh);
    refresh();
}
void EditorWindow::tickTake()
{
    player.takePeaks (takeLow, takeHigh);
    const Frames n = player.recorded();
    const double rate = player.inputRate(), peak = player.inputPeak();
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
    QSettings().remove ("takeRunning");
    takeStrip->hide();
    wave->setTake (0, -1, 0, nullptr, nullptr);
    if (! hasSound()) pages->setCurrentIndex (0);
    refresh();
    if (! t.error.empty()) return say (tr ("The take could not be written: %1").arg (QString::fromStdString (t.error)), 20000);
    if (t.frames < (Frames) (t.rate * 0.05))          // un appui par erreur
    {
        QFile::remove (takeFile);
        return say (why.isEmpty() ? tr ("Nothing was recorded") : why, 12000);
    }
    const QString lost = t.lost > 0 ? tr ("The disk was too slow: %1 s are missing in the take").arg ((double) t.lost / t.rate, 0, 'f', 2) : QString();
    addTake (takeFile, takeName, t.rate, ! lost.isEmpty() ? lost : why);
}
void EditorWindow::addTake (const QString& file, const QString& part, double, const QString& note)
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
        const Frames n = edit::lengthOf (what);
        if (! hasSound())                             // rien d'ouvert : la prise est le son
        {
            edit::Sound s = edit::fromSource (*result);
            s.pieces.front().label = part.toStdString();
            begin (s, part, 1);
            wave->setCursor (n);
            rescueTimer->start();
        }
        else
        {
            edit::Sound s = sound();
            edit::join (s, what, (*result)->channels);
            edit::insertPart (s, takeAt, std::move (what), part.toStdString());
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
    if (! hasSound() || job.running() || sound().length() == 0) return;
    const Frames at = on ? player.position() : wave->cursorAt();
    QString n;
    for (int i = 1; n.isEmpty(); ++i)                 // le premier numero libre
    {
        const std::string one = tr ("Marker %1").arg (i).toStdString();
        if (std::none_of (sound().markers.begin(), sound().markers.end(), [&] (const edit::Marker& m) { return m.name == one; })) n = QString::fromStdString (one);
    }
    edit::Sound s = sound();
    if (! edit::mark (s, at, n.toStdString())) return say (tr ("There is already a marker here"));
    change (tr ("Marker"), [&] (edit::Sound& x) { x = s; });
}
void EditorWindow::renamePart (int n)
{
    const auto all = edit::parts (sound());
    if (n < 0 || n >= (int) all.size()) return;
    const QString was = partName (all[(size_t) n], (size_t) n), now_ = askName (tr ("Rename Part"), was);
    if (now_.isEmpty() || now_ == was) return;
    change (tr ("Rename Part"), [&] (edit::Sound& s) { edit::rename (s, all[(size_t) n].a, now_.toStdString()); });
}
void EditorWindow::renameMarker (int n)
{
    if (n < 0 || n >= (int) sound().markers.size()) return;
    const QString was = QString::fromStdString (sound().markers[(size_t) n].name), now_ = askName (tr ("Rename Marker"), was);
    if (now_.isEmpty() || now_ == was) return;
    change (tr ("Rename Marker"), [&] (edit::Sound& s) { s.markers[(size_t) n].name = now_.toStdString(); });
}
void EditorWindow::partMenu (int part, Frames split, QPoint where)
{
    if (job.running()) return;
    QMenu m (this);
    const auto all = edit::parts (sound());
    if (part >= (int) all.size()) return;
    QAction* title_ = m.addAction (partName (all[(size_t) part], (size_t) part));
    title_->setEnabled (false);
    m.addSeparator();
    m.addAction (tr ("Rename Part…"), this, [=, this] { renamePart (part); });
    QAction* off = m.addAction (tr ("Remove Split"), this, [=, this] { change (tr ("Remove Split"), [&] (edit::Sound& s) { edit::unsplit (s, split); }); });
    off->setEnabled (split > 0);
    off->setToolTip (tr ("Joins this part to the one on its left, which keeps its name"));
    QAction* out = m.addAction (tr ("Export This Part…"), this, [=, this] { exportPart (part); });
    out->setEnabled (all.size() > 1);
    m.exec (where);
}
void EditorWindow::markerMenu (int marker, QPoint where)
{
    if (job.running()) return;
    QMenu m (this);
    m.addAction (tr ("Rename Marker…"), this, [=, this] { renameMarker (marker); });
    m.addAction (tr ("Delete Marker"), this, [=, this] { change (tr ("Delete Marker"), [&] (edit::Sound& s) { s.markers.erase (s.markers.begin() + marker); }); });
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
    if (! hasSound() || job.running() || sound().length() == 0) return;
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
    for (const edit::Piece& p : sound().pieces)
        if (p.source != nullptr)
            if (const QString f = QString::fromStdString (p.source->original); ! f.startsWith (inside) && (f.contains (".fuzzy/media/") || f.startsWith (loose)))
                (*copies)[f] = folder + "/media/audio/" + QFileInfo (f).fileName();
    auto missing = std::make_shared<std::map<QString, std::string>>();
    for (const edit::Piece& p : sound().pieces)
        if (p.source != nullptr)
            if (const QString f = QString::fromStdString (p.source->original); ! hashes.contains (f)) (*missing)[f] = {};
    const auto finish = [=, this]
    {
        QJsonObject data = projectData;
        if (fresh) data.remove ("meta");              // un autre projet : son propre numero
        const QString error = projectfile::save (folder, data, sound(), [this] (const QString& f) { return hashes[f]; }, *copies);
        if (! error.isEmpty()) return say (tr ("Not saved: %1").arg (error), 20000);
        projectData = data;
        projectFolder = folder;
        name = QFileInfo (folder).fileName();
        savedId = history[now].id;
        rescueTimer->stop();
        rescue.clear();
        remember (folder, (double) sound().length() / sound().rate);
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
    if (! hasSound() || job.running() || sound().length() == 0) return;
    closePanel();
    stopPlaying();
    QSettings settings;
    QString folder = settings.value ("exportFolder").toString();
    if (folder.isEmpty() || ! QFileInfo (folder).isDir())
    {
        for (const edit::Piece& p : sound().pieces)
            if (p.source != nullptr) { folder = QFileInfo (QString::fromStdString (p.source->original)).absolutePath(); break; }
        if (! QFileInfo (folder).isWritable()) folder = QStandardPaths::writableLocation (QStandardPaths::MusicLocation);
    }
    std::vector<ExportDialog::Part> cut;
    const auto all = edit::parts (sound());
    for (size_t k = 0; k < all.size(); ++k) cut.push_back ({ partName (all[k], k), all[k].a, all[k].b });
    ExportDialog d (baseName(), folder, sound().rate, sound().channels, sound().length(), wave->selectionEnd() - wave->selectionStart(), cut, this);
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
    if (d.tagged()) { settings.setValue ("tagArtist", d.artist->text().trimmed()); settings.setValue ("tagAlbum", d.album->text().trimmed()); }
    std::vector<Out> files;
    if (d.chosen() == ExportDialog::eachPart) for (const auto& t : d.targets()) files.push_back ({ t.file, t.a, t.b, t.title, t.track });
    else if (d.chosen() == ExportDialog::selectionOnly) files.push_back ({ d.file(), wave->selectionStart(), wave->selectionEnd(), {}, 0 });
    else files.push_back ({ d.file(), 0, sound().length(), {}, 0 });
    startExport (std::move (files), d.format(), d.chosen() == ExportDialog::wholeSound, std::move (then));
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
    job.start ([s = sound(), files, format, loudest, done, total] (const Job::GoOn& goOn) -> std::string
    {
        double before = 0;
        for (const Out& f : files)
        {
            float peak = 0;
            const double n = (double) (f.b - f.a);
            audio::Format one = format;
            if (f.track > 0) { one.tags.title = f.title.toStdString(); one.tags.track = f.track; }                 // 8a
            if (const auto e = audio::save (s, f.a, f.b, f.file.toStdString(), one, peak, [&] (double p) { return goOn ((before + p * n) / total); }); ! e.empty()) return e;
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
