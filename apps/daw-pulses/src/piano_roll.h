// Fuzzy John DAW Pulses — vue Piano Roll : les notes du son choisi (sa piste dans le pattern
// du groupe), le temps en largeur et la hauteur en hauteur, avec un petit clavier a gauche.
//
// Souris : clic dans le vide = une note (tirer = sa duree) ; tirer une note = la deplacer
// (Option / Alt = la copier) ; tirer son bord droit = sa duree ; double-clic ou clic droit =
// l'effacer ; Shift + molette sur une note = sa velocite, molette = monter / descendre ; clic sur le
// clavier = ecouter. Une case du pattern peut tenir un accord (meme duree ; velocite et decalage de chaque note).
// Licence : GPLv3.
#pragma once
#include "sequencer.h"
#include "session.h"

#include <QColor>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QTimer>
#include <QWidget>
#include <functional>

class PianoRollView : public QWidget
{
    Q_OBJECT
public:
    PianoRollView (seq::Sequencer& sequencer, const session::State& state, QWidget* parent = nullptr);
    void setPlayRow (int row) { playRow = row; }
    void setPlaying (bool on);                       // A2 : redessin 60 ms en lecture, 250 ms a l'arret
    void setPlayPos (double pos);                    // A2 : tete de lecture continue (ligne + fraction ; -1 : aucune)
    double playPosition() const { return playPos; }
    void setCursorRow (int row) { cursorRow = row; update(); }   // depart de Play (comme la Song)
    void centerOn (int pitch);                       // la note au milieu de la vue
    // Zoom et defilement : temps (lignes visibles, premiere ligne) et hauteur (note du haut, taille)
    void setZoomX (int percent);                     // 100 = tout le pattern dans la largeur
    void setRowHeight (int px);                      // 6 a 30 px par note
    void setScrollX (int firstRow);
    void setTopPitch (int pitch);
    int zoomX() const { return zoomPercent; }
    int rowHeight() const { return rowPx; }
    int scrollX() const { return firstRowShown; }
    int topPitchShown() const { return topPitch; }
    int visibleRows() const;                         // lignes du pattern visibles en largeur
    int visiblePitches() const;
    QSize sizeHint() const override { return { 700, 360 }; }
    QSize minimumSizeHint() const override { return { 320, 160 }; }

    // Notes d'une case (note + accord) et case refaite a partir d'une liste de notes
    // Selection (x = ligne, y = note) : Shift + clic, Shift + cadre, Cmd+A
    QList<QPoint> selection() const;
    void selectAll();
    // Edit : le clic ajoute (double-clic / clic droit effacent) ; Select : cadre et Shift + clic
    void setEditMode (bool on) { editOn = on; }
    void setSelectMode (bool on) { selectOn = on; if (! on) clearSelection(); }
    bool editMode() const { return editOn; }
    bool selectMode() const { return selectOn; }
    // lot 4 (08/12) : cadenas ferme : on choisit et on ecoute, rien ne change (ni ajout, ni effacement,
    // ni deplacement, ni duree, ni velocite, ni fichier MIDI depose)
    void setLocked (bool on) { locked = on; update(); }
    bool isLocked() const { return locked; }
    void clearSelection() { sel.clear(); update(); }
    int deleteSelection();                           // renvoie le nombre de notes effacees
    int transpose (int semitones);                   // selection, sinon la derniere note touchee
    static QList<int> notesOf (const seq::Cell& c);
    // V6q : Snap (case de la barre) ; decoche, ou Cmd tenu : les notes bougent par 1/24 de ligne
    void setSnap (bool on) { snapOn = on; }
    bool snap() const { return snapOn; }
    int cursor() const { return cursorRow; }
    void setSelection (const QList<QPoint>& notes);  // x = ligne, y = note
    static seq::Cell withNotes (seq::Cell base, const QList<int>& notes);

    void setFollow (bool on) { follow = on; }        // K1
    std::function<void (const seq::Cell&, bool playing)> chordSeen;   // K1 : la case du curseur, ou celle qui joue (FOLLOW)

signals:
    void aboutToEdit();                              // juste avant une modification (annuler)
    void edited();                                   // apres une modification
    void viewChanged();                              // zoom ou defilement (barres de la fenetre)
    void keyPressed (int pitch);                     // clavier de gauche : ecouter
    // lot 2a (08/12) : clic droit (RC5e2 : aussi sur une note en mode Edit ; Note Options... dans le menu) : ligne cliquee, note sous la souris (-1 : aucune)
    void menuRequested (const QPoint& global, int row, int pitch);
    void keyReleased (int pitch);
    void midiDropped (const QString& path, int sound);   // fichier .mid depose
    void cursorAt (int row);                         // regle : clic ou glisser, la lecture va la (pas ; Shift = temps)

protected:
    bool event (QEvent*) override;                   // K1 : info-bulle : nom de l'accord
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;
    void contextMenuEvent (QContextMenuEvent*) override;
    void wheelEvent (QWheelEvent*) override;
    void resizeEvent (QResizeEvent*) override { emit viewChanged(); }
    void dragEnterEvent (QDragEnterEvent*) override;
    void dropEvent (QDropEvent*) override;

private:
    static constexpr int kKeys = 44, kHeader = 18;   // clavier, en-tete
    int laneH() const { return height() > 220 ? 56 : 0; }   // barres de velocite en bas
    int notesBottom() const { return height() - laneH(); }
    void setVelocityAt (const QPointF& p, bool whole);   // barres de velocite : la note sous la souris (whole : tout l'accord)
    // E2c (24/12) : une barre par note d'un accord, du grave a l'aigu. Notes choisies dans l'accord : leurs barres seulement ;
    // pas la place : une seule barre pour toutes (sa hauteur : la plus forte)
    struct LaneBar { int row = -1; QList<int> pitches; double x = 0, w = 0; int velocity = 0; };
    QList<LaneBar> laneBars (const seq::Pattern& pat) const;
    QList<int> laneNotes (int row, const seq::Cell& c) const;   // notes de la case montrees dans la bande, du grave a l'aigu
    LaneBar laneBarAt (double x) const;              // V6q : la barre dessinee sous la souris (row -1 : aucune)
    LaneBar laneBar;                                 // V6q : la barre attrapee (gardee jusqu'au relachement)
    static int loudest (const seq::Cell& c, const QList<int>& pitches);
    static seq::Cell raised (seq::Cell c, const QList<int>& pitches, int by);   // ces notes, ecarts gardes
    bool snapOn = true;                              // V6q
    bool freeMove = false;                           // V6q : deplacement hors grille en cours
    int moveTicks = 0;                               // V6q : decalage en 1/24 de ligne (deplacement libre)
    static void freePlace (int row, int offset, int ticks, int& newRow, int& newOffset);
    bool laneDrag = false;                           // reglage de velocite en cours
    // E2b (24/12) : tirer de cote dans la bande VEL dessine les velocites (choix 1a) : les barres suivent la souris, trait
    // lisse (2b) ; Shift : ligne droite. Tout est recalcule depuis les velocites du depart, donc un seul Undo.
    void drawLane (const QPointF& p, bool straight, bool whole);
    double laneValue (double y) const;               // hauteur dans la bande -> velocite (1-127)
    double laneAt (double x) const;                  // le trait (lisse) a cet endroit
    void applyLane (const QHash<int, seq::Cell>& wanted);   // ligne -> case ; les autres deja touchees reprennent la leur
    QPointF laneStart, laneLast;
    bool laneWide = false;                           // on dessine (la souris est partie de cote)
    bool laneTold = false;                           // aboutToEdit deja dit
    QMap<int, double> laneLine;                      // le trait : pixel -> velocite (repasser dessus le corrige)
    QHash<int, seq::Cell> laneBefore;                // chaque case touchee, comme avant
    bool pendingNote = false;                        // Edit + Select : clic = note, glisser = cadre
    int rowPx = 12;                                  // hauteur d'une note (zoom vertical)
    int zoomPercent = 100;                           // zoom horizontal
    int firstRowShown = 0;
    int lastLength = -1;                             // longueur changee : les barres suivent
    int track() const { return state.sound - 1; }
    double colWidth() const;
    double xOfRow (double row) const;
    double rowAt (double x) const;
    int pitchAt (double y) const;
    double yOfPitch (int pitch) const;
    bool noteAt (const QPointF& p, int& row, int& pitch, bool& edge) const;   // note sous la souris
    void removeNote (int row, int pitch);
    static int key (int row, int pitch) { return row * 128 + pitch; }
    QRectF noteBox (int row, const seq::Cell& c, int pitch) const;
    bool moveNotes (const QList<int>& keys, int dr, int dp, bool copy, bool free = false, int ticks = 0);   // deplace / copie des notes

    seq::Sequencer& sequencer;
    const session::State& state;
    QTimer repaint;                                  // suit le pattern (enregistrement, autres vues)
    int topPitch = 84;                               // note du haut de la vue
    int shownSound = -1;
    int playRow = -1;
    double playPos = -1;                             // A2 : position continue de la lecture
    seq::Pattern paintCache;                         // A2 : copie du pattern reprise pour la bande de la tete
    int paintCacheGroup = -1;
    const seq::Pattern& patternFor (const QRect& area);
    QRectF playBand (double pos) const;              // A2 : la bande a redessiner autour de la tete
    int cursorRow = 0;                               // curseur (depart de Play)
    int wheelAcc = 0;                                // E1 : Shift + molette : reste d'un cran
    int rulerDrag = -1;                              // glisser dans la regle : ligne en cours
    int snapRow (double x, bool step) const;
    bool playing = false;
    bool follow = true;                              // K1
    // Glisser en cours
    enum class Drag { None, Move, Resize } drag = Drag::None;
    int dragRow = 0, dragPitch = 0, targetRow = 0, targetPitch = 0, newLength = 1, keyDown = -1;
    QPointF pressPos;
    bool moved = false;
    // Selection
    QSet<int> sel, bandBase;
    bool banding = false;
    QRectF bandRect;
    int lastNote = -1;                               // derniere note touchee (transposition sans selection)
    int shownGroup = -1;
    bool editOn = true, selectOn = true;
    bool locked = false;                              // lot 4
};
