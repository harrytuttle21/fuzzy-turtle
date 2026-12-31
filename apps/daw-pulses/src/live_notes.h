// Fuzzy DAW Pulses — Live Notes (N1, 25/12) : les notes de la scene qui joue, en tres gros, pour la scene (lecture seule : on ecrit
// dans l'onglet Notes). En PLAY SONG, la ligne en cours avance toute seule sur la duree du bloc (N1a : une ligne = une ligne affichee) ; molette, fleches ou < > : a la main,
// jusqu'au bloc suivant. Licence : GPLv3.
#pragma once

#include <QColor>
#include <QStringList>
#include <QVariantAnimation>
#include <QWidget>

#include <array>
#include <functional>
#include <vector>

class QKeyEvent;
class QPushButton;

class LiveNotes : public QWidget
{
public:
    explicit LiveNotes (QWidget* parent = nullptr);

    // Ce qu'il y a a montrer (rempli par MainWindow::refreshLiveNotes)
    struct Now
    {
        bool song = false, playing = false;          // song : PLAY SONG, les places ci-dessous sont connues
        int entry = -1, at = 0;                      // bloc, et lignes depuis le debut du morceau
        double part = -1;                            // ou en est le texte, 0 a 1 (-1 : pas de duree connue)
        double block = -1;                           // ou en est le bloc, 0 a 1 (barre)
        double total = -1;                           // SL1 : ou en est le morceau, 0 a 1
        bool whole = false;                          // texte du projet : il dure tout le morceau
        QString title, bars, key, bpm, time, from, important, nextTitle, nextImportant;   // from : « Project », « Pattern A1 03 »
        QColor color, nextColor;
        QStringList lines;
        std::array<QString, 5> chords;               // N3 (31/12) : fiche du projet : Intro, Verse, Chorus, Bridge, Outro (vide : pas montre)
        int section = -1;                            // N3 : celui de la scene en cours (-1 : pas de nom reconnu)
        bool operator== (const Now&) const = default;
    };
    void setNow (const Now& n);

    enum class Follow { Auto, Held, Off };           // Held : a la main jusqu'au bloc suivant (3a) ; Off : bouton Auto eteint
    Follow follow() const { return mode; }
    int line() const;                                // la ligne en blanc (dans rows ; -1 : aucune)
    void move (int d);                               // lignes : -1 avant, +1 apres
    void toggleAuto();
    bool key (QKeyEvent* e);                         // fleches, < > (true : prise)
    std::function<void()> playPause;
    // SL1 (vue Setlist) : seulement le point important et le texte ; ni en-tete, ni bas, ni boutons. Lettres a la taille de la place
    void setTextOnly (bool on);
    // N3 (choix 3a) : « Couplet 2 » -> 1 (Verse) ; -1 : aucun des cinq
    static int sectionOf (const QString& sceneName);
    // N3a (31/12) : A- / A+ (ou Cmd + molette) : lettres du point important, des parties et du texte ; gardee par vue (cle de QSettings)
    static constexpr double kZooms[] { 0.6, 0.75, 0.87, 1.0, 1.2, 1.45, 1.75, 2.1, 2.5 };
    void setZoomKey (const QString& key);
    void changeZoom (int dir);
    bool canZoom (int dir) const { return zoomAt + dir >= 0 && zoomAt + dir < (int) std::size (kZooms); }
    std::function<void()> zoomed;
    static QString sectionName (int i);

    QSize minimumSizeHint() const override { return { 200, 120 }; }
    QSize sizeHint() const override { return { 640, 360 }; }

protected:
    void paintEvent (QPaintEvent*) override;
    void resizeEvent (QResizeEvent*) override;
    void wheelEvent (QWheelEvent*) override;
    void mousePressEvent (QMouseEvent*) override;

private:
    // N1a : une ligne affichee : un texte ecrit d'un seul trait en fait plusieurs, et defile. at : ou elle commence dans le temps
    // (0 a 1) : chaque ligne tapee a la meme duree, ses lignes affichees se la partagent
    struct Row { QString text; double y = 0, h = 0, at = 0; bool blank = false; int source = 0; };
    double unit() const;                             // 1 = maquette de 1280 x 720
    QFont sized (double px, bool bold) const;
    int placeOf (int row) const;                     // rang dans texts
    void place();                                    // hauteurs des lignes et boutons
    void scrollTo (bool animate);
    void refreshButtons();
    static int wrapFlags (const QString& text, const QFont& f, double room);   // entre les mots ; dans un mot seulement s'il ne tient pas
    double target() const;                           // defilement pour que la ligne en cours soit bien placee

    Now now;
    bool textOnly = false;                           // SL1
    std::vector<Row> rows;
    std::vector<int> texts;                          // celles qui ne sont pas vides (dans rows) : les vides ne prennent pas de temps
    Follow mode = Follow::Auto;
    int hand = 0;                                    // place choisie a la main, dans texts
    int zoomAt = 3;                                  // rang dans kZooms (3 : 1.0)
    QString zoomKey = "liveNotes/zoom";
    double zoom() const { return kZooms[zoomAt]; }
    double bodyPx = 42, zoomRest = 0;
    double amberPx = 34;                             // point important : plus petit s'il est long, jamais coupe
    // N3 (choix 1a) : bloc fixe entre le point important et le texte ; une ou deux colonnes, lettres plus petites si la place manque
    struct Part { int which; QRectF label, text; };
    std::vector<Part> parts;
    double partsPx = 28;                             // (zoom compris)
    bool partsWrap = false;
    void placeParts (double top, double budget);
    double wheelRest = 0, total = 0, scroll = 0;
    QRectF head, bar, amber, chords, body, foot;
    QVariantAnimation slide;
    QPushButton *back = nullptr, *next = nullptr, *autoButton = nullptr, *play = nullptr, *smaller = nullptr, *bigger = nullptr;
};
