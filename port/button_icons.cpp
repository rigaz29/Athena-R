/*
 * The buttons the games show, as those of what is played with: Xbox's, Nintendo's or the keyboard's keys in place of the
 * PlayStation ones they have.
 *
 * The games have no pictures of buttons. Their interface is made of flat shapes: a button is a shadow, a disc and a sign
 * on it; a shoulder button the shadow and the plate of a key and two letters of the font, or the letters alone; a quick
 * time event's sign one large shape. All of them lie in four files both games keep loaded (R_Perm and R_Shell, R_PermA
 * and R_ShellA; the other WADs of the disc have none, looked through on 2026-12-28), and are known here by the ids the
 * runtime gives them (libs/video/rsx_shape_hook.h). Once a button is complete its draws are taken back and a picture is
 * drawn in its place, by the game's own program: it moves, fades and darkens as the button would have. The pictures are
 * drawn here with Windows' GDI+; none of anybody's is in the tree.
 *
 * input.button_icons: auto (the default) follows the controller or keyboard last used, while the game runs; playstation,
 * xbox, nintendo or keyboard stay with one. ATHENA_BUTTON_ICONS does the same for one run, and cycle there goes through
 * all four. A button goes by its place on the controller: Cross, the bottom one, is A on Xbox's and B on Nintendo's. The
 * sticks, the D-pad and the drawing of the controller stay the games' own.
 */
#include <windows.h>
#include <objidl.h>
#include <algorithm>
using std::max;
using std::min;
#include <gdiplus.h>
#include <atomic>
#include <math.h>
#include <memory>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <thread>
#include <vector>
#include "button_icons.h"
#include "libs/input/cellPad.h"
#include "libs/video/rsx_d3d12_backend.h"
#include "libs/video/rsx_shape_hook.h"
#include "libs/video/rsx_tex_replace.h"
#include "ps3emu/ps3_settings.h"

#pragma comment(lib, "gdiplus.lib")

extern "C" uint8_t* vm_base;

namespace gp = Gdiplus;

namespace {

enum Set { OWN, XBOX, NINTENDO, KEYBOARD, SETS };
enum Btn { TRIANGLE, SQUARE, CROSS, CIRCLE, L1, L2, L3, R1, R2, R3, BTNS };

/* ---- the games' shapes ---- */

/* What a shape is, plus the button or the digit. SIGN: on a disc. BIG: a quick time event's, and BIG_MORE its rim and
 * shades, drawn after it. */
const int SHADOW = 1, DISC = 2, PLATE_SHADOW = 3, PLATE = 4, LETTER_L = 5, LETTER_R = 6, DIGIT = 0x10, SIGN = 0x20, BIG = 0x40,
          BIG_MORE = 0x80;
struct Box { float x0, y0, x1, y1; };   /* y down */
struct Shape { u64 id; int what; int corners; Box box; };

/* A circle has 288 corners, which come as 32 and 256: whichever is first. */
const Shape k_shapes[] = {
    { 0xa2eec7fd3aac66b5ull, SHADOW, 90, { -30.62f, -21.88f, 23.12f, 31.88f } },
    { 0xd126d01bd051aa19ull, SHADOW, 90, { -30.62f, -21.88f, 23.12f, 31.88f } },
    { 0x29899c987027a9dbull, SHADOW, 90, { -30.62f, -21.88f, 23.12f, 31.88f } },
    { 0x7cd0cd1993f33144ull, SHADOW, 90, { -30.62f, -21.88f, 23.12f, 31.88f } },
    { 0xd5c686751d1aedeeull, DISC, 90, { -26.88f, -26.88f, 26.88f, 26.88f } },
    { 0x6579f0f93b2c99a9ull, DISC, 90, { -26.88f, -26.88f, 26.88f, 26.88f } },
    { 0xe58e48fa17658057ull, DISC, 90, { -26.88f, -26.88f, 26.88f, 26.88f } },
    { 0xbc31debe403fe705ull, DISC, 90, { -26.88f, -26.88f, 26.88f, 26.88f } },
    { 0x431c69ccc83a3265ull, PLATE, 63, { -33, -22, 35.75f, 17.88f } },
    { 0x0bb269302c954491ull, PLATE, 63, { -33, -22, 35.75f, 17.88f } },
    { 0x9b5a7e75e42e8d9eull, PLATE_SHADOW, 69, { -35.75f, -17.62f, 33, 22 } },
    { 0xe0a237b42a2b9d97ull, PLATE_SHADOW, 69, { -35.75f, -17.62f, 33, 22 } },
    { 0xece37b7f349faf49ull, PLATE_SHADOW, 69, { -35.75f, -17.62f, 33, 22 } },
    { 0x2c0c46339cb6d27full, SIGN + CIRCLE, 32, { 11.81f, -41.94f, 53.44f, -0.31f } },
    { 0x2e574399d042ff8cull, SIGN + CIRCLE, 256, { 11.81f, -41.94f, 53.44f, -0.31f } },
    { 0x7d815829dba69510ull, SIGN + CIRCLE, 32, { 9.94f, -44.44f, 51.56f, -2.81f } },
    { 0x821fc838911a595full, SIGN + CIRCLE, 256, { 9.94f, -44.44f, 51.56f, -2.81f } },
    { 0xe49ac91682de64f6ull, SIGN + CIRCLE, 32, { 11.81f, -41.94f, 53.44f, -0.31f } },
    { 0xb5b270cd9c2ee221ull, SIGN + CIRCLE, 256, { 11.81f, -41.94f, 53.44f, -0.31f } },
    { 0xd2fdd990fb276e07ull, SIGN + CROSS, 30, { 16.5f, -36.5f, 48.69f, -4.5f } },
    { 0x24c682c1423334e9ull, SIGN + CROSS, 30, { -14.12f, -18.38f, 18.06f, 13.62f } },
    { 0x1aec6efa888505cdull, SIGN + CROSS, 30, { 14.62f, -39, 46.81f, -7 } },
    { 0x7cc780da57a7b71cull, SIGN + CROSS, 30, { 18, -38.88f, 50.19f, -6.88f } },
    { 0xda9ce9abba38fd57ull, SIGN + SQUARE, 36, { 15, -38.12f, 49.88f, -3.31f } },
    { 0xdb1dee2e963f4ae6ull, SIGN + SQUARE, 36, { 13.12f, -40.62f, 48, -5.81f } },
    { 0x40fac74f1d931559ull, SIGN + SQUARE, 36, { 15, -38.12f, 49.88f, -3.31f } },
    { 0xd98d43c1ff4afe43ull, SIGN + TRIANGLE, 27, { 11.62f, -44.19f, 53.19f, -8.19f } },
    { 0x99c8ffc1fb9612c0ull, SIGN + TRIANGLE, 27, { -19, -26.06f, 22.56f, 9.94f } },
    { 0xe8a9296bb76e0d0eull, SIGN + TRIANGLE, 27, { 9.75f, -46.69f, 51.31f, -10.69f } },
    { 0xffa29d54eaa709aeull, SIGN + TRIANGLE, 27, { 11.62f, -44.19f, 53.19f, -8.19f } },
    { 0x00a2da8d64e2ffe2ull, BIG + CIRCLE, 204, { -34.38f, -34.44f, 34.38f, 34.44f } },
    { 0x59bc311a43a2423dull, BIG + CROSS, 78, { -33.5f, -32.5f, 33.5f, 32.5f } },
    { 0xbf6cffe36d9bc0ccull, BIG + CROSS, 87, { -33.5f, -32.5f, 33.5f, 32.5f } },
    { 0x10d9ec6f5c47daceull, BIG + SQUARE, 36, { -35.62f, -34.19f, 35.69f, 34.25f } },
    { 0xe5212b10726ebd3full, BIG + SQUARE, 36, { -35.62f, -34.19f, 35.69f, 34.25f } },
    { 0xec44da6cd53b4de0ull, BIG + TRIANGLE, 36, { -42.56f, -39.88f, 42.62f, 27.44f } },
    { 0xf88822ec3fd7edefull, BIG + TRIANGLE, 36, { -42.56f, -33.69f, 42.62f, 33.62f } },
    { 0x2cc062c91ddd0cd3ull, BIG_MORE + CIRCLE, 228, { -34.38f, -34.44f, 29.12f, 31.44f } },
    { 0x0d11cb6133685c76ull, BIG_MORE + CIRCLE, 207, { -33.88f, -33.69f, 29.12f, 32.56f } },
    { 0xa8e19a607957917full, BIG_MORE + CROSS, 51, { -33.62f, -32.56f, 33.44f, 32.5f } },
    { 0x91d76b258d3b1395ull, BIG_MORE + CROSS, 48, { -32.5f, -32.25f, 33.44f, 32.5f } },
    { 0x0f4a4fb461841afcull, BIG_MORE + SQUARE, 24, { -35.62f, -34.19f, 35.69f, 34.25f } },
    { 0x6ec2b497fe476b91ull, BIG_MORE + SQUARE, 24, { -34.56f, -33.56f, 35.69f, 34.25f } },
    { 0x4769e2c333eacb37ull, BIG_MORE + TRIANGLE, 36, { -42.56f, -33.69f, 32.19f, 33.62f } },
    { 0x012dbec5e32d511bull, BIG_MORE + TRIANGLE, 33, { -41, -32.56f, 31.44f, 33.62f } },
    { 0x3bad7f37cdf70fa6ull, LETTER_L, 6, { 2.19f, -39.94f, 43.88f, 0 } },
    { 0x89929cf6e2cefc54ull, LETTER_L, 6, { 2.06f, -39.19f, 43.31f, 0 } },
    { 0x56aa89e96a9de162ull, LETTER_L, 6, { 2.06f, -39.19f, 43.31f, 0 } },
    { 0xe350766703ce7ab2ull, LETTER_R, 6, { 2.19f, -39.94f, 58.56f, 10.75f } },
    { 0x86d81b5f0276ef7bull, LETTER_R, 6, { 2.06f, -39.19f, 57.75f, 10.31f } },
    { 0x9f6c42c6e434ed77ull, LETTER_R, 6, { 2.06f, -39.19f, 57.75f, 10.31f } },
    { 0xf71834fa5a9b1f27ull, DIGIT + 1, 6, { 3.62f, -39.94f, 29.56f, -0.12f } },
    { 0x34429f351f7f4994ull, DIGIT + 1, 6, { 2.06f, -39.19f, 26.81f, 0 } },
    { 0x58b4922c8605f8e6ull, DIGIT + 1, 6, { 2.06f, -39.19f, 26.81f, 0 } },
    { 0x81bea5fd5ca7bf5aull, DIGIT + 2, 6, { 3.5f, -40, 37.38f, 0 } },
    { 0xca3794e2a3a7f5d2ull, DIGIT + 2, 6, { 2.06f, -39.19f, 35.06f, 0 } },
    { 0x39e923c49a9eb72eull, DIGIT + 2, 6, { 2.06f, -39.19f, 35.06f, 0 } },
    { 0xa23f206a4f3b53aeull, DIGIT + 3, 6, { 1.62f, -39.88f, 36.75f, 1.75f } },
    { 0x455f177eebeae817ull, DIGIT + 3, 6, { 2.06f, -39.19f, 35.06f, 2.06f } },
    { 0x45d7e204f9c11e85ull, DIGIT + 3, 6, { 2.06f, -39.19f, 35.06f, 2.06f } },
};

const Shape* shape_of(u64 id, u32 corners)
{
    for (const Shape& s : k_shapes) if (s.id == id && (u32)s.corners == corners) return &s;
    return nullptr;
}

/* ---- labels ---- */

/* A key's name short enough for a key's top. */
std::wstring key_label(int vk)
{
    static const struct { const char* name; const wchar_t* s; } k[] = {
        { "LShift", L"Shift" }, { "RShift", L"Shift" }, { "LCtrl", L"Ctrl" }, { "RCtrl", L"Ctrl" },
        { "Backspace", L"Bksp" }, { "Escape", L"Esc" }, { "Insert", L"Ins" }, { "Delete", L"Del" },
        { "PageUp", L"PgUp" }, { "PageDown", L"PgDn" }, { "NumPlus", L"Num+" }, { "NumMinus", L"Num-" },
        { "NumMultiply", L"Num*" }, { "NumDivide", L"Num/" }, { "NumDot", L"Num." }, { "Comma", L"," },
        { "Period", L"." }, { "Minus", L"-" }, { "Equals", L"=" }, { "Semicolon", L";" }, { "Slash", L"/" },
        { "Grave", L"`" }, { "LBracket", L"[" }, { "Backslash", L"\\" }, { "RBracket", L"]" }, { "Quote", L"'" },
        { "MouseLeft", L"LMB" }, { "MouseRight", L"RMB" }, { "MouseMiddle", L"MMB" },
    };
    const char* n = vk ? ps3_pad_key_name(vk) : NULL;
    if (!n) return L"";
    for (const auto& e : k) if (!strcmp(e.name, n)) return e.s;
    return std::wstring(n, n + strlen(n));
}

std::string utf8(const std::wstring& w)
{
    char b[32] = "";
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, b, sizeof b, NULL, NULL);
    return b;
}

bool arrow(int vk) { return vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT; }

struct Label {
    std::wstring text;
    const wchar_t* font = L"Segoe UI";
    int vk = 0;                               /* the keyboard's: an arrow key and a mouse button are drawn, not written */
    gp::Color color{ 238, 238, 238 };
};

/* Empty: a button on no key. The game's own stays. */
Label label_of(int set, int b)
{
    static const char* const line[BTNS] = { "triangle", "square", "cross", "circle", "l1", "l2", "l3", "r1", "r2", "r3" };
    static const wchar_t* const xbox[BTNS] = { L"Y", L"X", L"A", L"B", L"LB", L"LT", L"LS", L"RB", L"RT", L"RS" };
    static const wchar_t* const nin[BTNS] = { L"X", L"Y", L"B", L"A", L"L", L"ZL", L"LS", L"R", L"ZR", L"RS" };
    static const gp::Color col[] = { gp::Color(246, 192, 28), gp::Color(64, 146, 236), gp::Color(110, 200, 66),
                                     gp::Color(236, 66, 58) };
    Label l;
    if (set == KEYBOARD) {
        l.vk = ps3_pad_key_of(line[b]);
        l.text = key_label(l.vk);
        return l;
    }
    l.text = set == XBOX ? xbox[b] : nin[b];
    if (set == XBOX && b <= CIRCLE) l.color = col[b];
    return l;
}

/* ---- drawing ---- */

typedef std::unique_ptr<gp::GraphicsPath> Path;

Path rounded(float x, float y, float w, float h, float r)
{
    Path p(new gp::GraphicsPath);
    const float d = r * 2;
    p->AddArc(x, y, d, d, 180, 90);
    p->AddArc(x + w - d, y, d, d, 270, 90);
    p->AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p->AddArc(x, y + h - d, d, d, 90, 90);
    p->CloseFigure();
    return p;
}

/* The body every button has: a dark grey, lighter at the top, a near-black rim. */
void body(gp::Graphics& g, const gp::GraphicsPath& p, float rim)
{
    gp::RectF b;
    p.GetBounds(&b);
    b.Inflate(1, 1);
    gp::LinearGradientBrush fill(b, gp::Color(78, 78, 82), gp::Color(30, 30, 34), gp::LinearGradientModeVertical);
    g.FillPath(&fill, &p);
    gp::Pen pen(gp::Color(12, 12, 14), rim);
    g.DrawPath(&pen, &p);
}

/* A moulded part of a controller: its body with a light edge above and a dark one below. */
void shell(gp::Graphics& g, const gp::GraphicsPath& p, gp::Color top, gp::Color low)
{
    gp::RectF b;
    p.GetBounds(&b);
    b.Inflate(1, 1);
    gp::LinearGradientBrush fill(b, top, low, gp::LinearGradientModeVertical);
    g.FillPath(&fill, &p);
    const gp::GraphicsState was = g.Save();
    g.SetClip(&p, gp::CombineModeIntersect);
    gp::Pen light(gp::Color(120, 222, 222, 230), 2.2f), dark(gp::Color(120, 0, 0, 0), 3);
    g.TranslateTransform(0, 2);
    g.DrawPath(&light, &p);
    g.TranslateTransform(0, -3.4f);
    g.DrawPath(&dark, &p);
    g.Restore(was);
    gp::Pen rim(gp::Color(10, 10, 12), 2.4f);
    rim.SetLineJoin(gp::LineJoinRound);
    g.DrawPath(&rim, &p);
}

void circle(gp::GraphicsPath& p, float r) { p.AddEllipse(-r, -r, r * 2, r * 2); }

/* A face button: the seat it stands in, and its top. Xbox's is a dark dome with a gloss, Nintendo's a matt grey one. */
void face(gp::Graphics& g, bool xbox)
{
    gp::GraphicsPath seat, top;
    circle(seat, 26);
    circle(top, 21.5f);
    gp::SolidBrush black(gp::Color(12, 12, 14));
    g.FillPath(&black, &seat);
    gp::LinearGradientBrush ring(gp::RectF(-26, -26, 52, 52), gp::Color(58, 58, 64), gp::Color(150, 150, 160), gp::LinearGradientModeVertical);
    gp::Pen edge(&ring, 2);
    g.DrawEllipse(&edge, -23.2f, -23.2f, 46.4f, 46.4f);
    gp::LinearGradientBrush fill(gp::RectF(-22, -22, 44, 44), xbox ? gp::Color(70, 70, 76) : gp::Color(98, 98, 104),
                                 xbox ? gp::Color(16, 16, 20) : gp::Color(48, 48, 54), gp::LinearGradientModeVertical);
    g.FillPath(&fill, &top);
    if (!xbox) return;
    const gp::GraphicsState was = g.Save();   /* the light on the dome's upper half */
    g.SetClip(&top, gp::CombineModeIntersect);
    gp::LinearGradientBrush gloss(gp::RectF(-18, -21, 36, 23), gp::Color(105, 255, 255, 255), gp::Color(0, 255, 255, 255), gp::LinearGradientModeVertical);
    g.FillEllipse(&gloss, -17.f, -20.5f, 34.f, 22.f);
    g.Restore(was);
}

/* A shoulder button's outline, the left one's; the right one is its mirror picture. */
Path shoulder(int set, int b)
{
    const bool bumper = b == L1 || b == R1;
    Path p(new gp::GraphicsPath);
    if (set == XBOX && bumper) {                   /* a bumper: low on the outside, long */
        p->AddBezier(-47.f, 6.f, -46.f, -11.f, -31.f, -20.f, -10.f, -20.f);
        p->AddLine(-10.f, -20.f, 40.f, -20.f);
        p->AddBezier(40.f, -20.f, 45.f, -20.f, 47.f, -18.f, 47.f, -13.f);
        p->AddLine(47.f, -13.f, 46.f, 11.f);
        p->AddBezier(46.f, 11.f, 46.f, 16.f, 43.f, 17.f, 39.f, 17.f);
        p->AddBezier(39.f, 17.f, 10.f, 17.f, -12.f, 18.f, -37.f, 21.f);
        p->AddBezier(-37.f, 21.f, -45.f, 22.f, -48.f, 17.f, -47.f, 6.f);
    } else if (set == XBOX) {                      /* a trigger: tall, round above, wider below */
        p->AddBezier(-33.f, 18.f, -33.f, -8.f, -28.f, -29.f, 2.f, -29.f);
        p->AddBezier(2.f, -29.f, 20.f, -29.f, 27.f, -22.f, 28.f, -8.f);
        p->AddLine(28.f, -8.f, 31.f, 17.f);
        p->AddBezier(31.f, 17.f, 32.f, 23.f, 29.f, 25.f, 24.f, 25.f);
        p->AddLine(24.f, 25.f, -25.f, 28.f);
        p->AddBezier(-25.f, 28.f, -31.f, 28.f, -33.f, 25.f, -33.f, 18.f);
    } else if (bumper) {                           /* Nintendo's: a quarter round on the outside */
        p->AddBezier(-41.f, 12.f, -41.f, -10.f, -28.f, -20.f, -6.f, -20.f);
        p->AddLine(-6.f, -20.f, 34.f, -20.f);
        p->AddBezier(34.f, -20.f, 39.f, -20.f, 41.f, -18.f, 41.f, -13.f);
        p->AddLine(41.f, -13.f, 41.f, 12.f);
        p->AddBezier(41.f, 12.f, 41.f, 17.f, 39.f, 19.f, 34.f, 19.f);
        p->AddLine(34.f, 19.f, -34.f, 19.f);
        p->AddBezier(-34.f, 19.f, -39.f, 19.f, -41.f, 17.f, -41.f, 12.f);
    } else {                                       /* and the one under it: a flap, wide above */
        p->AddBezier(-40.f, -16.f, -40.f, -24.f, -36.f, -27.f, -29.f, -26.f);
        p->AddBezier(-29.f, -26.f, -8.f, -22.f, 12.f, -22.f, 32.f, -24.f);
        p->AddBezier(32.f, -24.f, 38.f, -24.f, 41.f, -21.f, 40.f, -15.f);
        p->AddBezier(40.f, -15.f, 38.f, 10.f, 26.f, 26.f, 6.f, 26.f);
        p->AddLine(6.f, 26.f, -24.f, 26.f);
        p->AddBezier(-24.f, 26.f, -33.f, 26.f, -37.f, 22.f, -38.f, 13.f);
    }
    p->CloseFigure();
    if (b >= R1) {
        gp::Matrix m(-1, 0, 0, 1, 0, 0);
        p->Transform(&m);
    }
    return p;
}

/* A label's outline, centred on (cx, cy): a letter or a sign at height size, a word made to fit w. */
Path outline(const Label& l, float cx, float cy, float w, float size)
{
    Path p(new gp::GraphicsPath);
    gp::Matrix m;
    m.Translate(cx, cy);
    if (arrow(l.vk)) {
        const float a = size * 0.36f, s = size * 0.13f;
        const gp::PointF up[] = { { 0, -a }, { a, 0 }, { s, 0 }, { s, a }, { -s, a }, { -s, 0 }, { -a, 0 } };
        p->AddPolygon(up, 7);
        m.Rotate(l.vk == VK_UP ? 0.f : l.vk == VK_RIGHT ? 90.f : l.vk == VK_DOWN ? 180.f : 270.f);
        p->Transform(&m);
        return p;
    }
    if (l.text.empty()) return p;
    gp::FontFamily named(l.font);
    const gp::FontFamily* f = named.IsAvailable() ? &named : gp::FontFamily::GenericSansSerif();
    p->AddString(l.text.c_str(), (INT)l.text.size(), f, gp::FontStyleBold, size, gp::PointF(0, 0),
                 gp::StringFormat::GenericTypographic());
    gp::RectF b;
    p->GetBounds(&b);
    float k = b.Width > w ? w / b.Width : 1.f;
    if (l.text[0] >= 0x2100) k = size * 0.86f / max(b.Width, b.Height);   /* a sign is small in its font */
    /* A small sign (a comma, a minus) keeps its place in the line; everything else is centred by its own bounds. */
    const bool sign = l.text.size() == 1 && l.text[0] < 0x80 && !iswalnum(l.text[0]);
    m.Scale(k, k);
    m.Translate(-(b.X + b.Width / 2), -(sign ? size * 0.72f : b.Y + b.Height / 2));
    p->Transform(&m);
    return p;
}

void letter(gp::Graphics& g, const gp::GraphicsPath& p, gp::Color color, float size)
{
    gp::Pen edge(gp::Color(210, 0, 0, 0), size * 0.09f);
    edge.SetLineJoin(gp::LineJoinRound);
    g.DrawPath(&edge, &p);
    gp::SolidBrush fill(color);
    g.FillPath(&fill, &p);
}

/* A mouse with the button to press lit, h high around (cx, cy). */
bool mouse(gp::Graphics& g, int vk, float cx, float cy, float h)
{
    if (vk != VK_LBUTTON && vk != VK_RBUTTON && vk != VK_MBUTTON) return false;
    const float w = h * 0.68f, x = cx - w / 2, y = cy - h / 2;
    Path p = rounded(x, y, w, h, w * 0.46f);
    body(g, *p, h * 0.03f);
    gp::SolidBrush on(gp::Color(238, 238, 238)), off(gp::Color(22, 22, 26));
    if (vk != VK_MBUTTON) {
        gp::Region half(gp::RectF(vk == VK_LBUTTON ? x : cx, y, w / 2, h * 0.42f));
        half.Intersect(p.get());
        g.FillRegion(&on, &half);
    }
    gp::Pen line(gp::Color(160, 160, 168), h * 0.03f);
    g.DrawLine(&line, x, y + h * 0.42f, x + w, y + h * 0.42f);
    g.DrawLine(&line, cx, y, cx, y + h * 0.42f);
    Path wheel = rounded(cx - h * 0.05f, y + h * 0.12f, h * 0.1f, h * 0.2f, h * 0.048f);
    g.FillPath(vk == VK_MBUTTON ? &on : &off, wheel.get());
    g.DrawPath(&line, wheel.get());
    g.DrawPath(&line, p.get());
    return true;
}

/* A key, its label on the raised top. */
void key(gp::Graphics& g, const Label& l, float x, float y, float w, float h)
{
    body(g, *rounded(x, y, w, h, h * 0.18f), h * 0.04f);
    const float m = h * 0.09f;
    Path top = rounded(x + m, y + m * 0.6f, w - 2 * m, h - m * 2.4f, h * 0.13f);
    gp::RectF b;
    top->GetBounds(&b);
    b.Inflate(1, 1);
    gp::LinearGradientBrush fill(b, gp::Color(104, 104, 110), gp::Color(54, 54, 60), gp::LinearGradientModeVertical);
    g.FillPath(&fill, top.get());
    const float size = h * 0.66f;
    letter(g, *outline(l, x + w / 2, y + h * 0.44f, w - 2.6f * m, size), l.color, size);
}

/* The sign of a key whose word would be too small to read in a line of text; NULL: none. */
const wchar_t* key_sign(int vk)
{
    switch (vk) {
    case VK_RETURN: return L"\u21B5";
    case VK_TAB: return L"\u21E5";
    case VK_BACK: return L"\u232B";
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return L"\u21E7";
    }
    return NULL;
}

/* A key or the mouse around (cx, cy), h high at most: a word's key as wide as w, a sign in place of the word where small. */
void key_in(gp::Graphics& g, Label l, float cx, float cy, float w, float h, bool small_one)
{
    if (mouse(g, l.vk, cx, cy, h)) return;
    if (small_one && l.vk == VK_SPACE) {
        const float kh = h * 0.8f, y = cy - kh / 2, a = w * 0.26f, b = kh * 0.2f, sy = y + kh * 0.4f;
        l.text.clear();
        key(g, l, cx - w / 2, y, w, kh);
        const gp::PointF bar[] = { { cx - a, sy }, { cx - a, sy + b }, { cx + a, sy + b }, { cx + a, sy } };
        gp::Pen edge(gp::Color(210, 0, 0, 0), kh * 0.2f), line(l.color, kh * 0.11f);
        g.DrawLines(&edge, bar, 4);
        g.DrawLines(&line, bar, 4);
        return;
    }
    if (small_one) {
        gp::FontFamily f(L"Segoe UI Symbol");
        if (const wchar_t* s = f.IsAvailable() ? key_sign(l.vk) : NULL) { l.text = s; l.font = L"Segoe UI Symbol"; }
    }
    const bool word = l.text.size() > 1 && !arrow(l.vk);
    const float kh = h * (word ? 0.86f : 0.94f), kw = word ? w : kh;
    key(g, l, cx - kw / 2, cy - kh / 2, kw, kh);
}

/* A big sign in its colour, with the bevel and the soft shadow the games' four have. */
void big_letter(gp::Graphics& g, const Label& l, float cx, float cy, float h)
{
    Path p = outline(l, cx, cy, h, h * 1.1f);
    for (int i = 6; i > 0; i--) {
        gp::Pen shade(gp::Color(34, 0, 0, 0), h * 0.035f * (float)i);
        shade.SetLineJoin(gp::LineJoinRound);
        g.DrawPath(&shade, p.get());
    }
    const gp::Color c = l.color;
    auto mix = [&](int to, float k) {
        return gp::Color((BYTE)(c.GetR() + (to - c.GetR()) * k), (BYTE)(c.GetG() + (to - c.GetG()) * k), (BYTE)(c.GetB() + (to - c.GetB()) * k));
    };
    gp::RectF b;
    p->GetBounds(&b);
    b.Inflate(2, 2);
    gp::LinearGradientBrush rim(b, mix(255, 0.45f), mix(0, 0.5f), gp::LinearGradientModeForwardDiagonal);
    gp::Pen bevel(&rim, h * 0.045f);
    bevel.SetLineJoin(gp::LineJoinRound);
    gp::LinearGradientBrush fill(b, mix(255, 0.12f), mix(0, 0.18f), gp::LinearGradientModeVertical);
    g.FillPath(&fill, p.get());
    g.DrawPath(&bevel, p.get());
}

/* ---- the pictures ---- */

/* How a button is shown. Each kind's picture is as large as half_w and half_h around the middle of what it stands in for,
 * in the shapes' units, DOTS to the unit. */
enum Look { ON_DISC, SHOULDER, LETTERS, LARGE, LOOKS };
struct Canvas { float half_w, half_h; };
const Canvas k_canvas[LOOKS] = { { 46, 33 }, { 56, 34 }, { 60, 27 }, { 50, 48 } };
const float DOTS = 5.f;

bool shown(int look, int b) { return look == ON_DISC || look == LARGE ? b <= CIRCLE : b > CIRCLE; }

void soft_shadow(gp::Graphics& g, const gp::GraphicsPath& shape, float dx, float dy, float soft)
{
    gp::GraphicsPath* c = shape.Clone();
    gp::Matrix m;
    m.Translate(dx, dy);
    c->Transform(&m);
    gp::SolidBrush in(gp::Color(120, 0, 0, 0));
    g.FillPath(&in, c);
    for (int i = 1; i <= 4; i++) {
        gp::Pen pen(gp::Color(30, 0, 0, 0), soft * (float)i / 2);
        pen.SetLineJoin(gp::LineJoinRound);
        g.DrawPath(&pen, c);
    }
    delete c;
}

/* One button in the units of the shapes, (0, 0) in the middle. */
void draw(gp::Graphics& g, int set, int look, int b)
{
    Label l = label_of(set, b);
    if (look == LETTERS) {   /* white: the game's colour goes over it */
        l.font = L"Georgia";
        l.color = gp::Color(255, 255, 255);
        l.vk = 0;
        gp::SolidBrush fill(l.color);
        g.FillPath(&fill, outline(l, 0, 0, 74, l.text.size() > 2 ? 40.f : 50.f).get());
        return;
    }
    if (look == LARGE) {
        if (set == KEYBOARD) key_in(g, l, 0, 0, 90, 68, false);
        else big_letter(g, l, 0, 0, 66);
        return;
    }
    if (look == ON_DISC) {
        const bool on_mouse = l.vk == VK_LBUTTON || l.vk == VK_RBUTTON || l.vk == VK_MBUTTON;
        if (set == KEYBOARD) {
            if (!on_mouse) {
                const bool wide = l.text.size() > 1 && !arrow(l.vk) && !key_sign(l.vk);
                soft_shadow(g, *rounded(wide ? -38.f : -22.f, -20, wide ? 76.f : 44.f, 40, 7), -2.5f, 3, 2.5f);
            }
            key_in(g, l, 0, 0, 78, 50, true);
            return;
        }
        g.ScaleTransform(1.1f, 1.1f);      /* round it is narrower than the games' oval */
        gp::GraphicsPath round;
        circle(round, 26);
        soft_shadow(g, round, -1.5f, 2, 2);
        face(g, set == XBOX);
        letter(g, *outline(l, 0, 0.5f, 34, 37), l.color, 37);
        return;
    }
    if (set == KEYBOARD) {
        if (mouse(g, l.vk, 0, 0, 50)) return;
        const bool wide = l.text.size() > 1 && !arrow(l.vk);
        const float w = wide ? 84.f : 46.f, h = wide ? 42.f : 46.f;
        soft_shadow(g, *rounded(-w / 2, -h / 2, w, h, h * 0.18f), -2, 3, 2.5f);
        key(g, l, -w / 2, -h / 2, w, h);
        return;
    }
    if (b == L3 || b == R3) {              /* the stick from above, and that it is pressed */
        gp::GraphicsPath round;
        circle(round, 26);
        soft_shadow(g, round, -2, 3, 2.5f);
        shell(g, round, gp::Color(72, 72, 78), gp::Color(26, 26, 30));
        gp::Pen dish(gp::Color(12, 12, 14), 2);
        g.DrawEllipse(&dish, -19.f, -19.f, 38.f, 38.f);
        letter(g, *outline(l, 0, 0, 30, 28), l.color, 28);
        return;
    }
    Path p = shoulder(set, b);
    soft_shadow(g, *p, -2, 3, 2.5f);
    shell(g, *p, gp::Color(94, 94, 100), gp::Color(34, 34, 40));
    const bool under = b == L2 || b == R2;
    const float side = b >= R1 ? -1.f : 1.f;
    letter(g, *outline(l, side * (under ? 0 : 2), under ? 1 : -1.f, under ? 48.f : 64.f, 35), l.color, 35);
}

/* Each picture stands in for a texture of its own, eight by eight texels in a part of the guest's memory nothing else
 * uses: what the backend knows a picture by (rsx_tex_replace.h). */
const u32 TEXTURES = 0xBFFF0000u, SIDE = 8, TEXTURE_BYTES = SIDE * SIDE * 4;
const int PICTURES = (int)SETS * (int)LOOKS * (int)BTNS;

struct Picture {
    u32 w = 0, h = 0;                  /* 0: none, the game's own stays */
    std::vector<u8> rgba;
    u64 id = 0;
};
struct State {
    Picture pic[PICTURES];
    std::atomic<int> now{ OWN };
    std::atomic<bool> ready{ false };
};
State& st(void)
{
    static State* s = new State;   /* the watching thread outlives main's statics */
    return *s;
}
int index_of(int set, int look, int b) { return (set * LOOKS + look) * BTNS + b; }

void texels(int i, u8* out)
{
    for (u32 k = 0; k < TEXTURE_BYTES; k += 4) { memcpy(out + k, "ICON", 4); out[k + 3] = (u8)(k >> 2); out[k + 2] = (u8)i; }
}

bool draw_all(void)
{
    gp::GdiplusStartupInput in;
    ULONG_PTR tok = 0;
    if (gp::GdiplusStartup(&tok, &in, NULL) != gp::Ok) return false;
    for (int i = index_of(XBOX, ON_DISC, 0); i < PICTURES; i++) {
        const int b = i % BTNS, look = i / BTNS % LOOKS, set = i / BTNS / LOOKS;
        if (!shown(look, b) || label_of(set, b).text.empty()) continue;
        const Canvas& c = k_canvas[look];
        const int w = (int)(c.half_w * 2 * DOTS), h = (int)(c.half_h * 2 * DOTS);
        gp::Bitmap bmp(w, h, PixelFormat32bppARGB);
        gp::Graphics g(&bmp);
        g.SetSmoothingMode(gp::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(gp::PixelOffsetModeHighQuality);
        if (look == LETTERS) g.Clear(gp::Color(0, 255, 255, 255));
        g.TranslateTransform(w / 2.f, h / 2.f);
        g.ScaleTransform(DOTS, DOTS);
        draw(g, set, look, b);
        g.Flush(gp::FlushIntentionSync);
        gp::Rect r(0, 0, w, h);
        gp::BitmapData d;
        if (bmp.LockBits(&r, gp::ImageLockModeRead, PixelFormat32bppARGB, &d) != gp::Ok) continue;
        Picture& p = st().pic[i];
        p.rgba.resize((size_t)w * h * 4);
        u8* t = p.rgba.data();
        for (int y = 0; y < h; y++) {
            const u8* s = (const u8*)d.Scan0 + (ptrdiff_t)y * d.Stride;
            for (int x = 0; x < w; x++, s += 4, t += 4) { t[0] = s[2]; t[1] = s[1]; t[2] = s[0]; t[3] = s[3]; }
        }
        bmp.UnlockBits(&d);
        u8 own[TEXTURE_BYTES];
        texels(i, own);
        p.id = rsx_tex_xxh64(own, sizeof own, 0x85ull << 48 | (u64)SIDE << 24 | SIDE);
        p.w = (u32)w;
        p.h = (u32)h;
    }
    st().ready = true;
    return true;
}

Picture* picture_of(u64 id)
{
    if (st().ready) for (Picture& p : st().pic) if (p.w && p.id == id) return &p;
    return nullptr;
}

/* The Collection's own menu is four pictures of the whole screen, one for each line chosen, and its Cross is painted into
 * them: the button in use is painted over it, the ground under it carried on from both sides. */
const u64 k_menu[] = { 0x90c19f302986b49full, 0x0971fd9bbb55f80aull, 0x73701614d3e86d73ull, 0x3e40ba07c5398a2bull };
const u32 MENU_W = 1280, MENU_H = 720;
const float MENU_X = 143, MENU_Y = 632.5f, MENU_R = 17.5f, MENU_SCALE = 16 / 26.88f;   /* the disc's; pixels to a unit */
bool s_menu;                           /* this is the menu's program */

bool of_menu(u64 id) { return s_menu && std::find(std::begin(k_menu), std::end(k_menu), id) != std::end(k_menu); }

int menu_picture(u64 id, const u8* base, rsx_tex_picture* out)
{
    const int set = st().now;
    const Picture& p = st().pic[index_of(set, ON_DISC, CROSS)];
    if (set == OWN || !st().ready || !p.w || !base) return 0;
    static std::vector<u8> t;          /* until the next call */
    t.assign(base, base + (size_t)MENU_W * MENU_H * 4);
    for (int y = (int)(MENU_Y - MENU_R); y <= (int)(MENU_Y + MENU_R); y++) {
        const float dy = (float)y + .5f - MENU_Y, half = sqrtf(max(MENU_R * MENU_R - dy * dy, 0.f));
        const int x0 = (int)(MENU_X - half) - 1, x1 = (int)(MENU_X + half) + 1;
        u8* const row = &t[(size_t)y * MENU_W * 4];
        for (int x = x0 + 1; x < x1; x++)
            for (int c = 0; c < 3; c++) row[x * 4 + c] = (u8)((row[x0 * 4 + c] * (x1 - x) + row[x1 * 4 + c] * (x - x0)) / (x1 - x0));
    }
    const Canvas& cv = k_canvas[ON_DISC];
    const float to = DOTS / MENU_SCALE;   /* the icon's dots to a pixel here */
    const float mx = MENU_X - (set == KEYBOARD ? 4 : 0);   /* a wide key keeps clear of the text */
    for (int y = (int)(MENU_Y - cv.half_h * MENU_SCALE); y <= (int)(MENU_Y + cv.half_h * MENU_SCALE); y++)
        for (int x = (int)(mx - cv.half_w * MENU_SCALE); x <= (int)(mx + cv.half_w * MENU_SCALE); x++) {
            const float fx = ((float)x - mx) * to + (float)p.w / 2, fy = ((float)y - MENU_Y) * to + (float)p.h / 2;
            float sum[4] = {};
            int n = 0;
            for (int v = (int)fy; v < (int)(fy + to); v++)
                for (int u = (int)fx; u < (int)(fx + to); u++, n++) {
                    if (u < 0 || v < 0 || u >= (int)p.w || v >= (int)p.h) continue;
                    const u8* s = &p.rgba[((size_t)v * p.w + (size_t)u) * 4];
                    for (int c = 0; c < 3; c++) sum[c] += (float)(s[c] * s[3]) / 255;
                    sum[3] += (float)s[3] / 255;
                }
            u8* d = &t[((size_t)y * MENU_W + (size_t)x) * 4];
            for (int c = 0; c < 3 && n; c++) d[c] = (u8)(sum[c] / (float)n + (float)d[c] * (1 - sum[3] / (float)n) + .5f);
        }
    out->w = MENU_W;
    out->h = MENU_H;
    out->rgba = t.data();
    out->key = id * 31 + (u64)set;
    return 1;
}

int has_hook(u64 id) { return of_menu(id) ? 2 : picture_of(id) ? 1 : 0; }
int size_hook(u32 w, u32 h) { return (w == SIDE && h == SIDE) || (s_menu && w == MENU_W && h == MENU_H); }
u32 state_hook(u64 id) { return of_menu(id) ? (u32)st().now + 1 : 0; }
int picture_hook(u64 id, u32, u32, const u8* base, rsx_tex_picture* out)
{
    if (of_menu(id)) return menu_picture(id, base, out);
    const Picture* p = picture_of(id);
    if (!p) return 0;
    out->w = p->w;
    out->h = p->h;
    out->rgba = p->rgba.data();
    out->key = id | 1u;
    return 1;
}

/* ---- the draws ---- */

/* The interface's vertex program: the projection in c256 to c259, the shape's matrix in c260 to c263, one row an axis,
 * and its colour in c467. */
const u32 PROJECTION = 256, MATRIX = 260, COLOUR = 467;

/* The interface was drawn for 4:3 and is as wide as the screen: a unit is a third wider than high, and the games' own discs
 * are ovals. How much narrower a picture has to be for a round button. */
float roundness(const rsx_shape* s, const float (*m)[4])
{
    const float x = fabsf(s->constants[PROJECTION][0]) * hypotf(m[0][0], m[0][1]) * 1280 * rsx_d3d12_backend_wide_ratio();
    const float y = fabsf(s->constants[PROJECTION + 1][1]) * hypotf(m[1][0], m[1][1]) * 720;
    return x > y * 0.5f && x < y * 2 ? y / x : 1.f;
}

struct Drawn {                         /* a known shape as it was drawn */
    int what = 0;
    u32 record = 0, batch = 0;
    float m[4][4], colour[4];
    Box box;
};
Drawn s_last[4];                       /* the newest first; the recording thread's */

/* The k shapes before record are these, one right after the other. */
bool after(const rsx_shape* s, std::initializer_list<int> what)
{
    u32 k = 0;
    for (int w : what) {
        const Drawn& d = s_last[k++];
        if (d.what != w || d.batch != s->batch || d.record + k != s->record) return false;
    }
    return true;
}

void remember(const rsx_shape* s, const Shape& what, u32 record)
{
    memmove(&s_last[1], &s_last[0], sizeof s_last - sizeof s_last[0]);
    Drawn& d = s_last[0];
    d.what = what.what;
    d.record = record;
    d.batch = s->batch;
    d.box = what.box;
    memcpy(d.m, s->constants[MATRIX], sizeof d.m);
    memcpy(d.colour, s->constants[COLOUR], sizeof d.colour);
}

/* The picture in place of the last undo draws and this one: around (cx, cy) in the space of m, as bright as light, as
 * solid as a. */
bool put(const rsx_shape* s, rsx_shape_picture* out, u32 undo, int look, int b, const float (*m)[4], float cx, float cy, const float rgb[3], float a)
{
    const int i = index_of(st().now, look, b);
    if (!st().pic[i].w || undo > s->back) return false;
    static bool written[PICTURES];
    u8* const at = vm_base + TEXTURES + (u32)i * TEXTURE_BYTES;
    if (!written[i]) { texels(i, at); written[i] = true; }
    static bool told[LOOKS];
    if (!told[look]) {
        static const char* const name[] = { "on a disc", "on a plate", "as letters", "of a quick time event" };
        told[look] = true;
        printf("[icons] the first button %s\n", name[look]);
    }
    const Canvas& c = k_canvas[look];
    out->undo = undo;
    out->draw = 1;
    const float half_w = look == LETTERS ? c.half_w : c.half_w * roundness(s, m);   /* the letters are as wide as the text */
    out->x0 = cx - half_w;
    out->x1 = cx + half_w;
    out->y0 = cy - c.half_h;
    out->y1 = cy + c.half_h;
    out->tex = TEXTURES + (u32)i * TEXTURE_BYTES;
    out->w = out->h = SIDE;
    out->nset = 5;
    for (u32 r = 0; r < 4; r++) { out->set[r].reg = MATRIX + r; memcpy(out->set[r].v, m[r], sizeof m[r]); }
    out->set[4].reg = COLOUR;
    memcpy(out->set[4].v, rgb, 3 * sizeof(float));
    out->set[4].v[3] = a;
    return true;
}

/* A shape's grey against the one it has in full light: the games darken what is behind a message. */
bool put_lit(const rsx_shape* s, rsx_shape_picture* out, u32 undo, int look, int b, const Drawn& on, float cx, float cy)
{
    const float k = min(1.f, on.colour[0] / 0.6484f), rgb[3] = { k, k, k };
    return put(s, out, undo, look, b, on.m, cx, cy, rgb, on.colour[3]);
}

const int TAIL = 0x200, LARGE_ONE = 0x201;   /* what stands in s_last for a picture of ours: more of the button may come */

int shape_hook(const rsx_shape* s, rsx_shape_picture* out)
{
    if (st().now == OWN || !st().ready) return 0;
    const Shape* w = shape_of(s->id, s->corners);
    if (!w) return 0;
    const float (*const m)[4] = s->constants + MATRIX;
    const float* const colour = s->constants[COLOUR];
    Shape tail = *w;
    if (w->what & BIG_MORE) return after(s, { LARGE_ONE });
    if (w->what & BIG) {
        static const float full[3] = { 1, 1, 1 };
        if (!put(s, out, 0, LARGE, w->what & 0xF, m, 0, 0, full, colour[3])) return 0;
        tail.what = LARGE_ONE;
        remember(s, tail, s->record);
        return 1;
    }
    if (w->what & SIGN) {
        if (!after(s, { DISC, SHADOW })) return 0;
        return put_lit(s, out, 2, ON_DISC, w->what & 0xF, s_last[0], 0, 0);
    }
    if (w->what & DIGIT) {
        const bool left = after(s, { LETTER_L });
        if (!left && !after(s, { LETTER_R })) return 0;
        const Drawn l = s_last[0];
        const int side = left ? LETTER_L : LETTER_R, b = (left ? L1 : R1) + (w->what & 0xF) - 1;
        if (after(s, { side, PLATE, PLATE_SHADOW })) {
            const Drawn plate = s_last[1];
            if (!put_lit(s, out, 3, SHOULDER, b, plate, (plate.box.x0 + plate.box.x1) / 2, (plate.box.y0 + plate.box.y1) / 2)) return 0;
            tail.what = TAIL;
            remember(s, tail, s->record - 3);
            return 1;
        }
        if (after(s, { side, TAIL }) && s->back) {   /* the letters again, over their shadow */
            out->undo = 1;
            s_last[0].what = 0;
            return 1;
        }
        /* The letters alone: the two boxes together, in the digit's space. */
        if (m[0][0] == 0 || m[1][1] == 0) return 0;
        const float x0 = (l.box.x0 * l.m[0][0] + l.m[3][0] - m[3][0]) / m[0][0];
        return put(s, out, 1, LETTERS, b, m, (x0 + w->box.x1) / 2, (w->box.y0 + w->box.y1) / 2, colour, colour[3]);
    }
    remember(s, *w, s->record);
    return 0;
}

/* ---- the device in use ---- */

int wanted(void)
{
    const char* v = ps3_settings_str("input", "button_icons", "ATHENA_BUTTON_ICONS", "auto");
    if (ps3_settings_ieq(v, "playstation")) return OWN;
    if (ps3_settings_ieq(v, "xbox")) return XBOX;
    if (ps3_settings_ieq(v, "nintendo")) return NINTENDO;
    if (ps3_settings_ieq(v, "keyboard")) return KEYBOARD;
    if (ps3_settings_ieq(v, "cycle")) return (int)(GetTickCount64() / 4000 % SETS);
    const int kind = ps3_pad_kind();
    return kind == PS3_PAD_KIND_XBOX ? XBOX : kind == PS3_PAD_KIND_NINTENDO ? NINTENDO : kind == PS3_PAD_KIND_KEYBOARD ? KEYBOARD : OWN;
}

void watch(void)
{
    static const char* const name[] = { "PlayStation (the games' own)", "Xbox", "Nintendo", "keyboard" };
    const ULONGLONG t0 = GetTickCount64();
    if (!draw_all()) {
        printf("[icons] GDI+ did not start: the games' own buttons\n");
        return;
    }
    printf("[icons] button pictures drawn in %llu ms\n", GetTickCount64() - t0);
    for (int said = 0;; Sleep(50)) {
        const int set = wanted();
        if (st().now.exchange(set) == set) continue;
        rsx_tex_pictures_ready();
        if (said++ < 40) printf("[icons] %s\n", name[set]);
        const std::string x = utf8(label_of(set, CROSS).text), o = utf8(label_of(set, CIRCLE).text);
        rsx_d3d12_backend_dialog_buttons(set == OWN ? NULL : x.c_str(), set == OWN ? NULL : o.c_str());
    }
}

}  // namespace

const rsx_tex_hooks* athena_icons_start(int program)
{
    s_menu = program == 0;
    static const rsx_tex_hooks tex = { has_hook, picture_hook, nullptr, nullptr, state_hook, size_hook };
    static rsx_shape_hooks shapes = { {}, shape_hook };
    for (const Shape& s : k_shapes) shapes.corners[s.corners >> 5] |= 1u << (s.corners & 31);
    rsx_d3d12_backend_shape_hooks(&shapes);
    std::thread(watch).detach();
    return &tex;
}
