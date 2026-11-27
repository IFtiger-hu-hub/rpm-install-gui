"""Offline RPM signature and digest verification using `rpm -K -v`."""

from __future__ import annotations

import os
import re
import subprocess
from pathlib import Path

from rpm_install_gui.models import SignatureLevel, SignatureReport

_KEY_ID_RE = re.compile(r"key\s+ID\s+([0-9a-fA-F]+)", re.IGNORECASE)
_BAD_TOKENS = ("BAD", "NOT OK", "NOTFOUND", "MISSING", "FAILED")


def _extract_status(line: str) -> str:
    """Extract the status suffix after the final colon of a checksig detail line."""
    if ":" not in line:
        return ""
    return line.rsplit(":", 1)[1].strip()


def _is_bad_status(status: str) -> bool:
    upper = status.upper()
    return any(token in upper for token in _BAD_TOKENS)


def parse_checksig_output(output: str, returncode: int) -> SignatureReport:
    """Parse `LC_ALL=C rpm -K -v` output into a structured SignatureReport."""
    lines = [line.strip() for line in output.splitlines() if line.strip()]
    detail_lines: list[str] = []
    key_ids: list[str] = []

    has_trusted_sig = False
    has_nokey = False
    has_bad = False
    has_ok_digest = False
    has_sig_line = False

    for index, line in enumerate(lines):
        # First line from `rpm -K -v <path>` is `<path>:`
        if index == 0 and line.endswith(":"):
            continue

        detail_lines.append(line)
        status = _extract_status(line)
        status_upper = status.upper()
        line_lower = line.lower()

        if "signature" in line_lower:
            has_sig_line = True
            key_match = _KEY_ID_RE.search(line)
            if key_match:
                key_id = key_match.group(1).lower()
                if key_id not in key_ids:
                    key_ids.append(key_id)

            if _is_bad_status(status):
                has_bad = True
            elif "NOKEY" in status_upper:
                has_nokey = True
            elif status_upper == "OK":
                has_trusted_sig = True
            else:
                has_bad = True
        elif "digest" in line_lower or "pgp" in line_lower or "gpg" in line_lower:
            if _is_bad_status(status):
                has_bad = True
            elif status_upper == "OK":
                has_ok_digest = True
        elif _is_bad_status(status):
            has_bad = True

    if has_bad:
        return SignatureReport(
            level=SignatureLevel.CORRUPTED,
            summary="安装包完整性校验失败，文件可能已损坏或被篡改",
            details=detail_lines or ["摘要或签名验证未通过。"],
            key_ids=key_ids,
            raw_output=output,
        )

    if has_trusted_sig and not has_nokey:
        keys_text = f"（密钥 {', '.join(key_ids)}）" if key_ids else ""
        return SignatureReport(
            level=SignatureLevel.TRUSTED,
            summary=f"已通过 GPG 签名与完整性验证{keys_text}",
            details=detail_lines,
            key_ids=key_ids,
            raw_output=output,
        )

    if has_nokey:
        keys_text = f"（密钥 {', '.join(key_ids)}）" if key_ids else ""
        return SignatureReport(
            level=SignatureLevel.NOKEY,
            summary=f"软件包已签名，但本机未导入对应的 GPG 公钥{keys_text}",
            details=detail_lines,
            key_ids=key_ids,
            raw_output=output,
        )

    if not has_sig_line and has_ok_digest and returncode == 0:
        return SignatureReport(
            level=SignatureLevel.UNSIGNED,
            summary="该 RPM 包未进行 GPG 签名（文件摘要完整）",
            details=detail_lines,
            key_ids=key_ids,
            raw_output=output,
        )

    if returncode != 0:
        return SignatureReport(
            level=SignatureLevel.UNKNOWN,
            summary="无法确认软件包签名状态",
            details=detail_lines or [f"rpm -K 返回退出码 {returncode}"],
            key_ids=key_ids,
            raw_output=output,
        )

    return SignatureReport(
        level=SignatureLevel.UNSIGNED if not has_sig_line else SignatureLevel.UNKNOWN,
        summary="该 RPM 包未检测到有效 GPG 签名" if not has_sig_line else "无法确认软件包签名状态",
        details=detail_lines,
        key_ids=key_ids,
        raw_output=output,
    )


def check_rpm_signature(path: Path) -> SignatureReport:
    """Run `rpm -K -v` on a local RPM file without root privileges."""
    env = os.environ.copy()
    env["LC_ALL"] = "C"
    proc = subprocess.run(
        ["rpm", "-K", "-v", "--", str(path)],
        capture_output=True,
        text=True,
        env=env,
        timeout=30,
    )
    combined = "\n".join(part for part in (proc.stdout, proc.stderr) if part).strip()
    return parse_checksig_output(combined, proc.returncode)
