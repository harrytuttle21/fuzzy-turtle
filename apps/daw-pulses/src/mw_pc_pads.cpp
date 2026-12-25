// Fuzzy John DAW Pulses — fenetre principale : jouer les 16 pads avec le clavier de l'ordinateur (RC4b2).
// Choix « Notes / Pads » a cote de PC KEYS. En Pads, 4 rangees de 4 touches = les pads, comme a l'ecran :
// AZERTY : W X C V = pads 1-4, Q S D F = 5-8, A Z E R = 9-12, 1 2 3 4 = 13-16. Licence : GPLv3.
#include "main_window_local.h"

namespace
{
const char* const kPadKeysAzerty = "WXCVQSDFAZER1234";
const char* const kPadKeysQwerty = "ZXCVASDFQWER1234";
}

bool MainWindow::pcPadsOn() const
{
    return pcPads && keysButton && keysButton->isChecked();
}

int MainWindow::padOfPcKey (const QKeyEvent* e) const
{
    // 0 = cette touche n'est pas un pad. Rangee du haut en AZERTY : & é " ' sans Maj
    if (e->modifiers() & Qt::KeypadModifier)
        return 0;
    const bool qwerty = layoutBox->currentText() == "QWERTY";
    int key = e->key();
    static const int top[2][4] { { Qt::Key_Ampersand, Qt::Key_Eacute, Qt::Key_QuoteDbl, Qt::Key_Apostrophe },
                                 { Qt::Key_Exclam, Qt::Key_At, Qt::Key_NumberSign, Qt::Key_Dollar } };
    for (int i = 0; i < 4; ++i)
        if (key == top[qwerty ? 1 : 0][i])
            key = Qt::Key_1 + i;
    if (key <= 0 || key > 127)
        return 0;
    const char* keys = qwerty ? kPadKeysQwerty : kPadKeysAzerty;
    const char* pos = std::strchr (keys, (char) key);
    return pos ? int (pos - keys) + 1 : 0;
}

void MainWindow::pcPad (int pad, bool down)
{
    // Comme un pad frappe en MIDI (« Play the pads ») : Note Repeat, REC, Loop SP, modes Keyboard / Chords...
    if (pad < 1 || pad > 16 || pcPadDown[(size_t) pad] == down)
        return;
    pcPadDown[(size_t) pad] = down;
    playPad (pad, down ? std::max (1, state.velocity.load()) : 0, down);
    loopDialogPad (pad, down);
    pads->flash (pad, down);
    if (down && ! padKeyboard && ! arpPageOpen())
        selectSound (pad);
}

void MainWindow::releasePcPads()
{
    for (int p = 1; p <= 16; ++p)
        pcPad (p, false);
}

void MainWindow::setPcPads (bool on)
{
    if (pcPads == on)
        return;
    releaseAllKeys();                                // rien ne reste tenu d'un mode a l'autre
    pcPads = on;
    QSettings().setValue ("pcKeysPads", on);
    updateKeyLabels();
    emit pcPadsChanged (on);
    statusBar()->showMessage (on ? tr ("Computer keys: the 16 pads") : tr ("Computer keys: notes of the selected sound"), 2500);
}

void MainWindow::updatePcPadLabels()
{
    std::array<QString, 16> l {};
    if (pcPadsOn())
        for (int i = 0; i < 16; ++i)
            l[(size_t) i] = QChar ((layoutBox->currentText() == "QWERTY" ? kPadKeysQwerty : kPadKeysAzerty)[i]);
    pads->setKeyLabels (l);
}

QComboBox* MainWindow::makePcModeBox()
{
    auto* box = new QComboBox;
    box->setObjectName ("pcMode");
    box->addItems ({ tr ("Notes"), tr ("Pads") });
    box->setCurrentIndex (pcPads ? 1 : 0);
    fitCombo (box);
    box->setFocusPolicy (Qt::ClickFocus);
    box->setToolTip (tr ("What the computer keys play:\n"
                         "Notes = the selected sound, like a piano\n"
                         "Pads = the 16 pads, 4 rows of 4 keys (the letters are shown on the pads)"));
    connect (box, &QComboBox::activated, box, [this, box] (int i) { setPcPads (i == 1); box->clearFocus(); });
    connect (this, &MainWindow::pcPadsChanged, box, [box] (bool on) { box->setCurrentIndex (on ? 1 : 0); });
    return box;
}
