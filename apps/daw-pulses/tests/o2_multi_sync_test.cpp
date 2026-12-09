// Etape O2 (09/12) : refreshMuteSolo ne renvoie plus tout le Multi au moteur.
// Avant : chaque Mute / Solo (d'un pad, d'un groupe, d'une piste) renvoyait au moteur toutes les
// pistes du Multi (/clip/track) et tous leurs blocs (/clip/spot), meme sans changement.
// Maintenant : syncMultiTimeline garde ce qui a ete envoye et n'envoie que ce qui change ;
// tout est renvoye quand le moteur redemarre.
// Le test rejoue tous les messages recus (comme le moteur) et verifie a chaque etape que le
// moteur connait exactement les pistes et les blocs de l'appli.
#include <map>
#include "harness.h"

namespace {

struct TrackSeen { int mute = -1, solo = -1; double volume = -1, pan = -1; };
struct SpotSeen { int slot = -1; double start = 0, fileIn = 0, keep = 0, fadeIn = 0, fadeOut = 0; };

// Ce que le moteur sait, d'apres les messages recus depuis `from`
struct EngineModel
{
    std::map<int, TrackSeen> tracks;
    std::map<std::pair<int, int>, SpotSeen> spots;

    void replay (ft::FakeEngine& fake, size_t from = 0)
    {
        fake.read();
        for (size_t i = from; i < fake.messages.size(); ++i)
        {
            const auto& m = fake.messages[i];
            if (m.address == "/fuzzy/proto/clip/track" && m.args.size() >= 5)
                tracks[m.arg (0)] = { m.arg (1), m.arg (2), m.args.value (3).toDouble(), m.args.value (4).toDouble() };
            else if (m.address == "/fuzzy/proto/clip/spot" && m.args.size() >= 4)
            {
                SpotSeen s;
                s.slot = m.arg (2);
                s.start = m.args.value (3).toDouble();
                s.fileIn = m.args.value (4).toDouble();
                s.keep = m.args.value (5).toDouble();
                s.fadeIn = m.args.value (6).toDouble();
                s.fadeOut = m.args.value (7).toDouble();
                spots[{ m.arg (0), m.arg (1) }] = s;
            }
        }
    }
};

bool near (double a, double b) { return std::abs (a - b) < 1e-3; }

// Le moteur (rejoue) connait-il exactement le Multi de l'appli ?
bool engineMatches (MainWindow& w, const EngineModel& e, QString* why)
{
    const auto& st = w.state;
    for (int t = 0; t < st.multi.size() && t < session::State::kMultiFxTracks; ++t)
    {
        const auto& track = st.multi[t];
        const auto it = e.tracks.find (t);
        if (it == e.tracks.end())
            return *why = QString ("piste %1 inconnue").arg (t), false;
        const bool mute = track.mute || st.multiSilencedByPads();
        if (it->second.mute != (mute ? 1 : 0) || it->second.solo != (track.solo ? 1 : 0)
            || ! near (it->second.volume, track.volume / 100.0))
            return *why = QString ("piste %1 : mute / solo / volume faux").arg (t), false;
        int index = 0;
        for (const auto& c : track.clips)
        {
            if (c.slot < 0)
                continue;
            const auto s = e.spots.find ({ t, index });
            if (s == e.spots.end() || s->second.slot != c.slot || ! near (s->second.start, c.start)
                || ! near (s->second.fileIn, c.fileIn) || ! near (s->second.keep, c.keep)
                || ! near (s->second.fadeIn, c.fadeIn) || ! near (s->second.fadeOut, c.fadeOut))
                return *why = QString ("piste %1, place %2 : bloc faux").arg (t).arg (index), false;
            ++index;
        }
        for (const auto& [key, s] : e.spots)       // places en trop : vides
            if (key.first == t && key.second >= index && s.slot >= 0)
                return *why = QString ("piste %1, place %2 : bloc en trop").arg (t).arg (key.second), false;
    }
    return true;
}

int clipMessages (ft::FakeEngine& fake, size_t from)
{
    fake.read();
    int n = 0;
    for (size_t i = from; i < fake.messages.size(); ++i)
        if (fake.messages[i].address.startsWith ("/fuzzy/proto/clip/"))
            ++n;
    return n;
}

int countFrom (ft::FakeEngine& fake, size_t from, const QString& address)
{
    fake.read();
    int n = 0;
    for (size_t i = from; i < fake.messages.size(); ++i)
        if (fake.messages[i].address == address)
            ++n;
    return n;
}

} // namespace

FT_TEST_MAIN ("o2_multi_sync_test", {
    ft::FakeEngine fake;
    ft::check (fake.ok, "faux moteur sur le port 57390");
    auto w = ft::makeWindow();
    // 3 pistes, 4 blocs chacune (deja charges dans le moteur : slot >= 0)
    for (int t = 0; t < 3; ++t)
        w->addMultiTrack (false);
    int slot = 0;
    for (int t = 0; t < 3; ++t)
        for (int k = 0; k < 4; ++k)
        {
            session::Clip c;
            c.file = QString ("/tmp/o2_%1_%2.wav").arg (t).arg (k);
            c.start = k * 2.0 + t * 0.25;
            c.length = 1.5;
            c.slot = slot++;
            w->state.multi[t].clips.push_back (c);
        }
    w->syncMultiTimeline();
    ft::wait (150);
    EngineModel model;
    QString why;
    model.replay (fake);
    ft::check (engineMatches (*w, model, &why), "depart : le moteur connait les 3 pistes et les 12 blocs " + why);

    auto step = [&] (const char* title, int maxClip, const std::function<void()>& act)
    {
        ft::section (title);
        fake.read();
        const size_t from = fake.messages.size();
        act();
        ft::wait (150);
        const int n = clipMessages (fake, from);
        std::printf ("   messages /clip/ envoyes : %d\n", n);
        ft::check (n <= maxClip, QString ("au plus %1 message(s) /clip/ (recus : %2)").arg (maxClip).arg (n));
        model.replay (fake, from);
        why.clear();
        ft::check (engineMatches (*w, model, &why), "le moteur connait toujours le Multi exact " + why);
        return from;
    };

    // --- les gestes de Mute / Solo qui ne touchent pas au Multi : plus rien pour le Multi
    size_t from = step ("Mute d'un son (pad 1, groupe A)", 0, [&] { w->toggleSound (0, 1, false); });
    ft::check (countFrom (fake, from, "/fuzzy/proto/sound/mute") == 1, "1 seul message /sound/mute (deja le cas depuis V5i)");
    step ("Mute du son enleve", 0, [&] { w->toggleSound (0, 1, false); });
    step ("Mute du groupe B", 0, [&] { w->toggleGroup (1, false); });
    step ("Mute du groupe B enleve", 0, [&] { w->toggleGroup (1, false); });
    step ("refreshMuteSolo sans aucun changement", 0, [&] { w->refreshMuteSolo(); });

    // --- ce qui change est toujours envoye
    step ("Mute de la piste 2 du Multi : 1 message de piste", 1, [&] { w->state.multi[1].mute = true; w->refreshMuteSolo(); });
    step ("Solo de la piste 3 du Multi : 1 message de piste", 1, [&] { w->state.multi[2].solo = true; w->refreshMuteSolo(); });
    step ("Volume de la piste 1 : 1 message de piste", 1, [&] { w->state.multi[0].volume = 70; w->syncMultiTimeline(); });
    step ("Bloc deplace (piste 3, 1er bloc) : 1 message de place", 1, [&] { w->state.multi[2].clips[0].start += 1.0; w->syncMultiTimeline(); });
    step ("Fondu d'un bloc (piste 1, bloc 2)", 1, [&] { w->state.multi[0].clips[1].fadeIn = 0.3; w->syncMultiTimeline(); });
    step ("Dernier bloc de la piste 1 retire : 1 place liberee", 1, [&] { w->state.multi[0].clips.removeLast(); w->syncMultiTimeline(); });
    step ("1er bloc de la piste 2 retire : les places se decalent", 4, [&] { w->state.multi[1].clips.removeFirst(); w->syncMultiTimeline(); });
    step ("Bloc ajoute a la piste 2", 1, [&]
    {
        session::Clip c;
        c.file = "/tmp/o2_new.wav";
        c.start = 20;
        c.length = 1;
        c.slot = 40;
        w->state.multi[1].clips.push_back (c);
        w->syncMultiTimeline();
    });
    step ("Bloc pas encore charge (slot -1) : rien", 0, [&]
    {
        session::Clip c;
        c.file = "/tmp/o2_wait.wav";
        c.start = 30;
        w->state.multi[1].clips.push_back (c);
        w->syncMultiTimeline();
    });
    step ("Le bloc est charge : 1 message", 1, [&] { w->state.multi[1].clips.back().slot = 41; w->syncMultiTimeline(); });
    step ("Piste ajoutee (vide) : 1 message de piste", 1, [&] { w->addMultiTrack (false); w->syncMultiTimeline(); });
    step ("Solo de piste enleve, mute enleve", 2, [&] { w->state.multi[2].solo = false; w->state.multi[1].mute = false; w->refreshMuteSolo(); });

    // --- moteur relance : il ne sait plus rien, tout est renvoye
    ft::section ("Moteur relance : tout est renvoye");
    emit w->engine->stopped ("test");
    fake.read();
    from = fake.messages.size();
    w->syncMultiTimeline();
    ft::wait (150);
    EngineModel fresh;
    fresh.replay (fake, from);
    why.clear();
    ft::check (engineMatches (*w, fresh, &why), "apres relance : le moteur reapprend tout le Multi " + why);
    ft::check (countFrom (fake, from, "/fuzzy/proto/clip/track") == w->state.multi.size(), "une piste = un message /clip/track");
})
