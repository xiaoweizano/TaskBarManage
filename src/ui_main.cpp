// 主窗口：自定义标题栏 + 左导航 + 内容区路由。Win11 风格 GDI/GDI+ 自绘。
#include "app.h"
#include <dwmapi.h>
#include <gdiplus.h>
#include <vector>

using namespace Gdiplus;

static UINT g_msgTaskbarCreated = 0;
static bool g_tracking = false;

RECT g_rcNav = {}, g_rcTitle = {}, g_rcContent = {};

// ---------- 布局（逻辑像素常量） ----------
static const int TITLE_H = 84, NAV_W = 190, NAV_ITEM_H = 44;

static RECT RcTitle(const RECT& c)   { return {0, 0, c.right, Dpx(TITLE_H)}; }
static int NavW() { return Dpx(g_cfg.langEn ? 224 : NAV_W); } // 英文导航文案更长，导航栏加宽
static RECT RcNav(const RECT& c)     { return {0, Dpx(TITLE_H), NavW(), c.bottom}; }
static RECT RcContent(const RECT& c) { return {NavW(), Dpx(TITLE_H), c.right, c.bottom}; }

static RECT NavItemRect(int i, const RECT& navRc) {
    RECT r = {};
    r.left = navRc.left + Dpx(10);
    r.right = navRc.right - Dpx(10);
    r.top = navRc.top + Dpx(10) + i * (Dpx(NAV_ITEM_H) + Dpx(4));
    r.bottom = r.top + Dpx(NAV_ITEM_H);
    return r;
}

static RECT TitleBtnRect(const RECT& c, int id) {
    // 两行布局（设计稿 1.47× 换算）：第一行 − □ ×（右贴边，节距 48，行高 42）；第二行 齿轮 / ⓘ
    if (id == IDC_T_CLOSE) return { c.right - Dpx(48), 0, c.right, Dpx(42) };
    if (id == IDC_T_MAX)   return { c.right - Dpx(96), 0, c.right - Dpx(48), Dpx(42) };
    if (id == IDC_T_MIN)   return { c.right - Dpx(144), 0, c.right - Dpx(96), Dpx(42) };
    if (id == IDC_T_INFO)  return { c.right - Dpx(48), Dpx(42), c.right, Dpx(TITLE_H) };
    if (id == IDC_T_GEAR)  return { c.right - Dpx(96), Dpx(42), c.right - Dpx(48), Dpx(TITLE_H) };
    return RECT{};
}

static const int CAP_BTNS[] = {IDC_T_CLOSE, IDC_T_MAX, IDC_T_MIN, IDC_T_GEAR, IDC_T_INFO};

// ---------- 命中测试 ----------
static int FullHitTest(POINT pt) {
    RECT c;
    GetClientRect(g_hMain, &c);
    if (g_modal.active) return HotkeyModalHitTest(pt);
    if (g_titleModal.active) return TitleEditModalHitTest(pt);
    if (g_addRuleModal.active) return AddRuleModalHitTest(pt);
    if (g_logModal.active) return LogViewHitTest(pt);
    for (int id : CAP_BTNS) {
        RECT b = TitleBtnRect(c, id);
        if (PtInRect(&b, pt)) return id;
    }
    RECT nav = RcNav(c);
    if (PtInRect(&nav, pt)) {
        for (int i = 0; i < 8; i++) {
            RECT it = NavItemRect(i, nav);
            if (PtInRect(&it, pt)) return NAV_OVERVIEW + i;
        }
    }
    RECT ct = RcContent(c);
    if (PtInRect(&ct, pt)) return PagesHitTest(pt);
    return 0;
}

// ---------- 绘制（Win11 风格，按 docs/design/ui-reference.png） ----------
// 配色（按设计稿取样）
static const COLORREF C_TITLE_L = RGB(206, 220, 246);  // 标题栏渐变左（浅蓝 #CEDCF6）
static const COLORREF C_TITLE_R = RGB(170, 199, 250);  // 标题栏渐变右（#AAC7FA）
static const COLORREF C_BG_1 = RGB(214, 230, 253);     // 内容区底色起 #D6E6FD
static const COLORREF C_BG_2 = RGB(196, 216, 252);     // 内容区底色止 #C4D8FC
static const COLORREF C_NAV_1 = RGB(216, 231, 253);    // 导航渐变起 #D8E7FD
static const COLORREF C_NAV_2 = RGB(209, 226, 253);    // 导航渐变止 #D1E2FD
static const COLORREF C_BLUE = RGB(60, 116, 247);      // 主蓝（链接 #3C74F7）
static const COLORREF C_TEXT = RGB(18, 28, 58);        // 主文字 #121C3A
static const COLORREF C_TEXT2 = RGB(92, 102, 140);     // 次文字 #5C668C

static void PaintCaptionGlyph(HDC dc, RECT r, int id, bool hover) {
    if (hover) {
        COLORREF bg = (id == IDC_T_CLOSE) ? RGB(232, 17, 35) : ThemeFill(RGB(228, 238, 254));
        HBRUSH b = CreateSolidBrush(bg);
        FillRect(dc, &r, b);
        DeleteObject(b);
    }
    int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2, s = Dpx(7);
    COLORREF col = (id == IDC_T_CLOSE && hover) ? RGB(255, 255, 255) : ThemeText(RGB(31, 42, 68));
    HPEN pen = CreatePen(PS_SOLID, 2, col); // 设计稿细线 1.5px（GDI 整数像素取 2）
    HGDIOBJ old = SelectObject(dc, pen);
    if (id == IDC_T_MIN) {
        MoveToEx(dc, cx - s, cy, NULL); LineTo(dc, cx + s, cy);
    } else if (id == IDC_T_MAX) {
        HBRUSH hollow = (HBRUSH)GetStockObject(NULL_BRUSH);
        HGDIOBJ ob = SelectObject(dc, hollow);
        Rectangle(dc, cx - s, cy - s, cx + s, cy + s);
        SelectObject(dc, ob);
    } else if (id == IDC_T_CLOSE) {
        MoveToEx(dc, cx - s, cy - s, NULL); LineTo(dc, cx + s, cy + s);
        MoveToEx(dc, cx + s, cy - s, NULL); LineTo(dc, cx - s, cy + s);
    }
    SelectObject(dc, old);
    DeleteObject(pen);
}

static void PaintTitle(HDC dc, const RECT& c) {
    RECT t = RcTitle(c);
    DcGradH(dc, t, C_TITLE_L, C_TITLE_R);

    // 左侧：蓝色圆角块内白色 Win11 四格 logo（设计稿 1.47×：56 Dpx，左边距 22）
    RECT ic = { Dpx(22), (t.bottom - Dpx(56)) / 2, Dpx(22) + Dpx(56), (t.bottom + Dpx(56)) / 2 };
    DcRoundRect(dc, ic, Dpx(20), RGB(78, 129, 252));
    RECT logo = { ic.left + Dpx(13), ic.top + Dpx(13), ic.right - Dpx(13), ic.bottom - Dpx(13) };
    DcWin11Logo(dc, logo, RGB(255, 255, 255), true);

    // 标题两行
    int tx = ic.right + Dpx(14);
    RECT r1 = { tx, t.top + Dpx(10), tx + Dpx(400), t.top + Dpx(44) };
    DcText(dc, APP_NAME, r1, Dpx(19), C_TEXT, true);
    RECT r2 = { tx, t.top + Dpx(44), tx + Dpx(500), t.top + Dpx(74) };
    DcText(dc, APP_DESC, r2, Dpx(14), RGB(74, 96, 134));

    // 右侧第二行：绿色「运行中」胶囊 + 齿轮 / i 图标按钮（纯图标，右贴边）
    RECT gear = TitleBtnRect(c, IDC_T_GEAR);
    int pw = Dpx(80);
    RECT pill = { gear.left - Dpx(8) - pw, Dpx(50),
                  gear.left - Dpx(8), Dpx(76) };
    DcRoundRect(dc, pill, Dpx(13), RGB(224, 242, 232));
    int dot = Dpx(8);
    int dcx = pill.left + Dpx(16);
    int dcy = (pill.top + pill.bottom) / 2;
    HBRUSH gb = CreateSolidBrush(RGB(46, 158, 94));
    RECT dr = { dcx - dot / 2, dcy - dot / 2, dcx + dot / 2, dcy + dot / 2 };
    HBRUSH ob = (HBRUSH)SelectObject(dc, gb);
    Ellipse(dc, dr.left, dr.top, dr.right, dr.bottom);
    SelectObject(dc, ob);
    DeleteObject(gb);
    RECT pt2 = { dcx + dot / 2 + Dpx(4), pill.top, pill.right - Dpx(4), pill.bottom };
    DcText(dc, L"运行中", pt2, Dpx(12), RGB(28, 92, 60), true);

    // 两枚竖向分隔线（齿轮 / ⓘ 边界）
    {
        HBRUSH db = CreateSolidBrush(ThemeFill(RGB(195, 212, 244)));
        RECT d1 = { c.right - Dpx(96), Dpx(48), c.right - Dpx(95), Dpx(78) };
        RECT d2 = { c.right - Dpx(48), Dpx(48), c.right - Dpx(47), Dpx(78) };
        FillRect(dc, &d1, db);
        FillRect(dc, &d2, db);
        DeleteObject(db);
    }

    for (int id : {IDC_T_GEAR, IDC_T_INFO}) {
        RECT b = TitleBtnRect(c, id);
        int cx = (b.left + b.right) / 2, cy = (b.top + b.bottom) / 2;
        bool hov = g_hoverId == id;
        if (hov)
            DcRoundRect(dc, { cx - Dpx(16), cy - Dpx(16), cx + Dpx(16), cy + Dpx(16) },
                        Dpx(16), RGB(255, 255, 255));
        // F1：正方形图标区（之前被压成 16×10 糊块）
        int half = Dpx(11);
        RECT ir = { cx - half, cy - half, cx + half, cy + half };
        DcNavIcon(dc, ir, id == IDC_T_GEAR ? NAV_SETTINGS : NAV_ABOUT, RGB(43, 66, 112));
    }
    // 窗口按钮（最小化 / 最大化 / 关闭，第一行）
    for (int id : {IDC_T_MIN, IDC_T_MAX, IDC_T_CLOSE})
        PaintCaptionGlyph(dc, TitleBtnRect(c, id), id, g_hoverId == id);
}

static const wchar_t* NAV_NAMES[] = {
    L"概览", L"窗口管理", L"托盘管理", L"任务栏管理", L"图标管理", L"快捷键", L"设置", L"关于"
};

static void PaintNav(HDC dc, const RECT& c) {
    RECT nav = RcNav(c);
    // 导航背景：浅蓝竖向渐变（设计稿 #D8E7FD → #D1E2FD）
    DcGradV(dc, nav, C_NAV_1, C_NAV_2);
    for (int i = 0; i < 8; i++) {
        int id = NAV_OVERVIEW + i;
        RECT it = NavItemRect(i, nav);
        bool selected = (g_activePage == id);
        bool hover = (g_hoverId == id);
        if (selected) {
            DcRoundRect(dc, it, Dpx(10), RGB(184, 211, 253));  // #B8D3FD
            // F6：蓝条压住胶囊左缘（4 Dpx 宽、上下各缩进 8）
            RECT bar = { it.left - Dpx(2), it.top + Dpx(8), it.left + Dpx(2), it.bottom - Dpx(8) };
            DcRoundRect(dc, bar, Dpx(2), RGB(84, 134, 238));
        } else if (hover) {
            DcRoundRect(dc, it, Dpx(10), RGB(226, 238, 254));
        }
        COLORREF col = selected ? RGB(85, 134, 238) : RGB(43, 58, 86);
        RECT ir = { it.left + Dpx(26), it.top + Dpx(10), it.left + Dpx(48), it.bottom - Dpx(10) };
        DcNavIcon(dc, ir, id, col);
        RECT tr = { it.left + Dpx(74), it.top, it.right, it.bottom };
        DcText(dc, NAV_NAMES[i], tr, Dpx(g_cfg.langEn ? 14 : 16), selected ? RGB(60, 110, 230) : RGB(43, 58, 86), selected);
        if (g_focusId == id) { // U2 键盘焦点环
            RECT fr = it;
            InflateRect(&fr, Dpx(2), Dpx(2));
            DrawFocusRect(dc, &fr);
        }
    }
    // 底部横幅：浅玻璃渐变卡 + 叶片图标 + 蓝字（设计稿 100 mockup → 147 Dpx，底边距 18）
    RECT bn = { nav.left + Dpx(10), nav.bottom - Dpx(18) - Dpx(147),
                nav.right - Dpx(10), nav.bottom - Dpx(18) };
    DcRoundGradV(dc, bn, Dpx(12), RGB(214, 231, 254), RGB(165, 203, 252));
    // 三层极淡山峦（半透明白 + 一层蓝，clip 在圆角卡内）+ 底部蓝色水带
    {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        REAL x0 = (REAL)bn.left, y0 = (REAL)bn.top;
        REAL w = (REAL)(bn.right - bn.left), h = (REAL)(bn.bottom - bn.top);
        RectF crf(x0, y0, w, h);
        GraphicsPath clip;
        {
            REAL cd = (REAL)(Dpx(12) * 2);
            if (cd > crf.Width) cd = crf.Width;
            if (cd > crf.Height) cd = crf.Height;
            clip.AddArc(crf.X, crf.Y, cd, cd, 180, 90);
            clip.AddArc(crf.X + crf.Width - cd, crf.Y, cd, cd, 270, 90);
            clip.AddArc(crf.X + crf.Width - cd, crf.Y + crf.Height - cd, cd, cd, 0, 90);
            clip.AddArc(crf.X, crf.Y + crf.Height - cd, cd, cd, 90, 90);
            clip.CloseFigure();
        }
        g.SetClip(&clip);
        // 平滑山脊：过 [左边, p1, p2, p3, 右边] 五点画 Catmull-Rom 样条（→ 三次贝塞尔）
        auto ridge = [&](float b0, float p1x, float p1y, float p2x, float p2y, float p3x, float p3y,
                         float b1, Color col) {
            PointF q[5] = {
                PointF(x0,           y0 + b0 * h),
                PointF(x0 + p1x * w, y0 + p1y * h),
                PointF(x0 + p2x * w, y0 + p2y * h),
                PointF(x0 + p3x * w, y0 + p3y * h),
                PointF(x0 + w,       y0 + b1 * h),
            };
            GraphicsPath p;
            for (int i = 0; i < 4; i++) {
                PointF a = q[i], b = q[i + 1];
                PointF prev = i > 0 ? q[i - 1] : a;
                PointF next = i + 2 < 5 ? q[i + 2] : b;
                p.AddBezier(a,
                            PointF(a.X + (b.X - prev.X) / 6.0f, a.Y + (b.Y - prev.Y) / 6.0f),
                            PointF(b.X - (next.X - a.X) / 6.0f, b.Y - (next.Y - a.Y) / 6.0f),
                            b);
            }
            p.AddLine(q[4], PointF(x0 + w, y0 + h));
            p.AddLine(PointF(x0 + w, y0 + h), PointF(x0, y0 + h));
            p.CloseFigure();
            SolidBrush sb(col);
            g.FillPath(&sb, &p);
        };
        ridge(0.48f, 0.18f, 0.58f, 0.34f, 0.50f, 0.52f, 0.62f, 0.66f, Color(36, 255, 255, 255));
        ridge(0.60f, 0.22f, 0.70f, 0.44f, 0.60f, 0.66f, 0.72f, 0.80f, Color(64, 255, 255, 255));
        ridge(0.72f, 0.30f, 0.80f, 0.56f, 0.72f, 0.80f, 0.82f, 0.88f, Color(90, 170, 204, 253));
        RECT water = { bn.left, bn.bottom - Dpx(16), bn.right, bn.bottom };
        SolidBrush wb(Color(230, 143, 188, 249));
        g.FillRectangle(&wb, RectF((REAL)water.left, (REAL)water.top,
                                   (REAL)(water.right - water.left), (REAL)(water.bottom - water.top)));
        g.ResetClip();
    }
    RECT li = { bn.left + Dpx(16), bn.top + Dpx(26), bn.left + Dpx(42), bn.top + Dpx(52) };
    DcLeafIcon(dc, li, RGB(72, 190, 168));
    RECT b1 = { bn.left + Dpx(48), bn.top + Dpx(20), bn.right - Dpx(8), bn.top + Dpx(46) };
    DcText(dc, L"让桌面更清爽", b1, Dpx(14), RGB(60, 110, 230), true);
    RECT b2 = { bn.left + Dpx(48), bn.top + Dpx(44), bn.right - Dpx(8), bn.top + Dpx(70) };
    DcText(dc, L"专注更高效", b2, Dpx(14), RGB(60, 110, 230), true);
}

static void PaintAll(HDC dc, const RECT& c) {
    DcGradDiag(dc, c, C_BG_1, C_BG_2);   // 内容区浅蓝白底（#EEF2FD）
    PaintTitle(dc, c);
    PaintNav(dc, c);
    g_rcTitle = RcTitle(c);
    g_rcNav = RcNav(c);
    g_rcContent = RcContent(c);
    SaveDC(dc);
    IntersectClipRect(dc, g_rcContent.left, g_rcContent.top, g_rcContent.right, g_rcContent.bottom);
    PagesPaint(dc);
    RestoreDC(dc, -1);
    if (g_modal.active) HotkeyModalPaint(dc, c);
    if (g_titleModal.active) TitleEditModalPaint(dc, c);
    if (g_addRuleModal.active) AddRuleModalPaint(dc, c);
    if (g_logModal.active) LogViewPaint(dc, c);
    // 启发式：纯图标按钮的 hover 提示（tooltip）
    if (!g_modal.active && !g_titleModal.active && !g_addRuleModal.active && !g_logModal.active &&
        (g_hoverId == IDC_T_GEAR || g_hoverId == IDC_T_INFO)) {
        const wchar_t* tip = g_hoverId == IDC_T_GEAR ? L"设置" : L"关于";
        RECT b = TitleBtnRect(c, g_hoverId);
        int cx = (b.left + b.right) / 2;
        RECT tr = { cx - Dpx(22), Dpx(TITLE_H) + Dpx(4), cx + Dpx(22), Dpx(TITLE_H) + Dpx(28) };
        DcRoundRect(dc, tr, Dpx(6), RGB(40, 52, 76));
        DcText(dc, tip, tr, Dpx(12), RGB(255, 255, 255), false, DT_CENTER);
    }
}

// ---------- 键盘焦点模型（U2） ----------
int g_focusId = 0; // 当前键盘焦点控件 id（0 = 无）

static std::vector<int> FocusableIds() {
    std::vector<int> v;
    for (int i = 0; i < 8; i++) v.push_back(NAV_OVERVIEW + i);
    switch (g_activePage) {
    case NAV_OVERVIEW:
        for (int i = 0; i < 3; i++) v.push_back(IDC_O_STAT_BASE + i);
        v.push_back(IDC_O_RULES_LINK);
        for (int i = 0; i < WinsCount() && i < 16; i++)
            if (WinRuleOn(i)) v.push_back(IDC_O_RULE_TOGGLE_BASE + i);
        v.push_back(IDC_O_TRAY_LINK);
        v.push_back(IDC_O_TSB_LINK);
        v.push_back(IDC_O_TSB_AUTOHIDE);
        v.push_back(IDC_O_TSB_TMPHIDE);
        v.push_back(IDC_O_HIDE_ICONS);
        v.push_back(IDC_O_HIDE_TASKBAR);
        v.push_back(IDC_O_AUTOSTART);
        v.push_back(IDC_O_UPDATE);
        break;
    case NAV_WINDOWS:
        for (int i = 0; i < WinsCount() && i < 64; i++) v.push_back(IDC_WIN_BASE + i);
        v.push_back(IDC_WIN_ADD);
        v.push_back(IDC_WIN_IMPORT);
        v.push_back(IDC_WIN_EXPORT);
        v.push_back(IDC_WIN_REFRESH);
        break;
    case NAV_ICONS:
        for (int i = 0; i < IconsCount() && i < 60; i++) v.push_back(IDC_ICON_BASE + i);
        v.push_back(IDC_ICON_SHOWALL);
        v.push_back(IDC_ICON_HIDEALL);
        v.push_back(IDC_ICON_REFRESH);
        break;
    case NAV_HOTKEYS:
        v.push_back(IDC_HK_TOGGLE_CHG);
        v.push_back(IDC_HK_SHOW_CHG);
        break;
    case NAV_SETTINGS:
        v.push_back(IDC_S_CLOSEACT);
        v.push_back(IDC_S_STARTMIN);
        v.push_back(IDC_S_LOG);
        v.push_back(IDC_S_STRIPMODE);
        v.push_back(IDC_S_LANG);
        v.push_back(IDC_S_UPDSTART);
        v.push_back(IDC_S_FULLSCREEN);
        v.push_back(IDC_S_DARK);
        v.push_back(IDC_S_ACCENT);
        v.push_back(IDC_S_IMPORT);
        v.push_back(IDC_S_EXPORT);
        v.push_back(IDC_S_RESET);
        v.push_back(IDC_S_EXIT);
        break;
    case NAV_TASKBAR:
        v.push_back(IDC_TB_AUTOHIDE);
        break;
    default:
        break;
    }
    return v;
}

static void FocusTab(bool back) {
    std::vector<int> v = FocusableIds();
    if (v.empty()) return;
    int cur = -1;
    for (int i = 0; i < (int)v.size(); i++) if (v[i] == g_focusId) { cur = i; break; }
    int next = back ? (cur <= 0 ? (int)v.size() - 1 : cur - 1)
                    : (cur + 1) % (int)v.size();
    g_focusId = v[next];
    MainWindowRepaint();
}

static void FocusActivate(HWND hwnd) {
    if (!g_focusId) return;
    if (g_focusId >= NAV_OVERVIEW && g_focusId <= NAV_ABOUT) {
        g_activePage = g_focusId;
        InvalidateRect(hwnd, NULL, FALSE);
    } else {
        PagesClick(g_focusId);
    }
}

// ---------- 窗口过程 ----------
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCCALCSIZE:
        // 始终让客户端占满整窗（自定义标题栏）。wp==FALSE 时也不能落 DefWindowProc：
        // 首次显示时系统会用 wp==FALSE 重算非客户区，落回默认实现会把系统标题栏补回来。
        if (wp && IsZoomed(hwnd)) {
            NCCALCSIZE_PARAMS* ncp = (NCCALCSIZE_PARAMS*)lp;
            ncp->rgrc[0].left += 8;
            ncp->rgrc[0].top += 8;
            ncp->rgrc[0].right -= 8;
            ncp->rgrc[0].bottom -= 8;
        }
        return 0;

    case WM_NCHITTEST: {
        LRESULT ht = DefWindowProcW(hwnd, msg, wp, lp);
        if (ht != HTCLIENT) return ht;
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd, &pt);
        RECT c;
        GetClientRect(hwnd, &c);
        if (pt.y < RcTitle(c).bottom) {
            for (int id : CAP_BTNS) {
                RECT b = TitleBtnRect(c, id);
                if (PtInRect(&b, pt)) return HTCLIENT;
            }
            return HTCAPTION;
        }
        return HTCLIENT;
    }

    case WM_MOUSEMOVE: {
        if (!g_tracking) {
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&t);
            g_tracking = true;
        }
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int hit = FullHitTest(pt);
        if (hit != g_hoverId) {
            g_hoverId = hit;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        break;
    }

    case WM_MOUSELEAVE:
        g_tracking = false;
        if (g_hoverId) { g_hoverId = 0; InvalidateRect(hwnd, NULL, FALSE); }
        break;

    case WM_LBUTTONDOWN: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        int hit = FullHitTest(pt);
        if (g_titleModal.active) {
            // EDIT 子控件自行处理落在其上的点击；弹层其余区域由这里裁决
            if (hit != 0) TitleEditModalClose(hit == IDC_M_OK);
            break;
        }
        if (g_addRuleModal.active) {
            if (hit != 0) AddRuleModalClose(hit == IDC_M_OK);
            break;
        }
        if (g_logModal.active) {
            if (hit == IDC_LOG_CLEAR) PagesClick(IDC_LOG_CLEAR);
            else LogViewClose();                 // 点关闭按钮或遮罩空白 = 关闭
            break;
        }
        if (!hit) break;
        if (g_modal.active) {
            HotkeyModalClose(hit == IDC_M_OK); // 点遮罩空白 = 取消
            break;
        }
        switch (hit) {
        case IDC_T_MIN: ShowWindow(hwnd, SW_MINIMIZE); break;
        case IDC_T_MAX: ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE); break;
        case IDC_T_CLOSE: SendMessageW(hwnd, WM_CLOSE, 0, 0); break;
        case IDC_T_GEAR: g_activePage = NAV_SETTINGS; InvalidateRect(hwnd, NULL, FALSE); break;
        case IDC_T_INFO: g_activePage = NAV_ABOUT; InvalidateRect(hwnd, NULL, FALSE); break;
        default:
            if (hit >= NAV_OVERVIEW && hit <= NAV_ABOUT) {
                g_activePage = hit;
                InvalidateRect(hwnd, NULL, FALSE);
            } else {
                PagesClick(hit);
            }
            break;
        }
        break;
    }

    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (g_titleModal.active && TitleEditModalKey(wp)) return 0;
        if (g_addRuleModal.active && AddRuleModalKey(wp)) return 0;
        if (g_modal.active && HotkeyModalKey(wp)) return 0;
        if (g_logModal.active && LogViewKey(wp)) return 0;
        if (!g_titleModal.active && !g_addRuleModal.active && !g_modal.active && !g_logModal.active) {
            if (wp == VK_ESCAPE) { ShowWindow(hwnd, SW_HIDE); return 0; }   // Esc：主窗口收到托盘
            if (wp == 'F' && (GetKeyState(VK_CONTROL) & 0x8000)) {
                if (PagesFocusSearch()) return 0;                            // Ctrl+F：聚焦当前页搜索框
            }
        }
        // U2：键盘焦点模型（Tab/Shift+Tab 遍历，Enter/Space 激活）
        if (wp == VK_TAB) {
            FocusTab((GetKeyState(VK_SHIFT) & 0x8000) != 0);
            return 0;
        }
        if ((wp == VK_RETURN || wp == VK_SPACE) && g_focusId) {
            FocusActivate(hwnd);
            return 0;
        }
        break;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC wdc = BeginPaint(hwnd, &ps);
        RECT c;
        GetClientRect(hwnd, &c);
        if (c.right > 0 && c.bottom > 0) {
            HDC mem = CreateCompatibleDC(wdc);
            HBITMAP bmp = CreateCompatibleBitmap(wdc, c.right, c.bottom);
            HGDIOBJ old = SelectObject(mem, bmp);
            PaintAll(mem, c);
            BitBlt(wdc, 0, 0, c.right, c.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(bmp);
            DeleteDC(mem);
        }
        EndPaint(hwnd, &ps);
        break;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_TIMER:
        if (wp == 1) {
            AppsReapplyWindows(); // 名单内应用新弹出的窗口自动补藏
            FullscreenTick();     // 全屏应用自动隐藏（[General] FullscreenHide，默认关）
            WidgetTick();         // 悬浮窗：内存折线采样 + 规则计数刷新
            TrayUpdateTip();      // 托盘提示随状态刷新（有变化才发 NIM_MODIFY）
            if ((g_activePage == NAV_OVERVIEW || g_activePage == NAV_WINDOWS) &&
                !IsIconic(hwnd) && !g_modal.active)
                InvalidateRect(hwnd, NULL, FALSE); // 刷新内存占用 / 已隐藏窗口计数
        }
        break;

    case WM_COMMAND:
        if (PagesFilterCommand(wp)) return 0;   // 列表搜索框 EN_CHANGE
        switch (LOWORD(wp)) {
        case IDM_MENU_SHOWMAIN: MainWindowShow(); break;
        case IDM_MENU_OVERVIEW:   // 托盘菜单：打开概览页
            g_activePage = NAV_OVERVIEW;
            MainWindowShow();
            InvalidateRect(hwnd, NULL, FALSE);
            break;
        case IDM_MENU_SETTINGS:   // 托盘菜单：打开设置页
            g_activePage = NAV_SETTINGS;
            MainWindowShow();
            InvalidateRect(hwnd, NULL, FALSE);
            break;
        case IDM_MENU_ABOUT:      // 托盘菜单：打开关于页
            g_activePage = NAV_ABOUT;
            MainWindowShow();
            InvalidateRect(hwnd, NULL, FALSE);
            break;
        case IDM_MENU_TOGGLE:   ToggleAll(); break;
        case IDM_MENU_WIDGET:   // 托盘菜单：显示 / 隐藏任务栏条带 + 面板
            g_cfg.widget = !g_cfg.widget;
            ConfigSave();
            WidgetSyncState();
            break;
        case IDM_MENU_PAUSEWIN: TogglePauseAllRules(); break;
        case IDM_MENU_EXIT:     ExitAndRestore(); break;
        }
        break;

    case WM_HOTKEY:
        if (g_modal.active || g_titleModal.active || g_addRuleModal.active || g_logModal.active) break;
        if (wp == HOTKEY_TOGGLE) ToggleAll();
        else if (wp == HOTKEY_SHOWMAIN) MainWindowShow();
        break;

    case WM_APP_HK_TOGGLE: // 低级键盘钩子直达路径（双保险）
        if (!g_modal.active && !g_titleModal.active && !g_addRuleModal.active && !g_logModal.active) ToggleAll();
        break;

    case WM_APP_HK_SHOW:
        MainWindowShow();
        break;

    case WM_APP_TRAY: // 托盘图标交互：双击开主窗口，右键菜单（见 tray.cpp）
        TrayHandleMessage(hwnd, wp, lp);
        break;

    case WM_APP_UPDATE_AVAIL: // 静默检查更新：发现新版本 → 刷新概览胶囊
        InvalidateRect(hwnd, NULL, FALSE);
        break;

    case WM_APP_FS_CHECK:     // 前台窗口切换（全屏检测钩子）→ 立即检测一次
        FullscreenTick();
        break;

    case WM_CTLCOLOREDIT: {   // 搜索框 EDIT 子控件：深色主题时改深底浅字
        if (g_darkTheme) {
            HDC hdc = (HDC)wp;
            SetTextColor(hdc, RGB(232, 236, 246));
            SetBkColor(hdc, RGB(36, 44, 60));
            static HBRUSH s_editBrush = CreateSolidBrush(RGB(36, 44, 60));
            return (LRESULT)s_editBrush;
        }
        break;
    }

    case WM_ENDSESSION:
        // 还原不变式：关机前还原
        if (wp) {
            SetTaskbar(true);
            SetDesktopIcons(true);
            IconsRestoreAllFromMemory();
            WinsRestoreAll();
            g_hide.icons = g_hide.taskbar = false;
        }
        return 0;

    case WM_MOUSEWHEEL: {
        POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd, &pt);
        RECT c;
        GetClientRect(hwnd, &c);
        RECT ct = RcContent(c);
        if ((g_activePage == NAV_OVERVIEW || g_activePage == NAV_ICONS || g_activePage == NAV_WINDOWS) &&
            PtInRect(&ct, pt))
            PageScroll((short)HIWORD(wp));
        break;
    }

    case WM_GETMINMAXINFO: {
        MINMAXINFO* mmi = (MINMAXINFO*)lp;
        mmi->ptMinTrackSize.x = Dpx(960);
        mmi->ptMinTrackSize.y = Dpx(600);
        break;
    }

    case WM_DPICHANGED: {
        g_dpiScale = HIWORD(wp) / 96.0f;
        RECT* r = (RECT*)lp;
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(hwnd, NULL, FALSE);
        break;
    }

    case WM_CLOSE:
        // 注意：不能在处理 WM_CLOSE 后落到 DefWindowProcW——其默认行为是 DestroyWindow，
        // 会让「最小化到托盘」变成直接退出（进程秒退）。
        if (g_cfg.closeAction == CloseExit) ExitAndRestore();
        else ShowWindow(hwnd, SW_HIDE);
        return 0;

    case WM_DESTROY:
        RemoveKeyHook();
        RemoveWinEventHook();
        RemoveFullscreenHook();
        UnregisterAppHotkeys(hwnd);
        KillTimer(hwnd, 1);
        WidgetDestroy();
        PostQuitMessage(0);
        break;

    default:
        if (g_msgTaskbarCreated && msg == g_msgTaskbarCreated) {
            // explorer 重启：托盘图标重注册；任务栏隐藏态与图标级隐藏重新应用（还原不变式路径 5）
            TrayRemove();
            TrayAdd(hwnd);
            if (g_hide.taskbar) SetTaskbar(false);
            IconsReapplyHidden();
            MainWindowRepaint();
            WidgetSyncState(); // 任务栏/工作区可能变化：悬浮窗重新归位
        } else if (msg == WM_SETTINGCHANGE) {
            WidgetSyncState(); // 工作区变化（任务栏位置 / 自动隐藏等）：悬浮窗重新归位
            ThemeSync();       // 系统浅色/深色或强调色切换（主题「跟随系统」）：重新取色
            MainWindowRepaint();
        } else if (g_msgShowMain && msg == g_msgShowMain) {
            MainWindowShow(); // 单实例：第二实例唤起
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// GetDpiForWindow/GetDpiForSystem 动态加载，规避旧 MinGW 头文件缺声明
static UINT GetWindowDpi(HWND h) {
    static auto fn = (UINT(WINAPI*)(HWND))GetProcAddress(GetModuleHandleW(L"user32.dll"),
                                                         "GetDpiForWindow");
    return fn ? fn(h) : 96;
}
static UINT GetSystemDpi() {
    static auto fn = (UINT(WINAPI*)())GetProcAddress(GetModuleHandleW(L"user32.dll"),
                                                     "GetDpiForSystem");
    return fn ? fn() : 96;
}

bool MainWindowCreate(HINSTANCE hInst) {
    g_msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    // 任务栏 / Alt+Tab / 窗口图标：exe 资源里的应用图标（多尺寸 ico）
    wc.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.lpszClassName = APP_CLASS;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.style = CS_DBLCLKS;
    RegisterClassExW(&wc);

    g_dpiScale = GetSystemDpi() / 96.0f;
    if (g_dpiOverride > 0) g_dpiScale = g_dpiOverride;   // 测试钩子 --dpi
    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN; // 排除 EDIT 子控件区域，避免双缓冲覆盖
    RECT r = {0, 0, Dpx(1080), Dpx(720)};
    AdjustWindowRect(&r, style, FALSE);
    wchar_t wtitle[128];
    swprintf_s(wtitle, L"%s - %s", APP_NAME, Tr(L"任务栏管理"));
    g_hMain = CreateWindowExW(0, APP_CLASS, wtitle, style,
                              CW_USEDEFAULT, CW_USEDEFAULT,
                              r.right - r.left, r.bottom - r.top,
                              NULL, NULL, hInst, NULL);
    if (!g_hMain) return false;

    UINT wDpi = GetWindowDpi(g_hMain);
    if (g_dpiOverride <= 0 && wDpi && wDpi != GetSystemDpi()) {
        g_dpiScale = wDpi / 96.0f;
        RECT r2 = {0, 0, Dpx(1080), Dpx(720)};
        AdjustWindowRect(&r2, style, FALSE);
        SetWindowPos(g_hMain, NULL, 0, 0, r2.right - r2.left, r2.bottom - r2.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    MARGINS m = {0, 0, 0, 1};
    DwmExtendFrameIntoClientArea(g_hMain, &m);
    SetTimer(g_hMain, 1, 1000, NULL);
    InstallKeyHook(g_hMain); // 热键双保险：低级钩子直达 + RegisterHotKey 兜底
    return true;
}

void MainWindowShow() {
    if (!g_hMain) return;
    ShowWindow(g_hMain, IsIconic(g_hMain) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(g_hMain);
}

void MainWindowRepaint() {
    if (g_hMain) InvalidateRect(g_hMain, NULL, FALSE);
}
