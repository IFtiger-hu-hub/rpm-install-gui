# Changelog

## [0.2.0] - 2026-11-28

### Added
- 标准 openSUSE `.noarch.rpm` 打包规范（`packaging/rpm-install-gui.spec`）及构建脚本（`scripts/build-rpm.sh`），安装后自动注册 KDE Dolphin 右键菜单、XDG 应用入口、原创 SVG 图标与 Polkit 中文认证策略。
- 原创品牌矢量图标 `assets/rpm-install-gui.svg`。
- 安装完成后自动探测 `.desktop` 入口，支持在结果页一键点击「启动 <应用名>」。
- 「依赖」与「文件清单」标签页新增实时搜索过滤框与计数显示。
- 新增「跳过刷新软件源（更快）」可选开关（传递 `zypper --no-refresh`）。
- 签名横幅新增可展开的「校验详情」，包头卡片支持显示升级/降级版本对比箭头（`旧版本 → 新版本`）。
- 新增一键「设为双击 `.rpm` 默认安装器」引导栏及 `--set-default` CLI 参数。
- 开源基础设施：`LICENSE`（MIT）、GitHub Actions CI/CD（测试与 openSUSE Tumbleweed 容器自动构建 RPM）。

### Fixed
- 结果页与进度页日志全面转为干净可读文本，不再直接暴露原始 `<stream>` XML 标签。
- 修复 `zypper --xmlout` 同一安装阶段内进度百分比偶发回跳到 `0%` 的抖动问题。
- 补充中文与英文阶段文案识别（刷新服务、刷新软件源、检索安装包、检查文件冲突、运行事务后脚本）。

## [0.1.0] - 2026-11-28

### Added
- 初始版本：基于 Python 3 + PyQt6 + `rpm` + `zypper` + `pkexec` 的可视化本地 RPM 安装器。
