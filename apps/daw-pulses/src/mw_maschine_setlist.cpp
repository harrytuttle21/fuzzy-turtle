// Fuzzy DAW Pulses — fenetre principale : page SETLIST de la Maschine (SL2, 1/01, maquette validee le 31/12). Bouton FILE, puis
// 1 SETLIST ou 2 FILES. Ecran gauche : les titres ; ecran droit : le titre en cours, en grand, et le suivant.
// 5 PREV, 6 NEXT (a tenir 1 s pendant la lecture, comme sur l'ordinateur), 8 BACK ; 4D : choisir, clic : ouvrir (a l'arret).
// Un projet hors de la liste et pas enregistre : la question est sur la Maschine (la meme que FILES). Licence : GPLv3.
#include "maschine_draw.h"
#include "maschine_text.h"
#include "live_notes.h"
#include "setlist_view.h"

using namespace maschinedraw;
using maschinetext::plain, maschinetext::shortText;

namespace
{
constexpr int kSetRows = 8, kHoldMs = 1000, kDoubleClickMs = 700;
const fc::Rgb kNext { 255, 176, 102 }, kGreen { 126, 224, 138 }, kRed { 240, 100, 100 }, kDone { 140, 140, 150 };

qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

// Une phrase sur deux lignes au plus, coupee entre deux mots
QStringList twoLines (const QString& text, int n)
{
    if (text.size() <= n)
        return { text };
    int cut = (int) text.lastIndexOf (' ', n);
    if (cut <= 0)
        cut = n;
    return { text.left (cut), shortText (text.mid (cut).trimmed(), n) };
}
}

// ------------------------------------------------------------------------------ gestes

void MainWindow::titlesShow (bool files)
{
    filesPage = files;
    titlesHoldTimer.stop();
    if (files)
    {
        if (! fileDir.isEmpty() && ! QFileInfo (fileDir).isDir())   // disque debranche depuis
            fileDir.clear();
        fileRefresh (project.file.isEmpty() ? QString() : QFileInfo (project.file).absolutePath());
        refreshMaschine();
        return;
    }
    titlesSel = -1;
    setlistRun.dirty = true;
    refreshSetlist();
}

void MainWindow::titlesMove (int n)
{
    if (fileAsk.isEmpty() && ! setlist.titles.empty() && n != 0)
    {
        fileLoadedMs = 0;                            // un autre titre choisi : le clic qui suit n'est pas un double clic
        const int from = titlesSel >= 0 ? titlesSel : setlist.at >= 0 ? setlist.at : setlist.place;
        titlesSel = std::clamp (from + n, 0, (int) setlist.titles.size() - 1);
        if (titlesSel == setlist.at)
            titlesSel = -1;
    }
    refreshMaschine();
}

void MainWindow::titlesOpen (int i, bool asked)
{
    titlesHoldTimer.stop();
    const QString wanted = std::exchange (fileAsk, QString());
    if (i < 0 || i >= (int) setlist.titles.size() || (asked && setlist.titles[(size_t) i].folder != wanted))   // la liste a change
    {
        refreshMaschine();
        return;
    }
    setlist.at = setlist.indexOf (project.file);
    if (! asked && setlist.at < 0 && ! setlistRun.busy && setlist.titles[(size_t) i].found()
        && project.modified (sequencer, state, bpmBox->value()))   // hors de la liste : la question, ici
    {
        fileAsk = setlist.titles[(size_t) i].folder;
        fileAskTitle = i;
        refreshMaschine();
        return;
    }
    if (setlistOpen (i, asked))
        fileLoadedMs = nowMs();
    refreshMaschine();
}

void MainWindow::titlesButton (const QString& name)
{
    const bool playing = transport->playing();
    if ((name == "screen_5" || name == "screen_6" || name == "nav_click") && nowMs() - fileLoadedMs < kDoubleClickMs)
        return;                                      // un titre vient de s'ouvrir : un double appui n'en saute pas un
    if (name == "nav_up" || name == "nav_down")
        titlesMove (name == "nav_down" ? 1 : -1);
    else if (name == "nav_click")
    {
        if (playing)
            setlistSay (tr ("Press STOP first to open another title"));
        else
            titlesOpen (titlesSel >= 0 ? titlesSel : setlist.at >= 0 ? setlist.at : setlist.place);
    }
    else if (name == "screen_5")
    {
        setlist.at = setlist.indexOf (project.file);
        if (playing)
            setlistSay (tr ("Press STOP first to go back"));
        else if (const int i = setlist.previous(); i >= 0)
            titlesOpen (i);
    }
    else if (name == "screen_6")
    {
        setlist.at = setlist.indexOf (project.file);
        const int i = setlist.next();
        if (i < 0)
            setlistSay (setlist.titles.empty() ? tr ("The setlist is empty") : tr ("Last title"));
        else if (! playing)
            titlesOpen (i);
        else
        {
            titlesHold.start();
            titlesHoldTimer.setInterval (50);
            titlesHoldTimer.disconnect();
            connect (&titlesHoldTimer, &QTimer::timeout, this, [this]
            {
                if (! titlesPage() || ! fileAsk.isEmpty())   // une autre page entre-temps : rien
                    titlesHoldTimer.stop();
                else if (titlesHold.elapsed() >= kHoldMs)
                {
                    titlesHoldTimer.stop();
                    setlist.at = setlist.indexOf (project.file);
                    titlesOpen (setlist.next());
                }
                else if (maschine)
                    maschine->updateScreens();
            });
            titlesHoldTimer.start();
            refreshMaschine();
        }
    }
    else if (name == "screen_8")
        setMaschineMode (ModeNone, true);
}

void MainWindow::titlesRelease()
{
    titlesHoldTimer.stop();
    if (transport->playing())
        setlistSay (tr ("Still playing: hold NEXT for 1 second"));
    refreshMaschine();
}

// ------------------------------------------------------------------------------ lumieres, ecrans

void MainWindow::paintSetLights (fc::Mk3Lights& l) const
{
    const bool live = ! setlist.titles.empty();
    l.setButton ("nav_prev", fc::Shade::Off);
    l.setButton ("screen_5", live && setlistRun.previous >= 0 ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("screen_6", ! live || setlistRun.next < 0 ? fc::Shade::Off : titlesHoldTimer.isActive() ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_7", fc::Shade::Off);
    l.setButton ("screen_8", fc::Shade::Dim);
}

void MainWindow::paintSetLeft (fc::Canvas& c, const QColor& acc) const
{
    if (fileAsk.isEmpty())
        bar (c, {}, {}, { "SETLIST", "FILES", "", "" }, 1, acc);
    else                                             // la question d'abord : ces deux boutons attendent
        header (c, "SETLIST", {}, acc);
    if (setlist.file.isEmpty() || setlist.titles.empty())
    {
        c.text (12, 40, setlist.file.isEmpty() ? "No setlist is open." : "This setlist is empty.", fc::kWhite);
        c.text (12, 62, "On the computer: View > Setlist.", kSoft);
        return;
    }
    const auto rows = setlistRows (false);
    const int count = (int) rows.size(), chosen = titlesSel >= 0 ? titlesSel : setlist.at >= 0 ? setlist.at : setlist.place;
    const int top = std::max (0, std::min (chosen - 3, count - kSetRows));
    for (int k = 0; k < kSetRows && top + k < count; ++k)
    {
        const int i = top + k, y = 32 + k * 24;
        const auto& r = rows[(size_t) i];
        const bool current = r.kind == TitleList::Kind::Current, bad = r.trouble != TitleList::Trouble::None;
        fc::Rgb ink = fc::kWhite;
        if (current)
        {
            c.fillRect (4, y - 2, 472, 22, rgb (acc));
            ink = fc::kBlack;
        }
        else if (r.kind == TitleList::Kind::Next)
            ink = kNext;
        else if (r.kind == TitleList::Kind::Played)
            ink = kDone;
        if (i == titlesSel)
            c.frameRect (4, y - 2, 472, 22, fc::kWhite, 2);
        c.text (12, y + 1, std::to_string (i + 1), ink);
        c.text (46, y + 1, shortText (plain (r.name), 28).toStdString(), ink);
        const QString info = bad || r.changed ? r.right : r.kind == TitleList::Kind::Next ? tr ("next") : r.right;
        const std::string right = shortText (plain (info).toLower(), 22).toStdString();
        c.text (468 - fc::Canvas::textWidth (right), y + 1, right, bad && ! current ? kRed : r.changed && ! current ? kAmber : ink);
    }
    const QString help = transport->playing() ? QString ("Playing: hold button 6 (NEXT) for 1 second")
                         : titlesSel >= 0 ? "4D click: open " + plain (setlist.titles[(size_t) std::min (titlesSel, count - 1)].name)
                                       : QString ("4D: choose another title, click: open it");
    c.text (8, 234, shortText (help, 58).toStdString(), titlesSel >= 0 && ! transport->playing() ? fc::kWhite : kSoft);
    c.text (8, 252, (shortText (plain (setlist.name), 34) + "   "
                     + (setlist.at >= 0 ? QString ("title %1 of %2").arg (setlist.at + 1).arg (count) : QString ("%1 titles").arg (count))).toStdString(), kSoft);
}

void MainWindow::paintSetRight (fc::Canvas& c, const QColor& acc) const
{
    const auto& run = setlistRun;
    const bool playing = transport->playing(), any = ! setlist.titles.empty();
    const bool canNext = any && run.next >= 0 && run.next < (int) setlist.titles.size();
    bar (c, {}, {}, { any && run.previous >= 0 ? "PREV" : "", ! canNext ? "" : playing ? "HOLD: NEXT" : "NEXT", "", "BACK" }, 0, acc);
    if (titlesHoldTimer.isActive())                     // NEXT tenu : le bouton se remplit
    {
        const int w = (int) (112 * std::min<qint64> (titlesHold.elapsed(), kHoldMs) / kHoldMs);
        c.fillRect (124, 3, w, 20, fc::Rgb { 24, 130, 56 });   // (vert fonce : le mot reste lisible partout)
        centered (c, 124, 112, 5, "HOLD: NEXT", fc::kWhite);
    }
    const LiveNotes::Now live = liveNotesNow();
    const QString state1 = playing ? QString ("PLAYING")
                           : run.opening ? (run.plugins > 0 ? QString ("OPENING... PLUGINS %1 OF %2").arg (run.plugins - run.waiting.size()).arg (run.plugins) : QString ("OPENING..."))
                           : run.fresh ? QString ("READY: PRESS PLAY") : QString ("STOPPED");
    c.text (12, 32, state1.toStdString(), playing ? kGreen : run.opening || run.fresh ? kNext : kSoft);
    const std::string clock = live.time.toStdString();
    c.text (468 - fc::Canvas::textWidth (clock), 32, clock, fc::kWhite);
    // Le titre, aussi grand que possible
    const QString name = shortText (plain (project.name), 28);
    const int scale = std::clamp (456 / std::max (1, fc::Canvas::textWidth (name.toStdString())), 2, 5);
    c.text (12, 54 + (80 - 16 * scale) / 2, name.toStdString(), fc::kWhite, scale);
    c.text (12, 140, (QString ("%1 BPM   ").arg (bpmBox->value()) + plain (notesKeyText())
                      + (any && setlist.at < 0 ? "   NOT IN THE SETLIST" : "")).toStdString(), fc::Rgb { 214, 214, 222 });
    if (live.total >= 0)
    {
        c.fillRect (12, 162, 456, 8, fc::Rgb { 52, 52, 62 });
        c.fillRect (12, 162, (int) std::lround (456 * std::min (1.0, live.total)), 8, playing ? kGreen : kGrey);
    }
    const QString important = plain (live.important.isEmpty() ? state.notes.important.simplified() : live.important);
    const QStringList lines = twoLines (important, 56);
    for (int k = 0; k < lines.size(); ++k)
        c.text (12, 177 + k * 18, lines[k].toStdString(), fc::Rgb { 255, 210, 122 });
    const QString text = run.messageUntil > nowMs() ? run.message : toastUntil > nowMs() ? toastText : QString();
    if (! text.isEmpty())                            // un message : deux lignes, a la place du suivant
    {
        const QStringList said = twoLines (plain (text), 56);
        c.fillRect (0, 218, 480, 54, fc::Rgb { 30, 30, 38 });
        for (int k = 0; k < said.size(); ++k)
            c.text (12, (said.size() > 1 ? 228 : 237) + k * 18, said[k].toStdString(), fc::kWhite);
        return;
    }
    if (canNext)
    {
        const auto& t = setlist.titles[(size_t) run.next];
        const auto s = run.summaries.constFind (t.file());
        QString next = "NEXT: " + plain (t.name);
        if (s != run.summaries.constEnd() && s->second.ok && next.size() + 9 <= 29)
            next += QString ("  %1 BPM").arg (s->second.bpm);
        c.text (12, 226, shortText (next, 29).toStdString(), kNext, 2);
    }
    else if (any)
        c.text (12, 226, "LAST TITLE", kSoft, 2);
}
