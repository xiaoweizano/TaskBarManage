// test_apps: 应用窗口级隐藏验证
// 启动 notepad -> 驱动 exe --app-test（藏窗口 2 秒后显示）-> 验证窗口可见性序列
// SW_HIDE 一个应用的全部顶层窗口 = 任务栏按钮随之消失（验证窗口可见性即验证按钮消失）
#include <windows.h>
#include <stdio.h>

static HWND g_np = NULL;

static BOOL CALLBACK FindNp(HWND h, LPARAM) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!pid) return TRUE;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (p) {
        wchar_t path[MAX_PATH] = L"";
        DWORD size = MAX_PATH;
        if (QueryFullProcessImageNameW(p, 0, path, &size)) {
            wchar_t* s = path;
            for (wchar_t* c = path; *c; c++)
                if (*c == L'\\') s = c + 1;
            if (_wcsicmp(s, L"notepad.exe") == 0 && IsWindowVisible(h)) g_np = h;
        }
        CloseHandle(p);
    }
    return g_np ? FALSE : TRUE;
}

int main() {
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(L"C:\\Windows\\notepad.exe", NULL, NULL, NULL, FALSE, 0,
                        NULL, NULL, &si, &pi)) {
        printf("FAIL: cannot launch notepad (%lu)\n", GetLastError());
        return 1;
    }
    for (int i = 0; i < 20 && !g_np; i++) {
        Sleep(200);
        EnumWindows(FindNp, 0);
    }
    if (!g_np) { printf("FAIL: notepad window not found\n"); return 1; }
    BOOL v0 = IsWindowVisible(g_np);
    printf("before hide  : visible=%d (expect 1)\n", v0);

    // 驱动 exe --app-test（主实例需先退出以释放单实例互斥）
    system("taskkill /f /im TaskbarManager.exe >nul 2>&1");
    Sleep(500);
    STARTUPINFOW si2 = { sizeof(si2) };
    PROCESS_INFORMATION pi2 = {};
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    wchar_t cmdline[] = L"TaskbarManager.exe --app-test";
    if (!CreateProcessW(L"TaskbarManager.exe", cmdline, NULL, NULL, FALSE, 0,
                        NULL, cwd, &si2, &pi2)) {
        printf("FAIL: cannot launch app-test (%lu)\n", GetLastError());
        return 1;
    }
    Sleep(800);
    BOOL v1 = IsWindowVisible(g_np);
    printf("during hide  : visible=%d (expect 0)  <- 任务栏按钮随之消失\n", v1);
    WaitForSingleObject(pi2.hProcess, 5000);
    CloseHandle(pi2.hProcess); CloseHandle(pi2.hThread);
    BOOL v2 = IsWindowVisible(g_np);
    printf("after restore: visible=%d (expect 1)\n", v2);

    system("taskkill /f /im notepad.exe >nul 2>&1");
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    BOOL pass = v0 && !v1 && v2;
    printf("%s\n", pass ? "PASS" : "FAIL");
    return pass ? 0 : 1;
}
