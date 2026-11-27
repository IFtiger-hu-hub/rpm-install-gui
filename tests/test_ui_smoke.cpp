#include "ui/main_window.hpp"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QtTest>

using rpm_gui::InstallResult;
using rpm_gui::MainWindow;
using rpm_gui::SignatureLevel;

namespace {

QString buildMinimalTestRpm(const QString& workdir) {
    const QDir base(workdir);
    const QString topdir = base.filePath(QStringLiteral("rpmbuild"));
    for (const char* sub : {"BUILD", "BUILDROOT", "RPMS", "SOURCES", "SPECS", "SRPMS"}) {
        QDir().mkpath(QDir(topdir).filePath(QLatin1String(sub)));
    }

    const QString specPath = QDir(topdir).filePath(QStringLiteral("SPECS/hello-gui-test.spec"));
    QFile specFile(specPath);
    if (!specFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return {};
    }
    specFile.write(
        "Name:           hello-gui-test-pkg\n"
        "Version:        1.2.3\n"
        "Release:        4\n"
        "Summary:        Minimal test RPM for rpm-install-gui\n"
        "License:        MIT\n"
        "BuildArch:      noarch\n"
        "URL:            https://example.org/hello-gui-test\n"
        "\n"
        "%description\n"
        "A temporary unsigned test RPM package.\n"
        "\n"
        "%install\n"
        "mkdir -p %{buildroot}/usr/share/doc/hello-gui-test-pkg\n"
        "echo \"hello\" > %{buildroot}/usr/share/doc/hello-gui-test-pkg/README.txt\n"
        "\n"
        "%files\n"
        "/usr/share/doc/hello-gui-test-pkg/README.txt\n");
    specFile.close();

    QProcess proc;
    proc.start(
        QStringLiteral("rpmbuild"),
        {QStringLiteral("--define"), QStringLiteral("_topdir %1").arg(topdir), QStringLiteral("-bb"), specPath});
    if (!proc.waitForFinished(30000) || proc.exitCode() != 0) {
        return {};
    }

    QDirIterator it(QDir(topdir).filePath(QStringLiteral("RPMS")),
                    {QStringLiteral("*.rpm")},
                    QDir::Files,
                    QDirIterator::Subdirectories);
    return it.hasNext() ? it.next() : QString();
}

}  // namespace

class TestUiSmoke : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        qRegisterMetaType<rpm_gui::PackageInfo>("rpm_gui::PackageInfo");
        qRegisterMetaType<QList<rpm_gui::PackageInfo>>("QList<rpm_gui::PackageInfo>");
        qRegisterMetaType<rpm_gui::PromptOption>("rpm_gui::PromptOption");
        qRegisterMetaType<rpm_gui::PromptRequest>("rpm_gui::PromptRequest");
        qRegisterMetaType<rpm_gui::InstallEvent>("rpm_gui::InstallEvent");
        qRegisterMetaType<rpm_gui::InstallResult>("rpm_gui::InstallResult");
    }

    void mainWindowFeaturesWithRealUnsignedRpm() {
        if (QStandardPaths::findExecutable(QStringLiteral("rpmbuild")).isEmpty()) {
            QSKIP("rpmbuild not available");
        }
        QTemporaryDir tmpDir;
        QVERIFY(tmpDir.isValid());
        const QString rpmPath = buildMinimalTestRpm(tmpDir.path());
        QVERIFY(!rpmPath.isEmpty());

        MainWindow win({rpmPath});
        QVERIFY(win.waitForInspect(5000));

        QCOMPARE(win.currentPage(), MainWindow::PageInfo);
        QCOMPARE(win.packages().size(), 1);
        const auto pkg = win.packages().first();
        QCOMPARE(pkg.name, QStringLiteral("hello-gui-test-pkg"));
        QCOMPARE(pkg.signature.level, SignatureLevel::Unsigned);
        QVERIFY(win.installButton()->isEnabled());
        QCOMPARE(win.installButton()->text(), QStringLiteral("安装"));

        // Expandable signature details
        QVERIFY(!win.signatureBanner()->isDetailsVisible());
        win.signatureBanner()->setDetailsExpanded(true);
        QVERIFY(win.signatureBanner()->detailsText().toLower().contains(QLatin1String("digest")));

        // Searchable file list filter
        QCOMPARE(win.filesTab()->visibleCount(), 1);
        win.filesTab()->setFilterText(QStringLiteral("nonexistent-pattern"));
        QCOMPARE(win.filesTab()->visibleCount(), 0);
        win.filesTab()->setFilterText(QStringLiteral("README.txt"));
        QCOMPARE(win.filesTab()->visibleCount(), 1);

        // No-refresh checkbox defaults to unchecked
        QVERIFY(!win.noRefreshCheckBox()->isChecked());
        win.noRefreshCheckBox()->setChecked(true);
        QVERIFY(win.noRefreshCheckBox()->isChecked());

        // Result page shows clean readable logs without raw XML
        InstallResult res;
        res.success = true;
        res.exitCode = 0;
        res.summary = QStringLiteral("安装完成，共处理 1 个软件包（用时 1.2 秒）。");
        res.installedCount = 1;
        res.logs = QStringLiteral("正在读取软件源元数据…\n✓ (1/1) 正在安装：hello-gui-test-pkg");
        win.handleInstallFinished(res);

        QCOMPARE(win.currentPage(), MainWindow::PageResult);
        QVERIFY(!win.resultLogsPanel()->text().contains(QLatin1String("<stream>")));
        win.close();
    }
};

QTEST_MAIN(TestUiSmoke)
#include "test_ui_smoke.moc"
