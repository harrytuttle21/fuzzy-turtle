// Fuzzy VJing Player — voir tempo_link.h. Licence : GPLv3 ; Ableton Link : GPLv2 ou plus recente.
#include "tempo_link.h"

#include <ableton/Link.hpp>
#include <atomic>

// Quand deux applis Link se trouvent, la plus ancienne garde son tempo et l'autre le prend. Une appli de video qui attend depuis une heure
// imposerait donc le sien aux musiciens. Celle-ci se dit toujours la plus jeune, d'un an : la premiere heure que Link lit, au moment ou il
// cree sa session, est dans le futur. Toutes les suivantes sont justes.
struct ShyClock : ableton::link::platform::Clock
{
    static inline std::atomic<long long> ahead { 0 };
    static constexpr long long kYear = 365ll * 24 * 3600 * 1000000;
    std::chrono::microseconds micros() const { return Clock::micros() + std::chrono::microseconds (ahead.exchange (0)); }
};
struct TempoLink::Net
{
    ableton::BasicLink<ShyClock> link { 120 };
    ableton::link::platform::Clock clock;             // pour lire : ne consomme pas l'avance
    double again = 0;                                 // 0 : allume ; sinon, l'heure de rallumer
    bool met = false;
    void enable() { ShyClock::ahead = ShyClock::kYear; link.enable (true); }
};
TempoLink::TempoLink() = default;
TempoLink::~TempoLink() = default;
void TempoLink::setOn (bool on)
{
    if (on == isOn()) return;
    if (! on) return net.reset();
    net = std::make_unique<Net>();
    net->enable();
}
std::optional<TempoLink::Reading> TempoLink::read (double now)
{
    if (net == nullptr) return {};
    if (net->again > 0)
    {
        if (now < net->again) return {};
        net->again = 0;
        net->enable();
    }
    const int apps = (int) net->link.numPeers();
    if (apps == 0)
    {
        // Les autres sont parties : on herite de leur session, qui est ancienne. On en refait une toute jeune
        if (net->met) { net->met = false; net->link.enable (false); net->again = now + 0.3; }
        return {};
    }
    net->met = true;
    const auto s = net->link.captureAppSessionState();
    return Reading { s.tempo(), s.beatAtTime (net->clock.micros(), 4), apps };
}
