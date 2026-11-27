"""Offscreen Qt UI smoke tests for MainWindow v0.2.0 features."""

from __future__ import annotations

import os
from pathlib import Path
import shutil
import tempfile
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

from PyQt6.QtWidgets import QApplication

from rpm_install_gui.models import InstallResult, SignatureLevel
from rpm_install_gui.ui.main_window import MainWindow
from tests.test_inspector import build_minimal_test_rpm


class UiSmokeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls._app = QApplication.instance() or QApplication([])

    @unittest.skipUnless(shutil.which("rpmbuild"), "rpmbuild not available")
    def test_main_window_features_with_real_unsigned_rpm(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            rpm_path = build_minimal_test_rpm(Path(tmp))
            win = MainWindow([rpm_path])
            if win._inspect_worker is not None:
                win._inspect_worker.wait(5000)
                self._app.processEvents()

            self.assertEqual(win._stack.currentIndex(), MainWindow.PAGE_INFO)
            self.assertEqual(len(win.packages), 1)
            pkg = win.packages[0]
            self.assertEqual(pkg.name, "hello-gui-test-pkg")
            self.assertEqual(pkg.signature.level, SignatureLevel.UNSIGNED)
            self.assertTrue(win._install_btn.isEnabled())
            self.assertEqual(win._install_btn.text(), "安装")

            # Expandable signature details
            self.assertFalse(win._sig_banner._details_box.isVisible())
            win._sig_banner.set_details_expanded(True)
            self.assertIn("digest", win._sig_banner._details_box.toPlainText().lower())

            # Searchable file list filter
            self.assertEqual(win._files_tab.visible_count(), 1)
            win._files_tab._search_input.setText("nonexistent-pattern")
            self.assertEqual(win._files_tab.visible_count(), 0)
            win._files_tab._search_input.setText("README.txt")
            self.assertEqual(win._files_tab.visible_count(), 1)

            # No-refresh checkbox defaults to False
            self.assertFalse(win._no_refresh_chk.isChecked())
            win._no_refresh_chk.setChecked(True)
            self.assertTrue(win._no_refresh_chk.isChecked())

            # Result page shows clean readable logs without raw XML
            win._on_install_finished(
                InstallResult(
                    success=True,
                    cancelled=False,
                    exit_code=0,
                    summary="安装完成，共处理 1 个软件包（用时 1.2 秒）。",
                    installed_count=1,
                    logs="正在读取软件源元数据…\n✓ (1/1) 正在安装：hello-gui-test-pkg",
                )
            )
            self.assertEqual(win._stack.currentIndex(), MainWindow.PAGE_RESULT)
            self.assertNotIn("<stream>", win._result_logs.text())
            win.close()


if __name__ == "__main__":
    unittest.main()
