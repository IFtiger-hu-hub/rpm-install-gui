#include "core/launcher.hpp"

#include <QDir>
#include <QFile>
#include <QtTest>

using rpm_gui::DesktopAppEntry;
using rpm_gui::PackageInfo;
using rpm_gui::findLaunchableApps;

class TestLauncher : public QObject {
    Q_OBJECT

private slots:
    void discoversZhCnApplicationAndSkipsNoDisplay() {
        QTemporaryDir tmpDir;
        QVERIFY(tmpDir.isValid());
        const QDir appDir(tmpDir.path());

        QFile demoFile(appDir.filePath(QStringLiteral("demo.desktop")));
        QVERIFY(demoFile.open(QIODevice::WriteOnly | QIODevice::Text));
        demoFile.write(
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Demo App\n"
            "Name[zh_CN]=演示应用\n"
            "Exec=demo-app %U\n"
            "Icon=demo\n");
        demoFile.close();

        QFile helperFile(appDir.filePath(QStringLiteral("helper.desktop")));
        QVERIFY(helperFile.open(QIODevice::WriteOnly | QIODevice::Text));
        helperFile.write(
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Hidden Helper\n"
            "Exec=demo-helper\n"
            "NoDisplay=true\n");
        helperFile.close();

        PackageInfo pkg;
        pkg.name = QStringLiteral("demo-app");
        pkg.files = {
            QStringLiteral("/usr/bin/demo-app"),
            QStringLiteral("/usr/share/applications/demo.desktop"),
            QStringLiteral("/usr/share/applications/helper.desktop"),
            QStringLiteral("/usr/share/kio/servicemenus/demo.desktop"),
        };

        const QList<DesktopAppEntry> apps = findLaunchableApps({pkg}, appDir.path());
        QCOMPARE(apps.size(), 1);
        QCOMPARE(apps[0].name, QStringLiteral("演示应用"));
        QCOMPARE(apps[0].desktopId, QStringLiteral("demo.desktop"));
    }
};

QTEST_MAIN(TestLauncher)
#include "test_launcher.moc"
