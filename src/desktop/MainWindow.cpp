#include "desktop/MainWindow.h"
#include "desktop/NoticePage.h"
#include "desktop/SourcePage.h"
#include "desktop/UniversityPage.h"
#include "desktop/SubscriptionPage.h"
#include "desktop/TaskPage.h"
#include "desktop/AiSourcesPage.h"
#include "desktop/CalendarPage.h"
#include "desktop/ResourcePage.h"
#include "desktop/BrandTheme.h"
#include "desktop/OverviewPage.h"
#include "adapters/SchoolPackage.h"
#include "adapters/RefreshCoordinator.h"
#include "adapters/ResourceDiscovery.h"
#include <stdexcept>
#include <memory>
#include <utility>
#include <QTabWidget>
#include <QTabBar>
#include <QStatusBar>
#include <QSettings>
#include <QCloseEvent>
#include <QPushButton>
#include "desktop/NavigationSidebar.h"
#include "desktop/LocalSearchDialog.h"
#include "application/LocalSearchService.h"
#include <QDesktopServices>
#include "desktop/GlobalTopBar.h"
#include <QResizeEvent>
#include <QVBoxLayout>
#include <QHBoxLayout>

namespace campus {
MainWindow::MainWindow(const SchoolPackage &school, NoticeService &notices, SourceService &sources,
                       RefreshCoordinator &coordinator, const UniversityRegistry &registry,
                       SubscriptionService &subscriptions, TaskService &tasks,
                       ResourceService *resources, ResourceDiscovery *resourceDiscovery) {
    if ((resources == nullptr) != (resourceDiscovery == nullptr))
        throw std::invalid_argument("学校资源服务与发现器必须同时提供");
    setWindowTitle("CampusPulse · " + school.name);
    resize(1380, 880);
    auto *pages = new QTabWidget;
    pages->setObjectName("mainTabs");
    pages->tabBar()->setUsesScrollButtons(true);
    pages->tabBar()->setExpanding(false);
    // Only the responsive readers may ignore inactive settings pages' minimum size.
    connect(pages, &QTabWidget::currentChanged, pages, [pages](int) {
        const auto name = pages->currentWidget()->objectName();
        const auto policy = name == "overviewPage" || name == "noticePage"
                                ? QSizePolicy::Ignored : QSizePolicy::Preferred;
        pages->setSizePolicy(policy, policy);
    });
    notices_ = new NoticePage(school, notices, coordinator);
    pages->addTab(notices_, "通知");
    auto *sourcePage = new SourcePage(school, sources, coordinator);
    pages->addTab(sourcePage, "来源");
    auto *subscriptionPage = new SubscriptionPage(school, subscriptions, coordinator);
    pages->addTab(subscriptionPage, "我的订阅");
    tasks_ = new TaskPage(school, tasks, coordinator);
    connect(tasks_, &TaskPage::reminderTestRequested, this, &MainWindow::reminderTestRequested);
    connect(tasks_, &TaskPage::reminderSoundSettingsRequested, this,
            &MainWindow::reminderSoundSettingsRequested);
    pages->addTab(tasks_, "我的待办");
    connect(notices_, &NoticePage::addTaskRequested, tasks_, [this, pages](const QString &id) {
        if (tasks_->createForNotice(id))
            pages->setCurrentWidget(tasks_);
    });
    connect(tasks_, &TaskPage::noticeRequested, this, [this, pages](const QString &id) {
        if (notices_->showNotice(id))
            pages->setCurrentWidget(notices_);
    });
    connect(tasks_, &TaskPage::showNoticesRequested, this,
            [this, pages] { pages->setCurrentWidget(notices_); });
    connect(notices_, &NoticePage::saveSubscriptionRequested, subscriptionPage,
            [pages, subscriptionPage](NoticeQuery query) {
                if (subscriptionPage->createFromQuery(std::move(query)))
                    pages->setCurrentWidget(subscriptionPage);
            });
    connect(subscriptionPage, &SubscriptionPage::noticeRequested, this,
            [this, pages](const QString &id) {
                if (notices_->showNotice(id))
                    pages->setCurrentWidget(notices_);
            });
    auto *universities = new UniversityPage(registry, school.id);
    pages->addTab(universities, "大学");
    auto *ai = new AiSourcesPage(school, registry, coordinator);
    pages->addTab(ai, "AI补充");
    connect(sourcePage, &SourcePage::aiSupplementRequested, this,
        [pages, ai](const QString &sourceId) {
            ai->focusPendingSource(sourceId);
            pages->setCurrentWidget(ai);
        });
    QSettings navigationSettings;
    const bool pendingAiResults = navigationSettings.value("pendingAiResultsSchool").toString() == school.id;
    if (navigationSettings.value("pendingAiResultsSchool").toString() == school.id) {
        navigationSettings.remove("pendingAiResultsSchool");
        pages->setCurrentWidget(ai);
    }
    calendar_ = new CalendarPage(school, tasks);
    pages->addTab(calendar_, "日历");
    if (resources) {
        resources_ = new ResourcePage(school, *resources, *resourceDiscovery);
        pages->addTab(resources_, "学校资源");
    }
    connect(tasks_, &TaskPage::tasksChanged, calendar_, [this] { calendar_->reload(); });
    connect(calendar_, &CalendarPage::tasksChanged, tasks_, [this] { tasks_->reload(); });
    connect(calendar_, &CalendarPage::noticeRequested, this, [this, pages](const QString &id) {
        if (notices_->showNotice(id))
            pages->setCurrentWidget(notices_);
    });
    connect(calendar_, &CalendarPage::showTasksRequested, this,
            [this, pages] { pages->setCurrentWidget(tasks_); });
    connect(pages, &QTabWidget::currentChanged, this, [this, pages](int index) {
        if (pages->widget(index) == calendar_)
            calendar_->reload();
        if (resources_ && pages->widget(index) == resources_)
            resources_->activation();
    });
    const QStringList icons{"notices",      "sources", "subscriptions", "tasks",
                            "universities", "ai",      "calendar", "sources"};
    for (int i = 0; i < pages->count(); ++i)
        pages->setTabIcon(i, BrandTheme::navigationIcon(icons.at(i)));
    overview_ = new OverviewPage(school, notices, sources, tasks);
    pages->addTab(overview_, BrandTheme::navigationIcon("universities"), "校园概览");
    pages->setCurrentWidget(pendingAiResults ? static_cast<QWidget *>(ai) : overview_);
    overview_->setResourcesAvailable(resources_ != nullptr);
    connect(overview_, &OverviewPage::noticesRequested, this, [this, pages] { pages->setCurrentWidget(notices_); });
    connect(overview_, &OverviewPage::sourcesRequested, sourcePage, [pages, sourcePage] { pages->setCurrentWidget(sourcePage); });
    connect(overview_, &OverviewPage::resourcesRequested, this, [this, pages] {
        if (resources_) pages->setCurrentWidget(resources_);
    });
    connect(overview_, &OverviewPage::newReminderRequested, this, [this, pages] {
        if (tasks_->createManual()) pages->setCurrentWidget(tasks_);
    });
    connect(overview_, &OverviewPage::tasksRequested, this, [this] { showTask(); });
    connect(overview_, &OverviewPage::taskRequested, this, &MainWindow::showTask);
    connect(overview_, &OverviewPage::noticeRequested, this, [this, pages](const QString &id) {
        if (notices_->showNotice(id)) pages->setCurrentWidget(notices_);
    });
    connect(&coordinator, &RefreshCoordinator::changed, overview_, &OverviewPage::reload);
    connect(&coordinator, &RefreshCoordinator::sourcesChanged, overview_, &OverviewPage::reload);
    connect(tasks_, &TaskPage::tasksChanged, overview_, &OverviewPage::reload);
    connect(calendar_, &CalendarPage::tasksChanged, overview_, &OverviewPage::reload);
    connect(pages, &QTabWidget::currentChanged, overview_, [this, pages](int) {
        if (pages->currentWidget() == overview_) overview_->reload();
    });
    auto pendingAiConfig = std::make_shared<QString>();
    const auto applyPendingAiConfig = [this, &coordinator, resourceDiscovery, pendingAiConfig] {
        if (pendingAiConfig->isEmpty() || coordinator.busy() ||
            (resourceDiscovery && resourceDiscovery->busy()))
            return;
        const auto config = std::exchange(*pendingAiConfig, {});
        emit universitySelected(config);
    };
    connect(ai, &AiSourcesPage::configReady, this,
            [pendingAiConfig, applyPendingAiConfig](const QString &config) {
                *pendingAiConfig = config;
                applyPendingAiConfig();
            });
    connect(&coordinator, &RefreshCoordinator::finished, this,
            [applyPendingAiConfig](int, int) { applyPendingAiConfig(); });
    if (resourceDiscovery) {
        connect(resourceDiscovery, &ResourceDiscovery::finished, this,
                [applyPendingAiConfig](int, int, int) { applyPendingAiConfig(); });
        connect(resourceDiscovery, &ResourceDiscovery::failed, this,
                [applyPendingAiConfig](const QString &) { applyPendingAiConfig(); });
    }
    connect(universities, &UniversityPage::universitySelected, this,
            &MainWindow::universitySelected);
    connect(universities, &UniversityPage::homepageDiscoveryRequested, this,
            &MainWindow::universityHomepageRequested);
    const auto updateUniversityBusy = [universities, &coordinator, resourceDiscovery] {
        universities->setRefreshing(coordinator.busy() || (resourceDiscovery && resourceDiscovery->busy()));
    };
    connect(&coordinator, &RefreshCoordinator::started, universities,
            [universities] { universities->setRefreshing(true); });
    connect(&coordinator, &RefreshCoordinator::finished, universities,
            [updateUniversityBusy](int, int) { updateUniversityBusy(); });
    if (resourceDiscovery) {
        connect(resourceDiscovery, &ResourceDiscovery::started, universities,
                [universities] { universities->setRefreshing(true); });
        connect(resourceDiscovery, &ResourceDiscovery::finished, universities,
                [updateUniversityBusy](int, int, int) { updateUniversityBusy(); });
        connect(resourceDiscovery, &ResourceDiscovery::failed, universities,
                [updateUniversityBusy](const QString &) { updateUniversityBusy(); });
    }
    pages->tabBar()->hide();
    auto *shell = new QWidget;
    shell->setObjectName("mainShell");
    auto *shellLayout = new QHBoxLayout(shell);
    shellLayout->setContentsMargins(0, 0, 0, 0);
    shellLayout->setSpacing(0);
    const NavigationTargets targets{overview_, notices_, tasks_, calendar_, resources_,
                                    subscriptionPage, sourcePage, universities, ai};
    sidebar_ = new NavigationSidebar(*pages, targets);
    sidebar_->adaptToWindowWidth(width());
    shellLayout->addWidget(sidebar_);
    auto *content = new QVBoxLayout;
    content->setSpacing(0);
    auto *bar = new GlobalTopBar(school);
    // Let the command bar switch to compact labels before its wide size hint constrains the window.
    bar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    content->addWidget(bar);
    content->addWidget(pages, 1);
    shellLayout->addLayout(content, 1);
    connect(bar, &GlobalTopBar::universityRequested, pages,
            [pages, universities] { pages->setCurrentWidget(universities); });
    connect(bar, &GlobalTopBar::newReminderRequested, overview_, &OverviewPage::newReminderRequested);
    connect(bar, &GlobalTopBar::refreshRequested, notices_, [pages, this] {
        pages->setCurrentWidget(notices_);
        notices_->findChild<QPushButton *>("primary")->click();
    });
    bar->setRefreshing(coordinator.busy());
    connect(&coordinator, &RefreshCoordinator::started, bar, [bar] { bar->setRefreshing(true); });
    connect(&coordinator, &RefreshCoordinator::finished, bar, [bar](int, int) { bar->setRefreshing(false); });
    auto service = std::make_shared<LocalSearchService>(notices, resources, school.id.toStdString());
    auto *search = new LocalSearchDialog(school.id, school.name, service.get(), this);
    connect(bar, &GlobalTopBar::searchRequested, search, [search, service](const QString &query) {
        search->invalidateCache();
        search->openWithQuery(query);
    });
    connect(search, &LocalSearchDialog::noticeRequested, this, [this, pages](const QString &id) {
        if (notices_->showNotice(id))
            pages->setCurrentWidget(notices_);
        else
            statusBar()->showMessage("未找到对应通知，请重新搜索", 5000);
    });
    connect(search, &LocalSearchDialog::resourceRequested, this, [this, pages](const QString &id) {
        if (resources_ && resources_->showResource(id))
            pages->setCurrentWidget(resources_);
        else
            statusBar()->showMessage("未找到对应资源，请重新搜索", 5000);
    });
    connect(search, &LocalSearchDialog::openUrlRequested, this, [this](const QUrl &url) {
        if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
            (url.scheme() != "https" && url.scheme() != "http") || !QDesktopServices::openUrl(url))
            statusBar()->showMessage("无法打开原文，请核对来源地址", 5000);
    });
    setCentralWidget(shell);
    BrandTheme::applyWindow(*this);
}
void MainWindow::resizeEvent(QResizeEvent *event) {
    QMainWindow::resizeEvent(event);
    if (sidebar_)
        sidebar_->adaptToWindowWidth(event->size().width());
}

void MainWindow::reload() {
    overview_->reload();
    notices_->reload();
    tasks_->reload();
    calendar_->reload();
    if (resources_)
        resources_->reload();
}
void MainWindow::showReminder(const QString &title) {
    statusBar()->showMessage("待办提醒：" + title, 60000);
}
void MainWindow::showTask(const QString &taskId) {
    tasks_->reload(taskId);
    findChild<QTabWidget *>("mainTabs")->setCurrentWidget(tasks_);
    showNormal();
    raise();
    activateWindow();
}
void MainWindow::setBackgroundReminders(bool enabled) { backgroundReminders_ = enabled; }
void MainWindow::closeEvent(QCloseEvent *event) {
    if (backgroundReminders_) {
        hide();
        event->ignore();
        return;
    }
    QMainWindow::closeEvent(event);
}
bool MainWindow::selectContaining(const QString &keyword) {
    return notices_->selectContaining(keyword);
}
} // namespace campus
