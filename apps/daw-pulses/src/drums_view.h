// Fuzzy John DAW Pulses — onglet Drums (Drums 1, 19/12) : la grille de la boite a rythmes, comme une TR-707.
// Une ligne par pad du groupe choisi (son role : Kick, Snare...), une colonne par pas ; une mesure a la fois
// (boutons de mesure) ou toutes (« All », 4 au plus). La fenetre fait les changements (annulation, son joue).
// Licence : GPLv3.
#pragma once
#include "sequencer.h"
#include "session.h"

#include <QWidget>
#include <functional>

class DrumsView : public QWidget
{
    Q_OBJECT
public:
    DrumsView (const seq::Sequencer& sequencer, const session::State& state, QWidget* parent = nullptr);

    static QString roleName (int pad);                // disposition fixe (choix 2a) : 1 Kick ... 16 Perc
    std::function<QString (int pad)> soundName;
    std::function<QColor()> accentColor;              // couleur du groupe (reglages de l'appli)
    std::function<QString (int pad)> roleOf;          // Drums 2c1 : role du kit du groupe (sinon roleName)
    std::function<bool()> showRoles;                  // Drums 1a : roles montres (bouton Roles, par groupe)       // nom du son du pad (en gris s'il differe du role, choix D3a)
    void setPlayRow (int row) { if (row != playRow) { playRow = row; update(); } }
    void setPlaying (bool p) { playing = p; if (! p) playPos = -1; update(); }
    void setPlayPos (double pos);                     // A2 : tete de lecture continue (pas + fraction ; -1 : aucune)
    double playPosition() const { return playPos; }
    QRectF playBar (double pos) const;                // A2 : la barre fine (vide hors de la page affichee)
    void setBar (int b) { bar = std::max (0, b); update(); }
    int currentBar() const { return bar; }
    void setAll (bool on) { all = on; update(); }
    bool showsAll() const { return all; }
    int bars() const;                                 // mesures du pattern du groupe
    int barSteps() const { return seq::kMeters[(size_t) sequencer.patternMeter (state.group)].steps; }   // Drums 2d
    int firstStep() const;                            // 1er pas affiche
    int shownSteps() const;                           // pas affiches
    int selectedPad = 1;                              // ligne choisie (Maschine : la ligne que les pads ecrivent)
    // selection (glisser) : pads p0..p1, pas s0..s1 ; vide : p0 < 0
    int selPad0 = -1, selPad1 = -1, selStep0 = 0, selStep1 = 0;
    int anchorPad = 1, anchorStep = 0;                // dernier clic (le collage part de la)
    QSize minimumSizeHint() const override { return { 600, 264 }; }   // Drums 2a : 300 avant (ligne des styles)
    QRectF cellRect (int pad, int step) const;        // case a l'ecran (les tests cliquent dedans)
    QRectF nameRect (int pad) const;                  // C2 : le nom de la ligne, et ses boutons M / S au bout
    QRectF muteRect (int pad, bool solo) const;

signals:
    void stepClicked (int pad, int step, bool accent);   // allumer / eteindre (Shift : accent)
    void copyRequested();
    void pasteRequested();
    void deleteRequested();
    void padChosen (int pad);                        // clic sur un nom : cette ligne
    void menuRequested (int pad, int step, const QPoint& global);   // Drums 1b : clic droit sur une case
    void soundMenuRequested (int pad, const QPoint& global);        // C2 : clic droit sur un nom
    void muteClicked (int pad, bool solo);                          // C2 : boutons M / S
    void filesDropped (int pad, const QStringList& files);          // C2 : fichiers audio laches sur une ligne

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void keyPressEvent (QKeyEvent*) override;
    void contextMenuEvent (QContextMenuEvent*) override;
    void dragEnterEvent (QDragEnterEvent*) override;
    void dragMoveEvent (QDragMoveEvent*) override;
    void dragLeaveEvent (QDragLeaveEvent*) override;
    void dropEvent (QDropEvent*) override;
    bool event (QEvent*) override;

private:
    static constexpr int kNameWidth = 170, kTop = 26;   // Drums 1a : place du bouton Roles
    bool cellAt (const QPointF& p, int& pad, int& step) const;
    int rowAt (double y) const;                       // C2 : pad de cette hauteur (0 : aucun)
    int dropPad = 0;
    double rowHeight() const;
    int gapsBefore (int k) const;                     // Drums 2d : temps commences avant la k-ieme case affichee
    double stepWidth() const;

    const seq::Sequencer& sequencer;
    const session::State& state;
    int playRow = -1, bar = 0;
    double playPos = -1;                              // A2
    seq::Pattern paintCache;                          // A2 : copie du pattern reprise pour la barre fine
    int paintCacheGroup = -1;
    bool playing = false, all = false;
    bool pressing = false, dragged = false, pressShift = false;
    int pressPad = 0, pressStep = 0;
};
