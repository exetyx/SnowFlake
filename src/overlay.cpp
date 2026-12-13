#include "overlay.h"
#include <dwmapi.h>

#ifndef DWMWA_CLOAKED
#define DWMWA_CLOAKED 14
#endif
#ifndef DWMWA_EXTENDED_FRAME_BOUNDS
#define DWMWA_EXTENDED_FRAME_BOUNDS 9
#endif

namespace {
const wchar_t* kCls = L"SnowFlakeLayer";

LRESULT CALLBACK ovProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcW(h, m, w, l);
}

struct FindCtx {
    HWND worker = nullptr;
};

BOOL CALLBACK findWorker(HWND h, LPARAM lp) {
    if (FindWindowExW(h, nullptr, L"SHELLDLL_DefView", nullptr)) {
        static_cast<FindCtx*>((void*)lp)->worker = FindWindowExW(nullptr, h, L"WorkerW", nullptr);
        return FALSE;
    }
    return TRUE;
}

HWND findDesktopParent(HWND* insertAfter) {
    HWND prog = FindWindowW(L"Progman", nullptr);
    if (!prog) return nullptr;
    DWORD_PTR res = 0;
    SendMessageTimeoutW(prog, 0x052C, 0xD, 1, SMTO_NORMAL, 1000, &res);
    FindCtx ctx;
    EnumWindows(findWorker, (LPARAM)&ctx);
    if (ctx.worker) {
        *insertAfter = HWND_TOP;
        return ctx.worker;
    }
    HWND dv = FindWindowExW(prog, nullptr, L"SHELLDLL_DefView", nullptr);
    if (dv) {
        *insertAfter = dv;
        return prog;
    }
    return nullptr;
}

struct Win {
    HWND h;
    RECT r;
    bool eligible;
};

struct EnumCtx {
    std::vector<Win> wins;
    DWORD pid;
};

BOOL CALLBACK enumProc(HWND h, LPARAM lp) {
    auto* c = static_cast<EnumCtx*>((void*)lp);
    if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == c->pid) return TRUE;
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    if ((ex & WS_EX_LAYERED) && (ex & WS_EX_TRANSPARENT)) return TRUE;
    DWORD cloaked = 0;
    DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked) return TRUE;
    wchar_t cls[64];
    GetClassNameW(h, cls, 64);
    static const wchar_t* skip[] = {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"Windows.UI.Core.CoreWindow"};
    for (const wchar_t* s : skip)
        if (!wcscmp(cls, s)) return TRUE;
    if ((ex & WS_EX_TOOLWINDOW) && !GetWindowTextLengthW(h)) return TRUE;
    RECT r;
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r)))) GetWindowRect(h, &r);
    if (r.right - r.left < 60 || r.bottom - r.top < 30) return TRUE;
    bool elig = !IsZoomed(h) && r.right - r.left >= 80;
    if (elig) {
        HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{sizeof(mi)};
        if (GetMonitorInfoW(mon, &mi) && r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top &&
            r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom)
            elig = false;
    }
    c->wins.push_back({h, r, elig});
    return TRUE;
}

BOOL CALLBACK monProc(HMONITOR m, HDC, LPRECT, LPARAM lp) {
    MONITORINFO mi{sizeof(mi)};
    if (GetMonitorInfoW(m, &mi)) static_cast<std::vector<MONITORINFO>*>((void*)lp)->push_back(mi);
    return TRUE;
}

void addAbove(std::vector<RECT>& v, const RECT& r, float x0, float x1, float y) {
    if ((float)r.right > x0 && (float)r.left < x1 && (float)r.bottom > y - 120.f && (float)r.top < y) v.push_back(r);
}
}

bool Overlay::create(bool overWindows) {
    destroy();
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = ovProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kCls;
        RegisterClassExW(&wc);
        reg = true;
    }
    x_ = GetSystemMetrics(SM_XVIRTUALSCREEN);
    y_ = GetSystemMetrics(SM_YVIRTUALSCREEN);
    w_ = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    h_ = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    top_ = overWindows;
    DWORD ex = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | (overWindows ? WS_EX_TOPMOST : 0);
    hwnd_ = CreateWindowExW(ex, kCls, L"SnowFlake Layer", WS_POPUP, x_, y_, w_, h_, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hwnd_) return false;

    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w_;
    bi.bmiHeader.biHeight = -h_;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    dc_ = CreateCompatibleDC(nullptr);
    bmp_ = CreateDIBSection(dc_, &bi, DIB_RGB_COLORS, (void**)&bits_, nullptr, 0);
    if (!bmp_ || !bits_) {
        destroy();
        return false;
    }
    old_ = (HBITMAP)SelectObject(dc_, bmp_);
    if (!overWindows) embed();
    return true;
}

void Overlay::embed() {
    HWND after = nullptr;
    HWND parent = findDesktopParent(&after);
    bool ok = false;
    if (parent) {
        LONG_PTR st = GetWindowLongPtrW(hwnd_, GWL_STYLE);
        SetWindowLongPtrW(hwnd_, GWL_STYLE, (st & ~(LONG_PTR)WS_POPUP) | WS_CHILD);
        if (SetParent(hwnd_, parent)) {
            POINT p{x_, y_};
            ScreenToClient(parent, &p);
            SetWindowPos(hwnd_, after, p.x, p.y, w_, h_, SWP_NOACTIVATE);
            ok = true;
        } else {
            SetWindowLongPtrW(hwnd_, GWL_STYLE, st);
        }
    }
    if (!ok) SetWindowPos(hwnd_, HWND_BOTTOM, x_, y_, w_, h_, SWP_NOACTIVATE);
}

void Overlay::destroy() {
    if (hwnd_) DestroyWindow(hwnd_);
    hwnd_ = nullptr;
    if (dc_ && old_) SelectObject(dc_, old_);
    if (bmp_) DeleteObject(bmp_);
    if (dc_) DeleteDC(dc_);
    bmp_ = nullptr;
    dc_ = nullptr;
    old_ = nullptr;
    bits_ = nullptr;
}

void Overlay::show(bool on) {
    if (!hwnd_) return;
    if (on) {
        present();
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    } else {
        ShowWindow(hwnd_, SW_HIDE);
    }
}

void Overlay::present(const RECT* dirty) {
    if (!hwnd_ || !dc_) return;
    SIZE sz{w_, h_};
    POINT src{0, 0};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UPDATELAYEREDWINDOWINFO ui{};
    ui.cbSize = sizeof(ui);
    ui.psize = &sz;
    ui.hdcSrc = dc_;
    ui.pptSrc = &src;
    ui.pblend = &bf;
    ui.dwFlags = ULW_ALPHA;
    ui.prcDirty = dirty;
    UpdateLayeredWindowIndirect(hwnd_, &ui);
}

void Overlay::raise() {
    if (hwnd_ && top_) SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

bool Overlay::screenChanged() const {
    return x_ != GetSystemMetrics(SM_XVIRTUALSCREEN) || y_ != GetSystemMetrics(SM_YVIRTUALSCREEN) ||
           w_ != GetSystemMetrics(SM_CXVIRTUALSCREEN) || h_ != GetSystemMetrics(SM_CYVIRTUALSCREEN);
}

void collectSurfaces(bool windows, bool floors, int ox, int oy, std::vector<SurfDesc>& out) {
    out.clear();
    std::vector<MONITORINFO> mons;
    EnumDisplayMonitors(nullptr, nullptr, monProc, (LPARAM)&mons);

    std::vector<RECT> rects;
    EnumCtx ctx;
    ctx.pid = GetCurrentProcessId();
    if (windows) {
        EnumWindows(enumProc, (LPARAM)&ctx);
        for (const Win& w : ctx.wins) {
            RECT r = w.r;
            OffsetRect(&r, -ox, -oy);
            rects.push_back(r);
        }
    }

    for (size_t i = 0; i < ctx.wins.size(); ++i) {
        if (!ctx.wins[i].eligible) continue;
        const RECT& r = rects[i];
        if (r.top < 10) continue;
        SurfDesc d;
        d.id = (unsigned long long)(uintptr_t)ctx.wins[i].h;
        d.x0 = (float)r.left;
        d.x1 = (float)r.right;
        d.y = (float)r.top;
        for (size_t j = 0; j < i; ++j) addAbove(d.above, rects[j], d.x0, d.x1, d.y);
        out.push_back(std::move(d));
    }

    for (size_t m = 0; m < mons.size() && floors; ++m) {
        SurfDesc d;
        d.id = (1ull << 62) | m;
        d.x0 = (float)(mons[m].rcMonitor.left - ox);
        d.x1 = (float)(mons[m].rcMonitor.right - ox);
        d.y = (float)(mons[m].rcWork.bottom - oy);
        for (const RECT& r : rects) addAbove(d.above, r, d.x0, d.x1, d.y);
        out.push_back(std::move(d));
    }
}
