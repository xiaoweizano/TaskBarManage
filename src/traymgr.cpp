// 托盘图标管理（Windows 11）：读写 HKCU\Control Panel\NotifyIconSettings。
// 每个子键对应一个托盘图标：ExecutablePath + IsPromoted（1 = 显示在任务栏托盘区，0 = 收进溢出区）。
// Win10 没有这个键；调用方（托盘管理页）只在 IsWin11() 时使用。
#include "app.h"
#include <vector>
#include <algorithm>

namespace {
const wchar_t* kRoot = L"Control Panel\\NotifyIconSettings";
std::vector<TrayIconCfg> g_trayCfgs;
}

void TraymgrRefresh() {
    g_trayCfgs.clear();
    if (!IsWin11()) return;
    HKEY root;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRoot, 0, KEY_READ, &root) != ERROR_SUCCESS) return;
    for (DWORD idx = 0;; idx++) {
        wchar_t sub[256];
        DWORD cch = 256;
        if (RegEnumKeyExW(root, idx, sub, &cch, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
        HKEY k;
        if (RegOpenKeyExW(root, sub, 0, KEY_READ, &k) != ERROR_SUCCESS) continue;
        wchar_t path[1024] = L"";
        DWORD sz = sizeof(path), type = 0;
        if (RegGetValueW(k, NULL, L"ExecutablePath", RRF_RT_REG_SZ, &type, path, &sz) != ERROR_SUCCESS) {
            RegCloseKey(k);
            continue;
        }
        DWORD promoted = 0;
        sz = sizeof(promoted);
        RegGetValueW(k, NULL, L"IsPromoted", RRF_RT_REG_DWORD, NULL, &promoted, &sz);
        TrayIconCfg c;
        c.key = sub;
        c.path = path;
        std::wstring name = path;
        size_t p = name.find_last_of(L"\\/");
        if (p != std::wstring::npos) name = name.substr(p + 1);
        size_t d = name.find_last_of(L'.');
        if (d != std::wstring::npos && d > 0) name = name.substr(0, d);
        c.name = name;
        c.promoted = promoted != 0;
        g_trayCfgs.push_back(c);
        RegCloseKey(k);
    }
    RegCloseKey(root);
    std::sort(g_trayCfgs.begin(), g_trayCfgs.end(),
              [](const TrayIconCfg& a, const TrayIconCfg& b) {
                  return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
              });
}

int TraymgrCount() { return (int)g_trayCfgs.size(); }

const TrayIconCfg& TraymgrAt(int i) { return g_trayCfgs[i]; }

bool TraymgrSetPromoted(int i, bool on) {
    if (i < 0 || i >= (int)g_trayCfgs.size()) return false;
    std::wstring sub = std::wstring(kRoot) + L"\\" + g_trayCfgs[i].key;
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, KEY_SET_VALUE, &k) != ERROR_SUCCESS) return false;
    DWORD v = on ? 1 : 0;
    LONG st = RegSetValueExW(k, L"IsPromoted", 0, REG_DWORD, (const BYTE*)&v, sizeof(v));
    RegCloseKey(k);
    if (st != ERROR_SUCCESS) return false;
    g_trayCfgs[i].promoted = on;
    AppendLog(L"TraymgrSetPromoted %s -> %d", g_trayCfgs[i].name.c_str(), on ? 1 : 0);
    return true;
}
