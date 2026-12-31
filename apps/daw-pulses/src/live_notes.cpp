// Fuzzy DAW Pulses — Live Notes : voir live_notes.h. Licence : GPLv3.
#include "live_notes.h"
#include "wheel_steps.h"

#include <QKeyEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QTextLayout>

#include <algorithm>
#include <cmath>

namespace
{
const QColor kBack (14, 14, 18), kFoot (26, 26, 32), kWhite (255, 255, 255), kRead (133, 133, 143), kToCome (194, 194, 205),
    kSoft (201, 201, 211), kAmber (240, 169, 44), kAmberInk (28, 18, 4);
}

LiveNotes::LiveNotes (QWidget* parent) : QWidget (parent)
{
    setObjectName ("liveNotes");
    setFocusPolicy (Qt::ClickFocus);                 // un clic ici : on n'ecrit plus dans l'onglet Notes, les fleches font defiler
    setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Expanding);
    const auto button = [this] (const QString& text, const char* name, const QString& tip)
    {
        auto* b = new QPushButton (text, this);
        b->setObjectName (name);
        b->setFocusPolicy (Qt::NoFocus);
        b->setToolTip (tip);
        return b;
    };
    back = button ("<", "liveBack", tr ("Previous line (wheel, or left arrow)"));
    next = button (">", "liveNext", tr ("Next line (wheel, or right arrow)"));
    autoButton = button (tr ("Auto"), "liveAuto", {});
    play = button (tr ("Play"), "livePlay", tr ("Play / pause (space bar)"));
    connect (back, &QPushButton::clicked, this, [this] { move (-1); });
    connect (next, &QPushButton::clicked, this, [this] { move (1); });
    connect (autoButton, &QPushButton::clicked, this, [this] { toggleAuto(); });
    connect (play, &QPushButton::clicked, this, [this] { if (playPause) playPause(); });
    slide.setDuration (160);
    slide.setEasingCurve (QEasingCurve::OutCubic);
    connect (&slide, &QVariantAnimation::valueChanged, this, [this] (const QVariant& v)
    {
        scroll = v.toDouble();
        update (body.toAlignedRect());
    });
}

int LiveNotes::wrapFlags (const QString& text, const QFont& f, double room)
{
    const QFontMetricsF fm (f);
    for (const QString& word : text.split (' ', Qt::SkipEmptyParts))
        if (fm.horizontalAdvance (word) > room)
            return Qt::AlignLeft | Qt::AlignTop | Qt::TextWrapAnywhere;
    return Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
}

double LiveNotes::unit() const
{
    if (textOnly)
        return std::clamp (std::min (width() / 1080.0, height() / 400.0), 0.45, 4.0);
    return std::clamp (std::min (width() / 1280.0, height() / 720.0), 0.4, 4.0);
}

void LiveNotes::setTextOnly (bool on)
{
    textOnly = on;
    for (auto* b : { back, next, autoButton, play })
        b->setVisible (! on);
    place();
    scrollTo (false);
    update();
}

QFont LiveNotes::sized (double px, bool bold) const
{
    QFont f = font();
    f.setPixelSize (std::max (10, (int) std::lround (px * unit())));
    f.setBold (bold);
    return f;
}

int LiveNotes::line() const
{
    if (texts.empty())
        return -1;
    int at = hand;
    if (mode == Follow::Auto && now.part >= 0)
        for (at = 0; at + 1 < (int) texts.size() && rows[(size_t) texts[(size_t) at + 1]].at <= now.part + 1e-9;)
            ++at;
    return texts[(size_t) std::clamp (at, 0, (int) texts.size() - 1)];
}

int LiveNotes::placeOf (int row) const
{
    return std::max (0, (int) (std::find (texts.begin(), texts.end(), row) - texts.begin()));
}

void LiveNotes::setNow (const Now& n)
{
    if (n == now)
        return;
    const int before = line();
    const Now old = std::exchange (now, n);
    const bool text = now.lines != old.lines || now.important != old.important;
    const bool source = now.from != old.from || now.title != old.title || now.song != old.song;
    // Un autre bloc (ou le meme qui recommence), ou Play : l'automatique reprend (choix 3a). Bouton Auto eteint : il reste eteint
    const bool again = now.playing && old.playing && now.at < old.at;
    const bool block = now.song && (now.entry != old.entry || again);
    const bool start = now.playing && ! old.playing;
    if (mode == Follow::Held && (block || now.song != old.song || (now.song && start)))
        mode = Follow::Auto;
    if (! now.whole ? block || source : now.whole != old.whole || now.song != old.song)
        hand = 0;                                    // le texte du projet garde sa place d'une scene a l'autre
    if (text)
        place();
    const bool still = now.title == old.title && now.key == old.key && now.bpm == old.bpm && now.from == old.from
                    && now.nextTitle == old.nextTitle && now.nextImportant == old.nextImportant && now.color == old.color;
    if (text || line() != before)
        scrollTo (! text && ! source && ! block);    // autre texte : tout de suite ; ligne suivante : petit glissement
    if (text || ! still || line() != before)
        update();
    else
        update (head.united (bar).toAlignedRect());  // seulement le temps et la barre
    refreshButtons();
}

void LiveNotes::move (int d)
{
    if (texts.empty() || d == 0)
        return;
    hand = std::clamp (placeOf (line()) + d, 0, (int) texts.size() - 1);
    if (mode == Follow::Auto && now.part >= 0)
        mode = Follow::Held;
    scrollTo (true);
    refreshButtons();
    update();
}

void LiveNotes::toggleAuto()
{
    if (mode == Follow::Auto)                        // il s'arrete ou il en est
    {
        hand = texts.empty() ? 0 : placeOf (line());
        mode = Follow::Off;
    }
    else
        mode = Follow::Auto;
    scrollTo (true);
    refreshButtons();
    update();
}

bool LiveNotes::key (QKeyEvent* e)
{
    switch (e->key())
    {
        case Qt::Key_Left: case Qt::Key_Up: case Qt::Key_Less:
            move (-1);
            return true;
        case Qt::Key_Right: case Qt::Key_Down: case Qt::Key_Greater:
            move (1);
            return true;
        default:
            return false;
    }
}

void LiveNotes::wheelEvent (QWheelEvent* e)
{
    if (const int n = wheelSteps (e, wheelRest, 1, 40))
        move (-n);
    e->accept();
}

void LiveNotes::mousePressEvent (QMouseEvent* e)
{
    e->accept();
}

void LiveNotes::resizeEvent (QResizeEvent*)
{
    place();
    scrollTo (false);
}

void LiveNotes::place()
{
    const double u = unit(), w = width(), pad = 32 * u;
    head = QRectF (0, 0, w, textOnly ? 0 : 82 * u);
    bar = QRectF (0, head.bottom(), w, textOnly ? 0 : std::max (3.0, 8 * u));
    double y = bar.bottom();
    amber = QRectF (0, y, w, 0);
    const double room = std::max (40.0, w - 2 * pad);
    if (! now.important.isEmpty())                   // sur deux lignes : plus petit s'il le faut ; tres long : plus de lignes
    {
        double h = 0;
        for (amberPx = 34; ; amberPx -= 2)
        {
            const QFont f = sized (amberPx, true);
            const QFontMetricsF fm (f);
            h = fm.boundingRect (QRectF (0, 0, room, 1e5), wrapFlags (now.important, f, room), now.important).height();
            if (h <= 2.2 * fm.lineSpacing() || amberPx <= 22)
                break;
        }
        amber.setHeight (h + 22 * u);
        y = amber.bottom();
    }
    const double footH = textOnly ? 0 : std::max (28.0, 72 * u);
    foot = QRectF (0, height() - footH, w, footH);
    body = QRectF (0, y, w, std::max (0.0, foot.top() - y));
    // Autre largeur : les lignes affichees changent ; la ligne choisie a la main garde sa place dans le texte
    const double kept = ! texts.empty() ? rows[(size_t) texts[(size_t) std::clamp (hand, 0, (int) texts.size() - 1)]].at : 0;
    rows.clear();
    texts.clear();
    const QFont big = sized (42, true);
    const QFontMetricsF fm (big);
    const double gap = 20 * u;
    total = gap;
    const auto filled = std::count_if (now.lines.begin(), now.lines.end(), [] (const QString& l) { return ! l.trimmed().isEmpty(); });
    int written = 0;
    for (int i = 0; i < now.lines.size(); ++i)
    {
        const QString& line = now.lines[i];
        if (line.trimmed().isEmpty())
        {
            rows.push_back ({ {}, total, fm.lineSpacing() * 0.45, 0, true, i });
            total += rows.back().h;
            continue;
        }
        QTextLayout layout (line, big);
        QTextOption option;
        option.setWrapMode (QTextOption::WrapAtWordBoundaryOrAnywhere);   // entre les mots ; dans un mot seulement s'il ne tient pas
        layout.setTextOption (option);
        QStringList parts;
        layout.beginLayout();
        for (QTextLine l = layout.createLine(); l.isValid(); l = layout.createLine())
        {
            l.setLineWidth (room);
            parts << line.mid (l.textStart(), l.textLength()).trimmed();
        }
        layout.endLayout();
        for (int k = 0; k < parts.size(); ++k)
        {
            const double h = fm.lineSpacing() + (k + 1 == parts.size() ? gap : 0);
            texts.push_back ((int) rows.size());
            rows.push_back ({ parts[k], total, h, (written + double (k) / (double) parts.size()) / (double) filled, false, i });
            total += h;
        }
        ++written;
    }
    hand = 0;
    while (hand + 1 < (int) texts.size() && rows[(size_t) texts[(size_t) hand + 1]].at <= kept + 1e-9)
        ++hand;
    const double bh = std::max (22.0, 44 * u), top = foot.top() + (footH - bh) / 2, px = std::max (11.0, 19 * u);
    double right = w - pad;
    for (auto [b, bw] : { std::pair { play, 96.0 }, std::pair { autoButton, 78.0 }, std::pair { next, 48.0 }, std::pair { back, 48.0 } })
    {
        const double wide = std::max (bw * u, b == play ? 52.0 : b == autoButton ? 44.0 : 24.0);
        right -= wide;
        b->setGeometry (QRectF (right, top, wide, bh).toRect());
        right -= std::max (5.0, 14 * u);
    }
    foot.setRight (right);                           // la place du texte « Next »
    for (auto* b : { back, next, autoButton, play })
        b->setProperty ("px", (int) std::lround (px));
    refreshButtons();
}

void LiveNotes::refreshButtons()
{
    const auto style = [] (QPushButton* b, const QString& back, const QString& ink, const QString& border)
    {
        const QString s = QString ("QPushButton { background: %1; color: %2; border: 1px solid %3; border-radius: 5px; padding: 0; font-size: %4px; font-weight: bold; }"
                                   "QPushButton:disabled { color: #6a6a74; }").arg (back, ink, border).arg (b->property ("px").toInt());
        if (b->styleSheet() != s)
            b->setStyleSheet (s);
    };
    for (auto* b : { back, next, play })
        style (b, "#24242c", "#f0f0f5", "#44444f");
    // Orange plein : il suit ; contour orange : a la main jusqu'au bloc suivant ; gris : eteint, ou pas de duree connue
    const bool timed = now.part >= 0;
    autoButton->setEnabled (timed);
    style (autoButton, timed && mode == Follow::Auto ? "#fc8c28" : "#24242c", timed && mode == Follow::Auto ? "#1a1004" : timed && mode == Follow::Held ? "#fc8c28" : "#f0f0f5",
           timed && mode != Follow::Off ? "#fc8c28" : "#44444f");
    const QString tip = ! timed ? tr ("Auto scroll works with PLAY SONG: the length of the block is known")
                      : mode == Follow::Auto ? tr ("Auto scroll: the notes last as long as the block. Click: stop it")
                      : mode == Follow::Held ? tr ("By hand: Auto comes back at the next block. Click: now")
                                             : tr ("Auto scroll is off. Click: on");
    if (autoButton->toolTip() != tip)
        autoButton->setToolTip (tip);
    const QString text = now.playing ? tr ("Pause") : tr ("Play");
    if (play->text() != text)
        play->setText (text);
    const int at = line();
    back->setEnabled (! texts.empty() && at != texts.front());
    next->setEnabled (! texts.empty() && at != texts.back());
}

double LiveNotes::target() const
{
    const int at = line();
    const double most = std::max (0.0, total - body.height());
    if (at < 0 || at >= (int) rows.size())
        return 0;
    // La ligne d'avant reste lisible au-dessus ; petite vue : la ligne en cours d'abord
    double top = rows[(size_t) at].y;
    if (at > 0 && rows[(size_t) at].h + rows[(size_t) at - 1].h < body.height() * 0.6)
        top = rows[(size_t) at - 1].y;
    return std::clamp (top, 0.0, most);
}

void LiveNotes::scrollTo (bool animate)
{
    const double to = target();
    slide.stop();
    if (! animate || ! isVisible() || std::abs (to - scroll) < 1)
    {
        scroll = to;
        return;
    }
    slide.setStartValue (scroll);
    slide.setEndValue (to);
    slide.start();
}

void LiveNotes::paintEvent (QPaintEvent* e)
{
    QPainter p (this);
    p.setRenderHint (QPainter::Antialiasing);
    p.fillRect (rect(), kBack);
    const double u = unit(), pad = 32 * u;
    const auto wide = [&p] (const QString& s) { return p.fontMetrics().horizontalAdvance (s) + 2.0; };
    const auto left = [&] (double& x, const QRectF& r, const QString& s, double room)
    {
        if (s.isEmpty() || room < 12)
            return;
        const QString shown = p.fontMetrics().elidedText (s, Qt::ElideRight, (int) room);
        p.drawText (QRectF (x, r.top(), room, r.height()), Qt::AlignVCenter | Qt::AlignLeft, shown);
        x += wide (shown);
    };

    // En haut : la scene, la mesure ; a droite la tonalite, le tempo, le temps (le temps reste en dernier si la vue est etroite)
    if (! textOnly && e->region().intersects (head.united (bar).toAlignedRect()))
    {
        const QColor c = now.color.isValid() ? now.color : QColor (150, 150, 162);
        p.fillRect (head, QColor (14 + c.red() / 14, 14 + c.green() / 14, 18 + c.blue() / 14));
        p.setFont (sized (46, true));
        const double titleW = wide (now.title);
        p.setFont (sized (26, true));
        const double barsW = now.bars.isEmpty() ? 0 : wide (now.bars) + 28 * u;
        double right = width() - pad;
        const double keep = pad + std::min (titleW, width() * 0.5) + barsW + 24 * u;
        for (int k = 0; k < 3; ++k)
        {
            const QString& s = k == 0 ? now.time : k == 1 ? now.bpm : now.key;
            p.setFont (sized (22, k == 0));
            const double w = wide (s);
            if (s.isEmpty() || right - w < keep)
                continue;
            p.setPen (k == 0 ? QColor (240, 240, 245) : kSoft);
            p.drawText (QRectF (right - w, head.top(), w, head.height()), Qt::AlignVCenter | Qt::AlignRight, s);
            right -= w + 26 * u;
        }
        double x = pad;
        p.setFont (sized (46, true));
        p.setPen (c.lighter (115));
        left (x, head, now.title, std::max (40.0, right - x - barsW));
        x += 28 * u;
        p.setFont (sized (26, true));
        p.setPen (QColor (240, 240, 245));
        left (x, head, now.bars, right - x);
        x += 24 * u;
        p.setFont (sized (20, false));
        p.setPen (kRead);
        left (x, head, now.from, right - x);
        p.fillRect (bar, QColor (c.red() / 4 + 8, c.green() / 4 + 8, c.blue() / 4 + 10));
        if (now.block >= 0)
            p.fillRect (QRectF (0, bar.top(), width() * std::clamp (now.block, 0.0, 1.0), bar.height()), c);
    }
    if (amber.height() > 0)
    {
        p.fillRect (amber, kAmber);
        p.setFont (sized (amberPx, true));
        p.setPen (kAmberInk);
        p.drawText (amber.adjusted (pad, 11 * u, -pad, 0), wrapFlags (now.important, p.font(), amber.width() - 2 * pad), now.important);
    }

    // Les lignes : lues en gris, celle en cours en blanc
    p.save();
    p.setClipRect (body);
    if (rows.empty())
    {
        p.setFont (sized (28, false));
        p.setPen (kRead);
        if (now.important.isEmpty())
            p.drawText (body.adjusted (pad, 0, -pad, 0), Qt::AlignCenter | Qt::TextWordWrap, tr ("No notes here. Write them in the Notes tab: Scene, Pattern or Project."));
    }
    else
    {
        p.setFont (sized (42, true));
        const int at = line();
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const double y = body.top() + rows[(size_t) i].y - scroll;
            if (y > body.bottom() || y + rows[(size_t) i].h < body.top())
                continue;
            p.setPen (i == at ? kWhite : i < at ? kRead : kToCome);
            p.drawText (QRectF (pad, y, width() - pad, rows[(size_t) i].h), Qt::AlignLeft | Qt::AlignTop | Qt::TextSingleLine, rows[(size_t) i].text);
        }
        const double fade = std::min (40 * u, body.height() / 5);   // fondu : il reste du texte au-dessus, au-dessous
        const auto shade = [&] (double from, double to)
        {
            QLinearGradient g (0, from, 0, to);
            g.setColorAt (0, kBack);
            g.setColorAt (1, QColor (kBack.red(), kBack.green(), kBack.blue(), 0));
            p.fillRect (QRectF (0, std::min (from, to), width(), fade), g);
        };
        if (scroll > 1)
            shade (body.top(), body.top() + fade);
        if (scroll < total - body.height() - 1)
            shade (body.bottom(), body.bottom() - fade);
    }
    p.restore();

    if (textOnly)
        return;
    // En bas : la scene suivante et son point important
    p.fillRect (QRectF (0, foot.top(), width(), foot.height()), kFoot);
    p.fillRect (QRectF (0, foot.top(), width(), 1), QColor (52, 52, 62));
    if (! now.nextTitle.isEmpty())
    {
        double x = pad;
        p.setFont (sized (20, false));
        p.setPen (QColor (180, 180, 192));
        left (x, foot, tr ("Next"), foot.right() - x);
        x += 18 * u;
        p.setFont (sized (32, true));
        p.setPen (now.nextColor.isValid() ? now.nextColor.lighter (115) : kSoft);
        left (x, foot, now.nextTitle, foot.right() - x);
        x += 20 * u;
        p.setFont (sized (24, false));
        p.setPen (QColor (240, 184, 74));
        left (x, foot, now.nextImportant.simplified(), foot.right() - x);
    }
}
