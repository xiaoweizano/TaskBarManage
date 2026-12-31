// 弹层：改键 / 标题过滤 / 添加规则 / 日志查看（从 ui_pages.cpp 拆出；绘制在页面与标题栏之上）
#include "app.h"
#include "ui_kit.h"
#include <commctrl.h>
#include <gdiplus.h>
#include <stdio.h>
#include <string>

using namespace Gdiplus;

TitleEditModal g_titleModal;
AddRuleModal g_addRuleModal;

// ---------- 模态改键覆盖层 ----------
static RECT ModalCardRect(const RECT& c) {
    int w = Dpx(420), h = Dpx(230);
    return {(c.right - w) / 2, (c.bottom - h) / 2, (c.right + w) / 2, (c.bottom + h) / 2};
}
static RECT ModalOkRect(RECT card) {
    return {card.right - Dpx(20) - Dpx(90), card.bottom - Dpx(56), card.right - Dpx(20), card.bottom - Dpx(20)};
}
static RECT ModalCancelRect(RECT card) {
    RECT ok = ModalOkRect(card);
    return {ok.left - Dpx(12) - Dpx(90), ok.top, ok.left - Dpx(12), ok.bottom};
}

void HotkeyModalOpen(int hotkeyId) {
    g_modal.active = true;
    g_modal.targetId = hotkeyId;
    if (hotkeyId == HOTKEY_TOGGLE) { g_modal.mods = g_cfg.toggleMods; g_modal.vk = g_cfg.toggleVK; }
    else                           { g_modal.mods = g_cfg.showMods;   g_modal.vk = g_cfg.showVK; }
    g_modal.captured = true;
    UnregisterAppHotkeys(g_hMain); // 防止 WM_HOTKEY 抢走正在捕获的按键
    MainWindowRepaint();
}

void HotkeyModalClose(bool apply) {
    g_modal.active = false;
    if (apply && g_modal.captured && g_modal.mods) {
        // 启发式：两个热键不能设成同一组合
        WORD otherMods = (g_modal.targetId == HOTKEY_TOGGLE) ? g_cfg.showMods : g_cfg.toggleMods;
        WORD otherVK   = (g_modal.targetId == HOTKEY_TOGGLE) ? g_cfg.showVK : g_cfg.toggleVK;
        if (g_modal.mods == otherMods && g_modal.vk == otherVK) {
            MessageBoxW(g_hMain, Tr(L"该组合已被另一个快捷键占用，已保留原快捷键。"), APP_NAME, MB_ICONWARNING);
        } else if (!ReapplyHotkey(g_hMain, g_modal.targetId, g_modal.mods, g_modal.vk)) {
            wchar_t hs[64], msg[160];
            HotkeyString(g_modal.mods, g_modal.vk, hs, 64);
            swprintf_s(msg, Tr(L"快捷键 %s 已被其他程序占用，已保留原快捷键。"), hs);
            MessageBoxW(g_hMain, msg, APP_NAME, MB_ICONWARNING);
        }
        // 恢复另一个热键（ReapplyHotkey 已注册目标热键）
        bool okOther;
        if (g_modal.targetId == HOTKEY_TOGGLE)
            okOther = RegisterOneHotkey(g_hMain, HOTKEY_SHOWMAIN, g_cfg.showMods, g_cfg.showVK);
        else
            okOther = RegisterOneHotkey(g_hMain, HOTKEY_TOGGLE, g_cfg.toggleMods, g_cfg.toggleVK);
        if (g_modal.targetId == HOTKEY_TOGGLE) g_hkShowOk = okOther; else g_hkToggleOk = okOther;
    } else {
        UnregisterAppHotkeys(g_hMain);
        RegisterAppHotkeys(g_hMain);
    }
    MainWindowRepaint();
}

bool HotkeyModalKey(WPARAM vk) {
    switch (vk) {
    case VK_ESCAPE:
        HotkeyModalClose(false);
        return true;
    case VK_RETURN:
        if (g_modal.captured && g_modal.mods) HotkeyModalClose(true);
        return true;
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
    case VK_MENU: case VK_LMENU: case VK_RMENU:
    case VK_LWIN: case VK_RWIN:
        return true; // 修饰键：等待主键
    default: {
        WORD mods = 0;
        if (GetKeyState(VK_CONTROL) < 0) mods |= MOD_CONTROL;
        if (GetKeyState(VK_MENU) < 0)    mods |= MOD_ALT;
        if (GetKeyState(VK_SHIFT) < 0)   mods |= MOD_SHIFT;
        if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) mods |= MOD_WIN;
        g_modal.mods = mods;
        g_modal.vk = (WORD)vk;
        g_modal.captured = true;
        MainWindowRepaint();
        return true;
    }
    }
}

void HotkeyModalPaint(HDC dc, RECT full) {
    {
        Graphics g(dc);
        SolidBrush b(Color(80, 0, 0, 0));
        g.FillRectangle(&b, RectF((REAL)full.left, (REAL)full.top,
                                  (REAL)(full.right - full.left), (REAL)(full.bottom - full.top)));
    }
    RECT card = ModalCardRect(full);
    RECT sh = card;
    OffsetRect(&sh, Dpx(2), Dpx(4));
    DcRoundRect(dc, sh, Dpx(12), RGB(180, 188, 200));
    DcRoundRect(dc, card, Dpx(12), RGB(255, 255, 255));
    RECT t = {card.left + Dpx(20), card.top + Dpx(16), card.right - Dpx(20), card.top + Dpx(42)};
    DcText(dc, L"更改快捷键", t, Dpx(17), C_TEXT, true);
    RECT s = {card.left + Dpx(20), card.top + Dpx(46), card.right - Dpx(20), card.top + Dpx(68)};
    DcText(dc, L"请按下新的快捷键组合，然后点「确定」。Esc 取消。", s, Dpx(13), C_TEXT2);
    RECT kb = {card.left + Dpx(20), card.top + Dpx(78), card.right - Dpx(20), card.top + Dpx(130)};
    DcRoundRect(dc, kb, Dpx(8), RGB(240, 243, 248));
    if (g_modal.captured && g_modal.mods) {
        wchar_t hs[64];
        HotkeyString(g_modal.mods, g_modal.vk, hs, 64);
        DcText(dc, hs, kb, Dpx(16), C_BLUE, true, DT_CENTER);
    } else if (g_modal.captured) {
        DcText(dc, L"至少需要一个修饰键（Ctrl / Alt / Shift / Win）", kb, Dpx(12), RGB(229, 83, 75), false, DT_CENTER);
    } else {
        DcText(dc, L"按下任意组合…", kb, Dpx(13), C_MUTED, false, DT_CENTER);
    }
    bool okEnabled = g_modal.captured && g_modal.mods;
    bool hoverOk = g_hoverId == IDC_M_OK, hoverCancel = g_hoverId == IDC_M_CANCEL;
    RECT cancel = ModalCancelRect(card);
    DcRoundRect(dc, cancel, Dpx(8), hoverCancel ? RGB(235, 243, 253) : RGB(255, 255, 255), RGB(150, 185, 250), TRUE);
    DcText(dc, L"取消", cancel, Dpx(14), C_BLUE, false, DT_CENTER);
    RECT ok = ModalOkRect(card);
    DcRoundRect(dc, ok, Dpx(8), !okEnabled ? RGB(190, 205, 224)
                          : hoverOk ? RGB(36, 96, 232) : C_BLUE);
    DcText(dc, L"确定", ok, Dpx(14), RGB(255, 255, 255), true, DT_CENTER);
}

int HotkeyModalHitTest(POINT pt) {
    RECT c;
    GetClientRect(g_hMain, &c);
    RECT card = ModalCardRect(c);
    RECT ok = ModalOkRect(card), cancel = ModalCancelRect(card);
    if (PtInRect(&ok, pt)) return IDC_M_OK;
    if (PtInRect(&cancel, pt)) return IDC_M_CANCEL;
    return 0;
}

// ---------- 标题过滤编辑弹层（真实 EDIT 子控件，支持中文输入法） ----------
static RECT TitleModalCard(const RECT& c) {
    int w = Dpx(460), h = Dpx(224);
    return {(c.right - w) / 2, (c.bottom - h) / 2, (c.right + w) / 2, (c.bottom + h) / 2};
}
static RECT TitleModalEdit(RECT card) {
    return {card.left + Dpx(20), card.top + Dpx(92), card.right - Dpx(20), card.top + Dpx(128)};
}
static RECT TitleModalOk(RECT card) {
    return {card.right - Dpx(20) - Dpx(90), card.bottom - Dpx(56), card.right - Dpx(20), card.bottom - Dpx(20)};
}
static RECT TitleModalCancel(RECT card) {
    RECT ok = TitleModalOk(card);
    return {ok.left - Dpx(12) - Dpx(90), ok.top, ok.left - Dpx(12), ok.bottom};
}

static LRESULT CALLBACK TitleEditSubclassProc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                              UINT_PTR id, DWORD_PTR) {
    if (msg == WM_KEYDOWN) {
        if (wp == VK_RETURN) { TitleEditModalClose(true); return 0; }
        if (wp == VK_ESCAPE) { TitleEditModalClose(false); return 0; }
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == L'\n' || wp == 27)) return 0; // 吞掉回车/esc 的提示音
    return DefSubclassProc(h, msg, wp, lp);
}

void TitleEditModalOpen(int ruleIdx) {
    if (ruleIdx < 0 || ruleIdx >= WinsCount()) return;
    // 同一时间只允许一个弹层：先关掉其他弹层
    if (g_modal.active) HotkeyModalClose(false);
    if (g_addRuleModal.active) AddRuleModalClose(false);
    g_titleModal.active = true;
    g_titleModal.ruleIdx = ruleIdx;
    RECT c;
    GetClientRect(g_hMain, &c);
    RECT card = TitleModalCard(c);
    RECT er = TitleModalEdit(card);
    if (!g_titleModal.hEdit) {
        g_titleModal.hEdit = CreateWindowExW(0, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_BORDER,
            er.left, er.top, er.right - er.left, er.bottom - er.top,
            g_hMain, (HMENU)(INT_PTR)IDC_WIN_EDITBOX, GetModuleHandleW(NULL), NULL);
        HFONT f = CreateFontW(-Dpx(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH, L"Microsoft YaHei UI");
        SendMessageW(g_titleModal.hEdit, WM_SETFONT, (WPARAM)f, TRUE);
        SetWindowSubclass(g_titleModal.hEdit, TitleEditSubclassProc, 1, 0);
    } else {
        SetWindowPos(g_titleModal.hEdit, NULL, er.left, er.top, er.right - er.left,
                     er.bottom - er.top, SWP_NOZORDER | SWP_SHOWWINDOW);
    }
    SetWindowTextW(g_titleModal.hEdit, WinTitle(ruleIdx).c_str());
    SetFocus(g_titleModal.hEdit);
    SendMessageW(g_titleModal.hEdit, EM_SETSEL, 0, -1);
    MainWindowRepaint();
}

void TitleEditModalClose(bool apply) {
    if (!g_titleModal.active) return;
    g_titleModal.active = false;
    if (g_titleModal.hEdit) {
        if (apply) {
            wchar_t buf[256] = L"";
            GetWindowTextW(g_titleModal.hEdit, buf, 256);
            WinSetTitleFilter(g_titleModal.ruleIdx, buf);
        }
        ShowWindow(g_titleModal.hEdit, SW_HIDE); // 隐藏而非销毁，下次复用与字体不泄漏
    }
    if (g_hMain) SetFocus(g_hMain); // 焦点还给主窗口，否则导航点击/热键按键不响应
    MainWindowRepaint();
}

void TitleEditModalPaint(HDC dc, RECT full) {
    {
        Graphics g(dc);
        SolidBrush b(Color(80, 0, 0, 0));
        g.FillRectangle(&b, RectF((REAL)full.left, (REAL)full.top,
                                  (REAL)(full.right - full.left), (REAL)(full.bottom - full.top)));
    }
    RECT card = TitleModalCard(full);
    RECT sh = card;
    OffsetRect(&sh, Dpx(2), Dpx(4));
    DcRoundRect(dc, sh, Dpx(12), RGB(180, 188, 200));
    DcRoundRect(dc, card, Dpx(12), RGB(255, 255, 255));
    RECT t = {card.left + Dpx(20), card.top + Dpx(16), card.right - Dpx(20), card.top + Dpx(40)};
    wchar_t title[300];
    swprintf_s(title, Tr(L"标题过滤 — %ls"), WinName(g_titleModal.ruleIdx).c_str());
    DcText(dc, title, t, Dpx(17), C_TEXT, true);
    RECT s = {card.left + Dpx(20), card.top + Dpx(42), card.right - Dpx(20), card.top + Dpx(88)};
    DcTextMulti(dc, L"只隐藏标题包含以下文字的窗口（不区分大小写，支持 * 通配）；留空 = 隐藏该程序全部窗口。Esc 取消。",
                s, Dpx(13), C_TEXT2);
    bool hoverOk = g_hoverId == IDC_M_OK, hoverCancel = g_hoverId == IDC_M_CANCEL;
    RECT cancel = TitleModalCancel(card);
    DcRoundRect(dc, cancel, Dpx(8), hoverCancel ? RGB(235, 243, 253) : RGB(255, 255, 255), RGB(150, 185, 250), TRUE);
    DcText(dc, L"取消", cancel, Dpx(14), C_BLUE, false, DT_CENTER);
    RECT ok = TitleModalOk(card);
    DcRoundRect(dc, ok, Dpx(8), hoverOk ? RGB(36, 96, 232) : C_BLUE);
    DcText(dc, L"确定", ok, Dpx(14), RGB(255, 255, 255), true, DT_CENTER);
}

int TitleEditModalHitTest(POINT pt) {
    RECT c;
    GetClientRect(g_hMain, &c);
    RECT card = TitleModalCard(c);
    RECT ok = TitleModalOk(card), cancel = TitleModalCancel(card);
    if (PtInRect(&ok, pt)) return IDC_M_OK;
    if (PtInRect(&cancel, pt)) return IDC_M_CANCEL;
    return 0;
}

// 返回 true 表示已吞掉按键
bool TitleEditModalKey(WPARAM vk) {
    if (vk == VK_ESCAPE) { TitleEditModalClose(false); return true; }
    if (vk == VK_RETURN) { TitleEditModalClose(true); return true; }
    return false;
}

// ---------- 添加规则弹层（手动输入程序名，支持尾部 * 前缀通配） ----------
static LRESULT CALLBACK AddRuleEditSubclassProc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                                UINT_PTR id, DWORD_PTR);
static RECT AddRuleModalCard(const RECT& c) {
    int w = Dpx(460), h = Dpx(224);
    return {(c.right - w) / 2, (c.bottom - h) / 2, (c.right + w) / 2, (c.bottom + h) / 2};
}
static RECT AddRuleModalEdit(RECT card) {
    return {card.left + Dpx(20), card.top + Dpx(92), card.right - Dpx(20), card.top + Dpx(128)};
}
static RECT AddRuleModalOk(RECT card) {
    return {card.right - Dpx(20) - Dpx(90), card.bottom - Dpx(56), card.right - Dpx(20), card.bottom - Dpx(20)};
}
static RECT AddRuleModalCancel(RECT card) {
    RECT ok = AddRuleModalOk(card);
    return {ok.left - Dpx(12) - Dpx(90), ok.top, ok.left - Dpx(12), ok.bottom};
}

void AddRuleModalOpen() {
    // 同一时间只允许一个弹层：先关掉其他弹层
    if (g_modal.active) HotkeyModalClose(false);
    if (g_titleModal.active) TitleEditModalClose(false);
    g_addRuleModal.active = true;
    RECT c;
    GetClientRect(g_hMain, &c);
    RECT card = AddRuleModalCard(c);
    RECT er = AddRuleModalEdit(card);
    if (!g_addRuleModal.hEdit) {
        g_addRuleModal.hEdit = CreateWindowExW(0, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_BORDER,
            er.left, er.top, er.right - er.left, er.bottom - er.top,
            g_hMain, (HMENU)(INT_PTR)IDC_WIN_ADDBOX, GetModuleHandleW(NULL), NULL);
        HFONT f = CreateFontW(-Dpx(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH, L"Microsoft YaHei UI");
        SendMessageW(g_addRuleModal.hEdit, WM_SETFONT, (WPARAM)f, TRUE);
        SetWindowSubclass(g_addRuleModal.hEdit, AddRuleEditSubclassProc, 2, 0);
    } else {
        SetWindowPos(g_addRuleModal.hEdit, NULL, er.left, er.top, er.right - er.left,
                     er.bottom - er.top, SWP_NOZORDER | SWP_SHOWWINDOW);
    }
    SetWindowTextW(g_addRuleModal.hEdit, L"");
    SetFocus(g_addRuleModal.hEdit);
    MainWindowRepaint();
}

void AddRuleModalClose(bool apply) {
    if (!g_addRuleModal.active) return;
    if (apply && g_addRuleModal.hEdit) {
        wchar_t buf[256] = L"";
        GetWindowTextW(g_addRuleModal.hEdit, buf, 256);
        if (!WinsAddRule(buf)) {
            MessageBoxW(g_hMain,
                Tr(L"请输入有效的程序名，例如 notepad 或 league*（尾部 * 为前缀通配）。"),
                APP_NAME, MB_OK | MB_ICONWARNING);
            return; // 输入无效：保持弹层打开，用户可直接修改
        }
        WinsRefreshList();
    }
    g_addRuleModal.active = false;
    if (g_addRuleModal.hEdit) ShowWindow(g_addRuleModal.hEdit, SW_HIDE);
    if (g_hMain) SetFocus(g_hMain);
    MainWindowRepaint();
}

void AddRuleModalPaint(HDC dc, RECT full) {
    {
        Graphics g(dc);
        SolidBrush b(Color(80, 0, 0, 0));
        g.FillRectangle(&b, RectF((REAL)full.left, (REAL)full.top,
                                  (REAL)(full.right - full.left), (REAL)(full.bottom - full.top)));
    }
    RECT card = AddRuleModalCard(full);
    RECT sh = card;
    OffsetRect(&sh, Dpx(2), Dpx(4));
    DcRoundRect(dc, sh, Dpx(12), RGB(180, 188, 200));
    DcRoundRect(dc, card, Dpx(12), RGB(255, 255, 255));
    RECT t = {card.left + Dpx(20), card.top + Dpx(16), card.right - Dpx(20), card.top + Dpx(40)};
    DcText(dc, L"添加规则", t, Dpx(17), C_TEXT, true);
    RECT s = {card.left + Dpx(20), card.top + Dpx(42), card.right - Dpx(20), card.top + Dpx(88)};
    DcTextMulti(dc, L"输入程序名（exe，无需程序在运行）；尾部 * 为前缀通配，如 league*。Esc 取消。",
                s, Dpx(13), C_TEXT2);
    bool hoverOk = g_hoverId == IDC_M_OK, hoverCancel = g_hoverId == IDC_M_CANCEL;
    RECT cancel = AddRuleModalCancel(card);
    DcRoundRect(dc, cancel, Dpx(8), hoverCancel ? RGB(235, 243, 253) : RGB(255, 255, 255), RGB(150, 185, 250), TRUE);
    DcText(dc, L"取消", cancel, Dpx(14), C_BLUE, false, DT_CENTER);
    RECT ok = AddRuleModalOk(card);
    DcRoundRect(dc, ok, Dpx(8), hoverOk ? RGB(36, 96, 232) : C_BLUE);
    DcText(dc, L"确定", ok, Dpx(14), RGB(255, 255, 255), true, DT_CENTER);
}

int AddRuleModalHitTest(POINT pt) {
    RECT c;
    GetClientRect(g_hMain, &c);
    RECT card = AddRuleModalCard(c);
    RECT ok = AddRuleModalOk(card), cancel = AddRuleModalCancel(card);
    if (PtInRect(&ok, pt)) return IDC_M_OK;
    if (PtInRect(&cancel, pt)) return IDC_M_CANCEL;
    return 0;
}

bool AddRuleModalKey(WPARAM vk) {
    if (vk == VK_ESCAPE) { AddRuleModalClose(false); return true; }
    if (vk == VK_RETURN) { AddRuleModalClose(true); return true; }
    return false;
}

static LRESULT CALLBACK AddRuleEditSubclassProc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                                UINT_PTR id, DWORD_PTR) {
    if (msg == WM_KEYDOWN) {
        if (wp == VK_RETURN) { AddRuleModalClose(true); return 0; }
        if (wp == VK_ESCAPE) { AddRuleModalClose(false); return 0; }
    }
    if (msg == WM_CHAR && (wp == L'\r' || wp == L'\n' || wp == 27)) return 0; // 吞掉回车/esc 的提示音
    return DefSubclassProc(h, msg, wp, lp);
}

// ---------- 日志查看弹层（设置页「查看日志」打开：应用内只读视图 + 清空） ----------
LogViewModal g_logModal;
static std::wstring s_logText;

static void LogReload() {
    s_logText.clear();
    std::wstring path = ExeDir() + L"/TaskbarManager.log";
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) { s_logText = Tr(L"（暂无日志）"); return; }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    if (size < 0) size = 0;
    long start = size > 8192 ? size - 8192 : 0;      // 只看末尾 8 KB
    fseek(f, start, SEEK_SET);
    std::string bytes;
    if (size > start) {
        bytes.resize((size_t)(size - start));
        size_t rd = fread(&bytes[0], 1, bytes.size(), f);
        bytes.resize(rd);
    }
    fclose(f);
    if (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF && (unsigned char)bytes[1] == 0xBB &&
        (unsigned char)bytes[2] == 0xBF)
        bytes.erase(0, 3);
    if (bytes.empty()) { s_logText = Tr(L"（暂无日志）"); return; }
    int n = MultiByteToWideChar(CP_UTF8, 0, bytes.c_str(), (int)bytes.size(), NULL, 0);
    if (n > 0) {
        s_logText.resize((size_t)n);
        MultiByteToWideChar(CP_UTF8, 0, bytes.c_str(), (int)bytes.size(), &s_logText[0], n);
    }
    size_t nl = s_logText.find(L'\n');              // 从行首开始显示，避免开头半行
    if (start > 0 && nl != std::wstring::npos) s_logText.erase(0, nl + 1);
}

static RECT LogCardRect(const RECT& c) {
    int w = Dpx(640), h = Dpx(470);
    if (w > c.right - Dpx(24)) w = c.right - Dpx(24);
    if (h > c.bottom - Dpx(24)) h = c.bottom - Dpx(24);
    return {(c.right - w) / 2, (c.bottom - h) / 2, (c.right + w) / 2, (c.bottom + h) / 2};
}
static RECT LogBtnRect(RECT card, int which) {      // 0=清空 1=关闭（右下并排）
    RECT close = { card.right - Dpx(20) - Dpx(86), card.bottom - Dpx(52), card.right - Dpx(20), card.bottom - Dpx(18) };
    if (which == 1) return close;
    return RECT{ close.left - Dpx(12) - Dpx(86), close.top, close.left - Dpx(12), close.bottom };
}

void LogViewOpen() { g_logModal.active = true; LogReload(); MainWindowRepaint(); }
void LogViewClose() { g_logModal.active = false; MainWindowRepaint(); }
void LogViewClear() {
    std::wstring path = ExeDir() + L"/TaskbarManager.log";
    FILE* f = _wfopen(path.c_str(), L"w");
    if (f) fclose(f);
    LogReload();
    MainWindowRepaint();
}
void LogViewPaint(HDC dc, RECT full) {
    {
        Graphics g(dc);
        SolidBrush b(Color(80, 0, 0, 0));
        g.FillRectangle(&b, RectF((REAL)full.left, (REAL)full.top,
                                  (REAL)(full.right - full.left), (REAL)(full.bottom - full.top)));
    }
    RECT card = LogCardRect(full);
    RECT sh = card;
    OffsetRect(&sh, Dpx(2), Dpx(4));
    DcRoundRect(dc, sh, Dpx(12), RGB(180, 188, 200));
    DcRoundRect(dc, card, Dpx(12), RGB(255, 255, 255));
    RECT t = { card.left + Dpx(20), card.top + Dpx(14), card.right - Dpx(20), card.top + Dpx(42) };
    DcText(dc, L"诊断日志", t, Dpx(17), C_TEXT, true);
    RECT body = { card.left + Dpx(20), card.top + Dpx(48), card.right - Dpx(20), card.bottom - Dpx(62) };
    DcTextMulti(dc, s_logText.c_str(), body, Dpx(12), C_TEXT);
    RECT clear = LogBtnRect(card, 0), close = LogBtnRect(card, 1);
    bool hc = g_hoverId == IDC_LOG_CLEAR, hk = g_hoverId == IDC_LOG_CLOSE;
    DcRoundRect(dc, clear, Dpx(8), hc ? RGB(235, 243, 253) : RGB(255, 255, 255), RGB(150, 185, 250), TRUE);
    DcText(dc, L"清空", clear, Dpx(14), C_BLUE, false, DT_CENTER);
    DcRoundRect(dc, close, Dpx(8), hk ? RGB(36, 96, 232) : C_BLUE);
    DcText(dc, L"关闭", close, Dpx(14), RGB(255, 255, 255), true, DT_CENTER);
}
int LogViewHitTest(POINT pt) {
    RECT c;
    GetClientRect(g_hMain, &c);
    RECT card = LogCardRect(c);
    RECT clear = LogBtnRect(card, 0), close = LogBtnRect(card, 1);
    if (PtInRect(&clear, pt)) return IDC_LOG_CLEAR;
    if (PtInRect(&close, pt)) return IDC_LOG_CLOSE;
    return 0;
}
bool LogViewKey(WPARAM vk) {
    if (vk == VK_ESCAPE) { LogViewClose(); return true; }
    return false;
}
