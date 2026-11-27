"""Confirmation dialogs for unsigned or untrusted RPM packages."""

from __future__ import annotations

from PyQt6.QtWidgets import QMessageBox, QWidget

from rpm_install_gui.models import PackageInfo, SignatureLevel


def confirm_unsigned_install(parent: QWidget | None, packages: list[PackageInfo]) -> bool:
    """Ask user to explicitly confirm ignoring missing/unverified RPM signatures.

    Defaults focus to Cancel so accidental Enter presses remain safe.
    """
    flagged = [pkg for pkg in packages if pkg.signature.needs_ignore_confirmation]
    if not flagged:
        return True

    lines: list[str] = []
    for pkg in flagged:
        if pkg.signature.level == SignatureLevel.NOKEY:
            reason = "已签名，但本机未导入对应的 GPG 公钥"
        elif pkg.signature.level == SignatureLevel.UNSIGNED:
            reason = "未进行 GPG 签名"
        else:
            reason = "签名状态未能验证"
        lines.append(f"• {pkg.name} ({pkg.evr_display})：{reason}")

    box = QMessageBox(parent)
    box.setIcon(QMessageBox.Icon.Warning)
    box.setWindowTitle("未验证签名提醒")
    box.setText("以下 RPM 安装包未签名或签名公钥未受信任，是否忽略签名并继续安装？")
    box.setInformativeText(
        "\n".join(lines)
        + "\n\n未验证的软件包无法确认发布者身份。仅当你信任该软件包的来源时再继续安装。"
    )

    proceed_btn = box.addButton("忽略签名并继续", QMessageBox.ButtonRole.AcceptRole)
    cancel_btn = box.addButton("取消", QMessageBox.ButtonRole.RejectRole)
    box.setDefaultButton(cancel_btn)
    box.setEscapeButton(cancel_btn)

    box.exec()
    return box.clickedButton() is proceed_btn
