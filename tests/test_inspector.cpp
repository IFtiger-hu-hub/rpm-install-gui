#include "core/inspector.hpp"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QtTest>

using rpm_gui::EvrTuple;
using rpm_gui::InstallAction;
using rpm_gui::PackageInfo;
using rpm_gui::SignatureLevel;
using rpm_gui::compareEvr;
using rpm_gui::inspectRpm;
using rpm_gui::validateRpmFile;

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
        "A temporary unsigned test RPM package used to verify metadata and signature inspection.\n"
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

class TestInspector : public QObject {
    Q_OBJECT

private slots:
    void compareEvrOrdering() {
        QCOMPARE(compareEvr({"0", "1.0", "1"}, {"0", "2.0", "1"}), -1);
        QCOMPARE(compareEvr({"0", "2.0", "1"}, {"0", "2.0", "1"}), 0);
        QCOMPARE(compareEvr({"0", "2.1", "1"}, {"0", "2.0", "9"}), 1);
        QCOMPARE(compareEvr({"1", "1.0", "1"}, {"0", "9.9", "9"}), 1);
        QCOMPARE(compareEvr({"0", "1.0~rc1", "1"}, {"0", "1.0", "1"}), -1);
        QCOMPARE(compareEvr({"0", "1.0^git1", "1"}, {"0", "1.0", "1"}), 1);
    }

    void rejectsInvalidRpmFiles() {
        QTemporaryDir tmpDir;
        QVERIFY(tmpDir.isValid());
        const QDir root(tmpDir.path());

        const QString fakePath = root.filePath(QStringLiteral("fake.rpm"));
        QFile fake(fakePath);
        QVERIFY(fake.open(QIODevice::WriteOnly));
        fake.write("NOT_AN_RPM_ARCHIVE");
        fake.close();

        QString err;
        QVERIFY(validateRpmFile(fakePath, &err).isEmpty());
        QVERIFY(!err.isEmpty());

        QVERIFY(validateRpmFile(root.filePath(QStringLiteral("missing.rpm")), &err).isEmpty());
        QVERIFY(validateRpmFile(root.path(), &err).isEmpty());
    }

    void inspectsRealBuiltUnsignedRpm() {
        if (QStandardPaths::findExecutable(QStringLiteral("rpmbuild")).isEmpty()) {
            QSKIP("rpmbuild not available");
        }
        QTemporaryDir tmpDir;
        QVERIFY(tmpDir.isValid());
        const QString rpmPath = buildMinimalTestRpm(tmpDir.path());
        QVERIFY(!rpmPath.isEmpty());

        QString err;
        const std::optional<PackageInfo> info = inspectRpm(rpmPath, &err);
        QVERIFY2(info.has_value(), qPrintable(err));
        QCOMPARE(info->name, QStringLiteral("hello-gui-test-pkg"));
        QCOMPARE(info->version, QStringLiteral("1.2.3"));
        QCOMPARE(info->release, QStringLiteral("4"));
        QCOMPARE(info->evrDisplay(), QStringLiteral("1.2.3-4"));
        QCOMPARE(info->arch, QStringLiteral("noarch"));
        QCOMPARE(info->license, QStringLiteral("MIT"));
        QCOMPARE(info->url, QStringLiteral("https://example.org/hello-gui-test"));
        QCOMPARE(info->action, InstallAction::Install);
        QVERIFY(!info->installedEvr.has_value());
        QCOMPARE(info->signature.level, SignatureLevel::Unsigned);
        QVERIFY(info->signature.needsIgnoreConfirmation());
        QVERIFY(info->files.contains(QStringLiteral("/usr/share/doc/hello-gui-test-pkg/README.txt")));
    }
};

QTEST_MAIN(TestInspector)
#include "test_inspector.moc"
