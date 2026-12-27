/*
 * Collection-R -- from a game back to the Collection's menu
 *
 * The games have no way back of their own: on a PS3 they are left through the XMB. Select and Start held together for a
 * second, or Esc, ask whether to go, and a yes ends the game as the menu's exitspawn ends the menu (stubs.cpp). In the
 * menu itself the two close the program, as the runtime has them do.
 *
 * The title is held still while the question is up (main.cpp, frame_clock), but for a movie, which goes on.
 *
 * The menu then comes up without the three logos, which take it 19 seconds and which no button passes over.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#include "ppu_context.h"
#include "../ps3recomp/libs/input/cellPad.h"
#include "../ps3recomp/libs/system/sys_dialog.h"
#include "../ps3recomp/libs/video/rsx_d3d12_backend.h"
#include "ps3emu/ps3_settings.h"
#include "back_to_menu.h"

extern "C" int  ps3_savedata_busy(void);                  /* cellSaveData.c */
extern "C" void collection_start_program(int program);    /* stubs.cpp */
extern "C" uint32_t vm_read32(uint64_t a);
extern "C" void     vm_write32(uint64_t a, uint32_t v);
extern "C" uint64_t ppu_guest_call_ct(uint32_t code, uint32_t toc, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                      uint64_t, uint64_t);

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

/* ---------------------------------------------------------------------------
 * The menu's logos
 * -----------------------------------------------------------------------*/
/* The menu's object: what it shows (0 Sony's logo, 1 Santa Monica's film, 2 Bluepoint's logo, 3 the menu), the seconds a
 * logo has been up, and its film player, whose first word is its state (5 ready to play, 7 stopped). */
enum { MENU_PLAYER = 0x344, MENU_LOGO_TIME = 0x348, MENU_SHOWS = 0x350, PLAYER_READY = 5, MENU_TOC = 0x1C3848,
       MENU_FILM_STOP = 0x12554 /* what Circle does to the credits */, SKIP_FRAMES = 300 };
#define LOGO_OVER 0x40800000u    /* 4.0f: a logo is up for 3.75 */

static int s_skip;               /* updates left to do it in; 0: the logos are as they are */

void collection_menu_skip_logos(void) { s_skip = SKIP_FRAMES; }

/* scripts/hooks_menu.json: before each update of the menu's, on its thread; r3 is the object. The film is stopped once it is
 * ready, as the menu stops one, and the update then goes on as after its end. */
extern "C" void collection_menu_update(ppu_context* ctx, uint32_t)
{
    if (!s_skip) return;
    const uint32_t menu = (uint32_t)ctx->gpr[3], shows = vm_read32(menu + MENU_SHOWS);
    const uint32_t player = vm_read32(menu + MENU_PLAYER);
    s_skip--;
    if (shows == 0 && player && vm_read32(player) == PLAYER_READY) {
        ppu_guest_call_ct(MENU_FILM_STOP, MENU_TOC, player, 0, 0, 0, 0, 0, 0, 0);
        vm_write32(menu + MENU_SHOWS, 1);
    } else if (shows == 0) {
        vm_write32(menu + MENU_LOGO_TIME, 0);       /* not seen yet */
    } else if (shows == 2) {
        vm_write32(menu + MENU_LOGO_TIME, LOGO_OVER);
    } else if (shows > 2) {
        printf("[back] the menu is up, %d updates after its start\n", SKIP_FRAMES - s_skip);
        s_skip = 0;
    }
}
