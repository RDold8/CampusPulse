#include "desktop/NavigationSidebar.h"
#include "desktop/BrandTheme.h"
#include <QAction>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSize>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace campus {

NavigationSidebar::NavigationSidebar(QTabWidget &pages, const NavigationTargets &targets,
                                     QWidget *parent)
    : QWidget(parent), pages_(pages) {
    setObjectName("primaryNavigation");
    setProperty("brandRole", "sidebar");
    setAccessibleName("主导航侧边栏");
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 14, 10, 14);
    root->setSpacing(4);

    // Top brand bar + collapse toggle
    auto *brandRow = new QHBoxLayout;
    brandRow->setContentsMargins(4, 0, 2, 8);
    brandRow->setSpacing(8);

    auto *brandLogo = new QLabel;
    brandLogo->setObjectName("campusBrandLogo");
    brandLogo->setPixmap(BrandTheme::applicationIcon().pixmap(QSize(22, 22)));
    brandLogo->setFixedSize(24, 24);
    brandRow->addWidget(brandLogo);

    brandTitle_ = new QLabel("CampusPulse");
    brandTitle_->setObjectName("campusBrand");
    brandRow->addWidget(brandTitle_, 1);

    collapseButton_ = new QToolButton;
    collapseButton_->setObjectName("navigationCollapseButton");
    collapseButton_->setProperty("brandRole", "ghostIcon");
    collapseButton_->setAccessibleName("收起或展开侧边导航栏");
    collapseButton_->setCursor(Qt::PointingHandCursor);
    connect(collapseButton_, &QToolButton::clicked, this, [this] {
        manualOverride_ = true;
        setCollapsed(!collapsed_);
    });
    brandRow->addWidget(collapseButton_);
    root->addLayout(brandRow);

    // Primary daily workflow group
    primaryHeader_ = new QLabel("日常工作台");
    primaryHeader_->setObjectName("navPrimarySectionLabel");
    primaryHeader_->setProperty("brandRole", "sectionCaption");
    root->addWidget(primaryHeader_);

    addNavButton("navigateOverviewButton", "校园概览", "universities", targets.overview);
    addNavButton("navigateNoticesButton", "学校通知", "notices", targets.notices);
    addNavButton("navigateTasksButton", "提醒与待办", "tasks", targets.tasks);
    addNavButton("navigateCalendarButton", "日历与导出", "calendar", targets.calendar);
    resourcesButton_ = addNavButton("navigateResourcesButton", "学校资源", "sources",
                                    targets.resources, "学校资源服务尚未启用");

    root->addSpacing(8);
    auto *divider = new QFrame;
    divider->setObjectName("navigationDivider");
    divider->setFrameShape(QFrame::HLine);
    divider->setFixedHeight(1);
    root->addWidget(divider);
    root->addSpacing(6);

    // Management & onboarding group (pushed towards bottom, always directly reachable)
    manageHeader_ = new QLabel("管理与接入");
    manageHeader_->setObjectName("navManageSectionLabel");
    manageHeader_->setProperty("brandRole", "sectionCaption");
    root->addWidget(manageHeader_);

    addNavButton("navigateSubscriptionsButton", "我的订阅", "subscriptions", targets.subscriptions);
    addNavButton("navigateSourcesButton", "来源与状态", "sources", targets.sources);
    addNavButton("navigateUniversityButton", "大学与接入", "universities", targets.universities);
    addNavButton("navigateAiButton", "AI 补充", "ai", targets.ai);

    root->addStretch(1);

    // Preserve QAction objects for DesktopTests and keyboard triggers
    addCompatAction("navigateSourcesAction", "来源与更新状态", targets.sources);
    addCompatAction("navigateSubscriptionsAction", "我的订阅", targets.subscriptions);
    addCompatAction("navigateUniversityAction", "切换大学", targets.universities);
    addCompatAction("navigateAiAction", "AI 补充", targets.ai);
    addCompatAction("navigateCalendarAction", "日历与导出", targets.calendar);

    connect(&pages_, &QTabWidget::currentChanged, this, [this](int) { syncCheckedState(); });
    applyCollapseVisuals();
    syncCheckedState();
}

QPushButton *NavigationSidebar::addNavButton(const char *objectName, const QString &label,
                                             const QString &iconKey, QWidget *target,
                                             const QString &disabledTip) {
    auto *button = new QPushButton(label);
    button->setObjectName(QString::fromLatin1(objectName));
    button->setProperty("brandRole", "navigation");
    button->setAccessibleName(label);
    button->setCheckable(true);
    button->setIcon(BrandTheme::navigationIcon(iconKey));
    button->setIconSize(QSize(18, 18));
    button->setCursor(Qt::PointingHandCursor);
    button->setEnabled(target != nullptr);
    if (!target && !disabledTip.isEmpty())
        button->setToolTip(disabledTip);
    else
        button->setToolTip(label);

    layout()->addWidget(button);
    items_.push_back({button, target, label});

    connect(button, &QPushButton::clicked, this, [this, button] {
        for (const auto &item : items_) {
            if (item.button == button && item.target) {
                pages_.setCurrentWidget(item.target);
                break;
            }
        }
        syncCheckedState();
    });
    return button;
}

QAction *NavigationSidebar::addCompatAction(const char *objectName, const QString &label,
                                            QWidget *target) {
    auto *action = new QAction(label, this);
    action->setObjectName(QString::fromLatin1(objectName));
    action->setEnabled(target != nullptr);
    connect(action, &QAction::triggered, this, [this, target] {
        if (target)
            pages_.setCurrentWidget(target);
    });
    addAction(action);
    return action;
}

void NavigationSidebar::setResourcesAvailable(bool available, QWidget *resourceTarget) {
    if (!resourcesButton_)
        return;
    for (auto &item : items_) {
        if (item.button == resourcesButton_) {
            if (resourceTarget)
                item.target = resourceTarget;
            const bool enabled = available && item.target != nullptr;
            resourcesButton_->setEnabled(enabled);
            resourcesButton_->setToolTip(enabled ? item.label : QString("学校资源服务尚未启用"));
            break;
        }
    }
    syncCheckedState();
}

void NavigationSidebar::setCollapsed(bool collapsed) {
    if (collapsed_ == collapsed)
        return;
    collapsed_ = collapsed;
    applyCollapseVisuals();
    emit collapsedChanged(collapsed_);
}

void NavigationSidebar::adaptToWindowWidth(int windowWidth) {
    if (manualOverride_ && windowWidth >= 680)
        return;
    // Automatically collapse below 820px so narrow viewports (e.g. 600x600 accessibility checks)
    // keep generous reading and form width.
    const bool wantCollapsed = windowWidth > 0 && windowWidth < 820;
    if (windowWidth < 680)
        manualOverride_ = false;
    setCollapsed(wantCollapsed);
}

void NavigationSidebar::syncCheckedState() {
    auto *current = pages_.currentWidget();
    for (const auto &item : items_)
        item.button->setChecked(item.target != nullptr && item.target == current);
}

void NavigationSidebar::applyCollapseVisuals() {
    setFixedWidth(collapsed_ ? 56 : 196);
    brandTitle_->setVisible(!collapsed_);
    primaryHeader_->setVisible(!collapsed_);
    manageHeader_->setVisible(!collapsed_);
    collapseButton_->setText(collapsed_ ? QString("»") : QString("«"));
    collapseButton_->setToolTip(collapsed_ ? QString("展开导航栏") : QString("收起导航栏"));

    for (const auto &item : items_) {
        item.button->setText(collapsed_ ? QString() : item.label);
        item.button->setProperty("collapsed", collapsed_);
        if (item.button->isEnabled())
            item.button->setToolTip(item.label);
    }
    if (auto *root = qobject_cast<QVBoxLayout *>(layout()))
        root->setContentsMargins(collapsed_ ? 6 : 10, 14, collapsed_ ? 6 : 10, 14);
}

} // namespace campus
