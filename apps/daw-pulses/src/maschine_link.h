// Fuzzy John DAW Pulses — la Maschine MK3 / Maschine+ dans l'app Qt (libs/fuzzy-control).
//
// - Pads : lus dans la tache de fuzzy-control ; le son part TOUT DE SUITE depuis cette tache
//   (padHandler), sans attendre l'interface. L'interface est prevenue ensuite (signal pad).
// - Boutons, encodeurs, molette : signaux dans la tache de l'interface.
// - Lumieres et ecrans : redessines 30 fois par seconde au plus, et seulement s'ils ont change
//   (le trafic USB vers les ecrans peut s'entendre dans la sortie audio de la Maschine).
// Mode partage, sans sudo : l'agent NI est mis en pause tant que l'app tient les ecrans.
// Licence : GPLv3.
#pragma once
#include <QObject>
#include <QString>
#include <QTimer>

#include "fuzzy_control/display.h"
#include "fuzzy_control/lights.h"
#include "fuzzy_control/maschine_mk3.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

class MaschineLink : public QObject
{
    Q_OBJECT
public:
    using PadHandler = std::function<void (int pad, int velocity, bool down)>;   // tache des pads
    using LightPainter = std::function<void (fuzzy::control::Mk3Lights&)>;
    using ScreenPainter = std::function<void (fuzzy::control::Canvas& left, fuzzy::control::Canvas& right)>;

    explicit MaschineLink (QObject* parent = nullptr);
    ~MaschineLink() override;

    bool open();                         // ouvre la Maschine (pads, lumieres, ecrans)
    void close();                        // la rend au logiciel NI
    // RC2 : Auto : elle est prise des qu'elle est branchee (au lancement, apres, ou rebranchee) ;
    // Manual : seulement par open() (bouton Connect). Apres giveBack(), plus reprise toute seule.
    void setAutoConnect (bool on);
    bool autoConnect() const { return automatic; }
    void giveBack();                     // close(), et on la laisse au logiciel NI jusqu'au prochain open()
    bool isOpen() const { return device && device->isOpen(); }
    QString status() const { return statusText; }
    QString product() const { return productName; }

    void setPadHandler (PadHandler h) { padHandler = std::move (h); }
    void setLightPainter (LightPainter p) { paintLights = std::move (p); }
    void setScreenPainter (ScreenPainter p) { paintScreens = std::move (p); }

    // Settings > Hardware : courbe des pads (0.35 tres doux ... 1.6 dur), velocite minimale,
    // luminosite des boutons (0 faible, 1 normale, 2 forte, 3 maximale). Fichier partage avec
    // le pilote seul : ~/.config/fuzzy-turtle/hardware.json
    struct Hardware { double curve = 0.5; int minVelocity = 1; int brightness = 1; };
    static Hardware loadHardware();
    static bool saveHardware (const Hardware& h);
    void setHardware (const Hardware& h);
    Hardware hardware() const { return hw; }

    void updateLights() { lightsDirty = true; }      // redessiner au prochain tour
    void updateScreens() { screensDirty = true; }
    void setScreenParts (bool on) { screenParts = on; }   // C1 : ecrans envoyes par petits bouts (clavier de l'ecran droit)

signals:
    void pad (int pad, int velocity, bool down);
    void button (const QString& name, bool down);
    void knob (int index, int delta);
    void jog (int delta);
    void statusChanged();
    void unplugged();                    // RC2 : debranchee en marche (pads deja relaches)
    void reconnected();                  // RC2 : reprise toute seule

private:
    void poll();
    void sendScreenPart();               // C1 : un bout (kPartRows lignes), puis le suivant apres les notes en attente
    static constexpr int kPartRows = 32; // ~30 Ko, environ 3,5 ms (mesure du 19/12 : 520 Ko = 60 ms)
    bool openScreens();
    void release();                      // ferme l'appareil (sans rendre l'agent NI)
    void lostDevice();
    void search();                       // toutes les 2 s tant qu'elle manque (Auto)
    void updateSearch();

    std::unique_ptr<fuzzy::control::MaschineMk3> device;
    std::unique_ptr<fuzzy::control::Mk3Lights> lights;
    fuzzy::control::Mk3Display display;
    bool screens = false, niPaused = false;
    bool lightsDirty = true, screensDirty = true;
    bool screenParts = false, partWaiting = false;
    PadHandler padHandler;
    LightPainter paintLights;
    ScreenPainter paintScreens;
    std::mutex lock;
    std::vector<fuzzy::control::Event> pending;      // evenements a passer a l'interface
    QTimer timer, searchTimer;
    std::unique_ptr<fuzzy::control::DeviceWatch> watch;   // RC2
    bool automatic = false, givenBack = false, quiet = false;
    int openTries = 0, screenTries = 0;
    QString statusText, productName;
    Hardware hw = loadHardware();
    std::atomic<int> minVelocity { 1 };
    std::unique_ptr<fuzzy::control::Calibration> cal;   // calibration de la Maschine ouverte
    void applyLevels (fuzzy::control::Calibration& c) const;
};
