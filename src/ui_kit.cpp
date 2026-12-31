// 页面通用小件实现（从 ui_pages.cpp 拆出，多个页面文件共用）
#include "app.h"
#include "ui_kit.h"
#include <psapi.h>
#include <stdio.h>

const COLORREF C_BLUE = RGB(60, 116, 247);  // 主蓝（链接 #3C74F7）
const COLORREF C_TEXT = RGB(18, 28, 58);    // 主文字 #121C3A
const COLORREF C_TEXT2 = RGB(92, 102, 140); // 次文字 #5C668C
const COLORREF C_LINE = RGB(222, 232, 250); // 卡片头部分隔线（同概览）
const COLORREF C_MUTED = RGB(170, 176, 186); // 弱化占位文字

// 卡片头右侧文字链接（15 Dpx 粗蓝字，hover 变浅蓝；arrow 带 → 箭头，同概览「管理规则 →」）
// 宽度按实际文案测量（英文比中文宽，不能再按字数估）
int LinkWidth(const wchar_t* text, bool arrow) {
    const wchar_t* s = Tr(text);
    HDC dc = GetDC(NULL);
    HFONT f = CreateFontW(-Dpx(15), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH, L"Microsoft YaHei UI");
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz = {};
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    SelectObject(dc, old);
    DeleteObject(f);
    ReleaseDC(NULL, dc);
    return sz.cx + Dpx(2) + (arrow ? Dpx(18) : 0);
}
RECT HeaderLinkRect(int right, int cardTop, const wchar_t* text, bool arrow) {
    return { right - LinkWidth(text, arrow), cardTop, right, cardTop + Dpx(48) };
}
void PaintHeaderLink(HDC dc, RECT r, const wchar_t* text, bool hover, bool arrow) {
    COLORREF col = hover ? RGB(120, 165, 250) : C_BLUE;
    RECT tr = r;
    if (arrow) tr.right -= Dpx(18);
    DcText(dc, text, tr, Dpx(15), col, true, DT_RIGHT);
    if (arrow) DcArrowRight(dc, r.right - Dpx(8), (r.top + r.bottom) / 2, Dpx(13), col);
}


// ---------- 通用小件 ----------
void DcTextMulti(HDC dc, const wchar_t* s, RECT r, int px, COLORREF c) {
    s = Tr(s);
    HFONT f = CreateFontW(-px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH, L"Microsoft YaHei UI");
    HGDIOBJ old = SelectObject(dc, f);
    SetTextColor(dc, ThemeText(c));
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s, -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
    SelectObject(dc, old);
    DeleteObject(f);
}

// style: 0=蓝描边 1=蓝实底 2=红实底（圆角 8、14 Dpx，与卡片语言一致）
void DrawButton(HDC dc, RECT r, const wchar_t* text, int style, bool hover) {
    COLORREF fill = RGB(255, 255, 255), txt = C_BLUE, stroke = RGB(150, 185, 250);
    if (style == 1) { fill = C_BLUE; txt = RGB(255, 255, 255); }
    if (style == 2) { fill = RGB(229, 83, 75); txt = RGB(255, 255, 255); }
    if (hover) {
        if (style == 0) fill = RGB(235, 243, 253);
        if (style == 1) fill = RGB(36, 96, 232);
        if (style == 2) fill = RGB(208, 66, 59);
    }
    DcRoundRect(dc, r, Dpx(8), fill, stroke, style == 0);
    DcText(dc, text, r, Dpx(14), txt, style != 0, DT_CENTER);
}

double MemMB() {
    PROCESS_MEMORY_COUNTERS pmc = {};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        return pmc.WorkingSetSize / 1048576.0;
    return 0;
}


// 卡片头：左侧 22 Dpx 图标 + 17 Dpx 粗标题，48 Dpx 高，底部 1px 分隔线（同概览规则卡）
// iconKind: 0=Win11 四格 1=导航图标(navPage) 2=铃铛 3=任务栏卡片图标；-1=无图标
void CardHeader(HDC dc, RECT card, int iconKind, int navPage, const wchar_t* title, RECT* outTitle) {
    int cy = card.top + Dpx(24);
    RECT tr = { card.left + Dpx(16), card.top + Dpx(8), card.right - Dpx(16), card.top + Dpx(40) };
    if (iconKind >= 0) {
        RECT ir = { card.left + Dpx(16), cy - Dpx(11), card.left + Dpx(38), cy + Dpx(11) };
        switch (iconKind) {
        case 0: DcWin11Logo(dc, ir, C_BLUE); break;
        case 1: DcNavIcon(dc, ir, navPage, C_BLUE); break;
        case 2: DcBellFilled(dc, ir, C_BLUE); break;
        case 3: DcTaskbarTileIcon(dc, ir, C_BLUE); break;
        }
        tr.left = card.left + Dpx(48);
    }
    DcText(dc, title, tr, Dpx(17), C_TEXT, true);
    RECT line = { card.left + Dpx(16), card.top + Dpx(47), card.right - Dpx(16), card.top + Dpx(48) };
    HBRUSH b = CreateSolidBrush(ThemeFill(C_LINE));
    FillRect(dc, &line, b);
    DeleteObject(b);
    if (outTitle) *outTitle = tr;
}

