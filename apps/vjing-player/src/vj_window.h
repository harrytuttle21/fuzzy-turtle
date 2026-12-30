// Fuzzy VJing Player — la fenetre principale. Licence : GPLv3.
#pragma once
#include "../../daw-pulses/src/system_stats.h"
#include "bank.h"
#include "engine.h"
#include "output.h"

#include <QMainWindow>
#include <functional>

class OutputDialog;
class Pads;
class Preview;
class QButtonGroup;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSlider;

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
    void setPanic (bool on);
    void toggleOutput();
    void openFiles (const QStringList& files, int from = 0);
    void removeSlot (int slot);
    void moveSlot (int from, int to);
    void select (int slot);
    void outputSettings();
    void chooseVideo (int slot);                      // un fichier pour cette place, meme prise
    void tapTempo();
    void setStrobe (bool on);
    void showEffectsOf (int layer);                   // les reglages de A ou de B a droite
    void effectsOff (int layer);
    static int slotOfKey (const QKeyEvent* e);        // la place d'une touche, d'apres sa position sur le clavier ; -1 si aucune
    void say (const QString& text, bool warning = false);

    std::function<bool (const QString&, const QString&)> ask;     // question oui / non (remplacee par les tests)
    std::function<QStringList (bool)> chooseFiles;                 // choisir un ou plusieurs fichiers
    Bank bank;
    Engine engine;
    Output output;
    Preview *viewA = nullptr, *viewB = nullptr, *viewOut = nullptr;
    Pads* pads = nullptr;
    QSlider *fader = nullptr, *speed = nullptr;
    QPushButton *panic = nullptr, *outButton = nullptr, *loop = nullptr, *once = nullptr, *tap = nullptr, *strobe = nullptr, *allOff = nullptr, *cutA = nullptr, *cutB = nullptr;
    QButtonGroup *targets = nullptr, *fxLayer = nullptr;
    QDoubleSpinBox* tempo = nullptr;
    QComboBox *blend = nullptr, *strobeEvery = nullptr;
    struct EffectRow { QPushButton* on = nullptr; QSlider* amount = nullptr; QPushButton* beat = nullptr; };
    EffectRow rows[Engine::kEffects];
    QLabel *beatLight = nullptr, *strobeInfo = nullptr;
    QLabel *nameA = nullptr, *nameB = nullptr, *outInfo = nullptr, *selName = nullptr, *selInfo = nullptr, *speedText = nullptr, *fps = nullptr, *cpu = nullptr, *ram = nullptr, *message = nullptr;
    OutputDialog* dialog = nullptr;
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
    void showStrobe();
    void sendEffect (int e);
    void slotMenu (int slot, QPoint at);
    int selected = -1, lastShown = 0, silent = 0;
    QString shownName[2];
    Engine::EffectState effects[2][Engine::kEffects];
    bool warnedStrobe = false, litBeat = false;
    SystemStats stats;
    QTimer* messageTimer = nullptr;
    bool layerLate[2] {}, layerFailed[2] {};
};
