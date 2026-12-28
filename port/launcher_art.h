#ifndef ATHENA_LAUNCHER_ART_H
#define ATHENA_LAUNCHER_ART_H
/* The launcher's pictures (launcher_art.cpp): Athens under fire for God of War, the Colossus over Rhodes for God of War II,
 * Athena's spear between them, and an old thing for each page. All of it is this port's own, drawn from paths, and moves. */
#include <d2d1.h>

static const float ART_W = 1120, ART_H = 720;   /* the window's inside, in units */
static const float ART_STRIP = 100;             /* what is left of each world beside a page */

struct ArtView {
    float at;         /* 0 with God of War chosen and the wider, 1 with God of War II; a little past them as it settles */
    float open;       /* 0 the worlds side by side, 1 a strip of each beside a page */
    float play;       /* to 1 as the chosen one closes in before its game starts */
    int chosen;
    double t;         /* seconds: everything that moves by itself */
    float mx, my;     /* the mouse, -1 to 1 over the window */
};

/* After the render target is made, and before it is released. */
bool art_make(ID2D1Factory* d2d, ID2D1RenderTarget* rt);
void art_release(void);
bool art_ready(void);

void art_worlds(const ArtView& v);
/* Where the spear is at a height. */
float art_seam(float at, float y);

/* The pages' emblems. */
enum { EMBLEM_HELMET, EMBLEM_EYE, EMBLEM_SHIELD, EMBLEM_LYRE, EMBLEM_CADUCEUS, EMBLEM_LOOM, EMBLEM_AMPHORA, EMBLEM_LAUREL, EMBLEM_ANVIL };
struct Emblem {
    int which;
    float x, y;       /* its middle */
    float on;         /* 0 to 1: the page's own, on a coin that turns over as it comes */
    float hot;        /* 0 to 1: under the mouse */
    double t, since;  /* seconds, and those since it was last chosen or pointed at */
    float lx, ly;     /* the way to the mouse, at most 1 long: the eye looks there */
};
void art_emblem(const Emblem& e);
/* The same, large and faint, behind a page. */
void art_watermark(const Emblem& e, float size, float a);
/* The meander over the whole width at y, 7 high, gold from x0 to x1. */
void art_meander(float y, float x0, float x1, float shift);
void art_owl(float x, float y, float size, double t);

/* Sparks over everything, from a place. */
void art_sparks(float x, float y, int n, float speed, unsigned rgb);
bool art_sparks_draw(float dt);   /* some are left */

#endif
