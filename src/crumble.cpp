#include "crumble.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {
struct Part {
    float x, y, vx, vy, delay, life, phase, freq, r0, r1, fall, age;
    int cx, cy;
    uint32_t col;
    bool on;
};

HWND g_hwnd = nullptr;
HDC g_dc = nullptr;
HBITMAP g_bmp = nullptr, g_old = nullptr;
uint32_t* g_bits = nullptr;
int g_fw = 0, g_fh = 0, g_ml = 0, g_mt = 0, g_ww = 0, g_wh = 0, g_cell = 6;
std::vector<uint32_t> g_base;
std::vector<Part> g_parts;
float g_t = 0.f, g_scale = 1.f, g_wind = 0.f, g_ox = 0.f, g_oy = 0.f;
uint32_t g_rng = 88172645u;

float rnd() {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return (float)(g_rng & 0xFFFFFF) / 16777216.f;
}

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(h, m, w, l);
}

void maskCorners(float rad) {
    float w = (float)g_ww, h = (float)g_wh;
    float cx = w * 0.5f, cy = h * 0.5f, hx = w * 0.5f - rad, hy = h * 0.5f - rad;
    int n = (int)std::ceil(rad) + 1;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < 4; ++k) {
                int px = (k & 1) ? g_ww - 1 - i : i;
                int py = (k & 2) ? g_wh - 1 - j : j;
                float qx = std::fabs((float)px + 0.5f - cx) - hx, qy = std::fabs((float)py + 0.5f - cy) - hy;
                if (qx <= 0 || qy <= 0) continue;
                float cov = std::clamp(0.5f - (std::sqrt(qx * qx + qy * qy) - rad), 0.f, 1.f);
                if (cov >= 1.f) continue;
                uint32_t& p = g_base[(size_t)py * g_ww + px];
                uint32_t a = (uint32_t)(255.f * cov);
                p = (a << 24) | ((((p >> 16) & 255) * a / 255) << 16) | ((((p >> 8) & 255) * a / 255) << 8) | ((p & 255) * a / 255);
            }
}

void dot(float x, float y, float r, uint32_t rgb, float a) {
    int x0 = std::max(0, (int)std::floor(x - r - 1)), x1 = std::min(g_fw, (int)std::ceil(x + r + 1));
    int y0 = std::max(0, (int)std::floor(y - r - 1)), y1 = std::min(g_fh, (int)std::ceil(y + r + 1));
    float cr = (float)((rgb >> 16) & 255), cg = (float)((rgb >> 8) & 255), cb = (float)(rgb & 255);
    for (int py = y0; py < y1; ++py)
        for (int px = x0; px < x1; ++px) {
            float dx = (float)px + 0.5f - x, dy = (float)py + 0.5f - y;
            float t = std::sqrt(dx * dx + dy * dy) / (r + 0.7f);
            if (t >= 1.f) continue;
            float al = std::min(1.f, std::exp(-4.f * t * t) + 0.25f * (1.f - t)) * a;
            uint32_t A = (uint32_t)(al * 255.f);
            if (!A) continue;
            uint32_t& d = g_bits[(size_t)py * g_fw + px];
            uint32_t inv = 255 - A;
            uint32_t da = std::min(255u, A + (d >> 24) * inv / 255);
            uint32_t dr = std::min(255u, (uint32_t)(cr * al) + ((d >> 16) & 255) * inv / 255);
            uint32_t dg = std::min(255u, (uint32_t)(cg * al) + ((d >> 8) & 255) * inv / 255);
            uint32_t db = std::min(255u, (uint32_t)(cb * al) + (d & 255) * inv / 255);
            d = (da << 24) | (dr << 16) | (dg << 8) | db;
        }
}

void present() {
    SIZE sz{g_fw, g_fh};
    POINT src{0, 0};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, nullptr, nullptr, &sz, g_dc, &src, 0, &bf, ULW_ALPHA);
}
}

bool crumbleActive() { return g_hwnd != nullptr; }

void crumbleStop() {
    if (g_hwnd) DestroyWindow(g_hwnd);
    g_hwnd = nullptr;
    if (g_dc && g_old) SelectObject(g_dc, g_old);
    if (g_bmp) DeleteObject(g_bmp);
    if (g_dc) DeleteDC(g_dc);
    g_bmp = nullptr;
    g_dc = nullptr;
    g_old = nullptr;
    g_bits = nullptr;
    g_parts.clear();
    g_base.clear();
}

bool crumbleStart(const RECT& wr, const uint32_t* px, int w, int h, float scale, int wind, POINT origin) {
    crumbleStop();
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"SnowFlakeCrumble";
        RegisterClassExW(&wc);
        reg = true;
    }
    g_scale = scale;
    g_wind = (float)wind;
    g_ww = w;
    g_wh = h;
    g_ml = (int)(240 * scale);
    g_mt = (int)(120 * scale);
    int mb = (int)(320 * scale);
    g_fw = w + 2 * g_ml;
    g_fh = h + g_mt + mb;
    g_ox = (float)origin.x;
    g_oy = (float)origin.y;
    g_t = 0.f;

    g_hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, L"SnowFlakeCrumble", L"",
                             WS_POPUP, wr.left - g_ml, wr.top - g_mt, g_fw, g_fh, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!g_hwnd) return false;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = g_fw;
    bi.bmiHeader.biHeight = -g_fh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    g_dc = CreateCompatibleDC(nullptr);
    g_bmp = CreateDIBSection(g_dc, &bi, DIB_RGB_COLORS, (void**)&g_bits, nullptr, 0);
    if (!g_bmp || !g_bits) {
        crumbleStop();
        return false;
    }
    g_old = (HBITMAP)SelectObject(g_dc, g_bmp);

    g_base.resize((size_t)w * h);
    for (size_t i = 0; i < g_base.size(); ++i) g_base[i] = 0xFF000000u | (px[i] & 0xFFFFFFu);
    maskCorners((float)std::lround(10 * scale));

    g_cell = std::max(8, (int)std::lround(11 * scale));
    float maxd = std::sqrt((float)w * w + (float)h * h);
    for (int cy = 0; cy * g_cell < h; ++cy)
        for (int cx = 0; cx * g_cell < w; ++cx) {
            Part p{};
            p.cx = cx;
            p.cy = cy;
            p.x = (float)(cx * g_cell + g_cell / 2);
            p.y = (float)(cy * g_cell + g_cell / 2);
            int sx = std::min((int)p.x, w - 1), sy = std::min((int)p.y, h - 1);
            p.col = g_base[(size_t)sy * w + sx];
            float d = std::sqrt((p.x - g_ox) * (p.x - g_ox) + (p.y - g_oy) * (p.y - g_oy));
            p.delay = d / maxd * 0.55f + rnd() * 0.12f;
            p.life = 0.9f + rnd() * 0.7f;
            p.phase = rnd() * 6.2832f;
            p.freq = 1.f + rnd() * 2.f;
            p.r0 = (float)g_cell * 0.5f;
            p.r1 = (1.1f + rnd() * 1.6f) * scale;
            p.fall = (70.f + rnd() * 120.f) * scale;
            g_parts.push_back(p);
        }
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    return crumbleTick(0.f);
}

bool crumbleTick(float dt) {
    if (!g_hwnd) return false;
    g_t += dt;
    const uint32_t snow = 0xF0F7FF;
    int alive = 0;
    for (Part& p : g_parts) {
        if (!p.on) {
            if (g_t < p.delay) {
                ++alive;
                continue;
            }
            p.on = true;
            int x0 = p.cx * g_cell, y0 = p.cy * g_cell;
            for (int y = y0; y < std::min(g_wh, y0 + g_cell); ++y)
                for (int x = x0; x < std::min(g_ww, x0 + g_cell); ++x) g_base[(size_t)y * g_ww + x] = 0;
            float dx = p.x - g_ox, dy = p.y - g_oy, d = std::sqrt(dx * dx + dy * dy) + 0.001f;
            float k = (50.f + rnd() * 150.f) * g_scale;
            p.vx = dx / d * k;
            p.vy = dy / d * k - rnd() * 60.f * g_scale;
            p.x += (float)g_ml;
            p.y += (float)g_mt;
        }
        p.age = g_t - p.delay;
        if (p.age >= p.life) continue;
        ++alive;
        float tvx = g_wind * 2.f * g_scale + std::sin(p.age * p.freq + p.phase) * 45.f * g_scale;
        p.vx += (tvx - p.vx) * std::min(1.f, dt * 1.6f);
        p.vy += (p.fall - p.vy) * std::min(1.f, dt * 1.8f);
        p.x += p.vx * dt;
        p.y += p.vy * dt;
    }

    std::memset(g_bits, 0, (size_t)g_fw * g_fh * 4);
    for (int y = 0; y < g_wh; ++y) std::memcpy(&g_bits[(size_t)(y + g_mt) * g_fw + g_ml], &g_base[(size_t)y * g_ww], (size_t)g_ww * 4);

    for (const Part& p : g_parts) {
        if (!p.on || p.age >= p.life || !(p.col >> 24)) continue;
        float tc = std::min(1.f, p.age / 0.35f), tr = std::min(1.f, p.age / 0.4f);
        float fade = p.age > p.life * 0.55f ? 1.f - (p.age - p.life * 0.55f) / (p.life * 0.45f) : 1.f;
        auto mixc = [&](int sh) {
            float a = (float)((p.col >> sh) & 255), b = (float)((snow >> sh) & 255);
            return (uint32_t)(a + (b - a) * tc);
        };
        uint32_t rgb = (mixc(16) << 16) | (mixc(8) << 8) | mixc(0);
        dot(p.x, p.y, p.r0 + (p.r1 - p.r0) * tr, rgb, std::max(0.f, fade));
    }
    present();
    if (!alive) {
        crumbleStop();
        return false;
    }
    return true;
}
