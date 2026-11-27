"""Offline RPM metadata inspection and installed-version comparison."""

from __future__ import annotations

import os
import re
import subprocess
from pathlib import Path

from rpm_install_gui.core.signature import check_rpm_signature
from rpm_install_gui.models import InstallAction, PackageInfo

RPM_MAGIC = b"\xed\xab\xee\xdb"
_FIELD_SEP = "\x1e"
_QUERY_FORMAT = _FIELD_SEP.join(
    [
        "%{NAME}",
        "%{EPOCHNUM}",
        "%{VERSION}",
        "%{RELEASE}",
        "%{ARCH}",
        "%{SIZE}",
        "%{SUMMARY}",
        "%{DESCRIPTION}",
        "%{LICENSE}",
        "%{VENDOR}",
        "%{URL}",
        "%{PACKAGER}",
        "%{BUILDTIME}",
    ]
)

_VER_CHUNK_RE = re.compile(r"([0-9]+|[a-zA-Z]+|~|\^)")


class RpmInspectError(Exception):
    """Raised when a target file is not a readable, valid RPM archive."""


def _c_env() -> dict[str, str]:
    env = os.environ.copy()
    env["LC_ALL"] = "C"
    return env


def validate_rpm_file(path: Path) -> Path:
    """Resolve `path` and verify it exists as a regular file with RPM magic bytes."""
    resolved = Path(os.path.realpath(path))
    if not resolved.exists():
        raise RpmInspectError(f"找不到文件：{path}")
    if not resolved.is_file():
        raise RpmInspectError(f"目标不是普通文件：{path}")
    try:
        with resolved.open("rb") as handle:
            magic = handle.read(len(RPM_MAGIC))
    except OSError as exc:
        raise RpmInspectError(f"无法读取文件 {path}：{exc}") from exc
    if magic != RPM_MAGIC:
        raise RpmInspectError(f"文件不是有效的 RPM 安装包：{path.name}")
    return resolved


def _rpmvercmp_chunk(a: str, b: str) -> int:
    """Pure-Python fallback implementation of RPM rpmvercmp."""
    if a == b:
        return 0
    tokens_a = _VER_CHUNK_RE.findall(a)
    tokens_b = _VER_CHUNK_RE.findall(b)
    for ta, tb in zip(tokens_a, tokens_b):
        if ta == tb:
            continue
        if ta == "~" or tb == "~":
            return -1 if ta == "~" else 1
        if ta == "^" or tb == "^":
            return -1 if ta == "^" else 1
        if ta.isdigit() and tb.isdigit():
            ia, ib = int(ta), int(tb)
            if ia != ib:
                return 1 if ia > ib else -1
        elif ta.isdigit() != tb.isdigit():
            return 1 if ta.isdigit() else -1
        else:
            return 1 if ta > tb else -1
    if len(tokens_a) == len(tokens_b):
        return 0
    # Trailing tilde sorts earlier than end-of-string.
    if len(tokens_a) > len(tokens_b):
        return -1 if tokens_a[len(tokens_b)] == "~" else 1
    return 1 if tokens_b[len(tokens_a)] == "~" else -1


def compare_evr(candidate: tuple[str, str, str], installed: tuple[str, str, str]) -> int:
    """Compare two (epoch, version, release) tuples using RPM rules (-1, 0, 1)."""
    try:
        import rpm  # type: ignore[import-not-found]

        result = int(rpm.labelCompare(candidate, installed))
        return 1 if result > 0 else (-1 if result < 0 else 0)
    except Exception:
        for idx, (ca, cb) in enumerate(zip(candidate, installed)):
            if idx == 0:
                ea = int(ca) if ca.isdigit() else 0
                eb = int(cb) if cb.isdigit() else 0
                if ea != eb:
                    return 1 if ea > eb else -1
            else:
                cmp_res = _rpmvercmp_chunk(ca, cb)
                if cmp_res != 0:
                    return cmp_res
        return 0


def _clean_rpm_field(value: str) -> str:
    return "" if value.strip() == "(none)" else value.strip()


def _run_rpm_query(args: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        ["rpm", *args],
        capture_output=True,
        text=True,
        env=_c_env(),
        timeout=30,
    )


def _format_evr(epoch: str, version: str, release: str) -> str:
    vr = f"{version}-{release}" if release else version
    return f"{epoch}:{vr}" if epoch and epoch not in ("0", "(none)") else vr


def _query_installed_state(
    name: str, candidate_evr: tuple[str, str, str]
) -> tuple[str | None, InstallAction]:
    """Query whether `name` is already installed and determine InstallAction."""
    proc = _run_rpm_query(
        ["-q", "--qf", "%{EPOCHNUM}\t%{VERSION}\t%{RELEASE}\n", "--", name]
    )
    if proc.returncode != 0 or not proc.stdout.strip():
        return None, InstallAction.INSTALL

    # A package could theoretically have multiple versions installed (e.g. kernels).
    # Compare against the highest installed EVR.
    installed_tuples: list[tuple[str, str, str]] = []
    for line in proc.stdout.splitlines():
        parts = line.strip().split("\t")
        if len(parts) == 3:
            installed_tuples.append((parts[0], parts[1], parts[2]))

    if not installed_tuples:
        return None, InstallAction.INSTALL

    highest = installed_tuples[0]
    for item in installed_tuples[1:]:
        if compare_evr(item, highest) > 0:
            highest = item

    installed_display = _format_evr(*highest)
    cmp_result = compare_evr(candidate_evr, highest)
    if cmp_result > 0:
        return installed_display, InstallAction.UPGRADE
    if cmp_result == 0:
        return installed_display, InstallAction.REINSTALL
    return installed_display, InstallAction.DOWNGRADE


def inspect_rpm(path: Path) -> PackageInfo:
    """Inspect a local RPM file without root privileges and return PackageInfo."""
    resolved = validate_rpm_file(path)
    file_size = resolved.stat().st_size

    meta_proc = _run_rpm_query(
        ["-qp", "--nosignature", "--qf", _QUERY_FORMAT, "--", str(resolved)]
    )
    if meta_proc.returncode != 0:
        err = meta_proc.stderr.strip() or meta_proc.stdout.strip() or "未知错误"
        raise RpmInspectError(f"无法读取 RPM 元数据：{err}")

    fields = meta_proc.stdout.split(_FIELD_SEP)
    if len(fields) != 13:
        raise RpmInspectError("RPM 元数据字段格式异常，无法解析。")

    (
        name,
        epoch,
        version,
        release,
        arch,
        raw_size,
        summary,
        description,
        license_str,
        vendor,
        url,
        packager,
        raw_build_time,
    ) = fields

    try:
        installed_size = int(raw_size.strip())
    except ValueError:
        installed_size = -1

    try:
        build_time: int | None = int(raw_build_time.strip())
    except ValueError:
        build_time = None

    req_proc = _run_rpm_query(
        ["-qp", "--nosignature", "--requires", "--", str(resolved)]
    )
    requires: list[str] = []
    if req_proc.returncode == 0:
        seen_req: set[str] = set()
        for line in req_proc.stdout.splitlines():
            item = line.strip()
            if item and item not in seen_req:
                seen_req.add(item)
                requires.append(item)

    files_proc = _run_rpm_query(["-qp", "--nosignature", "-l", "--", str(resolved)])
    files: list[str] = []
    if files_proc.returncode == 0:
        for line in files_proc.stdout.splitlines():
            item = line.strip()
            if item and item != "(contains no files)":
                files.append(item)

    clean_epoch = _clean_rpm_field(epoch) or "0"
    clean_version = _clean_rpm_field(version)
    clean_release = _clean_rpm_field(release)

    installed_evr, action = _query_installed_state(
        _clean_rpm_field(name),
        (clean_epoch, clean_version, clean_release),
    )
    signature = check_rpm_signature(resolved)

    return PackageInfo(
        path=resolved,
        file_size=file_size,
        name=_clean_rpm_field(name),
        epoch=clean_epoch,
        version=clean_version,
        release=clean_release,
        arch=_clean_rpm_field(arch) or "noarch",
        installed_size=installed_size,
        summary=_clean_rpm_field(summary),
        description=_clean_rpm_field(description),
        license=_clean_rpm_field(license_str) or "未声明",
        vendor=_clean_rpm_field(vendor) or "未声明",
        url=_clean_rpm_field(url),
        packager=_clean_rpm_field(packager),
        build_time=build_time,
        requires=requires,
        files=files,
        installed_evr=installed_evr,
        action=action,
        signature=signature,
    )
