// Fuzzy John DAW Pulses — reglage One-shot / Gate / Loop d'un son. Licence : GPLv3.
#include "loop_dialog.h"
#include "track_header.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QDateTime>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
constexpr double kMargin = 10;                       // marge gauche / droite de la forme d'onde
constexpr float kMinLoop = 0.002f;                   // boucle mini (fraction du fichier)
}

// ------------------------------------------------------------------------------- forme d'onde

WaveView::WaveView (QWidget* parent) : QWidget (parent)
{
    setMinimumSize (420, 140);
    setMouseTracking (true);
}

void WaveView::setPeaks (const QList<float>& p, double s)
{
    peaks = p;
    seconds = s;
    update();
}

void WaveView::setLoop (float s, float e, bool on)
{
    start = s;
    end = e;
    active = on;
    update();
}

void WaveView::setFades (float in, float out, bool on)
{
    fadeIn = in;
    fadeOut = out;
    fades = on;
    update();
}

QRectF WaveView::fadeBox() const
{
    return QRectF (QPointF (xOf (start), 14), QPointF (xOf (end), height() - 18));
}

int WaveView::fadeAt (const QPointF& p) const
{
    if (! fades || fadeBox().width() < 24)
        return 0;
    const double w = width() - 2 * kMargin;
    for (int side = 0; side < 2; ++side)
        if (audio::fadeHandle (fadeBox(), fadeIn * w, fadeOut * w, side).adjusted (-2, -1, 2, 3).contains (p))
            return 3 + side;
    return 0;
}

double WaveView::xOf (float f) const
{
    return kMargin + f * (width() - 2 * kMargin);
}

float WaveView::fractionAt (double x) const
{
    return (float) std::clamp ((x - kMargin) / (width() - 2 * kMargin), 0.0, 1.0);
}

void WaveView::paintEvent (QPaintEvent*)
{
    QPainter g (this);
    g.fillRect (rect(), QColor (18, 18, 22));
    const double mid = height() / 2.0, half = height() / 2.0 - 14;
    if (peaks.isEmpty())
    {
        g.setPen (QColor (120, 120, 128));
        g.drawText (rect(), Qt::AlignCenter, seconds > 0 || ! isEnabled() ? tr ("No sample on this pad")
                                                                          : tr ("Reading the sample..."));
        return;
    }
    // Zone Start -> End (lue dans tous les modes ; plus marquee en boucle)
    const double x0 = xOf (start), x1 = xOf (end);
    QColor zone = color;
    zone.setAlphaF (active ? 0.22 : 0.12);
    g.fillRect (QRectF (x0, 0, x1 - x0, height()), zone);
    // Forme d'onde : une barre par crete
    const double w = (width() - 2 * kMargin) / peaks.size();
    for (int i = 0; i < peaks.size(); ++i)
    {
        const double x = kMargin + i * w, f = (i + 0.5) / peaks.size();
        const bool inside = f >= start && f <= end;
        g.fillRect (QRectF (x, mid - peaks[i] * half, std::max (1.0, w - 0.5), std::max (1.0, 2 * peaks[i] * half)),
                    inside ? color : QColor (110, 110, 120));
    }
    if (fades)                                       // ED1 : les memes que dans Multi Audio
    {
        const double full = width() - 2 * kMargin;
        audio::paintFades (g, fadeBox(), fadeIn * full, fadeOut * full);
        audio::paintFadeHandles (g, fadeBox(), fadeIn * full, fadeOut * full);
    }
    if (playhead >= 0)                               // curseur de lecture
    {
        const double x = xOf (playhead);
        g.setPen (QPen (QColor (255, 220, 60), 2));
        g.drawLine (QPointF (x, 0), QPointF (x, height()));
    }
    // Poignees : debut (S) et fin (E)
    for (const bool isEnd : { false, true })
    {
        const double x = isEnd ? x1 : x0;
        g.setPen (QPen (Qt::white, 2));
        g.drawLine (QPointF (x, 0), QPointF (x, height()));
        const QPointF tri[3] { { x, 0 }, { x + (isEnd ? -10.0 : 10.0), 0 }, { x, 12 } };
        g.setPen (Qt::NoPen);
        g.setBrush (Qt::white);
        g.drawPolygon (tri, 3);
        g.setPen (QColor (220, 220, 226));
        g.drawText (QRectF (isEnd ? x - 46 : x + 4, height() - 16, 42, 14), isEnd ? Qt::AlignRight : Qt::AlignLeft,
                    isEnd ? "END" : "START");
    }
}

void WaveView::mousePressEvent (QMouseEvent* e)
{
    // La poignee la plus proche du clic ; clic loin des deux = la plus proche aussi
    const double x = e->position().x();
    if ((dragging = fadeAt (e->position())) != 0)    // ED1 : une poignee de fondu
        return;
    dragging = std::abs (x - xOf (start)) <= std::abs (x - xOf (end)) ? 1 : 2;
    mouseMoveEvent (e);
}

void WaveView::mouseMoveEvent (QMouseEvent* e)
{
    const double x = e->position().x();
    if (! dragging)
    {
        const bool near = std::min (std::abs (x - xOf (start)), std::abs (x - xOf (end))) < 8;
        const int fade = fadeAt (e->position());
        setCursor (near || fade ? Qt::SizeHorCursor : Qt::ArrowCursor);
        setToolTip (fade == 3 ? tr ("Fade in: drag") : fade == 4 ? tr ("Fade out: drag") : QString());
        return;
    }
    const float f = fractionAt (x);
    if (dragging >= 3)
    {
        if (dragging == 3)
            fadeIn = std::clamp (f - start, 0.0f, end - start - fadeOut);
        else
            fadeOut = std::clamp (end - f, 0.0f, end - start - fadeIn);
        update();
        emit fadesChanged (fadeIn, fadeOut);
        return;
    }
    if (dragging == 1)
        start = std::min (f, end - kMinLoop);
    else
        end = std::max (f, start + kMinLoop);
    update();
    emit loopChanged (start, end);
}

void WaveView::mouseReleaseEvent (QMouseEvent*)
{
    dragging = 0;
}

// ------------------------------------------------------------------------------- fenetre

LoopDialog::LoopDialog (EngineLink& e, session::State& s, int g, int snd, const QString& title,
                        const QColor& color, QWidget* parent)
    : QDialog (parent), engine (e), state (s), group (g), sound (snd),
      slot ((size_t) session::State::index (g, snd)), openedFile (s.samples[slot])
{
    setWindowTitle (tr ("Sound %1 — %2").arg (snd, 2, 10, QChar ('0')).arg (title));
    oldMode = state.playMode[slot];
    oldStart = state.loopStart[slot];
    oldEnd = state.loopEnd[slot];
    const bool hasSample = ! state.samples[slot].isEmpty();

    auto* col = new QVBoxLayout (this);
    // Mode de lecture
    auto* row = new QHBoxLayout;
    modes = new QButtonGroup (this);
    const QStringList names { tr ("One-shot (plays to the end)"), tr ("Gate (stops on release)"), tr ("Loop (while held)"), tr ("Loop SP (press = on / off)") };
    for (int i = 0; i < names.size(); ++i)
    {
        auto* b = new QRadioButton (names[i]);
        b->setEnabled (i < session::State::Loop || hasSample);    // boucles : samples seulement
        modes->addButton (b, i);
        row->addWidget (b);
    }
    if (auto* b = modes->button (oldMode))
        b->setChecked (true);
    row->addStretch();
    col->addLayout (row);

    wave = new WaveView;
    wave->setColor (color);
    wave->setLoop (oldStart, oldEnd, oldMode >= session::State::Loop);
    wave->setEnabled (hasSample);
    col->addWidget (wave, 1);

    // ED1 : Normalize, Fade In, Fade Out
    opened.original = openedFile;
    if (state.edited (slot))
        opened = state.soundEdit[slot];
    heard = opened;
    heardFile = openedFile;
    const bool soundFile = hasSample && ! session::isInstrumentPath (openedFile) && ! openedFile.endsWith (".fzplugin", Qt::CaseInsensitive);
    editable = soundFile && QFileInfo (opened.original).isFile();
    fadeIn = state.soundReverse[slot] ? opened.fadeOut : opened.fadeIn;   // a l'envers : comme on l'entend
    fadeOut = state.soundReverse[slot] ? opened.fadeIn : opened.fadeOut;
    auto* tools = new QHBoxLayout;
    normalize = new QCheckBox (tr ("Normalize"));
    normalize->setObjectName ("editNormalize");
    normalize->setToolTip (tr ("The loudest point between Start and End goes to -1 dB"));
    normalize->setChecked (opened.normalize);
    tools->addWidget (normalize);
    for (int side = 0; side < 2; ++side)
    {
        auto* box = fadeBoxes[side] = new QSpinBox;
        box->setObjectName (side == 0 ? "editFadeIn" : "editFadeOut");
        box->setRange (0, 600000);
        box->setSingleStep (10);
        box->setSuffix (" ms");
        box->setMinimumWidth (100);
        box->setKeyboardTracking (false);
        box->setToolTip (side == 0 ? tr ("From silence, at Start. Or drag the small square on the waveform")
                                   : tr ("To silence, at End. Or drag the small square on the waveform.\nGate: a note held longer than the sound does not reach its end"));
        tools->addSpacing (14);
        tools->addWidget (new QLabel (side == 0 ? tr ("Fade In") : tr ("Fade Out")));
        tools->addWidget (box);
        connect (box, &QSpinBox::valueChanged, this, [this, side] (int ms)
        {
            (side == 0 ? fadeIn : fadeOut) = ms / 1000.0;
            if (side == 0)                           // celui qu'on regle garde sa valeur, l'autre cede la place
                fadeOut = std::min (fadeOut, std::max (0.0, (state.loopEnd[slot] - state.loopStart[slot]) * outSeconds() - fadeIn));
            else
                fadeIn = std::min (fadeIn, std::max (0.0, (state.loopEnd[slot] - state.loopStart[slot]) * outSeconds() - fadeOut));
            fitFades();
            editChanged();
        });
    }
    tools->addSpacing (14);
    original = new QPushButton (tr ("Back to Original"));
    original->setObjectName ("editOriginal");
    original->setAutoDefault (false);
    original->setToolTip (tr ("No normalize, no fades, no stretch, no tune: the file you loaded, unchanged"));
    tools->addWidget (original);
    editInfo = new QLabel;
    editInfo->setObjectName ("editInfo");
    editInfo->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
    tools->addWidget (editInfo, 1);
    col->addLayout (tools);
    // ED2 : Stretch et Tune
    auto* tempo = new QHBoxLayout;
    stretch = new QCheckBox (tr ("Stretch"));
    stretch->setObjectName ("editStretch");
    stretch->setToolTip (tr ("Changes the length, not the pitch: the sound goes from its own tempo to the new one"));
    stretch->setChecked (opened.newBpm > 0);
    tempo->addWidget (stretch);
    const auto number = [tempo] (const QString& name, const char* id, double lo, double hi, const QString& tip)
    {
        auto* box = new QDoubleSpinBox;
        box->setObjectName (id);
        box->setDecimals (2);
        box->setRange (lo, hi);
        box->setMinimumWidth (92);
        box->setKeyboardTracking (false);
        box->setToolTip (tip);
        tempo->addSpacing (10);
        tempo->addWidget (new QLabel (name));
        tempo->addWidget (box);
        return box;
    };
    barsBox = number (tr ("Bars"), "editBars", 0.01, 1000, tr ("How many bars there are between Start and End (1 bar = 4 beats).\nThe BPM of the sound follows"));
    bpmBox = number (tr ("BPM"), "editBpm", 1, 9999, tr ("The tempo of the sound, if you know it. The number of bars follows"));
    newBpmBox = number (tr ("New BPM"), "editNewBpm", 20, 400, tr ("The tempo you want. At first: the tempo of the project"));
    newBpmBox->setValue (opened.newBpm > 0 ? opened.newBpm : projectBpm);
    projectTempo = new QPushButton;
    projectTempo->setObjectName ("editProjectTempo");
    projectTempo->setAutoDefault (false);
    projectTempo->setToolTip (tr ("Use the tempo of the project"));
    tempo->addWidget (projectTempo);
    tempo->addSpacing (10);
    tuneBox = number (tr ("Tune"), "editTune", -24, 24, tr ("Changes the pitch, not the length. In semitones: 1.00 = one semitone, 0.01 = one cent"));
    tuneBox->setSuffix (tr (" st"));
    tuneBox->setValue (opened.tune);
    tempo->addStretch (1);
    col->addLayout (tempo);
    guess = opened.newBpm <= 0;
    byBars = guess || opened.bars > 0;
    bars = opened.bars;
    bpm = opened.bpm;
    const auto tempoChanged = [this]
    {
        fitFades();
        showTempo();
        editChanged();
    };
    connect (stretch, &QCheckBox::toggled, this, [this, tempoChanged] (bool on)
    {
        if (on && guess)
            firstBars();
        guess = guess && ! on;
        tempoChanged();
    });
    connect (barsBox, &QDoubleSpinBox::valueChanged, this, [this, tempoChanged] (double v) { byBars = true; bars = v; tempoChanged(); });
    connect (bpmBox, &QDoubleSpinBox::valueChanged, this, [this, tempoChanged] (double v) { byBars = false; bpm = v; tempoChanged(); });
    connect (newBpmBox, &QDoubleSpinBox::valueChanged, this, tempoChanged);
    connect (tuneBox, &QDoubleSpinBox::valueChanged, this, tempoChanged);
    connect (projectTempo, &QPushButton::clicked, this, [this] { newBpmBox->setValue (projectBpm); });
    connect (normalize, &QCheckBox::toggled, this, &LoopDialog::editChanged);
    connect (original, &QPushButton::clicked, this, [this]
    {
        fadeIn = fadeOut = 0;
        const QSignalBlocker b (normalize), b2 (stretch), b3 (tuneBox);
        normalize->setChecked (false);
        stretch->setChecked (false);
        tuneBox->setValue (0);
        showTempo();
        editChanged();
    });
    connect (wave, &WaveView::fadesChanged, this, [this] (float in, float out)
    {
        fadeIn = in * outSeconds();
        fadeOut = out * outSeconds();
        editChanged();
    });
    soon = new QTimer (this);
    soon->setSingleShot (true);
    soon->setInterval (200);
    connect (soon, &QTimer::timeout, this, &LoopDialog::render);
    connect (&engine, &EngineLink::soundRendered, this, [this] (int id, int stage, double progress, double gain, const QString& error)
    {
        if (! pending || id != renderId)             // une vieille nouvelle, ou la fin redite
            return;
        news.start();
        if (stage == 1)
            return say (tr ("Working... %1%").arg ((int) (100 * progress)), false);
        pending = false;
        if (stage == 2 && QFileInfo::exists (asked.file))
        {
            put (asked, asked.file);
            QStringList text;
            if (asked.normalize)
                text << tr ("%1%2 dB").arg (gain >= 1 ? "+" : "").arg (20 * std::log10 (std::max (1e-6, gain)), 0, 'f', 1);
            if (! asked.sameLength())                // ED2
                text << tr ("length x %1").arg (asked.factor(), 0, 'f', 2);
            if (asked.newBpm > 0 && std::abs (asked.bpm / asked.newBpm - asked.factor()) > 1e-6)
                text << tr ("(limit)");
            say (text.join ("   "), false);
            if (closing)
                accept();
            return;
        }
        closing = false;
        say (tr ("Not done: %1").arg (error.isEmpty() ? tr ("no file written") : error), true);
    });
    auto* watch = new QTimer (this);
    connect (watch, &QTimer::timeout, this, [this]
    {
        if (! pending || news.elapsed() < patience)
            return;
        pending = closing = false;
        say (tr ("Not done: no answer from the audio engine"), true);
    });
    watch->start (300);
    if (soundFile && ! editable)
        say (tr ("Original file not found: %1").arg (QFileInfo (opened.original).fileName()), true);
    showFades();
    showTempo();

    info = new QLabel;
    auto* bottom = new QHBoxLayout;
    auto* preview = new QPushButton (tr ("Hold to preview"));
    preview->setToolTip (tr ("Plays the sound while the button is held"));
    connect (preview, &QPushButton::pressed, this, [this]
    {
        previewNote = state.pitched (group, sound, session::defaultNote (sound));
        engine.hit (sound, 110, previewNote, group, state.held (group, sound), state.releaseMs[slot],
                    0, state.effSynth (group, sound), state.pan (group, sound), state.poly (group, sound));
        notePlayed (previewNote, true);
    });
    connect (preview, &QPushButton::released, this, [this]
    {
        engine.noteOff (sound, previewNote, group);
        notePlayed (previewNote, false);
    });
    playTimer = new QTimer (this);
    playTimer->setInterval (25);
    connect (playTimer, &QTimer::timeout, this, &LoopDialog::tickPlayhead);
    bottom->addWidget (info, 1);
    bottom->addWidget (preview);
    col->addLayout (bottom);

    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect (buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    col->addWidget (buttons);

    connect (modes, &QButtonGroup::idClicked, this, [this] (int id)
    {
        state.playMode[slot] = id;
        wave->setLoop (state.loopStart[slot], state.loopEnd[slot], id >= session::State::Loop);
        apply();
    });
    connect (wave, &WaveView::loopChanged, this, [this] (float s, float e)
    {
        // Start / End : la zone lue dans tous les modes (One-shot et Gate aussi) ; le mode ne change plus
        state.loopStart[slot] = s;
        state.loopEnd[slot] = e;
        apply();
        showTempo();                                 // ED2 : le meme nombre de mesures, un autre tempo
        fitFades();                                  // ED1 : les fondus suivent Start et End
        editChanged();
    });
    // Forme d'onde : demandee au moteur (c'est lui qui a le fichier en memoire)
    connect (&engine, &EngineLink::samplePeaks, this, [this] (int g, int snd, double secs, const QList<float>& p)
    {
        if (g != group || snd != sound)
            return;
        seconds = secs;
        wave->setPeaks (p, secs);
        if (secs > 0 && ! ready)                     // ED1 : la duree est connue : on peut regler
        {
            ready = true;
            source = secs / opened.factor();
            fitFades();
            showTempo();
            editChanged();                           // Start, End ou Reverse changes depuis : le son est refait
        }
        else if (secs > 0 && ready && heard.neutral())
            source = secs;                           // ED2 : revenu a l'original (un pad passe en mode Audio le lit en entier)
        refreshText();
    });
    if (hasSample)
        engine.requestPeaks (group, sound);
    refreshText();
    setStyleSheet ("QSpinBox:disabled, QDoubleSpinBox:disabled, QPushButton:disabled { background: #17171c; color: #55555e; }");
    resize (860, 410);
}

void LoopDialog::apply()
{
    engine.setLoop (group, sound, state.playMode[slot] >= session::State::Loop, state.loopStart[slot], state.loopEnd[slot]);
    refreshText();
}

void LoopDialog::refreshText()
{
    if (seconds <= 0)
    {
        info->setText (QString());
        return;
    }
    const double s = state.loopStart[slot] * seconds, e = state.loopEnd[slot] * seconds;
    info->setText (tr ("%1  start %2 s   end %3 s   played %4 s (file %5 s)")
                       .arg (state.playMode[slot] >= session::State::Loop ? tr ("Loop") : tr ("Played zone"))
                       .arg (s, 0, 'f', 3).arg (e, 0, 'f', 3).arg (e - s, 0, 'f', 3).arg (seconds, 0, 'f', 3));
}

void LoopDialog::notePlayed (int note, bool down)
{
    if (seconds <= 0)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int mode = state.playMode[slot];
    if (mode == session::State::LoopSP)              // Loop SP : un appui lance, le suivant arrete
    {
        if (! down)
            return;
        if (running && releasedMs < 0)
        {
            releasedMs = now;
            return;
        }
    }
    else if (! down)
    {
        if (running && releasedMs < 0)
            releasedMs = now;
        return;
    }
    if (note < 0)
        note = state.pitched (group, sound, session::defaultNote (sound));
    ratio = std::pow (2.0, (note - session::defaultNote (sound)) / 12.0);
    startedMs = now;
    releasedMs = -1;
    gateMs = 0;
    running = true;
    playTimer->start();
    tickPlayhead();
}

void LoopDialog::notePlayedFor (int ms)
{
    notePlayed (-1, true);
    gateMs = ms;
}

void LoopDialog::tickPlayhead()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int mode = state.playMode[slot];
    const bool oneShot = mode == session::State::OneShot;
    if (gateMs > 0 && releasedMs < 0 && now - startedMs >= gateMs)
        releasedMs = startedMs + gateMs;             // note du pattern : relachee apres sa duree
    // Apres le relachement : encore le temps du release (sauf One-shot, qui va au bout)
    if (! oneShot && releasedMs >= 0 && now - releasedMs > (mode == session::State::LoopSP ? 0 : state.releaseMs[slot].load()))
        running = false;
    const double a = state.loopStart[slot], b = state.loopEnd[slot];
    const double zone = std::max (0.001, (b - a) * seconds);          // secondes de la zone
    double t = (now - startedMs) / 1000.0 * ratio;                    // secondes lues dans le fichier
    if (t >= zone)
    {
        if (mode >= session::State::Loop)
            t = std::fmod (t, zone);                 // boucle : retour au Start
        else if (mode == session::State::Gate && zone > 0.2)
            t = 0.55 * zone + std::fmod (t - 0.55 * zone, 0.40 * zone);   // tenue : boucle douce (comme le moteur)
        else
            running = false;                         // fin de la zone
    }
    if (! running)
    {
        playTimer->stop();
        wave->setPlayhead (-1);
        return;
    }
    // Reverse aussi : le moteur retourne le fichier, puis lit de Start a End ; la forme d'onde affichee est deja retournee
    // (corrige avec l'ED2 : le curseur allait de End vers Start)
    wave->setPlayhead ((float) (a + t / seconds));
}

// ------------------------------------------------------------------------------- ED1 : Normalize, Fade In, Fade Out

session::SoundEdit LoopDialog::wanted() const
{
    session::SoundEdit e;
    e.original = opened.original;
    e.normalize = normalize->isChecked();
    e.tune = tuneBox->value();
    if (stretch->isChecked() && source > 0)          // ED2
    {
        e.bars = byBars ? bars : 0;
        e.bpm = soundBpm();
        e.newBpm = newBpmBox->value();
        // Un pad ne lit que 30 s (10 minutes en modes Audio) : on etire ce qu'il lit, sinon Start et End ne tomberaient plus au meme endroit
        if (! e.sameLength() && source > longest() - 0.1)
            e.limit = source;
    }
    const double out = source * e.factor();
    e.from = state.loopStart[slot] * out;
    e.to = state.loopEnd[slot] * out;
    e.fadeIn = fadeIn;
    e.fadeOut = fadeOut;
    if (state.soundReverse[slot])                    // le moteur retourne le fichier : la fin du son est au debut du fichier
    {
        e.from = std::exchange (e.to, out - e.from);
        e.from = out - e.from;
        std::swap (e.fadeIn, e.fadeOut);
    }
    return e;
}

bool LoopDialog::needsProject() const
{
    if (! editable || ! ready || ! stillOurs())
        return false;
    const auto e = wanted();
    return ! e.neutral() && ! e.sameSound (opened);
}

// ------------------------------------------------------------------------------- ED2 : Stretch, Tune

void LoopDialog::setTempo (double tempo)
{
    projectBpm = tempo;
    if (opened.newBpm <= 0)
    {
        const QSignalBlocker b (newBpmBox);
        newBpmBox->setValue (tempo);
    }
    showTempo();
}

double LoopDialog::longest() const { return state.isAudio (group, sound) ? session::State::kAudioMaxSeconds : 30; }

double LoopDialog::zoneSource() const
{
    return std::max (0.0, (double) (state.loopEnd[slot] - state.loopStart[slot]) * source);
}

double LoopDialog::soundBpm() const
{
    return byBars ? bars * 240 / std::max (0.001, zoneSource()) : bpm;
}

double LoopDialog::outSeconds() const
{
    session::SoundEdit e;
    if (stretch->isChecked())
    {
        e.bpm = soundBpm();
        e.newBpm = newBpmBox->value();
    }
    return source * e.factor();
}

void LoopDialog::firstBars()
{
    byBars = true;
    double best = 1e9;
    for (double n = 0.25; n <= 128; n *= 2)
        if (const double far = std::abs (std::log2 (std::max (1e-6, n * 240 / std::max (0.001, zoneSource()) / newBpmBox->value()))); far < best)
        {
            best = far;
            bars = n;
        }
}

void LoopDialog::showTempo()
{
    const bool on = editable && ready;
    stretch->setEnabled (on);
    tuneBox->setEnabled (on);
    for (QDoubleSpinBox* box : { barsBox, bpmBox, newBpmBox })
        box->setEnabled (on && stretch->isChecked());
    projectTempo->setText (tr ("= Project (%1)").arg (projectBpm));
    projectTempo->setEnabled (on && stretch->isChecked() && std::abs (newBpmBox->value() - projectBpm) > 0.004);
    if (on && guess)
        firstBars();
    if (on && soundBpm() > 0)
    {
        const QSignalBlocker b1 (barsBox), b2 (bpmBox);
        barsBox->setValue (byBars ? bars : bpm * zoneSource() / 240);
        bpmBox->setValue (soundBpm());
    }
}

void LoopDialog::fitFades()
{
    if (outSeconds() > 0)
    {
        const double zone = std::max (0.0, (state.loopEnd[slot] - state.loopStart[slot]) * outSeconds());
        fadeIn = std::clamp (fadeIn, 0.0, zone);
        fadeOut = std::clamp (fadeOut, 0.0, zone - fadeIn);
    }
    showFades();
}

void LoopDialog::showFades()
{
    const bool on = editable && ready;
    for (int side = 0; side < 2; ++side)
    {
        const QSignalBlocker b (fadeBoxes[side]);
        fadeBoxes[side]->setValue ((int) std::lround ((side == 0 ? fadeIn : fadeOut) * 1000));
        fadeBoxes[side]->setEnabled (on);
    }
    normalize->setEnabled (on);
    original->setEnabled (on && ! wanted().neutral());
    const double out = outSeconds();
    wave->setFades (out > 0 ? (float) (fadeIn / out) : 0, out > 0 ? (float) (fadeOut / out) : 0, on);
}

void LoopDialog::say (const QString& text, bool error)
{
    editInfo->setText (text);
    editInfo->setToolTip (text);
    editInfo->setStyleSheet (error ? "color: #ff9040;" : QString());
}

void LoopDialog::editChanged()
{
    if (! editable || ! ready)
        return;
    showFades();
    if (wanted().sameSound (pending ? asked : heard))
        soon->stop();
    else
        soon->start();
}

void LoopDialog::render()
{
    soon->stop();
    auto e = wanted();
    if (pending)
        engine.renderSound (0);
    pending = false;
    if (! stillOurs() || e.sameSound (heard))
        return;
    say ({}, false);
    if (e.sameSound (opened))                        // comme a l'ouverture : rien a refaire
        return put (opened, openedFile);
    if (e.neutral())
        return put (e, e.original);
    if (! e.sameLength() && source * e.factor() > longest() + 0.01)   // ED2 : le pad couperait la fin
        return say (state.isAudio (group, sound) ? tr ("Not done: longer than 10 minutes")
                                                 : tr ("Not done: longer than 30 s. Set this pad to Audio first (Sound tab, Play)"), true);
    e.file = trialFile ? trialFile() : QString();
    if (e.file.isEmpty())
        return say (tr ("Not done: %1").arg (tr ("cannot write in the temporary folder")), true);
    asked = e;
    static int ids = 0;
    renderId = ++ids;
    pending = true;
    news.start();
    say (tr ("Working..."), false);
    engine.renderSound (renderId, e, e.file);
}

void LoopDialog::put (const session::SoundEdit& e, const QString& file)
{
    heard = e;
    heardFile = file;
    if (! stillOurs())
        return;
    engine.setSample (group, sound, file, session::defaultNote (sound), state.isAudio (group, sound) ? session::State::kAudioMaxSeconds : 30);
    apply();                                         // Start et End apres le fichier
    engine.requestPeaks (group, sound);
}

void LoopDialog::keyPressEvent (QKeyEvent* e)
{
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && qobject_cast<QAbstractSpinBox*> (focusWidget()))
        return;
    QDialog::keyPressEvent (e);
}

void LoopDialog::accept()
{
    if (editable && ready && stillOurs())
    {
        if (! wanted().sameSound (pending ? asked : heard))
            render();
        if (pending)                                 // presque fini : la fenetre se ferme toute seule
        {
            closing = true;
            return;
        }
        if (! wanted().sameSound (heard) || (needsProject() && beforeKeep && ! beforeKeep()))
        {
            closing = false;
            return;
        }
    }
    QDialog::accept();
}

void LoopDialog::reject()
{
    soon->stop();
    if (pending)
        engine.renderSound (0);
    pending = closing = false;
    if (! stillOurs())                               // ED1 : un autre son est sur ce pad : ses reglages restent
        return QDialog::reject();
    if (heardFile != openedFile)
    {
        heard = opened;
        heardFile = openedFile;
        engine.setSample (group, sound, openedFile, session::defaultNote (sound), state.isAudio (group, sound) ? session::State::kAudioMaxSeconds : 30);
    }
    state.playMode[slot] = oldMode;
    state.loopStart[slot] = oldStart;
    state.loopEnd[slot] = oldEnd;
    apply();
    QDialog::reject();
}
