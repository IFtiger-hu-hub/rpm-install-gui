"""Security and argument validation tests for the privileged helper."""

from __future__ import annotations

from pathlib import Path
import tempfile
import unittest

from rpm_install_gui.core.helper import (
    RPM_MAGIC,
    HelperValidationError,
    build_zypper_command,
    main as helper_main,
    validate_target_paths,
)


class HelperSecurityTests(unittest.TestCase):
    def test_validate_rejects_bad_inputs(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            wrong_ext = root / "pkg.tar.gz"
            wrong_ext.write_bytes(RPM_MAGIC + b"\x00" * 16)
            with self.assertRaises(HelperValidationError):
                validate_target_paths([str(wrong_ext)])

            bad_magic = root / "fake.rpm"
            bad_magic.write_bytes(b"#!/bin/sh\n")
            with self.assertRaises(HelperValidationError):
                validate_target_paths([str(bad_magic)])

            with self.assertRaises(HelperValidationError):
                validate_target_paths([str(root)])

            with self.assertRaises(HelperValidationError):
                validate_target_paths([str(root / "nonexistent.rpm")])

            with self.assertRaises(HelperValidationError):
                validate_target_paths(["/tmp/evil\x00.rpm"])

    def test_validate_accepts_valid_magic_and_no_refresh_order(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            rpm_file = root / "-leading-dash.rpm"
            rpm_file.write_bytes(RPM_MAGIC + b"\x03\x00" + b"\x00" * 32)
            validated = validate_target_paths([str(rpm_file), str(rpm_file)])
            self.assertEqual(len(validated), 1)
            cmd = build_zypper_command(
                validated,
                allow_unsigned=True,
                allow_downgrade=True,
                force=True,
                no_refresh=True,
                zypper_bin="/usr/bin/zypper",
            )
            install_idx = cmd.index("install")
            no_refresh_idx = cmd.index("--no-refresh")
            self.assertLess(no_refresh_idx, install_idx)
            self.assertIn("--allow-unsigned-rpm", cmd)
            self.assertIn("--allow-downgrade", cmd)
            self.assertIn("--force", cmd)
            # `--` must precede file paths to block dash-prefixed filename injection.
            dash_idx = cmd.index("--")
            self.assertEqual(cmd[dash_idx + 1], validated[0])

    def test_helper_cli_rejects_invalid_file_with_nonzero(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            fake = Path(tmp) / "bad.rpm"
            fake.write_text("not rpm", encoding="utf-8")
            rc = helper_main([str(fake)])
            self.assertEqual(rc, 2)


if __name__ == "__main__":
    unittest.main()
