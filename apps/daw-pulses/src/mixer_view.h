// Fuzzy John DAW Pulses — mixeur : 8 voies (la banque de groupes en cours) + master.
// Chaque voie : vumetre dans la couleur du groupe, et le volume = un petit trait blanc
// que l'on deplace a la souris (ou molette ; double-clic = 100). Licence : GPLv3.
#pragma once
#include "session.h"

#include <QPointF>
#include <QTimer>
#include <QWidget>

#include <array>
#include <functional>
#include <vector>

class MixerView : public QWidget
{
    Q_OBJECT
public:
    // sounds = false : 8 voies de groupes + master ; true : les 16 sons du groupe choisi (onglet Sounds)
    explicit MixerView (session::State& state, bool sounds = false, QWidget* parent = nullptr);

    void setLevels (const std::array<float, 17>& peaks);   // groupes 0-15 + master (0-1)
    void setBusLevels (const std::vector<float>& peaks);    // BUS1 : les 4 bus
    void setSoundLevels (const std::vector<float>& peaks); // 256 sons : groupe x 16 + son - 1
    std::function<QString (int)> soundName;                 // nom du son 1-16 du groupe choisi
    std::function<void (int)> soundClicked;                 // clic sur le nom : ce son au clavier (1-16)
    // Effets en insert (V5b), voies des groupes : 4 cases sous chaque voie et sous le master.
    // chaine 0-15 = groupe, 16 = master ; nom de l'effet ("" = case vide)
    std::function<QString (int, int)> fxName;
    // Nom de l'instrument charge sur un son (vue Sounds) : "" = rien
    std::function<QString (int)> soundSource;
    // E3 : texte de la ligne OUT d'une voie (0-7 ou 0-15) ; second : 0 = Main, 1 = ailleurs, 2 = ailleurs mais absente de la carte
    std::function<std::pair<QString, int> (int)> outText;
    int groupAt (int strip) const { return groupOf (strip); }
    // BUS1 : voies 0-7 : groupes, 8 : master, 9-12 : les 4 bus (dessines entre les deux) ; -1 : pas un bus
    int busOf (int strip) const { return ! soundsMode && strip >= 9 && strip < 13 && ! isAudio (strip) ? strip - 9 : -1; }
    // AV1 : toutes les pistes audio ensemble : la derniere voie, dessinee juste apres les groupes (ni pan, ni effets, ni sortie)
    int audioStrip() const { return soundsMode ? -1 : showBuses ? 13 : 9; }
    bool isAudio (int strip) const { return ! soundsMode && strip == audioStrip(); }
    void setAudioLevel (float peak);
    bool showBuses = false;                                 // les bus et les envois (bouton « Buses » sous le master)
    void setShowBuses (bool on);
    QSize sizeHint() const override { return { 460, (soundsMode ? 278 : 318) + (int) sendRow() }; }
    QSize minimumSizeHint() const override { return { 300, (soundsMode ? 218 : 248) + (int) sendRow() }; }

signals:
    void allMuteClicked();                                  // M sous MASTER : Mute general
    void busStarting();                                     // BUS1 : avant un changement (envoi, volume ou pan d'un bus) : Cmd+Z
    void busChanged (const QString& what);                  // what : ce qui a change, a la fin du geste ; vide : il continue
    void busNameClicked (int bus);                          // double-clic ou clic droit sur son nom
    void showBusesChanged (bool on);
    void volumeChanged();                                   // un volume (ou un pan) a bouge
    void muteSoloChanged();                                 // bouton M ou S d'une voie
    void fxClicked (int chain, int slot);                   // case d'effet : vide = choisir, sinon fenetre
    void fxBypassClicked (int chain, int slot);             // petit bouton a droite de la case
    void fxMenuRequested (int chain, int slot, const QPoint& global);   // clic droit
    void fxChainToggled (int chain);                        // bouton FX : toute la chaine (V5d)
    void fxMoved (int chain, int from, int to);             // effet glisse a une autre place (V5d)
    void outClicked (int strip, const QPoint& global);      // E3 : ligne OUT d'une voie : choisir sa sortie

protected:
    bool event (QEvent*) override;                          // BUS1 : info-bulles
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void mouseReleaseEvent (QMouseEvent*) override;
    void mouseDoubleClickEvent (QMouseEvent*) override;
    void wheelEvent (QWheelEvent*) override;

private:
    double wheelRest = 0;                            // RC4b2 : Cmd + molette
    int wheelStrip = -1;
    int stripAt (double x) const;                           // 0-7 voies, 8 = master, -1 = rien
    QRectF meterRect (int strip) const;
    // Boutons sous la voie : 0 = M (mute), 1 = S (solo), 2 = FX (V5d : toute la chaine d'effets).
    // Le master n'a que le bouton FX, centre.
    QRectF buttonRect (int strip, int which) const;
    QRectF panRect (int strip) const;                       // pan gauche / droite (sous M et S)
    void setPanFromX (int strip, double x);
    bool panDrag = false;
    std::atomic<int>& volumeOf (int strip);
    int groupOf (int strip) const;                          // groupe 0-15, -1 = master (Sounds : le son 0-15)
    const bool soundsMode;
    int total() const { return soundsMode ? 16 : showBuses ? 14 : 10; }   // voies dessinees
    bool isMaster (int strip) const { return ! soundsMode && strip == 8; }
    double stripW() const { return width() / (soundsMode ? 16.0 : showBuses ? 14.8 : 10.6); }
    int levelOf (int strip) const { return isMaster (strip) ? 16 : isAudio (strip) ? 21 : busOf (strip) >= 0 ? 17 + busOf (strip) : groupOf (strip); }
    // BUS1 : les 4 cases d'envoi d'un groupe (BUS2 : ou d'un son)
    double sendRow() const { return ! showBuses ? 0.0 : soundsMode ? 34.0 : 26.0; }
    int& sendOf (int strip, int bus)                        // BUS2 : du groupe, ou du son du groupe choisi
    {
        return (soundsMode ? st.soundSend[(size_t) (st.group * 16 + strip)] : st.groupSend[(size_t) groupOf (strip)])[(size_t) bus];
    }
    QString sendWhat (int strip) const;                     // « Send of group A »
    QRectF sendRect (int strip, int bus) const;             // vide : pas d'envoi ici
    bool sendAt (const QPointF& p, int& strip, int& bus) const;
    QRectF busesRect() const;                               // bouton « Buses », sous le master
    int sendStrip = -1, sendBus = -1, sendFrom = 0;         // envoi qu'on tire
    double sendY = 0;
    void setSend (int strip, int bus, int level);
    bool undoable (int strip) const { return busOf (strip) >= 0 || isAudio (strip); }   // Cmd+Z par busStarting / busChanged
    QString volumeWhat (int strip) const;
    void busDone (const QString& what) { emit busChanged (what); }
    QString busText (int bus) const { return st.busTitle (bus); }
    double stripLeft (int strip) const;
    std::atomic<int>& panOf (int strip);
    std::atomic<bool>& muteOf (int strip);
    std::atomic<bool>& soloOf (int strip);
    int shownGroup = -1;                                    // Sounds : groupe des niveaux affiches
    void setVolumeFromY (int strip, double y);
    void applyLevels (const float* peaks, size_t count, size_t first);
    // Effets (V5b)
    static constexpr int kFxRows = 4;
    // V5i : le vumetre ne s'etire plus sans fin quand la fenetre grandit. Au-dela de kMaxMeter,
    // la hauteur en trop (spare) va aux effets : cases plus hautes, bandeau plus large.
    static constexpr double kMaxMeter = 240.0;
    double meterTop() const { return soundsMode ? 38.0 : 22.0; }
    double spare() const;
    static constexpr double kOutRow = 18.0;          // E3 : ligne OUT
    double fxArea() const { return (soundsMode ? 22.0 : 76.0) + kOutRow + sendRow(); }   // hauteur gardee sous les voies
    double rackArea() const { return soundsMode ? 36.0 : 0.0; }  // bandeau du son deplie (V5g)
    double bandHeight() const { return rackArea() + std::min (spare(), 30.0); }
    double bandTop() const;                          // le bandeau se place sous les voies
    double fxStep() const { return 16.0 + std::min (spare(), 40.0) / 4.0; }
    int chainOf (int strip) const;
    int fxOpenSound = -1;                                   // Sounds : son dont le rack est ouvert
    QRectF fxLineRect (int strip) const;                    // ligne « FX 2 » d'un son
    QRectF outRect (int strip) const;                       // E3 : ligne « OUT 3-4 » (vide : master)
    QRectF rackCloseRect() const;
    QRectF fxRect (int strip, int slot) const;              // case entiere
    QRectF fxBypassRect (int strip, int slot) const;        // bouton bypass (a droite)
    bool fxAt (const QPointF& p, int& strip, int& slot) const;
    // Glisser-deposer d'un effet dans sa voie (V5d) : on attend le relachement pour savoir si
    // c'est un clic (ouvrir la fenetre) ou un deplacement.
    int fxPressStrip = -1, fxPressSlot = -1, fxDropSlot = -1;
    bool fxDragging = false;
    QPointF fxPressPos;

    session::State& st;
    std::array<float, 22> hold {};                          // trait de crete (reste ~1 s)
    std::array<int, 22> holdTicks {};
    std::array<float, 22> shown {};                         // niveaux affiches (retombent doucement)
    QTimer fall;
    int dragging = -1;
};
