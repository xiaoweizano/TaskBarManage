// 应用层胶水：状态应用、一键切换、退出还原、自启、热键管理。
#include "app.h"
#include <stdio.h>
#include <stdarg.h>

AppConfig g_cfg;
HideState g_hide;
HWND      g_hMain = NULL;
UINT      g_msgShowMain = 0;
float     g_dpiScale = 1.0f;
float     g_dpiOverride = 0;
int       g_activePage = NAV_OVERVIEW;
int       g_hoverId = 0;
HotkeyModal g_modal;

std::wstring ExePath() {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(NULL, buf, MAX_PATH);
    return buf;
}

std::wstring ExeDir() {
    std::wstring p = ExePath();
    size_t pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : p.substr(0, pos);
}

int Dpx(int x) { return (int)(x * g_dpiScale + 0.5f); }

// 按 g_hide 应用到系统，并刷新托盘与主窗口。
// UI 先行：强制同步重绘，再做可能耗时的跨进程系统调用，保证开关即时反馈。
void ApplyHideState() {
    MainWindowRepaint();
    if (g_hMain) UpdateWindow(g_hMain);
    SetDesktopIcons(!g_hide.icons);
    SetTaskbar(!g_hide.taskbar);
    TrayUpdate();
    WidgetSyncState();   // 悬浮窗：隐藏生效时收起，还原后回来
    AppendLog(L"hide icons=%d taskbar=%d", g_hide.icons ? 1 : 0, g_hide.taskbar ? 1 : 0);
}

// 全屏应用自动隐藏状态（见 FullscreenTick）
static bool g_fsHidden = false;    // 当前隐藏由全屏检测触发，退出全屏时自动还原
static bool g_fsSuppress = false;  // 全屏期间用户手动切换过：本次全屏不再自动隐藏
static bool g_fsIcons = false;     // 自动隐藏时被我们置为隐藏的项（退出全屏只还原这些）
static bool g_fsTaskbar = false;

// 显式用户操作（细粒度开关 / 一键切换）：接管全屏自动状态并应用
void ApplyHideChoice(bool icons, bool taskbar) {
    if (g_fsHidden || g_fsSuppress || IsFullscreenForeground()) {
        g_fsHidden = false;        // 显式操作接管状态
        g_fsSuppress = true;       // 本次全屏不再自动隐藏（退出全屏后由 FullscreenTick 清除）
        g_fsIcons = g_fsTaskbar = false;
    }
    g_hide.icons = icons;
    g_hide.taskbar = taskbar;
    ApplyHideState();
}

// 一键切换宏：全隐藏 ↔ 全还原（与细粒度开关实时同步）
void ToggleAll() {
    bool allHidden = g_hide.icons && g_hide.taskbar;
    ApplyHideChoice(!allHidden, !allHidden);
}

// 当前前台窗口是否为全屏应用（覆盖所在显示器、非桌面/任务栏/本程序）
bool IsFullscreenForeground() {
    HWND fg = GetForegroundWindow();
    if (!fg || fg == g_hMain) return false;
    wchar_t cls[64] = L"";
    GetClassNameW(fg, cls, 64);
    if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd") ||
        !wcscmp(cls, L"Shell_SecondaryTrayWnd") || !wcscmp(cls, L"TaskbarManager_MainWnd") ||
        !wcscmp(cls, L"TaskbarManager_Widget") || !wcscmp(cls, L"TaskbarManager_WidgetStrip"))
        return false;
    if (!IsWindowVisible(fg) || IsIconic(fg)) return false;
    if (IsZoomed(fg)) return false;   // 普通最大化窗口不算全屏（任务栏自动隐藏时其矩形会盖满显示器）
    if (GetWindowLongPtrW(fg, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return false;
    RECT r;
    if (!GetWindowRect(fg, &r)) return false;
    HMONITOR mon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(mi) };
    if (!GetMonitorInfoW(mon, &mi)) return false;
    return r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top &&
           r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom;
}

// 全屏检测：前台切换事件即时触发 + 每秒定时兜底。
// 模式 [General] FullscreenHide：0=关 1=隐藏任务栏+桌面图标 2=仅隐藏任务栏
void FullscreenTick() {
    if (g_cfg.fullscreenHide <= 0) {
        g_fsHidden = g_fsSuppress = false;
        g_fsIcons = g_fsTaskbar = false;
        return;
    }
    bool fs = IsFullscreenForeground();
    if (!fs) {
        g_fsSuppress = false;
        if (g_fsHidden) {
            g_fsHidden = false;
            bool changed = false;
            if (g_fsIcons && g_hide.icons) { g_hide.icons = false; changed = true; }
            if (g_fsTaskbar && g_hide.taskbar) { g_hide.taskbar = false; changed = true; }
            g_fsIcons = g_fsTaskbar = false;
            if (changed) {
                ApplyHideState();
                AppendLog(L"fullscreen hide: restore");
            }
        }
        return;
    }
    if (g_fsSuppress || g_fsHidden) return;
    bool wantIcons = (g_cfg.fullscreenHide == 1);
    bool needIcons = wantIcons && !g_hide.icons;
    bool needTaskbar = !g_hide.taskbar;
    if (!needIcons && !needTaskbar) return;   // 用户已经手动藏好了（含所要求的全部项）
    g_fsHidden = true;
    g_fsIcons = needIcons;
    g_fsTaskbar = needTaskbar;
    if (needIcons) g_hide.icons = true;
    if (needTaskbar) g_hide.taskbar = true;
    ApplyHideState();
    AppendLog(L"fullscreen hide: auto icons=%d taskbar=%d", needIcons ? 1 : 0, needTaskbar ? 1 : 0);
}

// 前台窗口切换事件（EVENT_SYSTEM_FOREGROUND）→ 转发主窗口立即做一次全屏检测
static HWINEVENTHOOK g_hFgHook = NULL;
static void CALLBACK FgEventProc(HWINEVENTHOOK, DWORD, HWND, LONG idObject, LONG, DWORD, DWORD) {
    if (idObject == OBJID_WINDOW && g_hMain) PostMessageW(g_hMain, WM_APP_FS_CHECK, 0, 0);
}
void InstallFullscreenHook() {
    if (!g_hFgHook)
        g_hFgHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL,
                                    FgEventProc, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
}
void RemoveFullscreenHook() {
    if (g_hFgHook) { UnhookWinEvent(g_hFgHook); g_hFgHook = NULL; }
}

// 一切显式退出路径的终点：无条件还原后退出（任务栏先行，见 hide.cpp 注释）
void ExitAndRestore() {
    SetTaskbar(true);
    SetDesktopIcons(true);
    IconsRestoreAllFromMemory();
    WinsRestoreAll();
    g_hide.icons = false;
    g_hide.taskbar = false;
    TrayRemove();
    if (g_hMain) DestroyWindow(g_hMain);
}

// ---------- 开机自启（HKCU\...\Run，写入 "path" --background） ----------
static const wchar_t* RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* RUN_VAL = L"TaskbarManager";

bool AutostartEnabled() {
    wchar_t buf[MAX_PATH * 2] = L"";
    DWORD size = sizeof(buf);
    return RegGetValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_VAL, RRF_RT_REG_SZ,
                        NULL, buf, &size) == ERROR_SUCCESS && buf[0];
}

void ToggleAutostart() {
    g_cfg.autostart = !g_cfg.autostart;
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_KEY, 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        if (g_cfg.autostart) {
            wchar_t cmd[MAX_PATH * 2];
            swprintf_s(cmd, Tr(L"\"%s\" --background"), ExePath().c_str());
            RegSetValueExW(key, RUN_VAL, 0, REG_SZ, (const BYTE*)cmd,
                           (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
        } else {
            RegDeleteValueW(key, RUN_VAL);
        }
        RegCloseKey(key);
    }
}

// ---------- 热键字符串 ----------
static void AppendKeyName(WORD vk, wchar_t* buf, int cch) {
    wchar_t key[64] = L"";
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) {
        key[0] = (wchar_t)vk; key[1] = 0;
    } else if (vk >= VK_F1 && vk <= VK_F24) {
        swprintf_s(key, Tr(L"F%d"), vk - VK_F1 + 1);
    } else {
        // 交给系统取名（数字小键盘、标点等）
        UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
        LONG lparam = (LONG)(sc << 16);
        if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) lparam |= 1 << 24; // 扩展位
        GetKeyNameTextW(lparam, key, 64);
    }
    wchar_t* end = buf + wcslen(buf);
    _snwprintf_s(end, cch - wcslen(buf), _TRUNCATE, L"%s%s", buf[0] ? L" + " : L"", key);
}

void HotkeyString(WORD mods, WORD vk, wchar_t* buf, int cch) {
    buf[0] = 0;
    if (mods & MOD_CONTROL) wcscat_s(buf, cch, L"Ctrl");
    if (mods & MOD_ALT)     wcscat_s(buf, cch, (buf[0] ? L" + Alt" : L"Alt"));
    if (mods & MOD_SHIFT)   wcscat_s(buf, cch, (buf[0] ? L" + Shift" : L"Shift"));
    if (mods & MOD_WIN)     wcscat_s(buf, cch, (buf[0] ? L" + Win" : L"Win"));
    AppendKeyName(vk, buf, cch);
}

// ---------- 热键注册 ----------
bool g_hkToggleOk = false, g_hkShowOk = false;   // 最近一次注册结果（快捷键页行内显示）

bool RegisterOneHotkey(HWND hwnd, int id, WORD mods, WORD vk) {
    return RegisterHotKey(hwnd, id, mods | MOD_NOREPEAT, vk) != 0;
}

bool RegisterAppHotkeys(HWND hwnd) {
    bool ok1 = RegisterOneHotkey(hwnd, HOTKEY_TOGGLE, g_cfg.toggleMods, g_cfg.toggleVK);
    bool ok2 = RegisterOneHotkey(hwnd, HOTKEY_SHOWMAIN, g_cfg.showMods, g_cfg.showVK);
    g_hkToggleOk = ok1;
    g_hkShowOk = ok2;
    if (!ok1 || !ok2) {
        wchar_t msg[512] = L"";
        if (!ok1) {
            wchar_t hs[64];
            HotkeyString(g_cfg.toggleMods, g_cfg.toggleVK, hs, 64);
            swprintf_s(msg, Tr(L"快捷键 %s 注册失败，可能已被其他程序占用，可在「快捷键」页更改。"), hs);
        }
        if (!ok2) {
            wchar_t hs[64];
            HotkeyString(g_cfg.showMods, g_cfg.showVK, hs, 64);
            wchar_t msg2[256];
            swprintf_s(msg2, Tr(L"\r\n快捷键 %s 注册失败，可能已被其他程序占用。"), hs);
            wcscat_s(msg, msg2);
        }
        MessageBoxW(hwnd, msg, APP_NAME, MB_ICONWARNING);
    }
    return ok1 && ok2;
}

void UnregisterAppHotkeys(HWND hwnd) {
    UnregisterHotKey(hwnd, HOTKEY_TOGGLE);
    UnregisterHotKey(hwnd, HOTKEY_SHOWMAIN);
}

// 改键：失败时回滚旧键并返回 false（DESIGN.md §3.3 冲突保留原值）
bool ReapplyHotkey(HWND hwnd, int id, WORD mods, WORD vk) {
    UnregisterHotKey(hwnd, id);
    if (RegisterOneHotkey(hwnd, id, mods, vk)) {
        if (id == HOTKEY_TOGGLE) { g_cfg.toggleMods = mods; g_cfg.toggleVK = vk; g_hkToggleOk = true; }
        else                     { g_cfg.showMods = mods;   g_cfg.showVK = vk;   g_hkShowOk = true; }
        ConfigSave();
        MainWindowRepaint();
        return true;
    }
    bool back = RegisterOneHotkey(hwnd, id,
        id == HOTKEY_TOGGLE ? g_cfg.toggleMods : g_cfg.showMods,
        id == HOTKEY_TOGGLE ? g_cfg.toggleVK : g_cfg.showVK);
    if (id == HOTKEY_TOGGLE) g_hkToggleOk = back; else g_hkShowOk = back;
    return false;
}

// ---------- 低级键盘钩子热键（双保险） ----------
// 第三方低级钩子（截图/键盘工具）会间歇性吞掉 Ctrl+Alt+ 组合键，使 RegisterHotKey
// 收不到按键（注册成功但静默失效）。本钩子后安装则先于它们收到按键：匹配即吞掉
// 直达处理；放行时按键继续走系统热键 → WM_HOTKEY 兜底。两路互斥，不会双触发。
static HHOOK g_hLLHook = NULL;

static LRESULT CALLBACK LowLevelKeyProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)) {
        KBDLLHOOKSTRUCT* k = (KBDLLHOOKSTRUCT*)lp;
        if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000)) {
            if (k->vkCode == g_cfg.toggleVK) {
                PostMessageW(g_hMain, WM_APP_HK_TOGGLE, 0, 0);
                return 1;
            }
            if (k->vkCode == g_cfg.showVK) {
                PostMessageW(g_hMain, WM_APP_HK_SHOW, 0, 0);
                return 1;
            }
        }
    }
    return CallNextHookEx(g_hLLHook, code, wp, lp);
}

void InstallKeyHook(HWND hwnd) {
    (void)hwnd;
    g_hLLHook = SetWindowsHookExW(WH_KEYBOARD_LL, LowLevelKeyProc, GetModuleHandleW(NULL), 0);
}

void RemoveKeyHook() {
    if (g_hLLHook) { UnhookWindowsHookEx(g_hLLHook); g_hLLHook = NULL; }
}

// ---------- 诊断日志 / 配置目录 ----------
void AppendLog(const wchar_t* fmt, ...) {
    if (!g_cfg.log) return;
    std::wstring path = ExeDir() + L"/TaskbarManager.log";
    // 轮转：超过 1 MB 直接清空重新记
    WIN32_FILE_ATTRIBUTE_DATA fad = {};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad) &&
        fad.nFileSizeHigh == 0 && fad.nFileSizeLow > 1024 * 1024)
        DeleteFileW(path.c_str());
    FILE* f = _wfopen(path.c_str(), L"a, ccs=UTF-8");
    if (!f) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fwprintf(f, L"[%04d-%02d-%02d %02d:%02d:%02d] ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    va_list ap;
    va_start(ap, fmt);
    vfwprintf(f, fmt, ap);
    va_end(ap);
    fwprintf(f, L"\n");
    fclose(f);
}

void OpenConfigDir() {
    ShellExecuteW(NULL, L"open", ExeDir().c_str(), NULL, NULL, SW_SHOWNORMAL);
}

void OpenLogFile() {
    std::wstring log = ExeDir() + L"/TaskbarManager.log";
    if (GetFileAttributesW(log.c_str()) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxW(g_hMain, Tr(L"日志尚未生成：请先在「设置」页打开「诊断日志」，之后重启程序开始记录。"),
                    APP_NAME, MB_OK | MB_ICONINFORMATION);
        return;
    }
    ShellExecuteW(NULL, L"open", log.c_str(), NULL, NULL, SW_SHOWNORMAL);
}
