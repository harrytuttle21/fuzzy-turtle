#include <unistd.h>
// Fuzzy Turtle - prototype 4 : un son joue par JUCE au toucher d'un pad Maschine MK3.
//
// - lit les pads en HID (hidapi), comme le prototype 1 (protocole du pilote r22yb3m, MIT) ;
// - joue un son synthetise par JUCE : pads 1-4 batterie, pads 5-16 notes en C mineur pentatonique ;
// - mesure le temps entre la frappe et le depart du son.
//
// Usage :  ./fuzzy_pad_sound
//          ./fuzzy_pad_sound --buffer 64   (plus reactif, plus exigeant pour l'ordinateur)
//          (sans option : 96 echantillons)
//          ./fuzzy_pad_sound --osc         (ne lit pas la Maschine : recoit les notes de
//                                           mk3_live.py par OSC sur le port 57390)
//          --output "nom"  impose une sortie audio ; --quiet  pas de ligne par note
// En mode --osc, le moteur obeit aussi a SETTINGS > AUDIO / MIDI de mk3_live.py :
//   /fuzzy/proto/audio/set   s sortie, s entree, i frequence, i tampon
//   /fuzzy/proto/midi/set    s entrees, s sorties (une par ligne), i horloge (0 off, 1 envoyer, 2 recevoir),
//                            i start/stop, i thru
//   /fuzzy/proto/midi/note   i canal, i note, i velocite, i duree ms, s sortie a sauter (facultatif) ; /fuzzy/proto/midi/off
//                            i canal, i note, s sortie a sauter ; /fuzzy/proto/midi/quiet i canal
//   /fuzzy/proto/transport   i lecture, f tempo
//   /fuzzy/proto/transport/row   f tempo, i ligne, 16 x i signature (P2 : position donnee aux plugins, a chaque ligne)
//   /fuzzy/proto/out           i 0 son (0-255) / 1 groupe / 2 piste du Multi / 3 metronome, i numero, i sortie : 0 = Main (1-2),
//                              1 = 3-4, 2 = 5-6... ; 101 = Main et 3-4, 102 = Main et 5-6... ; son : -1 = celle de son groupe (E3)
//   /fuzzy/proto/plugin/crash  i 0 instrument / 1 effet, i groupe / chaine, i son / effet : bouton Crash Test (P3d)
//   /fuzzy/proto/plugin/copy   i 0 instrument / 1 effet, i groupe / chaine, i son / effet, s fichier : copie de ses reglages (P3e)
//     -> /fuzzy/proto/plugin/copied : pareil, puis i 1 = ok ; /fuzzy/proto/plugin/window i, i, i, i 1 = ouverte, 0 = fermee
//   /fuzzy/proto/plugin/sync   i 0 instrument / 1 effet, i groupe / chaine, i son / effet, i 1 = suit tempo et lecture
//   /fuzzy/proto/export/start i bits, 37 x s chemin (mix, groupes, pistes, bus), i 1 = normaliser (NOR1), i 1 = un tour exact de la boucle audio (MA2) ; /export/stop ; /export/cancel
//     -> /fuzzy/proto/export/ready f frequence ; /export/done i ok, f crete du mix (avant l'arrondi de la sortie), i perdus, f secondes, s fichiers...
//     -> /fuzzy/proto/export/normalize f avancement, f gain du mix, f gain des autres fichiers (toutes les 200 ms, apres /export/stop)
// et renvoie son etat a l'interface (port 57391) : /fuzzy/proto/audio/state, /midi/state,
// /midi/in, /midi/cc, /clock/in, /transport/in.
// Licence : GPLv3 (JUCE utilise sous AGPLv3).

#ifdef __APPLE__
 #include <objc/message.h>                 // P1a3 : pour stayAwake() (sans elles, le moteur ne compile pas sur Mac)
 #include <objc/runtime.h>
#endif
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_osc/juce_osc.h>
#include <hidapi.h>

#include "clip_timeline.h"        // T2 : timeline du Multi Audio
#include "disk_stream.h"          // D1 : longs fichiers lus depuis le disque
#include "wav_convert.h"           // D3 : compresse -> WAV
#include "export_normalize.h"      // NOR1 : normaliser un export
#include "sound_edit.h"            // ED1 : normaliser et fondus d'un pad
#include "midi_bridge.h"
#include "fuzzy/instrument_format.h"   // SFZ / Decent Sampler (29/11) ; libs/fuzzy-core (O1)
#include "plugin_host.h"
#include "plugin_bench.h"         // plugins VST3 / AU (V5a)
#include "process_bench.h"        // P3a : un processus par plugin (mesure)
#include "plugin_process.h"       // P3b : l'assistant d'un instrument

#include <array>
#include <atomic>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <cstdio>
#include <map>
#include <mutex>
#include <optional>
#include <thread>

namespace
{
constexpr unsigned short kVid = 0x17cc, kPidMk3 = 0x1600, kPidPlus = 0x1820;
constexpr int kHidInterface = 4;
constexpr double kVelocityExponent = 0.5;   // courbe "soft", validee au prototype 1

std::atomic<bool> gRunning { true };

// ----------------------------------------------------------------------------
// Evenement "pad frappe", transmis du lecteur HID au moteur audio sans verrou.
constexpr int kPanic = -1;   // evenement special : couper toutes les voix
constexpr int kLiveOff = -2; // evenement special : fin de toutes les notes jouees en direct (tenues)
constexpr int kStopNotes = -3; // 03/12 : Stop : les notes du pattern qui ont une duree s'arretent

struct PadEvent
{
    int pad = 0;          // 1..16
    int velocity = 0;     // 1..127 (0 = fin de note : voir kNoteOff)
    int note = -1;        // hauteur MIDI pour les pads 5-16 (-1 = hauteur par defaut du pad)
    juce::int64 ticks = 0; // instant de la lecture USB
    int tag = -1;         // groupe (0-15) : une fin de note ne touche que ce groupe
    int mode = 0;         // 0 = ONE-SHOT (le son va au bout), 1 = ADSR (tient, puis relache)
    int releaseMs = 150;  // ADSR : relachement apres la fin de note
    int gateMs = 0;       // ADSR : duree de la note (0 = jusqu'a /fuzzy/proto/off ; -1 = Loop SP : seulement /off)
    bool off = false;     // fin de note (ADSR)
    bool cut = false;     // couper ce son tout de suite (fondu court), meme ONE-SHOT ou Loop SP
    int synth = 0;        // synthe : 1 Kick, 2 Snare, 3 Closed HH, 4 Open HH, 5 Tone, 6 Click (0 = celui du pad)
    int pan = 64;         // stereo : 0 gauche, 64 centre, 127 droite
    int poly = 4;         // polyphonie du son : notes en meme temps (1 = mono, comme Polyphony de Maschine)
};

class EventQueue
{
public:
    bool push (const PadEvent& e)
    {
        const auto scope = fifo.write (1);
        if (scope.blockSize1 == 0) return false;
        items[(size_t) scope.startIndex1] = e;
        return true;
    }
    bool pop (PadEvent& e)
    {
        const auto scope = fifo.read (1);
        if (scope.blockSize1 == 0) return false;
        e = items[(size_t) scope.startIndex1];
        return true;
    }
private:
    juce::AbstractFifo fifo { 256 };
    std::array<PadEvent, 256> items {};
};

// ----------------------------------------------------------------------------
// Synthe minimal : une voix par pad.
// Hauteur par defaut des pads 5-16 : C mineur pentatonique a partir de C3
int defaultNote (int pad)
{
    static constexpr int scale[] = { 0, 3, 5, 7, 10 };
    const int deg = std::max (0, pad - 5);
    return 48 + scale[deg % 5] + 12 * (deg / 5);
}

// ----------------------------------------------------------------------------
// Sampler : un fichier audio par son (16 groupes x 16 sons). Les fichiers sont lus par le
// fil principal ; le moteur audio ne fait que lire un pointeur (aucun verrou, aucune attente).
// Boucle d'un son : entre start et end (fractions du fichier), tant que la note est tenue
struct LoopInfo
{
    bool on = false; float start = 0, end = 1;
    bool zone = true;     // true : start / end = zone lue (editeur) ; false (instrument) : boucle seule, lecture depuis le debut
};

struct Sample
{
    juce::AudioBuffer<float> data;
    std::shared_ptr<DiskFile> disk;   // D1 : lu depuis le disque (data est alors vide)
    int size() const { return disk ? disk->frames + 1 : data.getNumSamples(); }   // une image de silence a la fin
    double rate = 44100;   // frequence du fichier
    int root = 60;         // note a laquelle le fichier joue a sa hauteur d'origine
    double tune = 0;       // instrument : accordage de la zone (demi-tons)
    float gain = 1;        // instrument : volume de la zone
};

// Instrument multi-samples (SFZ, Decent Sampler) : des zones (notes, velocites, alternance)
struct Zone
{
    const Sample* sample = nullptr;
    int lokey = 0, hikey = 127, lovel = 1, hivel = 127, rrPos = 1, rrLen = 1;
    LoopInfo loop;
};
struct ZoneSet
{
    std::vector<std::unique_ptr<Sample>> samples;   // les morceaux de fichiers lus (partages par les zones)
    std::vector<Zone> zones;
    const Sample* preview = nullptr;                // pour la forme d'onde de l'editeur
    double megabytes = 0;
};


class SampleBank
{
public:
    LoopInfo loop (int tag, int pad) const
    {
        if (tag < 0 || tag > 15 || pad < 1 || pad > 16) return {};
        const auto& l = loops[(size_t) (tag * 16 + pad - 1)];
        return { l.on.load(), l.start.load(), l.end.load() };
    }
    void setLoop (int tag, int pad, LoopInfo info)
    {
        if (tag < 0 || tag > 15 || pad < 1 || pad > 16) return;
        auto& l = loops[(size_t) (tag * 16 + pad - 1)];
        l.start = juce::jlimit (0.0f, 1.0f, info.start);
        l.end = juce::jlimit (0.0f, 1.0f, info.end);
        l.on = info.on;
    }
    const Sample* get (int tag, int pad) const
    {
        if (tag < 0 || tag > 15 || pad < 1 || pad > 16) return nullptr;
        return slots[(size_t) (tag * 16 + pad - 1)].load (std::memory_order_acquire);
    }
    // Ce qui est joue : le sample, ou sa copie a l'envers si le son est en Reverse
    const Sample* play (int tag, int pad) const
    {
        if (tag < 0 || tag > 15 || pad < 1 || pad > 16) return nullptr;
        const size_t i = (size_t) (tag * 16 + pad - 1);
        if (reverse[i])
            if (const Sample* back = backwards[i].load (std::memory_order_acquire))
                return back;
        return slots[i].load (std::memory_order_acquire);
    }
    bool reversed (int tag, int pad) const
    {
        return tag >= 0 && tag <= 15 && pad >= 1 && pad <= 16 && reverse[(size_t) (tag * 16 + pad - 1)];
    }
    // Instrument (zones) : fil principal pour set, moteur audio pour zones()
    const ZoneSet* zones (int tag, int pad) const
    {
        if (tag < 0 || tag > 15 || pad < 1 || pad > 16) return nullptr;
        return zoneSets[(size_t) (tag * 16 + pad - 1)].load (std::memory_order_acquire);
    }
    int nextRoundRobin (int tag, int pad) const { return rrCount[(size_t) (tag * 16 + pad - 1)]++; }   // moteur audio seul
    // L'ancien instrument est libere plus tard (une voix peut encore le lire)
    void setZones (int tag, int pad, std::unique_ptr<ZoneSet> set)
    {
        if (tag < 0 || tag > 15 || pad < 1 || pad > 16) return;
        const ZoneSet* old = zoneSets[(size_t) (tag * 16 + pad - 1)].exchange (set.get(), std::memory_order_acq_rel);
        if (set) keepZones.push_back (std::move (set));
        for (auto& k : keepZones)
            if (k.get() == old)
            {
                retired.push_back ({ std::move (k), juce::Time::getMillisecondCounter() });
                break;
            }
        keepZones.erase (std::remove (keepZones.begin(), keepZones.end(), nullptr), keepZones.end());
    }
    // Fil principal : libere les instruments (et, depuis la M1, les samples) remplaces depuis 3 s et que plus aucune voix ne lit
    template <typename IsUsed>
    void freeRetired (IsUsed&& isUsed)
    {
        const auto now = juce::Time::getMillisecondCounter();
        retiredSamples.erase (std::remove_if (retiredSamples.begin(), retiredSamples.end(), [&] (const auto& r)
        {
            return now - r.second >= keepMs && ! isUsed (r.first.get());
        }), retiredSamples.end());
        retired.erase (std::remove_if (retired.begin(), retired.end(), [&] (auto& r)
        {
            if (now - r.second < keepMs) return false;
            for (const auto& smp : r.first->samples)
                if (isUsed (smp.get())) return false;
            return true;
        }), retired.end());
    }
    void setReverse (int tag, int pad, bool on)
    {
        if (tag < 0 || tag > 15 || pad < 1 || pad > 16) return;
        // M1 : la copie a l'envers n'existe que si Reverse est allume : faite avant de le dire au moteur audio
        // (jusque-la il joue a l'endroit), rendue quand on l'eteint
        const size_t i = (size_t) (tag * 16 + pad - 1);
        if (on)
        {
            if (owned[i] != nullptr && ownedBack[i] == nullptr)
            {
                ownedBack[i] = turned (*owned[i]);
                backwards[i].store (ownedBack[i].get(), std::memory_order_release);
            }
            reverse[i] = true;
            return;
        }
        reverse[i] = false;
        backwards[i].store (nullptr, std::memory_order_release);
        retire (ownedBack[i]);
    }
    // V5i : Mute et Solo pendant la lecture. Un son coupe continue d'avancer (sa place dans le
    // fichier ne bouge pas), on ne l'entend simplement plus : c'est ce qu'il faut pour un fichier
    // long, qu'on ne pouvait pas couper une fois parti.
    bool isMuted (int tag, int pad) const
    {
        return tag >= 0 && tag <= 15 && pad >= 1 && pad <= 16 && muted[(size_t) (tag * 16 + pad - 1)];
    }
    bool isMutedSound (int sound) const { return sound >= 0 && sound < 256 && muted[(size_t) sound]; }
    void setMuted (int tag, int pad, bool on)
    {
        if (tag < 0 || tag > 15 || pad < 1 || pad > 16) return;
        muted[(size_t) (tag * 16 + pad - 1)] = on;
    }

    // V5f, modes Audio et Audio SP : le fichier se lit tel quel, du debut a la fin. Pas de boucle,
    // pas de tenue inventee : un morceau entier joue comme il a ete enregistre.
    bool isAudio (int tag, int pad) const
    {
        return tag >= 0 && tag <= 15 && pad >= 1 && pad <= 16 && audioMode[(size_t) (tag * 16 + pad - 1)];
    }
    void setAudio (int tag, int pad, bool on)
    {
        if (tag < 0 || tag > 15 || pad < 1 || pad > 16) return;
        audioMode[(size_t) (tag * 16 + pad - 1)] = on;
    }
    // Fil principal seulement. M1 (26/12) : l'ancien sample est libere plus tard (freeRetired) : une voix qui joue
    // encore le lit sans risque. Avant, tous restaient en memoire jusqu'a la fin, avec leur copie a l'envers.
    void set (int tag, int pad, std::unique_ptr<Sample> sample)
    {
        if (tag < 0 || tag > 15 || pad < 1 || pad > 16) return;
        const size_t i = (size_t) (tag * 16 + pad - 1);
        sources[i] = {};
        diskSize[i] = 0;                             // D2
        if (disk != nullptr)
            disk->set (kDiskSlot + (int) i, sample != nullptr ? sample->disk : nullptr);
        if (sample != nullptr && sample->disk != nullptr)
        {
            diskRate[i] = sample->rate;
            diskSize[i] = sample->size();
        }
        std::unique_ptr<Sample> back;
        if (sample != nullptr && reverse[i])
            back = turned (*sample);
        backwards[i].store (back.get(), std::memory_order_release);
        slots[i].store (sample.get(), std::memory_order_release);
        retire (owned[i]);
        retire (ownedBack[i]);
        owned[i] = std::move (sample);
        ownedBack[i] = std::move (back);
    }
    // Memoire des samples des pads (pas les instruments), en octets : ceux qui servent, et ceux qui attendent d'etre liberes
    double bytesInUse() const
    {
        double sum = 0;
        for (size_t i = 0; i < owned.size(); ++i)
            sum += bytesOf (owned[i]) + bytesOf (ownedBack[i]);
        return sum;
    }
    double bytesWaiting() const
    {
        double sum = 0;
        for (const auto& r : retiredSamples)
            sum += bytesOf (r.first);
        return sum;
    }
    // D2 (27/12) : un long fichier en mode Audio ou Audio SP est lu depuis le disque (meme reglage que Multi Audio)
    static constexpr int kDiskSlot = 1000;           // ses emplacements dans la tache du disque : 1000 + son
    DiskReader* disk = nullptr;
    struct Source { juce::String path; int root = 60; double maxSeconds = 30; double compressed = 0; };   // compressed : comme ClipBank::heavy
    std::array<Source, 256> sources;                 // fil principal : d'ou vient chaque sample (pour le relire)
    // Le debut de chaque long fichier reste pret : un pad peut etre frappe a tout moment
    template <typename Give>
    void diskStarts (const Give& give) const
    {
        for (int i = 0; i < 256; ++i)
            if (const int size = diskSize[(size_t) i].load(); size > 2)
                give (kDiskSlot + i, (double) std::clamp (loops[(size_t) i].start.load(), 0.0f, 1.0f) * (size - 2) / diskRate[(size_t) i].load());
    }
    juce::uint32 keepMs = 3000;                      // attente avant de liberer (les tests la raccourcissent)
private:
    std::array<std::atomic<int>, 256> diskSize {};    // D2 (0 : en memoire)
    std::array<std::atomic<double>, 256> diskRate {};
    std::array<std::atomic<const Sample*>, 256> slots {}, backwards {};
    std::array<std::atomic<bool>, 256> reverse {}, audioMode {}, muted {};
    static std::unique_ptr<Sample> turned (const Sample& s)   // copie a l'envers (Reverse)
    {
        auto back = std::make_unique<Sample> (s);
        back->data.reverse (0, back->data.getNumSamples());
        return back;
    }
    static double bytesOf (const std::unique_ptr<Sample>& s)
    {
        return s ? (double) s->data.getNumSamples() * s->data.getNumChannels() * sizeof (float) : 0.0;
    }
    void retire (std::unique_ptr<Sample>& s)
    {
        if (s != nullptr)
            retiredSamples.push_back ({ std::move (s), juce::Time::getMillisecondCounter() });
    }
    std::array<std::unique_ptr<Sample>, 256> owned, ownedBack;
    std::vector<std::pair<std::unique_ptr<Sample>, juce::uint32>> retiredSamples;
    std::array<std::atomic<const ZoneSet*>, 256> zoneSets {};
    mutable std::array<int, 256> rrCount {};
    std::vector<std::unique_ptr<ZoneSet>> keepZones;
    std::vector<std::pair<std::unique_ptr<ZoneSet>, juce::uint32>> retired;
    struct AtomicLoop { std::atomic<bool> on { false }; std::atomic<float> start { 0 }, end { 1 }; };
    std::array<AtomicLoop, 256> loops {};
};

// Crêtes du fichier en n morceaux (0-1), pour dessiner sa forme d'onde
std::vector<float> samplePeaks (const Sample& smp, int n)
{
    if (smp.disk && n == DiskFile::kPeaks)           // D1
        return { smp.disk->peaks.begin(), smp.disk->peaks.end() };
    std::vector<float> out ((size_t) n, 0.0f);
    const int len = smp.data.getNumSamples();
    for (int ch = 0; ch < smp.data.getNumChannels(); ++ch)
    {
        const float* d = smp.data.getReadPointer (ch);
        for (int i = 0; i < len; ++i)
        {
            auto& p = out[(size_t) std::min (n - 1, (int) ((juce::int64) i * n / len))];
            p = std::max (p, std::abs (d[i]));
        }
    }
    return out;
}

// S2b (26/12) : l'onde detaillee d'un bloc de Multi Audio : une crête par milliseconde (un octet : 255 = plein), a partir de
// la crête `first`, `count` au plus. L'appli la demande par morceaux (un message UDP de plus de 9 Ko ne passe pas sur Mac).
constexpr int kWaveRate = 1000, kWaveChunk = 7500;
int waveTotal (const Sample& smp)
{
    return smp.rate > 0 ? (int) std::ceil (smp.size() / smp.rate * kWaveRate) : 0;
}
juce::MemoryBlock waveBytes (const Sample& smp, int first, int count)
{
    const int total = waveTotal (smp), len = smp.data.getNumSamples();
    first = juce::jlimit (0, total, first);
    count = juce::jlimit (0, total - first, count);
    if (smp.disk)                                    // D1 : gardee a l'ouverture
        return { juce::addBytesToPointer (smp.disk->wave.getData(), first), (size_t) count };
    juce::MemoryBlock out ((size_t) count, true);
    for (int i = 0; i < count; ++i)
    {
        const int a = juce::jmin (len, (int) ((first + i) * smp.rate / kWaveRate)), b = juce::jmin (len, (int) ((first + i + 1) * smp.rate / kWaveRate));
        float v = 0;
        for (int ch = 0; ch < smp.data.getNumChannels() && b > a; ++ch)
            v = juce::jmax (v, smp.data.getMagnitude (ch, a, b - a));
        out[(size_t) i] = (char) (unsigned char) juce::jlimit (0, 255, (int) std::ceil (v * 255.0f));
    }
    return out;
}

// SoundFont : un sample (mono, ou stereo avec son canal droit lie). SF2 : 16 bits ; SF3 : Ogg Vorbis.
std::unique_ptr<Sample> readSoundFontSample (const fzinst::Zone& z, std::unique_ptr<juce::FileInputStream>& in)
{
    if (in == nullptr)
        in = std::make_unique<juce::FileInputStream> (juce::File (juce::String (z.path)));
    if (in->failedToOpen())
        return nullptr;
    auto readChannel = [&] (long long a, long long b, std::vector<float>& out, double& rate) -> bool
    {
        if (b <= a) return false;
        if (z.format == 1)                               // SF2 : echantillons 16 bits (30 s maximum)
        {
            const long long n = std::min<long long> (b - a, (long long) z.rate * 30);
            std::vector<juce::int16> raw ((size_t) n);
            if (! in->setPosition (z.dataOffset + a * 2) || in->read (raw.data(), (int) (n * 2)) != (int) (n * 2)) return false;
            out.resize ((size_t) n);
            for (size_t k = 0; k < (size_t) n; ++k)
                out[k] = (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) raw[k]) / 32768.0f;   // petit-boutiste
            rate = z.rate;
            return true;
        }
        juce::MemoryBlock data;                          // SF3 : un flux Ogg Vorbis par sample
        if (! in->setPosition (z.dataOffset + a) || in->readIntoMemoryBlock (data, (juce::int64) (b - a)) != (size_t) (b - a)) return false;
        juce::OggVorbisAudioFormat ogg;
        std::unique_ptr<juce::AudioFormatReader> reader (ogg.createReaderFor (new juce::MemoryInputStream (data, false), true));
        if (reader == nullptr || reader->lengthInSamples <= 0) return false;
        const int n = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 30));
        juce::AudioBuffer<float> buf (1, n);
        reader->read (&buf, 0, n, 0, true, false);
        out.assign (buf.getReadPointer (0), buf.getReadPointer (0) + n);
        rate = reader->sampleRate;
        return true;
    };
    std::vector<float> left, right;
    double rate = z.rate;
    if (! readChannel (z.start, z.end, left, rate)) return nullptr;
    if (z.start2 >= 0) readChannel (z.start2, z.end2, right, rate);
    auto sample = std::make_unique<Sample>();
    const int n = (int) left.size();
    sample->data.setSize (right.empty() ? 1 : 2, n + 1);
    sample->data.clear();
    sample->data.copyFrom (0, 0, left.data(), n);
    if (! right.empty())
        sample->data.copyFrom (1, 0, right.data(), std::min (n, (int) right.size()));
    sample->rate = rate;
    return sample;
}

// Instrument SFZ / Decent Sampler : lit seulement les morceaux de fichiers utilises (30 s maximum
// chacun, 1,5 Go en tout). Renvoie nullptr si rien n'est jouable ; `missing` : fichiers introuvables.
std::unique_ptr<ZoneSet> loadInstrument (juce::AudioFormatManager& formats, const juce::String& path, int padRoot,
                                         juce::StringArray& missing, juce::String& error)
{
    const fzinst::Instrument inst = fzinst::load (path.toStdString());
    if (inst.empty())
    {
        error = inst.error;
        return nullptr;
    }
    auto set = std::make_unique<ZoneSet>();
    std::map<std::tuple<std::string, long long, long long>, Sample*> cache;
    std::map<std::string, std::unique_ptr<juce::AudioFormatReader>> readers;
    juce::AudioBuffer<float> temp;                   // un morceau a la fois, avant de couper la fin muette
    std::map<std::string, std::unique_ptr<juce::FileInputStream>> sfFiles;
    double bytes = 0;
    for (const auto& z : inst.zones)
    {
        const auto key = std::make_tuple (z.path, z.start, z.end);
        Sample* smp = nullptr;
        if (auto it = cache.find (key); it != cache.end())
            smp = it->second;
        else if (z.format != 0)                          // SoundFont : le son est dans le fichier
        {
            auto sample = readSoundFontSample (z, sfFiles[z.path]);
            if (sample == nullptr)
            {
                missing.addIfNotAlreadyThere (juce::File (juce::String (z.path)).getFileName() + " (sample)");
                cache[key] = nullptr;
                continue;
            }
            bytes += (double) sample->data.getNumSamples() * sample->data.getNumChannels() * sizeof (float);
            if (bytes > 1.5e9)
            {
                error = "instrument too big (more than 1.5 GB in memory): the rest is not loaded.";
                break;
            }
            smp = sample.get();
            set->samples.push_back (std::move (sample));
            cache[key] = smp;
        }
        else
        {
            auto& reader = readers[z.path];
            if (reader == nullptr)
                reader.reset (formats.createReaderFor (juce::File (juce::String (z.path))));
            if (reader == nullptr || reader->lengthInSamples <= 0)
            {
                missing.addIfNotAlreadyThere (juce::File (juce::String (z.path)).getFileName());
                cache[key] = nullptr;
                continue;
            }
            const juce::int64 a = juce::jlimit<juce::int64> (0, reader->lengthInSamples - 1, z.start);
            juce::int64 b = z.end > 0 ? std::min<juce::int64> (reader->lengthInSamples, z.end + 1) : reader->lengthInSamples;
            b = std::min<juce::int64> (b, a + (juce::int64) (reader->sampleRate * 30));
            int length = (int) std::max<juce::int64> (1, b - a);
            const int channels = (int) std::min (2u, reader->numChannels);
            temp.setSize (channels, length + 1, false, false, true);
            temp.clear();
            reader->read (&temp, 0, length, a, true, channels > 1);
            // La fin silencieuse (sous -66 dB) n'est pas gardee : beaucoup moins de memoire (piano)
            int last = length - 1;
            while (last > 0)
            {
                bool loud = false;
                for (int ch = 0; ch < channels; ++ch)
                    loud |= std::abs (temp.getSample (ch, last)) > 0.0005f;
                if (loud) break;
                --last;
            }
            if (! z.loop)
                length = std::min (length, last + (int) (reader->sampleRate * 0.05) + 1);
            bytes += (double) length * channels * sizeof (float);
            if (bytes > 1.5e9)
            {
                error = "instrument too big (more than 1.5 GB in memory): the rest is not loaded. "
                        "Choose a lighter version of it (one microphone) if there is one.";
                break;
            }
            auto sample = std::make_unique<Sample>();
            sample->data.setSize (channels, length + 1);
            sample->data.clear();
            for (int ch = 0; ch < channels; ++ch)
                sample->data.copyFrom (ch, 0, temp, ch, 0, length);
            sample->rate = reader->sampleRate;
            smp = sample.get();
            set->samples.push_back (std::move (sample));
            cache[key] = smp;
        }
        if (smp == nullptr)
            continue;
        // Chaque zone a sa propre note d'origine : une copie legere du morceau n'est pas utile,
        // on garde la note, l'accordage et le volume dans un Sample « vue » (memes donnees)
        auto view = std::make_unique<Sample>();
        view->rate = smp->rate;
        view->root = z.root >= 0 ? z.root : padRoot;
        view->tune = z.tune;
        view->gain = (float) std::pow (10.0, z.gainDb / 20.0);
        view->data.setDataToReferTo (const_cast<float* const*> (smp->data.getArrayOfReadPointers()),
                                     smp->data.getNumChannels(), smp->data.getNumSamples());
        Zone zone;
        zone.sample = view.get();
        zone.lokey = z.lokey;
        zone.hikey = z.hikey;
        zone.lovel = z.lovel;
        zone.hivel = z.hivel;
        zone.rrPos = z.rrPos;
        zone.rrLen = z.rrLen;
        const double len = std::max (1, smp->data.getNumSamples() - 1);
        const long long from = z.format == 2 ? 0 : z.start;   // SF3 : boucle comptee depuis le debut du sample
        if (z.loop && z.loopEnd > z.loopStart && z.loopStart >= from)
            zone.loop = { true, (float) juce::jlimit (0.0, 1.0, (z.loopStart - from) / len),
                          (float) juce::jlimit (0.0, 1.0, (z.loopEnd - from) / len), false };
        else
            zone.loop = { false, 0.0f, 1.0f, false };
        if (set->preview == nullptr || std::abs (view->root - 60) < std::abs (set->preview->root - 60))
            set->preview = view.get();
        set->zones.push_back (zone);
        set->samples.push_back (std::move (view));
    }
    set->megabytes = bytes / 1.0e6;
    if (set->zones.empty())
    {
        if (error.isEmpty()) error = "no sample could be read";
        return nullptr;
    }
    return set;
}

// maxSeconds : 30 s pour les modes habituels ; bien plus en mode Audio / Audio SP (V5f), ou le
// fichier est lu en entier (l'appli envoie la duree permise avec le chemin du fichier).
std::unique_ptr<Sample> loadSample (juce::AudioFormatManager& formats, const juce::String& path, int root,
                                    double maxSeconds = 30.0)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (juce::File (path)));
    if (reader == nullptr || reader->lengthInSamples <= 0) return nullptr;
    const int length = (int) std::min<juce::int64> (reader->lengthInSamples,
                                                    (juce::int64) (reader->sampleRate * std::max (1.0, maxSeconds)));
    const int channels = (int) std::min (2u, reader->numChannels);
    auto sample = std::make_unique<Sample>();
    sample->data.setSize (channels, length + 1);
    sample->data.clear();
    reader->read (&sample->data, 0, length, 0, true, channels > 1);
    sample->rate = reader->sampleRate;
    sample->root = root;
    return sample;
}

struct Voice
{
    bool active = false;
    double phase = 0, time = 0, amp = 0;
    int pad = 0, tag = -1;
    bool adsr = false, held = false;        // ADSR : la note tient tant que "held"
    double gate = 0, releaseTime = 0.15;    // gate : fin de note programmee (s, 0 = aucune)
    juce::Random noise;
    float hpState = 0;
    double fade = 1, fadeStep = 0;   // fondu de sortie quand le meme pad est rejoue

    int note = 60;
    int kind = 5;                            // synthe joue (1-4 batterie, 5 Tone)
    float gainL = 1, gainR = 1;              // stereo (au centre : 1 et 1)
    const Sample* sample = nullptr;          // fichier joue (nullptr = son de synthese)
    double pos = 0, step = 1;                // lecture du fichier
    bool looping = false;                    // boucle : de loopStart a loopEnd tant que la note tient
    bool latched = false;                    // Loop SP : le filet « plus aucun pad tenu » ne l'arrete pas
    bool autoSustain = false;                // note tenue sans boucle reglee : tenue longue (piano)
    bool audioMode = false;                  // V5f : lecture simple du fichier, du debut a la fin
    bool wrapped = false;                    // la boucle a deja fait un tour
    double sustainGain = 1;                  // tenue longue : descend lentement (comme une corde)
    double drumRatio = 1;                    // batterie de synthese : 1 = do 4 (hauteur d'origine)
    double loopStart = 0, loopEnd = 0, xfade = 0;   // en echantillons du fichier
    // D2 : long fichier lu depuis le disque : le passage de ce bloc de calcul (nullptr : pas la a temps, silence)
    const float* part[2] { nullptr, nullptr };
    int partBase = 0;
    float partGain = 1, partStep = 0;
    DiskFile::Fade partFade;
    double regionEnd = 0;                    // zone Start -> End de l'editeur : fin de lecture (29/11)

    void start (const PadEvent& e, const Sample* smp = nullptr, double sr = 48000, LoopInfo loop = {},
                bool audio = false)
    {
        audio = audio || (smp != nullptr && smp->disk != nullptr);   // D2 : ce fichier-la ne sait que se lire du debut a la fin
        audioMode = audio;
        part[0] = part[1] = nullptr;
        partFade = {};
        note = e.note >= 0 ? e.note : defaultNote (e.pad);
        pad = e.pad; tag = e.tag; active = true; phase = 0; time = 0; fade = 1; fadeStep = 0;
        sample = smp;
        kind = e.synth >= 1 && e.synth <= 6 ? e.synth : (e.pad <= 4 ? e.pad : 5);
        const float p = juce::jlimit (0, 127, e.pan) / 127.0f;
        gainL = std::min (1.0f, 2.0f * (1.0f - p));
        gainR = std::min (1.0f, 2.0f * p);
        // Zone Start -> End (editeur de sample) : la lecture part de Start et s'arrete a End,
        // dans tous les modes ; en boucle, elle boucle entre les deux
        pos = 0;
        regionEnd = smp ? smp->size() - 1 : 0;
        if (smp && loop.zone)
        {
            const double last = smp->size() - 2;
            const double a = juce::jlimit (0.0, last, (double) loop.start * last);
            const double b = juce::jlimit (0.0, last + 1, (double) loop.end * (last + 1));
            if (b - a >= 0.005 * smp->rate)
            {
                pos = a;
                regionEnd = b;
            }
        }
        const double regionStart = pos;
        step = smp ? smp->rate / sr * std::pow (2.0, (note - smp->root + smp->tune) / 12.0) : 1;
        // volume par voix : laisse de la marge a plusieurs notes (un sample est deja mixe)
        amp = (smp ? 0.8 * smp->gain : 0.35) * e.velocity / 127.0;
        adsr = e.mode == 1;
        held = adsr;
        gate = adsr && e.gateMs > 0 ? e.gateMs / 1000.0 : 0;
        latched = e.gateMs < 0;                  // Loop SP : ne s'arrete que sur sa fin de note
        releaseTime = juce::jlimit (0.005, 5.0, e.releaseMs / 1000.0);
        drumRatio = std::pow (2.0, (e.note - 60) / 12.0);   // batterie de synthese : hauteur jouee
        // Boucle : seulement pour un sample tenu (mode ADSR), et assez longue (>= 5 ms)
        looping = false;
        // Note tenue sans boucle reglee : sustain automatique, comme un synthe. Le sample se lit
        // normalement, puis une boucle douce sur sa deuxieme moitie tient le son jusqu'au
        // relachement (le fichier ne s'arrete plus au bout de 2-3 s).
        // (instrument : jamais de tenue inventee, le sample joue tel qu'il a ete enregistre)
        autoSustain = ! audio && smp && adsr && ! loop.on && loop.zone && regionEnd - regionStart > 0.2 * smp->rate;
        wrapped = false;
        sustainGain = 1;
        if (autoSustain)                         // dans la zone Start -> End
        {
            const double last = std::max (1.0, (double) smp->data.getNumSamples() - 2);
            loop = { true, (float) ((regionStart + 0.55 * (regionEnd - regionStart)) / last),
                     (float) ((regionStart + 0.95 * (regionEnd - regionStart)) / last) };
        }
        if (smp && adsr && loop.on && ! audio)       // Audio / Audio SP : jamais de boucle
        {
            const double last = smp->data.getNumSamples() - 2;
            loopStart = juce::jlimit (0.0, last, (double) loop.start * last);
            loopEnd = juce::jlimit (0.0, last, (double) loop.end * last);
            if (loopEnd - loopStart >= 0.005 * smp->rate)
            {
                looping = true;
                // fondu enchaine au raccord : 10 ms (sustain automatique : 60 ms, plus doux),
                // au plus un quart de la boucle
                xfade = std::min ((autoSustain ? 0.060 : 0.010) * smp->rate, (loopEnd - loopStart) / 4);
            }
        }
    }

    void release (double sr)          // s'eteindre en 10 ms, sans clic
    {
        if (fadeStep <= 0) fadeStep = 1.0 / (0.010 * sr);
    }

    void noteOff (double sr)          // ADSR : fin de note, relachement
    {
        if (! held) return;
        held = false;
        fadeStep = 1.0 / (releaseTime * sr);
    }

    float render (double sr)
    {
        const double dt = 1.0 / sr;
        float s = 0;
        double level = 1;   // niveau de l'enveloppe principale, pour savoir quand la voix s'eteint
        auto env = [this, &level] (double decay) { level = std::exp (-time / decay); return level; };
        if (sample != nullptr)
        {   // sample : lecture avec interpolation, la voix s'arrete a la fin du fichier
            const auto& data = sample->data;
            const bool streamed = sample->disk != nullptr;   // D2
            const int size = sample->size(), channels = streamed ? sample->disk->channels : data.getNumChannels();
            auto readAt = [&] (double p)
            {
                const int whole = (int) p, i0 = streamed ? whole - partBase : whole;
                const float frac = (float) (p - whole);
                float v = 0;
                for (int ch = 0; ch < channels; ++ch)
                {
                    const float* d = streamed ? part[ch] : data.getReadPointer (ch);
                    v += d[i0] + (d[i0 + 1] - d[i0]) * frac;
                }
                return v / (float) channels;
            };
            if (looping)
            {
                // Boucle : a la fin, on repart juste apres le debut ; les derniers xfade
                // echantillons se melangent avec le debut de la boucle (pas de clic au raccord)
                if (pos >= loopEnd)
                {
                    pos = loopStart + xfade + (pos - loopEnd);
                    wrapped = true;
                }
                s = readAt (pos);
                if (xfade > 0 && pos > loopEnd - xfade)
                {
                    const double a = (loopEnd - pos) / xfade;
                    s = (float) (s * a + readAt (loopStart + (pos - (loopEnd - xfade))) * (1 - a));
                }
                if (autoSustain && wrapped)
                {
                    // Tenue longue : apres la fin du fichier, le son continue en s'eteignant
                    // doucement (-60 dB en 12 s environ), comme une note de piano tenue
                    sustainGain *= std::exp (-dt / 1.75);
                    s *= (float) sustainGain;
                    if (sustainGain < 0.001) active = false;
                }
                pos += step;
            }
            else
            {
                if ((int) pos + 1 >= size || pos >= regionEnd)
                {
                    active = false;
                    return 0;
                }
                if (! streamed)
                    s = readAt (pos);
                else if (part[0] != nullptr)
                {
                    s = readAt (pos) * partGain;
                    partGain += partStep;
                }
                // fin du fichier (ou de la zone) : fondu de 5 ms (un son coupe net fait un petit clic)
                const double left = (std::min ((double) size - 1, regionEnd) - pos) / sample->rate / step;
                if (left < 0.005)
                    s *= (float) std::max (0.0, left / 0.005);
                pos += step;
            }
        }
        else switch (kind)
        {
            case 1: { // grosse caisse : sinus qui descend de 150 a 45 Hz (do 4 ; suit la note jouee)
                const double f = (45 + 105 * std::exp (-time / 0.04)) * drumRatio;
                phase += 2 * juce::MathConstants<double>::pi * f * dt;
                s = (float) (std::sin (phase) * env (0.35));
                break;
            }
            case 2: { // caisse claire : bruit + corps a 180 Hz
                phase += 2 * juce::MathConstants<double>::pi * 180 * drumRatio * dt;
                s = (float) (std::sin (phase) * 0.5 * env (0.08)
                             + (noise.nextFloat() * 2 - 1) * 0.7 * env (0.15));
                break;
            }
            case 3:   // charleston ferme
            case 4: { // charleston ouvert
                const float n = noise.nextFloat() * 2 - 1;
                const float hp = n - hpState; hpState = n;   // filtre passe-haut tres simple
                s = (float) (hp * 0.5 * env (kind == 3 ? 0.04 : 0.3));
                break;
            }
            case 6: { // metronome : bip court a la hauteur de la note
                const double f = 440.0 * std::pow (2.0, (note - 69) / 12.0);
                phase += 2 * juce::MathConstants<double>::pi * f * dt;
                s = (float) (std::sin (phase) * env (0.018));
                break;
            }
            default: { // notes
                const double f = 440.0 * std::pow (2.0, (note - 69) / 12.0);
                phase += 2 * juce::MathConstants<double>::pi * f * dt;
                // Note tenue : descend vers 50 %, puis s'eteint lentement (environ 15 s) comme un piano
                const double e = adsr ? (level = (0.5 + 0.5 * std::exp (-time / 0.3)) * std::exp (-time / 2.2)) : env (0.6);
                s = (float) ((std::sin (phase) + 0.3 * std::sin (2 * phase)) * 0.6 * e);
                break;
            }
        }
        // Attaque : le son ne demarre jamais d'un coup (sinon "clic").
        // 1 ms pour garder le punch de la batterie, 5 ms pour les notes.
        const double attack = std::min (1.0, time / (sample ? 0.0005 : kind <= 4 || kind == 6 ? 0.001 : 0.005));
        // La voix s'arrete quand elle est devenue inaudible (plus de coupure franche)
        if (time > 0.01 && level < 0.0005) active = false;
        if (held && gate > 0 && time >= gate) noteOff (sr);       // fin de note programmee
        if (held && time > 30 && ! latched) noteOff (sr);         // securite : note oubliee (pas la Loop SP)
        if (fadeStep > 0)
        {
            fade -= fadeStep;
            if (fade <= 0) { fade = 0; active = false; }
        }
        time += dt;
        return (float) (s * amp * attack * fade);
    }
};

// Un bloc = un fichier de l'onglet Multi, charge en entier a un emplacement (V6a). Depuis la
// V6b le moteur le lit : le fil principal charge et libere, le fil audio lit le pointeur
// « live ». Un bloc remplace n'est detruit qu'apres 3 secondes, bien apres que le fil audio
// s'en soit servi (il ne garde un pointeur que le temps d'un bloc de calcul).
class ClipBank
{
public:
    static constexpr int kClips = 64;
    static constexpr double kMaxSeconds = 1200.0;    // 20 minutes par bloc

    // D1 (26/12, choix 1a 2a) : Settings > Audio > Long audio files. Allume : un WAV ou un AIFF qui prendrait plus de `overBytes` en
    // memoire est lu depuis le disque ; les fichiers compresses restent en memoire. Eteint (au depart) : tout en memoire.
    DiskReader disk;
    bool fromDisk = false;
    double overBytes = 32.0 * 1024 * 1024;
    std::vector<std::pair<int, juce::String>> setDisk (bool on, double megabytes)   // rend les blocs a relire
    {
        fromDisk = on;
        if (megabytes > 0)
            overBytes = megabytes * 1024 * 1024;
        std::vector<std::pair<int, juce::String>> again;
        for (int k = 0; k < kClips; ++k)
            if (const Sample* s = get (k))
                if ((s->disk != nullptr) != on && (s->disk != nullptr || (double) s->size() * s->data.getNumChannels() * sizeof (float) > overBytes))
                    again.push_back ({ k, files[(size_t) k] });
        return again;
    }
    // Longs fichiers restes en memoire, parce qu'ils sont compresses. D3 : chemin complet, puis tabulation et nombre
    // d'echantillons (toutes voies), pour dire la place qu'un WAV prendrait
    static juce::String packedLine (const juce::String& path, double samples) { return path + "\t" + juce::String ((juce::int64) samples); }
    juce::StringArray compressedInMemory() const
    {
        juce::StringArray out;
        for (int k = 0; k < kClips; ++k)
            if (heavy[(size_t) k] > 0)
                out.addIfNotAlreadyThere (packedLine (files[(size_t) k], heavy[(size_t) k]));
        return out;
    }

    juce::String load (juce::AudioFormatManager& formats, int slot, const juce::String& path)
    {
        if (slot < 0 || slot >= kClips) return "emplacement hors limites";
        double compressed = 0;
        auto sample = openFromDisk (formats, path, kMaxSeconds, compressed);
        if (sample == nullptr)
            sample = loadSample (formats, path, 60, kMaxSeconds);
        if (sample == nullptr) return "fichier illisible";
        heavy[(size_t) slot] = compressed;
        disk.set (slot, sample->disk);
        live[(size_t) slot].store (sample.get(), std::memory_order_release);
        retire (slot);                                // l'ancien part a la poubelle differee
        owned[(size_t) slot] = std::move (sample);
        files[(size_t) slot] = path;
        return {};
    }
    void free (int slot)
    {
        if (slot < 0 || slot >= kClips) return;
        live[(size_t) slot].store (nullptr, std::memory_order_release);
        retire (slot);
        files[(size_t) slot].clear();
        heavy[(size_t) slot] = 0;
        disk.set (slot, nullptr);
    }
    const Sample* get (int slot) const                // fil principal (duree, forme d'onde)
    {
        return slot >= 0 && slot < kClips ? owned[(size_t) slot].get() : nullptr;
    }
    juce::String file (int slot) const { return slot >= 0 && slot < kClips ? files[(size_t) slot] : juce::String(); }   // S2b
    const Sample* playing (int slot) const            // fil audio
    {
        return slot >= 0 && slot < kClips ? live[(size_t) slot].load (std::memory_order_acquire) : nullptr;
    }
    double seconds (int slot) const
    {
        const Sample* s = get (slot);
        return s != nullptr && s->rate > 0 ? s->size() / s->rate : 0.0;
    }
    void freeRetired()                                // fil principal : les blocs remplaces il y a 3 s
    {
        const auto now = juce::Time::getMillisecondCounter();
        retired.erase (std::remove_if (retired.begin(), retired.end(),
                                       [now] (const auto& r) { return now - r.second >= 3000; }),
                       retired.end());
    }

    std::unique_ptr<Sample> openFromDisk (juce::AudioFormatManager& formats, const juce::String& path, double maxSeconds, double& compressed) const   // (D2 : aussi pour les pads)
    {
        if (! fromDisk) return nullptr;
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (juce::File (path)));
        if (reader == nullptr || reader->lengthInSamples <= 0) return nullptr;
        const int length = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * maxSeconds));
        if ((double) length * std::min (2u, reader->numChannels) * sizeof (float) <= overBytes) return nullptr;
        if (! DiskFile::canStream (*reader))
        {
            compressed = (double) reader->lengthInSamples * std::min (2u, reader->numChannels);
            return nullptr;
        }
        auto sample = std::make_unique<Sample>();
        sample->rate = reader->sampleRate;
        sample->disk = std::make_shared<DiskFile> (std::move (reader), juce::File (path), length, kWaveRate);
        return sample;
    }
private:
    std::array<double, kClips> heavy {};             // 0 = non ; sinon, nombre d'echantillons du fichier compresse
    void retire (int slot)
    {
        if (owned[(size_t) slot] != nullptr)
            retired.push_back ({ std::move (owned[(size_t) slot]), juce::Time::getMillisecondCounter() });
    }
    std::array<std::unique_ptr<Sample>, kClips> owned;
    std::array<std::atomic<const Sample*>, kClips> live {};
    std::array<juce::String, kClips> files;
    std::vector<std::pair<std::unique_ptr<Sample>, juce::uint32>> retired;
};

// ----------------------------------------------------------------------------
class Engine : public juce::AudioIODeviceCallback
{
public:
    static constexpr int kVoices = 96;                // notes en meme temps, tous sons ensemble (samples et synthes ; pas les plugins)
    // 08/12 : volume d'un son (0-255 ; samples, synthese, plugins), pris en compte au bloc audio suivant
    void setSoundVolume (int slot, float v) { soundVolume[(size_t) slot].v = v; }
    Engine (EventQueue& q, const SampleBank& b, PluginRack& r) : queue (q), bank (b), rack (r)
    {
        for (int t = 0; t < kMultiTracks; ++t)        // V6b : pistes du Multi, vides et au volume plein
        {
            trackGain[(size_t) t].store (1.0f);
            trackPan[(size_t) t].store (0.5f);           // lot 3 : au centre
        }
    }

    void audioDeviceAboutToStart (juce::AudioIODevice* device) override
    {
        sampleRate = device->getCurrentSampleRate();
        bufferSize = device->getCurrentBufferSizeSamples();
        outputLatency = device->getOutputLatencyInSamples();
        // Sorties qui recoivent le son : 1-2 (Main), et la prise casque si elle a ses propres
        // sorties (Maschine+ : 3-4 "Headphone"). La MK3 recopie deja Main dans le casque.
        const auto names = device->getOutputChannelNames();
        const auto active = device->getActiveOutputChannels();
        const bool copiesItself = device->getName().containsIgnoreCase ("MK3");
        int slot = 0;
        for (int ch = 0; ch < names.size() && slot < kMaxOut; ++ch)
        {
            if (! active[ch])
                continue;
            const bool phones = names[ch].containsIgnoreCase ("headphone")
                             || names[ch].containsIgnoreCase ("phones");
            playOn[slot++] = ch < 2 || (phones && ! copiesItself);
        }
        for (; slot < kMaxOut; ++slot)
            playOn[slot] = false;
        prepareBuses (sampleRate, bufferSize);
    }

    // Bus des effets en insert (V5b) : prets avant le son (rien a reserver pendant le calcul).
    // Appele au demarrage de la carte son, et par les tests qui tournent sans carte son.
    void prepareBuses (double rate, int block)
    {
        const std::lock_guard<std::mutex> g (soundBusLock);
        sampleRate = rate;
        bufferSize = block;
        busCapacity = std::max (4096, block);
        for (auto& b : groupBus)
            b.setSize (2, busCapacity, false, true, false);
        masterBus.setSize (2, busCapacity, false, true, false);
        postBus.setSize (2, busCapacity, false, true, false);
        for (int i = 0; i < 256; ++i)                 // V5g : bus des sons deja utilises
            if (soundBusReady[(size_t) i].load() || sends (soundSend[(size_t) i]))   // BUS2 : ou qui envoient
            {
                soundBusReady[(size_t) i].store (true);
                soundBus[(size_t) i].setSize (2, busCapacity, false, true, false);
            }
        for (auto& b : multiBus)                      // V6b : bus des pistes de l'onglet Multi
            b.setSize (2, busCapacity, false, true, false);
        tracksSum.setSize (2, busCapacity, false, true, false);
        diskPart.setSize (2, busCapacity * 5 + 8, false, true, false);   // D1 : un fichier a 192 kHz sur une carte a 44,1
        for (auto& p : voicePart)                     // D2 : jusqu'a deux octaves plus haut
            p.setSize (2, busCapacity * 9 + 8, false, true, false);
        for (auto& b : fxBus)                         // BUS1
            b.setSize (2, busCapacity, false, true, false);
        for (auto& b : directBus)                     // E3
            b.setSize (2, busCapacity, false, true, false);
        for (auto& b : keyBus)                        // SC1
            b.setSize (2, busCapacity, false, true, false);
        liveFx.prepare (rate);                        // PF1
        liveBetween.run = [this] (float* l, float* r, int n)
        {
            for (int i = 0; i < n; ++i)               // un effet qui deraille avant : ses echos ne le gardent pas
            {
                if (! std::isfinite (l[i])) l[i] = 0;
                if (! std::isfinite (r[i])) r[i] = 0;
            }
            const auto p = rack.clock.position (-1, false);
            fzfx::SongTime song;
            song.bpm = juce::jlimit (20.0, 999.0, p.getBpm().orFallback (120.0));
            song.quarter = p.getPpqPosition().orFallback (0.0);
            song.playing = p.getIsPlaying();
            liveFx.process (l, r, n, song);
        };
        exportMix.setSize (2, busCapacity, false, true, false);   // V6j
        exportSilence.setSize (2, busCapacity, false, true, false);
        exportSilence.clear();
    }

    // V5g, fil principal : un son recoit son premier effet, il lui faut son bus. La place est
    // prise ici, jamais pendant le calcul du son.
    void ensureSoundBus (int sound)
    {
        const std::lock_guard<std::mutex> g (soundBusLock);
        if (sound < 0 || sound >= 256 || busCapacity <= 0 || soundBusReady[(size_t) sound].load())
            return;
        soundBus[(size_t) sound].setSize (2, busCapacity, false, true, false);
        soundBusReady[(size_t) sound].store (true);
    }
    // SC1 : les pads d'un choix de Side-chain (un pad, ou les 16 d'un groupe)
    template <typename F> static void eachKeyPad (int key, F&& f)
    {
        const int g = fzfx::comp::keyGroup (key), p = fzfx::comp::keyPad (key);
        for (int k = 0; k < 16 && g >= 0; ++k)
            if (p == 0 || k == p - 1)
                f (g * 16 + k);
    }
    // Fil principal, a chaque tour : les sons qui declenchent un Compressor ont besoin de leur bus
    void prepareKeys()
    {
        std::array<int, PluginRack::kKeySounds> keys {};
        const int count = rack.keysWanted (keys);
        for (int k = 0; k < count; ++k)
            eachKeyPad (keys[(size_t) k], [this] (int sound) { ensureSoundBus (sound); });
    }
    // ------------------------------------------------- V6b : blocs audio de l'onglet Multi
    // La timeline est en secondes, en ligne droite : elle ne reboucle pas avec les patterns.
    // L'arrivee OSC donne les ordres directement au fil audio, sans attendre le fil principal (sinon le
    // depart aurait jusqu'a 50 ms de retard). T2 (25/12) : la timeline est dans clip_timeline.h.
    static constexpr int kMultiTracks = ClipTimeline::kTracks;

    void setClips (ClipBank& c)
    {
        clipBank = &c;
        c.disk.upcoming = [this] (std::vector<DiskReader::Start>& out)   // D1 : tache du disque
        {
            std::vector<double> places;
            {
                const std::lock_guard<std::mutex> g (cueLock);
                places = cues;
            }
            timeline.upcoming (places, DiskFile::kAhead, [&out] (int slot, double at, double due) { out.push_back ({ slot, at, due }); });
            bank.diskStarts ([&out] (int slot, double at) { out.push_back ({ slot, at, 0.0 }); });   // D2 : les pads
        };
    }
    void setCues (std::vector<double> places)        // D1 : ou Play partirait, et ou la boucle revient : le disque les prepare
    {
        const std::lock_guard<std::mutex> g (cueLock);
        cues = std::move (places);
    }

    // ------------------------------------------------- V6j : export WAV en temps reel
    // Pendant l'export, le fil audio ecrit la sortie (sans le metronome) et, si demande, chaque
    // groupe et chaque piste du Multi dans des fichiers WAV. L'ecriture sur le disque se fait dans
    // une tache a part (ThreadedWriter) : le fil audio ne fait que copier dans une file d'attente.
    // Les ecrivains sont crees et detruits par le fil principal, jamais par le fil audio.
    static constexpr int kBusStem = 1 + 16 + 16;    // 0 mix, 1-16 groupes, 17-32 pistes du Multi, 33-36 bus (BUS2)
    static constexpr int kStems = kBusStem + PluginRack::kBuses;
    struct ExportSet
    {
        std::array<std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter>, kStems> writers;
        std::array<juce::File, kStems> files;
        std::array<std::atomic<float>, kStems> peak {};
        std::atomic<long long> frames { 0 };
        std::atomic<float> rawPeak { 0 };           // NOR1 : le mix avant l'arrondi (tanh) : plus de 1 = ca sature
        bool normalize = false;                     // NOR1 : fichiers de travail en 32 bits, mix pris avant l'arrondi
        int bits = 24;                              // le format demande
        std::atomic<int> dropped { 0 };             // blocs perdus (disque trop lent)
        bool groups = false, multi = false, buses = false;
        // MA2 : un tour exact de la boucle audio : rien n'est ecrit avant qu'elle reparte a son debut (les queues des effets du
        // tour d'avant y sont donc, comme a l'oreille), puis juste sa duree. Fil audio : left < 0 : on attend
        bool turn = false;
        long long left = -1;
        int from = 0, count = 0;                    // ce qui s'ecrit dans ce bloc de calcul
    };
    std::atomic<ExportSet*> exportSet { nullptr };
    std::atomic<unsigned long long> callbacks { 0 };   // blocs de calcul faits (pour liberer l'export)
    // V6e : fileIn = point d'entree dans le fichier (s), keep = duree gardee (s, 0 = jusqu'a la fin)
    // V6f : fadeIn / fadeOut = fondus (s), courbe a puissance constante ; 2 ms au moins (anti-clic)
    // T2 : rate = tempo du projet / tempo du bloc (1 : le meme)
    void setSpot (int track, int index, int slot, double start, double fileIn = 0, double keep = 0,
                  double fadeIn = 0, double fadeOut = 0, double rate = 1)
    {
        timeline.setSpot (track, index, { slot, start, std::max (0.0, fileIn), std::max (0.0, keep), std::max (0.0, fadeIn),
                                          std::max (0.0, fadeOut), rate > 0.05 && rate < 20.0 ? rate : 1.0 });
    }
    void clearSpots (int track) { timeline.clear (track); }
    PlayClock& clock() { return rack.clock; }        // P2 : tempo, lecture, position (ecrits par le fil des messages)
    void setFxTails (bool ringOut) { rack.setFxTails (ringOut); }   // V6u : FX tails Ring out / Cut
    void setTrack (int track, bool mute, bool solo, float gain, float pan = 0.5f)
    {
        if (track < 0 || track >= kMultiTracks) return;
        trackMute[(size_t) track].store (mute);
        trackSolo[(size_t) track].store (solo);
        trackGain[(size_t) track].store (std::clamp (gain, 0.0f, 2.0f));
        trackPan[(size_t) track].store (std::clamp (pan, 0.0f, 1.0f));   // lot 3 : 0 gauche, 0,5 centre, 1 droite
    }
    // --- E3 (24/12) : sorties separees. Une paire de sorties par son, groupe, piste du Multi, et pour le metronome : 0 = Main
    // (1-2), 1 = 3-4... ; son : -1 = comme son groupe. Ce qui part ailleurs ne passe ni par le master ni par ses effets (un son
    // qui a sa propre sortie : ni par ceux de son groupe). Paire absente de la carte : comme sans reglage, rien ne se tait.
    // kBoth + paire : les deux : son chemin normal, et une copie sur la paire (le casque d'un musicien).
    static constexpr int kPairs = 8, kBoth = 100;
    void setOut (int kind, int index, int pair)
    {
        pair = pair > kBoth && pair < kBoth + kPairs ? pair : std::clamp (pair, kind == 0 ? -1 : 0, kPairs - 1);
        if (kind == 0 && index >= 0 && index < 256) soundOut[(size_t) index].v.store (pair);
        if (kind == 1 && index >= 0 && index < 16) groupOut[(size_t) index].store (pair);
        if (kind == 2 && index >= 0 && index < kMultiTracks) multiOut[(size_t) index].store (pair);
        if (kind == 3) clickOut.store (pair);
        if (kind == 4 && index >= 0 && index < kBuses) busOut[(size_t) index].store (pair);
    }
    // --- BUS1 (26/12) : 4 bus d'effets. Un groupe y envoie une copie de son son, apres son volume et ses effets ; le son normal
    // ne change pas. Le bus passe dans ses 4 effets, puis son volume et son pan, et rejoint le master (ou sa sortie). Groupe
    // coupe : le bus ne recoit plus rien, et la reverb deja partie finit. Bus en solo : on n'entend que lui (sur le Main).
    static constexpr int kBuses = PluginRack::kBuses;
    // BUS2 (26/12) : aussi un son (apres son volume et ses effets, avant ceux du groupe) et une piste audio (apres son volume, ses
    // effets et son pan). Tout s'ajoute dans le bus. kind : 0 = son, 1 = groupe, 2 = piste (comme setOut)
    void setSend (int kind, int index, int bus, float gain)
    {
        if (bus < 0 || bus >= kBuses || index < 0 || index >= (kind == 0 ? 256 : kind == 1 ? 16 : kind == 2 ? kMultiTracks : 0))
            return;
        gain = std::isfinite (gain) ? std::clamp (gain, 0.0f, 2.0f) : 0.0f;
        SendLevels& to = kind == 0 ? soundSend[(size_t) index] : kind == 1 ? groupSend[(size_t) index] : trackSend[(size_t) index];
        to[(size_t) bus].store (gain);
        if (kind == 0 && gain > 0)
            ensureSoundBus (index);
    }
    void setBus (int bus, bool mute, bool solo, float gain, float pan)
    {
        if (bus < 0 || bus >= kBuses) return;
        busMute[(size_t) bus].store (mute);
        busSolo[(size_t) bus].store (solo);
        busGain[(size_t) bus].store (std::isfinite (gain) ? std::clamp (gain, 0.0f, 2.0f) : 1.0f);
        busPan[(size_t) bus].store (std::isfinite (pan) ? std::clamp (pan, 0.0f, 1.0f) : 0.5f);
    }
    std::array<std::atomic<float>, kBuses> busMeters {};
    // Mute general (26/12) : tout continue, mais plus rien ne sort (toutes les sorties, metronome compris). Coupe a la toute fin,
    // en fondu de 10 ms ; un export en cours garde le son.
    void setAllMute (bool on) { allMute.store (on); }
    void playClips (double fromSeconds, double within = 0) { timeline.play (fromSeconds, within); }
    void stopClips() { timeline.stop(); }
    void holdClips() { timeline.hold(); }            // T2 : les places qui suivent attendent le prochain depart
    // lot 3 (08/12) : boucle du Multi quand il ne suit pas la Song (zone de boucle de la Song, en s) ;
    // to <= from : pas de boucle
    void setClipLoop (double from, double to) { timeline.setLoop (from, to); }

    void audioDeviceStopped() override {}

    void audioDeviceIOCallbackWithContext (const float* const*, int,
                                           float* const* out, int numOut, int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        const PluginRack::Block block (rack);        // P1a : le fil principal sait quand ce bloc est fini
        PadEvent e;
        while (queue.pop (e))
        {
            if (e.pad == kLiveOff)
            {   // plus aucun pad tenu : toute note encore "tenue" sans duree est relachee
                for (auto& v : voices)
                    if (v.active && v.held && v.gate <= 0 && ! v.latched) v.noteOff (sampleRate);
                rack.releaseUnheld();
                continue;
            }
            if (e.pad == kStopNotes)
            {   // Stop : notes du pattern (duree programmee) coupees en 10 ms ; pads tenus, Loop SP et
                // One-shot sans duree (batterie) continuent
                for (auto& v : voices)
                    if (v.active && v.gate > 0 && ! v.latched) v.release (sampleRate);
                rack.stopScheduled();
                continue;
            }
            if (e.pad == kPanic)
            {
                for (auto& v : voices)
                    if (v.active) v.release (sampleRate);   // fondu de 10 ms, sans clic
                rack.panic();
                liveFx.panic();                          // PF1
                continue;
            }
            const int pluginSlot = e.tag >= 0 && e.tag < 16 && e.pad >= 1 && e.pad <= 16 ? e.tag * 16 + e.pad - 1 : -1;
            if (pluginSlot >= 0 && rack.get (pluginSlot) != nullptr)   // son plugin : des notes MIDI
            {
                if (e.cut)
                    rack.cut (pluginSlot);
                else if (e.off)
                    rack.noteOff (pluginSlot, e.note);
                else
                {
                    // duree : celle de la note ; One-shot sans duree : 300 ms ; Loop SP : jusqu'a son /off
                    const int gate = e.gateMs < 0 ? -1 : e.gateMs > 0 ? (int) (e.gateMs * sampleRate / 1000.0)
                                   : e.mode == 0 ? (int) (0.3 * sampleRate) : 0;
                    rack.noteOn (pluginSlot, e.note >= 0 ? e.note : defaultNote (e.pad), e.velocity, gate, e.pan);
                    lastPad.store (e.pad);
                    lastVelocity.store (e.velocity);
                    hits.fetch_add (1);
                }
                continue;
            }
            if (e.cut)
            {
                for (auto& v : voices)                   // coupure (un autre pad coupe ce son)
                    if (v.active && v.pad == e.pad && v.tag == e.tag)
                        v.release (sampleRate);          // fondu de 10 ms, sans clic
                continue;
            }
            if (e.off)
            {
                for (auto& v : voices)                   // ADSR : fin des notes de ce son
                    if (v.active && v.pad == e.pad && v.tag == e.tag
                        && (e.note < 0 || v.note == e.note))
                        v.noteOff (sampleRate);
                continue;
            }
            trigger (e);
            // Temps passe dans le programme entre la lecture USB et le depart du son
            const auto waited = juce::Time::highResolutionTicksToSeconds (
                                    juce::Time::getHighResolutionTicks() - e.ticks) * 1000.0;
            lastPad.store (e.pad);
            lastVelocity.store (e.velocity);
            lastWaitMs.store (waited);
            hits.fetch_add (1);
        }
        for (size_t k = 0; k < voices.size(); ++k)   // D2 : pads en Audio / Audio SP lus depuis le disque : leur passage de ce bloc
            if (auto& v = voices[k]; v.active && v.sample != nullptr && v.sample->disk != nullptr)
            {
                v.part[0] = v.part[1] = nullptr;
                auto& buffer = voicePart[k];
                const double last = std::min ((double) v.sample->size() - 1, v.regionEnd);
                if (fromDisk (*v.sample->disk, (int) k % DiskFile::kTracks, v.partFade, buffer, v.pos, v.step, 0, last, numSamples, v.partBase, v.partGain, v.partStep))
                {
                    v.part[0] = buffer.getReadPointer (0);
                    v.part[1] = buffer.getReadPointer (1);
                    v.partGain += v.partStep;
                }
            }
        ExportSet* const ex = exportSet.load (std::memory_order_acquire);   // V6j : export en cours ?
        // V5f : les sons en Audio SP qui arrivent au bout du fichier (l'appli eteint leur pad)
        std::array<int, kVoices> watchAudio {};
        for (size_t k = 0; k < voices.size(); ++k)
        {
            const auto& v = voices[k];
            watchAudio[k] = v.active && v.audioMode && v.latched && v.tag >= 0 && v.tag < 16
                            && v.pad >= 1 && v.pad <= 16 ? v.tag * 16 + v.pad - 1 : -1;
        }
        std::array<float, 16> groupPeak {};
        std::array<float, kVoices> voicePeak {};             // crete de chaque voix (vumetres des sons)
        float masterPeak = 0;
        rack.clock.beginBlock (numSamples, sampleRate);  // P2 : tempo, lecture et position pour les plugins
        const int pluginCount = rack.process (numSamples, activePlugins);   // sons plugins de ce bloc
        std::array<int, 256> pluginGroup {}, pluginSound {};
        for (int k = 0; k < pluginCount; ++k)
        {
            pluginSound[(size_t) k] = rack.slotOf (activePlugins[(size_t) k]);
            pluginGroup[(size_t) k] = pluginSound[(size_t) k] / 16;
            activePlugins[(size_t) k]->peak = 0;
        }
        // Effets en insert (V5b) : un groupe qui a un effet actif est melange dans son propre bus,
        // passe dans ses effets, puis rejoint le master. Sans effet : le chemin d'avant, a l'identique.
        const bool fxReady = numSamples <= busCapacity;
        std::array<bool, 16> fxGroup {};
        bool anyFx = false;
        for (int g = 0; g < 16; ++g)
        {
            fxGroup[(size_t) g] = fxReady && rack.chainActive (g);
            anyFx |= fxGroup[(size_t) g];
            if (fxGroup[(size_t) g])
                groupBus[(size_t) g].clear (0, numSamples);
        }
        // E3 : la sortie de chacun pour ce bloc. Pendant un export (choix 2a), tout passe par le Main : le fichier a tout.
        const auto pairOf = [&] (int p) { return fxReady && p > 0 && p < kPairs && 2 * p + 1 < numOut ? p : 0; };
        std::array<int, 16> groupTo {};
        std::array<int, 256> soundTo;                    // -1 : avec son groupe
        std::array<int, kMultiTracks> multiTo {};
        soundTo.fill (-1);
        // « Main et 3-4 » : une copie. Pas si cette paire recoit deja le mix (casque de la Maschine+) : il y serait deux fois.
        std::array<int, 16> groupToo {};
        std::array<int, 256> soundToo {};
        std::array<int, kMultiTracks> multiToo {};
        const auto copyOf = [&] (int v) { const int p = v > kBoth ? pairOf (v - kBoth) : 0; return p > 0 && ! playOn[2 * p] ? p : 0; };
        const int clickTo = pairOf (clickOut.load()), clickToo = copyOf (clickOut.load());
        std::array<bool, kPairs> direct {};
        direct[(size_t) clickTo] = direct[(size_t) clickToo] = true;
        for (size_t g = 0; g < 16; ++g)
            direct[(size_t) (groupToo[g] = copyOf (groupOut[g].load()))] = true;
        for (size_t t = 0; t < (size_t) kMultiTracks; ++t)
            direct[(size_t) (multiToo[t] = copyOf (multiOut[t].load()))] = true;
        for (size_t s = 0; s < 256; ++s)
            direct[(size_t) (soundToo[s] = copyOf (soundOut[s].v.load (std::memory_order_relaxed)))] = true;
        std::array<int, kBuses> busTo {}, busToo {};     // BUS1
        for (size_t b = 0; b < (size_t) kBuses; ++b)
            direct[(size_t) (busToo[b] = copyOf (busOut[b].load()))] = true;
        if (ex == nullptr)
        {
            for (size_t b = 0; b < (size_t) kBuses; ++b)
                direct[(size_t) (busTo[b] = pairOf (busOut[b].load()))] = true;
            for (size_t g = 0; g < 16; ++g)
                direct[(size_t) (groupTo[g] = pairOf (groupOut[g].load()))] = true;
            for (size_t t = 0; t < (size_t) kMultiTracks; ++t)
                direct[(size_t) (multiTo[t] = pairOf (multiOut[t].load()))] = true;
            for (size_t s = 0; s < 256; ++s)
                if (const int p = soundOut[s].v.load (std::memory_order_relaxed); p >= 0 && pairOf (p) == p)
                    direct[(size_t) (soundTo[s] = p)] = true;
        }
        direct[0] = false;                               // le Main a deja son chemin
        const bool anyDirect = std::find (direct.begin(), direct.end(), true) != direct.end();
        for (size_t p = 1; p < (size_t) kPairs; ++p)
            if (direct[p])
                directBus[p].clear (0, numSamples);
        const auto toPair = [this] (int p, int i, float l, float r)
        {
            directBus[(size_t) p].getWritePointer (0)[i] += l;
            directBus[(size_t) p].getWritePointer (1)[i] += r;
        };
        // V6j : bus de groupe utilise (effets, ou export des groupes : chaque groupe a son fichier)
        std::array<bool, 16> busGroup = fxGroup;
        for (int g = 0; g < 16; ++g)                     // E3 : ou sa propre sortie
            if (groupTo[(size_t) g] + groupToo[(size_t) g] > 0 && ! busGroup[(size_t) g])
            {
                busGroup[(size_t) g] = true;
                groupBus[(size_t) g].clear (0, numSamples);
            }
        // BUS1 : un groupe qui envoie passe par son bus de groupe. Un bus travaille s'il recoit quelque chose, ou s'il a un effet
        // qui tourne (la queue de sa reverb) ; sinon il ne coute rien.
        std::array<std::array<float, kBuses>, 16> sendFrom = sendNow, sendTo {};
        std::array<std::array<float, kBuses>, kMultiTracks> trackFrom = trackSendNow, trackTo {};   // BUS2
        std::array<bool, 256> sendSound {};              // ces sons passent par leur bus, comme ceux qui ont un effet
        std::array<bool, kBuses> busLive {};
        bool anyBus = false, anyBusSolo = false;
        for (int b = 0; b < kBuses; ++b)
        {
            anyBusSolo |= busSolo[(size_t) b].load();
            busLive[(size_t) b] = fxReady && rack.chainActive (PluginRack::busChain (b));
            for (int t = 0; t < kMultiTracks && fxReady; ++t)   // BUS2
            {
                trackTo[(size_t) t][(size_t) b] = trackSend[(size_t) t][(size_t) b].load (std::memory_order_relaxed);
                busLive[(size_t) b] = busLive[(size_t) b] || trackTo[(size_t) t][(size_t) b] > 0 || trackFrom[(size_t) t][(size_t) b] > 0;
            }
            for (int s = 0; s < 256 && fxReady; ++s)
            {
                const float to = soundBusReady[(size_t) s].load (std::memory_order_relaxed) ? soundSend[(size_t) s][(size_t) b].load (std::memory_order_relaxed) : 0.0f;
                soundSendTo[(size_t) s][(size_t) b] = to;
                if (to > 0 || soundSendNow[(size_t) s][(size_t) b] > 0)
                    busLive[(size_t) b] = sendSound[(size_t) s] = true;
            }
            busLive[(size_t) b] = busLive[(size_t) b] || (fxReady && ex != nullptr && ex->buses);   // son fichier, meme muet
            for (int g = 0; g < 16 && fxReady; ++g)
            {
                sendTo[(size_t) g][(size_t) b] = groupSend[(size_t) g][(size_t) b].load (std::memory_order_relaxed);
                if (sendTo[(size_t) g][(size_t) b] <= 0 && sendFrom[(size_t) g][(size_t) b] <= 0)
                    continue;
                busLive[(size_t) b] = true;
                if (! busGroup[(size_t) g])
                {
                    busGroup[(size_t) g] = true;
                    groupBus[(size_t) g].clear (0, numSamples);
                }
            }
            if (busLive[(size_t) b])
                fxBus[(size_t) b].clear (0, numSamples);
            anyBus |= busLive[(size_t) b];
        }
        if (fxReady)
        {
            sendNow = sendTo;
            trackSendNow = trackTo;
        }
        for (int b = 0; b < kBuses; ++b)                 // au repos : il repartira directement au bon volume
            if (! busLive[(size_t) b])
            {
                busGainNow[(size_t) b] = busMute[(size_t) b].load() || (anyBusSolo && ! busSolo[(size_t) b].load()) ? 0.0f : busGain[(size_t) b].load();
                busPanNow[(size_t) b] = busPan[(size_t) b].load();
            }
        const float dryTo = anyBusSolo ? 0.0f : 1.0f, dryFrom = fxReady ? std::exchange (dryNow, dryTo) : dryNow;
        if (ex != nullptr && ex->groups && fxReady)
            for (int g = 0; g < 16; ++g)
                if (! busGroup[(size_t) g])
                {
                    busGroup[(size_t) g] = true;
                    groupBus[(size_t) g].clear (0, numSamples);
                }
        const bool masterFx = fxReady && rack.chainActive (PluginRack::kMasterChain);
        // V5g : chaque son peut avoir ses propres effets. Ses voix (et son instrument plugin) sont
        // additionnees dans son bus, passent dans ses effets, puis rejoignent son groupe.
        std::array<bool, 256> fxSound {}, chainSound {}, keySound {};
        bool anySoundFx = false;
        std::array<int, PluginRack::kKeySounds> keys {};   // SC1 : les sons qui declenchent un Compressor passent aussi par leur bus
        const int keyCount = fxReady ? rack.keysWanted (keys) : 0;
        for (int k = 0; k < keyCount; ++k)
            eachKeyPad (keys[(size_t) k], [&] (int s) { keySound[(size_t) s] = soundBusReady[(size_t) s].load(); });
        for (int i = 0; i < 256; ++i)
        {
            chainSound[(size_t) i] = fxReady && soundBusReady[(size_t) i].load() && rack.chainActive (PluginRack::soundChain (i));
            fxSound[(size_t) i] = chainSound[(size_t) i] || sendSound[(size_t) i] || keySound[(size_t) i];   // BUS2, SC1
            if (fxSound[(size_t) i])
            {
                soundBus[(size_t) i].clear (0, numSamples);
                anySoundFx = true;
            }
        }
        // V6b : blocs audio de l'onglet Multi. On repere d'abord les blocs qui tombent dans ce
        // bloc de calcul (une poignee au plus) ; le son lui-meme est melange plus bas, en un
        // seul passage par bloc, jamais echantillon par echantillon sur les 16 x 32 places.
        struct ClipRead { const Sample* smp; double pos; double step; float gain; int track; double first, last;
                          double fadeIn, fadeOut;      // V6f : fondus, en echantillons du fichier
                          float ramp, rampStep;        // T2 : fondu d'un saut, par echantillon de sortie
                          int from, until;             // MA2 : boucle : il ne sonne qu'entre ces deux echantillons
                          double slack; };             // MA2 : au raccord, une place a moins d'un demi-echantillon compte
        std::array<ClipRead, ClipTimeline::kReads> reads {};
        int readCount = 0;
        std::array<bool, kMultiTracks> fxMulti {};
        bool anyMultiFx = false;
        for (int t = 0; t < kMultiTracks; ++t)
        {
            fxMulti[(size_t) t] = fxReady && rack.chainActive (PluginRack::multiChain (t));
            anyMultiFx |= fxMulti[(size_t) t];
            if (fxMulti[(size_t) t])
                multiBus[(size_t) t].clear (0, numSamples);
        }
        const double blockSeconds = numSamples / sampleRate;
        std::array<ClipTimeline::Read, ClipTimeline::kReads> passages;
        const int passageCount = timeline.block (blockSeconds, passages, [this] (int slot)
        {
            const Sample* smp = clipBank != nullptr ? clipBank->playing (slot) : nullptr;
            return smp != nullptr && smp->rate > 0 ? (smp->size() - 1) / smp->rate : 0.0;
        });
        if (ex != nullptr)
        {
            ex->from = 0;
            ex->count = numSamples;
            if (ex->turn)                                // MA2
            {
                if (const double at = timeline.wrappedAt(); ex->left < 0 && at >= 0)
                {
                    ex->left = std::llround (timeline.turn() * sampleRate);
                    ex->from = std::min (numSamples, (int) std::lround (at * sampleRate));
                }
                ex->count = (int) std::min<long long> (numSamples - ex->from, std::max (0LL, ex->left));
                if (ex->left >= 0)
                    ex->left -= ex->count;
            }
        }
        if (passageCount > 0 && fxReady)
        {
            bool anySolo = false;
            for (int t = 0; t < kMultiTracks; ++t)
                anySolo |= trackSolo[(size_t) t].load();
            for (int k = 0; k < passageCount; ++k)
            {
                const ClipTimeline::Read& c = passages[(size_t) k];
                const Sample* smp = clipBank->playing (c.slot);
                if (smp == nullptr || trackMute[(size_t) c.track].load() || (anySolo && ! trackSolo[(size_t) c.track].load()))
                    continue;                         // coupee : elle avance quand meme, sans son
                // V6f : fondus (2 ms au moins, contre le clic d'un bloc coupe net), jamais plus que le bloc
                constexpr double kAntiClick = 0.002;
                double fadeOut = std::min (c.length, std::max (c.openOut ? 0.0 : kAntiClick, c.fadeOut));   // MA2 : rien au raccord d'une boucle
                double fadeIn = std::min (c.length - fadeOut, std::max (c.openIn ? 0.0 : kAntiClick, c.fadeIn));
                if (fadeIn < 0) { fadeIn = c.length / 2; fadeOut = c.length / 2; }
                reads[(size_t) readCount++] = { smp, c.at * smp->rate, smp->rate / sampleRate, trackGain[(size_t) c.track].load(), c.track,
                                                c.first * smp->rate, (c.first + c.length) * smp->rate,
                                                fadeIn * smp->rate, fadeOut * smp->rate,
                                                (float) c.ramp, (float) (c.rampStep / sampleRate),
                                                std::min (numSamples, (int) std::lround (c.from * sampleRate)),
                                                c.until < blockSeconds ? std::min (numSamples, (int) std::lround (c.until * sampleRate)) : numSamples,
                                                c.openIn || c.openOut ? 0.501 * smp->rate / sampleRate : 0.0 };
            }
        }
        // Les blocs passent par les bus, comme les effets : le master doit donc exister
        const bool liveOn = fxReady && (liveFx.busy() || liveFx.listening());   // PF1b : Pitch, Tape Stop, Stutter, Reverse ecoutent d'avance
        if (! liveOn)
            liveFx.rest();
        const bool twoPass = anyFx || masterFx || anySoundFx || anyMultiFx || readCount > 0
                             || anyDirect                     // E3
                             || (fxReady && (anyBus || dryTo < 1 || dryFrom < 1))   // BUS1
                             || liveOn                        // PF1
                             || (ex != nullptr && fxReady);   // V6j : l'export passe par le master
        float* masterL = twoPass ? masterBus.getWritePointer (0) : nullptr;
        float* masterR = twoPass ? masterBus.getWritePointer (1) : nullptr;
        float* postL = twoPass ? postBus.getWritePointer (0) : nullptr;
        float* postR = twoPass ? postBus.getWritePointer (1) : nullptr;
        const auto toGroupBus = [this] (int g, int i, float l, float r)
        {
            groupBus[(size_t) g].getWritePointer (0)[i] += l;
            groupBus[(size_t) g].getWritePointer (1)[i] += r;
        };
        const auto toSoundBus = [this] (int snd, int i, float l, float r)
        {
            soundBus[(size_t) snd].getWritePointer (0)[i] += l;
            soundBus[(size_t) snd].getWritePointer (1)[i] += r;
        };
        // 08/12 : volume de chaque son (son x groupe x master), sur le son produit : il glisse de
        // l'ancienne valeur a la nouvelle sur ce bloc (pas de clic), y compris pour les notes en cours
        std::array<float, 256> volFrom = soundLevel, volTo {};
        for (size_t s = 0; s < 256; ++s)
            volTo[s] = soundVolume[s].v.load (std::memory_order_relaxed);
        soundLevel = volTo;
        const float rampStep = numSamples > 0 ? 1.0f / (float) numSamples : 1.0f;
        const auto volAt = [&] (int snd, int i)
        {
            return volFrom[(size_t) snd] + (volTo[(size_t) snd] - volFrom[(size_t) snd]) * (float) (i + 1) * rampStep;
        };
        for (int i = 0; i < numSamples; ++i)
        {
            float left = 0, right = 0;
            float afterL = 0, afterR = 0;                // metronome (groupe -1) : apres les effets du master
            std::array<float, 16> group {};              // vumetres : somme par groupe
            for (int k = 0; k < pluginCount; ++k)
            {
                PluginSlot* ps = activePlugins[(size_t) k];
                if (i >= ps->buffer.getNumSamples()) continue;
                const int pg = pluginGroup[(size_t) k];
                const int psnd = pluginSound[(size_t) k];
                if (bank.isMutedSound (psnd)) continue;      // V5i : coupe, mais il continue d'avancer
                const float vol = psnd >= 0 && psnd < 256 ? volAt (psnd, i) : 1.0f;   // 08/12 : volume du son
                const float l = ps->buffer.getSample (0, i) * ps->gainL * vol;
                const float r = ps->buffer.getSample (ps->buffer.getNumChannels() > 1 ? 1 : 0, i) * ps->gainR * vol;
                if (psnd >= 0 && psnd < 256 && soundToo[(size_t) psnd] > 0 && ! fxSound[(size_t) psnd])   // E3 : copie
                    toPair (soundToo[(size_t) psnd], i, l, r);
                if (psnd >= 0 && psnd < 256 && fxSound[(size_t) psnd])
                    toSoundBus (psnd, i, l, r);      // V5g : effets de ce son
                else if (psnd >= 0 && psnd < 256 && soundTo[(size_t) psnd] > 0)   // E3 : sa sortie
                {
                    toPair (soundTo[(size_t) psnd], i, l, r);
                    group[(size_t) pg] += 0.5f * (l + r);
                }
                else if ((psnd < 0 || psnd >= 256 || soundTo[(size_t) psnd] < 0) && pg >= 0 && pg < 16 && busGroup[(size_t) pg])
                    toGroupBus (pg, i, l, r);
                else
                {
                    left += l;
                    right += r;
                    if (pg >= 0 && pg < 16)
                        group[(size_t) pg] += 0.5f * (l + r);
                }
                ps->peak = std::max (ps->peak, std::max (std::abs (l), std::abs (r)));
            }
            for (size_t k = 0; k < voices.size(); ++k)
            {
                auto& v = voices[k];
                if (v.active)
                {
                    const int vs = v.tag >= 0 && v.tag < 16 && v.pad >= 1 && v.pad <= 16
                                 ? v.tag * 16 + v.pad - 1 : -1;
                    const float s = v.render (sampleRate) * (vs >= 0 ? volAt (vs, i) : 1.0f);   // 08/12 : volume du son
                    if (vs >= 0 && bank.isMutedSound (vs))
                        continue;                        // V5i : coupe ; la lecture, elle, continue
                    if (vs >= 0 && soundToo[(size_t) vs] > 0 && ! fxSound[(size_t) vs])   // E3 : copie
                        toPair (soundToo[(size_t) vs], i, s * v.gainL, s * v.gainR);
                    if (vs >= 0 && fxSound[(size_t) vs])
                        toSoundBus (vs, i, s * v.gainL, s * v.gainR);   // V5g : effets de ce son
                    else if (vs >= 0 && soundTo[(size_t) vs] > 0)   // E3 : sa sortie
                    {
                        toPair (soundTo[(size_t) vs], i, s * v.gainL, s * v.gainR);
                        group[(size_t) v.tag] += s;
                    }
                    else if (v.tag >= 0 && v.tag < 16 && (vs < 0 || soundTo[(size_t) vs] < 0) && busGroup[(size_t) v.tag])
                        toGroupBus (v.tag, i, s * v.gainL, s * v.gainR);
                    else if (v.tag < 0 && twoPass)
                    {
                        if (clickToo > 0)
                            toPair (clickToo, i, s * v.gainL, s * v.gainR);
                        if (clickTo > 0)                 // E3 : le metronome a sa sortie
                            toPair (clickTo, i, s * v.gainL, s * v.gainR);
                        else
                        {
                            afterL += s * v.gainL;
                            afterR += s * v.gainR;
                        }
                    }
                    else
                    {
                        left += s * v.gainL;
                        right += s * v.gainR;
                        if (v.tag >= 0 && v.tag < 16)
                            group[(size_t) v.tag] += s;
                    }
                    voicePeak[k] = std::max (voicePeak[k], std::abs (s));   // vumetre du son
                }
            }
            for (size_t g = 0; g < 16; ++g)
                groupPeak[g] = std::max (groupPeak[g], std::abs (group[g]));
            if (twoPass)                                 // la suite apres les effets (plus bas)
            {
                masterL[i] = left;
                masterR[i] = right;
                postL[i] = afterL;
                postR[i] = afterR;
                continue;
            }
            left = std::tanh (left);                     // securite si beaucoup de notes s'empilent
            right = std::tanh (right);
            masterPeak = std::max (masterPeak, std::max (std::abs (left), std::abs (right)));
            for (int ch = 0; ch < numOut; ++ch)          // sorties paires = gauche, impaires = droite
                if (out[ch] != nullptr)
                    out[ch][i] = (ch < kMaxOut && playOn[ch]) ? (ch % 2 == 0 ? left : right) : 0.0f;
        }
        if (twoPass)
        {
            // V6g : chaque piste qui sonne passe par son bus (avec ou sans effets) : on y mesure
            // son vumetre, apres son volume et ses effets, avant de l'ajouter au master
            std::array<bool, kMultiTracks> useBus = fxMulti;
            if (ex != nullptr && ex->multi)              // V6j : chaque piste a son fichier, meme muette
                for (int t = 0; t < kMultiTracks; ++t)
                    if (! useBus[(size_t) t])
                    {
                        useBus[(size_t) t] = true;
                        multiBus[(size_t) t].clear (0, numSamples);
                    }
            for (int r = 0; r < readCount; ++r)
            {
                const int t = reads[(size_t) r].track;
                if (! useBus[(size_t) t])
                {
                    useBus[(size_t) t] = true;
                    multiBus[(size_t) t].clear (0, numSamples);
                }
            }
            for (int r = 0; r < readCount; ++r)          // V6b : le son des blocs du Multi
            {
                const ClipRead& c = reads[(size_t) r];
                const auto& data = c.smp->disk ? diskPart : c.smp->data;
                const double last = std::min ((double) c.smp->size() - 2, c.last);   // V6e : fin gardee
                int base = 0;                            // D1 : premiere image de `data`
                float late = 1, lateStep = 0;            // D1 : fondu si le disque est en retard
                if (c.smp->disk && ! fromDisk (*c.smp->disk, c.track, c.smp->disk->fades[(size_t) c.track], diskPart, c.pos, c.step, c.first, last, numSamples, base, late, lateStep))
                    continue;
                const float* d0 = data.getReadPointer (0);
                const float* d1 = data.getReadPointer (data.getNumChannels() > 1 ? 1 : 0);
                float* dl = multiBus[(size_t) c.track].getWritePointer (0);   // V6g : toujours le bus de la piste
                float* dr = multiBus[(size_t) c.track].getWritePointer (1);
                const int end = c.smp->size() - 2;       // MA2 : le dernier echantillon du fichier (apres, une image de silence)
                double next = c.pos + c.step * c.from;   // avant le point d'entree tant que le bloc n'a pas commence
                for (int i = c.from; i < c.until; ++i)
                {
                    const double at = next;
                    next += c.step;
                    if (at < c.first - c.slack || at > last + c.slack) continue;
                    const double pos = std::clamp (at, c.first, std::max (c.first, last));
                    const int whole = (int) pos, i0 = whole - base;
                    const float f = (float) (pos - whole);
                    float g = c.gain * (late + lateStep * (float) (i + 1));
                    // V6f : fondus a puissance constante (pas de creux au milieu d'un fondu enchaine)
                    const double fromStart = pos - c.first, toEnd = c.last - pos;
                    if (fromStart < c.fadeIn)
                        g *= (float) std::sin (juce::MathConstants<double>::halfPi * fromStart / c.fadeIn);
                    if (toEnd < c.fadeOut)
                        g *= (float) std::sin (juce::MathConstants<double>::halfPi * std::max (0.0, toEnd) / c.fadeOut);
                    if (c.rampStep != 0.0f)              // T2 : saut : l'ancien passage s'eteint, le nouveau monte
                        g *= std::clamp (c.ramp + c.rampStep * (float) i, 0.0f, 1.0f);
                    const int i1 = whole < end ? i0 + 1 : i0;
                    dl[i] += (d0[i0] + (d0[i1] - d0[i0]) * f) * g;
                    dr[i] += (d1[i0] + (d1[i1] - d1[i0]) * f) * g;
                }
            }
            // BUS1 : la copie vers les bus, le niveau glisse sur ce bloc (pas de clic)
            const auto toBuses = [&] (const std::array<float, kBuses>& from, const std::array<float, kBuses>& to, int i, float l, float r)
            {
                for (size_t b = 0; b < (size_t) kBuses; ++b)
                    if (const float a = from[b], z = to[b]; a > 0 || z > 0)
                    {
                        const float k = a + (z - a) * (float) (i + 1) * rampStep;
                        fxBus[b].getWritePointer (0)[i] += l * k;
                        fxBus[b].getWritePointer (1)[i] += r * k;
                    }
            };
            // SC1 : une copie des sons qui declenchent, avant tous les effets. Un pad muet (ou coupe par un solo) n'y est pas
            for (int k = 0; k < keyCount; ++k)
            {
                auto& bus = keyBus[(size_t) k];
                bus.clear (0, numSamples);
                eachKeyPad (keys[(size_t) k], [&] (int s)
                {
                    if (keySound[(size_t) s])
                        for (int c = 0; c < 2; ++c)
                            juce::FloatVectorOperations::add (bus.getWritePointer (c), soundBus[(size_t) s].getReadPointer (c), numSamples);
                });
                rack.keySounds[(size_t) k] = { keys[(size_t) k], bus.getReadPointer (0), bus.getReadPointer (1) };
            }
            rack.keyCount = keyCount;
            int runs = 0;                                // P3c : les effets de tous les sons, en meme temps
            for (int i = 0; i < 256; ++i)
                if (chainSound[(size_t) i])
                    fxRuns[(size_t) runs++] = { PluginRack::soundChain (i), soundBus[(size_t) i].getWritePointer (0), soundBus[(size_t) i].getWritePointer (1) };
            rack.processChains (fxRuns.data(), runs, numSamples);
            for (int i = 0; i < 256; ++i)                // V5g : apres les effets de chaque son
            {
                if (! fxSound[(size_t) i]) continue;
                float* sl = soundBus[(size_t) i].getWritePointer (0);
                float* sr = soundBus[(size_t) i].getWritePointer (1);
                const int g = i / 16;
                float peak = 0;
                for (int n = 0; n < numSamples; ++n)
                {
                    if (! std::isfinite (sl[n])) sl[n] = 0;   // un effet qui deraille ne casse pas tout
                    if (! std::isfinite (sr[n])) sr[n] = 0;
                    peak = std::max (peak, std::max (std::abs (sl[n]), std::abs (sr[n])));
                    if (sendSound[(size_t) i])           // BUS2
                        toBuses (soundSendNow[(size_t) i], soundSendTo[(size_t) i], n, sl[n], sr[n]);
                    if (soundToo[(size_t) i] > 0)        // E3 : copie, puis son chemin
                        toPair (soundToo[(size_t) i], n, sl[n], sr[n]);
                    if (const int to = soundTo[(size_t) i]; to > 0)   // E3
                    {
                        toPair (to, n, sl[n], sr[n]);
                        groupPeak[(size_t) g] = std::max (groupPeak[(size_t) g], std::abs (0.5f * (sl[n] + sr[n])));
                    }
                    else if (to < 0 && busGroup[(size_t) g])
                    {
                        groupBus[(size_t) g].getWritePointer (0)[n] += sl[n];
                        groupBus[(size_t) g].getWritePointer (1)[n] += sr[n];
                    }
                    else
                    {
                        masterL[n] += sl[n];
                        masterR[n] += sr[n];
                        groupPeak[(size_t) g] = std::max (groupPeak[(size_t) g], std::abs (0.5f * (sl[n] + sr[n])));
                    }
                }
                soundSendNow[(size_t) i] = soundSendTo[(size_t) i];
                if (peak > 0)                            // vumetre du son : apres ses effets
                    raiseMeter (soundMeters[(size_t) i], peak);
            }
            runs = 0;                                    // P3c : puis ceux des groupes et des pistes du Multi, ensemble
            for (int g = 0; g < 16; ++g)
                if (fxGroup[(size_t) g])
                    fxRuns[(size_t) runs++] = { g, groupBus[(size_t) g].getWritePointer (0), groupBus[(size_t) g].getWritePointer (1) };
            for (int t = 0; t < kMultiTracks; ++t)
                if (fxMulti[(size_t) t])
                    fxRuns[(size_t) runs++] = { PluginRack::multiChain (t), multiBus[(size_t) t].getWritePointer (0), multiBus[(size_t) t].getWritePointer (1) };
            rack.processChains (fxRuns.data(), runs, numSamples);
            for (int g = 0; g < 16; ++g)                 // chaque groupe, apres ses effets, vers le master
            {
                if (! busGroup[(size_t) g]) continue;
                float* gl = groupBus[(size_t) g].getWritePointer (0);
                float* gr = groupBus[(size_t) g].getWritePointer (1);
                for (int i = 0; i < numSamples; ++i)
                {
                    if (! std::isfinite (gl[i])) gl[i] = 0;   // un effet qui deraille ne casse pas tout
                    if (! std::isfinite (gr[i])) gr[i] = 0;
                    toBuses (sendFrom[(size_t) g], sendTo[(size_t) g], i, gl[i], gr[i]);   // BUS1
                    if (groupToo[(size_t) g] > 0)        // E3
                        toPair (groupToo[(size_t) g], i, gl[i], gr[i]);
                    if (groupTo[(size_t) g] > 0)
                        toPair (groupTo[(size_t) g], i, gl[i], gr[i]);
                    else
                    {
                        masterL[i] += gl[i];
                        masterR[i] += gr[i];
                    }
                    groupPeak[(size_t) g] = std::max (groupPeak[(size_t) g], std::max (std::abs (gl[i]), std::abs (gr[i])));
                }
                if (ex != nullptr && ex->groups)         // V6j : le groupe, apres ses effets
                    writeStem (ex, 1 + g, gl, gr, numSamples);
            }
            bool anyTrack = false;                       // AV1 : la somme des pistes, pour la voie AUDIO du Mixer
            float* sumL = tracksSum.getWritePointer (0);
            float* sumR = tracksSum.getWritePointer (1);
            for (int t = 0; t < kMultiTracks; ++t)       // V6b : chaque piste du Multi, apres ses effets
            {
                if (! useBus[(size_t) t]) continue;
                if (! std::exchange (anyTrack, true))
                    tracksSum.clear (0, numSamples);
                float* ml = multiBus[(size_t) t].getWritePointer (0);
                float* mr = multiBus[(size_t) t].getWritePointer (1);
                // lot 3 (08/12) : pan de la piste, apres ses effets (comme une table de mixage) ; il glisse
                // de l'ancienne valeur a la nouvelle sur ce bloc (pas de clic)
                const float panFrom = trackPanNow[(size_t) t], panTo = trackPan[(size_t) t].load();
                trackPanNow[(size_t) t] = panTo;
                float peak = 0;
                for (int i = 0; i < numSamples; ++i)
                {
                    if (! std::isfinite (ml[i])) ml[i] = 0;   // un effet qui deraille ne casse pas tout
                    if (! std::isfinite (mr[i])) mr[i] = 0;
                    const float p = panFrom + (panTo - panFrom) * (float) (i + 1) / (float) numSamples;
                    ml[i] *= std::min (1.0f, 2.0f * (1.0f - p));   // meme loi que le pan des sons
                    mr[i] *= std::min (1.0f, 2.0f * p);
                    toBuses (trackFrom[(size_t) t], trackTo[(size_t) t], i, ml[i], mr[i]);   // BUS2
                    if (multiToo[(size_t) t] > 0)        // E3
                        toPair (multiToo[(size_t) t], i, ml[i], mr[i]);
                    if (multiTo[(size_t) t] > 0)
                        toPair (multiTo[(size_t) t], i, ml[i], mr[i]);
                    else
                    {
                        masterL[i] += ml[i];
                        masterR[i] += mr[i];
                    }
                    peak = std::max (peak, std::max (std::abs (ml[i]), std::abs (mr[i])));
                    sumL[i] += ml[i];
                    sumR[i] += mr[i];
                }
                raiseMeter (multiMeters[(size_t) t], peak);   // V6g : vumetre de la piste
                if (ex != nullptr && ex->multi)          // V6j : la piste, apres son volume et ses effets
                    writeStem (ex, 17 + t, ml, mr, numSamples);
            }
            if (anyTrack)                                // AV1
                raiseMeter (tracksMeter, tracksSum.getMagnitude (0, numSamples));
            if (dryFrom < 1 || dryTo < 1)                // BUS1 : un bus en solo : le reste se tait (en fondu sur ce bloc)
                for (int i = 0; i < numSamples; ++i)
                {
                    const float k = dryFrom + (dryTo - dryFrom) * (float) (i + 1) * rampStep;
                    masterL[i] *= k;
                    masterR[i] *= k;
                }
            runs = 0;
            for (int b = 0; b < kBuses; ++b)             // BUS1 : les effets des bus, en meme temps
                if (busLive[(size_t) b])
                    fxRuns[(size_t) runs++] = { PluginRack::busChain (b), fxBus[(size_t) b].getWritePointer (0), fxBus[(size_t) b].getWritePointer (1) };
            rack.processChains (fxRuns.data(), runs, numSamples);
            for (int b = 0; b < kBuses; ++b)
            {
                const bool heard = ! busMute[(size_t) b].load() && (! anyBusSolo || busSolo[(size_t) b].load());
                const float to = heard ? busGain[(size_t) b].load() : 0.0f, from = std::exchange (busGainNow[(size_t) b], to);
                const float panTo = busPan[(size_t) b].load(), panFrom = std::exchange (busPanNow[(size_t) b], panTo);
                if (! busLive[(size_t) b]) continue;
                float* bl = fxBus[(size_t) b].getWritePointer (0);
                float* br = fxBus[(size_t) b].getWritePointer (1);
                float peak = 0;
                for (int i = 0; i < numSamples; ++i)
                {
                    if (! std::isfinite (bl[i])) bl[i] = 0;   // un effet qui deraille ne casse pas tout
                    if (! std::isfinite (br[i])) br[i] = 0;
                    const float x = (float) (i + 1) * rampStep, k = from + (to - from) * x, p = panFrom + (panTo - panFrom) * x;
                    bl[i] *= k * std::min (1.0f, 2.0f * (1.0f - p));   // meme loi que le pan des sons
                    br[i] *= k * std::min (1.0f, 2.0f * p);
                    if (busToo[(size_t) b] > 0)
                        toPair (busToo[(size_t) b], i, bl[i], br[i]);
                    if (busTo[(size_t) b] > 0)
                        toPair (busTo[(size_t) b], i, bl[i], br[i]);
                    else
                    {
                        masterL[i] += bl[i];
                        masterR[i] += br[i];
                    }
                    peak = std::max (peak, std::max (std::abs (bl[i]), std::abs (br[i])));
                }
                raiseMeter (busMeters[(size_t) b], peak);
                if (ex != nullptr && ex->buses)          // BUS2 : le bus, apres ses effets, son volume et son pan
                    writeStem (ex, kBusStem + b, bl, br, numSamples);
            }
            // PF1 (choix 3a) : Live FX, a la fin du master, mais avant un Maximizer qui le finit
            liveBetween.at = liveOn && masterFx ? rack.limiterPlace() : -1;
            if (masterFx)
                rack.processChain (PluginRack::kMasterChain, masterL, masterR, numSamples, liveBetween.at >= 0 ? &liveBetween : nullptr);
            if (liveOn && liveBetween.at < 0)
                liveBetween.run (masterL, masterR, numSamples);
            float* xl = exportMix.getWritePointer (0);   // V6j
            float* xr = exportMix.getWritePointer (1);
            const bool rawMix = ex != nullptr && ex->normalize;   // NOR1 (choix 1a)
            const float limitedTo = masterFx && rack.masterIsLimited() ? 1.0f : 0.0f, limitedStep = (float) (1.0 / (0.01 * std::max (8000.0, sampleRate)));
            float rawPeak = 0;
            for (int i = 0; i < numSamples; ++i)
            {
                const float ml = std::isfinite (masterL[i]) ? masterL[i] : 0.0f;
                const float mr = std::isfinite (masterR[i]) ? masterR[i] : 0.0f;
                limitedNow = limitedTo > limitedNow ? std::min (1.0f, limitedNow + limitedStep) : std::max (limitedTo, limitedNow - limitedStep);
                if (ex != nullptr)                       // V6j : la sortie, sans le metronome
                {
                    xl[i] = rawMix ? ml : lastRound (ml);
                    xr[i] = rawMix ? mr : lastRound (mr);
                    if (i >= ex->from && i < ex->from + ex->count)   // MA2
                        rawPeak = std::max (rawPeak, std::max (std::abs (ml), std::abs (mr)));
                }
                const float left = lastRound (ml + postL[i]);
                const float right = lastRound (mr + postR[i]);
                masterPeak = std::max (masterPeak, std::max (std::abs (left), std::abs (right)));
                for (int ch = 0; ch < numOut; ++ch)
                    if (out[ch] != nullptr)
                        out[ch][i] = (ch < kMaxOut && playOn[ch]) ? (ch % 2 == 0 ? left : right) : 0.0f;
                for (int p = 1; anyDirect && p < kPairs; ++p)   // E3 : les autres paires (le casque de la Maschine+ a deja le mix)
                    if (direct[(size_t) p])
                        for (int side = 0; side < 2; ++side)
                            if (const int ch = 2 * p + side; out[ch] != nullptr)
                            {
                                const float d = directBus[(size_t) p].getSample (side, i);
                                const float mix = ch < kMaxOut && playOn[ch] ? (side == 0 ? ml + postL[i] : mr + postR[i]) : 0.0f;
                                out[ch][i] = lastRound (mix + (std::isfinite (d) ? d : 0.0f));
                            }
            }
            if (ex != nullptr)
                raiseMeter (ex->rawPeak, rawPeak);
        }
        if (const float to = allMute.load() ? 0.0f : 1.0f; to < 1 || allGain < 1)   // Mute general
        {
            const float step = (float) (1.0 / (0.01 * std::max (8000.0, sampleRate)));
            float gain = allGain;
            for (int i = 0; i < numSamples; ++i)
            {
                gain = to > gain ? std::min (to, gain + step) : std::max (to, gain - step);
                for (int ch = 0; ch < numOut; ++ch)
                    if (out[ch] != nullptr)
                        out[ch][i] *= gain;
            }
            masterPeak *= std::max (allGain, gain);
            allGain = gain;
        }
        if (ex != nullptr)                               // V6j : le mix (silence si le bloc est trop grand)
        {
            if (twoPass)
                writeStem (ex, 0, exportMix.getReadPointer (0), exportMix.getReadPointer (1), numSamples);
            else
            {
                ex->dropped.fetch_add (1);
                const int n = std::min (numSamples, exportSilence.getNumSamples());
                writeStem (ex, 0, exportSilence.getReadPointer (0), exportSilence.getReadPointer (1), n);
            }
            ex->frames.fetch_add (ex->count);
        }
        callbacks.fetch_add (1, std::memory_order_release);
        for (size_t k = 0; k < voices.size(); ++k)      // V5f : le fichier est arrive a sa fin
            if (watchAudio[k] >= 0 && ! voices[k].active)
                audioEnded[(size_t) watchAudio[k]].store (true);
        // Crete du bloc : gardee jusqu'a ce que le fil principal l'envoie a l'interface
        for (size_t g = 0; g < 16; ++g)
            raiseMeter (meters[g], groupPeak[g]);
        raiseMeter (meters[16], masterPeak);
        for (int k = 0; k < pluginCount; ++k)
            if (const int slot = rack.slotOf (activePlugins[(size_t) k]); slot >= 0 && activePlugins[(size_t) k]->peak > 0
                && ! (slot < 256 && fxSound[(size_t) slot]))   // SC1a : avec effets, le vumetre vient du bus (il montrait le niveau d'avant)
                raiseMeter (soundMeters[(size_t) slot], activePlugins[(size_t) k]->peak);
        for (size_t k = 0; k < voices.size(); ++k)       // sons : groupe x 16 + pad - 1
            if (voicePeak[k] > 0 && voices[k].tag >= 0 && voices[k].tag < 16 && voices[k].pad >= 1 && voices[k].pad <= 16)
            {
                const int vs = voices[k].tag * 16 + voices[k].pad - 1;
                if (! fxSound[(size_t) vs])             // avec effets : le vumetre vient du bus
                    raiseMeter (soundMeters[(size_t) vs], voicePeak[k]);
            }
    }
    // V5f : sons en Audio SP arrives au bout (lus et remis a zero par le fil principal)
    std::array<std::atomic<bool>, 256> audioEnded {};

    // Vumetres des sons (vue Sounds) : 16 groupes x 16 sons
    std::array<std::atomic<float>, 256> soundMeters {};
    std::atomic<float> tracksMeter { 0 };            // AV1 : toutes les pistes ensemble
    std::array<std::atomic<float>, kMultiTracks> multiMeters {};   // V6g : pistes du Multi

    // Vumetres : groupes A-H, A2-H2 puis master. Lus (et remis a zero) par le fil principal.
    std::array<std::atomic<float>, 17> meters {};
    static void raiseMeter (std::atomic<float>& m, float v)
    {
        float old = m.load (std::memory_order_relaxed);
        while (v > old && ! m.compare_exchange_weak (old, v, std::memory_order_relaxed)) {}
    }

    double sampleRate = 48000;
    int bufferSize = 0, outputLatency = 0;
    static constexpr int kMaxOut = 32;
    bool playOn[kMaxOut] = { true, true };       // sorties qui recoivent le son
    std::atomic<int> hits { 0 }, lastPad { 0 }, lastVelocity { 0 };
    std::atomic<double> lastWaitMs { 0 };
    // Une voix lit-elle encore ce sample ? (avant de liberer un ancien instrument)
    bool uses (const Sample* smp) const
    {
        for (const auto& v : voices)
            if (v.active && v.sample == smp) return true;
        return false;
    }

private:
    EventQueue& queue;
    const SampleBank& bank;
    PluginRack& rack;                                // sons plugins (VST3 / AU)
    std::array<PluginSlot*, 256> activePlugins {};
    std::array<PluginRack::ChainRun, PluginRack::kFxChains> fxRuns {};   // P3c
    // 08/12 : volume de chaque son (16 groupes x 16 sons ; 1 = tel quel), recu de l'appli / du pilote
    struct Volume { std::atomic<float> v { 1.0f }; };
    std::array<Volume, 256> soundVolume;
    std::array<float, 256> soundLevel = [] { std::array<float, 256> a {}; a.fill (1.0f); return a; }();   // valeur en cours
    std::array<juce::AudioBuffer<float>, 16> groupBus;   // effets : un bus stereo par groupe
    std::array<juce::AudioBuffer<float>, 256> soundBus;  // V5g : un bus par son qui a des effets
    juce::AudioBuffer<float> tracksSum;              // AV1 : toutes les pistes ensemble (vumetre)
    std::array<juce::AudioBuffer<float>, kMultiTracks> multiBus;   // V6b : un bus par piste du Multi
    std::mutex cueLock;                                  // D1 (jamais pris par le fil audio)
    std::vector<double> cues { 0.0 };
    std::array<juce::AudioBuffer<float>, kVoices> voicePart;  // D2 : pareil pour les pads, un par voix
    juce::AudioBuffer<float> diskPart;                   // le passage du fichier pour ce bloc de calcul
    const ClipBank* clipBank = nullptr;                  // blocs charges (pose au demarrage)
    ClipTimeline timeline;                               // T2 : ou en sont les blocs du Multi
    std::array<std::atomic<bool>, kMultiTracks> trackMute {}, trackSolo {};
    std::array<std::atomic<float>, kMultiTracks> trackGain {};
    std::array<std::atomic<float>, kMultiTracks> trackPan {};   // lot 3 : 0,5 = centre (pose dans le constructeur)
    std::array<float, kMultiTracks> trackPanNow = [] { std::array<float, kMultiTracks> a {}; a.fill (0.5f); return a; }();
    std::mutex soundBusLock;                             // BUS2 : prepares par le fil principal (effets) ou celui des messages (envois)
    std::array<std::atomic<bool>, 256> soundBusReady {};
    struct Pair { std::atomic<int> v { -1 }; };
    std::array<Pair, 256> soundOut;                      // E3 : sortie de chaque son (-1 : celle de son groupe)
    std::array<std::atomic<int>, 16> groupOut {};
    std::array<std::atomic<int>, kMultiTracks> multiOut {};
    std::atomic<int> clickOut { 0 };
    // BUS1 : ce que l'appli demande ; puis (...Now) ou en est le fil audio : tout glisse d'un bloc a l'autre
    using SendLevels = std::array<std::atomic<float>, kBuses>;
    static bool sends (const SendLevels& s) { return std::any_of (s.begin(), s.end(), [] (const auto& v) { return v.load() > 0; }); }
    std::array<SendLevels, 16> groupSend {};
    std::array<SendLevels, 256> soundSend {};            // BUS2
    std::array<SendLevels, kMultiTracks> trackSend {};
    std::array<std::array<float, kBuses>, 256> soundSendNow {}, soundSendTo {};
    std::array<std::array<float, kBuses>, kMultiTracks> trackSendNow {};
    std::array<std::atomic<bool>, kBuses> busMute {}, busSolo {};
    std::array<std::atomic<float>, kBuses> busGain { 1.0f, 1.0f, 1.0f, 1.0f }, busPan { 0.5f, 0.5f, 0.5f, 0.5f };
    std::array<std::atomic<int>, kBuses> busOut {};
    std::array<std::array<float, kBuses>, 16> sendNow {};
    std::array<float, kBuses> busGainNow { 1.0f, 1.0f, 1.0f, 1.0f }, busPanNow { 0.5f, 0.5f, 0.5f, 0.5f };
    float dryNow = 1.0f;
    std::atomic<bool> allMute { false };                 // Mute general ; allGain : ou en est le fondu
    float allGain = 1.0f;
    // Fin du son : un arrondi (tanh) si trop de notes s'empilent. FX3 (choix 1a) : avec un Fuzzy Maximizer allume en dernier
    // sur le master, le son passe tel quel jusqu'a 0 dB ; limitedNow : fondu de 10 ms entre les deux
    float limitedNow = 0;
    float lastRound (float x) const
    {
        const float usual = std::tanh (x);
        return limitedNow <= 0 ? usual : usual + (std::clamp (x, -1.0f, 1.0f) - usual) * limitedNow;
    }
    std::array<juce::AudioBuffer<float>, kBuses> fxBus;
    std::array<juce::AudioBuffer<float>, kPairs> directBus;   // une paire de sorties (la 1re, le Main, ne sert pas)
public:
    fzfx::live::Master liveFx;                           // PF1 : effets de jeu, a la fin du master
private:
    PluginRack::Between liveBetween;
    std::array<juce::AudioBuffer<float>, PluginRack::kKeySounds> keyBus;   // SC1 : les sons qui declenchent un Compressor
    juce::AudioBuffer<float> masterBus, postBus;          // master (avant / apres ses effets : metronome)
    juce::AudioBuffer<float> exportMix, exportSilence;    // V6j : sortie a ecrire ; piste muette
    // D1, fil audio : met dans `part` les images de ce bloc de calcul. Faux : rien a jouer (pas commence, ou le disque est en retard).
    // Si le bloc suivant n'est pas encore la, celui-ci s'eteint en fondu ; quand il revient, il remonte.
    bool fromDisk (DiskFile& f, int track, DiskFile::Fade& fade, juce::AudioBuffer<float>& part, double pos, double step, double first, double last, int numSamples, int& base, float& gain, float& gainStep)
    {
        const int a = (int) std::max (0.0, std::max (pos, first)), b = (int) std::min (pos + step * (numSamples - 1), last) + 2, n = b - a;
        if (n <= 0 || pos > last || pos + step * numSamples < first) return false;
        const auto now = callbacks.load (std::memory_order_relaxed) + 1;
        f.reading (track, a, (float) (step * sampleRate / f.rate));
        const bool here = n <= part.getNumSamples() && f.copy (a, n, part.getWritePointer (0), part.getWritePointer (1));
        const float to = here && f.ready (b, std::min (b + n, (int) last + 2)) ? 1.0f : 0.0f;
        if (fade.block != now)                       // (deux passages du meme fichier au meme moment : le meme depart)
        {
            fade.from = fade.block + 1 == now ? fade.gain : here ? 1.0f : 0.0f;   // il commence : son attaque est gardee
            fade.block = now;
        }
        fade.gain = here ? to : 0.0f;
        if (! here)
        {
            f.lateUs.fetch_add ((int) (1.0e6 * numSamples / sampleRate), std::memory_order_relaxed);
            return false;
        }
        base = a;
        gain = fade.from;
        gainStep = (to - fade.from) / (float) numSamples;
        return true;
    }
    void writeStem (ExportSet* ex, int k, const float* l, const float* r, int n)
    {
        auto& w = ex->writers[(size_t) k];
        if (! w) return;
        l += ex->from;                                   // MA2
        r += ex->from;
        n = std::min (n - ex->from, ex->count);
        if (n <= 0) return;
        const float* ch[2] { l, r };
        if (! w->write (ch, n))
            ex->dropped.fetch_add (1);
        float p = 0;
        for (int i = 0; i < n; ++i)
            p = std::max (p, std::max (std::abs (l[i]), std::abs (r[i])));
        raiseMeter (ex->peak[(size_t) k], p);
    }
    int busCapacity = 0;
    // Un pad rejoue (meme note) fait s'eteindre son son precedent en 10 ms (fondu),
    // comme sur une Maschine. 96 voix (48 avant le 28/12 : la polyphonie d'un son part maintenant de 16) laissent la place
    // a ces fondus et a plusieurs sons longs ; au-dela, la plus ancienne est prise, sans fondu
    std::array<Voice, kVoices> voices {};

    void trigger (const PadEvent& e)
    {
        // Polyphonie du son (pad + groupe) : au-dela de `poly` notes, les plus anciennes
        // s'eteignent (10 ms, sans clic). poly = 1 : mono, la note d'avant s'arrete.
        const int poly = juce::jlimit (1, 16, e.poly);
        for (;;)
        {
            int count = 0;
            Voice* oldest = nullptr;
            for (auto& v : voices)
                if (v.active && v.pad == e.pad && v.tag == e.tag && v.fadeStep <= 0)
                {
                    ++count;
                    if (oldest == nullptr || v.time > oldest->time) oldest = &v;
                }
            if (count < poly || oldest == nullptr)
                break;
            oldest->release (sampleRate);
        }
        Voice* chosen = nullptr;
        for (auto& v : voices)
            if (! v.active) { chosen = &v; break; }
        if (chosen == nullptr)                       // toutes occupees : la plus ancienne
            for (auto& v : voices)
                if (chosen == nullptr || v.time > chosen->time) chosen = &v;
        if (const ZoneSet* set = bank.zones (e.tag, e.pad))   // instrument : la zone de cette note
        {
            const int note = e.note >= 0 ? e.note : defaultNote (e.pad);
            const Zone* pick = nullptr;
            int rrLen = 1, count = 0;
            for (const auto& z : set->zones)
                if (z.lokey <= note && note <= z.hikey && z.lovel <= e.velocity && e.velocity <= z.hivel)
                {
                    rrLen = std::max (rrLen, z.rrLen);
                    ++count;
                }
            const int want = rrLen > 1 && count > 0 ? bank.nextRoundRobin (e.tag, e.pad) % rrLen + 1 : 1;
            for (const auto& z : set->zones)
                if (z.lokey <= note && note <= z.hikey && z.lovel <= e.velocity && e.velocity <= z.hivel)
                    if (pick == nullptr || (z.rrPos == want && pick->rrPos != want))
                        pick = &z;
            if (pick == nullptr)                          // aucune zone pour cette vitesse : la plus proche
                for (const auto& z : set->zones)
                    if (z.lokey <= note && note <= z.hikey)
                        if (pick == nullptr || std::abs ((z.lovel + z.hivel) / 2 - e.velocity) < std::abs ((pick->lovel + pick->hivel) / 2 - e.velocity))
                            pick = &z;
            if (pick == nullptr)
            {
                chosen->active = false;                   // pas de sample sur cette note : silence
                return;
            }
            chosen->start (e, pick->sample, sampleRate, pick->loop, bank.isAudio (e.tag, e.pad));
            return;
        }
        LoopInfo loop = bank.loop (e.tag, e.pad);
        if (bank.reversed (e.tag, e.pad))                 // a l'envers : la boucle aussi
            loop = { loop.on, 1.0f - loop.end, 1.0f - loop.start };
        chosen->start (e, bank.play (e.tag, e.pad), sampleRate, loop, bank.isAudio (e.tag, e.pad));
    }
};

// ----------------------------------------------------------------------------
// Lecture des pads (rapport HID 0x02 : triplets id, statut+poids fort, poids faible).
int padNumberForId (int id) { return (3 - id / 4) * 4 + id % 4 + 1; }

int velocityFromRaw (int raw)
{
    const double x = std::min (raw, 4095) / 4095.0;
    return juce::jlimit (1, 127, (int) std::lround (127.0 * std::pow (x, kVelocityExponent)));
}

hid_device* openMaschine()
{
    hid_device* dev = nullptr;
    hid_device_info* list = hid_enumerate (kVid, 0);
    for (auto* d = list; d != nullptr && dev == nullptr; d = d->next)
        if ((d->product_id == kPidMk3 || d->product_id == kPidPlus)
            && (d->interface_number == kHidInterface || d->interface_number == -1))
            dev = hid_open_path (d->path);
    hid_free_enumeration (list);
    return dev;
}

void readPads (hid_device* dev, EventQueue& queue)
{
    std::array<bool, 17> down {};
    unsigned char buf[64];
    while (gRunning.load())
    {
        const int n = hid_read_timeout (dev, buf, sizeof (buf), 100);
        if (n <= 0 || buf[0] != 0x02) continue;
        const auto ticks = juce::Time::getHighResolutionTicks();
        for (int pos = 1; pos + 2 < n; pos += 3)
        {
            const int id = buf[pos], hi = buf[pos + 1], lo = buf[pos + 2];
            if (id >= 16 || (id == 0 && hi == 0 && lo == 0)) continue;
            const int status = hi >> 4, raw = ((hi & 0x0f) << 8) | lo;
            const int pad = padNumberForId (id);
            if ((status == 0 || status == 1) && raw > 0 && ! down[(size_t) pad])
            {
                down[(size_t) pad] = true;
                queue.push ({ pad, velocityFromRaw (raw), -1, ticks });
            }
            else if (status == 2 || status == 3)
                down[(size_t) pad] = false;
        }
    }
}
// ----------------------------------------------------------------------------
// Reglages demandes par l'interface : appliques par le fil principal (ouverture de peripheriques)
struct AudioRequest { juce::String output, input; int sampleRate = 0, buffer = 0; };
struct MidiRequest { juce::String input, output; int clock = 0; bool transport = false, thru = false, noEcho = false; };

// --- Blocs audio de l'onglet Multi (V6a) ------------------------------------------------

struct SampleRequest { int tag = 0, pad = 1, root = 60; juce::String path; double maxSeconds = 30.0; };
struct LoopRequest { int tag = 0, pad = 1; LoopInfo loop; };
struct ReverseRequest { int tag = 0, pad = 1; bool on = false; };
struct AudioRequestMode { int tag = 0, pad = 1; bool on = false; };   // V5f : mode Audio / Audio SP
struct MuteRequest { int tag = 0, pad = 1; bool on = false; };        // V5i : son coupe (Mute / Solo)
struct ClipRequest { int slot = 0; juce::String path; };              // V6a : bloc de l'onglet Multi

struct ExportAsk { int bits = 24; std::vector<juce::String> paths; bool normalize = false, turn = false; };   // V6j, NOR1, MA2 : un export demande

struct Requests
{
    std::mutex lock;
    std::optional<AudioRequest> audio;
    std::optional<MidiRequest> midi;
    std::vector<SampleRequest> samples;
    std::vector<LoopRequest> loops;
    std::vector<ReverseRequest> reverses;
    std::vector<AudioRequestMode> audioModes;            // V5f
    std::vector<MuteRequest> mutes;                      // V5i
    std::vector<std::pair<int, int>> waves;              // S2b : onde detaillee demandee (emplacement, premiere crête)
    std::optional<std::pair<bool, int>> disk;            // D1 : longs fichiers depuis le disque, seuil en Mo
    struct Convert { int id = 0; juce::String from, to; int bits = 24; juce::String comment; };   // D3 (id 0 : arreter)
    std::optional<Convert> convert;
    std::optional<SoundRenderer::Ask> render;            // ED1 (id 0 : arreter)
    std::vector<ClipRequest> clipLoads;                  // V6a : charger un bloc ("" = liberer)
    std::vector<std::pair<int, int>> peaks;              // forme d'onde demandee (groupe, son)
    std::vector<std::pair<int, int>> pluginEdits;        // fenetre du plugin (groupe, son)
    std::vector<SampleRequest> pluginSaves;              // etat du plugin -> fichier .fzplugin
    // V6z : parametres des plugins : kind (0 instrument, 1 effet), a, b, puis premier / nombre (get) ou index (set)
    std::vector<std::array<int, 5>> paramGets;
    struct ParamSet { int kind = 0, a = 0, b = 0, index = 0; float value = 0; };
    std::vector<ParamSet> paramSets;
    // Effets en insert (V5b) : chaine (0-15 groupes, 16 master) dans tag, effet (0-3) dans pad
    std::vector<SampleRequest> fxSets, fxSaves;          // charger ("" = retirer) / enregistrer
    std::vector<std::pair<int, int>> fxEdits;            // fenetre de l'effet
    std::vector<std::array<int, 3>> fxBypass;            // chaine, effet, 1 = bypass
    std::vector<std::array<int, 4>> pluginSyncs;         // P2 : kind (0 instrument, 1 effet), a, b, 1 = Sync allume
    std::vector<std::array<int, 3>> crashTests;          // P3d : kind, a, b
    std::optional<std::pair<int, juce::StringArray>> windowRules;   // W1 : fenetres gardees (nombre), plugins sauf
    std::optional<bool> keysInOthers;                // FX1a
    std::map<int, juce::StringArray> keyNames;       // SC1 : groupe -> son nom, puis ceux de ses 16 pads
    bool askWindows = false;                             // W1 : combien, et la memoire
    std::vector<std::pair<std::array<int, 3>, juce::String>> pluginCopies;   // P3e : kind, a, b, fichier
    std::vector<std::pair<int, int>> fxChainOff;         // V5d : chaine, 1 = toute la chaine coupee
    std::vector<std::array<int, 3>> fxMoves;             // V5d : chaine, place de depart, place d'arrivee
    // V6j : export WAV : bits (16, 24, 32 = flottant) et un chemin par fichier ("" = pas de fichier)
    std::optional<ExportAsk> exportStart;
    int exportStop = 0;                                  // 1 = fin normale, 2 = annule (fichiers effaces)
};

// ----------------------------------------------------------------------------
// Mode --osc : les notes arrivent de mk3_live.py (message /fuzzy/proto/hit son velocite note).
// Le rappel "temps reel" les transmet tout de suite au moteur, sans attendre l'interface.
class OscInput : private juce::OSCReceiver::Listener<juce::OSCReceiver::RealtimeCallback>
{
public:
    OscInput (EventQueue& q, Requests& r, MidiBridge& m, Engine& e)
        : queue (q), requests (r), midi (m), engine (e) {}
    bool start (int port)
    {
        if (! receiver.connect (port)) return false;
        receiver.addListener (this);
        return true;
    }
private:
    void oscMessageReceived (const juce::OSCMessage& m) override
    {
        const auto address = m.getAddressPattern().toString();
        if (address == "/fuzzy/proto/panic")          // Shift + MUTE : tout couper
        {
            queue.push ({ kPanic, 0, -1, juce::Time::getHighResolutionTicks() });
            return;
        }
        const auto str = [&m] (int i) { return i < m.size() && m[i].isString() ? m[i].getString() : juce::String(); };
        const auto num = [&m] (int i) { return i < m.size() && m[i].isInt32() ? m[i].getInt32() : 0; };
        if (address == "/fuzzy/proto/audio/set")
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.audio = AudioRequest { str (0), str (1), num (2), num (3) };
            return;
        }
        if (address == "/fuzzy/proto/midi/set")
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.midi = MidiRequest { str (0), str (1), num (2), num (3) != 0, num (4) != 0, m.size() > 5 && num (5) != 0 };
            return;
        }
        if (address == "/fuzzy/proto/sample/loop")    // groupe, son, boucle (0/1), debut, fin (0-1)
        {
            const auto flt = [&m] (int i, float d) { return i < m.size() && m[i].isFloat32() ? m[i].getFloat32() : d; };
            std::lock_guard<std::mutex> g (requests.lock);
            requests.loops.push_back ({ num (0), num (1), { num (2) != 0, flt (3, 0), flt (4, 1) } });
            return;
        }
        if (address == "/fuzzy/proto/sample/reverse") // groupe, son, a l'envers (0/1)
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.reverses.push_back ({ num (0), num (1), num (2) != 0 });
            return;
        }
        // V6b : lecture des blocs. Ces messages ne passent pas par le fil principal : le depart
        // doit tomber juste, et le fil principal ne se reveille que toutes les 50 ms.
        if (address.startsWith ("/fuzzy/proto/clip/") && address != "/fuzzy/proto/clip/load" && address != "/fuzzy/proto/clip/wave")
        {
            const auto flt = [&m] (int i, float d) { return i < m.size() && m[i].isFloat32() ? m[i].getFloat32() : d; };
            // V6w1 : un temps en float32 perd ~0,1 ms a 20 min ; l'appli envoie a la fin le reste
            // (t - (float) t), ajoute ici s'il est la (un message d'une ancienne appli n'en a pas)
            const auto fine = [&m] (int i, float v) { return (double) v + (i < m.size() && m[i].isFloat32() ? (double) m[i].getFloat32() : 0.0); };
            if (address == "/fuzzy/proto/clip/spot")      // piste, place, emplacement (-1 = vide), debut (s)
                engine.setSpot (num (0), num (1), num (2), fine (8, flt (3, 0)),   // V6e : + entree, duree gardee (s)
                                fine (9, flt (4, 0)), fine (10, flt (5, 0)), fine (11, flt (6, 0)),
                                fine (12, flt (7, 0)), flt (13, 1));   // V6f : + fondus (s) ; V6w1 : + 5 restes ; T2 : + rate
            else if (address == "/fuzzy/proto/clip/clear")        // piste : toutes ses places videes
                engine.clearSpots (num (0));
            else if (address == "/fuzzy/proto/clip/track")        // piste, mute, solo, volume (1 = plein), pan (lot 3 : 0-1)
                engine.setTrack (num (0), num (1) != 0, num (2) != 0, flt (3, 1), flt (4, 0.5f));
            else if (address == "/fuzzy/proto/clip/play")         // depart a cette position (s)
                engine.playClips (fine (1, flt (0, 0)), flt (2, 0));   // V6w1 : + reste ; T2 : + ecart accepte (s)
            else if (address == "/fuzzy/proto/clip/hold")         // T2 : le tempo a change pendant la lecture
                engine.holdClips();
            else if (address == "/fuzzy/proto/clip/stop")
                engine.stopClips();
            else if (address == "/fuzzy/proto/clip/cue")          // D1 : endroits (s) a preparer
            {
                std::vector<double> places;
                for (int i = 0; i < std::min (8, m.size()); ++i)
                    places.push_back (flt (i, 0));
                engine.setCues (std::move (places));
            }
            else if (address == "/fuzzy/proto/clip/loop")         // lot 3 : debut, fin (s) ; fin <= debut : aucune
                engine.setClipLoop (fine (2, flt (0, -1)), fine (3, flt (1, -1)));   // V6w1 : + 2 restes
            return;
        }
        // V6j : export WAV en temps reel. start : bits, puis 33 chemins (mix, 16 groupes, 16 pistes ;
        // "" = pas de fichier). stop : fin (les fichiers restent) ; cancel : annule (effaces).
        if (address == "/fuzzy/proto/export/start")
        {
            ExportAsk ask { num (0), {}, false, false };
            int flags = 0;                             // apres les chemins : NOR1 normaliser, MA2 un tour exact de la boucle audio
            for (int i = 1; i < m.size(); ++i)
                if (m[i].isString())
                    ask.paths.push_back (str (i));
                else
                    (flags++ == 0 ? ask.normalize : ask.turn) = num (i) != 0;
            std::lock_guard<std::mutex> g (requests.lock);
            requests.exportStart = std::move (ask);
            return;
        }
        if (address == "/fuzzy/proto/export/stop" || address == "/fuzzy/proto/export/cancel")
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.exportStop = address.endsWith ("cancel") ? 2 : 1;
            return;
        }
        if (address == "/fuzzy/proto/clip/wave")      // S2b : emplacement, premiere crête : un morceau de l'onde detaillee
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.waves.push_back ({ num (0), num (1) });
            return;
        }
        if (address == "/fuzzy/proto/clip/load")      // V6a : emplacement, fichier ("" = liberer)
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.clipLoads.push_back ({ num (0), str (1) });
            return;
        }
        if (address == "/fuzzy/proto/sound/volume")   // 08/12 : groupe, son, volume du son en pour mille
        {
            const int slot = num (0) * 16 + num (1) - 1;
            if (slot >= 0 && slot < 256)
                engine.setSoundVolume (slot, juce::jlimit (0, 4000, num (2)) / 1000.0f);
            return;
        }
        if (address == "/fuzzy/proto/disk/set")       // D1 : longs fichiers depuis le disque (0/1), a partir de combien de Mo (32)
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.disk = std::make_pair (num (0) != 0, num (1));
            return;
        }
        if (address == "/fuzzy/proto/convert")        // D3 : compresse -> WAV : numero (0 = arreter), fichier, WAV, bits, commentaire
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.convert = Requests::Convert { num (0), str (1), str (2), num (3), str (4) };
            return;
        }
        if (address == "/fuzzy/proto/sound/render")   // ED1 : numero (0 = arreter), fichier, WAV, normaliser, zone (s), fondus (s), commentaire ; ED2 : duree x, demi-tons, limite (s)
        {
            const auto sec = [&m] (int i) { return i < m.size() && m[i].isFloat32() ? (double) m[i].getFloat32() : 0.0; };
            std::lock_guard<std::mutex> g (requests.lock);
            requests.render = SoundRenderer::Ask { num (0), {}, {}, { num (3) != 0, sec (4), sec (5), sec (6), sec (7), m.size() > 9 ? sec (9) : 1.0, sec (10), sec (11) }, str (8) };
            if (num (0) > 0)
            {
                requests.render->from = juce::File (str (1));
                requests.render->to = juce::File (str (2));
            }
            return;
        }
        if (address == "/fuzzy/proto/mute")           // Mute general : allume, instruments MIDI externes aussi
        {
            engine.setAllMute (num (0) != 0);
            midi.setSilent (num (0) != 0 && num (1) != 0);
            return;
        }
        if (address == "/fuzzy/proto/live/strip" || address == "/fuzzy/proto/live/set")   // PF1 : directement au son, sans attendre
        {
            const auto flt = [&m] (int i) { return i < m.size() && m[i].isFloat32() ? m[i].getFloat32() : 0.0f; };
            if (address.endsWith ("strip"))           // effet, place (0-1), doigt pose
                engine.liveFx.strip (num (0), flt (1), num (2) != 0);
            else                                      // effet, reglage, valeur (0-1)
                engine.liveFx.set (num (0), num (1), flt (2));
            return;
        }
        if (address == "/fuzzy/proto/bus/send" || address == "/fuzzy/proto/bus/mix")   // BUS1
        {
            const auto flt = [&m] (int i, float d) { return i < m.size() && m[i].isFloat32() ? m[i].getFloat32() : d; };
            if (address.endsWith ("send"))            // kind (1 = groupe), numero, bus, niveau (1 = plein)
                engine.setSend (num (0), num (1), num (2), flt (3, 0));
            else                                      // bus, mute, solo, volume (1 = plein), pan (0-1)
                engine.setBus (num (0), num (1) != 0, num (2) != 0, flt (3, 1), flt (4, 0.5f));
            return;
        }
        if (address == "/fuzzy/proto/out")            // E3
        {
            engine.setOut (num (0), num (1), num (2));
            return;
        }
        if (address == "/fuzzy/proto/sound/mute")     // V5i : groupe, son, 1 = coupe (Mute / Solo)
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.mutes.push_back ({ num (0), num (1), num (2) != 0 });
            return;
        }
        if (address == "/fuzzy/proto/sample/audio")   // V5f : groupe, son, 1 = mode Audio / Audio SP
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.audioModes.push_back ({ num (0), num (1), num (2) != 0 });
            return;
        }
        if (address == "/fuzzy/proto/sample/peaks")   // groupe, son : forme d'onde pour l'editeur
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.peaks.push_back ({ num (0), num (1) });
            return;
        }
        if (address == "/fuzzy/proto/plugin/windows")   // W1 : nombre de fenetres gardees cachees (0 : aucune), plugins sauf (s...)
        {
            juce::StringArray names;
            for (int k = 1; k < m.size(); ++k)
                if (m[k].isString())
                    names.add (m[k].getString());
            std::lock_guard<std::mutex> g (requests.lock);
            requests.windowRules = { num (0), names };
            return;
        }
        if (address == "/fuzzy/proto/plugin/keys")    // FX1a : 1 = le clavier joue aussi dans les fenetres des autres plugins
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.keysInOthers = num (0) != 0;
            return;
        }
        if (address == "/fuzzy/proto/names" && num (0) >= 0 && num (0) < 16)   // SC1 : groupe, son nom, noms de ses 16 pads (vide : rien)
        {
            juce::StringArray names;
            for (int k = 1; k < 18; ++k)
                names.add (k < m.size() && m[k].isString() ? m[k].getString() : juce::String());
            std::lock_guard<std::mutex> g (requests.lock);
            requests.keyNames[num (0)] = names;
            return;
        }
        if (address == "/fuzzy/proto/plugin/windows/ask")   // -> /fuzzy/proto/plugin/windows : gardees, Mo du moteur, Mo des plugins separes
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.askWindows = true;
            return;
        }
        if (address == "/fuzzy/proto/plugin/edit")    // groupe, son : ouvrir la fenetre du plugin
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.pluginEdits.push_back ({ num (0), num (1) });
            return;
        }
        // V6z : parametres d'un plugin. kind 0 = instrument (groupe, son 1-16), 1 = effet (chaine, effet 0-3)
        if (address == "/fuzzy/proto/params/get")     // kind, a, b, premier, nombre (16 au plus) -> /fuzzy/proto/params
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.paramGets.push_back ({ num (0), num (1), num (2), num (3), num (4) });
            return;
        }
        if (address == "/fuzzy/proto/params/set")     // kind, a, b, index, valeur 0-1 -> /fuzzy/proto/param
        {
            const float value = m.size() > 4 && m[4].isFloat32() ? m[4].getFloat32() : 0.0f;
            std::lock_guard<std::mutex> g (requests.lock);
            // une suite de crans sur le meme parametre : seule la derniere valeur compte
            auto& sets = requests.paramSets;
            if (! sets.empty() && sets.back().kind == num (0) && sets.back().a == num (1) && sets.back().b == num (2) && sets.back().index == num (3))
                sets.back().value = value;
            else
                sets.push_back ({ num (0), num (1), num (2), num (3), value });
            return;
        }
        if (address == "/fuzzy/proto/plugin/save")    // groupe, son, fichier .fzplugin : enregistrer son etat
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.pluginSaves.push_back ({ num (0), num (1), 0, str (2) });
            return;
        }
        // --- Effets en insert (V5b) : chaine 0-15 = groupe, 16 = master ; effet 0-3 ---------
        if (address == "/fuzzy/proto/fx/set")         // chaine, effet, fichier .fzplugin ("" = retirer)
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.fxSets.push_back ({ num (0), num (1), 0, str (2) });
            return;
        }
        if (address == "/fuzzy/proto/fx/bypass")      // chaine, effet, 1 = bypass
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.fxBypass.push_back ({ num (0), num (1), num (2) });
            return;
        }
        if (address == "/fuzzy/proto/plugin/copy")    // P3e
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.pluginCopies.push_back ({ { num (0), num (1), num (2) }, str (3) });
            return;
        }
        if (address == "/fuzzy/proto/plugin/crash")   // P3d
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.crashTests.push_back ({ num (0), num (1), num (2) });
            return;
        }
        if (address == "/fuzzy/proto/plugin/sync")    // P2 : kind, a, b, 1 = suit le tempo et la lecture
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.pluginSyncs.push_back ({ num (0), num (1), num (2), num (3) });
            return;
        }
        if (address == "/fuzzy/proto/fx/move")        // V5d : chaine, depart, arrivee (ordre des effets)
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.fxMoves.push_back ({ num (0), num (1), num (2) });
            return;
        }
        if (address == "/fuzzy/proto/fx/tails")       // V6u : 1 = Ring out (queue des effets coupes), 0 = Cut
        {
            engine.setFxTails (num (0) != 0);
            return;
        }
        if (address == "/fuzzy/proto/fx/chain")       // V5d : chaine, 1 = toute la chaine coupee
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.fxChainOff.push_back ({ num (0), num (1) });
            return;
        }
        if (address == "/fuzzy/proto/fx/edit")        // chaine, effet : ouvrir la fenetre
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.fxEdits.push_back ({ num (0), num (1) });
            return;
        }
        if (address == "/fuzzy/proto/fx/save")        // chaine, effet, fichier .fzplugin : enregistrer son etat
        {
            std::lock_guard<std::mutex> g (requests.lock);
            requests.fxSaves.push_back ({ num (0), num (1), 0, str (2) });
            return;
        }
        if (address == "/fuzzy/proto/sample")         // groupe, son, fichier ("" = synthese), note d'origine
        {                                             // 5e valeur (V5f) : duree maximale lue, en secondes
            std::lock_guard<std::mutex> g (requests.lock);
            requests.samples.push_back ({ num (0), num (1), num (3), str (2),
                                          m.size() > 4 && num (4) > 0 ? (double) num (4) : 30.0 });
            return;
        }
        if (address == "/fuzzy/proto/midi/note")
        {
            midi.noteOut (num (0), num (1), num (2), num (3), str (4));
            return;
        }
        if (address == "/fuzzy/proto/midi/off")
        {
            midi.noteOff (num (0), num (1), str (2));
            return;
        }
        if (address == "/fuzzy/proto/midi/quiet")     // 31/12 : canal : fin de toutes ses notes
        {
            midi.quiet (num (0));
            return;
        }
        if (address == "/fuzzy/proto/transport")
        {
            const double bpm = m.size() > 1 && m[1].isFloat32() ? m[1].getFloat32() : 120.0;
            midi.setTransport (num (0) != 0, bpm);
            if (num (0) == 0)                          // P2 (en lecture : transport/row, a chaque ligne)
                engine.clock().stopped (bpm);
            return;
        }
        if (address == "/fuzzy/proto/transport/row")   // P2 : tempo, ligne, puis 16 groupes (num x 65536 + den x 256 + place)
        {
            if (m.size() < 2 + PlayClock::kGroups || ! m[0].isFloat32()) return;
            std::array<PlayClock::Bar, PlayClock::kGroups> bars;
            for (int g = 0; g < PlayClock::kGroups; ++g)
                bars[(size_t) g] = { num (2 + g) >> 16, (num (2 + g) >> 8) & 255, num (2 + g) & 255 };
            engine.clock().row (m[0].getFloat32(), num (1), bars);
            return;
        }
        if (address == "/fuzzy/proto/stop_notes")      // 03/12 : Stop du transport
        {
            queue.push ({ kStopNotes, 0, -1, juce::Time::getHighResolutionTicks() });
            return;
        }
        if (address == "/fuzzy/proto/off_live")        // plus aucun pad tenu
        {
            queue.push ({ kLiveOff, 0, -1, juce::Time::getHighResolutionTicks() });
            return;
        }
        if (address == "/fuzzy/proto/cut")             // couper un son (son, groupe) : pads « Cuts »
        {
            const int pad = num (0);
            if (pad < 1 || pad > 16) return;
            PadEvent e { pad, 0, -1, juce::Time::getHighResolutionTicks() };
            e.tag = m.size() > 1 ? num (1) : -1;
            e.cut = true;
            queue.push (e);
            return;
        }
        if (address == "/fuzzy/proto/off")             // fin de note (son, note, groupe)
        {
            const int pad = num (0);
            if (pad < 1 || pad > 16) return;
            PadEvent e { pad, 0, num (1), juce::Time::getHighResolutionTicks() };
            e.tag = m.size() > 2 ? num (2) : -1;
            e.off = true;
            queue.push (e);
            return;
        }
        if (address != "/fuzzy/proto/hit") return;
        // son, velocite, note [, groupe, mode (0 ONE-SHOT / 1 ADSR), relachement ms, duree ms,
        //                      synthe, pan, polyphonie]
        if (m.size() < 3 || ! m[0].isInt32() || ! m[1].isInt32() || ! m[2].isInt32()) return;
        const int pad = m[0].getInt32();
        if (pad < 1 || pad > 16) return;
        PadEvent e { pad, juce::jlimit (1, 127, m[1].getInt32()), m[2].getInt32(),
                     juce::Time::getHighResolutionTicks() };
        if (m.size() >= 7)
        {
            e.tag = num (3);
            e.mode = num (4);
            e.releaseMs = num (5);
            e.gateMs = num (6);
        }
        if (m.size() >= 8)
            e.synth = num (7);
        if (m.size() >= 9)
            e.pan = num (8);
        if (m.size() >= 10)                          // polyphonie du son (sinon 4)
            e.poly = num (9);
        queue.push (e);
    }
    EventQueue& queue;
    Requests& requests;
    MidiBridge& midi;
    Engine& engine;                   // V6b : les blocs du Multi partent directement au moteur
    juce::OSCReceiver receiver;
};

// Toutes les sorties de la carte sont ouvertes (le moteur choisit ou envoyer le son)
void openAllOutputs (juce::AudioDeviceManager::AudioDeviceSetup& setup)
{
    setup.useDefaultOutputChannels = false;
    setup.outputChannels.clear();
    setup.outputChannels.setRange (0, 32, true);
}

// Applique une demande de reglage audio (fil principal)
void applyAudio (juce::AudioDeviceManager& audio, const AudioRequest& r)
{
    auto setup = audio.getAudioDeviceSetup();
    if (r.output.isNotEmpty())
        setup.outputDeviceName = r.output;
    if (r.sampleRate > 0)
        setup.sampleRate = r.sampleRate;
    if (r.buffer > 0)
        setup.bufferSize = r.buffer;
    openAllOutputs (setup);
    const auto err = audio.setAudioDeviceSetup (setup, true);
    if (err.isNotEmpty())
        std::printf ("Audio : %s\n", err.toRawUTF8());
}

juce::String joinInts (const juce::Array<int>& values)
{
    juce::StringArray parts;
    for (int v : values) parts.add (juce::String (v));
    return parts.joinIntoString (",");
}
} // namespace

// ----------------------------------------------------------------------------
// V6j : prepare un export (fil principal) : un fichier WAV par chemin non vide. nullptr + error si rate.
// NOR1 : normalize : des fichiers de travail (« .part », 32 bits) a la place, voir export_normalize.h
static std::unique_ptr<Engine::ExportSet> openExport (Engine& engine, juce::TimeSliceThread& thread, int bits,
                                                      const std::vector<juce::String>& paths, juce::String& error, bool normalize = false, bool turn = false)
{
    auto ex = std::make_unique<Engine::ExportSet>();
    bits = bits == 16 || bits == 32 ? bits : 24;
    ex->bits = bits;
    ex->normalize = normalize;
    ex->turn = turn;
    if (normalize)
        bits = 32;
    juce::WavAudioFormat wav;
    for (int k = 0; k < Engine::kStems && k < (int) paths.size(); ++k)
    {
        if (paths[(size_t) k].isEmpty()) continue;
        const juce::File f (paths[(size_t) k] + (normalize ? ".part" : ""));
        f.getParentDirectory().createDirectory();
        f.deleteFile();
        std::unique_ptr<juce::OutputStream> stream (f.createOutputStream().release());
        if (stream == nullptr) { error = "cannot write " + f.getFullPathName(); break; }
        const auto opts = juce::AudioFormatWriterOptions {}
                              .withSampleRate (engine.sampleRate).withNumChannels (2).withBitsPerSample (bits)
                              .withSampleFormat (bits == 32 ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                            : juce::AudioFormatWriterOptions::SampleFormat::integral);
        auto writer = wav.createWriterFor (stream, opts);
        if (writer == nullptr) { error = "WAV writer refused " + juce::String (bits) + " bits"; break; }
        ex->files[(size_t) k] = f;
        ex->writers[(size_t) k] = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), thread, 1 << 17);
        if (k >= 1 && k <= 16) ex->groups = true;
        if (k >= 17 && k < Engine::kBusStem) ex->multi = true;
        if (k >= Engine::kBusStem) ex->buses = true;
    }
    if (error.isEmpty() && ! ex->writers[0])
        error = "no mix file";
    if (error.isNotEmpty())
    {
        for (auto& w : ex->writers) w.reset();
        for (const auto& f : ex->files) if (f != juce::File()) f.deleteFile();
        return nullptr;
    }
    return ex;
}

// P1a2 : le banc d'essai n'a ni fenetre ni son : macOS (App Nap) pourrait le ralentir. On lui dit que ce travail est attendu
// (NSProcessInfo beginActivityWithOptions:reason:, sans fichier Objective-C)
// FX1a : une touche tapee dans la fenetre d'un plugin, pour l'appli (moteur, ou processus d'un plugin). Fil principal
static void sendKey (int character, bool down)
{
    static juce::OSCSender toApp;
    static const bool ok = toApp.connect ("127.0.0.1", 57391);
    if (ok)
        toApp.send (juce::OSCMessage ("/fuzzy/proto/key", character, down ? 1 : 0));
}

static void stayAwake()
{
   #if JUCE_MAC
    const auto info = reinterpret_cast<id (*) (Class, SEL)> (objc_msgSend) (objc_getClass ("NSProcessInfo"), sel_registerName ("processInfo"));
    const auto why = reinterpret_cast<id (*) (Class, SEL, const char*)> (objc_msgSend) (objc_getClass ("NSString"), sel_registerName ("stringWithUTF8String:"), "Plugin test");
    const unsigned long long options = 0x00FFFFFFULL | 0xFF00000000ULL;   // NSActivityUserInitiated | NSActivityLatencyCritical
    const auto activity = reinterpret_cast<id (*) (id, SEL, unsigned long long, id)> (objc_msgSend) (info, sel_registerName ("beginActivityWithOptions:reason:"), options, why);
    reinterpret_cast<id (*) (id, SEL)> (objc_msgSend) (activity, sel_registerName ("retain"));   // jusqu'a la fin du processus
   #endif
}

int main (int argc, char* argv[])
{
    int wantedBuffer = 96;   // compromis entre 128 (tres sur) et 64 (tres reactif)
    bool oscMode = false, quiet = false;
    juce::String wantedOutput;               // --output "nom" : sortie audio imposee
    juce::String scanFile;                   // --scan-plugins liste.xml : chercher les plugins puis quitter
    juce::String scanFormats, scanPaths;     // --plugin-formats VST3,AudioUnit ; --plugin-paths "a;b"
    juce::String benchAges;                  // --test-ages 5,10,20
    juce::String benchFile;                  // P1a : --test-plugin son.fzplugin : essai d'un plugin puis quitter
    bool processTest = false;                // P3a : --test-processes : mesure « un processus par plugin » puis quitter
    double processRate = 48000;              // --rate 44100 (pour cette mesure)
    juce::StringArray processFiles;          // --files a.fzplugin b.fzplugin ... (tout le reste)
    juce::String helperName;                 // P3 : --plugin-host nom [fichiers...] : assistant (process_bench.h)
    juce::String processMemory, processFile; // P3b : --plugin-process memoire son.fzplugin : l'assistant d'un instrument
    bool separatePlugins = false;            // P3b : --separate-plugins : chaque instrument dans son processus
    juce::StringArray insidePlugins;         // --inside "VST3|Nom" (plusieurs fois) : sauf ceux-la
    juce::String crashNote;                  // RC5e3 : --crash-note fichier : plugin en cours de chargement
    constexpr int kOscPort = 57390;   // port de test des prototypes (hors plage 57300-57306 des apps)
    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg (argv[i]);
        if (arg == "--buffer" && i + 1 < argc) wantedBuffer = juce::String (argv[++i]).getIntValue();
        else if (arg == "--osc") oscMode = true;
        else if (arg == "--quiet") quiet = true;                 // pas de ligne par note
        else if (arg == "--output" && i + 1 < argc) wantedOutput = argv[++i];
        else if (arg == "--scan-plugins" && i + 1 < argc) scanFile = argv[++i];
        else if (arg == "--plugin-formats" && i + 1 < argc) scanFormats = argv[++i];
        else if (arg == "--plugin-paths" && i + 1 < argc) scanPaths = argv[++i];
        else if (arg == "--test-plugin" && i + 1 < argc) benchFile = argv[++i];
        else if (arg == "--test-ages" && i + 1 < argc) benchAges = argv[++i];
        else if (arg == "--test-processes") processTest = true;
        else if (arg == "--rate" && i + 1 < argc) processRate = juce::jlimit (22050.0, 192000.0, juce::String (argv[++i]).getDoubleValue());
        else if (arg == "--plugin-host" && i + 1 < argc)
        {
            helperName = argv[++i];
            while (++i < argc) processFiles.add (juce::String::fromUTF8 (argv[i]));
        }
        else if (arg == "--plugin-process" && i + 2 < argc)
        {
            processMemory = argv[++i];
            processFile = juce::String::fromUTF8 (argv[++i]);
        }
        else if (arg == "--separate-plugins") separatePlugins = true;
        else if (arg == "--inside" && i + 1 < argc) insidePlugins.add (juce::String::fromUTF8 (argv[++i]));
        else if (arg == "--files")
            while (++i < argc) processFiles.add (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[i])).getFullPathName());
        else if (arg == "--crash-note" && i + 1 < argc) crashNote = argv[++i];   // RC5e3
    }

    std::signal (SIGINT, [] (int) { gRunning.store (false); });
    juce::ScopedJuceInitialiser_GUI juceInit;
    if (processMemory.isNotEmpty())                  // P3b : ne revient pas
    {
        stayAwake();
        PluginProcess::run (processMemory, juce::File (processFile), [] (PluginRack& r) { r.keys.send = sendKey; });   // FX1a
    }
    if (helperName.isNotEmpty())                     // P3 : assistant : ne revient pas
    {
        stayAwake();
        runHelper (helperName, processFiles);
    }
    if (processTest)                                 // P3a : la mesure
    {
        stayAwake();
        const auto say = [] (const juce::String& t) { std::puts (t.toRawUTF8()); std::fflush (stdout); };
        ProcessBench bench;
        bench.files = processFiles;
        bench.frames = juce::jlimit (32, 4096, wantedBuffer);
        bench.rate = processRate;
        bench.say = say;
        const bool ok = bench.run();
        say (ok ? "PASS" : "FAIL");
        std::_Exit (ok ? 0 : 2);
    }
    if (scanFile.isNotEmpty())
    {
        // Sortie immediate : certains plugins (HALion Sonic / licence Steinberg...) plantent en
        // se dechargeant a la fin du programme. La liste est deja ecrite.
        const int code = scanPlugins (juce::File (scanFile), scanFormats, scanPaths);
        std::fflush (stdout);
        std::_Exit (code);
    }

    if (benchFile.isNotEmpty())                      // P1a : banc d'essai (plugin_bench.h)
    {
        stayAwake();
        const auto say = [] (const juce::String& t) { std::puts (t.toRawUTF8()); std::fflush (stdout); };
        auto* rack = new PluginRack;                 // jamais detruit : sortie immediate
        PluginBench bench { *rack, juce::File::getCurrentWorkingDirectory().getChildFile (benchFile) };
        bench.say = say;
        if (benchAges.isNotEmpty())
        {
            bench.quickReplace = false;
            bench.ages.clear();
            for (const auto& a : juce::StringArray::fromTokens (benchAges, ",", ""))
                bench.ages.push_back (juce::jlimit (1, 120, a.getIntValue()));
        }
        const auto error = bench.run();
        say (error.isEmpty() ? juce::String ("PASS") : "FAIL " + error.replaceCharacters ("\r\n", "  "));
        std::_Exit (error.isEmpty() ? 0 : 2);
    }

    if (hid_init() != 0) { std::puts ("hidapi : initialisation impossible"); return 1; }
    hid_device* dev = oscMode ? nullptr : openMaschine();
    if (dev == nullptr && ! oscMode)
    {
        std::puts ("Maschine introuvable. Branchee ? Si un prototype a pris les ecrans (sudo), "
                   "debranche / rebranche-la.");
        hid_exit();
        return 1;
    }

    EventQueue queue;
    SampleBank bank;
    ClipBank clips;                                  // V6a : blocs audio de l'onglet Multi
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();                  // WAV, AIFF, FLAC, Ogg, MP3 (+ formats du Mac : M4A, AAC)
    PluginRack rack;                                 // sons plugins VST3 / AU
    rack.sayClosed = true;                           // P1a : un plugin ferme : une ligne dans le terminal
    if (const auto delay = juce::SystemStats::getEnvironmentVariable ("FUZZY_PLUGIN_CLOSE_DELAY", {}).trim(); delay.isNotEmpty())
        rack.closeDelayMs = 1000 * juce::jlimit (2, 120, delay.getIntValue());
    std::printf ("Plugins : ouverts depuis au moins %d s avant d'etre fermes\n", rack.closeDelayMs / 1000);
    if (crashNote.isNotEmpty())                      // RC5e3 : nouveau depart, le fichier repart de zero
    {
        rack.loadingNote = juce::File (crashNote);
        rack.loadingNote.getParentDirectory().createDirectory();
        rack.loadingNote.deleteFile();
    }
    if (separatePlugins)                             // P3b
    {
        rack.separateProgram = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
        rack.inside = insidePlugins;
        std::printf ("Plugins : un processus chacun (sauf %d)\n", insidePlugins.size());
    }
    Engine engine (queue, bank, rack);
    engine.setClips (clips);                         // V6b : le moteur lit les blocs du Multi
    juce::AudioDeviceManager audio;
    const auto err = audio.initialiseWithDefaultDevices (0, 2);
    if (err.isNotEmpty()) { std::printf ("Audio : %s\n", err.toRawUTF8()); return 1; }
    auto setup = audio.getAudioDeviceSetup();
    setup.bufferSize = wantedBuffer;
    // Sortie audio : celle demandee (--output), sinon la sortie par defaut, sauf si c'est la
    // Maschine en mode OSC (ses ecrans pris, sa carte son disparait) : on prend alors une autre.
    {
        juce::StringArray outputs;
        if (auto* type = audio.getCurrentDeviceTypeObject())
        {
            type->scanForDevices();
            outputs = type->getDeviceNames (false);
        }
        juce::String chosen = setup.outputDeviceName;
        if (wantedOutput.isNotEmpty())
        {
            for (auto& name : outputs)
                if (name.containsIgnoreCase (wantedOutput)) { chosen = name; break; }
        }
        // (plus d'evitement de la sortie "Maschine" : en mode partage, sa carte son reste la)
        if (chosen.isNotEmpty())
            setup.outputDeviceName = chosen;
    }
    openAllOutputs (setup);
    audio.setAudioDeviceSetup (setup, true);
    audio.addAudioCallback (&engine);

    auto* device = audio.getCurrentAudioDevice();
    if (device == nullptr)
    {
        std::puts ("Aucune sortie audio disponible : choisis une sortie dans Reglages Systeme > Son.");
        return 1;
    }
    std::printf ("Sortie audio : %s, %.0f Hz, tampon %d echantillons (%.1f ms), "
                 "latence de sortie %.1f ms\n",
                 device->getName().toRawUTF8(), device->getCurrentSampleRate(),
                 device->getCurrentBufferSizeSamples(),
                 device->getCurrentBufferSizeSamples() / device->getCurrentSampleRate() * 1000.0,
                 device->getOutputLatencyInSamples() / device->getCurrentSampleRate() * 1000.0);
    std::puts ("Pads 1-4 : batterie ; pads 5-16 : notes. Ctrl+C pour quitter.");

    // Retour vers l'interface (mk3_live.py ecoute sur le port 57391)
    juce::OSCSender toUi;
    std::mutex toUiLock;
    const bool uiConnected = oscMode && toUi.connect ("127.0.0.1", kOscPort + 1);
    auto sendUi = [&] (const juce::OSCMessage& m)
    {
        if (! uiConnected) return;
        std::lock_guard<std::mutex> g (toUiLock);
        toUi.send (m);
    };
    if (oscMode)
        rack.keys.send = sendKey;                     // FX1a
    MidiBridge midi (sendUi);
    Requests requests;

    OscInput osc (queue, requests, midi, engine);
    std::thread reader;
    if (oscMode)
    {
        if (! osc.start (kOscPort))
        {
            std::printf ("Port OSC %d deja utilise : un autre fuzzy_pad_sound tourne-t-il ?\n", kOscPort);
            return 1;
        }
        std::printf ("Mode OSC : en attente de mk3_live.py sur le port %d.\n", kOscPort);
    }
    else
        reader = std::thread (readPads, dev, std::ref (queue));
    int seen = 0, loops = 0, rescans = 0;
    // V6j : export WAV. Les ecrivains tournent dans cette tache ; un export arrete n'est libere
    // qu'apres quelques blocs de calcul (le fil audio ne s'en sert plus).
    juce::TimeSliceThread exportThread ("Fuzzy export");
    exportThread.startThread();
    Engine::ExportSet* closing = nullptr;
    bool closingCancel = false;
    unsigned long long closeAfter = 0;
    double closeDeadline = 0;
    std::optional<ExportAsk> pendingExport;            // demande en attente
    ExportNormalizer normalizer;                       // NOR1
    juce::OSCMessage normalized ("/fuzzy/proto/export/done");   // la reponse, dite quand il a fini
    juce::uint32 normalizeSaid = 0;
    const auto exportFailed = [] (const juce::String& error)
    {
        juce::OSCMessage m ("/fuzzy/proto/export/done");
        m.addInt32 (0);
        m.addFloat32 (0);
        m.addInt32 (0);
        m.addFloat32 (0);
        if (error.isNotEmpty())
            m.addString ("error: " + error);
        return m;
    };
    double pluginRate = 0;
    juce::String diskSaid = "0 0 0  ";                 // D1
    WavConverter converter;                            // D3
    juce::uint32 convertSaid = 0;
    SoundRenderer renderer;                            // ED1
    juce::uint32 renderSaid = 0;
    // D2 : un sample de pad, en memoire ou depuis le disque (long fichier en mode Audio ou Audio SP, WAV ou AIFF, pas a l'envers)
    bank.disk = &clips.disk;
    const auto loadPad = [&] (const SampleRequest& r, bool inMemory = false)
    {
        if (r.tag < 0 || r.tag > 15 || r.pad < 1 || r.pad > 16) return false;
        double compressed = 0;
        std::unique_ptr<Sample> sample;
        if (r.maxSeconds > 30 && ! inMemory && ! bank.reversed (r.tag, r.pad))
            sample = clips.openFromDisk (formats, r.path, r.maxSeconds, compressed);
        if (sample == nullptr)
            sample = loadSample (formats, r.path, r.root, r.maxSeconds);
        if (sample == nullptr) return false;
        sample->root = r.root;
        bank.set (r.tag, r.pad, std::move (sample));
        bank.sources[(size_t) (r.tag * 16 + r.pad - 1)] = { r.path, r.root, r.maxSeconds, compressed };
        return true;
    };
    const auto sourceOf = [&] (int tag, int pad) -> SampleRequest
    {
        if (tag < 0 || tag > 15 || pad < 1 || pad > 16) return {};
        const auto& s = bank.sources[(size_t) (tag * 16 + pad - 1)];
        return { tag, pad, s.root, s.path, s.maxSeconds };
    };
    bool metersWereOn = false, soundMetersWereOn = false, multiMetersWereOn = false, busMetersWereOn = false;
    while (gRunning.load())
    {
        // Mode OSC : l'appli (ou mk3_live.py) qui nous a lance a disparu (plantage) : on s'arrete,
        // sinon on garderait le port et le moteur suivant ne pourrait pas demarrer
        if (oscMode && ::getppid() == 1)
        {
            std::printf ("Interface fermee : arret du moteur.\n");
            break;
        }
        // 50 ms : on fait aussi tourner les messages (fenetres des plugins)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

        // Reglages demandes par SETTINGS > AUDIO / MIDI
        std::optional<AudioRequest> audioReq;
        std::optional<MidiRequest> midiReq;
        std::vector<SampleRequest> sampleReqs;
        std::vector<LoopRequest> loopReqs;
        std::vector<ReverseRequest> reverseReqs;
        std::vector<AudioRequestMode> audioModeReqs;
        std::vector<MuteRequest> muteReqs;
        std::vector<ClipRequest> clipReqs;
        std::vector<std::pair<int, int>> waveReqs;       // S2b
        std::optional<std::pair<bool, int>> diskReq;     // D1
        std::optional<Requests::Convert> convertReq;     // D3
        std::optional<SoundRenderer::Ask> renderReq;     // ED1
        std::vector<std::pair<int, int>> peakReqs, pluginEdits;
        std::vector<SampleRequest> pluginSaves;
        std::vector<std::array<int, 5>> paramGets;       // V6z
        std::vector<Requests::ParamSet> paramSets;
        std::vector<SampleRequest> fxSets, fxSaves;
        std::vector<std::pair<int, int>> fxEdits;
        std::vector<std::array<int, 3>> fxBypass;
        std::vector<std::array<int, 4>> pluginSyncs;
        std::vector<std::array<int, 3>> crashTests;
        std::optional<std::pair<int, juce::StringArray>> windowRules;
        std::optional<bool> keysInOthers;
        std::map<int, juce::StringArray> keyNames;
        bool askWindows = false;
        std::vector<std::pair<std::array<int, 3>, juce::String>> pluginCopies;
        std::vector<std::pair<int, int>> fxChainOff;
        std::vector<std::array<int, 3>> fxMoves;
        std::optional<ExportAsk> exportStartReq;       // V6j
        int exportStopReq = 0;
        {
            std::lock_guard<std::mutex> g (requests.lock);
            loopReqs.swap (requests.loops);
            reverseReqs.swap (requests.reverses);
            audioModeReqs.swap (requests.audioModes);
            muteReqs.swap (requests.mutes);
            clipReqs.swap (requests.clipLoads);
            waveReqs.swap (requests.waves);
            diskReq.swap (requests.disk);
            convertReq.swap (requests.convert);
            renderReq.swap (requests.render);
            peakReqs.swap (requests.peaks);
            pluginEdits.swap (requests.pluginEdits);
            pluginSaves.swap (requests.pluginSaves);
            paramGets.swap (requests.paramGets);
            paramSets.swap (requests.paramSets);
            fxSets.swap (requests.fxSets);
            fxSaves.swap (requests.fxSaves);
            fxEdits.swap (requests.fxEdits);
            fxBypass.swap (requests.fxBypass);
            pluginSyncs.swap (requests.pluginSyncs);
            crashTests.swap (requests.crashTests);
            windowRules.swap (requests.windowRules);
            keysInOthers.swap (requests.keysInOthers);
            keyNames.swap (requests.keyNames);
            std::swap (askWindows, requests.askWindows);
            pluginCopies.swap (requests.pluginCopies);
            fxChainOff.swap (requests.fxChainOff);
            fxMoves.swap (requests.fxMoves);
            audioReq.swap (requests.audio);
            midiReq.swap (requests.midi);
            sampleReqs.swap (requests.samples);
            exportStartReq.swap (requests.exportStart);
            exportStopReq = std::exchange (requests.exportStop, 0);
        }
        // V6j : export WAV --------------------------------------------------------------
        if (exportStartReq)
            pendingExport = std::move (exportStartReq);
        else if (exportStopReq != 0)
            pendingExport.reset();                          // stop / cancel : aussi une demande pas encore partie
        if ((exportStopReq == 2 || pendingExport) && normalizer.status().state != ExportNormalizer::idle)   // NOR1 : annule pendant la fin
        {
            normalizer.stop();
            if (! pendingExport)
                sendUi (exportFailed ({}));
        }
        if (const auto s = normalizer.status(); s.state != ExportNormalizer::idle
            && (s.state != ExportNormalizer::working || juce::Time::getMillisecondCounter() - normalizeSaid > 200))
        {
            normalizeSaid = juce::Time::getMillisecondCounter();
            juce::OSCMessage told ("/fuzzy/proto/export/normalize");
            told.addFloat32 (s.progress);
            told.addFloat32 (s.gains.mix);
            told.addFloat32 (s.gains.others);
            sendUi (told);
            if (s.state != ExportNormalizer::working)
            {
                std::printf ("Export normalise : mix %+.1f dB, autres %+.1f dB %s\n", 20 * std::log10 (std::max (1e-6f, s.gains.mix)),
                             20 * std::log10 (std::max (1e-6f, s.gains.others)), s.error.toRawUTF8());
                std::fflush (stdout);
                normalizer.finish();
                sendUi (s.error.isEmpty() ? normalized : exportFailed (s.error));
            }
        }
        if (exportStopReq != 0 || pendingExport)            // arreter celui en cours (un nouveau le remplace)
            if (Engine::ExportSet* ex = engine.exportSet.exchange (nullptr); ex != nullptr)
            {
                if (closing != nullptr)                     // (tres rare) un autre se fermait encore
                {
                    juce::Thread::sleep (30);
                    for (auto& w : closing->writers) w.reset();
                    delete closing;
                }
                closing = ex;
                closingCancel = exportStopReq == 2 || pendingExport.has_value();
                closeAfter = engine.callbacks.load() + 3;
                closeDeadline = juce::Time::getMillisecondCounterHiRes() + 1000;   // sans son : 1 s
            }
        if (closing != nullptr && (engine.callbacks.load() >= closeAfter
                                   || juce::Time::getMillisecondCounterHiRes() > closeDeadline))
        {
            for (auto& w : closing->writers) w.reset();     // vide la file et ferme les fichiers
            std::vector<normalize::Item> list;              // NOR1
            juce::OSCMessage done ("/fuzzy/proto/export/done");   // ok, crete du mix, blocs perdus, secondes, fichiers
            done.addInt32 (closingCancel ? 0 : 1);
            done.addFloat32 (closing->rawPeak.load());      // NOR1 (4a) : avant l'arrondi (tanh)
            done.addInt32 (closing->dropped.load());
            done.addFloat32 ((float) (closing->frames.load() / std::max (1.0, engine.sampleRate)));
            for (int k = 0; k < Engine::kStems; ++k)
            {
                const juce::File& f = closing->files[(size_t) k];
                if (f == juce::File()) continue;
                if (closingCancel || (k > 0 && closing->peak[(size_t) k].load() <= 0.0f))
                    f.deleteFile();                         // annule, ou groupe / piste muet tout du long
                else if (closing->normalize)
                {
                    const juce::File to (f.getFullPathName().dropLastCharacters (5));   // sans « .part »
                    list.push_back ({ f, to, closing->peak[(size_t) k].load(), k == 0 });
                    done.addString (to.getFullPathName());
                }
                else
                    done.addString (f.getFullPathName());
            }
            std::printf ("Export %s : %.1f s, crete %.3f, %d bloc(s) perdu(s)\n", closingCancel ? "annule" : "fini",
                         closing->frames.load() / std::max (1.0, engine.sampleRate), closing->rawPeak.load(), closing->dropped.load());
            std::fflush (stdout);
            const int bits = closing->bits;
            delete closing;
            closing = nullptr;
            if (! list.empty())                             // NOR1 : la reponse part quand les fichiers sont prets
            {
                normalized = done;
                normalizeSaid = 0;
                normalizer.start (std::move (list), bits);
            }
            else if (! pendingExport)                       // un nouvel export remplace l'ancien : pas de done
                sendUi (done);
        }
        if (pendingExport && closing == nullptr)
        {
            juce::String error;
            auto ex = openExport (engine, exportThread, pendingExport->bits, pendingExport->paths, error, pendingExport->normalize, pendingExport->turn);
            if (ex == nullptr)
            {
                sendUi (exportFailed (error));
            }
            else
            {
                engine.exportSet.store (ex.release(), std::memory_order_release);
                juce::OSCMessage ready ("/fuzzy/proto/export/ready");
                ready.addFloat32 ((float) engine.sampleRate);
                sendUi (ready);
            }
            pendingExport.reset();
        }
        rack.audioFrames = std::max (16, engine.bufferSize);   // P3b
        // Un plugin vient de s'ouvrir, ou pas (error) : l'ancien son de son pad s'en va, et l'appli le sait
        const auto pluginOpened = [&] (int slot, const juce::String& name, const juce::String& error)
        {
            int kind = 0, a = 0, b = 0;
            PluginRack::whereIs (slot, kind, a, b);
            if (kind == 0)
            {
                bank.set (a, b, nullptr);                  // (RC4b3 : l'ancien son aussi si le plugin ne s'ouvre pas)
                bank.setZones (a, b, nullptr);
            }
            std::printf ("%s %d %d %s : %s\n", kind == 0 ? "Plugin" : "Effet", a, b, name.toRawUTF8(), error.isEmpty() ? "ok" : error.toRawUTF8());
            juce::OSCMessage info (kind == 0 ? "/fuzzy/proto/plugin/loaded" : "/fuzzy/proto/fx/loaded");   // groupe, son / chaine, effet ; nom, erreur
            info.addInt32 (a);
            info.addInt32 (b);
            info.addString (name);
            info.addString (error);
            sendUi (info);
        };
        for (const auto& r : sampleReqs)                 // samples a charger (kit, ou retour a la synthese)
        {
            const int pslot = r.tag * 16 + r.pad - 1;
            if (r.path.endsWithIgnoreCase (".fzplugin"))   // son plugin (VST3 / AU)
            {
                juce::String name;
                bool later = false;                        // P3d : dans son processus : il s'ouvre sans bloquer le moteur
                const auto error = rack.openSoon (pslot, juce::File (r.path), engine.sampleRate, std::max (4096, engine.bufferSize), name, later);
                if (! later)
                    pluginOpened (pslot, name, error);
                continue;
            }
            rack.clear (pslot);                           // un sample (ou rien) remplace le plugin
            if (r.path.isEmpty())
            {
                bank.set (r.tag, r.pad, nullptr);
                bank.setZones (r.tag, r.pad, nullptr);
                continue;
            }
            if (fzinst::isInstrumentPath (r.path.toStdString()))   // SFZ / Decent Sampler
            {
                juce::StringArray missing;
                juce::String error;
                const auto t0 = juce::Time::getMillisecondCounter();
                auto set = loadInstrument (formats, r.path, r.root, missing, error);
                juce::OSCMessage info ("/fuzzy/proto/instrument");   // groupe, son, zones, Mo, manquants, erreur
                info.addInt32 (r.tag);
                info.addInt32 (r.pad);
                info.addInt32 (set ? (int) set->zones.size() : 0);
                info.addFloat32 (set ? (float) set->megabytes : 0.0f);
                info.addString (missing.joinIntoString ("\n"));
                info.addString (error);
                std::printf ("Instrument %s : %d zones, %.0f Mo, %u ms%s\n", r.path.toRawUTF8(), set ? (int) set->zones.size() : 0,
                             set ? set->megabytes : 0.0, juce::Time::getMillisecondCounter() - t0, error.isEmpty() ? "" : (" (" + error + ")").toRawUTF8());
                bank.set (r.tag, r.pad, nullptr);
                bank.setZones (r.tag, r.pad, std::move (set));
                sendUi (info);
                continue;
            }
            bank.setZones (r.tag, r.pad, nullptr);           // un simple sample remplace l'instrument
            if (! loadPad (r))
            {
                std::printf ("Sample illisible : %s\n", r.path.toRawUTF8());
                juce::OSCMessage bad ("/fuzzy/proto/sample/error");
                bad.addString (r.path);
                sendUi (bad);
                continue;
            }
        }
        for (int i = 0; i < 256; ++i)                    // V5f : Audio SP arrive au bout du fichier
            if (engine.audioEnded[(size_t) i].exchange (false))
            {
                juce::OSCMessage done ("/fuzzy/proto/sound/ended");   // groupe, son
                done.addInt32 (i / 16);
                done.addInt32 (i % 16 + 1);
                sendUi (done);
            }
        bank.freeRetired ([&] (const Sample* smp) { return engine.uses (smp); });   // anciens instruments et samples
        clips.freeRetired();                             // V6b : blocs remplaces il y a plus de 3 s
        rack.freeRetired();
        for (const auto& r : crashTests)                 // P3d : bouton Crash Test
            rack.crashNow (PluginRack::slotOf (r[0], r[1], r[2]));
        {                                                // P3d : plugins qui finissent de s'ouvrir
            int slot = 0;
            juce::String name, error;
            while (rack.takeOpened (slot, name, error, engine.sampleRate, std::max (4096, engine.bufferSize)))
                pluginOpened (slot, name, error);
        }
        {                                                // P3b, P3c : un plugin separe a plante : lui seul s'arrete
            int slot = 0;
            juce::String name;
            bool stopped = false;
            while (rack.takeCrashed (slot, name, &stopped))
            {
                std::printf ("Plugin %s : son processus %s\n", name.toRawUTF8(), stopped ? "ne repondait plus" : "a plante");
                juce::OSCMessage lost ("/fuzzy/proto/plugin/crashed");   // kind (0 instrument, 1 effet), a, b, nom, 1 = ne repondait plus
                int kind = 0, a = 0, b = 0;
                PluginRack::whereIs (slot, kind, a, b);
                lost.addInt32 (kind);
                lost.addInt32 (a);
                lost.addInt32 (b);
                lost.addString (name);
                lost.addInt32 (stopped ? 1 : 0);
                sendUi (lost);
            }
        }
        {                                                // P3e : copies automatiques, et fenetres ouvertes ou fermees
            const auto sayCopied = [&] (int kind, int a, int b, const juce::String& file, bool ok)
            {
                juce::OSCMessage done ("/fuzzy/proto/plugin/copied");
                done.addInt32 (kind);
                done.addInt32 (a);
                done.addInt32 (b);
                done.addString (file);
                done.addInt32 (ok ? 1 : 0);
                sendUi (done);
            };
            for (const auto& [w, file] : pluginCopies)
                if (! rack.copySoon (PluginRack::slotOf (w[0], w[1], w[2]), juce::File (file)))
                    sayCopied (w[0], w[1], w[2], file, false);
            int slot = 0, kind = 0, a = 0, b = 0;
            juce::File file;
            bool yes = false;
            while (rack.takeCopied (slot, file, yes))
            {
                PluginRack::whereIs (slot, kind, a, b);
                sayCopied (kind, a, b, file.getFullPathName(), yes);
            }
            while (rack.takeWindow (slot, yes))
            {
                PluginRack::whereIs (slot, kind, a, b);
                juce::OSCMessage window ("/fuzzy/proto/plugin/window");
                window.addInt32 (kind);
                window.addInt32 (a);
                window.addInt32 (b);
                window.addInt32 (yes ? 1 : 0);
                sendUi (window);
            }
        }
        if (windowRules)                                  // W1 : fenetres gardees pretes
            rack.setWindowRules (windowRules->first, windowRules->second);
        rack.trimWindows();
        if (keysInOthers)                                 // FX1a
            rack.setKeysInOthers (*keysInOthers);
        rack.tickKeys();
        engine.prepareKeys();                             // SC1
        rack.tickBypass ([&] (int chain, int k)           // BYP1 : le bouton de la fenetre : l'appli coupe ou rallume l'effet
        {
            juce::OSCMessage ask ("/fuzzy/proto/fx/bypass/ask");
            ask.addInt32 (chain);
            ask.addInt32 (k);
            sendUi (ask);
        });
        for (const auto& names : keyNames)
        {
            auto& all = fuzzyfx::places();
            all.groups[(size_t) names.first] = names.second[0];
            for (int p = 0; p < 16; ++p)
                all.pads[(size_t) (names.first * 16 + p)] = names.second[p + 1];
            ++all.version;
        }
        if (askWindows)
        {
            juce::OSCMessage kept ("/fuzzy/proto/plugin/windows");
            kept.addInt32 (rack.keptWindows());
            kept.addInt32 ((int) (fzproc::ownMemory() / 1000000));
            kept.addInt32 ((int) (rack.separateMemory() / 1000000));
            sendUi (kept);
        }
        if (engine.sampleRate != pluginRate)              // nouvelle frequence : plugins prepares de nouveau (P1a)
        {
            pluginRate = engine.sampleRate;
            rack.reprepare (pluginRate, std::max (4096, engine.bufferSize));
        }
        for (const auto& [tag, pad] : pluginEdits)        // fenetre du plugin
        {
            static const char* names[] { "A", "B", "C", "D", "E", "F", "G", "H", "A2", "B2", "C2", "D2", "E2", "F2", "G2", "H2" };
            rack.openEditor (tag * 16 + pad - 1, juce::String (names[tag & 15]) + "-" + juce::String (pad).paddedLeft ('0', 2));
        }
        // --- V6z : parametres des plugins ------------------------------------------------
        for (const auto& r : paramSets)                   // changer un parametre (encodeur de la Maschine)
        {
            const int slot = PluginRack::slotOf (r.kind, r.a, r.b);
            PluginRack::ParamInfo info;
            if (slot < 0 || ! rack.setParam (slot, r.index, r.value) || ! rack.paramInfo (slot, r.index, info))
                continue;
            juce::OSCMessage done ("/fuzzy/proto/param");     // kind, a, b, index, valeur, texte
            done.addInt32 (r.kind);
            done.addInt32 (r.a);
            done.addInt32 (r.b);
            done.addInt32 (r.index);
            done.addFloat32 (info.value);
            done.addString (info.text);
            sendUi (done);
        }
        for (const auto& r : paramGets)                   // une page de parametres
        {
            const int slot = PluginRack::slotOf (r[0], r[1], r[2]);
            const int total = slot < 0 ? -1 : rack.paramCount (slot);
            juce::OSCMessage page ("/fuzzy/proto/params");    // kind, a, b, total (-1 : pas de plugin), premier, puis (nom, valeur, texte, crans) x n
            page.addInt32 (r[0]);
            page.addInt32 (r[1]);
            page.addInt32 (r[2]);
            page.addInt32 (total);
            page.addInt32 (r[3]);
            for (int k = 0; k < juce::jlimit (0, 16, r[4]); ++k)
            {
                PluginRack::ParamInfo info;
                if (! rack.paramInfo (slot, r[3] + k, info))
                    break;
                page.addString (info.name);
                page.addFloat32 (info.value);
                page.addString (info.text);
                page.addInt32 (info.steps);
            }
            sendUi (page);
        }
        for (int slot = 0, index = 0; rack.takeTouched (slot, index); )   // touche dans la fenetre du plugin (LEARN)
        {
            PluginRack::ParamInfo info;
            if (! rack.paramInfo (slot, index, info))
                continue;
            int kind = 0, a = 0, b = 0;
            PluginRack::whereIs (slot, kind, a, b);
            juce::OSCMessage touched ("/fuzzy/proto/params/touched");   // kind, a, b, index, nom, valeur, texte
            touched.addInt32 (kind);
            touched.addInt32 (a);
            touched.addInt32 (b);
            touched.addInt32 (index);
            touched.addString (info.name);
            touched.addFloat32 (info.value);
            touched.addString (info.text);
            sendUi (touched);
        }
        for (const auto& r : pluginSaves)                 // etat du plugin -> .fzplugin (enregistrement du projet)
        {
            const bool ok = rack.save (r.tag * 16 + r.pad - 1, juce::File (r.path));
            juce::OSCMessage done ("/fuzzy/proto/plugin/saved");   // groupe, son, fichier, 1 = ok
            done.addInt32 (r.tag);
            done.addInt32 (r.pad);
            done.addString (r.path);
            done.addInt32 (ok ? 1 : 0);
            sendUi (done);
        }
        // --- Effets en insert (V5b) -----------------------------------------------------
        // Nom d'une chaine : "A".."H2", "MASTER", ou un son "A-05" (V5g)
        static const char* groupNames[] { "A", "B", "C", "D", "E", "F", "G", "H", "A2", "B2", "C2", "D2", "E2", "F2", "G2", "H2" };
        const auto chainName = [&] (int chain) -> juce::String
        {
            if (chain >= 0 && chain < 16) return groupNames[chain];
            if (chain == PluginRack::kMasterChain) return "MASTER";
            const int snd = chain - PluginRack::kSoundChainBase;
            if (snd >= 0 && snd < 256)
                return juce::String (groupNames[snd / 16]) + "-" + juce::String (snd % 16 + 1).paddedLeft ('0', 2);
            const int track = chain - PluginRack::kMultiChainBase;      // V6a1 : piste de l'onglet Multi
            if (track >= 0 && track < PluginRack::kMultiTracks)
                return "AUDIO " + juce::String (track + 1);
            const int bus = chain - PluginRack::kBusChainBase;          // BUS1
            if (bus >= 0 && bus < PluginRack::kBuses)
                return "BUS " + juce::String (bus + 1);
            return "?";
        };
        for (const auto& r : fxSets)                      // charger ou retirer un effet
        {
            if (! PluginRack::validFx (r.tag, r.pad)) continue;
            if (r.tag >= PluginRack::kSoundChainBase && r.path.isNotEmpty())
                engine.ensureSoundBus (r.tag - PluginRack::kSoundChainBase);   // V5g : son avec effets
            const int slot = PluginRack::fxSlot (r.tag, r.pad);
            juce::String name, error;
            bool later = false;                           // P3d
            rack.closeEditor (slot);                      // la fenetre de l'ancien effet se ferme
            if (r.path.isEmpty())
                rack.clear (slot);
            else
                error = rack.openSoon (slot, juce::File (r.path), engine.sampleRate, std::max (4096, engine.bufferSize), name, later);
            if (! later)
                pluginOpened (slot, name, error);
        }
        for (const auto& b : fxBypass)
            if (PluginRack::validFx (b[0], b[1]))
                rack.setBypass (PluginRack::fxSlot (b[0], b[1]), b[2] != 0);
        for (const auto& r : pluginSyncs)                 // P2 : apres les chargements demandes avant ou en meme temps
            rack.setSync (PluginRack::slotOf (r[0], r[1], r[2]), r[3] != 0);
        for (const auto& [chain, off] : fxChainOff)       // V5d : bouton FX du groupe / du master
            rack.setChainOff (chain, off != 0);
        for (const auto& m : fxMoves)                     // V5d : nouvel ordre des effets
            rack.moveFx (m[0], m[1], m[2]);
        for (const auto& [chain, k] : fxEdits)            // fenetre de l'effet
            if (PluginRack::validFx (chain, k))
                rack.openEditor (PluginRack::fxSlot (chain, k), chainName (chain) + " FX " + juce::String (k + 1));
        for (const auto& r : fxSaves)                     // etat de l'effet -> .fzplugin (projet)
        {
            const bool ok = PluginRack::validFx (r.tag, r.pad) && rack.save (PluginRack::fxSlot (r.tag, r.pad), juce::File (r.path));
            juce::OSCMessage done ("/fuzzy/proto/fx/saved");   // chaine, effet, fichier, 1 = ok
            done.addInt32 (r.tag);
            done.addInt32 (r.pad);
            done.addString (r.path);
            done.addInt32 (ok ? 1 : 0);
            sendUi (done);
        }
        for (const auto& r : loopReqs)
            bank.setLoop (r.tag, r.pad, r.loop);
        for (const auto& r : reverseReqs)
        {
            const Sample* now = bank.get (r.tag, r.pad);
            const bool again = now != nullptr && (now->disk != nullptr) == r.on && bank.reversed (r.tag, r.pad) != r.on;   // D2 : a l'envers : en memoire
            if (again && r.on)
                loadPad (sourceOf (r.tag, r.pad), true);
            bank.setReverse (r.tag, r.pad, r.on);
            if (again && ! r.on && clips.fromDisk && sourceOf (r.tag, r.pad).maxSeconds > 30
                && (double) now->size() * now->data.getNumChannels() * sizeof (float) > clips.overBytes)
                loadPad (sourceOf (r.tag, r.pad));
        }
        for (const auto& r : audioModeReqs)               // V5f : modes Audio et Audio SP
            bank.setAudio (r.tag, r.pad, r.on);
        for (const auto& r : muteReqs)                    // V5i : Mute / Solo pendant la lecture
            bank.setMuted (r.tag, r.pad, r.on);
        if (convertReq)                                  // D3
        {
            if (convertReq->id > 0)
                converter.start (convertReq->id, juce::File (convertReq->from), juce::File (convertReq->to), convertReq->bits, convertReq->comment);
            else
                converter.stop();
        }
        if (const auto s = converter.status(); s.state != WavConverter::idle && juce::Time::getMillisecondCounter() - convertSaid > 100)
        {
            convertSaid = juce::Time::getMillisecondCounter();
            juce::OSCMessage told ("/fuzzy/proto/convert");   // numero, etat (1 en cours, 2 fini, 3 rate), avancement, plus fort, erreur
            told.addInt32 (s.id);
            told.addInt32 (s.state);
            told.addFloat32 (s.progress);
            told.addFloat32 (s.peak);
            told.addString (s.error);
            sendUi (told);
        }
        if (renderReq)                                   // ED1
        {
            if (renderReq->id > 0)
                renderer.start (std::move (*renderReq));
            else
                renderer.stop();
            renderSaid = 0;
        }
        if (const auto s = renderer.status(); s.state != SoundRenderer::idle && juce::Time::getMillisecondCounter() - renderSaid > (s.state == SoundRenderer::working ? 100u : 400u))
        {
            renderSaid = juce::Time::getMillisecondCounter();
            juce::OSCMessage told ("/fuzzy/proto/sound/render");   // numero, etat (1 en cours, 2 fini, 3 rate), avancement, gain, erreur
            told.addInt32 (s.id);
            told.addInt32 (s.state);
            told.addFloat32 (s.progress);
            told.addFloat32 (s.gain);
            told.addString (s.error);
            sendUi (told);
        }
        if (diskReq)                                     // D1 : les blocs qui changent de place sont relus (avant les nouveaux)
        {
            std::vector<ClipRequest> again;
            for (const auto& [slot, path] : clips.setDisk (diskReq->first, diskReq->second))
                again.push_back ({ slot, path });
            clipReqs.insert (clipReqs.begin(), again.begin(), again.end());
            for (int i = 0; i < 256; ++i)                // D2 : les pads aussi
                if (const Sample* s = bank.get (i / 16, i % 16 + 1))
                    if (const auto from = sourceOf (i / 16, i % 16 + 1); from.path.isNotEmpty() && from.maxSeconds > 30 && ! bank.reversed (i / 16, i % 16 + 1)
                        && (s->disk != nullptr) != clips.fromDisk
                        && (s->disk != nullptr || (double) s->size() * s->data.getNumChannels() * sizeof (float) > clips.overBytes))
                        loadPad (from);
        }
        for (const auto& r : clipReqs)                   // V6a : blocs de l'onglet Multi
        {
            if (r.path.isEmpty())
            {
                clips.free (r.slot);
                continue;
            }
            const juce::String error = clips.load (formats, r.slot, r.path);
            std::printf ("Bloc %d %s : %s\n", r.slot, juce::File (r.path).getFileName().toRawUTF8(),
                         error.isEmpty() ? "ok" : error.toRawUTF8());
            // emplacement, fichier, duree (s), erreur, puis 256 crêtes pour le dessin
            juce::OSCMessage reply ("/fuzzy/proto/clip/loaded");
            reply.addInt32 (r.slot);
            reply.addString (r.path);
            reply.addFloat32 ((float) clips.seconds (r.slot));
            reply.addString (error);
            if (const Sample* smp = clips.get (r.slot))
                for (const float p : samplePeaks (*smp, 256))
                    reply.addFloat32 (p);
            sendUi (reply);
        }
        for (const auto& [slot, first] : waveReqs)       // S2b : emplacement, fichier, premiere crête, nombre total, crêtes
            if (const Sample* smp = clips.get (slot))
            {
                juce::OSCMessage reply ("/fuzzy/proto/clip/wave");
                reply.addInt32 (slot);
                reply.addString (clips.file (slot));
                reply.addInt32 (first);
                reply.addInt32 (waveTotal (*smp));
                reply.addBlob (waveBytes (*smp, first, kWaveChunk));
                sendUi (reply);
            }
        for (const auto& [tag, pad] : peakReqs)          // forme d'onde : duree (s) + 256 crêtes
        {
            juce::OSCMessage reply ("/fuzzy/proto/sample/peaks");
            reply.addInt32 (tag);
            reply.addInt32 (pad);
            const Sample* smp = bank.play (tag, pad);
            if (smp == nullptr && bank.zones (tag, pad))      // instrument : la zone proche du do central
                smp = bank.zones (tag, pad)->preview;
            if (smp == nullptr)
            {
                reply.addFloat32 (0);
                sendUi (reply);
                continue;
            }
            reply.addFloat32 ((float) (smp->size() / smp->rate));
            for (const float p : samplePeaks (*smp, 256))
                reply.addFloat32 (p);
            sendUi (reply);
        }
        if (audioReq)
        {
            applyAudio (audio, *audioReq);
            if (auto* d = audio.getCurrentAudioDevice())
                std::printf ("Sortie audio : %s, %.0f Hz, tampon %d\n", d->getName().toRawUTF8(),
                             d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples());
            loops = 9;                                    // etat renvoye tout de suite
        }
        if (midiReq)
        {
            midi.configure (midiReq->input, midiReq->output, midiReq->clock, midiReq->transport, midiReq->thru, midiReq->noEcho);
            loops = 9;
        }

        // Vumetres, 20 fois par seconde (seulement quand il y a du son, ou pour revenir a zero)
        if (uiConnected)
        {
            juce::OSCMessage mt ("/fuzzy/proto/meters");
            bool any = false;
            for (auto& m : engine.meters)
            {
                const float v = m.exchange (0.0f);
                any |= v > 0.0005f;
                mt.addFloat32 (v);
            }
            if (any || metersWereOn)
                sendUi (mt);
            metersWereOn = any;
            // Les 256 sons (groupe x 16 + pad - 1) : /fuzzy/proto/soundmeters
            juce::OSCMessage ms ("/fuzzy/proto/soundmeters");
            bool anySound = false;
            for (auto& m : engine.soundMeters)
            {
                const float v = m.exchange (0.0f);
                anySound |= v > 0.0005f;
                ms.addFloat32 (v);
            }
            if (anySound || soundMetersWereOn)
                sendUi (ms);
            soundMetersWereOn = anySound;
            // V6g : les 16 pistes du Multi : /fuzzy/proto/multimeters
            juce::OSCMessage mm ("/fuzzy/proto/multimeters");
            bool anyMulti = false;
            for (auto& m : engine.multiMeters)
            {
                const float v = m.exchange (0.0f);
                anyMulti |= v > 0.0005f;
                mm.addFloat32 (v);
            }
            mm.addFloat32 (engine.tracksMeter.exchange (0.0f));   // AV1 : la 17e : toutes ensemble
            if (const auto t = clips.disk.totals(); true)    // D1 : fichiers, Mo gagnes, retard (ms), introuvables, compresses gardes en memoire
            {
                juce::OSCMessage md ("/fuzzy/proto/disk");
                md.addInt32 (t.files);
                md.addFloat32 ((float) std::round (t.saved / (1024 * 1024)));
                md.addInt32 (t.lateMs);
                md.addString (t.lost.joinIntoString ("\n"));
                auto packed = clips.compressedInMemory();
                for (const auto& s : bank.sources)   // D2
                    if (s.compressed > 0)
                        packed.addIfNotAlreadyThere (ClipBank::packedLine (s.path, s.compressed));
                juce::String lines;                  // un message UDP a une taille limitee sur Mac (9 216 octets)
                for (const auto& line : packed)
                    if (lines.getNumBytesAsUTF8() + line.getNumBytesAsUTF8() < 7000)
                        lines += (lines.isEmpty() ? "" : "\n") + line;
                md.addString (lines);
                const juce::String now = juce::String (t.files) + " " + juce::String ((int) md[1].getFloat32() / 8) + " " + juce::String (t.lateMs) + " " + md[3].getString() + " " + md[4].getString();
                if (now != std::exchange (diskSaid, now))
                    sendUi (md);
            }
            if (anyMulti || multiMetersWereOn)
                sendUi (mm);
            multiMetersWereOn = anyMulti;
            juce::OSCMessage mb ("/fuzzy/proto/busmeters");   // BUS1 : les 4 bus
            bool anyBus = false;
            for (auto& m : engine.busMeters)
            {
                const float v = m.exchange (0.0f);
                anyBus |= v > 0.0005f;
                mb.addFloat32 (v);
            }
            if (anyBus || busMetersWereOn)
                sendUi (mb);
            busMetersWereOn = anyBus;
        }

        // Etat pour l'interface, deux fois par seconde
        if (++loops >= 10 && uiConnected)
        {
            loops = 0;
            juce::StringArray outputs, inputs;
            if (auto* type = audio.getCurrentDeviceTypeObject())
            {
                if (++rescans % 4 == 0)
                    type->scanForDevices();               // carte branchee / debranchee (toutes les 2 s)
                outputs = type->getDeviceNames (false);
                inputs = type->getDeviceNames (true);
            }
            auto* d = audio.getCurrentAudioDevice();
            juce::OSCMessage a ("/fuzzy/proto/audio/state");
            a.addString (d ? d->getName() : juce::String());
            a.addFloat32 (d ? (float) d->getCurrentSampleRate() : 0.0f);
            a.addInt32 (d ? d->getCurrentBufferSizeSamples() : 0);
            a.addFloat32 (d && d->getCurrentSampleRate() > 0
                          ? (float) ((d->getCurrentBufferSizeSamples() + d->getOutputLatencyInSamples())
                                     / d->getCurrentSampleRate() * 1000.0) : 0.0f);
            a.addInt32 (d ? d->getXRunCount() : -1);
            a.addString (outputs.joinIntoString ("\n"));
            juce::Array<int> rates;
            if (d) for (double r : d->getAvailableSampleRates()) rates.add ((int) r);
            a.addString (joinInts (rates));
            a.addString (d ? joinInts (d->getAvailableBufferSizes()) : juce::String());
            a.addString (inputs.joinIntoString ("\n"));
            a.addFloat32 ((float) (audio.getCpuUsage() * 100.0));    // charge du calcul audio (%)
            a.addString (d ? d->getOutputChannelNames().joinIntoString ("\n") : juce::String());   // E3 : ses sorties
            sendUi (a);

            juce::OSCMessage m ("/fuzzy/proto/midi/state");
            midi.closeMissing();
            m.addString (MidiBridge::inputNames().joinIntoString ("\n"));
            m.addString (MidiBridge::outputNames().joinIntoString ("\n"));
            m.addString (midi.inputName());
            m.addString (midi.outputName());
            m.addInt32 (midi.inCount.load());
            m.addInt32 (midi.outCount.load());
            m.addFloat32 ((float) midi.receivedBpm());
            sendUi (m);
        }

        const int h = engine.hits.load();
        if (h == seen || quiet) continue;
        seen = h;
        auto* d = audio.getCurrentAudioDevice();
        if (d == nullptr) continue;
        const double sr = d->getCurrentSampleRate();
        const double wait = engine.lastWaitMs.load();
        // Estimation : attente dans le programme + un tampon + latence de sortie de la carte son
        const double total = wait + (d->getCurrentBufferSizeSamples() + d->getOutputLatencyInSamples()) / sr * 1000.0;
        // "decrochages" : nombre de fois ou l'ordinateur n'a pas fourni le son a temps
        // (-1 = information non disponible sur cette carte son)
        std::printf ("PAD %2d  velocite %3d  | dans le programme %4.1f ms | total estime %4.1f ms"
                     " | decrochages %d\n",
                     engine.lastPad.load(), engine.lastVelocity.load(), wait, total,
                     d->getXRunCount());
        std::fflush (stdout);
    }

    if (reader.joinable()) reader.join();
    audio.removeAudioCallback (&engine);
    audio.closeAudioDevice();
    clips.disk.stop();                               // D1
    if (dev != nullptr) hid_close (dev);
    hid_exit();
    std::puts ("\nArrete.");
    std::fflush (stdout);
    std::_Exit (0);   // sans decharger les plugins un par un (certains plantent a ce moment-la)
}
