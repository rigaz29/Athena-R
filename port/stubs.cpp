/*
 * Collection-R -- firmware functions this title needs and the HLE library does not have
 */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ppu_context.h"
#include "../syscalls/sys_ppu_thread.h"

extern "C" void     ps3_hle_register_ctx(uint32_t nid, const char* name, void (*fn)(ppu_context*));
extern "C" uint32_t vm_read32(uint64_t a);
extern "C" uint8_t  vm_read8(uint64_t a);

/* The update's programs, in the order of --game's names: scripts/collection.py, PROGRAMS. */
static const struct { const char* name; const char* file; } k_programs[] = {
    { "menu", "EBOOT.BIN" }, { "gow1", "GOW1.self" }, { "gow2", "GOW2.self" },
};
#define EXIT_SPAWN 0x4F520000u   /* scripts/collection.py has it too */

extern "C" int collection_program_index(const char* name)
{
    for (int i = 0; i < 3; i++)
        if (!strcmp(name, k_programs[i].name)) return i;
    return -1;
}

extern "C" const char* collection_program_name(int program) { return k_programs[program].name; }

static void guest_string(uint32_t ea, char* out, size_t n)
{
    size_t i = 0;
    for (; ea && i + 1 < n; i++)
        if (!(out[i] = (char)vm_read8(ea + i))) return;
    out[i] = 0;
}

/* The program ends and the one at path takes its place, which is how the menu starts a game and a game goes back to it.
 * The lifted code of each is a DLL at the same guest addresses, so the exe starts again with the other one. scripts/
 * collection.py run sets COLLECTION_SUPERVISED and does that itself, on the exit code: the run stays one process at a time
 * to it, in one log. */

extern "C" void collection_start_program(int program);

/* arg: the register the path is in; argv, envp, data, size, priority and flags follow. */
static void spawn(ppu_context* ctx, int arg)
{
    char path[512], text[256];
    guest_string((uint32_t)ctx->gpr[arg], path, sizeof path);
    printf("[exitspawn] %s, %llu bytes of data, priority %lld, flags 0x%llX\n", path, (unsigned long long)ctx->gpr[arg + 4],
           (long long)ctx->gpr[arg + 5], (unsigned long long)ctx->gpr[arg + 6]);
    for (int list = 1; list <= 2; list++) {
        const uint32_t v = (uint32_t)ctx->gpr[arg + list];
        for (uint32_t i = 0; v && i < 32 && vm_read32(v + 4 * i); i++) {
            guest_string(vm_read32(v + 4 * i), text, sizeof text);
            printf("[exitspawn]   %s[%u] = %s\n", list == 1 ? "argv" : "envp", i, text);
        }
    }
    const char* file = strrchr(path, '/');
    file = file ? file + 1 : path;
    int program = -1;
    for (int i = 0; i < 3; i++)
        if (!_stricmp(file, k_programs[i].file)) program = i;
    if (program < 0) {
        fprintf(stderr, "[exitspawn] not one of the update's programs\n");
        fflush(stderr);
        TerminateProcess(GetCurrentProcess(), 1);
    }
    collection_start_program(program);
}

/* Ends this program and starts another of the three; does not return. */
extern "C" void collection_start_program(int program)
{
    fflush(stdout);
    fflush(stderr);
    if (getenv("COLLECTION_SUPERVISED")) TerminateProcess(GetCurrentProcess(), EXIT_SPAWN + (unsigned)program);

    /* What this program's start set for itself is not the next one's. */
    _putenv_s("PS3_BOOT_PATH", "");
    _putenv_s("PS3_TITLE", "");
    wchar_t exe[MAX_PATH], line[MAX_PATH + 64];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    swprintf(line, MAX_PATH + 64, L"\"%ls\" --game %hs%ls", exe, k_programs[program].name,
             program ? L"" : L" --from-game");   /* only a game goes to the menu */
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi;
    const BOOL ok = CreateProcessW(exe, line, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi);
    if (!ok) fprintf(stderr, "[exitspawn] could not start %s: error %lu\n", k_programs[program].name, GetLastError());
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), ok ? 0 : 1);
}

/* sys_game_process_exitspawn2(path, ...), and sceNpDrmProcessExitSpawn2(key, path, ...) for a program with a license. */
static void exitspawn2(ppu_context* ctx) { spawn(ctx, 3); }
static void drm_exitspawn2(ppu_context* ctx) { spawn(ctx, 4); }

/* The main thread's stack is the first one at 0xD0000000, as on a PS3, and the menu can tell: its copy routine (0x3B604)
 * has the PPU copy whatever shares the stack's top four bits, and that way never answers the fence the menu then waits for.
 * The programs ask for 64 and 128 KB; host code runs on it here too. Returns its top. */
extern "C" uint32_t collection_main_stack(void)
{
    const uint32_t base = vm_stack_allocate(&g_vm_stack_alloc, VM_PPU_STACK_SIZE);
    if (!base) return 0;
    g_ppu_main_stack_addr = base;
    g_ppu_main_stack_size = VM_PPU_STACK_SIZE;
    return base + VM_PPU_STACK_SIZE;
}

extern "C" void collection_lfqueue_register(void);

extern "C" void collection_register(void)
{
    ps3_hle_register_ctx(0x67F9FEDB, "sys_game_process_exitspawn2", exitspawn2);
    ps3_hle_register_ctx(0xE6C8F3F9, "sceNpDrmProcessExitSpawn2", drm_exitspawn2);
    collection_lfqueue_register();
}
