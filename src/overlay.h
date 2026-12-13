#pragma once
#include "sim.h"

class Overlay {
public:
    bool create(bool overWindows);
    void destroy();
    bool valid() const { return hwnd_ && IsWindow(hwnd_); }
    void show(bool on);
    void present(const RECT* dirty = nullptr);
    void raise();
    uint32_t* pixels() const { return bits_; }
    int width() const { return w_; }
    int height() const { return h_; }
    int originX() const { return x_; }
    int originY() const { return y_; }
    bool screenChanged() const;

private:
    void embed();
    HWND hwnd_ = nullptr;
    HDC dc_ = nullptr;
    HBITMAP bmp_ = nullptr, old_ = nullptr;
    uint32_t* bits_ = nullptr;
    int x_ = 0, y_ = 0, w_ = 0, h_ = 0;
    bool top_ = false;
};

void collectSurfaces(bool windows, bool floors, int ox, int oy, std::vector<SurfDesc>& out);
