/*
 * Athena-R -- the games' cameras at the screen's width (display.ultrawide)
 *
 * Both games run on one engine. When it works a camera out it takes the tangent of half the horizontal field of view, and
 * from that and the picture's aspect the vertical one; the planes that things out of view are left out by and the matrix the
 * scene is drawn with come from the two. Here the tangent and the aspect are both made wider by as much as the screen is
 * than 16:9: the vertical view stays, the sides are added, and nothing is missing in them. The interface is drawn through a
 * camera made the same way, so it stays as it is in the 16:9 in the middle. scripts/hooks_gow1.json and hooks_gow2.json have
 * the lifted code call these at those places, with the value in the register of the name.
 *
 * Nothing else that asks for the aspect is touched: it is the picture's as the game was made for.
 */
#include <string.h>
#include "ppu_context.h"
#include "ps3emu/ps3_settings.h"
#include "rsx_d3d12_backend.h"
#include "ultrawide.h"

extern "C" uint32_t vm_read32(uint64_t addr);

/* The vertex constants the projection and each flat piece's own matrix start at, in the programs of all three. */
enum { PROJECTION = 256, MODEL = 260 };

void athena_wide_start(int program)
{
    if (!program) {   /* the Collection's menu: pictures of 16:9 and nothing else */
        ps3_settings_override("display", "ultrawide", "off");
        return;
    }
    rsx_d3d12_backend_camera_register(PROJECTION, -1, -1);
    rsx_d3d12_backend_camera_model(MODEL);               /* FSR 3.1 / 4.1 goes by the camera's own (athena_camera) */
    rsx_d3d12_backend_flat_aspect(4.0f / 3.0f, MODEL);   /* the interface's, whatever the picture's */
}

static void widen(ppu_context* ctx, int reg)
{
    const float r = rsx_d3d12_backend_wide_ratio();
    if (r != 1.0f) ctx->fpr[reg] = (float)ctx->fpr[reg] * r;
}

extern "C" void athena_wide_f0(ppu_context* ctx, uint32_t) { widen(ctx, 0); }
extern "C" void athena_wide_f1(ppu_context* ctx, uint32_t) { widen(ctx, 1); }
extern "C" void athena_wide_f5(ppu_context* ctx, uint32_t) { widen(ctx, 5); }
extern "C" void athena_wide_f31(ppu_context* ctx, uint32_t) { widen(ctx, 31); }

/* God of War's projection, made many times a frame. The fire behind its title screen ends beside the 16:9, with the sky behind
 * it: that screen gets black bars. The parts of the level the game has loaded are listed at LEVEL, their number and their
 * names; the title screen's own list has been emptied, which takes the first letter off its R_Shell. */
extern "C" void athena_wide_f8(ppu_context* ctx, uint32_t)
{
    const uint32_t LEVEL = 0x00574290;
    if (rsx_d3d12_backend_wide_ratio() == 1.0f) return;
    widen(ctx, 8);
    rsx_d3d12_backend_wide_bars(!vm_read32(LEVEL) && vm_read32(LEVEL + 4) == 0x005F5368u);   /* "\0_Sh" */
}

/* The interface is laid out in the screen's own units, which its camera's tangent, in f9, makes into the scene's. */
extern "C" void athena_wide_layout(ppu_context* ctx, uint32_t)
{
    const float r = rsx_d3d12_backend_wide_ratio();
    if (r != 1.0f) ctx->fpr[9] = (float)ctx->fpr[9] / r;
}

/* A camera worked out, its object in r31 in both games: the first thing in it is the matrix from the world to the camera. */
extern "C" void athena_camera(ppu_context* ctx, uint32_t)
{
    const uint32_t object = (uint32_t)ctx->gpr[31];
    float view[16];
    for (uint32_t i = 0; i < 16; i++) {
        const uint32_t bits = vm_read32(object + i * 4);
        memcpy(&view[i], &bits, 4);
    }
    rsx_d3d12_backend_camera_view(object, view);
}
