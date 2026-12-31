// ini 配置：exe 同目录 TaskbarManager.ini，绿色便携。
// 只保存偏好，不保存隐藏状态（DESIGN.md §2）。
#include "app.h"
#include <stdio.h>

static std::wstring g_iniPath;

static const std::wstring& IniPath() {
    if (g_iniPath.empty()) g_iniPath = ExeDir() + L"\\" + INI_NAME;
    return g_iniPath;
}

static int GetIniInt(const wchar_t* section, const wchar_t* key, int def) {
    return GetPrivateProfileIntW(section, key, def, IniPath().c_str());
}

static void PutIniInt(const wchar_t* section, const wchar_t* key, int v) {
    wchar_t buf[16];
    swprintf_s(buf, L"%d", v);
    WritePrivateProfileStringW(section, key, buf, IniPath().c_str());
}

bool ConfigLoad() {
    g_cfg.closeAction = GetIniInt(L"General", L"CloseAction", CloseMinimize) ? CloseExit : CloseMinimize;
    g_cfg.widget = GetIniInt(L"General", L"Widget", 1) != 0;
    {
        // 界面语言：ini 未写 Lang（首次运行）→ 跟随系统 UI 语言（中文系统=中文，其余=English）
        wchar_t lbuf[8] = L"";
        GetPrivateProfileStringW(L"General", L"Lang", L"\x01", lbuf, 8, IniPath().c_str());
        if (wcscmp(lbuf, L"\x01") == 0) {
            LANGID lid = GetUserDefaultUILanguage();
            g_cfg.langEn = PRIMARYLANGID(lid) != LANG_CHINESE;
        } else {
            g_cfg.langEn = GetIniInt(L"General", L"Lang", 0) != 0;
        }
    }
    g_langEn = g_cfg.langEn;
    g_cfg.checkUpdateOnStart = GetIniInt(L"General", L"CheckUpdateOnStart", 1) != 0;
    g_cfg.fullscreenHide = GetIniInt(L"General", L"FullscreenHide", 0);
    if (g_cfg.fullscreenHide < 0 || g_cfg.fullscreenHide > 2) g_cfg.fullscreenHide = 0;
    g_cfg.darkMode = GetIniInt(L"General", L"DarkMode", 0);
    if (g_cfg.darkMode < 0 || g_cfg.darkMode > 2) g_cfg.darkMode = 0;
    g_cfg.accentFollow = GetIniInt(L"General", L"AccentFollow", 0) != 0;
    g_cfg.startMin = GetIniInt(L"General", L"StartMinimized", 0) != 0;
    g_cfg.log = GetIniInt(L"General", L"Log", 0) != 0;
    g_cfg.stripMode = GetIniInt(L"General", L"StripMode", 0);
    if (g_cfg.stripMode < 0 || g_cfg.stripMode > 2) g_cfg.stripMode = 0;
    {
        wchar_t buf[512] = L"";
        GetPrivateProfileStringW(L"General", L"UpdateUrl", L"", buf, 512, IniPath().c_str());
        g_cfg.updateUrl = buf;
    }
    int m = GetIniInt(L"Hotkey", L"ToggleMods", MOD_CONTROL | MOD_ALT);
    g_cfg.toggleMods = (WORD)(m ? m : (MOD_CONTROL | MOD_ALT));
    g_cfg.toggleVK   = (WORD)GetIniInt(L"Hotkey", L"ToggleVK", 'H');
    m = GetIniInt(L"Hotkey", L"ShowMods", MOD_CONTROL | MOD_ALT);
    g_cfg.showMods = (WORD)(m ? m : (MOD_CONTROL | MOD_ALT));
    g_cfg.showVK   = (WORD)GetIniInt(L"Hotkey", L"ShowVK", 'S');
    return true;
}

void ConfigSave() {
    PutIniInt(L"General", L"CloseAction", g_cfg.closeAction);
    PutIniInt(L"General", L"Widget", g_cfg.widget ? 1 : 0);
    PutIniInt(L"General", L"Lang", g_cfg.langEn ? 1 : 0);
    PutIniInt(L"General", L"CheckUpdateOnStart", g_cfg.checkUpdateOnStart ? 1 : 0);
    PutIniInt(L"General", L"FullscreenHide", g_cfg.fullscreenHide);
    PutIniInt(L"General", L"DarkMode", g_cfg.darkMode);
    PutIniInt(L"General", L"AccentFollow", g_cfg.accentFollow ? 1 : 0);
    PutIniInt(L"General", L"StartMinimized", g_cfg.startMin ? 1 : 0);
    PutIniInt(L"General", L"Log", g_cfg.log ? 1 : 0);
    PutIniInt(L"General", L"StripMode", g_cfg.stripMode);
    PutIniInt(L"Hotkey", L"ToggleMods", g_cfg.toggleMods);
    PutIniInt(L"Hotkey", L"ToggleVK", g_cfg.toggleVK);
    PutIniInt(L"Hotkey", L"ShowMods", g_cfg.showMods);
    PutIniInt(L"Hotkey", L"ShowVK", g_cfg.showVK);
}
