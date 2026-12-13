#include "render.h"

#include <climits>

namespace {
constexpr int kNR = 16, kNL = 3, kNA = 16;
constexpr float kPi = 3.14159265f;
constexpr float kStretch[kNL] = {1.5f, 2.1f, 2.8f};
constexpr int kLayerAlpha[3] = {140, 200, 256};

struct Bounds {
    int l = INT_MAX, t = INT_MAX, r = INT_MIN, b = INT_MIN;
    void add(int x0, int y0, int x1, int y1) {
        l = std::min(l, x0);
        t = std::min(t, y0);
        r = std::max(r, x1);
        b = std::max(b, y1);
    }
};

inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

struct Sprite {
    int w = 0, half = 0;
    std::vector<uint32_t> px;
};

Sprite g_round[kNR];
Sprite g_str[kNR][kNL][kNA];
bool g_ready = false;

Sprite makeSprite(float R, float ratio, float ang) {
    Sprite s;
    float a = R * ratio, b = R * (1.f - 0.1f * (ratio - 1.f));
    s.half = (int)std::ceil(a) + 1;
    s.w = s.half * 2 + 1;
    s.px.assign((size_t)s.w * s.w, 0);
    float ca = std::cos(ang), sa = std::sin(ang);
    for (int y = 0; y < s.w; ++y)
        for (int x = 0; x < s.w; ++x) {
            float dx = (float)(x - s.half), dy = (float)(y - s.half);
            float u = dx * ca + dy * sa, v = -dx * sa + dy * ca;
            float t = std::sqrt(u * u / (a * a) + v * v / (b * b));
            if (t >= 1.f) continue;
            float al = std::min(1.f, std::exp(-6.f * t * t) + 0.3f * (1.f - t) * (1.f - t));
            uint32_t A = (uint32_t)(al * 255.f + 0.5f);
            uint32_t r = 240 * A / 255, g = 247 * A / 255, bl = 255 * A / 255;
            s.px[(size_t)y * s.w + x] = (A << 24) | (r << 16) | (g << 8) | bl;
        }
    return s;
}

void init() {
    for (int k = 0; k < kNR; ++k) {
        float R = 1.4f + 0.85f * (float)k;
        g_round[k] = makeSprite(R, 1.f, 0.f);
        for (int l = 0; l < kNL; ++l)
            for (int a = 0; a < kNA; ++a) g_str[k][l][a] = makeSprite(R, kStretch[l], kPi * (float)a / kNA);
    }
    g_ready = true;
}

inline void over(uint32_t* d, uint32_t s, int m) {
    uint32_t sa = ((s >> 24) * (uint32_t)m) >> 8;
    if (!sa) return;
    uint32_t sr = (((s >> 16) & 255) * (uint32_t)m) >> 8;
    uint32_t sg = (((s >> 8) & 255) * (uint32_t)m) >> 8;
    uint32_t sb = ((s & 255) * (uint32_t)m) >> 8;
    uint32_t D = *d, inv = 256 - sa;
    uint32_t da = std::min(255u, sa + (((D >> 24)) * inv >> 8));
    uint32_t dr = std::min(255u, sr + ((((D >> 16) & 255) * inv) >> 8));
    uint32_t dg = std::min(255u, sg + ((((D >> 8) & 255) * inv) >> 8));
    uint32_t db = std::min(255u, sb + (((D & 255) * inv) >> 8));
    *d = (da << 24) | (dr << 16) | (dg << 8) | db;
}

void splat(uint32_t* px, int W, int H, int stride, const Sprite& sp, float x, float y, int g, Bounds& bd) {
    float dx0 = x - ((float)sp.half + 0.5f), dy0 = y - ((float)sp.half + 0.5f);
    int ix = (int)std::floor(dx0), iy = (int)std::floor(dy0);
    if (ix + sp.w + 1 < 0 || iy + sp.w + 1 < 0 || ix > W || iy > H) return;
    bd.add(std::max(ix, 0), std::max(iy, 0), std::min(ix + sp.w + 1, W), std::min(iy + sp.w + 1, H));
    float fx = dx0 - (float)ix, fy = dy0 - (float)iy;
    int m00 = ((int)((1 - fx) * (1 - fy) * 256) * g) >> 8;
    int m10 = ((int)(fx * (1 - fy) * 256) * g) >> 8;
    int m01 = ((int)((1 - fx) * fy * 256) * g) >> 8;
    int m11 = ((int)(fx * fy * 256) * g) >> 8;
    for (int j = 0; j < sp.w; ++j) {
        int y0 = iy + j, y1 = y0 + 1;
        for (int i = 0; i < sp.w; ++i) {
            uint32_t s = sp.px[(size_t)j * sp.w + i];
            if (!(s >> 24)) continue;
            int x0 = ix + i, x1 = x0 + 1;
            bool ox0 = (unsigned)x0 < (unsigned)W, ox1 = (unsigned)x1 < (unsigned)W;
            if ((unsigned)y0 < (unsigned)H) {
                if (ox0) over(&px[(size_t)y0 * stride + x0], s, m00);
                if (ox1) over(&px[(size_t)y0 * stride + x1], s, m10);
            }
            if ((unsigned)y1 < (unsigned)H) {
                if (ox0) over(&px[(size_t)y1 * stride + x0], s, m01);
                if (ox1) over(&px[(size_t)y1 * stride + x1], s, m11);
            }
        }
    }
}

void drawDrift(const Surface& s, uint32_t* px, int W, int H, int stride, int opa, uint32_t tick, Bounds& bd) {
    float mx = 0.f;
    for (float v : s.h) mx = std::max(mx, v);
    if (mx < 0.3f) return;
    int xs = std::max(0, (int)std::ceil(s.x0)), xe = std::min(W, (int)std::floor(s.x1));
    int bot = (int)std::floor(s.y);
    int minFt = bot;
    for (int x = xs; x < xe; ++x) {
        float ht = heightAt(s, (float)x + 0.5f);
        if (ht < 0.15f) continue;
        float nz = (float)(hash32((uint32_t)x * 7919u) & 255u) / 255.f;
        float top = std::min(s.y - ht - (nz - 0.5f) * std::min(0.9f, ht * 0.3f), s.y - 0.2f);
        int ft = (int)std::floor(top);
        minFt = std::min(minFt, ft);
        int segA[8], segB[8], n = 1;
        segA[0] = ft;
        segB[0] = bot;
        for (const RECT& r : s.above) {
            if (x < r.left || x >= r.right) continue;
            int nA[8], nB[8], m = 0;
            for (int i = 0; i < n; ++i) {
                int a = segA[i], b = segB[i];
                if (r.bottom <= a || r.top >= b) {
                    if (m < 8) { nA[m] = a; nB[m] = b; ++m; }
                    continue;
                }
                if (r.top > a && m < 8) { nA[m] = a; nB[m] = r.top; ++m; }
                if (r.bottom < b && m < 8) { nA[m] = r.bottom; nB[m] = b; ++m; }
            }
            for (int i = 0; i < m; ++i) { segA[i] = nA[i]; segB[i] = nB[i]; }
            n = m;
            if (!n) break;
        }
        for (int i = 0; i < n; ++i) {
            int ya = std::max(segA[i], 0), yb = std::min(segB[i], H);
            for (int y = ya; y < yb; ++y) {
                float cov = y == ft ? 1.f - (top - (float)ft) : 1.f;
                float dep = (float)y + 0.5f - top;
                float t = std::clamp(dep / 9.f, 0.f, 1.f), t2 = std::clamp((dep - 9.f) / 25.f, 0.f, 1.f);
                float rr = 255.f - 41.f * t - 18.f * t2, gg = 255.f - 29.f * t - 16.f * t2, bb = 255.f - 11.f * t - 8.f * t2;
                if (dep < 4.f && (hash32((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ tick * 83492791u) & 1023u) < 3u) rr = gg = bb = 255.f;
                uint32_t A = (uint32_t)(245.f * cov) * (uint32_t)opa >> 8;
                uint32_t r = (uint32_t)rr * A / 255, g = (uint32_t)gg * A / 255, b = (uint32_t)bb * A / 255;
                over(&px[(size_t)y * stride + x], (A << 24) | (r << 16) | (g << 8) | b, 256);
            }
        }
    }
    if (xe > xs) bd.add(xs, std::max(minFt, 0), xe, std::min(bot, H));
}
}

RECT renderSnow(const Sim& sim, uint32_t* px, int W, int H, int stride) {
    if (!g_ready) init();
    const float sc = sim.scale();
    const float mult = 0.5f + sim.cfg().size / 100.f * 1.5f;

    Bounds bd;
    const int opa = std::clamp(sim.cfg().opacity, 0, 100) * 256 / 100;
    const uint32_t tick = (uint32_t)(sim.time() * 5.f);
    for (const Surface& s : sim.surfaces) drawDrift(s, px, W, H, stride, opa, tick, bd);

    auto drawSet = [&](const std::vector<Flake>& v) {
        for (const Flake& f : v) {
            float R = f.r * mult * sc;
            int k = std::clamp((int)std::lround((R - 1.4f) / 0.85f), 0, kNR - 1);
            float av = std::fabs(f.vx);
            int lvl = av > 520.f * sc ? 3 : (av > 300.f * sc ? 2 : (av > 150.f * sc ? 1 : 0));
            const Sprite* sp = &g_round[k];
            if (lvl) {
                float ang = std::atan2(f.vy, f.vx);
                if (ang < 0.f) ang += kPi;
                if (ang >= kPi) ang -= kPi;
                int ai = (int)(ang / kPi * kNA + 0.5f) % kNA;
                sp = &g_str[k][lvl - 1][ai];
            }
            splat(px, W, H, stride, *sp, f.x, f.y, kLayerAlpha[f.layer] * opa >> 8, bd);
        }
    };
    drawSet(sim.flakes);
    drawSet(sim.temps);
    if (bd.r <= bd.l || bd.b <= bd.t) return RECT{0, 0, 0, 0};
    return RECT{bd.l, bd.t, bd.r, bd.b};
}
