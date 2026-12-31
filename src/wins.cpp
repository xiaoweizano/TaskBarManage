// 窗口隐藏规则（M2）：按 exe 进程名匹配外部窗口，加 WS_EX_TOOLWINDOW
// 从任务栏按钮与 Alt+Tab 移除，窗口本体保留（进程不受影响）。
// 可选标题过滤：仅隐藏标题包含指定文字（不区分大小写）的窗口。
// 规则持久化在 ini [WinRule]（开启的 exe）与 [WinTitle]（标题过滤，独立于开关）；
// 因规则同时是崩溃残留的恢复线索（卡死窗口 = 名单内 exe 的窗口被加了
// WS_EX_TOOLWINDOW），启动时先按名单还原再重新应用 —— 满足还原不变式（ADR 0002）。
#include "app.h"
#include <commdlg.h> // GetOpenFileNameW / GetSaveFileNameW（导出导入）
#include <shellapi.h> // SHGetFileInfoW（规则行程序图标）
#include <shlwapi.h> // StrStrIW
#include <algorithm>
#include <cwctype>
#include <map>
#include <string>
#include <vector>

#define RULE_MAX 64

struct WinItem {
    std::wstring name;       // exe base 名（小写）
    bool ruleOn;             // 规则开启中
    std::wstring title;      // 标题过滤（空 = 匹配全部窗口）
};
static std::vector<WinItem> g_items;
static std::map<std::wstring, bool> g_winRules;            // 开启中的 exe → true
static std::map<std::wstring, std::wstring> g_titles;     // exe → 标题过滤（持久化，独立于开关）
static std::map<std::wstring, std::vector<HWND>> g_ruleWins; // 我们加过工具窗的窗口

// ---------- ini（[WinRule] 开启的规则；[WinTitle] 标题过滤） ----------
static std::wstring IniPath() { return ExeDir() + L"\\" + INI_NAME; }

static void ConfigRuleWrite(const std::wstring& exeBase, bool on) {
    WritePrivateProfileStringW(L"WinRule", exeBase.c_str(), on ? L"1" : NULL, IniPath().c_str());
}

static void ConfigTitleWrite(const std::wstring& exeBase, const std::wstring& title) {
    WritePrivateProfileStringW(L"WinTitle", exeBase.c_str(),
                               title.empty() ? NULL : title.c_str(), IniPath().c_str());
}

static std::vector<std::wstring> ConfigRuleLoadAll() {
    std::vector<std::wstring> out;
    wchar_t keys[4096] = L"";
    GetPrivateProfileStringW(L"WinRule", NULL, L"", keys, 4096, IniPath().c_str());
    for (wchar_t* k = keys; *k; k += wcslen(k) + 1) out.push_back(k);
    return out;
}

static std::map<std::wstring, std::wstring> ConfigTitleLoadAll() {
    std::map<std::wstring, std::wstring> out;
    wchar_t keys[4096] = L"";
    GetPrivateProfileStringW(L"WinTitle", NULL, L"", keys, 4096, IniPath().c_str());
    for (wchar_t* k = keys; *k; k += wcslen(k) + 1) {
        wchar_t val[256] = L"";
        GetPrivateProfileStringW(L"WinTitle", k, L"", val, 256, IniPath().c_str());
        if (val[0]) out[k] = val;
    }
    return out;
}

static std::wstring TitleOf(const std::wstring& exeBase) {
    auto it = g_titles.find(exeBase);
    return it == g_titles.end() ? L"" : it->second;
}

// ---------- 工具 ----------
static std::wstring ExeBaseLower(std::wstring s) {
    size_t pos = s.find_last_of(L"\\/");
    if (pos != std::wstring::npos) s = s.substr(pos + 1);
    size_t dot = s.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) s = s.substr(0, dot);
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

static std::wstring WindowExeBase(HWND h) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!pid) return L"";
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return L"";
    wchar_t path[MAX_PATH] = L"";
    DWORD size = MAX_PATH;
    BOOL has = QueryFullProcessImageNameW(p, 0, path, &size);
    CloseHandle(p);
    return has ? ExeBaseLower(path) : L"";
}

// 标题过滤：空 = 全部匹配；不含 * 时按子串匹配（不区分大小写），含 * 时按通配
// （* 匹配任意长度字符；整体仍等价于「包含一段符合该模式的文字」）。
static bool WildMatchNoCase(const wchar_t* s, const wchar_t* p) {
    const wchar_t* star = NULL;
    const wchar_t* ss = NULL;
    while (*s) {
        if (*p == L'*') { star = p++; ss = s; }
        else if (*p && towlower(*p) == towlower(*s)) { p++; s++; }
        else if (star) { p = star + 1; s = ++ss; }
        else return false;
    }
    while (*p == L'*') p++;
    return *p == 0;
}
static bool TitleMatches(HWND h, const std::wstring& filter) {
    if (filter.empty()) return true;
    wchar_t buf[256] = L"";
    GetWindowTextW(h, buf, 256);
    if (filter.find(L'*') == std::wstring::npos) return StrStrIW(buf, filter.c_str()) != NULL;
    std::wstring pat = L"*" + filter + L"*";
    return WildMatchNoCase(buf, pat.c_str());
}

// 给可见窗口加/去 WS_EX_TOOLWINDOW。
// 任务栏按钮与 Alt+Tab 项在窗口重新显示时重建，需闪隐一次才生效；
// SW_SHOWNA 避免抢焦点，最小化窗口保持最小化状态。
static void SetToolWindow(HWND h, bool tool) {
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    LONG_PTR nx = tool ? (ex | WS_EX_TOOLWINDOW) : (ex & ~WS_EX_TOOLWINDOW);
    if (nx == ex) return;
    SetWindowLongPtrW(h, GWL_EXSTYLE, nx);
    ShowWindow(h, SW_HIDE);
    ShowWindow(h, SW_SHOWNA);
}

// 规则键匹配窗口 exe：精确相等，或尾部 * 前缀通配（league* 匹配 LeagueClient / LeagueClientUx）
static bool ExeMatches(const std::wstring& ruleKey, const std::wstring& exeBase) {
    if (ruleKey.empty()) return false;
    if (ruleKey.back() == L'*') {
        std::wstring prefix = ruleKey.substr(0, ruleKey.size() - 1);
        return exeBase.size() >= prefix.size() && exeBase.compare(0, prefix.size(), prefix) == 0;
    }
    return exeBase == ruleKey;
}

// 枚举匹配规则键（精确或前缀通配）的顶层窗口。
// wantTool=false 取普通可见窗口（应用规则用）；
// wantTool=true 取工具窗（还原用：我们改过的窗口此刻就是工具窗。
// 同模式内本来合法的工具窗会被一并还原，后果仅是它回到 Alt+Tab 列表，可接受）。
struct WndEnumCtx {
    std::wstring ruleKey;
    bool wantTool;
    std::vector<HWND> wins;
};
static BOOL CALLBACK RuleWndEnumProc(HWND h, LPARAM lp) {
    WndEnumCtx* ctx = (WndEnumCtx*)lp;
    wchar_t cls[64] = L"";
    GetClassNameW(h, cls, 64);
    if (!wcscmp(cls, L"TaskbarManager_MainWnd")) return TRUE; // 自己除外
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (((ex & WS_EX_TOOLWINDOW) != 0) != ctx->wantTool) return TRUE;
    if (GetWindow(h, GW_OWNER)) return TRUE;
    if (!IsWindowVisible(h)) return TRUE;
    if (!ExeMatches(ctx->ruleKey, WindowExeBase(h))) return TRUE;
    ctx->wins.push_back(h);
    return TRUE;
}

static std::vector<HWND> RuleWindows(const std::wstring& ruleKey, bool wantTool) {
    WndEnumCtx ctx = { ruleKey, wantTool, {} };
    EnumWindows(RuleWndEnumProc, (LPARAM)&ctx);
    return ctx.wins;
}

// 重应用全部开启中的规则（某条关闭后调用：被它还原、但仍被更宽规则覆盖的窗口需要重新标记）
static void ApplyAllRules();

// 仅还原一条规则（不重应用其他规则；WinsRestoreAll 批量还原时用）
static void ApplyRuleOff(const std::wstring& ruleKey) {
    auto it = g_ruleWins.find(ruleKey);
    if (it != g_ruleWins.end()) {
        for (HWND h : it->second)
            if (IsWindow(h)) SetToolWindow(h, false);
        g_ruleWins.erase(it);
    }
    for (HWND h : RuleWindows(ruleKey, true))
        SetToolWindow(h, false);
}

// 将规则应用到其匹配的全部窗口（幂等，可反复调用以跟随标题过滤变化）。
// on=false 时还原：先还本规则内存名单，再按模式兜底枚举（崩溃残留场景名单为空），
// 最后重应用其余规则（被本规则还原、但仍被更宽规则覆盖的窗口需要重新标记）。
static void ApplyRuleExe(const std::wstring& ruleKey, bool on) {
    auto& marked = g_ruleWins[ruleKey];
    if (!on) {
        ApplyRuleOff(ruleKey);
        ApplyAllRules();
        return;
    }
    std::wstring filter = TitleOf(ruleKey);
    // 1. 名单内已不再匹配（窗口关闭 / 标题过滤或模式收窄）的窗口：还原并移出名单
    for (size_t i = 0; i < marked.size();) {
        HWND h = marked[i];
        if (!IsWindow(h)) { marked.erase(marked.begin() + i); continue; }
        if (!ExeMatches(ruleKey, WindowExeBase(h)) || !TitleMatches(h, filter)) {
            SetToolWindow(h, false);
            marked.erase(marked.begin() + i);
            continue;
        }
        i++;
    }
    // 2. 新匹配且未在名单内的窗口：应用规则
    for (HWND h : RuleWindows(ruleKey, false)) {
        if (!TitleMatches(h, filter)) continue;
        SetToolWindow(h, true);
        if (std::find(marked.begin(), marked.end(), h) == marked.end())
            marked.push_back(h);
    }
}

static void ApplyAllRules() {
    for (auto& kv : g_winRules)
        if (kv.second) ApplyRuleExe(kv.first, true);
}

void WinsRestoreAll() {
    std::vector<std::wstring> exes;
    for (auto& kv : g_winRules) exes.push_back(kv.first);
    for (auto& e : ConfigRuleLoadAll())
        if (std::find(exes.begin(), exes.end(), e) == exes.end()) exes.push_back(e);
    for (auto& e : exes) ApplyRuleOff(e);
}

// ---------- 新窗口自动应用（WinEventHook，OUTOFCONTEXT 走主消息循环） ----------
static HWINEVENTHOOK g_winHook = NULL;

static void CALLBACK WinEventProc(HWINEVENTHOOK, DWORD event, HWND h, LONG idObject,
                                  LONG idChild, DWORD, DWORD) {
    if (event != EVENT_OBJECT_SHOW || idObject != OBJID_WINDOW || idChild != 0) return;
    if (g_winRules.empty() || !h) return;
    if (GetAncestor(h, GA_ROOT) != h) return;      // 只看顶层
    if (!IsWindowVisible(h)) return;
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return;             // 已是工具窗（含我们改过的，幂等出口）
    if (GetWindow(h, GW_OWNER)) return;
    std::wstring exe = WindowExeBase(h);
    if (exe.empty()) return;
    for (auto& kv : g_winRules) {
        if (!kv.second) continue;
        if (!ExeMatches(kv.first, exe)) continue;
        if (!TitleMatches(h, TitleOf(kv.first))) continue;
        SetToolWindow(h, true);
        auto& v = g_ruleWins[kv.first];
        if (std::find(v.begin(), v.end(), h) == v.end()) v.push_back(h);
        return;                                    // 首条匹配的规则负责该窗口
    }
}

void InstallWinEventHook(HWND hwnd) {
    (void)hwnd;
    g_winHook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, NULL,
                                WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
}

void RemoveWinEventHook() {
    if (g_winHook) { UnhookWinEvent(g_winHook); g_winHook = NULL; }
}

// ---------- 页面列表 ----------
static int RuleCount(const std::wstring& exeBase) {
    auto rit = g_ruleWins.find(exeBase);
    int n = 0;
    if (rit != g_ruleWins.end())
        for (HWND h : rit->second)
            if (IsWindow(h)) n++;
    return n;
}

// 该 exe 是否已被任一开启中的规则覆盖（精确或通配）——候选列表据此去重
static bool RuleCovers(const std::wstring& exeBase) {
    for (auto& kv : g_winRules)
        if (kv.second && ExeMatches(kv.first, exeBase)) return true;
    return false;
}

bool WinsRefreshList() {
    g_items.clear();
    // 已有规则（含程序已退出的规则，保持开关可见；通配规则按键名原样显示）
    for (auto& kv : g_winRules)
        g_items.push_back({ kv.first, true, TitleOf(kv.first) });
    // 运行中的可见程序（去重；UWP 宿主不展示 —— 规则名对用户无意义）
    HWND w = NULL;
    while ((w = FindWindowExW(NULL, w, NULL, NULL)) != NULL) {
        if (!IsWindowVisible(w)) continue;
        if (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) continue;
        if (GetWindow(w, GW_OWNER)) continue;
        std::wstring exe = WindowExeBase(w);
        if (exe.empty() || exe == L"explorer" || exe == L"applicationframehost") continue;
        if (RuleCovers(exe)) continue;
        bool seen = false;
        for (auto& it : g_items)
            if (it.name == exe) { seen = true; break; }
        if (!seen && (int)g_items.size() < RULE_MAX)
            g_items.push_back({ exe, false, TitleOf(exe) });
    }
    // 清理名单内已关闭的窗口
    for (auto& kv : g_ruleWins) {
        auto& v = kv.second;
        v.erase(std::remove_if(v.begin(), v.end(), [](HWND h) { return !IsWindow(h); }), v.end());
    }
    std::sort(g_items.begin(), g_items.end(),
              [](const WinItem& a, const WinItem& b) { return a.name < b.name; });
    return true;
}

int WinsCount() { return (int)g_items.size(); }
const std::wstring& WinName(int i) { return g_items[i].name; }
const std::wstring& WinTitle(int i) { return g_items[i].title; }
bool WinRuleOn(int i) { return g_items[i].ruleOn; }
int WinHiddenCount(int i) { return RuleCount(g_items[i].name); }

// 规则行的程序图标：优先取匹配窗口进程的 exe 图标，取不到用通用 exe 图标。
// 按规则键缓存（进程退出才释放，数量级几十个可接受）。
static std::map<std::wstring, HICON> g_icons;
HICON WinIcon(int i) {
    if (i < 0 || i >= (int)g_items.size()) return NULL;
    const std::wstring& key = g_items[i].name;
    auto it = g_icons.find(key);
    if (it != g_icons.end()) return it->second;
    wchar_t path[MAX_PATH] = L"";
    for (int pass = 0; pass < 2 && !path[0]; pass++) {
        for (HWND w : RuleWindows(key, pass == 1)) {
            DWORD pid = 0;
            GetWindowThreadProcessId(w, &pid);
            HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            DWORD sz = MAX_PATH;
            if (p) { QueryFullProcessImageNameW(p, 0, path, &sz); CloseHandle(p); }
            if (path[0]) break;
        }
    }
    SHFILEINFOW sfi = {};
    if (path[0])
        SHGetFileInfoW(path, 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON);
    else // 手动添加且程序未运行：通用 exe 图标
        SHGetFileInfoW(L".exe", FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi),
                       SHGFI_ICON | SHGFI_USEFILEATTRIBUTES | SHGFI_LARGEICON);
    g_icons[key] = sfi.hIcon;
    return sfi.hIcon;
}

int WinsHiddenTotal() {
    int total = 0;
    for (auto& kv : g_ruleWins) {
        if (!g_winRules.count(kv.first)) continue;
        for (HWND h : kv.second)
            if (IsWindow(h)) total++;
    }
    return total;
}

bool WinToggleRule(int i) {
    if (i < 0 || i >= (int)g_items.size()) return false;
    WinItem& it = g_items[i];
    it.ruleOn = !it.ruleOn;
    if (it.ruleOn) {
        g_winRules[it.name] = true;
        ConfigRuleWrite(it.name, true);
        ApplyRuleExe(it.name, true);
    } else {
        g_winRules.erase(it.name);
        ConfigRuleWrite(it.name, false);
        ApplyRuleExe(it.name, false);
    }
    return true;
}

// 彻底移除一条规则：还原该程序窗口、清掉规则与标题过滤（内存 + ini），从列表删除
bool WinRemoveRule(int i) {
    if (i < 0 || i >= (int)g_items.size()) return false;
    std::wstring name = g_items[i].name;
    if (g_winRules.count(name)) {
        ApplyRuleExe(name, false);
        g_winRules.erase(name);
    }
    ConfigRuleWrite(name, false);
    ConfigTitleWrite(name, L"");
    g_titles.erase(name);
    g_items.erase(g_items.begin() + i);
    return true;
}

// 设置/清空某规则的标题过滤；规则开启中则立即重新评估（不再匹配的窗口恢复）
bool WinSetTitleFilter(int i, const std::wstring& title) {
    if (i < 0 || i >= (int)g_items.size()) return false;
    WinItem& it = g_items[i];
    if (it.title == title) return true;
    it.title = title;
    if (title.empty()) g_titles.erase(it.name);
    else g_titles[it.name] = title;
    ConfigTitleWrite(it.name, title);
    if (it.ruleOn) ApplyRuleExe(it.name, true);
    return true;
}

// 以编程方式启用一条规则（--rule <exe> 启动参数 / 测试用）
void WinsEnableRule(const std::wstring& exeBase) {
    g_winRules[exeBase] = true;
    ConfigRuleWrite(exeBase, true);
    ApplyRuleExe(exeBase, true);
}

// 手动添加规则（无需程序在运行）。支持尾部 * 前缀通配（league* 匹配
// LeagueClient / LeagueClientUx）。输入归一化：取路径末段、去 .exe、转小写。
// 返回 false 表示输入无效（空 / 裸 *）。
bool WinsAddRule(const std::wstring& raw) {
    std::wstring key = raw;
    // trim
    size_t b = key.find_first_not_of(L" \t");
    if (b == std::wstring::npos) return false;
    key = key.substr(b, key.find_last_not_of(L" \t") - b + 1);
    // 路径末段
    size_t pos = key.find_last_of(L"\\/");
    if (pos != std::wstring::npos) key = key.substr(pos + 1);
    // 小写
    for (auto& c : key) c = (wchar_t)towlower(c);
    // 去 .exe 扩展名（通配符位置不受影响：league*.exe → league*）
    if (key.size() > 4 && key.compare(key.size() - 4, 4, L".exe") == 0)
        key = key.substr(0, key.size() - 4);
    // 再 trim 一次
    b = key.find_first_not_of(L" \t");
    if (b == std::wstring::npos) return false;
    key = key.substr(b, key.find_last_not_of(L" \t") - b + 1);
    if (key.empty() || key == L"*") return false; // 裸 * 会隐藏全部程序，拒绝
    WinsEnableRule(key);
    return true;
}

// ---------- 规则导出 / 导入（跨机器迁移：导出为 ini 文件，导入同 exe 覆盖） ----------
const wchar_t* IniFileFilter() {
    return g_cfg.langEn ? L"Rule files (*.ini)\0*.ini\0All files (*.*)\0*.*\0"
                        : L"规则文件 (*.ini)\0*.ini\0所有文件 (*.*)\0*.*\0";
}
bool WinsExportRules() {
    wchar_t path[MAX_PATH] = L"TaskbarManager-rules.ini";
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMain;
    ofn.lpstrFilter = IniFileFilter();
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"ini";
    ofn.lpstrTitle = Tr(L"导出窗口隐藏规则");
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return false;
    DeleteFileW(path); // 清空旧文件，避免残留过时条目
    int n = 0;
    for (auto& kv : g_winRules) {
        if (!kv.second) continue;
        WritePrivateProfileStringW(L"WinRule", kv.first.c_str(), L"1", path);
        std::wstring t = TitleOf(kv.first);
        if (!t.empty()) WritePrivateProfileStringW(L"WinTitle", kv.first.c_str(), t.c_str(), path);
        n++;
    }
    if (n == 0) { // 导出空规则集也生成文件
        FILE* f = _wfopen(path, L"w");
        if (f) fclose(f);
    }
    wchar_t msg[600];
    swprintf_s(msg, Tr(L"已导出 %d 条规则到：\r\n%ls"), n, path);
    MessageBoxW(g_hMain, msg, APP_NAME, MB_OK | MB_ICONINFORMATION);
    return true;
}

bool WinsImportRules() {
    wchar_t path[MAX_PATH] = L"";
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMain;
    ofn.lpstrFilter = IniFileFilter();
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"ini";
    ofn.lpstrTitle = Tr(L"导入窗口隐藏规则");
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return false;

    wchar_t keys[8192] = L"";
    std::map<std::wstring, std::wstring> titles;
    GetPrivateProfileStringW(L"WinTitle", NULL, L"", keys, 8192, path);
    for (wchar_t* k = keys; *k; k += wcslen(k) + 1) {
        wchar_t val[256] = L"";
        GetPrivateProfileStringW(L"WinTitle", k, L"", val, 256, path);
        if (val[0]) titles[ExeBaseLower(k)] = val;
    }
    std::vector<std::wstring> exes;
    GetPrivateProfileStringW(L"WinRule", NULL, L"", keys, 8192, path);
    for (wchar_t* k = keys; *k; k += wcslen(k) + 1) exes.push_back(ExeBaseLower(k));

    // 同名规则会被覆盖（含标题过滤）：先确认
    int existing = 0;
    for (auto& e : exes) {
        if (e.empty()) continue;
        for (auto& it : g_items)
            if (it.name == e) { existing++; break; }
    }
    if (existing > 0) {
        wchar_t q[256];
        swprintf_s(q, Tr(L"导入将覆盖 %d 条已有同名规则（含标题过滤），继续吗？"), existing);
        if (MessageBoxW(g_hMain, q, APP_NAME, MB_YESNO | MB_ICONQUESTION) != IDYES) return false;
    }

    int n = 0;
    for (auto& e : exes) {
        if (e.empty()) continue;
        // 同一 exe 覆盖：导入的规则（含标题过滤，无则清空）替换现有
        g_winRules[e] = true;
        ConfigRuleWrite(e, true);
        auto ti = titles.find(e);
        if (ti != titles.end()) { g_titles[e] = ti->second; ConfigTitleWrite(e, ti->second); }
        else                    { g_titles.erase(e);        ConfigTitleWrite(e, L""); }
        ApplyRuleExe(e, true);
        n++;
    }
    if (n == 0) {
        MessageBoxW(g_hMain, Tr(L"文件中没有可导入的规则（缺少 [WinRule] 节或为空）。"),
                    APP_NAME, MB_OK | MB_ICONWARNING);
        return false;
    }
    wchar_t msg[200];
    swprintf_s(msg, Tr(L"已导入 %d 条规则。"), n);
    MessageBoxW(g_hMain, msg, APP_NAME, MB_OK | MB_ICONINFORMATION);
    return true;
}

// ---------- 启动：还原崩溃残留 → 加载规则 → 重新应用 ----------
void WinsStartup() {
    WinsRestoreAll(); // 名单内 exe 若有崩溃残留的工具窗先还原
    g_titles = ConfigTitleLoadAll();
    for (auto& exe : ConfigRuleLoadAll()) {
        g_winRules[exe] = true;
        ApplyRuleExe(exe, true);
    }
}

// ---------- 平台 ----------
bool IsWin11() {
    // RtlGetVersion 动态加载；build >= 22000 为 Windows 11
    typedef LONG (WINAPI *RtlGV)(LPOSVERSIONINFOW);
    static RtlGV fn = (RtlGV)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (!fn) return false;
    OSVERSIONINFOW vi = { sizeof(vi) };
    if (fn(&vi) != 0) return false;
    return vi.dwBuildNumber >= 22000;
}
