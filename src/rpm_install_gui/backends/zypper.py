"""Zypper backend adapter and incremental `--xmlout` stream parser."""

from __future__ import annotations

import xml.etree.ElementTree as ET

from rpm_install_gui.backends.base import PackageBackend
from rpm_install_gui.models import InstallEvent, InstallOptions

_STATUS_KEYWORDS: tuple[tuple[tuple[str, ...], str], ...] = (
    (("正在刷新服务", "refreshing service"), "正在刷新软件服务…"),
    (("正在刷新软件源", "refreshing repository"), "正在刷新软件源…"),
    (("正在加载软件源", "loading repository"), "正在读取软件源元数据…"),
    (("正在读取已安装的软件包", "reading installed"), "正在分析本机已安装软件包…"),
    (("正在解决软件包依赖", "resolving package dependencies"), "正在解析软件包依赖关系…"),
    (("正在强制安装", "正在安装", "forcing installation"), "正在准备软件包事务…"),
    (("正在检索：", "retrieving:"), "正在准备安装包文件…"),
)


def _parse_int(value: str | None) -> int | None:
    if value is None:
        return None
    try:
        return int(value)
    except ValueError:
        return None


def _match_status_hint(text: str) -> str | None:
    lowered = text.lower()
    for needles, label in _STATUS_KEYWORDS:
        if any(needle in text or needle in lowered for needle in needles):
            return label
    return None


class ZypperXmlStreamParser:
    """Incremental parser for `zypper --xmlout` stdout chunks.

    Applies monotonic progress smoothing per phase and converts XML tags into
    human-readable logs and status events.
    """

    def __init__(self) -> None:
        self._parser: ET.XMLPullParser | None = ET.XMLPullParser(["end"])
        self._xml_broken = False
        self._phase_max_percent: dict[tuple[str, str], int] = {}
        self._phase_done: set[tuple[str, str]] = set()
        self.error_messages: list[str] = []
        self.summary_counts: dict[str, int] = {
            "to-install": 0,
            "to-upgrade": 0,
            "to-reinstall": 0,
            "to-downgrade": 0,
        }

    def feed(self, chunk: str) -> list[InstallEvent]:
        """Feed a stdout text chunk and return parsed InstallEvent instances."""
        if not chunk:
            return []

        if self._xml_broken or self._parser is None:
            return self._emit_plain_lines(chunk)

        events: list[InstallEvent] = []
        try:
            self._parser.feed(chunk)
            for _, elem in self._parser.read_events():
                events.extend(self._handle_element(elem))
                if elem.tag in ("progress", "message", "install-summary", "prompt"):
                    elem.clear()
        except ET.ParseError:
            self._xml_broken = True
            self._parser = None
            events.extend(self._emit_plain_lines(chunk))
        return events

    def close(self) -> list[InstallEvent]:
        """Finalize XML parsing at EOF."""
        if self._xml_broken or self._parser is None:
            return []
        events: list[InstallEvent] = []
        try:
            self._parser.close()
            for _, elem in self._parser.read_events():
                events.extend(self._handle_element(elem))
                if elem.tag in ("progress", "message", "install-summary", "prompt"):
                    elem.clear()
        except ET.ParseError:
            pass
        return events

    def _emit_plain_lines(self, text: str) -> list[InstallEvent]:
        events: list[InstallEvent] = []
        for line in text.splitlines():
            stripped = line.strip()
            if stripped:
                events.append(InstallEvent(kind="log", message=stripped, raw=line))
        return events

    def _handle_element(self, elem: ET.Element) -> list[InstallEvent]:
        tag = elem.tag
        events: list[InstallEvent] = []

        if tag == "progress":
            progress_id = (elem.attrib.get("id") or "").strip()
            name = (elem.attrib.get("name") or "").strip().rstrip("：:")
            label = name or "正在处理…"
            phase_key = (progress_id, label)
            raw_xml = ET.tostring(elem, encoding="unicode")

            done_attr = elem.attrib.get("done")
            is_done = done_attr in ("0", "1")
            value = _parse_int(elem.attrib.get("value"))

            if is_done:
                self._phase_max_percent[phase_key] = 100
                events.append(
                    InstallEvent(
                        kind="progress",
                        message=label,
                        percent=100,
                        raw=raw_xml,
                        progress_id=progress_id,
                        done=True,
                    )
                )
                if phase_key not in self._phase_done:
                    self._phase_done.add(phase_key)
                    events.append(InstallEvent(kind="log", message=f"✓ {label}"))
                return events

            prev_max = self._phase_max_percent.get(phase_key, -1)
            if value is None:
                # Phase announcement without numeric value yet.
                emitted_percent = prev_max if prev_max >= 0 else None
                events.append(
                    InstallEvent(
                        kind="progress",
                        message=label,
                        percent=emitted_percent,
                        raw=raw_xml,
                        progress_id=progress_id,
                        done=False,
                    )
                )
                return events

            clamped = max(0, min(100, value))
            # Monotonic smoothing: ignore transient 0 or backward dips within a phase.
            if prev_max > 0 and clamped < prev_max:
                clamped = prev_max
            else:
                self._phase_max_percent[phase_key] = clamped

            events.append(
                InstallEvent(
                    kind="progress",
                    message=label,
                    percent=clamped,
                    raw=raw_xml,
                    progress_id=progress_id,
                    done=False,
                )
            )
            return events

        if tag == "message":
            msg_type = (elem.attrib.get("type") or "info").lower()
            text = "".join(elem.itertext()).strip()
            if not text:
                return events
            if msg_type == "error":
                self.error_messages.append(text)
                events.append(InstallEvent(kind="error", message=text, raw=text))
            elif msg_type == "warning":
                events.append(InstallEvent(kind="log", message=f"[警告] {text}", raw=text))
            else:
                events.append(InstallEvent(kind="log", message=text, raw=text))
                hint = _match_status_hint(text)
                if hint:
                    events.append(InstallEvent(kind="status", message=hint))
            return events

        if tag == "install-summary":
            for key in tuple(self.summary_counts):
                section = elem.find(key)
                if section is not None:
                    solvables = section.findall("solvable")
                    self.summary_counts[key] += len(solvables)
            total = sum(self.summary_counts.values())
            if total > 0:
                msg = f"共需变更 {total} 个软件包（含依赖）"
                events.append(InstallEvent(kind="summary", message=msg))
                events.append(InstallEvent(kind="log", message=msg))
            return events

        return events


def explain_exit_code(
    exit_code: int,
    error_messages: list[str],
    raw_logs: str = "",
) -> str:
    """Convert zypper/pkexec exit codes and XML errors into a concise diagnosis."""
    if exit_code == 126:
        return "已取消管理员密码授权。"
    if exit_code == 127:
        return "管理员权限认证失败或无法启动授权服务（pkexec 返回 127）。"
    if exit_code == 7:
        return "检测到另一个软件包管理器（如 YaST、Discover 或终端 zypper）正在运行，请先关闭后再重试。"

    cleaned_errors = [msg.strip() for msg in error_messages if msg.strip()]
    joined_lower = "\n".join(cleaned_errors + [raw_logs]).lower()

    if "signature verification failed" in joined_lower or "no digest" in joined_lower or "unsigned" in joined_lower:
        detail = cleaned_errors[-1] if cleaned_errors else "软件包签名校验未通过。"
        return f"签名校验被拒绝：{detail}"

    if any(tok in joined_lower for tok in ("404", "download", "metadata", "no-refresh", "下载", "元数据")):
        detail = cleaned_errors[-1] if cleaned_errors else "无法下载远端软件包或元数据已过期。"
        return f"{detail}（若勾选了「跳过刷新软件源」，请取消勾选后重试）"

    if "nothing provides" in joined_lower or "dependency" in joined_lower or "需要" in joined_lower:
        detail = cleaned_errors[-1] if cleaned_errors else "存在未满足的依赖关系。"
        return f"依赖解析失败：{detail}"

    if "conflicts with" in joined_lower or "file conflict" in joined_lower or "冲突" in joined_lower:
        detail = cleaned_errors[-1] if cleaned_errors else "检测到软件包或文件冲突。"
        return f"存在软件包冲突：{detail}"

    if cleaned_errors:
        return f"安装失败（退出码 {exit_code}）：{cleaned_errors[-1]}"

    return f"安装过程异常退出（退出码 {exit_code}），请展开详细日志查看具体输出。"


class ZypperBackend(PackageBackend):
    """openSUSE zypper backend implementation."""

    name = "zypper"

    def __init__(self) -> None:
        self._parser = ZypperXmlStreamParser()

    @property
    def error_messages(self) -> list[str]:
        return list(self._parser.error_messages)

    @property
    def total_affected_packages(self) -> int:
        return sum(self._parser.summary_counts.values())

    def build_helper_args(self, options: InstallOptions) -> list[str]:
        args = ["--backend", self.name]
        if options.allow_unsigned:
            args.append("--allow-unsigned")
        if options.allow_downgrade:
            args.append("--allow-downgrade")
        if options.force_reinstall:
            args.append("--force")
        if options.no_refresh:
            args.append("--no-refresh")
        args.extend(str(p) for p in options.rpm_paths)
        return args

    def parse_output_chunk(self, chunk: str) -> list[InstallEvent]:
        return self._parser.feed(chunk)

    def finish_output(self) -> list[InstallEvent]:
        return self._parser.close()

    def explain_failure(
        self, exit_code: int, error_messages: list[str], raw_logs: str
    ) -> str:
        merged = list(self._parser.error_messages)
        for msg in error_messages:
            if msg not in merged:
                merged.append(msg)
        return explain_exit_code(exit_code, merged, raw_logs)
