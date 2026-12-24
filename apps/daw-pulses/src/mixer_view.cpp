// Fuzzy John DAW Pulses — mixeur. Licence : GPLv3.
#include "mixer_view.h"

#include "session.h"

#include <QMouseEvent>
#include <QPainter>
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
        for (size_t i = 0; i < 17; ++i)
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
    applyLevels (p);
}

void MixerView::setLevels (const std::array<float, 17>& peaks)
{
    if (soundsMode)
        return;
    applyLevels (peaks);
}

void MixerView::applyLevels (const std::array<float, 17>& peaks)
{
    for (size_t i = 0; i < 17; ++i)
    {
        // Montee adoucie (pas de saut brutal a chaque message) ; descente : par la minuterie
        if (peaks[i] > shown[i])
            shown[i] += (peaks[i] - shown[i]) * 0.6f;
        if (peaks[i] >= hold[i])
        {
            hold[i] = peaks[i];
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
    const int g = groupOf (strip);
    return g < 0 ? st.masterVolume : st.groupVolume[(size_t) g];
}

std::atomic<int>& MixerView::panOf (int strip)
{
    return soundsMode ? st.soundPan[(size_t) (st.group * 16 + strip)] : st.groupPan[(size_t) groupOf (strip)];
}

std::atomic<bool>& MixerView::muteOf (int strip)
{
    return soundsMode ? st.soundMute[(size_t) (st.group * 16 + strip)] : st.groupMute[(size_t) groupOf (strip)];
}

std::atomic<bool>& MixerView::soloOf (int strip)
{
    return soundsMode ? st.soundSolo[(size_t) (st.group * 16 + strip)] : st.groupSolo[(size_t) groupOf (strip)];
}

double MixerView::stripLeft (int strip) const
{
    if (soundsMode)
        return strip * width() / 16.0;
    const double w = width() / 9.4;                         // 8 voies + master un peu a part
    return strip < 8 ? strip * w : 8.4 * w;
}

QRectF MixerView::meterRect (int strip) const
{
    const double w = soundsMode ? width() / 16.0 : width() / 9.4;
    const double avail = height() - meterTop() - 62.0 - fxArea() - rackArea();
    return { stripLeft (strip) + w * 0.28, meterTop(), w * 0.44, std::max (40.0, std::min (avail, kMaxMeter)) };
}

// Le bandeau du rack se range juste sous les voies ; sur une fenetre courte il reste colle en bas.
double MixerView::bandTop() const
{
    return std::min (height() - bandHeight(), meterRect (0).bottom() + 70.0 + kOutRow);
}

double MixerView::spare() const
{
    return std::max (0.0, height() - meterTop() - 62.0 - fxArea() - rackArea() - kMaxMeter);
}

int MixerView::chainOf (int strip) const
{
    if (soundsMode)                                      // V5g : une chaine d'effets par son
        return session::State::soundFxChain (st.group, strip + 1);
    const int g = groupOf (strip);
    return g < 0 ? session::State::kMasterFx : g;
}

// Vue Sounds : la ligne « FX 2 » sous la voie ; un clic ouvre le rack de ce son en bas
QRectF MixerView::fxLineRect (int strip) const
{
    const QRectF m = meterRect (strip);
    const double w = width() / 16.0;
    return { stripLeft (strip) + 3, m.bottom() + 46 + kOutRow, std::max (20.0, w - 6), 16.0 };
}

// E3 : sous le pan (au-dessus des effets)
QRectF MixerView::outRect (int strip) const
{
    if (! outText || groupOf (strip) < 0)
        return {};
    const double w = soundsMode ? width() / 16.0 : width() / 9.4;
    return { stripLeft (strip) + 3, meterRect (strip).bottom() + (soundsMode ? 46 : 60), std::max (20.0, w - 6), 16.0 };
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
    const double w = width() / 9.4, step = fxStep();
    const double y = meterRect (strip).bottom() + 60 + kOutRow + slot * step;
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
    const double w = soundsMode ? width() / 16.0 : width() / 9.4;
    const double bw = std::min (22.0, (w - (soundsMode ? 14.0 : 6.0)) / 3.0), y = m.bottom() + 6;
    if (groupOf (strip) < 0)                                // master : le bouton FX seul, centre
        return { m.center().x() - bw / 2, y, bw, 18.0 };
    const double left = m.center().x() - (3 * bw + 4) / 2;
    return { left + which * (bw + 2), y, bw, 18.0 };
}

QRectF MixerView::panRect (int strip) const
{
    const QRectF m = meterRect (strip);
    const double w = std::min (64.0, (soundsMode ? width() / 16.0 : width() / 9.4) * (soundsMode ? 0.72 : 0.8));
    return { m.center().x() - w / 2, m.bottom() + 30, w, 12.0 };
}

void MixerView::setPanFromX (int strip, double x)
{
    const int g = groupOf (strip);
    if (g < 0)
        return;
    const QRectF r = panRect (strip);
    int v = std::clamp ((int) std::lround ((x - r.left()) / r.width() * 127.0), 0, 127);
    if (std::abs (v - 64) <= 5)                             // aimant : colle au centre
        v = 64;
    panOf (strip) = v;
    emit volumeChanged();
    update();
}

int MixerView::stripAt (double x) const
{
    for (int s = 0; s < total(); ++s)
    {
        const QRectF r = meterRect (s).adjusted (-width() / (soundsMode ? 50.0 : 30.0), 0, width() / (soundsMode ? 50.0 : 30.0), 0);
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
    emit volumeChanged();
    update();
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
        const int grp = groupOf (s);
        // Sounds : son s + 1 du groupe choisi (muet si coupe, hors solo, ou groupe coupe)
        const bool silent = soundsMode ? ! st.audible (st.group, s + 1) : grp >= 0 && ! st.groupAudible (grp);
        const QColor color = grp < 0 ? kAccent : silent ? QColor (90, 90, 98) : groupColor (soundsMode ? st.group.load() : grp);
        const QRectF r = meterRect (s);
        // Nom au-dessus, centre
        const double nameW = soundsMode ? width() / 16.0 - 4 : 68;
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
            g.setPen (grp == st.group ? QColor (Qt::white) : color);
            g.drawText (QRectF (r.center().x() - 34, 2, 68, 16), Qt::AlignCenter,
                        grp < 0 ? QString ("MASTER") : g.fontMetrics().elidedText (session::groupTitle (st, grp), Qt::ElideRight, 68));
        }
        // Fond du vumetre
        g.setPen (QColor (40, 40, 48));
        g.setBrush (QColor (14, 14, 18));
        g.drawRoundedRect (r, 3, 3);
        // Niveau (couleur du groupe ; orange puis rouge pres du maximum)
        const double pos = meterPos (shown[(size_t) (grp < 0 ? 16 : grp)]);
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
        const double hp = meterPos (hold[(size_t) (grp < 0 ? 16 : grp)]);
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
        if (grp >= 0)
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
        // Bouton FX (V5d) : toute la chaine court-circuitee. Eteint et pale si la voie n'a aucun
        // effet. Rouge quand les effets sont coupes, comme le M d'un groupe muet.
        if (fxName && (grp >= 0 || ! soundsMode))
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
        if (grp >= 0)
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
            if (! soundsMode)                            // 16 voies : pas la place pour L et R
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
                    g.setPen (QPen (grp < 0 ? kAccent : color, 2));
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
                g.setBrush (bypassed ? QColor (60, 60, 68) : (grp < 0 ? kAccent : color));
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
    for (int strip = 0; strip < strips(); ++strip)       // E3 : ligne OUT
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
    for (int strip = 0; strip < strips(); ++strip)       // M / S : couper, solo
        for (const bool solo : { false, true })
            if (buttonRect (strip, solo ? 1 : 0).contains (e->position()))
            {
                auto& flag = solo ? soloOf (strip) : muteOf (strip);
                flag = ! flag;
                emit muteSoloChanged();
                update();
                return;
            }
    if (soundsMode && fxName)                            // V5g : ligne « FX 2 » d'un son
        for (int strip = 0; strip < strips(); ++strip)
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
    for (int strip = 0; strip < strips(); ++strip)       // pan : barre gauche / droite
        if (panRect (strip).adjusted (-4, -4, 4, 4).contains (e->position()))
        {
            if (e->modifiers() & Qt::AltModifier)            // Option + clic : au centre
            {
                panOf (strip) = 64;
                emit volumeChanged();
                update();
                return;
            }
            dragging = strip;
            panDrag = true;
            setPanFromX (strip, e->position().x());
            return;
        }
    panDrag = false;
    dragging = stripAt (e->position().x());
    if (dragging >= 0 && e->position().y() <= meterRect (dragging).bottom() + 4)
        setVolumeFromY (dragging, e->position().y());
    else
        dragging = -1;
}

void MixerView::mouseMoveEvent (QMouseEvent* e)
{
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
    for (int strip = 0; strip < strips(); ++strip)       // E3
        if (outRect (strip).contains (e->position()))
            return;
    for (int strip = 0; strip < strips(); ++strip)       // pan : double-clic = centre
        if (panRect (strip).adjusted (-4, -4, 4, 4).contains (e->position()))
        {
            panOf (strip) = 64;
            emit volumeChanged();
            update();
            return;
        }
    const int s = stripAt (e->position().x());
    if (s >= 0)
    {
        volumeOf (s) = 100;                                 // niveau normal
        emit volumeChanged();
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
    volumeOf (s) = std::clamp (volumeOf (s) + step, 0, 127);
    emit volumeChanged();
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
    dragging = -1;
    panDrag = false;
    update();
}
