// Fuzzy John DAW Pulses — fenetre Settings. Licence : GPLv3.
#include "settings_dialog.h"
#include "engine_link.h"
#include "session.h"

#include <QScreen>
#include <QScrollArea>
#include <QAbstractItemView>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QPushButton>
#include <QLabel>
#include <QSettings>
#include <QTabWidget>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog (EngineLink& e, QWidget* parent) : QDialog (parent), engine (e)
{
    setWindowTitle (tr ("Settings"));
    setMinimumSize (620, 460);
    tabs = new QTabWidget;

    // --- Audio
    auto* audioPage = new QWidget;
    auto* audioCol = new QVBoxLayout (audioPage);
    auto* form = new QFormLayout;
    output = new QComboBox;
    input = new QComboBox;
    rate = new QComboBox;
    buffer = new QComboBox;
    info = new QLabel;
    info->setWordWrap (true);
    info->setObjectName ("hint");
    // lot 5 (09/12) : etat du moteur (avant dans la vue Status), au-dessus du formulaire : dans une
    // ligne du formulaire, le style du Mac le gardait a sa largeur et coupait la 2e ligne du texte
    engineStatus = new QLabel;
    engineStatus->setWordWrap (true);
    engineStatus->setStyleSheet ("font-weight: bold;");
    engineStatus->setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* statusRow = new QHBoxLayout;
    auto* statusTitle = new QLabel (tr ("Status"));
    statusRow->addWidget (statusTitle, 0, Qt::AlignTop);
    statusRow->addSpacing (12);
    statusRow->addWidget (engineStatus, 1);
    audioCol->addLayout (statusRow);
    audioCol->addSpacing (14);                    // une ligne vide avant les reglages
    audioCol->addLayout (form);
    audioCol->addStretch (1);
    form->addRow (tr ("Output"), output);
    input->setToolTip (tr ("Kept for sampling (coming later)"));
    form->addRow (tr ("Input"), input);
    form->addRow (tr ("Sample rate"), rate);
    form->addRow (tr ("Buffer"), buffer);
    form->addRow (info);
    // V6u : effet coupe (bypass, bouton FX, scene) : sa queue de reverb / delay sonne jusqu'au bout,
    // ou s'arrete net (comme avant). Reglage de l'ordinateur (QSettings), pas du projet.
    fxTails = new QComboBox;
    fxTails->setObjectName ("fxTails");
    fxTails->addItems ({ tr ("Ring out"), tr ("Cut") });
    fxTails->setMinimumWidth (140);
    fxTails->setCurrentIndex (fxTailsRingOut() ? 0 : 1);
    fxTails->setToolTip (tr ("When an effect is switched off (bypass, FX button, scene):\n"
                             "Ring out = its reverb or delay tail fades out naturally.\nCut = it stops at once."));
    connect (fxTails, &QComboBox::activated, this, [this] (int i)
    {
        QSettings().setValue ("audio/fxTails", i == 0);
        engine.setFxTails (i == 0);
    });
    form->addRow (tr ("FX tails"), fxTails);
    // E3 (24/12) : le metronome sur sa propre sortie (un casque, par exemple). Reglage de l'ordinateur.
    clickOut = new QComboBox;
    clickOut->setObjectName ("clickOut");
    clickOut->setMinimumWidth (220);
    clickOut->setToolTip (tr ("Where the metronome plays. Main = with everything else.\n"
                              "If the audio device does not have these outputs, it plays on Main.\n"
                              "Groups and sounds: OUT, under each channel of the Mixer."));
    connect (clickOut, &QComboBox::activated, this, [this] (int i)
    {
        QSettings().setValue ("audio/clickOut", clickOut->itemData (i).toInt());
        if (clickOutChosen)
            clickOutChosen (clickOut->itemData (i).toInt());
    });
    form->addRow (tr ("Metronome output"), clickOut);
    // D1 (26/12, choix 1a 2a) : longs fichiers de Multi Audio et de Songs. Reglage de l'ordinateur, pas du projet
    longFiles = new QComboBox;
    longFiles->setObjectName ("longFiles");
    longFiles->addItems ({ tr ("In memory"), tr ("From disk (WAV, AIFF)") });
    longFiles->setMinimumWidth (220);
    longFiles->setCurrentIndex (streamFromDisk() ? 1 : 0);
    longFiles->setToolTip (tr ("Audio blocks of Multi Audio and Songs, and pads in Audio or Audio SP mode.\n\n"
                               "In memory = every file is read whole, about 21 MB per stereo minute. Nothing depends on the disk while you play.\n\n"
                               "From disk = the long WAV and AIFF files (more than 32 MB in memory, about 1 min 30 in stereo) are read while they play,\n"
                               "3 seconds ahead. Much less memory, but the disk must stay connected and be fast enough: try it in a rehearsal first.\n\n"
                               "MP3, AAC, FLAC, Ogg and other compressed files always stay in memory: they cannot be read quickly from any place.\n"
                               "To save memory, use Convert to WAV, below: your files are not changed.\n"
                               "Pads with Reverse, pads in the other modes and instruments also stay in memory."));
    connect (longFiles, &QComboBox::activated, this, [this] (int i)
    {
        QSettings().setValue ("audio/diskStream", i == 1);
        if (diskChosen)
            diskChosen (i == 1);
        refreshDisk();
    });
    form->addRow (tr ("Long audio files"), longFiles);
    longFilesInfo = new QLabel;
    longFilesInfo->setObjectName ("longFilesInfo");
    longFilesInfo->setWordWrap (true);
    longFilesInfo->setStyleSheet ("color: #96969e;");
    form->addRow (QString(), longFilesInfo);
    convertButton = new QPushButton (tr ("Convert to WAV..."));   // D3 : montre seulement s'il y a de longs fichiers compresses
    convertButton->setObjectName ("convertToWav");
    convertButton->setAutoDefault (false);
    connect (convertButton, &QPushButton::clicked, this, [this] { if (convertAsked) convertAsked(); });
    form->addRow (QString(), convertButton);
    connect (&engine, &EngineLink::diskChanged, this, &SettingsDialog::refreshDisk);
    refreshDisk();
    // V6y11 : boucles (Loop SP, Audio SP) encore en marche quand on ouvre un projet ou un nouveau
    projectLoops = new QComboBox;
    projectLoops->setObjectName ("projectLoops");
    projectLoops->addItems ({ tr ("Stop"), tr ("Keep playing") });
    projectLoops->setMinimumWidth (140);
    projectLoops->setCurrentIndex (keepLoopsOnOpen() ? 1 : 0);
    projectLoops->setToolTip (tr ("When a project opens (Open, Open Recent, New):\n"
                                  "Stop = every sound is cut.\n"
                                  "Keep playing = running SP loops go on, for a transition; STOP or PANIC stops them.\n"
                                  "(a loop played by a plugin can stop: its plugin is replaced)"));
    connect (projectLoops, &QComboBox::activated, this, [] (int i) { QSettings().setValue ("audio/keepLoops", i == 1); });
    form->addRow (tr ("Loops when a project opens"), projectLoops);
    addPage (audioPage, tr ("Audio"));

    // Les autres pages (General, Layout, Colors, Keys, MIDI, Hardware) : ajoutees par la fenetre principale

    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Close);
    connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    auto* col = new QVBoxLayout (this);
    col->addWidget (tabs);
    col->addWidget (buttons);

    for (auto* box : { output, input, rate, buffer })
        connect (box, &QComboBox::activated, this, &SettingsDialog::apply);   // applique tout de suite
    connect (&engine, &EngineLink::stateChanged, this, &SettingsDialog::refresh);
    refresh();
}

bool fxTailsRingOut()
{
    return QSettings().value ("audio/fxTails", true).toBool();
}

bool streamFromDisk()
{
    return QSettings().value ("audio/diskStream", false).toBool();
}

void SettingsDialog::refreshDisk()
{
    const auto& d = engine.diskState();
    QStringList text;
    if (! streamFromDisk())
        text << tr ("Every audio file is read whole. Uses more memory, safest on stage.");
    else
    {
        text << (d.files > 0 ? tr ("%n file(s) read from disk, %1 MB of memory saved.", "", d.files).arg (d.savedMB, 0, 'f', 0)
                             : tr ("No long WAV or AIFF file in this project now."));
        QStringList names;
        for (const QString& file : d.compressed)
            names << QFileInfo (file).fileName();
        if (! d.compressed.isEmpty())
            text << tr ("Still in memory, because they are compressed: %1. Convert them to WAV to save memory (only when playback is stopped).").arg (names.join (", "));
        if (! d.lost.isEmpty())
            text << tr ("Not found (disk unplugged?): %1").arg (d.lost.join (", "));
    }
    longFilesInfo->setText (text.join ("\n"));
    const bool playing = isPlaying && isPlaying();
    convertButton->setVisible (streamFromDisk() && ! d.compressed.isEmpty());
    convertButton->setEnabled (! playing);
    convertButton->setText (playing ? tr ("Convert to WAV... (press Stop first)") : tr ("Convert to WAV..."));   // D3a1
    convertButton->setToolTip (playing ? tr ("You can convert only when playback is stopped: press Stop first.") : tr ("Makes WAV files in the project folder. Your original files are not changed."));
}

bool keepLoopsOnOpen()
{
    return QSettings().value ("audio/keepLoops", false).toBool();
}

void SettingsDialog::refresh()
{
    const AudioState& a = engine.state();
    const QSignalBlocker b1 (output), b2 (input), b3 (rate), b4 (buffer);
    output->clear();
    output->addItems (a.outputs);
    output->setCurrentText (a.device);
    input->clear();
    input->addItem (tr ("(none)"));
    input->addItems (a.inputs);
    input->setCurrentText (QSettings().value ("input").toString());
    rate->clear();
    for (int r : a.rates)
        rate->addItem (QString ("%1 Hz").arg (r), r);
    rate->setCurrentIndex (rate->findData ((int) a.rate));
    buffer->clear();
    for (int s : a.buffers)
        buffer->addItem (tr ("%1 samples (%2 ms)").arg (s).arg (a.rate > 0 ? s * 1000.0 / a.rate : 0, 0, 'f', 1), s);
    buffer->setCurrentIndex (buffer->findData (a.buffer));
    using session::State;
    const int click = QSettings().value ("audio/clickOut", 0).toInt(), pairs = std::clamp (std::max ((int) a.channels.size() / 2, click % State::kBoth + 1), 2, State::kPairs);
    QStringList names;
    QList<int> outs { 0 };
    for (int p = 1; p < pairs; ++p)
        outs << p << State::kBoth + p;
    for (int p : outs)
        names << (outputName ? outputName (p) : QString::number (p));
    if (names != clickNames)                      // (pas pendant que la liste est ouverte)
    {
        clickNames = names;
        const QSignalBlocker b5 (clickOut);
        clickOut->clear();
        for (int k = 0; k < names.size(); ++k)
            clickOut->addItem (names[k], outs[k]);
    }
    if (! clickOut->view()->isVisible())
        clickOut->setCurrentIndex (clickOut->findData (click));
    info->setText (a.valid()
        ? tr ("Total latency: %1 ms. Smaller buffer = less latency, but more risk of dropouts (%2 so far).")
              .arg (a.latencyMs, 0, 'f', 1).arg (a.xruns)
        : tr ("Audio engine not running."));
}

void SettingsDialog::apply()
{
    const QString in = input->currentIndex() > 0 ? input->currentText() : QString();
    engine.setAudio (output->currentText(), in, rate->currentData().toInt(), buffer->currentData().toInt());
    QSettings s;
    s.setValue ("output", output->currentText());
    s.setValue ("input", in);
}

void SettingsDialog::showPage (int index)
{
    tabs->setCurrentIndex (index);
}

void SettingsDialog::addPage (QWidget* page, const QString& title, int at)
{
    // 23/12 : chaque page dans une zone qui defile : fenetre plus petite que la page = une barre, plus de lignes ecrasees
    auto* scroll = new QScrollArea;
    scroll->setWidget (page);
    scroll->setWidgetResizable (true);
    scroll->setFrameShape (QFrame::NoFrame);
    at < 0 ? tabs->addTab (scroll, title) : tabs->insertTab (at, scroll, title);
}

QSize SettingsDialog::sizeToFit() const
{
    // La place de la plus grande page (jamais plus que l'ecran)
    QSize need (1030, 600);
    for (int i = 0; i < tabs->count(); ++i)
        if (auto* scroll = qobject_cast<QScrollArea*> (tabs->widget (i)))
        {
            QWidget* page = scroll->widget();
            page->ensurePolished();
            const QSize s = page->sizeHint().expandedTo (page->minimumSizeHint());
            need = need.expandedTo (s + QSize (60, 130));   // onglets, bouton Close, marges
        }
    const QScreen* on = parentWidget() ? parentWidget()->screen() : screen();
    return on ? need.boundedTo (on->availableSize() - QSize (40, 60)) : need;
}

void SettingsDialog::openToFit()
{
    const QSize fit = sizeToFit(), kept = QSettings().value ("settings/size").toSize();
    const QScreen* on = parentWidget() ? parentWidget()->screen() : screen();
    resize (kept.isValid() && on ? kept.boundedTo (on->availableSize()) : fit);
}

void SettingsDialog::done (int result)
{
    if (size() != sizeToFit())                       // agrandie ou reduite a la main : gardee pour la prochaine fois
        QSettings().setValue ("settings/size", size());
    else
        QSettings().remove ("settings/size");
    QDialog::done (result);
}

void SettingsDialog::showPage (const QString& title)
{
    for (int i = 0; i < tabs->count(); ++i)
        if (tabs->tabText (i) == title)
            tabs->setCurrentIndex (i);
}
