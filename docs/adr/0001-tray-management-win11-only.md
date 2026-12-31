# 托盘管理仅 Windows 11 支持

独立控制外部程序的托盘图标显示/隐藏，本工具仅支持 Windows 11（读写 `HKCU\Control Panel\NotifyIconSettings` 注册表键）；Windows 10 上该功能明确声明"此功能需要 Windows 11"，不做降级实现。

## Considered Options

- **Win10 硬解 `TrayNotify` 二进制 blob**（`HKCU\Software\Classes\Local Settings\...\TrayNotify`）：被否决。该存储无官方 API、格式不透明，随系统更新随时碎裂，维护成本不可控。
- **砍掉托盘管理功能**：被否决。Win11 用户有真实价值，且功能域已进入产品设计。
- **仅 Win11 支持（采纳）**：官方 API、稳定、成本可控。

## Consequences

- Win10 用户（含开发主力机）无法使用托盘管理；UI 需按平台诚实声明能力。
- 全程序其余功能（临时隐藏、细粒度开关、热键、自启等）仍兼容 Win10 1809+。
