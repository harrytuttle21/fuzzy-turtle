// Onglet Drums : voir drums_view.h
#include "drums_view.h"
#include "pad_grid.h"

#include <cmath>

#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

DrumsView::DrumsView (const seq::Sequencer& s, const session::State& st, QWidget* parent)
    : QWidget (parent), sequencer (s), state (st)
{
    setFocusPolicy (Qt::ClickFocus);
    setMouseTracking (false);
    setAcceptDrops (true);                           // C2
}

QString DrumsView::roleName (int pad)
{
    static const char* names[16] { "Kick", "Snare", "Closed HH", "Open HH", "Clap", "Rim", "Low Tom", "Mid Tom",
                                   "High Tom", "Crash", "Ride", "Cowbell", "Tambourine", "Conga Hi", "Conga Lo", "Perc" };
    return pad >= 1 && pad <= 16 ? names[pad - 1] : QString();
}

int DrumsView::bars() const
{
    const int n = barSteps();
    return std::max (1, (sequencer.patternLength (state.group) + n - 1) / n);
}

int DrumsView::firstStep() const
{
    if (! all)
        return std::min (bar, bars() - 1) * barSteps();
    return std::min (bar, bars() - 1) / 4 * 4 * barSteps();      // « All » : 4 mesures au plus (le bloc de la mesure choisie)
}

int DrumsView::shownSteps() const
{
    const int len = sequencer.patternLength (state.group);
    return all ? std::clamp (len - firstStep(), 1, 4 * barSteps()) : barSteps();
}

int DrumsView::gapsBefore (int k) const
{
    const int meter = sequencer.patternMeter (state.group), n = seq::kMeters[(size_t) meter].steps;
    return k / n * seq::beatCount (meter) + seq::beatOf (meter, k % n);
}

double DrumsView::rowHeight() const { return std::max (14.0, (height() - kTop - 4) / 16.0); }

double DrumsView::stepWidth() const
{
    const int n = shownSteps();
    return std::max (6.0, (width() - kNameWidth - 12 - gapsBefore (n) * 6.0) / n);
}

QRectF DrumsView::cellRect (int pad, int step) const
{
    const int k = step - firstStep();
    const double w = stepWidth();
    return { kNameWidth + 10 + k * w + gapsBefore (std::max (0, k)) * 6.0, kTop + (pad - 1) * rowHeight(), w - (w > 20 ? 5 : 2), rowHeight() - 4 };
}

QRectF DrumsView::playBar (double pos) const
{
    if (pos < 0)
        return {};
    const int s = (int) std::floor (pos);
    if (s < firstStep() || s >= firstStep() + shownSteps())
        return {};
    const QRectF first = cellRect (1, s), last = cellRect (16, s);
    const double x = first.left() + (pos - s) * stepWidth();
    return QRectF (x - 1, first.top() - 3, 2, last.bottom() - first.top() + 6);
}

void DrumsView::setPlayPos (double pos)
{
    // A2 : seule la barre (ancienne et nouvelle place) est redessinee
    if (pos == playPos)
        return;
    const QRectF before = playBar (playPos);
    playPos = pos;
    const QRectF after = playBar (playPos);
    if (! before.isEmpty())
        update (before.adjusted (-2, 0, 2, 0).toAlignedRect());
    if (! after.isEmpty())
        update (after.adjusted (-2, 0, 2, 0).toAlignedRect());
}

bool DrumsView::cellAt (const QPointF& p, int& pad, int& step) const
{
    pad = (int) ((p.y() - kTop) / rowHeight()) + 1;
    if (pad < 1 || pad > 16)
        return false;
    for (int k = 0; k < shownSteps(); ++k)
        if (const QRectF r = cellRect (pad, firstStep() + k); p.x() >= r.left() - 3 && p.x() <= r.right() + 3)
        {
            step = firstStep() + k;
            return true;
        }
    return false;
}

void DrumsView::paintEvent (QPaintEvent* e)
{
    QPainter p (this);
    p.setRenderHint (QPainter::Antialiasing);
    p.fillRect (e->rect(), QColor (30, 31, 36));
    const int g = state.group, len = sequencer.patternLength (g);
    // A2 : la barre fine (bande etroite, 60 fois par seconde) reprend la derniere copie du pattern et ne redessine
    // que les cases qu'elle touche ; tout autre dessin (chaque ligne, chaque modification) refait la copie
    const QRect area = e->rect();
    if (area.width() > 40 || paintCacheGroup != g)
    {
        paintCache = sequencer.pattern (g);
        paintCacheGroup = g;
    }
    const seq::Pattern& pat = paintCache;
    const QColor acc = accentColor ? accentColor() : QColor (232, 60, 50);
    QFont small = font();
    if (font().pointSizeF() > 0)                     // A2 : police en pixels (pointSizeF = -1) : on reduit la taille en pixels
        small.setPointSizeF (font().pointSizeF() * 0.85);
    else
        small.setPixelSize (std::max (6, (int) std::lround (font().pixelSize() * 0.85)));
    const int meter = sequencer.patternMeter (g), perBar = seq::kMeters[(size_t) meter].steps;   // Drums 2d
    for (int k = 0; k < shownSteps(); ++k)            // numeros des pas ; le temps en gras
    {
        bool onBeat = false;
        seq::beatOf (meter, (firstStep() + k) % perBar, &onBeat);
        const int s = firstStep() + k;
        const QRectF r = cellRect (1, s);
        QFont f = small;
        f.setBold (onBeat);
        p.setFont (f);
        // A2 (20/12, 16 h) : plus de marque de la case qui joue (ni colonne, ni barre du haut) : la ligne verticale seule
        p.setPen (onBeat ? QColor (200, 200, 210) : QColor (120, 120, 130));
        // numero du pas dans la mesure ; « All » : la mesure au 1er pas (« 2.1 ») ; cases etroites : les temps seuls
        const QString t = all && s % perBar == 0 ? QString ("%1.1").arg (s / perBar + 1)
                        : onBeat || stepWidth() > 22 ? QString::number (s % perBar + 1) : QString();
        p.drawText (QRectF (r.left(), 2, r.width(), kTop - 4), Qt::AlignCenter, t);
    }
    for (int pad = 1; pad <= 16; ++pad)
    {
        const bool has = state.hasInstrument[(size_t) state.index (g, pad)];
        const bool chosen = pad == selectedPad;
        const QRectF nameRect = this->nameRect (pad);
        const char tag = state.soundTag (g, pad);     // C2 : 'M' coupe, 'S' solo, 'm' muet a cause d'un solo ailleurs
        const bool silent = tag == 'M' || tag == 'm';
        const bool nameShown = area.intersects (nameRect.toAlignedRect());   // A2 : la barre ne touche pas les noms
        p.setPen (Qt::NoPen);
        p.setBrush (chosen ? acc.darker (230) : QColor (44, 45, 52));
        if (nameShown)
            p.drawRoundedRect (nameRect, 4, 4);
        QFont f = font();
        f.setBold (chosen);
        p.setFont (f);
        p.setPen (has && ! silent ? QColor (240, 240, 245) : QColor (110, 110, 120));
        const double room = muteRect (pad, false).left() - nameRect.left();   // C2 : la place du nom, avant M / S
        const QString own = soundName ? soundName (pad).simplified() : QString();
        const bool roles = nameShown && (! showRoles || showRoles());
        if (nameShown && ! roles)                                 // Drums 1a : roles caches : numero et nom du son (grille de samples)
        {
            p.drawText (nameRect.adjusted (8, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft,
                        QFontMetrics (f).elidedText (QString ("%1 %2").arg (pad, 2, 10, QChar ('0')).arg (own), Qt::ElideRight, (int) room - 12));
        }
        const QString what = roleOf ? roleOf (pad) : roleName (pad);   // Drums 2c1
        const QString role = QString ("%1 %2").arg (pad, 2, 10, QChar ('0')).arg (what);
        if (roles)
            p.drawText (nameRect.adjusted (8, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics (f).elidedText (role, Qt::ElideRight, (int) room - 10));
        if (roles && ! own.isEmpty() && own != session::soundName (pad)   // nom automatique (« Note C3 ») : rien
            && (what.isEmpty() || (! own.contains (what, Qt::CaseInsensitive) && ! what.contains (own, Qt::CaseInsensitive))))
        {                                            // choix D3a : le nom du son, en petit gris, s'il differe
            p.setFont (small);
            p.setPen (QColor (130, 130, 140));
            const int roleW = QFontMetrics (f).horizontalAdvance (role) + 14;
            if (room - roleW > 26)                   // C2 : trop court (M / S a cote) : le nom est dans l'info-bulle
                p.drawText (nameRect.adjusted (roleW, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft,
                            QFontMetrics (small).elidedText ("· " + own, Qt::ElideRight, (int) room - roleW - 4));
        }
        for (const bool solo : { false, true })       // C2 : boutons M et S
            if (const QRectF r = muteRect (pad, solo); area.intersects (r.toAlignedRect()))
            {
                const bool on = tag == (solo ? 'S' : 'M') || (solo && state.soundSolo[(size_t) state.index (g, pad)]);
                p.setPen (Qt::NoPen);
                p.setBrush (on ? (solo ? QColor (240, 200, 40) : QColor (230, 70, 70)) : QColor (60, 61, 70));
                p.drawRoundedRect (r, 3, 3);
                p.setFont (small);
                p.setPen (on ? QColor (20, 20, 24) : QColor (150, 150, 160));
                p.drawText (r, Qt::AlignCenter, solo ? "S" : "M");
            }
        if (dropPad == pad && nameShown)              // C2 : un fichier va tomber ici
        {
            p.setBrush (Qt::NoBrush);
            p.setPen (QPen (QColor (255, 170, 60), 2));
            p.drawRoundedRect (nameRect, 4, 4);
        }
        for (int k = 0; k < shownSteps(); ++k)
        {
            const int s = firstStep() + k;
            const QRectF r = cellRect (pad, s);
            if (! area.intersects (r.toAlignedRect().adjusted (-2, -2, 2, 2)))
                continue;                            // A2 : hors de la zone a redessiner
            const bool inside = s < len;
            const seq::Cell& c = pat.rows[(size_t) std::min (s, seq::kMaxRows - 1)][(size_t) (pad - 1)];
            const bool on = inside && ! c.empty(), accent = on && c.velocity >= 120;
            QColor col = ! inside ? QColor (36, 37, 42) : seq::beatOf (meter, s % perBar) % 2 == 0 ? QColor (54, 55, 63) : QColor (46, 47, 54);
            if (on)
                col = silent ? (accent ? QColor (140, 140, 148) : QColor (100, 100, 108)) : accent ? acc.lighter (150) : acc.darker (110);   // C2 : son muet : gris
            const bool selected = selPad0 >= 0 && pad >= std::min (selPad0, selPad1) && pad <= std::max (selPad0, selPad1)
                               && s >= std::min (selStep0, selStep1) && s <= std::max (selStep0, selStep1);
            p.setBrush (col);
            p.setPen (selected ? QPen (QColor (255, 170, 60), 1.5) : Qt::NoPen);   // A2 : plus de colonne eclairee
            p.drawRoundedRect (r, 3, 3);
        }
    }
    if (playing)                                     // A2 : fine barre qui glisse sur les pas
    {
        const QRectF bar = playBar (playPos);
        if (! bar.isEmpty())
            p.fillRect (bar, QColor (255, 255, 255, 190));
    }
}

void DrumsView::mousePressEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton)               // Drums 1b : le clic droit ouvre le menu (contextMenuEvent)
        return;
    int pad = 0, step = 0;
    if (e->position().x() < kNameWidth)
    {
        pad = rowAt (e->position().y());
        for (const bool solo : { false, true })      // C2 : M / S (un peu plus large que le dessin)
            if (pad && muteRect (pad, solo).adjusted (-1, -3, 1, 3).contains (e->position()))
            {
                emit muteClicked (pad, solo);
                return;
            }
        if (pad)
            emit padChosen (pad);
        return;
    }
    if (! cellAt (e->position(), pad, step))
        return;
    pressing = true;
    dragged = false;
    pressShift = e->modifiers() & Qt::ShiftModifier;
    pressPad = pad;
    pressStep = step;
    selPad0 = -1;
    update();
}

void DrumsView::contextMenuEvent (QContextMenuEvent* e)
{
    int pad = 0, step = 0;
    if (e->pos().x() < kNameWidth)                   // C2 : sur un nom : le son
    {
        if (const int row = rowAt (e->pos().y()))
            emit soundMenuRequested (row, e->globalPos());
    }
    else if (cellAt (e->pos(), pad, step))
        emit menuRequested (pad, step, e->globalPos());
}

int DrumsView::rowAt (double y) const
{
    const int pad = y < kTop ? 0 : (int) ((y - kTop) / rowHeight()) + 1;
    return pad <= 16 ? pad : 0;
}

QRectF DrumsView::nameRect (int pad) const
{
    return { 6, kTop + (pad - 1) * rowHeight(), kNameWidth - 6, rowHeight() - 4 };
}

QRectF DrumsView::muteRect (int pad, bool solo) const
{
    const QRectF n = nameRect (pad);
    const double h = std::min (18.0, n.height() - 2), w = 18;
    return { n.right() - (solo ? w + 3 : 2 * w + 6), n.center().y() - h / 2, w, h };
}

// C2 : glisser un fichier audio (ou un instrument) sur une ligne ; le reste (MIDI...) : comme avant
void DrumsView::dragEnterEvent (QDragEnterEvent* e)
{
    if (! PadGrid::audioFiles (e->mimeData()).isEmpty())
        e->acceptProposedAction();
    else
        e->ignore();
}

void DrumsView::dragMoveEvent (QDragMoveEvent* e)
{
    dropPad = rowAt (e->position().y());
    dropPad ? e->acceptProposedAction() : e->ignore();
    update();
}

void DrumsView::dragLeaveEvent (QDragLeaveEvent*)
{
    dropPad = 0;
    update();
}

void DrumsView::dropEvent (QDropEvent* e)
{
    const int pad = rowAt (e->position().y());
    const QStringList files = PadGrid::audioFiles (e->mimeData());
    dropPad = 0;
    update();
    if (! pad || files.isEmpty())
        return;
    e->acceptProposedAction();
    QMetaObject::invokeMethod (this, [this, pad, files] { emit filesDropped (pad, files); }, Qt::QueuedConnection);   // apres le glisser
}

void DrumsView::mouseMoveEvent (QMouseEvent* e)
{
    int pad = 0, step = 0;
    if (! pressing || ! cellAt (e->position(), pad, step))
        return;
    if (pad != pressPad || step != pressStep)
        dragged = true;
    if (dragged)                                     // glisser : un cadre de cases (a copier)
    {
        selPad0 = pressPad;
        selStep0 = pressStep;
        selPad1 = pad;
        selStep1 = step;
        update();
    }
}

void DrumsView::mouseReleaseEvent (QMouseEvent*)
{
    if (! pressing)
        return;
    pressing = false;
    anchorPad = pressPad;
    anchorStep = pressStep;
    if (! dragged)
        emit stepClicked (pressPad, pressStep, pressShift);
}

bool DrumsView::event (QEvent* e)
{
    if (e->type() == QEvent::ShortcutOverride)       // Cmd + C / V, Suppr : pour la grille, pas pour l'appli
        if (auto* k = static_cast<QKeyEvent*> (e); k->matches (QKeySequence::Copy) || k->matches (QKeySequence::Paste)
            || k->key() == Qt::Key_Delete || k->key() == Qt::Key_Backspace)
        {
            e->accept();
            return true;
        }
    if (e->type() == QEvent::ToolTip)                // C2 : le nom entier du son ; M / S
        if (auto* h = static_cast<QHelpEvent*> (e); h->pos().x() < kNameWidth)
        {
            const int pad = rowAt (h->pos().y());
            const QString text = ! pad ? QString() : muteRect (pad, false).contains (h->pos()) ? tr ("Mute this sound") : muteRect (pad, true).contains (h->pos()) ? tr ("Solo this sound")
                               : tr ("%1\nRight-click: load, reset, empty. Drop an audio file here to load it.").arg (soundName ? soundName (pad) : QString());
            pad ? QToolTip::showText (h->globalPos(), text, this) : QToolTip::hideText();
            return true;
        }
    return QWidget::event (e);
}

void DrumsView::keyPressEvent (QKeyEvent* e)
{
    if (e->matches (QKeySequence::Copy))
        emit copyRequested();
    else if (e->matches (QKeySequence::Paste))
        emit pasteRequested();
    else if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace)
        emit deleteRequested();
    else
        QWidget::keyPressEvent (e);
}
