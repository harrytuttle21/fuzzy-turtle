// RC2 (15/12) : la Maschine debranchee / rebranchee en jouant (fausse Maschine : les fonctions hid_* et
// libusb_* ci-dessous remplacent les bibliotheques) ; Connect controller Auto / Manual ; Save Project As.
#include "harness.h"
#include <QComboBox>
#include <libusb.h>

struct hid_device_ { int x; };
namespace {
hid_device_ gHid;
std::atomic<bool> gPlugged { true }, gScreens { true };
std::atomic<int> gPress { 0 }, gOpens { 0 }, gWrites { 0 }, gImages { 0 }, gSearches { 0 };   // gPress : octets a envoyer
libusb_device* gList[2] { reinterpret_cast<libusb_device*> (&gHid), nullptr };
}
extern "C" {
int hid_init() { return 0; }
int hid_exit() { return 0; }
hid_device_* hid_open (unsigned short, unsigned short pid, const wchar_t*) { ++gOpens; return gPlugged && pid == 0x1600 ? &gHid : nullptr; }
void hid_close (hid_device_*) {}
int hid_write (hid_device_*, const unsigned char*, size_t n) { ++gWrites; return gPlugged ? (int) n : -1; }
int hid_read_timeout (hid_device_*, unsigned char* b, size_t, int ms)
{
    if (! gPlugged)
        return -1;
    const int p = gPress.exchange (0);
    if (p == 1)                                       // pad frappe et tenu
    {
        b[0] = 2; b[1] = 8; b[2] = 0x08; b[3] = 0;
        return 4;
    }
    std::this_thread::sleep_for (std::chrono::milliseconds (std::min (ms, 10)));
    return 0;
}
int LIBUSB_CALL libusb_init (libusb_context** c) { *c = reinterpret_cast<libusb_context*> (&gHid); return 0; }
void LIBUSB_CALL libusb_exit (libusb_context*) {}
ssize_t LIBUSB_CALL libusb_get_device_list (libusb_context*, libusb_device*** l) { ++gSearches; *l = gList; return gPlugged ? 1 : 0; }
void LIBUSB_CALL libusb_free_device_list (libusb_device**, int) {}
int LIBUSB_CALL libusb_get_device_descriptor (libusb_device*, libusb_device_descriptor* d) { d->idVendor = 0x17cc; d->idProduct = 0x1600; return 0; }
libusb_device_handle* LIBUSB_CALL libusb_open_device_with_vid_pid (libusb_context*, uint16_t, uint16_t pid)
{ return gPlugged && pid == 0x1600 ? reinterpret_cast<libusb_device_handle*> (&gHid) : nullptr; }
void LIBUSB_CALL libusb_close (libusb_device_handle*) {}
libusb_device* LIBUSB_CALL libusb_get_device (libusb_device_handle*) { return gList[0]; }
int LIBUSB_CALL libusb_get_active_config_descriptor (libusb_device*, libusb_config_descriptor**) { return -1; }
int LIBUSB_CALL libusb_claim_interface (libusb_device_handle*, int) { return gScreens ? 0 : -6; }
int LIBUSB_CALL libusb_release_interface (libusb_device_handle*, int) { return 0; }
int LIBUSB_CALL libusb_bulk_transfer (libusb_device_handle*, unsigned char, unsigned char*, int len, int* done, unsigned)
{ ++gImages; *done = len; return gPlugged ? 0 : -4; }
}

FT_TEST_MAIN ("rc2_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::giveInstruments (*w, 0);
    for (int i = 0; i < 16; ++i)
        w->state.playMode[(size_t) i] = session::State::Gate;
    auto* m = w->maschine;
    const auto offs = [&] { return fake.count ("/fuzzy/proto/off"); };

    ft::section ("1. Auto : debranchee en jouant");
    m->setAutoConnect (true);
    ft::check (m->open() && m->status().endsWith ("connected"), "ouverte : " + m->status());
    ft::check (gSearches == 0 && ! m->searchTimer.isActive(), "branchee : aucune recherche");
    seq::Cell c;
    c.note = 60;
    for (int r = 0; r < 16; r += 2)
        w->sequencer.setCell (0, r, 1, c);
    w->transport->play();
    for (const char* b : { "shift", "mute", "pattern", "select" })
        ft::button (*w, b, true);
    QTabBar* tabs = ft::topTabs (*w);
    const int view = tabs->currentIndex();
    ft::button (*w, "shift", false);                 // (Shift + pad serait une fonction)
    ft::button (*w, "mute", false);
    ft::button (*w, "select", false);
    w->patternHeld = false;
    w->state.spLatched[9] = true;                    // une boucle SP tourne (pad 10)
    w->state.playMode[9] = session::State::LoopSP;
    fake.clear();
    gPress = 1;
    ft::wait (150);
    int pad = 0;
    for (int p = 1; p <= 16; ++p)
        if (m->device->decoder().padDown (p))
            pad = p;
    ft::check (pad > 0, QString ("pad %1 frappe et tenu").arg (pad));
    const auto padOffs = [&] { int n = 0; for (const auto& o : fake.only ("/fuzzy/proto/off")) n += o.arg (0) == pad; return n; };
    w->muteHeld = true;                              // boutons tenus au moment du debranchement
    w->patternHeld = true;
    w->maschineShift = true;
    m->setProperty ("shiftHeld", true);
    ft::check (padOffs() == 0, "la note tient");
    gPlugged = false;
    ft::wait (250);
    ft::check (padOffs() == 1, QString ("debranchee : le pad est relache tout de suite (%1)").arg (padOffs()));
    ft::check (! m->isOpen() && m->status().contains ("unplugged"), m->status());
    ft::check (! w->muteHeld && ! w->patternHeld && ! w->maschineShift && ! m->property ("shiftHeld").toBool(), "boutons tenus oublies");
    ft::check (tabs->currentIndex() == view, "la vue ne change pas");
    fake.clear();
    ft::wait (900);
    ft::check (w->transport->playing() && ! fake.hits (2).empty(), "la lecture continue");
    ft::check (w->state.spLatched[9] && fake.count ("/fuzzy/proto/panic") == 0, "la boucle SP continue");
    ft::wait (2200);
    ft::check (gSearches >= 1 && m->searchTimer.isActive(), "elle est cherchee");
    ft::check (gOpens <= 2, "sans essayer d'ouvrir tant qu'elle n'est pas la");

    ft::section ("2. Auto : rebranchee");
    gScreens = false;                                // ses ecrans arrivent un peu apres
    gPlugged = true;
    gWrites = 0;
    ft::wait (2300);
    ft::check (m->isOpen() && gWrites > 0, "reconnectee toute seule, lumieres renvoyees : " + m->status());
    ft::check (m->status().contains ("no screens") && m->searchTimer.isActive(), "ecrans pas encore prets : nouvel essai prevu");
    gScreens = true;
    gImages = 0;
    ft::wait (2300);
    ft::check (m->screens && gImages >= 2 && m->status().endsWith ("connected"), "puis les deux ecrans : " + m->status());
    ft::check (! m->searchTimer.isActive(), "recherche finie");
    fake.clear();
    gPress = 1;
    ft::wait (150);
    ft::check (! fake.hits (pad).empty(), "les pads rejouent");
    ft::check (w->transport->playing(), "la lecture n'a pas cesse");
    w->transport->stop();

    ft::section ("3. Give back to NI : pas reprise toute seule");
    QWidget* page = w->prefHardware();
    page->show();
    auto* box = page->findChild<QComboBox*> ("connectController");
    ft::check (box && box->currentText() == "Auto" && w->maschineButton->text() == "Give back to NI", "Settings > Hardware : Auto au depart");
    page->resize (620, 400);
    page->grab().save ("rc2_hardware.png");
    w->maschineButton->click();
    const int opens = gOpens;
    ft::wait (2500);
    ft::check (! m->isOpen() && gOpens == opens, "rendue : elle n'est pas reprise");
    ft::check (w->maschineText.contains ("given back"), w->maschineText);
    w->maschineButton->click();
    ft::check (m->isOpen(), "Connect : reprise");

    ft::section ("4. Manual");
    w->opts.maschine = true;
    box->setCurrentIndex (1);
    emit box->activated (1);
    ft::check (m->isOpen() && ! QSettings().value ("controller/autoConnect", true).toBool(), "Manual : la connexion en cours reste, choix garde");
    gPlugged = false;
    ft::wait (200);
    ft::check (! m->isOpen() && m->status().contains ("then Connect"), m->status());
    gPlugged = true;
    ft::wait (2500);
    ft::check (! m->isOpen() && ! m->searchTimer.isActive(), "rebranchee : rien tant qu'on ne clique pas");
    w->maschineButton->click();
    ft::check (m->isOpen(), "Connect");
    m->giveBack();

    ft::section ("5. Au lancement");
    const auto launch = [&] (bool automatic, bool plugged)
    {
        QSettings().setValue ("controller/autoConnect", automatic);
        gPlugged = plugged;
        Options o;
        o.engine = false;
        o.maschine = true;
        auto made = std::make_unique<MainWindow> (o);
        made->show();                                // A1b : la Maschine est cherchee une fois la fenetre affichee
        ft::wait (200);
        return made;
    };
    w.reset();
    auto a = launch (true, true);
    ft::check (a->maschine->isOpen(), "Auto, branchee : prise");
    a = launch (false, true);
    ft::check (! a->maschine->isOpen() && a->maschineText.contains ("Manual"), "Manual : pas touchee (" + a->maschineText + ")");
    a = launch (true, false);
    ft::check (! a->maschine->isOpen() && a->maschineText.startsWith ("No controller"), "Auto, absente : " + a->maschineText);
    gPlugged = true;
    ft::wait (2300);
    ft::check (a->maschine->isOpen() && a->maschineText.endsWith ("connected"), "branchee ensuite : prise toute seule");

    ft::section ("6. Save Project As");
    QTemporaryDir d;
    QSettings().setValue ("projectsDir", d.path());
    a->project.reset();
    ft::check (a->saveAsStart() == d.path() + "/UNTITLED", "projet neuf : UNTITLED");
    QDir().mkpath (d.path() + "/UNTITLED.fuzzy");
    ft::check (a->saveAsStart() == d.path() + "/UNTITLED2", "UNTITLED existe : UNTITLED2");
    QDir().mkpath (d.path() + "/UNTITLED2.fuzzy");
    ft::check (a->saveAsStart() == d.path() + "/UNTITLED3", "puis UNTITLED3");
    a->project.name = "BEESB2";
    a->project.file = d.path() + "/BEESB2.fuzzy/project.json";
    QDir().mkpath (d.path() + "/BEESB2.fuzzy");
    ft::check (a->saveAsStart() == d.path() + "/BEESB2", "projet deja enregistre : son nom, hors de son dossier");

    ft::section ("7. Settings > MIDI : rien ne bouge");
    {
        QWidget* midi = a->prefMidi();
        midi->resize (700, 440);
        midi->show();
        ft::wait (80);
        QList<QWidget*> all;
        for (auto* b : midi->findChildren<QWidget*>())
            if (qobject_cast<QComboBox*> (b) || qobject_cast<QSpinBox*> (b) || qobject_cast<QCheckBox*> (b) || qobject_cast<QLabel*> (b))
                all << b;
        const auto places = [&] { QList<QRect> l; for (auto* b : all) l << b->geometry(); return l; };
        a->engine->midi = {};
        emit a->engine->midiStateChanged();
        ft::wait (40);
        const auto before = places();
        a->engine->midi.inCount = 12345678;
        a->engine->midi.outCount = 8765432;
        a->engine->midi.clockBpm = 128.5;
        a->engine->midi.inputs = { "Un appareil au nom vraiment tres tres long, port USB numero 1" };
        emit a->engine->midiStateChanged();
        ft::wait (80);
        ft::check (places() == before, "compteurs, horloge et nom de port long : aucun champ ne se deplace");
        midi->grab().save ("rc2_midi.png");
        delete midi;
    }

    ft::section ("8. Projets deplaces ensemble : plugin range dans un projet voisin");
    {
        QTemporaryDir place;
        const QString here = place.path();
        const auto put = [&] (const QString& f) { QDir().mkpath (QFileInfo (f).absolutePath()); QFile x (f); x.open (QIODevice::WriteOnly); x.write ("x"); };
        put (here + "/BEESBEE.fuzzy/plugins/B-01.fzplugin");
        QDir().mkpath (here + "/BEESB2.fuzzy");
        const QString old = "/ancien/projects/BEESBEE.fuzzy/plugins/B-01.fzplugin";
        ft::check (Project::absolutePath (old, here + "/BEESB2.fuzzy") == here + "/BEESBEE.fuzzy/plugins/B-01.fzplugin", "retrouve a cote");
        ft::check (Project::absolutePath ("/ancien/projects/AUTRE.fuzzy/plugins/B-01.fzplugin", here + "/BEESB2.fuzzy").startsWith ("/ancien"), "projet voisin absent : chemin inchange");
        put (here + "/BEESB2.fuzzy/plugins/B-01.fzplugin");
        ft::check (Project::absolutePath (old, here + "/BEESB2.fuzzy") == here + "/BEESB2.fuzzy/plugins/B-01.fzplugin", "son propre fichier reste prioritaire (comme avant)");
    }
})
