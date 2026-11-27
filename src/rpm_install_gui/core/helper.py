#!/usr/bin/python3
"""Controlled root helper executed via pkexec.

IMPORTANT: This module MUST use only the Python standard library because pkexec
sanitizes PYTHONPATH and environment variables before spawning the child process.
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys

RPM_MAGIC = b"\xed\xab\xee\xdb"
ALLOWED_BACKENDS = frozenset({"zypper"})


class HelperValidationError(ValueError):
    """Raised when CLI arguments or target RPM file paths fail validation."""


def validate_target_paths(raw_paths: list[str]) -> list[str]:
    """Validate and canonicalize target RPM file paths before invoking zypper."""
    if not raw_paths:
        raise HelperValidationError("未提供任何 RPM 文件路径。")

    validated: list[str] = []
    seen: set[str] = set()
    for raw in raw_paths:
        if not raw or "\x00" in raw:
            raise HelperValidationError(f"非法文件路径：{raw!r}")
        real = os.path.realpath(raw)
        if not os.path.exists(real):
            raise HelperValidationError(f"找不到文件：{raw}")
        if not os.path.isfile(real):
            raise HelperValidationError(f"目标不是普通文件：{raw}")
        if not real.lower().endswith(".rpm"):
            raise HelperValidationError(f"仅允许安装 .rpm 扩展名文件：{raw}")
        try:
            with open(real, "rb") as handle:
                magic = handle.read(len(RPM_MAGIC))
        except OSError as exc:
            raise HelperValidationError(f"无法读取文件 {raw}：{exc}") from exc
        if magic != RPM_MAGIC:
            raise HelperValidationError(f"文件头校验失败（非有效 RPM 包）：{raw}")
        if real not in seen:
            seen.add(real)
            validated.append(real)
    return validated


def resolve_zypper_binary() -> str:
    """Locate the trusted zypper executable."""
    preferred = "/usr/bin/zypper"
    if os.path.isfile(preferred) and os.access(preferred, os.X_OK):
        return preferred
    found = shutil.which("zypper")
    if found:
        return found
    raise HelperValidationError("系统中未找到 zypper 可执行文件。")


def build_zypper_command(
    validated_paths: list[str],
    *,
    allow_unsigned: bool = False,
    allow_downgrade: bool = False,
    force: bool = False,
    no_refresh: bool = False,
    zypper_bin: str | None = None,
) -> list[str]:
    """Build a fixed, shell-free zypper install argv list."""
    binary = zypper_bin or resolve_zypper_binary()
    cmd = [
        binary,
        "--non-interactive",
        "--xmlout",
    ]
    if no_refresh:
        cmd.append("--no-refresh")
    cmd.extend(["install", "--auto-agree-with-licenses"])
    if allow_unsigned:
        cmd.append("--allow-unsigned-rpm")
    if allow_downgrade:
        cmd.append("--allow-downgrade")
    if force:
        cmd.append("--force")
    cmd.append("--")
    cmd.extend(validated_paths)
    return cmd


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Privileged RPM installation helper for rpm-install-gui."
    )
    parser.add_argument(
        "--backend",
        default="zypper",
        choices=sorted(ALLOWED_BACKENDS),
        help="Package manager backend to invoke.",
    )
    parser.add_argument(
        "--allow-unsigned",
        action="store_true",
        help="Pass --allow-unsigned-rpm for local RPM files.",
    )
    parser.add_argument(
        "--allow-downgrade",
        action="store_true",
        help="Pass --allow-downgrade when downgrading an installed package.",
    )
    parser.add_argument(
        "--force",
        action="store_true",
        help="Pass --force when reinstalling the same package version.",
    )
    parser.add_argument(
        "--no-refresh",
        action="store_true",
        help="Pass --no-refresh to skip remote repository refresh.",
    )
    parser.add_argument(
        "files",
        nargs="+",
        help="One or more local .rpm file paths.",
    )
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    try:
        args = parse_args(argv)
        if args.backend not in ALLOWED_BACKENDS:
            raise HelperValidationError(f"不支持的后端：{args.backend}")
        validated_paths = validate_target_paths(args.files)
        cmd = build_zypper_command(
            validated_paths,
            allow_unsigned=args.allow_unsigned,
            allow_downgrade=args.allow_downgrade,
            force=args.force,
            no_refresh=args.no_refresh,
        )
    except HelperValidationError as exc:
        print(f"[helper-error] {exc}", file=sys.stderr, flush=True)
        return 2

    env = os.environ.copy()
    env.setdefault("LANG", "zh_CN.UTF-8")
    proc = subprocess.run(cmd, env=env)
    return proc.returncode


if __name__ == "__main__":
    raise SystemExit(main())
