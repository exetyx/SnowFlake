#pragma once
#include <windows.h>
#include <string>

struct Settings {
    int density = 50;
    int speed = 45;
    int size = 50;
    int wind = 12;
    int blizzard = 0;
    int driftHeight = 45;
    int sweepRadius = 120;
    int sway = 50;
    int opacity = 100;
    int accum = 40;
    int melt = 0;
    int fps = 60;
    bool floorDrifts = true;
    bool overWindows = false;
    bool autoPause = true;
    int lang = 0;
    bool langAuto = true;
};

int systemLang();
bool settingsLoad(Settings& s);
void settingsSave(const Settings& s);
bool autostartGet();
void autostartSet(bool on);
UINT dpiForWindow(HWND h);
UINT dpiForSystem();
