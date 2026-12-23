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
#include <signal.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/resource.h>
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

class Region
{
public:
    ~Region() { if (data != nullptr) munmap (data, sizeof (Shared)); }
    Region() = default;
    Region (const Region&) = delete;
    Region& operator= (const Region&) = delete;

    bool create (const std::string& name)
    {
        shm_unlink (name.c_str());
        const int fd = shm_open (name.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
        if (fd < 0 || ftruncate (fd, (off_t) sizeof (Shared)) != 0 || ! map (fd))
            return false;
        new (data) Shared;
        return true;
    }
    bool open (const std::string& name)
    {
        const int fd = shm_open (name.c_str(), O_RDWR, 0600);
        shm_unlink (name.c_str());                   // les deux l'ont : le nom ne sert plus, rien ne reste apres eux
        return fd >= 0 && map (fd) && data->magic == kMagic;
    }
    Shared* data = nullptr;

private:
    bool map (int fd)
    {
        void* p = mmap (nullptr, sizeof (Shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        ::close (fd);
        if (p == MAP_FAILED)
            return false;
        mlock (p, sizeof (Shared));                  // le fil audio ne doit pas attendre le disque
        data = static_cast<Shared*> (p);
        return true;
    }
};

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

// ------------------------------------------------------------ un assistant, vu du moteur
class Helper
{
public:
    ~Helper() { stop(); }

    bool start (const juce::String& program, const juce::StringArray& extra, double rate, int frames)
    {
        static std::atomic<int> count { 0 };
        name = "/fz" + std::to_string (getpid()) + "." + std::to_string (++count);   // 31 lettres au plus sur Mac
        if (! region.create (name))
            return false;
        region.data->rate.store (rate);              // avant de le lancer : il les lit en premier
        region.data->frames.store ((std::uint32_t) frames);
        std::vector<std::string> words { program.toStdString(), "--plugin-host", name };
        for (const auto& e : extra)
            words.push_back (e.toStdString());
        std::vector<char*> args;
        for (auto& w : words)
            args.push_back (w.data());
        args.push_back (nullptr);
        posix_spawn_file_actions_t files;            // le bavardage des plugins ne va pas dans notre reponse
        posix_spawn_file_actions_init (&files);
        posix_spawn_file_actions_addopen (&files, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen (&files, 1, "/dev/null", O_WRONLY, 0);
        const int bad = posix_spawn (&pid, words[0].c_str(), &files, nullptr, args.data(), environ);
        posix_spawn_file_actions_destroy (&files);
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

    void stop()
    {
        if (region.data != nullptr)
            region.data->state.store (Quit);
        if (pid > 0)
        {
            for (int k = 0; k < 20 && alive(); ++k)  // il s'arrete seul (sans fermer ses plugins) ; sinon 0,4 s plus tard
                std::this_thread::sleep_for (std::chrono::milliseconds (20));
            if (pid > 0)
            {
                kill (pid, SIGKILL);
                waitpid (pid, &ended, 0);
                pid = -1;
            }
        }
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
    pid_t pid = -1;
    int ended = 0;

private:
    std::string name;
};
} // namespace fzproc
