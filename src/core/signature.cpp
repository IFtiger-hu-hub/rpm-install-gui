#include "core/signature.hpp"

#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>

namespace rpm_gui {

namespace {

bool isBadStatus(const QString& status) {
    const QString upper = status.toUpper();
    return upper.contains(QLatin1String("BAD")) ||
           upper.contains(QLatin1String("NOT OK")) ||
           upper.contains(QLatin1String("NOTFOUND")) ||
           upper.contains(QLatin1String("MISSING")) ||
           upper.contains(QLatin1String("FAILED"));
}

QString extractStatus(const QString& line) {
    const int idx = line.lastIndexOf(QLatin1Char(':'));
    if (idx < 0) {
        return {};
    }
    return line.mid(idx + 1).trimmed();
}

}  // namespace

SignatureReport parseChecksigOutput(const QString& output, int returnCode) {
    static const QRegularExpression keyIdRe(
        QStringLiteral("key\\s+ID\\s+([0-9a-fA-F]+)"),
        QRegularExpression::CaseInsensitiveOption);

    const QStringList rawLines = output.split(QLatin1Char('\n'));
    QStringList lines;
    lines.reserve(rawLines.size());
    for (const QString& raw : rawLines) {
        const QString trimmed = raw.trimmed();
        if (!trimmed.isEmpty()) {
            lines.append(trimmed);
        }
    }

    QStringList detailLines;
    QStringList keyIds;
    bool hasTrustedSig = false;
    bool hasNokey = false;
    bool hasBad = false;
    bool hasOkDigest = false;
    bool hasSigLine = false;

    for (int i = 0; i < lines.size(); ++i) {
        const QString& line = lines[i];
        if (i == 0 && line.endsWith(QLatin1Char(':'))) {
            continue;
        }

        detailLines.append(line);
        const QString status = extractStatus(line);
        const QString statusUpper = status.toUpper();
        const QString lineLower = line.toLower();

        if (lineLower.contains(QLatin1String("signature"))) {
            hasSigLine = true;
            const QRegularExpressionMatch match = keyIdRe.match(line);
            if (match.hasMatch()) {
                const QString keyId = match.captured(1).toLower();
                if (!keyIds.contains(keyId)) {
                    keyIds.append(keyId);
                }
            }

            if (isBadStatus(status)) {
                hasBad = true;
            } else if (statusUpper.contains(QLatin1String("NOKEY"))) {
                hasNokey = true;
            } else if (statusUpper == QLatin1String("OK")) {
                hasTrustedSig = true;
            } else {
                hasBad = true;
            }
        } else if (lineLower.contains(QLatin1String("digest")) ||
                   lineLower.contains(QLatin1String("pgp")) ||
                   lineLower.contains(QLatin1String("gpg"))) {
            if (isBadStatus(status)) {
                hasBad = true;
            } else if (statusUpper == QLatin1String("OK")) {
                hasOkDigest = true;
            }
        } else if (isBadStatus(status)) {
            hasBad = true;
        }
    }

    if (hasBad) {
        return SignatureReport{
            SignatureLevel::Corrupted,
            QStringLiteral("安装包完整性校验失败，文件可能已损坏或被篡改"),
            detailLines.isEmpty() ? QStringList{QStringLiteral("摘要或签名验证未通过。")} : detailLines,
            keyIds,
            output,
        };
    }

    if (hasTrustedSig && !hasNokey) {
        const QString keysText = keyIds.isEmpty()
                                     ? QString()
                                     : QStringLiteral("（密钥 %1）").arg(keyIds.join(QStringLiteral(", ")));
        return SignatureReport{
            SignatureLevel::Trusted,
            QStringLiteral("已通过 GPG 签名与完整性验证%1").arg(keysText),
            detailLines,
            keyIds,
            output,
        };
    }

    if (hasNokey) {
        const QString keysText = keyIds.isEmpty()
                                     ? QString()
                                     : QStringLiteral("（密钥 %1）").arg(keyIds.join(QStringLiteral(", ")));
        return SignatureReport{
            SignatureLevel::NoKey,
            QStringLiteral("软件包已签名，但本机未导入对应的 GPG 公钥%1").arg(keysText),
            detailLines,
            keyIds,
            output,
        };
    }

    if (!hasSigLine && hasOkDigest && returnCode == 0) {
        return SignatureReport{
            SignatureLevel::Unsigned,
            QStringLiteral("该 RPM 包未进行 GPG 签名（文件摘要完整）"),
            detailLines,
            keyIds,
            output,
        };
    }

    if (returnCode != 0) {
        return SignatureReport{
            SignatureLevel::Unknown,
            QStringLiteral("无法确认软件包签名状态"),
            detailLines.isEmpty()
                ? QStringList{QStringLiteral("rpm -K 返回退出码 %1").arg(returnCode)}
                : detailLines,
            keyIds,
            output,
        };
    }

    return SignatureReport{
        !hasSigLine ? SignatureLevel::Unsigned : SignatureLevel::Unknown,
        !hasSigLine ? QStringLiteral("该 RPM 包未检测到有效 GPG 签名")
                    : QStringLiteral("无法确认软件包签名状态"),
        detailLines,
        keyIds,
        output,
    };
}

SignatureReport checkRpmSignature(const QString& path) {
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    proc.setProcessEnvironment(env);
    proc.start(QStringLiteral("rpm"), {QStringLiteral("-K"), QStringLiteral("-v"), QStringLiteral("--"), path});

    if (!proc.waitForStarted(5000)) {
        return SignatureReport{
            SignatureLevel::Unknown,
            QStringLiteral("无法启动 rpm 进行签名校验"),
            {},
            {},
            proc.errorString(),
        };
    }
    if (!proc.waitForFinished(30000)) {
        proc.kill();
        return SignatureReport{
            SignatureLevel::Unknown,
            QStringLiteral("rpm 签名校验超时"),
            {},
            {},
            {},
        };
    }

    const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    QString combined;
    if (!out.isEmpty() && !err.isEmpty()) {
        combined = out + QLatin1Char('\n') + err;
    } else {
        combined = !out.isEmpty() ? out : err;
    }

    return parseChecksigOutput(combined, proc.exitCode());
}

}  // namespace rpm_gui
