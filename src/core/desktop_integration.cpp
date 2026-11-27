#include "core/desktop_integration.hpp"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>

namespace rpm_gui {

namespace {

void updateMimeappsFile(const QString& filePath, const QString& mimeType, const QString& desktopId) {
    const QFileInfo info(filePath);
    QDir().mkpath(info.absolutePath());

    QStringList lines;
    QFile readFile(filePath);
    if (readFile.exists() && readFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString content = QString::fromUtf8(readFile.readAll());
        lines = content.split(QLatin1Char('\n'));
        if (!lines.isEmpty() && lines.last().isEmpty()) {
            lines.removeLast();
        }
    }

    const QString prefix = mimeType + QLatin1Char('=');
    const QString newEntry = prefix + desktopId;

    bool inDefaultSection = false;
    int defaultHeaderIdx = -1;
    bool updated = false;
    QStringList result;

    for (const QString& line : lines) {
        const QString stripped = line.trimmed();
        if (stripped.startsWith(QLatin1Char('[')) && stripped.endsWith(QLatin1Char(']'))) {
            if (inDefaultSection && !updated) {
                result.append(newEntry);
                updated = true;
            }
            inDefaultSection = (stripped == QLatin1String("[Default Applications]"));
            if (inDefaultSection) {
                defaultHeaderIdx = result.size();
            }
            result.append(line);
            continue;
        }

        if (inDefaultSection && stripped.startsWith(prefix)) {
            if (!updated) {
                result.append(newEntry);
                updated = true;
            }
            continue;
        }

        result.append(line);
    }

    if (!updated) {
        if (defaultHeaderIdx < 0) {
            if (!result.isEmpty() && !result.last().trimmed().isEmpty()) {
                result.append(QString());
            }
            result.append(QStringLiteral("[Default Applications]"));
            result.append(newEntry);
        } else {
            result.append(newEntry);
        }
    }

    QFile writeFile(filePath);
    if (writeFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        writeFile.write((result.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
    }
}

}  // namespace

bool isDefaultRpmHandler() {
    const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
    if (xdgMime.isEmpty()) {
        return false;
    }

    QProcess proc;
    proc.start(xdgMime, {QStringLiteral("query"), QStringLiteral("default"), QStringLiteral("application/x-rpm")});
    if (!proc.waitForFinished(5000)) {
        proc.kill();
        return false;
    }
    return proc.exitCode() == 0 &&
           QString::fromUtf8(proc.readAllStandardOutput()).trimmed() == QLatin1String(kDesktopId);
}

bool setAsDefaultRpmHandler(QString* messageOut) {
    const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
    const QStringList mimeTypes{
        QStringLiteral("application/x-rpm"),
        QStringLiteral("application/x-redhat-package-manager"),
    };

    if (!xdgMime.isEmpty()) {
        for (const QString& mime : mimeTypes) {
            QProcess proc;
            proc.start(xdgMime, {QStringLiteral("default"), QLatin1String(kDesktopId), mime});
            if (!proc.waitForFinished(10000)) {
                proc.kill();
            }
        }
    }

    QString configHome = QString::fromUtf8(qgetenv("XDG_CONFIG_HOME"));
    if (configHome.isEmpty()) {
        configHome = QDir::home().filePath(QStringLiteral(".config"));
    }

    const QStringList mimeFiles{
        QDir(configHome).filePath(QStringLiteral("mimeapps.list")),
        QDir(configHome).filePath(QStringLiteral("kde-mimeapps.list")),
    };
    for (const QString& target : mimeFiles) {
        for (const QString& mime : mimeTypes) {
            updateMimeappsFile(target, mime, QLatin1String(kDesktopId));
        }
    }

    const QString kbuild = QStandardPaths::findExecutable(QStringLiteral("kbuildsycoca6"));
    if (!kbuild.isEmpty()) {
        QProcess proc;
        proc.start(kbuild, {QStringLiteral("--noincremental")});
        if (!proc.waitForFinished(15000)) {
            proc.kill();
        }
    }

    if (messageOut) {
        *messageOut = QStringLiteral("已将 RPM 软件包安装器设为双击 .rpm 的默认打开方式。");
    }
    return true;
}

}  // namespace rpm_gui
