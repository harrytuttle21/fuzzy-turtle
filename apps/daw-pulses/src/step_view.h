#pragma once
#include "sequencer.h"

#include <QWidget>
#include <functional>
#include <memory>

class PatternView;

// Vue STEPS du Piano Roll : la piste du son choisi seule, en pas (16 par ligne = une mesure),
// comme le mode Step de la Maschine. Curseur et selection partages avec la vue Pattern.
class StepView : public QWidget
{
    Q_OBJECT
public:
    StepView (const seq::Sequencer& sequencer, const session::State& state, PatternView& cursor, QWidget* parent = nullptr);

    void setPlayRow (int row) { playRow = row; update(); }
    void setPlaying (bool p) { playing = p; update(); }
    void setEditMode (bool on) { editOn = on; }      // lot 3 : clic sur un pas = l'enlever
    bool editMode() const { return editOn; }
    void setLocked (bool on) { locked = on; update(); }   // lot 4 : cadenas ferme : choisir seulement
    bool isLocked() const { return locked; }
    QSize minimumSizeHint() const override { return { 300, 120 }; }

    void setFollow (bool on) { follow = on; update(); }   // K1
    bool stale() const;                              // OPT1 : comme TrackerView
    int paints = 0;                                  // (tests)
    std::function<void (const seq::Cell&, bool playing)> chordSeen;   // K1 : comme TrackerView

signals:
    void addRequested (int row);                      // clic sur un pas vide : une note
    void removeRequested (int row);                   // lot 3 : mode Edit, clic sur un pas : l'enlever
    void cellMenu (int row, int track, const QPoint& globalPos);
    void cellDoubleClicked (int row, int track);      // double-clic sur une note : ses options
    void valueWheel (int row, int steps);             // Shift + molette sur une note : velocite
    void cellsMoved (const QList<QPoint>& cells, int rows, int tracks, bool copy);   // glisser la selection
    void selectionShown (int count);                  // nombre de notes choisies (barre d'etat)

protected:
    bool event (QEvent*) override;                   // K1 : info-bulle : nom de l'accord
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void contextMenuEvent (QContextMenuEvent*) override;
    void wheelEvent (QWheelEvent*) override;

private:
    static constexpr int kPerLine = 16;
    QRectF cellRect (int row) const;
    int rowAt (const QPointF& p) const;
    int track() const;

    const seq::Sequencer& sequencer;
    const session::State& state;
    PatternView& cursor;
    struct Look                                      // OPT1 : ce que le dessin lit ailleurs que dans cette vue
    {
        int group = -1, sound = 0, row = 0, track = 0;
        QColor color;
        QList<QPoint> chosen;
        bool operator== (const Look&) const = default;
    };
    Look look() const;
    Look drawn;
    std::unique_ptr<seq::Pattern> shown;
    int playRow = 0;
    bool follow = true;                              // K1
    // Souris : clic dans le vide = note ; glisser dans le vide = cadre ; glisser une note = deplacer
    enum class Drag { None, Pending, PendingAdd, Band, Move } drag = Drag::None;
    QPointF pressPos;
    int pressRow = -1, targetRow = -1;
    QList<QPoint> before;                            // selection avant un cadre (Shift / Cmd)
    QRectF bandRect;                                 // cadre dessine pendant le glisser
    int anchorRow = -1;                              // derniere note cliquee (Shift + clic = plage)
    void publish();                                  // selection changee : redessiner + compter
    int wheelAcc = 0;                                // E1 : reste d'un cran de molette
    bool playing = false;
    bool editOn = false;                              // lot 3 : bouton Edit du mode Steps
    bool locked = false;                              // lot 4
};
