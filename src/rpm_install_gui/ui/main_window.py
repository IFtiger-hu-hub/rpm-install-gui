"""Main PyQt6 dialog window managing inspection, progress, and results."""

from __future__ import annotations

from datetime import datetime
from pathlib import Path
import threading

from PyQt6.QtCore import Qt, QThread, pyqtSignal
from PyQt6.QtGui import QCloseEvent, QDragEnterEvent, QDropEvent, QIcon
from PyQt6.QtWidgets import (
    QApplication,
    QCheckBox,
    QComboBox,
    QDialog,
    QFileDialog,
    QFormLayout,
    QFrame,
    QHBoxLayout,
    QLabel,
    QMessageBox,
    QPlainTextEdit,
    QProgressBar,
    QPushButton,
    QScrollArea,
    QStackedWidget,
    QTabWidget,
    QVBoxLayout,
    QWidget,
)

from rpm_install_gui.core.desktop_integration import (
    is_default_rpm_handler,
    set_as_default_rpm_handler,
)
from rpm_install_gui.core.inspector import RpmInspectError, inspect_rpm
from rpm_install_gui.core.launcher import find_launchable_apps, launch_desktop_app
from rpm_install_gui.core.privilege import run_privileged_install
from rpm_install_gui.models import (
    DesktopAppEntry,
    InstallAction,
    InstallEvent,
    InstallOptions,
    InstallResult,
    PackageInfo,
)
from rpm_install_gui.ui.dialogs import confirm_unsigned_install
from rpm_install_gui.ui.widgets import (
    CollapsibleLogPanel,
    FilterableListTab,
    PackageHeaderCard,
    SignatureBanner,
    load_app_icon,
)


class InspectWorker(QThread):
    """Background thread that inspects local RPM files without blocking UI."""

    finished_ok = pyqtSignal(list)
    failed = pyqtSignal(str)

    def __init__(self, paths: list[Path], parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self._paths = paths

    def run(self) -> None:
        packages: list[PackageInfo] = []
        try:
            for path in self._paths:
                packages.append(inspect_rpm(path))
        except RpmInspectError as exc:
            self.failed.emit(str(exc))
            return
        except Exception as exc:
            self.failed.emit(f"解析 RPM 文件时发生异常：{exc}")
            return
        self.finished_ok.emit(packages)


class InstallWorker(QThread):
    """Background thread running pkexec + zypper installation."""

    event_received = pyqtSignal(object)
    finished_result = pyqtSignal(object)

    def __init__(self, options: InstallOptions, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self._options = options
        self._cancel_event = threading.Event()

    def request_cancel(self) -> None:
        self._cancel_event.set()

    def run(self) -> None:
        result = run_privileged_install(
            self._options,
            on_event=self.event_received.emit,
            cancel_requested=self._cancel_event,
        )
        self.finished_result.emit(result)


class MainWindow(QDialog):
    """Single-window graphical RPM installer."""

    PAGE_EMPTY = 0
    PAGE_INFO = 1
    PAGE_PROGRESS = 2
    PAGE_RESULT = 3

    def __init__(
        self,
        initial_paths: list[Path] | None = None,
        parent: QWidget | None = None,
    ) -> None:
        super().__init__(parent)
        self.setWindowTitle("RPM 软件包安装器")
        self.setWindowIcon(load_app_icon())
        self.setWindowFlags(
            self.windowFlags()
            | Qt.WindowType.WindowMinimizeButtonHint
            | Qt.WindowType.WindowMaximizeButtonHint
        )
        self.resize(700, 580)
        self.setMinimumSize(580, 480)
        self.setAcceptDrops(True)

        self._packages: list[PackageInfo] = []
        self._launchable_apps: list[DesktopAppEntry] = []
        self._inspect_worker: InspectWorker | None = None
        self._install_worker: InstallWorker | None = None
        self._installing = False
        self._default_banner_dismissed = False

        root = QVBoxLayout(self)
        root.setContentsMargins(16, 16, 16, 16)
        root.setSpacing(12)

        self._stack = QStackedWidget()
        root.addWidget(self._stack, 1)

        self._build_empty_page()
        self._build_info_page()
        self._build_progress_page()
        self._build_result_page()

        if initial_paths:
            self.load_packages(initial_paths)
        else:
            self._stack.setCurrentIndex(self.PAGE_EMPTY)

    # ------------------------------------------------------------------ UI setup

    def _build_empty_page(self) -> None:
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.setAlignment(Qt.AlignmentFlag.AlignCenter)
        layout.setSpacing(14)

        icon_lbl = QLabel()
        icon = load_app_icon()
        if not icon.isNull():
            icon_lbl.setPixmap(icon.pixmap(64, 64))
        icon_lbl.setAlignment(Qt.AlignmentFlag.AlignCenter)

        self._empty_status_label = QLabel("请选择要安装的本地 RPM 软件包，或将 .rpm 文件拖入此窗口")
        self._empty_status_label.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self._empty_status_label.setWordWrap(True)

        self._choose_btn = QPushButton("选择 RPM 安装包…")
        self._choose_btn.clicked.connect(self._on_choose_files)

        layout.addWidget(icon_lbl)
        layout.addWidget(self._empty_status_label)
        layout.addWidget(self._choose_btn, 0, Qt.AlignmentFlag.AlignCenter)
        self._stack.addWidget(page)

    def _build_info_page(self) -> None:
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(10)

        # Prompt bar when rpm-install-gui is not yet the default double-click handler
        self._default_bar = QFrame()
        self._default_bar.setObjectName("DefaultHandlerBar")
        self._default_bar.setStyleSheet(
            "#DefaultHandlerBar { background-color: rgba(52, 152, 219, 0.12); "
            "border: 1px solid rgba(52, 152, 219, 0.45); border-radius: 8px; }"
        )
        default_layout = QHBoxLayout(self._default_bar)
        default_layout.setContentsMargins(10, 6, 10, 6)
        default_layout.setSpacing(8)
        self._default_bar_label = QLabel("尚未设为双击 .rpm 的默认打开方式")
        self._set_default_btn = QPushButton("设为默认安装器")
        self._set_default_btn.clicked.connect(self._on_set_default_handler)
        self._dismiss_default_btn = QPushButton("忽略")
        self._dismiss_default_btn.setFlat(True)
        self._dismiss_default_btn.clicked.connect(self._on_dismiss_default_bar)
        default_layout.addWidget(self._default_bar_label, 1)
        default_layout.addWidget(self._set_default_btn)
        default_layout.addWidget(self._dismiss_default_btn)
        self._default_bar.setVisible(False)
        layout.addWidget(self._default_bar)

        # Multi-package selector (hidden when only 1 package is loaded)
        self._multi_bar = QWidget()
        multi_layout = QHBoxLayout(self._multi_bar)
        multi_layout.setContentsMargins(0, 0, 0, 0)
        multi_layout.setSpacing(8)
        self._multi_label = QLabel()
        self._pkg_selector = QComboBox()
        self._pkg_selector.currentIndexChanged.connect(self._on_package_selected)
        multi_layout.addWidget(self._multi_label)
        multi_layout.addWidget(self._pkg_selector, 1)
        self._multi_bar.setVisible(False)
        layout.addWidget(self._multi_bar)

        self._header_card = PackageHeaderCard()
        layout.addWidget(self._header_card)

        self._sig_banner = SignatureBanner()
        layout.addWidget(self._sig_banner)

        self._tabs = QTabWidget()
        layout.addWidget(self._tabs, 1)

        # Tab 1: Overview
        overview_scroll = QScrollArea()
        overview_scroll.setWidgetResizable(True)
        overview_scroll.setFrameShape(QScrollArea.Shape.NoFrame)
        overview_inner = QWidget()
        overview_layout = QVBoxLayout(overview_inner)
        overview_layout.setContentsMargins(8, 8, 8, 8)
        overview_layout.setSpacing(10)

        self._description_box = QPlainTextEdit()
        self._description_box.setReadOnly(True)
        self._description_box.setMinimumHeight(110)
        overview_layout.addWidget(QLabel("软件包说明"))
        overview_layout.addWidget(self._description_box, 1)

        form = QFormLayout()
        form.setLabelAlignment(Qt.AlignmentFlag.AlignRight)
        form.setSpacing(6)
        self._lbl_license = self._make_selectable_label()
        self._lbl_vendor = self._make_selectable_label()
        self._lbl_url = self._make_selectable_label()
        self._lbl_url.setOpenExternalLinks(True)
        self._lbl_build_time = self._make_selectable_label()
        self._lbl_file_size = self._make_selectable_label()
        self._lbl_file_path = self._make_selectable_label()
        self._lbl_file_path.setWordWrap(True)

        form.addRow("许可证：", self._lbl_license)
        form.addRow("维护/厂商：", self._lbl_vendor)
        form.addRow("项目主页：", self._lbl_url)
        form.addRow("构建时间：", self._lbl_build_time)
        form.addRow("安装包大小：", self._lbl_file_size)
        form.addRow("本地路径：", self._lbl_file_path)
        overview_layout.addLayout(form)
        overview_scroll.setWidget(overview_inner)
        self._tabs.addTab(overview_scroll, "概览")

        # Tab 2: Dependencies (searchable)
        self._requires_tab = FilterableListTab(
            placeholder="搜索依赖项（如 libc、libgtk）…",
            empty_text="（无显式依赖）",
        )
        self._tabs.addTab(self._requires_tab, "依赖")

        # Tab 3: File list (searchable)
        self._files_tab = FilterableListTab(
            placeholder="搜索文件路径或文件名（如 .desktop、/usr/bin）…",
            empty_text="（不包含文件）",
        )
        self._tabs.addTab(self._files_tab, "文件清单")

        # Bottom action buttons
        btn_row = QHBoxLayout()
        btn_row.setSpacing(8)
        self._open_other_btn = QPushButton("打开其他包…")
        self._open_other_btn.clicked.connect(self._on_choose_files)

        self._no_refresh_chk = QCheckBox("跳过刷新软件源（更快）")
        self._no_refresh_chk.setToolTip(
            "跳过远程软件源刷新以加快本地包安装；若安装报错提示找不到远端依赖或元数据过期，请取消勾选。"
        )

        self._cancel_btn = QPushButton("取消")
        self._cancel_btn.clicked.connect(self.reject)
        self._install_btn = QPushButton("安装")
        self._install_btn.setDefault(True)
        self._install_btn.clicked.connect(self._on_install_clicked)

        btn_row.addWidget(self._open_other_btn)
        btn_row.addWidget(self._no_refresh_chk)
        btn_row.addStretch(1)
        btn_row.addWidget(self._cancel_btn)
        btn_row.addWidget(self._install_btn)
        layout.addLayout(btn_row)

        self._stack.addWidget(page)

    def _build_progress_page(self) -> None:
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(12)

        self._progress_title = QLabel("正在准备安装…")
        title_font = self._progress_title.font()
        title_font.setPointSize(max(title_font.pointSize() + 2, 12))
        title_font.setBold(True)
        self._progress_title.setFont(title_font)

        self._progress_step = QLabel("等待管理员授权…")
        self._progress_step.setWordWrap(True)

        self._progress_bar = QProgressBar()
        self._progress_bar.setRange(0, 0)

        self._progress_logs = CollapsibleLogPanel()

        layout.addWidget(self._progress_title)
        layout.addWidget(self._progress_step)
        layout.addWidget(self._progress_bar)
        layout.addWidget(self._progress_logs, 1)

        self._stack.addWidget(page)

    def _build_result_page(self) -> None:
        page = QWidget()
        layout = QVBoxLayout(page)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(12)

        top = QHBoxLayout()
        top.setSpacing(12)
        self._result_icon = QLabel()
        self._result_icon.setFixedSize(40, 40)

        title_col = QVBoxLayout()
        self._result_title = QLabel()
        res_font = self._result_title.font()
        res_font.setPointSize(max(res_font.pointSize() + 3, 13))
        res_font.setBold(True)
        self._result_title.setFont(res_font)

        self._result_detail = QLabel()
        self._result_detail.setWordWrap(True)
        self._result_detail.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)

        title_col.addWidget(self._result_title)
        title_col.addWidget(self._result_detail)
        top.addWidget(self._result_icon, 0, Qt.AlignmentFlag.AlignTop)
        top.addLayout(title_col, 1)
        layout.addLayout(top)

        self._result_logs = CollapsibleLogPanel()
        layout.addWidget(self._result_logs, 1)

        btn_row = QHBoxLayout()
        self._copy_err_btn = QPushButton("复制日志")
        self._copy_err_btn.clicked.connect(self._on_copy_result_logs)
        self._retry_btn = QPushButton("返回包信息")
        self._retry_btn.clicked.connect(lambda: self._stack.setCurrentIndex(self.PAGE_INFO))
        self._launch_app_btn = QPushButton("启动应用")
        self._launch_app_btn.setVisible(False)
        self._launch_app_btn.clicked.connect(self._on_launch_app_clicked)
        self._close_btn = QPushButton("关闭")
        self._close_btn.setDefault(True)
        self._close_btn.clicked.connect(self.accept)

        btn_row.addWidget(self._copy_err_btn)
        btn_row.addStretch(1)
        btn_row.addWidget(self._retry_btn)
        btn_row.addWidget(self._launch_app_btn)
        btn_row.addWidget(self._close_btn)
        layout.addLayout(btn_row)

        self._stack.addWidget(page)

    @staticmethod
    def _make_selectable_label() -> QLabel:
        label = QLabel()
        label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        return label

    # ------------------------------------------------------------------ Public API

    @property
    def packages(self) -> list[PackageInfo]:
        """Currently loaded PackageInfo list (useful for testing/inspection)."""
        return list(self._packages)

    def load_packages(self, paths: list[Path]) -> None:
        """Inspect one or more RPM files asynchronously and display info page."""
        if self._installing:
            return
        self._empty_status_label.setText("正在读取 RPM 软件包信息…")
        self._choose_btn.setEnabled(False)
        self._stack.setCurrentIndex(self.PAGE_EMPTY)

        self._inspect_worker = InspectWorker(paths, self)
        self._inspect_worker.finished_ok.connect(self._on_inspect_finished)
        self._inspect_worker.failed.connect(self._on_inspect_failed)
        self._inspect_worker.start()

    # ------------------------------------------------------------------ Slots

    def _on_choose_files(self) -> None:
        selected, _ = QFileDialog.getOpenFileNames(
            self,
            "选择 RPM 软件包",
            str(Path.home()),
            "RPM 软件包 (*.rpm);;所有文件 (*)",
        )
        if selected:
            self.load_packages([Path(p) for p in selected])

    def _refresh_default_handler_bar(self) -> None:
        if self._default_banner_dismissed:
            self._default_bar.setVisible(False)
            return
        self._default_bar.setVisible(not is_default_rpm_handler())

    def _on_set_default_handler(self) -> None:
        ok, message = set_as_default_rpm_handler()
        if ok:
            self._default_bar_label.setText("✓ " + message)
            self._set_default_btn.setVisible(False)
            self._dismiss_default_btn.setText("收起")
        else:
            QMessageBox.warning(self, "设置失败", message)

    def _on_dismiss_default_bar(self) -> None:
        self._default_banner_dismissed = True
        self._default_bar.setVisible(False)

    def _on_inspect_finished(self, packages: list[PackageInfo]) -> None:
        self._choose_btn.setEnabled(True)
        self._empty_status_label.setText("请选择要安装的本地 RPM 软件包，或将 .rpm 文件拖入此窗口")
        self._packages = packages
        if not packages:
            self._stack.setCurrentIndex(self.PAGE_EMPTY)
            return

        self._pkg_selector.blockSignals(True)
        self._pkg_selector.clear()
        for pkg in packages:
            self._pkg_selector.addItem(f"{pkg.name} ({pkg.evr_display})")
        self._pkg_selector.blockSignals(False)

        is_multi = len(packages) > 1
        self._multi_bar.setVisible(is_multi)
        self._multi_label.setText(f"已加载 {len(packages)} 个软件包：")

        self._refresh_default_handler_bar()
        self._render_package(packages[0])
        self._update_primary_button()
        self._stack.setCurrentIndex(self.PAGE_INFO)

    def _on_inspect_failed(self, message: str) -> None:
        self._choose_btn.setEnabled(True)
        self._empty_status_label.setText("请选择要安装的本地 RPM 软件包，或将 .rpm 文件拖入此窗口")
        QMessageBox.critical(self, "无法打开 RPM 软件包", message)
        self._stack.setCurrentIndex(self.PAGE_INFO if self._packages else self.PAGE_EMPTY)

    def _on_package_selected(self, index: int) -> None:
        if 0 <= index < len(self._packages):
            self._render_package(self._packages[index])

    def _render_package(self, pkg: PackageInfo) -> None:
        self._header_card.set_package(pkg)
        self._sig_banner.set_report(pkg.signature)
        self.setWindowTitle(f"{pkg.name} {pkg.evr_display} - RPM 软件包安装器")

        self._description_box.setPlainText(pkg.description or pkg.summary or "（无详细描述）")
        self._lbl_license.setText(pkg.license)
        self._lbl_vendor.setText(pkg.vendor)
        if pkg.url:
            self._lbl_url.setText(f'<a href="{pkg.url}">{pkg.url}</a>')
        else:
            self._lbl_url.setText("无")
        if pkg.build_time:
            dt = datetime.fromtimestamp(pkg.build_time).strftime("%Y-%m-%d %H:%M:%S")
            self._lbl_build_time.setText(dt)
        else:
            self._lbl_build_time.setText("未知")
        self._lbl_file_size.setText(pkg.file_size_display)
        self._lbl_file_path.setText(str(pkg.path))

        self._requires_tab.set_items(pkg.requires)
        self._tabs.setTabText(1, f"依赖 ({len(pkg.requires)})")

        self._files_tab.set_items(pkg.files)
        self._tabs.setTabText(2, f"文件清单 ({len(pkg.files)})")

    def _update_primary_button(self) -> None:
        if any(pkg.signature.is_blocked for pkg in self._packages):
            self._install_btn.setEnabled(False)
            self._install_btn.setText("文件校验失败，无法安装")
            return

        self._install_btn.setEnabled(True)
        if len(self._packages) == 1:
            self._install_btn.setText(self._packages[0].action.button_label)
        else:
            self._install_btn.setText(f"全部安装 ({len(self._packages)})")

    def _on_install_clicked(self) -> None:
        if not self._packages or any(pkg.signature.is_blocked for pkg in self._packages):
            return

        needs_confirm = any(pkg.signature.needs_ignore_confirmation for pkg in self._packages)
        if needs_confirm and not confirm_unsigned_install(self, self._packages):
            return

        options = InstallOptions(
            rpm_paths=[pkg.path for pkg in self._packages],
            allow_unsigned=needs_confirm,
            allow_downgrade=any(pkg.action == InstallAction.DOWNGRADE for pkg in self._packages),
            force_reinstall=any(pkg.action == InstallAction.REINSTALL for pkg in self._packages),
            no_refresh=self._no_refresh_chk.isChecked(),
        )
        self._start_install(options)

    def _start_install(self, options: InstallOptions) -> None:
        self._installing = True
        self._progress_title.setText("正在安装软件包…")
        self._progress_step.setText("等待管理员密码授权…")
        self._progress_bar.setRange(0, 0)
        self._progress_logs.clear()
        self._progress_logs.set_expanded(False)
        self._stack.setCurrentIndex(self.PAGE_PROGRESS)

        self._install_worker = InstallWorker(options, self)
        self._install_worker.event_received.connect(self._on_install_event)
        self._install_worker.finished_result.connect(self._on_install_finished)
        self._install_worker.start()

    def _on_install_event(self, event: InstallEvent) -> None:
        if event.kind == "progress":
            label = f"{event.message}（{event.percent}%）" if event.percent is not None else event.message
            self._progress_step.setText(label)
            if event.percent is not None:
                if self._progress_bar.maximum() == 0:
                    self._progress_bar.setRange(0, 100)
                self._progress_bar.setValue(max(0, min(100, event.percent)))
        elif event.kind == "status":
            self._progress_step.setText(event.message)
        elif event.kind == "summary":
            self._progress_title.setText(event.message)
        elif event.kind in ("log", "error"):
            self._progress_logs.append_line(event.message)

    def _on_install_finished(self, result: InstallResult) -> None:
        self._installing = False
        if result.cancelled:
            self._stack.setCurrentIndex(self.PAGE_INFO)
            return

        self._launchable_apps = []
        self._launch_app_btn.setVisible(False)

        if result.success:
            icon = QIcon.fromTheme("dialog-ok-apply")
            if not icon.isNull():
                self._result_icon.setPixmap(icon.pixmap(36, 36))
            self._result_title.setText("安装成功")
            self._result_detail.setText(result.summary)
            self._result_logs.set_text(result.logs or self._progress_logs.text())
            self._result_logs.set_expanded(False)
            self._retry_btn.setVisible(False)
            self._copy_err_btn.setVisible(False)

            self._launchable_apps = find_launchable_apps(self._packages)
            if self._launchable_apps:
                primary = self._launchable_apps[0]
                self._launch_app_btn.setText(f"启动 {primary.name}")
                self._launch_app_btn.setVisible(True)
        else:
            icon = QIcon.fromTheme("dialog-error")
            if not icon.isNull():
                self._result_icon.setPixmap(icon.pixmap(36, 36))
            self._result_title.setText("安装失败")
            self._result_detail.setText(result.error_reason or result.summary)
            self._result_logs.set_text(result.logs or self._progress_logs.text())
            self._result_logs.set_expanded(True)
            self._retry_btn.setVisible(True)
            self._copy_err_btn.setVisible(True)

        self._stack.setCurrentIndex(self.PAGE_RESULT)

    def _on_launch_app_clicked(self) -> None:
        if not self._launchable_apps:
            return
        if not launch_desktop_app(self._launchable_apps[0]):
            QMessageBox.information(
                self,
                "未能启动应用",
                f"安装已完成，但无法自动拉起 {self._launchable_apps[0].name}，请从系统应用菜单中打开。",
            )

    def _on_copy_result_logs(self) -> None:
        clipboard = QApplication.clipboard()
        if clipboard is not None:
            clipboard.setText(self._result_logs.text())

    # ------------------------------------------------------------------ Qt Events

    def dragEnterEvent(self, event: QDragEnterEvent | None) -> None:
        if event is None or self._installing:
            return
        mime = event.mimeData()
        if mime and mime.hasUrls():
            if any(url.isLocalFile() and url.toLocalFile().lower().endswith(".rpm") for url in mime.urls()):
                event.acceptProposedAction()
                return
        event.ignore()

    def dropEvent(self, event: QDropEvent | None) -> None:
        if event is None or self._installing:
            return
        mime = event.mimeData()
        if not mime or not mime.hasUrls():
            return
        paths = [
            Path(url.toLocalFile())
            for url in mime.urls()
            if url.isLocalFile() and url.toLocalFile().lower().endswith(".rpm")
        ]
        if paths:
            self.load_packages(paths)
            event.acceptProposedAction()

    def closeEvent(self, event: QCloseEvent | None) -> None:
        if event is None:
            return
        if self._installing:
            QMessageBox.information(
                self,
                "正在安装",
                "软件包正在安装中，为避免系统包数据库损坏，请等待安装完成。",
            )
            event.ignore()
            return
        super().closeEvent(event)
