#include "core/inspector.hpp"

#include "core/signature.hpp"

#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSet>

namespace rpm_gui {

namespace {

constexpr unsigned char kRpmMagic[4] = {0xED, 0xAB, 0xEE, 0xDB};

bool isAsciiDigit(QChar ch) {
    return ch >= QLatin1Char('0') && ch <= QLatin1Char('9');
}

bool isAsciiAlpha(QChar ch) {
    return (ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) ||
           (ch >= QLatin1Char('A') && ch <= QLatin1Char('Z'));
}

bool isAsciiAlnum(QChar ch) {
    return isAsciiDigit(ch) || isAsciiAlpha(ch);
}

/// Standard RPM rpmvercmp algorithm for comparing a version or release string.
int rpmvercmp(const QString& a, const QString& b) {
    if (a == b) {
        return 0;
    }

    int ia = 0;
    int ib = 0;
    const int la = a.size();
    const int lb = b.size();

    while (ia < la || ib < lb) {
        while (ia < la && !isAsciiAlnum(a[ia]) && a[ia] != QLatin1Char('~') && a[ia] != QLatin1Char('^')) {
            ++ia;
        }
        while (ib < lb && !isAsciiAlnum(b[ib]) && b[ib] != QLatin1Char('~') && b[ib] != QLatin1Char('^')) {
            ++ib;
        }

        // Handle tilde (~): sorts earlier than anything, including end-of-string.
        if ((ia < la && a[ia] == QLatin1Char('~')) || (ib < lb && b[ib] == QLatin1Char('~'))) {
            if (ia >= la || a[ia] != QLatin1Char('~')) {
                return 1;
            }
            if (ib >= lb || b[ib] != QLatin1Char('~')) {
                return -1;
            }
            ++ia;
            ++ib;
            continue;
        }

        // Handle caret (^): sorts after end-of-string, before any non-caret segment.
        if ((ia < la && a[ia] == QLatin1Char('^')) || (ib < lb && b[ib] == QLatin1Char('^'))) {
            if (ia >= la) {
                return -1;
            }
            if (ib >= lb) {
                return 1;
            }
            if (a[ia] != QLatin1Char('^')) {
                return 1;
            }
            if (b[ib] != QLatin1Char('^')) {
                return -1;
            }
            ++ia;
            ++ib;
            continue;
        }

        if (ia >= la || ib >= lb) {
            break;
        }

        const bool isNumA = isAsciiDigit(a[ia]);
        const bool isNumB = isAsciiDigit(b[ib]);

        if (isNumA != isNumB) {
            return isNumA ? 1 : -1;
        }

        const int startA = ia;
        const int startB = ib;
        if (isNumA) {
            while (ia < la && isAsciiDigit(a[ia])) {
                ++ia;
            }
            while (ib < lb && isAsciiDigit(b[ib])) {
                ++ib;
            }
            // Strip leading zeros for numeric comparison.
            int nzA = startA;
            while (nzA < ia && a[nzA] == QLatin1Char('0')) {
                ++nzA;
            }
            int nzB = startB;
            while (nzB < ib && b[nzB] == QLatin1Char('0')) {
                ++nzB;
            }
            const int lenA = ia - nzA;
            const int lenB = ib - nzB;
            if (lenA != lenB) {
                return lenA > lenB ? 1 : -1;
            }
            for (int k = 0; k < lenA; ++k) {
                if (a[nzA + k] != b[nzB + k]) {
                    return a[nzA + k] > b[nzB + k] ? 1 : -1;
                }
            }
        } else {
            while (ia < la && isAsciiAlpha(a[ia])) {
                ++ia;
            }
            while (ib < lb && isAsciiAlpha(b[ib])) {
                ++ib;
            }
            const QString segA = a.mid(startA, ia - startA);
            const QString segB = b.mid(startB, ib - startB);
            if (segA != segB) {
                return segA > segB ? 1 : -1;
            }
        }
    }

    if (ia >= la && ib >= lb) {
        return 0;
    }
    return ia < la ? 1 : -1;
}

struct CommandResult {
    int exitCode = -1;
    QString stdoutText;
    QString stderrText;
};

CommandResult runRpmCommand(const QStringList& args) {
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    proc.setProcessEnvironment(env);
    proc.start(QStringLiteral("rpm"), args);
    if (!proc.waitForStarted(5000)) {
        return {-1, {}, proc.errorString()};
    }
    if (!proc.waitForFinished(30000)) {
        proc.kill();
        return {-1, {}, QStringLiteral("rpm 查询超时")};
    }
    return {
        proc.exitCode(),
        QString::fromUtf8(proc.readAllStandardOutput()),
        QString::fromUtf8(proc.readAllStandardError()),
    };
}

QString cleanField(const QString& value) {
    const QString trimmed = value.trimmed();
    return trimmed == QLatin1String("(none)") ? QString() : trimmed;
}

QString formatEvr(const EvrTuple& evr) {
    const QString vr =
        evr.release.isEmpty() ? evr.version : QStringLiteral("%1-%2").arg(evr.version, evr.release);
    if (!evr.epoch.isEmpty() && evr.epoch != QLatin1String("0") && evr.epoch != QLatin1String("(none)")) {
        return QStringLiteral("%1:%2").arg(evr.epoch, vr);
    }
    return vr;
}

void queryInstalledState(
    const QString& name,
    const EvrTuple& candidate,
    std::optional<QString>& installedEvrOut,
    InstallAction& actionOut) {
    const CommandResult res = runRpmCommand({
        QStringLiteral("-q"),
        QStringLiteral("--qf"),
        QStringLiteral("%{EPOCHNUM}\t%{VERSION}\t%{RELEASE}\n"),
        QStringLiteral("--"),
        name,
    });
    if (res.exitCode != 0 || res.stdoutText.trimmed().isEmpty()) {
        installedEvrOut = std::nullopt;
        actionOut = InstallAction::Install;
        return;
    }

    QList<EvrTuple> installedList;
    const QStringList lines = res.stdoutText.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        const QStringList parts = line.trimmed().split(QLatin1Char('\t'));
        if (parts.size() == 3) {
            installedList.append(EvrTuple{parts[0], parts[1], parts[2]});
        }
    }
    if (installedList.isEmpty()) {
        installedEvrOut = std::nullopt;
        actionOut = InstallAction::Install;
        return;
    }

    EvrTuple highest = installedList.first();
    for (int i = 1; i < installedList.size(); ++i) {
        if (compareEvr(installedList[i], highest) > 0) {
            highest = installedList[i];
        }
    }

    installedEvrOut = formatEvr(highest);
    const int cmp = compareEvr(candidate, highest);
    if (cmp > 0) {
        actionOut = InstallAction::Upgrade;
    } else if (cmp == 0) {
        actionOut = InstallAction::Reinstall;
    } else {
        actionOut = InstallAction::Downgrade;
    }
}

}  // namespace

QString validateRpmFile(const QString& path, QString* errorOut) {
    const QFileInfo info(path);
    if (!info.exists()) {
        if (errorOut) {
            *errorOut = QStringLiteral("找不到文件：%1").arg(path);
        }
        return {};
    }
    if (!info.isFile()) {
        if (errorOut) {
            *errorOut = QStringLiteral("目标不是普通文件：%1").arg(path);
        }
        return {};
    }

    const QString canonical = info.canonicalFilePath();
    QFile file(canonical);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QStringLiteral("无法读取文件 %1：%2").arg(path, file.errorString());
        }
        return {};
    }

    const QByteArray magic = file.read(4);
    if (magic.size() != 4 ||
        static_cast<unsigned char>(magic[0]) != kRpmMagic[0] ||
        static_cast<unsigned char>(magic[1]) != kRpmMagic[1] ||
        static_cast<unsigned char>(magic[2]) != kRpmMagic[2] ||
        static_cast<unsigned char>(magic[3]) != kRpmMagic[3]) {
        if (errorOut) {
            *errorOut = QStringLiteral("文件不是有效的 RPM 安装包：%1").arg(info.fileName());
        }
        return {};
    }
    return canonical;
}

int compareEvr(const EvrTuple& candidate, const EvrTuple& installed) {
    bool okA = false;
    bool okB = false;
    const qint64 ea = candidate.epoch.toLongLong(&okA);
    const qint64 eb = installed.epoch.toLongLong(&okB);
    const qint64 numA = okA ? ea : 0;
    const qint64 numB = okB ? eb : 0;
    if (numA != numB) {
        return numA > numB ? 1 : -1;
    }

    const int verCmp = rpmvercmp(candidate.version, installed.version);
    if (verCmp != 0) {
        return verCmp;
    }

    return rpmvercmp(candidate.release, installed.release);
}

std::optional<PackageInfo> inspectRpm(const QString& path, QString* errorOut) {
    const QString resolved = validateRpmFile(path, errorOut);
    if (resolved.isEmpty()) {
        return std::nullopt;
    }

    const qint64 fileSize = QFileInfo(resolved).size();
    const QString queryFormat = QStringList{
        QStringLiteral("%{NAME}"),
        QStringLiteral("%{EPOCHNUM}"),
        QStringLiteral("%{VERSION}"),
        QStringLiteral("%{RELEASE}"),
        QStringLiteral("%{ARCH}"),
        QStringLiteral("%{SIZE}"),
        QStringLiteral("%{SUMMARY}"),
        QStringLiteral("%{DESCRIPTION}"),
        QStringLiteral("%{LICENSE}"),
        QStringLiteral("%{VENDOR}"),
        QStringLiteral("%{URL}"),
        QStringLiteral("%{PACKAGER}"),
        QStringLiteral("%{BUILDTIME}"),
    }
                                    .join(QChar(0x1E));

    const CommandResult meta = runRpmCommand({
        QStringLiteral("-qp"),
        QStringLiteral("--nosignature"),
        QStringLiteral("--qf"),
        queryFormat,
        QStringLiteral("--"),
        resolved,
    });
    if (meta.exitCode != 0) {
        const QString errMsg = !meta.stderrText.trimmed().isEmpty()
                                   ? meta.stderrText.trimmed()
                                   : (!meta.stdoutText.trimmed().isEmpty() ? meta.stdoutText.trimmed()
                                                                           : QStringLiteral("未知错误"));
        if (errorOut) {
            *errorOut = QStringLiteral("无法读取 RPM 元数据：%1").arg(errMsg);
        }
        return std::nullopt;
    }

    const QStringList fields = meta.stdoutText.split(QChar(0x1E));
    if (fields.size() != 13) {
        if (errorOut) {
            *errorOut = QStringLiteral("RPM 元数据字段格式异常，无法解析。");
        }
        return std::nullopt;
    }

    bool sizeOk = false;
    qint64 installedSize = fields[5].trimmed().toLongLong(&sizeOk);
    if (!sizeOk) {
        installedSize = -1;
    }

    bool btOk = false;
    const qint64 btVal = fields[12].trimmed().toLongLong(&btOk);
    const std::optional<qint64> buildTime = btOk ? std::optional<qint64>(btVal) : std::nullopt;

    QStringList requiresList;
    const CommandResult reqRes = runRpmCommand({
        QStringLiteral("-qp"),
        QStringLiteral("--nosignature"),
        QStringLiteral("--requires"),
        QStringLiteral("--"),
        resolved,
    });
    if (reqRes.exitCode == 0) {
        QSet<QString> seen;
        const QStringList reqLines = reqRes.stdoutText.split(QLatin1Char('\n'));
        for (const QString& line : reqLines) {
            const QString item = line.trimmed();
            if (!item.isEmpty() && !seen.contains(item)) {
                seen.insert(item);
                requiresList.append(item);
            }
        }
    }

    QStringList filesList;
    const CommandResult filesRes = runRpmCommand({
        QStringLiteral("-qp"),
        QStringLiteral("--nosignature"),
        QStringLiteral("-l"),
        QStringLiteral("--"),
        resolved,
    });
    if (filesRes.exitCode == 0) {
        const QStringList fileLines = filesRes.stdoutText.split(QLatin1Char('\n'));
        for (const QString& line : fileLines) {
            const QString item = line.trimmed();
            if (!item.isEmpty() && item != QLatin1String("(contains no files)")) {
                filesList.append(item);
            }
        }
    }

    const QString name = cleanField(fields[0]);
    const QString epoch = cleanField(fields[1]).isEmpty() ? QStringLiteral("0") : cleanField(fields[1]);
    const QString version = cleanField(fields[2]);
    const QString release = cleanField(fields[3]);
    const QString arch = cleanField(fields[4]).isEmpty() ? QStringLiteral("noarch") : cleanField(fields[4]);

    std::optional<QString> installedEvr;
    InstallAction action = InstallAction::Install;
    queryInstalledState(name, EvrTuple{epoch, version, release}, installedEvr, action);

    PackageInfo pkg;
    pkg.path = resolved;
    pkg.fileSize = fileSize;
    pkg.name = name;
    pkg.epoch = epoch;
    pkg.version = version;
    pkg.release = release;
    pkg.arch = arch;
    pkg.installedSize = installedSize;
    pkg.summary = cleanField(fields[6]);
    pkg.description = cleanField(fields[7]);
    pkg.license = cleanField(fields[8]).isEmpty() ? QStringLiteral("未声明") : cleanField(fields[8]);
    pkg.vendor = cleanField(fields[9]).isEmpty() ? QStringLiteral("未声明") : cleanField(fields[9]);
    pkg.url = cleanField(fields[10]);
    pkg.packager = cleanField(fields[11]);
    pkg.buildTime = buildTime;
    pkg.requiresList = requiresList;
    pkg.files = filesList;
    pkg.installedEvr = installedEvr;
    pkg.action = action;
    pkg.signature = checkRpmSignature(resolved);
    return pkg;
}

}  // namespace rpm_gui
