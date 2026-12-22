// Onglet Drums : voir drums_view.h
#include "drums_view.h"

#include <cmath>

#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

DrumsView::DrumsView (const seq::Sequencer& s, const session::State& st, QWidget* parent)
    : QWidget (parent), sequencer (s), state (st)
{
    setFocusPolicy (Qt::ClickFocus);
    setMouseTracking (false);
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
        const double y = kTop + (pad - 1) * rowHeight(), h = rowHeight() - 4;
        const bool has = state.hasInstrument[(size_t) state.index (g, pad)];
        const bool chosen = pad == selectedPad;
        const QRectF nameRect (6, y, kNameWidth - 6, h);
        const bool nameShown = area.intersects (nameRect.toAlignedRect());   // A2 : la barre ne touche pas les noms
        p.setPen (Qt::NoPen);
        p.setBrush (chosen ? acc.darker (230) : QColor (44, 45, 52));
        if (nameShown)
            p.drawRoundedRect (nameRect, 4, 4);
        QFont f = font();
        f.setBold (chosen);
        p.setFont (f);
        p.setPen (has ? QColor (240, 240, 245) : QColor (110, 110, 120));
        const QString own = soundName ? soundName (pad).simplified() : QString();
        const bool roles = nameShown && (! showRoles || showRoles());
        if (nameShown && ! roles)                                 // Drums 1a : roles caches : numero et nom du son (grille de samples)
        {
            p.drawText (nameRect.adjusted (8, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft,
                        QFontMetrics (f).elidedText (QString ("%1 %2").arg (pad, 2, 10, QChar ('0')).arg (own), Qt::ElideRight, (int) nameRect.width() - 12));
        }
        const QString what = roleOf ? roleOf (pad) : roleName (pad);   // Drums 2c1
        const QString role = QString ("%1 %2").arg (pad, 2, 10, QChar ('0')).arg (what);
        if (roles)
            p.drawText (nameRect.adjusted (8, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, role);
        if (roles && ! own.isEmpty() && own != session::soundName (pad)   // nom automatique (« Note C3 ») : rien
            && (what.isEmpty() || (! own.contains (what, Qt::CaseInsensitive) && ! what.contains (own, Qt::CaseInsensitive))))
        {                                            // choix D3a : le nom du son, en petit gris, s'il differe
            p.setFont (small);
            p.setPen (QColor (130, 130, 140));
            const int roleW = QFontMetrics (f).horizontalAdvance (role) + 14;
            p.drawText (nameRect.adjusted (roleW, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft,
                        QFontMetrics (small).elidedText ("· " + own, Qt::ElideRight, (int) nameRect.width() - roleW - 6));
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
                col = accent ? acc.lighter (150) : acc.darker (110);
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
        pad = (int) ((e->position().y() - kTop) / rowHeight()) + 1;
        if (pad >= 1 && pad <= 16)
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
    if (cellAt (e->pos(), pad, step))
        emit menuRequested (pad, step, e->globalPos());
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
