// 桌面图标级隐藏：按图标名隐藏/显示单个图标（位置移出屏幕法）。
// 作用对象是 explorer 的桌面 SysListView32，跨进程经 RemoteBuffer 读写。
// 隐藏状态遵循还原不变式（ADR 0002）：
//   - 内存名单 g_hidden：正常退出/关机时按它恢复；
//   - ini [IconHide]：隐藏动作即时写入，崩溃/强杀残留由下次启动读取恢复后清空。
#include "app.h"
#include <commctrl.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <cwctype>
#include <map>
#include <vector>

struct IconItem {
    std::wstring name;
    bool hidden;
};
static std::vector<IconItem> g_items;                    // 最近一次枚举（UI 显示用）
static std::map<std::wstring, POINT> g_hidden;           // 当前隐藏中：名称 → 隐藏前位置

#define ICON_MAX 256

static int IconIndexByName(HWND lv, const std::wstring& name);
static bool IconSetPos(HWND lv, int index, POINT pt);
static void GlyphLoad();
static std::wstring ResolveAppExeBase(const std::wstring& displayName);
static void AppSetWindowsVisible(const std::wstring& exeBase, bool show);
static void ConfigAppWrite(const std::wstring& exeBase, bool hidden);
static void ConfigAppClear();
static void ConfigAppLoadAll(std::vector<std::wstring>& out);
static void AppsRestoreList(const std::vector<std::wstring>& apps);

// 测试入口（--app-test 使用）：直接驱动窗口级隐藏
void AppSetVisibleForTest(const wchar_t* exeBase, bool show) {
    AppSetWindowsVisible(exeBase, show);
}
extern std::map<std::wstring, bool> g_appHidden;
extern std::vector<HWND> g_appHidWindows;

// ---------- 跨进程远程内存 ----------
struct RemoteMem {
    HANDLE proc = NULL;
    void*  mem = NULL;
};

static bool RemoteOpen(HWND lv, RemoteMem& r, SIZE_T size) {
    DWORD pid = 0;
    GetWindowThreadProcessId(lv, &pid);
    if (!pid) return false;
    r.proc = OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE |
                         PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!r.proc) return false;
    r.mem = VirtualAllocEx(r.proc, NULL, size, MEM_COMMIT, PAGE_READWRITE);
    if (!r.mem) { CloseHandle(r.proc); r.proc = NULL; return false; }
    return true;
}

static void RemoteClose(RemoteMem& r) {
    if (r.mem) VirtualFreeEx(r.proc, r.mem, 0, MEM_RELEASE);
    if (r.proc) CloseHandle(r.proc);
    r.proc = NULL;
    r.mem = NULL;
}

// ---------- ini 持久化（恢复数据，非偏好） ----------
static void ConfigIconWrite(const std::wstring& name, const POINT* pt) {
    std::wstring path = ExeDir() + L"\\" + INI_NAME;
    if (pt) {
        wchar_t val[64];
        swprintf_s(val, L"%ld,%ld", (long)pt->x, (long)pt->y);
        WritePrivateProfileStringW(L"IconHide", name.c_str(), val, path.c_str());
    } else {
        WritePrivateProfileStringW(L"IconHide", name.c_str(), NULL, path.c_str());
    }
}

static void ConfigIconClear() {
    std::wstring path = ExeDir() + L"\\" + INI_NAME;
    WritePrivateProfileStringW(L"IconHide", NULL, NULL, path.c_str());
}

// ---------- 枚举 ----------
bool IconsRefreshList() {
    g_items.clear();
    HWND lv = FindDesktopIconList();
    if (!lv) return false;
    int n = (int)SendMessageW(lv, LVM_GETITEMCOUNT, 0, 0);
    if (n <= 0) return true;
    if (n > ICON_MAX) n = ICON_MAX;
    RemoteMem r;
    if (!RemoteOpen(lv, r, sizeof(LVITEMW) + 260 * sizeof(wchar_t))) return false;
    BYTE* base = (BYTE*)r.mem;
    LVITEMW lvi = {};
    lvi.mask = LVIF_TEXT;
    lvi.cchTextMax = 260;
    lvi.pszText = (LPWSTR)(base + sizeof(LVITEMW));
    for (int i = 0; i < n; i++) {
        lvi.iItem = i;
        WriteProcessMemory(r.proc, r.mem, &lvi, sizeof(lvi), NULL);
        SendMessageW(lv, LVM_GETITEMTEXTW, (WPARAM)i, (LPARAM)r.mem);
        wchar_t buf[261] = L"";
        ReadProcessMemory(r.proc, base + sizeof(LVITEMW), buf, 260 * sizeof(wchar_t), NULL);
        buf[260] = 0;
        IconItem it;
        it.name.assign(buf);
        it.hidden = g_hidden.count(it.name) != 0;
        g_items.push_back(it);
    }
    RemoteClose(r);
    GlyphLoad(); // 枚举后加载列表图标图形
    return true;
}

// ---------- 列表图标图形（shell icon，按显示名缓存） ----------
static std::map<std::wstring, HICON> g_glyph;

static void GlyphClear() {
    for (auto& kv : g_glyph)
        if (kv.second) DestroyIcon(kv.second);
    g_glyph.clear();
}

static void EnsureCOM() {
    static bool done = false;
    if (!done) { CoInitializeEx(NULL, COINIT_APARTMENTTHREADED); done = true; }
}

static void GlyphLoad() {
    EnsureCOM();
    IShellFolder* psf = NULL;
    if (FAILED(SHGetDesktopFolder(&psf))) return;
    IEnumIDList* pe = NULL;
    if (SUCCEEDED(psf->EnumObjects(NULL, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS, &pe))) {
        LPITEMIDLIST pidl;
        ULONG fetched = 0;
        while (pe->Next(1, &pidl, &fetched) == S_OK && fetched) {
            STRRET sr;
            if (SUCCEEDED(psf->GetDisplayNameOf(pidl, SHGDN_NORMAL, &sr))) {
                wchar_t name[260] = L"";
                if (SUCCEEDED(StrRetToBufW(&sr, pidl, name, 260)) && name[0] && !g_glyph.count(name)) {
                    SHFILEINFOW sfi = {};
                    if (SHGetFileInfoW((LPCWSTR)pidl, 0, &sfi, sizeof(sfi),
                                       SHGFI_PIDL | SHGFI_ICON | SHGFI_SMALLICON) && sfi.hIcon)
                        g_glyph[name] = sfi.hIcon;
                }
            }
            CoTaskMemFree(pidl);
        }
        pe->Release();
    }
    psf->Release();
}

HICON IconGlyph(int i) {
    if (i < 0 || i >= (int)g_items.size()) return NULL;
    auto it = g_glyph.find(g_items[i].name);
    return it == g_glyph.end() ? NULL : it->second;
}

void IconsShowAll() {
    HWND lv = FindDesktopIconList();
    if (lv) {
        for (auto& kv : g_hidden) {
            int idx = IconIndexByName(lv, kv.first);
            if (idx >= 0) IconSetPos(lv, idx, kv.second);
        }
    }
    g_hidden.clear();
    ConfigIconClear();
    std::vector<std::wstring> apps;
    for (auto& kv : g_appHidden) apps.push_back(kv.first);
    AppsRestoreList(apps); // 恢复应用窗口并清空名单与 ini
    IconsRefreshList(); // 刷新各行 hidden 标志
}

void IconsHideAll() {
    // 收集当前未隐藏的图标名，逐个走单图标隐藏（图标移出屏幕 + 解析应用窗口一并隐藏）
    std::vector<std::wstring> names;
    for (const auto& it : g_items) if (!it.hidden) names.push_back(it.name);
    for (const auto& nm : names) IconToggleHidden(nm);
    IconsRefreshList();
}

int IconsCount() { return (int)g_items.size(); }
const std::wstring& IconName(int i) { return g_items[i].name; }
bool IconIsHidden(int i) { return g_items[i].hidden; }

// 重新枚举按名查找（保证 index 最新，桌面排序/增删后旧 index 不可靠）
static int IconIndexByName(HWND lv, const std::wstring& name) {
    int n = (int)SendMessageW(lv, LVM_GETITEMCOUNT, 0, 0);
    if (n > ICON_MAX) n = ICON_MAX;
    RemoteMem r;
    if (!RemoteOpen(lv, r, sizeof(LVITEMW) + 260 * sizeof(wchar_t))) return -1;
    BYTE* base = (BYTE*)r.mem;
    LVITEMW lvi = {};
    lvi.mask = LVIF_TEXT;
    lvi.cchTextMax = 260;
    lvi.pszText = (LPWSTR)(base + sizeof(LVITEMW));
    int found = -1;
    for (int i = 0; i < n; i++) {
        lvi.iItem = i;
        WriteProcessMemory(r.proc, r.mem, &lvi, sizeof(lvi), NULL);
        SendMessageW(lv, LVM_GETITEMTEXTW, (WPARAM)i, (LPARAM)r.mem);
        wchar_t buf[261] = L"";
        ReadProcessMemory(r.proc, base + sizeof(LVITEMW), buf, 260 * sizeof(wchar_t), NULL);
        buf[260] = 0;
        if (name == buf) { found = i; break; }
    }
    RemoteClose(r);
    return found;
}

static POINT IconGetPos(HWND lv, int index) {
    POINT pt = { -1, -1 };
    RemoteMem r;
    if (!RemoteOpen(lv, r, sizeof(POINT))) return pt;
    SendMessageW(lv, LVM_GETITEMPOSITION, (WPARAM)index, (LPARAM)r.mem);
    ReadProcessMemory(r.proc, r.mem, &pt, sizeof(pt), NULL);
    RemoteClose(r);
    return pt;
}

static bool IconSetPos(HWND lv, int index, POINT pt) {
    return SendMessageW(lv, LVM_SETITEMPOSITION, (WPARAM)index,
                        MAKELPARAM(pt.x, pt.y)) != 0;
}

// 隐藏位置：移到屏幕左缘外两个网格的绝对网格点 (-136, 原 y)。
// 实测（Win10）：桌面 listview 开启对齐网格时，非网格点（如 -32000）会被
// 拒绝对齐回原位；精确网格点（列距 76、起点 16 → -136）被接受且图标完全出屏。
// 必须用绝对坐标：相对位移对第二列以后的图标只会"挪个位置"而不会出屏。
static POINT OffscreenPos(const POINT& saved) {
    return { -136, saved.y };
}

bool IconToggleHidden(const std::wstring& name) {
    HWND lv = FindDesktopIconList();
    if (!lv) return false;
    auto it = g_hidden.find(name);
    if (it == g_hidden.end()) {
        // 隐藏：桌面图标移出屏幕 + 解析目标应用并藏其窗口（任务栏按钮随窗口消失）
        int idx = IconIndexByName(lv, name);
        if (idx < 0) return false;
        POINT saved = IconGetPos(lv, idx);
        if (saved.x == -1 && saved.y == -1) return false;
        if (!IconSetPos(lv, idx, OffscreenPos(saved))) return false;
        g_hidden[name] = saved;
        ConfigIconWrite(name, &saved);
        std::wstring app = ResolveAppExeBase(name);
        if (!app.empty()) {
            AppSetWindowsVisible(app, false);
            g_appHidden[app] = true;
            ConfigAppWrite(app, true);
        }
    } else {
        // 显示：图标移回原位置 + 恢复应用窗口 + 删除 ini 恢复数据
        int idx = IconIndexByName(lv, name);
        if (idx >= 0) IconSetPos(lv, idx, it->second);
        g_hidden.erase(it);
        ConfigIconWrite(name, nullptr);
        std::wstring app = ResolveAppExeBase(name);
        if (!app.empty()) {
            AppSetWindowsVisible(app, true);
            g_appHidden.erase(app);
            ConfigAppWrite(app, false);
        }
    }
    return true;
}

// 恢复一批名单（name → 原位置），并清空 ini 节
static void IconsRestoreList(const std::map<std::wstring, POINT>& list) {
    HWND lv = FindDesktopIconList();
    if (lv) {
        for (const auto& kv : list) {
            int idx = IconIndexByName(lv, kv.first);
            if (idx >= 0) IconSetPos(lv, idx, kv.second);
        }
    }
    g_hidden.clear();
    ConfigIconClear();
}

void IconsRestoreAllFromMemory() {
    IconsRestoreList(g_hidden);
    std::vector<std::wstring> apps;
    for (auto& kv : g_appHidden) apps.push_back(kv.first);
    AppsRestoreList(apps);
}

void IconsRestoreFromIni() {
    std::map<std::wstring, POINT> list;
    std::wstring path = ExeDir() + L"\\" + INI_NAME;
    wchar_t keys[8192] = L"";
    DWORD n = GetPrivateProfileStringW(L"IconHide", NULL, L"", keys, 8192, path.c_str());
    if (n > 0) {
        for (wchar_t* k = keys; *k; k += wcslen(k) + 1) {
            wchar_t val[64] = L"";
            GetPrivateProfileStringW(L"IconHide", k, L"", val, 64, path.c_str());
            POINT pt;
            if (swscanf_s(val, L"%ld,%ld", &pt.x, &pt.y) == 2)
                list[k] = pt;
        }
    }
    if (!list.empty()) IconsRestoreList(list);
    else ConfigIconClear();

    std::vector<std::wstring> apps;
    ConfigAppLoadAll(apps);
    if (!apps.empty()) AppsRestoreList(apps);
    else ConfigAppClear();
}

// explorer 重启后：桌面图标被 explorer 按默认位置重排，名单内图标重新移出屏幕
void IconsReapplyHidden() {
    HWND lv = FindDesktopIconList();
    if (!lv) return;
    for (const auto& kv : g_hidden) {
        int idx = IconIndexByName(lv, kv.first);
        if (idx >= 0) IconSetPos(lv, idx, OffscreenPos(kv.second));
    }
}

// ---------- 应用窗口级隐藏 ----------
// 隐藏语义：开关 = 桌面图标 + 任务栏按钮 + 应用窗口（进程继续运行，不受影响）。
// 托盘图标 Win10 无官方 API（ADR 0001），如实声明限制。
// 实现：快捷方式解析目标 exe → 匹配进程顶层窗口 → SW_HIDE/SW_SHOW。
std::map<std::wstring, bool> g_appHidden;  // exe base 名（小写）→ true
std::vector<HWND> g_appHidWindows;         // 我们 SW_HIDE 的窗口（内存恢复用）

static std::wstring ExeBaseName(const std::wstring& path) {
    std::wstring s = path;
    size_t pos = s.find_last_of(L"\\/");
    if (pos != std::wstring::npos) s = s.substr(pos + 1);
    size_t dot = s.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) s = s.substr(0, dot);
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

// 桌面显示名 → 目标 exe 的 base 名（解析 .lnk 目标；解析失败用显示名兜底）
static std::wstring ResolveAppExeBase(const std::wstring& displayName) {
    EnsureCOM();
    wchar_t userDesk[MAX_PATH] = L"", pubDesk[MAX_PATH] = L"";
    std::wstring dirs[2];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, userDesk)))
        dirs[0] = userDesk;
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_COMMON_DESKTOPDIRECTORY, NULL, 0, pubDesk)))
        dirs[1] = pubDesk;
    for (int d = 0; d < 2; d++) {
        if (dirs[d].empty()) continue;
        std::wstring lnk = dirs[d] + L"\\" + displayName + L".lnk";
        if (GetFileAttributesW(lnk.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        IShellLinkW* sl = NULL;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                       IID_IShellLinkW, (void**)&sl))) {
            IPersistFile* pf = NULL;
            if (SUCCEEDED(sl->QueryInterface(IID_IPersistFile, (void**)&pf))) {
                if (SUCCEEDED(pf->Load(lnk.c_str(), STGM_READ))) {
                    wchar_t target[MAX_PATH] = L"";
                    if (SUCCEEDED(sl->GetPath(target, MAX_PATH, NULL, SLGP_UNCPRIORITY)) && target[0]) {
                        pf->Release();
                        sl->Release();
                        return ExeBaseName(target);
                    }
                }
                pf->Release();
            }
            sl->Release();
        }
    }
    return ExeBaseName(displayName); // 无快捷方式（虚拟对象/裸文件）：按显示名兜底匹配
}

// ---------- 应用窗口 ini（[AppHide]，崩溃残留恢复数据） ----------
static void ConfigAppWrite(const std::wstring& exeBase, bool hidden) {
    std::wstring path = ExeDir() + L"\\" + INI_NAME;
    WritePrivateProfileStringW(L"AppHide", exeBase.c_str(), hidden ? L"1" : NULL, path.c_str());
}
static void ConfigAppClear() {
    std::wstring path = ExeDir() + L"\\" + INI_NAME;
    WritePrivateProfileStringW(L"AppHide", NULL, NULL, path.c_str());
}
static void ConfigAppLoadAll(std::vector<std::wstring>& out) {
    std::wstring path = ExeDir() + L"\\" + INI_NAME;
    wchar_t keys[4096] = L"";
    DWORD n = GetPrivateProfileStringW(L"AppHide", NULL, L"", keys, 4096, path.c_str());
    for (wchar_t* k = keys; *k; k += wcslen(k) + 1) out.push_back(k);
}

// ---------- 窗口枚举与藏/现 ----------
struct WndEnumCtx {
    std::wstring exeBase;
    std::vector<HWND> wins;
};
static BOOL CALLBACK AppWndEnumProc(HWND h, LPARAM lp) {
    WndEnumCtx* ctx = (WndEnumCtx*)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!pid) return TRUE;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return TRUE;
    wchar_t path[MAX_PATH] = L"";
    DWORD size = MAX_PATH;
    BOOL has = QueryFullProcessImageNameW(p, 0, path, &size);
    CloseHandle(p);
    if (!has) return TRUE;
    if (ExeBaseName(path) != ctx->exeBase) return TRUE;
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW) return TRUE;   // 工具窗不处理
    if (GetWindow(h, GW_OWNER)) return TRUE;  // 有属主的窗口不处理
    ctx->wins.push_back(h);
    return TRUE;
}

static void AppSetWindowsVisible(const std::wstring& exeBase, bool show) {
    if (show) {
        for (HWND h : g_appHidWindows)
            if (IsWindow(h)) ShowWindow(h, SW_SHOW);
        g_appHidWindows.clear();
        return;
    }
    WndEnumCtx ctx = { exeBase, {} };
    EnumWindows(AppWndEnumProc, (LPARAM)&ctx);
    for (HWND h : ctx.wins) {
        ShowWindow(h, SW_HIDE);
        g_appHidWindows.push_back(h);
    }
}

// 每秒轮询：名单内应用新弹出的窗口自动补藏（覆盖开关开启后才启动/弹窗的应用）
void AppsReapplyWindows() {
    if (g_appHidden.empty()) return;
    // 清理已失效或被外部重新显示的窗口
    g_appHidWindows.erase(
        std::remove_if(g_appHidWindows.begin(), g_appHidWindows.end(),
                       [](HWND h) { return !IsWindow(h) || IsWindowVisible(h); }),
        g_appHidWindows.end());
    for (auto& kv : g_appHidden) {
        WndEnumCtx ctx = { kv.first, {} };
        EnumWindows(AppWndEnumProc, (LPARAM)&ctx);
        for (HWND h : ctx.wins) {
            ShowWindow(h, SW_HIDE);
            g_appHidWindows.push_back(h);
        }
    }
}

static void AppsRestoreList(const std::vector<std::wstring>& apps) {
    for (auto& base : apps) {
        // 枚举该应用的隐藏普通窗口并显示（崩溃残留场景窗口仍是隐藏态）
        WndEnumCtx ctx = { base, {} };
        EnumWindows(AppWndEnumProc, (LPARAM)&ctx);
        for (HWND h : ctx.wins)
            ShowWindow(h, SW_SHOW);
        // 补充：我们藏过且仍有效的窗口
        for (HWND h : g_appHidWindows)
            if (IsWindow(h)) ShowWindow(h, SW_SHOW);
    }
    g_appHidWindows.clear();
    g_appHidden.clear();
    ConfigAppClear();
}
