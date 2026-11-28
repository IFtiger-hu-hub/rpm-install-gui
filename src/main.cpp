#include "core/desktop_integration.hpp"
#include "core/models.hpp"
#include "ui/main_window.hpp"
#include "ui/widgets.hpp"

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QMetaType>
#include <QTextStream>

#include <cstdio>

#ifndef RPM_INSTALL_GUI_VERSION
#define RPM_INSTALL_GUI_VERSION "0.4.1"
#endif

int main(int argc, char* argv[]) {
    qRegisterMetaType<rpm_gui::PackageInfo>("rpm_gui::PackageInfo");
    qRegisterMetaType<QList<rpm_gui::PackageInfo>>("QList<rpm_gui::PackageInfo>");
    qRegisterMetaType<rpm_gui::PromptOption>("rpm_gui::PromptOption");
    qRegisterMetaType<rpm_gui::PromptRequest>("rpm_gui::PromptRequest");
    qRegisterMetaType<rpm_gui::InstallEvent>("rpm_gui::InstallEvent");
    qRegisterMetaType<rpm_gui::InstallResult>("rpm_gui::InstallResult");

    // Support --version and --set-default cleanly even without a display server.
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QLatin1String("--version") || arg == QLatin1String("-v")) {
            std::printf("rpm-install-gui %s\n", RPM_INSTALL_GUI_VERSION);
            return 0;
        }
        if (arg == QLatin1String("--set-default")) {
            QString msg;
            const bool ok = rpm_gui::setAsDefaultRpmHandler(&msg);
            QTextStream(ok ? stdout : stderr) << msg << Qt::endl;
            return ok ? 0 : 1;
        }
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("rpm-install-gui"));
    app.setApplicationDisplayName(QStringLiteral("RPM 软件包安装器"));
    app.setApplicationVersion(QStringLiteral(RPM_INSTALL_GUI_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("rpm-install-gui"));
    app.setWindowIcon(rpm_gui::loadAppIcon());

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Graphical RPM package installer for openSUSE."));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption setDefaultOpt(
        QStringLiteral("set-default"),
        QStringLiteral("Register rpm-install-gui as the default handler for .rpm files and exit."));
    parser.addOption(setDefaultOpt);
    parser.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Optional path(s) to local .rpm files."));
    parser.process(app);

    rpm_gui::MainWindow window(parser.positionalArguments());
    window.show();
    return app.exec();
}
