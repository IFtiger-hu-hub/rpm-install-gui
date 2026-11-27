"""Unit tests for discovering launchable `.desktop` apps after RPM install."""

from __future__ import annotations

from pathlib import Path
import tempfile
import unittest

from rpm_install_gui.core.launcher import find_launchable_apps
from rpm_install_gui.models import InstallAction, PackageInfo, SignatureLevel, SignatureReport


def _dummy_package(files: list[str]) -> PackageInfo:
    return PackageInfo(
        path=Path("/tmp/demo.rpm"),
        file_size=1024,
        name="demo-app",
        epoch="0",
        version="1.0.0",
        release="1",
        arch="noarch",
        installed_size=2048,
        summary="Demo",
        description="Demo",
        license="MIT",
        vendor="Test",
        url="",
        packager="",
        build_time=None,
        requires=[],
        files=files,
        installed_evr=None,
        action=InstallAction.INSTALL,
        signature=SignatureReport(level=SignatureLevel.UNSIGNED, summary="unsigned"),
    )


class LauncherTests(unittest.TestCase):
    def test_discovers_zh_cn_application_and_skips_nodisplay(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            app_dir = Path(tmp)
            (app_dir / "demo.desktop").write_text(
                """[Desktop Entry]
Type=Application
Name=Demo App
Name[zh_CN]=演示应用
Exec=demo-app %U
Icon=demo
""",
                encoding="utf-8",
            )
            (app_dir / "helper.desktop").write_text(
                """[Desktop Entry]
Type=Application
Name=Hidden Helper
Exec=demo-helper
NoDisplay=true
""",
                encoding="utf-8",
            )

            pkg = _dummy_package(
                [
                    "/usr/bin/demo-app",
                    "/usr/share/applications/demo.desktop",
                    "/usr/share/applications/helper.desktop",
                    "/usr/share/kio/servicemenus/demo.desktop",
                ]
            )
            apps = find_launchable_apps([pkg], applications_dir=app_dir)
            self.assertEqual(len(apps), 1)
            self.assertEqual(apps[0].name, "演示应用")
            self.assertEqual(apps[0].desktop_id, "demo.desktop")


if __name__ == "__main__":
    unittest.main()
