"""Abstract package-manager backend interface."""

from __future__ import annotations

from abc import ABC, abstractmethod

from rpm_install_gui.models import InstallEvent, InstallOptions


class PackageBackend(ABC):
    """Contract for package manager backends (e.g. zypper, dnf)."""

    name: str

    @abstractmethod
    def build_helper_args(self, options: InstallOptions) -> list[str]:
        """Return CLI arguments to forward to the privileged helper."""

    @abstractmethod
    def parse_output_chunk(self, chunk: str) -> list[InstallEvent]:
        """Parse a stdout chunk emitted by the backend into InstallEvent objects."""

    @abstractmethod
    def finish_output(self) -> list[InstallEvent]:
        """Flush any buffered parser state after process EOF."""

    @abstractmethod
    def explain_failure(self, exit_code: int, error_messages: list[str], raw_logs: str) -> str:
        """Translate exit code and collected error lines into a clear message."""
