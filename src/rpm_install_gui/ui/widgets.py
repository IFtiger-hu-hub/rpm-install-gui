"""Reusable PyQt6 UI widgets for rpm-install-gui."""

from __future__ import annotations

from pathlib import Path

from PyQt6.QtCore import Qt
from PyQt6.QtGui import QFont, QIcon
from PyQt6.QtWidgets import (
    QApplication,
    QFrame,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QListWidget,
    QPlainTextEdit,
    QPushButton,
    QSizePolicy,
    QVBoxLayout,
    QWidget,
)

from rpm_install_gui.models import InstallAction, PackageInfo, SignatureLevel, SignatureReport

_BANNER_STYLES: dict[SignatureLevel, tuple[str, str, str, str]] = {
    SignatureLevel.TRUSTED: (
        "dialog-ok-apply",
        "签名已验证",
        "rgba(39, 174, 96, 0.14)",
        "rgba(39, 174, 96, 0.55)",
    ),
    SignatureLevel.NOKEY: (
        "dialog-warning",
        "缺少本地签名公钥（可忽略）",
        "rgba(243, 156, 18, 0.16)",
        "rgba(243, 156, 18, 0.65)",
    ),
    SignatureLevel.UNSIGNED: (
        "dialog-warning",
        "软件包未签名（可忽略）",
        "rgba(243, 156, 18, 0.16)",
        "rgba(243, 156, 18, 0.65)",
    ),
    SignatureLevel.UNKNOWN: (
        "dialog-warning",
        "签名状态未明（需确认）",
        "rgba(243, 156, 18, 0.16)",
        "rgba(243, 156, 18, 0.65)",
    ),
    SignatureLevel.CORRUPTED: (
        "dialog-error",
        "校验失败：文件可能损坏或被篡改",
        "rgba(231, 76, 60, 0.16)",
        "rgba(231, 76, 60, 0.72)",
    ),
}

_ACTION_COLORS: dict[InstallAction, tuple[str, str]] = {
    InstallAction.INSTALL: ("rgba(52, 152, 219, 0.18)", "rgba(52, 152, 219, 0.65)"),
    InstallAction.UPGRADE: ("rgba(39, 174, 96, 0.18)", "rgba(39, 174, 96, 0.65)"),
    InstallAction.REINSTALL: ("rgba(149, 165, 166, 0.20)", "rgba(149, 165, 166, 0.65)"),
    InstallAction.DOWNGRADE: ("rgba(243, 156, 18, 0.20)", "rgba(243, 156, 18, 0.70)"),
}


def load_app_icon() -> QIcon:
    """Resolve brand icon from theme, user icons, repo assets, or system fallback."""
    themed = QIcon.fromTheme("rpm-install-gui")
    if not themed.isNull():
        return themed

    candidates = [
        Path("/usr/share/icons/hicolor/scalable/apps/rpm-install-gui.svg"),
        Path.home() / ".local/share/icons/hicolor/scalable/apps/rpm-install-gui.svg",
        Path(__file__).resolve().parents[3] / "assets" / "rpm-install-gui.svg",
    ]
    for path in candidates:
        if path.is_file():
            icon = QIcon(str(path))
            if not icon.isNull():
                return icon

    return QIcon.fromTheme("package-x-generic")


class SignatureBanner(QFrame):
    """Status banner displaying RPM signature outcome with expandable check details."""

    def __init__(self, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self.setObjectName("SignatureBanner")
        self.setFrameShape(QFrame.Shape.StyledPanel)

        outer = QVBoxLayout(self)
        outer.setContentsMargins(12, 10, 12, 10)
        outer.setSpacing(6)

        top_row = QHBoxLayout()
        top_row.setSpacing(10)

        self._icon_label = QLabel()
        self._icon_label.setFixedSize(24, 24)
        self._icon_label.setAlignment(Qt.AlignmentFlag.AlignTop | Qt.AlignmentFlag.AlignHCenter)
        top_row.addWidget(self._icon_label, 0, Qt.AlignmentFlag.AlignTop)

        text_col = QVBoxLayout()
        text_col.setSpacing(2)

        self._title_label = QLabel()
        title_font = self._title_label.font()
        title_font.setBold(True)
        self._title_label.setFont(title_font)
        self._title_label.setWordWrap(True)

        self._desc_label = QLabel()
        self._desc_label.setWordWrap(True)
        self._desc_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)

        text_col.addWidget(self._title_label)
        text_col.addWidget(self._desc_label)
        top_row.addLayout(text_col, 1)

        self._details_btn = QPushButton("▸ 校验详情")
        self._details_btn.setFlat(True)
        self._details_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self._details_btn.clicked.connect(self._toggle_details)
        top_row.addWidget(self._details_btn, 0, Qt.AlignmentFlag.AlignTop)
        outer.addLayout(top_row)

        self._details_box = QPlainTextEdit()
        self._details_box.setReadOnly(True)
        self._details_box.setVisible(False)
        self._details_box.setMaximumHeight(96)
        mono = QFont("monospace")
        mono.setStyleHint(QFont.StyleHint.Monospace)
        self._details_box.setFont(mono)
        outer.addWidget(self._details_box)

        self._details_expanded = False

    def set_report(self, report: SignatureReport) -> None:
        """Update banner icon, colors, summary, and expandable detail lines."""
        icon_name, title, bg, border = _BANNER_STYLES[report.level]
        icon = QIcon.fromTheme(icon_name)
        if not icon.isNull():
            self._icon_label.setPixmap(icon.pixmap(22, 22))
        else:
            self._icon_label.clear()

        self._title_label.setText(title)
        self._desc_label.setText(report.summary)
        self._details_box.setPlainText("\n".join(report.details) if report.details else report.raw_output)
        self._details_btn.setVisible(bool(report.details or report.raw_output))
        self.set_details_expanded(False)
        self.setStyleSheet(
            f"#SignatureBanner {{ background-color: {bg}; border: 1px solid {border}; border-radius: 8px; }}"
        )

    def set_details_expanded(self, expanded: bool) -> None:
        self._details_expanded = expanded
        self._details_box.setVisible(expanded)
        self._details_btn.setText("▾ 收起详情" if expanded else "▸ 校验详情")

    def _toggle_details(self) -> None:
        self.set_details_expanded(not self._details_expanded)


class PackageHeaderCard(QFrame):
    """Header card showing package icon, name, version transition, arch, and badge."""

    def __init__(self, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self.setObjectName("PackageHeaderCard")
        self.setFrameShape(QFrame.Shape.StyledPanel)
        self.setStyleSheet(
            "#PackageHeaderCard { background-color: rgba(128, 128, 128, 0.08); "
            "border: 1px solid rgba(128, 128, 128, 0.22); border-radius: 10px; }"
        )

        root = QHBoxLayout(self)
        root.setContentsMargins(14, 12, 14, 12)
        root.setSpacing(14)

        self._icon_label = QLabel()
        self._icon_label.setFixedSize(48, 48)
        pkg_icon = load_app_icon()
        if not pkg_icon.isNull():
            self._icon_label.setPixmap(pkg_icon.pixmap(48, 48))
        root.addWidget(self._icon_label, 0, Qt.AlignmentFlag.AlignVCenter)

        info_col = QVBoxLayout()
        info_col.setSpacing(4)

        top_row = QHBoxLayout()
        top_row.setSpacing(8)

        self._name_label = QLabel()
        name_font = self._name_label.font()
        name_font.setPointSize(max(name_font.pointSize() + 3, 13))
        name_font.setBold(True)
        self._name_label.setFont(name_font)
        self._name_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)

        self._badge_label = QLabel()
        self._badge_label.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)

        top_row.addWidget(self._name_label, 1)
        top_row.addWidget(self._badge_label, 0, Qt.AlignmentFlag.AlignRight)

        self._meta_label = QLabel()
        self._meta_label.setWordWrap(True)
        self._meta_label.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)

        self._summary_label = QLabel()
        self._summary_label.setWordWrap(True)

        info_col.addLayout(top_row)
        info_col.addWidget(self._meta_label)
        info_col.addWidget(self._summary_label)
        root.addLayout(info_col, 1)

    def set_package(self, pkg: PackageInfo) -> None:
        """Populate card fields with inspected PackageInfo."""
        self._name_label.setText(pkg.name)

        if pkg.installed_evr and pkg.action in (InstallAction.UPGRADE, InstallAction.DOWNGRADE):
            version_text = f"版本：{pkg.installed_evr} → {pkg.evr_display}"
        elif pkg.installed_evr and pkg.action == InstallAction.REINSTALL:
            version_text = f"版本：{pkg.evr_display}（本机已安装）"
        else:
            version_text = f"版本：{pkg.evr_display}"

        meta_parts = [
            version_text,
            f"架构：{pkg.arch}",
            f"安装大小：{pkg.installed_size_display}",
        ]
        self._meta_label.setText("  ·  ".join(meta_parts))
        self._summary_label.setText(pkg.summary or "（无简介）")

        bg, border = _ACTION_COLORS[pkg.action]
        self._badge_label.setText(pkg.action.badge_label)
        self._badge_label.setStyleSheet(
            f"padding: 2px 8px; border-radius: 6px; background-color: {bg}; border: 1px solid {border};"
        )


class FilterableListTab(QWidget):
    """Searchable list view used for RPM dependencies and file manifests."""

    def __init__(self, placeholder: str, empty_text: str, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self._empty_text = empty_text
        self._items: list[str] = []

        layout = QVBoxLayout(self)
        layout.setContentsMargins(6, 6, 6, 6)
        layout.setSpacing(6)

        bar = QHBoxLayout()
        bar.setSpacing(8)
        self._search_input = QLineEdit()
        self._search_input.setPlaceholderText(placeholder)
        self._search_input.setClearButtonEnabled(True)
        self._search_input.textChanged.connect(self._apply_filter)

        self._count_label = QLabel("0 项")
        bar.addWidget(self._search_input, 1)
        bar.addWidget(self._count_label)
        layout.addLayout(bar)

        self._list_widget = QListWidget()
        layout.addWidget(self._list_widget, 1)

    def set_items(self, items: list[str]) -> None:
        """Replace backing item list and reset active filter."""
        self._items = list(items)
        self._search_input.clear()
        self._apply_filter("")

    def visible_count(self) -> int:
        return self._list_widget.count()

    def _apply_filter(self, query: str) -> None:
        needle = query.strip().lower()
        self._list_widget.clear()
        if not self._items:
            self._list_widget.addItem(self._empty_text)
            self._count_label.setText("0 项")
            return

        if needle:
            filtered = [item for item in self._items if needle in item.lower()]
            self._list_widget.addItems(filtered)
            self._count_label.setText(f"匹配 {len(filtered)} / {len(self._items)} 项")
        else:
            self._list_widget.addItems(self._items)
            self._count_label.setText(f"共 {len(self._items)} 项")


class CollapsibleLogPanel(QWidget):
    """Expandable monospace log viewer with copy-to-clipboard button."""

    def __init__(self, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        root = QVBoxLayout(self)
        root.setContentsMargins(0, 0, 0, 0)
        root.setSpacing(6)

        header = QHBoxLayout()
        header.setContentsMargins(0, 0, 0, 0)

        self._toggle_btn = QPushButton("▸ 查看详细日志")
        self._toggle_btn.setFlat(True)
        self._toggle_btn.setCursor(Qt.CursorShape.PointingHandCursor)
        self._toggle_btn.clicked.connect(self._on_toggle)

        self._copy_btn = QPushButton("复制日志")
        self._copy_btn.setVisible(False)
        self._copy_btn.clicked.connect(self._on_copy)

        header.addWidget(self._toggle_btn, 0, Qt.AlignmentFlag.AlignLeft)
        header.addStretch(1)
        header.addWidget(self._copy_btn, 0, Qt.AlignmentFlag.AlignRight)
        root.addLayout(header)

        self._editor = QPlainTextEdit()
        self._editor.setReadOnly(True)
        self._editor.setVisible(False)
        self._editor.setMinimumHeight(170)
        mono = QFont("monospace")
        mono.setStyleHint(QFont.StyleHint.Monospace)
        self._editor.setFont(mono)
        root.addWidget(self._editor, 1)

        self._expanded = False

    def set_expanded(self, expanded: bool) -> None:
        """Show or hide the log text area."""
        self._expanded = expanded
        self._editor.setVisible(expanded)
        self._copy_btn.setVisible(expanded)
        self._toggle_btn.setText("▾ 收起详细日志" if expanded else "▸ 查看详细日志")

    def clear(self) -> None:
        """Clear accumulated log lines."""
        self._editor.clear()

    def append_line(self, line: str) -> None:
        """Append one line and keep scrollbar pinned to the bottom."""
        if not line:
            return
        self._editor.appendPlainText(line.rstrip("\r\n"))

    def set_text(self, text: str) -> None:
        """Replace log content with full text."""
        self._editor.setPlainText(text)

    def text(self) -> str:
        """Return full log text."""
        return self._editor.toPlainText()

    def _on_toggle(self) -> None:
        self.set_expanded(not self._expanded)

    def _on_copy(self) -> None:
        clipboard = QApplication.clipboard()
        if clipboard is not None:
            clipboard.setText(self._editor.toPlainText())
