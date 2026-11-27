# Changelog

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
