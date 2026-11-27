#include "ui/main_window.hpp"

#include "core/desktop_integration.hpp"
#include "core/inspector.hpp"
#include "core/launcher.hpp"
#include "ui/dialogs.hpp"

#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QMimeData>
#include <QMessageBox>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace rpm_gui {

InspectWorker::InspectWorker(QStringList paths, QObject* parent)
    : QThread(parent), paths_(std::move(paths)) {}

void InspectWorker::run() {
    QList<PackageInfo> packages;
    packages.reserve(paths_.size());

    for (const QString& path : paths_) {
        QString error;
        const std::optional<PackageInfo> pkg = inspectRpm(path, &error);
        if (!pkg.has_value()) {
            emit failed(error.isEmpty() ? QStringLiteral("无法解析 RPM 文件：%1").arg(path) : error);
            return;
        }
        packages.append(*pkg);
    }

    emit finishedOk(packages);
}

MainWindow::MainWindow(const QStringList& initialPaths, QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("RPM 软件包安装器"));
    setWindowIcon(loadAppIcon());
    setWindowFlags(
        windowFlags() | Qt::WindowType::WindowMinimizeButtonHint | Qt::WindowType::WindowMaximizeButtonHint);
    resize(700, 580);
    setMinimumSize(580, 480);
    setAcceptDrops(true);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(12);

    stack_ = new QStackedWidget(this);
    root->addWidget(stack_, 1);

    buildEmptyPage();
    buildInfoPage();
    buildProgressPage();
    buildResultPage();

    if (!initialPaths.isEmpty()) {
        loadPackages(initialPaths);
    } else {
        stack_->setCurrentIndex(PageEmpty);
    }
}

MainWindow::~MainWindow() {
    if (inspectWorker_ != nullptr && inspectWorker_->isRunning()) {
        inspectWorker_->wait(2000);
    }
}

void MainWindow::buildEmptyPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setAlignment(Qt::AlignmentFlag::AlignCenter);
    layout->setSpacing(14);

    auto* iconLbl = new QLabel(page);
    const QIcon icon = loadAppIcon();
    if (!icon.isNull()) {
        iconLbl->setPixmap(icon.pixmap(64, 64));
    }
    iconLbl->setAlignment(Qt::AlignmentFlag::AlignCenter);

    emptyStatusLabel_ =
        new QLabel(QStringLiteral("请选择要安装的本地 RPM 软件包，或将 .rpm 文件拖入此窗口"), page);
    emptyStatusLabel_->setAlignment(Qt::AlignmentFlag::AlignCenter);
    emptyStatusLabel_->setWordWrap(true);

    chooseBtn_ = new QPushButton(QStringLiteral("选择 RPM 安装包…"), page);
    connect(chooseBtn_, &QPushButton::clicked, this, &MainWindow::onChooseFiles);

    layout->addWidget(iconLbl);
    layout->addWidget(emptyStatusLabel_);
    layout->addWidget(chooseBtn_, 0, Qt::AlignmentFlag::AlignCenter);
    stack_->addWidget(page);
}

void MainWindow::buildInfoPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    // Prompt bar when rpm-install-gui is not yet the default double-click handler
    defaultBar_ = new QFrame(page);
    defaultBar_->setObjectName(QStringLiteral("DefaultHandlerBar"));
    defaultBar_->setStyleSheet(QStringLiteral(
        "#DefaultHandlerBar { background-color: rgba(52, 152, 219, 0.12); "
        "border: 1px solid rgba(52, 152, 219, 0.45); border-radius: 8px; }"));
    auto* defaultLayout = new QHBoxLayout(defaultBar_);
    defaultLayout->setContentsMargins(10, 6, 10, 6);
    defaultLayout->setSpacing(8);

    defaultBarLabel_ = new QLabel(QStringLiteral("尚未设为双击 .rpm 的默认打开方式"), defaultBar_);
    setDefaultBtn_ = new QPushButton(QStringLiteral("设为默认安装器"), defaultBar_);
    connect(setDefaultBtn_, &QPushButton::clicked, this, &MainWindow::onSetDefaultHandler);
    dismissDefaultBtn_ = new QPushButton(QStringLiteral("忽略"), defaultBar_);
    dismissDefaultBtn_->setFlat(true);
    connect(dismissDefaultBtn_, &QPushButton::clicked, this, &MainWindow::onDismissDefaultBar);

    defaultLayout->addWidget(defaultBarLabel_, 1);
    defaultLayout->addWidget(setDefaultBtn_);
    defaultLayout->addWidget(dismissDefaultBtn_);
    defaultBar_->setVisible(false);
    layout->addWidget(defaultBar_);

    // Multi-package selector
    multiBar_ = new QWidget(page);
    auto* multiLayout = new QHBoxLayout(multiBar_);
    multiLayout->setContentsMargins(0, 0, 0, 0);
    multiLayout->setSpacing(8);
    multiLabel_ = new QLabel(multiBar_);
    pkgSelector_ = new QComboBox(multiBar_);
    connect(pkgSelector_, &QComboBox::currentIndexChanged, this, &MainWindow::onPackageSelected);
    multiLayout->addWidget(multiLabel_);
    multiLayout->addWidget(pkgSelector_, 1);
    multiBar_->setVisible(false);
    layout->addWidget(multiBar_);

    headerCard_ = new PackageHeaderCard(page);
    layout->addWidget(headerCard_);

    sigBanner_ = new SignatureBanner(page);
    layout->addWidget(sigBanner_);

    tabs_ = new QTabWidget(page);
    layout->addWidget(tabs_, 1);

    // Tab 1: Overview
    auto* overviewScroll = new QScrollArea(tabs_);
    overviewScroll->setWidgetResizable(true);
    overviewScroll->setFrameShape(QFrame::Shape::NoFrame);
    auto* overviewInner = new QWidget(overviewScroll);
    auto* overviewLayout = new QVBoxLayout(overviewInner);
    overviewLayout->setContentsMargins(8, 8, 8, 8);
    overviewLayout->setSpacing(10);

    descriptionBox_ = new QPlainTextEdit(overviewInner);
    descriptionBox_->setReadOnly(true);
    descriptionBox_->setMinimumHeight(110);
    overviewLayout->addWidget(new QLabel(QStringLiteral("软件包说明"), overviewInner));
    overviewLayout->addWidget(descriptionBox_, 1);

    auto* form = new QFormLayout();
    form->setLabelAlignment(Qt::AlignmentFlag::AlignRight);
    form->setSpacing(6);
    lblLicense_ = makeSelectableLabel(overviewInner);
    lblVendor_ = makeSelectableLabel(overviewInner);
    lblUrl_ = makeSelectableLabel(overviewInner);
    lblUrl_->setOpenExternalLinks(true);
    lblBuildTime_ = makeSelectableLabel(overviewInner);
    lblFileSize_ = makeSelectableLabel(overviewInner);
    lblFilePath_ = makeSelectableLabel(overviewInner);
    lblFilePath_->setWordWrap(true);

    form->addRow(QStringLiteral("许可证："), lblLicense_);
    form->addRow(QStringLiteral("维护/厂商："), lblVendor_);
    form->addRow(QStringLiteral("项目主页："), lblUrl_);
    form->addRow(QStringLiteral("构建时间："), lblBuildTime_);
    form->addRow(QStringLiteral("安装包大小："), lblFileSize_);
    form->addRow(QStringLiteral("本地路径："), lblFilePath_);
    overviewLayout->addLayout(form);
    overviewScroll->setWidget(overviewInner);
    tabs_->addTab(overviewScroll, QStringLiteral("概览"));

    // Tab 2: Dependencies
    requiresTab_ = new FilterableListTab(
        QStringLiteral("搜索依赖项（如 libc、libgtk）…"),
        QStringLiteral("（无显式依赖）"),
        tabs_);
    tabs_->addTab(requiresTab_, QStringLiteral("依赖"));

    // Tab 3: Files
    filesTab_ = new FilterableListTab(
        QStringLiteral("搜索文件路径或文件名（如 .desktop、/usr/bin）…"),
        QStringLiteral("（不包含文件）"),
        tabs_);
    tabs_->addTab(filesTab_, QStringLiteral("文件清单"));

    // Bottom action row
    auto* btnRow = new QHBoxLayout();
    btnRow->setSpacing(8);
    openOtherBtn_ = new QPushButton(QStringLiteral("打开其他包…"), page);
    connect(openOtherBtn_, &QPushButton::clicked, this, &MainWindow::onChooseFiles);

    noRefreshChk_ = new QCheckBox(QStringLiteral("跳过刷新软件源（更快）"), page);
    noRefreshChk_->setToolTip(QStringLiteral(
        "跳过远程软件源刷新以加快本地包安装；若安装报错提示找不到远端依赖或元数据过期，请取消勾选。"));

    cancelBtn_ = new QPushButton(QStringLiteral("取消"), page);
    connect(cancelBtn_, &QPushButton::clicked, this, &QDialog::reject);

    installBtn_ = new QPushButton(QStringLiteral("安装"), page);
    installBtn_->setDefault(true);
    connect(installBtn_, &QPushButton::clicked, this, &MainWindow::onInstallClicked);

    btnRow->addWidget(openOtherBtn_);
    btnRow->addWidget(noRefreshChk_);
    btnRow->addStretch(1);
    btnRow->addWidget(cancelBtn_);
    btnRow->addWidget(installBtn_);
    layout->addLayout(btnRow);

    stack_->addWidget(page);
}

void MainWindow::buildProgressPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    progressTitle_ = new QLabel(QStringLiteral("正在准备安装…"), page);
    QFont titleFont = progressTitle_->font();
    titleFont.setPointSize(qMax(titleFont.pointSize() + 2, 12));
    titleFont.setBold(true);
    progressTitle_->setFont(titleFont);

    progressStep_ = new QLabel(QStringLiteral("等待管理员授权…"), page);
    progressStep_->setWordWrap(true);

    progressBar_ = new QProgressBar(page);
    progressBar_->setRange(0, 0);

    progressLogs_ = new CollapsibleLogPanel(page);

    layout->addWidget(progressTitle_);
    layout->addWidget(progressStep_);
    layout->addWidget(progressBar_);
    layout->addWidget(progressLogs_, 1);

    stack_->addWidget(page);
}

void MainWindow::buildResultPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    auto* top = new QHBoxLayout();
    top->setSpacing(12);
    resultIcon_ = new QLabel(page);
    resultIcon_->setFixedSize(40, 40);

    auto* titleCol = new QVBoxLayout();
    resultTitle_ = new QLabel(page);
    QFont resFont = resultTitle_->font();
    resFont.setPointSize(qMax(resFont.pointSize() + 3, 13));
    resFont.setBold(true);
    resultTitle_->setFont(resFont);

    resultDetail_ = new QLabel(page);
    resultDetail_->setWordWrap(true);
    resultDetail_->setTextInteractionFlags(Qt::TextInteractionFlag::TextSelectableByMouse);

    titleCol->addWidget(resultTitle_);
    titleCol->addWidget(resultDetail_);
    top->addWidget(resultIcon_, 0, Qt::AlignmentFlag::AlignTop);
    top->addLayout(titleCol, 1);
    layout->addLayout(top);

    resultLogs_ = new CollapsibleLogPanel(page);
    layout->addWidget(resultLogs_, 1);

    auto* btnRow = new QHBoxLayout();
    copyErrBtn_ = new QPushButton(QStringLiteral("复制日志"), page);
    connect(copyErrBtn_, &QPushButton::clicked, this, &MainWindow::onCopyResultLogs);

    retryBtn_ = new QPushButton(QStringLiteral("返回包信息"), page);
    connect(retryBtn_, &QPushButton::clicked, this, [this]() { stack_->setCurrentIndex(PageInfo); });

    launchAppBtn_ = new QPushButton(QStringLiteral("启动应用"), page);
    launchAppBtn_->setVisible(false);
    connect(launchAppBtn_, &QPushButton::clicked, this, &MainWindow::onLaunchAppClicked);

    closeBtn_ = new QPushButton(QStringLiteral("关闭"), page);
    closeBtn_->setDefault(true);
    connect(closeBtn_, &QPushButton::clicked, this, &QDialog::accept);

    btnRow->addWidget(copyErrBtn_);
    btnRow->addStretch(1);
    btnRow->addWidget(retryBtn_);
    btnRow->addWidget(launchAppBtn_);
    btnRow->addWidget(closeBtn_);
    layout->addLayout(btnRow);

    stack_->addWidget(page);
}

QLabel* MainWindow::makeSelectableLabel(QWidget* parent) {
    auto* label = new QLabel(parent);
    label->setTextInteractionFlags(Qt::TextInteractionFlag::TextSelectableByMouse);
    return label;
}

void MainWindow::loadPackages(const QStringList& paths) {
    if (installing_) {
        return;
    }
    emptyStatusLabel_->setText(QStringLiteral("正在读取 RPM 软件包信息…"));
    chooseBtn_->setEnabled(false);
    stack_->setCurrentIndex(PageEmpty);

    if (inspectWorker_ != nullptr) {
        if (inspectWorker_->isRunning()) {
            inspectWorker_->wait(2000);
        }
        inspectWorker_->deleteLater();
    }

    inspectWorker_ = new InspectWorker(paths, this);
    connect(inspectWorker_, &InspectWorker::finishedOk, this, &MainWindow::onInspectFinished);
    connect(inspectWorker_, &InspectWorker::failed, this, &MainWindow::onInspectFailed);
    inspectWorker_->start();
}

bool MainWindow::waitForInspect(int timeoutMs) {
    if (inspectWorker_ == nullptr) {
        return true;
    }
    const bool done = inspectWorker_->wait(timeoutMs);
    QCoreApplication::processEvents();
    return done;
}

void MainWindow::onChooseFiles() {
    const QStringList selected = QFileDialog::getOpenFileNames(
        this,
        QStringLiteral("选择 RPM 软件包"),
        QDir::homePath(),
        QStringLiteral("RPM 软件包 (*.rpm);;所有文件 (*)"));
    if (!selected.isEmpty()) {
        loadPackages(selected);
    }
}

void MainWindow::refreshDefaultHandlerBar() {
    if (defaultBannerDismissed_) {
        defaultBar_->setVisible(false);
        return;
    }
    defaultBar_->setVisible(!isDefaultRpmHandler());
}

void MainWindow::onSetDefaultHandler() {
    QString message;
    if (setAsDefaultRpmHandler(&message)) {
        defaultBarLabel_->setText(QStringLiteral("✓ ") + message);
        setDefaultBtn_->setVisible(false);
        dismissDefaultBtn_->setText(QStringLiteral("收起"));
    } else {
        QMessageBox::warning(this, QStringLiteral("设置失败"), message);
    }
}

void MainWindow::onDismissDefaultBar() {
    defaultBannerDismissed_ = true;
    defaultBar_->setVisible(false);
}

void MainWindow::onInspectFinished(const QList<PackageInfo>& packages) {
    chooseBtn_->setEnabled(true);
    emptyStatusLabel_->setText(
        QStringLiteral("请选择要安装的本地 RPM 软件包，或将 .rpm 文件拖入此窗口"));
    packages_ = packages;
    if (packages_.isEmpty()) {
        stack_->setCurrentIndex(PageEmpty);
        return;
    }

    pkgSelector_->blockSignals(true);
    pkgSelector_->clear();
    for (const PackageInfo& pkg : packages_) {
        pkgSelector_->addItem(QStringLiteral("%1 (%2)").arg(pkg.name, pkg.evrDisplay()));
    }
    pkgSelector_->blockSignals(false);

    const bool isMulti = packages_.size() > 1;
    multiBar_->setVisible(isMulti);
    multiLabel_->setText(QStringLiteral("已加载 %1 个软件包：").arg(packages_.size()));

    refreshDefaultHandlerBar();
    renderPackage(packages_.first());
    updatePrimaryButton();
    stack_->setCurrentIndex(PageInfo);
}

void MainWindow::onInspectFailed(const QString& message) {
    chooseBtn_->setEnabled(true);
    emptyStatusLabel_->setText(
        QStringLiteral("请选择要安装的本地 RPM 软件包，或将 .rpm 文件拖入此窗口"));
    QMessageBox::critical(this, QStringLiteral("无法打开 RPM 软件包"), message);
    stack_->setCurrentIndex(packages_.isEmpty() ? PageEmpty : PageInfo);
}

void MainWindow::onPackageSelected(int index) {
    if (index >= 0 && index < packages_.size()) {
        renderPackage(packages_[index]);
    }
}

void MainWindow::renderPackage(const PackageInfo& pkg) {
    headerCard_->setPackage(pkg);
    sigBanner_->setReport(pkg.signature);
    setWindowTitle(QStringLiteral("%1 %2 - RPM 软件包安装器").arg(pkg.name, pkg.evrDisplay()));

    QString desc = pkg.description;
    if (desc.isEmpty()) {
        desc = pkg.summary;
    }
    if (desc.isEmpty()) {
        desc = QStringLiteral("（无详细描述）");
    }
    descriptionBox_->setPlainText(desc);

    lblLicense_->setText(pkg.license);
    lblVendor_->setText(pkg.vendor);
    if (!pkg.url.isEmpty()) {
        const QString escaped = pkg.url.toHtmlEscaped();
        lblUrl_->setText(QStringLiteral("<a href=\"%1\">%1</a>").arg(escaped));
    } else {
        lblUrl_->setText(QStringLiteral("无"));
    }

    if (pkg.buildTime.has_value()) {
        const QDateTime dt = QDateTime::fromSecsSinceEpoch(*pkg.buildTime);
        lblBuildTime_->setText(dt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    } else {
        lblBuildTime_->setText(QStringLiteral("未知"));
    }

    lblFileSize_->setText(pkg.fileSizeDisplay());
    lblFilePath_->setText(pkg.path);

    requiresTab_->setItems(pkg.requiresList);
    tabs_->setTabText(1, QStringLiteral("依赖 (%1)").arg(pkg.requiresList.size()));

    filesTab_->setItems(pkg.files);
    tabs_->setTabText(2, QStringLiteral("文件清单 (%1)").arg(pkg.files.size()));
}

void MainWindow::updatePrimaryButton() {
    const bool anyBlocked = std::any_of(packages_.cbegin(), packages_.cend(), [](const PackageInfo& p) {
        return p.signature.isBlocked();
    });
    if (anyBlocked) {
        installBtn_->setEnabled(false);
        installBtn_->setText(QStringLiteral("文件校验失败，无法安装"));
        return;
    }

    installBtn_->setEnabled(true);
    if (packages_.size() == 1) {
        installBtn_->setText(installActionButtonLabel(packages_.first().action));
    } else {
        installBtn_->setText(QStringLiteral("全部安装 (%1)").arg(packages_.size()));
    }
}

void MainWindow::onInstallClicked() {
    const bool anyBlocked = std::any_of(packages_.cbegin(), packages_.cend(), [](const PackageInfo& p) {
        return p.signature.isBlocked();
    });
    if (packages_.isEmpty() || anyBlocked) {
        return;
    }

    const bool needsConfirm = std::any_of(packages_.cbegin(), packages_.cend(), [](const PackageInfo& p) {
        return p.signature.needsIgnoreConfirmation();
    });
    if (needsConfirm && !confirmUnsignedInstall(this, packages_)) {
        return;
    }

    InstallOptions options;
    for (const PackageInfo& pkg : packages_) {
        options.rpmPaths.append(pkg.path);
        if (pkg.action == InstallAction::Downgrade) {
            options.allowDowngrade = true;
        }
        if (pkg.action == InstallAction::Reinstall) {
            options.forceReinstall = true;
        }
    }
    options.allowUnsigned = needsConfirm;
    options.noRefresh = noRefreshChk_->isChecked();
    startInstall(options);
}

void MainWindow::startInstall(const InstallOptions& options) {
    installing_ = true;
    progressTitle_->setText(QStringLiteral("正在安装软件包…"));
    progressStep_->setText(QStringLiteral("等待管理员密码授权…"));
    progressBar_->setRange(0, 0);
    progressLogs_->clear();
    progressLogs_->setExpanded(false);
    stack_->setCurrentIndex(PageProgress);

    if (installer_ != nullptr) {
        installer_->deleteLater();
    }
    installer_ = new PrivilegeInstaller(this);
    connect(installer_, &PrivilegeInstaller::eventReceived, this, &MainWindow::onInstallEvent);
    connect(installer_, &PrivilegeInstaller::promptRequested, this, &MainWindow::onInstallPromptRequested);
    connect(installer_, &PrivilegeInstaller::finished, this, &MainWindow::onInstallFinished);
    installer_->start(options);
}

void MainWindow::onInstallEvent(const InstallEvent& event) {
    switch (event.kind) {
        case InstallEvent::Kind::Progress: {
            const QString label = event.percent.has_value()
                                      ? QStringLiteral("%1（%2%）").arg(event.message).arg(*event.percent)
                                      : event.message;
            progressStep_->setText(label);
            if (event.percent.has_value()) {
                if (progressBar_->maximum() == 0) {
                    progressBar_->setRange(0, 100);
                }
                progressBar_->setValue(std::clamp(*event.percent, 0, 100));
            }
            break;
        }
        case InstallEvent::Kind::Status:
            progressStep_->setText(event.message);
            break;
        case InstallEvent::Kind::Summary:
            progressTitle_->setText(event.message);
            break;
        case InstallEvent::Kind::Log:
        case InstallEvent::Kind::Error:
            progressLogs_->appendLine(event.message);
            break;
        case InstallEvent::Kind::Prompt:
            break;
    }
}

void MainWindow::onInstallPromptRequested(const PromptRequest& prompt) {
    progressStep_->setText(QStringLiteral("等待您选择依赖或安装冲突解决方案…"));
    const PromptDecision decision = askZypperPrompt(this, prompt);
    if (installer_ != nullptr) {
        installer_->respondToPrompt(decision.value, decision.cancelled);
    }
    if (!decision.cancelled) {
        progressStep_->setText(QStringLiteral("正在应用所选方案并继续安装…"));
    } else {
        progressStep_->setText(QStringLiteral("正在取消安装…"));
    }
}

void MainWindow::handleInstallFinished(const InstallResult& result) {
    onInstallFinished(result);
}

void MainWindow::onInstallFinished(const InstallResult& result) {
    installing_ = false;
    if (result.cancelled) {
        stack_->setCurrentIndex(PageInfo);
        return;
    }

    launchableApps_.clear();
    launchAppBtn_->setVisible(false);

    if (result.success) {
        const QIcon icon = QIcon::fromTheme(QStringLiteral("dialog-ok-apply"));
        if (!icon.isNull()) {
            resultIcon_->setPixmap(icon.pixmap(36, 36));
        }
        resultTitle_->setText(QStringLiteral("安装成功"));
        resultDetail_->setText(result.summary);
        resultLogs_->setText(result.logs.isEmpty() ? progressLogs_->text() : result.logs);
        resultLogs_->setExpanded(false);
        retryBtn_->setVisible(false);
        copyErrBtn_->setVisible(false);

        launchableApps_ = findLaunchableApps(packages_);
        if (!launchableApps_.isEmpty()) {
            launchAppBtn_->setText(QStringLiteral("启动 %1").arg(launchableApps_.first().name));
            launchAppBtn_->setVisible(true);
        }
    } else {
        const QIcon icon = QIcon::fromTheme(QStringLiteral("dialog-error"));
        if (!icon.isNull()) {
            resultIcon_->setPixmap(icon.pixmap(36, 36));
        }
        resultTitle_->setText(QStringLiteral("安装失败"));
        resultDetail_->setText(result.errorReason.isEmpty() ? result.summary : result.errorReason);
        resultLogs_->setText(result.logs.isEmpty() ? progressLogs_->text() : result.logs);
        resultLogs_->setExpanded(true);
        retryBtn_->setVisible(true);
        copyErrBtn_->setVisible(true);
    }

    stack_->setCurrentIndex(PageResult);
}

void MainWindow::onLaunchAppClicked() {
    if (launchableApps_.isEmpty()) {
        return;
    }
    if (!launchDesktopApp(launchableApps_.first())) {
        QMessageBox::information(
            this,
            QStringLiteral("未能启动应用"),
            QStringLiteral("安装已完成，但无法自动拉起 %1，请从系统应用菜单中打开。")
                .arg(launchableApps_.first().name));
    }
}

void MainWindow::onCopyResultLogs() {
    if (QClipboard* clipboard = QApplication::clipboard()) {
        clipboard->setText(resultLogs_->text());
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event == nullptr || installing_) {
        return;
    }
    const QMimeData* mime = event->mimeData();
    if (mime != nullptr && mime->hasUrls()) {
        const QList<QUrl> urls = mime->urls();
        for (const QUrl& url : urls) {
            if (url.isLocalFile() && url.toLocalFile().toLower().endsWith(QLatin1String(".rpm"))) {
                event->acceptProposedAction();
                return;
            }
        }
    }
    event->ignore();
}

void MainWindow::dropEvent(QDropEvent* event) {
    if (event == nullptr || installing_) {
        return;
    }
    const QMimeData* mime = event->mimeData();
    if (mime == nullptr || !mime->hasUrls()) {
        return;
    }
    QStringList paths;
    const QList<QUrl> urls = mime->urls();
    for (const QUrl& url : urls) {
        if (url.isLocalFile() && url.toLocalFile().toLower().endsWith(QLatin1String(".rpm"))) {
            paths.append(url.toLocalFile());
        }
    }
    if (!paths.isEmpty()) {
        loadPackages(paths);
        event->acceptProposedAction();
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (event == nullptr) {
        return;
    }
    if (installing_) {
        QMessageBox::information(
            this,
            QStringLiteral("正在安装"),
            QStringLiteral("软件包正在安装中，为避免系统包数据库损坏，请等待安装完成。"));
        event->ignore();
        return;
    }
    QDialog::closeEvent(event);
}

}  // namespace rpm_gui
