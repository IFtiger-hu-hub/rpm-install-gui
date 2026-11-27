#include "ui/widgets.hpp"

#include <QApplication>
#include <QClipboard>
#include <QFont>
#include <QHBoxLayout>
#include <QSizePolicy>
#include <QVBoxLayout>

namespace rpm_gui {

namespace {

struct BannerVisual {
    const char* iconName;
    const char* title;
    const char* bgRgba;
    const char* borderRgba;
};

BannerVisual bannerVisualFor(SignatureLevel level) {
    switch (level) {
        case SignatureLevel::Trusted:
            return {"dialog-ok-apply", "签名已验证", "rgba(39, 174, 96, 0.14)", "rgba(39, 174, 96, 0.55)"};
        case SignatureLevel::NoKey:
            return {"dialog-warning", "缺少本地签名公钥（可忽略）", "rgba(243, 156, 18, 0.16)", "rgba(243, 156, 18, 0.65)"};
        case SignatureLevel::Unsigned:
            return {"dialog-warning", "软件包未签名（可忽略）", "rgba(243, 156, 18, 0.16)", "rgba(243, 156, 18, 0.65)"};
        case SignatureLevel::Unknown:
            return {"dialog-warning", "签名状态未明（需确认）", "rgba(243, 156, 18, 0.16)", "rgba(243, 156, 18, 0.65)"};
        case SignatureLevel::Corrupted:
            return {"dialog-error", "校验失败：文件可能损坏或被篡改", "rgba(231, 76, 60, 0.16)", "rgba(231, 76, 60, 0.72)"};
    }
    return {"dialog-warning", "签名状态未明（需确认）", "rgba(243, 156, 18, 0.16)", "rgba(243, 156, 18, 0.65)"};
}

void actionColorsFor(InstallAction action, const char*& bgOut, const char*& borderOut) {
    switch (action) {
        case InstallAction::Install:
            bgOut = "rgba(52, 152, 219, 0.18)";
            borderOut = "rgba(52, 152, 219, 0.65)";
            return;
        case InstallAction::Upgrade:
            bgOut = "rgba(39, 174, 96, 0.18)";
            borderOut = "rgba(39, 174, 96, 0.65)";
            return;
        case InstallAction::Reinstall:
            bgOut = "rgba(149, 165, 166, 0.20)";
            borderOut = "rgba(149, 165, 166, 0.65)";
            return;
        case InstallAction::Downgrade:
            bgOut = "rgba(243, 156, 18, 0.20)";
            borderOut = "rgba(243, 156, 18, 0.70)";
            return;
    }
    bgOut = "rgba(52, 152, 219, 0.18)";
    borderOut = "rgba(52, 152, 219, 0.65)";
}

}  // namespace

QIcon loadAppIcon() {
    const QIcon themed = QIcon::fromTheme(QStringLiteral("rpm-install-gui"));
    if (!themed.isNull()) {
        return themed;
    }
    const QIcon embedded(QStringLiteral(":/icons/rpm-install-gui.svg"));
    if (!embedded.isNull()) {
        return embedded;
    }
    return QIcon::fromTheme(QStringLiteral("package-x-generic"));
}

SignatureBanner::SignatureBanner(QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("SignatureBanner"));
    setFrameShape(QFrame::Shape::StyledPanel);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(12, 10, 12, 10);
    outer->setSpacing(6);

    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(10);

    iconLabel_ = new QLabel(this);
    iconLabel_->setFixedSize(24, 24);
    iconLabel_->setAlignment(Qt::AlignmentFlag::AlignTop | Qt::AlignmentFlag::AlignHCenter);
    topRow->addWidget(iconLabel_, 0, Qt::AlignmentFlag::AlignTop);

    auto* textCol = new QVBoxLayout();
    textCol->setSpacing(2);

    titleLabel_ = new QLabel(this);
    QFont titleFont = titleLabel_->font();
    titleFont.setBold(true);
    titleLabel_->setFont(titleFont);
    titleLabel_->setWordWrap(true);

    descLabel_ = new QLabel(this);
    descLabel_->setWordWrap(true);
    descLabel_->setTextInteractionFlags(Qt::TextInteractionFlag::TextSelectableByMouse);

    textCol->addWidget(titleLabel_);
    textCol->addWidget(descLabel_);
    topRow->addLayout(textCol, 1);

    detailsBtn_ = new QPushButton(QStringLiteral("▸ 校验详情"), this);
    detailsBtn_->setFlat(true);
    detailsBtn_->setCursor(Qt::CursorShape::PointingHandCursor);
    connect(detailsBtn_, &QPushButton::clicked, this, &SignatureBanner::onToggleDetails);
    topRow->addWidget(detailsBtn_, 0, Qt::AlignmentFlag::AlignTop);
    outer->addLayout(topRow);

    detailsBox_ = new QPlainTextEdit(this);
    detailsBox_->setReadOnly(true);
    detailsBox_->setVisible(false);
    detailsBox_->setMaximumHeight(96);
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::StyleHint::Monospace);
    detailsBox_->setFont(mono);
    outer->addWidget(detailsBox_);
}

void SignatureBanner::setReport(const SignatureReport& report) {
    const BannerVisual vis = bannerVisualFor(report.level);
    const QIcon icon = QIcon::fromTheme(QLatin1String(vis.iconName));
    if (!icon.isNull()) {
        iconLabel_->setPixmap(icon.pixmap(22, 22));
    } else {
        iconLabel_->clear();
    }

    titleLabel_->setText(QString::fromUtf8(vis.title));
    descLabel_->setText(report.summary);
    detailsBox_->setPlainText(
        report.details.isEmpty() ? report.rawOutput : report.details.join(QLatin1Char('\n')));
    detailsBtn_->setVisible(!report.details.isEmpty() || !report.rawOutput.isEmpty());
    setDetailsExpanded(false);
    setStyleSheet(QStringLiteral(
                      "#SignatureBanner { background-color: %1; border: 1px solid %2; border-radius: 8px; }")
                      .arg(QLatin1String(vis.bgRgba), QLatin1String(vis.borderRgba)));
}

void SignatureBanner::setDetailsExpanded(bool expanded) {
    detailsExpanded_ = expanded;
    detailsBox_->setVisible(expanded);
    detailsBtn_->setText(expanded ? QStringLiteral("▾ 收起详情") : QStringLiteral("▸ 校验详情"));
}

void SignatureBanner::onToggleDetails() {
    setDetailsExpanded(!detailsExpanded_);
}

PackageHeaderCard::PackageHeaderCard(QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("PackageHeaderCard"));
    setFrameShape(QFrame::Shape::StyledPanel);
    setStyleSheet(QStringLiteral(
        "#PackageHeaderCard { background-color: rgba(128, 128, 128, 0.08); "
        "border: 1px solid rgba(128, 128, 128, 0.22); border-radius: 10px; }"));

    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 12);
    root->setSpacing(14);

    iconLabel_ = new QLabel(this);
    iconLabel_->setFixedSize(48, 48);
    const QIcon pkgIcon = loadAppIcon();
    if (!pkgIcon.isNull()) {
        iconLabel_->setPixmap(pkgIcon.pixmap(48, 48));
    }
    root->addWidget(iconLabel_, 0, Qt::AlignmentFlag::AlignVCenter);

    auto* infoCol = new QVBoxLayout();
    infoCol->setSpacing(4);

    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(8);

    nameLabel_ = new QLabel(this);
    QFont nameFont = nameLabel_->font();
    nameFont.setPointSize(qMax(nameFont.pointSize() + 3, 13));
    nameFont.setBold(true);
    nameLabel_->setFont(nameFont);
    nameLabel_->setTextInteractionFlags(Qt::TextInteractionFlag::TextSelectableByMouse);

    badgeLabel_ = new QLabel(this);
    badgeLabel_->setSizePolicy(QSizePolicy::Policy::Fixed, QSizePolicy::Policy::Fixed);

    topRow->addWidget(nameLabel_, 1);
    topRow->addWidget(badgeLabel_, 0, Qt::AlignmentFlag::AlignRight);

    metaLabel_ = new QLabel(this);
    metaLabel_->setWordWrap(true);
    metaLabel_->setTextInteractionFlags(Qt::TextInteractionFlag::TextSelectableByMouse);

    summaryLabel_ = new QLabel(this);
    summaryLabel_->setWordWrap(true);

    infoCol->addLayout(topRow);
    infoCol->addWidget(metaLabel_);
    infoCol->addWidget(summaryLabel_);
    root->addLayout(infoCol, 1);
}

void PackageHeaderCard::setPackage(const PackageInfo& pkg) {
    nameLabel_->setText(pkg.name);

    QString versionText;
    if (pkg.installedEvr.has_value() &&
        (pkg.action == InstallAction::Upgrade || pkg.action == InstallAction::Downgrade)) {
        versionText = QStringLiteral("版本：%1 → %2").arg(*pkg.installedEvr, pkg.evrDisplay());
    } else if (pkg.installedEvr.has_value() && pkg.action == InstallAction::Reinstall) {
        versionText = QStringLiteral("版本：%1（本机已安装）").arg(pkg.evrDisplay());
    } else {
        versionText = QStringLiteral("版本：%1").arg(pkg.evrDisplay());
    }

    const QStringList metaParts{
        versionText,
        QStringLiteral("架构：%1").arg(pkg.arch),
        QStringLiteral("安装大小：%1").arg(pkg.installedSizeDisplay()),
    };
    metaLabel_->setText(metaParts.join(QStringLiteral("  ·  ")));
    summaryLabel_->setText(pkg.summary.isEmpty() ? QStringLiteral("（无简介）") : pkg.summary);

    const char* bg = nullptr;
    const char* border = nullptr;
    actionColorsFor(pkg.action, bg, border);
    badgeLabel_->setText(installActionBadgeLabel(pkg.action));
    badgeLabel_->setStyleSheet(QStringLiteral(
                                   "padding: 2px 8px; border-radius: 6px; background-color: %1; border: 1px solid %2;")
                                   .arg(QLatin1String(bg), QLatin1String(border)));
}

FilterableListTab::FilterableListTab(
    const QString& placeholder,
    const QString& emptyText,
    QWidget* parent)
    : QWidget(parent), emptyText_(emptyText) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    auto* bar = new QHBoxLayout();
    bar->setSpacing(8);
    searchInput_ = new QLineEdit(this);
    searchInput_->setPlaceholderText(placeholder);
    searchInput_->setClearButtonEnabled(true);
    connect(searchInput_, &QLineEdit::textChanged, this, &FilterableListTab::applyFilter);

    countLabel_ = new QLabel(QStringLiteral("0 项"), this);
    bar->addWidget(searchInput_, 1);
    bar->addWidget(countLabel_);
    layout->addLayout(bar);

    listWidget_ = new QListWidget(this);
    layout->addWidget(listWidget_, 1);
}

void FilterableListTab::setItems(const QStringList& items) {
    items_ = items;
    searchInput_->clear();
    applyFilter(QString());
}

void FilterableListTab::applyFilter(const QString& query) {
    const QString needle = query.trimmed().toLower();
    listWidget_->clear();

    if (items_.isEmpty()) {
        listWidget_->addItem(emptyText_);
        countLabel_->setText(QStringLiteral("0 项"));
        return;
    }

    if (needle.isEmpty()) {
        listWidget_->addItems(items_);
        countLabel_->setText(QStringLiteral("共 %1 项").arg(items_.size()));
        return;
    }

    QStringList filtered;
    for (const QString& item : items_) {
        if (item.toLower().contains(needle)) {
            filtered.append(item);
        }
    }
    listWidget_->addItems(filtered);
    countLabel_->setText(QStringLiteral("匹配 %1 / %2 项").arg(filtered.size()).arg(items_.size()));
}

CollapsibleLogPanel::CollapsibleLogPanel(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(6);

    auto* header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);

    toggleBtn_ = new QPushButton(QStringLiteral("▸ 查看详细日志"), this);
    toggleBtn_->setFlat(true);
    toggleBtn_->setCursor(Qt::CursorShape::PointingHandCursor);
    connect(toggleBtn_, &QPushButton::clicked, this, &CollapsibleLogPanel::onToggle);

    copyBtn_ = new QPushButton(QStringLiteral("复制日志"), this);
    copyBtn_->setVisible(false);
    connect(copyBtn_, &QPushButton::clicked, this, &CollapsibleLogPanel::onCopy);

    header->addWidget(toggleBtn_, 0, Qt::AlignmentFlag::AlignLeft);
    header->addStretch(1);
    header->addWidget(copyBtn_, 0, Qt::AlignmentFlag::AlignRight);
    root->addLayout(header);

    editor_ = new QPlainTextEdit(this);
    editor_->setReadOnly(true);
    editor_->setVisible(false);
    editor_->setMinimumHeight(170);
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::StyleHint::Monospace);
    editor_->setFont(mono);
    root->addWidget(editor_, 1);
}

void CollapsibleLogPanel::setExpanded(bool expanded) {
    expanded_ = expanded;
    editor_->setVisible(expanded);
    copyBtn_->setVisible(expanded);
    toggleBtn_->setText(expanded ? QStringLiteral("▾ 收起详细日志") : QStringLiteral("▸ 查看详细日志"));
}

void CollapsibleLogPanel::clear() {
    editor_->clear();
}

void CollapsibleLogPanel::appendLine(const QString& line) {
    QString trimmed = line;
    while (trimmed.endsWith(QLatin1Char('\r')) || trimmed.endsWith(QLatin1Char('\n'))) {
        trimmed.chop(1);
    }
    if (!trimmed.isEmpty()) {
        editor_->appendPlainText(trimmed);
    }
}

void CollapsibleLogPanel::setText(const QString& text) {
    editor_->setPlainText(text);
}

QString CollapsibleLogPanel::text() const {
    return editor_->toPlainText();
}

void CollapsibleLogPanel::onToggle() {
    setExpanded(!expanded_);
}

void CollapsibleLogPanel::onCopy() {
    if (QClipboard* clipboard = QApplication::clipboard()) {
        clipboard->setText(editor_->toPlainText());
    }
}

}  // namespace rpm_gui
