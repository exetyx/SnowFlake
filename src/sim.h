#pragma once
#include "settings.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

struct Flake {
    float x, y, vx, vy, r, phase, freq, speedMul;
    unsigned char layer;
};

struct SurfDesc {
    unsigned long long id;
    float x0, x1, y;
    std::vector<RECT> above;
};

struct Surface {
    unsigned long long id = 0;
    float x0 = 0, x1 = 0, y = 0;
    std::vector<float> h;
    std::vector<RECT> above;
    bool live = false;
};

constexpr float kColW = 4.f;

inline float heightAt(const Surface& s, float x) {
    int n = (int)s.h.size();
    if (n == 0) return 0.f;
    float c = (x - s.x0) / kColW - 0.5f;
    int i = (int)std::floor(c);
    float f = c - (float)i;
    int a = std::clamp(i, 0, n - 1), b = std::clamp(i + 1, 0, n - 1);
    return s.h[a] * (1.f - f) + s.h[b] * f;
}

class Sim {
public:
    explicit Sim(const Settings* cfg) : cfg_(cfg) {}
    void setScale(float s) { scale_ = s > 0.1f ? s : 1.f; }
    void resize(int w, int h);
    void update(float dt, bool curValid, float cx, float cy);
    void sync(const std::vector<SurfDesc>& d);
    void clearDrifts();

    int width() const { return w_; }
    int height() const { return h_; }
    float scale() const { return scale_; }
    float time() const { return t_; }
    const Settings& cfg() const { return *cfg_; }

    std::vector<Flake> flakes, temps;
    std::vector<Surface> surfaces;

private:
    float rnd();
    float spawnX();
    Flake makeFlake(bool anywhere);
    Flake makeTemp(float x, float y, float vx, float vy, int layer);
    void refreshParams();
    int targetCount() const;
    void adjustCount(bool all);
    bool step(Flake& f, bool temp, float dt, float k);
    bool land(const Flake& f, float oldY);
    void deposit(Surface& s, float x, float amt);
    void relax(Surface& s, float dt);
    void spill(const Surface& s);
    void updateCursor(float dt, bool valid, float cx, float cy);
    void sweepDrifts(float dt);
    static bool covered(const Surface& s, float x, float y);

    const Settings* cfg_;
    float scale_ = 1.f;
    int w_ = 0, h_ = 0;
    float t_ = 0.f, b_ = 0.f, wind_ = 0.f, fall_ = 100.f, lean_ = 0.f, maxH_ = 0.f, radius_ = 100.f, sway_ = 1.f, accum_ = 0.8f, melt_ = 0.f, lastMaxH_ = -1.f;
    float cx_ = 0, cy_ = 0, cvx_ = 0, cvy_ = 0, sp_ = 0, carry_ = 0;
    bool haveCur_ = false, sweep_ = false, flip_ = false;
    uint32_t rng_ = 2463534242u;
};
