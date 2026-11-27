"""Privilege escalation runner using pkexec and the controlled root helper."""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path
from typing import Callable

from rpm_install_gui.backends.zypper import ZypperBackend
from rpm_install_gui.models import InstallEvent, InstallOptions, InstallResult

_LOCAL_HELPER_PATH = Path(__file__).resolve().with_name("helper.py")
_SYSTEM_HELPER_PATH = Path("/usr/libexec/rpm-install-gui/helper.py")


def resolve_pkexec_binary() -> str:
    """Locate the system pkexec binary."""
    preferred = "/usr/bin/pkexec"
    if os.path.isfile(preferred) and os.access(preferred, os.X_OK):
        return preferred
    found = shutil.which("pkexec")
    if found:
        return found
    raise FileNotFoundError("系统中未找到 pkexec，无法请求管理员权限。")


def resolve_python_binary() -> str:
    """Locate system python3 suitable for running helper.py under pkexec."""
    preferred = "/usr/bin/python3"
    if os.path.isfile(preferred) and os.access(preferred, os.X_OK):
        return preferred
    return sys.executable


def resolve_helper_path() -> Path:
    """Resolve the controlled helper script path for system or local installs."""
    module_str = str(_LOCAL_HELPER_PATH)
    if module_str.startswith("/usr/") and _SYSTEM_HELPER_PATH.is_file():
        return _SYSTEM_HELPER_PATH
    return _LOCAL_HELPER_PATH


def build_pkexec_command(
    options: InstallOptions,
    backend: ZypperBackend | None = None,
    helper_path: Path | None = None,
) -> list[str]:
    """Construct the shell-free pkexec command invoking helper.py."""
    active_backend = backend or ZypperBackend()
    helper = helper_path or resolve_helper_path()
    helper_args = active_backend.build_helper_args(options)

    if os.path.isfile(helper) and os.access(helper, os.X_OK):
        return [resolve_pkexec_binary(), str(helper), *helper_args]

    return [
        resolve_pkexec_binary(),
        resolve_python_binary(),
        str(helper),
        *helper_args,
    ]


def _is_pkexec_dismissed(exit_code: int, stderr_lines: list[str]) -> bool:
    if exit_code == 126:
        return True
    combined = "\n".join(stderr_lines).lower()
    return "request dismissed" in combined or "dismissed by user" in combined


def run_privileged_install(
    options: InstallOptions,
    on_event: Callable[[InstallEvent], None],
    cancel_requested: threading.Event | None = None,
) -> InstallResult:
    """Run RPM installation via pkexec and stream readable progress/log events."""
    backend = ZypperBackend()
    try:
        cmd = build_pkexec_command(options, backend=backend)
    except FileNotFoundError as exc:
        return InstallResult(
            success=False,
            cancelled=False,
            exit_code=127,
            summary="无法启动授权程序",
            error_reason=str(exc),
        )

    started = time.monotonic()
    on_event(InstallEvent(kind="status", message="正在请求管理员授权…"))

    try:
        proc = subprocess.Popen(
            cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8",
            errors="replace",
            bufsize=1,
        )
    except OSError as exc:
        return InstallResult(
            success=False,
            cancelled=False,
            exit_code=1,
            summary="启动安装进程失败",
            error_reason=f"无法启动 pkexec：{exc}",
        )

    raw_chunks: list[str] = []
    readable_lines: list[str] = []
    stderr_lines: list[str] = []
    lock = threading.Lock()

    def _dispatch_parsed(events: list[InstallEvent]) -> None:
        for evt in events:
            if evt.kind in ("log", "error") and evt.message:
                with lock:
                    readable_lines.append(evt.message)
            on_event(evt)

    def _read_stdout() -> None:
        assert proc.stdout is not None
        for line in proc.stdout:
            with lock:
                raw_chunks.append(line)
            _dispatch_parsed(backend.parse_output_chunk(line))

    def _read_stderr() -> None:
        assert proc.stderr is not None
        for line in proc.stderr:
            stripped = line.rstrip("\r\n")
            if not stripped:
                continue
            with lock:
                stderr_lines.append(stripped)
                raw_chunks.append(f"[stderr] {stripped}\n")
                readable_lines.append(stripped)
            on_event(InstallEvent(kind="log", message=stripped, raw=stripped))

    t_out = threading.Thread(target=_read_stdout, daemon=True)
    t_err = threading.Thread(target=_read_stderr, daemon=True)
    t_out.start()
    t_err.start()

    while proc.poll() is None:
        if cancel_requested is not None:
            if cancel_requested.wait(timeout=0.1):
                proc.terminate()
                break
        else:
            try:
                proc.wait(timeout=0.1)
            except subprocess.TimeoutExpired:
                continue

    returncode = proc.wait()
    t_out.join(timeout=2)
    t_err.join(timeout=2)

    _dispatch_parsed(backend.finish_output())

    duration = max(0.0, time.monotonic() - started)
    raw_xml = "".join(raw_chunks)
    logs_text = "\n".join(readable_lines).strip()

    if cancel_requested is not None and cancel_requested.is_set():
        return InstallResult(
            success=False,
            cancelled=True,
            exit_code=returncode,
            summary="已取消安装",
            error_reason="用户主动取消了安装操作。",
            logs=logs_text,
            duration_seconds=duration,
            raw_xml=raw_xml,
        )

    if _is_pkexec_dismissed(returncode, stderr_lines):
        return InstallResult(
            success=False,
            cancelled=True,
            exit_code=returncode,
            summary="已取消管理员授权",
            error_reason="用户取消了管理员密码输入。",
            logs=logs_text,
            duration_seconds=duration,
            raw_xml=raw_xml,
        )

    if returncode == 0:
        total = backend.total_affected_packages or len(options.rpm_paths)
        return InstallResult(
            success=True,
            cancelled=False,
            exit_code=0,
            summary=f"安装完成，共处理 {total} 个软件包（用时 {duration:.1f} 秒）。",
            installed_count=total,
            logs=logs_text,
            duration_seconds=duration,
            raw_xml=raw_xml,
        )

    reason = backend.explain_failure(returncode, stderr_lines, logs_text or raw_xml)
    return InstallResult(
        success=False,
        cancelled=False,
        exit_code=returncode,
        summary="软件包安装失败",
        error_reason=reason,
        logs=logs_text,
        duration_seconds=duration,
        raw_xml=raw_xml,
    )
