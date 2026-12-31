// 隐藏引擎：桌面图标 + 任务栏（含托盘区）。全部普通用户权限。
#include "app.h"

// 桌面 SHELLDLL_DefView 通常在 Progman 下，个别情况在 WorkerW 下
HWND FindDefView() {
    HWND progman = FindWindowW(L"Progman", NULL);
    if (!progman) return NULL;
    HWND dv = FindWindowExW(progman, NULL, L"SHELLDLL_DefView", NULL);
    if (dv) return dv;
    HWND w = NULL;
    while ((w = FindWindowExW(NULL, w, L"WorkerW", NULL)) != NULL) {
        dv = FindWindowExW(w, NULL, L"SHELLDLL_DefView", NULL);
        if (dv) return dv;
    }
    return NULL;
}

// 桌面图标列表（SysListView32）
HWND FindDesktopIconList() {
    HWND dv = FindDefView();
    return dv ? FindWindowExW(dv, NULL, L"SysListView32", NULL) : NULL;
}

static bool ReadIconsHidden() {
    DWORD v = 0, size = sizeof(DWORD), type = 0;
    LSTATUS st = RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced",
        L"HideIcons", RRF_RT_REG_DWORD, &type, &v, &size);
    return st == ERROR_SUCCESS && v != 0;
}

bool SetDesktopIcons(bool show) {
    HWND dv = FindDefView();
    if (!dv) return false;
    bool curHidden = ReadIconsHidden();
    if (curHidden == !show) return true; // 已是目标态
    // toggle 命令，explorer 同时维护 HideIcons 注册表值。
    // 必须 PostMessage：SendMessage 会在 explorer 重建桌面视图期间（可达数秒）同步阻塞调用方
    PostMessageW(dv, WM_COMMAND, 0x7402, 0);
    return true;
}

bool IsIconsHidden() {
    return ReadIconsHidden();
}

// 是否有 shell 弹层正持有焦点（启动 / 搜索 / 通知中心等打开时，其宿主
// Windows.UI.Core.CoreWindow 处于前台且未 cloak）。
// 注意两点：
//  - 不能只按 cloak 判定：Toast 通知（"新通知"）显示期间 cloak=0 但属于非激活
//    窗口（不抢焦点、不依赖遮罩层做点击消失），按 cloak 判定会让卡死遮罩层
//    永远无法清扫；
//  - 也不能只按前台类名判定："Windows 输入体验"等常驻 CoreWindow 会在无真实
//    弹层时残留前台（cloak=2），按前台判定会同样误跳过清扫。
// 两者结合：前台是 CoreWindow 且 DWM cloak=0 才视为弹层活动。
static bool ShellFlyoutFocused() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    wchar_t cls[64];
    if (!GetClassNameW(fg, cls, 64) || wcscmp(cls, L"Windows.UI.Core.CoreWindow") != 0)
        return false;
    typedef HRESULT (WINAPI *GetAttrFn)(HWND, DWORD, PVOID, DWORD);
    static GetAttrFn getAttr = (GetAttrFn)GetProcAddress(GetModuleHandleW(L"dwmapi.dll"),
                                                         "DwmGetWindowAttribute");
    if (!getAttr) return true; // 查不了 cloak 状态时宁可不动遮罩层
    DWORD cloaked = 0;
    return getAttr(fg, 14 /*DWMWA_CLOAKED*/, &cloaked, sizeof(cloaked)) == S_OK && cloaked == 0;
}

// 清扫任务栏瞬时 UI 残留。
// 任务栏窗口被外部 SW_HIDE 时，explorer 不会回收两类瞬时辅助窗，且互相放大成
// 用户可见的"多出几个窗口"：
//   - TaskListThumbnailWnd（悬停缩略图宿主）：滞留可见后，每次悬停都往里叠加预览
//     窗格，恢复操作后屏幕底部残留成排缩略图；
//   - Shell_LightDismissOverlay（弹层伴生全屏遮罩）：隐藏/恢复期间弹层（Toast 等）
//     恰好开合会使其收边路径失效而卡死，卡死后吃掉任务栏区域的鼠标输入，使预览
//     的正常关闭路径失效，进一步造成上面的缩略图残留。
// 二者均为 explorer 自建自管的无属主辅助窗：外部隐藏无副作用，explorer 需要
// 时会重新显示/重建。遮罩层仅在无弹层持有焦点时清扫，避免破坏"点击空白处
// 关闭启动菜单"等正常行为。
static void SweepTaskbarTransientUI() {
    HWND prev = NULL;
    while ((prev = FindWindowExW(NULL, prev, L"TaskListThumbnailWnd", NULL)) != NULL)
        if (IsWindowVisible(prev)) ShowWindow(prev, SW_HIDE);
    if (!ShellFlyoutFocused()) {
        HWND prevOv = NULL;
        while ((prevOv = FindWindowExW(NULL, prevOv, L"Shell_LightDismissOverlay", NULL)) != NULL)
            if (IsWindowVisible(prevOv)) ShowWindow(prevOv, SW_HIDE);
    }
}

bool SetTaskbar(bool show) {
    // 先清瞬时残留再切换：预览窗格/遮罩层对隐藏与恢复后的画面都是杂质
    SweepTaskbarTransientUI();
    // 同步 SetWindowPos：SWP_ASYNCWINDOWPOS 投递在 explorer 忙碌时可能不可靠。
    // UI 即时反馈已由 ApplyHideState 的"先重绘后调用"顺序保证。
    UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE
               | (show ? SWP_SHOWWINDOW : SWP_HIDEWINDOW);
    HWND h = FindWindowW(L"Shell_TrayWnd", NULL);
    if (h) SetWindowPos(h, NULL, 0, 0, 0, 0, flags);
    HWND prev = NULL;
    while ((prev = FindWindowExW(NULL, prev, L"Shell_SecondaryTrayWnd", NULL)) != NULL)
        SetWindowPos(prev, NULL, 0, 0, 0, 0, flags);
    return h != NULL;
}

bool IsTaskbarHidden() {
    HWND h = FindWindowW(L"Shell_TrayWnd", NULL);
    return h && !IsWindowVisible(h);
}

// ---------- 系统原生自动隐藏（任务栏管理页，M2） ----------
// Win10 上 shell 没有公开的进程内切换接口：ABM_SETAUTOHIDEBAR 对真实任务栏
// 无效（实测 shell 接受调用但不改变行为），广播 WM_SETTINGCHANGE 也不会让
// explorer 重载。唯一可靠途径是写系统设置同款存储 StuckRects3
// （"Settings" 二进制块 byte[8]：0x02=关 / 0x03=开，byte[12]=任务栏贴边），
// 切换生效需要 explorer 重启 —— UI 层负责询问用户后重启（见 ui_pages.cpp）。
static const wchar_t* SR3_KEY =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StuckRects3";

// 读 byte[8]（0x03 = 自动隐藏开）。块不足 12 字节视为关闭。
bool TaskbarAutoHide() {
    BYTE buf[64] = {};
    DWORD size = sizeof(buf);
    if (RegGetValueW(HKEY_CURRENT_USER, SR3_KEY, L"Settings",
                     RRF_RT_REG_BINARY, NULL, buf, &size) != ERROR_SUCCESS)
        return false;
    return size >= 12 && buf[8] == 0x03;
}

bool TaskbarSetAutoHide(bool on) {
    BYTE buf[64] = {};
    DWORD size = sizeof(buf);
    if (RegGetValueW(HKEY_CURRENT_USER, SR3_KEY, L"Settings",
                     RRF_RT_REG_BINARY, NULL, buf, &size) != ERROR_SUCCESS || size < 12)
        return false;
    if (buf[8] == (on ? 0x03 : 0x02)) return true; // 已是目标态
    buf[8] = on ? 0x03 : 0x02;
    return RegSetKeyValueW(HKEY_CURRENT_USER, SR3_KEY, L"Settings",
                           REG_BINARY, buf, size) == ERROR_SUCCESS;
}

// 重启资源管理器使任务栏设置生效。winlogon 的 AutoRestartShell（默认开）会
// 自动拉起 explorer；本程序经 TaskbarCreated 广播重挂托盘图标并重应用隐藏态。
void TaskbarRestartExplorer() {
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    system("taskkill /f /im explorer.exe >nul 2>&1");
    Sleep(1200);
    wchar_t exe[MAX_PATH] = L"C:\\Windows\\explorer.exe";
    wchar_t args[] = L"explorer";
    CreateProcessW(exe, args, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

// 还原不变式（ADR 0002）：启动时无条件还原残留状态。
// 任务栏先行：其恢复即时；图标 toggle 会触发 explorer 重绘桌面，排后。
void RestoreAllOnStartup() {
    SetTaskbar(true);
    SetDesktopIcons(true);
    IconsRestoreFromIni(); // 图标级隐藏的崩溃残留（ini 名单）
    g_hide.icons = false;
    g_hide.taskbar = false;
}
