// 页面：概览 / 快捷键 / 设置 / 关于 + 模态弹层。
#include "app.h"
#include "ui_kit.h"
#include "ui_settings.h"
#include <commctrl.h>
#include <commdlg.h>
#include <gdiplus.h>
#include <psapi.h>
#include <stdio.h>
#include <vector>
#include <algorithm>

using namespace Gdiplus;

static const int PAD = 18, GAP = 18;

// 滚动量：概览页 = 整页滚动；窗口管理 / 图标管理 = 卡片内列表滚动
static int g_pageScroll = 0;
static int g_pageMaxScroll = 0;

// ---------- 页面公共版式（与概览页一致） ----------
// 内容列：限宽 800 Dpx 居中（与概览 LayoutOverview 同款）
static void ContentCol(const RECT& ct, int& x0, int& w) {
    int pad = Dpx(PAD);
    x0 = ct.left + pad;
    w = ct.right - ct.left - pad * 2;
    int maxW = Dpx(800);
    if (w > maxW) { x0 += (w - maxW) / 2; w = maxW; }
}

// ---------- 概览页（按 docs/design/ui-reference.png） ----------
static bool s_tsExpanded = true; // 任务栏设置卡展开态

struct OvLayout {
    RECT banner, stat[4], rulesCard, rulesHead, trayCard, tsCard, autoCard, updatePill;
    RECT rulesLink, trayLink, tsLink;
    RECT ruleRow[16], ruleToggle[16];
    int  ruleIdx[16];            // g_items 下标（仅收集开启中的规则）
    int  ruleN;
    RECT autoRow, tsbAuto, tsbTmp, tsbIcons, tsbTask;
};
static void LayoutOverview(OvLayout& L) {
    RECT ct = g_rcContent;
    int gap = Dpx(GAP);
    int x0, w;
    ContentCol(ct, x0, w); // 设计稿紧凑比例（543×1.47）：整页限宽居中
    int y = ct.top + Dpx(PAD);
    L.banner = { x0, y, x0 + w, y + Dpx(90) };
    y += Dpx(90) + gap;
    int sw = (w - gap * 3) / 4;
    for (int i = 0; i < 4; i++)
        L.stat[i] = { x0 + i * (sw + gap), y, x0 + i * (sw + gap) + sw, y + Dpx(85) };
    y += Dpx(85) + gap;
    // 只收集开启中的规则（候选程序全量列表在「窗口管理」页）
    L.ruleN = 0;
    for (int i = 0; i < WinsCount() && L.ruleN < 16; i++)
        if (WinRuleOn(i)) L.ruleIdx[L.ruleN++] = i;
    int bodyN = L.ruleN ? L.ruleN : 1; // 空态与 1 条规则同高，避免切换跳动
    L.rulesCard = { x0, y, x0 + w, y + Dpx(48) + bodyN * Dpx(52) + Dpx(12) };
    L.rulesHead = { x0, y, x0 + w, y + Dpx(48) };
    int lw = Dpx(g_cfg.langEn ? 168 : 110);
    L.rulesLink = { x0 + w - lw, y + Dpx(12), x0 + w - Dpx(16), y + Dpx(36) };
    for (int i = 0; i < L.ruleN; i++) {
        RECT row = { x0 + Dpx(12), y + Dpx(48) + i * Dpx(52), x0 + w - Dpx(12),
                     y + Dpx(48) + (i + 1) * Dpx(52) };
        L.ruleRow[i] = row;
        L.ruleToggle[i] = { row.right - Dpx(20) - Dpx(48),
                            row.top + (Dpx(52) - Dpx(26)) / 2,
                            row.right - Dpx(20),
                            row.top + (Dpx(52) - Dpx(26)) / 2 + Dpx(26) };
    }
    y = L.rulesCard.bottom + gap;
    int half = (w - gap) / 2;
    L.trayCard = { x0, y, x0 + half, y + Dpx(174) };
    L.tsCard = { x0 + half + gap, y, x0 + w, y + Dpx(174) };
    L.trayLink = { x0 + half - lw, y + Dpx(12), x0 + half - Dpx(16), y + Dpx(36) };
    L.tsLink = { x0 + w - Dpx(g_cfg.langEn ? 120 : 90), y + Dpx(12), x0 + w - Dpx(16), y + Dpx(36) };
    L.tsbAuto = { x0 + half + gap + Dpx(16), y + Dpx(52), x0 + w - Dpx(16), y + Dpx(76) };
    L.tsbTmp = { x0 + half + gap + Dpx(16), y + Dpx(82), x0 + w - Dpx(16), y + Dpx(106) };
    L.tsbIcons = { x0 + half + gap + Dpx(16), y + Dpx(116), x0 + w - Dpx(16), y + Dpx(142) };
    L.tsbTask = { x0 + half + gap + Dpx(16), y + Dpx(144), x0 + w - Dpx(16), y + Dpx(170) };
    y = L.trayCard.bottom + gap;
    int pillW = g_cfg.langEn ? 300 : (g_update.hasNew ? 230 : 174);
    L.updatePill = { x0 + w - Dpx(pillW), y, x0 + w, y + Dpx(60) };
    L.autoCard = { x0, y, L.updatePill.left - gap, y + Dpx(60) };
    L.autoRow = { L.autoCard.left, y, L.autoCard.right, y + Dpx(60) };
}

// 页面内容框：与概览内容块同列、同底（底边 = 概览最后一排卡片底边）
// 其余页面统一用这个边框作主卡片：翻页时卡片下沿对齐，不再出现「长长的一列」或大片留白
static RECT PageFrame(const RECT& ct) {
    int x0, w;
    ContentCol(ct, x0, w);
    OvLayout o;
    LayoutOverview(o);
    int bottom = o.autoCard.bottom;                 // 与概览内容底边对齐
    int maxBottom = ct.bottom - Dpx(PAD);           // 规则很多时概览自身会超窗，这里至少不越过可视区
    if (bottom > maxBottom) bottom = maxBottom;
    return { x0, ct.top + Dpx(PAD), x0 + w, bottom };
}

RECT UIPageFrame(const RECT& ct) { return PageFrame(ct); }

// 列表页的列表视口：卡片内、页头（48）与说明行（至 84）以下，到卡片底留 8 Dpx
static RECT ListView(const RECT& card) {
    return { card.left + Dpx(4), card.top + Dpx(84), card.right - Dpx(4), card.bottom - Dpx(8) };
}

// 列表滚动条指示：内容高于视口时在列表右缘画一枚细圆角滑块（位置随 g_pageScroll）
static void PaintListScrollbar(HDC dc, RECT list, int contentH) {
    int viewH = list.bottom - list.top;
    if (contentH <= viewH || viewH <= 0) return;
    int thumbH = viewH * viewH / contentH;
    if (thumbH < Dpx(28)) thumbH = Dpx(28);
    int maxScroll = contentH - viewH;
    int y = list.top + (viewH - thumbH) * g_pageScroll / (maxScroll > 0 ? maxScroll : 1);
    RECT bar = { list.right - Dpx(4), y, list.right, y + thumbH };
    DcRoundRect(dc, bar, Dpx(2), RGB(198, 209, 230));
}

// 统计卡：左彩色图标 + 主行大字 + 副行小标签 + 右 › 箭头
static void PaintStatCard2(HDC dc, RECT r, int kind, bool hover) {
    DcCard(dc, r);
    if (hover && kind < 3) DcRoundRect(dc, r, Dpx(12), RGB(255, 255, 255), RGB(150, 190, 245), TRUE);
    int cx = r.left + Dpx(36), cy = (r.top + r.bottom) / 2;
    switch (kind) {
    case 0: { RECT ir = { cx - Dpx(15), cy - Dpx(15), cx + Dpx(15), cy + Dpx(15) };
        DcWin11Logo(dc, ir, RGB(37, 99, 235)); break; }
    case 1: { RECT ir = { cx - Dpx(15), cy - Dpx(15), cx + Dpx(15), cy + Dpx(15) };
        DcBellFilled(dc, ir, RGB(59, 130, 246)); break; }
    case 2: { RECT ir = { cx - Dpx(15), cy - Dpx(15), cx + Dpx(15), cy + Dpx(15) };
        DcTaskbarTileIcon(dc, ir, RGB(59, 130, 246)); break; }
    case 3: { RECT ir = { cx - Dpx(16), cy - Dpx(16), cx + Dpx(16), cy + Dpx(16) };
        DcMemIcon(dc, ir); break; }
    }
    wchar_t line1[48] = L"", line2[48] = L"";
    switch (kind) {
    case 0: swprintf_s(line1, Tr(L"%d"), WinsHiddenTotal()); wcscpy_s(line2, g_cfg.langEn ? L"Hidden" : L"已隐藏窗口"); break;
    case 1: swprintf_s(line1, Tr(L"%d"), 0); wcscpy_s(line2, g_cfg.langEn ? L"Tray hidden" : L"托盘图标已隐藏"); break;
    case 2: wcscpy_s(line1, L"任务栏"); wcscpy_s(line2, IsTaskbarHidden() ? L"已隐藏" : L"正常显示"); break;
    case 3: wcscpy_s(line1, L"内存占用"); swprintf_s(line2, Tr(L"%.1f MB"), MemMB()); break;
    }
    // 设计稿：卡1/2 数字大在上、标签小在下；卡3/4 标签在上（常规），数值在下（加粗深色）
    bool titleTop = (kind >= 2);
    int tx = cx + Dpx(40);
    RECT t1 = { tx, cy - Dpx(24), r.right - Dpx(24), cy + Dpx(2) };
    RECT t2 = { tx, cy + Dpx(2), r.right - Dpx(24), cy + Dpx(28) };
    if (titleTop) {
        DcText(dc, line1, t1, Dpx(14), C_TEXT, false);
        DcText(dc, line2, t2, Dpx(16), C_TEXT, true);
    } else {
        DcText(dc, line1, t1, Dpx(24), C_TEXT, true);
        DcText(dc, line2, t2, Dpx(g_cfg.langEn ? 11 : 12), C_TEXT2, false, DT_LEFT, g_cfg.langEn);
    }
    // U1：内存卡不是导航目标，不画箭头（避免"到处可点"的误导）
    if (kind < 3) DcChevron(dc, r.right - Dpx(15), cy, Dpx(9), RGB(140, 152, 180));
}

static void PaintOverview(HDC dc) {
    OvLayout L;
    LayoutOverview(L);
    bool hiddenAny = g_hide.icons || g_hide.taskbar;

    // 状态横幅：左浅右蓝渐变玻璃卡 + 大勾 + 右侧 Win11 旗帜装饰
    DcRoundGradH(dc, L.banner, Dpx(12), RGB(212, 229, 253), RGB(178, 208, 252),
                 RGB(165, 198, 250), true);
    DcFlagDecor(dc, L.banner, 220);
    if (hiddenAny) {
        int ccx = L.banner.left + Dpx(54), ccy = (L.banner.top + L.banner.bottom) / 2;
        RECT ic = { ccx - Dpx(27), ccy - Dpx(27), ccx + Dpx(27), ccy + Dpx(27) };
        DcRoundRect(dc, ic, Dpx(27), RGB(59, 130, 246));
        RECT it = { ic.right - Dpx(13), ic.top + Dpx(12), ic.left + Dpx(13), ic.bottom - Dpx(12) };
        DcText(dc, L"i", it, Dpx(20), RGB(255, 255, 255), true, DT_CENTER);
        RECT t1 = { L.banner.left + Dpx(98), L.banner.top + Dpx(12), L.banner.right - Dpx(170), L.banner.top + Dpx(46) };
        DcText(dc, L"临时隐藏已生效", t1, Dpx(22), C_TEXT, true);
        wchar_t sub[128];
        wchar_t hs[64];
        HotkeyString(g_cfg.toggleMods, g_cfg.toggleVK, hs, 64);
        swprintf_s(sub, Tr(L"按 %s 或点击下方开关即可还原，一切显式退出都会自动还原。"), hs);
        RECT t2 = { L.banner.left + Dpx(98), L.banner.top + Dpx(50), L.banner.right - Dpx(170), L.banner.top + Dpx(76) };
        DcText(dc, sub, t2, Dpx(14), C_TEXT2);
    } else {
        DcCheckCircle(dc, L.banner.left + Dpx(54), (L.banner.top + L.banner.bottom) / 2, Dpx(27));
        RECT t1 = { L.banner.left + Dpx(98), L.banner.top + Dpx(12), L.banner.right - Dpx(170), L.banner.top + Dpx(46) };
        DcText(dc, L"一切运行正常", t1, Dpx(22), C_TEXT, true);
        RECT t2 = { L.banner.left + Dpx(98), L.banner.top + Dpx(50), L.banner.right - Dpx(170), L.banner.top + Dpx(76) };
        DcText(dc, L"任务栏管理已生效，享受更清爽的桌面体验吧！", t2, Dpx(14), C_TEXT2);
    }

    // 4 张统计卡
    for (int i = 0; i < 4; i++)
        PaintStatCard2(dc, L.stat[i], i, g_hoverId == IDC_O_STAT_BASE + i);

    // 窗口隐藏规则卡
    DcCard(dc, L.rulesCard);
    {
        RECT li = { L.rulesCard.left + Dpx(16), L.rulesHead.top + Dpx(13),
                    L.rulesCard.left + Dpx(38), L.rulesHead.top + Dpx(35) };
        DcWin11Logo(dc, li, RGB(37, 99, 235));
        RECT t = { li.right + Dpx(10), L.rulesHead.top + Dpx(12), L.rulesLink.left - Dpx(12), L.rulesHead.top + Dpx(36) };
        DcText(dc, L"窗口隐藏规则", t, Dpx(17), C_TEXT, true);
        bool linkHover = g_hoverId == IDC_O_RULES_LINK;
        RECT linkText = { L.rulesLink.left, L.rulesLink.top, L.rulesLink.right - Dpx(18), L.rulesLink.bottom };
        DcText(dc, L"管理规则", linkText, Dpx(15), linkHover ? RGB(120, 165, 250) : C_BLUE, true, DT_RIGHT);
        DcArrowRight(dc, L.rulesLink.right - Dpx(8), (L.rulesLink.top + L.rulesLink.bottom) / 2, Dpx(13), C_BLUE);
        {   // 头部下分隔线
            RECT line = { L.rulesCard.left + Dpx(16), L.rulesHead.bottom - Dpx(4),
                          L.rulesCard.right - Dpx(16), L.rulesHead.bottom - Dpx(3) };
            HBRUSH lb = CreateSolidBrush(ThemeFill(RGB(222, 232, 250)));
            FillRect(dc, &line, lb);
            DeleteObject(lb);
        }
        int n = L.ruleN;
        for (int i = 0; i < n; i++) {
            int gi = L.ruleIdx[i];
            RECT row = L.ruleRow[i];
            bool rowHover = g_hoverId == IDC_O_RULE_TOGGLE_BASE + i || g_hoverId == IDC_O_RULES_LINK;
            if (rowHover) DcRoundRect(dc, row, Dpx(8), RGB(240, 246, 253));
            HICON ic = WinIcon(gi);
            if (ic) DrawIconEx(dc, row.left + Dpx(6), row.top + (Dpx(52) - Dpx(32)) / 2, ic, Dpx(32), Dpx(32), 0, NULL, DI_NORMAL);
            int rgt = Dpx(g_cfg.langEn ? 400 : 340);
            RECT nt = { row.left + Dpx(48), row.top + Dpx(4), row.right - rgt, row.top + Dpx(28) };
            DcText(dc, WinName(gi).c_str(), nt, Dpx(17), C_TEXT, true, DT_LEFT, true);
            const std::wstring& tf = WinTitle(gi);
            std::wstring sub = tf.empty() ? std::wstring(Tr(L"匹配该程序全部窗口"))
                              : std::wstring(Tr(L"标题含「")) + tf + Tr(L"」");
            RECT st = { row.left + Dpx(48), row.top + Dpx(28), row.right - rgt, row.bottom - Dpx(3) };
            DcText(dc, sub.c_str(), st, Dpx(12), C_TEXT2, false, DT_LEFT, true);
            // 右侧自右向左：开关 → 说明（130 Dpx 预算，9 字×14；英文放宽到 190）→ 竖线 → 胶囊（100 Dpx）
            RECT ds = { L.ruleToggle[i].left - Dpx(14) - Dpx(g_cfg.langEn ? 190 : 130), row.top,
                        L.ruleToggle[i].left - Dpx(14), row.bottom };
            RECT pill = { ds.left - Dpx(18) - Dpx(100),
                          row.top + (Dpx(52) - Dpx(30)) / 2,
                          ds.left - Dpx(18),
                          row.top + (Dpx(52) - Dpx(30)) / 2 + Dpx(30) };
            if (WinRuleOn(gi))
                DcPill(dc, pill, RGB(199, 239, 226), L"✓ 已启用", RGB(22, 138, 96));
            else
                DcPill(dc, pill, RGB(233, 238, 245), L"已停用", RGB(120, 132, 150));
            {   // 胶囊右侧竖分隔线（F10）
                RECT vline = { pill.right + Dpx(8), row.top + Dpx(14),
                               pill.right + Dpx(9), row.bottom - Dpx(14) };
                HBRUSH lb = CreateSolidBrush(ThemeFill(RGB(221, 231, 248)));
                FillRect(dc, &vline, lb);
                DeleteObject(lb);
            }
            int hid = WinHiddenCount(gi);
            wchar_t ds2[64];
            if (hid > 0) swprintf_s(ds2, Tr(L"已隐藏 %d 个窗口"), hid);
            else         swprintf_s(ds2, Tr(L"隐藏任务栏窗口按钮"));
            DcText(dc, ds2, ds, Dpx(g_cfg.langEn ? 13 : 14), C_TEXT2);
            DcToggle(dc, L.ruleToggle[i], WinRuleOn(gi), g_hoverId == IDC_O_RULE_TOGGLE_BASE + i);
        }
        if (n == 0) {
            RECT e = { L.rulesCard.left + Dpx(16), L.rulesHead.bottom + Dpx(8),
                       L.rulesCard.right - Dpx(16), L.rulesCard.bottom - Dpx(8) };
            DcText(dc, L"暂无生效规则 —— 点击「管理规则」前往添加", e, Dpx(13), C_TEXT2);
        }
    }

    // 托盘管理卡（半宽）
    DcCard(dc, L.trayCard);
    {
        RECT li = { L.trayCard.left + Dpx(16), L.trayCard.top + Dpx(13),
                    L.trayCard.left + Dpx(38), L.trayCard.top + Dpx(35) };
        DcBellFilled(dc, li, RGB(59, 130, 246));
        RECT t = { li.right + Dpx(10), L.trayCard.top + Dpx(12), L.trayLink.left - Dpx(12), L.trayCard.top + Dpx(36) };
        DcText(dc, L"托盘管理", t, Dpx(17), C_TEXT, true);
        bool linkHover = g_hoverId == IDC_O_TRAY_LINK;
        RECT trayText = { L.trayLink.left, L.trayLink.top, L.trayLink.right - Dpx(18), L.trayLink.bottom };
        DcText(dc, L"管理图标", trayText, Dpx(15), linkHover ? RGB(120, 165, 250) : C_BLUE, true, DT_RIGHT);
        DcArrowRight(dc, L.trayLink.right - Dpx(8), (L.trayLink.top + L.trayLink.bottom) / 2, Dpx(13), C_BLUE);
        {   // 头部下分隔线
            RECT line = { L.trayCard.left + Dpx(16), L.trayCard.top + Dpx(44),
                          L.trayCard.right - Dpx(16), L.trayCard.top + Dpx(45) };
            HBRUSH lb = CreateSolidBrush(ThemeFill(RGB(222, 232, 250)));
            FillRect(dc, &line, lb);
            DeleteObject(lb);
        }
        RECT body = { L.trayCard.left + Dpx(16), L.trayCard.top + Dpx(58),
                      L.trayCard.right - Dpx(16), L.trayCard.bottom - Dpx(10) };
        if (IsWin11())
            DcText(dc, L"独立管理外部程序的托盘图标显示。", body, Dpx(14), C_TEXT2);
        else
            DcTextMulti(dc, L"独立管理托盘图标需要 Windows 11；当前系统不支持。", body, Dpx(14), C_TEXT2);
    }

    // 任务栏设置卡（半宽）
    DcCard(dc, L.tsCard);
    {
        RECT li = { L.tsCard.left + Dpx(16), L.tsCard.top + Dpx(15),
                    L.tsCard.left + Dpx(36), L.tsCard.top + Dpx(33) };
        DcTaskbarTileIcon(dc, li, RGB(59, 130, 246));
        RECT t = { li.right + Dpx(10), L.tsCard.top + Dpx(12), L.tsLink.left - Dpx(12), L.tsCard.top + Dpx(36) };
        DcText(dc, L"任务栏设置", t, Dpx(17), C_TEXT, true);
        bool linkHover = g_hoverId == IDC_O_TSB_LINK;
        RECT tsText = { L.tsLink.left, L.tsLink.top, L.tsLink.right - Dpx(18), L.tsLink.bottom };
        DcText(dc, s_tsExpanded ? L"收起" : L"展开", tsText, Dpx(15),
               linkHover ? RGB(120, 165, 250) : C_BLUE, true, DT_RIGHT);
        if (s_tsExpanded)
            DcChevronUp(dc, L.tsLink.right - Dpx(8), (L.tsLink.top + L.tsLink.bottom) / 2, Dpx(9), C_BLUE);
        else
            DcChevron(dc, L.tsLink.right - Dpx(8), (L.tsLink.top + L.tsLink.bottom) / 2, Dpx(9), C_BLUE);
        {   // 头部下分隔线
            RECT line = { L.tsCard.left + Dpx(16), L.tsCard.top + Dpx(44),
                          L.tsCard.right - Dpx(16), L.tsCard.top + Dpx(45) };
            HBRUSH lb = CreateSolidBrush(ThemeFill(RGB(222, 232, 250)));
            FillRect(dc, &line, lb);
            DeleteObject(lb);
        }
        if (s_tsExpanded) {
            wchar_t hs[64];
            HotkeyString(g_cfg.toggleMods, g_cfg.toggleVK, hs, 64);
            wchar_t tmp[96];
            swprintf_s(tmp, Tr(L"临时隐藏（快捷键：%s）"), hs);
            DcToggle(dc, { L.tsbAuto.right - Dpx(48), L.tsbAuto.top + Dpx(1),
                           L.tsbAuto.right, L.tsbAuto.bottom - Dpx(1) },
                     TaskbarAutoHide(), g_hoverId == IDC_O_TSB_AUTOHIDE);
            RECT ia = { L.tsbAuto.left, L.tsbAuto.top + Dpx(3), L.tsbAuto.left + Dpx(22), L.tsbAuto.bottom - Dpx(3) };
            DcMonitorIcon(dc, ia, RGB(70, 96, 140));
            DcText(dc, L"自动隐藏任务栏", { ia.right + Dpx(10), L.tsbAuto.top, L.tsbAuto.right - Dpx(56), L.tsbAuto.bottom },
                   Dpx(15), C_TEXT);
            DcToggle(dc, { L.tsbTmp.right - Dpx(48), L.tsbTmp.top + Dpx(1),
                           L.tsbTmp.right, L.tsbTmp.bottom - Dpx(1) },
                     hiddenAny, g_hoverId == IDC_O_TSB_TMPHIDE);
            RECT it2 = { L.tsbTmp.left, L.tsbTmp.top + Dpx(3), L.tsbTmp.left + Dpx(22), L.tsbTmp.bottom - Dpx(3) };
            DcKeyboardIcon(dc, it2, RGB(70, 96, 140));
            DcText(dc, tmp, { it2.right + Dpx(10), L.tsbTmp.top, L.tsbTmp.right - Dpx(56), L.tsbTmp.bottom },
                   Dpx(15), C_TEXT);
            // 细粒度开关：只隐藏桌面图标 / 只隐藏任务栏（与一键切换共享 g_hide）
            RECT fl = { L.tsCard.left + Dpx(16), L.tsCard.top + Dpx(110), L.tsCard.right - Dpx(16), L.tsCard.top + Dpx(111) };
            HBRUSH fb = CreateSolidBrush(ThemeFill(RGB(222, 232, 250)));
            FillRect(dc, &fl, fb);
            DeleteObject(fb);
            DcToggle(dc, { L.tsbIcons.right - Dpx(48), L.tsbIcons.top + Dpx(1), L.tsbIcons.right, L.tsbIcons.bottom - Dpx(1) },
                     g_hide.icons, g_hoverId == IDC_O_HIDE_ICONS);
            DcText(dc, L"隐藏桌面图标", { L.tsbIcons.left, L.tsbIcons.top, L.tsbIcons.right - Dpx(56), L.tsbIcons.bottom },
                   Dpx(14), C_TEXT);
            DcToggle(dc, { L.tsbTask.right - Dpx(48), L.tsbTask.top + Dpx(1), L.tsbTask.right, L.tsbTask.bottom - Dpx(1) },
                     g_hide.taskbar, g_hoverId == IDC_O_HIDE_TASKBAR);
            DcText(dc, L"隐藏任务栏", { L.tsbTask.left, L.tsbTask.top, L.tsbTask.right - Dpx(56), L.tsbTask.bottom },
                   Dpx(14), C_TEXT);
        }
    }

    // 自启动卡 + 检查更新
    DcCard(dc, L.autoCard);
    {
        RECT li = { L.autoCard.left + Dpx(14), L.autoCard.top + Dpx(16),
                    L.autoCard.left + Dpx(40), L.autoCard.top + Dpx(42) };
        DcRocketIcon(dc, li, RGB(45, 125, 250));
        RECT t1 = { li.right + Dpx(10), L.autoCard.top + Dpx(8), L.autoRow.right - Dpx(60), L.autoCard.top + Dpx(32) };
        DcText(dc, L"自启动设置", t1, Dpx(17), C_TEXT, true);
        RECT t2 = { li.right + Dpx(10), L.autoCard.top + Dpx(32), L.autoRow.right - Dpx(60), L.autoCard.bottom - Dpx(6) };
        DcText(dc, L"开机自动启动，随时为您服务", t2, Dpx(13), C_TEXT2);
        RECT tg = { L.autoCard.right - Dpx(16) - Dpx(48), (L.autoCard.top + L.autoCard.bottom) / 2 - Dpx(13),
                    L.autoCard.right - Dpx(16), (L.autoCard.top + L.autoCard.bottom) / 2 + Dpx(13) };
        DcToggle(dc, tg, g_cfg.autostart, g_hoverId == IDC_O_AUTOSTART);
    }
    DcCard(dc, L.updatePill);
    RECT uc = { L.updatePill.left + Dpx(16), (L.updatePill.top + L.updatePill.bottom) / 2 - Dpx(10),
                L.updatePill.left + Dpx(36), (L.updatePill.top + L.updatePill.bottom) / 2 + Dpx(10) };
    // ⟳ 圆弧箭头（带箭头头部，深海军蓝）
    {
        COLORREF ic = ThemeText(RGB(46, 63, 107));
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        Pen p(Color(255, GetRValue(ic), GetGValue(ic), GetBValue(ic)), 2.0f);
        RectF arcRc((REAL)uc.left, (REAL)uc.top, (REAL)(uc.right - uc.left), (REAL)(uc.bottom - uc.top));
        g.DrawArc(&p, arcRc, 30, 300);
        // 箭头头部（贴在弧尾）
        REAL cxm = arcRc.X + arcRc.Width / 2, cym = arcRc.Y + arcRc.Height / 2;
        REAL rx = arcRc.Width / 2, ry = arcRc.Height / 2;
        REAL ang = (30.0f + 300.0f) * 3.14159265f / 180.0f;
        PointF ep(cxm + rx * cosf(ang), cym + ry * sinf(ang));
        REAL txx = -sinf(ang), tyy = cosf(ang);      // 切线方向
        REAL nx = -tyy, ny = txx;                    // 法线
        PointF tip(ep.X + txx * 5.0f, ep.Y + tyy * 5.0f);
        PointF b1(ep.X - txx * 2.0f + nx * 4.0f, ep.Y - tyy * 2.0f + ny * 4.0f);
        PointF b2(ep.X - txx * 2.0f - nx * 4.0f, ep.Y - tyy * 2.0f - ny * 4.0f);
        PointF tri[3] = { tip, b1, b2 };
        SolidBrush hb(Color(255, GetRValue(ic), GetGValue(ic), GetBValue(ic)));
        g.FillPolygon(&hb, tri, 3);
    }
    // 标题文本框放宽（避免 4×15 Dpx 的「检查更新」末尾被裁）；版本号紧跟标题（gap ≈9 Dpx），不再贴右
    RECT ut = { uc.right + Dpx(8), L.updatePill.top, L.updatePill.right - Dpx(10), L.updatePill.bottom };
    if (g_update.hasNew) {
        // 静默检查发现新版本：胶囊显示「发现新版本 vX」，点击仍走手动检查（提示下载页）
        wchar_t up[96];
        swprintf_s(up, Tr(L"发现新版本 %s"), g_update.latest.c_str());
        DcText(dc, up, ut, Dpx(15), C_BLUE, true, DT_LEFT);
    } else {
        DcText(dc, L"检查更新", ut, Dpx(15), C_TEXT, true, DT_LEFT);
        RECT uv = { ut.left + Dpx(g_cfg.langEn ? 190 : 69), L.updatePill.top, L.updatePill.right - Dpx(10), L.updatePill.bottom };
        DcText(dc, APP_VERSION, uv, Dpx(13), C_TEXT2, false, DT_LEFT);
    }
}

static int HitOverview(POINT pt) {
    OvLayout L;
    LayoutOverview(L);
    // U1：仅前 3 张 KPI 卡可点（导航）；内存卡不参与点击
    for (int i = 0; i < 3; i++)
        if (PtInRect(&L.stat[i], pt)) return IDC_O_STAT_BASE + i;
    if (PtInRect(&L.rulesLink, pt)) return IDC_O_RULES_LINK;
    for (int i = 0; i < L.ruleN; i++) {
        if (PtInRect(&L.ruleToggle[i], pt)) return IDC_O_RULE_TOGGLE_BASE + L.ruleIdx[i];
        if (PtInRect(&L.ruleRow[i], pt)) return IDC_O_RULES_LINK;
    }
    if (PtInRect(&L.trayLink, pt)) return IDC_O_TRAY_LINK;
    if (PtInRect(&L.tsLink, pt)) return IDC_O_TSB_LINK;
    if (s_tsExpanded) {
        if (PtInRect(&L.tsbAuto, pt)) return IDC_O_TSB_AUTOHIDE;
        if (PtInRect(&L.tsbTmp, pt)) return IDC_O_TSB_TMPHIDE;
        if (PtInRect(&L.tsbIcons, pt)) return IDC_O_HIDE_ICONS;
        if (PtInRect(&L.tsbTask, pt)) return IDC_O_HIDE_TASKBAR;
    }
    if (PtInRect(&L.autoRow, pt)) return IDC_O_AUTOSTART;
    if (PtInRect(&L.updatePill, pt)) return IDC_O_UPDATE;
    return 0;
}

// ---------- 快捷键页 ----------
struct HkLayout {
    RECT card, disp[2], chg[2];
};
static void LayoutHotkeys(HkLayout& L) {
    L.card = PageFrame(g_rcContent);
    for (int i = 0; i < 2; i++) {
        int ry = L.card.top + Dpx(48) + i * Dpx(52);
        L.chg[i] = {L.card.right - Dpx(16) - Dpx(84), ry + Dpx(9), L.card.right - Dpx(16), ry + Dpx(43)};
        L.disp[i] = {L.chg[i].left - Dpx(12) - Dpx(140), L.chg[i].top, L.chg[i].left - Dpx(12), L.chg[i].bottom};
    }
}

static void PaintHotkeys(HDC dc) {
    HkLayout L;
    LayoutHotkeys(L);
    DcCard(dc, L.card);
    CardHeader(dc, L.card, 1, NAV_HOTKEYS, L"快捷键设置");
    const wchar_t* names[2] = {L"一键切换（临时隐藏 / 还原）", L"打开主窗口"};
    for (int i = 0; i < 2; i++) {
        RECT lt = {L.card.left + Dpx(16), L.disp[i].top, L.disp[i].left - Dpx(16), L.disp[i].bottom};
        DcText(dc, names[i], lt, Dpx(15), C_TEXT);
        bool hkOk = (i == 0) ? g_hkToggleOk : g_hkShowOk;
        if (!hkOk) {                                  // 注册失败（被其他程序占用）：行内红字提示
            RECT wr = {L.card.left + Dpx(16), L.disp[i].top, L.disp[i].left - Dpx(20), L.disp[i].bottom};
            DcText(dc, L"未注册（可能被其他程序占用）", wr, Dpx(12), RGB(229, 83, 75), false, DT_RIGHT);
        }
        wchar_t hs[64];
        if (i == 0) HotkeyString(g_cfg.toggleMods, g_cfg.toggleVK, hs, 64);
        else        HotkeyString(g_cfg.showMods, g_cfg.showVK, hs, 64);
        DcRoundRect(dc, L.disp[i], Dpx(8), RGB(240, 243, 248), RGB(200, 208, 220), TRUE);
        DcText(dc, hs, L.disp[i], Dpx(14), RGB(70, 74, 80), false, DT_CENTER);
        DrawButton(dc, L.chg[i], L"更改…", 0, g_hoverId == (i == 0 ? IDC_HK_TOGGLE_CHG : IDC_HK_SHOW_CHG));
    }
    RECT tip = {L.card.left + Dpx(16), L.card.top + Dpx(48) + Dpx(104),
                L.card.right - Dpx(16), L.card.top + Dpx(48) + Dpx(104) + Dpx(40)};
    DcTextMulti(dc, L"全局快捷键，主窗口收起后依然生效。若与其他程序冲突将无法注册，可点击「更改…」重新设置。",
                tip, Dpx(13), C_TEXT2);
}

static int HitHotkeys(POINT pt) {
    HkLayout L;
    LayoutHotkeys(L);
    for (int i = 0; i < 2; i++) {
        if (PtInRect(&L.chg[i], pt) || PtInRect(&L.disp[i], pt))
            return i == 0 ? IDC_HK_TOGGLE_CHG : IDC_HK_SHOW_CHG;
    }
    return 0;
}

// ---------- 列表搜索（图标管理 / 窗口管理）：真实 EDIT 子控件 + 视图索引 ----------
static HWND s_winFilterEdit = NULL, s_iconFilterEdit = NULL;
static std::wstring s_winFilter, s_iconFilter;
static std::vector<int> s_iconView;    // 图标管理页可见行 → 图标下标（已隐藏置顶）
static std::vector<int> s_winView;     // 窗口管理页可见行 → g_items 下标

static bool FilterMatch(const std::wstring& name, const std::wstring& f) {
    if (f.empty()) return true;
    std::wstring a = name, b = f;
    for (auto& c : a) c = (wchar_t)towlower(c);
    for (auto& c : b) c = (wchar_t)towlower(c);
    return a.find(b) != std::wstring::npos;
}
static void BuildIconView() {
    s_iconView.clear();
    int n = IconsCount();
    for (int pass = 0; pass < 2; pass++)            // 已隐藏置顶，各自保持原序
        for (int i = 0; i < n; i++) {
            if ((IconIsHidden(i) ? 0 : 1) != pass) continue;
            if (FilterMatch(IconName(i), s_iconFilter)) s_iconView.push_back(i);
        }
}
static void BuildWinView() {
    s_winView.clear();
    for (int pass = 0; pass < 2; pass++)            // 启用中的规则置顶，各自保持原序
        for (int i = 0; i < WinsCount() && i < 64; i++) {
            if ((WinRuleOn(i) ? 0 : 1) != pass) continue;
            if (FilterMatch(WinName(i), s_winFilter)) s_winView.push_back(i);
        }
}
static int IconViewCount() { return (int)s_iconView.size(); }
static int IconViewIdx(int r) { return s_iconView[r]; }
static int WinViewCount() { return (int)s_winView.size(); }
static int WinViewIdx(int r) { return s_winView[r]; }

// ---------- 搜索框：自绘圆角框 + 内部无边框 EDIT（只占左侧）+ 右侧清空 × ----------
static RECT FilterEditRect(const RECT& box) {
    return { box.left + Dpx(8), box.top + Dpx(3), box.right - Dpx(24), box.bottom - Dpx(3) };
}
static RECT FilterClearRect(const RECT& box) {
    return { box.right - Dpx(24), box.top, box.right, box.bottom };
}
static void PaintFilterBox(HDC dc, const RECT& box, bool hasText, bool hovClear) {
    DcRoundRect(dc, box, Dpx(8), RGB(255, 255, 255), RGB(200, 208, 220), TRUE);
    if (!hasText) return;
    int cx = box.right - Dpx(12), cy = (box.top + box.bottom) / 2, s = Dpx(4);
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen p(Color(255, hovClear ? 90 : 140, hovClear ? 102 : 152, hovClear ? 140 : 180), 1.6f);
    g.DrawLine(&p, cx - s, cy - s, cx + s, cy + s);
    g.DrawLine(&p, cx + s, cy - s, cx - s, cy + s);
}

// 搜索框 EDIT 子控件：Esc 清空；Tab 把焦点还给主窗口（走主窗口的键盘焦点模型）
static LRESULT CALLBACK FilterEditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                       UINT_PTR id, DWORD_PTR) {
    if (msg == WM_KEYDOWN) {
        if (wp == VK_ESCAPE) { SetWindowTextW(h, L""); return 0; }
        if (wp == VK_TAB) { SetFocus(g_hMain); return 0; }
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == L'\n' || wp == L'\t' || wp == 27)) return 0; // 不响铃
    return DefSubclassProc(h, msg, wp, lp);
}
static HWND EnsureFilterEdit(HWND& slot, int id, UINT_PTR subId, const RECT& box) {
    RECT rc = FilterEditRect(box);
    if (!slot) {
        // 无边框（外框由页面自绘圆角框），白底；提示文字用 cue banner（支持则显示）
        slot = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL,
                               rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                               g_hMain, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
        HFONT f = CreateFontW(-Dpx(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH, L"Microsoft YaHei UI");
        SendMessageW(slot, WM_SETFONT, (WPARAM)f, TRUE);
        SetWindowSubclass(slot, FilterEditProc, subId, 0);
#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER 0x1501
#endif
        SendMessageW(slot, EM_SETCUEBANNER, TRUE, (LPARAM)Tr(L"搜索…"));
    }
    SetWindowPos(slot, HWND_TOP, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, SWP_NOACTIVATE);
    return slot;
}

// ---------- 图标管理页 ----------
struct IcLayout {
    RECT card, refresh, showAll, hideAll, search;
};
static void LayoutIcons(IcLayout& L) {
    L.card = PageFrame(g_rcContent);   // 整幅卡片：底边与概览对齐，列表在卡片内滚动
    int lx = L.card.right - Dpx(16);
    L.refresh = HeaderLinkRect(lx, L.card.top, L"刷新", false);
    lx = L.refresh.left - Dpx(18);
    L.showAll = HeaderLinkRect(lx, L.card.top, L"全部显示", false);
    lx = L.showAll.left - Dpx(18);
    L.hideAll = HeaderLinkRect(lx, L.card.top, L"全部隐藏", false);
    L.search = { L.card.right - Dpx(16) - Dpx(190), L.card.top + Dpx(53), L.card.right - Dpx(16), L.card.top + Dpx(79) };
    BuildIconView();                   // 行视图（过滤 + 已隐藏置顶）随数据刷新
}
static RECT IconRowRect(RECT card, int i) {
    RECT r = card;
    r.left += Dpx(12);
    r.right -= Dpx(12);
    r.top = card.top + Dpx(84) + i * Dpx(44);
    r.bottom = r.top + Dpx(44);
    return r;
}
static void PaintIcons(HDC dc) {
    IcLayout L;
    LayoutIcons(L);
    DcCard(dc, L.card);
    CardHeader(dc, L.card, 1, NAV_ICONS, L"桌面图标");
    int n = IconsCount();
    int hiddenN = 0;
    for (int i = 0; i < n; i++) if (IconIsHidden(i)) hiddenN++;
    wchar_t cb[48];
    if (hiddenN > 0) swprintf_s(cb, Tr(L"共 %d 个，已隐藏 %d 个"), n, hiddenN);
    else             swprintf_s(cb, Tr(L"共 %d 个"), n);
    RECT cnt = {L.hideAll.left - Dpx(g_cfg.langEn ? 200 : 180), L.card.top, L.hideAll.left - Dpx(18), L.card.top + Dpx(48)};
    DcText(dc, cb, cnt, Dpx(13), C_TEXT2, false, DT_RIGHT);
    PaintHeaderLink(dc, L.showAll, L"全部显示", g_hoverId == IDC_ICON_SHOWALL, false);
    PaintHeaderLink(dc, L.hideAll, L"全部隐藏", g_hoverId == IDC_ICON_HIDEALL, false);
    PaintHeaderLink(dc, L.refresh, L"刷新", g_hoverId == IDC_ICON_REFRESH, false);
    PaintFilterBox(dc, L.search, !s_iconFilter.empty(), g_hoverId == IDC_ICON_FILTERCLR);
    // 语义说明：开关 = 隐藏桌面图标 + 任务栏按钮 + 应用窗口（应用继续运行）
    RECT hint = {L.card.left + Dpx(16), L.card.top + Dpx(48), L.search.left - Dpx(12), L.card.top + Dpx(90)};
    DcTextMulti(dc, L"开关开启 = 隐藏桌面图标、任务栏按钮与应用窗口；托盘图标 Win10 无法隐藏",
                hint, Dpx(13), C_TEXT2);
    if (n == 0) {
        RECT e = {L.card.left + Dpx(16), L.card.top + Dpx(86), L.card.right - Dpx(16), L.card.top + Dpx(114)};
        DcText(dc, L"未枚举到桌面图标，点击「刷新」重试", e, Dpx(13), C_TEXT2);
        return;
    }
    int vn = IconViewCount();
    if (vn == 0) {                     // 有图标但搜索无结果
        RECT e = {L.card.left + Dpx(16), L.card.top + Dpx(86), L.card.right - Dpx(16), L.card.top + Dpx(114)};
        DcText(dc, L"没有匹配的桌面图标", e, Dpx(13), C_TEXT2);
        return;
    }
    // 列表视口内滚动：裁剪到列表区，再按 g_pageScroll 偏移
    RECT list = ListView(L.card);
    int saved = SaveDC(dc);
    IntersectClipRect(dc, list.left, list.top, list.right, list.bottom);
    SetViewportOrgEx(dc, 0, -g_pageScroll, NULL);
    int gs = Dpx(24);
    for (int r = 0; r < vn; r++) {
        int i = IconViewIdx(r);
        RECT row = IconRowRect(L.card, r);
        if (row.bottom - g_pageScroll < list.top || row.top - g_pageScroll > list.bottom) continue;
        bool hid = IconIsHidden(i);
        bool hov = g_hoverId == IDC_ICON_BASE + i;
        if (hov) DcRoundRect(dc, row, Dpx(8), RGB(240, 246, 253));
        HICON glyph = IconGlyph(i);
        if (glyph)
            DrawIconEx(dc, row.left + Dpx(6), row.top + ((row.bottom - row.top) - gs) / 2, glyph,
                       gs, gs, 0, NULL, DI_NORMAL);
        int tx = row.left + Dpx(6) + gs + Dpx(12);
        RECT tg = {row.right - Dpx(20) - Dpx(48), row.top + (Dpx(44) - Dpx(26)) / 2,
                   row.right - Dpx(20), row.top + (Dpx(44) - Dpx(26)) / 2 + Dpx(26)};
        DcToggle(dc, tg, hid, hov);
        RECT tr = {tx, row.top, tg.left - Dpx(12), row.bottom};
        DcText(dc, IconName(i).c_str(), tr, Dpx(17),
               hid ? C_MUTED : C_TEXT, true, DT_LEFT, true);
    }
    RestoreDC(dc, saved);
    PaintListScrollbar(dc, list, vn * Dpx(44));
}
static int HitIcons(POINT pt) {
    IcLayout L;
    LayoutIcons(L);
    if (PtInRect(&L.refresh, pt)) return IDC_ICON_REFRESH;
    if (PtInRect(&L.showAll, pt)) return IDC_ICON_SHOWALL;
    if (PtInRect(&L.hideAll, pt)) return IDC_ICON_HIDEALL;
    { RECT fcr = FilterClearRect(L.search);
      if (!s_iconFilter.empty() && PtInRect(&fcr, pt)) return IDC_ICON_FILTERCLR; }
    RECT list = ListView(L.card);
    if (!PtInRect(&list, pt)) return 0;
    POINT q = { pt.x, pt.y + g_pageScroll };   // 列表内滚动 → 虚拟行坐标
    int vn = IconViewCount();
    for (int r = 0; r < vn; r++) {
        RECT row = IconRowRect(L.card, r);
        if (PtInRect(&row, q)) return IDC_ICON_BASE + IconViewIdx(r);
    }
    return 0;
}

// ---------- 窗口管理页（M2：隐藏规则 + 标题过滤 + 手动添加 + 导入导出） ----------
struct WinLayout {
    RECT card, refresh, importBtn, exportBtn, addBtn, allToggle, search;
};
static void LayoutWindows(WinLayout& L) {
    L.card = PageFrame(g_rcContent);   // 整幅卡片：底边与概览对齐，列表在卡片内滚动
    int lx = L.card.right - Dpx(16);
    L.refresh   = HeaderLinkRect(lx, L.card.top, L"刷新", false); lx = L.refresh.left - Dpx(18);
    L.exportBtn = HeaderLinkRect(lx, L.card.top, L"导出", false); lx = L.exportBtn.left - Dpx(18);
    L.importBtn = HeaderLinkRect(lx, L.card.top, L"导入", false); lx = L.importBtn.left - Dpx(18);
    L.addBtn    = HeaderLinkRect(lx, L.card.top, L"添加", false); lx = L.addBtn.left - Dpx(18);
    L.allToggle = HeaderLinkRect(lx, L.card.top, L"全部停用", false);   // 与「全部启用」同宽（4 字）
    L.search = { L.card.right - Dpx(16) - Dpx(190), L.card.top + Dpx(53), L.card.right - Dpx(16), L.card.top + Dpx(79) };
    BuildWinView();                    // 行视图（搜索过滤）随数据刷新
}
static RECT WinRowRect(RECT card, int i) {
    RECT r = card;
    r.left += Dpx(12);
    r.right -= Dpx(12);
    r.top = card.top + Dpx(84) + i * Dpx(52);
    r.bottom = r.top + Dpx(52);
    return r;
}
static RECT WinRemoveRect(RECT row) {   // 行内「移除」链接（开关左侧）
    RECT tg = {row.right - Dpx(20) - Dpx(48), row.top, row.right - Dpx(20), row.bottom};
    return { tg.left - Dpx(g_cfg.langEn ? 72 : 54), row.top, tg.left - Dpx(14), row.bottom };
}
static void PaintWindows(HDC dc) {
    WinLayout L;
    LayoutWindows(L);
    DcCard(dc, L.card);
    CardHeader(dc, L.card, 0, 0, L"窗口隐藏规则");
    int n = WinsCount();
    int ruleN = 0;
    for (int i = 0; i < n; i++) if (WinRuleOn(i)) ruleN++;
    wchar_t cb[80];
    if (ruleN > 0) swprintf_s(cb, Tr(L"规则 %d 条，已隐藏窗口 %d 个"), ruleN, WinsHiddenTotal());
    else           swprintf_s(cb, Tr(L"暂无生效规则"));
    RECT cnt = {L.allToggle.left - Dpx(g_cfg.langEn ? 280 : 220), L.card.top, L.allToggle.left - Dpx(16), L.card.top + Dpx(48)};
    DcText(dc, cb, cnt, Dpx(13), C_TEXT2, false, DT_RIGHT);
    PaintHeaderLink(dc, L.allToggle, ruleN > 0 ? L"全部停用" : L"全部启用", g_hoverId == IDC_WIN_ALLTOGGLE, false);
    PaintHeaderLink(dc, L.addBtn, L"添加", g_hoverId == IDC_WIN_ADD, false);
    PaintHeaderLink(dc, L.importBtn, L"导入", g_hoverId == IDC_WIN_IMPORT, false);
    PaintHeaderLink(dc, L.exportBtn, L"导出", g_hoverId == IDC_WIN_EXPORT, false);
    PaintHeaderLink(dc, L.refresh, L"刷新", g_hoverId == IDC_WIN_REFRESH, false);
    PaintFilterBox(dc, L.search, !s_winFilter.empty(), g_hoverId == IDC_WIN_FILTERCLR);
    RECT hint = {L.card.left + Dpx(16), L.card.top + Dpx(48), L.search.left - Dpx(12), L.card.top + Dpx(90)};
    DcTextMulti(dc, L"开关开启 = 隐藏该程序的窗口；点行设标题过滤；「添加」可输入程序名（支持 league* 通配）",
                hint, Dpx(13), C_TEXT2);
    if (n == 0) {
        RECT e = {L.card.left + Dpx(16), L.card.top + Dpx(86), L.card.right - Dpx(16), L.card.top + Dpx(114)};
        DcText(dc, L"未枚举到运行中的程序，点击「刷新」重试", e, Dpx(13), C_TEXT2);
        return;
    }
    int vn = WinViewCount();
    if (vn == 0) {                     // 有程序但搜索无结果
        RECT e = {L.card.left + Dpx(16), L.card.top + Dpx(86), L.card.right - Dpx(16), L.card.top + Dpx(114)};
        DcText(dc, L"没有匹配的程序或规则", e, Dpx(13), C_TEXT2);
        return;
    }
    // 列表视口内滚动：裁剪到列表区，再按 g_pageScroll 偏移
    RECT list = ListView(L.card);
    int saved = SaveDC(dc);
    IntersectClipRect(dc, list.left, list.top, list.right, list.bottom);
    SetViewportOrgEx(dc, 0, -g_pageScroll, NULL);
    for (int r = 0; r < vn; r++) {
        int i = WinViewIdx(r);
        RECT row = WinRowRect(L.card, r);
        if (row.bottom - g_pageScroll < list.top || row.top - g_pageScroll > list.bottom) continue;
        bool on = WinRuleOn(i);
        bool hover = g_hoverId == IDC_WIN_EDIT_BASE + i || g_hoverId == IDC_WIN_BASE + i ||
                     g_hoverId == IDC_WIN_REMOVE_BASE + i;
        if (hover) DcRoundRect(dc, row, Dpx(8), RGB(240, 246, 253)); // 行主体可点的悬停反馈
        RECT tg = {row.right - Dpx(20) - Dpx(48), row.top + (Dpx(52) - Dpx(26)) / 2,
                   row.right - Dpx(20), row.top + (Dpx(52) - Dpx(26)) / 2 + Dpx(26)};
        DcToggle(dc, tg, on, hover);
        HICON ic = WinIcon(i);
        int tx = row.left + Dpx(6);
        if (ic) {
            DrawIconEx(dc, row.left + Dpx(6), row.top + (Dpx(52) - Dpx(32)) / 2, ic,
                       Dpx(32), Dpx(32), 0, NULL, DI_NORMAL);
            tx = row.left + Dpx(48);
        }
        // 名称 + 副标题（与概览规则行同构）
        RECT nr = {tx, row.top + Dpx(4), row.right - Dpx(280), row.top + Dpx(28)};
        DcText(dc, WinName(i).c_str(), nr, Dpx(17), on ? C_TEXT : C_TEXT2, true, DT_LEFT, true);
        std::wstring title = WinTitle(i);
        std::wstring sub = title.empty() ? std::wstring(Tr(L"匹配该程序全部窗口"))
                                         : (std::wstring(Tr(L"标题含「")) + title + Tr(L"」"));
        RECT sr = {tx, row.top + Dpx(28), row.right - Dpx(280), row.bottom - Dpx(3)};
        DcText(dc, sub.c_str(), sr, Dpx(12), C_TEXT2, false, DT_LEFT, true);
        // 右侧状态（已隐藏 N 个窗口 / 等待窗口出现）→「移除」链接 → 开关
        RECT xr = WinRemoveRect(row);
        wchar_t st[48] = L"";
        int hid = WinHiddenCount(i);
        if (on && hid > 0) swprintf_s(st, Tr(L"已隐藏 %d 个窗口"), hid);
        else if (on)       wcscpy_s(st, L"等待窗口出现");
        if (st[0]) {
            RECT stRc = {tg.left - Dpx(220), row.top, xr.left - Dpx(10), row.bottom};
            DcText(dc, st, stRc, Dpx(14), C_TEXT2, false, DT_RIGHT);
        }
        COLORREF rc2 = (g_hoverId == IDC_WIN_REMOVE_BASE + i) ? RGB(120, 165, 250) : C_BLUE;
        DcText(dc, L"移除", xr, Dpx(13), rc2, true, DT_RIGHT);
    }
    RestoreDC(dc, saved);
    PaintListScrollbar(dc, list, vn * Dpx(52));
}
static int HitWindows(POINT pt) {
    WinLayout L;
    LayoutWindows(L);
    if (PtInRect(&L.refresh, pt)) return IDC_WIN_REFRESH;
    if (PtInRect(&L.exportBtn, pt)) return IDC_WIN_EXPORT;
    if (PtInRect(&L.importBtn, pt)) return IDC_WIN_IMPORT;
    if (PtInRect(&L.addBtn, pt)) return IDC_WIN_ADD;
    if (PtInRect(&L.allToggle, pt)) return IDC_WIN_ALLTOGGLE;
    { RECT fcr = FilterClearRect(L.search);
      if (!s_winFilter.empty() && PtInRect(&fcr, pt)) return IDC_WIN_FILTERCLR; }
    RECT list = ListView(L.card);
    if (!PtInRect(&list, pt)) return 0;
    POINT q = { pt.x, pt.y + g_pageScroll };   // 列表内滚动 → 虚拟行坐标
    int vn = WinViewCount();
    for (int r = 0; r < vn; r++) {
        RECT row = WinRowRect(L.card, r);
        if (!PtInRect(&row, q)) continue;
        int gi = WinViewIdx(r);
        RECT tg = {row.right - Dpx(20) - Dpx(48), row.top, row.right - Dpx(20), row.bottom};
        if (PtInRect(&tg, q)) return IDC_WIN_BASE + gi;          // 开关
        RECT xr = WinRemoveRect(row);
        if (PtInRect(&xr, q)) return IDC_WIN_REMOVE_BASE + gi;   // 移除规则
        return IDC_WIN_EDIT_BASE + gi;                            // 行主体 → 标题过滤编辑
    }
    return 0;
}

// ---------- 托盘管理页（Win11：HKCU\Control Panel\NotifyIconSettings；Win10 显示平台提示） ----------
static RECT TrayRowRect(RECT card, int r) {
    RECT rr = card;
    rr.left += Dpx(12);
    rr.right -= Dpx(12);
    rr.top = card.top + Dpx(84) + r * Dpx(44);
    rr.bottom = rr.top + Dpx(44);
    return rr;
}
static void PaintTray(HDC dc) {
    RECT card = PageFrame(g_rcContent);
    DcCard(dc, card);
    CardHeader(dc, card, 2, 0, L"托盘管理");
    if (!IsWin11()) {
        RECT t1 = {card.left + Dpx(16), card.top + Dpx(60), card.right - Dpx(16), card.top + Dpx(88)};
        DcText(dc, L"此功能需要 Windows 11", t1, Dpx(15), C_TEXT, true);
        RECT t2 = {card.left + Dpx(16), card.top + Dpx(88), card.right - Dpx(16), card.top + Dpx(110)};
        DcText(dc, L"当前系统：Windows 10", t2, Dpx(13), C_TEXT2);
        RECT b = {card.left + Dpx(16), card.top + Dpx(118), card.right - Dpx(16), card.top + Dpx(170)};
        DcTextMulti(dc, L"此功能用于单独控制其它程序在托盘区的图标显示，需要 Windows 11 系统；"
                        L"Windows 10 暂不支持。", b, Dpx(14), C_TEXT2);
        return;
    }
    RECT hint = {card.left + Dpx(16), card.top + Dpx(48), card.right - Dpx(16), card.top + Dpx(80)};
    DcText(dc, L"开关 = 在任务栏托盘区显示该程序图标；关闭则收进溢出区「^」。改动可能需要重启资源管理器生效。",
           hint, Dpx(13), C_TEXT2);
    int n = TraymgrCount();
    if (n == 0) {
        RECT e = {card.left + Dpx(16), card.top + Dpx(86), card.right - Dpx(16), card.top + Dpx(114)};
        DcText(dc, L"未读到托盘图标设置（需要 Windows 11 22H2 及以上）", e, Dpx(13), C_TEXT2);
        return;
    }
    RECT list = ListView(card);
    int saved = SaveDC(dc);
    IntersectClipRect(dc, list.left, list.top, list.right, list.bottom);
    SetViewportOrgEx(dc, 0, -g_pageScroll, NULL);
    for (int r = 0; r < n; r++) {
        RECT row = TrayRowRect(card, r);
        if (row.bottom - g_pageScroll < list.top || row.top - g_pageScroll > list.bottom) continue;
        const TrayIconCfg& ti = TraymgrAt(r);
        bool hov = g_hoverId == IDC_TRAY_BASE + r;
        if (hov) DcRoundRect(dc, row, Dpx(8), RGB(240, 246, 253));
        RECT nr = {row.left + Dpx(6), row.top + Dpx(3), row.right - Dpx(80), row.top + Dpx(26)};
        DcText(dc, ti.name.c_str(), nr, Dpx(17), C_TEXT, true, DT_LEFT, true);
        RECT pr = {row.left + Dpx(6), row.top + Dpx(26), row.right - Dpx(80), row.bottom - Dpx(2)};
        DcText(dc, ti.path.c_str(), pr, Dpx(12), C_TEXT2, false, DT_LEFT, true);
        RECT tg = {row.right - Dpx(20) - Dpx(48), row.top + (Dpx(44) - Dpx(26)) / 2,
                   row.right - Dpx(20), row.top + (Dpx(44) - Dpx(26)) / 2 + Dpx(26)};
        DcToggle(dc, tg, ti.promoted, hov);
    }
    RestoreDC(dc, saved);
    PaintListScrollbar(dc, list, n * Dpx(44));
}
static int HitTray(POINT pt) {
    if (!IsWin11()) return 0;
    RECT card = PageFrame(g_rcContent);
    RECT list = ListView(card);
    if (!PtInRect(&list, pt)) return 0;
    POINT q = { pt.x, pt.y + g_pageScroll };
    int n = TraymgrCount();
    for (int r = 0; r < n; r++) {
        RECT row = TrayRowRect(card, r);
        if (PtInRect(&row, q)) return IDC_TRAY_BASE + r;
    }
    return 0;
}

// ---------- 任务栏管理页（M2：系统自动隐藏） ----------
struct TbLayout {
    RECT card, autoRow;
};
static void LayoutTaskbar(TbLayout& L) {
    L.card = PageFrame(g_rcContent);
    L.autoRow = {L.card.left + Dpx(16), L.card.top + Dpx(52),
                 L.card.right - Dpx(16), L.card.top + Dpx(52) + Dpx(48)};
}
static void PaintTaskbar(HDC dc) {
    TbLayout L;
    LayoutTaskbar(L);
    DcCard(dc, L.card);
    CardHeader(dc, L.card, 3, 0, L"任务栏设置");
    bool hov = g_hoverId == IDC_TB_AUTOHIDE;
    RECT ia = {L.autoRow.left, L.autoRow.top + Dpx(13), L.autoRow.left + Dpx(22), L.autoRow.top + Dpx(35)};
    DcMonitorIcon(dc, ia, RGB(70, 96, 140));
    RECT tg = {L.autoRow.right - Dpx(48), L.autoRow.top + Dpx(11), L.autoRow.right, L.autoRow.top + Dpx(37)};
    DcToggle(dc, tg, TaskbarAutoHide(), hov);
    RECT tr = {ia.right + Dpx(10), L.autoRow.top, tg.left - Dpx(12), L.autoRow.bottom};
    DcText(dc, L"自动隐藏任务栏", tr, Dpx(15), C_TEXT);
    RECT st = {L.card.left + Dpx(16), L.card.top + Dpx(48) + Dpx(52) + Dpx(4),
               L.card.right - Dpx(16), L.card.top + Dpx(48) + Dpx(52) + Dpx(40)};
    DcText(dc, L"鼠标贴近屏幕边缘时弹出。与临时隐藏并存时临时隐藏优先；切换需重启资源管理器生效。",
           st, Dpx(13), C_TEXT2);
}
static int HitTaskbar(POINT pt) {
    TbLayout L;
    LayoutTaskbar(L);
    if (PtInRect(&L.autoRow, pt)) return IDC_TB_AUTOHIDE;
    return 0;
}

// ---------- 关于页 / 占位页 ----------
struct AboutLayout { RECT card, upd, dir; };
static void LayoutAbout(AboutLayout& L) {
    L.card = PageFrame(g_rcContent);
    L.upd = { L.card.left + Dpx(20), L.card.top + Dpx(306), L.card.left + Dpx(20) + Dpx(110), L.card.top + Dpx(306) + Dpx(32) };
    L.dir = { L.card.left + Dpx(160), L.card.top + Dpx(306), L.card.left + Dpx(160) + Dpx(150), L.card.top + Dpx(306) + Dpx(32) };
}
static void PaintAbout(HDC dc) {
    AboutLayout A;
    LayoutAbout(A);
    RECT card = A.card;
    DcCard(dc, card);
    // 品牌区：与标题栏同款蓝底四格 logo + 名称 / 版本
    RECT ic = {card.left + Dpx(20), card.top + Dpx(20), card.left + Dpx(76), card.top + Dpx(76)};
    DcRoundRect(dc, ic, Dpx(18), RGB(78, 129, 252));
    RECT li = {ic.left + Dpx(13), ic.top + Dpx(13), ic.right - Dpx(13), ic.bottom - Dpx(13)};
    DcWin11Logo(dc, li, RGB(255, 255, 255), true);
    RECT nt = {ic.right + Dpx(14), card.top + Dpx(18), card.right - Dpx(20), card.top + Dpx(44)};
    DcText(dc, APP_NAME, nt, Dpx(17), C_TEXT, true);
    RECT vt = {ic.right + Dpx(14), card.top + Dpx(44), card.right - Dpx(20), card.top + Dpx(66)};
    DcText(dc, APP_VERSION, vt, Dpx(13), C_TEXT2);
    RECT dt = {card.left + Dpx(20), card.top + Dpx(88), card.right - Dpx(20), card.top + Dpx(114)};
    DcText(dc, L"轻量级 Windows 任务栏管理工具。一键临时隐藏桌面图标与任务栏，专注更清爽的桌面。", dt, Dpx(14), C_TEXT2);
    RECT line = {card.left + Dpx(20), card.top + Dpx(126), card.right - Dpx(20), card.top + Dpx(127)};
    HBRUSH br = CreateSolidBrush(ThemeFill(C_LINE));
    FillRect(dc, &line, br);
    DeleteObject(br);
    RECT b1 = {card.left + Dpx(20), card.top + Dpx(138), card.right - Dpx(20), card.top + Dpx(182)};
    DcTextMulti(dc, L"程序退出、被关闭或系统关机时，会自动把桌面图标和任务栏恢复原样；即使意外崩溃，下次启动也会先还原。", b1, Dpx(13), C_TEXT2);
    RECT b2 = {card.left + Dpx(20), card.top + Dpx(190), card.right - Dpx(20), card.top + Dpx(234)};
    DcTextMulti(dc, L"支持 Windows 10（1809 及以上）与 Windows 11。其中「托盘管理」仅 Windows 11 可用。", b2, Dpx(13), C_TEXT2);
    RECT b3 = {card.left + Dpx(20), card.top + Dpx(242), card.right - Dpx(20), card.top + Dpx(296)};
    DcTextMulti(dc, L"功能一览：临时隐藏、窗口隐藏规则、任务栏管理（系统自动隐藏）；托盘管理仅 Windows 11。", b3, Dpx(13), C_TEXT2);
    // 底部链接：检查更新 / 打开配置目录
    auto link = [&](RECT r, const wchar_t* text, int id) {
        COLORREF c = g_hoverId == id ? RGB(120, 165, 250) : C_BLUE;
        RECT tr = { r.left, r.top, r.right - Dpx(18), r.bottom };
        DcText(dc, text, tr, Dpx(13), c, true, DT_LEFT);
        DcArrowRight(dc, r.right - Dpx(8), (r.top + r.bottom) / 2, Dpx(12), c);
    };
    link(A.upd, L"检查更新", IDC_ABOUT_UPDATE);
    link(A.dir, L"打开配置目录", IDC_ABOUT_DIR);
}
static int HitAbout(POINT pt) {
    AboutLayout L;
    LayoutAbout(L);
    if (PtInRect(&L.upd, pt)) return IDC_ABOUT_UPDATE;
    if (PtInRect(&L.dir, pt)) return IDC_ABOUT_DIR;
    return 0;
}

// ---------- 整页滚动（概览页内容超高时；列表页在卡片内滚动） ----------
static void PagesFilterPoll();
void PageScroll(int delta) {
    g_pageScroll -= delta;
    if (g_pageScroll < 0) g_pageScroll = 0;
    if (g_pageScroll > g_pageMaxScroll) g_pageScroll = g_pageMaxScroll;
    MainWindowRepaint();
}

void PagesPaint(HDC dc) {
    static int s_lastPage = -1;
    if (s_lastPage != g_activePage) {
        s_lastPage = g_activePage;
        g_pageScroll = 0;
        if (g_activePage == NAV_OVERVIEW || g_activePage == NAV_ICONS) IconsRefreshList(); // 进入时枚举桌面图标
        if (g_activePage == NAV_WINDOWS || g_activePage == NAV_OVERVIEW) WinsRefreshList(); // 进入时枚举候选程序
        if (g_activePage == NAV_TRAY) TraymgrRefresh();                                       // Win11 托盘图标列表
    }
    PagesFilterPoll();                 // 读取搜索框文本（EN_CHANGE 之后在这里落定）
    if (g_activePage == NAV_OVERVIEW) {
        OvLayout L;
        LayoutOverview(L);
        int need = L.autoCard.bottom + Dpx(34) - g_rcContent.top;
        int visible = g_rcContent.bottom - g_rcContent.top;
        g_pageMaxScroll = need > visible ? need - visible : 0;
        if (g_pageScroll > g_pageMaxScroll) g_pageScroll = g_pageMaxScroll;
    } else if (g_activePage == NAV_ICONS) {
        IcLayout L;
        LayoutIcons(L);
        RECT list = ListView(L.card);
        int content = IconViewCount() * Dpx(44);
        int viewH = list.bottom - list.top;
        g_pageMaxScroll = content > viewH ? content - viewH : 0;
        if (g_pageScroll > g_pageMaxScroll) g_pageScroll = g_pageMaxScroll;
    } else if (g_activePage == NAV_WINDOWS) {
        WinLayout L;
        LayoutWindows(L);
        RECT list = ListView(L.card);
        int content = WinViewCount() * Dpx(52);
        int viewH = list.bottom - list.top;
        g_pageMaxScroll = content > viewH ? content - viewH : 0;
        if (g_pageScroll > g_pageMaxScroll) g_pageScroll = g_pageMaxScroll;
    } else if (g_activePage == NAV_TRAY && IsWin11()) {
        RECT frame = PageFrame(g_rcContent);
        RECT list = ListView(frame);
        int content = TraymgrCount() * Dpx(44);
        int viewH = list.bottom - list.top;
        g_pageMaxScroll = content > viewH ? content - viewH : 0;
        if (g_pageScroll > g_pageMaxScroll) g_pageScroll = g_pageMaxScroll;
    } else {
        g_pageMaxScroll = 0;
        g_pageScroll = 0;
    }
    PagesFilterSync();                 // 列表搜索框：仅窗口管理 / 图标管理页显示，并跟随布局摆位
    SaveDC(dc);
    // 只有概览整页滚动（整体上移）；列表页的滚动在各自的 Paint 里裁剪到列表区
    if (g_activePage == NAV_OVERVIEW) SetViewportOrgEx(dc, 0, -g_pageScroll, NULL);
    switch (g_activePage) {
    case NAV_OVERVIEW: PaintOverview(dc); break;
    case NAV_WINDOWS:  PaintWindows(dc); break;
    case NAV_TRAY:     PaintTray(dc); break;
    case NAV_TASKBAR:  PaintTaskbar(dc); break;
    case NAV_ICONS:    PaintIcons(dc); break;
    case NAV_HOTKEYS:  PaintHotkeys(dc); break;
    case NAV_SETTINGS: SettingsPaint(dc); break;
    case NAV_ABOUT:    PaintAbout(dc); break;
    default:           break;
    }
    if (g_focusId > NAV_ABOUT) PagesPaintFocus(dc, g_focusId); // U2 焦点环（内容控件）
    RestoreDC(dc, -1);
}

int PagesHitTest(POINT pt) {
    if (g_activePage == NAV_OVERVIEW) pt.y += g_pageScroll; // 概览整页滚动：视口坐标 → 虚拟坐标
    switch (g_activePage) {
    case NAV_OVERVIEW: return HitOverview(pt);
    case NAV_WINDOWS:  return HitWindows(pt);
    case NAV_TRAY:     return HitTray(pt);
    case NAV_TASKBAR:  return HitTaskbar(pt);
    case NAV_ICONS:    return HitIcons(pt);
    case NAV_HOTKEYS:  return HitHotkeys(pt);
    case NAV_SETTINGS: return SettingsHit(pt);
    case NAV_ABOUT:    return HitAbout(pt);
    default: return 0;
    }
}

// Ctrl+F：聚焦当前页的列表搜索框（窗口管理 / 图标管理页；选中已有文本便于直接改写）
bool PagesFocusSearch() {
    HWND h = NULL;
    if (g_activePage == NAV_WINDOWS) h = s_winFilterEdit;
    else if (g_activePage == NAV_ICONS) h = s_iconFilterEdit;
    if (!h || !IsWindowVisible(h)) return false;
    SetFocus(h);
    SendMessageW(h, EM_SETSEL, 0, -1);
    return true;
}

// U2：键盘焦点环（内容区控件；导航项在 ui_main PaintNav 里画）
void PagesPaintFocus(HDC dc, int id) {
    if (!id) return;
    RECT r = {};
    bool ok = false;
    bool listRow = false;
    switch (g_activePage) {
    case NAV_OVERVIEW: {
        OvLayout L;
        LayoutOverview(L);
        if (id >= IDC_O_STAT_BASE && id < IDC_O_STAT_BASE + 3) { r = L.stat[id - IDC_O_STAT_BASE]; ok = true; }
        else if (id == IDC_O_RULES_LINK) { r = L.rulesLink; ok = true; }
        else if (id >= IDC_O_RULE_TOGGLE_BASE && id < IDC_O_RULE_TOGGLE_BASE + 16) {
            int gi = id - IDC_O_RULE_TOGGLE_BASE;
            for (int i = 0; i < L.ruleN; i++)
                if (L.ruleIdx[i] == gi) { r = L.ruleToggle[i]; ok = true; break; }
        }
        else if (id == IDC_O_TRAY_LINK) { r = L.trayLink; ok = true; }
        else if (id == IDC_O_TSB_LINK) { r = L.tsLink; ok = true; }
        else if (id == IDC_O_TSB_AUTOHIDE) { r = L.tsbAuto; ok = true; }
        else if (id == IDC_O_TSB_TMPHIDE) { r = L.tsbTmp; ok = true; }
        else if (id == IDC_O_HIDE_ICONS) { r = L.tsbIcons; ok = true; }
        else if (id == IDC_O_HIDE_TASKBAR) { r = L.tsbTask; ok = true; }
        else if (id == IDC_O_AUTOSTART) { r = L.autoRow; ok = true; }
        else if (id == IDC_O_UPDATE) { r = L.updatePill; ok = true; }
        break;
    }
    case NAV_WINDOWS: {
        WinLayout L;
        LayoutWindows(L);
        int gi = -1;
        if (id >= IDC_WIN_BASE && id < IDC_WIN_BASE + 64) gi = id - IDC_WIN_BASE;
        else if (id >= IDC_WIN_EDIT_BASE && id < IDC_WIN_EDIT_BASE + 64) gi = id - IDC_WIN_EDIT_BASE;
        else if (id >= IDC_WIN_REMOVE_BASE && id < IDC_WIN_REMOVE_BASE + 64) gi = id - IDC_WIN_REMOVE_BASE;
        if (gi >= 0) {
            for (int rr = 0; rr < WinViewCount(); rr++)
                if (WinViewIdx(rr) == gi) { r = WinRowRect(L.card, rr); ok = true; listRow = true; break; }
        }
        else if (id == IDC_WIN_ADD) { r = L.addBtn; ok = true; }
        else if (id == IDC_WIN_ALLTOGGLE) { r = L.allToggle; ok = true; }
        else if (id == IDC_WIN_IMPORT) { r = L.importBtn; ok = true; }
        else if (id == IDC_WIN_EXPORT) { r = L.exportBtn; ok = true; }
        else if (id == IDC_WIN_REFRESH) { r = L.refresh; ok = true; }
        break;
    }
    case NAV_ICONS: {
        IcLayout L;
        LayoutIcons(L);
        if (id >= IDC_ICON_BASE && id < IDC_ICON_BASE + 60) {
            int gi = id - IDC_ICON_BASE;
            for (int rr = 0; rr < IconViewCount(); rr++)
                if (IconViewIdx(rr) == gi) { r = IconRowRect(L.card, rr); ok = true; listRow = true; break; }
        }
        else if (id == IDC_ICON_SHOWALL) { r = L.showAll; ok = true; }
        else if (id == IDC_ICON_HIDEALL) { r = L.hideAll; ok = true; }
        else if (id == IDC_ICON_REFRESH) { r = L.refresh; ok = true; }
        break;
    }
    case NAV_HOTKEYS: {
        HkLayout L;
        LayoutHotkeys(L);
        if (id == IDC_HK_TOGGLE_CHG) { r = L.chg[0]; ok = true; }
        else if (id == IDC_HK_SHOW_CHG) { r = L.chg[1]; ok = true; }
        break;
    }
    case NAV_SETTINGS: {
        if (SettingsFocusRect(id, r)) ok = true;
        break;
    }
    case NAV_TASKBAR: {
        TbLayout L;
        LayoutTaskbar(L);
        if (id == IDC_TB_AUTOHIDE) { r = L.autoRow; ok = true; }
        break;
    }
    default:
        break;
    }
    if (!ok) return;
    // 列表页的行焦点：虚拟行坐标 → 视口坐标（减去列表滚动量），并裁剪到列表视口
    if (listRow) {
        OffsetRect(&r, 0, -g_pageScroll);
        RECT list = ListView(PageFrame(g_rcContent));
        RECT isect;
        if (!IntersectRect(&isect, &r, &list)) return;
        int saved = SaveDC(dc);
        IntersectClipRect(dc, list.left, list.top, list.right, list.bottom);
        InflateRect(&r, Dpx(2), Dpx(2));
        DrawFocusRect(dc, &r);
        RestoreDC(dc, saved);
        return;
    }
    InflateRect(&r, Dpx(2), Dpx(2));
    DrawFocusRect(dc, &r);
}

// ---------- 供概览页 / 面板快捷开关 / 托盘菜单复用的动作 ----------
void ToggleAutoHideUI() {
    bool on = !TaskbarAutoHide();
    if (!TaskbarSetAutoHide(on)) return;
    // Win10 的 explorer 只在启动时读取该设置，询问用户是否立即重启生效
    int go = MessageBoxW(g_hMain,
        on ? Tr(L"已开启自动隐藏。需要重启资源管理器后生效，立即重启吗？\r\n"
               L"（桌面与任务栏会短暂消失后恢复，程序托盘图标会重新挂载）")
           : Tr(L"已关闭自动隐藏。需要重启资源管理器后生效，立即重启吗？\r\n"
               L"（桌面与任务栏会短暂消失后恢复，程序托盘图标会重新挂载）"),
        APP_NAME, MB_YESNO | MB_ICONQUESTION);
    if (go == IDYES) {
        TaskbarRestartExplorer();
    } else {
        MessageBoxW(g_hMain, Tr(L"设置已写入，将在下次资源管理器启动（重启电脑）后生效。"),
                    APP_NAME, MB_OK | MB_ICONINFORMATION);
    }
    MainWindowRepaint();
}

bool ToggleAutostartUI() {
    ToggleAutostart();
    g_cfg.autostart = AutostartEnabled();
    MainWindowRepaint();
    return g_cfg.autostart;
}

// ---------- 托盘菜单「暂停全部规则」：临时停用所有启用中的窗口规则（不丢配置），可一键恢复 ----------
static std::vector<std::wstring> s_pausedRules;
bool AnyWinRuleOn() {
    for (int i = 0; i < WinsCount(); i++) if (WinRuleOn(i)) return true;
    return false;
}
bool WinRulesPaused() { return !s_pausedRules.empty(); }
void TogglePauseAllRules() {
    if (!s_pausedRules.empty()) {                          // 恢复被暂停的规则
        for (auto& k : s_pausedRules) WinsEnableRule(k);
        s_pausedRules.clear();
    } else {                                               // 暂停：记下当前启用的规则并全部关闭
        for (int i = 0; i < WinsCount(); i++)
            if (WinRuleOn(i)) { s_pausedRules.push_back(WinName(i)); WinToggleRule(i); }
        if (s_pausedRules.empty()) return;                 // 本来就没有启用中的规则
    }
    WinsRefreshList();
    MainWindowRepaint();
    WidgetSyncState();
}

// 列表搜索框显隐与摆位（在每次重绘开头调用：页面切换 / 窗口缩放都会跟上）
void PagesFilterSync() {
    bool winPg = (g_activePage == NAV_WINDOWS);
    bool iconPg = (g_activePage == NAV_ICONS);
    if (winPg) {
        WinLayout L;
        LayoutWindows(L);
        HWND h = EnsureFilterEdit(s_winFilterEdit, IDC_WIN_FILTERBOX, 11, L.search);
        if (!IsWindowVisible(h)) {
            SetWindowTextW(h, s_winFilter.c_str());
            ShowWindow(h, SW_SHOWNA);
        }
    } else if (s_winFilterEdit && IsWindowVisible(s_winFilterEdit)) {
        ShowWindow(s_winFilterEdit, SW_HIDE);
    }
    if (iconPg) {
        IcLayout L;
        LayoutIcons(L);
        HWND h = EnsureFilterEdit(s_iconFilterEdit, IDC_ICON_FILTERBOX, 12, L.search);
        if (!IsWindowVisible(h)) {
            SetWindowTextW(h, s_iconFilter.c_str());
            ShowWindow(h, SW_SHOWNA);
        }
    } else if (s_iconFilterEdit && IsWindowVisible(s_iconFilterEdit)) {
        ShowWindow(s_iconFilterEdit, SW_HIDE);
    }
}

// 搜索框 EN_CHANGE：重新过滤并重绘
// 搜索框文本轮询（在每次重绘开头调用）：EN_CHANGE 触发时文本框可能还没落定（实测跨进程
// SetWindowText 期间读取为空），所以把读取推迟到重绘时进行。
static void PagesFilterPoll() {
    if (g_activePage == NAV_WINDOWS && s_winFilterEdit && IsWindowVisible(s_winFilterEdit)) {
        wchar_t buf[160] = L"";
        GetWindowTextW(s_winFilterEdit, buf, 160);
        if (s_winFilter != buf) { s_winFilter = buf; g_pageScroll = 0; }
    }
    if (g_activePage == NAV_ICONS && s_iconFilterEdit && IsWindowVisible(s_iconFilterEdit)) {
        wchar_t buf[160] = L"";
        GetWindowTextW(s_iconFilterEdit, buf, 160);
        if (s_iconFilter != buf) { s_iconFilter = buf; g_pageScroll = 0; }
    }
}

// 搜索框 EN_CHANGE：只触发重绘，文本在 PagesFilterPoll 里读取
bool PagesFilterCommand(WPARAM wp) {
    WORD id = LOWORD(wp);
    if (id != IDC_WIN_FILTERBOX && id != IDC_ICON_FILTERBOX) return false;
    MainWindowRepaint();
    return true;
}

// 语言 / 主题等全局偏好变化后：刷新标题、搜索框提示、托盘提示、悬浮窗并重绘
void RefreshLanguageUi() {
    wchar_t title[128];
    swprintf_s(title, L"%s - %s", APP_NAME, Tr(L"任务栏管理"));
    SetWindowTextW(g_hMain, title);
    if (s_winFilterEdit) SendMessageW(s_winFilterEdit, EM_SETCUEBANNER, TRUE, (LPARAM)Tr(L"搜索…"));
    if (s_iconFilterEdit) SendMessageW(s_iconFilterEdit, EM_SETCUEBANNER, TRUE, (LPARAM)Tr(L"搜索…"));
    TrayUpdateTip();
    WidgetSyncState();
    MainWindowRepaint();
}

bool PagesClick(int id) {
    if (id >= IDC_S_CLOSEACT && id <= IDC_S_IMPORT) return SettingsClick(id);
    switch (id) {
    case IDC_O_AUTOSTART:
        ToggleAutostartUI();
        return true;
    case IDC_O_STAT_BASE + 0: // 统计卡：统一为导航（U1）
        g_activePage = NAV_WINDOWS;
        InvalidateRect(g_hMain, NULL, FALSE);
        return true;
    case IDC_O_STAT_BASE + 1:
        g_activePage = NAV_TRAY;
        InvalidateRect(g_hMain, NULL, FALSE);
        return true;
    case IDC_O_STAT_BASE + 2: // 任务栏卡：跳转任务栏管理页（不再静默切换隐藏）
        g_activePage = NAV_TASKBAR;
        InvalidateRect(g_hMain, NULL, FALSE);
        return true;
    case IDC_O_STAT_BASE + 3:
        return true; // 内存卡：无操作
    case IDC_O_RULES_LINK:
        g_activePage = NAV_WINDOWS;
        InvalidateRect(g_hMain, NULL, FALSE);
        return true;
    case IDC_O_TRAY_LINK:
        g_activePage = NAV_TRAY;
        InvalidateRect(g_hMain, NULL, FALSE);
        return true;
    case IDC_O_TSB_LINK:
        s_tsExpanded = !s_tsExpanded;
        MainWindowRepaint();
        return true;
    case IDC_O_TSB_AUTOHIDE:
        ToggleAutoHideUI();
        return true;
    case IDC_O_TSB_TMPHIDE:
        ToggleAll();
        return true;
    case IDC_O_HIDE_ICONS:                     // 细粒度：只隐藏/还原桌面图标
        ApplyHideChoice(!g_hide.icons, g_hide.taskbar);
        return true;
    case IDC_O_HIDE_TASKBAR:                   // 细粒度：只隐藏/还原任务栏
        ApplyHideChoice(g_hide.icons, !g_hide.taskbar);
        return true;
    case IDC_O_UPDATE:
        UpdateCheck(g_hMain);
        return true;
    case IDC_ABOUT_UPDATE:
        UpdateCheck(g_hMain);
        return true;
    case IDC_ABOUT_DIR:
        OpenConfigDir();
        return true;
    case IDC_TB_AUTOHIDE:
        ToggleAutoHideUI();
        return true;
    case IDC_HK_TOGGLE_CHG: HotkeyModalOpen(HOTKEY_TOGGLE); return true;
    case IDC_HK_SHOW_CHG:   HotkeyModalOpen(HOTKEY_SHOWMAIN); return true;
    case IDC_LOG_CLEAR:
        LogViewClear();
        return true;
    default:
        if (id == IDC_WIN_FILTERCLR || id == IDC_ICON_FILTERCLR) {   // 搜索框清空 ×
            HWND h = (id == IDC_WIN_FILTERCLR) ? s_winFilterEdit : s_iconFilterEdit;
            if (h) SetWindowTextW(h, L"");
            if (id == IDC_WIN_FILTERCLR) s_winFilter.clear(); else s_iconFilter.clear();
            g_pageScroll = 0;
            MainWindowRepaint();
            return true;
        }
        if (id == IDC_WIN_ALLTOGGLE) {                               // 全部停用 / 全部启用
            int n = WinsCount();
            bool anyOn = false;
            for (int i = 0; i < n; i++) if (WinRuleOn(i)) { anyOn = true; break; }
            bool target = !anyOn;
            for (int i = 0; i < n; i++)
                if (WinRuleOn(i) != target) WinToggleRule(i);
            WinsRefreshList();
            MainWindowRepaint();
            return true;
        }
        if (id >= IDC_WIN_REMOVE_BASE && id < IDC_WIN_REMOVE_BASE + 64) {
            int i = id - IDC_WIN_REMOVE_BASE;
            if (i >= 0 && i < WinsCount()) {
                WinRemoveRule(i);
                WinsRefreshList();
                MainWindowRepaint();
            }
            return true;
        }
        if (id >= IDC_TRAY_BASE && id < IDC_TRAY_BASE + 64) {
            int i = id - IDC_TRAY_BASE;
            if (i >= 0 && i < TraymgrCount()) {
                bool now = !TraymgrAt(i).promoted;
                if (TraymgrSetPromoted(i, now)) {
                    int go = MessageBoxW(g_hMain,
                        now ? Tr(L"已设为「显示在任务栏托盘区」。改动可能需要重启资源管理器生效，立即重启吗？\r\n"
                                 L"（桌面与任务栏会短暂消失后恢复，程序托盘图标会重新挂载）")
                            : Tr(L"已设为「收进溢出区」。改动可能需要重启资源管理器生效，立即重启吗？\r\n"
                                 L"（桌面与任务栏会短暂消失后恢复，程序托盘图标会重新挂载）"),
                        APP_NAME, MB_YESNO | MB_ICONQUESTION);
                    if (go == IDYES) TaskbarRestartExplorer();
                    else MessageBoxW(g_hMain, Tr(L"设置已写入；若未立即生效，重启资源管理器或电脑后查看。"),
                                     APP_NAME, MB_OK | MB_ICONINFORMATION);
                }
                MainWindowRepaint();
            }
            return true;
        }
        if (id >= IDC_O_RULE_TOGGLE_BASE && id < IDC_O_RULE_TOGGLE_BASE + 16) {
            int i = id - IDC_O_RULE_TOGGLE_BASE;
            if (i >= 0 && i < WinsCount()) {
                WinToggleRule(i);
                MainWindowRepaint();
            }
            return true;
        }
        if (id >= IDC_WIN_EDIT_BASE && id < IDC_WIN_EDIT_BASE + 64) {
            int i = id - IDC_WIN_EDIT_BASE;
            if (i >= 0 && i < WinsCount()) TitleEditModalOpen(i);
            return true;
        }
        if (id >= IDC_WIN_BASE && id < IDC_WIN_BASE + 64) {
            int i = id - IDC_WIN_BASE;
            if (i >= 0 && i < WinsCount()) {
                WinToggleRule(i);
                MainWindowRepaint();
            }
            return true;
        }
        if (id == IDC_WIN_REFRESH) {
            WinsRefreshList();
            MainWindowRepaint();
            return true;
        }
        if (id == IDC_WIN_EXPORT) {
            WinsExportRules();
            return true;
        }
        if (id == IDC_WIN_ADD) {
            AddRuleModalOpen();
            return true;
        }
        if (id == IDC_WIN_IMPORT) {
            if (WinsImportRules()) {
                WinsRefreshList();
                MainWindowRepaint();
            }
            return true;
        }
        if (id >= IDC_ICON_BASE && id < IDC_ICON_REFRESH) {
            int i = id - IDC_ICON_BASE;
            if (i >= 0 && i < IconsCount()) {
                IconToggleHidden(IconName(i)); // 同步跨进程调用，图标移动即时
                IconsRefreshList();
                MainWindowRepaint();
            }
            return true;
        }
        if (id == IDC_ICON_REFRESH) {
            IconsRefreshList();
            MainWindowRepaint();
            return true;
        }
        if (id == IDC_ICON_SHOWALL) {
            IconsShowAll();
            MainWindowRepaint();
            return true;
        }
        if (id == IDC_ICON_HIDEALL) {
            IconsHideAll();
            MainWindowRepaint();
            return true;
        }
        return false;
    }
}

