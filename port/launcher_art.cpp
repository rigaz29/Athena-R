/* The launcher's pictures (launcher_art.h). What stands still in a world is drawn once for the window's scale and kept as
 * bitmaps, a few layers deep; the fire, the sea, the torch and the rest are drawn over them each time, as functions of the
 * time alone. */
#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <map>
#include <string>
#include <vector>
#include "launcher_art.h"

typedef D2D1_MATRIX_3X2_F M;
static ID2D1Factory* s_f;
static ID2D1RenderTarget* s_t;            /* drawn to now: a layer, or the window's */
static ID2D1RenderTarget* s_window;
static ID2D1SolidColorBrush* s_b;
static ID2D1RadialGradientBrush* s_glow;  /* warm, one unit wide: moved and scaled to where it is wanted */
static M s_base;                          /* what the shapes' own places are in */

/* A world is a square of 720; its layers have a margin, for they move against each other. */
static const float SQ = 720, MX = 20, MY = 10;
enum { L_SKY1, L_HILL, L_TOWN1, L_SKY2, L_GIANT, L_TOWN2, L_N };
static ID2D1Bitmap* s_layer[L_N];

static const float SEAM_TOP = 706, SEAM_LEAN = 88, SEAM_MOVE = 204;

template <class T> static void drop(T*& p) { if (p) p->Release(); p = NULL; }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float mix(float a, float b, float k) { return a + (b - a) * k; }
static float smooth(float k) { k = clamp01(k); return k * k * (3 - 2 * k); }
static float frac(double v) { return (float)(v - floor(v)); }
/* The same number for the same i each time, 0 to 1. */
static float rnd(unsigned i)
{
    i = (i ^ 61) ^ (i >> 16);
    i *= 9;
    i ^= i >> 4;
    i *= 0x27D4EB2D;
    i ^= i >> 15;
    return (float)(i & 0xFFFFFF) / (float)0x1000000;
}
/* A restless 0 to 1. */
static float flicker(double t, float k) { return .5f + .25f * sinf((float)fmod(t * 9.1 + k * 7, 6.2831853)) + .25f * sinf((float)fmod(t * 15.7 + k * 13, 6.2831853)); }

static ID2D1SolidColorBrush* ink(unsigned rgb, float a = 1)
{
    s_b->SetColor(D2D1::ColorF(rgb, a));
    return s_b;
}

static M move(float x, float y) { return D2D1::Matrix3x2F::Translation(x, y); }
static M turn(float deg) { return D2D1::Matrix3x2F::Rotation(deg); }
static M size(float x, float y) { return D2D1::Matrix3x2F::Scale(x, y); }
static void place(const M& m) { s_t->SetTransform(m * s_base); }

/* An SVG path's data, absolute: M L H V C Q Z. Kept: the paths are few and constant. */
static ID2D1PathGeometry* shape(const std::string& data)
{
    static std::map<std::string, ID2D1PathGeometry*> kept;
    const auto found = kept.find(data);
    if (found != kept.end()) return found->second;
    ID2D1PathGeometry* g = NULL;
    ID2D1GeometrySink* k = NULL;
    if (FAILED(s_f->CreatePathGeometry(&g)) || FAILED(g->Open(&k))) { drop(g); return NULL; }
    k->SetFillMode(D2D1_FILL_MODE_WINDING);
    const char* d = data.c_str();
    D2D1_POINT_2F p = {}, start = {};
    bool open = false;
    char c = 0;
    while (*d) {
        if (*d == ' ' || *d == ',') { d++; continue; }
        if ((*d >= 'A' && *d <= 'Z')) c = *d++;
        if (c == 'Z') {
            if (open) k->EndFigure(D2D1_FIGURE_END_CLOSED);
            open = false;
            p = start;
            continue;
        }
        float v[6];
        const int n = c == 'C' ? 6 : c == 'Q' ? 4 : c == 'H' || c == 'V' ? 1 : 2;
        for (int i = 0; i < n; i++) {
            char* e;
            while (*d == ' ' || *d == ',') d++;
            v[i] = strtof(d, &e);
            if (e == d) { d += *d != 0; v[i] = 0; } else d = e;
        }
        if (c == 'M') {
            if (open) k->EndFigure(D2D1_FIGURE_END_OPEN);
            start = { v[0], v[1] };
            k->BeginFigure(start, D2D1_FIGURE_BEGIN_FILLED);
            open = true;
            p = start;
            c = 'L';
            continue;
        }
        if (!open) { k->BeginFigure(p, D2D1_FIGURE_BEGIN_FILLED); open = true; }
        if (c == 'C') {
            k->AddBezier(D2D1::BezierSegment({ v[0], v[1] }, { v[2], v[3] }, { v[4], v[5] }));
            p = { v[4], v[5] };
        } else if (c == 'Q') {
            k->AddQuadraticBezier(D2D1::QuadraticBezierSegment({ v[0], v[1] }, { v[2], v[3] }));
            p = { v[2], v[3] };
        } else {
            p = c == 'H' ? D2D1::Point2F(v[0], p.y) : c == 'V' ? D2D1::Point2F(p.x, v[0]) : D2D1::Point2F(v[0], v[1]);
            k->AddLine(p);
        }
    }
    if (open) k->EndFigure(D2D1_FIGURE_END_OPEN);
    k->Close();
    drop(k);
    return kept[data] = g;
}

static void fill(const std::string& d, unsigned rgb, float a = 1) { if (auto* g = shape(d)) s_t->FillGeometry(g, ink(rgb, a)); }
static void fill(const std::string& d, ID2D1Brush* b) { if (auto* g = shape(d); g && b) s_t->FillGeometry(g, b); }
static void line(const std::string& d, unsigned rgb, float w, float a = 1) { if (auto* g = shape(d)) s_t->DrawGeometry(g, ink(rgb, a), w); }
static void rect(float x, float y, float w, float h, unsigned rgb, float a = 1) { s_t->FillRectangle(D2D1::RectF(x, y, x + w, y + h), ink(rgb, a)); }
static void disc(float x, float y, float rx, float ry, unsigned rgb, float a = 1) { s_t->FillEllipse(D2D1::Ellipse({ x, y }, rx, ry), ink(rgb, a)); }

struct Stop { float at; unsigned rgb; float a; };
static ID2D1LinearGradientBrush* gradient(D2D1_POINT_2F a, D2D1_POINT_2F b, const Stop* s, int n)
{
    D2D1_GRADIENT_STOP st[6];
    for (int i = 0; i < n; i++) st[i] = { s[i].at, D2D1::ColorF(s[i].rgb, s[i].a) };
    ID2D1GradientStopCollection* c = NULL;
    ID2D1LinearGradientBrush* g = NULL;
    if (SUCCEEDED(s_t->CreateGradientStopCollection(st, (UINT32)n, &c)))
        s_t->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(a, b), c, &g);
    drop(c);
    return g;
}
static void shade(D2D1_RECT_F r, const Stop* s, int n)
{
    ID2D1LinearGradientBrush* g = gradient({ 0, r.top }, { 0, r.bottom }, s, n);
    if (g) s_t->FillRectangle(r, g);
    drop(g);
}
static void glow(float x, float y, float r, float a)
{
    if (!s_glow) return;
    s_glow->SetTransform(size(r, r) * move(x, y));
    s_glow->SetOpacity(a);
    s_t->FillEllipse(D2D1::Ellipse({ x, y }, r, r), s_glow);
}

/* ---------------------------------------------------------------------------
 * What stands still
 * -----------------------------------------------------------------------*/
static const D2D1_RECT_F ALL = { -MX, -MY, SQ + MX, SQ + MY };
struct Window { float x, y; };
static std::vector<Window> s_lit;         /* the windows of Athens */

static std::string text(const char* f, ...)
{
    char b[512];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}

static void sky1(void)
{
    static const Stop sky[] = { { 0, 0x1B0614, 1 }, { .34f, 0x5C1020, 1 }, { .6f, 0xC2411E, 1 }, { .76f, 0xF2A24C, 1 } };
    shade(ALL, sky, 4);
    disc(372, 262, 176, 176, 0xFFD08A, .16f);
    disc(372, 262, 148, 148, 0xFFDFA8);
}

static void hill(void)
{
    static const Stop rock[] = { { 0, 0x4A1019, 1 }, { 1, 0x1D0710, 1 } };
    ID2D1LinearGradientBrush* g = gradient({ 0, 366 }, { 0, 720 }, rock, 2);
    fill("M40,570 L128,470 L150,474 L196,398 L238,392 L252,366 H520 L534,396 L574,404 L604,462 L640,470 L740,570 V740 H40Z", g);
    drop(g);
    fill("M150,474 L186,470 L196,398Z M252,366 L238,392 L300,420 L330,366Z M574,404 L548,440 L604,462Z", 0x6E1C20, .6f);
    const unsigned dark = 0x17050D;
    rect(256, 250, 249, 95, 0x2A0812, .93f);   /* inside it is dark, but for the fire */
    rect(234, 354, 292, 14, dark);
    rect(244, 344, 272, 11, dark);
    for (int i = 0; i < 8; i++) rect(254 + 34.4f * (float)i, 250, 13, 95, dark);
    rect(244, 232, 272, 19, dark);
    fill("M236,232 L380,172 L524,232Z", dark);
    fill("M272,226 L380,181 L488,226Z", 0x5C1020);
    rect(560, 352, 5, 54, dark);   /* her statue's spear, over the hill */
    fill("M548,352 L574,352 L562,306Z", dark);
}

static void town1(void)
{
    static const float y[] = { 548, 590, 640 };
    static const unsigned c[] = { 0x2A0B14, 0x1C0710, 0x12040B };
    s_lit.clear();
    unsigned n = 4;
    for (int row = 0; row < 3; row++)
        for (float x = -30; x < 750; ) {
            const float w = 34 + 36 * rnd(n++), h = 18 + 28 * rnd(n++), top = y[row] - h;
            fill(text("M%g,%g V%g L%g,%g L%g,%g V%g Z", x, y[row] + 110, top, x + w / 2, top - 6 - 9 * rnd(n++), x + w, top, y[row] + 110), c[row]);
            if (rnd(n++) < .5f) s_lit.push_back({ x + w / 2 - 3, top + 12 });
            x += w - 2 + 12 * rnd(n++);
        }
}

static void sky2(void)
{
    static const Stop sky[] = { { 0, 0x050D22, 1 }, { .42f, 0x123A62, 1 }, { .74f, 0x5FA3B4, 1 } };
    shade(ALL, sky, 3);
    fill("M-20,382 C120,340 210,372 330,350 C450,330 590,366 740,330 V740 H-20Z", 0x8CC4CB, .22f);
}

static void giant(void)
{
    static const Stop bronze[] = { { 0, 0x0C2036, 1 }, { .6f, 0x17364E, 1 }, { 1, 0x8A5A34, 1 } };
    /* each part has the light of the torch on its own right side */
    struct { float x0, x1; const char* d; } part[] = {
        { 206, 566, "M300,338 C262,344 236,366 226,404 L206,520 C202,566 214,610 236,640 H548 C566,600 572,548 566,500 L556,404 C552,380 540,356 520,346 L462,328 L440,300 H346 L326,328Z" },
        { 486, 616, "M548,398 C574,360 596,300 604,236 L616,168 L584,160 L566,226 C556,268 536,306 506,340Z" },
        { 560, 620, "M574,176 L570,146 C570,138 580,134 588,136 L610,142 C618,144 622,152 618,160 L612,184Z" },
        { 560, 632, "M572,142 L624,154 L632,126 L566,112Z" },
        { 334, 450, "M334,214 C334,172 358,148 392,148 C426,148 450,172 450,214 C450,262 432,304 392,312 C352,304 334,262 334,214Z" },
        { 330, 454, "M330,214 C334,184 358,160 392,160 C426,160 450,184 454,214 L446,200 C432,184 414,178 392,178 C370,178 352,184 338,200Z" },
    };
    for (int i = 0; i < 7; i++) {   /* the rays of Helios */
        place(turn(-72 + 24.0f * (float)i) * move(392, 216));
        ID2D1LinearGradientBrush* g = gradient({ -6, 0 }, { 6, 0 }, bronze, 3);
        fill(i % 2 ? "M-6,-52 L0,-90 L6,-52Z" : "M-6,-52 L0,-104 L6,-52Z", g);
        drop(g);
    }
    place(D2D1::Matrix3x2F::Identity());
    for (const auto& p : part) {
        ID2D1LinearGradientBrush* g = gradient({ p.x0, 0 }, { p.x1, 0 }, bronze, 3);
        fill(p.d, g);
        drop(g);
    }
    const unsigned dark = 0x081A2C;
    fill("M348,214 L384,226 L382,236 L352,230Z M436,214 L400,226 L402,236 L432,230Z", dark);
    fill("M386,236 L380,266 H404 L398,236Z", dark, .55f);
    fill("M368,282 H416 L408,290 H376Z", dark);
    line("M250,392 C300,420 340,424 390,404 C440,424 488,420 536,392", dark, 4, .8f);
    line("M390,404 V560 M286,470 C330,484 350,484 388,474 M494,470 C450,484 430,484 392,474 M296,520 C330,532 352,532 388,524 M486,520 C452,532 430,532 392,524", dark, 4, .8f);
}

static void town2(void)
{
    unsigned n = 900;
    rect(-MX, 550, SQ + 2 * MX, 190, 0x0A2033);
    for (float x = -30; x < 750; ) {
        const float w = 30 + 34 * rnd(n++), h = 4 + 28 * rnd(n++);
        rect(x, 556 - h, w, h + 80, 0x0A2033);
        if (rnd(n++) < .75f) fill(text("M%g,%g L%g,%g L%g,%gZ", x - 3, 556 - h, x + w / 2, 541 - h, x + w + 3, 556 - h), 0x0A2033);
        x += w - 4 + 10 * rnd(n++);
    }
}

void art_release(void)
{
    for (ID2D1Bitmap*& b : s_layer) drop(b);
    drop(s_glow);
    drop(s_b);
}

bool art_make(ID2D1Factory* d2d, ID2D1RenderTarget* rt)
{
    static void (*const draw[L_N])(void) = { sky1, hill, town1, sky2, giant, town2 };
    s_f = d2d;
    s_t = s_window = rt;
    art_release();
    bool ok = SUCCEEDED(rt->CreateSolidColorBrush(D2D1::ColorF(0), &s_b));
    const D2D1_GRADIENT_STOP warm[] = { { 0, D2D1::ColorF(0xFFE7B0) }, { .3f, D2D1::ColorF(0xFFB24A, .7f) }, { 1, D2D1::ColorF(0xFFB24A, 0) } };
    ID2D1GradientStopCollection* c = NULL;
    if (ok && SUCCEEDED(rt->CreateGradientStopCollection(warm, 3, &c)))
        rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties({ 0, 0 }, { 0, 0 }, 1, 1), c, &s_glow);
    drop(c);
    for (int i = 0; i < L_N && ok; i++) {
        ID2D1BitmapRenderTarget* t = NULL;
        const D2D1_SIZE_F sz = { SQ + 2 * MX, SQ + 2 * MY };
        const D2D1_PIXEL_FORMAT pf = { DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED };
        ok = SUCCEEDED(rt->CreateCompatibleRenderTarget(&sz, NULL, &pf, D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE, &t));
        if (!ok) break;
        s_t = t;   /* a compatible target shares its maker's brushes */
        s_base = move(MX, MY);
        t->BeginDraw();
        t->Clear(D2D1::ColorF(0, 0));
        place(D2D1::Matrix3x2F::Identity());
        draw[i]();
        ok = SUCCEEDED(t->EndDraw()) && SUCCEEDED(t->GetBitmap(&s_layer[i]));
        s_t = rt;
        drop(t);
    }
    s_base = D2D1::Matrix3x2F::Identity();
    return ok;
}

bool art_ready(void) { return s_layer[L_N - 1] != NULL; }

/* ---------------------------------------------------------------------------
 * What moves
 * -----------------------------------------------------------------------*/
static void layer(int i, const M& world, float dx, float dy)
{
    s_base = move(dx, dy) * world;
    place(D2D1::Matrix3x2F::Identity());
    s_window->DrawBitmap(s_layer[i], ALL, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}

/* A ball of fire on its way down, with its tail; where it comes down the sky lights up. Each of a few comes again and again,
 * from another place. */
static void fireballs(double t, float awake)
{
    for (unsigned i = 0; i < 6; i++) {
        if (i >= 2 && awake <= .02f) break;   /* fewer while the other game is the chosen one */
        const float strength = i < 2 ? .55f + .45f * awake : awake;
        const double every = 5.2 + 1.7 * i, turn_ = t / every + rnd(i + 31);
        const unsigned no = (unsigned)fmod(floor(turn_), 1e6) * 16 + i;
        const float k = frac(turn_) * (float)every;   /* seconds into it */
        const float fall = 1.9f + .8f * rnd(no + 7), end = 470 + 70 * rnd(no + 5), x0 = 150 + 640 * rnd(no + 3), size_ = 3.5f + 3 * rnd(no + 9);
        const float way = end + 60, lean = .56f;
        if (k < fall) {
            const float p = k / fall, y = -60 + way * (p * .7f + p * p * .3f), x = x0 - lean * (y + 60);
            for (int j = 13; j >= 1; j--) {
                const float a = 11.0f * (float)j, w = size_ * 1.7f * (1 - (float)j / 14), b = 11.0f * (float)(j - 1);
                s_t->DrawLine({ x + lean * b, y - b }, { x + lean * a, y - a }, ink(j < 5 ? 0xFFB65A : 0xE8562A, strength * .8f * (1 - (float)j / 14)), w);
            }
            glow(x, y, size_ * 5, strength * .55f);
            disc(x, y, size_, size_, 0xFFF0C8, strength);
        } else if (k < fall + .9f) {
            const float p = (k - fall) / .9f, x = x0 - lean * (end + 60 - 60 + 60);
            glow(x, end, 40 + 110 * sqrtf(p), strength * .75f * (1 - p) * (1 - p));
        }
    }
}

static void athens(const M& world, const ArtView& v, float awake)
{
    const float px = v.mx, py = v.my;
    layer(L_SKY1, world, px * -2, py * -1);
    fireballs(v.t, awake);
    place(move(14 * sinf((float)fmod(v.t * .11, 6.2831853)), 0));   /* smoke */
    fill("M-60,330 C60,300 96,214 190,226 C150,250 178,286 130,318 C90,344 30,350 -60,376Z", 0x2A0914, .72f);
    place(move(-18 * sinf((float)fmod(v.t * .09 + 1, 6.2831853)), 3 * sinf((float)fmod(v.t * .17, 6.2831853))));
    fill("M790,268 C660,250 640,176 548,194 C590,212 560,250 610,276 C650,296 700,296 790,322Z", 0x2A0914, .72f);
    layer(L_HILL, world, px * -5, py * -2);
    for (int i = 0; i < 7; i++) {   /* the fire inside, between the columns */
        const float x = 267 + 34.4f * (float)i, f = flicker(v.t * .8, (float)i * .37f), mid = 1 - fabsf((float)i - 3) / 5;
        s_t->PushAxisAlignedClip(D2D1::RectF(x, 251, x + 21.4f, 344), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        glow(x + 10.7f, 346, (34 + 46 * mid) * (.85f + .3f * f), (.35f + .65f * awake) * (.65f + .35f * f));
        s_t->PopAxisAlignedClip();
    }
    layer(L_TOWN1, world, px * -9, py * -4);
    for (size_t i = 0; i < s_lit.size(); i++)
        rect(s_lit[i].x, s_lit[i].y, 5, 8, 0xFFB54D, .3f + .65f * flicker(v.t * (.3 + .5 * rnd((unsigned)i)), (float)i));
    for (unsigned i = 0; i < 46; i++) {   /* embers */
        if (i >= 14 && awake <= .02f) break;
        const float p = frac(v.t * (.05 + .07 * rnd(i + 200)) + rnd(i + 300)), a = sinf(p * 3.14159f) * (i < 14 ? .5f + .5f * awake : awake);
        const float x = -20 + 760 * rnd(i + 400) + 22 * sinf(p * 9 + (float)i) - 40 * p, y = 640 - 470 * p, r = 1 + 1.5f * rnd(i + 500);
        disc(x, y, r, r, i % 3 ? 0xFF9A3C : 0xFFD08A, a * (.55f + .45f * flicker(v.t, (float)i)));
    }
    s_base = world;
    place(D2D1::Matrix3x2F::Identity());
    static const Stop low[] = { { 0, 0x12040B, 0 }, { 1, 0x12040B, .94f } };
    shade({ -MX, 380, SQ + MX, SQ + MY }, low, 2);
    if (awake < 1) rect(-MX, -MY, SQ + 2 * MX, SQ + 2 * MY, 0x12040B, .3f * (1 - awake));
}

static const std::string& wave(int i)
{
    static std::string d[3];
    static const float y[] = { 588, 622, 664 }, a[] = { 22, 26, 26 }, k[] = { 150, 190, 230 };
    if (d[i].empty()) {
        float x = -k[i] - 40, q = y[i];
        d[i] = text("M%g,%g", x, q);
        const auto to = [&](float cx, float cy, float ex, float ey) {
            d[i] += text(" Q%g,%g %g,%g", x + cx, q + cy, x + ex, q + ey);
            x += ex;
            q += ey;
        };
        while (x < SQ + 260) {
            to(k[i] * .25f, -a[i], k[i] * .55f, -a[i] * .9f);
            to(k[i] * .18f, a[i] * .12f, k[i] * .12f, a[i] * .42f);
            to(k[i] * .1f, a[i] * .5f, k[i] * .33f, a[i] * .48f);
        }
        d[i] += text(" V770 H%g Z", -k[i] - 40);
    }
    return d[i];
}

static void sea(int i, double t, float speed)
{
    static const float k[] = { 150, 190, 230 };
    static const unsigned c[] = { 0x1F5E74, 0x113C52, 0x071F33 };
    place(move(frac(t * speed / k[i]) * k[i], 3 * sinf((float)fmod(t * .8 + i, 6.2831853))));
    fill(wave(i), c[i]);
}

static void rhodes(const M& world, const ArtView& v, float awake)
{
    const float px = v.mx, py = v.my;
    layer(L_SKY2, world, px * -2, py * -1);
    for (unsigned i = 0; i < 80; i++) {
        const float r = .7f + .9f * rnd(i + 40);
        disc(740 * rnd(i + 60) - 10, 310 * rnd(i + 150), r, r, 0xDDF3FF, .25f + .65f * flicker(v.t * (.1 + .25 * rnd(i + 20)), (float)i));
    }
    layer(L_GIANT, world, px * -4, py * -2);
    const float f = flicker(v.t, 0);   /* the torch */
    glow(598, 92, (92 + 34 * awake) + 12 * f, .5f + .35f * awake + .15f * f);
    place(D2D1::Matrix3x2F::Skew(7 * sinf((float)fmod(v.t * 3.1, 6.2831853)) + 4 * (f - .5f), 0) * size(.96f + .08f * f, .9f + .22f * f) * move(604, 116));
    fill("M-6,-4 C-32,-32 -4,-50 -10,-84 C20,-64 38,-32 14,-4Z", 0xFF9F3E, .9f);
    fill("M-3,-4 C-18,-24 0,-36 -4,-60 C14,-46 24,-24 9,-4Z", 0xFFE3A0);
    place(D2D1::Matrix3x2F::Identity());
    const float e = (.18f + .82f * awake) * (.8f + .2f * sinf((float)fmod(v.t * 1.7, 6.2831853)));   /* the eyes open with the game */
    const char* eyes = "M355,222 L380,230 L378,234 L358,229Z M429,222 L404,230 L406,234 L426,229Z";
    line(eyes, 0x5BE3FF, 7, .22f * e);
    line(eyes, 0x5BE3FF, 3, .35f * e);
    fill(eyes, 0xC4FAFF, e);
    const char* crack = "M470,356 L462,376 L474,388 L466,408 L478,424 M466,408 L452,416";
    const float c = awake * (.45f + .55f * (.5f + .5f * sinf((float)fmod(v.t * 2.3 + 1, 6.2831853))));
    line(crack, 0x5BE3FF, 8, .2f * c);
    line(crack, 0xA9F6FF, 2.6f, .25f + .75f * c);
    layer(L_TOWN2, world, px * -7, py * -3);
    sea(0, v.t, 7);
    place(turn(2.4f * sinf((float)fmod(v.t * .9, 6.2831853))) * move(222 + 26 * sinf((float)fmod(v.t * .05, 6.2831853)), 584 + 3 * sinf((float)fmod(v.t * 1.1, 6.2831853))));
    fill("M-72,-24 L-60,-4 H42 L56,-32 L32,-22 H-50Z M-18,-22 V-80 H-14 V-22Z M-14,-76 C14,-70 18,-48 12,-32 H-38 C-42,-48 -38,-68 -14,-76Z", 0x061425);
    sea(1, v.t, -9);
    sea(2, v.t, 12);
    s_base = world;
    place(D2D1::Matrix3x2F::Identity());
    static const Stop low[] = { { 0, 0x04101E, 0 }, { 1, 0x04101E, .95f } };
    shade({ -MX, 400, SQ + MX, SQ + MY }, low, 2);
    if (awake < 1) rect(-MX, -MY, SQ + 2 * MX, SQ + 2 * MY, 0x04101E, .3f * (1 - awake));
}

float art_seam(float at, float y) { return SEAM_TOP - SEAM_MOVE * at - SEAM_LEAN * y / ART_H; }

/* Where a world is: beside the other, as a strip, or closing in on its middle (the temple's door, the giant's eyes). */
static M world_at(int which, const ArtView& v, float play)
{
    const float x0 = which ? 440 - 40 * v.at : -150 * v.at, x1 = which ? 678.0f : -326.0f;
    const float fx = which ? 392.0f : 380.0f, fy = which ? 226.0f : 300.0f, z = 1 + .9f * play;
    return size(z, z) * move(mix(mix(x0, x1, v.open), ART_W / 2 - fx * z, play), mix(0, 320 - fy * z, play));
}

static void spear(float x, float y, float a, double t)
{
    s_base = turn(6.968f) * move(x, y);
    place(D2D1::Matrix3x2F::Identity());
    rect(-7, -10, 14, 790, 0x0A0310, .35f * a);
    rect(-4, -10, 8, 790, 0x6B4A22, a);
    rect(-4, -10, 3, 790, 0xD9A955, a);
    fill("M0,74 C16,106 17,134 6,170 H-6 C-17,134 -16,106 0,74Z", 0xFFE3A6, a);
    fill("M0,74 C16,106 17,134 6,170 H0Z", 0xC08A3C, a);
    rect(-10, 170, 20, 9, 0xFFCC6A, a);
    rect(-7, 184, 14, 5, 0xFFCC6A, a);
    rect(-6, 350, 12, 74, 0x8E2430, a);
    for (int i = 0; i < 6; i++) line(text("M-6,%d L6,%d", 358 + 11 * i, 352 + 11 * i), 0x5C1020, 2, a);
    rect(-8, 344, 16, 6, 0xFFCC6A, a);
    rect(-8, 424, 16, 6, 0xFFCC6A, a);
    const float g = frac(t / 5.5) * 1500 - 200;   /* a light runs down it now and then */
    for (int i = 0; i < 9; i++) {
        const float y0 = g + 9.0f * (float)i, k = 1 - fabsf((float)i - 4) / 5;
        if (y0 > 74 && y0 < 780) rect(y0 < 170 ? -9.0f : -4.0f, y0, y0 < 170 ? 18.0f : 8.0f, 9, 0xFFFFFF, .75f * k * a);
    }
    s_base = D2D1::Matrix3x2F::Identity();
    place(D2D1::Matrix3x2F::Identity());
}

void art_worlds(const ArtView& v)
{
    const float play = smooth(v.play), open = v.open;
    const float to = v.chosen ? -80.0f : ART_W + 120;
    const auto edge = [&](int which, float y) { return mix(mix(art_seam(v.at, y), which ? ART_W - ART_STRIP : ART_STRIP, open), to, play); };
    const float strip = .55f * clamp01(open);   /* beside a page both are awake a little */
    const float a0 = fmaxf(clamp01(1 - v.at) * (1 - clamp01(open)), strip), a1 = fmaxf(clamp01(v.at) * (1 - clamp01(open)), strip);
    const float l0 = edge(0, 0), l1 = edge(0, ART_H), r0 = edge(1, 0), r1 = edge(1, ART_H);

    if (r0 < ART_W || r1 < ART_W) rhodes(world_at(1, v, v.chosen ? play : 0), v, a1);
    s_base = D2D1::Matrix3x2F::Identity();
    place(D2D1::Matrix3x2F::Identity());
    ID2D1PathGeometry* g = NULL;
    ID2D1GeometrySink* k = NULL;
    const auto four = [&](D2D1_POINT_2F a, D2D1_POINT_2F b, D2D1_POINT_2F c, D2D1_POINT_2F d) {
        drop(g);
        if (FAILED(s_f->CreatePathGeometry(&g)) || FAILED(g->Open(&k))) { drop(g); return false; }
        k->BeginFigure(a, D2D1_FIGURE_BEGIN_FILLED);
        const D2D1_POINT_2F p[] = { b, c, d };
        k->AddLines(p, 3);
        k->EndFigure(D2D1_FIGURE_END_CLOSED);
        k->Close();
        drop(k);
        return true;
    };
    if (r0 - l0 > .5f && four({ l0 - 1, 0 }, { r0, 0 }, { r1, ART_H }, { l1 - 1, ART_H })) s_t->FillGeometry(g, ink(0x120A1C));
    if ((l0 > 0 || l1 > 0) && four({ -1, 0 }, { l0, 0 }, { l1, ART_H }, { -1, ART_H })) {
        s_window->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), g), NULL);
        athens(world_at(0, v, v.chosen ? 0 : play), v, a0);
        s_base = D2D1::Matrix3x2F::Identity();
        place(D2D1::Matrix3x2F::Identity());
        s_window->PopLayer();
    }
    drop(g);

    const float o = clamp01(open);
    if (o > 0 && play < 1) {   /* the pages' edges */
        s_t->DrawLine({ l0, 0 }, { l1, ART_H }, ink(0xD9A955, o * (1 - play)), 3);
        s_t->DrawLine({ r0, 0 }, { r1, ART_H }, ink(0xD9A955, o * (1 - play)), 3);
    }
    const float down = fmaxf(smooth(o * 1.25f), play);   /* the spear goes down between them, and the page opens */
    if (down < 1) spear((l0 + r0) / 2, 860 * down, 1, v.t);
}

/* ---------------------------------------------------------------------------
 * The emblems
 * -----------------------------------------------------------------------*/
static const unsigned GOLD = 0xFFCC6A, PALE = 0xCDBCD8, DARK = 0x1A0F28;
static ID2D1StrokeStyle* s_round;
static void curve(const std::string& d, unsigned rgb, float w, float a = 1) { if (auto* g = shape(d)) s_t->DrawGeometry(g, ink(rgb, a), w, s_round); }

/* c: its colour, g: its ground's; life: how much it does what it does. */
static void helmet(unsigned c, unsigned g, float life, const Emblem& e)
{
    const float sway = 5 * sinf((float)e.t * 5) * life;
    const M was = s_base;
    s_base = size(.8f + .2f * life, .7f + .3f * life) * turn(sway) * move(0, -7) * size(.9f, .9f) * move(0, 2) * s_base;   /* the crest rises */
    place(D2D1::Matrix3x2F::Identity());
    fill("M-14,2 C-15,-14 15,-14 14,2 L10.4,2 C10,-6.5 -10,-6.5 -10.4,2Z", life > .5f ? (e.on > .5f ? 0xA8231F : 0xD8443A) : c);
    s_base = size(.9f, .9f) * move(0, 2) * was;
    place(D2D1::Matrix3x2F::Identity());
    fill("M0,-12 C8.5,-12 11.5,-6 11.5,1 L9.5,12.5 L3.5,15 L2.2,3 V8.5 H-2.2 V3 L-3.5,15 L-9.5,12.5 L-11.5,1 C-11.5,-6 -8.5,-12 0,-12Z", c);
    fill("M-9,-.5 L-3,2 L-3.6,4.6 L-8.6,3Z M9,-.5 L3,2 L3.6,4.6 L8.6,3Z", life > .3f ? (e.on > .5f ? 0xC2411E : 0xFF7A3C) : g);
    s_base = was;
    place(D2D1::Matrix3x2F::Identity());
}

static void eye(unsigned c, unsigned g, float life, const Emblem& e)
{
    const float blink = frac(e.t / 4.3) < .035f ? .1f : 1, lid = (.42f + .58f * life) * blink;
    for (int i = -1; i <= 1; i++) {   /* her hair */
        const float w = 2.2f * sinf((float)e.t * 6 + (float)i * 1.4f) * life, x = 8.0f * (float)i;
        curve(text("M%g,-8 C%.1f,-10.5 %.1f,-12 %.1f,-15", x * .8f, x + w, x - w, x * 1.15f + w), c, 1.7f);
    }
    const M was = s_base;
    s_base = size(1, lid) * move(0, 1.5f) * s_base;
    place(D2D1::Matrix3x2F::Identity());
    fill("M-14,0 C-8,-10.5 8,-10.5 14,0 C8,10.5 -8,10.5 -14,0Z", c);
    fill("M-10.6,0 C-6,-7 6,-7 10.6,0 C6,7 -6,7 -10.6,0Z", g);
    const float x = 3.6f * e.lx * life, y = 1.6f * e.ly * life;
    disc(x, y, 5.2f, 5.2f, e.on > .5f ? 0x2E7D4F : c);
    disc(x, y, 1.2f, 4.4f, g);
    s_base = was;
    place(D2D1::Matrix3x2F::Identity());
}

static void shield(unsigned c, unsigned g, float life, const Emblem& e)
{
    const float k = clamp01((float)e.since / .9f), spin = 360 * (1 - (1 - k) * (1 - k) * (1 - k)) * life;
    disc(0, 0, 14, 14, c);
    disc(0, 0, 11.6f, 11.6f, g);
    for (int i = 0; i < 8; i++) {
        place(turn(spin + 45.0f * (float)i));
        fill(i % 2 ? "M-1.6,-3 L0,-8.4 L1.6,-3Z" : "M-2.2,-3 L0,-10.6 L2.2,-3Z", c);
    }
    place(D2D1::Matrix3x2F::Identity());
    disc(0, 0, 3.6f, 3.6f, c);
    disc(0, 0, 1.4f, 1.4f, g);
}

static void lyre(unsigned c, unsigned, float life, const Emblem& e)
{
    curve("M-7,-13 C-15,-10 -11,-3 -9.5,1 C-8,8 -5,12 0,12 C5,12 8,8 9.5,1 C11,-3 15,-10 7,-13", c, 2.6f);
    curve("M-11.5,-7.5 H11.5", c, 2.2f);
    const float swing = life * (.35f + 1.6f * expf(-(float)e.since * 2.6f));
    for (int i = 0; i < 4; i++) {
        const float x = -4.8f + 3.2f * (float)i, b = swing * sinf((float)e.t * (34 + 5 * (float)i) + (float)i);
        curve(text("M%g,-7 Q%.1f,1 %g,9", x, x + 2 * b, x * .75f), c, 1.2f);
    }
}

/* Hermes's staff, the god of tricksters: its wings beat and the two snakes wind up it. */
static void caduceus(unsigned c, unsigned g, float life, const Emblem& e)
{
    const float beat = life * (4 + 14 * expf(-(float)e.since * 1.6f)) * sinf((float)e.t * 9);
    for (int side = -1; side <= 1; side += 2) {
        place(turn(-6 - beat) * move(1.2f, -9) * size((float)side, 1));
        fill("M0,0 C3,-5 8,-6.5 14.5,-6 C13.5,-3.6 12,-2.6 10.4,-2.2 C9.6,-.6 8,.2 6.6,.2 C5,1.8 2.5,2.4 0,2Z", c);
    }
    place(D2D1::Matrix3x2F::Identity());
    rect(-1.1f, -10, 2.2f, 25, c);
    disc(0, -12, 2.7f, 2.7f, c);
    const float phase = life > 0 ? (float)fmod(e.t * 2.4 * life, 6.2831853) : 0;
    for (int side = -1; side <= 1; side += 2) {   /* each a line of dots, thinner to the tail */
        for (int i = 0; i <= 44; i++) {
            const float k = (float)i / 44, x = (float)side * (6.6f - 3.4f * k) * sinf(k * 9.4248f + .9f + .25f * life * sinf(phase + k * 5));
            const float r = 1.55f - .8f * k;
            disc(x, -4.5f + 18.5f * k, r, r, c);
        }
        const float x = (float)side * 6.6f * sinf(.9f + .25f * life * sinf(phase));
        disc(x - (float)side * .6f, -5.2f, 2.3f, 1.8f, c);
        disc(x - (float)side * .9f, -5.6f, .6f, .6f, g);
    }
}

/* Athena's loom, as the vases have it: the cloth is woven from the top, the warp hangs from stones. */
static void loom(unsigned c, unsigned g, float life, const Emblem& e)
{
    const double at = life > 0 ? e.t * 1.1 * life : 0;                     /* a pass of the shuttle is 1 */
    const float cloth = life > 0 ? 4 + 1.0f * (float)fmod(at, 12) : 9;
    const float k = frac(at), go = smooth(clamp01(k * 1.25f)), x = (fmod(at, 2) < 1 ? 1.0f : -1.0f) * (-9 + 18 * go);
    rect(-13.2f, -14, 2.4f, 28.5f, c);
    rect(10.8f, -14, 2.4f, 28.5f, c);
    rect(-15, -13, 30, 2.6f, c);
    for (int i = 0; i < 6; i++) {
        const float wx = -7.5f + 3 * (float)i, sway = life * .7f * sinf((float)e.t * 3 + (float)i * .5f);
        s_t->DrawLine({ wx, -10.4f }, { wx + sway, 10 }, ink(c), .8f);
        disc(wx + sway, 11.4f, 1.25f, 1.7f, c);
    }
    rect(-9, -10.4f, 18, cloth, c);
    for (float y = -8.2f; y < -11.6f + cloth; y += 4)                       /* its pattern */
        for (int i = 0; i < 6; i++) {
            const float wx = -7.5f + 3 * (float)i;
            s_t->DrawLine({ wx - 1.5f, y + 1 }, { wx, y - .8f }, ink(g), .8f);
            s_t->DrawLine({ wx, y - .8f }, { wx + 1.5f, y + 1 }, ink(g), .8f);
        }
    disc(x, -8.9f + cloth, 3.6f, 1.3f, e.on > .5f ? 0x8E2430 : 0xC23B48);
}

static void amphora(unsigned c, unsigned g, float life, const Emblem& e)
{
    const char* body = "M-4,-9 C-11,-5 -10,6 -3,13 H3 C10,6 11,-5 4,-9Z";
    curve("M-4,-11 C-12.5,-12 -13,-3 -8.4,-2.5 M4,-11 C12.5,-12 13,-3 8.4,-2.5", c, 1.9f);
    fill("M-5.6,-15 H5.6 V-12.6 H3.6 L4,-9 H-4 L-3.6,-12.6 H-5.6Z", c);
    fill(body, c);
    fill("M-3.4,-7 C-8.6,-4 -7.8,5 -2.2,11 H2.2 C7.8,5 8.6,-4 3.4,-7Z", g);
    const float full = 11 - (4 + 11 * life), rock = 1.1f * life;   /* it fills */
    if (auto* in = shape("M-3.4,-7 C-8.6,-4 -7.8,5 -2.2,11 H2.2 C7.8,5 8.6,-4 3.4,-7Z")) {
        s_t->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), in, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, s_base), NULL);
        std::string d = text("M-10,14 V%.1f", full);
        for (int i = 0; i <= 5; i++) d += text(" L%d,%.1f", -10 + 4 * i, full + rock * sinf((float)e.t * 7 + (float)i * 1.3f));
        ID2D1PathGeometry* w = NULL;   /* never the same: not kept */
        ID2D1GeometrySink* k = NULL;
        if (SUCCEEDED(s_f->CreatePathGeometry(&w)) && SUCCEEDED(w->Open(&k))) {
            k->BeginFigure({ -10, 14 }, D2D1_FIGURE_BEGIN_FILLED);
            for (int i = 0; i <= 5; i++) k->AddLine({ -10 + 4.0f * (float)i, full + rock * sinf((float)fmod(e.t * 7 + i * 1.3, 6.2831853)) });
            k->AddLine({ 10, 14 });
            k->EndFigure(D2D1_FIGURE_END_CLOSED);
            k->Close();
            s_t->FillGeometry(w, ink(e.on > .5f ? 0x8E2430 : 0xC23B48));
        }
        drop(k);
        drop(w);
        s_t->PopLayer();
    }
}

static void laurel(unsigned c, unsigned, float life, const Emblem& e)
{
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < 6; i++) {
            const float k = clamp01((float)e.since * 5 - (float)i * .55f), grow = .82f + life * (.28f * sinf(k * 3.14159f) + .16f * k);   /* leaf by leaf */
            const float a = (78 - 27.0f * (float)i) * .0174533f, x = 11.2f * cosf(a), y = 11.2f * sinf(a);
            place(size(grow, grow) * turn(118 - 27.0f * (float)i - 60) * move(x, y) * size((float)side, 1));
            fill("M0,2.5 C3.4,0 3,-5 0,-7.6 C-3,-5 -3.4,0 0,2.5Z", c);
            place(size(grow * .8f, grow * .8f) * turn(118 - 27.0f * (float)i + 20) * move(x * .82f, y * .82f) * size((float)side, 1));
            if (i < 5) fill("M0,2.5 C3,0 2.6,-4 0,-6 C-2.6,-4 -3,0 0,2.5Z", c, .85f);
        }
    place(D2D1::Matrix3x2F::Identity());
    curve("M-5,14 C-2,12 2,12 5,14", c, 1.6f);
}

static void anvil(unsigned c, unsigned, float life, const Emblem& e)
{
    fill("M-14,3 H10 C10,7 5,7.5 4,9.5 L7,14 H-8 L-5,9.5 C-6,7.5 -12,7.5 -14,3Z", c);
    const float beat = life > .1f && fmod(e.since, 8) < 2.55 ? frac(fmod(e.since, 8) / .85) : 0;   /* three blows, raised slowly, down at once, and a rest */
    const float up = beat < .7f ? smooth(beat / .7f) : 1 - clamp01((beat - .7f) / .13f);
    const float hit = life > .1f && beat > .83f ? (beat - .83f) / .17f : -1;
    const M was = s_base;
    s_base = turn(-8 + (life > .1f ? 48 * up - 0 : 14)) * move(13, -1) * s_base;
    place(D2D1::Matrix3x2F::Identity());
    rect(-15, -3.4f, 17, 2.6f, c);
    rect(-19, -8, 7.4f, 11, c);
    s_base = was;
    place(D2D1::Matrix3x2F::Identity());
    if (hit >= 0)
        for (int i = 0; i < 5; i++) {
            const float a = (-160 + 35.0f * (float)i) * .0174533f, r = 4 + 9 * hit;
            s_t->DrawLine({ -3 + r * cosf(a), 2 + r * sinf(a) }, { -3 + (r + 3.4f) * cosf(a), 2 + (r + 3.4f) * sinf(a) }, ink(e.on > .5f ? 0xC2411E : 0xFFB24A, 1 - hit), 1.5f);
        }
}

static void (*const draw[])(unsigned, unsigned, float, const Emblem&) = { helmet, eye, shield, lyre, caduceus, loom, amphora, laurel, anvil };
static void round_ends(void)
{
    if (!s_round) s_f->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), NULL, 0, &s_round);
}

void art_watermark(const Emblem& e, float sz, float a)
{
    if (a <= 0) return;
    round_ends();
    const float r = 24 * sz;
    s_t->PushLayer(D2D1::LayerParameters(D2D1::RectF(e.x - r, e.y - r, e.x + r, e.y + r), NULL, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::Matrix3x2F::Identity(), a), NULL);
    s_base = size(sz, sz) * move(e.x, e.y);
    place(D2D1::Matrix3x2F::Identity());
    draw[e.which](GOLD, 0x120A1C, 1, e);
    s_base = D2D1::Matrix3x2F::Identity();
    place(D2D1::Matrix3x2F::Identity());
    s_t->PopLayer();
}

void art_emblem(const Emblem& e)
{
    round_ends();
    const float life = fmaxf(e.on, e.hot), face = fabsf(cosf((1 - e.on) * 3.14159f));   /* the coin turns over once */
    const M mid = move(e.x, e.y - 1.5f * e.hot * (1 - e.on));
    if (e.on > .5f) {
        s_base = size(fmaxf(face, .04f), 1) * mid;
        place(D2D1::Matrix3x2F::Identity());
        glow(0, 0, 40, .3f * e.on);
        disc(0, 0, 23, 23, 0xB9822F);
        disc(0, 0, 21.6f, 21.6f, GOLD);
        for (int i = 0; i < 36; i++) {
            const float a = (float)i * .1745329f;
            disc(19.4f * cosf(a), 19.4f * sinf(a), .75f, .75f, 0x9A6A22);
        }
        const float g = frac(e.t / 4.7) * 200 - 60;   /* a glint over it */
        if (g < 30) {
            if (auto* c = shape("M-21,0 C-21,-28 21,-28 21,0 C21,28 -21,28 -21,0Z")) {
                s_t->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), c, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, s_base), NULL);
                s_t->DrawLine({ g - 14, 26 }, { g + 14, -26 }, ink(0xFFFFFF, .55f), 7);
                s_t->PopLayer();
            }
        }
        s_base = size(.92f, .92f) * s_base;
        place(D2D1::Matrix3x2F::Identity());
        draw[e.which](DARK, GOLD, life, e);
    } else {
        s_base = size(fmaxf(face, .04f), 1) * mid;
        place(D2D1::Matrix3x2F::Identity());
        draw[e.which](e.hot > .5f ? 0xF4EAD6 : PALE, DARK, life, e);
    }
    s_base = D2D1::Matrix3x2F::Identity();
    place(D2D1::Matrix3x2F::Identity());
}

void art_meander(float y, float x0, float x1, float shift)
{
    static std::string d;
    if (d.empty())
        for (int i = -2; i < 96; i++) {
            const float x = 12.0f * (float)i;
            d += text("M%g,6 V.5 H%g V4 H%g V2.4 ", x, x + 8, x + 4);
        }
    s_base = move(frac(shift / 12) * 12, y);
    place(D2D1::Matrix3x2F::Identity());
    line(d, 0xFFCC6A, 1, .24f);
    s_base = D2D1::Matrix3x2F::Identity();
    place(D2D1::Matrix3x2F::Identity());
    rect(0, y + 6, ART_W, 1, 0xFFCC6A, .24f);
    for (int i = 0; i < 4; i++) {   /* brighter towards its middle */
        const float in = (x1 - x0) * .07f * (float)i;
        s_t->PushAxisAlignedClip(D2D1::RectF(x0 + in, y - 1, x1 - in, y + 8), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        s_base = move(frac(shift / 12) * 12, y);
        place(D2D1::Matrix3x2F::Identity());
        line(d, 0xFFCC6A, 1.7f, .42f);
        s_base = D2D1::Matrix3x2F::Identity();
        place(D2D1::Matrix3x2F::Identity());
        rect(0, y + 5.6f, ART_W, 1.7f, 0xFFCC6A, .42f);
        s_t->PopAxisAlignedClip();
    }
}

void art_owl(float x, float y, float sz, double t)
{
    s_base = move(-13, -13) * size(sz / 26, sz / 26) * move(x, y);
    place(D2D1::Matrix3x2F::Identity());
    fill("M3,3 L9,6 H17 L23,3 V14 C23,20 18,24 13,25 C8,24 3,20 3,14Z", GOLD);
    const float open = frac(t / 6.1) < .025f ? .12f : 1;
    for (int i = 0; i < 2; i++) {
        const float cx = i ? 17.4f : 8.6f;
        disc(cx, 12, 3.6f, 3.6f * open, DARK);
        disc(cx, 12, 1.4f, 1.4f * open, GOLD);
    }
    fill("M13,14 L15,18 L13,20.5 L11,18Z", DARK);
    s_base = D2D1::Matrix3x2F::Identity();
    place(D2D1::Matrix3x2F::Identity());
}

/* ---------------------------------------------------------------------------
 * Sparks
 * -----------------------------------------------------------------------*/
struct Spark { float x, y, vx, vy, age, life; unsigned rgb; };
static std::vector<Spark> s_sparks;

void art_sparks(float x, float y, int n, float speed, unsigned rgb)
{
    static unsigned seed = 1;
    for (int i = 0; i < n && s_sparks.size() < 400; i++) {
        const float a = 6.2831853f * rnd(seed++), v = speed * (.25f + .75f * rnd(seed++));
        s_sparks.push_back({ x, y, v * cosf(a), v * sinf(a) - speed * .35f, 0, .35f + .55f * rnd(seed++), rgb });
    }
}

bool art_sparks_draw(float dt)
{
    size_t n = 0;
    for (Spark s : s_sparks) {
        if ((s.age += dt) >= s.life) continue;
        s.vy += 620 * dt;
        s.vx *= 1 - 1.4f * dt;
        s.x += s.vx * dt;
        s.y += s.vy * dt;
        const float k = 1 - s.age / s.life;
        s_t->DrawLine({ s.x, s.y }, { s.x - s.vx * .022f, s.y - s.vy * .022f }, ink(s.rgb, k), .8f + 1.4f * k);
        s_sparks[n++] = s;
    }
    s_sparks.resize(n);
    return n > 0;
}
