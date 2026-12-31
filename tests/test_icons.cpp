// probe2: 图标级隐藏闭环验证——启动 exe --icon-test，采样 item0 位置变化
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>

static HWND g_lv = NULL;

static bool GetPos(HWND lv, int index, POINT& pt) {
    DWORD pid = 0;
    GetWindowThreadProcessId(lv, &pid);
    HANDLE p = OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!p) return false;
    void* mem = VirtualAllocEx(p, NULL, sizeof(POINT), MEM_COMMIT, PAGE_READWRITE);
    if (!mem) { CloseHandle(p); return false; }
    SendMessageW(lv, LVM_GETITEMPOSITION, (WPARAM)index, (LPARAM)mem);
    bool ok = ReadProcessMemory(p, mem, &pt, sizeof(pt), NULL) != FALSE;
    VirtualFreeEx(p, mem, 0, MEM_RELEASE);
    CloseHandle(p);
    return ok;
}

int main() {
    HWND pm = FindWindowW(L"Progman", NULL);
    HWND dv = pm ? FindWindowExW(pm, NULL, L"SHELLDLL_DefView", NULL) : NULL;
    if (!dv) {
        // SHELLDLL_DefView 可能挂在 WorkerW 下（桌面图标切换后 explorer 重建视图）
        HWND w = NULL;
        while (!dv && (w = FindWindowExW(NULL, w, L"WorkerW", NULL)) != NULL)
            dv = FindWindowExW(w, NULL, L"SHELLDLL_DefView", NULL);
    }
    g_lv = dv ? FindWindowExW(dv, NULL, L"SysListView32", NULL) : NULL;
    if (!g_lv) { printf("listview not found\n"); return 1; }
    int n = (int)SendMessageW(g_lv, LVM_GETITEMCOUNT, 0, 0);
    printf("icons: %d\n", n);

    // 读 item9（第二列起，验证绝对坐标屏外移动）
    int probe = n > 9 ? 9 : 0;
    POINT p0 = {};
    GetPos(g_lv, probe, p0);
    printf("item%d initial: %ld,%ld\n", probe, p0.x, p0.y);

    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    wchar_t exe[MAX_PATH * 2] = L"";
    GetCurrentDirectoryW(MAX_PATH, exe);
    wcscat_s(exe, L"\\TaskbarManager.exe");            // 测试在 tests\ 子目录：以当前目录（工程根）定位 exe
    wchar_t cmd[MAX_PATH * 2 + 32] = L"";
    swprintf_s(cmd, L"\"%ls\" --icon-test", exe);
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        printf("launch failed: %lu\n", GetLastError());
        return 1;
    }
    bool seenOff = false;
    for (int i = 0; i < 14; i++) {
        Sleep(300);
        POINT p = {};
        GetPos(g_lv, probe, p);
        printf("t=%.1fs: %ld,%ld\n", (i + 1) * 0.3, p.x, p.y);
        if (p.x < 0 && p.x > -200) seenOff = true; // 移出屏幕左缘两格
    }
    WaitForSingleObject(pi.hProcess, 5000);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    POINT pf = {};
    GetPos(g_lv, probe, pf);
    printf("seen-offscreen: %s (expect true)\n", seenOff ? "true" : "false");
    printf("final: %ld,%ld  initial: %ld,%ld  -> %s\n",
           pf.x, pf.y, p0.x, p0.y,
           (pf.x == p0.x && pf.y == p0.y) ? "RESTORED OK" : "MISMATCH");
    return 0;
}
