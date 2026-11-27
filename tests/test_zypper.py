"""Unit tests for zypper --xmlout stream parser and exit code diagnostics."""

from __future__ import annotations

import unittest

from rpm_install_gui.backends.zypper import ZypperXmlStreamParser, explain_exit_code


class ZypperParserTests(unittest.TestCase):
    def test_real_grok_bot_xml_stream_smoothing_and_clean_logs(self) -> None:
        xml_stream = """<?xml version='1.0'?>
<stream>
<message type="info">&quot;/home/hu-hub/Downloads/grok-bot-1.3.0-1.x86_64.rpm&quot; 看起来是个 RPM 文件，将尝试使用。</message>
<message type="info">正在刷新服务 &apos;NVIDIA&apos;。</message>
<message type="info">正在加载软件源数据...</message>
<message type="info">正在读取已安装的软件包...</message>
<message type="info">正在解决软件包依赖关系...</message>
<install-summary download-size="103178173" packages-to-change="1">
<to-reinstall>
<solvable type="package" name="grok-bot" edition="1.3.0-1" arch="x86_64" repository="_tmpRPMcache_"/>
</to-reinstall>
</install-summary>
<message type="info">正在检索： grok-bot-1.3.0-1.x86_64 (纯 RPM 文件缓存) (1/1),  98.4 MiB</message>
<progress id="fileconflict-check" name="正在检查文件冲突："/>
<progress id="fileconflict-check" name="正在检查文件冲突：" value="0"/>
<progress id="fileconflict-check" name="正在检查文件冲突：" value="100"/>
<progress id="fileconflict-check" name="正在检查文件冲突：" done="1"/>
<progress id="install-resolvable" name="(1/1) 正在安装：grok-bot-1.3.0-1.x86_64"/>
<progress id="install-resolvable" name="(1/1) 正在安装：grok-bot-1.3.0-1.x86_64" value="0"/>
<progress id="install-resolvable" name="(1/1) 正在安装：grok-bot-1.3.0-1.x86_64" value="50"/>
<progress id="install-resolvable" name="(1/1) 正在安装：grok-bot-1.3.0-1.x86_64" value="0"/>
<progress id="install-resolvable" name="(1/1) 正在安装：grok-bot-1.3.0-1.x86_64" value="99"/>
<progress id="install-resolvable" name="(1/1) 正在安装：grok-bot-1.3.0-1.x86_64" value="0"/>
<progress id="install-resolvable" name="(1/1) 正在安装：grok-bot-1.3.0-1.x86_64" done="1"/>
<progress id="33" name="运行事务后脚本"/>
<progress id="33" name="运行事务后脚本" value="0"/>
<progress id="33" name="运行事务后脚本" value="100"/>
<progress id="33" name="运行事务后脚本" done="1"/>
</stream>
"""
        parser = ZypperXmlStreamParser()
        events = []
        # Feed line by line to simulate real pipe streaming
        for line in xml_stream.splitlines(keepends=True):
            events.extend(parser.feed(line))
        events.extend(parser.close())

        install_percents = [
            e.percent
            for e in events
            if e.kind == "progress" and e.progress_id == "install-resolvable" and e.percent is not None
        ]
        self.assertEqual(install_percents, [0, 50, 50, 99, 99, 100])
        self.assertEqual(install_percents, sorted(install_percents))

        statuses = [e.message for e in events if e.kind == "status"]
        self.assertIn("正在刷新软件服务…", statuses)
        self.assertIn("正在读取软件源元数据…", statuses)
        self.assertIn("正在解析软件包依赖关系…", statuses)
        self.assertIn("正在准备安装包文件…", statuses)

        logs = [e.message for e in events if e.kind == "log"]
        self.assertTrue(any("✓ (1/1) 正在安装：grok-bot-1.3.0-1.x86_64" in line for line in logs))
        self.assertFalse(any("<stream>" in line or "<progress" in line for line in logs))
        self.assertEqual(parser.summary_counts["to-reinstall"], 1)

    def test_non_xml_fallback_does_not_crash(self) -> None:
        parser = ZypperXmlStreamParser()
        events = parser.feed("Plain text error line\nSecond line\n")
        self.assertEqual(len(events), 2)
        self.assertEqual(events[0].kind, "log")
        self.assertEqual(events[0].message, "Plain text error line")

    def test_explain_exit_code_cases(self) -> None:
        self.assertIn("取消", explain_exit_code(126, []))
        self.assertIn("正在运行", explain_exit_code(7, []))
        self.assertIn(
            "依赖解析失败",
            explain_exit_code(104, ["nothing provides libfoo.so.1()(64bit)"]),
        )
        self.assertIn(
            "签名校验被拒绝",
            explain_exit_code(8, ["Signature verification failed for foo.rpm"]),
        )
        self.assertIn(
            "跳过刷新软件源",
            explain_exit_code(106, ["Download failed (404)"]),
        )


if __name__ == "__main__":
    unittest.main()
