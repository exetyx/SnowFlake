#include "gui.h"
#include "crumble.h"
#include "lang.h"
#include "render.h"
#include "sim.h"
#include <dwmapi.h>
#include <windowsx.h>
#include <cstdio>

namespace {
constexpr int kW = 440, kH = 740;
constexpr uint32_t cBg = 0x11141B, cCard = 0x1B1F29, cText = 0xE0E5EE, cMuted = 0x808A9D, cAccent = 0x74B0FF;
constexpr uint32_t cTrack = 0x343A49, cOff = 0x3E4454, cBtn = 0x282E3C, cBtnHot = 0x343C50, cBtnDown = 0x222733, cKnob = 0xF0F4FA;
constexpr uint32_t cSkyTop = 0x0C101C, cSkyBot = 0x1A2234, cGround = 0x222938;
constexpr uint32_t cWinBody = 0x282F3F, cWinBar = 0x384054, cWinLine = 0x3A4258;

enum Kind { K_SLIDER, K_SWITCH, K_BUTTON, K_LANG, K_CLOSE, K_HEAD };

struct Widget {
    Kind kind;
    int id;
    RECT r;
    Str label, hint;
    int* iv;
    bool* bv;
    int mn, mx;
    float anim;
    RECT base;
    bool scrolled;
};

Settings* g_cfg = nullptr;
const bool* g_paused = nullptr;
void (*g_emit)(int) = nullptr;
HINSTANCE g_inst = nullptr;
HWND g_hwnd = nullptr;
float S = 1.f;
int W = 0, H = 0;
HDC g_dc = nullptr;
HBITMAP g_bmp = nullptr, g_old = nullptr;
uint32_t* g_px = nullptr;
HFONT fMain = nullptr, fSmall = nullptr, fTitle = nullptr;
std::vector<Widget> g_w;
int g_hot = -1, g_act = -1, g_mx = 0, g_my = 0;
bool g_tracking = false, g_inPrev = false, g_autostart = false;
RECT g_prev{}, g_cardL{}, g_cardR{}, g_win{};
Sim* g_sim = nullptr;
int g_lastOver = -1;
float g_time = 0.f;
LARGE_INTEGER g_freq{}, g_last{}, g_lastC{};
POINT g_closeAt{0, 0};
RECT g_view{}, g_clip{};
float g_scroll = 0.f, g_scrollT = 0.f;
int g_contentH = 0, g_sbOff = 0;
bool g_sbDrag = false, g_sc = false;

int P(float v) { return (int)std::lround(v * S); }

uint32_t mixc(uint32_t a, uint32_t b, float t) {
    auto ch = [&](int sh) {
        float x = (float)((a >> sh) & 255), y = (float)((b >> sh) & 255);
        return (uint32_t)(x + (y - x) * t + 0.5f) & 255u;
    };
    return (ch(16) << 16) | (ch(8) << 8) | ch(0);
}

void blendPx(int x, int y, uint32_t c, int a) {
    if (x < g_clip.left || x >= g_clip.right || y < g_clip.top || y >= g_clip.bottom || a <= 0) return;
    uint32_t& d = g_px[(size_t)y * W + x];
    if (a >= 255) {
        d = c;
        return;
    }
    int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    d = (uint32_t)(dr + (r - dr) * a / 255) << 16 | (uint32_t)(dg + (g - dg) * a / 255) << 8 | (uint32_t)(db + (b - db) * a / 255);
}

void fillRect(int x0, int y0, int x1, int y1, uint32_t c) {
    x0 = std::max(x0, (int)g_clip.left);
    y0 = std::max(y0, (int)g_clip.top);
    x1 = std::min(x1, (int)g_clip.right);
    y1 = std::min(y1, (int)g_clip.bottom);
    for (int y = y0; y < y1; ++y) std::fill(g_px + (size_t)y * W + x0, g_px + (size_t)y * W + std::max(x0, x1), c);
}

void fillRR(float x, float y, float w, float h, float r, uint32_t col, int alpha = 255) {
    r = std::min(r, std::min(w, h) * 0.5f);
    int x0 = std::max(0, (int)std::floor(x)), x1 = std::min(W, (int)std::ceil(x + w));
    int y0 = std::max(0, (int)std::floor(y)), y1 = std::min(H, (int)std::ceil(y + h));
    float cx = x + w * 0.5f, cy = y + h * 0.5f, hx = w * 0.5f - r, hy = h * 0.5f - r;
    for (int py = y0; py < y1; ++py) {
        float qy = std::fabs((float)py + 0.5f - cy) - hy;
        for (int px = x0; px < x1; ++px) {
            float qx = std::fabs((float)px + 0.5f - cx) - hx;
            float d = (qx > 0 && qy > 0) ? std::sqrt(qx * qx + qy * qy) - r : std::max(qx, qy) - r;
            if (d <= -0.5f) {
                blendPx(px, py, col, alpha);
            } else if (d < 0.5f) {
                blendPx(px, py, col, (int)((0.5f - d) * (float)alpha));
            }
        }
    }
}

void fillCircle(float cx, float cy, float r, uint32_t col, int alpha = 255) {
    int x0 = std::max(0, (int)std::floor(cx - r - 1)), x1 = std::min(W, (int)std::ceil(cx + r + 1));
    int y0 = std::max(0, (int)std::floor(cy - r - 1)), y1 = std::min(H, (int)std::ceil(cy + r + 1));
    for (int py = y0; py < y1; ++py)
        for (int px = x0; px < x1; ++px) {
            float dx = (float)px + 0.5f - cx, dy = (float)py + 0.5f - cy;
            float cov = std::clamp(0.5f - (std::sqrt(dx * dx + dy * dy) - r), 0.f, 1.f);
            if (cov > 0.f) blendPx(px, py, col, (int)(cov * (float)alpha));
        }
}

void thickLine(float ax, float ay, float bx, float by, float w, uint32_t col) {
    int x0 = std::max(0, (int)std::floor(std::min(ax, bx) - w)), x1 = std::min(W, (int)std::ceil(std::max(ax, bx) + w));
    int y0 = std::max(0, (int)std::floor(std::min(ay, by) - w)), y1 = std::min(H, (int)std::ceil(std::max(ay, by) + w));
    float vx = bx - ax, vy = by - ay, l2 = vx * vx + vy * vy;
    for (int py = y0; py < y1; ++py)
        for (int px = x0; px < x1; ++px) {
            float qx = (float)px + 0.5f - ax, qy = (float)py + 0.5f - ay;
            float t = l2 > 0 ? std::clamp((qx * vx + qy * vy) / l2, 0.f, 1.f) : 0.f;
            float dx = qx - vx * t, dy = qy - vy * t;
            float cov = std::clamp(w * 0.5f + 0.5f - std::sqrt(dx * dx + dy * dy), 0.f, 1.f);
            if (cov > 0.f) blendPx(px, py, col, (int)(cov * 255.f));
        }
}

void maskCorners(const RECT& rc, float rad, uint32_t bg) {
    float w = (float)(rc.right - rc.left), h = (float)(rc.bottom - rc.top);
    float cx = (float)rc.left + w * 0.5f, cy = (float)rc.top + h * 0.5f, hx = w * 0.5f - rad, hy = h * 0.5f - rad;
    int n = (int)std::ceil(rad) + 1;
    auto corner = [&](int sx, int sy) {
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                int px = sx ? rc.right - 1 - i : rc.left + i;
                int py = sy ? rc.bottom - 1 - j : rc.top + j;
                float qx = std::fabs((float)px + 0.5f - cx) - hx, qy = std::fabs((float)py + 0.5f - cy) - hy;
                if (qx <= 0 || qy <= 0) continue;
                float d = std::sqrt(qx * qx + qy * qy) - rad;
                float cov = std::clamp(0.5f - d, 0.f, 1.f);
                if (cov < 1.f) blendPx(px, py, bg, (int)((1.f - cov) * 255.f));
            }
    };
    corner(0, 0);
    corner(1, 0);
    corner(0, 1);
    corner(1, 1);
}

void text(const wchar_t* s, RECT rc, uint32_t col, HFONT f, UINT fl) {
    SelectObject(g_dc, f);
    SetTextColor(g_dc, RGB((col >> 16) & 255, (col >> 8) & 255, col & 255));
    DrawTextW(g_dc, s, -1, &rc, fl | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
}

int sliderL(const Widget& w) { return w.r.left + P(9); }
int sliderR(const Widget& w) { return w.r.right - P(9); }
int sliderY(const Widget& w) { return w.r.top + P(40); }

RECT hitRect(const Widget& w) {
    if (w.kind == K_SLIDER) return {w.r.left, sliderY(w) - P(14), w.r.right, sliderY(w) + P(14)};
    return w.r;
}

void add(Kind k, int id, RECT r, Str label = S_NONE, Str hint = S_NONE, int* iv = nullptr, bool* bv = nullptr, int mn = 0, int mx = 0) {
    g_w.push_back({k, id, r, label, hint, iv, bv, mn, mx, bv && *bv ? 1.f : 0.f, r, g_sc});
}

int maxScroll() { return std::max(0, g_contentH - (int)(g_view.bottom - g_view.top)); }

void applyScroll() {
    for (Widget& w : g_w) {
        w.r = w.base;
        if (w.scrolled) OffsetRect(&w.r, 0, -(int)std::lround(g_scroll));
    }
}

RECT sbThumb() {
    int vh = g_view.bottom - g_view.top, ms = maxScroll();
    if (ms <= 0 || g_contentH <= 0) return {0, 0, 0, 0};
    int th = std::max(P(36), vh * vh / g_contentH);
    int ty = g_view.top + (int)((float)(vh - th) * g_scroll / (float)ms);
    int x = g_view.right - P(9);
    return {x, ty, x + P(4), ty + th};
}

RECT sbHit() { return {g_view.right - P(18), g_view.top, g_view.right, g_view.bottom}; }

void layout() {
    g_w.clear();
    int m = P(24);
    g_prev = {m, P(68), W - m, P(68) + P(190)};
    g_cardL = {0, 0, 0, 0};
    g_sc = false;
    add(K_CLOSE, 0, {W - P(48), P(8), W - P(12), P(44)});
    add(K_LANG, 0, {W - P(182), P(12), W - P(56), P(40)});

    int by = g_prev.bottom + P(12), bh = P(34), gap = P(8);
    int w1 = P(108), w3 = P(84), w2 = W - 2 * m - w1 - w3 - 2 * gap;
    add(K_BUTTON, 1, {m, by, m + w1, by + bh});
    add(K_BUTTON, 2, {m + w1 + gap, by, m + w1 + gap + w2, by + bh});
    add(K_BUTTON, 3, {W - m - w3, by, W - m, by + bh});

    int vt = by + bh + P(12);
    g_cardR = {m, vt, W - m, H - m};
    g_view = {m, vt + P(4), W - m, H - m - P(4)};
    g_sc = true;
    int x0 = m + P(16), x1 = W - m - P(22), y = g_view.top + P(6);

    auto head = [&](Str s) {
        add(K_HEAD, 0, {x0, y, x1, y + P(28)}, s);
        y += P(30);
    };
    auto sw = [&](Str s, Str hint, bool* bv) {
        add(K_SWITCH, 0, {x0, y, x1, y + P(44)}, s, hint, nullptr, bv);
        y += P(46);
    };
    auto sl = [&](Str s, int* v, int mn, int mx, bool zeroOff) {
        add(K_SLIDER, zeroOff ? 0x100 : 0, {x0, y, x1, y + P(56)}, s, S_NONE, v, nullptr, mn, mx);
        y += P(66);
    };

    head(S_SEC_GEN);
    sw(S_OVERWIN, S_OVERWIN_HINT, &g_cfg->overWindows);
    sw(S_AUTOPAUSE, S_NONE, &g_cfg->autoPause);
    sw(S_FLOOR, S_NONE, &g_cfg->floorDrifts);
    sw(S_AUTOSTART, S_NONE, &g_autostart);
    y += P(8);
    head(S_SEC_SNOW);
    sl(S_DENSITY, &g_cfg->density, 0, 100, false);
    sl(S_SPEED, &g_cfg->speed, 0, 100, false);
    sl(S_SIZE, &g_cfg->size, 0, 100, false);
    sl(S_SWAY, &g_cfg->sway, 0, 100, true);
    sl(S_WIND, &g_cfg->wind, -100, 100, false);
    sl(S_BLIZZARD, &g_cfg->blizzard, 0, 100, true);
    sl(S_OPACITY, &g_cfg->opacity, 20, 100, false);
    sl(S_FPS, &g_cfg->fps, 15, 60, false);
    y += P(8);
    head(S_SEC_DRIFT);
    sl(S_DRIFT, &g_cfg->driftHeight, 0, 100, true);
    sl(S_ACCUM, &g_cfg->accum, 0, 100, true);
    sl(S_MELT, &g_cfg->melt, 0, 100, true);
    sl(S_SWEEP, &g_cfg->sweepRadius, 0, 300, true);
    g_contentH = y + P(8) - g_view.top;
    g_scroll = g_scrollT = std::clamp(g_scroll, 0.f, (float)maxScroll());
    applyScroll();
}

int hit(int x, int y) {
    POINT p{x, y};
    for (int i = (int)g_w.size() - 1; i >= 0; --i) {
        const Widget& w = g_w[i];
        if (w.kind == K_HEAD || (w.scrolled && !PtInRect(&g_view, p))) continue;
        RECT r = hitRect(w);
        if (PtInRect(&r, p)) return i;
    }
    return -1;
}

void setSlider(Widget& w, int x) {
    int tl = sliderL(w), tr = sliderR(w);
    float t = std::clamp((float)(x - tl) / (float)(tr - tl), 0.f, 1.f);
    int v = w.mn + (int)std::lround(t * (float)(w.mx - w.mn));
    if (w.mn < 0 && std::abs(v) <= 3) v = 0;
    *w.iv = v;
}

void syncPreview() {
    int pw = g_prev.right - g_prev.left, ph = g_prev.bottom - g_prev.top;
    int over = (g_cfg->overWindows ? 1 : 0) | (g_cfg->floorDrifts ? 2 : 0);
    if (g_sim->width() == pw && g_sim->height() == ph && g_lastOver == over) return;
    g_sim->setScale(S);
    g_sim->resize(pw, ph);
    g_win = {(int)(pw * 0.17f), (int)(ph * 0.38f), (int)(pw * 0.83f), (int)(ph * 0.80f)};
    std::vector<SurfDesc> d;
    SurfDesc fl{1, 0.f, (float)pw, (float)(ph - P(8)), {}};
    if (over & 2) d.push_back(fl);
    if (over & 1) d.push_back({2, (float)g_win.left, (float)g_win.right, (float)g_win.top, {}});
    g_sim->sync(d);
    g_lastOver = over;
}

void drawMiniWindow() {
    int x = g_prev.left + g_win.left, y = g_prev.top + g_win.top;
    float w = (float)(g_win.right - g_win.left), h = (float)(g_win.bottom - g_win.top);
    float bar = (float)P(22), r = (float)P(8);
    fillRR((float)x, (float)y, w, h, r, cWinBody);
    fillRR((float)x, (float)y, w, bar, r, cWinBar);
    fillRect(x, y + (int)(bar * 0.5f), x + (int)w, y + (int)bar, cWinBar);
    for (int i = 0; i < 3; ++i) fillCircle((float)x + (float)P(14 + i * 12), (float)y + bar * 0.5f, (float)P(3), cMuted, 200);
    fillRR((float)x + (float)P(14), (float)y + bar + (float)P(14), w * 0.55f, (float)P(7), (float)P(3.5f), cWinLine);
    fillRR((float)x + (float)P(14), (float)y + bar + (float)P(30), w * 0.72f, (float)P(7), (float)P(3.5f), cWinLine);
    fillRR((float)x + (float)P(14), (float)y + bar + (float)P(46), w * 0.4f, (float)P(7), (float)P(3.5f), cWinLine);
}

void drawPreview() {
    int pw = g_prev.right - g_prev.left, ph = g_prev.bottom - g_prev.top;
    for (int y = 0; y < ph; ++y) fillRect(g_prev.left, g_prev.top + y, g_prev.right, g_prev.top + y + 1, mixc(cSkyTop, cSkyBot, (float)y / (float)ph));
    int floorY = ph - P(8);
    fillRect(g_prev.left, g_prev.top + floorY, g_prev.right, g_prev.bottom, cGround);
    bool over = g_cfg->overWindows;
    if (over) drawMiniWindow();
    renderSnow(*g_sim, g_px + (size_t)g_prev.top * W + g_prev.left, pw, ph, W);
    if (!over) drawMiniWindow();
    maskCorners(g_prev, (float)P(14), cBg);
}

void drawShapes(bool pass) {
    for (int i = 0; i < (int)g_w.size(); ++i) {
        Widget& w = g_w[i];
        if (w.scrolled != pass) continue;
        bool hot = g_hot == i || g_act == i;
        float l = (float)w.r.left, t = (float)w.r.top, rw = (float)(w.r.right - w.r.left), rh = (float)(w.r.bottom - w.r.top);
        switch (w.kind) {
        case K_SLIDER: {
            float tl = (float)sliderL(w), tr = (float)sliderR(w), ty = (float)sliderY(w);
            float span = (float)(w.mx - w.mn);
            float tx = tl + (float)(*w.iv - w.mn) / span * (tr - tl);
            float zx = tl + (float)(0 - w.mn) / span * (tr - tl);
            float a = w.mn < 0 ? zx : tl;
            fillRR(tl, ty - (float)P(3), tr - tl, (float)P(6), (float)P(3), cTrack);
            float x0 = std::min(a, tx), x1 = std::max(a, tx);
            if (x1 - x0 > 0.5f) fillRR(x0, ty - (float)P(3), x1 - x0, (float)P(6), (float)P(3), cAccent);
            if (hot) fillCircle(tx, ty, (float)P(15), cAccent, 55);
            fillCircle(tx, ty, (float)P(9), cKnob);
            break;
        }
        case K_SWITCH: {
            float tw = (float)P(44), th = (float)P(24);
            float tx = (float)w.r.right - tw - (float)P(4), ty = t + (rh - th) * 0.5f;
            fillRR(tx, ty, tw, th, th * 0.5f, mixc(cOff, cAccent, w.anim));
            fillCircle(tx + (float)P(12) + w.anim * (float)P(20), ty + th * 0.5f, (float)P(9), cKnob);
            break;
        }
        case K_BUTTON:
            fillRR(l, t, rw, rh, (float)P(8), g_act == i ? cBtnDown : (g_hot == i ? cBtnHot : cBtn));
            break;
        case K_LANG: {
            fillRR(l, t, rw, rh, (float)P(8), cTrack);
            float sw = (rw - (float)P(6)) / 3.f;
            int seg = g_cfg->langAuto ? 0 : g_cfg->lang + 1;
            fillRR(l + (float)P(3) + (float)seg * sw, t + (float)P(3), sw, rh - (float)P(6), (float)P(6), cAccent);
            break;
        }
        case K_HEAD: break;
        case K_CLOSE: {
            if (hot) fillRR(l, t, rw, rh, (float)P(8), cBtnHot);
            float cx = l + rw * 0.5f, cy = t + rh * 0.5f, d = (float)P(5.5f);
            thickLine(cx - d, cy - d, cx + d, cy + d, 1.6f * S, hot ? cText : cMuted);
            thickLine(cx - d, cy + d, cx + d, cy - d, 1.6f * S, hot ? cText : cMuted);
            break;
        }
        }
    }
}

void drawTexts(bool pass) {
    int lang = g_cfg->lang;
    if (!pass) text(L"SnowFlake", {P(52), 0, P(200), P(52)}, cText, fTitle, DT_LEFT | DT_VCENTER);
    for (const Widget& w : g_w) {
        if (w.scrolled != pass) continue;
        switch (w.kind) {
        case K_HEAD:
            text(tr(lang, w.label), w.r, cAccent, fSmall, DT_LEFT | DT_BOTTOM);
            break;
        case K_SLIDER: {
            RECT lr{w.r.left, w.r.top + P(4), w.r.right - P(80), w.r.top + P(26)};
            text(tr(lang, w.label), lr, cText, fMain, DT_LEFT | DT_VCENTER);
            wchar_t buf[16];
            if ((w.id & 0x100) && *w.iv == 0) swprintf(buf, 16, L"%ls", tr(lang, S_OFF));
            else swprintf(buf, 16, w.mn < 0 ? L"%+d" : L"%d", *w.iv);
            RECT vr{w.r.right - P(80), w.r.top + P(4), w.r.right, w.r.top + P(26)};
            text(buf, vr, cAccent, fMain, DT_RIGHT | DT_VCENTER);
            break;
        }
        case K_SWITCH: {
            int rr = w.r.right - P(56);
            if (w.hint != S_NONE) {
                text(tr(lang, w.label), {w.r.left, w.r.top + P(3), rr, w.r.top + P(24)}, cText, fMain, DT_LEFT | DT_VCENTER);
                text(tr(lang, w.hint), {w.r.left, w.r.top + P(24), rr, w.r.top + P(42)}, cMuted, fSmall, DT_LEFT | DT_VCENTER);
            } else {
                text(tr(lang, w.label), {w.r.left, w.r.top, rr, w.r.bottom}, cText, fMain, DT_LEFT | DT_VCENTER);
            }
            break;
        }
        case K_BUTTON:
            text(tr(lang, w.id == 1 ? (*g_paused ? S_RESUME : S_PAUSE) : (w.id == 2 ? S_CLEAR : S_RESET)), w.r, cText, fMain, DT_CENTER | DT_VCENTER);
            break;
        case K_LANG: {
            int a = w.r.left + (w.r.right - w.r.left) / 3, b = w.r.left + (w.r.right - w.r.left) * 2 / 3;
            int seg = g_cfg->langAuto ? 0 : lang + 1;
            text(L"AUTO", {w.r.left, w.r.top, a, w.r.bottom}, seg == 0 ? cBg : cMuted, fSmall, DT_CENTER | DT_VCENTER);
            text(L"RU", {a, w.r.top, b, w.r.bottom}, seg == 1 ? cBg : cMuted, fSmall, DT_CENTER | DT_VCENTER);
            text(L"EN", {b, w.r.top, w.r.right, w.r.bottom}, seg == 2 ? cBg : cMuted, fSmall, DT_CENTER | DT_VCENTER);
            break;
        }
        default: break;
        }
    }
}

void render() {
    if (!g_px) return;
    GdiFlush();
    g_clip = {0, 0, W, H};
    fillRect(0, 0, W, H, cBg);
    fillRR((float)g_cardL.left, (float)g_cardL.top, (float)(g_cardL.right - g_cardL.left), (float)(g_cardL.bottom - g_cardL.top), (float)P(14), cCard);
    fillRR((float)g_cardR.left, (float)g_cardR.top, (float)(g_cardR.right - g_cardR.left), (float)(g_cardR.bottom - g_cardR.top), (float)P(14), cCard);
    drawPreview();
    fillCircle((float)P(32), (float)P(26), (float)P(11), cAccent, 40);
    fillCircle((float)P(32), (float)P(26), (float)P(5), cKnob);
    drawShapes(false);
    drawTexts(false);
    g_clip = g_view;
    HRGN rg = CreateRectRgn(g_view.left, g_view.top, g_view.right, g_view.bottom);
    SelectClipRgn(g_dc, rg);
    drawShapes(true);
    drawTexts(true);
    SelectClipRgn(g_dc, nullptr);
    DeleteObject(rg);
    g_clip = {0, 0, W, H};
    RECT t = sbThumb();
    if (t.right > t.left) fillRR((float)t.left, (float)t.top, (float)(t.right - t.left), (float)(t.bottom - t.top), (float)P(2), g_sbDrag ? cMuted : 0x4A5266);
}

void present() {
    if (!g_dc || !g_hwnd) return;
    HDC dc = GetDC(g_hwnd);
    BitBlt(dc, 0, 0, W, H, g_dc, 0, 0, SRCCOPY);
    ReleaseDC(g_hwnd, dc);
}

void tick() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    float dt = (float)(now.QuadPart - g_last.QuadPart) / (float)g_freq.QuadPart;
    g_last = now;
    dt = std::clamp(dt, 0.f, 0.05f);
    g_time += dt;
    if (!g_sbDrag) {
        float df = g_scrollT - g_scroll;
        g_scroll = std::fabs(df) < 0.3f ? g_scrollT : g_scroll + df * std::min(1.f, dt * 14.f);
        applyScroll();
        if (g_act < 0 && g_tracking) g_hot = hit(g_mx, g_my);
    }
    for (Widget& w : g_w)
        if (w.kind == K_SWITCH) w.anim += ((*w.bv ? 1.f : 0.f) - w.anim) * std::min(1.f, dt * 16.f);

    syncPreview();
    int pw = g_prev.right - g_prev.left, ph = g_prev.bottom - g_prev.top;
    bool valid = false;
    float cx = 0, cy = 0;
    if (g_inPrev) {
        valid = true;
        cx = (float)(g_mx - g_prev.left);
        cy = (float)(g_my - g_prev.top);
    } else {
        float t = std::fmod(g_time, 15.f);
        if (t > 11.f && t < 11.5f) {
            float q = (t - 11.f) / 0.5f;
            bool over = g_cfg->overWindows;
            float xa = over ? (float)(g_win.left - P(30)) : (float)-P(30);
            float xb = over ? (float)(g_win.right + P(30)) : (float)(pw + P(30));
            cx = xa + (xb - xa) * q;
            cy = (over ? (float)g_win.top : (float)(ph - P(8))) - (float)P(10);
            valid = true;
        }
    }
    g_sim->update(dt, valid, cx, cy);
    render();
    present();
}

void freeBuffers() {
    if (g_dc && g_old) SelectObject(g_dc, g_old);
    if (g_bmp) DeleteObject(g_bmp);
    if (g_dc) DeleteDC(g_dc);
    g_bmp = nullptr;
    g_dc = nullptr;
    g_old = nullptr;
    g_px = nullptr;
}

HFONT mkFont(int px, int weight) {
    return CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}

void onSize(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;
    W = rc.right;
    H = rc.bottom;
    freeBuffers();
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    g_dc = CreateCompatibleDC(nullptr);
    g_bmp = CreateDIBSection(g_dc, &bi, DIB_RGB_COLORS, (void**)&g_px, nullptr, 0);
    g_old = (HBITMAP)SelectObject(g_dc, g_bmp);
    SetBkMode(g_dc, TRANSPARENT);
    for (HFONT f : {fMain, fSmall, fTitle})
        if (f) DeleteObject(f);
    fMain = mkFont(P(14), FW_NORMAL);
    fSmall = mkFont(P(12), FW_NORMAL);
    fTitle = mkFont(P(18), FW_SEMIBOLD);
    layout();
    int pref = 2;
    if (FAILED(DwmSetWindowAttribute(hwnd, 33, &pref, sizeof(pref)))) SetWindowRgn(hwnd, CreateRoundRectRgn(0, 0, W + 1, H + 1, P(24), P(24)), TRUE);
    g_lastOver = -1;
}

void fire(Widget& w, int x) {
    switch (w.kind) {
    case K_SWITCH:
        *w.bv = !*w.bv;
        if (w.bv == &g_cfg->overWindows) g_emit(EV_MODE);
        else if (w.bv == &g_autostart) autostartSet(g_autostart);
        else g_emit(EV_CHANGED);
        break;
    case K_LANG: {
        int seg = (x - w.r.left) * 3 / std::max(1, (int)(w.r.right - w.r.left));
        seg = std::clamp(seg, 0, 2);
        bool au = seg == 0;
        int nl = au ? systemLang() : seg - 1;
        if (au != g_cfg->langAuto || nl != g_cfg->lang) {
            g_cfg->langAuto = au;
            g_cfg->lang = nl;
            g_emit(EV_LANG);
        }
        break;
    }
    case K_BUTTON:
        if (w.id == 3) {
            Settings d;
            d.lang = g_cfg->lang;
            d.langAuto = g_cfg->langAuto;
            *g_cfg = d;
            g_emit(EV_MODE);
        } else {
            g_emit(w.id == 1 ? EV_PAUSE : EV_CLEAR);
        }
        break;
    case K_CLOSE:
        g_closeAt = {(w.r.left + w.r.right) / 2, (w.r.top + w.r.bottom) / 2};
        gui::closeAnimated();
        break;
    default: break;
    }
}

LRESULT CALLBACK proc(HWND hwnd, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_SIZE:
        onSize(hwnd);
        return 0;
    case WM_DPICHANGED: {
        S = (float)HIWORD(wp) / 96.f;
        const RECT* r = (const RECT*)lp;
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        if (g_dc) BitBlt(dc, 0, 0, W, H, g_dc, 0, 0, SRCCOPY);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd, &p);
        if (p.y >= 0 && p.y < P(52) && p.x < W - P(196)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(g_hot >= 0 ? 32649 : 32512)));
            return TRUE;
        }
        break;
    case WM_TIMER:
        if (wp == 2) {
            LARGE_INTEGER now;
            QueryPerformanceCounter(&now);
            float dt = std::clamp((float)(now.QuadPart - g_lastC.QuadPart) / (float)g_freq.QuadPart, 0.f, 0.05f);
            g_lastC = now;
            if (!crumbleTick(dt)) KillTimer(hwnd, 2);
        } else {
            tick();
        }
        return 0;
    case WM_MOUSEMOVE: {
        g_mx = GET_X_LPARAM(lp);
        g_my = GET_Y_LPARAM(lp);
        if (!g_tracking) {
            TRACKMOUSEEVENT te{sizeof(te), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&te);
            g_tracking = true;
        }
        if (g_sbDrag) {
            RECT t = sbThumb();
            int th = t.bottom - t.top, vh = g_view.bottom - g_view.top;
            float f = (float)(g_my - g_sbOff - g_view.top) / (float)std::max(1, vh - th);
            g_scroll = g_scrollT = std::clamp(f, 0.f, 1.f) * (float)maxScroll();
            applyScroll();
            return 0;
        }
        POINT p{g_mx, g_my};
        g_inPrev = PtInRect(&g_prev, p) != 0;
        if (g_act >= 0 && g_w[g_act].kind == K_SLIDER) setSlider(g_w[g_act], g_mx);
        else if (g_act < 0) g_hot = hit(g_mx, g_my);
        return 0;
    }
    case WM_MOUSELEAVE:
        g_tracking = false;
        g_inPrev = false;
        if (g_act < 0) g_hot = -1;
        return 0;
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        int i = hit(x, y);
        if (i < 0) {
            RECT sh = sbHit(), t = sbThumb();
            POINT pt{x, y};
            if (t.right > t.left && PtInRect(&sh, pt)) {
                g_sbOff = (y >= t.top && y < t.bottom) ? y - t.top : (t.bottom - t.top) / 2;
                g_sbDrag = true;
                SetCapture(hwnd);
                SendMessageW(hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
            }
            return 0;
        }
        Widget& w = g_w[i];
        if (w.kind == K_SWITCH || w.kind == K_LANG) {
            fire(w, x);
            return 0;
        }
        g_act = i;
        SetCapture(hwnd);
        if (w.kind == K_SLIDER) setSlider(w, x);
        return 0;
    }
    case WM_LBUTTONUP: {
        if (g_sbDrag) {
            g_sbDrag = false;
            ReleaseCapture();
            return 0;
        }
        if (g_act < 0) return 0;
        int i = g_act;
        g_act = -1;
        ReleaseCapture();
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        Widget& w = g_w[i];
        if (w.kind == K_SLIDER) g_emit(EV_CHANGED);
        else if (hit(x, y) == i) fire(w, x);
        g_hot = hit(x, y);
        return 0;
    }
    case WM_MOUSEWHEEL:
        g_scrollT = std::clamp(g_scrollT - (float)GET_WHEEL_DELTA_WPARAM(wp) / 120.f * (float)P(80), 0.f, (float)maxScroll());
        return 0;
    case WM_CAPTURECHANGED:
        g_sbDrag = false;
        if (g_act >= 0 && (HWND)lp != hwnd) g_act = -1;
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            g_closeAt = {W - P(30), P(26)};
            gui::closeAnimated();
        }
        return 0;
    case WM_CLOSE:
        gui::closeAnimated();
        return 0;
    }
    return DefWindowProcW(hwnd, m, wp, lp);
}
}

namespace gui {
bool init(HINSTANCE inst, Settings* cfg, const bool* paused, void (*onEvent)(int)) {
    g_inst = inst;
    g_cfg = cfg;
    g_paused = paused;
    g_emit = onEvent;
    g_sim = new Sim(cfg);
    QueryPerformanceFrequency(&g_freq);

    WNDCLASSEXW wc{sizeof(wc)};
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"SnowFlakeSettings";
    if (!RegisterClassExW(&wc)) return false;

    g_hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"SnowFlake", WS_POPUP | WS_CLIPCHILDREN, 0, 0, kW, kH, nullptr, nullptr, inst, nullptr);
    if (!g_hwnd) return false;
    S = (float)dpiForWindow(g_hwnd) / 96.f;
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int w = P((float)kW), h = std::min(P((float)kH), (int)(wa.bottom - wa.top) - P(16));
    SetWindowPos(g_hwnd, nullptr, wa.left + (wa.right - wa.left - w) / 2, wa.top + (wa.bottom - wa.top - h) / 2, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    return true;
}

void show() {
    if (!g_hwnd) return;
    g_autostart = autostartGet();
    for (Widget& w : g_w)
        if (w.kind == K_SWITCH) w.anim = *w.bv ? 1.f : 0.f;
    if (!IsWindowVisible(g_hwnd)) {
        QueryPerformanceCounter(&g_last);
        SetTimer(g_hwnd, 1, 33, nullptr);
    }
    if (crumbleActive()) {
        crumbleStop();
        KillTimer(g_hwnd, 2);
    }
    ShowWindow(g_hwnd, SW_SHOW);
    SetForegroundWindow(g_hwnd);
    tick();
}

void closeAnimated() {
    if (!g_hwnd || !IsWindowVisible(g_hwnd) || !g_px) return;
    RECT wr;
    GetWindowRect(g_hwnd, &wr);
    if (!crumbleStart(wr, g_px, W, H, S, g_cfg->wind, g_closeAt)) {
        hide();
        return;
    }
    KillTimer(g_hwnd, 1);
    ShowWindow(g_hwnd, SW_HIDE);
    g_act = g_hot = -1;
    g_inPrev = false;
    QueryPerformanceCounter(&g_lastC);
    SetTimer(g_hwnd, 2, 16, nullptr);
}

void hide() {
    if (!g_hwnd) return;
    KillTimer(g_hwnd, 1);
    ShowWindow(g_hwnd, SW_HIDE);
    g_act = g_hot = -1;
    g_inPrev = false;
}

bool visible() { return g_hwnd && IsWindowVisible(g_hwnd); }
HWND handle() { return g_hwnd; }
}
