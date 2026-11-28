#include "ui/dialogs.hpp"

#include <QButtonGroup>
#include <QDialog>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QVBoxLayout>

#include <algorithm>

namespace rpm_gui {

namespace {

QString findCancelValue(const PromptRequest& prompt) {
    for (const PromptOption& opt : prompt.options) {
        if (opt.value == QLatin1String("c") || opt.value == QLatin1String("n")) {
            return opt.value;
        }
    }
    return QStringLiteral("c");
}

bool isCancelOption(const PromptRequest& prompt, const PromptOption& opt) {
    return opt.value == QLatin1String("c") && prompt.options.size() > 2;
}

bool hasIgnoreDependencyHint(const PromptRequest& prompt) {
    for (const PromptOption& opt : prompt.options) {
        const QString combined = (opt.detailedDesc + QLatin1Char(' ') + opt.desc).toLower();
        if (combined.contains(QStringLiteral("忽略一些依赖关系")) ||
            combined.contains(QLatin1String("ignoring some of its dependencies"))) {
            return true;
        }
    }
    return false;
}

class ClickableRadioLabel : public QLabel {
public:
    ClickableRadioLabel(const QString& text, QRadioButton* radio, QWidget* parent = nullptr)
        : QLabel(text, parent), radio_(radio) {
        setWordWrap(true);
        setCursor(Qt::CursorShape::PointingHandCursor);
        setSizePolicy(QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Preferred);
        setTextInteractionFlags(Qt::TextInteractionFlag::TextSelectableByMouse);
    }

protected:
    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event != nullptr && event->button() == Qt::MouseButton::LeftButton && radio_ != nullptr &&
            selectedText().isEmpty()) {
            radio_->setChecked(true);
        }
        QLabel::mouseReleaseEvent(event);
    }

private:
    QRadioButton* radio_ = nullptr;
};

}  // namespace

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

PromptDecision askZypperPrompt(QWidget* parent, const PromptRequest& prompt) {
    const bool isProblemPrompt =
        prompt.id == QLatin1String("1") || !prompt.problemText.isEmpty();
    const QString cancelVal = findCancelValue(prompt);

    QDialog dlg(parent);
    dlg.setWindowTitle(isProblemPrompt ? QStringLiteral("依赖关系冲突")
                                       : QStringLiteral("需要确认安装操作"));
    dlg.resize(680, 480);
    dlg.setMinimumSize(540, 380);

    auto* root = new QVBoxLayout(&dlg);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(12);

    // Warning / problem box with scrollable body so long text is never clipped
    auto* warnBox = new QFrame(&dlg);
    warnBox->setObjectName(QStringLiteral("SolverProblemBox"));
    warnBox->setStyleSheet(QStringLiteral(
        "#SolverProblemBox { background-color: rgba(243, 156, 18, 0.14); "
        "border: 1px solid rgba(243, 156, 18, 0.65); border-radius: 8px; }"));
    auto* warnLayout = new QHBoxLayout(warnBox);
    warnLayout->setContentsMargins(12, 10, 12, 10);
    warnLayout->setSpacing(10);

    auto* iconLbl = new QLabel(warnBox);
    iconLbl->setFixedSize(28, 28);
    const QIcon warnIcon = QIcon::fromTheme(QStringLiteral("dialog-warning"));
    if (!warnIcon.isNull()) {
        iconLbl->setPixmap(warnIcon.pixmap(26, 26));
    }
    warnLayout->addWidget(iconLbl, 0, Qt::AlignmentFlag::AlignTop);

    auto* msgCol = new QVBoxLayout();
    msgCol->setSpacing(6);
    auto* heading = new QLabel(
        isProblemPrompt ? QStringLiteral("检测到依赖或软件源冲突，请选择处理方案：")
                        : QStringLiteral("zypper 需要您的确认以继续："),
        warnBox);
    QFont headingFont = heading->font();
    headingFont.setBold(true);
    heading->setFont(headingFont);
    msgCol->addWidget(heading);

    QString bodyText;
    if (isProblemPrompt && !prompt.problemText.isEmpty()) {
        bodyText = prompt.problemText;
    } else {
        bodyText = prompt.text;
        if (!prompt.description.isEmpty() && !bodyText.contains(prompt.description)) {
            if (!bodyText.isEmpty()) {
                bodyText.append(QStringLiteral("\n\n"));
            }
            bodyText.append(prompt.description);
        }
    }

    auto* bodyView = new QPlainTextEdit(warnBox);
    bodyView->setPlainText(bodyText);
    bodyView->setReadOnly(true);
    bodyView->setFrameShape(QFrame::Shape::NoFrame);
    bodyView->viewport()->setAutoFillBackground(false);
    bodyView->setStyleSheet(QStringLiteral("QPlainTextEdit { background: transparent; border: none; padding: 0; }"));
    bodyView->setWordWrapMode(QTextOption::WrapMode::WrapAtWordBoundaryOrAnywhere);
    const int approxLines = std::max(2, static_cast<int>(bodyText.count(QLatin1Char('\n'))) + 2 +
                                            static_cast<int>(bodyText.length() / 56));
    const int lineHeight = bodyView->fontMetrics().lineSpacing();
    const int targetHeight = std::clamp(approxLines * lineHeight + 12, 64, 180);
    bodyView->setMinimumHeight(64);
    bodyView->setMaximumHeight(targetHeight);
    msgCol->addWidget(bodyView);

    if (hasIgnoreDependencyHint(prompt)) {
        auto* tipLbl = new QLabel(
            QStringLiteral("提示：跨发行版 RPM（如 Fedora 包）常因软件包命名差异触发此提示，可选择忽略缺失依赖继续安装，其余正常依赖仍会自动安装。"),
            warnBox);
        tipLbl->setWordWrap(true);
        tipLbl->setStyleSheet(QStringLiteral("color: rgba(128, 128, 128, 0.95);"));
        msgCol->addWidget(tipLbl);
    }

    warnLayout->addLayout(msgCol, 1);
    root->addWidget(warnBox);

    // Scrollable wrapped radio options
    auto* scroll = new QScrollArea(&dlg);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::Shape::NoFrame);
    auto* optsContainer = new QWidget(scroll);
    auto* optsLayout = new QVBoxLayout(optsContainer);
    optsLayout->setContentsMargins(4, 4, 4, 4);
    optsLayout->setSpacing(10);

    auto* btnGroup = new QButtonGroup(&dlg);
    QList<QPair<QRadioButton*, QString>> radioChoices;

    for (const PromptOption& opt : prompt.options) {
        if (isCancelOption(prompt, opt)) {
            continue;
        }

        QString labelText;
        if (!opt.detailedDesc.isEmpty()) {
            labelText = QStringLiteral("解决方案 %1：%2").arg(opt.value, opt.detailedDesc);
        } else if (!opt.desc.isEmpty()) {
            labelText = QStringLiteral("[%1] %2").arg(opt.value, opt.desc);
        } else {
            labelText = opt.value;
        }

        auto* rowWidget = new QWidget(optsContainer);
        auto* rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(2, 2, 2, 2);
        rowLayout->setSpacing(8);

        auto* radio = new QRadioButton(rowWidget);
        btnGroup->addButton(radio);
        auto* textLbl = new ClickableRadioLabel(labelText, radio, rowWidget);

        rowLayout->addWidget(radio, 0, Qt::AlignmentFlag::AlignTop);
        rowLayout->addWidget(textLbl, 1);
        optsLayout->addWidget(rowWidget);
        radioChoices.append({radio, opt.value});

        if (opt.isDefault) {
            radio->setChecked(true);
        }
    }

    if (!radioChoices.isEmpty() && btnGroup->checkedButton() == nullptr) {
        radioChoices.first().first->setChecked(true);
    }
    optsLayout->addStretch(1);
    scroll->setWidget(optsContainer);
    root->addWidget(scroll, 1);

    // Buttons
    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    auto* cancelBtn = new QPushButton(QStringLiteral("取消安装"), &dlg);
    auto* okBtn = new QPushButton(QStringLiteral("应用所选方案并继续"), &dlg);
    okBtn->setDefault(true);
    okBtn->setEnabled(!radioChoices.isEmpty());

    QObject::connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(okBtn);
    root->addLayout(btnRow);

    if (dlg.exec() != QDialog::Accepted) {
        return {true, cancelVal};
    }

    for (const auto& pair : radioChoices) {
        if (pair.first->isChecked()) {
            return {false, pair.second};
        }
    }
    return {true, cancelVal};
}

}  // namespace rpm_gui
