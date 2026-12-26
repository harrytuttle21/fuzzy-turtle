// Fuzzy John DAW Pulses — les 16 pads a l'ecran. Licence : GPLv3.
#include "pad_grid.h"
#include "session.h"

#include <QApplication>
#include <QFontMetricsF>
#include <algorithm>
#include <QDrag>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QContextMenuEvent>
#include <QFileInfo>
#include <QUrl>
#include <QPixmap>

#include <QMouseEvent>
#include <QPainter>

PadGrid::PadGrid (QWidget* parent) : QWidget (parent)
{
    litTimer.setInterval (30);                       // S1
    connect (&litTimer, &QTimer::timeout, this, [this] { litTick(); });
    setMinimumSize (220, 220);
    setAcceptDrops (true);                           // fichiers audio glisses depuis le Finder
    setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void PadGrid::setListMode (bool on)
{
    if (list == on)
        return;
    list = on;
    updateGeometry();
    update();
}

QRectF PadGrid::padRect (int pad) const
{
    if (list)
    {
        const int cols = listColumns(), per = 16 / cols, k = pad - 1;
        const double gap = 6, cw = (width() - gap * (cols - 1)) / (double) cols, ch = std::min (30.0, height() / (double) per);
        return { (k / per) * (cw + gap) + 1, (k % per) * ch + 1, cw - 2, ch - 2 };
    }
    // Pads aussi grands que la place le permet ; un peu plus larges que hauts si le panneau
    // est large (jusqu'a 1,35 fois) : plus de place pour les noms
    const double ch = std::min (width(), height()) / 4.0;
    const double cw = std::min (width() / 4.0, ch * 1.35), gap = 6;
    const int col = (pad - 1) % 4, row = 3 - (pad - 1) / 4;      // pad 1 en bas a gauche
    const double x0 = (width() - 4 * cw) / 2, y0 = (height() - 4 * ch) / 2;   // centres
    return { x0 + col * cw + gap / 2, y0 + row * ch + gap / 2, cw - gap, ch - gap };
}

int PadGrid::padAt (const QPointF& p) const
{
    for (int pad = 1; pad <= 16; ++pad)
        if (padRect (pad).contains (p))
            return pad;
    return 0;
}

void PadGrid::flash (int pad, bool isDown)
{
    if (pad >= 1 && pad <= 16)
    {
        down[(size_t) pad - 1] = isDown;
        update();
    }
}

void PadGrid::light (int pad, int ms)
{
    if (pad < 1 || pad > 16)
        return;
    if (! litClock.isValid())
        litClock.start();
    auto& until = litUntil[(size_t) pad - 1];
    const bool was = until > 0;
    until = std::max<qint64> (1, litClock.elapsed() + std::max (90, ms));   // la derniere note du son compte
    if (! was)
        update (padRect (pad).toAlignedRect().adjusted (-2, -2, 2, 2));
    if (! litTimer.isActive())
        litTimer.start();
}

void PadGrid::lightsOff()
{
    litTimer.stop();
    if (std::any_of (litUntil.begin(), litUntil.end(), [] (qint64 t) { return t > 0; }))
        update();
    litUntil.fill (0);
}

void PadGrid::litTick()
{
    const qint64 now = litClock.elapsed();
    bool any = false;
    for (int pad = 1; pad <= 16; ++pad)
        if (auto& until = litUntil[(size_t) pad - 1]; until > 0 && now >= until)
        {
            until = 0;
            update (padRect (pad).toAlignedRect().adjusted (-2, -2, 2, 2));
        }
        else
            any = any || until > 0;
    if (! any)
        litTimer.stop();
}

QColor PadGrid::fillOf (int pad) const
{
    const size_t i = (size_t) pad - 1;
    const QColor base = padColors[i].isValid() ? padColors[i] : color;   // V6y13
    if (down[i])
        return base;
    if (litUntil[i] > 0)                             // S1 : joue par le pattern
        return base.darker (155);
    if (empty[i])
        return QColor (22, 22, 26);                  // son vide : presque noir
    if (tags[i] == 'M' || tags[i] == 'm')
        return QColor (34, 34, 38);                  // son coupe : gris
    return base.darker (pad == selected ? 260 : 420);
}

QFont PadGrid::mainFont() const
{
    const double cell = std::min (padRect (1).width(), padRect (1).height() * 1.2);
    QFont f = font();
    f.setPixelSize (std::clamp (int (cell * 0.17), 10, 20));   // plus grand : lisible
    return f;
}

QFont PadGrid::loopFont() const
{
    QFont f = mainFont();
    f.setBold (true);
    f.setPixelSize (std::max (9, f.pixelSize() - 2));
    return f;
}

QString PadGrid::loopText (int pad) const
{
    if (! shiftLabels[(size_t) pad - 1].isEmpty())   // Shift tenu : la fonction Shift prend la place
        return {};
    const char k = loops[(size_t) pad - 1];
    return k == 'L' ? QStringLiteral ("LOOP") : (k == 'P' || latched[(size_t) pad - 1]) ? QStringLiteral ("SP") : QString();
}

// V6y9 : M / S a la meme place sur tous les pads (V6y9b : avant, en haut ou en bas selon LOOP / SP) :
// en haut, a gauche de la place de « LOOP » (la plus large), a 6 px au moins du numero ; si les pads
// sont trop petits : dans le coin en bas a droite (ARP passe alors a sa gauche)
QRectF PadGrid::soloMuteRect (int pad) const
{
    const QRectF r = padRect (pad);
    const QFontMetricsF fm (mainFont());
    const double msW = std::max (fm.horizontalAdvance ("M"), fm.horizontalAdvance ("S"));
    const double numRight = r.left() + 8 + fm.horizontalAdvance ("00")
                          + (keyLabels[(size_t) pad - 1].isEmpty() ? 0 : 4 + fm.horizontalAdvance ("W"));   // RC4b2 : et la touche
    const double right = r.right() - 8 - QFontMetricsF (loopFont()).horizontalAdvance ("LOOP") - 4;
    if (right - msW - numRight >= 6)
        return { right - msW, r.top() + 6, msW, fm.height() };
    return { r.right() - 7 - msW, r.bottom() - 4 - fm.height(), msW, fm.height() };
}

void PadGrid::paintEvent (QPaintEvent* e)
{
    QPainter g (this);
    g.setRenderHint (QPainter::Antialiasing);
    // Texte a la taille d'un pad (lisible meme quand le panneau est etroit)
    const QFont f = mainFont();                      // V6y9 : meme police que soloMuteRect
    g.setFont (f);
    const QFontMetricsF fm (f);
    if (list)                                        // L1
    {
        for (int pad = 1; pad <= 16; ++pad)
            if (e->region().intersects (padRect (pad).toAlignedRect().adjusted (-2, -2, 2, 2)))
                paintRow (g, pad);
        return;
    }
    for (int pad = 1; pad <= 16; ++pad)
    {
        const QRectF r = padRect (pad);
        if (! e->region().intersects (r.toAlignedRect().adjusted (-2, -2, 2, 2)))   // S1 : un pad s'allume : lui seul est redessine
            continue;
        const bool hit = down[(size_t) pad - 1];
        const QColor& own = padColors[(size_t) pad - 1];  // V6y13
        const QColor base = own.isValid() ? own : color;
        const char tag = tags[(size_t) pad - 1];          // 'M' coupe, 'S' solo, 'm' hors solo
        const bool silent = tag == 'M' || tag == 'm';
        const QColor fill = fillOf (pad);
        g.setPen (pad == dropPad ? QPen (Qt::white, 2, Qt::DashLine)
                  : pad == selected ? QPen (Qt::white, 2) : QPen (base.darker (200), 1));
        g.setBrush (fill);
        g.drawRoundedRect (r, 8, 8);
        if (chosen.contains (pad))                   // pad choisi : cadre orange en plus
        {
            g.setPen (QPen (QColor (252, 140, 40), 3));
            g.setBrush (Qt::NoBrush);
            g.drawRoundedRect (r.adjusted (3, 3, -3, -3), 6, 6);
        }
        if (pad == cursorPad)                        // V6y10 : cadre pointille des fleches
        {
            g.setPen (QPen (hit ? QColor (20, 20, 20) : QColor (255, 255, 255), 2, Qt::DotLine));
            g.setBrush (Qt::NoBrush);
            g.drawRoundedRect (r.adjusted (3, 3, -3, -3), 6, 6);
        }
        if (! marks[(size_t) pad - 1].isEmpty())     // sons lies / coupures : en bas a gauche
        {
            QFont small = g.font();
            small.setPixelSize (9);
            small.setBold (true);
            const QFont keep = g.font();
            g.setFont (small);
            g.setPen (QColor (150, 200, 255));
            g.drawText (r.adjusted (7, 4, -6, -4), Qt::AlignLeft | Qt::AlignBottom, marks[(size_t) pad - 1]);
            g.setFont (keep);
        }
        if (arps[(size_t) pad - 1])                  // V6s : l'Arp du son est allume : « ARP » en bas a droite
        {
            QFont small = g.font();
            small.setPixelSize (9);
            small.setBold (true);
            const QFont keep = g.font();
            g.setFont (small);
            g.setPen (hit ? QColor (20, 20, 20) : QColor (140, 200, 255));
            const QRectF ms = soloMuteRect (pad);      // V6y9b : M / S dans le coin : ARP a sa gauche
            const bool msBelow = (tag == 'M' || tag == 'S') && shiftLabels[(size_t) pad - 1].isEmpty() && ms.top() > r.center().y();
            g.drawText (r.adjusted (7, 4, msBelow ? -(r.right() - ms.left() + 4) : -7, -4), Qt::AlignRight | Qt::AlignBottom, QStringLiteral ("ARP"));
            g.setFont (keep);
        }
        const QString& sname = shiftLabels[(size_t) pad - 1];   // V6s1g : Shift tenu : sa fonction, en haut a droite
        if (latched[(size_t) pad - 1])               // Loop SP : la boucle tourne (cadre qui clignote)
        {
            g.setPen (QPen (blink ? QColor (90, 230, 120) : QColor (40, 120, 60), 3));
            g.setBrush (Qt::NoBrush);
            g.drawRoundedRect (r.adjusted (2, 2, -2, -2), 7, 7);
        }
        if (const QString lt = loopText (pad); ! lt.isEmpty())   // V6y9 : LOOP bleu, SP vert (vif s'il tourne)
        {
            const QFont keep = g.font();
            g.setFont (loopFont());
            g.setPen (hit ? QColor (20, 20, 20) : lt == "LOOP" ? QColor (100, 150, 255)
                      : latched[(size_t) pad - 1] ? QColor (120, 240, 150) : QColor (60, 135, 80));
            g.drawText (r.adjusted (8, 6, -8, -6), Qt::AlignRight | Qt::AlignTop, lt);   // en haut a droite
            g.setFont (keep);
        }
        if (! sname.isEmpty())
        {
            QFont small = g.font();
            small.setPixelSize (9);
            small.setBold (true);
            const QFont keep = g.font();
            g.setFont (small);
            g.setPen (hit ? QColor (60, 50, 20) : QColor (235, 190, 110));
            g.drawText (r.adjusted (8, 7, -8, -6), Qt::AlignRight | Qt::AlignTop, sname);
            g.setFont (keep);
        }
        g.setPen (hit ? QColor (20, 20, 20) : QColor (230, 230, 230));
        g.drawText (r.adjusted (8, 6, -8, -6), Qt::AlignLeft | Qt::AlignTop, QString ("%1").arg (pad, 2, 10, QChar ('0')));
        if (const QString& kl = keyLabels[(size_t) pad - 1]; ! kl.isEmpty() && sname.isEmpty())   // RC4b2 : sa touche (PC KEYS > Pads)
        {
            const QPen keep = g.pen();
            g.setPen (hit ? QColor (20, 20, 20) : QColor (252, 150, 50));
            g.drawText (r.adjusted (8 + fm.horizontalAdvance ("00") + 4, 6, -8, -6), Qt::AlignLeft | Qt::AlignTop, kl);
            g.setPen (keep);
        }
        if ((tag == 'M' || tag == 'S') && sname.isEmpty())   // M / S en haut a droite (V6s1g : pas sous Shift)
        {
            g.setPen (tag == 'S' ? QColor (250, 210, 60) : QColor (96, 136, 210));   // V6d1 : M bleu
            g.drawText (soloMuteRect (pad), Qt::AlignHCenter | Qt::AlignTop, QString (QChar (tag)));   // V6y9 : a gauche de LOOP / SP
            g.setPen (hit ? QColor (20, 20, 20) : QColor (230, 230, 230));
        }
        if ((silent || empty[(size_t) pad - 1]) && ! hit)
            g.setPen (QColor (110, 110, 118));
        // Nom au centre : sur deux lignes si besoin, sinon raccourci avec « ... »
        const QRectF nameBox = r.adjusted (5, fm.height() + 4, -5, -4);
        if (nameBox.width() > 16 && nameBox.height() > fm.height())
        {
            const QString name = labels[(size_t) pad - 1];
            const QRectF need = fm.boundingRect (nameBox, Qt::AlignCenter | Qt::TextWordWrap, name);
            if (need.width() <= nameBox.width() + 0.5 && need.height() <= nameBox.height())
                g.drawText (nameBox, Qt::AlignCenter | Qt::TextWordWrap, name);
            else
                g.drawText (nameBox, Qt::AlignCenter, fm.elidedText (name, Qt::ElideRight, nameBox.width()));
        }
    }
}

void PadGrid::paintRow (QPainter& g, int pad) const
{
    // Une ligne : numero, touche de l'ordinateur, nom entier ; a droite : LINK / CUT, ARP, LOOP / SP, M / S. Memes couleurs que le pad
    const size_t i = (size_t) pad - 1;
    const QRectF r = padRect (pad);
    const bool hit = down[i];
    const QColor base = padColors[i].isValid() ? padColors[i] : color;
    const bool silent = tags[i] == 'M' || tags[i] == 'm';
    const QColor fill = fillOf (pad);
    g.setPen (pad == dropPad ? QPen (Qt::white, 2, Qt::DashLine) : pad == selected ? QPen (Qt::white, 2) : QPen (base.darker (200), 1));
    g.setBrush (fill);
    g.drawRoundedRect (r, 4, 4);
    g.setBrush (Qt::NoBrush);
    const auto frame = [&] (const QPen& pen) { g.setPen (pen); g.drawRoundedRect (r.adjusted (2, 2, -2, -2), 3, 3); };
    if (chosen.contains (pad))
        frame (QPen (QColor (252, 140, 40), 2));
    if (latched[i])
        frame (QPen (blink ? QColor (90, 230, 120) : QColor (40, 120, 60), 2));
    if (pad == cursorPad)
        frame (QPen (hit ? QColor (20, 20, 20) : QColor (255, 255, 255), 2, Qt::DotLine));
    QFont f = font();
    f.setPixelSize (std::clamp ((int) (r.height() * 0.62), 9, 14));
    QFont small = f;
    small.setPixelSize (std::max (8, f.pixelSize() - 3));
    small.setBold (true);
    const QFontMetricsF fm (f), sm (small);
    double x = r.left() + 7, right = r.right() - 7;
    const auto left = [&] (const QString& s, const QColor& ink, double w)
    {
        g.setFont (f);
        g.setPen (hit ? QColor (20, 20, 20) : ink);
        g.drawText (QRectF (x, r.top(), w, r.height()), Qt::AlignVCenter | Qt::AlignLeft, s);
        x += w;
    };
    const auto tag = [&] (const QString& s, const QColor& ink)
    {
        if (s.isEmpty() || right - x < 60)           // le nom garde sa place
            return;
        const double w = sm.horizontalAdvance (s);
        g.setFont (small);
        g.setPen (hit ? QColor (20, 20, 20) : ink);
        g.drawText (QRectF (right - w, r.top(), w + 1, r.height()), Qt::AlignVCenter | Qt::AlignRight, s);
        right -= w + 7;
    };
    left (QString ("%1").arg (pad, 2, 10, QChar ('0')), QColor (170, 170, 182), fm.horizontalAdvance ("00") + 7);
    if (std::any_of (keyLabels.begin(), keyLabels.end(), [] (const QString& k) { return ! k.isEmpty(); }))
        left (keyLabels[i], QColor (252, 150, 50), fm.horizontalAdvance ("W") + 7);
    if (! shiftLabels[i].isEmpty())                  // Shift tenu : sa fonction
        tag (shiftLabels[i], QColor (235, 190, 110));
    else
    {
        if (tags[i] == 'M' || tags[i] == 'S')
            tag (QString (QChar (tags[i])), tags[i] == 'S' ? QColor (250, 210, 60) : QColor (96, 136, 210));
        const QString lt = loopText (pad);
        tag (lt, lt == "LOOP" ? QColor (100, 150, 255) : latched[i] ? QColor (120, 240, 150) : QColor (60, 135, 80));
        if (arps[i])
            tag (QStringLiteral ("ARP"), QColor (140, 200, 255));
        tag (marks[i], QColor (150, 200, 255));
    }
    const double room = std::max (0.0, right - x);
    left (fm.elidedText (labels[i], Qt::ElideRight, room), silent || empty[i] ? QColor (110, 110, 118) : QColor (235, 235, 240), room);
}

void PadGrid::mousePressEvent (QMouseEvent* e)
{
    // Clic secondaire (bouton droit, ou Ctrl + clic sur Mac) : pas de son, le menu arrive
    // par contextMenuEvent
    if (e->button() == Qt::RightButton || (e->modifiers() & Qt::MetaModifier))
        return;
    const int at = padAt (e->position());
    if (at && (e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)))
    {
        // Selection (sans jouer) : Cmd + clic = ce pad ; Shift + clic = du dernier pad a celui-ci
        if (chosen.isEmpty())                        // la selection part du dernier pad clique
            chosen.insert (anchor ? anchor : selected);
        if (e->modifiers() & Qt::ControlModifier)
        {
            chosen.contains (at) ? (void) chosen.remove (at) : (void) chosen.insert (at);
            anchor = at;
        }
        else
        {
            const int from = anchor ? anchor : selected;
            if (list)                                // L1 : toutes les lignes entre les deux
                for (int p = std::min (from, at); p <= std::max (from, at); ++p)
                    chosen.insert (p);
            const int r0 = (from - 1) / 4, c0 = (from - 1) % 4, r1 = (at - 1) / 4, c1 = (at - 1) % 4;
            for (int r = std::min (r0, r1); r <= std::max (r0, r1) && ! list; ++r)
                for (int c = std::min (c0, c1); c <= std::max (c0, c1); ++c)
                    chosen.insert (r * 4 + c + 1);
        }
        update();
        emit selectionChanged();
        return;
    }
    mousePad = at;
    if (! mousePad)
        return;
    if (! chosen.isEmpty())                          // clic simple : fin de la selection
    {
        chosen.clear();
        emit selectionChanged();
    }
    anchor = mousePad;
    // Velocite selon la hauteur du clic dans le pad : en haut = fort
    const QRectF r = padRect (mousePad);
    const int vel = list ? qBound (1, clickVelocity ? clickVelocity() : 100, 127)
                         : qBound (20, int (127 - (e->position().y() - r.top()) / r.height() * 90), 127);
    pressPos = e->position();
    emit pressed (mousePad, vel);
}

void PadGrid::selectAll()
{
    for (int pad = 1; pad <= 16; ++pad)
        chosen.insert (pad);
    update();
    emit selectionChanged();
}

void PadGrid::moveKeyCursor (int dx, int dy)
{
    const int from = (cursorPad ? cursorPad : selected) - 1;
    if (list)                                        // L1 : haut / bas : la ligne d'a cote ; gauche / droite : l'autre colonne
        return setKeyCursor (std::clamp (from - dy + (listColumns() == 2 ? dx * 8 : 0), 0, 15) + 1);
    const int col = std::clamp (from % 4 + dx, 0, 3), row = std::clamp (from / 4 + dy, 0, 3);
    setKeyCursor (row * 4 + col + 1);
}

void PadGrid::toggleChosen (int pad)
{
    if (! chosen.remove (pad))
        chosen.insert (pad);
    anchor = pad;                                    // un Shift + clic ensuite part de ce pad
    update();
    emit selectionChanged();
}

QList<int> PadGrid::selection() const
{
    QList<int> out (chosen.begin(), chosen.end());
    std::sort (out.begin(), out.end());
    return out;
}

void PadGrid::mouseReleaseEvent (QMouseEvent*)
{
    if (mousePad)
        emit released (mousePad);
    mousePad = 0;
}

void PadGrid::mouseMoveEvent (QMouseEvent* e)
{
    // Pad tenu et souris deplacee : on emporte le son (a deposer dans le PATTERN)
    if (! mousePad || (e->position() - pressPos).manhattanLength() < QApplication::startDragDistance())
        return;
    const int pad = mousePad;
    emit released (pad);                              // le son s'arrete
    mousePad = 0;
    const QRectF r = padRect (pad);
    QPixmap image (r.size().toSize());
    image.fill (Qt::transparent);
    render (&image, QPoint(), QRegion (r.toRect()));
    auto* mime = new QMimeData;
    mime->setData (kPadMime, QByteArray::number (pad));
    mime->setData (kSoundMime, QString ("%1:%2").arg (group).arg (pad).toLatin1());
    auto* drag = new QDrag (this);
    drag->setMimeData (mime);
    drag->setPixmap (image.scaled (image.size() / 2, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    drag->setHotSpot (QPoint (image.width() / 4, image.height() / 4));
    drag->exec (Qt::CopyAction);
}

// Fichiers audio parmi ce qui est glisse (WAV, AIFF, FLAC, Ogg, MP3, et sur Mac M4A / AAC)
QStringList PadGrid::audioFiles (const QMimeData* mime)
{
    static const QStringList exts { "wav", "aif", "aiff", "flac", "ogg", "mp3", "m4a", "aac", "caf", "sfz", "dspreset", "sf2", "sf3" };   // + instruments
    QStringList out;
    for (const QUrl& u : mime->urls())
        if (u.isLocalFile() && exts.contains (QFileInfo (u.toLocalFile()).suffix().toLower()))
            out << u.toLocalFile();
    out.sort (Qt::CaseInsensitive);                    // plusieurs fichiers : par ordre de nom
    return out;
}

void PadGrid::dragEnterEvent (QDragEnterEvent* e)
{
    if (e->mimeData()->hasFormat (kSoundMime) || ! audioFiles (e->mimeData()).isEmpty()
        || ! session::midiFileIn (e->mimeData()->urls()).isEmpty())
        e->acceptProposedAction();
}

void PadGrid::dragMoveEvent (QDragMoveEvent* e)
{
    dropPad = padAt (e->position());
    dropPad ? e->acceptProposedAction() : e->ignore();
    update();
}

void PadGrid::dragLeaveEvent (QDragLeaveEvent*)
{
    dropPad = 0;
    update();
}

void PadGrid::dropEvent (QDropEvent* e)
{
    const int pad = padAt (e->position());
    if (e->mimeData()->hasFormat (kSoundMime))       // un autre pad lache ici : copier / deplacer
    {
        const QStringList from = QString::fromLatin1 (e->mimeData()->data (kSoundMime)).split (':');
        dropPad = 0;
        update();
        if (pad && from.size() == 2)
        {
            e->acceptProposedAction();
            const int g = from[0].toInt(), p = from[1].toInt();
            const QPoint at = mapToGlobal (e->position().toPoint());
            if (! (g == group && p == pad))           // apres le glisser (pas pendant)
                QMetaObject::invokeMethod (this, [this, g, p, pad, at] { emit soundDropped (g, p, pad, at); }, Qt::QueuedConnection);
        }
        return;
    }
    const QString midiPath = session::midiFileIn (e->mimeData()->urls());
    if (pad && ! midiPath.isEmpty())                 // fichier MIDI : les notes pour ce son
    {
        dropPad = 0;
        update();
        e->acceptProposedAction();
        emit midiDropped (midiPath, pad);
        return;
    }
    const QStringList files = audioFiles (e->mimeData());
    dropPad = 0;
    update();
    if (pad && ! files.isEmpty())
    {
        e->acceptProposedAction();
        emit filesDropped (pad, files);
    }
}

void PadGrid::contextMenuEvent (QContextMenuEvent* e)
{
    if (const int pad = padAt (e->pos()))
        emit menuRequested (pad, e->globalPos());
}
