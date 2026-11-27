"""CLI and desktop entry point for rpm-install-gui."""

from __future__ import annotations

import argparse
from pathlib import Path
import sys

from PyQt6.QtWidgets import QApplication

from rpm_install_gui import __version__
from rpm_install_gui.core.desktop_integration import set_as_default_rpm_handler
from rpm_install_gui.ui.main_window import MainWindow
from rpm_install_gui.ui.widgets import load_app_icon


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        prog="rpm-install-gui",
        description="Graphical RPM package installer for openSUSE.",
    )
    parser.add_argument(
        "--version",
        action="version",
        version=f"%(prog)s {__version__}",
    )
    parser.add_argument(
        "--set-default",
        action="store_true",
        help="Register rpm-install-gui as the default handler for .rpm files and exit.",
    )
    parser.add_argument(
        "files",
        nargs="*",
        help="Optional path(s) to local .rpm files.",
    )
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    if args.set_default:
        ok, message = set_as_default_rpm_handler()
        print(message, file=sys.stdout if ok else sys.stderr)
        return 0 if ok else 1

    app = QApplication([sys.argv[0]])
    app.setApplicationName("rpm-install-gui")
    app.setApplicationDisplayName("RPM 软件包安装器")
    app.setApplicationVersion(__version__)
    app.setDesktopFileName("rpm-install-gui")
    app.setWindowIcon(load_app_icon())

    initial_paths = [Path(p) for p in args.files]
    window = MainWindow(initial_paths=initial_paths or None)
    window.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
