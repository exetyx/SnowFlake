#include "gui.h"
#include "lang.h"
#include "overlay.h"
#include "render.h"
#include "settings.h"
#include "sim.h"
#include <shellapi.h>
#include <mmsystem.h>
#include <algorithm>
#include <cstring>

namespace {
constexpr UINT WM_TRAY = WM_APP + 1;
constexpr UINT WM_SHOWUI = WM_APP + 2;
enum { T_FRAME = 1, T_POLL = 2 };
enum { M_SETTINGS = 1, M_PAUSE, M_CLEAR, M_EXIT };

Settings g_cfg;
Sim* g_sim = nullptr;
Overlay g_ov;
HWND g_wnd = nullptr;
HINSTANCE g_inst = nullptr;
bool g_paused = false, g_auto = false, g_running = false;
UINT g_taskbarMsg = 0;
int g_pollTick = 0, g_fsHit = 0, g_fsMiss = 0;
RECT g_dirty{0, 0, 0, 0};
LARGE_INTEGER g_freq{}, g_last{};

float sysScale() { return (float)dpiForSystem() / 96.f; }

UINT frameInterval() {
    int fps = std::clamp(g_cfg.fps, 15, 60);
    if ((long long)g_ov.width() * g_ov.height() > 8000000) fps = std::min(fps, 30);
    return (UINT)(1000 / fps);
}

void updateActive() {
    bool want = !g_paused && !g_auto && g_ov.valid();
    if (want == g_running) return;
    g_running = want;
    if (want) {
        g_ov.show(true);
        QueryPerformanceCounter(&g_last);
        SetTimer(g_wnd, T_FRAME, frameInterval(), nullptr);
    } else {
        KillTimer(g_wnd, T_FRAME);
        g_ov.show(false);
    }
}

void syncSurfaces() {
    std::vector<SurfDesc> d;
    collectSurfaces(g_cfg.overWindows, g_cfg.floorDrifts, g_ov.originX(), g_ov.originY(), d);
    g_sim->sync(d);
}

void rebuild() {
    if (g_running) {
        KillTimer(g_wnd, T_FRAME);
        g_running = false;
    }
    g_ov.destroy();
    g_ov.create(g_cfg.overWindows);
    g_dirty = RECT{0, 0, 0, 0};
    g_sim->setScale(sysScale());
    g_sim->resize(g_ov.width(), g_ov.height());
    syncSurfaces();
    updateActive();
}

bool fullscreenBusy() {
    QUERY_USER_NOTIFICATION_STATE st;
    if (SUCCEEDED(SHQueryUserNotificationState(&st)) && (st == QUNS_RUNNING_D3D_FULL_SCREEN || st == QUNS_PRESENTATION_MODE)) return true;
    HWND fg = GetForegroundWindow();
    if (!fg || fg == GetDesktopWindow() || fg == GetShellWindow() || !IsWindowVisible(fg) || IsIconic(fg)) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId()) return false;
    wchar_t cls[64];
    GetClassNameW(fg, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd")) return false;
    if ((GetWindowLongW(fg, GWL_STYLE) & WS_CAPTION) == WS_CAPTION) return false;
    RECT r;
    MONITORINFO mi{sizeof(mi)};
    if (!GetWindowRect(fg, &r) || !GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi)) return false;
    return r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top && r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom;
}

void poll() {
    if (!g_ov.valid() || g_ov.screenChanged()) {
        rebuild();
        return;
    }
    if (g_cfg.autoPause && fullscreenBusy()) {
        g_fsHit = std::min(g_fsHit + 1, 10);
        g_fsMiss = 0;
    } else {
        g_fsMiss = std::min(g_fsMiss + 1, 10);
        g_fsHit = 0;
    }
    if (g_fsHit >= 2) g_auto = true;
    else if (g_fsMiss >= 4) g_auto = false;
    if (!g_paused && !g_auto) {
        syncSurfaces();
        if (g_cfg.overWindows && ++g_pollTick % 16 == 0) g_ov.raise();
    }
    updateActive();
}

void frame() {
    if (!g_running || !g_ov.valid()) return;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    float dt = (float)(now.QuadPart - g_last.QuadPart) / (float)g_freq.QuadPart;
    g_last = now;
    POINT p;
    GetCursorPos(&p);
    g_sim->update(dt, true, (float)(p.x - g_ov.originX()), (float)(p.y - g_ov.originY()));
    const int W = g_ov.width();
    uint32_t* px = g_ov.pixels();
    for (int y = g_dirty.top; y < g_dirty.bottom; ++y) std::memset(px + (size_t)y * W + g_dirty.left, 0, (size_t)(g_dirty.right - g_dirty.left) * 4);
    RECT cur = renderSnow(*g_sim, px, W, g_ov.height(), W);
    RECT u = g_dirty;
    if (cur.right > cur.left) {
        if (u.right <= u.left) u = cur;
        else UnionRect(&u, &g_dirty, &cur);
    }
    g_dirty = cur;
    if (u.right > u.left) g_ov.present(&u);
}

void trayAdd() {
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof(n);
    n.hWnd = g_wnd;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    n.uCallbackMessage = WM_TRAY;
    n.hIcon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    lstrcpynW(n.szTip, L"SnowFlake", ARRAYSIZE(n.szTip));
    Shell_NotifyIconW(NIM_ADD, &n);
}

void trayRemove() {
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof(n);
    n.hWnd = g_wnd;
    n.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &n);
}

void togglePause() {
    g_paused = !g_paused;
    if (!g_paused) poll();
    else updateActive();
}

void onGuiEvent(int ev) {
    switch (ev) {
    case EV_MODE:
        settingsSave(g_cfg);
        rebuild();
        break;
    case EV_CLEAR: g_sim->clearDrifts(); break;
    case EV_PAUSE: togglePause(); break;
    default:
        settingsSave(g_cfg);
        if (g_running) SetTimer(g_wnd, T_FRAME, frameInterval(), nullptr);
        break;
    }
}

void showMenu() {
    HMENU m = CreatePopupMenu();
    int l = g_cfg.lang;
    AppendMenuW(m, MF_STRING, M_SETTINGS, tr(l, S_SETTINGS));
    AppendMenuW(m, MF_STRING, M_PAUSE, (std::wstring(tr(l, g_paused ? S_RESUME : S_PAUSE)) + L"\tCtrl+Alt+S").c_str());
    AppendMenuW(m, MF_STRING, M_CLEAR, tr(l, S_CLEAR));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, M_EXIT, tr(l, S_EXIT));
    SetMenuDefaultItem(m, M_SETTINGS, FALSE);
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(g_wnd);
    int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, 0, g_wnd, nullptr);
    PostMessageW(g_wnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    switch (cmd) {
    case M_SETTINGS: gui::show(); break;
    case M_PAUSE: togglePause(); break;
    case M_CLEAR: g_sim->clearDrifts(); break;
    case M_EXIT: DestroyWindow(g_wnd); break;
    }
}

LRESULT CALLBACK mainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == g_taskbarMsg && g_taskbarMsg) {
        trayAdd();
        return 0;
    }
    switch (m) {
    case WM_TRAY:
        if (LOWORD(l) == WM_LBUTTONUP) gui::show();
        else if (LOWORD(l) == WM_RBUTTONUP) showMenu();
        return 0;
    case WM_SHOWUI: gui::show(); return 0;
    case WM_HOTKEY: togglePause(); return 0;
    case WM_TIMER:
        if (w == T_FRAME) frame();
        else if (w == T_POLL) poll();
        return 0;
    case WM_DISPLAYCHANGE: poll(); return 0;
    case WM_DESTROY:
        KillTimer(h, T_FRAME);
        KillTimer(h, T_POLL);
        UnregisterHotKey(h, 1);
        timeEndPeriod(1);
        settingsSave(g_cfg);
        trayRemove();
        g_ov.destroy();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"SnowFlake.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"SnowFlakeMain", nullptr);
        if (other) PostMessageW(other, WM_SHOWUI, 0, 0);
        return 0;
    }
    g_inst = inst;
    QueryPerformanceFrequency(&g_freq);
    bool existed = settingsLoad(g_cfg);
    g_sim = new Sim(&g_cfg);

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = mainProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"SnowFlakeMain";
    RegisterClassExW(&wc);
    g_wnd = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"SnowFlake", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    if (!g_wnd) return 1;
    g_taskbarMsg = RegisterWindowMessageW(L"TaskbarCreated");

    gui::init(inst, &g_cfg, &g_paused, onGuiEvent);
    timeBeginPeriod(1);
    RegisterHotKey(g_wnd, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'S');
    trayAdd();
    rebuild();
    SetTimer(g_wnd, T_POLL, 120, nullptr);
    if (!existed) {
        settingsSave(g_cfg);
        gui::show();
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CloseHandle(mutex);
    return (int)msg.wParam;
}
