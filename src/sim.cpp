#include "sim.h"

namespace {
constexpr float kLayerFall[3] = {0.55f, 0.8f, 1.15f};
constexpr float kLayerWind[3] = {0.7f, 0.9f, 1.1f};
constexpr size_t kMaxTemps = 2500;
constexpr float kSweepMin = 350.f;
}

float Sim::rnd() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return (float)(rng_ & 0xFFFFFF) / 16777216.f;
}

float Sim::spawnX() {
    float lean = std::clamp(lean_, -4.f * (float)w_, 4.f * (float)w_);
    float a = lean > 0 ? -lean : 0.f;
    float b = lean > 0 ? (float)w_ : (float)w_ - lean;
    return a + rnd() * (b - a);
}

Flake Sim::makeFlake(bool anywhere) {
    Flake f{};
    float u = rnd();
    f.layer = u < 0.45f ? 0 : (u < 0.8f ? 1 : 2);
    f.r = f.layer == 0 ? 1.3f + rnd() * 0.8f : (f.layer == 1 ? 2.3f + rnd() * 1.2f : 3.7f + rnd() * 1.6f);
    f.phase = rnd() * 6.2832f;
    f.freq = 0.6f + rnd() * 1.6f;
    f.speedMul = 0.85f + rnd() * 0.3f;
    if (anywhere) {
        f.x = rnd() * (float)w_;
        f.y = rnd() * (float)h_;
    } else {
        f.x = spawnX();
        f.y = -(6.f + rnd() * 50.f);
    }
    f.vx = wind_ * kLayerWind[f.layer];
    f.vy = fall_ * kLayerFall[f.layer] * f.speedMul;
    return f;
}

Flake Sim::makeTemp(float x, float y, float vx, float vy, int layer) {
    Flake f = makeFlake(true);
    f.layer = (unsigned char)layer;
    f.r = layer == 1 ? 2.3f + rnd() * 1.2f : 3.7f + rnd() * 1.6f;
    f.x = x;
    f.y = y;
    f.vx = vx;
    f.vy = vy;
    return f;
}

void Sim::refreshParams() {
    b_ = cfg_->blizzard / 100.f;
    float gust = (std::sin(t_ * 0.37f) + 0.6f * std::sin(t_ * 0.91f + 1.3f) + 0.4f * std::sin(t_ * 2.3f + 0.4f)) * 0.5f;
    float baseWind = cfg_->wind * 3.f * scale_;
    wind_ = baseWind * (1.f + b_ * (0.9f * gust + 0.6f)) + b_ * 180.f * gust * scale_;
    fall_ = (40.f + cfg_->speed * 2.4f) * scale_ * (1.f + 0.5f * b_);
    lean_ = baseWind * (1.f + 0.6f * b_) / std::max(fall_, 1.f) * (float)h_;
    maxH_ = cfg_->driftHeight > 0 ? (2.f + cfg_->driftHeight * 0.55f) * scale_ : 0.f;
    radius_ = cfg_->sweepRadius * scale_;
    sway_ = cfg_->sway / 50.f;
    accum_ = 3.f * std::pow(cfg_->accum / 100.f, 1.4f);
    melt_ = cfg_->melt / 100.f * 0.5f * scale_;
    if (maxH_ != lastMaxH_) {
        lastMaxH_ = maxH_;
        for (Surface& s : surfaces) s.live = true;
    }
}

int Sim::targetCount() const {
    float areaL = (float)w_ * (float)h_ / (scale_ * scale_);
    return std::clamp((int)(cfg_->density * 12.f * areaL / 2073600.f), 0, 9000);
}

void Sim::adjustCount(bool all) {
    int target = targetCount();
    int cur = (int)flakes.size();
    if (cur < target) {
        int add = all ? target - cur : std::min(target - cur, 80);
        for (int i = 0; i < add; ++i) flakes.push_back(makeFlake(true));
    } else if (cur > target) {
        flakes.resize((size_t)target);
    }
}

void Sim::resize(int w, int h) {
    if (w == w_ && h == h_) return;
    w_ = w;
    h_ = h;
    surfaces.clear();
    temps.clear();
    flakes.clear();
    if (w_ <= 0 || h_ <= 0) return;
    refreshParams();
    adjustCount(true);
}

void Sim::clearDrifts() {
    for (auto& s : surfaces) {
        std::fill(s.h.begin(), s.h.end(), 0.f);
        s.live = false;
    }
}

bool Sim::covered(const Surface& s, float x, float y) {
    for (const RECT& r : s.above)
        if (x >= (float)r.left && x < (float)r.right && y >= (float)r.top && y < (float)r.bottom) return true;
    return false;
}

void Sim::deposit(Surface& s, float x, float amt) {
    int n = (int)s.h.size();
    if (n == 0 || accum_ <= 0.f) return;
    static const float kern[5] = {0.1f, 0.22f, 0.36f, 0.22f, 0.1f};
    int c = std::clamp((int)((x - s.x0) / kColW), 0, n - 1);
    for (int j = -2; j <= 2; ++j) {
        int i = c + j;
        if (i < 0 || i >= n) continue;
        float room = std::max(0.15f, 1.f - 0.75f * s.h[i] / maxH_);
        s.h[i] = std::min(maxH_, s.h[i] + amt * accum_ * kern[j + 2] * room * (0.6f + 0.8f * rnd()));
    }
    s.live = true;
}

bool Sim::land(const Flake& f, float oldY) {
    for (Surface& s : surfaces) {
        if (f.x < s.x0 || f.x >= s.x1 || oldY >= s.y) continue;
        float top = s.y - heightAt(s, f.x);
        if (f.y < top) continue;
        if (covered(s, f.x, top)) continue;
        deposit(s, f.x, f.layer == 2 ? 1.7f : 1.f);
        return true;
    }
    return false;
}

bool Sim::step(Flake& f, bool temp, float dt, float k) {
    float turb = std::sin(t_ * f.freq + f.phase + f.y * 0.006f);
    float tx = (wind_ + turb * (14.f + 70.f * b_) * sway_ * scale_) * kLayerWind[f.layer];
    float ty = fall_ * kLayerFall[f.layer] * f.speedMul + (b_ > 0.f ? b_ * std::cos(t_ * 1.3f + f.phase) * 40.f * scale_ : 0.f);
    f.vx += (tx - f.vx) * k;
    f.vy += (ty - f.vy) * k;

    if (sweep_) {
        float dx = f.x - cx_, dy = f.y - cy_;
        float d2 = dx * dx + dy * dy;
        if (d2 < radius_ * radius_) {
            float d = std::sqrt(d2) + 0.001f;
            float w = 1.f - d / radius_;
            float imp = w * w * std::min(1.f, dt * 30.f);
            f.vx += (cvx_ * 0.55f + dx / d * sp_ * 0.3f) * imp;
            f.vy += (cvy_ * 0.55f + dy / d * sp_ * 0.3f) * imp;
        }
    }

    float lim = 1800.f * scale_;
    f.vx = std::clamp(f.vx, -lim, lim);
    f.vy = std::clamp(f.vy, -lim, lim);

    float oy = f.y;
    f.x += f.vx * dt;
    f.y += f.vy * dt;

    bool gone = false;
    if (f.layer > 0 && maxH_ > 0.f && land(f, oy)) gone = true;
    if (!gone && (f.y > (float)h_ + 12.f || f.x < -(float)w_ * 0.5f - 200.f || f.x > (float)w_ * 1.5f + 200.f)) gone = true;
    if (!gone) return true;
    if (temp) return false;
    f.x = spawnX();
    f.y = -(6.f + rnd() * 50.f);
    return true;
}

void Sim::updateCursor(float dt, bool valid, float cx, float cy) {
    if (valid) {
        if (haveCur_) {
            cvx_ += ((cx - cx_) / dt - cvx_) * 0.5f;
            cvy_ += ((cy - cy_) / dt - cvy_) * 0.5f;
        } else {
            cvx_ = cvy_ = 0.f;
        }
        cx_ = cx;
        cy_ = cy;
        haveCur_ = true;
    } else {
        haveCur_ = false;
        cvx_ = cvy_ = 0.f;
    }
    sp_ = std::sqrt(cvx_ * cvx_ + cvy_ * cvy_);
    sweep_ = haveCur_ && radius_ > 0.5f && sp_ > kSweepMin * scale_;
}

void Sim::sweepDrifts(float dt) {
    if (!sweep_ || maxH_ <= 0.f) return;
    float cap = 3000.f * scale_;
    for (Surface& s : surfaces) {
        int n = (int)s.h.size();
        int i0 = std::max(0, (int)((cx_ - radius_ - s.x0) / kColW));
        int i1 = std::min(n - 1, (int)((cx_ + radius_ - s.x0) / kColW));
        for (int i = i0; i <= i1; ++i) {
            if (s.h[i] < 0.3f) continue;
            float xc = s.x0 + ((float)i + 0.5f) * kColW;
            float dx = xc - cx_, dy = s.y - s.h[i] * 0.5f - cy_;
            float d2 = dx * dx + dy * dy;
            if (d2 >= radius_ * radius_) continue;
            float w = 1.f - std::sqrt(d2) / radius_;
            float rem = std::min(s.h[i], w * std::min(sp_, cap) * dt * 0.18f);
            s.h[i] -= rem;
            s.live = true;
            carry_ += rem;
            while (carry_ >= 1.6f) {
                carry_ -= 1.6f;
                if (temps.size() >= kMaxTemps) {
                    carry_ = 0.f;
                    break;
                }
                float vx = cvx_ * 0.4f + (rnd() - 0.5f) * 80.f * scale_;
                float vy = cvy_ * 0.4f - (30.f + rnd() * 90.f) * scale_;
                temps.push_back(makeTemp(xc, s.y - s.h[i] - rnd() * 3.f, vx, vy, rnd() < 0.5f ? 1 : 2));
            }
        }
    }
}

void Sim::relax(Surface& s, float dt) {
    const float slope = 1.5f * scale_;
    const float rate = std::min(1.f, dt * 12.f) * 0.5f;
    const int n = (int)s.h.size();
    if (n == 0 || !s.live) return;
    float sum = 0.f;
    for (float& v : s.h) {
        v = std::min(v, maxH_);
        sum += v;
    }
    if (sum <= 0.f) {
        s.live = false;
        return;
    }
    float moved = 0.f;
    auto pass = [&](int i) {
        float d = s.h[i] - s.h[i + 1];
        if (d > slope) {
            float m = (d - slope) * rate;
            s.h[i] -= m;
            s.h[i + 1] += m;
            moved += m;
        } else if (d < -slope) {
            float m = (-d - slope) * rate;
            s.h[i] += m;
            s.h[i + 1] -= m;
            moved += m;
        }
    };
    flip_ = !flip_;
    if (flip_)
        for (int i = 0; i < n - 1; ++i) pass(i);
    else
        for (int i = n - 2; i >= 0; --i) pass(i);
    if (s.h[0] > slope) {
        moved += (s.h[0] - slope) * rate;
        s.h[0] -= (s.h[0] - slope) * rate;
    }
    if (s.h[n - 1] > slope) {
        moved += (s.h[n - 1] - slope) * rate;
        s.h[n - 1] -= (s.h[n - 1] - slope) * rate;
    }
    if (melt_ > 0.f) {
        for (float& v : s.h)
            if (v > 0.f) v = std::max(0.f, v - melt_ * dt * (0.5f + v * 0.05f));
    } else if (moved < 1e-3f) {
        s.live = false;
    }
}

void Sim::update(float dt, bool curValid, float cx, float cy) {
    if (w_ <= 0 || h_ <= 0) return;
    dt = std::clamp(dt, 0.0005f, 0.05f);
    t_ += dt;
    refreshParams();
    updateCursor(dt, curValid, cx, cy);
    adjustCount(false);

    float k = std::min(1.f, dt * 2.2f);
    for (Flake& f : flakes) step(f, false, dt, k);
    for (size_t i = 0; i < temps.size();) {
        if (step(temps[i], true, dt, k)) {
            ++i;
        } else {
            temps[i] = temps.back();
            temps.pop_back();
        }
    }
    sweepDrifts(dt);
    for (Surface& s : surfaces) relax(s, dt);
}

void Sim::spill(const Surface& s) {
    float total = 0.f;
    for (float v : s.h)
        if (v > 0.8f) total += v / 2.5f;
    if (total <= 0.f) return;
    float p = std::min(1.f, 700.f / total);
    for (size_t i = 0; i < s.h.size(); ++i) {
        float v = s.h[i];
        if (v <= 0.8f) continue;
        int n = (int)(v / 2.5f * p + rnd());
        for (int j = 0; j < n; ++j) {
            if (temps.size() >= kMaxTemps) return;
            float x = s.x0 + ((float)i + rnd()) * kColW;
            float y = s.y - rnd() * v;
            temps.push_back(makeTemp(x, y, (rnd() - 0.5f) * 50.f * scale_, (20.f + rnd() * 60.f) * scale_, rnd() < 0.5f ? 1 : 2));
        }
    }
}

void Sim::sync(const std::vector<SurfDesc>& d) {
    std::vector<Surface> next;
    next.reserve(d.size());
    std::vector<char> used(surfaces.size(), 0);
    for (const SurfDesc& e : d) {
        int found = -1;
        for (size_t i = 0; i < surfaces.size(); ++i)
            if (surfaces[i].id == e.id) {
                found = (int)i;
                break;
            }
        if (found >= 0) {
            used[found] = 1;
            Surface& o = surfaces[found];
            if (o.x0 == e.x0 && o.x1 == e.x1 && o.y == e.y) {
                o.above = e.above;
                next.push_back(std::move(o));
                continue;
            }
            spill(o);
        }
        Surface ns;
        ns.id = e.id;
        ns.x0 = e.x0;
        ns.x1 = e.x1;
        ns.y = e.y;
        ns.above = e.above;
        ns.h.assign((size_t)std::max(1.f, std::ceil((e.x1 - e.x0) / kColW)), 0.f);
        next.push_back(std::move(ns));
    }
    for (size_t i = 0; i < surfaces.size(); ++i)
        if (!used[i]) spill(surfaces[i]);
    surfaces.swap(next);
}
