#pragma once
#include <windows.h>
#include <cstdint>

bool crumbleStart(const RECT& wr, const uint32_t* px, int w, int h, float scale, int wind, POINT origin);
bool crumbleTick(float dt);
void crumbleStop();
bool crumbleActive();
