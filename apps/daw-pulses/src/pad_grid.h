// Fuzzy John DAW Pulses — les 16 pads a l'ecran (comme sur la Maschine : 1 en bas a gauche).
// Licence : GPLv3.
#pragma once
#include <QColor>
#include <QElapsedTimer>
#include <QSet>
#include <QTimer>
#include <QWidget>

#include <array>
#include <functional>

inline constexpr const char* kPadMime = "application/x-fuzzy-pad";   // pad glisse (numero, pour le pattern)
inline constexpr const char* kSoundMime = "application/x-fuzzy-sound"; // "groupe:pad" (copier / deplacer le son)
inline constexpr const char* kGroupMime = "application/x-fuzzy-group"; // groupe glisse (copier / deplacer)

class QMimeData;
class QPainter;
class PadGrid : public QWidget
{
    Q_OBJECT
public:
    explicit PadGrid (QWidget* parent = nullptr);

    // L1 (25/12, 5a) : les 16 sons en liste, 1 en haut (2 colonnes si le panneau est bas) ; memes gestes que les pads
    void setListMode (bool on);
    bool listMode() const { return list; }
    std::function<int()> clickVelocity;              // liste : velocite d'un clic (une ligne est trop basse pour « en haut = fort »)
    void setColor (const QColor& c) { color = c; update(); }
    // V6y13 : couleur propre a chaque pad (non valide = celle du groupe)
    void setPadColors (const std::array<QColor, 16>& c) { if (c != padColors) { padColors = c; update(); } }
    // Loop SP : pads dont la boucle tourne (cadre qui clignote, mot LOOP)
    void setLatched (const std::array<bool, 16>& on) { latched = on; update(); }
    // V6y9 : mode de boucle du son de chaque pad : 'L' Loop (LOOP bleu), 'P' Loop SP (SP vert), 0 aucun
    void setLoops (const std::array<char, 16>& l) { if (l != loops) { loops = l; update(); } }
    void setBlink (bool on) { blink = on; update(); }
    void setMarks (int pad, const QString& text) { marks[(size_t) pad - 1] = text; update(); }   // LINK / CUT
    void setGroup (int g) { if (g != group) lightsOff(); group = g; }   // groupe affiche (pour glisser un son)
    // Plusieurs pads choisis : Shift + clic = ligne / colonne / rectangle depuis le dernier pad,
    // Cmd (Ctrl) + clic = ajouter / retirer un pad. Un clic simple efface la selection.
    QList<int> selection() const;
    void selectAll();                                // V6y10 : Ctrl / Cmd + A : les 16 pads
    // V6y10 : cadre pointille deplace par les fleches (0 = aucun) ; il ne joue pas et ne choisit pas le son
    int keyCursor() const { return cursorPad; }
    void setKeyCursor (int pad) { if (pad != cursorPad) { cursorPad = pad; update(); } }
    void moveKeyCursor (int dx, int dy);             // dy > 0 : vers le haut ; part du dernier pad clique
    void toggleChosen (int pad);                     // Shift + Entree : ajoute / retire ce pad (cadre orange)
    void clearSelection() { chosen.clear(); update(); emit selectionChanged(); }
    void setSelected (int pad) { selected = pad; update(); }
    void setLabel (int pad, const QString& text) { labels[(size_t) pad - 1] = text; update(); }
    void flash (int pad, bool down);                 // pad frappe (souris ou Maschine)
    // S1 (25/12, 2b) : une note du pattern allume son pad, plus doucement qu'une frappe, le temps de la note (90 ms au moins)
    void light (int pad, int ms);
    void lightsOff();
    bool isLit (int pad) const { return litUntil[(size_t) pad - 1] > 0; }

    QSize sizeHint() const override { return { 420, 420 }; }
    QSize minimumSizeHint() const override { return { 220, 220 }; }   // texte encore lisible
    void setTags (const std::array<char, 16>& t) { tags = t; update(); }   // M / S par pad
    void setArps (const std::array<bool, 16>& a) { if (a != arps) { arps = a; update(); } }   // V6s : repere ARP
    // V6s1g : fonction Shift de chaque pad, en petit en haut a droite (vide : rien)
    void setShiftLabels (const std::array<QString, 16>& l) { if (l != shiftLabels) { shiftLabels = l; update(); } }
    // RC4b2 : touche de l'ordinateur qui joue ce pad, a cote du numero (vide : rien)
    void setKeyLabels (const std::array<QString, 16>& l) { if (l != keyLabels) { keyLabels = l; update(); } }
    void setEmpty (const std::array<bool, 16>& e) { empty = e; update(); }  // sons sans instrument
    bool hasHeightForWidth() const override { return ! list; }
    int heightForWidth (int w) const override { return w; }

    static QStringList audioFiles (const QMimeData* mime);   // fichiers audio et instruments, par ordre de nom (C2 : aussi Drums)

signals:
    void pressed (int pad, int velocity);
    void released (int pad);
    void menuRequested (int pad, const QPoint& globalPos);
    void filesDropped (int pad, const QStringList& paths);   // fichiers audio deposes (Finder)
    void midiDropped (const QString& path, int sound);       // fichier .mid depose sur un pad
    void soundDropped (int fromGroup, int fromPad, int toPad, const QPoint& globalPos);   // pad lache sur un pad
    void selectionChanged();

protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;      // glisser un pad vers le pattern
    void contextMenuEvent (QContextMenuEvent*) override;   // clic droit, deux doigts, Ctrl + clic
    void dragEnterEvent (QDragEnterEvent*) override;  // fichiers audio depuis le Finder
    void dragMoveEvent (QDragMoveEvent*) override;
    void dragLeaveEvent (QDragLeaveEvent*) override;
    void dropEvent (QDropEvent*) override;

private:
    bool list = false;
    int listColumns() const { return height() >= 16 * 18 ? 1 : 2; }
    void paintRow (QPainter& g, int pad) const;      // L1
    int padAt (const QPointF& p) const;
    QRectF padRect (int pad) const;
    QFont mainFont() const;                          // police des numeros (taille selon les pads)
    QFont loopFont() const;                          // V6y9 : LOOP / SP
    QString loopText (int pad) const;                // V6y9 : « LOOP », « SP » ou rien (Shift tenu : rien)
    QRectF soloMuteRect (int pad) const;             // V6y9 : place de M / S (loin du numero)

    QColor color { 252, 95, 0 };
    std::array<QColor, 16> padColors;                // V6y13

    std::array<bool, 16> latched {};
    std::array<char, 16> loops {};                   // V6y9

    bool blink = false;
    std::array<QString, 16> marks;
    int cursorPad = 0;                               // V6y10
    int selected = 1, mousePad = 0;
    QPointF pressPos;
    int dropPad = 0;
    int group = 0;
    QSet<int> chosen;                                // pads choisis (Shift / Cmd + clic)
    int anchor = 0;                                  // depart d'une selection Shift + clic                                 // pad vise pendant un depot de fichiers
    std::array<QString, 16> labels;
    std::array<bool, 16> down {};
    std::array<qint64, 16> litUntil {};              // S1 : allume jusque-la (ms de l'horloge) ; 0 : eteint
    QElapsedTimer litClock;
    QTimer litTimer;                                 // seulement tant qu'un pad est allume
    void litTick();
    QColor fillOf (int pad) const;                   // le fond d'un pad ou d'une ligne
    std::array<char, 16> tags {};
    std::array<bool, 16> arps {};
    std::array<QString, 16> shiftLabels {};          // V6s1g
    std::array<bool, 16> empty {};
    std::array<QString, 16> keyLabels {};            // RC4b2
};
