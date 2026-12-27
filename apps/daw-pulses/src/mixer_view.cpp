// Fuzzy John DAW Pulses — mixeur. Licence : GPLv3.
#include "mixer_view.h"
#include "audio_main.h"

#include "session.h"

#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <QWheelEvent>

#include "wheel_steps.h"

#include <cmath>

using namespace session;

namespace {
// Niveau (0-1) -> hauteur (0-1) en decibels : -48 dB en bas, +3 dB en haut
double meterPos (float level)
{
    if (level <= 0.0001f)
        return 0;
    const double db = 20.0 * std::log10 (level);
    return std::clamp ((db + 48.0) / 51.0, 0.0, 1.0);
}
} // namespace

MixerView::MixerView (session::State& state, bool sounds, QWidget* parent) : QWidget (parent), soundsMode (sounds), st (state)
{
    setMinimumHeight (soundsMode ? 168 : 248);
    setMouseTracking (false);
    fall.setInterval (33);                                  // les barres retombent en douceur
    connect (&fall, &QTimer::timeout, this, [this]
    {
        // Retombee lente (~ 15 dB / s), comme un vrai vumetre ; la crete reste ~1 s puis retombe
        bool moving = false;
        for (size_t i = 0; i < shown.size(); ++i)
        {
            float& v = shown[i];
            v *= 0.94f;
            if (v < 0.0005f) v = 0;
            if (holdTicks[i] > 0)
                --holdTicks[i];
            else
                hold[i] *= 0.88f;
            if (hold[i] < 0.0005f) hold[i] = 0;
            moving |= v > 0 || hold[i] > 0;
        }
        update();
        if (! moving)
            fall.stop();
    });
}

void MixerView::setSoundLevels (const std::vector<float>& peaks)
{
    if (! soundsMode || peaks.size() < 256)
        return;
    const int g = st.group;
    if (g != shownGroup)                                    // autre groupe : on repart de zero
    {
        shown.fill (0);
        hold.fill (0);
        shownGroup = g;
    }
    std::array<float, 17> p {};
    for (size_t k = 0; k < 16; ++k)
        p[k] = peaks[(size_t) g * 16 + k];
    applyLevels (p.data(), p.size(), 0);
}

void MixerView::setLevels (const std::array<float, 17>& peaks)
{
    if (soundsMode)
        return;
    applyLevels (peaks.data(), peaks.size(), 0);
}

void MixerView::setBusLevels (const std::vector<float>& peaks)
{
    if (! soundsMode && peaks.size() >= (size_t) State::kBuses)
        applyLevels (peaks.data(), (size_t) State::kBuses, 17);
}

void MixerView::setAudioLevel (float peak)            // AV1
{
    if (! soundsMode)
        applyLevels (&peak, 1, 21);
}

QString MixerView::volumeWhat (int strip) const
{
    return isAudio (strip) ? tr ("Volume of the audio tracks") : tr ("Volume of the bus");
}

void MixerView::applyLevels (const float* peaks, size_t count, size_t first)
{
    for (size_t k = 0; k < count; ++k)
    {
        const size_t i = first + k;
        // Montee adoucie (pas de saut brutal a chaque message) ; descente : par la minuterie
        if (peaks[k] > shown[i])
            shown[i] += (peaks[k] - shown[i]) * 0.6f;
        if (peaks[k] >= hold[i])
        {
            hold[i] = peaks[k];
            holdTicks[i] = 30;                      // ~1 s (minuterie 33 ms)
        }
    }
    if (! fall.isActive())
        fall.start();
    update();
}

int MixerView::groupOf (int strip) const
{
    if (soundsMode)
        return strip;
    return strip >= 8 ? -1 : (st.group >= 8 ? 8 : 0) + strip;
}

std::atomic<int>& MixerView::volumeOf (int strip)
{
    if (soundsMode)
        return st.soundVolume[(size_t) (st.group * 16 + strip)];
    if (const int b = busOf (strip); b >= 0)                // BUS1
        return st.busVolume[(size_t) b];
    if (isAudio (strip))                                    // AV1
        return st.audioVolume;
    const int g = groupOf (strip);
    return g < 0 ? st.masterVolume : st.groupVolume[(size_t) g];
}

std::atomic<int>& MixerView::panOf (int strip)
{
    if (const int b = busOf (strip); b >= 0)                // BUS1
        return st.busPan[(size_t) b];
    return soundsMode ? st.soundPan[(size_t) (st.group * 16 + strip)] : st.groupPan[(size_t) groupOf (strip)];
}

std::atomic<bool>& MixerView::muteOf (int strip)
{
    if (const int b = busOf (strip); b >= 0)                // BUS1
        return st.busMute[(size_t) b];
    if (isAudio (strip))
        return st.audioMute;
    return soundsMode ? st.soundMute[(size_t) (st.group * 16 + strip)] : st.groupMute[(size_t) groupOf (strip)];
}

std::atomic<bool>& MixerView::soloOf (int strip)
{
    if (const int b = busOf (strip); b >= 0)                // BUS1
        return st.busSolo[(size_t) b];
    if (isAudio (strip))
        return st.audioSolo;
    return soundsMode ? st.soundSolo[(size_t) (st.group * 16 + strip)] : st.groupSolo[(size_t) groupOf (strip)];
}

double MixerView::stripLeft (int strip) const
{
    const double w = stripW();
    if (soundsMode || strip < 8)
        return strip * w;
    if (const int b = busOf (strip); b >= 0)                // BUS1 : entre les groupes et le master, un peu a part
        return (9.4 + b) * w;
    if (isAudio (strip))                                    // AV1
        return 8.2 * w;
    return (showBuses ? 13.8 : 9.6) * w;
}

QRectF MixerView::meterRect (int strip) const
{
    const double w = stripW();
    const double avail = height() - meterTop() - 62.0 - fxArea() - rackArea();
    return { stripLeft (strip) + w * 0.28, meterTop(), w * 0.44, std::max (40.0, std::min (avail, kMaxMeter)) };
}

// Le bandeau du rack se range juste sous les voies ; sur une fenetre courte il reste colle en bas.
double MixerView::bandTop() const
{
    return std::min (height() - bandHeight(), meterRect (0).bottom() + 70.0 + kOutRow + sendRow());
}

double MixerView::spare() const
{
    return std::max (0.0, height() - meterTop() - 62.0 - fxArea() - rackArea() - kMaxMeter);
}

int MixerView::chainOf (int strip) const
{
    if (soundsMode)                                      // V5g : une chaine d'effets par son
        return session::State::soundFxChain (st.group, strip + 1);
    if (const int b = busOf (strip); b >= 0)             // BUS1
        return State::busFxChain (b);
    const int g = groupOf (strip);
    return g < 0 ? session::State::kMasterFx : g;
}

// Vue Sounds : la ligne « FX 2 » sous la voie ; un clic ouvre le rack de ce son en bas
QRectF MixerView::fxLineRect (int strip) const
{
    const QRectF m = meterRect (strip);
    const double w = width() / 16.0;
    return { stripLeft (strip) + 3, m.bottom() + 46 + sendRow() + kOutRow, std::max (20.0, w - 6), 16.0 };
}

// E3 : sous le pan (au-dessus des effets)
QRectF MixerView::outRect (int strip) const
{
    if (! outText || isMaster (strip) || isAudio (strip))
        return {};
    const double w = stripW();
    return { stripLeft (strip) + 3, meterRect (strip).bottom() + (soundsMode ? 46 : 60) + sendRow(), std::max (20.0, w - 6), 16.0 };
}

QRectF MixerView::rackCloseRect() const
{
    const double bh = bandHeight();
    return { width() - 22.0, bandTop() + 7, 16.0, bh - 14 };
}

QRectF MixerView::fxRect (int strip, int slot) const
{
    if (soundsMode)
    {   // V5g : le rack du son ouvert, en bas sur toute la largeur (noms entiers)
        if (strip != fxOpenSound)
            return {};
        const double bh = bandHeight();
        const double x0 = 96, w = (width() - x0 - 28) / kFxRows;
        return { x0 + slot * w + 2, bandTop() + 7, w - 6, bh - 14 };
    }
    if (isAudio (strip))                                 // AV1
        return {};
    const double w = stripW(), step = fxStep();
    const double y = meterRect (strip).bottom() + 60 + sendRow() + kOutRow + slot * step;
    return { stripLeft (strip) + 3, y, std::max (20.0, w - 6), step - 2 };
}

QRectF MixerView::fxBypassRect (int strip, int slot) const
{
    const QRectF r = fxRect (strip, slot);
    return { r.right() - 14, r.top(), 14, r.height() };
}

bool MixerView::fxAt (const QPointF& p, int& strip, int& slot) const
{
    if (! fxName)
        return false;        // V5g : en vue Sounds, seul le son ouvert a ses cases (fxRect est vide ailleurs)
    for (int s = 0; s < total(); ++s)
        for (int k = 0; k < kFxRows; ++k)
            if (! fxRect (s, k).isEmpty() && fxRect (s, k).adjusted (0, -1, 0, 1).contains (p))
            {
                strip = s;
                slot = k;
                return true;
            }
    return false;
}

QRectF MixerView::buttonRect (int strip, int which) const
{
    const QRectF m = meterRect (strip);
    const double w = stripW();
    const double bw = std::min (22.0, (w - (soundsMode ? 14.0 : 6.0)) / 3.0), y = m.bottom() + 6;
    if (isMaster (strip))                                   // master : M (Mute general) et FX, centres
        return { m.center().x() + (which == 2 ? 1 : -1 - bw), y, bw, 18.0 };
    if (isAudio (strip))                                    // AV1 : M et S, centres
        return which == 2 ? QRectF() : QRectF (m.center().x() + (which == 1 ? 1 : -1 - bw), y, bw, 18.0);
    const double left = m.center().x() - (3 * bw + 4) / 2;
    return { left + which * (bw + 2), y, bw, 18.0 };
}

QRectF MixerView::panRect (int strip) const
{
    if (isAudio (strip))
        return {};
    const QRectF m = meterRect (strip);
    const double w = std::min (64.0, stripW() * (soundsMode ? 0.72 : showBuses ? 0.6 : 0.8));
    return { m.center().x() - w / 2, m.bottom() + 30, w, 12.0 };
}

void MixerView::setPanFromX (int strip, double x)
{
    if (isMaster (strip) || isAudio (strip))
        return;
    const QRectF r = panRect (strip);
    int v = std::clamp ((int) std::lround ((x - r.left()) / r.width() * 127.0), 0, 127);
    if (std::abs (v - 64) <= 5)                             // aimant : colle au centre
        v = 64;
    panOf (strip) = v;
    busOf (strip) >= 0 ? busDone ({}) : volumeChanged();    // BUS1
    update();
}

int MixerView::stripAt (double x) const
{
    for (int s = 0; s < total(); ++s)
    {
        const double more = stripW() * 9.4 / 30.0;
        const QRectF r = meterRect (s).adjusted (-more, 0, more, 0);
        if (x >= r.left() && x <= r.right())
            return s;
    }
    return -1;
}

void MixerView::setVolumeFromY (int strip, double y)
{
    const QRectF r = meterRect (strip);
    const int v = (int) std::lround ((r.bottom() - y) / r.height() * 127.0);
    volumeOf (strip) = std::clamp (v, 0, 127);
    undoable (strip) ? busDone ({}) : volumeChanged();    // BUS1
    update();
}

// ------------------------------------------------------------ BUS1 : bus d'effets et envois

void MixerView::setShowBuses (bool on)
{
    if (on == showBuses)
        return;
    showBuses = on;
    dragging = sendStrip = fxPressStrip = -1;
    setMinimumHeight (minimumSizeHint().height());
    updateGeometry();
    update();
    emit showBusesChanged (on);
}

QRectF MixerView::sendRect (int strip, int bus) const
{
    if (! showBuses || strip < 0 || strip >= (soundsMode ? 16 : 8))
        return {};
    const double w = std::max (20.0, stripW() - 6) / State::kBuses;
    return { stripLeft (strip) + 3 + bus * w, meterRect (strip).bottom() + (soundsMode ? 45 : 52), w - 1, 32.0 };   // BUS1a : deux fois plus hautes
}

bool MixerView::sendAt (const QPointF& p, int& strip, int& bus) const
{
    for (int s = 0; s < (soundsMode ? 16 : 8); ++s)
        for (int b = 0; b < State::kBuses; ++b)
            if (sendRect (s, b).adjusted (0, -1, 1, 1).contains (p))
            {
                strip = s;
                bus = b;
                return true;
            }
    return false;
}

QRectF MixerView::busesRect() const
{
    if (soundsMode)
        return {};
    const QRectF m = meterRect (8);
    const double w = std::min (58.0, stripW() - 6);
    return { m.center().x() - w / 2, m.bottom() + 30, w, 18.0 };
}

void MixerView::setSend (int strip, int bus, int level)
{
    sendOf (strip, bus) = std::clamp (level, 0, 127);
    emit busChanged ({});
    update();
}

QString MixerView::sendWhat (int strip) const
{
    return soundsMode ? tr ("Send of sound %1-%2").arg (groupName (st.group)).arg (strip + 1, 2, 10, QChar ('0'))
                      : tr ("Send of group %1").arg (groupName (groupOf (strip)));
}

bool MixerView::event (QEvent* e)
{
    if (e->type() == QEvent::ToolTip && (! soundsMode || showBuses))
    {
        auto* h = static_cast<QHelpEvent*> (e);
        int s = -1, b = -1;
        QString tip;
        const auto db = [] (int v) { return v <= 0 ? QString ("off") : QString ("%1 (%2%3 dB)").arg (v).arg (v > 100 ? "+" : "").arg (20.0 * std::log10 (v / 100.0), 0, 'f', 1); };
        if (sendAt (h->pos(), s, b))
            tip = tr ("%1 to %2: %3<br>Drag up: more effect. Double-click: off").arg (sendWhat (s), busText (b).toHtmlEscaped(), db (sendOf (s, b)))
                + (soundsMode ? tr ("<br>Added to the send of group %1").arg (groupName (st.group)) : QString());
        else if (soundsMode)
            tip.clear();
        else if (buttonRect (8, 0).contains (h->pos()))
            tip = tr ("Mute everything (same as MUTE, at the top): no sound on any output, playback goes on");
        else if (busesRect().contains (h->pos()))
            tip = tr ("Show or hide the 4 effect buses, and what each group sends to them (they keep playing)");
        else if (const int at = stripAt (h->pos().x()); busOf (at) >= 0 && h->pos().y() < 20)
            tip = tr ("Effect bus %1. Double-click: name it (Reverb, Delay...)").arg (busOf (at) + 1);
        else if (isAudio (at))
            tip = h->pos().y() > meterRect (at).bottom() + 28 ? QString() : tr ("All the audio tracks together (Multi Audio and Songs): volume %1<br>S: only the audio tracks, and the groups that are solo").arg (db (st.audioVolume));
        tip.isEmpty() ? QToolTip::hideText() : QToolTip::showText (h->globalPos(), tip, this);
        return true;
    }
    return QWidget::event (e);
}

void MixerView::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing);
    QFont f = font();
    f.setPixelSize (11);
    g.setFont (f);
    // V5g, vue Sounds : le bandeau du bas porte le rack du son ouvert (noms entiers)
    if (soundsMode && fxName)
    {
        const QRectF band (0, bandTop(), (double) width(), bandHeight());
        g.setPen (Qt::NoPen);
        g.setBrush (QColor (16, 16, 20));
        g.drawRect (band);
        g.setPen (QColor (44, 44, 52));
        g.drawLine (band.topLeft(), band.topRight());
        QFont small = f;
        small.setPixelSize (10);
        g.setFont (small);
        if (fxOpenSound < 0)
        {
            g.setPen (QColor (95, 95, 105));
            g.drawText (band, Qt::AlignCenter, tr ("Click the FX line of a sound to open its effects"));
        }
        else
        {
            g.setPen (QColor (Qt::white));
            g.drawText (QRectF (8, bandTop() + 7, 86, bandHeight() - 14), Qt::AlignVCenter | Qt::AlignLeft,
                        QString ("%1-%2  FX").arg (groupName (st.group)).arg (fxOpenSound + 1, 2, 10, QChar ('0')));
            const QRectF c = rackCloseRect();        // croix de fermeture
            g.setPen (QPen (QColor (130, 130, 140), 1.5));
            g.drawLine (QPointF (c.left() + 4, c.top() + 6), QPointF (c.right() - 4, c.bottom() - 6));
            g.drawLine (QPointF (c.right() - 4, c.top() + 6), QPointF (c.left() + 4, c.bottom() - 6));
        }
        g.setFont (f);
    }
    for (int s = 0; s < total(); ++s)
    {
        const int grp = groupOf (s), bus = busOf (s);
        const bool own = grp >= 0 || bus >= 0;              // BUS1 : tout sauf le master (AV1 : et sauf AUDIO)
        const bool tracks = isAudio (s);                    // AV1 : toutes les pistes audio
        // Sounds : son s + 1 du groupe choisi (muet si coupe, hors solo, ou groupe coupe)
        const bool silent = soundsMode ? ! st.audible (st.group, s + 1) || st.anyBusSolo() : bus >= 0 ? ! st.busAudible (bus) : grp >= 0 && (! st.groupAudible (grp) || st.anyBusSolo());
        const QColor color = tracks ? (st.audioAudible() ? audio::kMainColor : QColor (90, 90, 98)) : ! own ? kAccent : silent ? QColor (90, 90, 98) : bus >= 0 ? session::busColor (bus) : groupColor (soundsMode ? st.group.load() : grp);
        const QRectF r = meterRect (s);
        // Nom au-dessus, centre
        const double nameW = soundsMode ? width() / 16.0 - 4 : std::min (showBuses ? 88.0 : 68.0, stripW() - 4);
        if (soundsMode)
        {
            const QString name = soundName ? soundName (s + 1) : QString::number (s + 1);
            g.setPen (s + 1 == st.sound ? QColor (Qt::white) : color);
            g.drawText (QRectF (r.center().x() - nameW / 2, 2, nameW, 16), Qt::AlignCenter,
                        g.fontMetrics().elidedText (QString ("%1 %2").arg (s + 1).arg (name), Qt::ElideRight, (int) nameW));
            // V5g : l'instrument charge sur la voie (plugin, instrument, sample)
            if (soundSource)
            {
                QFont small = f;
                small.setPixelSize (10);
                g.setFont (small);
                g.setPen (QColor (120, 120, 130));
                g.drawText (QRectF (r.center().x() - nameW / 2, 18, nameW, 14), Qt::AlignCenter,
                            g.fontMetrics().elidedText (soundSource (s + 1), Qt::ElideRight, (int) nameW));
                g.setFont (f);
            }
        }
        else
        {
            g.setPen (grp >= 0 && grp == st.group ? QColor (Qt::white) : color);
            g.drawText (QRectF (r.center().x() - nameW / 2, 2, nameW, 16), Qt::AlignCenter,
                        g.fontMetrics().elidedText (bus >= 0 ? busText (bus) : tracks ? QString ("AUDIO") : grp < 0 ? QString ("MASTER") : session::groupTitle (st, grp), Qt::ElideRight, (int) nameW));
        }
        // Fond du vumetre
        g.setPen (QColor (40, 40, 48));
        g.setBrush (QColor (14, 14, 18));
        g.drawRoundedRect (r, 3, 3);
        // Niveau (couleur du groupe ; orange puis rouge pres du maximum)
        const double pos = meterPos (shown[(size_t) levelOf (s)]);
        if (pos > 0)
        {
            QRectF bar (r.left() + 2, r.bottom() - 2 - (r.height() - 4) * pos, r.width() - 4, (r.height() - 4) * pos);
            QLinearGradient grad (r.bottomLeft(), r.topLeft());
            grad.setColorAt (0.0, color.darker (130));
            grad.setColorAt (0.78, color);
            grad.setColorAt (0.9, QColor (250, 150, 30));
            grad.setColorAt (1.0, QColor (240, 40, 40));
            g.setPen (Qt::NoPen);
            g.setBrush (grad);
            g.drawRect (bar);
        }
        // Trait de crete
        const double hp = meterPos (hold[(size_t) levelOf (s)]);
        if (hp > 0)
        {
            const double hy = r.bottom() - 2 - (r.height() - 4) * hp;
            g.setPen (QPen (hp > 0.9 ? QColor (240, 60, 50) : QColor (235, 235, 240), 2));
            g.drawLine (QPointF (r.left() + 2, hy), QPointF (r.right() - 2, hy));
        }
        // Graduations 25, 50, 75, 100 (100 = niveau normal)
        g.setPen (QColor (95, 95, 105));
        for (const int mark : { 25, 50, 75, 100 })
        {
            const double my = r.bottom() - r.height() * mark / 127.0;
            g.drawLine (QPointF (r.left() - 4, my), QPointF (r.left() - 1, my));
            g.drawLine (QPointF (r.right() + 1, my), QPointF (r.right() + 4, my));
            if (r.left() - 26 > stripLeft (s) - 2)
                g.drawText (QRectF (r.left() - 28, my - 7, 22, 14), Qt::AlignRight | Qt::AlignVCenter, QString::number (mark));
        }
        // Volume : le petit trait blanc. Sa valeur s'affiche pendant qu'on le deplace (V5g :
        // la ligne de chiffres sous les voies a disparu, elle prenait de la place pour rien).
        const int vol = volumeOf (s);
        const double vy = r.bottom() - r.height() * vol / 127.0;
        g.setPen (QPen (Qt::white, 2));
        g.drawLine (QPointF (r.left() - 5, vy), QPointF (r.right() + 5, vy));
        if (dragging == s && ! panDrag)
        {
            const QRectF box (r.center().x() - 20, std::max (2.0, vy - 18), 40, 15);
            g.setPen (Qt::NoPen);
            g.setBrush (QColor (0, 0, 0, 190));
            g.drawRoundedRect (box, 3, 3);
            g.setPen (QColor (245, 245, 250));
            g.drawText (box, Qt::AlignCenter, QString::number (vol));
        }
        // Boutons M (mute) et S (solo) des groupes
        if (own || tracks)
            for (const bool solo : { false, true })
            {
                const QRectF b = buttonRect (s, solo ? 1 : 0);
                const bool on = solo ? soloOf (s).load() : muteOf (s).load();
                g.setPen (QColor (60, 60, 70));
                // Mute : bleu fonce (choix du 02/12) ; Solo : jaune
                g.setBrush (on ? (solo ? QColor (232, 192, 64) : QColor (42, 76, 140)) : QColor (22, 22, 27));
                g.drawRoundedRect (b, 3, 3);
                g.setPen (on ? (solo ? QColor (15, 15, 15) : QColor (232, 238, 248)) : QColor (150, 150, 158));
                g.drawText (b, Qt::AlignCenter, solo ? "S" : "M");
            }
        if (isMaster (s))                                    // Mute general
        {
            const QRectF b = buttonRect (s, 0);
            const bool on = st.allMute;
            g.setPen (on ? QColor (255, 112, 112) : QColor (60, 60, 70));
            g.setBrush (on ? QColor (224, 48, 48) : QColor (22, 22, 27));
            g.drawRoundedRect (b, 3, 3);
            g.setPen (on ? QColor (255, 255, 255) : QColor (150, 150, 158));
            g.drawText (b, Qt::AlignCenter, "M");
        }
        // Bouton FX (V5d) : toute la chaine court-circuitee. Eteint et pale si la voie n'a aucun
        // effet. Rouge quand les effets sont coupes, comme le M d'un groupe muet.
        if (fxName && ! tracks && (own || ! soundsMode))
        {
            const int chain = chainOf (s);
            bool any = false;
            for (int k = 0; k < kFxRows; ++k)
                any |= ! fxName (chain, k).isEmpty();
            const bool off = st.fxChainOff[(size_t) chain];
            const QRectF b = buttonRect (s, 2);
            g.setPen (QColor (60, 60, 70));
            g.setBrush (any && off ? QColor (208, 72, 72) : QColor (22, 22, 27));
            g.drawRoundedRect (b, 3, 3);
            QFont small = f;
            small.setPixelSize (10);
            g.setFont (small);
            g.setPen (! any ? QColor (70, 70, 78) : off ? QColor (15, 15, 15) : QColor (150, 150, 158));
            g.drawText (b, Qt::AlignCenter, "FX");
            g.setFont (f);
        }
        // Pan du groupe : barre gauche / droite, curseur au centre = 64
        if (own)
        {
            const QRectF pr = panRect (s);
            const int pan = panOf (s);
            g.setPen (QColor (60, 60, 70));
            g.setBrush (QColor (22, 22, 27));
            g.drawRoundedRect (pr, 3, 3);
            const double cx = pr.center().x(), px = pr.left() + pr.width() * pan / 127.0;
            g.setPen (Qt::NoPen);
            g.setBrush (color.darker (120));
            g.drawRect (QRectF (std::min (cx, px), pr.top() + 2, std::abs (px - cx), pr.height() - 4));
            g.setPen (QColor (80, 80, 90));
            g.drawLine (QPointF (cx, pr.top() + 1), QPointF (cx, pr.bottom() - 1));
            g.setPen (QPen (Qt::white, 2));
            g.drawLine (QPointF (px, pr.top() - 2), QPointF (px, pr.bottom() + 2));
            if (! soundsMode && stripW() > pr.width() + 26)   // 16 voies : pas la place pour L et R
            {
                g.setPen (QColor (120, 120, 130));
                g.drawText (QRectF (pr.left() - 12, pr.top() - 2, 10, 16), Qt::AlignCenter, "L");
                g.drawText (QRectF (pr.right() + 2, pr.top() - 2, 10, 16), Qt::AlignCenter, "R");
            }
            if (panDrag && dragging == s)                    // valeur pendant qu'on tire : C, L 20, R 35
            {
                g.setPen (QColor (245, 201, 160));
                g.drawText (QRectF (pr.center().x() - 30, pr.bottom() + 1, 60, 14), Qt::AlignCenter,
                            pan == 64 ? QString ("C") : pan < 64 ? QString ("L %1").arg (64 - pan) : QString ("R %1").arg (pan - 64));
            }
        }
        if (isMaster (s))                                    // BUS1 : montrer / cacher les bus
        {
            const QRectF b = busesRect();
            QFont small = f;
            small.setPixelSize (10);
            g.setFont (small);
            g.setPen (QColor (60, 60, 70));
            g.setBrush (showBuses ? QColor (34, 66, 88) : QColor (22, 22, 27));
            g.drawRoundedRect (b, 3, 3);
            g.setPen (showBuses ? QColor (190, 225, 245) : QColor (150, 150, 158));
            g.drawText (b, Qt::AlignCenter, g.fontMetrics().elidedText (tr ("Buses"), Qt::ElideRight, (int) b.width() - 2));
            g.setFont (f);
        }
        for (int k = 0; k < State::kBuses; ++k)              // BUS1 : ce que le groupe envoie a chaque bus
            if (const QRectF c = sendRect (s, k); ! c.isEmpty())
            {
                const int level = sendOf (s, k);
                const bool heard = st.busAudible (k) && ! st.busClosed (k) && ! silent;
                g.setPen (QColor (52, 52, 62));
                g.setBrush (QColor (18, 18, 22));
                g.drawRoundedRect (c, 2, 2);
                if (level > 0)
                {
                    const double h = std::max (2.0, (c.height() - 2) * level / 127.0);
                    g.fillRect (QRectF (c.left() + 1, c.bottom() - 1 - h, c.width() - 2, h), heard ? session::busColor (k).darker (k < 2 ? 185 : 135) : QColor (70, 78, 86));
                }
                QFont small = f;                             // BUS1a : le numero du bus en haut, ce qu'il recoit en bas
                small.setPixelSize (12);
                small.setBold (level > 0);
                g.setFont (small);
                g.setPen (level > 0 ? QColor (240, 246, 250) : session::busColor (k).darker (k < 2 ? 180 : 130));
                const bool value = level > 0 && c.width() >= 15;
                g.drawText (value ? QRectF (c.left(), c.top() + 1, c.width(), 15) : c, Qt::AlignCenter, QString::number (k + 1));
                if (value)
                {
                    small.setPixelSize (c.width() >= 20 ? 11 : 9);
                    small.setBold (false);
                    g.setFont (small);
                    g.drawText (QRectF (c.left() - 1, c.top() + 16, c.width() + 2, 14), Qt::AlignCenter, QString::number (level));
                }
                g.setFont (f);
                if (s == sendStrip && k == sendBus)          // pendant qu'on tire : le bus et la valeur
                {
                    const QString text = QString ("%1: %2").arg (busText (k)).arg (level);
                    const double w = g.fontMetrics().horizontalAdvance (text) + 10;
                    const QRectF box (std::clamp (c.center().x() - w / 2, 1.0, std::max (1.0, width() - w - 1)), c.top() - 18, w, 16);
                    g.setPen (Qt::NoPen);
                    g.setBrush (QColor (0, 0, 0, 220));
                    g.drawRoundedRect (box, 3, 3);
                    g.setPen (QColor (190, 225, 245));
                    g.drawText (box, Qt::AlignCenter, text);
                }
            }
        if (const QRectF o = outRect (s); ! o.isEmpty())     // E3 : sortie de la voie ; en orange : pas le Main
        {
            const auto [text, kind] = outText (s);
            QFont small = f;
            small.setPixelSize (10);
            g.setFont (small);
            g.setPen (kind == 1 ? QColor (252, 140, 40) : QColor (52, 52, 62));
            g.setBrush (kind ? QColor (30, 30, 38) : QColor (18, 18, 22));
            g.drawRoundedRect (o, 3, 3);
            g.setPen (kind == 1 ? QColor (252, 140, 40) : kind == 2 ? QColor (150, 100, 60) : QColor (110, 110, 122));
            g.drawText (o, Qt::AlignCenter, g.fontMetrics().elidedText (text, Qt::ElideRight, (int) o.width() - 4));
            g.setFont (f);
        }
        // V5g, vue Sounds : une ligne « FX 2 » par son ; un clic ouvre son rack en bas
        if (soundsMode && fxName)
        {
            const int chain = chainOf (s);
            int count = 0;
            for (int k = 0; k < kFxRows; ++k)
                count += fxName (chain, k).isEmpty() ? 0 : 1;
            const QRectF lr = fxLineRect (s);
            const bool open = s == fxOpenSound;
            QFont small = f;
            small.setPixelSize (10);
            g.setFont (small);
            g.setPen (open ? QColor (Qt::white) : QColor (52, 52, 62));
            g.setBrush (count > 0 ? QColor (30, 30, 38) : QColor (18, 18, 22));
            g.drawRoundedRect (lr, 3, 3);
            g.setPen (count > 0 ? (st.fxChainOff[(size_t) chain] ? QColor (210, 120, 110) : color)
                                : QColor (80, 80, 90));
            g.drawText (lr, Qt::AlignCenter, count > 0 ? QString ("FX %1").arg (count) : QString ("FX"));
            g.setFont (f);
        }
        // Effets en insert (V5b) : 4 cases ; vide = « + FX », sinon le nom et le bouton bypass
        if (fxName)
        {
            QFont small = f;
            small.setPixelSize (10);
            g.setFont (small);
            const int chain = chainOf (s);
            for (int k = 0; k < kFxRows; ++k)
            {
                const QRectF fr = fxRect (s, k);
                if (fr.isEmpty())
                    continue;                            // vue Sounds : seul le son ouvert a son rack
                if (fxDragging && s == fxPressStrip && k == fxDropSlot && k != fxPressSlot)
                {   // place d'arrivee pendant le glisser
                    g.setPen (QPen (color, 2));
                    g.setBrush (Qt::NoBrush);
                    g.drawRoundedRect (fr.adjusted (-2, -2, 2, 2), 4, 4);
                }
                const QString name = fxName (chain, k);
                // chaine entiere coupee (bouton FX) : les cases s'eteignent comme un bypass
                const bool bypassed = ! name.isEmpty()
                                   && (st.fxBypass[(size_t) chain][(size_t) k] || st.fxChainOff[(size_t) chain]);
                const bool lifted = fxDragging && s == fxPressStrip && k == fxPressSlot;
                g.setPen (QColor (52, 52, 62));
                g.setBrush (lifted ? QColor (44, 44, 54) : name.isEmpty() ? QColor (18, 18, 22) : QColor (30, 30, 38));
                g.drawRoundedRect (fr, 3, 3);
                if (name.isEmpty())
                {   // case vide : « + FX » assez clair pour qu'on voie qu'elle est cliquable
                    g.setPen (QColor (125, 125, 138));
                    g.drawText (fr, Qt::AlignCenter, "+ FX");
                    continue;
                }
                const QRectF br = fxBypassRect (s, k);
                g.setPen (Qt::NoPen);                        // bouton : allume = l'effet travaille
                g.setBrush (bypassed ? QColor (60, 60, 68) : color);
                g.drawEllipse (br.center(), 4.0, 4.0);
                g.setPen (bypassed ? QColor (110, 110, 118) : QColor (225, 225, 232));
                const QRectF tr = fr.adjusted (4, 0, -16, 0);
                g.drawText (tr, Qt::AlignVCenter | Qt::AlignLeft, g.fontMetrics().elidedText (name, Qt::ElideRight, (int) tr.width()));
            }
            g.setFont (f);
        }
    }
}

void MixerView::mousePressEvent (QMouseEvent* e)
{
    int fxStrip = -1, fxSlot = -1;
    if (fxAt (e->position(), fxStrip, fxSlot))           // effets (V5b)
    {
        const int chain = chainOf (fxStrip);
        const bool loaded = ! fxName (chain, fxSlot).isEmpty();
        if (e->button() == Qt::RightButton)
            emit fxMenuRequested (chain, fxSlot, e->globalPosition().toPoint());
        else if (loaded && fxBypassRect (fxStrip, fxSlot).adjusted (-3, -1, 1, 1).contains (e->position()))
            emit fxBypassClicked (chain, fxSlot);
        else
        {   // V5d : le clic agit au relachement — en bougeant, l'effet se deplace dans sa voie
            fxPressStrip = fxStrip;
            fxPressSlot = fxSlot;
            fxDropSlot = fxSlot;
            fxDragging = false;
            fxPressPos = e->position();
        }
        return;
    }
    if (soundsMode && fxName && fxOpenSound >= 0 && rackCloseRect().adjusted (-4, -4, 4, 4).contains (e->position()))
    {
        fxOpenSound = -1;                                // V5g : fermer le rack du son
        update();
        return;
    }
    if (busesRect().contains (e->position()) && e->button() == Qt::LeftButton)   // BUS1
    {
        setShowBuses (! showBuses);
        return;
    }
    if (int s = -1, b = -1; sendAt (e->position(), s, b))
    {
        if (e->button() == Qt::LeftButton)
        {
            emit busStarting();
            sendStrip = s;
            sendBus = b;
            sendFrom = sendOf (s, b);
            sendY = e->position().y();
            update();
        }
        return;
    }
    if (const int b = busOf (stripAt (e->position().x())); b >= 0 && e->position().y() < 20)   // son nom
    {
        if (e->button() == Qt::RightButton)
            emit busNameClicked (b);
        return;
    }
    for (int strip = 0; strip < total(); ++strip)        // E3 : ligne OUT
        if (outRect (strip).contains (e->position()))
        {
            emit outClicked (strip, mapToGlobal (outRect (strip).bottomLeft().toPoint()));
            return;
        }
    if (soundsMode && e->position().y() < 34 && soundClicked)   // nom du son : il passe au clavier
    {
        const int s = (int) (e->position().x() / (width() / 16.0));
        if (s >= 0 && s < 16)
            soundClicked (s + 1);
        return;
    }
    if (! soundsMode && buttonRect (8, 0).contains (e->position()))   // Mute general
    {
        if (e->button() == Qt::LeftButton)
            emit allMuteClicked();
        return;
    }
    for (int strip = 0; strip < total(); ++strip)        // M / S : couper, solo
        for (const bool solo : { false, true })
            if (! isMaster (strip) && buttonRect (strip, solo ? 1 : 0).contains (e->position()))
            {
                auto& flag = solo ? soloOf (strip) : muteOf (strip);
                flag = ! flag;
                emit muteSoloChanged();
                update();
                return;
            }
    if (soundsMode && fxName)                            // V5g : ligne « FX 2 » d'un son
        for (int strip = 0; strip < total(); ++strip)
            if (fxLineRect (strip).contains (e->position()))
            {
                fxOpenSound = fxOpenSound == strip ? -1 : strip;
                update();
                return;
            }
    if (fxName)                                          // bouton FX de la voie (V5d)
        for (int strip = 0; strip < total(); ++strip)
            if (buttonRect (strip, 2).contains (e->position()))
            {
                const int chain = chainOf (strip);
                bool any = false;
                for (int k = 0; k < kFxRows; ++k)
                    any |= ! fxName (chain, k).isEmpty();
                if (any)
                    emit fxChainToggled (chain);
                return;
            }
    for (int strip = 0; strip < total(); ++strip)        // pan : barre gauche / droite
        if (! isMaster (strip) && ! isAudio (strip) && panRect (strip).adjusted (-4, -4, 4, 4).contains (e->position()))
        {
            if (e->modifiers() & Qt::AltModifier)            // Option + clic : au centre
            {
                if (busOf (strip) >= 0)
                    emit busStarting();
                panOf (strip) = 64;
                busOf (strip) >= 0 ? busDone (tr ("Pan of the bus")) : volumeChanged();
                update();
                return;
            }
            if (busOf (strip) >= 0)                          // BUS1
                emit busStarting();
            dragging = strip;
            panDrag = true;
            setPanFromX (strip, e->position().x());
            return;
        }
    panDrag = false;
    dragging = stripAt (e->position().x());
    if (dragging >= 0 && e->position().y() <= meterRect (dragging).bottom() + 4)
    {
        if (undoable (dragging))                             // BUS1
            emit busStarting();
        setVolumeFromY (dragging, e->position().y());
    }
    else
        dragging = -1;
}

void MixerView::mouseMoveEvent (QMouseEvent* e)
{
    if (sendStrip >= 0)                                  // BUS1 : 1 point = 1 cran
    {
        setSend (sendStrip, sendBus, sendFrom + (int) std::lround (sendY - e->position().y()));
        return;
    }
    if (fxPressStrip >= 0)                               // glisser un effet (V5d)
    {
        if (! fxDragging && (e->position() - fxPressPos).manhattanLength() > 4
            && ! fxName (chainOf (fxPressStrip), fxPressSlot).isEmpty())
            fxDragging = true;
        if (fxDragging)
        {
            int strip = -1, slot = -1;                   // seulement dans la meme voie
            fxDropSlot = fxAt (e->position(), strip, slot) && strip == fxPressStrip ? slot : fxPressSlot;
            update();
        }
        return;
    }
    if (dragging >= 0)
        panDrag ? setPanFromX (dragging, e->position().x()) : setVolumeFromY (dragging, e->position().y());
}

void MixerView::mouseDoubleClickEvent (QMouseEvent* e)
{
    int fxStrip = -1, fxSlot = -1;
    if (fxAt (e->position(), fxStrip, fxSlot))           // effets : pas de volume a 100
        return;
    if (int s = -1, b = -1; sendAt (e->position(), s, b))   // BUS1 : plus d'envoi
    {
        emit busStarting();
        sendStrip = -1;
        setSend (s, b, 0);
        busDone (sendWhat (s));
        return;
    }
    if (! soundsMode && buttonRect (8, 0).contains (e->position()))   // Mute general : le 2e clic compte aussi
    {
        emit allMuteClicked();
        return;
    }
    if (busesRect().contains (e->position()))            // le 2e clic compte comme un clic
    {
        setShowBuses (! showBuses);
        return;
    }
    if (const int b = busOf (stripAt (e->position().x())); b >= 0 && e->position().y() < 20)
    {
        emit busNameClicked (b);
        return;
    }
    for (int strip = 0; strip < total(); ++strip)        // E3
        if (outRect (strip).contains (e->position()))
            return;
    for (int strip = 0; strip < total(); ++strip)        // pan : double-clic = centre
        if (! isMaster (strip) && ! isAudio (strip) && panRect (strip).adjusted (-4, -4, 4, 4).contains (e->position()))
        {
            if (busOf (strip) >= 0)
                emit busStarting();
            panOf (strip) = 64;
            busOf (strip) >= 0 ? busDone (tr ("Pan of the bus")) : volumeChanged();
            update();
            return;
        }
    const int s = stripAt (e->position().x());
    if (s >= 0)
    {
        if (undoable (s))
            emit busStarting();
        volumeOf (s) = 100;                                 // niveau normal
        undoable (s) ? busDone (volumeWhat (s)) : volumeChanged();
        update();
    }
}

void MixerView::wheelEvent (QWheelEvent* e)
{
    // RC4b2 : seulement avec Cmd (Ctrl), comme les pistes de Multi Audio : un doigt qui glisse sur la souris ou
    // le touchpad ne change plus un volume. Sans Cmd : le panneau defile, s'il depasse
    if (! wheelChangesValue (e))
    {
        e->ignore();
        return;
    }
    if (int s = -1, b = -1; sendAt (e->position(), s, b))   // BUS1 : Cmd + molette sur un envoi
    {
        const int at = 100 + s * State::kBuses + b;
        if (at != wheelStrip)
            wheelRest = 0;
        wheelStrip = at;
        if (const int step = wheelSteps (e, wheelRest, 2, 4); step != 0)
        {
            emit busStarting();
            setSend (s, b, sendOf (s, b) + step);
            busDone (sendWhat (s));
        }
        return;
    }
    if (e->position().y() > meterRect (0).bottom() + (soundsMode ? 44 : 56))   // boutons, pan, effets
        return;
    const int s = stripAt (e->position().x());
    if (s < 0)
        return;
    if (s != wheelStrip)                                 // une autre voie : on repart de zero
        wheelRest = 0;
    wheelStrip = s;
    const int step = wheelSteps (e, wheelRest, 2, 4);
    if (step == 0)
        return;
    if (undoable (s))
        emit busStarting();
    volumeOf (s) = std::clamp (volumeOf (s) + step, 0, 127);
    undoable (s) ? busDone (volumeWhat (s)) : volumeChanged();
    update();
}

void MixerView::mouseReleaseEvent (QMouseEvent*)
{
    if (fxPressStrip >= 0)                               // effets (V5d) : clic ou deplacement
    {
        const int chain = chainOf (fxPressStrip), from = fxPressSlot, to = fxDropSlot;
        const bool moved = fxDragging;
        fxPressStrip = fxPressSlot = fxDropSlot = -1;
        fxDragging = false;
        if (! moved)
            emit fxClicked (chain, from);
        else if (to >= 0 && to != from)
            emit fxMoved (chain, from, to);
        update();
        return;
    }
    if (sendStrip >= 0)                                  // BUS1
        busDone (sendWhat (sendStrip));
    else if (undoable (dragging))
        busDone (panDrag ? tr ("Pan of the bus") : volumeWhat (dragging));
    sendStrip = sendBus = -1;
    dragging = -1;
    panDrag = false;
    update();
}
