// 设置页（从 ui_pages.cpp 拆出）
#pragma once
#include "app.h"

void SettingsPaint(HDC dc);
int  SettingsHit(POINT pt);
bool SettingsClick(int id);
bool SettingsFocusRect(int id, RECT& r);
