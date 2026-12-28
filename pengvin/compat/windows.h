// SPDX-License-Identifier: GPL-3.0-or-later
// Heavy Weight as a native PengVIn mod: the few Win32 types and calls the addon and the ViceHook SDK headers use, on
// Linux. The game itself is Windows code mapped into the process by PengVIn, so every call into it is Win64 (__fastcall
// stands for that here). Implemented in pengvin/host.inc.
#pragma once
#ifndef PENGVIN_NATIVE
#error "pengvin/compat is for the PengVIn build only (build.sh)"
#endif

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <ctime>
#include <setjmp.h>
#include <strings.h>
#include <unistd.h>
#include <immintrin.h>
#include <cctype>
#include <dirent.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <poll.h>
#include <pthread.h>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <atomic>
#include <string>
#include <thread>

// ---- types and words ----
#define __declspec(x)
#define WINAPI
#define APIENTRY
#define CALLBACK
#define __cdecl
#define __fastcall __attribute__((ms_abi))  // the game's calling convention: every call into it, and every hook it calls
typedef int BOOL;
typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef int16_t SHORT;
typedef uint32_t DWORD;
typedef int32_t LONG;
typedef uint64_t ULONGLONG;
typedef uint64_t DWORD64;
typedef void* HANDLE;
typedef void* HMODULE;
typedef void* LPVOID;
typedef const wchar_t* LPCWSTR;
typedef union {
    struct { uint32_t LowPart; int32_t HighPart; };
    long long QuadPart;
} LARGE_INTEGER;
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#define MAX_PATH 4096
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define MOVEFILE_REPLACE_EXISTING 1
#define GET_MODULE_HANDLE_EX_FLAG_PIN 1
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 4
#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define MEM_FREE 0x10000
#define PAGE_NOACCESS 0x01
#define PAGE_READONLY 0x02
#define PAGE_READWRITE 0x04
#define PAGE_WRITECOPY 0x08
#define PAGE_EXECUTE_WRITECOPY 0x80
#define MEM_PRIVATE 0x20000
#define MEM_MAPPED 0x40000
#define PAGE_EXECUTE 0x10
#define PAGE_EXECUTE_READ 0x20
#define PAGE_EXECUTE_READWRITE 0x40
#define PAGE_GUARD 0x100
#define PAGE_NOCACHE 0x200
#define PAGE_WRITECOMBINE 0x400
#define _ReturnAddress() __builtin_return_address(0)
#define _strtoui64 strtoull
inline int _stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
inline int _strnicmp(const char* a, const char* b, size_t n) { return strncasecmp(a, b, n); }

// ---- time, threads, atomics ----
inline ULONGLONG GetTickCount64() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return ULONGLONG(t.tv_sec) * 1000u + ULONGLONG(t.tv_nsec / 1000000);
}
inline DWORD GetTickCount() { return DWORD(GetTickCount64()); }
inline BOOL QueryPerformanceFrequency(LARGE_INTEGER* f) { return f->QuadPart = 1000000000LL, TRUE; }
inline BOOL QueryPerformanceCounter(LARGE_INTEGER* c) {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return c->QuadPart = (long long)t.tv_sec * 1000000000LL + t.tv_nsec, TRUE;
}
inline void Sleep(DWORD ms) { usleep(useconds_t(ms) * 1000u); }
inline DWORD GetCurrentThreadId() { return DWORD(gettid()); }
inline DWORD GetCurrentProcessId() { return DWORD(getpid()); }
inline LONG InterlockedIncrement(volatile LONG* p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
inline LONG InterlockedDecrement(volatile LONG* p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
inline LONG InterlockedExchange(volatile LONG* p, LONG v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
inline LONG InterlockedCompareExchange(volatile LONG* p, LONG put, LONG want) { return __sync_val_compare_and_swap(p, want, put); }
inline void* InterlockedExchangePointer(void* volatile* p, void* v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }
struct CRITICAL_SECTION { void* lock; };
void InitializeCriticalSection(CRITICAL_SECTION*);
void EnterCriticalSection(CRITICAL_SECTION*);
void LeaveCriticalSection(CRITICAL_SECTION*);
inline BOOL CloseHandle(HANDLE) { return TRUE; }

// ---- files and the environment ----
struct WIN32_FIND_DATAA { DWORD dwFileAttributes; char cFileName[260]; };
BOOL CreateDirectoryA(const char* path, void*);
BOOL MoveFileExA(const char* from, const char* to, DWORD flags);
HANDLE FindFirstFileA(const char* pattern, WIN32_FIND_DATAA* out);
BOOL FindNextFileA(HANDLE, WIN32_FIND_DATAA* out);
BOOL FindClose(HANDLE);
DWORD GetEnvironmentVariableA(const char* name, char* out, DWORD size);
BOOL SetEnvironmentVariableA(const char* name, const char* value);
inline BOOL GetModuleHandleExW(DWORD, const wchar_t*, HMODULE* out) { return *out = nullptr, FALSE; }  // (a PengVIn mod is never unloaded)

// ---- memory ----
struct MEMORY_BASIC_INFORMATION {
    void* BaseAddress;
    void* AllocationBase;
    DWORD AllocationProtect;
    size_t RegionSize;
    DWORD State, Protect, Type;
};
size_t VirtualQuery(const void* at, MEMORY_BASIC_INFORMATION* out, size_t size);  // from /proc/self/maps (Type: always MEM_MAPPED)
// Which pages are in memory now (K32QueryWorkingSetEx): mincore. The pages asked for follow each other, as the caller's do.
struct PSAPI_WORKING_SET_EX_INFORMATION {
    void* VirtualAddress;
    struct { bool Valid; } VirtualAttributes;
};
inline BOOL K32QueryWorkingSetEx(HANDLE, PSAPI_WORKING_SET_EX_INFORMATION* ws, DWORD bytes) {
    const size_t n = bytes / sizeof *ws;
    if (!n) return TRUE;
    const uintptr_t first = (uintptr_t)ws[0].VirtualAddress;
    for (size_t i = 0; i < n; ++i)
        if ((uintptr_t)ws[i].VirtualAddress != first + i * 0x1000) return FALSE;
    // The page map tells pages in memory (bit 63) and swapped out (bit 62) apart from those never used; mincore only the first.
    static const int pagemap = open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC);
    // Shared memory that another mapping filled isn't in this one's page map: so either will do.
    uint64_t map[1024];
    for (size_t i = 0; i < n; ++i) ws[i].VirtualAttributes.Valid = false;
    bool told = pagemap >= 0;
    for (size_t at = 0; told && at < n; at += 1024) {
        const size_t m = n - at < 1024 ? n - at : 1024;
        if (pread(pagemap, map, m * 8, off_t((first / 0x1000 + at) * 8)) != ssize_t(m * 8)) told = false;
        else for (size_t i = 0; i < m; ++i) ws[at + i].VirtualAttributes.Valid = (map[i] >> 62) != 0;
    }
    unsigned char vec[4096];
    for (size_t at = 0; at < n; at += sizeof vec) {
        const size_t m = n - at < sizeof vec ? n - at : sizeof vec;
        if (mincore((void*)(first + at * 0x1000), m * 0x1000, vec) != 0) {
            if (told) continue;
            return FALSE;
        }
        for (size_t i = 0; i < m; ++i)
            if (vec[i] & 1) ws[at + i].VirtualAttributes.Valid = true;
    }
    return TRUE;
}
void* VirtualAlloc(void* at, size_t size, DWORD type, DWORD protect);              // read and write only
inline BOOL VirtualProtect(void*, size_t, DWORD, DWORD*) { return FALSE; }      // (code is changed by PengVIn alone)
inline HANDLE GetCurrentProcess() { return (HANDLE)(intptr_t)-1; }
inline BOOL FlushInstructionCache(HANDLE, const void* p, size_t n) {
    __builtin___clear_cache((char*)p, (char*)p + n);
    return TRUE;
}

// ---- HW_TRY: structured exception handling's stand-in ----
// A guard is armed from its making to its end; a fault of the CPU in a guarded block (in this library, the C and C++
// runtimes or the game's image) jumps back to its sigsetjmp, which takes the HW_EXCEPT branch. Nothing in a guarded
// block may need unwinding, as under __try. Locals changed in the block and read after a fault must be volatile.
struct HwGuard {
    sigjmp_buf state;
    HwGuard* previous;
    volatile bool armed;
    HwGuard() noexcept;
    ~HwGuard() noexcept;
};
#define HW_TRY if (HwGuard hwGuard; sigsetjmp(hwGuard.state, 0) == 0)
#define HW_EXCEPT else
#define HW_SEP "/"
#define HW_LOG ".pengvin/logs/heavy-weight.log"

// ---- the PengVIn host ----
bool hw_pv_detour(uintptr_t target, const uint8_t* expected, size_t n, const void* detour, uintptr_t* trampoline);
uintptr_t hw_pv_stub(const uint8_t* code, size_t n);
bool hw_pv_readable(uintptr_t at, size_t n);
bool hw_pv_watch_saves();  // false when this PengVIn has no saves interface (mod interface 1.6)
