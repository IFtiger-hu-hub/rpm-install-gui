"""User-level XDG/KDE MIME association helpers for `.rpm` files."""

from __future__ import annotations

import os
from pathlib import Path
import shutil
import subprocess

DESKTOP_ID = "rpm-install-gui.desktop"
RPM_MIME_TYPES = ("application/x-rpm", "application/x-redhat-package-manager")


def is_default_rpm_handler() -> bool:
    """Return True if `rpm-install-gui.desktop` is the default handler for `.rpm`."""
    xdg_mime = shutil.which("xdg-mime")
    if not xdg_mime:
        return False
    try:
        proc = subprocess.run(
            [xdg_mime, "query", "default", "application/x-rpm"],
            capture_output=True,
            text=True,
            timeout=5,
        )
    except OSError:
        return False
    return proc.returncode == 0 and proc.stdout.strip() == DESKTOP_ID


def _update_mimeapps_file(file_path: Path, mime_type: str, desktop_id: str) -> None:
    file_path.parent.mkdir(parents=True, exist_ok=True)
    if file_path.exists():
        lines = file_path.read_text(encoding="utf-8", errors="replace").splitlines()
    else:
        lines = []

    prefix = f"{mime_type}="
    new_entry = f"{prefix}{desktop_id}"

    in_default_section = False
    default_header_idx: int | None = None
    updated = False
    result_lines: list[str] = []

    for line in lines:
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            if in_default_section and not updated:
                result_lines.append(new_entry)
                updated = True
            in_default_section = stripped == "[Default Applications]"
            if in_default_section:
                default_header_idx = len(result_lines)
            result_lines.append(line)
            continue

        if in_default_section and stripped.startswith(prefix):
            if not updated:
                result_lines.append(new_entry)
                updated = True
            continue

        result_lines.append(line)

    if not updated:
        if default_header_idx is None:
            if result_lines and result_lines[-1].strip():
                result_lines.append("")
            result_lines.append("[Default Applications]")
            result_lines.append(new_entry)
        else:
            result_lines.append(new_entry)

    file_path.write_text("\n".join(result_lines) + "\n", encoding="utf-8")


def set_as_default_rpm_handler() -> tuple[bool, str]:
    """Register `rpm-install-gui.desktop` as the default double-click handler."""
    config_home = Path(os.environ.get("XDG_CONFIG_HOME") or (Path.home() / ".config"))
    xdg_mime = shutil.which("xdg-mime")

    try:
        if xdg_mime:
            for mime in RPM_MIME_TYPES:
                subprocess.run(
                    [xdg_mime, "default", DESKTOP_ID, mime],
                    capture_output=True,
                    text=True,
                    timeout=10,
                )

        for filename in ("mimeapps.list", "kde-mimeapps.list"):
            target = config_home / filename
            for mime in RPM_MIME_TYPES:
                _update_mimeapps_file(target, mime, DESKTOP_ID)

        kbuild = shutil.which("kbuildsycoca6")
        if kbuild:
            subprocess.run(
                [kbuild, "--noincremental"],
                capture_output=True,
                timeout=15,
            )
    except Exception as exc:
        return False, f"设置默认打开方式失败：{exc}"

    return True, "已将 RPM 软件包安装器设为双击 .rpm 的默认打开方式。"
