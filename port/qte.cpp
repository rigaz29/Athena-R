/*
 * Athena-R -- quick time events that answer themselves (cheats.auto_qte: off, mash or all)
 *
 * Both games script a finisher's, a boss's or a door's events as steps of an animation, and there are two kinds of step:
 * SCR_TimedPress, a button or a turn of the left stick while its picture is up, and SCR_RepeatPress, one button again and
 * again until a meter is full. Two of the magics (three in God of War II) grow the same way. Each has a function that looks
 * at the controller once a frame; scripts/hooks_gow1.json and hooks_gow2.json have the lifted code come here right after it
 * looked, and this puts the answer of a player who does it right in its place. The pictures, the sounds and what follows are
 * the game's own. With "mash" only buttons pressed again and again are answered.
 *
 * Left to the player: what starts an event (the button over a weakened enemy's head) and where to go in one.
 */
#include "ppu_context.h"
#include "ps3emu/ps3_settings.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" uint32_t vm_read32(uint64_t addr);
extern "C" uint16_t vm_read16(uint64_t addr);
extern "C" uint8_t vm_read8(uint64_t addr);

namespace {

/* What a step looked at, by the instruction after it. */
enum {
    PRESS_1 = 0x000E860C,    /* r3: buttons down since the last frame, r31: the number of the one wanted */
    PRESS_2 = 0x0011DA2C,    /* r5: the same, r9: the one wanted */
    TURN_1 = 0x000E86DC,     /* r3: which way the stick points, r30: the step's state, r31: which turn */
    TURN_2 = 0x0011DB00,     /* r3: the same, r27: the step's state */
    REPEAT_1 = 0x000E7DE4,   /* r0: buttons down since the last frame, r9: the number of the one wanted */
    FORCE_1 = 0x000E7E18,    /* r9: how hard that one is pressed, which counts in God of War */
    REPEAT_2 = 0x0011D3E4,   /* r3: whether the one wanted is down since the last frame */
    MAGIC_1 = 0x000EBFF0,    /* r0: buttons down since the last frame, circle wanted */
    MAGIC_2A = 0x0010A1EC, MAGIC_2B = 0x0010A400, MAGIC_2C = 0x001177A0,
    FRAME_1 = 0x0053DF88, FRAME_2 = 0x0057E6EC,   /* what a frame takes, in seconds */
    CIRCLE = 0x20,
};
const float SHOWN = 0.3f;        /* s the picture of a button stays before it is pressed; the shortest are up about 0.7 s */
/* s from one press to the next, from the start: a repeated press is given up when none came for 0.16 to 0.5 s. A press fills
 * the meter by up to 0.18 to 0.25, the whole of it only when 0.09 to 0.12 s have passed since the one before. */
const float PACE = 1.0f / 12;
const float TURN_PACE = 0.03f;   /* s for each of the up to five ways the stick has to point */

float s_shown;   /* how long the step has been asking */
float s_wait;    /* until the next press of a button pressed again and again */

float read_float(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }

bool beat(float dt)
{
    s_wait -= dt;
    if (s_wait > 0) return false;
    s_wait = PACE;
    return true;
}

/* The next way the stick has to point in a turn, or the last one again while it is too early for it: that changes nothing. */
uint32_t turn(uint32_t ways, uint32_t done, uint32_t last)
{
    if (s_shown < SHOWN + TURN_PACE * done || done > 4) return last;
    const uint32_t way = vm_read8(ways + done);
    return way == 0xFF ? last : way;
}

}  // namespace

/* A step begins. */
extern "C" void athena_qte_start(ppu_context*, uint32_t addr)
{
    static const bool log = getenv("ATHENA_CHEAT_LOG") != NULL;
    if (log) printf("[qte] step %08X begins, the last one asked for %.2f s\n", addr, s_shown);
    s_shown = s_wait = 0;
}

extern "C" void athena_auto_qte(ppu_context* ctx, uint32_t addr)
{
    const bool two = addr == PRESS_2 || addr == TURN_2 || addr == REPEAT_2 || addr == MAGIC_2A || addr == MAGIC_2B || addr == MAGIC_2C;
    const float dt = read_float(two ? FRAME_2 : FRAME_1);
    if (addr != FORCE_1) s_shown += dt;
    const char* mode = ps3_settings_str("cheats", "auto_qte", NULL, "off");
    const bool all = ps3_settings_ieq(mode, "all") != 0;
    if (!all && !ps3_settings_ieq(mode, "mash")) return;

    switch (addr) {
    case PRESS_1: {
        const uint64_t wanted = 1ull << (ctx->gpr[31] & 31);
        if (all) ctx->gpr[3] = s_shown >= SHOWN ? wanted : ctx->gpr[3] & wanted;   /* a wrong one fails the event */
        break;
    }
    case PRESS_2:
        if (all) ctx->gpr[5] = s_shown >= SHOWN ? ctx->gpr[9] : ctx->gpr[5] & ctx->gpr[9];
        break;
    case TURN_1: {
        const uint32_t state = (uint32_t)ctx->gpr[30], ways = state + (uint32_t)ctx->gpr[31] * 5 - 0x4A8;
        if (all) ctx->gpr[3] = turn(ways, vm_read8(state + 0x54), vm_read8(state + 0x55));
        break;
    }
    case TURN_2: {
        const uint32_t state = (uint32_t)ctx->gpr[27], ways = state + vm_read16(state + 0x48) * 5 - 0x14;
        if (all) ctx->gpr[3] = turn(ways, vm_read8(state + 0x4C), vm_read8(state + 0x4D));
        break;
    }
    case REPEAT_1:
        if (beat(dt)) ctx->gpr[0] |= 1ull << (ctx->gpr[9] & 31);
        break;
    case FORCE_1:
        ctx->gpr[9] = 255;
        break;
    case REPEAT_2:
        if (beat(dt)) ctx->gpr[3] = 1;
        break;
    default:   /* the magics */
        if (beat(dt)) ctx->gpr[0] |= CIRCLE;
        break;
    }
}
