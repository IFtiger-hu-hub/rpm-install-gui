#include "core/zypper_parser.hpp"

#include <QtTest>

using rpm_gui::InstallEvent;
using rpm_gui::ZypperXmlStreamParser;
using rpm_gui::explainExitCode;

class TestZypper : public QObject {
    Q_OBJECT

private slots:
    void realGrokBotXmlStreamSmoothingAndCleanLogs() {
        const QString xmlStream = QStringLiteral(
            "<?xml version='1.0'?>\n"
            "<stream>\n"
            "<message type=\"info\">&quot;/home/hu-hub/Downloads/grok-bot-1.3.0-1.x86_64.rpm&quot; 看起来是个 RPM 文件，将尝试使用。</message>\n"
            "<message type=\"info\">正在刷新服务 &apos;NVIDIA&apos;。</message>\n"
            "<message type=\"info\">正在加载软件源数据...</message>\n"
            "<message type=\"info\">正在读取已安装的软件包...</message>\n"
            "<message type=\"info\">正在解决软件包依赖关系...</message>\n"
            "<install-summary download-size=\"103178173\" packages-to-change=\"1\">\n"
            "<to-reinstall>\n"
            "<solvable type=\"package\" name=\"grok-bot\" edition=\"1.3.0-1\" arch=\"x86_64\" repository=\"_tmpRPMcache_\"/>\n"
            "</to-reinstall>\n"
            "</install-summary>\n"
            "<message type=\"info\">正在检索： grok-bot-1.3.0-1.x86_64 (纯 RPM 文件缓存) (1/1),  98.4 MiB</message>\n"
            "<progress id=\"fileconflict-check\" name=\"正在检查文件冲突：\"/>\n"
            "<progress id=\"fileconflict-check\" name=\"正在检查文件冲突：\" value=\"0\"/>\n"
            "<progress id=\"fileconflict-check\" name=\"正在检查文件冲突：\" value=\"100\"/>\n"
            "<progress id=\"fileconflict-check\" name=\"正在检查文件冲突：\" done=\"1\"/>\n"
            "<progress id=\"install-resolvable\" name=\"(1/1) 正在安装：grok-bot-1.3.0-1.x86_64\"/>\n"
            "<progress id=\"install-resolvable\" name=\"(1/1) 正在安装：grok-bot-1.3.0-1.x86_64\" value=\"0\"/>\n"
            "<progress id=\"install-resolvable\" name=\"(1/1) 正在安装：grok-bot-1.3.0-1.x86_64\" value=\"50\"/>\n"
            "<progress id=\"install-resolvable\" name=\"(1/1) 正在安装：grok-bot-1.3.0-1.x86_64\" value=\"0\"/>\n"
            "<progress id=\"install-resolvable\" name=\"(1/1) 正在安装：grok-bot-1.3.0-1.x86_64\" value=\"99\"/>\n"
            "<progress id=\"install-resolvable\" name=\"(1/1) 正在安装：grok-bot-1.3.0-1.x86_64\" value=\"0\"/>\n"
            "<progress id=\"install-resolvable\" name=\"(1/1) 正在安装：grok-bot-1.3.0-1.x86_64\" done=\"1\"/>\n"
            "<progress id=\"33\" name=\"运行事务后脚本\"/>\n"
            "<progress id=\"33\" name=\"运行事务后脚本\" value=\"0\"/>\n"
            "<progress id=\"33\" name=\"运行事务后脚本\" value=\"100\"/>\n"
            "<progress id=\"33\" name=\"运行事务后脚本\" done=\"1\"/>\n"
            "</stream>\n");

        ZypperXmlStreamParser parser;
        QList<InstallEvent> events;
        // Feed in small irregular 19-char chunks to stress-test incremental XML state machine.
        for (int pos = 0; pos < xmlStream.size(); pos += 19) {
            events.append(parser.feed(xmlStream.mid(pos, 19)));
        }
        events.append(parser.close());

        QList<int> installPercents;
        QStringList statuses;
        QStringList logs;
        for (const InstallEvent& evt : events) {
            if (evt.kind == InstallEvent::Kind::Progress &&
                evt.progressId == QLatin1String("install-resolvable") &&
                evt.percent.has_value()) {
                installPercents.append(*evt.percent);
            } else if (evt.kind == InstallEvent::Kind::Status) {
                statuses.append(evt.message);
            } else if (evt.kind == InstallEvent::Kind::Log) {
                logs.append(evt.message);
            }
        }

        const QList<int> expected{0, 50, 50, 99, 99, 100};
        QCOMPARE(installPercents, expected);
        QVERIFY(statuses.contains(QStringLiteral("正在刷新软件服务…")));
        QVERIFY(statuses.contains(QStringLiteral("正在读取软件源元数据…")));
        QVERIFY(statuses.contains(QStringLiteral("正在解析软件包依赖关系…")));
        QVERIFY(statuses.contains(QStringLiteral("正在准备安装包文件…")));
        QVERIFY(logs.contains(QStringLiteral("✓ (1/1) 正在安装：grok-bot-1.3.0-1.x86_64")));
        for (const QString& line : logs) {
            QVERIFY(!line.contains(QLatin1String("<stream>")));
            QVERIFY(!line.contains(QLatin1String("<progress")));
        }
        QCOMPARE(parser.summaryCount(QStringLiteral("to-reinstall")), 1);
    }

    void nonXmlFallbackDoesNotCrash() {
        ZypperXmlStreamParser parser;
        const QList<InstallEvent> events =
            parser.feed(QStringLiteral("Plain text error line\nSecond line\n"));
        QCOMPARE(events.size(), 2);
        QCOMPARE(events[0].kind, InstallEvent::Kind::Log);
        QCOMPARE(events[0].message, QStringLiteral("Plain text error line"));
    }

    void explainExitCodeCases() {
        QVERIFY(explainExitCode(126, {}).contains(QStringLiteral("取消")));
        QVERIFY(explainExitCode(7, {}).contains(QStringLiteral("正在运行")));
        QVERIFY(explainExitCode(104, {QStringLiteral("nothing provides libfoo.so.1()(64bit)")})
                    .contains(QStringLiteral("依赖解析失败")));
        QVERIFY(explainExitCode(8, {QStringLiteral("Signature verification failed for foo.rpm")})
                    .contains(QStringLiteral("签名校验被拒绝")));
        QVERIFY(explainExitCode(106, {QStringLiteral("Download failed (404)")})
                    .contains(QStringLiteral("跳过刷新软件源")));
    }
};

QTEST_MAIN(TestZypper)
#include "test_zypper.moc"
