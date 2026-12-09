// Fuzzy John DAW Pulses — fenetre Settings. Licence : GPLv3.
#include "settings_dialog.h"
#include "engine_link.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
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
    tabs->addTab (audioPage, tr ("Audio"));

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
    at < 0 ? tabs->addTab (page, title) : tabs->insertTab (at, page, title);
}

void SettingsDialog::showPage (const QString& title)
{
    for (int i = 0; i < tabs->count(); ++i)
        if (tabs->tabText (i) == title)
            tabs->setCurrentIndex (i);
}
