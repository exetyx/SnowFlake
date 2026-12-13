#include "settings.h"
#include <algorithm>
#include <cstdlib>

namespace {
const wchar_t* kSec = L"SnowFlake";
const wchar_t* kRun = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

std::wstring dirPath() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
    return (n && n < MAX_PATH ? std::wstring(buf) : std::wstring(L".")) + L"\\SnowFlake";
}

std::wstring filePath() { return dirPath() + L"\\config.ini"; }

int rd(const std::wstring& f, const wchar_t* key, int def, int lo, int hi) {
    wchar_t buf[32];
    GetPrivateProfileStringW(kSec, key, L"", buf, 32, f.c_str());
    if (!buf[0]) return def;
    return std::clamp((int)wcstol(buf, nullptr, 10), lo, hi);
}

void wr(const std::wstring& f, const wchar_t* key, int v) {
    WritePrivateProfileStringW(kSec, key, std::to_wstring(v).c_str(), f.c_str());
}
}

int systemLang() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN ? 0 : 1; }

bool settingsLoad(Settings& s) {
    std::wstring f = filePath();
    bool existed = GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES;
    int defLang = systemLang();
    Settings d;
    s.density = rd(f, L"Density", d.density, 0, 100);
    s.speed = rd(f, L"Speed", d.speed, 0, 100);
    s.size = rd(f, L"Size", d.size, 0, 100);
    s.wind = rd(f, L"Wind", d.wind, -100, 100);
    s.blizzard = rd(f, L"Blizzard", d.blizzard, 0, 100);
    s.driftHeight = rd(f, L"DriftHeight", d.driftHeight, 0, 100);
    s.sweepRadius = rd(f, L"SweepRadius", d.sweepRadius, 0, 300);
    s.sway = rd(f, L"Sway", d.sway, 0, 100);
    s.opacity = rd(f, L"Opacity", d.opacity, 20, 100);
    s.accum = rd(f, L"Accumulation", d.accum, 0, 100);
    s.melt = rd(f, L"Melting", d.melt, 0, 100);
    s.fps = rd(f, L"Fps", d.fps, 15, 60);
    s.floorDrifts = rd(f, L"FloorDrifts", d.floorDrifts, 0, 1) != 0;
    s.overWindows = rd(f, L"OverWindows", d.overWindows, 0, 1) != 0;
    s.autoPause = rd(f, L"AutoPause", d.autoPause, 0, 1) != 0;
    s.langAuto = rd(f, L"LanguageAuto", 1, 0, 1) != 0;
    s.lang = s.langAuto ? defLang : rd(f, L"Language", defLang, 0, 1);
    return existed;
}

void settingsSave(const Settings& s) {
    CreateDirectoryW(dirPath().c_str(), nullptr);
    std::wstring f = filePath();
    wr(f, L"Density", s.density);
    wr(f, L"Speed", s.speed);
    wr(f, L"Size", s.size);
    wr(f, L"Wind", s.wind);
    wr(f, L"Blizzard", s.blizzard);
    wr(f, L"DriftHeight", s.driftHeight);
    wr(f, L"SweepRadius", s.sweepRadius);
    wr(f, L"Sway", s.sway);
    wr(f, L"Opacity", s.opacity);
    wr(f, L"Accumulation", s.accum);
    wr(f, L"Melting", s.melt);
    wr(f, L"Fps", s.fps);
    wr(f, L"FloorDrifts", s.floorDrifts);
    wr(f, L"OverWindows", s.overWindows);
    wr(f, L"AutoPause", s.autoPause);
    wr(f, L"Language", s.lang);
    wr(f, L"LanguageAuto", s.langAuto);
}

bool autostartGet() {
    wchar_t buf[2 * MAX_PATH];
    DWORD n = sizeof(buf);
    return RegGetValueW(HKEY_CURRENT_USER, kRun, L"SnowFlake", RRF_RT_REG_SZ, nullptr, buf, &n) == ERROR_SUCCESS;
}

void autostartSet(bool on) {
    if (on) {
        wchar_t p[MAX_PATH];
        GetModuleFileNameW(nullptr, p, MAX_PATH);
        std::wstring v = L"\"" + std::wstring(p) + L"\"";
        RegSetKeyValueW(HKEY_CURRENT_USER, kRun, L"SnowFlake", REG_SZ, v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
    } else {
        HKEY k;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRun, 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
            RegDeleteValueW(k, L"SnowFlake");
            RegCloseKey(k);
        }
    }
}

static UINT screenDpi() {
    HDC dc = GetDC(nullptr);
    int v = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    return v > 0 ? (UINT)v : 96;
}

UINT dpiForWindow(HWND h) {
    using Fn = UINT(WINAPI*)(HWND);
    static Fn fn = (Fn)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (fn && h) {
        UINT d = fn(h);
        if (d) return d;
    }
    return screenDpi();
}

UINT dpiForSystem() {
    using Fn = UINT(WINAPI*)();
    static Fn fn = (Fn)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForSystem");
    if (fn) {
        UINT d = fn();
        if (d) return d;
    }
    return screenDpi();
}
