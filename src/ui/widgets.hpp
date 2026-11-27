#pragma once

#include "core/models.hpp"

#include <QFrame>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QWidget>

namespace rpm_gui {

/// Load brand icon from theme, embedded Qt resource, or system package fallback.
QIcon loadAppIcon();

class SignatureBanner : public QFrame {
    Q_OBJECT

public:
    explicit SignatureBanner(QWidget* parent = nullptr);

    void setReport(const SignatureReport& report);
    void setDetailsExpanded(bool expanded);

    QString titleText() const { return titleLabel_->text(); }
    QString detailsText() const { return detailsBox_->toPlainText(); }
    bool isDetailsVisible() const { return detailsBox_->isVisible(); }

private slots:
    void onToggleDetails();

private:
    QLabel* iconLabel_ = nullptr;
    QLabel* titleLabel_ = nullptr;
    QLabel* descLabel_ = nullptr;
    QPushButton* detailsBtn_ = nullptr;
    QPlainTextEdit* detailsBox_ = nullptr;
    bool detailsExpanded_ = false;
};

class PackageHeaderCard : public QFrame {
    Q_OBJECT

public:
    explicit PackageHeaderCard(QWidget* parent = nullptr);

    void setPackage(const PackageInfo& pkg);

private:
    QLabel* iconLabel_ = nullptr;
    QLabel* nameLabel_ = nullptr;
    QLabel* badgeLabel_ = nullptr;
    QLabel* metaLabel_ = nullptr;
    QLabel* summaryLabel_ = nullptr;
};

class FilterableListTab : public QWidget {
    Q_OBJECT

public:
    FilterableListTab(const QString& placeholder, const QString& emptyText, QWidget* parent = nullptr);

    void setItems(const QStringList& items);
    int visibleCount() const { return listWidget_->count(); }
    void setFilterText(const QString& text) { searchInput_->setText(text); }

private slots:
    void applyFilter(const QString& query);

private:
    QString emptyText_;
    QStringList items_;
    QLineEdit* searchInput_ = nullptr;
    QLabel* countLabel_ = nullptr;
    QListWidget* listWidget_ = nullptr;
};

class CollapsibleLogPanel : public QWidget {
    Q_OBJECT

public:
    explicit CollapsibleLogPanel(QWidget* parent = nullptr);

    void setExpanded(bool expanded);
    void clear();
    void appendLine(const QString& line);
    void setText(const QString& text);
    QString text() const;

private slots:
    void onToggle();
    void onCopy();

private:
    QPushButton* toggleBtn_ = nullptr;
    QPushButton* copyBtn_ = nullptr;
    QPlainTextEdit* editor_ = nullptr;
    bool expanded_ = false;
};

}  // namespace rpm_gui
