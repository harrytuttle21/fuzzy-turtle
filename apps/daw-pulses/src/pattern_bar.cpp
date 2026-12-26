// Barre PATTERNS / SCENES : voir pattern_bar.h
#include "pattern_bar.h"

#include <QResizeEvent>
#include "plugins.h"

#include <QFileInfo>

#include <QAbstractItemView>
#include <algorithm>
#include <QApplication>
#include <QComboBox>
#include <QDrag>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QFontMetrics>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QPixmap>
#include <QIcon>
#include <QMessageBox>
#include <QPushButton>

using namespace session;

namespace {
QString groupKey (int g) { return g < 8 ? QString (QChar ('A' + g)) : QString (QChar ('A' + g - 8)) + "2"; }
QString css (const QColor& c) { return c.name(); }
}

PatternBar::PatternBar (seq::Sequencer& seqr, const session::State& st, QWidget* parent)
    : QWidget (parent), sequencer (seqr), state (st)
{
    auto* grid = new QGridLayout (this);
    grid->setContentsMargins (6, 2, 6, 2);
    grid->setHorizontalSpacing (3);
    grid->setVerticalSpacing (3);
    patTitle = new QLabel;
    sceneTitle = new QLabel (tr ("SCENES"));
    for (auto* l : { patTitle, sceneTitle })
    {
        l->setObjectName ("section");
    }
    // Largeur fixe (le nom de groupe le plus long) : le reste de la barre ne bouge plus
    {
        QFont f = font();
        f.setBold (true);
        const int w = QFontMetrics (f).horizontalAdvance ("PATTERNS H2 WWWWWWWW") + 12;
        for (auto* l : { patTitle, sceneTitle })
            l->setFixedWidth (std::max (160, w));
    }
    grid->addWidget (sceneTitle, 0, 0);              // scenes en haut, patterns dessous
    grid->addWidget (patTitle, 1, 0);
    sceneTitle->setToolTip (tr ("SCENES: click = launch \u00B7 empty = new empty scene \u00B7 right-click = more (store what plays, rename...)"));
    patTitle->setToolTip (tr ("PATTERNS of the chosen group: click = play, click again = off \u00B7 empty = new \u00B7 right-click = more"));
    auto slotButton = [this] (bool scene, int k)
    {
        auto* b = new QPushButton;
        b->setFocusPolicy (Qt::NoFocus);
        b->setMinimumWidth (34);
        b->setFixedHeight (24);
        b->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);   // RC4b2c : cases egales, quel que soit le nom
        b->setContextMenuPolicy (Qt::CustomContextMenu);
        connect (b, &QPushButton::clicked, this, [this, scene, k]
        {
            if (! scene && patternClicked)
                patternClicked();
            scene ? chooseScene (sceneBank * seq::kSlotsPerBank + k) : choosePattern (patternBank * seq::kSlotsPerBank + k);
        });
        connect (b, &QPushButton::customContextMenuRequested, this, [this, b, scene, k] (const QPoint& p)
        {
            scene ? sceneMenu (sceneBank * seq::kSlotsPerBank + k, b->mapToGlobal (p))
                  : patternMenu (patternBank * seq::kSlotsPerBank + k, b->mapToGlobal (p));
        });
        return b;
    };
    for (int k = 0; k < seq::kSlotsPerBank; ++k)
    {
        patButtons << slotButton (false, k);
        sceneButtons << slotButton (true, k);
        grid->addWidget (sceneButtons.last(), 0, 1 + k);
        grid->addWidget (patButtons.last(), 1, 1 + k);
        makeDraggable (patButtons.last(), k);        // V6y12
    }
    for (int k = 0; k < seq::kSlotsPerBank; ++k)     // RC4b2c : elles se partagent toute la place, a parts egales
        grid->setColumnStretch (1 + k, 1);
    setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Preferred);
    // Banques (4 x 16) et OFF (le groupe se tait)
    patBankButton = new QPushButton;
    sceneBankButton = new QPushButton;
    for (auto* b : { patBankButton, sceneBankButton })
    {
        b->setFocusPolicy (Qt::NoFocus);
        b->setFixedHeight (24);
        b->setFixedWidth (80);
        b->setToolTip (tr ("Bank: 16 slots each, 4 banks"));
    }
    makeBankTarget (patBankButton, 1);               // V6y12
    connect (patBankButton, &QPushButton::clicked, this, [this] { patternBank = (patternBank + 1) % 4; refresh (true); });
    connect (sceneBankButton, &QPushButton::clicked, this, [this] { sceneBank = (sceneBank + 1) % 4; refresh (true); });
    grid->addWidget (sceneBankButton, 0, 17);       // scenes en haut, patterns dessous
    grid->addWidget (patBankButton, 1, 17);
    // Listes deroulantes : toutes les scenes / tous les patterns du groupe, et renommer
    sceneList = new QComboBox;
    patList = new QComboBox;
    for (auto* c : { sceneList, patList })
    {
        c->setFocusPolicy (Qt::NoFocus);
        c->setFixedHeight (24);
        c->setFixedWidth (150);                      // largeur fixe : la barre ne bouge pas
        c->setSizeAdjustPolicy (QComboBox::AdjustToMinimumContentsLengthWithIcon);
        c->view()->setMinimumWidth (220);             // la liste ouverte, elle, est large
    }
    sceneList->setToolTip (tr ("All the scenes: choose one to launch it"));
    patList->setToolTip (tr ("All the patterns of this group: choose one to play it"));
    connect (sceneList, &QComboBox::activated, this, [this] (int k)
    {
        const int i = sceneList->itemData (k).toInt();
        if (i >= 0)
        {
            sceneBank = i / seq::kSlotsPerBank;
            chooseScene (i);
        }
    });
    connect (patList, &QComboBox::activated, this, [this] (int k)
    {
        const int i = patList->itemData (k).toInt();
        if (i >= 0)
        {
            patternBank = i / seq::kSlotsPerBank;
            if (patternClicked)
                patternClicked();
            if (i != sequencer.currentPattern (state.group) || sequencer.groupOff (state.group))
                choosePattern (i);
        }
    });
    auto renameButton = [] (const QString& tip)
    {
        auto* b = new QPushButton (tr ("Name"));
        b->setFocusPolicy (Qt::NoFocus);
        b->setFixedHeight (24);
        b->setToolTip (tip);
        return b;
    };
    auto* sceneRename = renameButton (tr ("Rename the current scene"));
    auto* patRename = renameButton (tr ("Rename the chosen pattern"));
    connect (sceneRename, &QPushButton::clicked, this, [this]
    {
        if (sequencer.currentScene() >= 0)
            renameScene (sequencer.currentScene());
        else
            emit message ("Launch a scene first");
    });
    connect (patRename, &QPushButton::clicked, this, [this] { renamePattern (state.group, sequencer.currentPattern (state.group)); });
    grid->addWidget (sceneList, 0, 18);
    grid->addWidget (sceneRename, 0, 19);
    grid->addWidget (patList, 1, 18);
    grid->addWidget (patRename, 1, 19);
    refresh (true);
}

QString PatternBar::patternLabel (int g, int index) const
{
    const QString name = QString::fromStdString (sequencer.patternName (g, index));
    return name.isEmpty() ? QString::number (index + 1) : name;
}

QString PatternBar::listName (int index, const QString& given, const QString& automatic)
{
    return namesOnly && ! given.isEmpty() ? given
                                          : QString ("%1  %2").arg (index + 1, 2).arg (given.isEmpty() ? automatic : given);
}

QString PatternBar::sceneLabel (const seq::Sequencer& s, int index)
{
    const QString name = QString::fromStdString (s.scene (index).name).trimmed();
    return namesOnly && ! name.isEmpty() ? name : QString ("S%1 %2").arg (index + 1).arg (name).trimmed();
}

QStringList PatternBar::nameLines (const QString& name, int width)
{
    const QString s = name.simplified();
    if (s.size() <= width)
        return { s };
    int cut = (int) s.lastIndexOf (' ', width);      // au dernier espace qui laisse une 1re ligne entiere
    if (cut <= 0)
        cut = width;
    return { s.left (cut).trimmed(), s.mid (cut).trimmed().left (width) };
}

// RC4b2c : le nom le plus entier possible dans la case : police normale, sinon plus petite, sinon coupe
QString PatternBar::fitName (QPushButton* b, const QString& text, bool bold)
{
    if (b->width() < 34 || ! isVisible())
        return {};
    QFont f = b->font();
    f.setBold (bold);
    const int room = b->width() - 10;
    if (QFontMetrics (f).horizontalAdvance (text) <= room)
    {
        b->setText (text);
        return {};
    }
    f.setPixelSize (10);
    b->setText (QFontMetrics (f).elidedText (text, Qt::ElideRight, room));
    return "QPushButton { font-size: 10px; }";
}

void PatternBar::resizeEvent (QResizeEvent* e)
{
    QWidget::resizeEvent (e);
    if (e->oldSize().width() != e->size().width())
        QTimer::singleShot (0, this, [this] { refresh (true); });
}

void PatternBar::showEvent (QShowEvent* e)
{
    QWidget::showEvent (e);
    QTimer::singleShot (0, this, [this] { refresh (true); });
}

QString PatternBar::patternName (const seq::Sequencer& s, int g, int index)
{
    const QString name = QString::fromStdString (s.patternName (g, index));
    return name.isEmpty() ? QString ("Pat%1").arg (index + 1) : name;
}

QString PatternBar::sceneName (const seq::Sequencer& s, int index)
{
    const QString name = QString::fromStdString (s.scene (index).name);
    return name.isEmpty() ? QString ("S%1").arg (index + 1) : name;
}

void PatternBar::storeScene (int index)
{
    seq::Scene sc = sequencer.scene (index);
    sc.used = true;
    sc.pattern = sequencer.currentCombo();
    sequencer.setScene (index, sc);
    sequencer.setCurrentScene (index);
    emit message (QString ("SCENE %1 stored").arg (index + 1));
    refresh (true);
    emit changed();
}

void PatternBar::renamePattern (int g, int index)
{
    if (! sequencer.hasPattern (g, index))
        return;
    bool ok = false;
    const QString name = QInputDialog::getText (this, tr ("Pattern name"), tr ("Name of pattern %1 (16 letters):").arg (index + 1),
                                                QLineEdit::Normal, QString::fromStdString (sequencer.patternName (g, index)), &ok);
    if (! ok)
        return;
    sequencer.setPatternName (g, index, name.trimmed().left (seq::Sequencer::kNameMax).toStdString());
    refresh (true);
    emit changed();
}

void PatternBar::renameScene (int index)
{
    seq::Scene sc = sequencer.scene (index);
    if (! sc.used)
        return;
    if (sc.locked)
    {
        emit message (QString ("SCENE %1 is locked").arg (index + 1));
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText (this, tr ("Scene name"), tr ("Name of scene %1 (16 letters):").arg (index + 1),
                                                QLineEdit::Normal, QString::fromStdString (sc.name), &ok);
    if (! ok)
        return;
    sc.name = name.trimmed().left (seq::Sequencer::kNameMax).toStdString();
    sequencer.setScene (index, sc);
    refresh (true);
    emit changed();
}

bool PatternBar::confirm (const QString& question, const QString& detail)
{
    QMessageBox box (QMessageBox::Question, tr ("Delete"), question, QMessageBox::Yes | QMessageBox::Cancel, this);
    if (! detail.isEmpty())
        box.setInformativeText (detail);
    box.setDefaultButton (QMessageBox::Cancel);      // Entree ne supprime rien
    return box.exec() == QMessageBox::Yes;
}

int PatternBar::freeSlot (int from) const
{
    for (int k = 1; k <= seq::kPatternSlots; ++k)
    {
        const int i = (from + k) % seq::kPatternSlots;
        if (! sequencer.hasPattern (state.group, i))
            return i;
    }
    return -1;
}

void PatternBar::refresh (bool force)
{
    const int g = state.group;
    const auto combo = sequencer.currentCombo();
    const int cur = sequencer.currentPattern (g), queued = sequencer.queuedPattern (g);
    const bool silent = sequencer.groupOff (g);
    const int sceneNow = sequencer.currentScene();
    // Signature de ce qui est affiche : on ne redessine que si elle change
    QString keyText = QString ("%1|%2|%3|%4|%5|%6|%7").arg (g).arg (cur).arg (queued).arg (silent).arg (sceneNow)
                          .arg (patternBank).arg (sceneBank);
    for (int k = 0; k < seq::kSlotsPerBank; ++k)
    {
        const int i = patternBank * seq::kSlotsPerBank + k;
        keyText += sequencer.hasPattern (g, i) ? QString::fromStdString (sequencer.patternName (g, i)) + "+" : "-";
        const seq::Scene sc = sequencer.scene (sceneBank * seq::kSlotsPerBank + k);
        keyText += sc.used ? QString::fromStdString (sc.name) + "*" : ".";
    }
    for (int v : combo)
        keyText += QString::number (v) + ",";
    if (! force && keyText == lastKey)
        return;
    lastKey = keyText;

    const QColor color = groupColor (g);
    patTitle->setText (tr ("PATTERNS %1").arg (session::groupTitle (state, g)));
    patTitle->setStyleSheet (QString ("QLabel { color: %1; } QToolTip { color: #f0f0f5; background: #202028; border: 1px solid #555; }").arg (css (color)));
    for (int k = 0; k < seq::kSlotsPerBank; ++k)
    {
        const int i = patternBank * seq::kSlotsPerBank + k;
        auto* b = patButtons[k];
        const bool exists = sequencer.hasPattern (g, i);
        const bool playingNow = exists && i == cur && ! silent;
        const bool waiting = i == queued;
        b->setText (exists ? patternLabel (g, i) : QString::number (i + 1));
        // Choisi mais eteint (silence) : seulement un cadre de la couleur du groupe
        const bool chosenOff = exists && i == cur && silent;
        QString style = playingNow ? QString ("QPushButton { background: %1; color: #ffffff; font-weight: bold; border: 2px solid %1; }").arg (css (color.darker (115)))
                      : chosenOff ? QString ("QPushButton { background: #1c1c22; color: %1; font-weight: bold; border: 2px solid %1; }").arg (css (color))
                      : exists ? QString ("QPushButton { background: #24242c; color: %1; border: 2px solid %2; }").arg (css (color.lighter (120)), css (color.darker (180)))
                               : QString ("QPushButton { background: #16161b; color: #555; border: 1px solid #2a2a32; }");
        style += "QPushButton { padding: 0px 2px; }"
                 "QToolTip { color: #f0f0f5; background: #202028; border: 1px solid #555; }";   // infobulle lisible
        if (waiting)                                 // en attente de la fin du pattern
            style += "QPushButton { border: 2px dashed #fc8c28; }";
        style += fitName (b, exists ? patternLabel (g, i) : QString::number (i + 1), playingNow || chosenOff);
        b->setStyleSheet (style);
        b->setToolTip (exists ? tr ("Pattern %1 %2 (%3 lines) \u00B7 click = play, again = off \u00B7 drag = move \u00B7 right-click = more")
                                    .arg (i + 1).arg (QString::fromStdString (sequencer.patternName (g, i)))
                                    .arg (sequencer.patternAt (g, i).length)
                              : tr ("Empty: click = new pattern"));
    }
    patBankButton->setText (tr ("Bank %1/4").arg (patternBank + 1));
    {
        // Listes : les patterns qui existent / les scenes rangees
        const QSignalBlocker b1 (patList), b2 (sceneList);
        patList->clear();
        for (int i = 0; i < seq::kPatternSlots; ++i)
            if (sequencer.hasPattern (g, i))
            {
                patList->addItem (listName (i, QString::fromStdString (sequencer.patternName (g, i)), patternName (sequencer, g, i)), i);
                if (i == cur)
                    patList->setCurrentIndex (patList->count() - 1);
            }
        sceneList->clear();
        sceneList->addItem (tr ("Scenes..."), -1);
        for (int i = 0; i < seq::kPatternSlots; ++i)
            if (sequencer.scene (i).used)
            {
                sceneList->addItem (listName (i, QString::fromStdString (sequencer.scene (i).name), sceneName (sequencer, i)), i);
                if (i == sceneNow)
                    sceneList->setCurrentIndex (sceneList->count() - 1);
            }
    }
    sceneBankButton->setText (tr ("Bank %1/4").arg (sceneBank + 1));
    for (int k = 0; k < seq::kSlotsPerBank; ++k)
    {
        const int i = sceneBank * seq::kSlotsPerBank + k;
        auto* b = sceneButtons[k];
        const seq::Scene sc = sequencer.scene (i);
        const QString label = sc.used && ! sc.name.empty() ? QString::fromStdString (sc.name) : QString ("S%1").arg (i + 1);
        b->setText (label);
        // Scene en cours : tant que ce qui joue lui correspond (sinon : cadre seulement)
        bool matches = sc.used;
        for (int gg = 0; sc.used && gg < session::kGroups; ++gg)
            matches &= sc.pattern[(size_t) gg] == seq::kFree || sc.pattern[(size_t) gg] == combo[(size_t) gg];
        const QString fit = fitName (b, label, i == sceneNow && matches);   // RC4b2c
        b->setStyleSheet (fit + QString (i == sceneNow && matches ? "QPushButton { background: #e8e8f0; color: #111; font-weight: bold; }"
                                 : i == sceneNow ? "QPushButton { background: #2c2c36; color: #e8e8f0; border: 2px solid #e8e8f0; }"
                                 : sc.used ? "QPushButton { background: #2c2c36; color: #e8e8f0; border: 1px solid #555; }"
                                           : "QPushButton { background: #16161b; color: #555; border: 1px solid #2a2a32; }")
                          + "QPushButton { padding: 0px 2px; }"
                            "QToolTip { color: #f0f0f5; background: #202028; border: 1px solid #555; }");
        QString tip;
        if (sc.used)
            for (int gg = 0; gg < session::kGroups; ++gg)
            {
                const int p = sc.pattern[(size_t) gg];
                if (p == seq::kFree)
                    continue;
                tip += QString ("%1:%2 ").arg (groupKey (gg), p == seq::kOff ? QString ("off") : QString::number (p + 1));
            }
        if (sc.used && sc.hasFx())                   // V6t : effets de la scene
        {
            QStringList fx;
            for (int line = 0; line < seq::kSceneFxChains; ++line)   // groupes, bus (BUS3a), master
            {
                const int c = seq::sceneFxAt (line), bus = seq::sceneFxBus (c);
                const QString voice = bus >= 0 ? state.busTitle (bus) : c < session::kGroups ? groupKey (c) : QString ("Master");
                if (sc.fx[(size_t) c] != seq::kFxKeep)
                    fx << QString ("%1 %2").arg (voice, sc.fx[(size_t) c] == seq::kFxOff ? "off" : "on");
                for (int k = 0; k < seq::kSceneFxSlots; ++k)   // V6t1 : « A Delay off »
                    if (const signed char v = sc.fxSlot[(size_t) c][(size_t) k]; v != seq::kFxKeep)
                    {
                        const QString& path = state.fxPath[(size_t) seq::sceneFxChain (c)][(size_t) k];
                        const QString name = path.isEmpty() ? QString ("fx%1").arg (k + 1) : plugins::nameOf (path);
                        fx << QString ("%1 %2 %3").arg (voice, name.isEmpty() ? QFileInfo (path).completeBaseName() : name,
                                                         v == seq::kFxOff ? "off" : "on");
                    }
            }
            tip += "\nFX: " + fx.join (", ");
        }
        b->setToolTip (sc.used ? tr ("Scene %1%3: %2").arg (i + 1).arg (tip.trimmed()).arg (sc.locked ? QString (" (locked)") : QString()) : tr ("Empty: click = new empty scene"));
    }
}

void PatternBar::choosePattern (int index)
{
    const int g = state.group;
    const bool playing = isPlaying && isPlaying();
    const bool existed = sequencer.hasPattern (g, index);
    // Le pattern choisi : un clic l'active, un 2e clic l'eteint (le groupe se tait)
    const int now = sequencer.currentCombo()[(size_t) g];
    if (existed && index == sequencer.currentPattern (g) && (now == index || now == seq::kOff))
    {
        const bool turnOff = now == index;
        sequencer.selectPattern (g, turnOff ? seq::kOff : index, playing);
        sequencer.setCurrentScene (-1);
        refresh (true);
        emit changed();
        emit message (QString ("%1 PATTERN %2 %3").arg (groupKey (g)).arg (index + 1).arg (turnOff ? "OFF" : "ON"));
        return;
    }
    sequencer.selectPattern (g, index, playing);     // vide : nouveau pattern (meme longueur)
    sequencer.setCurrentScene (-1);
    refresh (true);
    emit changed();
    emit message (QString ("%1 PATTERN %2%3%4").arg (groupKey (g)).arg (index + 1)
                      .arg (existed ? QString() : QString (" (new)"))
                      .arg (playing && sequencer.queuedPattern (g) == index ? QString (" : next") : QString()));
}

void PatternBar::playPattern (int g, int index)
{
    if (! sequencer.hasPattern (g, index))
        return;
    const bool playing = isPlaying && isPlaying();
    sequencer.selectPattern (g, index, playing);     // allume ce pattern (meme s'il etait le choisi)
    sequencer.setCurrentScene (-1);
    if (startAudition)
        startAudition (g);                           // ce groupe seul ; lecture lancee si arretee
    refresh (true);
    emit changed();
    emit message (QString ("%1 PLAY %2 (group alone)%3").arg (groupKey (g)).arg (patternName (sequencer, g, index))
                      .arg (playing ? QString (" : next") : QString()));
}

void PatternBar::chooseScene (int index)
{
    if (endAudition)
        endAudition();
    const bool playing = isPlaying && isPlaying();
    seq::Scene sc = sequencer.scene (index);
    if (! sc.used)                                   // vide : nouvelle scene, aucun pattern actif
    {
        sc.used = true;
        sc.pattern.fill (seq::kOff);
        sequencer.setScene (index, sc);
        sequencer.setCurrentScene (index);
        emit message (QString ("SCENE %1 new (empty): click its cells in the Scenes view").arg (index + 1));
    }
    else
    {
        sequencer.launchScene (index, playing);
        emit message (QString ("SCENE %1%2").arg (index + 1).arg (playing ? QString (" : next") : QString()));
    }
    refresh (true);
    emit changed();
}

void PatternBar::patternMenu (int index, const QPoint& at)
{
    const int g = state.group;
    const bool exists = sequencer.hasPattern (g, index);
    QMenu menu (this);
    auto* title = menu.addAction (tr ("Group %1, pattern %2").arg (groupKey (g)).arg (index + 1));
    title->setEnabled (false);
    menu.addSeparator();
    const bool listening = state.audition.load() == g && isPlaying && isPlaying() && index == sequencer.currentPattern (g);
    auto* play = menu.addAction (! exists ? tr ("New Pattern") : listening ? tr ("Stop") : tr ("Play (this pattern alone)"));
    const int cur = sequencer.currentPattern (g);
    auto* dupHere = menu.addAction (tr ("Duplicate pattern %1 here").arg (cur + 1));
    dupHere->setEnabled (index != cur);
    auto* dupNext = menu.addAction (tr ("Duplicate to the next free slot"));
    dupNext->setEnabled (exists);
    auto* rename = menu.addAction (tr ("Rename..."));
    rename->setEnabled (exists);
    menu.addSeparator();
    auto* copyP = menu.addAction (tr ("Copy"));
    copyP->setEnabled (exists);
    auto* pasteP = menu.addAction (tr ("Paste here"));
    pasteP->setEnabled (clipPatternFull);
    menu.addSeparator();
    auto* erase = menu.addAction (index == cur ? tr ("Clear (stays chosen)") : tr ("Delete"));
    erase->setEnabled (exists);
    // lot 2b (08/12) : le pattern choisi peut aussi etre supprime ; Undo dans le menu
    QAction* eraseAll = nullptr;
    if (index == cur)
    {
        eraseAll = menu.addAction (tr ("Delete"));
        eraseAll->setEnabled (exists);
    }
    menu.addSeparator();
    auto* undoP = menu.addAction (tr ("Undo"));
    undoP->setShortcut (QKeySequence::Undo);
    undoP->setEnabled (bool (undoAction));
    auto* picked = menu.exec (at);
    if (! picked)
        return;
    if (picked == play && listening && stopPlayback)
        stopPlayback();
    else if (picked == play)
        exists ? playPattern (g, index) : choosePattern (index);
    else if (picked == copyP)
        copyPattern (g, index);
    else if (picked == pasteP)
        pastePattern (g, index);
    else if (picked == dupHere || picked == dupNext)
    {
        const int from = picked == dupHere ? cur : index;
        const int to = picked == dupHere ? index : freeSlot (index);
        if (to < 0)
        {
            emit message ("No free pattern slot");
            return;
        }
        sequencer.setPatternAt (g, to, sequencer.patternAt (g, from));
        sequencer.setPatternName (g, to, sequencer.copyName (g, sequencer.patternName (g, from), from, to));   // V6y4 : « #2 »
        sequencer.setPatternMemo (g, to, sequencer.patternMemo (g, from));   // RC4b4
        choosePattern (to);
        emit message (QString ("PATTERN %1 > %2").arg (from + 1).arg (to + 1));
    }
    else if (picked == rename)
        renamePattern (g, index);
    else if (picked == erase || picked == eraseAll)
        erasePattern (g, index, picked == eraseAll);
    else if (picked == undoP && undoAction)
        undoAction();
    refresh (true);
}

// --- V6y12 : deplacer un pattern a la souris ------------------------------------------------------
namespace { constexpr const char* kMoveMime = "application/x-fuzzy-pattern-move"; }   // « groupe,pattern »

bool PatternBar::movePattern (int g, int from, int to)
{
    if (from == to || to < 0 || to >= seq::kPatternSlots || ! sequencer.hasPattern (g, from))
        return false;
    const bool full = sequencer.hasPattern (g, to);
    emit beforeEdit (g, full ? tr ("Swap patterns") : tr ("Move pattern"));   // patterns du groupe et scenes
    sequencer.swapPatterns (g, from, to);
    if (int& v = clipScene.pattern[(size_t) g]; clipSceneFull)   // une scene copiee suit aussi
        v = v == from ? to : v == to ? from : v;
    emit patternMoved (to);
    refresh (true);
    emit changed();
    emit message (QString (full ? "%1 PATTERNS %2 <> %3" : "%1 PATTERN %2 > %3").arg (groupKey (g)).arg (from + 1).arg (to + 1));
    return true;
}

void PatternBar::makeDraggable (QPushButton* cell, int slot)
{
    cell->setProperty ("moveSlot", slot);
    cell->setAcceptDrops (true);
    cell->installEventFilter (this);
}

void PatternBar::makeRowDraggable (QPushButton* row)
{
    row->setProperty ("moveRow", true);
    row->setAcceptDrops (true);
    row->installEventFilter (this);
}

void PatternBar::makeBankTarget (QPushButton* button, int by)
{
    button->setProperty ("moveBank", by);
    button->setAcceptDrops (true);
    button->installEventFilter (this);
}

void PatternBar::startPatternDrag (QPushButton* cell, int index)
{
    auto* mime = new QMimeData;
    mime->setData (kMoveMime, QByteArray::number (state.group.load()) + "," + QByteArray::number (index));
    auto* drag = new QDrag (cell);
    drag->setMimeData (mime);
    drag->setPixmap (cell->grab());
    drag->setHotSpot (QPoint (cell->width() / 2, cell->height() / 2));
    drag->exec (Qt::MoveAction);
    cell->setDown (false);                           // pas de clic a la fin du glisser
}

bool PatternBar::eventFilter (QObject* watched, QEvent* event)
{
    auto* b = qobject_cast<QPushButton*> (watched);
    if (! b)
        return QWidget::eventFilter (watched, event);
    // L1 : une ligne de la liste porte son numero (0-63), une case sa place dans la page
    const bool listRow = b->property ("moveRow").toBool();
    const QVariant slot = listRow ? b->property ("patternIndex") : b->property ("moveSlot"), bank = b->property ("moveBank");
    const auto indexOf = [&] { return listRow ? slot.toInt() : patternBank * seq::kSlotsPerBank + slot.toInt(); };
    const auto dragged = [this] (const QMimeData* m) // pattern glisse (du groupe affiche), sinon -1
    {
        const QList<QByteArray> v = m->data (kMoveMime).split (',');
        return v.size() == 2 && v[0].toInt() == state.group ? v[1].toInt() : -1;
    };
    switch (event->type())
    {
        case QEvent::MouseButtonPress:
            if (auto* m = static_cast<QMouseEvent*> (event); slot.isValid())
            {
                const int i = indexOf();
                dragIndex = m->button() == Qt::LeftButton && i >= 0 && sequencer.hasPattern (state.group, i) ? i : -1;
                dragPress = m->position().toPoint();
            }
            break;
        case QEvent::MouseMove:
            if (auto* m = static_cast<QMouseEvent*> (event); slot.isValid() && dragIndex >= 0 && (m->buttons() & Qt::LeftButton)
                && (m->position().toPoint() - dragPress).manhattanLength() >= QApplication::startDragDistance() * 2)
            {
                startPatternDrag (b, std::exchange (dragIndex, -1));
                return true;
            }
            break;
        case QEvent::MouseButtonRelease:
            dragIndex = -1;
            break;
        case QEvent::DragEnter:
        case QEvent::DragMove:
        {
            auto* d = static_cast<QDropEvent*> (event);
            if (dragged (d->mimeData()) < 0)
            {
                d->ignore();
                return true;
            }
            d->acceptProposedAction();
            if (event->type() == QEvent::DragEnter && listRow)
            {
                b->setProperty ("dropHere", true);
                b->update();
            }
            else if (event->type() == QEvent::DragEnter && slot.isValid())   // la case visee : cadre pointille
            {
                dropStyle = b->styleSheet();
                b->setStyleSheet (dropStyle + "QPushButton { border: 2px dashed #ffffff; }");
            }
            else if (event->type() == QEvent::DragEnter && bank.isValid())
            {
                if (! bankTimer)
                    bankTimer = new QTimer (this);
                bankTimer->disconnect();
                const int by = bank.toInt();
                connect (bankTimer, &QTimer::timeout, this, [this, by]
                {
                    patternBank = (patternBank + by + 4) % 4;
                    refresh (true);
                    emit changed();                  // Pattern select suit
                });
                bankTimer->start (600);              // rester dessus : banque suivante
            }
            return true;
        }
        case QEvent::DragLeave:
        case QEvent::Drop:
        {
            if (bankTimer)
                bankTimer->stop();
            if (listRow)
            {
                b->setProperty ("dropHere", false);
                b->update();
            }
            else if (slot.isValid() && ! dropStyle.isNull())
                b->setStyleSheet (std::exchange (dropStyle, QString()));
            if (event->type() == QEvent::Drop)
            {
                auto* d = static_cast<QDropEvent*> (event);
                const int from = dragged (d->mimeData()), g = state.group;
                if (from >= 0 && slot.isValid())
                {
                    d->acceptProposedAction();
                    const int to = indexOf();
                    QMetaObject::invokeMethod (this, [this, g, from, to] { movePattern (g, from, to); }, Qt::QueuedConnection);
                }
            }
            return true;
        }
        default:
            break;
    }
    return QWidget::eventFilter (watched, event);
}

// lot 2b (08/12) : copier / coller un pattern (menu et raccourcis de Pattern select)
bool PatternBar::copyPattern (int g, int index)
{
    if (! sequencer.hasPattern (g, index))
        return false;
    clipPattern = sequencer.patternAt (g, index);
    clipPatternName = sequencer.patternName (g, index);
    clipPatternMemo = sequencer.patternMemo (g, index);   // RC4b4
    clipPatternSlot = index;
    clipPatternFull = true;
    emit message (QString ("PATTERN %1 copied").arg (index + 1));
    return true;
}

bool PatternBar::pastePattern (int g, int index)
{
    if (! clipPatternFull)
        return false;
    emit beforeEdit (g, tr ("Paste pattern"));
    sequencer.setPatternAt (g, index, clipPattern);
    sequencer.setPatternName (g, index, sequencer.copyName (g, clipPatternName, clipPatternSlot, index));   // V6y4
    sequencer.setPatternMemo (g, index, clipPatternMemo);
    emit message (QString ("PASTE > PATTERN %1").arg (index + 1));
    emit changed();
    refresh (true);
    return true;
}

// lot 2b (08/12) : effacer un pattern (confirmation ; scenes prevenues ; annulable). Le pattern choisi :
// full = faux -> il reste choisi, vide (Clear) ; full = vrai -> supprime, le pattern precedent qui existe
// devient le pattern choisi (sinon un pattern vide a la place 1)
bool PatternBar::erasePattern (int g, int index, bool full, bool ask)
{
    const int cur = sequencer.currentPattern (g);
    if (! sequencer.hasPattern (g, index))
        return false;
    // Confirmation (Cancel par defaut) ; les scenes qui le jouent sont nommees
    QStringList in;
    for (int k = 0; k < seq::kPatternSlots; ++k)
    {
        const seq::Scene sc = sequencer.scene (k);
        if (sc.used && sc.pattern[(size_t) g] == index)
        {
            if (sc.locked)
            {
                emit message (QString ("Pattern %1 is used by locked scene S%2").arg (index + 1).arg (k + 1));
                return false;
            }
            in << QString ("S%1").arg (k + 1);
        }
    }
    const QString what = QString ("%1 (%2)").arg (index + 1).arg (patternName (sequencer, g, index));
    if (ask && ! confirm (index == cur && ! full ? tr ("Clear pattern %1?").arg (what) : tr ("Delete pattern %1?").arg (what),
                   in.isEmpty() ? QString() : tr ("It is used in %1: those scenes will play nothing for this group.").arg (in.join (", "))))
        return false;
    emit beforeEdit (g, tr ("Delete pattern"));  // annulable (tous les patterns et les scenes)
    for (int k = 0; k < seq::kPatternSlots; ++k)
    {
        seq::Scene sc = sequencer.scene (k);
        if (sc.used && sc.pattern[(size_t) g] == index)
        {
            sc.pattern[(size_t) g] = seq::kOff;
            sequencer.setScene (k, sc);
        }
    }
    if (full && index == cur)                        // le choisi : un autre devient le pattern choisi
    {
        int other = -1;
        for (int k = index - 1; k >= 0 && other < 0; --k)
            if (sequencer.hasPattern (g, k))
                other = k;
        if (other < 0 && index > 0)                  // aucun avant : un pattern vide a la place 1
        {
            seq::Pattern empty;
            empty.length = sequencer.patternLength (g);
            empty.meter = sequencer.patternMeter (g);
            sequencer.setPatternAt (g, 0, empty);
            sequencer.setPatternName (g, 0, "");
            other = 0;
        }
        if (other >= 0)
            sequencer.selectPattern (g, other, false);
    }
    sequencer.removePattern (g, index);
    emit changed();
    refresh (true);
    return true;
}

void PatternBar::sceneMenu (int index, const QPoint& at)
{
    const seq::Scene sc = sequencer.scene (index);
    QMenu menu (this);
    auto* title = menu.addAction (tr ("Scene %1").arg (index + 1));
    title->setEnabled (false);
    menu.addSeparator();
    auto* launch = menu.addAction (sc.used ? tr ("Launch") : tr ("New empty scene"));
    auto* store = menu.addAction (sc.used ? tr ("Replace with the patterns playing now") : tr ("Store the patterns playing now"));
    store->setEnabled (! sc.locked);
    // Groupe choisi : libre (garde son pattern quand on lance la scene) ou fixe
    const int g = state.group;
    auto* freeGroup = menu.addAction (sc.used && sc.pattern[(size_t) g] == seq::kFree
                                          ? tr ("Group %1: fixed (pattern playing now)").arg (groupKey (g))
                                          : tr ("Group %1: free (keeps its pattern)").arg (groupKey (g)));
    freeGroup->setEnabled (sc.used && ! sc.locked);
    auto* dupNext = menu.addAction (tr ("Duplicate to the next free slot"));
    dupNext->setEnabled (sc.used);
    auto* rename = menu.addAction (tr ("Rename..."));
    rename->setEnabled (sc.used && ! sc.locked);
    auto* lock = menu.addAction (sc.locked ? tr ("Unlock") : tr ("Lock (no more changes)"));
    lock->setEnabled (sc.used);
    auto* colors = menu.addMenu (tr ("Color"));      // couleur de la scene (vues Song et Scenes)
    colors->setEnabled (sc.used);
    QList<QPair<QAction*, int>> hues;
    {
        auto* a = colors->addAction (tr ("Automatic"));
        a->setCheckable (true);
        a->setChecked (sc.color < 0);
        hues << qMakePair (a, -1);
        static const char* names[12] { "Red", "Orange", "Yellow", "Lime", "Green", "Teal", "Cyan", "Sky", "Blue", "Violet", "Magenta", "Pink" };
        for (int k = 0; k < 12; ++k)
        {
            QPixmap swatch (14, 14);
            swatch.fill (seq::sceneColor (0, k * 30));
            auto* c = colors->addAction (QIcon (swatch), names[k]);
            c->setCheckable (true);
            c->setChecked (sc.color == k * 30);
            hues << qMakePair (c, k * 30);
        }
    }
    // V6t : effets de la scene : les boutons FX des voies (groupes, master) tels qu'ils sont maintenant
    menu.addSeparator();
    auto* storeFx = menu.addAction (sc.hasFx() ? tr ("Replace FX with the FX buttons now") : tr ("Store FX (FX buttons now)"));
    storeFx->setEnabled (sc.used && ! sc.locked);
    storeFx->setToolTip (tr ("When this scene starts, each group, effect bus (and the master) with effects gets its FX button and each effect (on / bypass) back as they are now."));
    auto* editFx = menu.addAction (tr ("Edit FX..."));   // V6t1 : effet par effet
    editFx->setEnabled (sc.used && ! sc.locked);
    auto* clearFx = menu.addAction (tr ("Clear FX"));
    clearFx->setEnabled (sc.used && ! sc.locked && sc.hasFx());
    menu.addSeparator();
    auto* copyS = menu.addAction (tr ("Copy"));
    copyS->setEnabled (sc.used);
    auto* pasteS = menu.addAction (tr ("Paste here"));
    pasteS->setEnabled (clipSceneFull && ! sc.locked);
    menu.addSeparator();
    auto* erase = menu.addAction (tr ("Delete"));
    erase->setEnabled (sc.used && ! sc.locked);
    auto* picked = menu.exec (at);
    if (! picked)
        return;
    if (picked == erase && ! confirm (tr ("Delete scene %1?").arg (index + 1)
                                          + (sc.name.empty() ? QString() : QString (" (%1)").arg (QString::fromStdString (sc.name))), {}))
        return;
    if (picked != launch && picked != copyS)
        emit beforeEdit (-1, tr ("Scene %1").arg (index + 1));   // Cmd+Z remet les scenes
    seq::Scene edit = sc;
    for (const auto& [a, hue] : hues)
        if (a == picked)
        {
            edit.color = hue;
            sequencer.setScene (index, edit);
            refresh (true);
            emit changed();
            return;
        }
    if (picked == launch)
    {
        chooseScene (index);
        return;
    }
    if (picked == store)
    {
        const auto combo = sequencer.currentCombo();
        edit.used = true;
        for (int gg = 0; gg < session::kGroups; ++gg)       // les groupes libres le restent
            edit.pattern[(size_t) gg] = sc.used && sc.pattern[(size_t) gg] == seq::kFree ? seq::kFree : combo[(size_t) gg];
        sequencer.setScene (index, edit);
        sequencer.setCurrentScene (index);
    }
    else if (picked == storeFx)                      // V6t : seules les voies qui ont des effets
    {
        bool any = false;
        for (int c = 0; c < seq::kSceneFxChains; ++c)
        {
            const size_t at = (size_t) seq::sceneFxChain (c);   // BUS3a : les bus aussi
            const auto& paths = state.fxPath[at];
            const bool loaded = std::any_of (paths.begin(), paths.end(), [] (const QString& f) { return ! f.isEmpty(); });
            edit.fx[(size_t) c] = ! loaded ? seq::kFxKeep : state.fxChainOff[at] ? seq::kFxOff : seq::kFxOn;
            for (int k = 0; k < seq::kSceneFxSlots; ++k)   // V6t1 : chaque effet charge : joue ou bypass
                edit.fxSlot[(size_t) c][(size_t) k] = paths[(size_t) k].isEmpty() ? seq::kFxKeep
                    : state.fxBypass[at][(size_t) k] ? seq::kFxOff : seq::kFxOn;
            any = any || loaded;
        }
        sequencer.setScene (index, edit);
        emit message (any ? QString ("SCENE %1 : FX STORED").arg (index + 1) : QString ("No effect loaded : nothing to store"));
    }
    else if (picked == editFx)
    {
        emit editSceneFx (index);                    // la fenetre fait sa propre etape d'annulation
        return;
    }
    else if (picked == clearFx)
    {
        edit.clearFx();
        sequencer.setScene (index, edit);
        emit message (QString ("SCENE %1 : FX CLEARED").arg (index + 1));
    }
    else if (picked == freeGroup)
    {
        edit.pattern[(size_t) g] = sc.pattern[(size_t) g] == seq::kFree ? sequencer.currentCombo()[(size_t) g] : seq::kFree;
        sequencer.setScene (index, edit);
    }
    else if (picked == dupNext)
    {
        for (int k = 1; k < seq::kPatternSlots; ++k)
        {
            const int to = (index + k) % seq::kPatternSlots;
            if (! sequencer.scene (to).used)
            {
                seq::Scene copy = sc;
                copy.locked = false;                 // la copie se modifie
                sequencer.setScene (to, copy);
                emit message (QString ("SCENE %1 > %2").arg (index + 1).arg (to + 1));
                break;
            }
        }
    }
    else if (picked == rename)
    {
        renameScene (index);
        return;
    }
    else if (picked == copyS)
    {
        clipScene = sc;
        clipScene.locked = false;
        clipSceneFull = true;
        emit message (QString ("SCENE %1 copied").arg (index + 1));
        return;
    }
    else if (picked == pasteS)
    {
        sequencer.setScene (index, clipScene);
        emit message (QString ("PASTE > SCENE %1").arg (index + 1));
    }
    else if (picked == lock)
    {
        edit.locked = ! sc.locked;
        sequencer.setScene (index, edit);
        emit message (QString ("SCENE %1 %2").arg (index + 1).arg (edit.locked ? "LOCKED" : "UNLOCKED"));
    }
    else if (picked == erase)
    {
        sequencer.setScene (index, seq::Scene());
    }
    refresh (true);
    emit changed();
}
