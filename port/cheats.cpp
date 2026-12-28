/*
 * Athena-R -- the cheats ([cheats] in athena-r.ini, all off without it)
 *
 * Both games run on one engine, so a cheat is one function here and a few addresses per game. A character (Kratos, an enemy,
 * a boss, what can be broken) keeps its health and the most it can be side by side, and all that hurts it comes through one
 * method, func_000613A4 in God of War and func_00066BE8 in God of War II, with the character in r3 and what it costs in f1.
 * The player's own state is a block in the program's data: the red orbs, the magic, the Rage, and at which level each is.
 *
 * scripts/hooks_gow1.json and hooks_gow2.json have the lifted code call these before the instructions named there. The
 * settings are read each time, so the F1 menu changes a cheat while the game runs.
 */
#include "ppu_context.h"
#include "ps3emu/ps3_settings.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" uint32_t vm_read32(uint64_t addr);
extern "C" void vm_write32(uint64_t addr, uint32_t value);
extern "C" uint16_t vm_read16(uint64_t addr);
extern "C" void vm_write16(uint64_t addr, uint16_t value);
extern "C" uint8_t vm_read8(uint64_t addr);

namespace {

enum { HIT_1 = 0x000613A4, HIT_2 = 0x00066BE8 };
const uint32_t STATE_1 = 0x0054D390, STATE_2 = 0x0058A1B8;   /* the player's block */
const uint32_t PLAYER_1 = STATE_1 + 0x628, PLAYER_2 = 0x0058A568;   /* -> Kratos's controller, which has the character at +4 */
const uint32_t DATA_2 = 0x00589390;                          /* God of War II: -> the player's tables */
/* More health than any enemy but a boss has: of the 102 characters in God of War II's files the largest others have 500 and the
 * smallest boss 730. God of War's are about half as strong; seen are 50 for the most on the ship and 400 for one more. */
const float BOSS_1 = 250, BOSS_2 = 700;
const uint32_t MAX_ORBS_1 = 60000, MAX_ORBS_2 = 999999;      /* where the games stop counting */

float read_float(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }
void write_float(uint32_t a, float f) { uint32_t v; memcpy(&v, &f, 4); vm_write32(a, v); }

bool on(const char* key) { return ps3_settings_bool("cheats", key, NULL, 0) != 0; }
float scale(const char* key)
{
    const float f = (float)atof(ps3_settings_str("cheats", key, NULL, "1"));
    return f >= 0 && f <= 100 ? f : 1;
}
bool logging() { static const bool l = getenv("ATHENA_CHEAT_LOG") != NULL; return l; }

}  // namespace

/* What hurts a character, before anything is done with it. */
extern "C" void athena_cheat_hit(ppu_context* ctx, uint32_t addr)
{
    const bool two = addr == HIT_2;
    const uint32_t whom = (uint32_t)ctx->gpr[3], player = vm_read32(two ? PLAYER_2 : PLAYER_1);
    const bool kratos = player && vm_read32(player + 4) == whom;
    const float health = read_float(whom + (two ? 0x170 : 0x164)), most = read_float(whom + (two ? 0x174 : 0x168)), amount = (float)ctx->fpr[1];
    float out = amount;
    if (amount > 0) {
        if (kratos) out *= scale("damage_taken");
        else if (ps3_settings_ieq(ps3_settings_str("cheats", "damage_dealt", NULL, "1"), "kill")) {
            /* A boss's fight goes by its health, step by step: large hits, not all of it at once. */
            out = most > (two ? BOSS_2 : BOSS_1) ? amount * 5 : amount > health ? amount : health;
        }
        else out *= scale("damage_dealt");
    }
    ctx->fpr[1] = out;
    if (logging())
        printf("[cheats] hit: %s %08X class %08X flags %08X %08X, health %.2f of %.2f, %.3f -> %.3f, from %08X r4 %08X r5 %08X\n",
               kratos ? "Kratos" : "other", whom, vm_read32(whom), vm_read32(whom + 0x160), vm_read32(whom + 0x168), health,
               most, amount, out, (uint32_t)ctx->lr, (uint32_t)ctx->gpr[4], (uint32_t)ctx->gpr[5]);
}

/* Red orbs coming in: a number in r4 or r9, or with a pickup's health and magic a float. What is spent is below zero. */
static void orbs(uint64_t* r)
{
    const int32_t n = (int32_t)*r;
    if (logging()) printf("[cheats] orbs: %d\n", n);
    if (n > 0) *r = (uint64_t)(int64_t)(int32_t)(n * scale("orbs_gain"));
}
extern "C" void athena_cheat_orbs_r4(ppu_context* ctx, uint32_t) { orbs(&ctx->gpr[4]); }
extern "C" void athena_cheat_orbs_r9(ppu_context* ctx, uint32_t) { orbs(&ctx->gpr[9]); }
extern "C" void athena_cheat_orbs_f3(ppu_context* ctx, uint32_t) { if (ctx->fpr[3] > 0) ctx->fpr[3] = (float)(ctx->fpr[3] * scale("orbs_gain")); }
extern "C" void athena_cheat_orbs_f4(ppu_context* ctx, uint32_t) { if (ctx->fpr[4] > 0) ctx->fpr[4] = (float)(ctx->fpr[4] * scale("orbs_gain")); }

/* Each frame of play, before the meters on the screen are given their numbers; r3 is Kratos's controller. */
extern "C" void athena_cheat_frame1(ppu_context* ctx, uint32_t)
{
    if (on("max_orbs") && vm_read16(STATE_1 + 0x3FC) < MAX_ORBS_1) vm_write16(STATE_1 + 0x3FC, (uint16_t)MAX_ORBS_1);
    if (on("infinite_magic")) {
        const float most = read_float(STATE_1 + 0x14 + 4 * vm_read8(STATE_1 + 0x40B));
        if (read_float(STATE_1 + 0x3F0) < most) write_float(STATE_1 + 0x3F0, most);
    }
    /* The Rage, from when Athena has given it: its level's record says so. Full, the game is told once that it is ready. */
    if (on("infinite_rage") && vm_read32(STATE_1 + 0x88 + 0x48 * vm_read8(STATE_1 + 0x411))) {
        const uint32_t flags = (uint32_t)ctx->gpr[3] + 0xC;
        const float now = read_float(STATE_1 + 0x3F4);
        if (now < read_float(STATE_1 + 0x2C4)) vm_write32(flags, vm_read32(flags) | 0x40);
        if (now < 100) write_float(STATE_1 + 0x3F4, 100);
    }
}

extern "C" void athena_cheat_frame2(ppu_context*, uint32_t)
{
    if (on("max_orbs") && vm_read32(STATE_2 + 0x70) < MAX_ORBS_2) vm_write32(STATE_2 + 0x70, MAX_ORBS_2);
    const uint32_t data = vm_read32(DATA_2);
    if (on("infinite_magic") && data) {
        const int32_t table = (int32_t)vm_read32(data + 4);
        if (table) {
            const float most = (int16_t)vm_read16(data + 4 + (table >> 12) + 2 * vm_read8(STATE_2 + 0x87));
            if (read_float(STATE_2 + 0x60) < most) write_float(STATE_2 + 0x60, most);
        }
    }
    if (on("infinite_rage") && (vm_read32(STATE_2 + 0x54) & 0x200) && read_float(STATE_2 + 0x68) < 100) write_float(STATE_2 + 0x68, 100);
}
