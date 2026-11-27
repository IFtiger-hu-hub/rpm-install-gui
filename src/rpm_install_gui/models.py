"""Domain data models for rpm-install-gui."""

from __future__ import annotations

from dataclasses import dataclass, field
from enum import Enum
from pathlib import Path
from typing import Literal


class SignatureLevel(str, Enum):
    """Verification outcome for an RPM package signature and digests."""

    TRUSTED = "trusted"
    NOKEY = "nokey"
    UNSIGNED = "unsigned"
    CORRUPTED = "corrupted"
    UNKNOWN = "unknown"


@dataclass(frozen=True, slots=True)
class SignatureReport:
    """Structured result of offline RPM signature and digest inspection."""

    level: SignatureLevel
    summary: str
    details: list[str] = field(default_factory=list)
    key_ids: list[str] = field(default_factory=list)
    raw_output: str = ""

    @property
    def needs_ignore_confirmation(self) -> bool:
        """Return True when the user may proceed only after explicit confirmation."""
        return self.level in (
            SignatureLevel.UNSIGNED,
            SignatureLevel.NOKEY,
            SignatureLevel.UNKNOWN,
        )

    @property
    def is_blocked(self) -> bool:
        """Return True when installation must be blocked due to file corruption."""
        return self.level == SignatureLevel.CORRUPTED


class InstallAction(str, Enum):
    """Installation relation compared against currently installed system packages."""

    INSTALL = "install"
    UPGRADE = "upgrade"
    REINSTALL = "reinstall"
    DOWNGRADE = "downgrade"

    @property
    def button_label(self) -> str:
        """Return localized primary action label for the UI button."""
        labels = {
            InstallAction.INSTALL: "安装",
            InstallAction.UPGRADE: "升级",
            InstallAction.REINSTALL: "重新安装",
            InstallAction.DOWNGRADE: "降级安装",
        }
        return labels[self]

    @property
    def badge_label(self) -> str:
        """Return localized status badge text."""
        labels = {
            InstallAction.INSTALL: "全新安装",
            InstallAction.UPGRADE: "可升级",
            InstallAction.REINSTALL: "已安装相同版本",
            InstallAction.DOWNGRADE: "降级操作",
        }
        return labels[self]


def format_bytes(size: int) -> str:
    """Format byte counts into human-readable IEC units."""
    if size < 0:
        return "未知"
    units = ("B", "KiB", "MiB", "GiB", "TiB")
    value = float(size)
    for unit in units:
        if value < 1024.0 or unit == units[-1]:
            if unit == "B":
                return f"{int(value)} B"
            return f"{value:.1f} {unit}"
        value /= 1024.0
    return f"{size} B"


@dataclass(frozen=True, slots=True)
class PackageInfo:
    """Metadata, local comparison state, and signature report for a local RPM."""

    path: Path
    file_size: int
    name: str
    epoch: str
    version: str
    release: str
    arch: str
    installed_size: int
    summary: str
    description: str
    license: str
    vendor: str
    url: str
    packager: str
    build_time: int | None
    requires: list[str]
    files: list[str]
    installed_evr: str | None
    action: InstallAction
    signature: SignatureReport

    @property
    def evr_display(self) -> str:
        """Return formatted version-release (with epoch when non-zero)."""
        vr = f"{self.version}-{self.release}" if self.release else self.version
        if self.epoch and self.epoch not in ("0", "(none)"):
            return f"{self.epoch}:{vr}"
        return vr

    @property
    def file_size_display(self) -> str:
        """Return formatted RPM archive size."""
        return format_bytes(self.file_size)

    @property
    def installed_size_display(self) -> str:
        """Return formatted unpacked installation size."""
        return format_bytes(self.installed_size)


@dataclass(frozen=True, slots=True)
class InstallOptions:
    """Parameters passed from the UI to the privileged install runner."""

    rpm_paths: list[Path]
    allow_unsigned: bool = False
    allow_downgrade: bool = False
    force_reinstall: bool = False
    no_refresh: bool = False


EventKind = Literal["progress", "log", "status", "summary", "error"]


@dataclass(frozen=True, slots=True)
class InstallEvent:
    """Streaming event emitted while installing RPM packages."""

    kind: EventKind
    message: str
    percent: int | None = None
    raw: str = ""
    progress_id: str = ""
    done: bool = False


@dataclass(frozen=True, slots=True)
class InstallResult:
    """Final outcome of a privileged installation attempt."""

    success: bool
    cancelled: bool
    exit_code: int
    summary: str
    error_reason: str = ""
    installed_count: int = 0
    logs: str = ""
    duration_seconds: float = 0.0
    raw_xml: str = ""


@dataclass(frozen=True, slots=True)
class DesktopAppEntry:
    """Launchable desktop application discovered inside installed package files."""

    name: str
    desktop_id: str
    desktop_path: Path
    icon_name: str = ""
