"""Unit tests for RPM metadata inspection, EVR comparison, and real rpmbuild output."""

from __future__ import annotations

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from rpm_install_gui.core.inspector import (
    RpmInspectError,
    compare_evr,
    inspect_rpm,
    validate_rpm_file,
)
from rpm_install_gui.models import InstallAction, SignatureLevel


def build_minimal_test_rpm(workdir: Path) -> Path:
    """Build a tiny unsigned noarch RPM inside `workdir` using rpmbuild."""
    topdir = workdir / "rpmbuild"
    for sub in ("BUILD", "BUILDROOT", "RPMS", "SOURCES", "SPECS", "SRPMS"):
        (topdir / sub).mkdir(parents=True, exist_ok=True)

    spec_path = topdir / "SPECS" / "hello-gui-test.spec"
    spec_path.write_text(
        """Name:           hello-gui-test-pkg
Version:        1.2.3
Release:        4
Summary:        Minimal test RPM for rpm-install-gui
License:        MIT
BuildArch:      noarch
URL:            https://example.org/hello-gui-test

%description
A temporary unsigned test RPM package used to verify metadata and signature inspection.

%install
mkdir -p %{buildroot}/usr/share/doc/hello-gui-test-pkg
echo "hello" > %{buildroot}/usr/share/doc/hello-gui-test-pkg/README.txt

%files
/usr/share/doc/hello-gui-test-pkg/README.txt
""",
        encoding="utf-8",
    )

    subprocess.run(
        [
            "rpmbuild",
            "--define",
            f"_topdir {topdir}",
            "-bb",
            str(spec_path),
        ],
        check=True,
        capture_output=True,
        text=True,
    )
    rpms = list((topdir / "RPMS").rglob("*.rpm"))
    assert len(rpms) == 1, f"Expected 1 built RPM, got {rpms}"
    return rpms[0]


class InspectorTests(unittest.TestCase):
    def test_compare_evr_ordering(self) -> None:
        self.assertEqual(compare_evr(("0", "1.0", "1"), ("0", "2.0", "1")), -1)
        self.assertEqual(compare_evr(("0", "2.0", "1"), ("0", "2.0", "1")), 0)
        self.assertEqual(compare_evr(("0", "2.1", "1"), ("0", "2.0", "9")), 1)
        self.assertEqual(compare_evr(("1", "1.0", "1"), ("0", "9.9", "9")), 1)
        self.assertEqual(compare_evr(("0", "1.0~rc1", "1"), ("0", "1.0", "1")), -1)

    def test_validate_rpm_file_rejects_invalid(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            fake = root / "fake.rpm"
            fake.write_bytes(b"NOT_AN_RPM_ARCHIVE")
            with self.assertRaises(RpmInspectError):
                validate_rpm_file(fake)
            with self.assertRaises(RpmInspectError):
                validate_rpm_file(root / "missing.rpm")
            with self.assertRaises(RpmInspectError):
                validate_rpm_file(root)

    @unittest.skipUnless(shutil.which("rpmbuild"), "rpmbuild not available")
    def test_inspect_real_built_unsigned_rpm(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            rpm_path = build_minimal_test_rpm(Path(tmp))
            info = inspect_rpm(rpm_path)

            self.assertEqual(info.name, "hello-gui-test-pkg")
            self.assertEqual(info.version, "1.2.3")
            self.assertEqual(info.release, "4")
            self.assertEqual(info.evr_display, "1.2.3-4")
            self.assertEqual(info.arch, "noarch")
            self.assertEqual(info.license, "MIT")
            self.assertEqual(info.url, "https://example.org/hello-gui-test")
            self.assertEqual(info.action, InstallAction.INSTALL)
            self.assertIsNone(info.installed_evr)
            self.assertEqual(info.signature.level, SignatureLevel.UNSIGNED)
            self.assertTrue(info.signature.needs_ignore_confirmation)
            self.assertIn("/usr/share/doc/hello-gui-test-pkg/README.txt", info.files)


if __name__ == "__main__":
    unittest.main()
