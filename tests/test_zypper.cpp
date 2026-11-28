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
        QVERIFY(explainExitCode(127,
                                {QStringLiteral("Error executing /home/u/.local/libexec/rpm-install-gui/rpm-install-gui-helper: Permission denied")})
                    .contains(QStringLiteral("SELinux")));
        QVERIFY(explainExitCode(7, {}).contains(QStringLiteral("正在运行")));
        QVERIFY(explainExitCode(104, {QStringLiteral("nothing provides libfoo.so.1()(64bit)")})
                    .contains(QStringLiteral("依赖解析失败")));
        QVERIFY(explainExitCode(8, {QStringLiteral("Signature verification failed for foo.rpm")})
                    .contains(QStringLiteral("签名校验被拒绝")));
        QVERIFY(explainExitCode(106, {QStringLiteral("Download failed (404)")})
                    .contains(QStringLiteral("跳过刷新软件源")));
    }

    void parsesLadybirdDependencyConflictPromptAndSolutions() {
        const QString xmlStream = QStringLiteral(
            "<?xml version='1.0'?>\n"
            "<stream>\n"
            "<message type=\"info\">正在解决软件包依赖关系...</message>\n"
            "<message type=\"info\">问题：1: 没有软件源能提供要安装的 ladybird-2026.48.0-1.fc44.x86_64 所需的 &quot;liberation-mono-fonts&quot;\n"
            " 解决方案 1： 不安装 ladybird-2026.48.0-1.fc44.x86_64\n"
            " 解决方案 2： 通过忽略一些依赖关系来断开 ladybird-2026.48.0-1.fc44.x86_64\n"
            "</message>\n"
            "<prompt id=\"1\">\n"
            "<text>通过数字从上述解决方案中选择或取消？ [1/2/c/d/?] (c): </text>\n"
            "<option value=\"1\" desc=\"选择解决方案 1\"/>\n"
            "<option value=\"2\" desc=\"选择解决方案 2\"/>\n"
            "<option default=\"1\" value=\"c\" desc=\"取消。\"/>\n"
            "</prompt>\n"
            "</stream>\n");

        ZypperXmlStreamParser parser;
        QList<InstallEvent> events;
        for (int pos = 0; pos < xmlStream.size(); pos += 17) {
            events.append(parser.feed(xmlStream.mid(pos, 17)));
        }
        events.append(parser.close());

        QList<InstallEvent> promptEvents;
        for (const InstallEvent& evt : events) {
            if (evt.kind == InstallEvent::Kind::Prompt && evt.prompt.has_value()) {
                promptEvents.append(evt);
            }
        }
        QCOMPARE(promptEvents.size(), 1);
        const auto prompt = *promptEvents.first().prompt;
        QCOMPARE(prompt.id, QStringLiteral("1"));
        QVERIFY(prompt.problemText.contains(QStringLiteral("ladybird-2026.48.0-1.fc44.x86_64")));
        QVERIFY(prompt.problemText.contains(QStringLiteral("liberation-mono-fonts")));
        QCOMPARE(prompt.options.size(), 3);
        QCOMPARE(prompt.options[0].value, QStringLiteral("1"));
        QCOMPARE(prompt.options[0].detailedDesc, QStringLiteral("不安装 ladybird-2026.48.0-1.fc44.x86_64"));
        QCOMPARE(prompt.options[1].value, QStringLiteral("2"));
        QCOMPARE(prompt.options[1].detailedDesc,
                 QStringLiteral("通过忽略一些依赖关系来断开 ladybird-2026.48.0-1.fc44.x86_64"));
        QCOMPARE(prompt.options[2].value, QStringLiteral("c"));
        QVERIFY(prompt.options[2].isDefault);
    }

    void parsesMultilineEnglishProblemSolutions() {
        QString header;
        const auto sols = rpm_gui::parseProblemSolutions(
            QStringLiteral(
                "Problem: 1: nothing provides 'foo' needed by bar-1.0.x86_64\n"
                " Solution 1: Following actions will be done:\n"
                "  do not install bar-1.0.x86_64\n"
                " Solution 2: break bar-1.0.x86_64 by ignoring some of its dependencies\n"),
            &header);
        QVERIFY(header.contains(QStringLiteral("nothing provides 'foo'")));
        QVERIFY(sols.value(QStringLiteral("1")).contains(QStringLiteral("do not install bar-1.0.x86_64")));
        QVERIFY(sols.value(QStringLiteral("2")).contains(QStringLiteral("ignoring some of its dependencies")));
    }

    void parsesPromptDescriptionProblemAndSolutions() {
        const QString xmlStream = QStringLiteral(
            "<?xml version='1.0'?>\n"
            "<stream>\n"
            "<prompt id=\"1\">\n"
            "<text>请通过数字从以上解决方案中选择，或取消</text>\n"
            "<description>问题：1: 没有软件源能提供要安装的 future-island-0.2.1-1.opensuse_tumbleweed.x86_64 所需的 &quot;qt6qmlimport(IslandKit.1)&quot;\n"
            " 解决方案 1： 不安装 future-island-0.2.1-1.opensuse_tumbleweed.x86_64\n"
            " 解决方案 2： 通过忽略一些依赖关系来断开 future-island-0.2.1-1.opensuse_tumbleweed.x86_64\n"
            "</description>\n"
            "<option value=\"1\" desc=\"选择解决方案 1\"/>\n"
            "<option value=\"2\" desc=\"选择解决方案 2\"/>\n"
            "<option default=\"1\" value=\"c\" desc=\"取消\"/>\n"
            "</prompt>\n"
            "</stream>\n");

        ZypperXmlStreamParser parser;
        QList<InstallEvent> events = parser.feed(xmlStream);
        events.append(parser.close());

        QList<InstallEvent> promptEvents;
        for (const InstallEvent& evt : events) {
            if (evt.kind == InstallEvent::Kind::Prompt && evt.prompt.has_value()) {
                promptEvents.append(evt);
            }
        }
        QCOMPARE(promptEvents.size(), 1);
        const auto prompt = *promptEvents.first().prompt;
        QCOMPARE(prompt.id, QStringLiteral("1"));
        QVERIFY(prompt.problemText.contains(QStringLiteral("qt6qmlimport(IslandKit.1)")));
        QVERIFY(!prompt.problemText.contains(QStringLiteral("解决方案 1")));
        QVERIFY(prompt.description.isEmpty());
        QCOMPARE(prompt.options.size(), 3);
        QCOMPARE(prompt.options[0].detailedDesc,
                 QStringLiteral("不安装 future-island-0.2.1-1.opensuse_tumbleweed.x86_64"));
        QCOMPARE(prompt.options[1].detailedDesc,
                 QStringLiteral("通过忽略一些依赖关系来断开 future-island-0.2.1-1.opensuse_tumbleweed.x86_64"));
    }
};

QTEST_MAIN(TestZypper)
#include "test_zypper.moc"
