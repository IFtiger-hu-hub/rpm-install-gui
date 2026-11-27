#include "core/launcher.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTextStream>

namespace rpm_gui {

namespace {

constexpr QLatin1String kApplicationsPrefix("/usr/share/applications/");

}  // namespace

std::optional<DesktopAppEntry> parseDesktopFile(const QString& desktopPath) {
    const QFileInfo info(desktopPath);
    if (!info.exists() || !info.isFile()) {
        return std::nullopt;
    }

    QFile file(desktopPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return std::nullopt;
    }

    QHash<QString, QString> entries;
    bool inDesktopEntry = false;
    QTextStream stream(&file);

    while (!stream.atEnd()) {
        const QString line = stream.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            inDesktopEntry = (line == QLatin1String("[Desktop Entry]"));
            continue;
        }
        if (!inDesktopEntry) {
            continue;
        }
        const int eqIdx = line.indexOf(QLatin1Char('='));
        if (eqIdx <= 0) {
            continue;
        }
        const QString key = line.left(eqIdx).trimmed();
        const QString val = line.mid(eqIdx + 1).trimmed();
        entries.insert(key, val);
    }

    if (entries.value(QStringLiteral("Type")) != QLatin1String("Application")) {
        return std::nullopt;
    }
    if (entries.value(QStringLiteral("NoDisplay")).toLower() == QLatin1String("true") ||
        entries.value(QStringLiteral("Hidden")).toLower() == QLatin1String("true")) {
        return std::nullopt;
    }
    if (entries.value(QStringLiteral("Exec")).isEmpty()) {
        return std::nullopt;
    }

    QString name = entries.value(QStringLiteral("Name[zh_CN]"));
    if (name.isEmpty()) {
        name = entries.value(QStringLiteral("Name"));
    }
    if (name.isEmpty()) {
        name = info.completeBaseName();
    }

    return DesktopAppEntry{
        name,
        info.fileName(),
        desktopPath,
        entries.value(QStringLiteral("Icon")),
    };
}

QList<DesktopAppEntry> findLaunchableApps(
    const QList<PackageInfo>& packages,
    const QString& applicationsDirOverride) {
    QList<DesktopAppEntry> result;
    QSet<QString> seenIds;

    for (const PackageInfo& pkg : packages) {
        for (const QString& fileStr : pkg.files) {
            if (!fileStr.endsWith(QLatin1String(".desktop"))) {
                continue;
            }
            QString candidate;
            if (!applicationsDirOverride.isEmpty()) {
                candidate = QDir(applicationsDirOverride).filePath(QFileInfo(fileStr).fileName());
            } else if (fileStr.startsWith(kApplicationsPrefix)) {
                candidate = fileStr;
            } else {
                continue;
            }

            const std::optional<DesktopAppEntry> parsed = parseDesktopFile(candidate);
            if (parsed.has_value() && !seenIds.contains(parsed->desktopId)) {
                seenIds.insert(parsed->desktopId);
                result.append(*parsed);
            }
        }
    }

    return result;
}

bool launchDesktopApp(const DesktopAppEntry& entry) {
    const QString kioclient = QStandardPaths::findExecutable(QStringLiteral("kioclient"));
    if (!kioclient.isEmpty()) {
        return QProcess::startDetached(kioclient, {QStringLiteral("exec"), entry.desktopPath});
    }

    const QString gtkLaunch = QStandardPaths::findExecutable(QStringLiteral("gtk-launch"));
    if (!gtkLaunch.isEmpty()) {
        return QProcess::startDetached(gtkLaunch, {entry.desktopId});
    }
    return false;
}

}  // namespace rpm_gui
