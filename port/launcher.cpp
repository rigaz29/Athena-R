/*
 * Athena-R -- the launcher
 *
 * What the executable shows when it is started by itself: the two games and the Collection's own menu to play, the settings
 * of options.cpp (the same file as the menu in the games), the saves with their copies, and the trophies. It mounts the disc
 * image again after a restart of Windows (session.cpp), starts each game as a process of its own, waits hidden, and comes
 * back when the game is closed, with a word on it if that was not the player's doing.
 *
 * The Play page is the two games' worlds side by side (launcher_art.cpp), with Athena's spear between them. It leans over to
 * make room for the one chosen; for the other pages it goes down and the worlds draw aside to a strip each. Nothing is cut
 * to: every place on the window is a value on its way to another (Spring, glide), and a page's rows come in one by one.
 *
 * Drawn with Direct2D, all of it each time; draw() also notes what can be clicked and chosen (s_items). The mouse, the
 * keyboard and the controllers the games know (cellPad.c) go through the same items; what the page names as buttons are
 * those of the last one used. It is drawn with the display's refresh while the window is in front, and only on a change
 * otherwise or with the animations switched off (launcher.animations, or Windows' own setting).
 */
#include <windows.h>
#include <windowsx.h>
#undef DrawText   /* ID2D1RenderTarget has one */
#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <dxgi1_6.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <map>
#include <string>
#include <vector>
#include "i18n.h"
#include "launcher.h"
#include "launcher_art.h"
#include "options.h"
#include "saves.h"
#include "session.h"
#include "builder.h"
#include "textures.h"
#include "trophies.h"
#include "version.h"
#include "libs/input/cellPad.h"
#include "ps3emu/ps3_settings.h"

enum : unsigned { C_BG = 0x120A1C, C_HOT = 0x2C1C42, C_BUTTON = 0x38264F, C_BUTTON_HOT = 0x51386F, C_LINE = 0x3B2556, C_TEXT = 0xF4EAD6,
                  C_MUTED = 0xBBA9C8, C_DIM = 0x7C6A8C, C_GOLD = 0xFFCC6A, C_RED = 0xFF8168, C_GOOD = 0x8FD18A, C_DARK = 0x1A0F28 };
enum { P_PLAY, P_GRAPHICS, P_DISPLAY, P_CONTROLS, P_CHEATS, P_MODS, P_SAVES, P_TROPHIES, P_SYSTEM, P_N };
static const char* const k_pages[P_N] = { "Play", "Graphics", "Display", "Controls", "Cheats", "Mods", "Saves", "Trophies", "System" };
static const int k_emblems[P_N] = { EMBLEM_HELMET, EMBLEM_EYE, EMBLEM_SHIELD, EMBLEM_LYRE, EMBLEM_CADUCEUS, EMBLEM_LOOM, EMBLEM_AMPHORA, EMBLEM_LAUREL, EMBLEM_ANVIL };
/* What an item does; its number says to what. */
enum { I_PAGE, I_GAME, I_PLAY, I_PRESET, I_OPTION, I_RESET, I_DISC, I_SAVES, I_LOGS, I_SET, I_COPY, I_TROPHY, I_KEYS, I_KEY, I_KEYS_RESET, I_BACK, I_MODS, I_MOD,
       I_RPCS3, I_FETCH, I_UPDATE, I_BUILD, I_STOP, I_LOG };
/* WM_PADS: the controllers' buttons held now and a PS3_PAD_KIND_*. The timer sends it; so can a test. */
enum { WM_SHOWN = WM_APP + 1, WM_ENDED, WM_DISC, WM_PADS, WM_BUILD };

static const float W = ART_W, H = ART_H, NAV = 86, FOOT = 64, STRIP = ART_STRIP, X0 = STRIP + 44, X1 = W - X0;
static const float TITLE = 94, TOP = 150, ROW = 56, END = H - 34;
static const float TAB0 = 226, TAB = 90;

struct Item { D2D1_RECT_F r; int what, n; };
static std::vector<Item> s_items;        /* of the last drawing; the page's own come first */
struct Choice { D2D1_RECT_F r; int what, n, value; };
static std::vector<Choice> s_choices;    /* the values shown side by side: a click on one is that one */
static bool s_quiet;                     /* drawn on its way out: nothing of it is noted */
static int s_page, s_focus[P_N], s_own;  /* s_own: how many are the page's own */
static bool s_keys_used;                 /* the chosen item is marked once the keyboard or a controller is in use */
static int s_kind;                       /* PS3_PAD_KIND_* of the last one used; NONE: the mouse */
static int s_pads, s_pads_kind;          /* the controllers there are */
static D2D1_POINT_2F s_mouse = { -1, -1 };
static HWND s_hwnd;
static float s_scale = 1;                /* pixels to a unit */
static int s_game;                       /* the game chosen, a TROPHIES_* */
static int s_disc = -1;                  /* DISC_*, -1 while it is looked for */
static bool s_programs;                  /* the update and the decrypted programs are there */
static int s_code = CODE_NONE;           /* CODE_*, looked at with the disc and after a build */
static std::wstring s_rpcs3, s_update;   /* those picked, an rpcs3.exe or "download"; the build is given them */
static float s_foot = 64;                /* the Play page's foot, higher while something is to be done */
static int s_running = -1;               /* the program started */
static bool s_up;                        /* and its window is there */
static std::wstring s_note;              /* news in the foot, bad ones in red */
static bool s_note_bad;
static int s_set;                        /* the saves' and trophies' game */
static Trophies s_trophies[TROPHY_SETS];
static std::vector<SaveCopy> s_saves[SAVES_GAMES];
static std::vector<Mod> s_mods;          /* as they were when the page was opened */
static int s_sure = -1;                  /* the copy asked for once */
static const char* s_said;               /* what became of it */
static bool s_said_bad;
static bool s_keys;                      /* Controls shows its second page, the keyboard's keys */
static int s_keys_from;                  /* where it was chosen from */
static int s_capture = -1;               /* the button that waits for a key */
static std::wstring s_card;              /* the graphics card */

static ID2D1Factory* s_d2d;
static IDWriteFactory* s_dw;
/* Drawn into the window's DC. Direct2D's own window target presents the old way, which Windows can leave out without an
 * error: Origins-R's launcher was seen as an empty white window while the firewall's question was open. */
static ID2D1DCRenderTarget* s_rt;
static ID2D1SolidColorBrush* s_br;
static float s_faint = 1;                /* all of ink() */
static IDWriteTextFormat *s_f_text, *s_f_bold, *s_f_small, *s_f_name, *s_f_page, *s_f_head, *s_f_big, *s_f_chip, *s_f_tab;
static ID2D1Bitmap* s_bm_trophy[TROPHY_SETS][PS3_TROPHY_SET_MAX];

template <class T> static void drop(T*& p) { if (p) p->Release(); p = NULL; }
static D2D1_RECT_F R(float x0, float y0, float x1, float y1) { return D2D1::RectF(x0, y0, x1, y1); }
static bool in(const D2D1_RECT_F& r, D2D1_POINT_2F p) { return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom; }

static std::wstring wide(const char* s)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, s ? s : "", -1, NULL, 0);
    std::wstring w((size_t)(n > 0 ? n : 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s ? s : "", -1, &w[0], n);
    w.resize(wcslen(w.c_str()));
    return w;
}
static std::wstring tr(const char* en) { return wide(T(en)); }

/* ---------------------------------------------------------------------------
 * What is on its way
 * -----------------------------------------------------------------------*/
static bool s_moves = true;              /* the animations are on */
static bool s_moving;                    /* the next picture will be another one, whatever the time does */
static float s_dt;                       /* seconds since the last picture */
static double s_t;                       /* what moves by itself goes by this */

struct Spring { float x, v; };
static Spring s_at;                      /* the spear: 0 God of War the wider, 1 God of War II */
static Spring s_open = { 1, 0 };         /* 0 the worlds, 1 a page */
static Spring s_gold0, s_gold1;          /* the gold part of the meander */
static Spring s_px, s_py;                /* the worlds after the mouse */
static float s_zoom;                     /* into the chosen world, before its game */
static bool s_landing;                   /* the spear is to land yet */
static float s_hold = .5f;               /* the worlds stay shut for a moment as the launcher comes up */
static int s_shown = -1;                 /* the page behind s_open, also while it closes */
static double s_in;                      /* seconds the page is there */
static int s_way;                        /* the side it came from: -1, 1, or 0 from the worlds */
static double s_since[P_N];              /* the emblems': seconds since each was chosen or pointed at */
static bool s_was_hot[P_N];
static float s_scroll, s_scroll_to;

static void redraw(void)
{
    s_moving = true;
    InvalidateRect(s_hwnd, NULL, FALSE);
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float ease(float k) { k = 1 - clamp01(k); return 1 - k * k * k; }

/* w: how fast; z: under 1 it goes past and comes back. */
static void spring(Spring& s, float to, float w, float z)
{
    if (!s_moves) { s = { to, 0 }; return; }
    for (int i = 0; i < 4; i++) {
        const float dt = s_dt / 4;
        s.v += (w * w * (to - s.x) - 2 * z * w * s.v) * dt;
        s.x += s.v * dt;
    }
    if (fabsf(to - s.x) < .0008f && fabsf(s.v) < .01f) s = { to, 0 };
    else s_moving = true;
}

static float toward(float x, float to, float rate)
{
    if (!s_moves || fabsf(to - x) < .002f) return to;
    s_moving = true;
    return x + (to - x) * (1 - expf(-s_dt * rate));
}

/* 0 to 1 for something that is on or not, lit fast and let go slowly. */
static std::map<unsigned long long, float> s_glides;
static float glide(int page, int what, int n, bool on)
{
    float& v = s_glides[(unsigned long long)page << 48 | (unsigned long long)what << 32 | (unsigned)n];
    return v = toward(v, on ? 1.0f : 0.0f, on ? 24.0f : 9.0f);
}

/* ---------------------------------------------------------------------------
 * Drawing
 * -----------------------------------------------------------------------*/
static ID2D1SolidColorBrush* ink(unsigned rgb, float a = 1)
{
    s_br->SetColor(D2D1::ColorF(rgb, a * s_faint));
    return s_br;
}

static unsigned blend(unsigned a, unsigned b, float k)
{
    unsigned r = 0;
    for (int i = 0; i < 24; i += 8) r |= (unsigned)((float)(a >> i & 255) * (1 - k) + (float)(b >> i & 255) * k + .5f) << i;
    return r;
}

static void box(D2D1_RECT_F r, unsigned rgb, float rad = 0, float a = 1)
{
    if (rad > 0) s_rt->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), ink(rgb, a));
    else s_rt->FillRectangle(r, ink(rgb, a));
}

enum { LEFT, CENTRE, RIGHT };
static void text(const std::wstring& s, IDWriteTextFormat* f, D2D1_RECT_F r, unsigned rgb, int how = LEFT, bool wrap = false)
{
    f->SetTextAlignment(how == LEFT ? DWRITE_TEXT_ALIGNMENT_LEADING : how == RIGHT ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                                                   : DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(wrap ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    f->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    s_rt->DrawText(s.c_str(), (UINT32)s.size(), f, r, ink(rgb), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

static float width(const std::wstring& s, IDWriteTextFormat* f)
{
    static std::map<std::pair<IDWriteTextFormat*, std::wstring>, float> known;   /* asked for in every picture */
    const auto k = known.find({ f, s });
    if (k != known.end()) return k->second;
    if (known.size() > 2000) known.clear();
    IDWriteTextLayout* l = NULL;
    DWRITE_TEXT_METRICS m = {};
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    if (SUCCEEDED(s_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), f, 4000, 100, &l))) l->GetMetrics(&m);
    drop(l);
    return known[{ f, s }] = ceilf(m.widthIncludingTrailingWhitespace);
}

static ID2D1Bitmap* trophy_picture(const char* trp, int id)
{
    int w, h;
    unsigned char* rgba = athena_trophy_icon(trp, id, &w, &h);
    if (!rgba) return NULL;
    std::vector<unsigned char> b((size_t)w * (size_t)h * 4);
    for (size_t i = 0; i < b.size(); i += 4) {   /* to premultiplied BGRA */
        const unsigned a = rgba[i + 3];
        b[i] = (unsigned char)(rgba[i + 2] * a / 255);
        b[i + 1] = (unsigned char)(rgba[i + 1] * a / 255);
        b[i + 2] = (unsigned char)(rgba[i] * a / 255);
        b[i + 3] = (unsigned char)a;
    }
    athena_trophy_icon_free(rgba);
    ID2D1Bitmap* bm = NULL;
    s_rt->CreateBitmap(D2D1::SizeU((UINT32)w, (UINT32)h), b.data(), (UINT32)w * 4, D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &bm);
    return bm;
}

static void trophy_pictures_release(void)
{
    for (int i = 0; i < TROPHY_SETS; i++)
        for (ID2D1Bitmap*& b : s_bm_trophy[i]) drop(b);
}

static void target_release(void)
{
    trophy_pictures_release();
    art_release();
    drop(s_br);
    drop(s_rt);
}

static bool target(void)
{
    if (s_rt) return true;
    const float dpi = 96 * s_scale;
    const D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), dpi, dpi);
    if (FAILED(s_d2d->CreateDCRenderTarget(&p, &s_rt))) return false;
    s_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    if (SUCCEEDED(s_rt->CreateSolidColorBrush(D2D1::ColorF(0), &s_br))) return true;
    target_release();
    return false;
}

/* Notes an item, and tells whether it is under the mouse or chosen with the keys. */
static bool item(D2D1_RECT_F r, int what, int n)
{
    if (s_quiet) return false;
    s_items.push_back({ r, what, n });
    return s_running < 0 && (in(r, s_mouse) || (s_keys_used && (int)s_items.size() - 1 == s_focus[s_page]));
}

/* The keyboard's or controller's place, where a colour alone would not show it. */
static void mark(D2D1_RECT_F r, bool hot)
{
    if (hot && s_keys_used) s_rt->DrawRectangle(R(r.left - 4, r.top - 4, r.right + 4, r.bottom + 4), ink(C_GOLD), 2);
}

/* k: how much it is pointed at. */
static void button(D2D1_RECT_F r, const std::wstring& s, float k, bool first = false)
{
    box(r, first ? blend(C_TEXT, 0xFFFFFF, k) : blend(C_BUTTON, C_BUTTON_HOT, k), 2);
    if (!first) box(R(r.left, r.bottom - 2, r.left + (r.right - r.left) * k, r.bottom), C_GOLD);
    text(s, s_f_bold, r, first ? C_DARK : C_TEXT, CENTRE);
}

/* The i-th thing of a page comes in: from the side the page came from, or from below. */
struct Enter {
    float was;
    explicit Enter(int i) : was(s_faint)
    {
        const float k = s_moves ? ease(((float)s_in - (s_way ? .02f : .24f) - .035f * (float)(i > 12 ? 12 : i)) / .32f) : 1;
        s_faint *= k;
        s_rt->SetTransform(D2D1::Matrix3x2F::Translation((float)s_way * 46 * (1 - k), s_way ? 0 : 26 * (1 - k)));
        if (k < 1) s_moving = true;
    }
    ~Enter()
    {
        s_faint = was;
        s_rt->SetTransform(D2D1::Matrix3x2F::Identity());
    }
};

/* ---- the buttons named on the pages ---------------------------------------*/
enum { B_OK, B_BACK, B_X, B_Y, B_PREV, B_NEXT };

/* One on a round or wide ground, its middle at y; returns where it ends. */
static float chip(float x, float y, int b)
{
    static const wchar_t* const xbox[] = { L"A", L"B", L"X", L"Y", L"LB", L"RB" };
    static const wchar_t* const sony[] = { L"", L"", L"", L"", L"L1", L"R1" };
    static const wchar_t* const nintendo[] = { L"B", L"A", L"Y", L"X", L"L", L"R" };   /* by place, as the games have them */
    static const wchar_t* const keys[] = { L"Enter", L"Esc", L"", L"", L"PgUp", L"PgDn" };
    const bool pad = s_kind != PS3_PAD_KIND_KEYBOARD;
    const wchar_t* s = (s_kind == PS3_PAD_KIND_PLAYSTATION ? sony : s_kind == PS3_PAD_KIND_NINTENDO ? nintendo : pad ? xbox : keys)[b];
    const float w = pad && b < B_PREV ? 22 : width(s, s_f_chip) + 14;
    box(R(x, y - 11, x + w, y + 11), 0xFFFFFF, pad && b < B_PREV ? 11.0f : 4.0f, .18f);
    if (*s) {
        text(s, s_f_chip, R(x, y - 11, x + w, y + 11), C_TEXT, CENTRE);
    } else if (pad) {
        const float cx = x + 11, k = 5;
        if (b == B_OK) {
            s_rt->DrawLine({ cx - k, y - k }, { cx + k, y + k }, ink(C_TEXT), 1.8f);
            s_rt->DrawLine({ cx - k, y + k }, { cx + k, y - k }, ink(C_TEXT), 1.8f);
        } else if (b == B_BACK) {
            s_rt->DrawEllipse(D2D1::Ellipse({ cx, y }, k + .5f, k + .5f), ink(C_TEXT), 1.8f);
        } else if (b == B_X) {
            s_rt->DrawRectangle(R(cx - k, y - k, cx + k, y + k), ink(C_TEXT), 1.8f);
        } else {
            const D2D1_POINT_2F t[] = { { cx, y - k - 1 }, { cx + k + 1, y + k - 1 }, { cx - k - 1, y + k - 1 } };
            for (int i = 0; i < 3; i++) s_rt->DrawLine(t[i], t[(i + 1) % 3], ink(C_TEXT), 1.8f);
        }
    }
    return x + w;
}

/* The pages, each with its emblem; the chosen one's is on a coin, and the meander under them is gold there. */
static void draw_nav(void)
{
    const float open = clamp01(s_open.x);
    for (int i = 0; i < 20; i++) box(R(0, NAV * (float)i / 20, W, NAV * (float)(i + 1) / 20), C_BG, 0, (.86f - .5f * (float)i / 20) * (1 - open) + .9f * open);
    art_owl(46, 40, 28, s_t);
    text(L"Athena-R", s_f_name, R(68, 14, 200, 66), C_TEXT);
    if (s_keys_used) {
        chip(TAB0 - 38, 36, B_PREV);
        chip(TAB0 + TAB * (float)P_N + 6, 36, B_NEXT);
    }
    for (int i = 0; i < P_N; i++) {
        const float cx = TAB0 + TAB * ((float)i + .5f);
        const D2D1_RECT_F r = R(cx - TAB / 2, 2, cx + TAB / 2, NAV - 6);
        const bool on = i == s_page, hot = in(r, s_mouse) && s_running < 0;
        s_items.push_back({ r, I_PAGE, i });
        if (hot && !s_was_hot[i] && !on) s_since[i] = 0;
        s_was_hot[i] = hot;
        s_since[i] = s_moves ? s_since[i] + s_dt : 6;
        const float kon = glide(P_N, 0, i, on), khot = glide(P_N, 1, i, hot);
        const D2D1_POINT_2F m = s_mouse.x < 0 ? D2D1_POINT_2F{ cx, H / 2 } : s_mouse;
        const float dx = m.x - cx, dy = m.y - 33, d = fmaxf(sqrtf(dx * dx + dy * dy), 60);
        art_emblem({ k_emblems[i], cx, 32, kon, khot, s_t, s_since[i], dx / d, dy / d });
        text(tr(k_pages[i]), s_f_tab, R(cx - TAB / 2, 58, cx + TAB / 2, 76), blend(blend(C_MUTED, C_TEXT, khot), C_GOLD, kon), CENTRE);
    }
    const float to = TAB0 + TAB * (float)s_page;
    if (!s_gold1.x) s_gold0 = { to + 8, 0 }, s_gold1 = { to + TAB - 8, 0 };
    const bool right = to + 8 > s_gold0.x;   /* the end in front is the faster: it is drawn out on the way */
    spring(s_gold0, to + 8, right ? 13.0f : 21.0f, .72f);
    spring(s_gold1, to + TAB - 8, right ? 21.0f : 13.0f, .72f);
    art_meander(NAV - 8, s_gold0.x, s_gold1.x, s_moves ? (float)fmod(s_t * 5, 12) : 0);
    if (!s_keys_used) text(wide(ATHENA_VERSION), s_f_small, R(W - 130, 14, W - 12, 66), C_MUTED, RIGHT);
}

/* ---- the Play page --------------------------------------------------------*/
enum { STEP_DISC, STEP_RPCS3, STEP_UPDATE, STEP_BUILD, STEP_BUILDING, STEP_FAILED, STEP_NO_KIT, STEP_PLAY };
static int step_now(const Build& b)
{
    if (b.running) return STEP_BUILDING;
    if (s_disc != DISC_OK) return STEP_DISC;
    if (s_code == CODE_READY && s_programs) return STEP_PLAY;
    if (s_code == CODE_NO_KIT) return STEP_NO_KIT;
    if (b.wrong == "update") return STEP_UPDATE;
    if (!b.error.empty()) return STEP_FAILED;
    return s_programs ? STEP_BUILD : STEP_RPCS3;
}
static bool ready(void) { return s_disc == DISC_OK && s_code == CODE_READY && s_programs; }

static const float FOOT_STEP = 128;

/* The foot while something is still to be done: what, and one or two buttons. */
static void draw_step(int step, const Build& b)
{
    const float y0 = H - s_foot, x1 = W - 32;
    const D2D1_RECT_F b1 = R(x1 - 224, y0 + 20, x1, y0 + 60), b2 = R(x1 - 224, y0 + 70, x1, y0 + 110), one = R(x1 - 224, y0 + 43, x1, y0 + 87);
    const D2D1_RECT_F t = R(112, y0 + 26, b1.left - 36, H - 8), mid = R(t.left, y0, t.right, y0 + FOOT_STEP);
    const auto press = [](const D2D1_RECT_F& r, const char* s, int what, bool first) {
        const bool hot = item(r, what, 0);
        button(r, tr(s), glide(P_PLAY, what, 0, hot), first);
        mark(r, hot);
    };
    const bool works = step == STEP_BUILDING;
    art_emblem({ works || step == STEP_BUILD ? EMBLEM_ANVIL : EMBLEM_HELMET, 64, y0 + 64, 1, works ? 1.0f : 0.0f, s_t, works ? fmod(s_t, 3) : 6, 0, 1 });
    if (step == STEP_DISC) {
        static const char* const why[] = { "", "Choose your disc image (.iso) of God of War Collection, or its folder.",
            "The disc image is no longer where it was. Choose it again.", "Windows could not mount the disc image.",
            "This is another game. The port plays God of War Collection, BCUS98229.", "The game's files could not be linked into the vfs folder." };
        text(tr(s_disc < 0 ? "Looking for the disc..." : why[s_disc]), s_f_text, mid, s_disc > DISC_NONE ? C_RED : C_TEXT);
        if (s_disc > DISC_OK) press(one, "Choose...", I_DISC, true);
    } else if (step == STEP_NO_KIT) {
        text(tr("The games' code is not built, and the kit folder is not beside the program: unpack the whole download again."), s_f_text, t,
             C_RED, LEFT, true);
    } else if (step == STEP_RPCS3) {
        text(tr("RPCS3 is needed once, to open the update and decrypt the games' programs. Choose the one you have, or let the launcher "
                "download the official build (it is removed afterwards). Then the games' code is built on this PC, in about 5 minutes."),
             s_f_text, t, C_TEXT, LEFT, true);
        press(b1, "Choose rpcs3.exe...", I_RPCS3, true);
        press(b2, "Download RPCS3", I_FETCH, false);
    } else if (step == STEP_UPDATE) {
        text(s_update.empty() ? tr("The update 1.01 of the game is needed too, and it is neither beside your disc image nor in that RPCS3. Choose its .pkg, "
                                   "or the PARAM.SFO in the folder where it is installed.")
                              : tr(b.error.c_str()), s_f_text, t, s_update.empty() ? C_TEXT : C_RED, LEFT, true);
        press(b1, "Choose the update...", I_UPDATE, true);
        press(b2, "Choose rpcs3.exe...", I_RPCS3, false);
    } else if (step == STEP_BUILD) {
        text(tr(s_code == CODE_OLD ? "The games' code is from another version. It has to be built again, in about 5 minutes."
                                   : "The games' code is built on this PC from your copy, once: about 5 minutes."), s_f_text, mid, C_TEXT);
        press(one, "Build", I_BUILD, true);
    } else if (step == STEP_FAILED) {
        text(tr("Not built:") + L" " + tr(b.error.c_str()), s_f_text, t, C_RED, LEFT, true);
        press(b1, "Try again", I_BUILD, true);
        if (b.wrong == "game") press(b2, "Choose the disc...", I_DISC, false);
        else if (b.wrong == "rpcs3") press(b2, "Choose rpcs3.exe...", I_RPCS3, false);
        else press(b2, "Log", I_LOG, false);
    } else {   /* the meander on its edge turns to gold as far as it is */
        const std::wstring s = b.what.empty() ? tr("Starting...") : tr(b.what.c_str());
        wchar_t m[64] = L"", pc[16];
        if (b.left >= 90) swprintf(m, 64, tr("about %d min left").c_str(), (b.left + 30) / 60);
        else if (b.left >= 0) swprintf(m, 64, L"%ls", tr("about a minute left").c_str());
        swprintf(pc, 16, L"%d%%", b.permille / 10);
        static float at;
        at = b.permille / 1000.0f < at ? 0 : toward(at, b.permille / 1000.0f, 3);
        art_meander(y0 - 4, 0, W * at, s_moves ? (float)fmod(s_t * 5, 12) : 0);
        text(pc, s_f_big, R(t.left, y0 + 26, t.left + 60, y0 + 56), C_GOLD);
        text(s, s_f_bold, R(t.left + 62, y0 + 26, t.right, y0 + 56), C_TEXT);
        text(m, s_f_text, R(t.left, y0 + 26, t.right, y0 + 56), C_MUTED, RIGHT);
        text(tr("You can use the PC meanwhile. Stopped or closed, it goes on from there the next time."), s_f_small,
             R(t.left, y0 + 66, t.right, y0 + 106), C_MUTED, LEFT, true);
        press(one, "Stop", I_STOP, false);
    }
}

/* The picture settings a preset stands for. */
static const char* const k_preset_keys[] = { "render_scale", "scaling", "antialiasing", "anisotropy" };
struct Preset { const char* name; const char* v[4]; };
static const Preset k_presets[] = { { "Light", { "1", "bilinear", "off", "game" } },
                                    { "Balanced", { "1.5", "fsr1", "smaa", "16" } },
                                    { "Crisp", { "2", "fsr1", "smaa", "16" } } };

static const Option* option_of(const char* section, const char* key)
{
    for (int i = 0; i < athena_option_count(); i++)
        if (!strcmp(athena_option(i)->section, section) && !strcmp(athena_option(i)->key, key)) return athena_option(i);
    return NULL;
}

/* The one the settings are now, -1 for another mixture. */
static int preset_now(void)
{
    for (int p = 0; p < 3; p++) {
        bool same = true;
        for (int i = 0; i < 4; i++) {
            const Option* o = option_of("graphics", k_preset_keys[i]);
            const int v = o ? athena_option_value(*o) : -1;
            same = same && v >= 0 && !strcmp(o->values[v], k_presets[p].v[i]);
        }
        if (same) return p;
    }
    return -1;
}

static void preset_set(int p)
{
    for (int i = 0; i < 4; i++) ps3_settings_change("graphics", k_preset_keys[i], k_presets[p].v[i]);
}

static std::wstring pads_name(void)
{
    return tr(!s_pads ? "Keyboard" : s_pads_kind == PS3_PAD_KIND_PLAYSTATION ? "PlayStation controller"
              : s_pads_kind == PS3_PAD_KIND_NINTENDO ? "Nintendo controller" : "Xbox controller");
}

/* The gold line under the chosen one of some words: it slides from the last. */
struct Under { float x0, x1; };
static void underline(int what, int n, float x0, float x1, float y)
{
    static std::map<std::pair<int, int>, Under> was;
    const auto k = was.insert({ { what, n }, { x0, x1 } }).first;
    Under& u = k->second;
    u.x0 = toward(u.x0 / 100, x0 / 100, x0 < u.x0 ? 24.0f : 14.0f) * 100;
    u.x1 = toward(u.x1 / 100, x1 / 100, x1 > u.x1 ? 24.0f : 14.0f) * 100;
    box(R(u.x0, y, u.x1, y + 2), C_GOLD);
}

/* The foot once all is ready: what will be played with, the presets, the Collection's menu. */
static void draw_ready(bool can)
{
    const float y = H - FOOT;
    struct Word { std::wstring s; int what, n; bool on; };
    const int now = preset_now();
    std::vector<Word> words;
    for (int i = 0; i < 3; i++) words.push_back({ tr(k_presets[i].name), I_PRESET, i, i == now });
    if (now < 0) words.push_back({ tr("Custom"), -1, 0, true });
    const std::wstring menu = tr("Collection menu"), head = tr("Picture");
    const D2D1_RECT_F m = R(W - 32 - width(menu, s_f_bold) - 32, y + 13, W - 32, H - 13);
    float x = m.left - 34 + 22;
    for (const Word& w : words) x -= width(w.s, s_f_bold) + 22;
    const float x0 = x;
    for (const Word& w : words) {
        const float ww = width(w.s, s_f_bold);
        const D2D1_RECT_F r = R(x - 8, y + 14, x + ww + 8, H - 14);
        const bool hot = w.what >= 0 && item(r, w.what, w.n);
        text(w.s, w.on ? s_f_bold : s_f_text, R(x - 8, y, x + ww + 8, H), blend(C_MUTED, C_TEXT, w.on ? 1 : glide(P_PLAY, I_PRESET, w.n, hot)), CENTRE);
        if (w.on) underline(I_PRESET, 0, x, x + ww, y + 45);
        mark(R(r.left + 2, r.top + 2, r.right - 2, r.bottom - 2), hot);
        x += ww + 22;
    }
    float left = x0 - width(head, s_f_text) - 22;
    text(head, s_f_text, R(left, y, x0 - 18, H), C_MUTED);
    if (s_keys_used && s_kind != PS3_PAD_KIND_KEYBOARD) chip(left -= 32, y + 32, B_Y);
    const bool hot = can && item(m, I_PLAY, 0);
    button(m, menu, glide(P_PLAY, I_PLAY, 0, hot));
    mark(m, hot);

    if (!s_note.empty()) {
        text(s_note, s_f_small, R(48, y + (width(s_note, s_f_small) > left - 72 ? 14 : 23), left - 24, H - 8), s_note_bad ? C_RED : C_TEXT, LEFT, true);
        return;
    }
    const float p = s_moves ? (float)fmod(s_t / 2.6, 1) : 1;   /* its beacon */
    s_rt->DrawEllipse(D2D1::Ellipse({ 52, y + 32 }, 4 + 9 * p, 4 + 9 * p), ink(C_GOOD, .6f * (1 - p)), 1.4f);
    s_rt->FillEllipse(D2D1::Ellipse({ 52, y + 32 }, 4, 4), ink(C_GOOD));
    const std::wstring s = tr("Ready to play");
    text(s, s_f_text, R(66, y, 70 + width(s, s_f_text), H), C_TEXT);
    x = 66 + width(s, s_f_text) + 24;
    if (!s_card.empty()) {
        text(s_card, s_f_text, R(x, y, left - 20, H), C_MUTED);
        x += width(s_card, s_f_text) + 24;
    }
    text(pads_name(), s_f_text, R(x, y, left - 20, H), C_MUTED);
}

static std::wstring day(long long unix_time)
{
    const time_t when = (time_t)unix_time;
    struct tm tm;
    wchar_t d[64] = L"", h[32] = L"";
    if (!when || localtime_s(&tm, &when)) return L"?";
    const SYSTEMTIME t = { (WORD)(tm.tm_year + 1900), (WORD)(tm.tm_mon + 1), (WORD)tm.tm_wday, (WORD)tm.tm_mday, (WORD)tm.tm_hour, (WORD)tm.tm_min, 0, 0 };
    GetDateFormatEx(!strcmp(i18n_code(), "id") ? L"id-ID" : L"en-US", 0, &t, L"d MMM yyyy", d, 64, NULL);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &t, NULL, h, 32);
    return std::wstring(d) + L", " + h;
}

static const wchar_t* const k_games[] = { L"God of War", L"God of War II" };

static void draw_game(int g, float sel)
{
    static const wchar_t* const names[] = { L"God\nof War", L"God\nof War II" };
    const bool can = ready() && s_running < 0;
    const float base = H - s_foot - 40, x = g ? 742 - 252 * sel : 48, was = s_faint;
    float y = base;
    sel = clamp01(sel);
    if (g != s_game) s_faint *= 1 - clamp01(s_zoom * 2);
    if (ready()) {
        const std::wstring s = s_running == g + 1 ? tr(s_up ? "Running" : "Starting...") : tr("Play");
        const D2D1_RECT_F r = R(x, base - 50, x + fmaxf(width(s, s_f_big) + 88, 186), base);
        if (g == s_game) {
            const bool hot = can && item(r, I_PLAY, g + 1);
            const float k = glide(P_PLAY, I_PLAY, g + 1, hot), was2 = s_faint;
            s_faint *= sel;
            box(R(r.left - 5 * k, r.top - 5 * k, r.right + 5 * k, r.bottom + 5 * k), g ? 0x5BE3FF : 0xFF9A3C, 4, .35f * k);
            box(r, blend(C_TEXT, 0xFFFFFF, k), 2, can ? 1 : .6f);
            box(R(r.left, r.bottom - 3, r.right, r.bottom), g ? 0x2F8FB0 : 0xC2411E, 0, .9f);
            if (s_moves && can) {   /* a glint, sooner again with the mouse on it */
                const float q = (float)fmod(s_t / (3.4 - 1.6 * (hot ? 1 : 0)), 1) * 3;
                if (q < 1) {
                    s_rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
                    const float gx = r.left - 40 + (r.right - r.left + 80) * q;
                    s_rt->DrawLine({ gx - 14, r.bottom + 6 }, { gx + 14, r.top - 6 }, ink(g ? 0x9EE9FF : 0xFFC98A, .75f), 12);
                    s_rt->PopAxisAlignedClip();
                }
            }
            text(s, s_f_big, r, C_DARK, CENTRE);
            mark(r, hot);
            if (can && s_keys_used) chip(r.right + 16, base - 25, B_OK);
            s_faint = was2;
        }
        y -= 72 * sel;
    }
    const Trophies& t = s_trophies[g];
    const SaveCopy* last = !s_saves[g].empty() && s_saves[g][0].in_use ? &s_saves[g][0] : NULL;
    const std::wstring h1 = tr("Last save"), v1 = last ? day(last->when) : tr("None yet");
    text(h1, s_f_small, R(x, y - 40, x + 200, y - 22), 0xD8C9BC);
    text(v1, s_f_text, R(x, y - 22, x + 200, y), C_TEXT);
    if (t.set.count) {
        wchar_t b[64];
        const float x2 = x + fmaxf(width(h1, s_f_small), width(v1, s_f_text)) + 28;
        swprintf(b, 64, tr("%d of %d").c_str(), t.won_n, t.set.count);
        text(tr("Trophies"), s_f_small, R(x2, y - 40, x2 + 160, y - 22), 0xD8C9BC);
        text(b, s_f_text, R(x2, y - 22, x2 + 160, y), C_TEXT);
    }
    const float k = .6f + .4f * sel;
    s_rt->SetTransform(D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(x, y - 54 - 152 * k));
    text(names[g], s_f_head, R(-2, 0, 700, 240), C_TEXT, LEFT, true);
    s_rt->SetTransform(D2D1::Matrix3x2F::Identity());
    s_faint = was;
}

static void draw_play(void)
{
    const Build b = builder_state();
    const int step = step_now(b);
    static int was = -1;
    const float foot = step == STEP_PLAY ? FOOT : FOOT_STEP;
    if (was < 0) s_foot = foot;
    if (step != was) s_focus[P_PLAY] = 0;   /* on what the new step is for, or on Play */
    was = step;
    s_foot = toward(s_foot / 100, foot / 100, 9) * 100;
    draw_game(0, 1 - s_at.x);
    draw_game(1, s_at.x);
    box(R(0, H - s_foot, W, H), C_BG, 0, .94f);
    box(R(0, H - s_foot, W, H - s_foot + 1), C_GOLD, 0, .22f);
    if (step == STEP_PLAY) draw_ready(s_running < 0);
    else draw_step(step, b);
}

/* ---- the other pages ------------------------------------------------------*/
static void title(const std::wstring& s, const std::wstring& sub = L"", unsigned rgb = C_MUTED)
{
    const Enter e(0);
    text(s, s_f_page, R(X0, TITLE, X1, TITLE + 46), C_TEXT);
    text(sub, s_f_small, R(X0 + width(s, s_f_page) + 20, TITLE + 8, X1 - 280, TITLE + 46), rgb);
}

/* A row's ground: lit from its left end as it is pointed at. */
static void ground(D2D1_RECT_F r, float k)
{
    box(R(X0, r.top, X1, r.top + 1), C_LINE);
    if (k <= 0) return;
    box(R(r.left, r.top, r.left + (r.right - r.left) * (.7f + .3f * k), r.bottom), C_HOT, 0, k);
    const float half = (r.bottom - r.top) / 2 * k, mid = (r.top + r.bottom) / 2;
    box(R(r.left, mid - half, r.left + 3, mid + half), C_GOLD);
}

/* A row's ground, label and description; right: how much of it is its control's. */
static float row(float y, int what, int n, const std::wstring& label, const std::wstring& desc, float right)
{
    const D2D1_RECT_F r = R(X0 - 20, y, X1 + 20, y + ROW);
    const float k = glide(s_shown, what, n, item(r, what, n));
    ground(r, k);
    const D2D1_RECT_F d = R(X0 + 6 * k, y + 25, X1 - right - 28, y + ROW - 1);
    const bool two = width(desc, s_f_small) > d.right - X0;
    text(label, s_f_bold, R(d.left, y + (two ? 3 : 8), d.right, y + (two ? 24 : 30)), C_TEXT);
    text(desc, s_f_small, two ? R(d.left, y + 23, d.right + 6 * k, d.bottom) : R(d.left, y + 29, d.right + 6 * k, d.bottom), C_MUTED, LEFT, true);
    return k;
}

/* Values side by side with the one that is set underlined, from the right; how wide they are. */
static const float GAP = 22;
static float words_width(const std::vector<std::wstring>& w)
{
    float x = 0;
    for (const std::wstring& s : w) x += width(s, s_f_bold) + GAP;
    return x - GAP;
}

static void words(float x, float y, float h, const std::vector<std::wstring>& w, int now, int what, int n)
{
    for (size_t i = 0; i < w.size(); i++) {
        const float ww = width(w[i], s_f_bold);
        const D2D1_RECT_F r = R(x - GAP / 2, y, x + ww + GAP / 2, y + h);
        const bool on = (int)i == now;
        if (!s_quiet) s_choices.push_back({ r, what, n, (int)i });
        text(w[i], on ? s_f_bold : s_f_text, r, on || in(r, s_mouse) ? C_TEXT : C_MUTED, CENTRE);
        if (on) underline(what, what == I_SET ? s_shown : n, x, x + ww, y + h / 2 + 13);
        x += ww + GAP;
    }
}

static float draw_options(int tab, float y, int& at)
{
    static const float STEPPER = 270;
    for (int i = 0; i < athena_option_count(); i++) {
        const Option& o = *athena_option(i);
        if (o.tab != tab || !athena_option_applies(o)) continue;
        const Enter e(at++);
        const int v = athena_option_value(o);
        std::vector<std::wstring> w;
        for (int k = 0; k < o.n; k++) w.push_back(tr(athena_option_name(o, k)));
        const float all = words_width(w);
        if (all <= 400 && v >= 0) {
            row(y, I_OPTION, i, tr(o.label), tr(o.desc), all);
            words(X1 - all, y, ROW, w, v, I_OPTION, i);
        } else {   /* too many to show, or a value of the player's own: arrows; a click left of the middle goes back */
            const float k = row(y, I_OPTION, i, tr(o.label), tr(o.desc), STEPPER), l = X1 - STEPPER;
            const float n = glide(s_shown, I_OPTION + 1000, i * 64 + v + 1, true);   /* a new value comes up anew */
            text(L"\u2039", s_f_big, R(l - 4 * k, y - 3, l + 24, y + ROW - 3), v > 0 ? blend(C_MUTED, C_GOLD, k) : C_LINE, CENTRE);
            text(L"\u203A", s_f_big, R(X1 - 24, y - 3, X1 + 4 * k, y + ROW - 3), v + 1 < o.n ? blend(C_MUTED, C_GOLD, k) : C_LINE, CENTRE);
            text(v < 0 ? wide(ps3_settings_str(o.section, o.key, NULL, o.def)) : w[(size_t)v], s_f_bold, R(l + 24, y, X1 - 24, y + ROW - 4),
                 blend(C_GOLD, C_TEXT, n), CENTRE);
            for (int j = 0; j < o.n; j++) {   /* which of how many */
                const float x = (l + X1) / 2 + 9 * ((float)j - (float)(o.n - 1) / 2), on = glide(s_shown, I_OPTION + 2000, i * 64 + j, j == v);
                box(R(x - 2.5f - on, y + ROW - 12, x + 2.5f + on, y + ROW - 9), blend(C_LINE, C_GOLD, on));
            }
            if (v > 0 && !s_quiet) s_choices.push_back({ R(l - 10, y, l + STEPPER / 3, y + ROW), I_OPTION, i, v - 1 });
        }
        y += ROW;
    }
    return y;
}

static float draw_link(float y, int what, const char* label, const std::wstring& desc, const char* name, int& at)
{
    const Enter e(at++);
    const std::wstring s = tr(name);
    const float w = fmaxf(width(s, s_f_bold) + 36, 110), k = row(y, what, 0, tr(label), desc, w);
    button(R(X1 - w, y + 11, X1, y + 45), s, k);
    return y + ROW;
}

static int page_tab(void) { return s_page == P_GRAPHICS ? OPT_GRAPHICS : s_page == P_DISPLAY ? OPT_DISPLAY : s_page == P_CONTROLS ? OPT_CONTROLS : s_page == P_CHEATS ? OPT_CHEATS : s_page == P_MODS ? OPT_MODS : OPT_SYSTEM; }

/* A key's name as a key's top has it. */
static std::wstring key_top(const std::string& name)
{
    static const struct { const char* name; const wchar_t* s; } k[] = {
        { "Up", L"\u2191" }, { "Down", L"\u2193" }, { "Left", L"\u2190" }, { "Right", L"\u2192" }, { "Comma", L"," }, { "Period", L"." },
        { "Minus", L"-" }, { "Equals", L"=" }, { "Semicolon", L";" }, { "Slash", L"/" }, { "Grave", L"`" }, { "LBracket", L"[" },
        { "RBracket", L"]" }, { "Backslash", L"\\" }, { "Quote", L"'" }, { "NumPlus", L"Num +" }, { "NumMinus", L"Num -" },
        { "NumMultiply", L"Num *" }, { "NumDivide", L"Num /" }, { "NumDot", L"Num ." },
    };
    for (const auto& e : k) if (name == e.name) return e.s;
    if (name == "MouseLeft") return tr("Left click");
    if (name == "MouseRight") return tr("Right click");
    if (name == "MouseMiddle") return tr("Middle click");
    std::wstring s;   /* PageUp: Page Up */
    for (size_t i = 0; i < name.size(); i++) {
        const bool next = i && name.size() > 3 && ((name[i] >= 'A' && name[i] <= 'Z') || (name[i] >= '0' && name[i] <= '9'));
        if (next) s += L' ';
        s += (wchar_t)name[i];
    }
    return s;
}

/* The names in a line of [keyboard]. */
static std::vector<std::string> keys_of(int i)
{
    const Key& k = *athena_key(i);
    std::vector<std::string> v;
    for (const char* s = ps3_settings_str("keyboard", k.key, NULL, k.def); *s;) {
        while (*s == ' ' || *s == ',') s++;
        const char* e = s;
        while (*e && *e != ',') e++;
        const char* t = e;
        while (t > s && t[-1] == ' ') t--;
        if (t > s) v.emplace_back(s, t);
        s = e;
    }
    return v;
}

static float corner_button(float right, int what, const char* name)
{
    const std::wstring s = tr(name);
    const D2D1_RECT_F r = R(right - width(s, s_f_bold) - 32, TITLE + 8, right, TITLE + 42);
    const bool hot = item(r, what, 0);
    button(r, s, glide(s_shown, what, 0, hot));
    mark(r, hot);
    return r.left - 10;
}

/* The second page of Controls: every button with its keys, drawn as such. One that does two things is red. */
static void draw_keys(void)
{
    const int n = athena_key_count(), half = n / 2;
    std::map<std::string, int> uses;
    bool twice = false;
    for (int i = 0; i < n; i++) for (const std::string& s : keys_of(i)) twice |= ++uses[s] > 1;
    title(tr("Keyboard"), tr(s_capture >= 0 ? "Press the new key. Esc: cancel. Delete: no key."
                             : twice ? "A red key is used twice." : "Choose a button, then press its new key."),
          s_capture >= 0 ? C_GOLD : twice ? C_RED : C_MUTED);
    const float cw = (X1 - X0 - 48) / 2, h = 42;
    for (int i = 0; i < n; i++) {
        const Enter e(1 + i % half);
        const float x = X0 + (cw + 48) * (float)(i / half), y = TOP + h * (float)(i % half), mid = y + h / 2;
        const D2D1_RECT_F r = R(x - 14, y, x + cw + 14, y + h);
        const bool wait = s_capture == i, hot = item(r, I_KEY, i);
        const float k = glide(s_shown, I_KEY, i, hot || wait);
        box(R(x, y, x + cw, y + 1), C_LINE);
        if (i % half == half - 1) box(R(x, y + h, x + cw, y + h + 1), C_LINE);
        if (k > 0) {
            box(R(r.left, y, r.left + (r.right - r.left) * (.7f + .3f * k), y + h), C_HOT, 0, k);
            box(R(r.left, mid - h / 2 * k, r.left + 3, mid + h / 2 * k), C_GOLD);
        }
        text(tr(athena_key(i)->label), s_f_text, R(x + 6 * k, y, x + cw, y + h), C_TEXT);
        float right = x + cw;
        if (wait) {
            const float p = s_moves ? .5f + .5f * sinf((float)fmod(s_t * 5, 6.2831853)) : 1;
            const std::wstring s = tr("Press a key...");
            const D2D1_RECT_F c = R(right - width(s, s_f_bold) - 24, y + 7, right, y + h - 7);
            s_rt->DrawRoundedRectangle(D2D1::RoundedRect(c, 5, 5), ink(C_GOLD, .35f + .65f * p), 1.6f);
            text(s, s_f_bold, c, C_GOLD, CENTRE);
            continue;
        }
        const std::vector<std::string> v = keys_of(i);
        if (v.empty()) text(L"\u2013", s_f_bold, R(x, y, right, y + h), C_DIM, RIGHT);
        for (size_t j = v.size(); j-- > 0;) {
            const std::wstring s = key_top(v[j]);
            const bool red = uses[v[j]] > 1;
            const D2D1_RECT_F c = R(right - fmaxf(width(s, s_f_chip) + 18, 30), y + 7, right, y + h - 7);
            box(c, red ? C_RED : blend(C_LINE, C_GOLD, k * .8f), 5);
            box(R(c.left + 1.2f, c.top + 1.2f, c.right - 1.2f, c.bottom - 3.6f), blend(C_BUTTON, C_BUTTON_HOT, k), 4);
            text(s, s_f_chip, R(c.left, c.top, c.right, c.bottom - 2.5f), red ? C_RED : C_TEXT, CENTRE);
            right = c.left - 6;
        }
    }
    const Enter e(half + 1);
    corner_button(corner_button(X1, I_KEYS_RESET, "Defaults"), I_BACK, "Back");
}

static float draw_mods(float y, int& at)
{
    y = draw_link(y, I_MODS, "Mods folder", tr("A folder here for each mod. docs/MODS.md tells how to make one, or an HD pack from your disc."), "Open", at);
    const size_t most = (size_t)((END - y) / ROW);
    const std::vector<std::wstring> onoff = { tr("Off"), tr("On") };
    for (size_t i = 0; i < s_mods.size(); i++) {
        const Enter e(at++);
        const Mod& m = s_mods[i];
        wchar_t b[128];
        if (i + 1 == most && s_mods.size() > most) {   /* no room for the rest: they are on or off as they were */
            swprintf(b, 64, L"+ %d", (int)(s_mods.size() - i));
            text(b, s_f_text, R(X0, y, X1, y + 40), C_MUTED);
            return y + 40;
        }
        swprintf(b, 128, tr("%d pictures, %d MB").c_str(), m.pictures, (int)((m.bytes + 0xFFFFF) >> 20));
        row(y, I_MOD, (int)i, m.name, b, words_width(onoff));
        words(X1 - words_width(onoff), y, ROW, onoff, m.on, I_MOD, (int)i);
        y += ROW;
    }
    if (s_mods.empty()) {
        const Enter e(at++);
        text(tr("No mods yet."), s_f_text, R(X0, y + 10, X1, y + 40), C_MUTED);
        y += 48;
    }
    return y;
}

static void draw_settings(void)
{
    if (s_shown == P_CONTROLS && s_keys) { draw_keys(); return; }
    static const int tabs[P_N] = { 0, OPT_GRAPHICS, OPT_DISPLAY, OPT_CONTROLS, OPT_CHEATS, OPT_MODS, 0, 0, OPT_SYSTEM };
    title(tr(k_pages[s_shown]));
    int at = 1;
    float y = TOP;
    if (s_shown == P_CONTROLS) y = draw_link(y, I_KEYS, "Keyboard", tr("Which key is which button."), "Keys...", at);
    y = draw_options(tabs[s_shown], y, at);
    if (s_shown == P_MODS) y = draw_mods(y, at);
    if (s_shown == P_SYSTEM) {
        y = draw_options(OPT_LAUNCHER, y, at);
        const wchar_t* p = session_disc_path();
        y = draw_link(y, I_DISC, "Disc", *p ? p : s_disc == DISC_OK ? tr("Found in the vfs folder.") : tr("None chosen yet."), "Choose...", at);
        y = draw_link(y, I_SAVES, "Save folder", tr("The saves of both games and their copies."), "Open", at);
        y = draw_link(y, I_LOGS, "Logs", tr("What each session wrote down, for when something goes wrong."), "Open", at);
    }
    const Enter e(at);
    box(R(X0, y, X1, y + 1), C_LINE);
    corner_button(X1, I_RESET, "Defaults");
}

/* The two games side by side in a list page's head. */
static void draw_sets(const std::vector<std::wstring>& w)
{
    const Enter e(1);
    const D2D1_RECT_F g = R(X1 - words_width(w), TITLE + 4, X1, TITLE + 42);
    mark(R(g.left - 6, g.top + 2, g.right + 6, g.bottom), item(g, I_SET, 0));
    words(g.left, g.top, g.bottom - g.top, w, s_set, I_SET, 0);
}

/* A list of n under the head, scrolled so that the one chosen with the keys is in view. */
template <class F> static void list(int n, int what, float h, F draw)
{
    const float seen_h = END - TOP, most = h * (float)n - seen_h;
    if (!s_quiet && s_keys_used && s_focus[s_page] > 0) {
        const float y = h * (float)(s_focus[s_page] - 1);
        if (s_scroll_to > y) s_scroll_to = y;
        if (s_scroll_to < y + h - seen_h) s_scroll_to = y + h - seen_h;
    }
    s_scroll_to = fmaxf(fminf(s_scroll_to, most), 0);
    s_scroll = toward(s_scroll / 100, s_scroll_to / 100, 16) * 100;
    for (int i = 0; i < n; i++) {
        const float y = TOP + h * (float)i - s_scroll;
        const D2D1_RECT_F r = R(X0 - 20, y, X1 + 20, y + h);
        const bool hot = item(R(r.left, fmaxf(y, TOP), r.right, fminf(y + h, END)), what, i);
        if (y > END || y + h < TOP) continue;
        const Enter e(1 + (int)((y - TOP) / h));
        s_rt->PushAxisAlignedClip(R(0, TOP, W, END), D2D1_ANTIALIAS_MODE_ALIASED);
        const float k = glide(s_shown, what, s_set << 16 | i, hot);
        ground(r, k);
        draw(i, y, k);
        s_rt->PopAxisAlignedClip();
    }
    if (most > 0) {   /* where in it */
        const float a = TOP + seen_h * s_scroll / (seen_h + most), b = a + seen_h * seen_h / (seen_h + most);
        box(R(X1 + 26, TOP, X1 + 28, END), C_LINE);
        box(R(X1 + 26, a, X1 + 28, b), C_GOLD, 0, .8f);
    }
}

static void draw_saves(void)
{
    const std::vector<SaveCopy>& v = s_saves[s_set];
    title(tr("Saves"), s_said ? tr(s_said) : L"", s_said_bad ? C_RED : C_GOLD);
    draw_sets({ k_games[0], k_games[1] });
    if (v.empty()) {
        const Enter e(2);
        text(tr("No save yet. Each time a game saves, the save before it is kept as a copy: the last 20."), s_f_text, R(X0, TOP, X1, TOP + 40), C_MUTED);
        return;
    }
    list((int)v.size(), I_COPY, ROW, [&](int i, float y, float k) {
        const SaveCopy& s = v[(size_t)i];
        const bool sure = s_sure == i;
        text(day(s.when), s_f_bold, R(X0 + 6 * k, y + 8, X1 - 240, y + 30), s.in_use ? C_GOLD : C_TEXT);
        text(tr(s.in_use ? "The save the game loads, with all its slots." : sure ? "The one in use now is kept as a copy."
                         : "A copy, with all its slots."), s_f_small, R(X0 + 6 * k, y + 29, X1 - 240, y + ROW), C_MUTED, LEFT, true);
        if (s.in_use) {
            text(tr("In use"), s_f_bold, R(X1 - 200, y, X1, y + ROW), C_GOLD, RIGHT);
        } else {
            const std::wstring b = tr(sure ? "Press again" : "Put back");
            button(R(X1 - fmaxf(width(b, s_f_bold) + 36, 130), y + 11, X1, y + 45), b, k, sure);
        }
    });
}

static const float TROW = 64;

static void draw_trophies(void)
{
    title(tr("Trophies"));
    const Trophies& t = s_trophies[s_set];
    std::vector<std::wstring> w;
    for (int i = 0; i < TROPHY_SETS; i++) {
        wchar_t b[96];
        swprintf(b, 96, L"%ls  %d/%d", k_games[i], s_trophies[i].won_n, s_trophies[i].set.count);
        w.push_back(b);
    }
    draw_sets(w);
    if (!t.set.count) {
        const Enter e(2);
        text(tr("The game's trophy list could not be read."), s_f_text, R(X0, TOP, X1, TOP + 40), C_MUTED);
        return;
    }
    static const char* const grades[] = { "", "Platinum", "Gold", "Silver", "Bronze" };
    static const unsigned colours[] = { C_TEXT, 0xB9D3E8, 0xFFCC6A, 0xC9CDD4, 0xD08A5A };
    list(t.set.count, I_TROPHY, TROW, [&](int i, float y, float k) {
        const PS3TrophyEntry& e = t.set.t[i];
        const bool won = t.won[i], hidden = e.hidden && !won;
        const int grade = e.grade >= 1 && e.grade <= 4 ? e.grade : 0;
        if (!hidden) {
            ID2D1Bitmap*& bm = s_bm_trophy[s_set][i];
            if (!bm) bm = trophy_picture(t.set.path, i);
            const float g = 3 * k;
            if (bm) s_rt->DrawBitmap(bm, R(X0 - g, y + 8 - g, X0 + 48 + g, y + 56 + g), (won ? 1 : .35f) * s_faint);
        } else {
            text(L"?", s_f_big, R(X0, y, X0 + 48, y + TROW), C_DIM, CENTRE);
        }
        text(hidden ? tr("Hidden trophy") : wide(e.name), s_f_bold, R(X0 + 66, y + 9, X1 - 180, y + 32), won ? C_TEXT : C_MUTED);
        text(hidden ? tr("What it takes is shown once it is earned.") : wide(e.detail), s_f_small, R(X0 + 66, y + 32, X1 - 180, y + 54),
             won ? C_MUTED : C_DIM);
        text(tr(grades[grade]), s_f_bold, R(X1 - 175, y + 9, X1, y + 32), won ? colours[grade] : C_DIM, RIGHT);
        if (won && t.when[i]) text(day(t.when[i]), s_f_small, R(X1 - 175, y + 32, X1, y + 54), C_MUTED, RIGHT);
    });
}

/* What the buttons do on these pages, for whoever uses them. */
static void draw_hints(void)
{
    if (!s_keys_used || s_capture >= 0) return;
    const float y = H - 17;
    float x = X0;
    const struct { int b; const char* s; } h[] = { { B_OK, "Choose" }, { B_BACK, "Back" }, { B_X, "Defaults" } };
    const int n = s_shown == P_TROPHIES || s_shown == P_SAVES || s_kind == PS3_PAD_KIND_KEYBOARD ? 2 : 3;
    for (int i = 0; i < n; i++) {
        const std::wstring s = tr(h[i].s);
        x = chip(x, y, h[i].b) + 8;
        text(s, s_f_small, R(x, y - 12, X1, y + 12), C_MUTED);
        x += width(s, s_f_small) + 24;
    }
}

/* Everything on its way goes on by the time since the last picture. */
static void advance(void)
{
    static LARGE_INTEGER last, per;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!per.QuadPart) { QueryPerformanceFrequency(&per); last = now; }
    s_dt = fminf((float)((double)(now.QuadPart - last.QuadPart) / (double)per.QuadPart), .05f);
    last = now;
    BOOL windows = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &windows, 0);
    s_moves = windows && ps3_settings_bool("launcher", "animations", NULL, 1);
    s_t = s_moves ? s_t + s_dt : 5.3;   /* a moment when nothing is halfway */
    s_in += s_dt;
    s_moving = false;

    const float x = art_seam(s_at.x, s_mouse.y);
    const bool worlds = s_page == P_PLAY && s_running < 0;
    const bool other = worlds && s_mouse.y > NAV && s_mouse.y < H - s_foot && (s_game ? s_mouse.x < x : s_mouse.x > x);
    const float to = s_game ? (other ? .93f : 1) : other ? .07f : 0, was = s_at.x - to;
    spring(s_at, to, 13.5f, .58f);
    if (s_landing && s_moves && was * (s_at.x - to) <= 0) {
        s_landing = false;
        for (int i = 0; i < 26; i++) {
            const float y = 90 + (float)(i * 211 % 560);
            art_sparks(art_seam(s_at.x, y), y, 3, 330, s_game ? (i % 3 ? 0x7FE6FF : 0xFFF0C8) : i % 3 ? 0xFFB24A : 0xFFF0C8);
        }
    }
    if (s_hold > 0 && s_moves) { s_hold -= s_dt; s_moving = true; }
    else spring(s_open, s_page != P_PLAY, 14, s_page == P_PLAY ? .8f : 1);
    spring(s_px, s_mouse.x < 0 || !worlds ? 0 : 2 * s_mouse.x / W - 1, 5, 1);
    spring(s_py, s_mouse.x < 0 || !worlds ? 0 : 2 * s_mouse.y / H - 1, 5, 1);
    const float in = s_running > 0 ? 1.0f : 0.0f;
    if (!s_moves) s_zoom = 0;
    else if (s_zoom != in) {
        s_zoom = in > 0 ? fminf(s_zoom + s_dt / .65f, 1) : fmaxf(s_zoom - s_dt / .7f, 0);
        s_moving = true;
    }
    if (s_page != P_PLAY) s_shown = s_page;
}

static void draw(HDC dc)
{
    RECT rc;
    GetClientRect(s_hwnd, &rc);
    if (!target() || FAILED(s_rt->BindDC(dc, &rc))) return;
    static ID2D1DCRenderTarget* made;   /* the target the worlds are for */
    if (made != s_rt || !art_ready()) {
        if (!art_make(s_d2d, s_rt)) { target_release(); return; }
        made = s_rt;
    }
    advance();
    s_items.clear();
    s_choices.clear();
    s_rt->BeginDraw();
    s_rt->SetTransform(D2D1::Matrix3x2F::Identity());
    s_rt->Clear(D2D1::ColorF(C_BG));
    art_worlds({ s_at.x, s_open.x, s_zoom, s_game, s_t, s_px.x, s_py.x });
    const float open = clamp01(s_open.x);
    const float l = art_seam(s_at.x, 0) * (1 - open) + STRIP * open, r = art_seam(s_at.x, H) * (1 - open) + (W - STRIP) * open;
    if (open < .5f || s_page == P_PLAY) {
        s_quiet = s_page != P_PLAY;
        s_faint = clamp01(1 - open * 2.2f);
        draw_play();
    }
    s_quiet = s_page == P_PLAY;
    if (open > 0 && r > l) {
        s_rt->PushAxisAlignedClip(R(l, 0, r, H), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        s_faint = s_page == P_PLAY ? clamp01(open * 3 - 2) : clamp01(open * 2.5f - 1);
        if (s_shown < 0) art_owl(W / 2, H / 2, 130 * clamp01(open * 2 - 1), s_t + 6.05);   /* as the launcher comes up; it blinks */
        else {
            const float come = s_moves ? ease(((float)s_in - .2f) / .7f) : 1;
            art_watermark({ k_emblems[s_shown], W - STRIP - 170, H - 190 + 40 * (1 - come), 1, 0, s_t, s_since[s_shown], .3f * sinf((float)fmod(s_t * .7, 6.2831853)), 0 },
                          9, .085f * come * s_faint);
        }
        if (s_shown < 0) {
        } else if (s_shown == P_SAVES) draw_saves();
        else if (s_shown == P_TROPHIES) draw_trophies();
        else draw_settings();
        if (s_shown >= 0) draw_hints();
        s_rt->PopAxisAlignedClip();
    } else if (s_page != P_PLAY) {   /* already to be chosen from */
        s_moving = true;
    }
    s_quiet = false;
    s_faint = 1;
    s_own = (int)s_items.size();
    draw_nav();
    if (s_page == P_PLAY) {   /* last: what lies on them comes first */
        const float x = art_seam((float)s_game, H / 2);
        s_items.push_back({ s_game ? R(0, NAV, x, H - s_foot) : R(x, NAV, W, H - s_foot), I_GAME, !s_game });
    }
    if (art_sparks_draw(s_dt)) s_moving = true;
    if (s_rt->EndDraw() == D2DERR_RECREATE_TARGET) {
        target_release();
        redraw();
    }
}

/* ---------------------------------------------------------------------------
 * What the items do
 * -----------------------------------------------------------------------*/
static void keep(void)
{
    if (ps3_settings_keep() == 0) return;
    s_note = tr("The settings file could not be written.");
    s_note_bad = true;
}

/* What the pages say of the games: again after each one. */
static void progress_read(void)
{
    for (int i = 0; i < TROPHY_SETS; i++) athena_trophies_read(i, &s_trophies[i]);
    for (int i = 0; i < SAVES_GAMES; i++) s_saves[i] = athena_saves_read(i);
}

/* Controls and its second page, either way. */
static void show_keys(bool on)
{
    s_capture = -1;
    if (on == s_keys) return;
    s_keys = on;
    s_way = on ? 1 : -1;
    s_in = 0;
    if (on) s_keys_from = s_focus[P_CONTROLS];
    s_focus[P_CONTROLS] = on ? 0 : s_keys_from;
}

static void page(int p)
{
    s_sure = -1;
    s_said = NULL;
    if (p == s_page) { show_keys(false); return; }
    if (s_page == P_CONTROLS && s_keys) { s_keys = false; s_capture = -1; s_focus[P_CONTROLS] = s_keys_from; }
    s_way = s_page == P_PLAY || p == P_PLAY ? 0 : p > s_page ? 1 : -1;
    s_page = p;
    s_in = 0;
    s_since[p] = 0;
    s_scroll = s_scroll_to = 0;
    if (p == P_PLAY) s_focus[p] = 0;
    if (p == P_MODS) s_mods = athena_mods();
    if (s_moves) art_sparks(TAB0 + TAB * ((float)p + .5f), 32, 14, 190, 0xFFCC6A);
}

static void choose_set(int g)
{
    if (g == s_set || g < 0 || g >= TROPHY_SETS) return;
    s_way = g > s_set ? 1 : -1;
    s_set = g;
    s_in = 0;
    s_scroll = s_scroll_to = 0;
    s_sure = -1;
    s_said = NULL;
}

static void choose_game(int g)
{
    if (g == s_game || s_running >= 0) return;
    s_game = g;
    s_landing = true;
}

static void set_option(const Option& o, int i)
{
    if (i == athena_option_value(o)) return;
    ps3_settings_change(o.section, o.key, o.values[i]);
    if (!strcmp(o.key, "menu_language")) i18n_set(o.values[i]);
    keep();
}

static void step(const Option& o, int by, bool round)
{
    const int was = athena_option_value(o);
    int i = was < 0 ? 0 : was + by;
    if (i < 0) i = round ? o.n - 1 : 0;
    if (i >= o.n) i = round ? 0 : o.n - 1;
    set_option(o, i);
}

static void switch_mod(int i, bool on)
{
    s_mods[(size_t)i].on = on;
    athena_mod_switch(s_mods[(size_t)i].name, on);
    keep();
}

/* A copy of a save is put back when it is asked for twice. */
static void put_back(int i)
{
    std::vector<SaveCopy>& v = s_saves[s_set];
    if (i < 0 || i >= (int)v.size() || v[(size_t)i].in_use || s_running >= 0) return;
    s_said = NULL;
    if (s_sure != i) { s_sure = i; return; }
    s_sure = -1;
    s_said_bad = athena_saves_restore(s_set, v[(size_t)i].dir) != 0;
    s_said = s_said_bad ? "It could not be put back. The save in use is unchanged." : "Put back. The save in use before it is among the copies.";
    v = athena_saves_read(s_set);
    s_scroll_to = 0;
    s_focus[P_SAVES] = 1;
}

static void on_build(void) { PostMessageW(s_hwnd, WM_BUILD, 0, 0); }
static void look_code(void)
{
    s_code = builder_code();
    s_programs = session_programs_ready() != 0;
}

static void on_shown(void) { PostMessageW(s_hwnd, WM_SHOWN, 0, 0); }

struct Start { int program, x, y; };
static DWORD WINAPI game_thread(LPVOID p)
{
    const Start s = *(Start*)p;
    delete (Start*)p;
    const long long code = session_play(s.program, s.x, s.y, on_shown);
    PostMessageW(s_hwnd, WM_ENDED, 0, (LPARAM)code);
    return 0;
}

static void play(int program)
{
    if (s_running >= 0) return;
    RECT r;
    GetWindowRect(s_hwnd, &r);
    if (program) {
        ps3_settings_change("launcher", "game", athena_program_name(program));
        keep();
        if (s_moves) art_sparks((s_game ? 490.0f : 48.0f) + 93, H - FOOT - 65, 70, 520, s_game ? 0x7FE6FF : 0xFFB24A);
    }
    s_running = program;
    s_up = false;
    s_note = program ? L"" : tr("Starting...");
    s_note_bad = false;
    ps3_pad_controllers_close();   /* the game's now */
    HANDLE h = CreateThread(NULL, 0, game_thread, new Start{ program, (r.left + r.right) / 2, (r.top + r.bottom) / 2 }, 0, NULL);
    if (h) CloseHandle(h);
    else s_running = -1;
}

static void ended(long long code)
{
    s_running = -1;
    if (code == 0 && !strcmp(ps3_settings_str("launcher", "after", NULL, "return"), "close")) {
        DestroyWindow(s_hwnd);
        return;
    }
    s_note = L"";
    s_note_bad = code != 0;
    if (code == -1) {
        s_note = tr("The game could not be started.");
    } else if (code) {
        wchar_t b[32];
        swprintf(b, 32, L" (0x%llX)", code);
        s_note = tr("The game ended unexpectedly. The newest log says more: System, Logs.") + b;
    }
    char path[1100];   /* the game's own menu may have changed them */
    snprintf(path, sizeof path, "%s", ps3_settings_path());
    ps3_settings_load(path);
    i18n_set(ps3_settings_str("system", "menu_language", "ATHENA_LANG", "auto"));
    progress_read();
    ShowWindow(s_hwnd, SW_SHOW);
    SetForegroundWindow(s_hwnd);
}

static DWORD WINAPI disc_thread(LPVOID p)
{
    std::wstring* picked = (std::wstring*)p;
    const int r = picked->empty() ? session_disc() : session_disc_use(picked->c_str());
    delete picked;
    PostMessageW(s_hwnd, WM_DISC, 0, r);
    return 0;
}

static void find_disc(const std::wstring& picked)
{
    s_disc = -1;
    HANDLE h = CreateThread(NULL, 0, disc_thread, new std::wstring(picked), 0, NULL);
    if (h) CloseHandle(h);
}

/* The file the player picks, "" for none. */
static std::wstring choose_file(const std::wstring& head, const std::wstring& name, const wchar_t* pattern)
{
    IFileOpenDialog* d = NULL;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return L"";
    const COMDLG_FILTERSPEC spec[] = { { name.c_str(), pattern } };
    d->SetFileTypes(1, spec);
    d->SetTitle(head.c_str());
    IShellItem* it = NULL;
    PWSTR p = NULL;
    std::wstring path;
    if (SUCCEEDED(d->Show(s_hwnd)) && SUCCEEDED(d->GetResult(&it)) && SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) path = p;
    if (p) CoTaskMemFree(p);
    drop(it);
    drop(d);
    return path;
}

static void choose_disc(void)
{
    if (s_running >= 0 || s_disc == -1 || builder_state().running) return;
    std::wstring path = choose_file(tr("The disc image, or PS3_DISC.SFB in the game's folder"), tr("Disc image"), L"*.iso;PS3_DISC.SFB");
    const size_t slash = path.find_last_of(L'\\');
    if (slash != std::wstring::npos && !_wcsicmp(path.c_str() + slash + 1, L"PS3_DISC.SFB")) path.resize(slash);
    if (path.empty()) return;
    builder_forget();
    find_disc(path);
}

static void build(void)
{
    if (s_disc != DISC_OK || s_running >= 0) return;
    if (!s_programs && s_rpcs3.empty()) { builder_forget(); return; }   /* back to asking for it */
    builder_start(s_programs ? L"" : s_update, s_programs ? L"" : s_rpcs3, on_build);
}

static void open_folder(std::wstring d)
{
    for (wchar_t& c : d) if (c == L'/') c = L'\\';
    ShellExecuteW(s_hwnd, L"open", d.c_str(), NULL, NULL, SW_SHOWNORMAL);
}

static void set_key(const char* name)
{
    ps3_settings_change("keyboard", athena_key(s_capture)->key, name);
    s_capture = -1;
    keep();
}

/* by: -1 or 1 for left and right on it, 0 for a click or Enter. */
static void act(const Item& it, int by)
{
    if ((by && it.what != I_OPTION && it.what != I_SET && it.what != I_MOD) || s_running >= 0) return;
    if (it.what != I_COPY) s_sure = -1;
    switch (it.what) {
    case I_PAGE: page(it.n); break;
    case I_GAME: choose_game(it.n); break;
    case I_PRESET:
        preset_set(it.n);
        keep();
        break;
    case I_PLAY: play(it.n); break;
    case I_OPTION: step(*athena_option(it.n), by ? by : 1, !by); break;
    case I_RESET: {
        const int tab = page_tab();
        for (int i = 0; i < athena_option_count(); i++) {
            const Option& o = *athena_option(i);
            if (o.tab == tab || (tab == OPT_SYSTEM && o.tab == OPT_LAUNCHER)) ps3_settings_change(o.section, o.key, o.def);
        }
        if (tab == OPT_MODS) {
            ps3_settings_change("mods", "off", "");
            s_mods = athena_mods();
        }
        i18n_set(ps3_settings_str("system", "menu_language", NULL, "auto"));
        keep();
        break;
    }
    case I_DISC: choose_disc(); break;
    case I_RPCS3: {
        const std::wstring p = choose_file(tr("Your RPCS3"), L"rpcs3.exe", L"rpcs3.exe");
        if (p.empty()) break;
        s_rpcs3 = p;
        build();
        break;
    }
    case I_FETCH:
        s_rpcs3 = L"download";
        build();
        break;
    case I_UPDATE: {
        std::wstring p = choose_file(tr("The update 1.01: its .pkg, or PARAM.SFO where it is installed"), tr("Update"), L"*.pkg;PARAM.SFO");
        if (p.empty()) break;
        if (p.size() > 10 && !_wcsicmp(p.c_str() + p.size() - 10, L"\\PARAM.SFO")) p.resize(p.size() - 10);
        s_update = p;
        build();
        break;
    }
    case I_BUILD: build(); break;
    case I_STOP: builder_stop(); break;
    case I_LOG: open_folder(builder_log()); break;
    case I_SAVES: open_folder(wide(getenv("PS3_HDD0_ROOT")) + L"\\home\\00000001"); break;
    case I_LOGS: open_folder(std::wstring(session_home()) + L"\\logs"); break;
    case I_SET: choose_set(by ? s_set + by : (s_set + 1) % TROPHY_SETS); break;
    case I_COPY: put_back(it.n); break;
    case I_KEYS: show_keys(true); break;
    case I_KEY: s_capture = it.n; break;
    case I_KEYS_RESET:
        for (int i = 0; i < athena_key_count(); i++) ps3_settings_change("keyboard", athena_key(i)->key, athena_key(i)->def);
        keep();
        break;
    case I_BACK: show_keys(false); break;
    case I_MODS:
        CreateDirectoryW(athena_mods_folder().c_str(), NULL);
        open_folder(athena_mods_folder());
        break;
    case I_MOD: switch_mod(it.n, by ? by > 0 : !s_mods[(size_t)it.n].on); break;
    }
}

/* ---------------------------------------------------------------------------
 * The mouse, the keys, a controller
 * -----------------------------------------------------------------------*/
enum { K_NONE, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_OK, K_BACK, K_PREV, K_NEXT, K_DEFAULTS, K_PRESET };

/* The own item nearest in a direction: side by side only if there is one in that row. */
static int neighbour(int from, int dx, int dy)
{
    const D2D1_RECT_F a = s_items[(size_t)from].r;
    const float ax = (a.left + a.right) / 2, ay = (a.top + a.bottom) / 2;
    int best = from;
    float least = 1e9f;
    for (int i = 0; i < s_own; i++) {
        const D2D1_RECT_F b = s_items[(size_t)i].r;
        const float x = (b.left + b.right) / 2 - ax, y = (b.top + b.bottom) / 2 - ay;
        if (i == from || (dy && (y * (float)dy <= 1)) || (dx && (x * (float)dx <= 1 || fabsf(y) > 20))) continue;
        const float d = dy ? fabsf(y) * 4 + fabsf(x) : fabsf(x);
        if (d < least) { least = d; best = i; }
    }
    return best;
}

/* kind: the PS3_PAD_KIND_* it came from. */
static void key(int k, int kind)
{
    if (s_running >= 0 || s_items.empty()) return;
    s_kind = kind;
    s_mouse = { -1, -1 };   /* only one thing is lit */
    const bool first = !s_keys_used;
    s_keys_used = true;
    int& f = s_focus[s_page];
    if (f >= s_own) f = s_own ? s_own - 1 : 0;
    if (k == K_PREV || k == K_NEXT) {
        page((s_page + (k == K_NEXT ? 1 : P_N - 1)) % P_N);
    } else if (k == K_BACK) {
        page(s_keys ? P_CONTROLS : P_PLAY);
    } else if (k == K_DEFAULTS || k == K_PRESET) {
        for (int i = 0; i < s_own; i++) {
            const Item it = s_items[(size_t)i];
            if (k == K_DEFAULTS && (it.what == I_RESET || it.what == I_KEYS_RESET)) { act(it, 0); break; }
            if (k == K_PRESET && it.what == I_PRESET) { act({ it.r, I_PRESET, (preset_now() + 1) % 3 }, 0); break; }
        }
    } else if (s_own && (!first || (!f && s_items[0].what == I_PLAY))) {   /* else the first press only shows where one is */
        const Item it = s_items[(size_t)f];
        const int dx = k == K_LEFT ? -1 : k == K_RIGHT ? 1 : 0, dy = k == K_UP ? -1 : k == K_DOWN ? 1 : 0;
        if (k == K_OK) act(it, 0);
        else if (dx && (it.what == I_OPTION || it.what == I_SET || it.what == I_MOD)) act(it, dx);
        else if (dx && s_page == P_PLAY && !f) choose_game(dx > 0);   /* the first is Play */
        else if (dx && (it.what == I_COPY || it.what == I_TROPHY)) choose_set(s_set + dx);
        else if ((it.what == I_COPY || it.what == I_TROPHY) && dy) { f = f + dy; s_sure = -1; }   /* also those scrolled away; over the first is the game */
        else f = neighbour(f, dx, dy);
        if (s_focus[s_page] >= s_own) s_focus[s_page] = s_own - 1;
    }
    redraw();
}

/* The controllers' buttons as they are now: one that is new does its work, a direction held does it again. */
static void pads(unsigned b, int kind)
{
    static int last, repeat;
    static ULONGLONG next;
    const ULONGLONG now = GetTickCount64();
    const int k = b & CELL_PAD_CTRL_CROSS ? K_OK : b & CELL_PAD_CTRL_START ? K_OK : b & CELL_PAD_CTRL_CIRCLE ? K_BACK : b & CELL_PAD_CTRL_L1 ? K_PREV
                : b & CELL_PAD_CTRL_R1 ? K_NEXT : b & CELL_PAD_CTRL_SQUARE ? K_DEFAULTS : b & CELL_PAD_CTRL_TRIANGLE ? K_PRESET
                : b & CELL_PAD_CTRL_UP ? K_UP : b & CELL_PAD_CTRL_DOWN ? K_DOWN : b & CELL_PAD_CTRL_LEFT ? K_LEFT
                : b & CELL_PAD_CTRL_RIGHT ? K_RIGHT : K_NONE;
    if (k != last) {
        last = k;
        repeat = k >= K_UP && k <= K_RIGHT;
        next = now + 400;
    } else if (repeat && now >= next) {
        next = now + 110;
    } else {
        return;
    }
    if (s_capture < 0) {
        if (k) key(k, kind);
    } else if (k == K_BACK) {   /* it is a key of the keyboard that is waited for */
        s_capture = -1;
        redraw();
    }
}

static void poll_pads(void)
{
    if (s_running >= 0 || GetForegroundWindow() != s_hwnd) return;
    u16 b;
    int kind;
    const int n = ps3_pad_controllers_read(&b, &kind);
    if (n != s_pads || (n && kind != s_pads_kind)) {
        s_pads = n;
        s_pads_kind = kind;
        redraw();
    }
    static bool held;   /* what was pressed in the game that ended is not meant for here */
    static ULONGLONG seen;
    const ULONGLONG now = GetTickCount64();
    if (now - seen > 500) held = true;
    seen = now;
    if (!b) held = false;
    if (!held) pads(b, kind);
}

/* The window's size for a scale of the monitor it is on, less if it would not fit there. */
static void place(int dpi, const RECT* at_rc, bool centre)
{
    RECT nc = {};
    AdjustWindowRectExForDpi(&nc, (DWORD)GetWindowLongW(s_hwnd, GWL_STYLE), FALSE, 0, (UINT)dpi);
    MONITORINFO mi = {};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromRect(at_rc, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT& a = mi.rcWork;
    const float ncw = (float)(nc.right - nc.left), nch = (float)(nc.bottom - nc.top);
    s_scale = (float)dpi / 96;
    s_scale = fminf(s_scale, fminf(((float)(a.right - a.left) - ncw) / W, ((float)(a.bottom - a.top) - nch) / H));
    const int w = (int)lroundf(W * s_scale + ncw), h = (int)lroundf(H * s_scale + nch);
    int x = centre ? (a.left + a.right - w) / 2 : at_rc->left, y = centre ? (a.top + a.bottom - h) / 2 : at_rc->top;
    if (y < a.top) y = a.top;
    target_release();
    SetWindowPos(s_hwnd, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

/* For a test, ATHENA_LAUNCHER_FRONT=1: goes on as if it were in front, and writes down how it does. */
static const bool s_front = getenv("ATHENA_LAUNCHER_FRONT") != NULL;

/* Is it to be drawn now, without anybody asking? */
static bool alive(void)
{
    if (!IsWindowVisible(s_hwnd) || IsIconic(s_hwnd)) return false;
    return s_moving || (s_moves && (s_front || GetForegroundWindow() == s_hwnd));
}

static void frame(void)
{
    LARGE_INTEGER a, b, per;
    QueryPerformanceCounter(&a);
    if (HDC dc = GetDC(s_hwnd)) {
        draw(dc);
        ReleaseDC(s_hwnd, dc);
    }
    if (!s_front) return;
    static LARGE_INTEGER from;
    static int n;
    static double sum, most, gap, apart;
    static LARGE_INTEGER last;
    QueryPerformanceCounter(&b);
    QueryPerformanceFrequency(&per);
    const double ms = 1000.0 / (double)per.QuadPart, took = (double)(b.QuadPart - a.QuadPart) * ms;
    if (!n++) from = a, sum = most = apart = 0;
    else if ((gap = (double)(a.QuadPart - last.QuadPart) * ms) > apart) apart = gap;
    last = a;
    sum += took;
    if (took > most) most = took;
    if (n < 240) return;
    printf("[launcher] %d pictures in %.2f s, %.2f ms each, at most %.1f, at most %.1f apart\n", n, (double)(b.QuadPart - from.QuadPart) * ms / 1000, sum / n, most, apart);
    fflush(stdout);
    n = 0;
}

static bool s_dragged;   /* Windows' own loop runs, not this one */

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        draw(ps.hdc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DPICHANGED:
        place(HIWORD(w), (const RECT*)l, false);
        redraw();
        return 0;
    case WM_ENTERSIZEMOVE: s_dragged = true; return 0;
    case WM_EXITSIZEMOVE: s_dragged = false; return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) && s_page == P_MODS) s_mods = athena_mods();   /* back from the folder */
        redraw();
        break;
    case WM_MOUSEMOVE: {
        const D2D1_POINT_2F p = { (float)GET_X_LPARAM(l) / s_scale, (float)GET_Y_LPARAM(l) / s_scale };
        static LPARAM still;   /* Windows also sends one when the window changes under a mouse at rest */
        if (l == still) return 0;
        still = l;
        s_mouse = p;
        s_keys_used = false;
        TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
        TrackMouseEvent(&t);
        s_moving = true;
        return 0;
    }
    case WM_MOUSELEAVE:
        s_mouse = { -1, -1 };
        s_moving = true;
        return 0;
    case WM_MOUSEWHEEL:
        if (s_page == P_TROPHIES || s_page == P_SAVES) {
            s_keys_used = false;
            s_scroll_to -= (float)GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA * TROW * 1.5f;
            redraw();
        }
        return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN: {
        if (s_capture >= 0) {
            set_key(m == WM_LBUTTONDOWN ? "MouseLeft" : m == WM_RBUTTONDOWN ? "MouseRight" : m == WM_MBUTTONDOWN ? "MouseMiddle"
                    : HIWORD(w) == XBUTTON1 ? "Mouse4" : "Mouse5");
            redraw();
            return 0;
        }
        if (m != WM_LBUTTONDOWN) return 0;
        s_kind = PS3_PAD_KIND_NONE;
        const D2D1_POINT_2F p = { (float)GET_X_LPARAM(l) / s_scale, (float)GET_Y_LPARAM(l) / s_scale };
        redraw();
        if (s_running >= 0) return 0;
        for (const Choice& c : std::vector<Choice>(s_choices)) {
            if (!in(c.r, p)) continue;
            if (c.what == I_OPTION) set_option(*athena_option(c.n), c.value);
            else if (c.what == I_MOD) switch_mod(c.n, c.value != 0);
            else choose_set(c.value);
            return 0;
        }
        for (size_t i = 0; i < s_items.size(); i++) {
            const Item it = s_items[i];
            if (!in(it.r, p)) continue;
            if ((int)i < s_own) s_focus[s_page] = (int)i;
            act(it, 0);
            break;
        }
        return 0;
    }
    case WM_SYSKEYDOWN:   /* F10 */
        if (s_capture < 0) break;
        [[fallthrough]];
    case WM_KEYDOWN: {
        if (s_capture >= 0) {
            if (l & (1 << 30)) return 0;   /* the one that chose the line, still held */
            if (w == VK_SHIFT) w = MapVirtualKeyW((UINT)(l >> 16) & 0xFF, MAPVK_VSC_TO_VK_EX);
            if (w == VK_CONTROL) w = l & (1 << 24) ? VK_RCONTROL : VK_LCONTROL;
            const char* n = w == VK_F1 || w == VK_F12 ? NULL : ps3_pad_key_name((int)w);   /* the menu's and the screenshot's */
            if (w == VK_ESCAPE) s_capture = -1;
            else if (w == VK_DELETE) set_key("");
            else if (n) set_key(n);
            else MessageBeep(MB_OK);
            redraw();
            return 0;
        }
        if (l & (1 << 30) && (w == VK_RETURN || w == VK_SPACE)) return 0;   /* held since the game */
        const int k = w == VK_UP ? K_UP : w == VK_DOWN ? K_DOWN : w == VK_LEFT ? K_LEFT : w == VK_RIGHT ? K_RIGHT : w == VK_RETURN || w == VK_SPACE ? K_OK
                    : w == VK_ESCAPE ? K_BACK : w == VK_PRIOR ? K_PREV : w == VK_NEXT ? K_NEXT : K_NONE;
        if (k) key(k, PS3_PAD_KIND_KEYBOARD);
        return 0;
    }
    case WM_TIMER:
        poll_pads();
        if (s_running >= 0 && s_up && (!s_running || !s_moves || s_zoom >= 1) && IsWindowVisible(h)) ShowWindow(h, SW_HIDE);
        if (s_dragged && alive()) frame();
        return 0;
    case WM_PADS:
        pads((unsigned)w, (int)l);
        return 0;
    case WM_SHOWN:
        s_up = true;
        return 0;
    case WM_ENDED:
        ended((long long)l);
        redraw();
        return 0;
    case WM_DISC:
        s_disc = (int)l;
        look_code();
        progress_read();
        redraw();
        return 0;
    case WM_BUILD:
        if (!builder_state().running) {
            look_code();
            progress_read();   /* the trophies' names are the update's */
        }
        redraw();
        return 0;
    case WM_CLOSE:
        if (s_running >= 0) return 0;   /* its game is on the way */
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

/* The titles' type: Windows' Sitka, else Georgia. */
static const wchar_t* title_family(void)
{
    IDWriteFontCollection* c = NULL;
    UINT32 i;
    BOOL there = FALSE;
    if (SUCCEEDED(s_dw->GetSystemFontCollection(&c))) c->FindFamilyName(L"Sitka Banner", &i, &there);
    drop(c);
    return there ? L"Sitka Banner" : L"Georgia";
}

/* The card a game takes unless the settings say otherwise: the fastest. */
static std::wstring card_name(void)
{
    IDXGIFactory6* f = NULL;
    IDXGIAdapter1* a = NULL;
    DXGI_ADAPTER_DESC1 d = {};
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f))) &&
        SUCCEEDED(f->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&a)))) a->GetDesc1(&d);
    drop(a);
    drop(f);
    return d.Description;
}

static IDWriteTextFormat* font(const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight)
{
    IDWriteTextFormat* f = NULL;
    if (FAILED(s_dw->CreateTextFormat(family, NULL, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", &f))) return NULL;
    IDWriteInlineObject* dots = NULL;
    const DWRITE_TRIMMING t = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
    if (SUCCEEDED(s_dw->CreateEllipsisTrimmingSign(f, &dots))) f->SetTrimming(&t, dots);
    drop(dots);
    return f;
}

int athena_launcher(void)
{
    static const wchar_t cls[] = L"AthenaRLauncher";
    if (HWND other = FindWindowW(cls, NULL)) {   /* one is enough, and it may be waiting for its game */
        if (IsWindowVisible(other)) SetForegroundWindow(other);
        return 0;
    }
    i18n_set(ps3_settings_str("system", "menu_language", "ATHENA_LANG", "auto"));
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &s_d2d)) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&s_dw)) ||
        !(s_f_text = font(L"Segoe UI", 15, DWRITE_FONT_WEIGHT_NORMAL)) || !(s_f_bold = font(L"Segoe UI", 15, DWRITE_FONT_WEIGHT_SEMI_BOLD)) ||
        !(s_f_small = font(L"Segoe UI", 12.5f, DWRITE_FONT_WEIGHT_NORMAL)) || !(s_f_big = font(L"Segoe UI", 18, DWRITE_FONT_WEIGHT_SEMI_BOLD)) ||
        !(s_f_chip = font(L"Segoe UI", 12, DWRITE_FONT_WEIGHT_BOLD)) || !(s_f_name = font(title_family(), 22, DWRITE_FONT_WEIGHT_SEMI_BOLD)) ||
        !(s_f_tab = font(L"Segoe UI", 13, DWRITE_FONT_WEIGHT_SEMI_BOLD)) ||
        !(s_f_page = font(title_family(), 34, DWRITE_FONT_WEIGHT_SEMI_BOLD)) || !(s_f_head = font(title_family(), 72, DWRITE_FONT_WEIGHT_SEMI_BOLD)) ||
        FAILED(s_f_small->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, 15.5f, 12.5f)) ||
        FAILED(s_f_head->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, 73, 60))) {
        MessageBoxW(NULL, L"Direct2D could not be started.", L"Athena-R", MB_OK | MB_ICONERROR);
        return 1;
    }
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512) /* IDC_ARROW */);
    wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
    wc.hIconSm = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.lpszClassName = cls;
    RegisterClassExW(&wc);
    s_hwnd = CreateWindowExW(0, cls, L"Athena-R", WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT, (int)W, (int)H,
                             NULL, NULL, wc.hInstance, NULL);
    if (!s_hwnd) return 1;
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(s_hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    RECT r;
    GetWindowRect(s_hwnd, &r);
    place((int)GetDpiForWindow(s_hwnd), &r, true);
    s_game = s_set = !strcmp(ps3_settings_str("launcher", "game", NULL, "gow1"), "gow2");
    s_at.x = (float)s_game;
    s_card = card_name();
    progress_read();
    find_disc(L"");
    ShowWindow(s_hwnd, SW_SHOW);
    SetForegroundWindow(s_hwnd);
    SetTimer(s_hwnd, 1, 15, NULL);
    ULONGLONG last = 0;
    for (MSG msg;;) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                builder_stop();
                target_release();
                CoUninitialize();
                return 0;
            }
            DispatchMessageW(&msg);
        }
        if (!alive()) { WaitMessage(); continue; }
        const ULONGLONG now = GetTickCount64();
        if (s_moving || now - last >= 15) {   /* what only lives on needs no more than 60 a second */
            frame();
            last = now;
        }
        if (FAILED(DwmFlush())) Sleep(15);   /* the display's next refresh */
    }
}
