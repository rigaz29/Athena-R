/*
 * Collection-R -- the size of the games' picture
 *
 * Both games draw at 1216x684 and put that into the middle of their 1280x720 display: a black border of 5%, the part of the
 * picture a television of the time cut off. On a monitor it is only a border, so the games draw at 1280x720 here, one pixel for each of
 * the display's. display.tv_border = on: as on the console, the way to compare with one or with RPCS3.
 */
#include <stdio.h>

#include "ppu_context.h"
#include "ps3emu/ps3_settings.h"

/* scripts/hooks_gow1.json, hooks_gow2.json: where a game makes its table of display modes, before it stores the size to draw
 * at for 1280x720, r0 by r9. What it makes later goes by the table: its targets, the glow's, the last pass's viewport. */
extern "C" void collection_picture_size(ppu_context* ctx, uint32_t)
{
    if (ps3_settings_bool("display", "tv_border", "TV_BORDER", 0)) return;
    if ((uint32_t)ctx->gpr[0] != 1216 || (uint32_t)ctx->gpr[9] != 684) return;
    ctx->gpr[0] = 1280;
    ctx->gpr[9] = 720;
    printf("[picture] drawn at 1280x720, no border\n");
}
