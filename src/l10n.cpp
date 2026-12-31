// 界面文案英译：Tr() 以中文原文为键查表（表在 l10n_en.inc），未命中 / 中文模式返回原文。
// 由 g_cfg.langEn 切换；所有 DcText / DcTextMulti 与菜单 / MessageBox 文案经此翻译。
#include "app.h"
#include <unordered_map>

namespace {
struct Row { const wchar_t* zh; const wchar_t* en; };
const Row kRows[] = {
#include "l10n_en.inc"
};

const std::unordered_map<std::wstring, const wchar_t*>& Table() {
    static std::unordered_map<std::wstring, const wchar_t*> m = [] {
        std::unordered_map<std::wstring, const wchar_t*> t;
        for (const auto& r : kRows) t.emplace(r.zh, r.en);
        return t;
    }();
    return m;
}
} // namespace

bool g_langEn = false;

const wchar_t* Tr(const wchar_t* zh) {
    if (!g_langEn || !zh) return zh;
    auto it = Table().find(zh);
    return it == Table().end() ? zh : it->second;
}
