// fuzzy-control : connexion a la Maschine MK3 / Maschine+.
//
// Mode partage (par defaut, sans sudo) : pads / boutons / lumieres a travers le pilote HID du
// systeme (hidapi), ecrans par libusb sur la seule interface 5. Rien n'est detache : la carte
// son de la Maschine reste disponible. Sur macOS, l'agent NI (NIHostIntegrationAgent) tient
// les ecrans : il faut le mettre en pause (voir ni_agent.h).
// Mode exclusif (ancien, sudo) : libusb detache les pilotes ; la carte son disparait.
#pragma once
#include "decoder.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <thread>

struct libusb_context;
struct libusb_device_handle;
struct hid_device_;

namespace fuzzy::control {

class MaschineMk3
{
public:
    static constexpr uint16_t kVendor = 0x17cc;
    static constexpr uint16_t kProductMk3 = 0x1600;
    static constexpr uint16_t kProductPlus = 0x1820;
    static constexpr int kHidInterface = 4;         // MK3 (Maschine+ : 5)
    static constexpr int kDisplayInterface = 5;     // MK3 (Maschine+ : 6)
    static constexpr int kHidInterfacePlus = 5;
    static constexpr int kDisplayInterfacePlus = 6;

    enum class Access { Shared, Exclusive };
    // Pad sans nouvelles depuis ce delai : considere comme relache (relachement perdu)
    // Garde des pads : un pad tenu sans nouvelle de la Maschine depuis 10 s est relache (filet
    // contre une note bloquee). Avant : 1,2 s, qui coupait les notes tenues immobiles (piano, accords).
    static constexpr std::chrono::milliseconds kPadTimeout { 10000 };
    using Callback = std::function<void (const Event&)>;

    MaschineMk3();
    ~MaschineMk3();
    MaschineMk3 (const MaschineMk3&) = delete;
    MaschineMk3& operator= (const MaschineMk3&) = delete;

    // Ouvre la Maschine et reserve l'interface des pads / boutons.
    // En cas d'echec, renvoie false et explique pourquoi dans `error`.
    // `model` : kProductMk3 ou kProductPlus, celle-la seulement ; 0 : la premiere trouvee (MK3 d'abord).
    bool open (std::string& error, Access access = Access::Shared, uint16_t model = 0);
    void close();
    bool isOpen() const { return hid != nullptr || claimed; }
    // RC2 : la Maschine a ete debranchee (ou eteinte) : la lecture s'est arretee, les pads tenus ont ete
    // relaches (PadOff deja envoyes). Il faut close(), puis open() quand elle revient.
    bool lost() const { return gone.load(); }
    Access access() const { return mode; }
    std::string productName() const { return product; }

    // Lit la Maschine dans une tache a part et appelle `callback` pour chaque evenement.
    // Le rappel est appele depuis cette tache : il doit etre court (ex. mettre en file).
    bool start (Callback callback, std::string& error);
    void stop();

    Mk3Decoder& decoder() { return dec; }

    // Envoie un rapport brut (LED : 0x80 boutons, 0x81 pads).
    bool write (const uint8_t* data, int length);

    // Ecrans : reserver l'interface 5 (apres open), puis envoyer des paquets d'image.
    bool openDisplay (std::string& error);
    bool writeDisplay (const uint8_t* data, int length);

private:
    void readLoop();
    bool openUsb (std::string& error);
    bool openExclusive (std::string& error);

    Access mode = Access::Shared;
    uint16_t only = 0;                              // le modele demande a open()
    hid_device_* hid = nullptr;
    libusb_context* context = nullptr;
    libusb_device_handle* handle = nullptr;
    unsigned char endpointIn = 0, endpointOut = 0;
    unsigned char endpointDisplay = 0;
    bool claimed = false, detached = false, displayClaimed = false, displayDetached = false;
    std::string product;
    int hidInterface = kHidInterface, displayInterface = kDisplayInterface;   // selon le modele
    Mk3Decoder dec;
    Callback onEvent;
    std::thread reader;
    std::atomic<bool> running { false };
    std::atomic<bool> gone { false };
};

// RC2 : une Maschine est-elle branchee ? Lit seulement la liste USB du systeme (rien n'est ouvert ni
// envoye). A garder tant qu'on cherche : la liste est ouverte une fois.
class DeviceWatch
{
public:
    DeviceWatch() = default;
    ~DeviceWatch();
    DeviceWatch (const DeviceWatch&) = delete;
    DeviceWatch& operator= (const DeviceWatch&) = delete;
    bool present();

private:
    libusb_context* context = nullptr;
};

} // namespace fuzzy::control
