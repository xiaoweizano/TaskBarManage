// test_smoke: M1 核心链路回归（C++ 版，确定性驱动）
// 启动 -> WM_HOTKEY 一键隐藏 -> 强杀(模拟崩溃) -> 残留确认 -> 重启 -> 启动还原 -> 二轮切换
#include <windows.h>
#include <stdio.h>

static bool TrayVisible() {
    return IsWindowVisible(FindWindowW(L"Shell_TrayWnd", NULL)) != FALSE;
}
static DWORD IconsReg() {
    DWORD v = 0, size = sizeof(v), type = 0;
    if (RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced",
        L"HideIcons", RRF_RT_REG_DWORD, &type, &v, &size) != ERROR_SUCCESS) return (DWORD)-1;
    return v;
}
static void Log(const char* tag, const char* note) {
    printf("%-22s: tray=%d icons=%lu  %s\n", tag, (int)TrayVisible(), IconsReg(), note);
}
static void SendToggle() {
    HWND m = FindWindowW(L"TaskbarManager_MainWnd", NULL);
    if (m) SendMessageW(m, 0x0312, 1, 0); // WM_HOTKEY, HOTKEY_TOGGLE
}
static bool StartApp() {
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    wchar_t cmdline[] = L"TaskbarManager.exe --background";
    if (!CreateProcessW(L"TaskbarManager.exe", cmdline,
                        NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi)) {
        printf("start failed: %lu\n", GetLastError());
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    Sleep(2000);
    return true;
}
static void KillApp() {
    system("taskkill /f /im TaskbarManager.exe >nul 2>&1");
    Sleep(1000);
}
// 真实键盘注入（走低级钩子链，与用户真实按键同路径）
static void SendCtrlAltH() {
    BYTE seq[3] = {0x11, 0x12, 0x48}; // Ctrl Alt H
    for (int i = 0; i < 3; i++) keybd_event(seq[i], 0, 0, 0);
    Sleep(80);
    for (int i = 2; i >= 0; i--) keybd_event(seq[i], 0, KEYEVENTF_KEYUP, 0);
}
int main() {
    Log("[0] initial", "");
    if (!StartApp()) return 1;
    Log("[1] started", "");
    SendToggle(); Sleep(1500);
    Log("[2] toggled", "expect tray=0 icons=1");
    KillApp();
    Log("[3] killed", "residue expected");
    if (!StartApp()) return 1;
    Log("[4] restart t=2s", "expect tray=1 icons=0");
    Sleep(3000);
    Log("[4] restart t=5s", "");
    SendToggle(); Sleep(1500);
    Log("[6] toggle round2", "expect tray=0 icons=1");
    SendToggle(); Sleep(1500);
    Log("[7] restored", "expect tray=1 icons=0");
    // 真实键盘注入：按键先经过本程序的低级钩子（后启动 = 链头），吞键直达 WM_APP_HK_TOGGLE
    SendCtrlAltH(); Sleep(1500);
    Log("[8] hotkey inject", "expect tray=0 icons=1");
    SendCtrlAltH(); Sleep(1500);
    Log("[9] hotkey inject2", "expect tray=1 icons=0");
    KillApp();
    Log("[5] final", "");
    // 兜底还原
    if (!TrayVisible()) {
        HWND t = FindWindowW(L"Shell_TrayWnd", NULL);
        if (t) ShowWindow(t, SW_SHOW);
        printf("[!] taskbar force-restored\n");
    }
    if (IconsReg() == 1) {
        DWORD v = 0;
        RegSetValueExW(HKEY_CURRENT_USER,
            L"HideIcons", 0, REG_DWORD, (const BYTE*)&v, sizeof(v));
        printf("[!] hideicons force-restored\n");
    }
    return 0;
}
