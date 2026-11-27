#include "ui/dialogs.hpp"

#include <QMessageBox>
#include <QPushButton>

namespace rpm_gui {

bool confirmUnsignedInstall(QWidget* parent, const QList<PackageInfo>& packages) {
    QStringList lines;
    for (const PackageInfo& pkg : packages) {
        if (!pkg.signature.needsIgnoreConfirmation()) {
            continue;
        }
        QString reason;
        if (pkg.signature.level == SignatureLevel::NoKey) {
            reason = QStringLiteral("已签名，但本机未导入对应的 GPG 公钥");
        } else if (pkg.signature.level == SignatureLevel::Unsigned) {
            reason = QStringLiteral("未进行 GPG 签名");
        } else {
            reason = QStringLiteral("签名状态未能验证");
        }
        lines.append(QStringLiteral("• %1 (%2)：%3").arg(pkg.name, pkg.evrDisplay(), reason));
    }

    if (lines.isEmpty()) {
        return true;
    }

    QMessageBox box(parent);
    box.setIcon(QMessageBox::Icon::Warning);
    box.setWindowTitle(QStringLiteral("未验证签名提醒"));
    box.setText(QStringLiteral("以下 RPM 安装包未签名或签名公钥未受信任，是否忽略签名并继续安装？"));
    box.setInformativeText(
        lines.join(QLatin1Char('\n')) +
        QStringLiteral("\n\n未验证的软件包无法确认发布者身份。仅当你信任该软件包的来源时再继续安装。"));

    QPushButton* proceedBtn = box.addButton(QStringLiteral("忽略签名并继续"), QMessageBox::ButtonRole::AcceptRole);
    QPushButton* cancelBtn = box.addButton(QStringLiteral("取消"), QMessageBox::ButtonRole::RejectRole);
    box.setDefaultButton(cancelBtn);
    box.setEscapeButton(cancelBtn);

    box.exec();
    return box.clickedButton() == proceedBtn;
}

}  // namespace rpm_gui
