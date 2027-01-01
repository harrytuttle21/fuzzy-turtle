// Fuzzy VJing Player — la fenetre principale. Licence : GPLv3.
#pragma once
#include "../../daw-pulses/src/system_stats.h"
#include "bank.h"
#include "cameras.h"
#include "endurance.h"
#include "engine.h"
#include "maschine.h"
#include "midi.h"
#include "output.h"

#include <QJsonObject>
#include <QElapsedTimer>
#include <QMainWindow>
#include <QProcess>
#include <functional>
#include <random>
#include <fuzzy/look.h>

class LearnOverlay;
class MidiDialog;
class OutputDialog;
class Pads;
class Preview;
class ShapePanel;
class TitlePanel;
class QButtonGroup;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QSlider;
class QTabBar;
class QTimer;
class QVBoxLayout;
class QAction;
class QActionGroup;

class VjWindow : public QMainWindow
{
    Q_OBJECT
public:
    VjWindow();
    ~VjWindow() override;
    enum Target { Auto = 0, ToA = 1, ToB = 2 };
    void press (int slot);                            // joue ce clip, ou choisit un fichier si la place est vide
    int layerFor (Target t) const;                    // « Auto » : la couche la moins visible
    void setFade (int percent);
    // Une forme ou un texte se range dans une place, et se montre par-dessus les deux videos : une forme et un texte a la fois,
    // le texte devant (vj_shapes.cpp)
    void newShape (int slot = -1);                    // sans place donnee : la premiere vide
    void toggleTop (int slot);
    void changeShape (const Shape& s);                // celle qui est choisie
    void newTitle (int slot = -1);
    void emptyLayer (int l);                          // enleve la video d'une couche : pour n'y garder qu'une forme ou un texte
    void changeTitle (const Title& t);
    void topOff();                                    // les deux
    // Une webcam se range dans une place et joue sur une couche, comme un clip (vj_camera.cpp)
    void newCamera (const camera::Device& d, int slot = -1);           // la place peut deja avoir une camera : elle change
    void playCamera (int slot, int layer);
    int selected_() const { return selected; }
    const QWidget* ownHead_() const { return ownHead; }
    int topSlot (int k = 0) const { return bank.find (topId[k]); }      // 0 : la forme ; 1 : le texte
    void setPanic (bool on);
    void toggleOutput();
    void openFiles (const QStringList& files, int from = 0);
    void removeSlot (int slot);
    void moveSlot (int from, int to);
    void select (int slot);
    void outputSettings();
    void showBank (int b);
    void renameBank (int b);
    void removeBank (int b);

    // Le projet. Tout est garde dans la session a chaque geste : quitter ou planter ne perd rien, meme sans enregistrer
    QJsonObject state() const;
    void newProject();
    void openProject (const QString& folder);         // demande lequel si vide
    bool saveProject();
    bool saveProjectAs();
    void saveWithVideos();                            // copie aussi les videos, a part
    bool isUnsaved() const;
    bool isCopying() const { return copying != nullptr; }
    // « Optimize for live » : une copie HAP dans le dossier du projet, une video apres l'autre, pendant qu'on prepare la suite
    void optimize (const QList<int>& slots_, bool reverse = false);
    void optimizeBank();
    void cancelOptimizing();
    bool isOptimizing() const { return optimizing != nullptr; }
    void useOriginal (int slot);
    void cleanCopies();
    void setReverse (bool on);                        // le clip choisi
    const QString& projectFolder() const { return folder; }
    void writeSession();
    void chooseVideo (int slot);                      // un fichier pour cette place, meme prise
    void tapTempo();
    void setFollow (bool on);                         // le tempo recu par MIDI (MIDI Clock)
    bool isFollowing() const;
    void setSource (Engine::Source s);                // rien, MIDI Clock ou Ableton Link ; le bouton Clock garde le dernier choisi
    bool onLink() const;
    // L'essai de 2 heures (vj_endurance.cpp)
    void testOrStop();
    void startTest (bool alone);
    void endTest();
    void showTest();
    void playAlone();
    Endurance endurance;
    void setTheme (fuzzy::theme::Choice c);
    QActionGroup* themeActions = nullptr;
    // Le mode Live (vj_live.cpp) : cache les reglages, agrandit ce qui se joue, bloque ce qui ne se rattrape pas sur scene
    void setLive (bool on);
    bool isLive() const;
    void setStrobe (bool on);
    void showEffectsOf (int layer);                   // les reglages de A ou de B a droite
    void showPage (int p);
    void effectsOff (int layer);
    // Le MIDI (vj_midi.cpp). Une commande a un nom : « clip3 », « fader », « A.vhs.on »... C'est ce nom qui est appris
    struct Command { QString id, name; enum Kind { Button, Toggle, Knob, List } kind; };
    static const QList<Command>& commands();
    static QString nameOf (const QString& id);
    bool isOn (const QString& id) const;
    void setOn (const QString& id, bool on);
    void setValueOf (const QString& id, double v);
    void onMidi (const midi::Message& m);
    void setLearning (bool on);
    bool isLearning() const { return learning; }
    void pick (const QString& id);                    // la commande a apprendre ; la prochaine touche la prendra
    const QString& picked() const { return pickedId; }
    void nextClips();                                 // les 15 autres clips sur les touches suivantes
    void midiSettings();
    QList<std::pair<QRect, QString>> learnTargets (const QWidget* in) const;      // ce qui peut s'apprendre, et ou
    // La Maschine (vj_maschine.cpp) : les memes commandes que le MIDI, a des places fixes, avec ses lumieres et ses deux ecrans
    void connectMaschine (Maschine::Model m);
    void onPad (int pad, bool down);
    void onButton (const QString& name, bool down);
    void onKnob (int number, int delta);
    void onJog (int delta);
    Maschine::Lights maschineLights() const;
    void drawMaschine (fuzzy::control::Canvas& left, fuzzy::control::Canvas& right);
    static int slotOfKey (const QKeyEvent* e);        // la place d'une touche, d'apres sa position sur le clavier ; -1 si aucune
    void say (const QString& text, bool bad = false);

    std::function<bool (const QString&, const QString&)> ask;     // question oui / non (remplacee par les tests)
    std::function<QStringList (bool)> chooseFiles;                 // choisir un ou plusieurs fichiers
    std::function<int (const QString&, const QStringList&)> choose;          // le numero du bouton ; le dernier annule
    std::function<QString (const QString&, const QString&)> askName;         // titre, nom actuel
    std::function<QString()> askOpen;
    std::function<QString (const QString&)> askSave;                         // dossier propose
    Bank bank;
    Cameras cameras;
    Engine engine;
    Output output;
    Preview *viewA = nullptr, *viewB = nullptr, *viewOut = nullptr;
    Pads* pads = nullptr;
    QSlider *fader = nullptr, *speed = nullptr;
    QPushButton *panic = nullptr, *outButton = nullptr, *loop = nullptr, *once = nullptr, *reverse = nullptr, *jobCancel = nullptr, *tap = nullptr, *strobe = nullptr, *allOff = nullptr, *cutA = nullptr, *cutB = nullptr, *clockButton = nullptr, *live = nullptr, *topButton = nullptr, *tabLook = nullptr, *tabOwn = nullptr, *tabEffects = nullptr;
    QButtonGroup *targets = nullptr, *fxLayer = nullptr, *fxPage = nullptr;
    QDoubleSpinBox* tempo = nullptr;
    QTabBar* tabs = nullptr;
    ShapePanel* shapes = nullptr;
    TitlePanel* titles = nullptr;
    QComboBox *blend = nullptr, *strobeEvery = nullptr;
    struct EffectRow { QPushButton* on = nullptr; QSlider* amount = nullptr; QPushButton* beat = nullptr; };
    EffectRow rows[6];                                // une page
    int fxShown = 0;                                  // 0 : effets 1 a 6 ; 1 : 7 a 12
    QLabel* pageDot[2] {};
    QLabel *beatLight = nullptr, *strobeInfo = nullptr;
    QLabel *nameA = nullptr, *nameB = nullptr, *outInfo = nullptr, *selName = nullptr, *selInfo = nullptr, *speedText = nullptr, *fps = nullptr, *cpu = nullptr, *ram = nullptr, *maschineText = nullptr, *message = nullptr, *jobText = nullptr;
    QProgressBar* jobBar = nullptr;
    OutputDialog* dialog = nullptr;
    MidiDialog* midiDialog = nullptr;
    midi::Input midiIn;
    midi::Map midiMap;
    Maschine maschine;
    LearnOverlay* overlay = nullptr;
    QWidget *learnBar = nullptr, *footer = nullptr;
    QLabel* learnText = nullptr;
    QPushButton* learnNext = nullptr;
protected:
    bool eventFilter (QObject* o, QEvent* e) override;
    void keyPressEvent (QKeyEvent* e) override;
    void closeEvent (QCloseEvent* e) override;
    void changeEvent (QEvent* e) override;
private:
    void buildMenus();
    QWidget* buildTop();
    QWidget* buildViews();
    QWidget* buildFader();
    QWidget* buildClips();
    QWidget* buildClip();
    void showClip();
    void showOutput();
    void showNames();
    void showTabs();
    void showTitle();
    void showPlaying();                               // les reperes A et B, dans la banque affichee
    void launch (int slot, int layer);
    void apply (const QJsonObject& state);
    void touch();
    bool leave();                                     // faux : on reste sur ce projet
    bool write (const QString& to);
    QString placeToSave (const QString& proposed);    // verifie ce qui s'y trouve deja
    void remember (const QString& f);
    void fillRecent (QMenu* m);
    void showStrobe();
    void showClock();
    void wearTheme();
    fuzzy::theme::Choice theme = fuzzy::theme::Choice::dark;
    double ownTempo = 120;                            // celui du projet : une horloge recue ne le modifie pas
    int clockShown = -1;                              // 0 eteint, 1 attend, 2 suit
    QString clockFrom;
    double clockSeen = 0;
    int clockSteady = 0;
    bool locked();                                    // en mode Live : le dit, et rend vrai
    void buildLive();
    bool holdDone = false;                            // la sortie vient d'etre eteinte par un appui long : ce clic ne compte plus
    QTimer* hold = nullptr;
    QList<QWidget*> settings;                         // cache en mode Live
    QList<QAction*> risky;                            // bloque en mode Live
    int topId[2] { 0, 0 };                            // la forme et le texte montres ; ils restent quand on change de banque
    QString topName[2];
    Over topOn[2] { Over::Front, Over::Front };
    camera::Device playingCamera[2];                  // celle de chaque couche ; vide si c'est un clip
    void buildCameras();
    void buildTest (QMenu* m);
    void testSecond (double f, bool late);
    QAction* testAction = nullptr;
    QTimer *selfPlay = nullptr, *glide = nullptr;
    QProcess testAwake;                               // le Mac ne s'endort pas pendant l'essai
    QString lastTest;
    int testBank = 0, testStep = 0, glideTo = 0;
    std::mt19937 dice { std::random_device {}() };
    QMenu* sourceMenu = nullptr;
    QActionGroup* sources = nullptr;
    void fillCameras (QMenu* m, int slot);            // celles qui sont branchees
    void keepCameras();
    bool cameraAllowed (std::function<void()> then);  // faux : pas encore ; « then » si la reponse est oui
    void lower (int k);                               // l'enlever
    int emptyFor (int slot);                          // ou ranger une forme ou un texte ; -1, et c'est dit
    bool ownTab = true;                               // a droite, pour une forme ou un texte : ses reglages, ou les effets
    bool lookTab = false;                             // pour un texte : Look, plutot que Text
    QWidget* buildShape();
    void showPanel();
    void showTop();
    QLabel* ownName = nullptr;
    QWidget *ownHead = nullptr, *fxBox = nullptr;
    QWidget *topBar = nullptr, *clipCard = nullptr;
    QVBoxLayout* parts = nullptr;                     // apercus, crossfader, clips
    void sendEffect (int row);
    void slotMenu (int slot, QPoint at);
    int selected = -1, lastShown = 0, silent = 0;
    QString shownName[2];
    int playingId[2] { 0, 0 }, pendingId = 0, pendingLayer = 0, found = 0;
    QString folder;
    QJsonObject saved;                                // l'etat au dernier enregistrement
    QTimer* sessionTimer = nullptr;
    bool applying = false;
    struct Copying;
    std::shared_ptr<Copying> copying;
    struct Held { bool before = false; QElapsedTimer since; QString device; };
    QHash<QString, Held> held;                        // appui long : la commande reprend son etat quand on relache
    bool learning = false;
    QString pickedId;
    int nextFrom = -1;
    QAction *learnAction = nullptr, *liveAction = nullptr;
    void buildMidi (QVBoxLayout* page);
    void showLearning();
    void placeOverlay();
    void act (const QString& id, const midi::Message& m);
    void trigger (const QString& id, const QString& device, bool holds);
    void release (const QString& id);
    void letGo (const QString& device);               // debranche : rien ne reste enfonce
    void buildMaschine (QMenu* menu);
    void showMaschine();                              // envoie ce qui a change, s'il y a quelque chose
    QHash<QString, QString> pressed;                  // bouton de la Maschine tenu : sa commande (Shift a pu changer entre-temps)
    bool shiftDown = false, selectDown = false, tempoDown = false;
    double fine[8] {};                                // un encodeur bouge de moins d'un pour cent a la fois
    QImage playingPicture[2];
    QByteArray drawnMaschine;
    QHash<qint64, std::vector<fuzzy::control::Rgb>> thumbs;
    const std::vector<fuzzy::control::Rgb>& thumb (const QImage& i, int w, int h);
    double valueOf (const QString& id) const;         // de 0 a 1
    struct Optimizing;
    std::unique_ptr<Optimizing> optimizing;
    QTimer* jobTimer = nullptr;
    void sendOptions();                               // boucle, vitesse, sens : aux couches qui jouent le clip choisi
    void nextVideo();
    void followVideo();
    Engine::EffectState effects[2][Engine::kEffects];
    bool warnedStrobe = false, litBeat = false;
    SystemStats stats;
    QTimer* messageTimer = nullptr;
    bool layerLate[2] {}, layerFailed[2] {};
};
