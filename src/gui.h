#pragma once
#include "settings.h"

enum GuiEvent { EV_CHANGED, EV_MODE, EV_CLEAR, EV_PAUSE, EV_LANG };

namespace gui {
bool init(HINSTANCE inst, Settings* cfg, const bool* paused, void (*onEvent)(int));
void show();
void hide();
void closeAnimated();
bool visible();
HWND handle();
}
