// SPDX-License-Identifier: GPL-3.0-or-later
// Heavy Weight as a native PengVIn mod (ABI v1): what Windows, ViceHook and Kerosene gave the addon, on PengVIn's host.
// Included at the end of heavy_weight.cpp, outside its namespace (it uses the addon's own functions).
//
//   - the fault guard behind HW_TRY: a SIGSEGV / SIGBUS handler in front of PengVIn's own, taking a fault only on a thread
//     with an armed guard, from the CPU, at an instruction in this library, the C / C++ runtimes or the game, and not a
//     write fault PengVIn may be watching for (as Kerosene's PengVIn port does it);
//   - ViceHook's nativeInit / nativePush64 / nativeCall and getGameBase, on host->natives and host->title_base;
//   - Kerosene's menu, on PengVIn's typed mod settings (Pause > Settings > PengVIn > Mods): toggles, numbers, lists and
//     buttons become settings, registered once when the mod starts (PengVIn allows no more later); pages that Kerosene
//     filled anew (the sliders of whoever is played) find the same setting again by their page and label;
//   - the mod's entry, tick and shutdown.
#include <dlfcn.h>
#include <link.h>
#include <csignal>
#include <ucontext.h>
#include <deque>
#include <mutex>
#include "pengvin_mod.h"

namespace hwpv {
const pengvin_host_api_t* g_host = nullptr;
std::string g_dataDir, g_modDir;

void hostLog(pengvin_log_level_t level, const char* text) {
    if (!g_host || !text) return;
    g_host->log(g_host->ctx, level, pengvin_utf8_t{reinterpret_cast<const uint8_t*>(text), strlen(text)});
}
std::string utf8(pengvin_utf8_t s) { return s.data && s.len ? std::string(reinterpret_cast<const char*>(s.data), s.len) : std::string(); }
pengvin_utf8_t view(const std::string& s) { return pengvin_utf8_t{reinterpret_cast<const uint8_t*>(s.data()), s.size()}; }
}  // namespace hwpv

// ============================================================================================
//  The fault guard (HW_TRY)
// ============================================================================================
thread_local HwGuard* volatile hw_scope __attribute__((tls_model("initial-exec"))) = nullptr;
HwGuard::HwGuard() noexcept : previous(hw_scope), armed(true) { hw_scope = this; }
HwGuard::~HwGuard() noexcept {
    armed = false;
    hw_scope = previous;
}

namespace hwpv {
struct Range { uintptr_t lo, hi; };
Range g_code[32];
int g_codeN = 0;
uintptr_t g_titleLo = 0, g_titleHi = 0;
struct sigaction g_prev[2];  // SIGSEGV, SIGBUS
bool g_guardOn = false;

[[noreturn]] __attribute__((force_align_arg_pointer, noinline)) void resume() { siglongjmp(hw_scope->state, 1); }
bool inCode(uintptr_t pc) {
    if (pc >= g_titleLo && pc < g_titleHi) return true;
    for (int i = 0; i < g_codeN; ++i)
        if (pc >= g_code[i].lo && pc < g_code[i].hi) return true;
    return false;
}
void chain(int sig, siginfo_t* info, void* uc) {
    const struct sigaction& p = g_prev[sig == SIGBUS];
    if (p.sa_flags & SA_SIGINFO) {
        if (reinterpret_cast<void*>(p.sa_sigaction) != reinterpret_cast<void*>(SIG_DFL) && reinterpret_cast<void*>(p.sa_sigaction) != reinterpret_cast<void*>(SIG_IGN)) return p.sa_sigaction(sig, info, uc);
    } else if (p.sa_handler != SIG_DFL && p.sa_handler != SIG_IGN) {
        return p.sa_handler(sig);
    }
    struct sigaction dfl{};
    dfl.sa_handler = SIG_DFL;
    sigaction(sig, &dfl, nullptr);  // nothing before us: the fault comes again on return, and ends the process
    if (!info || info->si_code <= 0) raise(sig);
}
void onFault(int sig, siginfo_t* info, void* ucv) {
    const int saved = errno;
    auto* uc = static_cast<ucontext_t*>(ucv);
    HwGuard* g = hw_scope;
    if (g && g->armed && info && uc && info->si_code > 0) {
        const bool write = uc->uc_mcontext.gregs[REG_ERR] & 2;
        const bool watched = write && ((sig == SIGSEGV && info->si_code == SEGV_ACCERR) || (sig == SIGBUS && info->si_code == BUS_ADRERR));
        if (!watched && inCode(uintptr_t(uc->uc_mcontext.gregs[REG_RIP]))) {
            g->armed = false;
            uc->uc_mcontext.gregs[REG_RIP] = greg_t(reinterpret_cast<uintptr_t>(&resume));
            errno = saved;
            return;
        }
    }
    chain(sig, info, ucv);
    errno = saved;
}
int collect(dl_phdr_info* info, size_t, void* self) {
    const char* name = info->dlpi_name ? info->dlpi_name : "";
    bool mine = false;
    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const auto& ph = info->dlpi_phdr[i];
        const uintptr_t lo = info->dlpi_addr + ph.p_vaddr;
        if (ph.p_type == PT_LOAD && uintptr_t(self) >= lo && uintptr_t(self) < lo + ph.p_memsz) mine = true;
    }
    const bool runtime = strstr(name, "/libc.so") || strstr(name, "/libstdc++.so") || strstr(name, "/libm.so") || strstr(name, "/libgcc_s.so");
    if (!mine && !runtime) return 0;
    for (int i = 0; i < info->dlpi_phnum && g_codeN < 32; ++i) {
        const auto& ph = info->dlpi_phdr[i];
        if (ph.p_type == PT_LOAD && (ph.p_flags & PF_X)) {
            const uintptr_t lo = info->dlpi_addr + ph.p_vaddr;
            g_code[g_codeN++] = {lo, lo + ph.p_memsz};
        }
    }
    return 0;
}
// Once, at the start. The library is pinned first, so the handler never points into code that is gone.
void installGuard() {
    if (g_guardOn) return;
    Dl_info self{};
    if (!dladdr(reinterpret_cast<void*>(&installGuard), &self) || !self.dli_fname || !dlopen(self.dli_fname, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE)) {
        hostLog(PENGVIN_LOG_WARN, "fault guard: the library could not be pinned: a fault in a guarded read ends the game");
        return;
    }
    g_titleLo = g_host->title_base, g_titleHi = g_titleLo + g_host->title_image_size;
    dl_iterate_phdr(collect, reinterpret_cast<void*>(&installGuard));
    const int sigs[2] = {SIGSEGV, SIGBUS};
    for (int i = 0; i < 2; ++i) {
        struct sigaction prev{};
        if (sigaction(sigs[i], nullptr, &prev)) continue;
        g_prev[i] = prev;
        struct sigaction act{};
        act.sa_sigaction = onFault;
        act.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER | (prev.sa_flags & SA_RESTART);
        act.sa_mask = prev.sa_mask;
        if (sigaction(sigs[i], &act, nullptr)) hostLog(PENGVIN_LOG_WARN, "fault guard: the signal handler could not be put in");
    }
    g_guardOn = true;
}
// Natives and PengVIn's own calls recover their faults themselves: no guard of ours around them.
struct Unguarded {
    HwGuard* saved;
    Unguarded() : saved(hw_scope) { hw_scope = nullptr; }
    ~Unguarded() { hw_scope = saved; }
};
}  // namespace hwpv

// ============================================================================================
//  Win32 stand-ins (pengvin/compat/windows.h)
// ============================================================================================
void InitializeCriticalSection(CRITICAL_SECTION* c) { c->lock = new std::mutex; }
void EnterCriticalSection(CRITICAL_SECTION* c) { static_cast<std::mutex*>(c->lock)->lock(); }
void LeaveCriticalSection(CRITICAL_SECTION* c) { static_cast<std::mutex*>(c->lock)->unlock(); }
BOOL CreateDirectoryA(const char* path, void*) { return mkdir(path, 0755) == 0; }
BOOL MoveFileExA(const char* from, const char* to, DWORD) { return rename(from, to) == 0; }
namespace hwpv {
struct Find { DIR* d; std::string dir, pattern; };
bool nextMatch(Find* f, WIN32_FIND_DATAA* out) {
    while (dirent* e = readdir(f->d)) {
        if (fnmatch(f->pattern.c_str(), e->d_name, FNM_CASEFOLD) != 0) continue;
        struct stat st{};
        const bool dir = stat((f->dir + "/" + e->d_name).c_str(), &st) == 0 && S_ISDIR(st.st_mode);
        out->dwFileAttributes = dir ? FILE_ATTRIBUTE_DIRECTORY : 0;
        snprintf(out->cFileName, sizeof out->cFileName, "%s", e->d_name);
        return true;
    }
    return false;
}
}  // namespace hwpv
HANDLE FindFirstFileA(const char* pattern, WIN32_FIND_DATAA* out) {
    const std::string p = pattern;
    const size_t slash = p.rfind('/');
    auto* f = new hwpv::Find{nullptr, slash == std::string::npos ? "." : p.substr(0, slash), slash == std::string::npos ? p : p.substr(slash + 1)};
    f->d = opendir(f->dir.c_str());
    if (!f->d || !hwpv::nextMatch(f, out)) {
        if (f->d) closedir(f->d);
        delete f;
        return INVALID_HANDLE_VALUE;
    }
    return f;
}
BOOL FindNextFileA(HANDLE h, WIN32_FIND_DATAA* out) { return h && h != INVALID_HANDLE_VALUE && hwpv::nextMatch(static_cast<hwpv::Find*>(h), out); }
BOOL FindClose(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE) return FALSE;
    auto* f = static_cast<hwpv::Find*>(h);
    closedir(f->d);
    delete f;
    return TRUE;
}
DWORD GetEnvironmentVariableA(const char* name, char* out, DWORD size) {
    const char* v = getenv(name);
    if (!v) return 0;
    snprintf(out, size, "%s", v);
    return DWORD(strlen(v));
}
BOOL SetEnvironmentVariableA(const char* name, const char* value) { return (value ? setenv(name, value, 1) : unsetenv(name)) == 0; }
void* VirtualAlloc(void*, size_t size, DWORD, DWORD protect) {
    if (protect != PAGE_READWRITE) return nullptr;  // (code is never made here: PengVIn places it)
    void* p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
}
// The mappings, read again when the last read is older than a quarter of a second (a scan asks for each region).
namespace hwpv {
struct Map { uintptr_t lo, hi; DWORD protect; };
std::mutex g_mapsLock;
std::vector<Map> g_maps;
ULONGLONG g_mapsAt = 0;
void readMaps() {
    std::vector<Map> m;
    if (FILE* f = fopen("/proc/self/maps", "re")) {
        char line[1024];
        while (fgets(line, sizeof line, f)) {
            unsigned long long lo = 0, hi = 0;
            char perms[8] = "";
            int at = 0;
            if (sscanf(line, "%llx-%llx %7s %*s %*s %*s %n", &lo, &hi, perms, &at) < 3) continue;
            const char* path = at > 0 ? line + at : "";
            const bool r = perms[0] == 'r', w = perms[1] == 'w', x = perms[2] == 'x';
            // devices (the GPU's memory) and the kernel's pages are never read
            const bool device = strncmp(path, "/dev/", 5) == 0 || strncmp(path, "[vvar", 5) == 0 || strncmp(path, "[vsyscall", 9) == 0;
            DWORD p = PAGE_NOACCESS;
            if (r && !device) p = x ? (w ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ) : (w ? PAGE_READWRITE : PAGE_READONLY);
            m.push_back({uintptr_t(lo), uintptr_t(hi), p});
        }
        fclose(f);
    }
    g_maps.swap(m);
    g_mapsAt = GetTickCount64();
}
}  // namespace hwpv
size_t VirtualQuery(const void* at, MEMORY_BASIC_INFORMATION* out, size_t size) {
    if (!out || size < sizeof *out) return 0;
    const uintptr_t a = reinterpret_cast<uintptr_t>(at);
    std::lock_guard<std::mutex> lock(hwpv::g_mapsLock);
    if (GetTickCount64() - hwpv::g_mapsAt > 250 || hwpv::g_maps.empty()) hwpv::readMaps();
    *out = MEMORY_BASIC_INFORMATION{};
    uintptr_t next = UINTPTR_MAX;
    for (const hwpv::Map& m : hwpv::g_maps) {
        if (a >= m.lo && a < m.hi) {
            out->BaseAddress = out->AllocationBase = reinterpret_cast<void*>(m.lo);
            out->RegionSize = m.hi - m.lo;
            out->State = MEM_COMMIT;
            out->Protect = out->AllocationProtect = m.protect;
            out->Type = MEM_MAPPED;  // (a search reads only the pages in memory: K32QueryWorkingSetEx)
            return sizeof *out;
        }
        if (m.lo > a && m.lo < next) next = m.lo;
    }
    if (a >= 0x800000000000ull) return 0;  // past user space
    out->BaseAddress = out->AllocationBase = const_cast<void*>(at);
    out->RegionSize = (next == UINTPTR_MAX ? 0x800000000000ull : next) - a;
    out->State = MEM_FREE;
    out->Protect = PAGE_NOACCESS;
    return sizeof *out;
}

// ============================================================================================
//  ViceHook's natives and the game's image, and the hooks
// ============================================================================================
namespace hwpv {
struct Call { uint64_t hash = 0; uint64_t args[32]; size_t n = 0; bool over = false; uint64_t result[16]; };
thread_local Call t_call;
}  // namespace hwpv
extern "C" void nativeInit(uint64_t id) { hwpv::t_call.hash = id, hwpv::t_call.n = 0, hwpv::t_call.over = false; }
extern "C" void nativePush64(uint64_t cell) {
    hwpv::Call& c = hwpv::t_call;
    if (c.n < 32) c.args[c.n++] = cell;
    else c.over = true;
}
extern "C" uint64_t* nativeCall() {
    hwpv::Call& c = hwpv::t_call;
    memset(c.result, 0, sizeof c.result);
    const pengvin_host_api_t* h = hwpv::g_host;
    if (!c.over && h && h->natives.on_script_thread()) {  // (natives are only for the script thread)
        hwpv::Unguarded off;
        h->natives.invoke(c.hash, c.args, c.n, c.result, 16);
    }
    return c.result;
}
extern "C" void* getGameBase() { return hwpv::g_host ? reinterpret_cast<void*>(hwpv::g_host->title_base) : nullptr; }

bool hw_pv_detour(uintptr_t target, const uint8_t* expected, size_t n, const void* detour, uintptr_t* trampoline) {
    const pengvin_host_api_t* h = hwpv::g_host;
    if (!h || !h->hooks.install_detour) return false;
    hwpv::Unguarded off;
    const bool ok = h->hooks.install_detour(h->hooks.ctx, target, expected, n, reinterpret_cast<uintptr_t>(detour), trampoline);
    if (!ok) {
        char b[160];
        snprintf(b, sizeof b, "PengVIn refused a hook at game+%llX", (unsigned long long)(target - h->title_base));
        hwpv::hostLog(PENGVIN_LOG_WARN, b);
    }
    return ok;
}
uintptr_t hw_pv_stub(const uint8_t* code, size_t n) {
    const pengvin_host_api_t* h = hwpv::g_host;
    if (!h || !h->hooks.alloc_near_stub) return 0;
    hwpv::Unguarded off;
    return h->hooks.alloc_near_stub(code, n);
}
bool hw_pv_readable(uintptr_t at, size_t n) {
    const pengvin_host_api_t* h = hwpv::g_host;
    if (!h || !h->memory.is_readable) return false;
    hwpv::Unguarded off;
    return h->memory.is_readable(at, n);
}

// PengVIn's saves interface: the levels of both, kept in the save itself.
namespace hwpv {
constexpr const char* kSaveData = "Save Game Data";  // the blob of a story save that is the save (its header is another)
pengvin_utf8_t lit(const char* s) { return pengvin_utf8_t{reinterpret_cast<const uint8_t*>(s), strlen(s)}; }
bool storySave(pengvin_utf8_t container, const pengvin_save_blobs_t* blobs, int& slot) {
    if (!g_pvLive.load() || !blobs) return false;
    slot = sarcSlot(utf8(container).c_str());
    return slot >= 0 && blobs->title_touches(blobs->ctx, lit(kSaveData));  // (the load menu reads the headers alone)
}
void onSaveRead(uintptr_t, pengvin_utf8_t container, const pengvin_save_blobs_t* blobs) {
    try {
        int slot = -1;
        if (!storySave(container, blobs, slot)) return;
        char b[256] = "";
        const int64_t n = blobs->read(blobs->ctx, lit(kStagesBlob), reinterpret_cast<uint8_t*>(b), sizeof b - 1);
        SavedStages in;
        if (n > 0 && n < int64_t(sizeof b)) b[n] = 0, stagesOf(b, in);
        pushSaveEvent(true, slot, false, in);
    } catch (...) {
    }
}
void onSaveWrite(uintptr_t, pengvin_utf8_t container, const pengvin_save_blobs_t* blobs) {
    try {
        int slot = -1;
        if (!storySave(container, blobs, slot)) return;
        const std::string now = stagesNow();
        if (!now.empty()) blobs->write(blobs->ctx, lit(kStagesBlob), reinterpret_cast<const uint8_t*>(now.data()), now.size());
        pushSaveEvent(false, slot, true);
    } catch (...) {
    }
}
}  // namespace hwpv
bool hw_pv_watch_saves() {
    const pengvin_host_api_t* h = hwpv::g_host;
    if (!h || h->size < offsetof(pengvin_host_api_t, saves) + sizeof h->saves || !h->saves.watch) return false;
    static uint64_t handle = 0;
    if (handle) return true;
    pengvin_save_watcher_t w{};
    w.size = sizeof w, w.on_read = hwpv::onSaveRead, w.on_write = hwpv::onSaveWrite;
    hwpv::Unguarded off;
    handle = h->saves.watch(h->saves.ctx, &w, 0);
    return handle != 0;
}

// ============================================================================================
//  Kerosene's menu, on PengVIn's mod settings
// ============================================================================================
namespace hwpv {
enum Kind { K_TOGGLE, K_INT, K_FLOAT, K_LIST, K_ACTION, K_INFO, K_LINK, K_HEADER };
struct Item {
    Kind kind;
    KeroMenu menu;
    std::string label, desc;
    int64_t imin = 0, imax = 0, istep = 1, iinit = 0;
    double fmin = 0, fmax = 0, fstep = 0, finit = 0;
    std::vector<std::string> options;
    void* fn = nullptr;
    void* user = nullptr;
    bool bound = true;
    bool saved = false;      // the setting is the user's own, kept between sessions (else it starts from its first value)
    pengvin_config_id_t id = 0;
    bool registered = false;
    std::vector<double> echoes;  // values we set ourselves, on their way back (PengVIn reports every set, in order)
    bool syncDirty = false;      // its value is still to go into PengVIn's setting (flushConfig)
    double syncValue = 0;
    // What the in-game menu (menu.inc) shows: the row as the addon last made it.
    double value = 0;        // the value now (a toggle 0/1, a list's index)
    double lo = 0, hi = 0, step = 1;
    std::string fmt;         // the addon's printf format of the value
    KeroMenu target = 0;     // a link's page
    bool visible = true;
};
std::vector<std::string> g_menus;  // KeroMenu n: g_menus[n - 1]
std::vector<Item> g_items;          // KeroItem n: g_items[n - 1]
std::vector<std::vector<KeroItem>> g_order;  // each page's rows as the addon filled it last (KeroMenu n: g_order[n - 1])
bool g_sealed = false;              // PengVIn takes no more settings
KeroTickFn g_tick = nullptr;
void* g_tickUser = nullptr;
bool g_editOn = false;              // "Edit Max Fat", "Edit Max Muscles" or "Edit Min Fat" (PengVIn has no page open to tell)
int g_editSet = 0;                  // which of them: FAT, MUSCLE, LEAN
pengvin_config_id_t g_editId[3] = {0, 0, 0};

Item* item(KeroItem i) { return i >= 1 && i <= g_items.size() ? &g_items[i - 1] : nullptr; }
std::string title(KeroMenu m) { return m >= 1 && m <= g_menus.size() ? g_menus[m - 1] : std::string(); }
// The words before a setting's label: which page it is on.
std::string prefix(KeroMenu m) {
    const std::string t = title(m);
    if (t == "Heavy Weight") return "";
    if (t == "Heavy Weight Tools") return "Tools: ";
    if (t == "Heavy Weight Clothes") return "Clothes: ";
    if (t == "Heavy Weight Max Fat") return "Max Fat: ";
    if (t == "Heavy Weight Max Muscles") return "Max Muscles: ";
    if (t == "Heavy Weight Min Fat") return "Min Fat: ";
    if (t == "Heavy Weight Stuffed Belly") return "Stuffed Belly: ";
    if (t == "Load Preset") {  // one for each editor, made in this order: Max Fat, Max Muscles, Min Fat
        int before = 0;
        for (KeroMenu i = 1; i < m; ++i) before += title(i) == t;
        return before == 0 ? "Max Fat: Load " : before == 1 ? "Max Muscles: Load " : "Min Fat: Load ";
    }
    return t + ": ";  // ("Fat: Chest and Belly", "Muscles: Legs and Arms", "Min Fat: ...", "Muscles: Skin Detail Texture")
}
std::string keyOf(const Item& it) {
    std::string k;
    const std::string text = prefix(it.menu) + it.label;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        // ("Extra Fat +1" and "Extra Fat -1" are two settings)
        if (c == '+' || (c == '-' && i + 1 < text.size() && isdigit(uint8_t(text[i + 1])))) {
            if (!k.empty() && k.back() != '_') k += '_';
            k += c == '+' ? "plus_" : "minus_";
            continue;
        }
        if (isalnum(uint8_t(c))) k += char(tolower(uint8_t(c)));
        else if (!k.empty() && k.back() != '_') k += '_';
    }
    while (!k.empty() && k.back() == '_') k.pop_back();
    return k.size() > 120 ? k.substr(0, 120) : k;
}
KeroItem find(KeroMenu menu, const char* label, Kind kind) {
    for (size_t i = 0; i < g_items.size(); ++i)
        if (g_items[i].menu == menu && g_items[i].kind == kind && g_items[i].label == label) return KeroItem(i + 1);
    return 0;
}
// A new row, or the one there was with this page and label (Kerosene's pages filled anew: its value is the same setting).
KeroItem add(KeroMenu menu, const char* label, const char* desc, Kind kind, void* fn, void* user, Item** out) {
    if (menu < 1 || menu > g_menus.size()) return *out = nullptr, 0;
    auto shown = [menu](KeroItem h) {
        std::vector<KeroItem>& o = g_order[menu - 1];
        if (std::find(o.begin(), o.end(), h) == o.end()) o.push_back(h);
        return h;
    };
    KeroItem h = find(menu, label ? label : "", kind);
    if (h) {
        Item& it = g_items[h - 1];
        it.fn = fn, it.user = user, it.bound = true, it.visible = true;
        if (desc) it.desc = desc;
        *out = &it;
        return shown(h);
    }
    // A row first met after the start is the in-game menu's alone: PengVIn takes no new settings then.
    Item it;
    it.kind = kind, it.menu = menu, it.label = label ? label : "", it.desc = desc ? desc : "", it.fn = fn, it.user = user;
    g_items.push_back(it);
    *out = &g_items.back();
    return shown(KeroItem(g_items.size()));
}
void toConfig(Item& it, double v);
// A row (re)made with a first value: as Kerosene makes a page's rows anew, it starts from it (but a saved setting).
void startAt(Item* it, double initial) {
    if (!it || (it->saved && it->registered && g_sealed)) return;
    it->value = initial;
    if (g_sealed) toConfig(*it, initial);
}

template <class F> void guarded(F f) {
    try {
        f();
    } catch (const std::exception& e) {
        hostLog(PENGVIN_LOG_ERROR, e.what());
    } catch (...) {
        hostLog(PENGVIN_LOG_ERROR, "a setting's handler failed");
    }
}
// Our own set_* coming back: not the user's. PengVIn reports each set once, in the order they were made, so a value is
// taken off the list of those under way; one that isn't on it is the user's (the Mods page).
bool echoed(Item& it, double v) {
    for (size_t i = 0; i < it.echoes.size(); ++i)
        if (std::fabs(it.echoes[i] - v) <= 1e-4 * std::max(1.0, std::fabs(v))) return it.echoes.erase(it.echoes.begin() + long(i)), true;
    return false;
}
void expectEcho(Item& it, double v) {
    if (it.echoes.size() >= 32) it.echoes.erase(it.echoes.begin());  // (never reported back: not kept for ever)
    it.echoes.push_back(v);
}
// The user's own change on PengVIn's Mods page: the row's value now, and the addon's handler. False: nothing to tell.
bool userSet(Item* it, double v) {
    if (!it || echoed(*it, v)) return false;
    it->value = v, it->syncDirty = false;  // (what was still to go to PengVIn is older than this)
    return it->bound && it->fn;
}
void cbBool(uintptr_t u, pengvin_config_id_t, bool v) {
    Item* it = item(KeroItem(u));
    if (userSet(it, v ? 1 : 0)) guarded([&] { reinterpret_cast<KeroToggleFn>(it->fn)(it->user, v ? 1 : 0); });
}
void cbInt(uintptr_t u, pengvin_config_id_t, int64_t v) {
    Item* it = item(KeroItem(u));
    if (userSet(it, double(v))) guarded([&] { reinterpret_cast<KeroIntFn>(it->fn)(it->user, int32_t(v)); });
}
void cbFloat(uintptr_t u, pengvin_config_id_t, double v) {
    Item* it = item(KeroItem(u));
    if (userSet(it, v)) guarded([&] { reinterpret_cast<KeroFloatFn>(it->fn)(it->user, float(v)); });
}
void cbChoice(uintptr_t u, pengvin_config_id_t, uint32_t v) {
    Item* it = item(KeroItem(u));
    if (userSet(it, double(v))) guarded([&] { reinterpret_cast<KeroIntFn>(it->fn)(it->user, int32_t(v)); });
}
void toast(const std::string& text, uint32_t ms = 4000) {
    if (g_host) g_host->toast(g_host->ctx, view(text), ms);
}
void cbButton(uintptr_t u, pengvin_config_id_t) {
    Item* it = item(KeroItem(u));
    if (!it) return;
    if (!it->bound || !it->fn) return toast("Heavy Weight: \"" + it->label + "\" isn't there for the character you play now");
    guarded([&] { reinterpret_cast<KeroActionFn>(it->fn)(it->user); });
}
// What Kerosene's info rows of the main page show, one line each.
std::string status() {
    std::string out;
    for (Item& it : g_items) {
        if (it.kind != K_INFO || prefix(it.menu) != "" || !it.fn) continue;
        char b[256] = "";
        guarded([&] { reinterpret_cast<KeroTextFn>(it.fn)(it.user, b, sizeof b); });
        out += (out.empty() ? "" : "\n") + it.label + ": " + b;
    }
    return out;
}
void cbStatus(uintptr_t, pengvin_config_id_t) {
    const std::string s = status();
    hostLog(PENGVIN_LOG_INFO, ("status:\n" + s).c_str());
    std::string line;
    for (char c : s) line += c == '\n' ? std::string("; ") : std::string(1, c);
    toast("Heavy Weight: " + line, 9000);
}
void cbEdit(uintptr_t set, pengvin_config_id_t, bool v) {  // (one of them at a time)
    const int s = set < 3 ? int(set) : 0;
    if (v) {
        g_editOn = true, g_editSet = s;
        for (int o = 0; o < 3; ++o)
            if (o != s && g_editId[o] && g_sealed) g_host->config.set_bool(g_host->config.ctx, g_editId[o], false);
    } else if (g_editSet == s) {
        g_editOn = false;
    }
}

// Every row there is, as one of PengVIn's settings; once, at the start.
void seal() {
    const pengvin_config_api_t& c = g_host->config;
    for (size_t i = 0; i < g_items.size(); ++i) {
        Item& it = g_items[i];
        const uintptr_t u = uintptr_t(i + 1);
        const std::string key = keyOf(it), label = prefix(it.menu) + it.label;
        switch (it.kind) {
        case K_TOGGLE: it.id = c.register_bool(c.ctx, view(key), view(label), view(it.desc), it.iinit != 0, cbBool, u); break;
        case K_INT: it.id = c.register_int(c.ctx, view(key), view(label), view(it.desc), it.iinit, it.imin, it.imax, std::max<int64_t>(1, it.istep), cbInt, u); break;
        case K_FLOAT: it.id = c.register_float(c.ctx, view(key), view(label), view(it.desc), it.finit, it.fmin, it.fmax, it.fstep > 0 ? it.fstep : 0.01, cbFloat, u); break;
        case K_LIST: {
            std::vector<pengvin_utf8_t> o;
            for (const std::string& s : it.options) o.push_back(view(s));
            it.id = c.register_choice(c.ctx, view(key), view(label), view(it.desc), o.data(), o.size(), uint32_t(std::max<int64_t>(0, it.iinit)), cbChoice, u);
            break;
        }
        case K_ACTION: it.id = c.register_button(c.ctx, view(key), view(label), view(it.desc), cbButton, u); break;
        default: continue;
        }
        it.registered = it.id != 0;
        if (!it.registered) hostLog(PENGVIN_LOG_WARN, ("menu: PengVIn refused the setting " + key).c_str());
    }
    g_sealed = true;
    // The user's own settings come back (Kerosene's saved rows); every other row starts from its first value.
    for (size_t i = 0; i < g_items.size(); ++i) {
        Item& it = g_items[i];
        if (!it.registered) continue;
        if (it.kind == K_TOGGLE) {
            const bool now = c.get_bool(c.ctx, it.id);
            if (it.saved && now != (it.iinit != 0)) cbBool(uintptr_t(i + 1), it.id, now);
            else if (it.saved) it.value = now ? 1 : 0;
            else if (!it.saved && now != (it.iinit != 0)) expectEcho(it, double(it.iinit != 0)), c.set_bool(c.ctx, it.id, it.iinit != 0);
        } else if (it.kind == K_INT && !it.saved && c.get_int(c.ctx, it.id) != it.iinit) {
            expectEcho(it, double(it.iinit)), c.set_int(c.ctx, it.id, it.iinit);
        } else if (it.kind == K_FLOAT && !it.saved && std::fabs(c.get_float(c.ctx, it.id) - it.finit) > 1e-6) {
            expectEcho(it, it.finit), c.set_float(c.ctx, it.id, it.finit);
        } else if (it.kind == K_LIST && it.saved) {  // (a saved choice: its handler hears the user's own)
            const uint32_t now = c.get_choice(c.ctx, it.id);
            if (int64_t(now) != it.iinit) cbChoice(uintptr_t(i + 1), it.id, now);
        } else if (it.kind == K_LIST && !it.saved && int64_t(c.get_choice(c.ctx, it.id)) != it.iinit) {
            expectEcho(it, double(it.iinit)), c.set_choice(c.ctx, it.id, uint32_t(it.iinit));
        }
    }
}

// ---- KeroseneApiV1, as far as Heavy Weight uses it ----
int32_t kRegisterTick(void*, KeroTickFn fn, void* user) { return g_tick = fn, g_tickUser = user, KEROSENE_OK; }
KeroMenu kMenuCreate(void*, const char* t) {  // (each call a page of its own, as Kerosene's: two are called "Load Preset")
    g_menus.push_back(t ? t : "");
    g_order.emplace_back();
    return KeroMenu(g_menus.size());
}
KeroItem kAddAction(void*, KeroMenu m, const char* label, const char* desc, KeroActionFn fn, void* user) {
    Item* it = nullptr;
    return add(m, label, desc, K_ACTION, reinterpret_cast<void*>(fn), user, &it);
}
KeroItem kAddToggle(void*, KeroMenu m, const char* label, const char* desc, int32_t initial, KeroToggleFn fn, void* user) {
    Item* it = nullptr;
    const KeroItem h = add(m, label, desc, K_TOGGLE, reinterpret_cast<void*>(fn), user, &it);
    if (it && !it->registered) it->iinit = initial;
    if (it) it->lo = 0, it->hi = 1, startAt(it, initial != 0 ? 1 : 0);
    return h;
}
KeroItem kAddInt(void*, KeroMenu m, const char* label, const char* desc, int32_t initial, int32_t lo, int32_t hi, int32_t step, const char* fmt, KeroIntFn fn, void* user) {
    Item* it = nullptr;
    const bool had = find(m, label ? label : "", K_INT) != 0;
    const KeroItem h = add(m, label, desc, K_INT, reinterpret_cast<void*>(fn), user, &it);
    if (it && !it->registered) {  // (a row met again before the start: the widest range of both)
        it->imin = had ? std::min<int64_t>(it->imin, lo) : lo, it->imax = had ? std::max<int64_t>(it->imax, hi) : hi;
        it->istep = step, it->iinit = had ? it->iinit : initial;
    }
    if (it) it->lo = lo, it->hi = hi, it->step = std::max(1, step), it->fmt = fmt ? fmt : "", startAt(it, initial);
    return h;
}
KeroItem kAddFloat(void*, KeroMenu m, const char* label, const char* desc, float initial, float lo, float hi, float step, const char* fmt, KeroFloatFn fn, void* user) {
    Item* it = nullptr;
    const bool had = find(m, label ? label : "", K_FLOAT) != 0;
    const KeroItem h = add(m, label, desc, K_FLOAT, reinterpret_cast<void*>(fn), user, &it);
    if (it && !it->registered) {
        it->fmin = had ? std::min<double>(it->fmin, lo) : lo, it->fmax = had ? std::max<double>(it->fmax, hi) : hi;
        it->fstep = step, it->finit = had ? it->finit : initial;
    }
    if (it) it->lo = lo, it->hi = hi, it->step = step > 0 ? step : std::max(1e-3, double(hi - lo) / 100.0), it->fmt = fmt ? fmt : "", startAt(it, initial);
    return h;
}
KeroItem kAddList(void*, KeroMenu m, const char* label, const char* desc, const char* const* options, uint32_t n, int32_t initial, KeroIntFn fn, void* user) {
    Item* it = nullptr;
    const KeroItem h = add(m, label, desc, K_LIST, reinterpret_cast<void*>(fn), user, &it);
    if (it && !it->registered) {
        it->options.clear();
        for (uint32_t i = 0; i < n; ++i) it->options.push_back(options[i] ? options[i] : "");
        it->iinit = initial;
    }
    if (it) it->lo = 0, it->hi = std::max<int64_t>(0, int64_t(it->options.size()) - 1), it->step = 1, startAt(it, initial);
    return h;
}
KeroItem kAddLink(void*, KeroMenu m, const char* label, const char* desc, KeroMenu to) {
    Item* it = nullptr;
    const KeroItem h = add(m, label, desc, K_LINK, nullptr, nullptr, &it);  // (in PengVIn's settings, one list: they lead nowhere)
    if (it) it->target = to;
    return h;
}
KeroItem kAddInfo(void*, KeroMenu m, const char* label, const char* desc, KeroTextFn fn, void* user) {
    Item* it = nullptr;
    return add(m, label, desc, K_INFO, reinterpret_cast<void*>(fn), user, &it);  // shown by "Show Status"
}
KeroItem kAddHeader(void*, KeroMenu m, const char* label) {
    Item* it = nullptr;
    return add(m, label, "", K_HEADER, nullptr, nullptr, &it);
}
// The value into PengVIn's setting of the row, if it has one: noted, and written by flushConfig a few rows a tick.
// PengVIn writes the whole settings file at every set, and a character's pages are a hundred rows made at once.
std::deque<KeroItem> g_sync;
void toConfig(Item& it, double v) {
    if (!it.registered || !g_sealed) return;
    it.syncValue = v;
    if (it.syncDirty) return;
    it.syncDirty = true;
    g_sync.push_back(KeroItem(&it - g_items.data()) + 1);
}
// One row's value into its setting now; its change coming back is dropped (echoed).
void writeConfig(Item& it, double v) {
    const pengvin_config_api_t& c = g_host->config;
    double now = 0;
    if (it.kind == K_TOGGLE) now = c.get_bool(c.ctx, it.id) ? 1 : 0;
    else if (it.kind == K_INT) now = double(c.get_int(c.ctx, it.id));
    else if (it.kind == K_FLOAT) now = c.get_float(c.ctx, it.id);
    else if (it.kind == K_LIST) now = double(c.get_choice(c.ctx, it.id));
    else return;
    // What PengVIn will hold and report: the value within the setting's own range (a row met for both characters has
    // the wider of their ranges).
    if (it.kind == K_INT) v = double(std::min(it.imax, std::max(it.imin, int64_t(std::llround(v)))));
    else if (it.kind == K_FLOAT) v = std::min(it.fmax, std::max(it.fmin, v));
    else if (it.kind == K_LIST) v = std::min(double(it.options.empty() ? 0 : it.options.size() - 1), std::max(0.0, std::round(v)));
    else v = v != 0 ? 1 : 0;
    if (now == v) return;  // (PengVIn reports nothing then)
    expectEcho(it, v);
    if (it.kind == K_TOGGLE) c.set_bool(c.ctx, it.id, v != 0);
    else if (it.kind == K_INT) c.set_int(c.ctx, it.id, int64_t(v));
    else if (it.kind == K_FLOAT) c.set_float(c.ctx, it.id, v);
    else c.set_choice(c.ctx, it.id, uint32_t(v));
}
void flushConfig(size_t most) {
    for (size_t n = 0; n < most && !g_sync.empty();) {
        Item* it = item(g_sync.front());
        g_sync.pop_front();
        if (!it || !it->syncDirty) continue;
        it->syncDirty = false;
        if (it->registered) writeConfig(*it, it->syncValue), ++n;
    }
}
template <class T> int32_t setValue(KeroItem i, Kind kind, T v) {
    Item* it = item(i);
    if (!it || it->kind != kind) return KEROSENE_BAD_HANDLE;
    it->value = double(v);
    toConfig(*it, double(v));
    return KEROSENE_OK;
}
int32_t kSetToggle(void*, KeroItem i, int32_t v) { return setValue(i, K_TOGGLE, v != 0 ? 1 : 0); }
int32_t kSetInt(void*, KeroItem i, int32_t v) { return setValue(i, K_INT, v); }
int32_t kSetFloat(void*, KeroItem i, float v) { return setValue(i, K_FLOAT, double(v)); }
int32_t kSetList(void*, KeroItem i, int32_t v) { return setValue(i, K_LIST, v); }
int32_t kSetVisible(void*, KeroItem i, int32_t visible) {
    if (Item* it = item(i)) it->visible = visible != 0;
    return KEROSENE_OK;
}
int32_t kSetSaved(void*, KeroItem i, int32_t saved) {
    if (Item* it = item(i)) it->saved = saved != 0;
    return KEROSENE_OK;
}
int32_t kMenuClear(void*, KeroMenu m) {  // the page is filled again next: until then its rows lead nowhere
    for (Item& it : g_items)
        if (it.menu == m) it.bound = false, it.fn = nullptr;
    if (m >= 1 && m <= g_order.size()) g_order[m - 1].clear();
    return KEROSENE_OK;
}
void kNotify(void*, const char* text) { toast(text ? text : ""); }
void kLog(void*, int32_t level, const char* text) {
    hostLog(level == KEROSENE_LOG_ERROR ? PENGVIN_LOG_ERROR : level == KEROSENE_LOG_WARNING ? PENGVIN_LOG_WARN : PENGVIN_LOG_INFO, text);
}
int32_t kSubscribe(void*, uint32_t, KeroEventFn, void*) { return 1; }  // ("Turn Everything Off" is Kerosene's: never sent here)
int32_t kDataDir(void*, char* out, uint32_t n) {
    snprintf(out, n, "%s", g_dataDir.c_str());
    return g_dataDir.size() < n ? KEROSENE_OK : KEROSENE_ERROR;
}
extern std::atomic<bool> g_open;  // the in-game menu (menu.inc)
uint32_t kState(void*) { return g_open.load(std::memory_order_relaxed) ? KEROSENE_STATE_MENU_OPEN : 0; }
KeroseneApiV1 g_kapi{};

// ---- the shipped settings: the mod's folder holds them, the data folder is where they are changed ----
bool exists(const std::string& p) {
    struct stat st{};
    return stat(p.c_str(), &st) == 0;
}
bool copyFile(const std::string& from, const std::string& to) {
    FILE* a = fopen(from.c_str(), "rb");
    if (!a) return false;
    FILE* b = fopen((to + ".new").c_str(), "wb");
    bool ok = b != nullptr;
    char buf[65536];
    for (size_t n; ok && (n = fread(buf, 1, sizeof buf, a)) > 0;) ok = fwrite(buf, 1, n, b) == n;
    fclose(a);
    if (b) ok = fclose(b) == 0 && ok;
    return ok && rename((to + ".new").c_str(), to.c_str()) == 0;
}
void settleFiles() {
    mkdir(g_dataDir.c_str(), 0755);
    const std::string from = g_modDir + "/settings/";
    if (!exists(g_dataDir + "garments.ini") && exists(from + "garments.ini")) copyFile(from + "garments.ini", g_dataDir + "garments.ini");  // (the user's own from then on)
    {  // the faces' shapes are the mod's own: a newer version's replace the copy
        auto whole = [](const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); };
        const std::string a = whole(from + "faces.bin");
        if (!a.empty() && a != whole(g_dataDir + "faces.bin")) copyFile(from + "faces.bin", g_dataDir + "faces.bin");
    }
    // the ready-made bodies and muscles: always the mod's own (a newer version brings new ones)
    for (const char* sub : {"defaults", "defaults/muscle", "defaults/min"}) {
        mkdir((g_dataDir + sub).c_str(), 0755);
        if (DIR* d = opendir((from + sub).c_str())) {
            while (dirent* e = readdir(d))
                if (fnmatch("*.ini", e->d_name, 0) == 0) copyFile(from + sub + "/" + e->d_name, g_dataDir + sub + "/" + e->d_name);
            closedir(d);
        }
    }
}

std::atomic<bool> g_down{false};  // the session ended (onShutdown): the hooks stay in the game, nothing else of ours runs
// When the tick last ran. It stops while the game is paused or loading: the menu can't move then, so it is neither drawn
// nor given keys or buttons (kept, they would be lost to the game's own pause menu with nothing to show for it).
std::atomic<ULONGLONG> g_tickAt{0};
bool tickRuns() { return GetTickCount64() - g_tickAt.load(std::memory_order_relaxed) < 500; }

#include "menu.inc"

// ---- the mod's callbacks ----
void onTick(uintptr_t, uint32_t, double dt, bool) {
    if (g_down) return;
    g_tickAt.store(GetTickCount64(), std::memory_order_relaxed);
    guarded([&] { flushConfig(8); });
    guarded([&] { menuInput(); });
    guarded([&] {
        // the body at Max follows the sliders while "Edit Body at Max" is on (Kerosene: while its page was in view)
        // An editor's page open in the in-game menu goes first (it beats for its own set).
        if (g_editOn && !editorPageOpen() && !editBeat(g_editSet) && g_pagesWho != -2) {
            toast(g_pagesWho < 0 ? "Heavy Weight: play as Jason or Lucia to change the body at Max" : "Heavy Weight: no body at Max (the defaults folder is missing)");
            g_editOn = false;
            if (g_editId[g_editSet]) g_host->config.set_bool(g_host->config.ctx, g_editId[g_editSet], false);
        }
        if (g_tick) g_tick(g_tickUser, dt);
        // The stuffed belly's rows are of whoever is played, its page open or not (they are on PengVIn's Mods page too).
        if (g_stuffWho != g_pedWho) g_stuffWho = g_pedWho, fillStuffed();
    });
    guarded([&] { menuLayout(); });
}
void onShutdown(uintptr_t) {
    if (g_down) return;
    g_down = true;
    g_open = false;
    guarded([] { kerosene_addon_shutdown(); });
}
}  // namespace hwpv

extern "C" __attribute__((visibility("default"))) bool pengvin_mod_entry(const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks) {
    using namespace hwpv;
    static bool entered = false;  // (a session is a process: the menu and the hooks are made once)
    if (entered) return false;
    entered = true;
    if (!host || host->abi_version != PENGVIN_MOD_ABI_VERSION || host->size < offsetof(pengvin_host_api_t, actions_ext) || !callbacks ||
        callbacks->size < sizeof(pengvin_mod_callbacks_t))
        return false;
    g_host = host;
    try {
        g_dataDir = utf8(host->data_dir), g_modDir = utf8(host->mod_dir);
        if (g_dataDir.empty()) return hostLog(PENGVIN_LOG_ERROR, "no data folder"), false;
        if (g_dataDir.back() != '/') g_dataDir += '/';
        if (host->title_timestamp != kGameBuild || host->title_image_size != kImageSize) {
            char b[200];
            snprintf(b, sizeof b, "the game is not build 1.0.2.1 (timestamp %u, size %X): Heavy Weight stays off", host->title_timestamp, host->title_image_size);
            hostLog(PENGVIN_LOG_WARN, b);
        }
        settleFiles();
        installGuard();

        g_kapi.size = sizeof g_kapi;
        g_kapi.abi_major = KEROSENE_ADDON_ABI_MAJOR, g_kapi.abi_minor = KEROSENE_ADDON_ABI_MINOR;
        g_kapi.game_build = kGameBuild;
        g_kapi.kerosene_version = "PengVIn";
        g_kapi.context = &g_kapi;
        g_kapi.register_tick = kRegisterTick;
        g_kapi.menu_create = kMenuCreate;
        g_kapi.add_action = kAddAction;
        g_kapi.add_toggle = kAddToggle;
        g_kapi.add_int = kAddInt;
        g_kapi.add_float = kAddFloat;
        g_kapi.add_list = kAddList;
        g_kapi.add_link = kAddLink;
        g_kapi.add_info = kAddInfo;
        g_kapi.add_header = kAddHeader;
        g_kapi.item_set_toggle = kSetToggle;
        g_kapi.item_set_int = kSetInt;
        g_kapi.item_set_float = kSetFloat;
        g_kapi.item_set_list = kSetList;
        g_kapi.item_set_visible = kSetVisible;
        g_kapi.item_set_saved = kSetSaved;
        g_kapi.menu_clear = kMenuClear;
        g_kapi.notify = kNotify;
        g_kapi.log = kLog;
        g_kapi.subscribe = kSubscribe;
        g_kapi.get_data_dir = kDataDir;
        g_kapi.get_state = kState;

        const pengvin_config_api_t& c = host->config;
        if (c.register_button(c.ctx, view(std::string("show_status")), view(std::string("Show Status")),
                              view(std::string("Who is shaped, the stage, the game's own level, the save slot and the clothes fit now (a message, and the log).")), cbStatus, 0) == 0)
            hostLog(PENGVIN_LOG_WARN, "menu: the status button was refused");
        g_editId[0] = c.register_bool(c.ctx, view(std::string("edit_body_at_max")), view(std::string("Edit Max Fat")),
                                      view(std::string("While on, the character you play has the body at Max fat, whatever the stage, and the Max Fat settings below change it. "
                                                       "It is saved when you switch this off.")),
                                      false, cbEdit, 0);
        g_editId[1] = c.register_bool(c.ctx, view(std::string("edit_muscles_at_max")), view(std::string("Edit Max Muscles")),
                                      view(std::string("While on, the character you play has the muscles at Max, on the fat it has, and the Max Muscles settings below change them. "
                                                       "They are saved when you switch this off.")),
                                      false, cbEdit, 1);
        g_editId[2] = c.register_bool(c.ctx, view(std::string("edit_body_at_min")), view(std::string("Edit Min Fat")),
                                      view(std::string("While on, the character you play has the body at Min, the thinnest, whatever the stage, and the Min Fat settings below change it. "
                                                       "It is saved when you switch this off.")),
                                      false, cbEdit, 2);
        for (pengvin_config_id_t id : g_editId)
            if (id) c.set_bool(c.ctx, id, false);  // (each session starts with them off)

        // The menu in the game: "=" (the function keys didn't reach the mod for some players), or RB + d-pad right.
        pengvin_action_desc_t a{};
        a.size = sizeof a;
        const std::string aid = "open_menu", alabel = "Open Heavy Weight Menu",
                          adesc = "Opens and closes Heavy Weight's menu in the game, beside the character, while the game goes on.";
        a.id = view(aid), a.label = view(alabel), a.description = view(adesc);
        a.default_key = pengvin_key_chord_t{PENGVIN_VK_OEM_PLUS, 0};
        a.default_pad = pengvin_pad_chord_t{PENGVIN_PAD_RIGHT_SHOULDER | PENGVIN_PAD_DPAD_RIGHT};
        a.consume = true;
        a.callback = onOpenAction;
        g_openAction = host->actions.register_action(host->actions.ctx, &a);
        if (!g_openAction) hostLog(PENGVIN_LOG_WARN, "menu: PengVIn refused the hotkey that opens the menu");

        if (kerosene_addon_init(&g_kapi) != KEROSENE_OK) return hostLog(PENGVIN_LOG_ERROR, "the addon did not start"), false;
        // The pages of Body Shapes are Jason's or Lucia's: both are made now, as PengVIn takes settings only at the start.
        for (int who : {int(JASON), int(LUCIA), -1})
            for (int set : {int(FAT), int(MUSCLE), int(LEAN)}) makeParts(who, set);
        g_pagesWho = -2;
        addLookRows();  // (Tools: Menu Style and Menu Side, the in-game menu's own)
        seal();
        callbacks->user = 0;
        callbacks->tick = onTick;
        callbacks->overlay = onOverlay;
        callbacks->on_key = onKey;
        callbacks->on_gamepad = onPad;
        callbacks->shutdown = onShutdown;
        hostLog(PENGVIN_LOG_INFO, g_openAction ? "menu: = (or RB + d-pad right) opens Heavy Weight's menu in the game" : "menu: in PengVIn's settings only");
        return true;
    } catch (const std::exception& e) {
        hostLog(PENGVIN_LOG_ERROR, e.what());
    } catch (...) {
        hostLog(PENGVIN_LOG_ERROR, "the start failed");
    }
    return false;
}
