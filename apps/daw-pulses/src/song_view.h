#pragma once
#include "sequencer.h"
#include "track_header.h"
#include "audio_main.h"

#include <QList>
#include <QSet>
#include <QTimer>
#include <QWidget>

#include <functional>

// Vue Song (morceau) : comme l'arrangeur de Maschine 3. En haut un apercu de tout le morceau
// (cadre = partie visible), la regle des mesures (et le temps), une ligne SONG avec un bloc
// par entree (scene x repetitions, ou longueur fixe), et une ligne par groupe qui montre le
// pattern joue dans chaque bloc (M / S a gauche). Meme modele que le mode ARRANGER du pilote.
// C5 : deuxieme facon de montrer le morceau, les COLONNES (lisibilite) : une colonne par bloc, toutes de la meme
// largeur (ou etiree : bord droit de l'en-tete), noms centres, groupes vides caches. La largeur ne change pas la duree.
// La vue ne modifie rien elle-meme : elle demande (signaux), la fenetre fait (et Cmd+Z).
class SongView : public QWidget
{
    Q_OBJECT
public:
    SongView (const seq::Sequencer& sequencer, const session::State& state, QWidget* parent = nullptr);
    int selected = 0;                                // entree choisie (la derniere cliquee)
    QSet<int> chosen;                                // blocs choisis (Shift / Cmd + clic)
    QList<int> chosenList() const;                   // dans l'ordre (au moins le bloc choisi)
    void selectOnly (int entry);
    double step = 1;                                 // longueur au bord : 1, 1/2, 1/3 ou 1/4 de mesure
    bool follow = false;                             // la vue suit la tete de lecture
    void followPlayhead();                           // a chaque ligne jouee
    void zoom (int dir, double anchorX = -1);                       // ZOOM H : mesures plus larges / plus etroites
    void zoomV (int dir);                            // ZOOM V : lignes des groupes plus hautes / plus basses
    static constexpr double kBarMin = 16, kBarMax = 1280;   // S2b : zoom H (320 au plus avant) : 1,5 ms par pixel a 120
    void setBarWidth (int px) { setBarPx (px); }   // curseurs Zoom H / V
    static constexpr int kLabelDefault = 160, kLabelMin = 110, kLabelMax = 360;
    void setLabelWidth (int px) { labelW = std::clamp (px, kLabelMin, kLabelMax); update(); }   // 22/12 : colonne des groupes
    void setShowEmpty (bool on) { showEmpty = on; update(); }   // S1 : groupes vides montres (timeline et Columns)
    int labelWidth() const { return labelW; }
    void setLaneHeight (int px) { laneH = std::clamp (px, 16, 64); update(); }
    int barWidth() const { return (int) barPx; }
    // C5 : les colonnes
    static constexpr int kColMin = 50, kColMax = 320;
    static constexpr double kWidthMin = 0.4, kWidthMax = 6;   // une colonne etiree : fois la largeur normale
    void setColumns (bool on);                       // chaque vue garde son zoom et sa position
    bool columnsOn() const { return columns; }
    void setColumnWidth (int px) { colPx = std::clamp (px, kColMin, kColMax); update(); }
    void setColumnRows (int px)                      // 0 : la hauteur s'adapte a la place (jusqu'a 40)
    {
        autoRows = px <= 0;
        if (px > 0)
            (columns ? laneH : otherLaneH) = std::clamp (px, 16, 64);
        update();
    }
    int columnWidth() const { return colPx; }
    void reveal (int entry);                         // colonnes : ce bloc est dans la vue (clavier, Maschine)
    QString timeOf (int rows) const;                 // lignes -> « m:ss »
    static QString barsText (int rows, int meter = seq::kMeter44);   // « 8 bars », « 1 bar »
    seq::SongBars bars() const;                      // Song 3 : les mesures, avec le bord en train d'etre tire
    QWidget* banner = nullptr;                       // bandeau NOW / NEXT : redessine avec la vue
    int laneHeight() const { return laneH; }
    // S2a : ligne AUDIO sous les blocs (timeline seulement)
    bool showNotes = true;                           // F1a : les notes des patterns en petits traits (View, ou clic droit sur la regle ; garde)
    void setShowNotes (bool on) { showNotes = on; update(); emit showNotesChanged (on); }
    void setAudioOpen (bool on) { audioOpen = on; update(); }
    void setAudioSnap (int mode) { audioSnap = mode; update(); }
    bool audioPicked() const;                        // un bloc audio est choisi (Suppr, Cmd+C, Cmd+D : lui)
    QString placeText (double seconds) const;        // « bar 13.3 · S3 Refrain »
    void clearAudioPick() { audioTrack = audioClip = -1; update(); }
    int audioTrack = -1, audioClip = -1;             // bloc audio choisi
    enum AudioOption { AddTrack = 0, Shortest, Tallest, FreeRun, SoloAll, UnMute, UnSolo, kAudioOptions };   // F1
    bool audioHeard (int track) const;               // Mute, Solo, volume general : cette piste s'entend
    void setMeters (const std::vector<float>& peaks);
    std::function<QString (int, int)> trackFxName;   // F1 : comme Multi Audio
    std::function<int (int)> trackFxState;
    std::function<double()> audioSeconds;            // F2 : ou en est l'audio (comme Multi Audio)
    std::function<bool()> audioFollows;              // faux : Free run, l'audio ne suit pas les scenes
    std::function<bool()> isPlaying;
    std::function<double()> bpm;                     // pour le temps (min:s)

signals:
    void columnStretched (int entry, double width);  // C5 : bord d'une colonne tire (1 = largeur normale)
    void lengthClicked (int entry, const QPoint& globalPos);   // C5 : clic sur « x4 · 8 bars »
    void showEmptyChanged (bool on);                 // S1
    void labelWidthChanged (int px);                 // bord lache, ou double-clic (largeur d'origine)
    // S2a : l'audio (song_audio.cpp) ; MainWindow fait, avec Multi Audio
    void showNotesChanged (bool on);                 // F1a
    void audioOpened (bool on);
    void audioSnapMenu (const QPoint& globalPos);
    void audioMuteSolo (int track, bool solo);
    // F1 : l'en-tete de piste et la bande d'options ; done : la souris est relachee
    void audioVolume (int track, int volume, bool done);
    void audioPan (int track, int pan, bool done);
    void audioHeight (int track, int height, bool done);
    void audioOrder (int from, int to);
    void audioSends (int track, const QPoint& at);   // BUS2 : bouton aux 4 barres
    void audioFx (int track, const QPoint& globalPos);
    void audioMain (int volume, bool done);          // AV1 : volume general des pistes audio
    void audioMainMuteSolo (bool solo);
    void audioOption (int which);                    // AudioOption
    void audioMoved (int track, int index, int newTrack, double startSeconds);
    void audioTrimmed (int track, int index, double startSeconds, double fileIn, double keep);
    void audioFades (int track, int index, double fadeIn, double fadeOut);   // F2
    void audioCursorAt (double seconds);             // F2 : regle, hors du morceau : la tete de l'audio seul
    void audioFilesDropped (int track, const QStringList& files, double startSeconds);   // track -1 : nouvelle piste
    void audioTrackMenu (int track, const QPoint& globalPos);
    void audioClipMenu (int track, int index, const QPoint& globalPos, double seconds = -1);
    void songEndMoved (double seconds, bool audio);  // MA2 : END tire (audio : sur la fin du dernier son)
    void audioTrackPicked (int track, bool add, bool range);   // MA1 : clic sur un nom (-1 : ailleurs)
    void audioShow (int track, int index, double seconds);   // double-clic : dans Multi Audio
    void selectedChanged (int entry);
    void moveEntries (const QList<int>& entries, int before, bool copy);   // glisser des blocs (Option = copie)
    void lengthChanged (int entry, double bars);     // tirer le bord droit
    void entryMenu (int entry, const QPoint& globalPos);
    void emptyMenu (const QPoint& globalPos);        // clic droit dans le vide : ajouter
    void chooseScene (int entry, const QPoint& globalPos);   // double-clic : changer la scene
    void startFrom (int entry);                      // (ancien) depart au debut d'un bloc
    void cursorAt (int row);                         // clic sur la regle : curseur libre (lignes depuis le debut)
    void insertScene (int scene, int before);        // scene lachee (liste des scenes, vue Scenes)
    void cellClicked (int entry, int group, const QPoint& globalPos);   // case groupe x bloc : son pattern
    void loopRegion (int from, int to);              // zone de boucle glissee sur la regle (-1 : effacer)
    void rulerMenu (const QPoint& globalPos);        // clic droit sur la regle (effacer la zone)
    void laneMuteSolo (int group, bool solo);        // M / S d'une ligne de groupe
    void laneSelected (int group);                   // clic sur le nom : ce groupe est choisi
    void zoomChanged();                              // Cmd + molette : les curseurs suivent

protected:
    bool event (QEvent*) override;                   // infobulle d'un bloc
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;
    void contextMenuEvent (QContextMenuEvent*) override;
    void wheelEvent (QWheelEvent*) override;
    void leaveEvent (QEvent*) override;
    void dragEnterEvent (QDragEnterEvent*) override;
    void dragMoveEvent (QDragMoveEvent*) override;
    void dragLeaveEvent (QDragLeaveEvent*) override;
    void dropEvent (QDropEvent*) override;

private:
    static constexpr int kTop = 18, kRulerH = 18 + 24, kSongH = 40;   // kRulerH : apercu + regle
    int labelW = kLabelDefault;                      // largeur de la colonne des groupes (bord a glisser)
    double labelGrab = 0;
    bool onLabelEdge (const QPointF& p) const { return p.y() >= kTop && p.x() >= labelW - 6 && p.x() < labelW; }
    int laneH = 24;                                  // hauteur des lignes de groupes (ZOOM V)
    int hoverLane = -1;                              // groupe sous la souris (surligne)
    enum class Edge { None, Left, Right } edge = Edge::None;   // bord de la zone de boucle tire
    double xOfRow (int row) const { return labelW + 4 + row / double (seq::kRowsPerBar) * barPx - scrollPx; }
    double rowOfX (double x) const { return (x - labelW - 4 + scrollPx) / barPx * seq::kRowsPerBar; }
    QRectF entryRect (int i) const;                  // le bloc de l'entree i (ligne SONG)
    int entryAt (const QPointF& p) const;            // -1 : aucune
    int insertIndexAt (double x) const;              // ou inserer / deplacer, d'apres x
    std::vector<int> startRows() const;              // debut de chaque entree (lignes), + la fin
    std::vector<int> lanes() const;                  // groupes montres
    int entryAtX (double x) const;                   // bloc sous cette position (regle)
    QRectF muteBox (int lane, bool solo) const;      // M / S a gauche d'une ligne de groupe
    QRectF overview() const { return QRectF (labelW + 4, 2, width() - labelW - 8, kTop - 4); }
    void scrollFromOverview (double x);              // clic / glisser dans l'apercu
    // C5 : les colonnes (song_columns.cpp)
    static constexpr int kHeadH = 72, kEmptyH = 26;  // en-tete d'une colonne ; ligne « + 3 empty groups »
    bool columns = false, showEmpty = false, autoRows = true;
    void fitRows (int lanesShown);
    int colPx = 110, otherLaneH = 40;                // otherLaneH / otherScroll : ceux de la vue cachee
    double otherScroll = 0, stretch = 1;             // stretch : largeur pendant qu'on tire
    int hoverEdge = -1, hoverLen = -1;
    int songH() const { return columns ? kHeadH : kSongH; }
    // S2a : l'audio
    static constexpr int kAudioRow = 40, kAudioHead = 24;   // repliee ; depliee : l'en-tete (F1 : puis chaque piste a sa hauteur)
    // F1 : en-tete des pistes, le meme que dans Multi Audio (track_header.h)
    int audioTrackH (int track) const { return std::clamp (state.multi[track].height, audio::TrackHeader::kMinHeight, audio::TrackHeader::kMaxHeight); }
    QRectF audioHeadRect (int track) const;          // vide : repliee
    audio::TrackHeader audioHeader (int track) const { return { audioHeadRect (track), false, 4, audio::showSends (state, track) }; }
    int audioHeightAt (const QPointF& p) const;      // piste dont on touche le bas de l'en-tete (-1)
    QRectF audioOptionRect (int which) const;
    audio::MainVolume audioMainVolume() const;       // AV1
    int audioMainAt (const QPointF& p) const;        // audio::MainVolume::Part
    bool audioOptionOn (int which) const;
    int audioOptionAt (const QPointF& p) const;
    void paintAudioOptions (QPainter& p);
    bool audioLabelPress (QMouseEvent* e, int track);
    void audioLabelDrag (const QPointF& p);
    void audioLabelRelease();
    bool audioLabelWheel (QWheelEvent* e);
    int headTrack = -1, headFrom = 0, orderTo = -1;  // piste dont on tire un reglage ; sa valeur au debut ; sa nouvelle place
    audio::Meters meters;
    QTimer meterTimer;
    bool audioOpen = false, dropFiles = false;
    int audioSnap = 1, audioTo = -1, audioEdge = -1, dropLane = -1;
    double audioStart = 0, audioIn = 0, audioKeep = 0, audioGrab = 0, guide = -1;   // secondes ; guide -1 : pas de trait
    bool audioShown() const;
    double audioH() const;
    bool audioSplit() const { return audioOpen && ! state.multi.isEmpty(); }   // depliee : une ligne par piste
    int audioHeadH() const { return audioSplit() ? kAudioHead : kAudioRow; }
    double lanesTop() const { return kRulerH + songH() + audioH(); }   // premiere ligne de groupe
    double rowSeconds() const;
    double xOfSec (double seconds) const;
    double secOfX (double x) const;
    double snapSec (double seconds) const;
    QRectF audioLane (int track) const;              // vide : repliee, avec plusieurs pistes
    int audioLaneAt (double y) const;
    QRectF audioMuteBox (int track, bool solo) const { return audioHeader (track).button (solo ? 1 : 0); }
    QRectF audioSnapBox() const;
    QRectF audioClipRect (int track, int index) const;   // pendant le geste : la place proposee
    bool audioClipAt (const QPointF& p, int& track, int& index) const;
    bool inAudio (const QPointF& p) const;
    void audioPress (QMouseEvent* e);
    void audioDrag (QMouseEvent* e);
    void audioRelease();
    void audioHover (const QPointF& p);
    void audioMenuAt (const QPointF& p, const QPoint& global);
    void audioDoubleClick (const QPointF& p);
    QString audioTip (const QPointF& p) const;
    double audioPeak (const session::Clip& c, double inBlock, double shown, double fileIn, double width) const;
    void paintAudioClip (QPainter& p, int track, int index);
    void paintAudio (QPainter& p);
    void paintAudioLabels (QPainter& p);
    void paintGuide (QPainter& p);
    // F2 : fondus (poignees en haut des blocs, comme dans Multi Audio)
    int fadeSide = -1;
    double fadeInNow = 0, fadeOutNow = 0;
    void audioClipFades (int track, int index, double& in, double& out) const;   // secondes ; pendant le geste : proposes
    int audioFadeAt (const QPointF& p, int& track, int& index) const;            // 0 ouverture, 1 fermeture, -1
    double pxPerSec() const { return barPx / seq::kRowsPerBar / rowSeconds(); }
    // F2 : tete de lecture de l'audio quand il ne suit pas la Song (PLAY SONG eteint, Free run, Song vide)
    bool audioAlone() const;
public:                                              // MA2 (mw_song_end.cpp)
    std::function<double()> songEnd, lastSound;      // END (s ; -1 : pas pose) ; fin du dernier son
    std::function<bool (double&, double&)> audioLoop;   // la boucle de l'audio, quand il joue seul
private:
    QRectF endFlagRect() const;
    bool zoneToEnd (int lb) const;                   // MA2a : la zone de boucle contient la derniere scene : elle va jusqu'a END
    double zoneEndX (int lb) const;
    void paintEnd (QPainter& p);
    bool endAtSound = false;
    double endNow = 0;
    double audioHeadX() const;                       // -1 : rien a montrer
    void refreshAudioHead();
    double lastHeadX = -1;
    QTimer headTimer;
    // F2 : apercu, regle et ligne SONG restent en haut quand on descend dans les pistes et les groupes
    double headHeight() const { return kRulerH + songH(); }
    double stuck() const;                            // de combien on est descendu (0 : rien a faire)
    QPointF unstuck (const QPointF& p) const;        // un point de l'ecran -> le meme, dans le dessin normal
    bool pressedBelow = false;                       // geste commence sous la partie fixe : elle ne le gene pas
    bool headOnly = false;                           // on dessine seulement cette partie
    QRectF dirty;                                    // ce qui est a redessiner
    void paintAll (QPainter& p);
    void setBarPx (double px, double anchorX = -1);  // anchorX : ce point de l'ecran ne bouge pas (-1 : le bloc audio choisi, le curseur)
    void paintBeats (QPainter& p, const seq::SongBars& grid, bool overAudio = false);
    void paintTicks (QPainter& p, const QRectF& box, int startRow, int endRow, const std::vector<seq::Tick>& ticks, const QColor& color) const;
    std::vector<double> edges() const;               // x du debut de chaque bloc, + la fin (les deux vues)
    int columnEdgeAt (const QPointF& p) const;       // bord droit d'un en-tete (-1 : aucun)
    QRectF lengthRect (const QRectF& head) const;    // « x4 · 8 bars » dans l'en-tete
    bool groupUsed (int g) const;                    // un bloc du morceau le fait jouer
    int emptyGroups() const;                         // combien de groupes A-H sans pattern dans le morceau
    QRectF emptyRow (int lanesShown) const;
    void paintEmptyRow (QPainter& p, int lanesShown);   // S1 : dans les deux vues
    void paintColumns (QPainter& p);
    void paintOverview (QPainter& p, const std::vector<int>& rows);
    void paintLabels (QPainter& p, const std::vector<int>& groups);

    const seq::Sequencer& sequencer;
    const session::State& state;
    double barPx = 64, scrollPx = 0;
    enum class Drag { None, Pending, Move, Resize, Ruler, Region, Overview, Label, Column, AudioPending, AudioMove, AudioTrim, AudioVolume, AudioPan, AudioHeight, AudioOrder, AudioFade, AudioMain, End } drag = Drag::None;
    int regionA = -1, regionB = -1;                  // zone en cours de glisser
    QPointF pressPos;
    int pressEntry = -1, dropIndex = -1;
    double resizeBars = 0;
    bool copyDrag = false;                           // Option tenu pendant le glisser
};

// C5 : bandeau au-dessus du morceau : le bloc qui joue (NOW), ou on en est, le suivant (NEXT) et le temps.
// Arrete : le bloc d'ou PLAY partira (START).
class SongBanner : public QWidget
{
public:
    SongBanner (const seq::Sequencer& sequencer, SongView* view, QWidget* parent = nullptr);
    struct Now { int entry = -1, next = -1, row = 0, rows = 1, at = 0, total = 0; bool playing = false, tail = false; };   // MA2 : tail : apres les scenes, l'audio seul
    Now now() const;                                 // next -1 : fin du morceau
    double barX = -1;                                // R1 : debut de la barre au dernier dessin (-1 : pas la place)

protected:
    void paintEvent (QPaintEvent*) override;

private:
    const seq::Sequencer& sequencer;
    SongView* view;
};
