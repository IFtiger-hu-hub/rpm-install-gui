# rpm-install-gui

> Native C++20 + Qt6 Widgets graphical local RPM package installer for openSUSE (KDE Plasma / XDG).

面向 openSUSE 桌面的原生 **C++20 + Qt6 Widgets** 图形化 `.rpm` 安装器。在 KDE Plasma 下共享系统 Qt6 库，冷启动极快、内存占用极低。双击或右键 `.rpm` 文件即可弹出信息对话框，离线完成元数据解析、版本对比与 GPG 签名分级校验（支持显式确认后忽略未签名包），通过系统原生 `pkexec` 密码框授权后调用 `zypper` 自动解决依赖并可视化展示安装进度与日志。

---

## 核心亮点

- **原生 C++20 + Qt6 极致轻量**：
  - GUI 主程序 `rpm-install-gui` 直接共享 KDE Plasma 常驻的 `libQt6*` 与 Breeze 主题内存页，瞬时冷启动。
  - 提权辅助程序 `rpm-install-gui-helper` **零 Qt 依赖**（纯 C++20 标准库 + `execv`），体积精简、启动迅速。
- **无提权本地预检**：普通用户权限读取包名、版本（含升级/降级对比 `旧版本 → 新版本`）、架构、体积、简介、许可证、厂商、依赖与文件清单。
- **四级签名与完整性校验**：
  - `TRUSTED`（绿色）：GPG 签名与 SHA256 摘要全部通过。
  - `NOKEY`（黄色）：包已签名但本机未导入公钥，点击安装时二次确认可忽略。
  - `UNSIGNED`（黄色）：包未签名但文件摘要完整，点击安装时二次确认可忽略。
  - `CORRUPTED`（红色）：摘要或签名校验失败，自动禁止安装。
  - 横幅支持一键展开「校验详情」。
- **干净可读日志 & 平滑进度**：基于 `QXmlStreamReader` 状态机增量解析 `zypper --xmlout`，同阶段进度单调去抖不回跳；日志仅呈现干净中文文本，绝不暴露原始 XML；支持「跳过刷新软件源（更快）」选项。
- **即装即用体验**：依赖与文件清单支持实时搜索过滤；安装成功后自动识别 `.desktop` 入口并在结果页提供一键**「启动应用」**按钮。
- **交互式依赖冲突解决**：当安装跨发行版 RPM（例如 Fedora `.fc44` 包因依赖命名差异提示缺少某个字体或库）时，通过 PTY 桥接解析 `zypper --xmlout` 的 `<prompt>` 协议并弹出原生「依赖关系冲突」决策框，允许选择忽略该缺失依赖继续安装，同时仍由 `zypper` 自动安装其余正常依赖。
- **原生桌面集成**：安装 RPM 后自动注册 KDE Dolphin 右键服务菜单、应用图标与 Polkit 中文认证策略；界面内支持一键设为双击 `.rpm` 默认打开方式。

---

## 安装方式

### 方式一：安装 RPM 包（推荐）

从 [GitHub Releases](https://github.com/IFtiger-hu-hub/rpm-install-gui/releases) 下载对应架构的 `rpm-install-gui-*.rpm`：

```bash
sudo zypper in ./rpm-install-gui-0.4.1-1.x86_64.rpm
```

安装完成后即自动注册：
- 系统命令：`rpm-install-gui`
- 受控提权 helper：`/usr/libexec/rpm-install-gui/rpm-install-gui-helper`
- KDE Dolphin 右键菜单：**「使用 RPM 软件包安装器安装」**
- XDG 应用入口与 SVG 图标
- Polkit 中文密码框策略（`/usr/share/polkit-1/actions/org.rpm-install-gui.policy`）

设为双击 `.rpm` 默认打开方式：点击界面顶部提示条的**「设为默认安装器」**，或执行：

```bash
rpm-install-gui --set-default
```

### 方式二：从源码本地编译并打包 RPM

构建依赖（openSUSE Tumbleweed）：

```bash
sudo zypper in cmake ninja gcc-c++ qt6-core-devel qt6-gui-devel qt6-widgets-devel qt6-test-devel rpm-build
```

打包 RPM：

```bash
git clone https://github.com/IFtiger-hu-hub/rpm-install-gui.git
cd rpm-install-gui
./scripts/build-rpm.sh
# 生成的包位于 dist/rpm-install-gui-0.4.1-1.x86_64.rpm
```

### 方式三：用户态编译安装（仅限未开启 SELinux 的开发调试）

> 注意：openSUSE Tumbleweed 默认开启 SELinux (`enforcing`)，`pkexec` 会拒绝执行 `~/.local/libexec/` 下的二进制（`Permission denied`）。生产使用请优先通过上方**方式一/方式二**安装 RPM 包到 `/usr`。

```bash
./scripts/install.sh
# 卸载：
./scripts/uninstall.sh
```

---

## 项目结构

```text
rpm-install-gui/
├── CMakeLists.txt                           # C++20 + Qt6 构建与 CTest 配置
├── assets/
│   ├── rpm-install-gui.svg                  # 品牌矢量图标
│   └── resources.qrc                        # Qt 内嵌资源
├── desktop/                                 # .desktop、Dolphin 右键菜单与 Polkit 模板
├── packaging/rpm-install-gui.spec           # openSUSE 原生 RPM 打包规范
├── scripts/
│   ├── build-rpm.sh                         # 一键打包 RPM 到 dist/
│   ├── install.sh                           # 用户态编译与桌面关联脚本
│   └── uninstall.sh                         # 用户态卸载脚本
├── src/
│   ├── main.cpp                             # CLI 与 GUI 入口
│   ├── helper/                              # 纯 C++20 受控 root helper（零 Qt 依赖）
│   ├── core/                                # Qt6Core：解析、签名校验、XML 状态机、提权、启动器
│   └── ui/                                  # Qt6Widgets：主对话框、横幅、搜索列表、确认弹窗
└── tests/                                   # QtTest / CTest 单元测试与 offscreen UI 冒烟测试
```

---

## 开发与测试

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

## License

[MIT](LICENSE)
