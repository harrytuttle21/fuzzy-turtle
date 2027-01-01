// Fuzzy DAW Pulses — vue Setlist (SL1, 31/12, maquette validee) : le titre qui joue, ses notes, le suivant, la liste ; PREV, PLAY / STOP,
// NEXT. En lecture, NEXT demande 1 seconde d'appui (choix 4a). « Edit » : ranger, ajouter, verifier. Rien n'est decide ici : MainWindow
// (mw_setlist.cpp) dit quoi montrer et fait le travail. Licence : GPLv3.
#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QPushButton>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <vector>

class LiveNotes;
class QLabel;
class QScrollArea;

// Bouton : clic ; ou appui tenu 1 seconde (il se remplit), un appui court ne fait que prevenir
class HoldButton : public QPushButton
{
public:
    explicit HoldButton (QWidget* parent = nullptr);
    void setHold (bool on);
    bool holds() const { return hold; }
    std::function<void()> fired, tooShort;
    static constexpr int kHoldMs = 1000;
    QString under;                                   // 2e ligne, plus petite
    double px = 26;

protected:
    void mousePressEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void paintEvent (QPaintEvent*) override;

private:
    void cancel();
    bool hold = false;
    QElapsedTimer since;
    QTimer tick;
};

class TitleList : public QWidget
{
public:
    enum class Kind { Normal, Played, Current, Next };
    enum class Trouble { None, NotFound, Missing };
    struct Row
    {
        QString name, right, tip;
        Kind kind = Kind::Normal;
        Trouble trouble = Trouble::None;
        bool changed = false;
        bool operator== (const Row&) const = default;
    };
    enum Button { Keep, Discard, Fix, Remove };      // Fix : Locate... ou Show

    explicit TitleList (QWidget* parent = nullptr);
    void setRows (const std::vector<Row>& r);
    void setEditing (bool on);
    void setRowHeight (double h);
    QRectF rowRect (int i) const;
    QRectF buttonRect (int i, Button b) const;       // vide : pas ce bouton
    std::function<void (int)> pick;
    std::function<void (int, Button)> press;
    std::function<void (int from, int to)> moved;
    std::function<void (int)> rename;                // NOM1 : Edit : double-clic, ou clic droit
    std::vector<Row> rows;

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void leaveEvent (QEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;
    void contextMenuEvent (QContextMenuEvent*) override;
    bool event (QEvent*) override;

private:
    int rowAt (double y) const;
    int dropAt (double y) const;                     // la place qu'aura le titre tire
    void fit();
    bool editing = false;
    double high = 56;
    int pressed = -1, hover = -1, drop = -1;
    int button = -1;
    double pressY = 0;
};

class SetlistView : public QWidget
{
public:
    explicit SetlistView (QWidget* parent = nullptr);

    struct Now
    {
        bool any = false;                            // une setlist est ouverte
        QString set, title, state, info, clock, next, nextInfo, hint, count, total, message;
        QColor stateColor;
        double part = -1;                            // ou en est le titre, 0 a 1 (-1 : duree inconnue)
        bool playing = false, canPrev = false, canNext = false;
        bool autoPlay = false, keepLoops = false;
        bool operator== (const Now&) const = default;
    };
    void setNow (const Now& n);
    void setRows (const std::vector<TitleList::Row>& r);
    void setEditing (bool on);
    bool editing() const { return edit; }
    bool notesShown() const;
    bool listShown() const;
    bool compact() const { return height() < 440; }  // dans la fenetre : la liste OU les notes

    std::function<void()> next, prev, playStop, tooShort, menu, add, check, newSet;
    std::function<void (bool)> setAutoPlay, setKeepLoops;
    LiveNotes* notes = nullptr;
    TitleList* list = nullptr;
    HoldButton* nextButton = nullptr;
    QPushButton *setButton = nullptr, *notesButton = nullptr, *listButton = nullptr, *editButton = nullptr, *prevButton = nullptr, *playButton = nullptr,
        *smallerButton = nullptr, *biggerButton = nullptr, *addButton = nullptr, *checkButton = nullptr, *newButton = nullptr;
    QPushButton *waitButton = nullptr, *autoButton = nullptr, *stopLoops = nullptr, *keepLoops = nullptr;

    QSize minimumSizeHint() const override { return { 360, 180 }; }
    QSize sizeHint() const override { return { 940, 320 }; }

protected:
    void paintEvent (QPaintEvent*) override;
    void resizeEvent (QResizeEvent*) override;

private:
    double unit() const;
    QFont sized (double px, bool bold) const;
    void place();
    void paintButtons();
    Now now;
    bool edit = false, wantNotes = true, wantList = true, compactNotes = false;
    QScrollArea* area = nullptr;
    QRectF top, left, options;                       // barre du haut ; le titre ; colonne des choix (Edit)
};
