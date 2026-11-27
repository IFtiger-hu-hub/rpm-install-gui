#pragma once

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

#include <optional>

namespace rpm_gui {

enum class SignatureLevel {
    Trusted,
    NoKey,
    Unsigned,
    Corrupted,
    Unknown,
};

struct SignatureReport {
    SignatureLevel level = SignatureLevel::Unknown;
    QString summary;
    QStringList details;
    QStringList keyIds;
    QString rawOutput;

    bool needsIgnoreConfirmation() const {
        return level == SignatureLevel::Unsigned ||
               level == SignatureLevel::NoKey ||
               level == SignatureLevel::Unknown;
    }

    bool isBlocked() const {
        return level == SignatureLevel::Corrupted;
    }
};

enum class InstallAction {
    Install,
    Upgrade,
    Reinstall,
    Downgrade,
};

inline QString installActionButtonLabel(InstallAction action) {
    switch (action) {
        case InstallAction::Install:
            return QStringLiteral("安装");
        case InstallAction::Upgrade:
            return QStringLiteral("升级");
        case InstallAction::Reinstall:
            return QStringLiteral("重新安装");
        case InstallAction::Downgrade:
            return QStringLiteral("降级安装");
    }
    return QStringLiteral("安装");
}

inline QString installActionBadgeLabel(InstallAction action) {
    switch (action) {
        case InstallAction::Install:
            return QStringLiteral("全新安装");
        case InstallAction::Upgrade:
            return QStringLiteral("可升级");
        case InstallAction::Reinstall:
            return QStringLiteral("已安装相同版本");
        case InstallAction::Downgrade:
            return QStringLiteral("降级操作");
    }
    return QStringLiteral("全新安装");
}

inline QString formatBytes(qint64 size) {
    if (size < 0) {
        return QStringLiteral("未知");
    }
    static constexpr const char* kUnits[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double value = static_cast<double>(size);
    for (int i = 0; i < 5; ++i) {
        if (value < 1024.0 || i == 4) {
            if (i == 0) {
                return QStringLiteral("%1 B").arg(static_cast<qint64>(value));
            }
            return QStringLiteral("%1 %2").arg(value, 0, 'f', 1).arg(QLatin1String(kUnits[i]));
        }
        value /= 1024.0;
    }
    return QStringLiteral("%1 B").arg(size);
}

struct PackageInfo {
    QString path;
    qint64 fileSize = 0;
    QString name;
    QString epoch;
    QString version;
    QString release;
    QString arch;
    qint64 installedSize = -1;
    QString summary;
    QString description;
    QString license;
    QString vendor;
    QString url;
    QString packager;
    std::optional<qint64> buildTime;
    QStringList requiresList;
    QStringList files;
    std::optional<QString> installedEvr;
    InstallAction action = InstallAction::Install;
    SignatureReport signature;

    QString evrDisplay() const {
        const QString vr = release.isEmpty() ? version : QStringLiteral("%1-%2").arg(version, release);
        if (!epoch.isEmpty() && epoch != QLatin1String("0") && epoch != QLatin1String("(none)")) {
            return QStringLiteral("%1:%2").arg(epoch, vr);
        }
        return vr;
    }

    QString fileSizeDisplay() const {
        return formatBytes(fileSize);
    }

    QString installedSizeDisplay() const {
        return formatBytes(installedSize);
    }
};

struct InstallOptions {
    QStringList rpmPaths;
    bool allowUnsigned = false;
    bool allowDowngrade = false;
    bool forceReinstall = false;
    bool noRefresh = false;
    bool interactive = true;
};

struct PromptOption {
    QString value;
    QString desc;
    QString detailedDesc;
    bool isDefault = false;
};

struct PromptRequest {
    QString id;
    QString text;
    QString description;
    QString problemText;
    QList<PromptOption> options;
};

struct InstallEvent {
    enum class Kind {
        Progress,
        Log,
        Status,
        Summary,
        Error,
        Prompt,
    };

    Kind kind = Kind::Log;
    QString message;
    std::optional<int> percent;
    QString raw;
    QString progressId;
    bool done = false;
    std::optional<PromptRequest> prompt;
};

struct InstallResult {
    bool success = false;
    bool cancelled = false;
    int exitCode = 1;
    QString summary;
    QString errorReason;
    int installedCount = 0;
    QString logs;
    double durationSeconds = 0.0;
    QString rawXml;
};

struct DesktopAppEntry {
    QString name;
    QString desktopId;
    QString desktopPath;
    QString iconName;
};

}  // namespace rpm_gui

Q_DECLARE_METATYPE(rpm_gui::PackageInfo)
Q_DECLARE_METATYPE(QList<rpm_gui::PackageInfo>)
Q_DECLARE_METATYPE(rpm_gui::PromptOption)
Q_DECLARE_METATYPE(rpm_gui::PromptRequest)
Q_DECLARE_METATYPE(rpm_gui::InstallEvent)
Q_DECLARE_METATYPE(rpm_gui::InstallResult)
