// Fuzzy DAW Pulses — AV1 (27/12). Licence : GPLv3.
#include "audio_main.h"
#include "track_header.h"
#include "wheel_steps.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace audio
{
MainVolume::Part MainVolume::partAt (const QPointF& p) const
{
    for (const Part k : { Mute, Solo })
        if (button (k).contains (p))
            return k;
    return fader().adjusted (-4, 0, 4, 0).contains (p) ? Fader : None;
}

int MainVolume::volumeAt (double x) const
{
    const QRectF f = fader();
    return std::clamp ((int) std::lround ((x - f.left()) / f.width() * 127.0), 0, 127);
}

void MainVolume::paint (QPainter& g, const session::State& st, bool held) const
{
    g.save();
    g.setRenderHint (QPainter::Antialiasing, true);
    QFont small = g.font();
    small.setPixelSize (11);
    g.setFont (small);
    g.setPen (kMainColor);
    g.drawText (QRectF (r.left(), r.top(), kLabel, r.height()), Qt::AlignVCenter | Qt::AlignLeft, "ALL");
    for (const Part k : { Mute, Solo })
    {
        const bool on = k == Mute ? st.audioMute.load() : st.audioSolo.load();
        g.setPen (QColor (70, 70, 84));
        g.setBrush (! on ? QColor (26, 26, 32) : k == Mute ? QColor (42, 76, 140) : QColor (232, 192, 64));
        g.drawRoundedRect (button (k).adjusted (0.5, 0.5, -0.5, -0.5), 3, 3);
        g.setPen (! on ? QColor (150, 150, 158) : k == Mute ? QColor (232, 238, 248) : QColor (15, 15, 15));
        g.drawText (button (k), Qt::AlignCenter, k == Mute ? "M" : "S");
    }
    const QRectF f = fader();
    const double y = f.center().y(), at = f.left() + f.width() * st.audioVolume / 127.0, x100 = f.left() + f.width() * 100.0 / 127.0;
    const bool heard = st.audioAudible();
    g.setPen (Qt::NoPen);
    g.setBrush (QColor (44, 44, 54));
    g.drawRoundedRect (QRectF (f.left(), y - 2, f.width(), 4), 2, 2);
    g.setBrush (heard ? kMainColor : QColor (80, 80, 90));
    g.drawRoundedRect (QRectF (f.left(), y - 2, at - f.left(), 4), 2, 2);
    g.setPen (QColor (120, 120, 132));               // 100 = niveau normal
    g.drawLine (QPointF (x100, y - 6), QPointF (x100, y - 4));
    g.setPen (QColor (20, 20, 25));
    g.setBrush (held ? QColor (255, 255, 255) : QColor (215, 218, 226));
    g.drawRoundedRect (QRectF (at - 4, y - 5, 8, 10), 2, 2);
    g.setPen (heard ? QColor (210, 210, 222) : QColor (120, 120, 132));
    g.drawText (QRectF (f.right() + 6, r.top(), 28, r.height()), Qt::AlignVCenter | Qt::AlignRight, QString::number (st.audioVolume));
    g.restore();
}

QString MainVolume::tip (const session::State& st, Part part)
{
    return part == Mute ? QObject::tr ("Mute all the audio tracks")
         : part == Solo ? QObject::tr ("Solo: only the audio tracks (and the groups that are solo)")
                        : QObject::tr ("Volume of all the audio tracks together: %1. Same as AUDIO in the Mixer. Double-click: 100").arg (volumeText (st.audioVolume));
}

MainVolumeBar::MainVolumeBar (session::State& state, QWidget* parent) : QWidget (parent), st (state)
{
    setFocusPolicy (Qt::NoFocus);
    setFixedSize (sizeHint());
}

bool MainVolumeBar::event (QEvent* e)
{
    if (e->type() == QEvent::ToolTip)
    {
        auto* h = static_cast<QHelpEvent*> (e);
        QToolTip::showText (h->globalPos(), MainVolume::tip (st, layout().partAt (h->pos())), this);
        return true;
    }
    return QWidget::event (e);
}

void MainVolumeBar::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    layout().paint (g, st, held);
}

void MainVolumeBar::mousePressEvent (QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton)
        return;
    const auto part = layout().partAt (e->position());
    if (part == MainVolume::Fader)
    {
        held = true;
        emit moved (layout().volumeAt (e->position().x()), false);
    }
    else if (part != MainVolume::None)
        emit muteSolo (part == MainVolume::Solo);
}

void MainVolumeBar::mouseMoveEvent (QMouseEvent* e)
{
    if (held)
        emit moved (layout().volumeAt (e->position().x()), false);
}

void MainVolumeBar::mouseReleaseEvent (QMouseEvent*)
{
    if (std::exchange (held, false))
        emit moved (st.audioVolume, true);
}

void MainVolumeBar::mouseDoubleClickEvent (QMouseEvent* e)
{
    const auto part = layout().partAt (e->position());
    if (part == MainVolume::Fader)
        emit moved (100, true);
    else if (part != MainVolume::None)               // le 2e clic compte comme un clic
        emit muteSolo (part == MainVolume::Solo);
}

void MainVolumeBar::wheelEvent (QWheelEvent* e)
{
    if (! wheelChangesValue (e))                     // Cmd + molette, comme les autres volumes
        return e->ignore();
    if (const int step = wheelSteps (e, wheelRest, 2, 4); step != 0)
        emit moved (std::clamp (st.audioVolume + step, 0, 127), true);
}
}
