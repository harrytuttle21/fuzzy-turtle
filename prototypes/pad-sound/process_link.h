// Fuzzy Turtle - P3 (23/12) : un plugin dans un processus a part (un « assistant »).
//
// L'assistant est le meme programme que le moteur, lance avec --plugin-host. Les deux partagent un petit bloc de memoire :
// le moteur y pose sa demande (« calcule ce bloc »), reveille l'assistant, et attend sa reponse, mais jamais plus longtemps
// que prevu : un assistant lent, bloque ou plante ne retient pas le son des autres.
//
// Reveil : os_sync_wait_on_address (macOS 14.4 et plus, memoire partagee entre processus), futex sous Linux. Sinon : de
// tres courtes siestes (macOS plus ancien). Rien ici n'alloue de memoire ni ne prend de verrou : utilisable du fil audio.
#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#if defined (__APPLE__)
 #include <dlfcn.h>
 #include <mach/mach.h>
#else
 #include <linux/futex.h>
 #include <sys/syscall.h>
#endif

extern char** environ;

namespace fzproc
{
using Word = std::atomic<std::uint32_t>;
static_assert (Word::is_always_lock_free && sizeof (Word) == 4);

inline double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }

// ------------------------------------------------------------ attendre / reveiller
#if defined (__APPLE__)
// Cherchees a l'execution : le moteur se compile aussi avec un SDK plus ancien, et demarre sur un macOS plus ancien
struct AppleWait
{
    int (*wait) (void*, std::uint64_t, std::size_t, std::uint32_t, std::uint32_t, std::uint64_t) = nullptr;
    int (*wake) (void*, std::size_t, std::uint32_t) = nullptr;
    static constexpr std::uint32_t kShared = 1, kMachClock = 32;   // OS_SYNC_..._SHARED, OS_CLOCK_MACH_ABSOLUTE_TIME
    AppleWait()
    {
        wait = reinterpret_cast<decltype (wait)> (dlsym (RTLD_DEFAULT, "os_sync_wait_on_address_with_timeout"));
        wake = reinterpret_cast<decltype (wake)> (dlsym (RTLD_DEFAULT, "os_sync_wake_by_address_any"));
        std::uint32_t probe = 0;                     // essai : 1 ms sans reveil doit finir par « temps ecoule »
        if (wait == nullptr || wake == nullptr || wait (&probe, 0, 4, kShared, kMachClock, 1000000) >= 0 || errno != ETIMEDOUT)
            wait = nullptr;
    }
    static const AppleWait& get() { static const AppleWait w; return w; }
};
#endif

inline const char* waitMethod()
{
   #if defined (__APPLE__)
    return AppleWait::get().wait != nullptr ? "os_sync" : "short sleeps";
   #else
    return "futex";
   #endif
}

inline void wake (Word& w)
{
   #if defined (__APPLE__)
    if (const auto& a = AppleWait::get(); a.wait != nullptr)
        a.wake (&w, 4, AppleWait::kShared);
   #else
    syscall (SYS_futex, reinterpret_cast<std::uint32_t*> (&w), FUTEX_WAKE, 1, nullptr, nullptr, 0);
   #endif
}

inline void relax()
{
   #if defined (__x86_64__)
    __builtin_ia32_pause();
   #elif defined (__aarch64__)
    __asm__ __volatile__ ("yield");
   #endif
}

// Attend que `w` ne vaille plus `old`. Faux si `ms` est passe. spinMs : d'abord regarder sans dormir (plus vif, mais occupe un coeur)
inline bool waitChange (Word& w, std::uint32_t old, double ms, double spinMs = 0)
{
    const double start = nowMs(), end = start + ms, spinEnd = start + std::min (ms, spinMs);
    while (w.load (std::memory_order_acquire) == old)
    {
        const double now = nowMs();
        if (now >= end)
            return false;
        if (now < spinEnd)
        {
            for (int k = 0; k < 32; ++k)
                relax();
            continue;
        }
        const auto ns = (std::uint64_t) std::max (1000.0, (end - now) * 1.0e6);
       #if defined (__APPLE__)
        if (const auto& a = AppleWait::get(); a.wait != nullptr)
            a.wait (&w, old, 4, AppleWait::kShared, AppleWait::kMachClock, ns);
        else
            std::this_thread::sleep_for (std::chrono::microseconds (20));
       #else
        const timespec t { (time_t) (ns / 1000000000ull), (long) (ns % 1000000000ull) };
        syscall (SYS_futex, reinterpret_cast<std::uint32_t*> (&w), FUTEX_WAIT, old, &t, nullptr, 0);
       #endif
    }
    return true;
}

// ------------------------------------------------------------ memoire partagee
constexpr std::uint32_t kMagic = 0x465a5033;         // « FZP3 »
constexpr int kMaxFrames = 8192;
enum State : std::uint32_t { Starting, Ready, Quit };

struct Shared
{
    std::uint32_t magic = kMagic;
    alignas (64) Word request { 0 };                 // moteur : un bloc de plus a calculer
    alignas (64) Word reply { 0 };                   // assistant : le dernier bloc calcule
    alignas (64) Word state { Starting };
    Word playing { 0 };                              // essai : jouer des notes
    std::atomic<std::uint32_t> frames { 0 }, opened { 0 }, failed { 0 }, opening { 0 };
    std::atomic<double> rate { 48000 }, workMs { 0 }, openMs { 0 };
    std::atomic<std::int64_t> memory { 0 };          // octets
    std::atomic<double> cpuSeconds { 0 };
    char error[256] {};                              // ecrit avant `failed`
    float audio[2][kMaxFrames] {};
};

template <typename Data>                             // Data : commence par `magic`
class RegionOf
{
public:
    ~RegionOf() { if (data != nullptr) munmap (data, sizeof (Data)); }
    RegionOf() = default;
    RegionOf (const RegionOf&) = delete;
    RegionOf& operator= (const RegionOf&) = delete;

    bool create (const std::string& name)
    {
        shm_unlink (name.c_str());
        const int fd = shm_open (name.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
        if (fd < 0 || ftruncate (fd, (off_t) sizeof (Data)) != 0 || ! map (fd))
            return false;
        new (data) Data;
        return true;
    }
    bool open (const std::string& name)
    {
        const int fd = shm_open (name.c_str(), O_RDWR, 0600);
        shm_unlink (name.c_str());                   // les deux l'ont : le nom ne sert plus, rien ne reste apres eux
        return fd >= 0 && map (fd) && data->magic == kMagic;
    }
    Data* data = nullptr;

private:
    bool map (int fd)
    {
        void* p = mmap (nullptr, sizeof (Data), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        ::close (fd);
        if (p == MAP_FAILED)
            return false;
        mlock (p, sizeof (Data));                  // le fil audio ne doit pas attendre le disque
        data = static_cast<Data*> (p);
        return true;
    }
};
using Region = RegionOf<Shared>;

// Memoire de ce processus (Mac : la meme valeur que le Moniteur d'activite)
inline std::int64_t ownMemory()
{
   #if defined (__APPLE__)
    task_vm_info_data_t info {};
    mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
    return task_info (mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t> (&info), &n) == KERN_SUCCESS ? (std::int64_t) info.phys_footprint : 0;
   #else
    for (const auto& line : juce::StringArray::fromLines (juce::File ("/proc/self/smaps_rollup").loadFileAsString()))
        if (line.startsWith ("Pss:"))
            return line.retainCharacters ("0123456789").getLargeIntValue() * 1024;
    return 0;
   #endif
}
inline double ownCpuSeconds()
{
    rusage u {};
    getrusage (RUSAGE_SELF, &u);
    return (double) (u.ru_utime.tv_sec + u.ru_stime.tv_sec) + (double) (u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1.0e6;
}

// ------------------------------------------------------------ un processus lance par le moteur
class Process
{
public:
    // Son bavardage est jete ; `channel` (P3b) : une prise qu'il trouvera au numero 3
    bool spawn (std::vector<std::string> words, int channel = -1)
    {
        std::vector<char*> args;
        for (auto& w : words)
            args.push_back (w.data());
        args.push_back (nullptr);
        posix_spawn_file_actions_t files;            // le bavardage des plugins ne va pas dans notre reponse
        posix_spawn_file_actions_init (&files);
        posix_spawn_file_actions_addopen (&files, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen (&files, 1, "/dev/null", O_WRONLY, 0);
        if (channel >= 0)
            posix_spawn_file_actions_adddup2 (&files, channel, 3);
        posix_spawnattr_t how;
        posix_spawnattr_init (&how);
        // Rien d'autre du moteur ne passe chez lui (port OSC, Maschine...) : sinon il les garderait apres un plantage
       #if defined (__APPLE__)
        posix_spawn_file_actions_addinherit_np (&files, 2);
        posix_spawnattr_setflags (&how, POSIX_SPAWN_CLOEXEC_DEFAULT);
       #elif defined (__GLIBC__) && __GLIBC_PREREQ (2, 34)
        posix_spawn_file_actions_addclosefrom_np (&files, channel >= 0 ? 4 : 3);
       #endif
        const int bad = posix_spawn (&pid, words[0].c_str(), &files, &how, args.data(), environ);
        posix_spawn_file_actions_destroy (&files);
        posix_spawnattr_destroy (&how);
        if (bad != 0)
            pid = -1;
        return bad == 0;
    }

    // Toujours la ? (sinon : plante ou parti ; `ended` garde la raison)
    bool alive()
    {
        if (pid > 0 && waitpid (pid, &ended, WNOHANG) == pid)
            pid = -1;
        return pid > 0;
    }

    // Lui laisse `ms` pour partir seul (sans fermer ses plugins), puis l'arrete
    void finish (int ms = 400)
    {
        for (int k = 0; k < ms / 5 && alive(); ++k)
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        if (pid > 0)
        {
            kill (pid, SIGKILL);
            waitpid (pid, &ended, 0);
            pid = -1;
        }
    }

    pid_t pid = -1;
    int ended = 0;
};

inline std::string newName()                         // nom d'une memoire partagee (31 lettres au plus sur Mac)
{
    static std::atomic<int> count { 0 };
    return "/fz" + std::to_string (getpid()) + "." + std::to_string (++count);
}

// ------------------------------------------------------------ un assistant de la mesure (P3a), vu du moteur
class Helper : public Process
{
public:
    ~Helper() { stop(); }

    bool start (const juce::String& program, const juce::StringArray& extra, double rate, int frames)
    {
        name = newName();
        if (! region.create (name))
            return false;
        region.data->rate.store (rate);              // avant de le lancer : il les lit en premier
        region.data->frames.store ((std::uint32_t) frames);
        std::vector<std::string> words { program.toStdString(), "--plugin-host", name };
        for (const auto& e : extra)
            words.push_back (e.toStdString());
        return spawn (std::move (words));
    }

    void stop()
    {
        if (region.data != nullptr)
            region.data->state.store (Quit);
        finish();
        if (! name.empty())
            shm_unlink (name.c_str());
        name.clear();
    }

    // --- fil audio : demander un bloc, puis attendre la reponse
    bool ask (int frames)
    {
        Shared& s = *region.data;
        const auto last = s.request.load (std::memory_order_relaxed);
        if (s.reply.load (std::memory_order_acquire) != last)
            return false;                            // le bloc d'avant n'est pas fini : il saute celui-ci
        s.frames.store ((std::uint32_t) std::min (frames, kMaxFrames), std::memory_order_relaxed);
        s.request.store (last + 1, std::memory_order_release);
        wake (s.request);
        return true;
    }
    bool answered (double ms, double spinMs = 0)
    {
        Shared& s = *region.data;
        const auto want = s.request.load (std::memory_order_relaxed);
        return waitChange (s.reply, want - 1, ms, spinMs);
    }

    Region region;
    juce::String label;                              // les plugins qu'il a ouverts

private:
    std::string name;
};

// ------------------------------------------------------------ P3b : les commandes (fil principal des deux cotes)
// Des paquets « longueur, type, numero, contenu » dans une prise. Le plus : si l'un des deux disparait, l'autre le sait
// tout de suite. Jamais utilisee par le fil audio.
struct Packet
{
    std::uint32_t type = 0, id = 0;
    juce::MemoryBlock data;
};

class Channel
{
public:
    explicit Channel (int socket = -1) : fd (socket) { quiet(); }
    ~Channel() { close(); }
    Channel (const Channel&) = delete;
    Channel& operator= (const Channel&) = delete;

    // Les deux bouts ; ils ne passent pas aux autres processus (sinon on ne saurait plus quand un bout disparait)
    static bool pair (int& mine, int& other)
    {
        int two[2];
        if (socketpair (AF_UNIX, SOCK_STREAM, 0, two) != 0)
            return false;
        mine = fcntl (two[0], F_DUPFD_CLOEXEC, 10);
        other = fcntl (two[1], F_DUPFD_CLOEXEC, 10);
        ::close (two[0]);
        ::close (two[1]);
        return mine >= 0 && other >= 0;
    }
    void set (int socket) { close(); fd = socket; quiet(); }
    void close() { if (fd >= 0) ::close (fd); fd = -1; }
    bool open() const { return fd >= 0; }

    // ms : temps laisse a l'autre pour prendre le paquet (il ne lit plus : faux, et la prise est fermee : elle serait bancale)
    bool send (std::uint32_t type, std::uint32_t id, const void* bytes, std::size_t size, int ms = 2000)
    {
        const std::uint32_t head[3] { (std::uint32_t) size, type, id };
        return write (head, sizeof (head), ms) && write (bytes, size, ms);
    }
    bool send (std::uint32_t type, std::uint32_t id = 0, const juce::MemoryOutputStream& body = juce::MemoryOutputStream()) { return send (type, id, body.getData(), body.getDataSize()); }

    // Attend au plus `ms` un paquet entier. Faux : rien (ou l'autre a disparu : open() devient faux)
    bool receive (Packet& out, int ms)
    {
        const double end = nowMs() + ms;
        while (true)
        {
            if (take (out))
                return true;
            if (fd < 0)
                return false;
            pollfd p { fd, POLLIN, 0 };
            const int left = (int) std::max (0.0, std::ceil (end - nowMs()));
            if (poll (&p, 1, left) <= 0)
            {
                if (nowMs() >= end)
                    return false;
                continue;
            }
            char some[65536];
            const auto n = ::recv (fd, some, sizeof (some), 0);
            if (n > 0)
                in.append (some, (std::size_t) n);
            else if (n == 0 || (errno != EINTR && errno != EAGAIN))
                close();
        }
    }

private:
    void quiet()                                     // un bout disparu : une erreur, pas la fin du programme (SIGPIPE)
    {
       #if defined (__APPLE__)
        const int on = 1;
        if (fd >= 0)
            setsockopt (fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof (on));
       #endif
    }
    bool take (Packet& out)
    {
        std::uint32_t head[3];
        if (in.getSize() < sizeof (head))
            return false;
        in.copyTo (head, 0, sizeof (head));
        if (in.getSize() < sizeof (head) + head[0])
            return false;
        out.type = head[1];
        out.id = head[2];
        out.data = juce::MemoryBlock (static_cast<const char*> (in.getData()) + sizeof (head), head[0]);
        in.removeSection (0, sizeof (head) + head[0]);
        return true;
    }
    bool write (const void* bytes, std::size_t size, int ms)
    {
        const double end = nowMs() + ms;
        auto* p = static_cast<const char*> (bytes);
        while (size > 0 && fd >= 0)
        {
           #if defined (__APPLE__)
            constexpr int flags = MSG_DONTWAIT;
           #else
            constexpr int flags = MSG_DONTWAIT | MSG_NOSIGNAL;
           #endif
            const auto n = ::send (fd, p, size, flags);
            if (n > 0)
            {
                p += n;
                size -= (std::size_t) n;
            }
            else if (n < 0 && errno != EINTR && errno != EAGAIN && errno != ENOBUFS)
                close();
            else if (nowMs() >= end)
                close();
            else
            {
                pollfd w { fd, POLLOUT, 0 };
                poll (&w, 1, 5);
            }
        }
        return size == 0 && fd >= 0;
    }

    int fd = -1;
    juce::MemoryBlock in;
};
} // namespace fzproc
