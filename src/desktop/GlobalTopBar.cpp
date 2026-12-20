#include "desktop/GlobalTopBar.h"
#include "adapters/SchoolPackage.h"
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLineEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QShortcut>

namespace campus {

GlobalTopBar::GlobalTopBar(const SchoolPackage &school, QWidget *parent)
    : QWidget(parent), schoolName_(school.name),
      automaticallyIdentified_(school.automaticallyIdentified) {
    buildUi();
    setSchool(school.name, school.automaticallyIdentified);
}

GlobalTopBar::GlobalTopBar(const QString &schoolName, bool automaticallyIdentified,
                           QWidget *parent)
    : QWidget(parent), schoolName_(schoolName),
      automaticallyIdentified_(automaticallyIdentified) {
    buildUi();
    setSchool(schoolName, automaticallyIdentified);
}

void GlobalTopBar::buildUi() {
    setObjectName("globalTopBar");
    setProperty("brandRole", "topbar");
    setAccessibleName("顶部全局工具栏");
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *bar = new QHBoxLayout(this);
    bar->setContentsMargins(16, 10, 16, 10);
    bar->setSpacing(10);

    schoolPill_ = new QPushButton;
    schoolPill_->setObjectName("globalSchoolPill");
    schoolPill_->setProperty("brandRole", "pill");
    schoolPill_->setCursor(Qt::PointingHandCursor);
    schoolPill_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    connect(schoolPill_, &QPushButton::clicked, this, &GlobalTopBar::universityRequested);
    bar->addWidget(schoolPill_);

    searchInput_ = new QLineEdit;
    searchInput_->setObjectName("globalSearchInput");
    searchInput_->setClearButtonEnabled(true);
    searchInput_->setPlaceholderText("搜索本机通知、正文与学校资源 (Ctrl+K)");
    searchInput_->setAccessibleName("统一搜索本机缓存的通知、正文与学校资源");
    searchInput_->setMinimumWidth(110);
    searchInput_->setMaximumWidth(480);
    searchInput_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(searchInput_, &QLineEdit::returnPressed, this, &GlobalTopBar::triggerSearch);
    bar->addWidget(searchInput_, 1);

    searchButton_ = new QPushButton("搜索");
    searchButton_->setObjectName("globalSearchButton");
    searchButton_->setProperty("brandRole", "subtle");
    searchButton_->setAccessibleName("打开统一本地缓存搜索");
    searchButton_->setToolTip("打开统一本地搜索面板 (Ctrl+K)");
    searchButton_->setCursor(Qt::PointingHandCursor);
    connect(searchButton_, &QPushButton::clicked, this, &GlobalTopBar::triggerSearch);
    bar->addWidget(searchButton_);

    bar->addStretch(0);

    refreshButton_ = new QPushButton("更新官网");
    refreshButton_->setObjectName("globalRefreshButton");
    refreshButton_->setAccessibleName("更新当前学校官网通知");
    refreshButton_->setCursor(Qt::PointingHandCursor);
    connect(refreshButton_, &QPushButton::clicked, this, &GlobalTopBar::refreshRequested);
    bar->addWidget(refreshButton_);

    // Guardrail #2: Never use objectName("primary") here; DesktopTests expects "primary"
    // to uniquely resolve NoticePage's refresh button.
    newReminderButton_ = new QPushButton("新建提醒");
    newReminderButton_->setObjectName("globalNewReminderButton");
    newReminderButton_->setProperty("brandRole", "primary");
    newReminderButton_->setAccessibleName("新建个人提醒或待办");
    newReminderButton_->setCursor(Qt::PointingHandCursor);
    connect(newReminderButton_, &QPushButton::clicked, this, &GlobalTopBar::newReminderRequested);
    bar->addWidget(newReminderButton_);

    auto *shortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+K")), this);
    shortcut->setContext(Qt::WindowShortcut);
    connect(shortcut, &QShortcut::activated, this, [this] {
        emit searchRequested(searchInput_->text().trimmed());
    });
}

void GlobalTopBar::setSchool(const SchoolPackage &school) {
    setSchool(school.name, school.automaticallyIdentified);
}

void GlobalTopBar::setSchool(const QString &schoolName, bool automaticallyIdentified) {
    schoolName_ = schoolName.trimmed().isEmpty() ? QString("未选择大学") : schoolName.trimmed();
    automaticallyIdentified_ = automaticallyIdentified;
    schoolPill_->setProperty("draftSchool", automaticallyIdentified_);
    const QString statusText = automaticallyIdentified_ ? QString("本地草案") : QString("学校配置");
    schoolPill_->setAccessibleName(QString("当前学校：%1（%2），点击切换大学或查看接入摘要")
                                       .arg(schoolName_, statusText));
    schoolPill_->setToolTip(QString("%1 · %2\n点击切换学校或查看官网接入覆盖摘要")
                                .arg(schoolName_, statusText));
    updateResponsiveLabels();
}

void GlobalTopBar::setRefreshing(bool refreshing) {
    refreshing_ = refreshing;
    refreshButton_->setEnabled(!refreshing_);
    updateResponsiveLabels();
}

void GlobalTopBar::focusSearch() {
    searchInput_->setFocus(Qt::ShortcutFocusReason);
    searchInput_->selectAll();
}

void GlobalTopBar::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updateResponsiveLabels();
}

void GlobalTopBar::updateResponsiveLabels() {
    const bool compact = width() > 0 && width() < 680;
    const QString badge = automaticallyIdentified_ ? QString("草案") : QString("学校配置");
    QString displaySchool = schoolName_;
    if (compact && displaySchool.size() > 8)
        displaySchool = displaySchool.left(7) + QStringLiteral("…");

    schoolPill_->setText(compact ? displaySchool : QString("%1 · %2").arg(displaySchool, badge));
    searchButton_->setVisible(!compact);
    refreshButton_->setText(refreshing_ ? (compact ? QString("更新中…") : QString("正在更新…"))
                                        : (compact ? QString("更新") : QString("更新官网")));
    newReminderButton_->setText(compact ? QString("+ 提醒") : QString("新建提醒"));
    searchInput_->setPlaceholderText(
        compact ? QString("搜索本机缓存 (Ctrl+K)")
                : QString("搜索本机通知、正文与学校资源 (Ctrl+K)"));
}

void GlobalTopBar::triggerSearch() {
    emit searchRequested(searchInput_->text().trimmed());
}

} // namespace campus
