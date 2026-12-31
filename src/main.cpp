// 入口：单实例互斥、DPI 感知、还原不变式路径 2（启动清除残留）与 4（崩溃兜底）、消息循环。
#include "app.h"
#include <psapi.h>

static LONG WINAPI CrashHandler(EXCEPTION_POINTERS* ep) {
    // 先记一条崩溃日志（[General] Log=1 时才会写入）
    if (ep && ep->ExceptionRecord)
        AppendLog(L"crash code=0x%08lX addr=%p", ep->ExceptionRecord->ExceptionCode,
                  ep->ExceptionRecord->ExceptionAddress);
    // 尽力还原（还原不变式路径 4）；最终保障是下次启动的无条件还原
    SetTaskbar(true);
    SetDesktopIcons(true);
    IconsRestoreAllFromMemory();
    WinsRestoreAll();
    return EXCEPTION_EXECUTE_HANDLER;
}

int APIENTRY wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR cmd, int) {
    g_msgShowMain = RegisterWindowMessageW(SHOWMAIN_MSG);

    // 单实例：第二实例唤起已有实例的主窗口后退出
    HANDLE mutex = CreateMutexW(NULL, TRUE, MUTEX_NAME);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        PostMessageW(HWND_BROADCAST, g_msgShowMain, 0, 0);
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    // 图标级隐藏自测：藏第 9 个桌面图标（第二列起）2 秒后恢复退出（test_icons.exe 使用）
    if (cmd && wcsstr(cmd, L"--icon-test")) {
        IconsRefreshList();
        int pick = IconsCount() > 9 ? 9 : (IconsCount() > 0 ? 0 : -1);
        if (pick >= 0) {
            IconToggleHidden(IconName(pick));
            Sleep(2000);
            IconToggleHidden(IconName(pick));
        }
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    // 应用窗口级隐藏自测：藏 notepad 窗口 2 秒后显示（test_apps.exe 使用）
    if (cmd && wcsstr(cmd, L"--app-test")) {
        AppSetVisibleForTest(L"notepad", false);
        Sleep(2000);
        AppSetVisibleForTest(L"notepad", true);
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    // 窗口隐藏规则自测：给已运行的 notepad 窗口加规则 2 秒后还原退出（test_wins.exe 使用）
    if (cmd && wcsstr(cmd, L"--win-test")) {
        Sleep(500); // 等测试程序开好 notepad
        WinsRefreshList();
        for (int i = 0; i < WinsCount(); i++) {
            if (WinName(i) == L"notepad") {
                WinToggleRule(i);
                Sleep(2000);
                WinToggleRule(i);
                break;
            }
        }
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    // Per-Monitor v2 DPI 感知（Win10 1703+；值 -4 即 PER_MONITOR_AWARE_V2）
    typedef BOOL(WINAPI * SetDpiCtxFn)(void*);
    auto setDpi = (SetDpiCtxFn)GetProcAddress(GetModuleHandleW(L"user32.dll"),
                                              "SetProcessDpiAwarenessContext");
    if (setDpi) setDpi((void*)-4);

    bool background = cmd && wcsstr(cmd, L"--background") != NULL; // 自启时后台驻留
    // 高 DPI 回归测试钩子：--dpi 1.5 强制按该缩放绘制（不影响正常使用）
    if (cmd) {
        const wchar_t* dp = wcsstr(cmd, L"--dpi ");
        if (dp) {
            float v = (float)_wtof(dp + 6);
            if (v >= 1.0f && v <= 4.0f) g_dpiOverride = v;
        }
    }

    DrawInit();
    ConfigLoad();
    ThemeSync();
    g_cfg.autostart = AutostartEnabled();
    AppendLog(L"start " APP_VERSION L"%ls", background ? L" (background)" : L"");
    SetUnhandledExceptionFilter(CrashHandler);

    if (!MainWindowCreate(hInst)) return 1;
    // 还原不变式：启动清除残留（ADR 0002 路径 2）。任务栏先行，见 hide.cpp 注释。
    RestoreAllOnStartup();
    WinsStartup();          // 窗口规则：崩溃残留还原 → 加载偏好 → 重新应用
    InstallWinEventHook(g_hMain); // 规则名单内程序的新窗口自动应用
    InstallFullscreenHook();      // 前台窗口切换 → 全屏自动隐藏即时检测
    // --rule <exe>：启动时启用一条窗口隐藏规则（测试/高级用法；支持尾部 * 通配，自动归一化）
    if (cmd) {
        const wchar_t* r = wcsstr(cmd, L"--rule ");
        if (r) WinsAddRule(r + 7);
    }
    RegisterAppHotkeys(g_hMain);
    TrayAdd(g_hMain);
    WidgetCreate(hInst); // 任务栏常驻条 + 悬停面板（可在托盘菜单关闭）
    UpdateCheckStartupAsync(g_hMain); // 启动静默检查更新（[General] CheckUpdateOnStart + UpdateUrl）
    if (!background && !g_cfg.startMin) MainWindowShow(); // startMin：启动直接驻留托盘，不弹主窗口

    // UI 资源加载完毕后修剪工作集，空闲占用更低（页面按需软调回，无性能损失）
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    DrawUninit();
    if (mutex) CloseHandle(mutex);
    return 0;
}
