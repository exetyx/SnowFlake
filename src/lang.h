#pragma once

enum Str {
    S_NONE, S_SETTINGS, S_PAUSE, S_RESUME, S_CLEAR, S_EXIT,
    S_DENSITY, S_SPEED, S_SIZE, S_WIND, S_BLIZZARD, S_DRIFT, S_SWEEP,
    S_OVERWIN, S_OVERWIN_HINT, S_AUTOPAUSE, S_AUTOSTART,
    S_SWAY, S_OPACITY, S_ACCUM, S_MELT, S_FPS, S_FLOOR, S_RESET, S_OFF, S_SEC_GEN, S_SEC_SNOW, S_SEC_DRIFT, S_COUNT
};

inline const wchar_t* tr(int lang, Str id) {
    static const wchar_t* const t[2][S_COUNT] = {
        {L"", L"Настройки", L"Пауза", L"Продолжить", L"Очистить сугробы", L"Выход",
         L"Плотность", L"Скорость падения", L"Размер", L"Ветер", L"Метель", L"Высота сугробов", L"Радиус сметания",
         L"На открытые окна", L"Выкл — снег только на рабочем столе", L"Пауза в полноэкранных приложениях", L"Запускать с Windows",
         L"Покачивание", L"Яркость снега", L"Накопление", L"Таяние", L"Частота кадров", L"Сугробы внизу экрана", L"Сброс", L"Выкл", L"Общее", L"Снегопад", L"Сугробы"},
        {L"", L"Settings", L"Pause", L"Resume", L"Clear drifts", L"Exit",
         L"Density", L"Fall speed", L"Size", L"Wind", L"Blizzard", L"Drift height", L"Sweep radius",
         L"Over open windows", L"Off — snow on the desktop only", L"Pause in fullscreen apps", L"Start with Windows",
         L"Sway", L"Snow opacity", L"Accumulation", L"Melting", L"Frame rate", L"Drifts at screen bottom", L"Reset", L"Off", L"General", L"Snowfall", L"Drifts"}};
    return t[lang ? 1 : 0][id];
}
