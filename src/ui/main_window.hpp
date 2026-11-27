#pragma once

#include "core/models.hpp"
#include "core/privilege.hpp"
#include "ui/widgets.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFrame>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QTabWidget>
#include <QThread>

namespace rpm_gui {

class InspectWorker : public QThread {
    Q_OBJECT

public:
    explicit InspectWorker(QStringList paths, QObject* parent = nullptr);

signals:
    void finishedOk(const QList<rpm_gui::PackageInfo>& packages);
    void failed(const QString& message);

protected:
    void run() override;

private:
    QStringList paths_;
};

class MainWindow : public QDialog {
    Q_OBJECT

public:
    static constexpr int PageEmpty = 0;
    static constexpr int PageInfo = 1;
    static constexpr int PageProgress = 2;
    static constexpr int PageResult = 3;

    explicit MainWindow(const QStringList& initialPaths = {}, QWidget* parent = nullptr);
    ~MainWindow() override;

    void loadPackages(const QStringList& paths);

    // Accessors used by tests and diagnostics
    int currentPage() const { return stack_->currentIndex(); }
    QList<PackageInfo> packages() const { return packages_; }
    bool isInspecting() const { return inspectWorker_ != nullptr && inspectWorker_->isRunning(); }
    bool waitForInspect(int timeoutMs = 5000);
    QPushButton* installButton() const { return installBtn_; }
    SignatureBanner* signatureBanner() const { return sigBanner_; }
    FilterableListTab* filesTab() const { return filesTab_; }
    FilterableListTab* requiresTab() const { return requiresTab_; }
    QCheckBox* noRefreshCheckBox() const { return noRefreshChk_; }
    CollapsibleLogPanel* resultLogsPanel() const { return resultLogs_; }
    void handleInstallFinished(const InstallResult& result);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onChooseFiles();
    void onSetDefaultHandler();
    void onDismissDefaultBar();
    void onInspectFinished(const QList<rpm_gui::PackageInfo>& packages);
    void onInspectFailed(const QString& message);
    void onPackageSelected(int index);
    void onInstallClicked();
    void onInstallEvent(const rpm_gui::InstallEvent& event);
    void onInstallPromptRequested(const rpm_gui::PromptRequest& prompt);
    void onInstallFinished(const rpm_gui::InstallResult& result);
    void onLaunchAppClicked();
    void onCopyResultLogs();

private:
    void buildEmptyPage();
    void buildInfoPage();
    void buildProgressPage();
    void buildResultPage();
    void refreshDefaultHandlerBar();
    void renderPackage(const PackageInfo& pkg);
    void updatePrimaryButton();
    void startInstall(const InstallOptions& options);
    static QLabel* makeSelectableLabel(QWidget* parent);

    QList<PackageInfo> packages_;
    QList<DesktopAppEntry> launchableApps_;
    InspectWorker* inspectWorker_ = nullptr;
    PrivilegeInstaller* installer_ = nullptr;
    bool installing_ = false;
    bool defaultBannerDismissed_ = false;

    QStackedWidget* stack_ = nullptr;

    // Page Empty
    QLabel* emptyStatusLabel_ = nullptr;
    QPushButton* chooseBtn_ = nullptr;

    // Page Info
    QFrame* defaultBar_ = nullptr;
    QLabel* defaultBarLabel_ = nullptr;
    QPushButton* setDefaultBtn_ = nullptr;
    QPushButton* dismissDefaultBtn_ = nullptr;

    QWidget* multiBar_ = nullptr;
    QLabel* multiLabel_ = nullptr;
    QComboBox* pkgSelector_ = nullptr;

    PackageHeaderCard* headerCard_ = nullptr;
    SignatureBanner* sigBanner_ = nullptr;
    QTabWidget* tabs_ = nullptr;

    QPlainTextEdit* descriptionBox_ = nullptr;
    QLabel* lblLicense_ = nullptr;
    QLabel* lblVendor_ = nullptr;
    QLabel* lblUrl_ = nullptr;
    QLabel* lblBuildTime_ = nullptr;
    QLabel* lblFileSize_ = nullptr;
    QLabel* lblFilePath_ = nullptr;

    FilterableListTab* requiresTab_ = nullptr;
    FilterableListTab* filesTab_ = nullptr;

    QPushButton* openOtherBtn_ = nullptr;
    QCheckBox* noRefreshChk_ = nullptr;
    QPushButton* cancelBtn_ = nullptr;
    QPushButton* installBtn_ = nullptr;

    // Page Progress
    QLabel* progressTitle_ = nullptr;
    QLabel* progressStep_ = nullptr;
    QProgressBar* progressBar_ = nullptr;
    CollapsibleLogPanel* progressLogs_ = nullptr;

    // Page Result
    QLabel* resultIcon_ = nullptr;
    QLabel* resultTitle_ = nullptr;
    QLabel* resultDetail_ = nullptr;
    CollapsibleLogPanel* resultLogs_ = nullptr;
    QPushButton* copyErrBtn_ = nullptr;
    QPushButton* retryBtn_ = nullptr;
    QPushButton* launchAppBtn_ = nullptr;
    QPushButton* closeBtn_ = nullptr;
};

}  // namespace rpm_gui
