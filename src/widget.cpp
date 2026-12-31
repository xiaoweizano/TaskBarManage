// 任务栏常驻条 + 悬浮展开面板。
//  - 条带（任务栏 Shell_TrayWnd 的子窗口，嵌在托盘区域左侧的空白处）：
//      两行小字「隐藏 N / 内存 24M」，背景取任务栏实际像素色（看起来像任务栏的一部分）。
//      任务栏被隐藏（临时隐藏）时随父窗口一起消失；explorer 重启后重新挂接。
//  - 面板：鼠标悬停在条带上时在条带上方展开（原悬浮卡片）：内存占用大数字 + 近 60 秒折线、
//      三列统计、状态提示框 + 一键隐藏 / 立即还原、隐藏窗口最多的规则排行、底栏链接。
//      鼠标离开条带与面板后自动收起（150 ms 轮询）。
//  - 面板为分层窗口（UpdateLayeredWindow）：32bpp DIB 照常 GDI/GDI+ 绘制 → 按圆角矩形有向距离
//      做 alpha（圆角抗锯齿 + 轻投影）。
#include "app.h"
#include <gdiplus.h>
#include <psapi.h>
#include <cmath>
#include <climits>
#include <vector>
#include <algorithm>

using namespace Gdiplus;

namespace {

const COLORREF W_BLUE  = RGB(60, 116, 247);
const COLORREF W_TEXT  = RGB(18, 28, 58);
const COLORREF W_TEXT2 = RGB(92, 102, 140);
const COLORREF W_MUTED = RGB(170, 176, 186);
const COLORREF W_LINE  = RGB(230, 236, 247);

const int WW = 340;        // 面板卡片宽（Dpx）
const int WSP = 18;        // 面板投影外扩（Dpx）
const int WSPARK = 60;     // 折线点数（60 秒）
const int WMAXROWS = 4;    // 规则排行最多行数
const int SW = 56;         // 任务栏条带宽（Dpx，中文）；英文标签更长用 SW_EN
const int SW_EN = 92;
const int WID_BTN = 1, WID_MAIN = 2, WID_RULES = 3, WID_AUTOHIDE = 4, WID_STARTMIN = 5;

HINSTANCE g_hInst = NULL;
HWND  g_hWidget = NULL;    // 面板（分层顶层窗口）
// 任务栏条带：主任务栏 + 副屏任务栏（Shell_SecondaryTrayWnd）各一条，最多 4 条
const int MAXSTRIP = 4;
struct StripSlot { HWND hwnd = NULL; bool hover = false; bool track = false; };
StripSlot g_strip[MAXSTRIP];
int   g_panelStrip = 0;    // 面板当前锚定的条带下标
float g_mem[WSPARK] = {};
int   g_memN = 0, g_memPos = 0;
int   g_hover = 0;         // 面板内 hover：WID_*
bool  g_panelShown = false;
bool  g_tracking = false;

struct WgLayout {
    int  W, H;
    RECT btn, linkMain, linkRules, box, spark, links;
    RECT labAuto, tgAuto, labStart, tgStart;   // 快捷开关：自动隐藏 / 开机自启
    int  n;               // 排行行数
    int  idx[WMAXROWS];   // g_items 下标
    int  more;            // 其余规则条数
    int  ruleTotal;       // 开启中的规则总数
    int  maxCnt;
    bool hiddenAll;
};

static double MemMB() {
    PROCESS_MEMORY_COUNTERS pmc = {};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        return pmc.WorkingSetSize / 1048576.0;
    return 0;
}

static void SampleMem() {
    g_mem[g_memPos] = (float)MemMB();
    g_memPos = (g_memPos + 1) % WSPARK;
    if (g_memN < WSPARK) g_memN++;
}

static void BuildLayout(WgLayout& L) {
    L.W = Dpx(WW);
    L.hiddenAll = g_hide.icons && g_hide.taskbar;

    // 规则排行：开启中的规则按已隐藏窗口数降序
    std::vector<std::pair<int, int>> v;   // (已隐藏窗口数, g_items 下标)
    int total = 0, maxCnt = 0;
    for (int i = 0; i < WinsCount() && i < 64; i++) {
        if (!WinRuleOn(i)) continue;
        total++;
        int c = WinHiddenCount(i);
        if (c > maxCnt) maxCnt = c;
        v.push_back({c, i});
    }
    std::stable_sort(v.begin(), v.end(),
                     [](const std::pair<int, int>& a, const std::pair<int, int>& b) { return a.first > b.first; });
    L.ruleTotal = total;
    L.maxCnt = maxCnt;
    L.n = (int)v.size() < WMAXROWS ? (int)v.size() : WMAXROWS;
    for (int i = 0; i < L.n; i++) L.idx[i] = v[i].second;
    L.more = (int)v.size() - L.n;

    // 纵向布局（Dpx）
    int y = Dpx(14) + Dpx(26) + Dpx(8);          // 头部 14..40，hero 起 48
    L.spark = { L.W - Dpx(16) - Dpx(136), y + Dpx(6), L.W - Dpx(16), y + Dpx(6) + Dpx(42) };
    y += Dpx(56);                                 // hero 结束 104
    int statsTop = y + Dpx(4);                    // 108
    y = statsTop + Dpx(40);                       // 148
    int boxTop = y + Dpx(10);                     // 158
    L.box = { Dpx(16), boxTop, L.W - Dpx(16), boxTop + Dpx(66) };
    L.btn = { L.box.right - Dpx(12) - Dpx(88), boxTop + Dpx(18), L.box.right - Dpx(12), boxTop + Dpx(48) };
    y = L.box.bottom;                             // 224
    int div1 = y + Dpx(10);                       // 234
    int listHead = div1 + Dpx(8);                 // 242
    int rowsTop = listHead + Dpx(24);             // 266
    int rowsH = L.n * Dpx(40);
    if (L.n == 0) rowsH = Dpx(28);                // 空态一行
    if (L.more > 0) rowsH += Dpx(22);
    // 快捷开关行：自动隐藏任务栏 / 开机自启
    int quickTop = rowsTop + rowsH + Dpx(6);
    int lw2 = Dpx(g_cfg.langEn ? 64 : 52);
    L.labAuto = { Dpx(16), quickTop, Dpx(16) + lw2, quickTop + Dpx(34) };
    L.tgAuto  = { Dpx(16) + lw2 + Dpx(2), quickTop + Dpx(6), Dpx(16) + lw2 + Dpx(2) + Dpx(40), quickTop + Dpx(28) };
    int qx2 = Dpx(g_cfg.langEn ? 156 : 164);
    L.labStart = { qx2, quickTop, qx2 + lw2, quickTop + Dpx(34) };
    L.tgStart  = { qx2 + lw2 + Dpx(2), quickTop + Dpx(6), qx2 + lw2 + Dpx(2) + Dpx(40), quickTop + Dpx(28) };
    int div2 = quickTop + Dpx(34) + Dpx(6);
    int footTop = div2 + Dpx(6);
    L.links = { Dpx(16), footTop, L.W - Dpx(16), footTop + Dpx(36) };
    L.linkMain = { L.links.left, footTop, L.links.left + Dpx(g_cfg.langEn ? 130 : 110), footTop + Dpx(36) };
    L.linkRules = { L.links.right - Dpx(g_cfg.langEn ? 128 : 110), footTop, L.links.right, footTop + Dpx(36) };
    L.H = footTop + Dpx(36) + Dpx(8);
}

static int WgHit(const WgLayout& L, POINT p) {
    if (PtInRect(&L.btn, p)) return WID_BTN;
    if (PtInRect(&L.linkMain, p)) return WID_MAIN;
    if (PtInRect(&L.linkRules, p)) return WID_RULES;
    if (PtInRect(&L.labAuto, p) || PtInRect(&L.tgAuto, p)) return WID_AUTOHIDE;
    if (PtInRect(&L.labStart, p) || PtInRect(&L.tgStart, p)) return WID_STARTMIN;
    return 0;
}

static void FillLine(HDC dc, int x1, int y, int x2) {
    RECT r = { x1, y, x2, y + Dpx(1) };
    HBRUSH b = CreateSolidBrush(ThemeFill(W_LINE));
    FillRect(dc, &r, b);
    DeleteObject(b);
}

// 近 60 秒内存折线（面积 + 折线）
static void PaintSpark(HDC dc, RECT r) {
    if (g_memN < 2) return;
    float mn = g_mem[0], mx = g_mem[0];
    for (int i = 0; i < g_memN; i++) {
        float v = g_mem[(g_memPos - g_memN + i + WSPARK * 2) % WSPARK];
        if (v < mn) mn = v;
        if (v > mx) mx = v;
    }
    if (mx - mn < 1.0f) { float mid = (mx + mn) / 2; mn = mid - 0.5f; mx = mid + 0.5f; }
    float span = mx - mn;
    std::vector<PointF> pts(g_memN);
    for (int i = 0; i < g_memN; i++) {
        float v = g_mem[(g_memPos - g_memN + i + WSPARK * 2) % WSPARK];
        float x = (float)r.left + (float)(r.right - r.left) * (g_memN > 1 ? (float)i / (g_memN - 1) : 0);
        float y = (float)r.bottom - (v - mn) / span * (float)(r.bottom - r.top);
        pts[i] = PointF(x, y);
    }
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    GraphicsPath path;
    path.AddLines(pts.data(), g_memN);
    path.AddLine(pts[g_memN - 1].X, pts[g_memN - 1].Y, pts[g_memN - 1].X, (REAL)r.bottom);
    path.AddLine(pts[g_memN - 1].X, (REAL)r.bottom, pts[0].X, (REAL)r.bottom);
    path.CloseFigure();
    SolidBrush area(Color(44, 60, 116, 247));
    g.FillPath(&area, &path);
    Pen pen(Color(255, 60, 116, 247), 1.8f);
    g.DrawLines(&pen, pts.data(), g_memN);
}

static void PaintContent(HDC dc, const WgLayout& L) {
    // 卡片底（圆角，白色）
    DcRoundRect(dc, { 0, 0, L.W, L.H }, Dpx(16), RGB(255, 255, 255));

    // ---- 头部：logo + 名称 + 运行中胶囊 ----
    RECT ic = { Dpx(16), Dpx(12), Dpx(16) + Dpx(26), Dpx(12) + Dpx(26) };
    DcRoundRect(dc, ic, Dpx(8), RGB(78, 129, 252));
    RECT li = { ic.left + Dpx(6), ic.top + Dpx(6), ic.right - Dpx(6), ic.bottom - Dpx(6) };
    DcWin11Logo(dc, li, RGB(255, 255, 255), true);
    RECT tt = { ic.right + Dpx(10), Dpx(10), L.W - Dpx(g_cfg.langEn ? 104 : 94), Dpx(40) };
    DcText(dc, L"Taskbar Manager", tt, Dpx(15), W_TEXT, true);
    {
        RECT pill = { L.W - Dpx(16) - Dpx(g_cfg.langEn ? 82 : 70), Dpx(14), L.W - Dpx(16), Dpx(36) };
        DcRoundRect(dc, pill, Dpx(11), RGB(224, 242, 232));
        int dot = Dpx(7);
        int dcx = pill.left + Dpx(14), dcy = (pill.top + pill.bottom) / 2;
        HBRUSH gb = CreateSolidBrush(RGB(46, 158, 94));
        HBRUSH ob = (HBRUSH)SelectObject(dc, gb);
        Ellipse(dc, dcx - dot / 2, dcy - dot / 2, dcx + dot / 2, dcy + dot / 2);
        SelectObject(dc, ob);
        DeleteObject(gb);
        RECT pt2 = { dcx + dot / 2 + Dpx(4), pill.top, pill.right - Dpx(4), pill.bottom };
        DcText(dc, L"运行中", pt2, Dpx(11), RGB(28, 92, 60), true);
    }

    // ---- 主数字：内存占用 + 近 60 秒折线 ----
    {
        wchar_t big[32];
        swprintf_s(big, Tr(L"%.1f MB"), MemMB());
        RECT brc = { Dpx(16), Dpx(46), L.spark.left - Dpx(6), Dpx(82) };
        DcText(dc, big, brc, Dpx(26), W_TEXT, true);
        RECT lrc = { Dpx(16), Dpx(80), L.spark.left - Dpx(6), Dpx(102) };
        DcText(dc, L"内存占用", lrc, Dpx(12), W_TEXT2);
        PaintSpark(dc, L.spark);
    }

    // ---- 三列统计 ----
    {
        int colW = (L.W - Dpx(32)) / 3;
        int top = Dpx(108);
        const wchar_t* labels[3] = { L"隐藏窗口", L"桌面图标", L"任务栏" };
        wchar_t vals[3][24];
        swprintf_s(vals[0], Tr(L"%d 个"), WinsHiddenTotal());
        wcscpy_s(vals[1], g_hide.icons ? L"已隐藏" : L"正常显示");
        wcscpy_s(vals[2], g_hide.taskbar ? L"已隐藏" : L"正常显示");
        for (int i = 0; i < 3; i++) {
            int x = Dpx(16) + i * colW;
            RECT lr = { x, top, x + colW - Dpx(8), top + Dpx(18) };
            DcText(dc, labels[i], lr, Dpx(11), W_TEXT2);
            RECT vr = { x, top + Dpx(18), x + colW - Dpx(8), top + Dpx(40) };
            DcText(dc, vals[i], vr, Dpx(13), W_TEXT, true);
        }
    }

    // ---- 状态提示框 + 主操作按钮 ----
    {
        bool hid = L.hiddenAll;
        COLORREF bg = hid ? RGB(232, 240, 254) : RGB(234, 247, 240);
        COLORREF st = hid ? RGB(205, 222, 250) : RGB(203, 232, 215);
        DcRoundRect(dc, L.box, Dpx(10), bg, st, true);
        if (hid) {
            RECT cir = { L.box.left + Dpx(12), L.box.top + Dpx(12), L.box.left + Dpx(32), L.box.top + Dpx(32) };
            DcRoundRect(dc, cir, Dpx(10), RGB(59, 130, 246));
            RECT ir = { cir.left, cir.top, cir.right, cir.bottom };
            DcText(dc, L"i", ir, Dpx(13), RGB(255, 255, 255), true, DT_CENTER);
        } else {
            DcCheckCircle(dc, L.box.left + Dpx(22), L.box.top + Dpx(22), Dpx(10));
        }
        RECT t1 = { L.box.left + Dpx(42), L.box.top + Dpx(8), L.btn.left - Dpx(6), L.box.top + Dpx(30) };
        DcText(dc, hid ? L"临时隐藏已生效" : L"一切运行正常", t1, Dpx(13), W_TEXT, true);
        wchar_t hs[64], sub[128];
        HotkeyString(g_cfg.toggleMods, g_cfg.toggleVK, hs, 64);
        if (hid) swprintf_s(sub, Tr(L"按 %s 一键还原"), hs);
        else     swprintf_s(sub, Tr(L"按 %s 一键隐藏"), hs);
        RECT t2 = { L.box.left + Dpx(42), L.box.top + Dpx(30), L.btn.left - Dpx(8), L.box.top + Dpx(58) };
        DcText(dc, sub, t2, Dpx(12), W_TEXT2);
        bool bh = g_hover == WID_BTN;
        DcRoundRect(dc, L.btn, Dpx(8), bh ? RGB(36, 96, 232) : W_BLUE);
        DcText(dc, hid ? L"立即还原" : L"一键隐藏", L.btn, Dpx(13), RGB(255, 255, 255), true, DT_CENTER);
    }

    // ---- 分隔 + 规则排行 ----
    int div1 = L.box.bottom + Dpx(10);
    FillLine(dc, Dpx(16), div1, L.W - Dpx(16));
    int listHead = div1 + Dpx(8);
    DcText(dc, L"隐藏窗口最多的规则", { Dpx(16), listHead, L.W - Dpx(90), listHead + Dpx(22) },
           Dpx(12), W_TEXT2);
    DcText(dc, L"窗口", { L.W - Dpx(80), listHead, L.W - Dpx(16), listHead + Dpx(22) },
           Dpx(11), W_TEXT2, false, DT_RIGHT);
    int rowsTop = listHead + Dpx(24);
    for (int i = 0; i < L.n; i++) {
        int gi = L.idx[i];
        int ry = rowsTop + i * Dpx(40);
        HICON ic2 = WinIcon(gi);
        if (ic2) DrawIconEx(dc, Dpx(16), ry + Dpx(2), ic2, Dpx(18), Dpx(18), 0, NULL, DI_NORMAL);
        RECT nr = { Dpx(16) + Dpx(24), ry, L.W - Dpx(16) - Dpx(44), ry + Dpx(22) };
        DcText(dc, WinName(gi).c_str(), nr, Dpx(13), W_TEXT, false, DT_LEFT, true);
        wchar_t cbuf[16];
        swprintf_s(cbuf, Tr(L"%d"), WinHiddenCount(gi));
        RECT cr = { L.W - Dpx(16) - Dpx(40), ry, L.W - Dpx(16), ry + Dpx(22) };
        DcText(dc, cbuf, cr, Dpx(13), W_TEXT, true, DT_RIGHT);
        RECT trk = { Dpx(16) + Dpx(24), ry + Dpx(28), L.W - Dpx(16), ry + Dpx(31) };
        DcRoundRect(dc, trk, Dpx(2), RGB(230, 236, 247));
        if (L.maxCnt > 0) {
            int w = (int)((float)(trk.right - trk.left) * WinHiddenCount(gi) / L.maxCnt);
            if (w > 0) DcRoundRect(dc, { trk.left, trk.top, trk.left + w, trk.bottom }, Dpx(2), W_BLUE);
        }
    }
    if (L.n == 0) {
        RECT e = { Dpx(16), rowsTop, L.W - Dpx(16), rowsTop + Dpx(28) };
        DcText(dc, L"暂无生效规则", e, Dpx(12), W_MUTED);
    }
    if (L.more > 0) {
        int my = rowsTop + L.n * Dpx(40) + Dpx(2);
        wchar_t mb[48];
        swprintf_s(mb, Tr(L"其余 %d 条规则"), L.more);
        RECT mr = { Dpx(16), my, L.W - Dpx(16), my + Dpx(20) };
        DcText(dc, mb, mr, Dpx(12), W_MUTED);
    }

    // ---- 快捷开关：自动隐藏任务栏 / 开机自启 ----
    DcText(dc, L"自动隐藏", L.labAuto, Dpx(12), W_TEXT2);
    DcToggle(dc, L.tgAuto, TaskbarAutoHide(), g_hover == WID_AUTOHIDE);
    DcText(dc, L"开机自启", L.labStart, Dpx(12), W_TEXT2);
    DcToggle(dc, L.tgStart, g_cfg.autostart, g_hover == WID_STARTMIN);

    // ---- 底栏链接 ----
    int div2 = L.links.top - Dpx(12);
    FillLine(dc, Dpx(16), div2, L.W - Dpx(16));
    COLORREF cm = g_hover == WID_MAIN ? RGB(120, 165, 250) : W_BLUE;
    COLORREF cr2 = g_hover == WID_RULES ? RGB(120, 165, 250) : W_BLUE;
    DcText(dc, L"打开主窗口", L.linkMain, Dpx(13), cm, true, DT_LEFT);
    RECT lr = { L.linkRules.left, L.linkRules.top, L.linkRules.right - Dpx(18), L.linkRules.bottom };
    DcText(dc, L"管理规则", lr, Dpx(13), cr2, true, DT_RIGHT);
    DcArrowRight(dc, L.linkRules.right - Dpx(8), (L.linkRules.top + L.linkRules.bottom) / 2, Dpx(12), cr2);
}

// 面板渲染：DIB 绘制 → alpha（圆角抗锯齿 + 外投影）→ UpdateLayeredWindow（位置在条带上方）
static void RenderPanel() {
    if (!g_hWidget) return;
    WgLayout L;
    BuildLayout(L);
    const int pad = Dpx(WSP);
    int TW = L.W + pad * 2, TH = L.H + pad * 2;

    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = TW;
    bi.bmiHeader.biHeight = -TH;   // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = NULL;
    HBITMAP hbm = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!hbm) return;
    memset(bits, 0, (size_t)TW * TH * 4);
    HDC dc = CreateCompatibleDC(NULL);
    HGDIOBJ old = SelectObject(dc, hbm);

    int savedVp = SaveDC(dc);
    SetViewportOrgEx(dc, pad, pad, NULL);
    PaintContent(dc, L);
    RestoreDC(dc, savedVp);

    // alpha：卡片圆角抗锯齿（1px 覆盖）+ 外投影（按有向距离衰减）
    {
        const float rad = (float)Dpx(16);
        const float w = (float)L.W, h = (float)L.H;
        const float shadowSpan = (float)Dpx(14);
        const float shadowMax = 0.20f;
        DWORD* px = (DWORD*)bits;
        for (int y = 0; y < TH; y++) {
            for (int x = 0; x < TW; x++) {
                float fx = (float)x + 0.5f - (float)pad, fy = (float)y + 0.5f - (float)pad;
                float qx = fabsf(fx - w / 2) - (w / 2 - rad);
                float qy = fabsf(fy - h / 2) - (h / 2 - rad);
                float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
                float inner = (qx > qy ? qx : qy) < 0 ? (qx > qy ? qx : qy) : 0;
                float d = sqrtf(ox * ox + oy * oy) + inner - rad;   // <0 卡内
                DWORD c = px[y * TW + x];
                if (d < 0.5f) {
                    float cov = 0.5f - d;
                    if (cov < 0) cov = 0;
                    if (cov > 1) cov = 1;
                    BYTE bb = (BYTE)((c & 0xFF) * cov);
                    BYTE gg = (BYTE)(((c >> 8) & 0xFF) * cov);
                    BYTE rr = (BYTE)(((c >> 16) & 0xFF) * cov);
                    BYTE aa = (BYTE)(255 * cov);
                    px[y * TW + x] = (DWORD)bb | ((DWORD)gg << 8) | ((DWORD)rr << 16) | ((DWORD)aa << 24);
                } else {
                    float t = 1.0f - d / shadowSpan;
                    if (t > 0) {
                        float f = shadowMax * t * t;
                        BYTE aa = (BYTE)(255 * f);
                        BYTE bb = (BYTE)(48 * f), gg = (BYTE)(26 * f), rr = (BYTE)(18 * f);
                        px[y * TW + x] = (DWORD)bb | ((DWORD)gg << 8) | ((DWORD)rr << 16) | ((DWORD)aa << 24);
                    } else {
                        px[y * TW + x] = 0;
                    }
                }
            }
        }
    }

    // 位置：卡片右缘对齐条带右缘；底部任务栏时在条带上方，顶部任务栏时在条带下方（按条带所在显示器的工作区钳制）
    RECT sr = {};
    HWND sh = g_strip[g_panelStrip].hwnd;
    if (sh) GetWindowRect(sh, &sr);
    int scrH = GetSystemMetrics(SM_CYSCREEN);
    bool topBar = sr.top < scrH / 2;
    int posX = sr.right - L.W - pad;
    int posY = topBar ? (sr.bottom + Dpx(6) - pad) : (sr.top - Dpx(6) - L.H - pad);
    {
        POINT cpt = { (sr.left + sr.right) / 2, (sr.top + sr.bottom) / 2 };
        MONITORINFO mi = { sizeof(mi) };
        HMONITOR mon = MonitorFromPoint(cpt, MONITOR_DEFAULTTONEAREST);
        RECT wa = { 0, 0, GetSystemMetrics(SM_CXSCREEN), scrH };
        if (mon && GetMonitorInfoW(mon, &mi)) wa = mi.rcWork;
        if (posX + pad + L.W > wa.right) posX = wa.right - pad - L.W;
        if (posX + pad < wa.left) posX = wa.left - pad;
        if (posY + pad < wa.top) posY = wa.top - pad;
        if (posY + pad + L.H > wa.bottom) posY = wa.bottom - pad - L.H;
    }
    POINT ptDst = { posX, posY };
    SIZE sz = { TW, TH };
    POINT ptSrc = { 0, 0 };
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(g_hWidget, NULL, &ptDst, &sz, dc, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(dc, old);
    DeleteObject(hbm);
    DeleteDC(dc);
}

static void HidePanel() {
    if (!g_panelShown) return;
    g_panelShown = false;
    if (g_hWidget) ShowWindow(g_hWidget, SW_HIDE);
    for (int i = 0; i < MAXSTRIP; i++)
        if (g_strip[i].hwnd) KillTimer(g_strip[i].hwnd, 1);
}

// 鼠标离开所有条带与面板后收起（条带上的 150 ms 定时器调用）
static void CheckCursor() {
    POINT cp;
    GetCursorPos(&cp);
    for (int i = 0; i < MAXSTRIP; i++) {
        if (!g_strip[i].hwnd) continue;
        RECT sr = {};
        GetWindowRect(g_strip[i].hwnd, &sr);
        if (PtInRect(&sr, cp)) return;
    }
    RECT pr = {};
    if (g_hWidget) GetWindowRect(g_hWidget, &pr);
    if (PtInRect(&pr, cp)) return;
    HidePanel();
}

static void ShowPanel(int idx) {
    if (!g_hWidget) return;
    if (!g_cfg.widget || (g_hide.icons && g_hide.taskbar)) return;
    if (g_panelShown && g_panelStrip == idx) return;
    g_panelStrip = idx;
    RenderPanel();
    if (!g_panelShown) {
        ShowWindow(g_hWidget, SW_SHOWNOACTIVATE);
        g_panelShown = true;
        for (int i = 0; i < MAXSTRIP; i++)
            if (g_strip[i].hwnd) SetTimer(g_strip[i].hwnd, 1, 150, NULL);
    }
}

static void Activate(int hit) {
    if (hit == WID_BTN) {
        ToggleAll();
    } else if (hit == WID_MAIN) {
        MainWindowShow();
    } else if (hit == WID_RULES) {
        g_activePage = NAV_WINDOWS;
        MainWindowShow();
        if (g_hMain) InvalidateRect(g_hMain, NULL, FALSE);
    } else if (hit == WID_AUTOHIDE) {
        ToggleAutoHideUI();
    } else if (hit == WID_STARTMIN) {
        ToggleAutostartUI();
    }
}

// 面板窗口过程（仅 hover 高亮 + 点击）
static LRESULT CALLBACK PanelProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        WgLayout L;
        BuildLayout(L);
        POINT p = { pt.x - Dpx(WSP), pt.y - Dpx(WSP) };
        int h = WgHit(L, p);
        if (h != g_hover) { g_hover = h; RenderPanel(); }
        if (!g_tracking) {
            TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&t);
            g_tracking = true;
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_tracking = false;
        if (g_hover) { g_hover = 0; RenderPanel(); }
        return 0;
    case WM_LBUTTONUP: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        WgLayout L;
        BuildLayout(L);
        POINT p = { pt.x - Dpx(WSP), pt.y - Dpx(WSP) };
        Activate(WgHit(L, p));
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// 圆角矩形路径（GDI+）
static void WgRoundPath(GraphicsPath& p, const RectF& r, REAL rad) {
    REAL d = rad * 2;
    if (d > r.Width) d = r.Width;
    if (d > r.Height) d = r.Height;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
}

// 条带渲染（分层、透明底）：两行「彩色标签 + 亮色数值」，类似任务栏监视条的排版；
// 透明底所以不画底色块，明暗由「透过条带看到的任务栏像素」决定；hover 时加一层淡圆角底。
static void RenderStrip(int idx) {
    HWND h = g_strip[idx].hwnd;
    if (!h || !IsWindow(h)) return;
    RECT rc;
    GetClientRect(h, &rc);
    int W = rc.right, H = rc.bottom;
    if (W < 8 || H < 8) return;
    RECT wr;
    GetWindowRect(h, &wr);

    COLORREF bg = RGB(28, 40, 54);
    {
        HDC sdc = GetDC(NULL);
        if (sdc) {
            int rr[4], gg[4], bb[4], n = 0;
            for (int i = 0; i < 4; i++) {
                int x = wr.left + Dpx(2) + (i & 1) * Dpx(2);
                int y = wr.top + Dpx(2) + (i >> 1) * Dpx(2);
                COLORREF c = GetPixel(sdc, x, y);
                if (c == CLR_INVALID) continue;
                rr[n] = GetRValue(c); gg[n] = GetGValue(c); bb[n] = GetBValue(c);
                n++;
            }
            ReleaseDC(NULL, sdc);
            if (n) {
                std::sort(rr, rr + n); std::sort(gg, gg + n); std::sort(bb, bb + n);
                bg = RGB(rr[n / 2], gg[n / 2], bb[n / 2]);
            }
        }
    }
    int lum = (GetRValue(bg) * 299 + GetGValue(bg) * 587 + GetBValue(bg) * 114) / 1000;
    bool dark = lum < 130;
    bool hov = g_strip[idx].hover;
    Color cLab = dark ? (hov ? Color(255, 170, 204, 255) : Color(255, 126, 172, 255))
                      : (hov ? Color(255, 30, 78, 200) : Color(255, 60, 116, 247));
    Color cLab2 = dark ? (hov ? Color(255, 150, 228, 218) : Color(255, 108, 210, 195))
                       : (hov ? Color(255, 18, 136, 118) : Color(255, 28, 156, 136));
    Color cVal = dark ? Color(255, 244, 247, 253) : Color(255, 24, 34, 54);

    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = NULL;
    HBITMAP hbm = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!hbm) return;
    memset(bits, 0, (size_t)W * H * 4);
    HDC dc = CreateCompatibleDC(NULL);
    HGDIOBJ old = SelectObject(dc, hbm);
    {
        Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Graphics g(&bmp);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        // 分层窗口的命中测试按 alpha：全区域铺一层 alpha=1（肉眼不可见），否则透明处点击/悬停会穿透到任务栏
        {
            SolidBrush hit(Color(1, 0, 0, 0));
            g.FillRectangle(&hit, 0, 0, W, H);
        }
        if (hov) {
            GraphicsPath p;
            WgRoundPath(p, RectF((REAL)Dpx(3), (REAL)Dpx(3), (REAL)(W - Dpx(6)), (REAL)(H - Dpx(6))), (REAL)Dpx(6));
            SolidBrush hb(dark ? Color(26, 255, 255, 255) : Color(22, 0, 0, 0));
            g.FillPath(&hb, &p);
        }
        FontFamily famLab(L"Microsoft YaHei UI");   // 中文标签
        FontFamily famVal(L"Segoe UI");             // 数值：与系统任务栏数字同族
        const StringFormat* sf = StringFormat::GenericTypographic();
        wchar_t v1[24], v2[24];
        swprintf_s(v1, Tr(L"%d"), WinsHiddenTotal());
        swprintf_s(v2, Tr(L"%.0fM"), MemMB());
        const wchar_t* labs[2] = { Tr(L"隐藏"), Tr(L"内存") };
        const wchar_t* vals[2] = { v1, v2 };
        Color colLab[2] = { cLab, cLab2 };
        bool boldVal[2] = { true, false };
        // 条带内容可选（[General] StripMode）：0=隐藏+内存 1=仅隐藏 2=仅内存
        int sel[2], nRows = 0;
        if (g_cfg.stripMode != 2) sel[nRows++] = 0;
        if (g_cfg.stripMode != 1) sel[nRows++] = 1;
        if (nRows == 0) sel[nRows++] = 0;
        // 各行左缘对齐（整块在条带内居中）——中文标签小一档（12），数值（Segoe UI）13
        REAL pxLab = (REAL)Dpx(12);
        REAL pxVal = (REAL)Dpx(13);
        REAL gap = (REAL)Dpx(6);   // 中文标签与数值之间留一点间距
        Font fl(&famLab, pxLab, FontStyleRegular, UnitPixel);
        Font fv0(&famVal, pxVal, FontStyleBold, UnitPixel);
        Font fv1(&famVal, pxVal, FontStyleRegular, UnitPixel);
        RectF bl[2], bv[2];
        REAL maxW = 0;
        for (int k = 0; k < nRows; k++) {
            int i = sel[k];
            g.MeasureString(labs[i], -1, &fl, PointF(0, 0), sf, &bl[k]);
            g.MeasureString(vals[i], -1, &fv1, PointF(0, 0), sf, &bv[k]);
            REAL tw = bl[k].Width + gap + bv[k].Width;
            if (tw > maxW) maxW = tw;
        }
        REAL x0 = ((REAL)W - maxW) / 2;
        if (x0 < 0) x0 = 0;
        int lineH = H / nRows;
        for (int k = 0; k < nRows; k++) {
            int i = sel[k];
            Font* fv = boldVal[i] ? &fv0 : &fv1;
            REAL yLab = (REAL)(k * lineH) + ((REAL)lineH - bl[k].Height) / 2;
            REAL yVal = (REAL)(k * lineH) + ((REAL)lineH - bv[k].Height) / 2;
            SolidBrush b1(colLab[i]), b2(cVal);
            g.DrawString(labs[i], -1, &fl, PointF(x0, yLab), sf, &b1);
            g.DrawString(vals[i], -1, fv, PointF(x0 + bl[k].Width + gap, yVal), sf, &b2);
        }
    }

    POINT ptDst = { wr.left, wr.top };
    SIZE sz = { W, H };
    POINT ptSrc = { 0, 0 };
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(h, NULL, &ptDst, &sz, dc, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(dc, old);
    DeleteObject(hbm);
    DeleteDC(dc);
}

static LRESULT CALLBACK StripProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int idx = (int)(INT_PTR)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (idx < 0 || idx >= MAXSTRIP) idx = 0;
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {          // 分层窗口：重画 = UpdateLayeredWindow
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        RenderStrip(idx);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (!g_strip[idx].hover) { g_strip[idx].hover = true; RenderStrip(idx); }
        if (!g_panelShown || g_panelStrip != idx) ShowPanel(idx);
        if (!g_strip[idx].track) {
            TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&t);
            g_strip[idx].track = true;
        }
        return 0;
    case WM_MOUSELEAVE:
        g_strip[idx].track = false;
        if (g_strip[idx].hover) { g_strip[idx].hover = false; RenderStrip(idx); }
        return 0;
    case WM_TIMER:
        if (wp == 1) CheckCursor();
        return 0;
    case WM_LBUTTONUP:
        ShowPanel(idx);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// 条带窗口（每个任务栏一个槽：0 = 主任务栏，1.. = 副屏任务栏；被销毁后按需重建）
static void EnsureStrip(int idx) {
    HWND old = g_strip[idx].hwnd;
    if (old && IsWindow(old)) return;
    g_strip[idx].hwnd = NULL;
    g_strip[idx].hover = false;
    g_strip[idx].track = false;
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = StripProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = L"TaskbarManager_WidgetStrip";
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    RegisterClassExW(&wc);
    HWND h = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                             L"TaskbarManager_WidgetStrip", L"Taskbar Manager", WS_POPUP,
                             0, 0, 10, 10, NULL, NULL, g_hInst, NULL);
    if (h) SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)idx);
    g_strip[idx].hwnd = h;
}

// 把条带摆到任务栏：主任务栏（Shell_TrayWnd）+ 副屏任务栏（Shell_SecondaryTrayWnd）各一条；
// 顶层分层窗口（透明底），枚举该任务栏的直接子窗口找能放下条带的最靠右空位；
// 非横向任务栏 / 任务栏不可见或滑出屏幕时不显示。
static void PlaceStrip() {
    HWND tbs[MAXSTRIP] = {};
    int nTb = 0;
    HWND primary = FindWindowW(L"Shell_TrayWnd", NULL);
    if (primary) tbs[nTb++] = primary;
    HWND sec = NULL;
    while (nTb < MAXSTRIP && (sec = FindWindowExW(NULL, sec, L"Shell_SecondaryTrayWnd", NULL)) != NULL)
        tbs[nTb++] = sec;
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    for (int idx = 0; idx < MAXSTRIP; idx++) {
        EnsureStrip(idx);
        HWND sh = g_strip[idx].hwnd;
        if (!sh) continue;
        HWND tray = idx < nTb ? tbs[idx] : NULL;
        RECT tr = {};
        if (tray) GetWindowRect(tray, &tr);
        bool horizontal = tray && tr.right > tr.left && (tr.right - tr.left) > (tr.bottom - tr.top);
        bool tbHidden = !tray || !IsWindowVisible(tray) || tr.top >= screenH - Dpx(4) || tr.bottom <= Dpx(4);
        if (!horizontal || tbHidden) {           // 非横向任务栏 / 任务栏不可见：不显示
            if (IsWindowVisible(sh)) ShowWindow(sh, SW_HIDE);
            if (idx == g_panelStrip && g_panelShown) HidePanel();
            continue;
        }
        int W = Dpx(g_cfg.langEn ? SW_EN : SW), H = tr.bottom - tr.top;
        // 该任务栏的直接子窗口（排除自己）→ 找出能放下条带的空位，取最靠右的一处（贴着托盘/天气左侧）
        std::vector<RECT> sibs;
        HWND c = NULL;
        while ((c = FindWindowExW(tray, c, NULL, NULL)) != NULL) {
            if (c == sh || !IsWindowVisible(c)) continue;
            RECT r;
            if (!GetWindowRect(c, &r)) continue;
            if (r.bottom <= tr.top || r.top >= tr.bottom) continue;
            if (r.left < tr.left) r.left = tr.left;
            if (r.right > tr.right) r.right = tr.right;
            sibs.push_back(r);
        }
        std::sort(sibs.begin(), sibs.end(), [](const RECT& a, const RECT& b) { return a.left < b.left; });
        int need = W + Dpx(2);
        int gapL = -1, gapR = -1, bestL = -1, bestR = -1, bestW = 0;
        int pos = tr.left;
        for (auto& r : sibs) {
            if (r.left - pos >= need) { gapL = pos; gapR = r.left; }   // 记录空位（取最后一个 = 最靠右）
            else if (r.left - pos > bestW) { bestW = r.left - pos; bestL = pos; bestR = r.left; }
            if (r.right > pos) pos = r.right;
        }
        if (tr.right - pos >= need) { gapL = pos; gapR = tr.right; }
        else if (tr.right - pos > bestW) { bestW = tr.right - pos; bestL = pos; bestR = tr.right; }
        int left, right;
        if (gapR > gapL) {                      // 找到足够宽的空位：贴其右缘
            right = gapR - Dpx(2);
            left = right - W;
            if (left < gapL) left = gapL;
        } else if (bestR > bestL) {             // 都太窄：放在最宽的那段里
            left = bestL;
            right = left + W;
        } else {
            left = tr.right - W - Dpx(4);
            right = left + W;
            if (left < tr.left) left = tr.left;
        }

        // 已就位则不动（每秒 tick 会调用）
        RECT cur;
        GetWindowRect(sh, &cur);
        if (cur.left == left && cur.top == tr.top && cur.right - cur.left == W && cur.bottom - cur.top == H &&
            IsWindowVisible(sh))
            continue;
        SetWindowPos(sh, HWND_TOPMOST, left, tr.top, W, H, SWP_NOACTIVATE);
        RenderStrip(idx);
        ShowWindow(sh, SW_SHOWNOACTIVATE);
    }
}

} // namespace

void WidgetCreate(HINSTANCE hInst) {
    g_hInst = hInst;
    // 面板（分层顶层窗口，默认隐藏，悬停条带时展开）
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = PanelProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"TaskbarManager_Widget";
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    RegisterClassExW(&wc);
    g_hWidget = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                                L"TaskbarManager_Widget", L"Taskbar Manager", WS_POPUP,
                                0, 0, 10, 10, NULL, NULL, hInst, NULL);
    SampleMem();
    WinsRefreshList();
    WidgetSyncState();
}

void WidgetDestroy() {
    HidePanel();
    if (g_hWidget) {
        DestroyWindow(g_hWidget);
        g_hWidget = NULL;
    }
    for (int i = 0; i < MAXSTRIP; i++) {
        if (g_strip[i].hwnd && IsWindow(g_strip[i].hwnd)) DestroyWindow(g_strip[i].hwnd);
        g_strip[i].hwnd = NULL;
        g_strip[i].hover = false;
        g_strip[i].track = false;
    }
}

// 状态变化后：条带显隐 + 归位 + 重绘（面板只在悬停时出现）
void WidgetSyncState() {
    if (!g_hInst) return;
    bool hiddenAll = g_hide.icons && g_hide.taskbar;
    if (!g_cfg.widget || hiddenAll) {
        HidePanel();
        for (int i = 0; i < MAXSTRIP; i++)
            if (g_strip[i].hwnd && IsWindow(g_strip[i].hwnd)) ShowWindow(g_strip[i].hwnd, SW_HIDE);
        return;
    }
    PlaceStrip();
    bool any = false;
    for (int i = 0; i < MAXSTRIP; i++)
        if (g_strip[i].hwnd && IsWindowVisible(g_strip[i].hwnd)) { RenderStrip(i); any = true; }
    if (!any && g_panelShown) HidePanel(); // 非横向任务栏等：条带不可用时面板也不留
    if (g_panelShown) RenderPanel();
}

// 1s 定时：采样内存、条带位置/文字刷新、面板展开时重绘
void WidgetTick() {
    SampleMem();
    if (!g_hInst) return;
    bool hiddenAll = g_hide.icons && g_hide.taskbar;
    if (g_cfg.widget && !hiddenAll) {
        PlaceStrip();       // 任务栏布局随窗口数变化，每秒校正一次（无变化时不动）
        for (int i = 0; i < MAXSTRIP; i++)
            if (g_strip[i].hwnd && IsWindowVisible(g_strip[i].hwnd)) RenderStrip(i);
    }
    if (g_panelShown) RenderPanel();
}
