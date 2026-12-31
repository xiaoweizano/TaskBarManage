# Taskbar Manager 设计文档（终审稿）

> 本文档是 grilling 会话四轮问答的共识固化。术语定义见 [GLOSSARY.md](./GLOSSARY.md)。
> 状态：待用户终审确认。确认后开始 M1 编码。

## 1. 定位

轻量级 Windows 任务栏管理工具。核心场景：录屏/直播/共享屏幕/演示投屏前，一键把桌面切干净；结束后一键切回来。常驻后台，原生体验，占用小。

- 程序名：**Taskbar Manager**（exe：`TaskbarManager.exe`，项目目录沿用 `hidden`）
- UI 语言：简体中文 / English（设置页「界面语言」按钮即时切换；词表 `src/l10n_en.inc` + `src/l10n.cpp` 的 `Tr()`，`DcText`/`DcTextMulti` 与菜单/弹层/托盘提示统一走查表；英文排版在布局里按 `g_cfg.langEn` 加宽或改用短译文）
- 技术栈：**C++ / Win32 API**，GDI 自绘 UI，MinGW-w64 g++ 静态编译，单 exe 免安装，不写注册表（自启项除外）

## 2. 分期计划

### M1（先做）

主窗口壳 + 核心清理能力，交付即可日用：

| 模块 | 内容 |
|---|---|
| 主窗口壳 | 左侧导航 8 页：概览 / 窗口管理 / 托盘管理 / 任务栏管理 / 图标管理 / 快捷键 / 设置 / 关于。M1 有内容的 5 页：概览、图标管理、快捷键、设置、关于；窗口管理 / 托盘管理 / 任务栏管理 3 页显示"M2 提供"占位 |
| 临时隐藏 | 桌面图标 + 任务栏（含托盘区）一键彻底消失/还原 |
| 细粒度开关 | 主窗口中两项独立开关，与热键状态实时双向同步 |
| 热键 | `Ctrl+Alt+H` 一键切换、`Ctrl+Alt+S` 打开主窗口，均可在快捷键页自定义 |
| 程序托盘图标 | 右键菜单：打开主窗口 / 一键隐藏（或"一键还原"，随状态）/ 退出并还原；双击 = 打开主窗口；隐藏生效时图标变红 |
| 还原不变式 | 退出即还原、启动时清除残留状态、关机前还原、崩溃尽力还原 |
| 单实例 | 第二实例启动时唤起已有实例的主窗口，自身退出 |
| 开机自启 | 概览页开关，写 `HKCU\...\CurrentVersion\Run` |
| 配置 | exe 同目录 `TaskbarManager.ini`，只存偏好（热键、X 行为、自启），不存隐藏状态 |

### M2（后做，已交付 2026-12）

- **隐藏规则**：按 exe 进程名匹配外部窗口，加 `WS_EX_TOOLWINDOW`（从任务栏按钮和 Alt+Tab 移除，窗口本体保留）；规则存 ini；`SetWinEventHook` 监听新窗口自动应用；概览页出现"窗口隐藏规则"卡与"已隐藏窗口"统计卡
- **托盘管理**：仅 Win11（`NotifyIconSettings` 注册表键）；Win10 上该页与卡片显示"此功能需要 Windows 11"；概览页出现"托盘管理"卡
- **任务栏管理页**：自动隐藏开关（系统原生 auto-hide）；与临时隐藏并存时临时隐藏优先，还原后回到自动隐藏状态。实测 Win10 无进程内切换接口（`ABM_SETAUTOHIDEBAR` 对真实任务栏无效），落地为写 `StuckRects3`（系统设置同款存储）+ 询问用户后重启资源管理器生效
- **检查更新**：再议（需要版本清单源，右下角仅显示 `v1.0.0`）

### M2 补充决策（实现期实测）

- **任务栏瞬时 UI 残留清扫**（修复"恢复后多出窗口"）：explorer 不会回收被外部 `SW_HIDE` 的任务栏的瞬时辅助窗——`TaskListThumbnailWnd`（悬停缩略图宿主）滞留后每次悬停叠加预览窗格，`Shell_LightDismissOverlay`（弹层伴生全屏遮罩）卡死后吃掉任务栏区域鼠标输入，二者互相放大。每次任务栏切换前统一清扫；遮罩层仅在无弹层持焦点时清扫（前台窗口为 `Windows.UI.Core.CoreWindow` 且 DWM cloak=0 时跳过——仅按前台类名判定会被常驻 CoreWindow 的前台残留误触发，仅按 cloak 判定会被非激活 Toast 误触发）

- **标题过滤**（窗口规则增强）：规则 = exe + 可选标题关键字（子串、不区分大小写，存 ini `[WinTitle]`，独立于开关持久化）；匹配在应用时求值（开关切换 / 窗口 SHOW 事件 / 过滤变更），窗口标题后续变化不自动重新求值；编辑用真实 EDIT 子控件（支持中文输入法）
- **规则导入导出**：文件对话框选 ini，导出 `[WinRule]`+`[WinTitle]` 两节，导入按 exe 覆盖合并
- **任务栏常驻条 + 悬浮展开面板（2026-12-25，`src/widget.cpp`）**：条带 = 顶层分层窗口（`WS_EX_LAYERED` 透明底：全区域 alpha=1 保住命中 + GDI+ 抗锯齿文字），摆在任务栏托盘区左侧的空位（宽 56 Dpx、高 = 任务栏高），两行双色小字「隐藏 N / 内存 24M」（中文标签 Microsoft YaHei UI 12 Dpx：隐藏=品牌蓝、内存=青绿；数值 Segoe UI 13 Dpx 白色；两行左缘对齐；hover 标签提亮 + 淡圆角底；按背后任务栏像素采样自适应明暗）；位置：枚举 `Shell_TrayWnd` 直接子窗口找能放下条带的最靠右空位（贴着天气小组件 / 托盘通知区左侧；本机夹在 Argus 条与天气之间），每秒校正一次；任务栏不可见 / 自动隐藏滑出屏幕（临时隐藏）时不显示；explorer 重启（TaskbarCreated）后重建。面板 = 鼠标悬停条带时在条带上方展开（右缘对齐条带右缘、底缘在条带上方 6 Dpx），鼠标离开条带与面板 150 ms 后自动收起；分层窗口 `UpdateLayeredWindow`（32bpp DIB 绘制后按圆角矩形有向距离做 alpha = 圆角抗锯齿 + 轻投影，宽 340 Dpx、高随内容）。面板内容：顶栏（logo + 运行中胶囊）/ 内存占用大数字 + 近 60 秒折线（1 s 定时器采样环形缓冲 60 点）/ 三列统计（隐藏窗口 · 桌面图标 · 任务栏）/ 状态提示框 + 「一键隐藏·立即还原」按钮 / 隐藏窗口最多的规则排行（程序图标 + 条 + 数，最多 4 行，其余「其余 N 条规则」）/ 底栏「打开主窗口」「管理规则 →」。非底部横向任务栏（竖排等）不驻留。托盘菜单「显示悬浮窗」开关（ini `[General] Widget`，默认开）；`WM_SETTINGCHANGE`/`TaskbarCreated` 时重新归位
- **其他页 UI 对齐概览（2026-12-24）**：全部页面内容列统一限宽 800 Dpx 居中（`ContentCol`）；卡片头统一 `CardHeader`（22 图标 + 17 粗标题 + 48 高 + 1px 分隔线 `C_LINE #DEE8FA`）；页头操作改 15 Dpx 粗蓝文字链接（`HeaderLinkRect/PaintHeaderLink`，hover 浅蓝）；字阶统一（标题 17 粗 / 行名 17 粗 / 说明 13 / 副标 12）；开关统一 48×26；行高：窗口规则行 52（32 图标 + 副标题，同概览规则行）、桌面图标行 44（24 图标）；按钮统一 `DrawButton`（14 Dpx、圆角 8、主蓝 `C_BLUE`）；配色统一 `C_TEXT/C_TEXT2/C_MUTED`；弹层标题 17 / 正文 13 / 按钮 14，标题过滤与添加规则弹层加高到 224 使说明两行完整显示。**页面框统一（同日）**：其余页面主卡片统一用 `PageFrame`——与概览内容块同宽、同底（底边对齐概览最后一行卡片，规则过多时钳到可视区）；窗口管理 / 图标管理改为卡片内列表滚动（`ListView` 裁剪 + 列表内 `g_pageScroll` + 右侧细滚动条），不再整页拉长；短内容页（托盘 / 任务栏 / 快捷键 / 设置 / 关于）卡片撑满同一页面框，设置页合并为单张卡片两个分区
- **UI 复评第六轮修正（2026-12-24）**：更新卡「检查更新」文本框放宽（右界 pill.right−10，修尾字被裁）；版本号改紧跟标题（左起 ut.left+69，gap ≈9 Dpx，不再贴右对齐）
- **UI 复评第五轮修正（2026-12-24）**：统计卡 1/2 标签 14→12 Dpx（按下 -24，修「托盘图标已隐藏」截断）、箭头右移 2 Dpx；规则行右侧重排（开关←说明 130 Dpx←竖线←胶囊 100，名字列右界 340，「隐藏任务栏窗口按钮」恢复显示）；齿轮改环形带明孔（FillModeAlternate 外圆−内孔 + 8 齿，pen 2.6）；透视四格旗仅用于标题栏 56 Dpx logo，统计卡 1/规则卡头改正置圆角四格（`DcWin11Logo(..., perspective)`）；宣传卡山峦改 Catmull-Rom 平滑曲线、蓝层 alpha 150→90；横幅旗帜细缝 3/圆角 3/对角双色渐变 + 弧形光带；火箭图标改绕心旋转 45° 的竖直火箭；`WM_NCCALCSIZE` 在 wp=FALSE 时也返回 0，修复首次显示时系统标题栏叠加
- **UI 复评第四轮修正（2026-12-24）**：推广卡高 147 + 半透明白/蓝山峦 + 蓝色水带（clip 圆角）；横幅旗帜居右 73 Dpx、圆角 5、小四格 18、饱和渐变、光带靠旗帜；导航图标/文字左移（26/74）；横幅勾圆 54/27、标题 22、文字左 98；统计卡 tx 76、卡 3/4 数值 16；Win11 logo 改透视四格旗（标题方块圆角 20）；导航铃铛回线稿、四格/竖杠圆角；GAP 18、统计卡 85；背景渐变右下加深；内存 S 曲线、铃铛去顶钮；更新卡 174、齿轮 4.2 笔宽；启发式：标题栏图标 tooltip、关于/托盘页用户化文案、双热键冲突检测
- **UI 复评第三轮修正（2026-12-24）**：标题栏整体放大到 1.47×（TITLE_H 84、logo 56、节距 48、字形 7）；gear/ⓘ 图标区改 22×22 正方形；统计卡 3/4 主次修正（标签常规 14 / 数值加粗 17 深色）；横幅旗帜 cell 38 居中 + 小四格 + 对角光带 + 描边 #A5C6FA；侧栏宣传卡高 168 + 三层白色半透明山峦 + 水带；导航选中蓝条压胶囊左缘；「临时隐藏（快捷键：…）」全角括号；导航铃铛实心化、齿轮/ⓘ 粗笔画；Tab 焦点扩展到全部 8 个页面（各页可交互控件入列）
- **UI 复评修正（2026-12-24，impeccable critique 第二轮）**：概览页内容列限宽 800 Dpx 居中（设计稿 543×1.47）；字阶/图标按 1.35–1.45× 放大；标题栏按钮右对齐（节距 34）；导航实心图标族；统计卡统一为导航（任务栏卡→任务栏管理页，内存卡无箭头）；Tab/Shift+Tab 键盘焦点 + Enter/Space 激活（DrawFocusRect 焦点环）；横幅旗帜裁剪进圆角卡；热键串空格格式（Ctrl + Alt + H）；检查更新文案修正
- **手动添加 + 通配**（窗口规则增强）：「添加」按钮直接输入程序名（无需程序在运行），输入归一化（取路径末段 / 去 .exe / 转小写）；规则键支持尾部 `*` 前缀通配（`league*` 一条覆盖 LeagueClient / LeagueClientUx），匹配命中多条时由首条负责、关闭某条后重应用其余规则保证覆盖不丢
- **功能扩充（2026-12-25）**：① 托盘管理页 Win11 落地（`src/traymgr.cpp`：读写 `HKCU\Control Panel\NotifyIconSettings` 子键的 `ExecutablePath` / `IsPromoted`，列表 + 开关；Win10 仍只显示限制提示）；② 检查更新最小版（`src/update.cpp`：WinINet 读取 ini `[General] UpdateUrl` 纯文本清单首行版本号 → 比较 → 提示；未配置/失败给出说明）；③ 窗口/图标管理页搜索框（真实 EDIT 子控件，Esc 清空、Tab 归还焦点；EN_CHANGE 只触发重绘，文本在 `PagesFilterPoll` 里于重绘开头读取——规避文本未落定时读取为空）、规则行「移除」链接（`WinRemoveRule`：还原窗口 + 清规则与标题过滤）、导入同名规则前确认、图标列表已隐藏置顶；④ 设置页新增：启动不弹主窗口（`StartMinimized`）、诊断日志（`Log` → exe 同目录 `TaskbarManager.log`，`AppendLog`）、条带显示内容（`StripMode` 0=隐藏+内存 / 1=仅隐藏 / 2=仅内存）、打开配置目录；⑤ 快捷键页注册失败行内红字（`g_hkToggleOk/g_hkShowOk`）；⑥ 托盘菜单「打开概览」；面板加「自动隐藏 / 开机自启」快捷开关；⑦ 清理死代码（删 `src/ov_new.inc`、`PaintPlaceholder`、遗留 `IDC_O_ICONS/IDC_O_TASKBAR/IDC_O_TMPHIDE/IDC_O_WINRULES/IDC_O_TRAYMGMT` 分支）；⑧ `run_tests.bat` 统一跑 7 个 `test_*.exe`（先备份 ini、结束后还原）；⑨ `dist/TaskbarManager-v1.0.0.zip` 打包（exe + README）
- **多语言 + 设置扩充（2026-12-25，v1.1.0）**：① 英文界面（`src/l10n.cpp` `Tr()` 查表 `l10n_en.inc`，`[General] Lang`，设置页即时切换；导航/链接宽度/文案按英文加宽或缩短，含任务栏条带与悬浮面板/弹层/托盘菜单）；② 静默检查更新（`[General] CheckUpdateOnStart`，后台线程 1.5 s 后拉清单，有新版本时概览胶囊变「发现新版本 vX」）；③ 全屏应用自动隐藏（`[General] FullscreenHide`，1 s 轮询前台窗口覆盖所在显示器且非桌面/任务栏/本程序 → 自动临时隐藏，退出全屏还原；全屏期间手动切换则本次全屏不再自动隐藏）；④ 深色模式（`[General] DarkMode`，`draw.cpp` 的 `ThemeFill/ThemeText` 双语义色表把浅色设计稿配色映射为深色，绘图基元内部自动套用，直接 GDI 处显式调用；搜索框 EDIT 走 `WM_CTLCOLOREDIT`）；⑤ 设置页重排（7 个开关行 38 Dpx + 顶部「恢复默认」链接：重置设置页偏好，不动热键/规则/隐藏状态）；⑥ 图标管理页「全部隐藏」（`IconsHideAll`：逐个走单图标隐藏）；⑦ 托盘菜单补「设置」「关于」；⑧ 崩溃日志（`CrashHandler` 写 `crash code/addr`）；⑨ 翻译一致性自检 `tools/check_l10n.js`（重复键/漏翻/失效词条，`run_tests.bat` 调用；因源码受 E-SafeNet 加密，只有白名单进程如 node/编译器能读到明文，故用 node 脚本而非 exe）；⑩ 高 DPI 测试钩子 `--dpi <scale>`；⑪ 版本 `v1.1.0`，重新打包 `dist/TaskbarManager-v1.1.0.zip`
- **v1.2.0（2026-12-25）**：① 深色模式三态（浅色 / 深色 / 跟随系统；`WM_SETTINGCHANGE` 重新取色）+ 跟随系统强调色（`[General] AccentFollow`：`draw.cpp` 把品牌蓝系按系统 `AccentColor` 派生，图标基元内部 `Accentize`）；② 全屏自动隐藏三态（0=关 / 1=图标+任务栏 / 2=仅任务栏）+ `SetWinEventHook(EVENT_SYSTEM_FOREGROUND)` 前台切换即时触发（`WM_APP_FS_CHECK`），每秒定时兜底；③ 细粒度开关恢复（概览页任务栏设置卡两行「隐藏桌面图标 / 隐藏任务栏」→ `ApplyHideChoice`，与全屏自动状态互斥接管）；④ 标题过滤支持 `*` 通配（`WildMatchNoCase`，无 `*` 时仍子串匹配）；⑤ 更新清单非 URL 行作为更新说明显示在弹窗；⑥ 首次运行语言跟随系统 UI（ini 无 `Lang` 键）；⑦ 托盘图标左键单击打开主窗口；⑧ 主窗口 `Esc` 收起到托盘、`Ctrl+F` 聚焦搜索框；⑨ 应用内日志查看弹层（末尾 8 KB + 清空，`IDC_S_VIEWLOG` 有日志时改走弹层）；⑩ 设置导出 / 导入（`IniFileFilter`，仅 `[General]`+`[Hotkey]`）与关于页「检查更新 / 打开配置目录」链接；⑪ 代码拆分：`ui_pages.cpp`（~2900 行）→ `ui_kit.h/.cpp`（通用小件与 `CardHeader`/`PageFrame`）、`ui_settings.h/.cpp`（设置页 + 导入导出）、`ui_modals.cpp`（改键 / 标题过滤 / 添加规则 / 日志四个弹层）；⑫ 测试：`test_wintitle.exe wild`（通配过滤）；版本 `v1.2.0` + 重新打包 `dist/TaskbarManager-v1.2.0.zip`

## 3. 核心行为规格（M1）

### 3.1 临时隐藏

- 一键切换 = 宏：桌面图标与任务栏两项同时隐藏；再按 = 两项全部还原
- 细粒度开关可只隐藏其中一项；热键宏随时盖过细粒度状态

### 3.2 还原不变式

1. **退出即还原**：托盘菜单"退出并还原"、设置页退出按钮、X 配置为"退出"时——还原后进程退出
2. **启动清除残留**：程序启动时无条件还原桌面图标与任务栏（兜底崩溃/强杀/关机残留）
3. **关机还原**：收到 `WM_ENDSESSION` 先还原再退出
4. **崩溃兜底**：`SetUnhandledExceptionFilter` 尽力还原；最终保障是第 2 条
5. **explorer 重启**：监听 `TaskbarCreated` 广播消息；若处于任务栏隐藏态则重新隐藏（桌面图标状态持久于注册表，explorer 重启后自动维持，无需处理）
6. 多显示器：任务栏隐藏覆盖 `Shell_TrayWnd` 与全部 `Shell_SecondaryTrayWnd`

### 3.3 主窗口 UI（设计稿：docs/design/ui-reference.png，已按稿落地）

- Win11 风格：全窗浅蓝对角渐变背景 + 白色圆角卡片流；标题栏蓝色水平渐变（左深右浅）+ 白块内 Win11 四格 logo + 绿点「运行中」胶囊 + 圆形齿轮/i 按钮
- 左导航：无独立底色（透出背景渐变）；选中项 = 白色圆角卡片 + 蓝色图标文字 + 左侧蓝条；底部蓝色渐变横幅卡「让桌面更清爽 / 专注更高效」
- 概览页（按稿）：状态横幅（白卡 + 大绿勾/蓝色 i + 右侧半透明旗帜装饰）→ 4 张等宽统计卡一行（隐藏窗口 / 托盘图标已隐藏 / 任务栏 / 内存占用，带 › 箭头，前两张可点击跳页）→ 窗口隐藏规则卡（程序图标 + 规则名 + 过滤副标题 + 绿色「已启用」胶囊 + 行开关，「管理规则 →」跳窗口管理页；仅列开启中的规则）→ 托盘管理卡 / 任务栏设置卡两列（自动隐藏 + 临时隐藏行，支持「收起/展开」）→ 自启动卡 + 「检查更新 v1.0.0」胶囊（点击提示当前版本；在线检查待版本清单源）
- 规则行图标：优先取匹配窗口进程的 exe 图标（缓存），未运行的规则用通用 exe 图标
- GDI 双缓冲自绘；Per-Monitor v2 DPI 感知
- 关闭按钮（X）行为可配置（设置页）：**最小化到托盘**（默认）/ **关闭时退出并还原**
- 改键冲突：弹窗提示，保留原键位

### 3.4 热键

| 热键 | 动作 | 可自定义 |
|---|---|---|
| `Ctrl+Alt+H` | 一键切换（临时隐藏/还原） | 是 |
| `Ctrl+Alt+S` | 打开/聚焦主窗口 | 是 |

`RegisterHotKey` + **低级键盘钩子**双保险实现：本程序钩子后安装即位于钩子链头，匹配按键直接
吞掉并走 `WM_APP` 消息处理（抢在第三方钩子之前）；放行的按键继续走 `WM_HOTKEY` 兜底，两路
互斥不双触发。主窗口最小化/收起后热键仍全局生效。

> **环境背景**：截图/键盘增强类工具（如 PixPin）以低级钩子拦截 `Ctrl+Alt+` 组合键且拦截
> 间歇性（`RegisterHotKey` 成功不代表按键可达）。双保险 + 键位可自定义 + 托盘/UI 入口
> （不经过键盘）三层保证用户始终有可靠入口。

## 4. 非功能指标（初始值，实测后修订）

- 空闲内存 < 10MB
- exe < 1MB
- 空闲 CPU 0%
- 概览页内存数字为 `GetProcessMemoryInfo` 真实测量值

## 5. 平台支持

- **Windows 10 1809+**：开发与实测平台（开发机 Win10）
- **Windows 11**：理论兼容，无实测环境，声明为"理论兼容"；托盘管理（M2）仅 Win11

## 6. 构建

MinGW-w64（`F:\mingw64\bin\g++`，本机已有），静态链接，`-mwindows -municode`，UTF-16 中文资源字符串。产出单文件 `TaskbarManager.exe`，附 `build.bat`。无外部依赖，免安装。
图标资源：`assets/TaskbarManager.ico`（正常态，多尺寸 16–256）与 `assets/TaskbarManager-hidden.ico`（隐藏态红，托盘用 16–48），由 `tools/gen_icon.cpp` 生成；`src/app.rc` 经 `windres` 编译为 `app_res.o` 链接进 exe；窗口类 `hIcon/hIconSm`（任务栏 / Alt+Tab）与托盘两态图标均从资源 `LoadImage`。

## 7. 实现技术路径（备忘）

- 桌面图标：`Progman` → `SHELLDLL_DefView` 发 `WM_COMMAND 0x7402` 切换；当前状态读注册表 `HKCU\...\Explorer\Advanced\HideIcons`，与目标态不符才发 toggle（toggle 用 `PostMessage`，`SendMessage` 会在 explorer 重建桌面视图期间同步阻塞数秒）
- 任务栏：`Shell_TrayWnd` / `Shell_SecondaryTrayWnd` + `SetWindowPos(SWP_HIDEWINDOW/SWP_SHOWWINDOW)` 同步执行；状态用 `IsWindowVisible`；切换前清扫任务栏瞬时 UI 残留（见下条）
- 任务栏瞬时 UI 残留清扫（`SweepTaskbarTransientUI`）：explorer 不会回收被外部 SW_HIDE 的任务栏的瞬时辅助窗——`TaskListThumbnailWnd`（悬停缩略图宿主，滞留后每次悬停叠加预览窗格，屏幕底部"多出窗口"）与 `Shell_LightDismissOverlay`（弹层伴生全屏遮罩，卡死后吃掉任务栏区域鼠标输入，二者互相放大）。每次切换前统一隐藏滞留实例；遮罩层仅在无弹层持焦点时清扫（前台窗口为 `Windows.UI.Core.CoreWindow` 且 DWM cloak=0 才跳过——仅按前台类名会被常驻 CoreWindow 前台残留误触发，仅按 cloak 会被非激活 Toast 误触发）
- 窗口隐藏规则（`wins.cpp`）：规则 = exe（ini `[WinRule]`，开启的才写）+ 可选标题过滤（ini `[WinTitle]`，独立于开关持久化，空 = 全部窗口）；应用 = 对匹配窗口加 `WS_EX_TOOLWINDOW` 并闪隐一次（SW_HIDE→SW_SHOWNA，任务栏按钮在重显时重建）；`SetWinEventHook(EVENT_OBJECT_SHOW)` 自动应用新窗口；内存名单 `g_ruleWins`（exe→我们改过的窗口）用于精确还原，崩溃残留按 exe 兜底枚举还原；导出/导入经文件对话框读写 `[WinRule]`+`[WinTitle]`，导入按 exe 覆盖
- 图标管理页：跨进程 `RemoteBuffer` 读写桌面 `SysListView32`；单图标隐藏 = 移到绝对网格点 `(-136, 原y)`（Win10 对齐网格会拒绝非网格点如 `-32000`，网格列距 76 起点 16）；隐藏即写 ini 恢复数据（崩溃残留由启动还原消费）；图标图形经 `SHGetDesktopFolder` 枚举 + `SHGetFileInfo(SHGFI_PIDL)` 获取
- 全部普通用户权限，无需管理员
