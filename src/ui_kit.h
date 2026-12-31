// 页面通用小件：配色常量、页头链接、按钮、多行文本（ui_pages / ui_settings / ui_modals 共用）
#pragma once
#include "app.h"

// 与 ui_main.cpp 一致的 Win11 风格配色（按设计稿采样）
extern const COLORREF C_BLUE;   // 主蓝（链接 #3C74F7）
extern const COLORREF C_TEXT;   // 主文字 #121C3A
extern const COLORREF C_TEXT2;  // 次文字 #5C668C
extern const COLORREF C_LINE;   // 卡片头部分隔线（同概览）
extern const COLORREF C_MUTED;  // 弱化占位文字

int  LinkWidth(const wchar_t* text, bool arrow);
RECT HeaderLinkRect(int right, int cardTop, const wchar_t* text, bool arrow);
void PaintHeaderLink(HDC dc, RECT r, const wchar_t* text, bool hover, bool arrow);
void DcTextMulti(HDC dc, const wchar_t* s, RECT r, int px, COLORREF c);
void DrawButton(HDC dc, RECT r, const wchar_t* text, int style, bool hover);
double MemMB();
void CardHeader(HDC dc, RECT card, int iconKind, int navPage, const wchar_t* title, RECT* outTitle = NULL);
RECT UIPageFrame(const RECT& ct);   // ui_pages.cpp 的 PageFrame 包装（供 ui_settings 使用）
