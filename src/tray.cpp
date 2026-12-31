// 程序托盘图标：两态取自 exe 内嵌图标资源（正常蓝 / 隐藏生效红），右键菜单，双击开主窗口。
#include "app.h"

#define TRAY_ID 1

static HICON g_hTrayIcon = NULL;
static bool  g_trayAdded = false;
static wchar_t g_lastTip[128] = L"";

// 托盘提示：随状态变化（隐藏生效 / 已隐藏窗口数 / 热键）
static void BuildTip(bool hidden, wchar_t* out, int cch) {
    if (hidden) {
        lstrcpynW(out, Tr(L"Taskbar Manager - 临时隐藏已生效（再按热键还原）"), cch);
        return;
    }
    int n = WinsHiddenTotal();
    wchar_t hs[64];
    HotkeyString(g_cfg.toggleMods, g_cfg.toggleVK, hs, 64);
    if (WinRulesPaused())
        swprintf_s(out, (size_t)cch, Tr(L"Taskbar Manager - 规则已暂停（%s 一键隐藏）"), hs);
    else if (n > 0)
        swprintf_s(out, (size_t)cch, Tr(L"Taskbar Manager - 已隐藏窗口 %d 个（%s 一键隐藏）"), n, hs);
    else
        swprintf_s(out, (size_t)cch, Tr(L"Taskbar Manager - 一键隐藏图标和任务栏（%s）"), hs);
}

static void ReplaceTrayIcon(bool hidden) {
    int size = GetSystemMetrics(SM_CXSMICON);   // 通知区用小图标尺寸（16 Dpx @100%）
    HICON hNew = (HICON)LoadImageW(GetModuleHandleW(NULL),
                                   MAKEINTRESOURCEW(hidden ? IDI_APP_HIDDEN : IDI_APP),
                                   IMAGE_ICON, size, size, 0);
    if (!hNew) return;

    NOTIFYICONDATAW ni = {};
    ni.cbSize = sizeof(ni);
    ni.hWnd = g_hMain;
    ni.uID = TRAY_ID;
    // NIF_MESSAGE 必须显式给出，否则点击事件永远到不了窗口（曾因漏设导致托盘菜单无效）
    ni.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    ni.uCallbackMessage = WM_APP_TRAY;
    BuildTip(hidden, ni.szTip, ARRAYSIZE(ni.szTip));
    lstrcpynW(g_lastTip, ni.szTip, ARRAYSIZE(g_lastTip));
    ni.hIcon = hNew;
    Shell_NotifyIconW(g_trayAdded ? NIM_MODIFY : NIM_ADD, &ni);
    g_trayAdded = true;
    if (g_hTrayIcon) { DestroyIcon(g_hTrayIcon); g_hTrayIcon = NULL; }
    g_hTrayIcon = hNew;
}

// 1s 轮询：只有提示文字变化时才发 NIM_MODIFY（开销很小）
void TrayUpdateTip() {
    if (!g_trayAdded) return;
    wchar_t tip[128] = L"";
    BuildTip(g_hide.icons && g_hide.taskbar, tip, ARRAYSIZE(tip));
    if (wcscmp(tip, g_lastTip) == 0) return;
    lstrcpynW(g_lastTip, tip, ARRAYSIZE(g_lastTip));
    NOTIFYICONDATAW ni = {};
    ni.cbSize = sizeof(ni);
    ni.hWnd = g_hMain;
    ni.uID = TRAY_ID;
    ni.uFlags = NIF_TIP;
    lstrcpynW(ni.szTip, tip, ARRAYSIZE(ni.szTip));
    Shell_NotifyIconW(NIM_MODIFY, &ni);
}

void TrayAdd(HWND hwnd) {
    ReplaceTrayIcon(g_hide.icons && g_hide.taskbar);
}

void TrayRemove() {
    if (!g_trayAdded) return;
    NOTIFYICONDATAW ni = {};
    ni.cbSize = sizeof(ni);
    ni.hWnd = g_hMain;
    ni.uID = TRAY_ID;
    Shell_NotifyIconW(NIM_DELETE, &ni);
    g_trayAdded = false;
    if (g_hTrayIcon) { DestroyIcon(g_hTrayIcon); g_hTrayIcon = NULL; }
}

void TrayUpdate() {
    if (!g_trayAdded) return;
    ReplaceTrayIcon(g_hide.icons && g_hide.taskbar);
}

// 托盘消息（由 ui_main 的 WndProc 转发）
void TrayHandleMessage(HWND hwnd, WPARAM wParam, LPARAM lParam) {
    switch (LOWORD(lParam)) {
    case WM_LBUTTONUP:          // 左键单击：打开主窗口
    case WM_LBUTTONDBLCLK:      // 双击同样打开（幂等）
        MainWindowShow();
        break;
    case WM_RBUTTONUP: {
        SetForegroundWindow(hwnd); // 让菜单在点击别处时正常消失
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, IDM_MENU_SHOWMAIN, Tr(L"打开主窗口"));
        AppendMenuW(menu, MF_STRING, IDM_MENU_OVERVIEW, Tr(L"打开概览"));
        AppendMenuW(menu, MF_STRING, IDM_MENU_SETTINGS, Tr(L"设置"));
        AppendMenuW(menu, MF_STRING, IDM_MENU_ABOUT, Tr(L"关于"));
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(menu, MF_STRING, IDM_MENU_TOGGLE,
                    (g_hide.icons && g_hide.taskbar) ? Tr(L"一键还原") : Tr(L"一键隐藏"));
        AppendMenuW(menu, MF_STRING | (g_cfg.widget ? MF_CHECKED : 0), IDM_MENU_WIDGET, Tr(L"显示悬浮窗"));
        {
            bool paused = WinRulesPaused();
            UINT flags = MF_STRING;
            if (!paused && !AnyWinRuleOn()) flags |= MF_GRAYED;   // 没有启用中的规则时置灰
            AppendMenuW(menu, flags, IDM_MENU_PAUSEWIN, paused ? Tr(L"恢复暂停的规则") : Tr(L"暂停全部规则"));
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
        AppendMenuW(menu, MF_STRING, IDM_MENU_EXIT, Tr(L"退出并还原"));
        POINT pt;
        GetCursorPos(&pt);
        SetForegroundWindow(hwnd);
        TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
        DestroyMenu(menu);
        PostMessageW(hwnd, WM_NULL, 0, 0);
        break;
    }
    default:
        break;
    }
}
