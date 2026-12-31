// 检查更新（最小版）：读取 ini [General] UpdateUrl 指向的纯文本清单（首行 = 最新版本号，如 v1.2.0），
// 与 APP_VERSION 比较后提示；未配置 / 获取失败时给出明确说明。
#include "app.h"
#include <wininet.h>
#include <string>
#include <vector>

static void VersionToNum(const std::wstring& v, int out[3]) {
    out[0] = out[1] = out[2] = 0;
    int part = 0;
    for (wchar_t ch : v) {
        if (ch >= L'0' && ch <= L'9') {
            if (part < 3) out[part] = out[part] * 10 + (int)(ch - L'0');
        } else if (ch == L'.') {
            if (++part >= 3) break;
        } else if (part == 0 && out[0] == 0) {
            continue;                 // 跳过前导 v / 空白
        } else {
            break;                    // 版本号后跟其他文字：停止
        }
    }
}

static int CompareVer(const int a[3], const int b[3]) {
    for (int i = 0; i < 3; i++) {
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    }
    return 0;
}

static bool FetchText(const std::wstring& url, std::string& out) {
    HINTERNET h = InternetOpenW(L"TaskbarManager/" APP_VERSION, INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!h) return false;
    HINTERNET r = InternetOpenUrlW(h, url.c_str(), NULL, 0,
                                   INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_UI, 0);
    if (!r) { InternetCloseHandle(h); return false; }
    char buf[1024];
    DWORD rd = 0;
    out.clear();
    while (InternetReadFile(r, buf, sizeof(buf), &rd) && rd > 0) {
        out.append(buf, rd);
        if (out.size() > 4096) break;
    }
    InternetCloseHandle(r);
    InternetCloseHandle(h);
    return !out.empty();
}

UpdateInfo g_update;

// 拉取清单并与当前版本比较；成功（拿到清单）返回 true。网络/配置失败返回 false。
static bool CheckManifest(UpdateInfo& out) {
    out = UpdateInfo();
    if (g_cfg.updateUrl.empty()) return false;
    std::string body;
    if (!FetchText(g_cfg.updateUrl, body)) {
        AppendLog(L"UpdateCheck: fetch failed: %ls", g_cfg.updateUrl.c_str());
        return false;
    }
    std::vector<std::string> lines;
    {
        size_t pos = 0;
        while (pos < body.size() && lines.size() < 8) {
            size_t nl = body.find_first_of("\r\n", pos);
            if (nl == std::string::npos) { lines.push_back(body.substr(pos)); break; }
            lines.push_back(body.substr(pos, nl - pos));
            pos = nl + 1;
            if (body[nl] == '\r' && pos < body.size() && body[pos] == '\n') pos++;
            while (pos < body.size() && body[pos] == '\n') pos++;
        }
    }
    auto widen = [](const std::string& s) {
        std::wstring w;
        int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
        if (n > 0) {
            w.resize((size_t)n);
            MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
        }
        while (!w.empty() && (w.back() == L' ' || w.back() == L'\t' || w.back() == L'\r')) w.pop_back();
        return w;
    };
    std::wstring wline = lines.empty() ? std::wstring() : widen(lines[0]);
    std::wstring url, notes;
    for (size_t k = 1; k < lines.size(); k++) {      // 第二行起：http 开头 = 发布/下载页，其余 = 更新说明
        std::wstring cand = widen(lines[k]);
        if (cand.empty()) continue;
        if (url.empty() && cand.compare(0, 4, L"http") == 0) { url = cand; continue; }
        if (!notes.empty()) notes += L"\n";
        notes += cand;
    }
    if (notes.size() > 400) notes.resize(400);
    int cur[3], nxt[3];
    VersionToNum(APP_VERSION, cur);
    VersionToNum(wline, nxt);
    AppendLog(L"UpdateCheck: cur=%ls remote=%ls url=%ls", APP_VERSION, wline.c_str(), url.c_str());
    out.latest = wline;
    out.url = url;
    out.notes = notes;
    out.hasNew = !wline.empty() && CompareVer(nxt, cur) > 0;
    return true;
}

void UpdateCheck(HWND owner) {
    if (g_cfg.updateUrl.empty()) {
        wchar_t msg[512];
        swprintf_s(msg, Tr(L"未配置更新源。可在 TaskbarManager.ini 的 [General] 段写入：\n"
                           L"UpdateUrl=<版本清单地址>\n"
                           L"清单为纯文本，首行是最新版本号（例如 v1.2.0）。\n当前版本 %s。"), APP_VERSION);
        MessageBoxW(owner, msg, APP_NAME, MB_OK | MB_ICONINFORMATION);
        return;
    }
    UpdateInfo info;
    if (!CheckManifest(info)) {
        MessageBoxW(owner, Tr(L"检查更新失败：无法获取版本清单（请检查网络或 UpdateUrl 是否有效）。"),
                    APP_NAME, MB_OK | MB_ICONWARNING);
        return;
    }
    g_update = info;
    if (!info.hasNew) {
        wchar_t msg[256];
        swprintf_s(msg, Tr(L"当前已是最新版本（%s）。"), APP_VERSION);
        MessageBoxW(owner, msg, APP_NAME, MB_OK | MB_ICONINFORMATION);
    } else if (!info.url.empty()) {
        wchar_t msg[1024];
        if (!info.notes.empty())
            swprintf_s(msg, Tr(L"发现新版本 %s（当前 %s）。\n\n%s\n\n是否打开发布/下载页？"),
                       info.latest.c_str(), APP_VERSION, info.notes.c_str());
        else
            swprintf_s(msg, Tr(L"发现新版本 %s（当前 %s）。\n是否打开发布/下载页？"),
                       info.latest.c_str(), APP_VERSION);
        if (MessageBoxW(owner, msg, APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES)
            ShellExecuteW(NULL, L"open", info.url.c_str(), NULL, NULL, SW_SHOWNORMAL);
    } else {
        wchar_t msg[1024];
        if (!info.notes.empty())
            swprintf_s(msg, Tr(L"发现新版本 %s（当前 %s）。\n\n%s"), info.latest.c_str(), APP_VERSION, info.notes.c_str());
        else
            swprintf_s(msg, Tr(L"发现新版本 %s（当前 %s）。"), info.latest.c_str(), APP_VERSION);
        MessageBoxW(owner, msg, APP_NAME, MB_OK | MB_ICONINFORMATION);
    }
}

static DWORD WINAPI UpdateThreadProc(LPVOID) {
    Sleep(1500);                     // 等首屏/托盘/条带就绪后再联网，避免拖慢启动
    UpdateInfo info;
    if (CheckManifest(info)) {
        g_update = info;
        if (info.hasNew && g_hMain) PostMessageW(g_hMain, WM_APP_UPDATE_AVAIL, 0, 0);
    }
    return 0;
}

void UpdateCheckStartupAsync(HWND owner) {
    (void)owner;
    if (!g_cfg.checkUpdateOnStart || g_cfg.updateUrl.empty()) return;
    HANDLE h = CreateThread(NULL, 0, UpdateThreadProc, NULL, 0, NULL);
    if (h) CloseHandle(h);
}
