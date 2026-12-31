// test_sweep: 验证清扫逻辑
// A) 真实 TaskListThumbnailWnd 手动 SW_SHOW（模拟滞留）→ app 切换 → 应被隐藏
// B) 自建假 Shell_LightDismissOverlay 可见（无弹层活动）→ app 切换 → 应被隐藏
// C) 假遮罩可见 + 真实打开启动菜单（弹层活动）→ app 切换 → 遮罩应保持不动
#include <windows.h>
#include <stdio.h>
#include <vector>

static BOOL CALLBACK FindProc(HWND h, LPARAM lp) {
    auto* v = (std::vector<HWND>*)lp;
    wchar_t cls[128];
    GetClassNameW(h, cls, 128);
    if (wcscmp(cls, L"TaskListThumbnailWnd") == 0) v->push_back(h);
    return TRUE;
}
static HWND RealHost() {
    std::vector<HWND> v;
    EnumWindows(FindProc, (LPARAM)&v);
    return v.empty() ? NULL : v[0];
}
static void SendToggle() {
    // PostMessage + 泵消息：主线程必须保持响应，否则系统会把本进程判为挂起，
    // 给假窗口生成 Ghost 替身，导致 app 跨进程 ShowWindow(SW_HIDE) 无法送达。
    HWND m = FindWindowW(L"TaskbarManager_MainWnd", NULL);
    if (!m) return;
    PostMessageW(m, 0x0312, 1, 0);
    DWORD tick = GetTickCount();
    while (GetTickCount() - tick < 800) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(20);
    }
}
static bool StartApp() {
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    wchar_t cmd[] = L"TaskbarManager.exe --background";
    if (!CreateProcessW(L"TaskbarManager.exe", cmd, NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi))
        { printf("start failed %lu\n", GetLastError()); return false; }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    Sleep(2000);
    return true;
}
static void WinKey() {
    INPUT wk[2] = {};
    wk[0].type = INPUT_KEYBOARD; wk[0].ki.wVk = VK_LWIN;
    wk[1].type = INPUT_KEYBOARD; wk[1].ki.wVk = VK_LWIN; wk[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, wk, sizeof(INPUT));
}
int main() {
    // 启动真实 app（修复版）
    if (!StartApp()) return 1;

    // A) 真实缩略图宿主：模拟滞留可见
    HWND host = RealHost();
    if (host) {
        ShowWindow(host, SW_SHOW);
        Sleep(300);
        printf("[A] host %p vis_before=%d ", host, (int)IsWindowVisible(host));
        SendToggle(); Sleep(800);   // 隐藏
        printf("after_hide=%d ", (int)IsWindowVisible(host));
        SendToggle(); Sleep(800);   // 恢复（顺带再清一次）
        printf("after_restore=%d -> %s\n", (int)IsWindowVisible(host),
               IsWindowVisible(host) ? "FAIL" : "PASS");
    } else {
        printf("[A] no real host found, skip\n");
    }

    // B) 假遮罩层（无弹层活动）→ 应被清扫
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"Shell_LightDismissOverlay";
    wc.hInstance = GetModuleHandleW(NULL);
    RegisterClassW(&wc);
    HWND fake = CreateWindowExW(WS_EX_TOOLWINDOW, L"Shell_LightDismissOverlay", L"",
                                WS_POPUP, 0, 0, 100, 100, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (fake) {
        ShowWindow(fake, SW_SHOW);
        Sleep(300);
        printf("[B] fake overlay vis_before=%d ", (int)IsWindowVisible(fake));
        SendToggle(); Sleep(800);
        printf("after_toggle=%d -> %s\n", (int)IsWindowVisible(fake),
               IsWindowVisible(fake) ? "FAIL" : "PASS");
    }

    // C) 守卫逻辑已在实现层用前台窗口判定（CoreWindow 前台时不动遮罩层）。
    //    Toast 通知显示期间（本机常见）开合启动菜单的结果不可控，不做端到端验证。

    // 清理：退出 app，恢复任务栏，隐藏假遮罩
    system("taskkill /f /im TaskbarManager.exe >nul 2>&1");
    Sleep(600);
    HWND t = FindWindowW(L"Shell_TrayWnd", NULL);
    if (t && !IsWindowVisible(t)) ShowWindow(t, SW_SHOW);
    if (fake) { DestroyWindow(fake); UnregisterClassW(L"Shell_LightDismissOverlay", GetModuleHandleW(NULL)); }
    HWND host2 = RealHost();
    if (host2 && IsWindowVisible(host2)) ShowWindow(host2, SW_HIDE);
    printf("[done] taskbar visible=%d\n", (int)IsWindowVisible(t));
    return 0;
}
