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
size_t VirtualQuery(const void* at, MEMORY_BASIC_INFORMATION* out, size_t size);  // from /proc/self/maps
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

// ---- the PengVIn host ----
bool hw_pv_detour(uintptr_t target, const uint8_t* expected, size_t n, const void* detour, uintptr_t* trampoline);
uintptr_t hw_pv_stub(const uint8_t* code, size_t n);
bool hw_pv_readable(uintptr_t at, size_t n);
