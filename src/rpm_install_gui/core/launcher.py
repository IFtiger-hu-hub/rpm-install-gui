"""Discover and launch desktop applications installed by RPM packages."""

from __future__ import annotations

import configparser
import os
from pathlib import Path
import shutil
import subprocess

from rpm_install_gui.models import DesktopAppEntry, PackageInfo

_APPLICATIONS_PREFIX = "/usr/share/applications/"


def parse_desktop_file(desktop_path: Path) -> DesktopAppEntry | None:
    """Parse a `.desktop` file and return DesktopAppEntry if user-launchable."""
    if not desktop_path.is_file():
        return None

    parser = configparser.ConfigParser(interpolation=None)
    try:
        parser.read(desktop_path, encoding="utf-8")
    except (configparser.Error, OSError):
        return None

    if not parser.has_section("Desktop Entry"):
        return None

    section = parser["Desktop Entry"]
    if section.get("Type", "").strip() != "Application":
        return None
    if section.get("NoDisplay", "").strip().lower() == "true":
        return None
    if section.get("Hidden", "").strip().lower() == "true":
        return None
    if not section.get("Exec", "").strip():
        return None

    name = (
        section.get("Name[zh_CN]", "").strip()
        or section.get("Name", "").strip()
        or desktop_path.stem
    )
    icon_name = section.get("Icon", "").strip()
    return DesktopAppEntry(
        name=name,
        desktop_id=desktop_path.name,
        desktop_path=desktop_path,
        icon_name=icon_name,
    )


def find_launchable_apps(
    packages: list[PackageInfo],
    applications_dir: Path | None = None,
) -> list[DesktopAppEntry]:
    """Scan installed `.desktop` files belonging to `packages`."""
    entries: list[DesktopAppEntry] = []
    seen_ids: set[str] = set()

    for pkg in packages:
        for file_str in pkg.files:
            if not file_str.endswith(".desktop"):
                continue
            if applications_dir is not None:
                candidate = applications_dir / Path(file_str).name
            elif file_str.startswith(_APPLICATIONS_PREFIX):
                candidate = Path(file_str)
            else:
                continue

            entry = parse_desktop_file(candidate)
            if entry is not None and entry.desktop_id not in seen_ids:
                seen_ids.add(entry.desktop_id)
                entries.append(entry)
    return entries


def launch_desktop_app(entry: DesktopAppEntry) -> bool:
    """Launch a desktop entry asynchronously using KDE kioclient or gtk-launch."""
    kioclient = shutil.which("kioclient")
    if kioclient:
        cmd = [kioclient, "exec", str(entry.desktop_path)]
    else:
        gtk_launch = shutil.which("gtk-launch")
        if not gtk_launch:
            return False
        cmd = [gtk_launch, entry.desktop_id]

    try:
        subprocess.Popen(
            cmd,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            stdin=subprocess.DEVNULL,
            start_new_session=True,
            env=os.environ.copy(),
        )
        return True
    except OSError:
        return False
