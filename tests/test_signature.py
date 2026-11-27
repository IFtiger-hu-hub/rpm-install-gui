"""Unit tests for RPM signature and digest classification."""

from __future__ import annotations

import unittest

from rpm_install_gui.core.signature import parse_checksig_output
from rpm_install_gui.models import SignatureLevel


class SignatureParserTests(unittest.TestCase):
    def test_trusted_signed_package(self) -> None:
        output = """\
/tmp/example.rpm:
    Header V3 RSA/SHA512 Signature, key ID 29b700a4: OK
    Header SHA256 digest: OK
    Header SHA1 digest: OK
    Payload SHA256 digest: OK
    V3 RSA/SHA512 Signature, key ID 29b700a4: OK
    MD5 digest: OK
"""
        report = parse_checksig_output(output, 0)
        self.assertEqual(report.level, SignatureLevel.TRUSTED)
        self.assertEqual(report.key_ids, ["29b700a4"])
        self.assertFalse(report.needs_ignore_confirmation)
        self.assertFalse(report.is_blocked)

    def test_nokey_package(self) -> None:
        output = """\
/tmp/thirdparty.rpm:
    Header V4 RSA/SHA256 Signature, key ID deadbeef: NOKEY
    Header SHA256 digest: OK
    Payload SHA256 digest: OK
    V4 RSA/SHA256 Signature, key ID deadbeef: NOKEY
"""
        report = parse_checksig_output(output, 1)
        self.assertEqual(report.level, SignatureLevel.NOKEY)
        self.assertEqual(report.key_ids, ["deadbeef"])
        self.assertTrue(report.needs_ignore_confirmation)
        self.assertFalse(report.is_blocked)

    def test_unsigned_package_with_ok_digests(self) -> None:
        output = """\
/tmp/unsigned.rpm:
    Header SHA256 digest: OK
    Header SHA1 digest: OK
    Payload SHA256 digest: OK
    MD5 digest: OK
"""
        report = parse_checksig_output(output, 0)
        self.assertEqual(report.level, SignatureLevel.UNSIGNED)
        self.assertEqual(report.key_ids, [])
        self.assertTrue(report.needs_ignore_confirmation)
        self.assertFalse(report.is_blocked)

    def test_corrupted_digest_blocks_install(self) -> None:
        output = """\
/tmp/broken.rpm:
    Header V4 RSA/SHA256 Signature, key ID 29b700a4: OK
    Header SHA256 digest: OK
    Payload SHA256 digest: BAD (Expected abc != def)
"""
        report = parse_checksig_output(output, 1)
        self.assertEqual(report.level, SignatureLevel.CORRUPTED)
        self.assertTrue(report.is_blocked)
        self.assertFalse(report.needs_ignore_confirmation)

    def test_corrupted_signature_not_ok(self) -> None:
        output = """\
/tmp/tampered.rpm:
    Header V4 RSA/SHA256 Signature, key ID 12345678: BAD
    Header SHA256 digest: NOT OK
"""
        report = parse_checksig_output(output, 1)
        self.assertEqual(report.level, SignatureLevel.CORRUPTED)
        self.assertTrue(report.is_blocked)

    def test_unknown_error_output(self) -> None:
        report = parse_checksig_output("unexpected rpm error", 2)
        self.assertEqual(report.level, SignatureLevel.UNKNOWN)
        self.assertTrue(report.needs_ignore_confirmation)


if __name__ == "__main__":
    unittest.main()
