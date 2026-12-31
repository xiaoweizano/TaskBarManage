// 绘图基元：GDI+ 抗锯齿形状 + GDI ClearType 文本。全部设备像素。
#include "app.h"
#include <gdiplus.h>
#include <cmath>

using namespace Gdiplus;

static ULONG_PTR g_gdipToken = 0;

void DrawInit()   { GdiplusStartupInput in; GdiplusStartup(&g_gdipToken, &in, NULL); }
void DrawUninit() { if (g_gdipToken) GdiplusShutdown(g_gdipToken); }

// ---------- 深浅主题 + 系统强调色：浅色设计稿配色 → 当前主题等价色 ----------
// 绘图基元内部按语义自动映射：填充/描边走 ThemeFill，文字/前景走 ThemeText。
// 直接调 GDI/GDI+ 的地方（少数几处）显式调用这两个函数。
// 强调色（[General] AccentFollow）：品牌蓝系（按钮/链接/开关/选中态/图标）改由系统 AccentColor 派生。
bool g_darkTheme = false;

namespace {
struct ThemePair { COLORREF light, dark; };
// 填充/描边（背景、卡片、浅色 tint、分隔线、边框、开关轨道等）
const ThemePair kFillMap[] = {
    // 窗口底 / 标题栏 / 导航栏渐变
    { RGB(214, 230, 253), RGB(20, 26, 38) },   // C_BG_1
    { RGB(196, 216, 252), RGB(26, 32, 46) },   // C_BG_2
    { RGB(206, 220, 246), RGB(24, 30, 44) },   // C_TITLE_L
    { RGB(170, 199, 250), RGB(33, 42, 60) },   // C_TITLE_R
    { RGB(216, 231, 253), RGB(22, 28, 41) },   // C_NAV_1
    { RGB(209, 226, 253), RGB(26, 32, 46) },   // C_NAV_2
    { RGB(214, 231, 254), RGB(32, 43, 64) },   // 导航底横幅渐变上
    { RGB(165, 203, 252), RGB(40, 56, 88) },   // 导航底横幅渐变下
    { RGB(212, 229, 253), RGB(30, 40, 60) },   // 概览横幅渐变左
    { RGB(178, 208, 252), RGB(38, 52, 82) },   // 概览横幅渐变右
    { RGB(165, 198, 250), RGB(52, 72, 110) },  // 概览横幅描边
    { RGB(184, 211, 253), RGB(51, 74, 122) },  // 导航选中胶囊
    { RGB(226, 238, 254), RGB(37, 47, 68) },   // 导航 hover
    { RGB(228, 238, 254), RGB(42, 52, 74) },   // 标题栏按钮 hover
    { RGB(195, 212, 244), RGB(55, 65, 88) },   // 标题栏竖分隔线
    { RGB(40, 52, 76),   RGB(52, 62, 84) },    // tooltip 底
    // 卡片 / 表面
    { RGB(240, 244, 254), RGB(30, 36, 50) },   // DcCard
    { RGB(255, 255, 255), RGB(38, 46, 62) },   // 白 → 抬升表面（按钮 / hover / 弹层）
    { RGB(240, 246, 253), RGB(42, 52, 70) },   // 行 hover
    { RGB(235, 243, 253), RGB(43, 54, 76) },   // 按钮 hover
    { RGB(240, 243, 248), RGB(34, 41, 56) },   // 快捷键显示框 / 改键框
    { RGB(230, 236, 247), RGB(48, 56, 74) },   // 面板分隔线 / 进度轨
    { RGB(222, 232, 250), RGB(44, 53, 72) },   // C_LINE
    { RGB(221, 231, 248), RGB(44, 53, 72) },   // 竖分隔线
    { RGB(233, 238, 245), RGB(48, 55, 70) },   // 已停用胶囊底
    { RGB(198, 209, 230), RGB(76, 86, 108) },  // 滚动条
    { RGB(200, 208, 220), RGB(70, 80, 102) },  // 输入框描边
    { RGB(180, 188, 200), RGB(8, 10, 14) },    // 弹层投影
    { RGB(190, 205, 224), RGB(55, 66, 88) },   // 确认按钮禁用底
    { RGB(150, 185, 250), RGB(62, 86, 134) },  // 按钮描边
    { RGB(150, 190, 245), RGB(68, 96, 146) },  // 统计卡 hover 描边
    { RGB(224, 242, 232), RGB(27, 56, 46) },   // 运行中胶囊底
    { RGB(199, 239, 226), RGB(27, 60, 48) },   // 已启用胶囊底
    { RGB(234, 247, 240), RGB(24, 52, 42) },   // 面板提示框底（正常）
    { RGB(222, 245, 231), RGB(30, 58, 48) },   // 内存卡图标底
    { RGB(203, 232, 215), RGB(46, 92, 72) },   // 面板提示框描边（正常）
    { RGB(232, 240, 254), RGB(30, 43, 70) },   // 面板提示框底（临时隐藏）
    { RGB(205, 222, 250), RGB(56, 82, 128) },  // 面板提示框描边（临时隐藏）
    { RGB(198, 205, 221), RGB(64, 74, 96) },   // 开关关
    { RGB(184, 192, 210), RGB(76, 87, 112) },  // 开关关 hover
};
// 文字 / 前景（图标线条）
const ThemePair kTextMap[] = {
    { RGB(18, 28, 58),   RGB(230, 235, 246) }, // C_TEXT
    { RGB(92, 102, 140), RGB(152, 164, 194) }, // C_TEXT2
    { RGB(170, 176, 186), RGB(124, 132, 152) }, // C_MUTED
    { RGB(74, 96, 134),  RGB(150, 164, 196) }, // 副标题
    { RGB(43, 58, 86),   RGB(200, 210, 232) }, // 导航文字
    { RGB(43, 66, 112),  RGB(200, 210, 232) }, // 导航图标
    { RGB(31, 42, 68),   RGB(220, 226, 240) }, // 标题栏按钮图标
    { RGB(70, 74, 80),   RGB(224, 228, 238) }, // 热键文字
    { RGB(70, 96, 140),  RGB(150, 168, 200) }, // 显示器 / 键盘图标
    { RGB(60, 116, 247), RGB(110, 160, 255) }, // C_BLUE 文字
    { RGB(120, 165, 250), RGB(152, 192, 255) }, // 链接 hover
    { RGB(60, 110, 230), RGB(132, 176, 255) }, // 导航选中文字
    { RGB(85, 134, 238), RGB(132, 176, 255) }, // 导航选中图标
    { RGB(22, 138, 96),  RGB(110, 220, 175) }, // 已启用文字
    { RGB(28, 92, 60),   RGB(120, 220, 170) }, // 运行中文字
    { RGB(120, 132, 150), RGB(150, 158, 175) }, // 已停用文字
    { RGB(229, 83, 75),  RGB(255, 118, 108) }, // 红色提示文字
    { RGB(140, 152, 180), RGB(155, 168, 196) }, // › 箭头
    { RGB(46, 63, 107),  RGB(205, 214, 235) }, // 检查更新圆弧箭头
};

int Lum(COLORREF c) {
    return (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000;
}
COLORREF MixRgb(COLORREF a, COLORREF b, float t) {
    auto mix = [t](int x, int y) { return (int)(x + (y - x) * t + 0.5f); };
    return RGB(mix(GetRValue(a), GetRValue(b)), mix(GetGValue(a), GetGValue(b)), mix(GetBValue(a), GetBValue(b)));
}
// 品牌蓝系字面量（跟随系统强调色时整体替换）
bool IsBrandBlue(COLORREF c) {
    return c == RGB(60, 116, 247) || c == RGB(36, 96, 232) || c == RGB(14, 104, 248) || c == RGB(6, 88, 230) ||
           c == RGB(84, 134, 238) || c == RGB(85, 134, 238) || c == RGB(59, 130, 246) || c == RGB(45, 125, 250) ||
           c == RGB(78, 129, 252) || c == RGB(37, 99, 235);
}
bool g_accentOn = false;
COLORREF g_accentFill, g_accentHover, g_accentTextLight, g_accentTextDark;
COLORREF g_accentHoverText, g_accentTintLight, g_accentTintDark;

static bool SystemDarkMode() {
    DWORD v = 1, sz = sizeof(v), type = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, &type, &v, &sz) == ERROR_SUCCESS)
        return v == 0;
    return false;
}
} // namespace

void ThemeSync() {
    g_darkTheme = g_cfg.darkMode == 1 || (g_cfg.darkMode == 2 && SystemDarkMode());
    g_accentOn = g_cfg.accentFollow;
    if (g_accentOn) {
        // 系统强调色：HKCU\Software\Microsoft\Windows\DWM\AccentColor（COLORREF 布局 0xAABBGGRR）
        COLORREF a = RGB(60, 116, 247);
        DWORD v = 0, sz = sizeof(v), type = 0;
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor",
                         RRF_RT_REG_DWORD, &type, &v, &sz) == ERROR_SUCCESS && (v & 0xFFFFFF))
            a = (COLORREF)(v & 0xFFFFFF);
        g_accentFill = a;
        g_accentHover = MixRgb(a, RGB(0, 0, 0), 0.16f);
        g_accentTextLight = Lum(a) > 128 ? MixRgb(a, RGB(0, 0, 0), 0.30f) : a;  // 浅色底下文字需对比度
        g_accentTextDark = MixRgb(a, RGB(255, 255, 255), 0.35f);
        g_accentHoverText = MixRgb(a, RGB(255, 255, 255), 0.45f);
        g_accentTintLight = MixRgb(a, RGB(255, 255, 255), 0.66f);
        g_accentTintDark = MixRgb(a, RGB(20, 26, 38), 0.72f);
    }
}

static COLORREF AccentText() { return g_darkTheme ? g_accentTextDark : g_accentTextLight; }

// 图标类基元用：品牌蓝 → 强调色（其余颜色原样，白色 logo 等不受影响）
static COLORREF Accentize(COLORREF c) {
    if (!g_accentOn || !IsBrandBlue(c)) return c;
    if (c == RGB(36, 96, 232) || c == RGB(6, 88, 230)) return g_accentHover;
    return g_accentFill;
}

COLORREF ThemeFill(COLORREF c) {
    if (g_accentOn) {
        if (IsBrandBlue(c)) return (c == RGB(36, 96, 232) || c == RGB(6, 88, 230)) ? g_accentHover : g_accentFill;
        if (c == RGB(184, 211, 253)) return g_darkTheme ? g_accentTintDark : g_accentTintLight;   // 导航选中胶囊
        if (c == RGB(150, 185, 250) || c == RGB(150, 190, 245))                                    // 按钮 / 卡片描边
            return MixRgb(g_accentFill, g_darkTheme ? RGB(30, 36, 50) : RGB(255, 255, 255), g_darkTheme ? 0.55f : 0.45f);
    }
    if (!g_darkTheme) return c;
    for (const auto& p : kFillMap) if (p.light == c) return p.dark;
    int y = Lum(c);
    if (y < 150) return c;                     // 深色/彩色强调色保持
    int t = (y >= 235) ? 40 : (y >= 200 ? 52 : 70);   // 未列出的浅色兜底
    return RGB(t, t + 6, t + 18);
}

COLORREF ThemeText(COLORREF c) {
    if (g_accentOn) {
        if (c == RGB(60, 116, 247) || c == RGB(60, 110, 230) || c == RGB(85, 134, 238)) return AccentText();
        if (c == RGB(120, 165, 250)) return g_accentHoverText;
    }
    if (!g_darkTheme) return c;
    for (const auto& p : kTextMap) if (p.light == c) return p.dark;
    return c;                                  // 白色 / 彩色强调色保持
}

static Color Gc(COLORREF c, BYTE a = 255) {
    return Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

static void RoundPath(GraphicsPath& path, const RectF& rf, REAL radius) {
    REAL d = radius * 2;
    if (d > rf.Width)  d = rf.Width;
    if (d > rf.Height) d = rf.Height;
    path.AddArc(rf.X, rf.Y, d, d, 180, 90);
    path.AddArc(rf.X + rf.Width - d, rf.Y, d, d, 270, 90);
    path.AddArc(rf.X + rf.Width - d, rf.Y + rf.Height - d, d, d, 0, 90);
    path.AddArc(rf.X, rf.Y + rf.Height - d, d, d, 90, 90);
    path.CloseFigure();
}

void DcRoundRect(HDC dc, RECT r, int radius, COLORREF fill, COLORREF stroke, bool hasStroke) {
    fill = ThemeFill(fill);
    stroke = ThemeFill(stroke);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    RectF rf((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    GraphicsPath path;
    RoundPath(path, rf, (REAL)radius);
    SolidBrush b(Gc(fill));
    g.FillPath(&b, &path);
    if (hasStroke) { Pen p(Gc(stroke), 1.0f); g.DrawPath(&p, &path); }
}

void DcCard(HDC dc, RECT r) {
    // 设计稿：浅冰蓝白卡片（#F0F4FE），无投影，靠与底色的明度差分层
    DcRoundRect(dc, r, Dpx(12), RGB(240, 244, 254));
}

void DcToggle(HDC dc, RECT r, bool on, bool hover) {
    int h = r.bottom - r.top;
    COLORREF bg = on ? RGB(14, 104, 248) : RGB(198, 205, 221);
    if (hover) bg = on ? RGB(6, 88, 230) : RGB(184, 192, 210);
    DcRoundRect(dc, r, h / 2, bg);
    int m = Dpx(3), kn = h - m * 2;
    int kx = on ? r.right - m - kn : r.left + m;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    SolidBrush wb(Color(255, 255, 255, 255));
    g.FillEllipse(&wb, RectF((REAL)kx, (REAL)(r.top + m), (REAL)kn, (REAL)kn));
}

void DcText(HDC dc, const wchar_t* s, RECT r, int px, COLORREF c,
            bool bold, int align, bool endEllipsis) {
    s = Tr(s);
    UINT fmt = DT_NOPREFIX | DT_VCENTER | DT_SINGLELINE;
    if (align == DT_CENTER) fmt |= DT_CENTER;
    else if (align == DT_RIGHT) fmt |= DT_RIGHT;
    if (endEllipsis) fmt |= DT_END_ELLIPSIS;
    HFONT f = CreateFontW(-px, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, 0, 0, 0,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    HGDIOBJ old = SelectObject(dc, f);
    SetTextColor(dc, ThemeText(c));
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s, -1, &r, fmt);
    SelectObject(dc, old);
    DeleteObject(f);
}

void DcCheckCircle(HDC dc, int cx, int cy, int radius) {
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    SolidBrush b(Color(255, 47, 207, 141));  // 设计稿翡翠绿 #2FCF8D
    g.FillEllipse(&b, RectF((REAL)(cx - radius), (REAL)(cy - radius),
                            (REAL)(radius * 2), (REAL)(radius * 2)));
    PointF pts[3] = {
        PointF((REAL)(cx - radius * 0.4f), (REAL)(cy + radius * 0.05f)),
        PointF((REAL)(cx - radius * 0.1f), (REAL)(cy + radius * 0.35f)),
        PointF((REAL)(cx + radius * 0.45f), (REAL)(cy - radius * 0.3f)),
    };
    int pw = radius / 3; if (pw < 2) pw = 2;
    Pen w(Color(255, 255, 255, 255), (REAL)pw);
    g.DrawLines(&w, pts, 3);
}

// 导航图标：实心图标（按设计稿），比例坐标画
void DcNavIcon(HDC dc, RECT r, int page, COLORREF c) {
    c = ThemeText(c);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen p(Gc(c), 2.2f);
    REAL x0 = (REAL)r.left, y0 = (REAL)r.top;
    REAL w = (REAL)(r.right - r.left), h = (REAL)(r.bottom - r.top);
    SolidBrush fb(Gc(c));
    auto L = [&](float a, float b, float c2, float d) {
        g.DrawLine(&p, x0 + a * w, y0 + b * h, x0 + c2 * w, y0 + d * h);
    };
    switch (page) {
    case NAV_OVERVIEW: { // 实心房子 + 白门
        PointF roof[3] = { PointF(x0 + 0.5f * w, y0 + 0.08f * h),
                           PointF(x0 + 0.94f * w, y0 + 0.50f * h),
                           PointF(x0 + 0.06f * w, y0 + 0.50f * h) };
        g.FillPolygon(&fb, roof, 3);
        g.FillRectangle(&fb, RectF(x0 + 0.16f * w, y0 + 0.48f * h, 0.68f * w, 0.44f * h));
        SolidBrush bgb(Color(255, 255, 255, 255));
        g.FillRectangle(&bgb, RectF(x0 + 0.40f * w, y0 + 0.62f * h, 0.20f * w, 0.30f * h));
        break;
    }
    case NAV_WINDOWS: { // 2x2 实心圆角方块（窗口网格）
        REAL s = 0.34f, g2 = 0.08f;
        auto blk = [&](float bx, float by) {
            GraphicsPath pth;
            RectF rr(x0 + (bx - s / 2) * w, y0 + (by - s / 2) * h, s * w, s * h);
            RoundPath(pth, rr, 1.6f);
            g.FillPath(&fb, &pth);
        };
        blk(0.5f - g2 / 2 - s / 2, 0.5f - g2 / 2 - s / 2);
        blk(0.5f + g2 / 2 + s / 2, 0.5f - g2 / 2 - s / 2);
        blk(0.5f - g2 / 2 - s / 2, 0.5f + g2 / 2 + s / 2);
        blk(0.5f + g2 / 2 + s / 2, 0.5f + g2 / 2 + s / 2);
        break;
    }
    case NAV_TRAY: { // 线稿铃铛（设计稿导航为描边铃）
        g.DrawArc(&p, RectF(x0 + 0.18f * w, y0 + 0.16f * h, 0.64f * w, 0.64f * h), 180, 180);
        L(0.18f, 0.48f, 0.18f, 0.72f); L(0.82f, 0.48f, 0.82f, 0.72f);
        L(0.10f, 0.72f, 0.90f, 0.72f);
        g.FillEllipse(&fb, RectF(x0 + 0.44f * w, y0 + 0.78f * h, 0.12f * w, 0.12f * h));
        L(0.5f, 0.06f, 0.5f, 0.16f);
        break;
    }
    case NAV_TASKBAR: { // 三根实心圆角竖条
        auto bar = [&](float bx) {
            GraphicsPath pth;
            RectF rr(x0 + bx * w, y0 + 0.16f * h, 0.16f * w, 0.68f * h);
            RoundPath(pth, rr, 1.6f);
            g.FillPath(&fb, &pth);
        };
        bar(0.14f); bar(0.42f); bar(0.70f);
        break;
    }
    case NAV_ICONS: { // 图片框（与窗口网格区分）
        g.DrawRectangle(&p, RectF(x0 + 0.10f * w, y0 + 0.16f * h, 0.80f * w, 0.68f * h));
        g.FillEllipse(&fb, RectF(x0 + 0.22f * w, y0 + 0.28f * h, 0.16f * w, 0.16f * h));
        PointF mtn[4] = { PointF(x0 + 0.14f * w, y0 + 0.78f * h),
                          PointF(x0 + 0.42f * w, y0 + 0.44f * h),
                          PointF(x0 + 0.60f * w, y0 + 0.62f * h),
                          PointF(x0 + 0.72f * w, y0 + 0.50f * h) };
        g.FillPolygon(&fb, mtn, 4);
        break;
    }
    case NAV_HOTKEYS: { // 实心闪电
        PointF bolt[6] = { PointF(x0 + 0.58f * w, y0 + 0.06f * h),
                           PointF(x0 + 0.22f * w, y0 + 0.56f * h),
                           PointF(x0 + 0.46f * w, y0 + 0.56f * h),
                           PointF(x0 + 0.40f * w, y0 + 0.94f * h),
                           PointF(x0 + 0.78f * w, y0 + 0.42f * h),
                           PointF(x0 + 0.54f * w, y0 + 0.42f * h) };
        g.FillPolygon(&fb, bolt, 6);
        break;
    }
    case NAV_SETTINGS: { // 齿轮：环形（外圆 − 内孔，FillModeAlternate）+ 8 齿
        GraphicsPath ring;
        ring.SetFillMode(FillModeAlternate);
        ring.AddEllipse(RectF(x0 + 0.16f * w, y0 + 0.16f * h, 0.68f * w, 0.68f * h));
        ring.AddEllipse(RectF(x0 + 0.34f * w, y0 + 0.34f * h, 0.32f * w, 0.32f * h));
        g.FillPath(&fb, &ring);
        Pen p2(Gc(c), 2.6f);
        for (int i = 0; i < 8; i++) {
            REAL ang = (REAL)(i * 3.14159265 / 4);
            g.DrawLine(&p2, x0 + (0.5f + 0.34f * cosf(ang)) * w, y0 + (0.5f + 0.34f * sinf(ang)) * h,
                       x0 + (0.5f + 0.44f * cosf(ang)) * w, y0 + (0.5f + 0.44f * sinf(ang)) * h);
        }
        break;
    }
    case NAV_ABOUT: { // 圆 + i（外环加粗）
        Pen p2(Gc(c), 2.8f);
        g.DrawEllipse(&p2, RectF(x0 + 0.10f * w, y0 + 0.10f * h, 0.80f * w, 0.80f * h));
        g.FillEllipse(&fb, RectF(x0 + 0.44f * w, y0 + 0.30f * h, 0.12f * w, 0.12f * w));
        g.FillRectangle(&fb, RectF(x0 + 0.44f * w, y0 + 0.48f * h, 0.12f * w, 0.30f * h));
        break;
    }
    default:
        break;
    }
}

// 统计卡小图标：0=任务栏（蓝屏幕） 1=内存（绿折线）
void DcStatIcon(HDC dc, RECT r, int kind) {
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    if (kind == 0) {
        COLORREF c0 = Accentize(RGB(45, 125, 250));
        DcRoundRect(dc, r, Dpx(4), c0);
        RECT base = { r.left + (r.right - r.left) * 3 / 10, r.bottom + Dpx(2),
                      r.left + (r.right - r.left) * 7 / 10, r.bottom + Dpx(5) };
        HBRUSH br = CreateSolidBrush(c0);
        FillRect(dc, &base, br);
        DeleteObject(br);
    } else {
        REAL x0 = (REAL)r.left, y0 = (REAL)r.top;
        REAL w = (REAL)(r.right - r.left), h = (REAL)(r.bottom - r.top);
        PointF pts[4] = {
            PointF(x0, y0 + 0.7f * h),
            PointF(x0 + 0.35f * w, y0 + 0.35f * h),
            PointF(x0 + 0.65f * w, y0 + 0.55f * h),
            PointF(x0 + w, y0 + 0.1f * h),
        };
        Pen p(Color(255, 63, 185, 80), 2.0f);
        g.DrawLines(&p, pts, 4);
    }
}

// ---------- Win11 风格增强（按设计稿 ui-reference.png） ----------
// 渐变填充
void DcGradV(HDC dc, RECT r, COLORREF top, COLORREF bottom) {
    top = ThemeFill(top); bottom = ThemeFill(bottom);
    Graphics g(dc);
    RectF rf((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    LinearGradientBrush b(rf, Gc(top), Gc(bottom), LinearGradientModeVertical);
    g.FillRectangle(&b, rf);
}
void DcGradH(HDC dc, RECT r, COLORREF left, COLORREF right) {
    left = ThemeFill(left); right = ThemeFill(right);
    Graphics g(dc);
    RectF rf((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    LinearGradientBrush b(rf, Gc(left), Gc(right), LinearGradientModeHorizontal);
    g.FillRectangle(&b, rf);
}
void DcGradDiag(HDC dc, RECT r, COLORREF c1, COLORREF c2) {
    c1 = ThemeFill(c1); c2 = ThemeFill(c2);
    Graphics g(dc);
    RectF rf((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    LinearGradientBrush b(rf, Gc(c1), Gc(c2), LinearGradientModeForwardDiagonal);
    b.SetWrapMode(WrapModeTileFlipXY);
    g.FillRectangle(&b, rf);
}

// 圆角水平渐变卡片（横幅用）
void DcRoundGradH(HDC dc, RECT r, int radius, COLORREF left, COLORREF right,
                  COLORREF stroke, bool hasStroke) {
    left = ThemeFill(left); right = ThemeFill(right); stroke = ThemeFill(stroke);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    RectF rf((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    GraphicsPath path;
    REAL d = (REAL)(radius * 2);
    if (d > rf.Width) d = rf.Width;
    if (d > rf.Height) d = rf.Height;
    path.AddArc(rf.X, rf.Y, d, d, 180, 90);
    path.AddArc(rf.X + rf.Width - d, rf.Y, d, d, 270, 90);
    path.AddArc(rf.X + rf.Width - d, rf.Y + rf.Height - d, d, d, 0, 90);
    path.AddArc(rf.X, rf.Y + rf.Height - d, d, d, 90, 90);
    path.CloseFigure();
    LinearGradientBrush b(rf, Gc(left), Gc(right), LinearGradientModeHorizontal);
    g.FillPath(&b, &path);
    if (hasStroke) { Pen p(Gc(stroke), 1.0f); g.DrawPath(&p, &path); }
}

// 圆角垂直渐变卡片
void DcRoundGradV(HDC dc, RECT r, int radius, COLORREF top, COLORREF bottom) {
    top = ThemeFill(top); bottom = ThemeFill(bottom);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    RectF rf((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top));
    GraphicsPath path;
    REAL d = (REAL)(radius * 2);
    if (d > rf.Width) d = rf.Width;
    if (d > rf.Height) d = rf.Height;
    path.AddArc(rf.X, rf.Y, d, d, 180, 90);
    path.AddArc(rf.X + rf.Width - d, rf.Y, d, d, 270, 90);
    path.AddArc(rf.X + rf.Width - d, rf.Y + rf.Height - d, d, d, 0, 90);
    path.AddArc(rf.X, rf.Y + rf.Height - d, d, d, 90, 90);
    path.CloseFigure();
    LinearGradientBrush b(rf, Gc(top), Gc(bottom), LinearGradientModeVertical);
    g.FillPath(&b, &path);
}

// Win11 四格 logo：
//   perspective=false → 正置 2×2 圆角四格（统计卡 / 规则卡头等小图标位，按设计稿）
//   perspective=true  → 透视四格旗（仅标题栏 56 Dpx 大 logo，按设计稿：左列右倾 + 格间细缝）
void DcWin11Logo(HDC dc, RECT r, COLORREF c, bool perspective) {
    c = Accentize(c);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    REAL x0 = (REAL)r.left, y0 = (REAL)r.top;
    REAL w = (REAL)(r.right - r.left), h = (REAL)(r.bottom - r.top);
    SolidBrush b(Gc(c));
    if (!perspective) {
        REAL m = 0.06f, gap = 0.12f;             // 外边距 / 格间缝
        REAL s = (1.0f - m * 2 - gap) / 2;       // 单格边长
        auto sq = [&](REAL bx, REAL by) {
            GraphicsPath pth;
            RoundPath(pth, RectF(x0 + (m + bx) * w, y0 + (m + by) * h, s * w, s * h), s * w * 0.24f);
            g.FillPath(&b, &pth);
        };
        sq(0, 0); sq(s + gap, 0); sq(0, s + gap); sq(s + gap, s + gap);
        return;
    }
    // 左上
    PointF tl[4] = { PointF(x0 + 0.07f * w, y0 + 0.17f * h), PointF(x0 + 0.46f * w, y0 + 0.10f * h),
                     PointF(x0 + 0.46f * w, y0 + 0.47f * h), PointF(x0 + 0.07f * w, y0 + 0.52f * h) };
    // 右上
    PointF tr[4] = { PointF(x0 + 0.53f * w, y0 + 0.09f * h), PointF(x0 + 0.93f * w, y0 + 0.02f * h),
                     PointF(x0 + 0.93f * w, y0 + 0.46f * h), PointF(x0 + 0.53f * w, y0 + 0.46f * h) };
    // 左下
    PointF bl[4] = { PointF(x0 + 0.07f * w, y0 + 0.48f * h), PointF(x0 + 0.46f * w, y0 + 0.53f * h),
                     PointF(x0 + 0.46f * w, y0 + 0.90f * h), PointF(x0 + 0.07f * w, y0 + 0.83f * h) };
    // 右下
    PointF br[4] = { PointF(x0 + 0.53f * w, y0 + 0.54f * h), PointF(x0 + 0.93f * w, y0 + 0.54f * h),
                     PointF(x0 + 0.93f * w, y0 + 0.98f * h), PointF(x0 + 0.53f * w, y0 + 0.91f * h) };
    g.FillPolygon(&b, tl, 4);
    g.FillPolygon(&b, tr, 4);
    g.FillPolygon(&b, bl, 4);
    g.FillPolygon(&b, br, 4);
}

// 胶囊（圆角=h/2）：填充 + 居中文字
void DcPill(HDC dc, RECT r, COLORREF fill, const wchar_t* text, COLORREF textColor) {
    int h = r.bottom - r.top;
    DcRoundRect(dc, r, h / 2, fill);
    RECT tr = { r.left + h / 3, r.top, r.right - h / 3, r.bottom };
    DcText(dc, text, tr, (int)(h * 0.42), textColor, true, DT_CENTER);
}

// › 形右箭头（两条线段，细笔）
void DcChevron(HDC dc, int cx, int cy, int size, COLORREF c) {
    c = ThemeText(c);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    REAL penW = (REAL)(size / 5); if (penW < 1.5f) penW = 1.5f;
    Pen p(Gc(c), penW);
    PointF pts[3] = {
        PointF((REAL)(cx - size / 2), (REAL)(cy - size / 2)),
        PointF((REAL)(cx + size / 2), (REAL)(cy)),
        PointF((REAL)(cx - size / 2), (REAL)(cy + size / 2)),
    };
    g.DrawLines(&p, pts, 3);
}

// 上箭头（收起）
void DcChevronUp(HDC dc, int cx, int cy, int size, COLORREF c) {
    c = ThemeText(c);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    REAL penW = (REAL)(size / 5); if (penW < 1.5f) penW = 1.5f;
    Pen p(Gc(c), penW);
    PointF pts[3] = {
        PointF((REAL)(cx - size / 2), (REAL)(cy + size / 2)),
        PointF((REAL)(cx), (REAL)(cy - size / 2)),
        PointF((REAL)(cx + size / 2), (REAL)(cy + size / 2)),
    };
    g.DrawLines(&p, pts, 3);
}

// 叶片图标（导航底部横幅装饰）
void DcLeafIcon(HDC dc, RECT r, COLORREF c) {
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    REAL x0 = (REAL)r.left, y0 = (REAL)r.top;
    REAL w = (REAL)(r.right - r.left), h = (REAL)(r.bottom - r.top);
    // 叶身：两段贝塞尔围成的尖叶
    GraphicsPath path;
    path.AddBezier(x0 + 0.15f * w, y0 + 0.85f * h,
                   x0 + 0.10f * w, y0 + 0.35f * h,
                   x0 + 0.45f * w, y0 + 0.10f * h,
                   x0 + 0.88f * w, y0 + 0.12f * h);
    path.AddBezier(x0 + 0.88f * w, y0 + 0.12f * h,
                   x0 + 0.90f * w, y0 + 0.55f * h,
                   x0 + 0.60f * w, y0 + 0.86f * h,
                   x0 + 0.15f * w, y0 + 0.85f * h);
    path.CloseFigure();
    SolidBrush b(Gc(c));
    g.FillPath(&b, &path);
    Pen p(Gc(c), 1.4f);
    g.DrawLine(&p, x0 + 0.20f * w, y0 + 0.82f * h, x0 + 0.72f * w, y0 + 0.30f * h);
}

// 火箭图标（自启动卡）：绕中心旋转 45° 的竖直火箭 —— 尖头 + 两片外扩尾翼 + 舷窗 + 尾焰
void DcRocketIcon(HDC dc, RECT r, COLORREF c) {
    c = Accentize(c);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    REAL x0 = (REAL)r.left, y0 = (REAL)r.top;
    REAL w = (REAL)(r.right - r.left), h = (REAL)(r.bottom - r.top);
    REAL cx = x0 + 0.5f * w, cy = y0 + 0.5f * h;
    g.TranslateTransform(cx, cy);
    g.RotateTransform(45.0f);          // 顺时针 45°：头朝右上
    g.TranslateTransform(-cx, -cy);
    SolidBrush b(Gc(c));
    // 机身：竖直，尖头在上
    GraphicsPath body;
    body.AddBezier(PointF(cx - 0.16f * w, cy + 0.26f * h),
                   PointF(cx - 0.20f * w, cy - 0.02f * h),
                   PointF(cx - 0.12f * w, cy - 0.22f * h),
                   PointF(cx,               cy - 0.36f * h));
    body.AddBezier(PointF(cx,               cy - 0.36f * h),
                   PointF(cx + 0.12f * w, cy - 0.22f * h),
                   PointF(cx + 0.20f * w, cy - 0.02f * h),
                   PointF(cx + 0.16f * w, cy + 0.26f * h));
    body.CloseFigure();
    g.FillPath(&b, &body);
    // 尾翼（左右两片，体侧外扩）
    PointF f1[3] = { PointF(cx - 0.15f * w, cy + 0.10f * h),
                     PointF(cx - 0.29f * w, cy + 0.26f * h),
                     PointF(cx - 0.13f * w, cy + 0.30f * h) };
    PointF f2[3] = { PointF(cx + 0.15f * w, cy + 0.10f * h),
                     PointF(cx + 0.29f * w, cy + 0.26f * h),
                     PointF(cx + 0.13f * w, cy + 0.30f * h) };
    g.FillPolygon(&b, f1, 3);
    g.FillPolygon(&b, f2, 3);
    // 舷窗
    SolidBrush wb(Color(255, 255, 255, 255));
    g.FillEllipse(&wb, RectF(cx - 0.07f * w, cy - 0.17f * h, 0.14f * w, 0.14f * h));
    // 尾焰（体尾正下方）
    PointF flame[3] = { PointF(cx - 0.07f * w, cy + 0.32f * h),
                        PointF(cx,               cy + 0.46f * h),
                        PointF(cx + 0.07f * w, cy + 0.32f * h) };
    SolidBrush fb(Color(255, 255, 190, 60));
    g.FillPolygon(&fb, flame, 3);
}

// 内存卡图标：浅绿圆角方块 + 绿色折线（按设计稿）
void DcMemIcon(HDC dc, RECT r) {
    DcRoundRect(dc, r, Dpx(6), RGB(222, 245, 231));
    int mx = (r.right - r.left) * 12 / 100, my = (r.bottom - r.top) * 12 / 100;
    RECT inner = { r.left + mx, r.top + my, r.right - mx, r.bottom - my };
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    REAL x0 = (REAL)inner.left, y0 = (REAL)inner.top;
    REAL w = (REAL)(inner.right - inner.left), h = (REAL)(inner.bottom - inner.top);
    // 平滑 S 形曲线（两段贝塞尔）
    GraphicsPath path;
    path.AddBezier(x0, y0 + 0.78f * h,
                   x0 + 0.22f * w, y0 + 0.78f * h,
                   x0 + 0.30f * w, y0 + 0.22f * h,
                   x0 + 0.50f * w, y0 + 0.22f * h);
    path.AddBezier(x0 + 0.50f * w, y0 + 0.22f * h,
                   x0 + 0.70f * w, y0 + 0.22f * h,
                   x0 + 0.78f * w, y0 + 0.78f * h,
                   x0 + w, y0 + 0.78f * h);
    Pen p(Color(255, 52, 199, 120), 2.5f);
    g.DrawPath(&p, &path);
}

// 横幅右侧装饰：半透明 Win11 旗帜（大四格，右下出血，浅青蓝如设计稿）
// 横幅右侧装饰：半透明 Win11 旗帜（裁剪进卡片圆角，右缘出血，渐变窗格）
void DcFlagDecor(HDC dc, RECT card, int alpha) {
    if (card.right - card.left < 140 || card.bottom - card.top < 40) return;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    // 裁剪到卡片圆角（半径 12）
    RectF crf((REAL)card.left, (REAL)card.top, (REAL)(card.right - card.left), (REAL)(card.bottom - card.top));
    GraphicsPath clip;
    REAL cd = (REAL)(Dpx(12) * 2);
    if (cd > crf.Width) cd = crf.Width;
    if (cd > crf.Height) cd = crf.Height;
    clip.AddArc(crf.X, crf.Y, cd, cd, 180, 90);
    clip.AddArc(crf.X + crf.Width - cd, crf.Y, cd, cd, 270, 90);
    clip.AddArc(crf.X + crf.Width - cd, crf.Y + crf.Height - cd, cd, cd, 0, 90);
    clip.AddArc(crf.X, crf.Y + crf.Height - cd, cd, cd, 90, 90);
    clip.CloseFigure();
    g.SetClip(&clip);

    // 大四格：垂直居中、右边留 73 Dpx；细缝 3 Dpx、圆角 3，格内对角双色
    int cell = Dpx(38), gap = Dpx(3);
    int total = cell * 2 + gap;
    int y0 = card.top + ((card.bottom - card.top) - total) / 2;
    int x0 = card.right - Dpx(73) - total;
    for (int i = 0; i < 4; i++) {
        int cx = x0 + (i % 2) * (cell + gap);
        int cy = y0 + (i / 2) * (cell + gap);
        RectF rf((REAL)cx, (REAL)cy, (REAL)cell, (REAL)cell);
        GraphicsPath path;
        REAL d = Dpx(3) * 2;
        path.AddArc(rf.X, rf.Y, d, d, 180, 90);
        path.AddArc(rf.X + rf.Width - d, rf.Y, d, d, 270, 90);
        path.AddArc(rf.X + rf.Width - d, rf.Y + rf.Height - d, d, d, 0, 90);
        path.AddArc(rf.X, rf.Y + rf.Height - d, d, d, 90, 90);
        path.CloseFigure();
        BYTE a = (BYTE)(alpha > 90 + i * 15 ? alpha - i * 15 : 90);
        LinearGradientBrush b(rf, Color(a, 170, 216, 255), Color(a, 92, 172, 252),
                              LinearGradientModeForwardDiagonal);
        g.FillPath(&b, &path);
    }
    // 左侧小四格（20 Dpx，alpha 90）
    {
        int sc = Dpx(18), sg = Dpx(3);
        int sx = x0 - Dpx(12) - (Dpx(18) * 2 + Dpx(3));
        int sy = y0 + (total - (sc * 2 + sg)) / 2;
        for (int i = 0; i < 4; i++) {
            int cx = sx + (i % 2) * (sc + sg);
            int cy = sy + (i / 2) * (sc + sg);
            SolidBrush sb(Color(90, 150, 200, 253));
            g.FillRectangle(&sb, RectF((REAL)cx, (REAL)cy, (REAL)sc, (REAL)sc));
        }
    }
    // 弧形光带（两条，clip 内）：底边 → 顶边的弧线，对应设计稿的流动光带
    {
        REAL w = crf.Width, h = crf.Height;
        auto ribbon = [&](float sb, float st, float bow, float th, Color col) {
            GraphicsPath p;
            p.AddBezier(PointF(crf.X + sb * w, crf.Y + h),
                        PointF(crf.X + (sb + bow) * w, crf.Y + h * 0.68f),
                        PointF(crf.X + (st - bow) * w, crf.Y + h * 0.30f),
                        PointF(crf.X + st * w, crf.Y));
            p.AddBezier(PointF(crf.X + st * w, crf.Y),
                        PointF(crf.X + (st - bow + th) * w, crf.Y + h * 0.30f),
                        PointF(crf.X + (sb + bow + th) * w, crf.Y + h * 0.68f),
                        PointF(crf.X + (sb + th) * w, crf.Y + h));
            p.CloseFigure();
            SolidBrush lb(col);
            g.FillPath(&lb, &p);
        };
        ribbon(0.40f, 0.74f, 0.16f, 0.07f, Color(56, 255, 255, 255));
        ribbon(0.47f, 0.80f, 0.16f, 0.03f, Color(40, 130, 200, 255));
    }
    g.ResetClip();
}

// 实心铃铛（统计卡 2 / 托盘管理卡头）
void DcBellFilled(HDC dc, RECT r, COLORREF c) {
    c = Accentize(c);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    REAL x0 = (REAL)r.left, y0 = (REAL)r.top;
    REAL w = (REAL)(r.right - r.left), h = (REAL)(r.bottom - r.top);
    GraphicsPath p;
    p.AddArc(x0 + 0.16f * w, y0 + 0.08f * h, 0.68f * w, 0.68f * h, 180, 180);
    p.AddLine(x0 + 0.84f * w, y0 + 0.42f * h, x0 + 0.90f * w, y0 + 0.76f * h);
    p.AddLine(x0 + 0.90f * w, y0 + 0.76f * h, x0 + 0.10f * w, y0 + 0.76f * h);
    p.AddLine(x0 + 0.10f * w, y0 + 0.76f * h, x0 + 0.16f * w, y0 + 0.42f * h);
    p.CloseFigure();
    SolidBrush b(Gc(c));
    g.FillPath(&b, &p);
    g.FillEllipse(&b, RectF(x0 + 0.35f * w, y0 + 0.80f * h, 0.30f * w, 0.16f * h)); // 铃舌
}

// → 箭头（链接用：一根横线 + 两条头部斜线）
void DcArrowRight(HDC dc, int cx, int cy, int size, COLORREF c) {
    c = ThemeText(c);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen p(Gc(c), 1.6f);
    REAL x1 = (REAL)(cx - size / 2), x2 = (REAL)(cx + size / 2);
    g.DrawLine(&p, x1, (REAL)cy, x2, (REAL)cy);
    g.DrawLine(&p, x2 - size * 0.42f, (REAL)(cy - size * 0.36f), x2, (REAL)cy);
    g.DrawLine(&p, x2 - size * 0.42f, (REAL)(cy + size * 0.36f), x2, (REAL)cy);
}

// 显示器线稿图标（任务栏设置卡头/自动隐藏行）
void DcMonitorIcon(HDC dc, RECT r, COLORREF c) {
    c = ThemeText(c);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen p(Gc(c), 1.6f);
    REAL x0 = (REAL)r.left, y0 = (REAL)r.top;
    REAL w = (REAL)(r.right - r.left), h = (REAL)(r.bottom - r.top);
    g.DrawRectangle(&p, RectF(x0 + 0.08f * w, y0 + 0.16f * h, 0.84f * w, 0.52f * h));
    g.DrawLine(&p, x0 + 0.38f * w, y0 + 0.86f * h, x0 + 0.62f * w, y0 + 0.86f * h);
    g.DrawLine(&p, x0 + 0.5f * w, y0 + 0.68f * h, x0 + 0.5f * w, y0 + 0.86f * h);
}

// 键盘线稿图标（临时隐藏行）
void DcKeyboardIcon(HDC dc, RECT r, COLORREF c) {
    c = ThemeText(c);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen p(Gc(c), 1.6f);
    REAL x0 = (REAL)r.left, y0 = (REAL)r.top;
    REAL w = (REAL)(r.right - r.left), h = (REAL)(r.bottom - r.top);
    g.DrawRectangle(&p, RectF(x0 + 0.06f * w, y0 + 0.26f * h, 0.88f * w, 0.50f * h));
    SolidBrush b(Gc(c));
    g.FillRectangle(&b, RectF(x0 + 0.20f * w, y0 + 0.40f * h, 0.12f * w, 0.12f * h));
    g.FillRectangle(&b, RectF(x0 + 0.44f * w, y0 + 0.40f * h, 0.12f * w, 0.12f * h));
    g.FillRectangle(&b, RectF(x0 + 0.68f * w, y0 + 0.40f * h, 0.12f * w, 0.12f * h));
}

// 任务栏卡图标（设计稿：蓝色圆角矩形 + 白色内窗 + 两点）
void DcTaskbarTileIcon(HDC dc, RECT r, COLORREF c) {
    c = Accentize(c);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    REAL x0 = (REAL)r.left, y0 = (REAL)r.top;
    REAL w = (REAL)(r.right - r.left), h = (REAL)(r.bottom - r.top);
    SolidBrush b(Gc(c));
    GraphicsPath path;
    RectF rf(x0, y0 + 0.10f * h, w, 0.80f * h);
    REAL d = 0.22f * h;
    path.AddArc(rf.X, rf.Y, d, d, 180, 90);
    path.AddArc(rf.X + rf.Width - d, rf.Y, d, d, 270, 90);
    path.AddArc(rf.X + rf.Width - d, rf.Y + rf.Height - d, d, d, 0, 90);
    path.AddArc(rf.X, rf.Y + rf.Height - d, d, d, 90, 90);
    path.CloseFigure();
    g.FillPath(&b, &path);
    SolidBrush wb(Color(255, 255, 255, 255));
    g.FillRectangle(&wb, RectF(x0 + 0.16f * w, y0 + 0.26f * h, 0.68f * w, 0.26f * h));
    g.FillEllipse(&wb, RectF(x0 + 0.24f * w, y0 + 0.64f * h, 0.10f * w, 0.10f * w));
    g.FillEllipse(&wb, RectF(x0 + 0.62f * w, y0 + 0.64f * h, 0.10f * w, 0.10f * w));
}
