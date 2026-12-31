// 设置页：关闭行为 / 启动与诊断 / 外观与语言 / 退出 + 设置导出导入、恢复默认
#include "app.h"
#include "ui_kit.h"
#include "ui_settings.h"
#include <commdlg.h>
#include <stdio.h>
#include <string>

// ---------- 设置页（单张整幅卡片：关闭行为 / 启动与诊断 / 外观与语言 / 退出） ----------
struct SettingsLayout {
    RECT card, closeBtn, exitBtn, resetLink, exportLink, importLink;
    RECT startRow, startMinTg, logRow, logTg, stripRow, stripBtn, langRow, langBtn;
    RECT updRow, updTg, fsRow, fsBtn, darkRow, darkBtn, accentRow, accentTg, openDir, viewLog;
};
static void LayoutSettings(SettingsLayout& L) {
    L.card = UIPageFrame(g_rcContent);
    int top = L.card.top;
    L.closeBtn = {L.card.right - Dpx(16) - Dpx(150), top + Dpx(52),
                  L.card.right - Dpx(16), top + Dpx(52) + Dpx(34)};
    // 页头链接（右对齐，依次向左排）：恢复默认 / 导出 / 导入
    L.resetLink = HeaderLinkRect(L.card.right - Dpx(16), L.card.top, L"恢复默认", false);
    L.exportLink = HeaderLinkRect(L.resetLink.left - Dpx(14), L.card.top, L"导出", false);
    L.importLink = HeaderLinkRect(L.exportLink.left - Dpx(14), L.card.top, L"导入", false);
    // 开关 / 循环按钮行：行高 38，从 150 起顺序排
    const int y0 = 150, rh = 38;
    auto row = [&](int k) {
        RECT r = {L.card.left + Dpx(16), top + Dpx(y0 + k * rh), L.card.right - Dpx(16), top + Dpx(y0 + k * rh + rh)};
        return r;
    };
    auto tg = [&](const RECT& r) {
        return RECT{r.right - Dpx(48), r.top + Dpx(6), r.right, r.top + Dpx(32)};
    };
    auto btn = [&](const RECT& r) {
        return RECT{r.right - Dpx(170), r.top + Dpx(2), r.right, r.top + Dpx(36)};
    };
    L.startRow = row(0);  L.startMinTg = tg(L.startRow);
    L.logRow = row(1);    L.logTg = tg(L.logRow);
    L.stripRow = row(2);  L.stripBtn = btn(L.stripRow);
    L.langRow = row(3);   L.langBtn = btn(L.langRow);
    L.updRow = row(4);    L.updTg = tg(L.updRow);
    L.fsRow = row(5);     L.fsBtn = btn(L.fsRow);
    L.darkRow = row(6);   L.darkBtn = btn(L.darkRow);
    L.accentRow = row(7); L.accentTg = tg(L.accentRow);
    L.openDir = {L.card.left + Dpx(16), top + Dpx(462), L.card.left + Dpx(16) + Dpx(160), top + Dpx(462) + Dpx(34)};
    L.viewLog = {L.card.left + Dpx(16) + Dpx(190), top + Dpx(462), L.card.left + Dpx(16) + Dpx(350), top + Dpx(462) + Dpx(34)};
    L.exitBtn = {L.card.left + Dpx(16), top + Dpx(536),
                 L.card.left + Dpx(16) + Dpx(150), top + Dpx(536) + Dpx(34)};
}

static void PaintSettings(HDC dc) {
    SettingsLayout L;
    LayoutSettings(L);
    DcCard(dc, L.card);
    CardHeader(dc, L.card, 1, NAV_SETTINGS, L"设置");
    PaintHeaderLink(dc, L.importLink, L"导入", g_hoverId == IDC_S_IMPORT, false);
    PaintHeaderLink(dc, L.exportLink, L"导出", g_hoverId == IDC_S_EXPORT, false);
    PaintHeaderLink(dc, L.resetLink, L"恢复默认", g_hoverId == IDC_S_RESET, false);
    int top = L.card.top;
    RECT lt = {L.card.left + Dpx(16), L.closeBtn.top, L.closeBtn.left - Dpx(14), L.closeBtn.bottom};
    DcText(dc, L"关闭窗口（X）时", lt, Dpx(15), C_TEXT);
    DrawButton(dc, L.closeBtn, g_cfg.closeAction == CloseMinimize ? L"最小化到托盘" : L"退出并还原",
               0, g_hoverId == IDC_S_CLOSEACT);
    RECT tip = {L.card.left + Dpx(16), top + Dpx(100), L.card.right - Dpx(16), top + Dpx(142)};
    DcTextMulti(dc, L"「最小化到托盘」仅收起窗口，程序继续在后台驻留；「退出并还原」将退出程序并还原一切被隐藏的内容。",
                tip, Dpx(13), C_TEXT2);
    // 开关 / 三态按钮行
    DcText(dc, L"启动时不弹主窗口（直接驻留托盘）", L.startRow, Dpx(15), C_TEXT);
    DcToggle(dc, L.startMinTg, g_cfg.startMin, g_hoverId == IDC_S_STARTMIN);
    DcText(dc, L"诊断日志（写 exe 同目录 TaskbarManager.log）", L.logRow, Dpx(15), C_TEXT);
    DcToggle(dc, L.logTg, g_cfg.log, g_hoverId == IDC_S_LOG);
    DcText(dc, L"任务栏条带显示", L.stripRow, Dpx(15), C_TEXT);
    DrawButton(dc, L.stripBtn,
               g_cfg.stripMode == 1 ? L"仅隐藏数" : (g_cfg.stripMode == 2 ? L"仅内存" : L"隐藏 + 内存"),
               0, g_hoverId == IDC_S_STRIPMODE);
    DcText(dc, L"界面语言", L.langRow, Dpx(15), C_TEXT);
    DrawButton(dc, L.langBtn, g_cfg.langEn ? L"English" : L"简体中文",
               0, g_hoverId == IDC_S_LANG);
    DcText(dc, L"启动时检查更新", L.updRow, Dpx(15), C_TEXT);
    DcToggle(dc, L.updTg, g_cfg.checkUpdateOnStart, g_hoverId == IDC_S_UPDSTART);
    DcText(dc, L"全屏应用自动隐藏", L.fsRow, Dpx(15), C_TEXT);
    DrawButton(dc, L.fsBtn,
               g_cfg.fullscreenHide == 1 ? L"图标 + 任务栏" : (g_cfg.fullscreenHide == 2 ? L"仅任务栏" : L"关闭"),
               0, g_hoverId == IDC_S_FULLSCREEN);
    DcText(dc, L"深色模式", L.darkRow, Dpx(15), C_TEXT);
    DrawButton(dc, L.darkBtn,
               g_cfg.darkMode == 1 ? L"深色" : (g_cfg.darkMode == 2 ? L"跟随系统" : L"浅色"),
               0, g_hoverId == IDC_S_DARK);
    DcText(dc, L"跟随系统强调色", L.accentRow, Dpx(15), C_TEXT);
    DcToggle(dc, L.accentTg, g_cfg.accentFollow, g_hoverId == IDC_S_ACCENT);
    {
        COLORREF c = g_hoverId == IDC_S_OPENDIR ? RGB(120, 165, 250) : C_BLUE;
        RECT tr = { L.openDir.left, L.openDir.top, L.openDir.right - Dpx(18), L.openDir.bottom };
        DcText(dc, L"打开配置目录", tr, Dpx(13), c, true, DT_LEFT);
        DcArrowRight(dc, L.openDir.right - Dpx(8), (L.openDir.top + L.openDir.bottom) / 2, Dpx(12), c);
        COLORREF c2 = g_hoverId == IDC_S_VIEWLOG ? RGB(120, 165, 250) : C_BLUE;
        RECT tr2 = { L.viewLog.left, L.viewLog.top, L.viewLog.right - Dpx(18), L.viewLog.bottom };
        DcText(dc, L"查看日志", tr2, Dpx(13), c2, true, DT_LEFT);
        DcArrowRight(dc, L.viewLog.right - Dpx(8), (L.viewLog.top + L.viewLog.bottom) / 2, Dpx(12), c2);
    }
    // 退出分区
    RECT line = {L.card.left + Dpx(16), top + Dpx(500), L.card.right - Dpx(16), top + Dpx(501)};
    HBRUSH br = CreateSolidBrush(ThemeFill(C_LINE));
    FillRect(dc, &line, br);
    DeleteObject(br);
    RECT t2 = {L.card.left + Dpx(16), top + Dpx(506), L.card.right - Dpx(16), top + Dpx(532)};
    DcText(dc, L"退出", t2, Dpx(15), C_TEXT, true);
    DrawButton(dc, L.exitBtn, L"退出并还原", 2, g_hoverId == IDC_S_EXIT);
    RECT tip2 = {L.exitBtn.right + Dpx(14), L.exitBtn.top, L.card.right - Dpx(16), L.exitBtn.bottom};
    DcText(dc, L"退出前会先还原桌面图标与任务栏。", tip2, Dpx(13), C_TEXT2);
}

static int HitSettings(POINT pt) {
    SettingsLayout L;
    LayoutSettings(L);
    if (PtInRect(&L.closeBtn, pt)) return IDC_S_CLOSEACT;
    if (PtInRect(&L.exitBtn, pt)) return IDC_S_EXIT;
    if (PtInRect(&L.startRow, pt)) return IDC_S_STARTMIN;
    if (PtInRect(&L.logRow, pt)) return IDC_S_LOG;
    if (PtInRect(&L.stripRow, pt)) return IDC_S_STRIPMODE;
    if (PtInRect(&L.langRow, pt)) return IDC_S_LANG;
    if (PtInRect(&L.updRow, pt)) return IDC_S_UPDSTART;
    if (PtInRect(&L.fsRow, pt)) return IDC_S_FULLSCREEN;
    if (PtInRect(&L.darkRow, pt)) return IDC_S_DARK;
    if (PtInRect(&L.accentRow, pt)) return IDC_S_ACCENT;
    if (PtInRect(&L.resetLink, pt)) return IDC_S_RESET;
    if (PtInRect(&L.exportLink, pt)) return IDC_S_EXPORT;
    if (PtInRect(&L.importLink, pt)) return IDC_S_IMPORT;
    if (PtInRect(&L.openDir, pt)) return IDC_S_OPENDIR;
    if (PtInRect(&L.viewLog, pt)) return IDC_S_VIEWLOG;
    return 0;
}


// ---------- 设置导出 / 导入（只含偏好：[General] + [Hotkey]，不含窗口规则 / 隐藏状态） ----------
static const wchar_t* kPrefGenKeys[] = { L"CloseAction", L"Widget", L"Lang", L"CheckUpdateOnStart",
    L"FullscreenHide", L"DarkMode", L"AccentFollow", L"StartMinimized", L"Log", L"StripMode", L"UpdateUrl" };
static const wchar_t* kPrefHkKeys[] = { L"ToggleMods", L"ToggleVK", L"ShowMods", L"ShowVK" };

static void PrefsExport() {
    wchar_t path[MAX_PATH] = L"TaskbarManager-settings.ini";
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMain;
    ofn.lpstrFilter = IniFileFilter();
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"ini";
    ofn.lpstrTitle = Tr(L"导出设置");
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return;
    std::wstring src = ExeDir() + L"\\" + INI_NAME;
    DeleteFileW(path);
    wchar_t buf[1024];
    for (const wchar_t* k : kPrefGenKeys) {
        buf[0] = 0;
        GetPrivateProfileStringW(L"General", k, L"", buf, 1024, src.c_str());
        if (buf[0]) WritePrivateProfileStringW(L"General", k, buf, path);
    }
    for (const wchar_t* k : kPrefHkKeys) {
        buf[0] = 0;
        GetPrivateProfileStringW(L"Hotkey", k, L"", buf, 1024, src.c_str());
        if (buf[0]) WritePrivateProfileStringW(L"Hotkey", k, buf, path);
    }
    MessageBoxW(g_hMain, Tr(L"设置已导出。"), APP_NAME, MB_OK | MB_ICONINFORMATION);
}

static void PrefsImport() {
    wchar_t path[MAX_PATH] = L"";
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMain;
    ofn.lpstrFilter = IniFileFilter();
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"ini";
    ofn.lpstrTitle = Tr(L"导入设置");
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;
    // 逐键读取（缺失的键保持当前值不变）
    auto getStr = [&](const wchar_t* sec, const wchar_t* key, std::wstring& out) -> bool {
        wchar_t buf[1024] = L"";
        GetPrivateProfileStringW(sec, key, L"\x01", buf, 1024, path);
        if (wcscmp(buf, L"\x01") == 0) return false;
        out = buf;
        return true;
    };
    auto getInt = [&](const wchar_t* sec, const wchar_t* key, int& out) -> bool {
        std::wstring s;
        if (!getStr(sec, key, s) || s.empty()) return false;
        out = _wtoi(s.c_str());
        return true;
    };
    std::wstring s;
    int v;
    if (getInt(L"General", L"CloseAction", v)) g_cfg.closeAction = v ? CloseExit : CloseMinimize;
    if (getInt(L"General", L"Widget", v)) g_cfg.widget = v != 0;
    if (getInt(L"General", L"Lang", v)) g_cfg.langEn = v != 0;
    if (getInt(L"General", L"CheckUpdateOnStart", v)) g_cfg.checkUpdateOnStart = v != 0;
    if (getInt(L"General", L"FullscreenHide", v)) g_cfg.fullscreenHide = (v < 0 || v > 2) ? 0 : v;
    if (getInt(L"General", L"DarkMode", v)) g_cfg.darkMode = (v < 0 || v > 2) ? 0 : v;
    if (getInt(L"General", L"AccentFollow", v)) g_cfg.accentFollow = v != 0;
    if (getInt(L"General", L"StartMinimized", v)) g_cfg.startMin = v != 0;
    if (getInt(L"General", L"Log", v)) g_cfg.log = v != 0;
    if (getInt(L"General", L"StripMode", v)) g_cfg.stripMode = (v < 0 || v > 2) ? 0 : v;
    if (getStr(L"General", L"UpdateUrl", s)) g_cfg.updateUrl = s;
    // 热键：有变化才重新注册（失败时 ReapplyHotkey 自动回滚旧键）
    WORD tm = g_cfg.toggleMods, tv = g_cfg.toggleVK, sm = g_cfg.showMods, sv = g_cfg.showVK;
    if (getInt(L"Hotkey", L"ToggleMods", v)) tm = (WORD)v;
    if (getInt(L"Hotkey", L"ToggleVK", v)) tv = (WORD)v;
    if (getInt(L"Hotkey", L"ShowMods", v)) sm = (WORD)v;
    if (getInt(L"Hotkey", L"ShowVK", v)) sv = (WORD)v;
    if (tm != g_cfg.toggleMods || tv != g_cfg.toggleVK) ReapplyHotkey(g_hMain, HOTKEY_TOGGLE, tm, tv);
    if (sm != g_cfg.showMods || sv != g_cfg.showVK) ReapplyHotkey(g_hMain, HOTKEY_SHOWMAIN, sm, sv);
    g_langEn = g_cfg.langEn;
    ThemeSync();
    ConfigSave();
    RefreshLanguageUi();
    MessageBoxW(g_hMain, Tr(L"设置已导入。"), APP_NAME, MB_OK | MB_ICONINFORMATION);
}

static void ResetSettingsToDefault() {
    g_cfg.closeAction = CloseMinimize;
    g_cfg.startMin = false;
    g_cfg.log = false;
    g_cfg.stripMode = 0;
    g_cfg.langEn = false;
    g_cfg.checkUpdateOnStart = true;
    g_cfg.fullscreenHide = 0;
    g_cfg.darkMode = 0;
    g_cfg.accentFollow = false;
    g_cfg.widget = true;
    g_langEn = false;
    ThemeSync();
    ConfigSave();
    RefreshLanguageUi();
}



void SettingsPaint(HDC dc) { PaintSettings(dc); }
int  SettingsHit(POINT pt) { return HitSettings(pt); }

bool SettingsFocusRect(int id, RECT& r) {
    SettingsLayout L;
    LayoutSettings(L);
    if (id == IDC_S_CLOSEACT) { r = L.closeBtn; return true; }
    if (id == IDC_S_EXIT) { r = L.exitBtn; return true; }
    if (id == IDC_S_STARTMIN) { r = L.startMinTg; return true; }
    if (id == IDC_S_LOG) { r = L.logTg; return true; }
    if (id == IDC_S_STRIPMODE) { r = L.stripBtn; return true; }
    if (id == IDC_S_LANG) { r = L.langBtn; return true; }
    if (id == IDC_S_UPDSTART) { r = L.updTg; return true; }
    if (id == IDC_S_FULLSCREEN) { r = L.fsBtn; return true; }
    if (id == IDC_S_DARK) { r = L.darkBtn; return true; }
    if (id == IDC_S_ACCENT) { r = L.accentTg; return true; }
    if (id == IDC_S_RESET) { r = L.resetLink; return true; }
    if (id == IDC_S_EXPORT) { r = L.exportLink; return true; }
    if (id == IDC_S_IMPORT) { r = L.importLink; return true; }
    if (id == IDC_S_OPENDIR) { r = L.openDir; return true; }
    if (id == IDC_S_VIEWLOG) { r = L.viewLog; return true; }
    return false;
}

bool SettingsClick(int id) {
    switch (id) {
    case IDC_S_CLOSEACT:
        g_cfg.closeAction = (g_cfg.closeAction == CloseMinimize) ? CloseExit : CloseMinimize;
        ConfigSave();
        MainWindowRepaint();
        return true;
    case IDC_S_EXIT:
        ExitAndRestore();
        return true;
    case IDC_S_STARTMIN:
        g_cfg.startMin = !g_cfg.startMin;
        ConfigSave();
        MainWindowRepaint();
        return true;
    case IDC_S_LOG:
        g_cfg.log = !g_cfg.log;
        ConfigSave();
        AppendLog(L"diagnostic log %s", g_cfg.log ? L"on" : L"off");
        MainWindowRepaint();
        return true;
    case IDC_S_STRIPMODE:
        g_cfg.stripMode = (g_cfg.stripMode + 1) % 3;
        ConfigSave();
        WidgetSyncState();
        MainWindowRepaint();
        return true;
    case IDC_S_LANG:
        g_cfg.langEn = !g_cfg.langEn;
        g_langEn = g_cfg.langEn;
        ConfigSave();
        RefreshLanguageUi();
        return true;
    case IDC_S_UPDSTART:
        g_cfg.checkUpdateOnStart = !g_cfg.checkUpdateOnStart;
        ConfigSave();
        MainWindowRepaint();
        return true;
    case IDC_S_FULLSCREEN:                     // 三态：关 → 图标+任务栏 → 仅任务栏
        g_cfg.fullscreenHide = (g_cfg.fullscreenHide + 1) % 3;
        ConfigSave();
        MainWindowRepaint();
        return true;
    case IDC_S_DARK:                           // 三态：浅色 → 深色 → 跟随系统
        g_cfg.darkMode = (g_cfg.darkMode + 1) % 3;
        ThemeSync();
        ConfigSave();
        WidgetSyncState();
        MainWindowRepaint();
        return true;
    case IDC_S_ACCENT:
        g_cfg.accentFollow = !g_cfg.accentFollow;
        ThemeSync();
        ConfigSave();
        WidgetSyncState();
        MainWindowRepaint();
        return true;
    case IDC_S_EXPORT:
        PrefsExport();
        return true;
    case IDC_S_IMPORT:
        PrefsImport();
        return true;
    case IDC_S_RESET:
        if (MessageBoxW(g_hMain,
                Tr(L"恢复默认设置？将重置设置页各项偏好（热键、窗口规则与隐藏状态不受影响）。"),
                APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES)
            ResetSettingsToDefault();
        return true;
    case IDC_S_OPENDIR:
        OpenConfigDir();
        return true;
    case IDC_S_VIEWLOG:
        if (GetFileAttributesW((ExeDir() + L"/TaskbarManager.log").c_str()) == INVALID_FILE_ATTRIBUTES)
            OpenLogFile();                     // 日志尚未生成：沿用原提示
        else
            LogViewOpen();                     // 应用内只读查看 + 清空
        return true;
    }
    return false;
}
