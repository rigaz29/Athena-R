/*
 * Collection-R -- diagnostics, each switched on by a variable (diag.h)
 */
#include "ppu_recomp.h"
#include "win32_compat.h"
#include "diag.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tlhelp32.h>  /* the threads of this process: COLLECTION_HWATCH */

/* COLLECTION_WATCHDOG="10,30,50": at each of those seconds after start, print which
 * HLE call every guest thread is inside and each thread's last direct-call lr.
 * A thread parked in sys_lwcond_wait or a semaphore shows up here and nowhere
 * else, since those waits don't log. */
extern "C" const char* g_hle_inflight[64];
extern "C" void ppu_report_guest_lrs(void);
extern "C" uint32_t vm_read32(uint64_t a);

/* COLLECTION_PEEK="ea[,ea...]": with the watchdog, also dump 0x80 bytes at each
 * address (hex), e.g. a queue or lock line a thread is spinning on. "*ea" is
 * what the pointer there points to, "**ea" one further. ea may start with a
 * register and have an offset, "*r30+c": those are printed where a store into
 * the null page is reported, for the thread that made it. */
static void peek_diag(const char* list, const ppu_context* ctx)
{
    for (const char* p = list; *p; ) {
        int deref = 0;
        while (*p == '*') { deref++; p++; }
        char* end;
        uint32_t ea;
        if (*p == 'r') {
            const unsigned long r = strtoul(p + 1, &end, 10);
            ea = ctx && r < 32 ? (uint32_t)ctx->gpr[r] : 0;
        } else {
            ea = (uint32_t)strtoul(p, &end, 16);
        }
        if (*end == '+') ea += (uint32_t)strtoul(end + 1, &end, 16);
        const char* item = p;
        while (deref && item > list && item[-1] == '*') item--;
        while (deref-- && ea) ea = vm_read32(ea);
        ea &= ~0xFu;
        fprintf(stderr, "[WATCHDOG]   peek %.*s = 0x%08X:", (int)(end - item), item, ea);
        for (uint32_t o = 0; o < 0x80; o += 4) {
            if (o % 16 == 0) fprintf(stderr, "\n[WATCHDOG]     +%02X:", o);
            fprintf(stderr, " %08X", vm_read32(ea + o));
        }
        fprintf(stderr, "\n");
        while (*p && *p != ',') p++;
        if (*p == ',') p++;
    }
}

extern "C" void (*g_ppu_null_store_hook)(const ppu_context*);
static void null_store_peek(const ppu_context* ctx) { peek_diag(getenv("COLLECTION_PEEK"), ctx); }

static DWORD WINAPI hang_watchdog(LPVOID arg)
{
    const char* spec = (const char*)arg;
    int elapsed = 0;
    for (const char* p = spec; *p; ) {
        int at = atoi(p);
        if (at > elapsed) { Sleep((DWORD)(at - elapsed) * 1000); elapsed = at; }
        fprintf(stderr, "[WATCHDOG] %ds\n", elapsed);
        for (unsigned t = 0; t < 64; t++)
            if (g_hle_inflight[t])
                fprintf(stderr, "[WATCHDOG]   guest-tid %-3u inside %s\n", t, g_hle_inflight[t]);
        ppu_report_guest_lrs();
        if (const char* pk = getenv("COLLECTION_PEEK")) peek_diag(pk, NULL);
        while (*p && *p != ',') p++;
        if (*p == ',') p++;
    }
    return 0;
}

/* COLLECTION_HWATCH=<hex ea>: every store into the four bytes there, whoever makes it (lifted code, a worker running SPU
 * code, the libraries), by the processor's own watchpoint. Needs no build of its own, and costs nothing in between.
 * COLLECTION_HWATCH_FROM=<seconds> arms it later: a heap address belongs to many things in turn. COLLECTION_HWATCH_READS=1: loads
 * from there too. */
extern "C" uint32_t ppu_prof_resolve_host(void* ra);
extern "C" PPU_THREAD_LOCAL ppu_context* g_active_ctx;
static uint32_t s_hwatch_ea;
static volatile uint32_t s_hwatch_seen;     /* the value after the last store that was caught, and its thread */
static ppu_context* volatile s_hwatch_ctx;
static volatile DWORD s_hwatch_tid;

/* COLLECTION_HBREAK=<hex ea>[,...]: up to four guest functions; each call of one is logged with its arguments, the strings
 * among them and who called, by the processor's breakpoints. COLLECTION_HBREAK_MAX lines for each (40), then a count of
 * calls every COLLECTION_HBREAK_MAX * 25. COLLECTION_HWATCH_FROM delays it too. Not with COLLECTION_HWATCH. */
extern "C" void* ppu_host_function(uint32_t a);
static uint32_t s_hbreak[4];
static int s_hbreak_n;

static void hbreak_hit(int i)
{
    static volatile LONG hits[4];
    static long max;
    if (!max) { const char* e = getenv("COLLECTION_HBREAK_MAX"); max = e && atol(e) > 0 ? atol(e) : 40; }
    const long n = InterlockedIncrement(&hits[i]);
    if (n > max) {
        if (n % (max * 25) == 0) fprintf(stderr, "[HBREAK] %08X: %ld calls\n", s_hbreak[i], n);
        return;
    }
    const ppu_context* c = g_active_ctx;
    if (!c) return;
    extern uint8_t* vm_base;
    char out[900];
    int o = snprintf(out, sizeof out, "[HBREAK] %08X tid=%d(", s_hbreak[i], (int)c->thread_id);
    for (int r = 3; r <= 8; r++) {
        const uint32_t v = (uint32_t)c->gpr[r];
        o += snprintf(out + o, sizeof out - o, "%s%X", r > 3 ? ", " : "", v);
        if (r > 5 || v < 0x10000 || v >= 0x40000000u) continue;
        int k = 0;
        while (k < 90 && vm_base[v + k] >= 0x20 && vm_base[v + k] < 0x7F) k++;
        if (k >= 4) o += snprintf(out + o, sizeof out - o, " \"%.*s\"", k, (const char*)vm_base + v);
    }
    o += snprintf(out + o, sizeof out - o, ") f1=%g <- %08X", c->fpr[1], (uint32_t)c->lr);
    uint32_t sp = (uint32_t)c->gpr[1];
    for (int k = 0; k < 9 && sp >= 0x10000; k++) {
        const uint32_t up = vm_read32(sp + 4);
        if (up <= sp || up - sp > 0x100000) break;
        if (k) o += snprintf(out + o, sizeof out - o, " %08X", vm_read32(up + 0x14));
        sp = up;
    }
    fprintf(stderr, "%s\n", out);
}

static LONG CALLBACK hwatch_hit(EXCEPTION_POINTERS* e)
{
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !(e->ContextRecord->Dr6 & 15))
        return EXCEPTION_CONTINUE_SEARCH;
    if (s_hbreak_n) {
        for (int i = 0; i < s_hbreak_n; i++)
            if (e->ContextRecord->Dr6 & (1u << i)) hbreak_hit(i);
        e->ContextRecord->Dr6 = 0;
        e->ContextRecord->EFlags |= 0x10000;        /* RF: go on with the instruction itself */
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    s_hwatch_seen = vm_read32(s_hwatch_ea);
    s_hwatch_ctx = g_active_ctx;
    s_hwatch_tid = GetCurrentThreadId();
    static volatile LONG n;
    if (InterlockedIncrement(&n) <= 400) {
        void* pc = (void*)e->ContextRecord->Rip;
        HMODULE mod = NULL;
        char name[MAX_PATH] = "?";
        GetModuleHandleExA(6, (LPCSTR)pc, &mod);   /* from an address, no reference taken */
        if (mod) GetModuleFileNameA(mod, name, sizeof name);
        const char* base = strrchr(name, '\\');
        const ppu_context* c = g_active_ctx;
        fprintf(stderr, "[HWATCH] 0x%08X is now 0x%08X: %s+0x%llX guest-fn=0x%08X lr=0x%08X tid=%d host=%lu\n", s_hwatch_ea,
                vm_read32(s_hwatch_ea), base ? base + 1 : name, (unsigned long long)((char*)pc - (char*)mod),
                ppu_prof_resolve_host(pc), c ? (uint32_t)c->lr : 0, c ? (int)c->thread_id : -1, GetCurrentThreadId());
    }
    e->ContextRecord->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}

/* The registers of one thread, from what is watched. */
static void hwatch_set(CONTEXT* c)
{
    extern uint8_t* vm_base;
    if (s_hbreak_n) {
        DWORD64* const dr[4] = { &c->Dr0, &c->Dr1, &c->Dr2, &c->Dr3 };
        c->Dr7 &= ~0xFFFF00FFull;
        for (int i = 0; i < s_hbreak_n; i++) {
            *dr[i] = (DWORD64)ppu_host_function(s_hbreak[i]);
            if (*dr[i]) c->Dr7 |= 1ull << (i * 2);           /* on, for execution */
        }
    } else {
        c->Dr0 = (DWORD64)(vm_base + s_hwatch_ea);
        static const int reads = getenv("COLLECTION_HWATCH_READS") != NULL;
        c->Dr7 = (c->Dr7 & ~0xF0003ull) | 1 | ((reads ? 0xFull : 0xDull) << 16);   /* on, for stores, four bytes */
    }
}

/* A thread arms itself as it starts: one that lives a few milliseconds is over before the scan below sees it. */
static volatile LONG s_hwatch_on;
static void NTAPI hwatch_thread_start(PVOID, DWORD why, PVOID)
{
    if (why != DLL_THREAD_ATTACH || !s_hwatch_on) return;
    CONTEXT c = {};
    c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
    if (!GetThreadContext(GetCurrentThread(), &c)) return;
    hwatch_set(&c);
    SetThreadContext(GetCurrentThread(), &c);
}
#pragma comment(linker, "/INCLUDE:_tls_used")
#pragma comment(linker, "/INCLUDE:hwatch_tls_entry")
#pragma const_seg(".CRT$XLF")
extern "C" const PIMAGE_TLS_CALLBACK hwatch_tls_entry = hwatch_thread_start;
#pragma const_seg()

/* A store the processor does not report is one Windows itself made for the program (a file read, a system call's
 * result), or one through another mapping. This one looks at the value instead, and says where the last writer is. */
static DWORD WINAPI hwatch_poll(LPVOID)
{
    int said = 0;
    for (uint32_t was = vm_read32(s_hwatch_ea); said < 40; YieldProcessor()) {
        const uint32_t v = vm_read32(s_hwatch_ea);
        if (v == was) continue;
        was = v;
        HANDLE h = s_hwatch_tid ? OpenThread(THREAD_ALL_ACCESS, FALSE, s_hwatch_tid) : NULL;
        CONTEXT c = {};
        c.ContextFlags = CONTEXT_CONTROL | CONTEXT_DEBUG_REGISTERS;
        if (h) { SuspendThread(h); GetThreadContext(h, &c); ResumeThread(h); CloseHandle(h); }
        for (int i = 0; i < 2000 && s_hwatch_seen != v; i++) YieldProcessor();
        if (s_hwatch_seen == v) continue;
        const ppu_context* g = s_hwatch_ctx;
        fprintf(stderr, "[HWATCH] 0x%08X became 0x%08X unreported: thread %lu at %p guest-fn=0x%08X lr=0x%08X dr7=%llX\n",
                s_hwatch_ea, v, s_hwatch_tid, (void*)c.Rip, c.Rip ? ppu_prof_resolve_host((void*)c.Rip) : 0,
                g ? (uint32_t)g->lr : 0, (unsigned long long)c.Dr7);
        said++;
    }
    return 0;
}

static DWORD WINAPI hwatch_arm(LPVOID)
{
    if (const char* from = getenv("COLLECTION_HWATCH_FROM")) Sleep((DWORD)(atof(from) * 1000));
    AddVectoredExceptionHandler(1, hwatch_hit);
    s_hwatch_on = 1;
    if (!s_hbreak_n) CreateThread(NULL, 0, hwatch_poll, NULL, 0, NULL);
    static DWORD done[1024];
    int ndone = 0;
    for (;; Sleep(20)) {                            /* and the threads started later */
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        THREADENTRY32 t = { sizeof t };
        for (BOOL ok = Thread32First(snap, &t); ok; ok = Thread32Next(snap, &t)) {
            if (t.th32OwnerProcessID != GetCurrentProcessId() || t.th32ThreadID == GetCurrentThreadId()) continue;
            int seen = 0;
            for (int i = 0; i < ndone; i++) seen |= done[i] == t.th32ThreadID;
            if (seen || ndone == 1024) continue;
            HANDLE h = OpenThread(THREAD_ALL_ACCESS, FALSE, t.th32ThreadID);
            if (!h) continue;
            CONTEXT c = {};
            c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (SuspendThread(h) != (DWORD)-1) {
                if (GetThreadContext(h, &c)) {
                    hwatch_set(&c);
                    if (SetThreadContext(h, &c)) done[ndone++] = t.th32ThreadID;
                }
                ResumeThread(h);
            }
            CloseHandle(h);
        }
        CloseHandle(snap);
    }
}

extern "C" void collection_diag_start(void)
{
    if (const char* w = getenv("COLLECTION_HBREAK")) {
        for (char* q = (char*)w; *q && s_hbreak_n < 4; q += *q == ',') {
            const uint32_t a = (uint32_t)strtoul(q, &q, 16);
            if (a) s_hbreak[s_hbreak_n++] = a;
            else break;
        }
        if (s_hbreak_n) CreateThread(NULL, 0, hwatch_arm, NULL, 0, NULL);
    } else if (const char* w = getenv("COLLECTION_HWATCH")) {
        s_hwatch_ea = (uint32_t)strtoul(w, NULL, 16);
        CreateThread(NULL, 0, hwatch_arm, NULL, 0, NULL);
    }
    if (getenv("COLLECTION_PEEK")) g_ppu_null_store_hook = null_store_peek;
    if (const char* wd = getenv("COLLECTION_WATCHDOG"))
        CreateThread(NULL, 0, hang_watchdog, (LPVOID)wd, 0, NULL);
}
