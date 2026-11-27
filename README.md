# rpm-install-gui

> Graphical local RPM package installer for openSUSE (KDE Plasma / XDG) — built with Python 3, PyQt6, `zypper`, and `pkexec`.

面向 openSUSE 桌面的图形化本地 `.rpm` 安装器。在文件管理器中**双击或右键** `.rpm` 文件即可弹出包信息对话框，离线完成元数据解析、版本对比与 GPG 签名分级校验（支持显式确认后忽略未签名包），通过系统原生 `pkexec` 密码框授权后调用 `zypper` 自动解决依赖并可视化展示安装进度与日志。

---

## 核心亮点

- **无提权本地预检**：以普通用户权限读取包名、版本（含升级/降级前后对比 `旧版本 → 新版本`）、架构、安装体积、简介、许可证、厂商、依赖列表与文件清单。
- **四级签名与完整性校验**：
  - `TRUSTED`（绿色）：GPG 签名与 SHA256 摘要全部通过。
  - `NOKEY`（黄色）：包已签名但本机未导入公钥，点击安装时二次确认可忽略。
  - `UNSIGNED`（黄色）：包未签名但文件摘要完整，点击安装时二次确认可忽略。
  - `CORRUPTED`（红色）：摘要或签名校验失败，自动禁止安装。
  - 支持在横幅内展开查看逐行校验细节。
- **最小权限边界**：GUI 全程无 root；仅在确认安装后通过 `pkexec` 唤起系统密码框（支持指纹），只提权纯标准库编写、带路径与 `\xed\xab\xee\xdb` 魔数白名单校验的受控脚本 [helper.py](src/rpm_install_gui/core/helper.py)，配合 Polkit 策略精确锁定执行路径。
- **清晰进度与干净日志**：增量解析 `zypper --non-interactive --xmlout`，带单调去抖平滑进度条与纯文本可读日志（不直接暴露原始 XML）；提供「跳过刷新软件源（更快）」选项以加速离线/本地单包安装。
- **即装即用体验**：依赖与文件清单支持实时搜索过滤；安装完成后自动识别包内 `.desktop` 入口，可在结果页一键点击**「启动应用」**。
- **原生桌面集成**：安装 RPM 后系统级自带 KDE Dolphin 右键服务菜单、应用图标与 Polkit 中文提示；界面内提供一键设为双击 `.rpm` 默认打开方式。

---

## 安装方式

### 方式一：安装 RPM 包（推荐）

从 [GitHub Releases](https://github.com/IFtiger-hu-hub/rpm-install-gui/releases) 下载最新的 `rpm-install-gui-*.noarch.rpm`：

```bash
sudo zypper in ./rpm-install-gui-0.2.0-1.noarch.rpm
```

安装完成后即自动注册：
- 系统命令：`rpm-install-gui`
- KDE Dolphin 右键菜单：**「使用 RPM 软件包安装器安装」**
- XDG 应用入口与 SVG 图标
- Polkit 中文密码框策略（`/usr/share/polkit-1/actions/org.rpm-install-gui.policy`）

如需将本程序设为双击 `.rpm` 文件的**默认打开方式**，可以：
- 打开任意 `.rpm` 后点击顶部提示条的**「设为默认安装器」**，或
- 在终端执行一次：
  ```bash
  rpm-install-gui --set-default
  ```

### 方式二：从源码本地构建 RPM

需要 `rpm-build`（`sudo zypper in rpm-build`）：

```bash
git clone https://github.com/IFtiger-hu-hub/rpm-install-gui.git
cd rpm-install-gui
./scripts/build-rpm.sh
# 生成的包位于 dist/rpm-install-gui-0.2.0-1.noarch.rpm
```

### 方式三：用户态免 root 安装（开发调试）

```bash
./scripts/install.sh
# 卸载：
./scripts/uninstall.sh
```

---

## 项目结构

```text
rpm-install-gui/
├── assets/rpm-install-gui.svg               # 品牌矢量图标
├── desktop/                                 # .desktop、Dolphin 右键菜单与 Polkit 模板
├── packaging/rpm-install-gui.spec           # openSUSE noarch RPM 打包规范
├── scripts/
│   ├── build-rpm.sh                         # 一键打包 RPM 到 dist/
│   ├── install.sh                           # 用户态部署与关联脚本
│   └── uninstall.sh                         # 用户态卸载脚本
├── src/rpm_install_gui/
│   ├── main.py                              # CLI 与应用入口
│   ├── models.py                            # 领域数据模型
│   ├── core/
│   │   ├── inspector.py                     # rpm 元数据与已安装版本比对
│   │   ├── signature.py                     # rpm -K -v 签名与摘要分级
│   │   ├── privilege.py                     # pkexec 提权与流式事件桥接
│   │   ├── helper.py                        # 受控 root 执行入口（纯标准库）
│   │   ├── launcher.py                      # 安装后 .desktop 应用发现与启动
│   │   └── desktop_integration.py           # MIME 默认关联查询与注册
│   ├── backends/
│   │   ├── base.py                          # 包管理器后端抽象
│   │   └── zypper.py                        # zypper --xmlout 解析与错误诊断
│   └── ui/
│       ├── main_window.py                   # 单窗口四态对话框
│       ├── widgets.py                       # 签名横幅、包头卡片、搜索清单、折叠日志
│       └── dialogs.py                       # 未签名二次确认弹窗
└── tests/                                   # unittest 单元测试与 UI 冒烟测试
```

---

## 开发与测试

```bash
# 运行全部单元测试与 offscreen UI 冒烟测试
PYTHONPATH=src python3 -m unittest discover -s tests -v

# 直接从源码启动 GUI
PYTHONPATH=src python3 -m rpm_install_gui.main [path/to/package.rpm]
```

## License

[MIT](LICENSE)
