# Changelog

## [0.4.1] - 2026-11-28

### Fixed
- 修复真实 `zypper --xmlout` 把冲突问题与方案列表放在 `<prompt><description>` 内导致黄色框展示不完整且单选按钮未显示完整方案描述的问题。
- 优化「依赖关系冲突」弹窗布局：黄色警告框改用自适应高度的可滚动文本区域防止截断，下方单选方案文字支持自动换行以完整显示长包名。

## [0.4.0] - 2026-11-28

### Added
- **交互式依赖冲突解决方案弹窗**：当安装跨发行版或存在依赖冲突的 RPM（如 Fedora `.fc44` 包在 openSUSE 上提示找不到某个字体/库包名）时，不再直接报错退出，而是弹出原生 Qt6「依赖关系冲突」决策对话框，列出所有方案（例如「不安装」或「通过忽略一些依赖关系来断开软件包」），用户选定忽略后其余正常依赖仍由 `zypper` 自动补齐。
- **纯 C++20 PTY 桥接模式**：`rpm-install-gui-helper` 新增 `--interactive` 参数，通过 POSIX `openpty`（无回显、`ONLCR` 关闭）承载 `zypper --xmlout` 交互会话，继续保持零 Qt 依赖。
- **支持全部 `zypper` XML 交互提示**：自动确认标准摘要询问（`prompt id="0"`），对依赖冲突、文件冲突、GPG 密钥信任、PackageKit 占锁等提示均提供可视化选择界面。

## [0.3.0] - 2026-11-28

### Changed
- **全面重构为 C++20 + Qt6 Widgets 原生架构**：彻底替换 Python + PyQt6 实现，大幅降低内存占用（共享 KDE/Qt6 系统内存页）并实现毫秒级冷启动。
- **零 Qt 依赖的纯 C++20 提权辅助程序**：`rpm-install-gui-helper` 仅链接标准库与 POSIX `execv`，启动更快、攻击面更小，Polkit 策略精确锁定 `/usr/libexec/rpm-install-gui/rpm-install-gui-helper`。
- **原生异步 Qt 事件驱动**：使用 `QProcess` 异步流式读取 `zypper --xmlout`，配合基于 `QXmlStreamReader` 状态机的增量解析器与 `QStringDecoder(Utf8)`，跨块 UTF-8 与 XML 解析零丢失、零额外锁开销。
- **架构型 RPM 打包与 QtTest 测试套件**：`packaging/rpm-install-gui.spec` 切换为 CMake + Ninja 原生编译并通过 6 组 `QtTest` / `CTest` 测试。

## [0.2.0] - 2026-11-28

### Added
- 标准 openSUSE RPM 打包规范、原创矢量图标 `assets/rpm-install-gui.svg`、安装后一键「启动应用」、依赖/文件清单搜索过滤、「跳过刷新软件源（更快）」、校验详情展开、默认打开方式引导与 CI/CD。

### Fixed
- 修复结果页日志显示原始 XML、进度百分比回跳 `0%`、以及部分中文阶段文案缺失问题。

## [0.1.0] - 2026-11-28

### Added
- 初始版本。
