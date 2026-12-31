// Taskbar Manager - M1
// 全局声明与常量。术语见 GLOSSARY.md，行为规格见 DESIGN.md。
#pragma once
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <string>

#define APP_NAME    L"Taskbar Manager"
#define APP_DESC    L"轻量级 Windows 任务栏管理工具"
#define APP_VERSION L"v1.2.0"
// 图标资源 id（见 src/app.rc / assets/*.ico，由 tools/gen_icon.cpp 生成）
#define IDI_APP        101
#define IDI_APP_HIDDEN 102
#define APP_CLASS   L"TaskbarManager_MainWnd"
#define MUTEX_NAME  L"TaskbarManager_SingleInstance_Mutex"
#define SHOWMAIN_MSG L"TaskbarManager_ShowMain"
#define INI_NAME    L"TaskbarManager.ini"

// 热键 id（RegisterHotKey 用）
#define HOTKEY_TOGGLE   1
#define HOTKEY_SHOWMAIN 2
// 低级键盘钩子直达消息（双保险路径：钩子先收到并吞掉；放行时由 WM_HOTKEY 兜底）
#define WM_APP_HK_TOGGLE (WM_APP + 10)
#define WM_APP_HK_SHOW   (WM_APP + 11)
// 托盘图标回调消息（NOTIFYICONDATA uCallbackMessage）
#define WM_APP_TRAY (WM_APP + 1)
// 静默检查更新：后台线程拿到结果后通知主窗口重绘
#define WM_APP_UPDATE_AVAIL (WM_APP + 12)
// 前台窗口切换（SetWinEventHook 转发）：立即做一次全屏检测
#define WM_APP_FS_CHECK (WM_APP + 13)

// 关闭按钮（X）行为
enum CloseAction { CloseMinimize = 0, CloseExit = 1 };

// 配置（ini 持久化；不保存隐藏状态 —— 还原不变式）
struct AppConfig {
    WORD toggleMods = MOD_CONTROL | MOD_ALT, toggleVK = 'H'; // 一键切换（避开 PixPin 等占用的 Ctrl+Alt+T）
    WORD showMods   = MOD_CONTROL | MOD_ALT, showVK   = 'S'; // 打开主窗口
    int  closeAction = CloseMinimize;
    bool autostart   = false; // 以注册表实际状态为准，启动时同步
    bool widget      = true;  // 任务栏常驻条 + 悬停面板
    bool startMin    = false; // 启动时不弹主窗口（直接驻留托盘）
    bool log         = false; // 诊断日志：exe 同目录 TaskbarManager.log
    int  stripMode   = 0;     // 任务栏条带内容：0=隐藏+内存 1=仅隐藏 2=仅内存
    std::wstring updateUrl;   // 检查更新源（[General] UpdateUrl，空 = 未配置）
    bool langEn = false;      // 界面语言：false=简体中文 true=English（[General] Lang）
    bool checkUpdateOnStart = true;  // 启动时静默检查更新（[General] CheckUpdateOnStart）
    int  fullscreenHide = 0;         // 全屏应用自动隐藏：0=关 1=任务栏+图标 2=仅任务栏（[General] FullscreenHide）
    int  darkMode = 0;               // 主题：0=浅色 1=深色 2=跟随系统（[General] DarkMode）
    bool accentFollow = false;       // 跟随系统强调色（主蓝系跟随 DWM AccentColor，[General] AccentFollow）
};
extern AppConfig g_cfg;

// 当前隐藏目标状态（细粒度开关；运行期内存态）
struct HideState {
    bool icons   = false;
    bool taskbar = false;
};
extern HideState g_hide;

extern HWND  g_hMain;
extern UINT  g_msgShowMain;   // RegisterWindowMessage，单实例唤起
extern float g_dpiScale;      // 1.0 = 96dpi
extern float g_dpiOverride;   // 测试钩子：>0 时强制按该缩放（--dpi 1.5）
extern int   g_activePage;    // 当前导航页

// 控件 id
enum {
    NAV_OVERVIEW = 100, NAV_WINDOWS, NAV_TRAY, NAV_TASKBAR, NAV_ICONS, NAV_HOTKEYS, NAV_SETTINGS, NAV_ABOUT,
    IDC_T_MIN = 130, IDC_T_MAX, IDC_T_CLOSE, IDC_T_GEAR, IDC_T_INFO,
    IDC_O_AUTOSTART = 201,
    IDC_O_STAT_BASE = 210,         // 统计卡点击：+0..3
    IDC_O_RULES_LINK = 215,        // 规则卡「管理规则 →」
    IDC_O_RULE_TOGGLE_BASE = 216,  // 规则卡行开关：+下标
    IDC_O_TRAY_LINK = 232,         // 托盘卡「管理规则 →」
    IDC_O_TSB_AUTOHIDE = 233,      // 任务栏设置卡：自动隐藏行
    IDC_O_TSB_TMPHIDE = 234,       // 任务栏设置卡：临时隐藏行
    IDC_O_TSB_LINK = 235,          // 任务栏设置卡「收起/展开 →」
    IDC_O_UPDATE = 236,            // 检查更新胶囊
    IDC_O_HIDE_ICONS = 237,        // 任务栏设置卡：细粒度「隐藏桌面图标」开关
    IDC_O_HIDE_TASKBAR = 238,      // 任务栏设置卡：细粒度「隐藏任务栏」开关
    IDC_HK_TOGGLE = 250, IDC_HK_SHOW, IDC_HK_TOGGLE_CHG, IDC_HK_SHOW_CHG,
    IDC_S_CLOSEACT = 300, IDC_S_EXIT, IDC_S_STARTMIN, IDC_S_LOG, IDC_S_STRIPMODE, IDC_S_OPENDIR,
    IDC_M_OK = 350, IDC_M_CANCEL,
    IDM_MENU_SHOWMAIN = 400, IDM_MENU_TOGGLE, IDM_MENU_EXIT, IDM_MENU_WIDGET, IDM_MENU_OVERVIEW, IDM_MENU_PAUSEWIN = 405,
    IDM_MENU_SETTINGS = 406, IDM_MENU_ABOUT = 407,
    IDC_ICON_BASE = 500,               // 图标管理页图标行：IDC_ICON_BASE + 图标下标（0..255）
    IDC_ICON_REFRESH = 560,            // 刷新按钮
    IDC_ICON_SHOWALL = 561,            // 全部显示按钮
    IDC_ICON_HIDEALL = 562,            // 全部隐藏按钮
    IDC_WIN_BASE = 570,                // 窗口管理页规则行：IDC_WIN_BASE + 规则下标（0..63）
    IDC_WIN_REFRESH = 634,             // 刷新按钮
    IDC_WIN_EDIT_BASE = 700,           // 规则行点击（行主体，弹标题过滤编辑）：+下标（0..63）
    IDC_WIN_IMPORT = 764,              // 导入规则按钮
    IDC_WIN_EXPORT = 765,              // 导出规则按钮
    IDC_WIN_ADD = 766,                 // 手动添加规则按钮
    IDC_WIN_REMOVE_BASE = 800,         // 规则行「移除」链接：+下标（0..63）
    IDC_WIN_EDITBOX = 900,             // 标题过滤编辑框（真实 EDIT 子控件）
    IDC_WIN_ADDBOX = 901,              // 添加规则编辑框（真实 EDIT 子控件）
    IDC_WIN_FILTERBOX = 902,           // 窗口管理页搜索框（真实 EDIT 子控件）
    IDC_ICON_FILTERBOX = 903,          // 图标管理页搜索框（真实 EDIT 子控件）
    IDC_WIN_FILTERCLR = 904,           // 窗口管理页搜索框清空 ×
    IDC_ICON_FILTERCLR = 905,          // 图标管理页搜索框清空 ×
    IDC_WIN_ALLTOGGLE = 906,           // 窗口管理页「全部停用 / 全部启用」
    IDC_S_VIEWLOG = 307,               // 设置页「查看日志」
    IDC_S_LANG = 308,                  // 设置页语言切换按钮
    IDC_S_UPDSTART = 309,              // 设置页「启动时检查更新」开关
    IDC_S_FULLSCREEN = 310,            // 设置页「全屏应用自动隐藏」开关
    IDC_S_DARK = 311,                  // 设置页「深色模式」三态按钮
    IDC_S_RESET = 312,                 // 设置页「恢复默认设置」链接
    IDC_S_ACCENT = 313,                // 设置页「跟随系统强调色」开关
    IDC_S_EXPORT = 314,                // 设置页「导出设置」链接
    IDC_S_IMPORT = 315,                // 设置页「导入设置」链接
    IDC_ABOUT_UPDATE = 320,            // 关于页「检查更新」链接
    IDC_ABOUT_DIR = 321,               // 关于页「打开配置目录」链接
    IDC_LOG_CLEAR = 330,               // 日志查看弹层「清空」
    IDC_LOG_CLOSE = 331,               // 日志查看弹层「关闭」
    IDC_TRAY_BASE = 1000,              // 托盘管理页（Win11）图标行开关：+下标（0..63）
    IDC_TB_AUTOHIDE = 640,             // 任务栏管理页自动隐藏开关
};

// 模态改键覆盖层状态
struct HotkeyModal {
    bool active = false;
    int  targetId = 0;        // HOTKEY_TOGGLE / HOTKEY_SHOWMAIN
    WORD mods = 0, vk = 0;
    bool captured = false;    // 是否已捕获到有效组合
};
extern HotkeyModal g_modal;
extern int g_hoverId;         // 当前 hover 的控件 id（0 = 无）
extern int g_focusId;         // 当前键盘焦点控件 id（0 = 无，U2）

// 标题过滤编辑弹层状态（窗口管理页行点击打开）
struct TitleEditModal {
    bool active = false;
    int  ruleIdx = -1;
    HWND hEdit = NULL;        // 真实 EDIT 子控件（支持中文输入法）
};
extern TitleEditModal g_titleModal;

// 手动添加规则弹层状态（窗口管理页「添加」按钮打开）
struct AddRuleModal {
    bool active = false;
    HWND hEdit = NULL;        // 真实 EDIT 子控件
};
extern AddRuleModal g_addRuleModal;

// 日志查看弹层状态（设置页「查看日志」打开；应用内只读视图 + 清空）
struct LogViewModal {
    bool active = false;
};
extern LogViewModal g_logModal;
void LogViewOpen();
void LogViewClose();
void LogViewPaint(HDC dc, RECT full);
int  LogViewHitTest(POINT pt);
bool LogViewKey(WPARAM vk);
void LogViewClear();

// ---------- app.cpp ----------
std::wstring ExePath();
std::wstring ExeDir();
int  Dpx(int x);                    // 逻辑像素 → 设备像素
void ApplyHideState();              // 按 g_hide 应用到系统并刷新 UI
void ApplyHideChoice(bool icons, bool taskbar); // 显式用户选择隐藏项（细粒度开关 / 一键切换）
void ToggleAll();                   // 一键切换宏
void ExitAndRestore();              // 无条件还原并退出
void ToggleAutostart();
bool AutostartEnabled();
void HotkeyString(WORD mods, WORD vk, wchar_t* buf, int cch);
bool RegisterOneHotkey(HWND hwnd, int id, WORD mods, WORD vk);
bool RegisterAppHotkeys(HWND hwnd); // 全部成功返回 true；失败弹提示由调用方负责
void UnregisterAppHotkeys(HWND hwnd);
bool ReapplyHotkey(HWND hwnd, int id, WORD mods, WORD vk);
void InstallKeyHook(HWND hwnd);     // 低级键盘钩子：热键双保险（钩子吞键直达，避开第三方钩子拦截）
void RemoveKeyHook();
void MainWindowShow();
void MainWindowRepaint();
void FullscreenTick();              // 全屏应用自动隐藏：前台切换即时 + 每秒兜底检查
bool IsFullscreenForeground();      // 当前前台是否为全屏应用（游戏/全屏视频）
void InstallFullscreenHook();       // 前台窗口切换事件（EVENT_SYSTEM_FOREGROUND）→ WM_APP_FS_CHECK
void RemoveFullscreenHook();

// ---------- config.cpp ----------
bool ConfigLoad();
void ConfigSave();

// ---------- hide.cpp ----------
HWND FindDefView();                 // 桌面 SHELLDLL_DefView（跨 WorkerW 兜底）
HWND FindDesktopIconList();         // 桌面图标 SysListView32
bool SetDesktopIcons(bool show);    // show=true 图标可见
bool SetTaskbar(bool show);
bool IsIconsHidden();
bool IsTaskbarHidden();
bool TaskbarAutoHide();             // 系统原生自动隐藏是否开启
bool TaskbarSetAutoHide(bool on);   // 写入系统原生自动隐藏（StuckRects3）
void TaskbarRestartExplorer();      // 重启资源管理器使设置生效
void RestoreAllOnStartup();         // 无条件还原（还原不变式）

// ---------- wins.cpp（窗口隐藏规则） ----------
bool WinsRefreshList();             // 枚举候选程序（运行中可见窗口 ∪ 已有规则）
int  WinsCount();
const std::wstring& WinName(int i);
const std::wstring& WinTitle(int i); // 规则的标题过滤（空 = 匹配全部窗口）
bool WinRuleOn(int i);
int  WinHiddenCount(int i);         // 该规则已移除任务栏按钮的窗口数
int  WinsHiddenTotal();             // 全部规则合计（概览统计卡）
bool WinToggleRule(int i);          // 开/关一条规则（应用到现有窗口并持久化）
HICON WinIcon(int i);               // 规则行的程序图标（缓存；勿销毁）
bool WinSetTitleFilter(int i, const std::wstring& title); // 设置/清空标题过滤并重应用
bool WinRemoveRule(int i);          // 彻底移除一条规则（规则 + 标题过滤从内存与 ini 删除）
bool WinsAddRule(const std::wstring& rawName);       // 手动添加规则（支持尾部 * 前缀通配，含归一化）
bool WinsExportRules();             // 导出规则到 ini 文件（对话框选择）
bool WinsImportRules();             // 从 ini 文件导入规则（同 exe 覆盖）
const wchar_t* IniFileFilter();     // *.ini 文件对话框过滤器（中/英，双 \0 格式）
void WinsEnableRule(const std::wstring& exeBase); // 编程启用规则（--rule 参数 / 测试）
void WinsStartup();                 // 崩溃残留还原 → 加载规则 → 重新应用
void WinsRestoreAll();              // 退出/关机：恢复全部规则窗口
void InstallWinEventHook(HWND hwnd);// 新窗口自动应用规则（EVENT_OBJECT_SHOW）
void RemoveWinEventHook();
bool IsWin11();

// ---------- icons.cpp（桌面图标级隐藏） ----------
bool IconsRefreshList();            // 枚举桌面图标（同步，约几十毫秒）
int  IconsCount();
const std::wstring& IconName(int i);
bool IconIsHidden(int i);
HICON IconGlyph(int i);             // 列表行的图标图形（无则 NULL）
bool IconToggleHidden(const std::wstring& name); // 隐藏/显示单个图标（移出/移回屏幕）
void IconsShowAll();                // 显示全部已隐藏图标
void IconsHideAll();                // 隐藏全部桌面图标（逐个走 IconToggleHidden）
void IconsRestoreAllFromMemory();   // 退出/关机：按内存名单恢复
void IconsRestoreFromIni();         // 启动：按 ini 恢复崩溃残留，然后清空 ini
void IconsReapplyHidden();          // explorer 重启后重新移出名单内图标
void AppsReapplyWindows();          // 每秒轮询：名单内应用新弹出的窗口自动补藏
void AppSetVisibleForTest(const wchar_t* exeBase, bool show); // --app-test 自测入口

// ---------- tray.cpp ----------
void TrayAdd(HWND hwnd);
void TrayRemove();
void TrayUpdate();
void TrayHandleMessage(HWND hwnd, WPARAM wParam, LPARAM lParam);
void TrayUpdateTip();               // 按当前状态刷新托盘提示（含已隐藏窗口数）

// ---------- widget.cpp：任务栏常驻条 + 悬停面板 ----------
void WidgetCreate(HINSTANCE hInst);
void WidgetDestroy();
void WidgetSyncState();             // 状态变化：显隐 + 重绘 + 归位
void WidgetTick();                  // 1s 定时：采样内存 + 刷新规则数据 + 重绘

// ---------- traymgr.cpp：托盘图标管理（Win11，HKCU\Control Panel\NotifyIconSettings） ----------
struct TrayIconCfg {
    std::wstring key;      // 注册表子键名（hash）
    std::wstring name;     // 显示名（exe 文件名去扩展名）
    std::wstring path;     // ExecutablePath
    bool promoted = false; // IsPromoted：1 = 显示在任务栏托盘区
};
void TraymgrRefresh();
int  TraymgrCount();
const TrayIconCfg& TraymgrAt(int i);
bool TraymgrSetPromoted(int i, bool on);

// ---------- update.cpp：检查更新（WinHTTP；清单地址取 ini [General] UpdateUrl） ----------
struct UpdateInfo {
    bool hasNew = false;         // 上次检查发现新版本
    std::wstring latest;         // 最新版本号
    std::wstring url;            // 发布/下载页（清单第二行起 http 开头）
    std::wstring notes;          // 更新说明（清单中非 URL 的其余行，\n 连接）
};
extern UpdateInfo g_update;
void UpdateCheck(HWND owner);             // 手动检查（模态提示）
void UpdateCheckStartupAsync(HWND owner); // 启动静默检查（后台线程；有新版本时发 WM_APP_UPDATE_AVAIL）

// ---------- app.cpp 补充 ----------
extern bool g_hkToggleOk, g_hkShowOk; // 热键注册结果（快捷键页显示）
void OpenConfigDir();                 // 打开 exe 配置目录
void OpenLogFile();                   // 打开诊断日志（未生成时提示）

// ---------- l10n.cpp：界面文案英译 ----------
extern bool g_langEn;               // true = English
const wchar_t* Tr(const wchar_t* zh); // 中文原文 → 英译（无词条 / 中文模式返回原文）
void AppendLog(const wchar_t* fmt, ...); // 诊断日志（[General] Log=1 时写入 TaskbarManager.log）

// ---------- draw.cpp ----------
void DrawInit();
void DrawUninit();
// 深色主题（g_cfg.darkMode）：绘图基元内部按「填充 / 文字」语义映射颜色；直接 GDI 调用处用下面两个函数
extern bool g_darkTheme;
COLORREF ThemeFill(COLORREF c);     // 浅色主题的填充/描边色 → 当前主题色（非深色时原样返回）
COLORREF ThemeText(COLORREF c);     // 浅色主题的文字/前景色 → 当前主题色
void ThemeSync();                   // 根据 g_cfg.darkMode 同步 g_darkTheme
// 以下坐标均为设备像素
void DcRoundRect(HDC dc, RECT r, int radius, COLORREF fill, COLORREF stroke = 0, bool hasStroke = false);
void DcCard(HDC dc, RECT r);                      // 白底圆角卡片
void DcToggle(HDC dc, RECT r, bool on, bool hover);
void DcText(HDC dc, const wchar_t* s, RECT r, int px, COLORREF c,
            bool bold = false, int align = DT_LEFT, bool endEllipsis = false);
void DcCheckCircle(HDC dc, int cx, int cy, int radius); // 绿圆白勾
void DcNavIcon(HDC dc, RECT r, int page, COLORREF c);   // 导航小图标
void DcStatIcon(HDC dc, RECT r, int kind);              // 统计卡小图标 0=任务栏 1=内存
// Win11 风格增强（设计稿 ui-reference.png）
void DcGradV(HDC dc, RECT r, COLORREF top, COLORREF bottom);      // 垂直渐变
void DcGradH(HDC dc, RECT r, COLORREF left, COLORREF right);      // 水平渐变
void DcGradDiag(HDC dc, RECT r, COLORREF c1, COLORREF c2);        // 对角渐变
void DcRoundGradV(HDC dc, RECT r, int radius, COLORREF top, COLORREF bottom); // 圆角垂直渐变
void DcRoundGradH(HDC dc, RECT r, int radius, COLORREF left, COLORREF right,
                  COLORREF stroke = 0, bool hasStroke = false); // 圆角水平渐变
void DcWin11Logo(HDC dc, RECT r, COLORREF c, bool perspective = false); // Win11 四格 logo（小图标正置；大 logo 透视）
void DcPill(HDC dc, RECT r, COLORREF fill, const wchar_t* text, COLORREF textColor); // 胶囊
void DcChevron(HDC dc, int cx, int cy, int size, COLORREF c);     // › 右箭头
void DcChevronUp(HDC dc, int cx, int cy, int size, COLORREF c);   // ^ 上箭头
void DcLeafIcon(HDC dc, RECT r, COLORREF c);                      // 叶片（导航横幅）
void DcRocketIcon(HDC dc, RECT r, COLORREF c);                    // 火箭（自启动卡）
void DcMemIcon(HDC dc, RECT r);                                   // 内存卡图标（绿底折线）
void DcBellFilled(HDC dc, RECT r, COLORREF c);                    // 实心铃铛（统计卡/托盘卡头）
void DcArrowRight(HDC dc, int cx, int cy, int size, COLORREF c);  // → 箭头（链接）
void DcMonitorIcon(HDC dc, RECT r, COLORREF c);                   // 显示器线稿（任务栏设置行）
void DcKeyboardIcon(HDC dc, RECT r, COLORREF c);                  // 键盘线稿（临时隐藏行）
void DcTaskbarTileIcon(HDC dc, RECT r, COLORREF c);               // 任务栏卡图标（蓝圆角块+白窗）
void DcFlagDecor(HDC dc, RECT card, int alpha);                   // 卡内半透明旗帜装饰

// ---------- ui_main.cpp ----------
bool MainWindowCreate(HINSTANCE hInst);
extern RECT g_rcNav, g_rcTitle, g_rcContent;

// ---------- ui_pages.cpp ----------
void PagesPaint(HDC dc);
int  PagesHitTest(POINT pt);          // 内容区控件 id，未命中 0
bool PagesClick(int id);              // 处理点击
void PagesPaintFocus(HDC dc, int id); // 键盘焦点环（U2，概览页内容控件）
void HotkeyModalOpen(int hotkeyId);
void HotkeyModalClose(bool apply);
void HotkeyModalPaint(HDC dc, RECT full);
int  HotkeyModalHitTest(POINT pt);
bool HotkeyModalKey(WPARAM vk);       // 返回 true 表示已吞掉按键
void TitleEditModalOpen(int ruleIdx);
void TitleEditModalClose(bool apply);
void TitleEditModalPaint(HDC dc, RECT full);
int  TitleEditModalHitTest(POINT pt);
bool TitleEditModalKey(WPARAM vk);    // 返回 true 表示已吞掉按键
void AddRuleModalOpen();
void AddRuleModalClose(bool apply);
void AddRuleModalPaint(HDC dc, RECT full);
int  AddRuleModalHitTest(POINT pt);
bool AddRuleModalKey(WPARAM vk);      // 返回 true 表示已吞掉按键
void PageScroll(int delta);           // 概览页滚轮滚动
bool AnyWinRuleOn();                  // 是否有启用中的窗口规则（托盘菜单「暂停全部规则」用）
bool WinRulesPaused();                // 是否处于「全部规则已暂停」状态
void TogglePauseAllRules();           // 暂停全部规则 / 恢复暂停的规则
void ToggleAutoHideUI();              // 任务栏自动隐藏开关（含重启资源管理器询问）
bool ToggleAutostartUI();             // 开机自启开关（写 HKCU\...\Run 并刷新）
void PagesFilterSync();               // 页面切换后同步列表搜索框（显示/隐藏 + 清空）
bool PagesFilterCommand(WPARAM wp);   // 搜索框 EN_CHANGE（wp=控件 id）→ 重新过滤
bool PagesFocusSearch();              // Ctrl+F：聚焦当前页搜索框（窗口/图标管理页）
void RefreshLanguageUi();             // 语言/偏好变化后刷新标题、搜索框提示、托盘提示、悬浮窗并重绘
