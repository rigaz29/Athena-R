/*
 * Collection-R -- from a game back to the Collection's menu
 *
 * The games have no way back of their own: on a PS3 they are left through the XMB. Select and Start held together for a
 * second, or Esc, ask whether to go, and a yes ends the game as the menu's exitspawn ends the menu (stubs.cpp). In the
 * menu itself the two close the program, as the runtime has them do.
 *
 * The title is held still while the question is up (main.cpp, frame_clock), but for a movie, which goes on.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#include "../ps3recomp/libs/input/cellPad.h"
#include "../ps3recomp/libs/system/sys_dialog.h"
#include "../ps3recomp/libs/video/rsx_d3d12_backend.h"
#include "ps3emu/ps3_settings.h"
#include "back_to_menu.h"

extern "C" int  ps3_savedata_busy(void);                  /* cellSaveData.c */
extern "C" void collection_start_program(int program);    /* stubs.cpp */

enum { B_SELECT = 0x01, B_START = 0x08, HOLD_MS = 1000, KEY_REST_MS = 700, SAVE_WAIT_MS = 10000 };

static volatile LONG s_asking;      /* the question's thread runs */
static volatile LONG s_up;          /* and the player has not answered yet */
static volatile LONG64 s_answered;  /* when they last did (GetTickCount64) */

int collection_back_asking(void) { return s_up; }

static DWORD WINAPI ask(LPVOID)
{
    int yes = 0;
    if (PS3SysDialog* d = (PS3SysDialog*)calloc(1, sizeof *d)) {
        snprintf(d->title, sizeof d->title, "Back to the Menu");
        snprintf(d->line[0], sizeof d->line[0], "What the game has not saved yet will be lost.");
        snprintf(d->line[1], sizeof d->line[1], "Go back to the God of War Collection menu?");
        d->nlines = 2;
        snprintf(d->choice[0], sizeof d->choice[0], "Yes");
        snprintf(d->choice[1], sizeof d->choice[1], "No");
        d->focus = 1;
        yes = ps3_sysdlg_ask(d, 1) == 0;
        free(d);
    }
    InterlockedExchange64(&s_answered, (LONG64)GetTickCount64());
    InterlockedExchange(&s_up, 0);
    if (yes) {
        /* The title runs again by now, so a save it had begun gets written. */
        int waited = 0;
        for (; ps3_savedata_busy() && waited < SAVE_WAIT_MS; waited += 10) Sleep(10);
        printf("[back] to the menu, %d ms waited for a save%s\n", waited, ps3_savedata_busy() ? ", which did not end" : "");
        collection_start_program(0);
    }
    InterlockedExchange(&s_asking, 0);
    return 0;
}

static void open_question(void)
{
    /* Not over a question of the system's, nor into a save: the title waits for both. */
    if (!ps3_sysdlg_can_ask() || ps3_sysdlg_active() || ps3_savedata_busy()) return;
    if (InterlockedExchange(&s_asking, 1)) return;
    InterlockedExchange(&s_up, 1);
    HANDLE h = CreateThread(NULL, 0, ask, NULL, 0, NULL);
    if (h) {
        CloseHandle(h);
    } else {
        InterlockedExchange(&s_up, 0);
        InterlockedExchange(&s_asking, 0);
    }
}

/* Every report of the pad's, on the title's thread, and on the frame clock's while the title is held. */
static int pad(const u16* button)
{
    static SRWLOCK lock = SRWLOCK_INIT;
    static ULONGLONG since;     /* when both went down, 0 while they are not */
    static int done;            /* this hold has asked */
    const unsigned both = B_SELECT | B_START, b = button[CELL_PAD_BTN_OFFSET_DIGITAL1] & 0xFFu;
    const ULONGLONG now = GetTickCount64();
    int open = 0;
    AcquireSRWLockExclusive(&lock);
    if ((b & both) != both) {
        /* The question takes the pad, and the title a pad at rest, until all is let go: that is not a new hold. */
        since = 0;
        if (!ps3_sysdlg_active()) done = 0;
    } else if (!since) {
        since = now;
    } else if (!done && now - since >= HOLD_MS) {
        done = open = 1;
    }
    ReleaseSRWLockExclusive(&lock);
    if (open) open_question();
    return 0;
}

/* A key in the window, on its thread; the question takes Esc itself while it is up. */
static int key(int vk)
{
    if (vk != VK_ESCAPE) return 0;
    /* The Esc that said no, still held, repeats. */
    if (GetTickCount64() - (ULONGLONG)s_answered < KEY_REST_MS) InterlockedExchange64(&s_answered, (LONG64)GetTickCount64());
    else open_question();
    return 1;
}

void collection_back_start(void)
{
    ps3_settings_default("system", "pad_quit", "off");   /* the same two buttons, and this question instead */
    ps3_pad_set_filter(pad);
    rsx_d3d12_backend_key_hook(key);
}
