#include "desktop/OverviewPage.h"
#include "adapters/SchoolPackage.h"
#include "application/NoticeService.h"
#include "application/SourceService.h"
#include "application/TaskService.h"
#include "desktop/BrandTheme.h"
#include "desktop/TaskDisplay.h"
#include <QBoxLayout>
#include <QButtonGroup>
#include <QDateTime>
#include <QEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSplitter>
#include <QStringList>
#include <QTimeZone>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace campus {
namespace {
QString noticeHighlightBadge(const QString &title) {
    QStringList tags;
    if (title.contains(QStringLiteral("重修")))
        tags.push_back(QStringLiteral("重修"));
    if (title.contains(QStringLiteral("补考")))
        tags.push_back(QStringLiteral("补考"));
    if (title.contains(QStringLiteral("缴费")))
        tags.push_back(QStringLiteral("缴费"));
    if (!tags.isEmpty())
        return QStringLiteral("【") + tags.join(QStringLiteral(" / ")) + QStringLiteral("】");
    if (title.contains(QStringLiteral("奖学金")) || title.contains(QStringLiteral("助学金")) ||
        title.contains(QStringLiteral("减免")))
        return QStringLiteral("【奖助】");
    if (title.contains(QStringLiteral("竞赛")) || title.contains(QStringLiteral("大赛")) ||
        title.contains(QStringLiteral("挑战杯")))
        return QStringLiteral("【竞赛】");
    return {};
}

bool isKeyActionNotice(const QString &title) {
    return title.contains(QStringLiteral("重修")) || title.contains(QStringLiteral("补考")) ||
           title.contains(QStringLiteral("缴费"));
}
} // namespace

OverviewPage::OverviewPage(const SchoolPackage &school, NoticeService &notices,
                           SourceService &sources, TaskService &tasks, QWidget *parent)
    : QWidget(parent), notices_(notices), sources_(sources), tasks_(tasks),
      timeZone_(school.timeZone), schoolName_(school.name),
      draftSchool_(school.automaticallyIdentified) {
    setObjectName("overviewPage");
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea;
    scroll->setObjectName("overviewScroll");
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget;
    scroll->setWidget(content);
    outer->addWidget(scroll);

    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(22, 20, 22, 20);
    layout->setSpacing(14);

    // Hero overview banner
    auto *hero = new QWidget;
    hero->setObjectName("overviewHero");
    hero->setProperty("brandRole", "heroCard");
    actions_ = new QBoxLayout(QBoxLayout::LeftToRight, hero);
    actions_->setContentsMargins(20, 16, 20, 16);
    actions_->setSpacing(12);

    auto *intro = new QVBoxLayout;
    intro->setSpacing(5);

    auto *metaRow = new QHBoxLayout;
    metaRow->setSpacing(8);
    date_ = new QLabel;
    date_->setProperty("brandRole", "muted");
    date_->setTextFormat(Qt::PlainText);
    date_->setWordWrap(true);
    metaRow->addWidget(date_, 1);

    auto *schoolBadge = new QLabel(draftSchool_ ? QStringLiteral("本地草案") : QStringLiteral("学校配置"));
    schoolBadge->setObjectName("overviewSchoolBadge");
    schoolBadge->setProperty("brandRole", draftSchool_ ? "badgeWarning" : "badgeAccent");
    schoolBadge->setVisible(draftSchool_);
    metaRow->addWidget(schoolBadge);
    intro->addLayout(metaRow);

    auto *title = new QLabel("今日安排");
    title->setProperty("brandRole", "heading");
    title->setWordWrap(true);
    intro->addWidget(title);

    summary_ = new QLabel;
    summary_->setObjectName("overviewSummary");
    summary_->setWordWrap(true);
    intro->addWidget(summary_);
    actions_->addLayout(intro, 1);

    auto *buttonCluster = new QHBoxLayout;
    buttonCluster->setSpacing(8);
    const auto addAction = [this, buttonCluster](const char *name, const QString &text,
                                                 bool primaryRole, auto signal) {
        auto *button = new QPushButton(text);
        button->setObjectName(QString::fromLatin1(name));
        if (primaryRole)
            button->setProperty("brandRole", "primary");
        button->setCursor(Qt::PointingHandCursor);
        buttonCluster->addWidget(button);
        connect(button, &QPushButton::clicked, this, signal);
        return button;
    };
    auto *resourceButton = addAction("overviewResourcesButton", "找资源", false,
                                     &OverviewPage::resourcesRequested);
    resourceButton->setEnabled(false);
    resourceButton->setToolTip("学校资源服务尚未启用");
    addAction("overviewNewReminderButton", "新建提醒", true, &OverviewPage::newReminderRequested);
    actions_->addLayout(buttonCluster);
    layout->addWidget(hero);

    // The compact layout uses the text summary instead.
    metricsLayout_ = new QBoxLayout(QBoxLayout::LeftToRight);
    metricsLayout_->setSpacing(12);
    const auto makeMetricCard = [this](const char *cardId, const QString &caption,
                                       QWidget *&cardOut, QLabel *&valueOut, QLabel *&hintOut) {
        auto *card = new QWidget;
        card->setObjectName(QString::fromLatin1(cardId));
        card->setProperty("brandRole", "metricCard");
        auto *box = new QVBoxLayout(card);
        box->setContentsMargins(14, 12, 14, 12);
        box->setSpacing(3);
        auto *label = new QLabel(caption);
        label->setProperty("brandRole", "metricLabel");
        label->setWordWrap(true);
        box->addWidget(label);
        valueOut = new QLabel("0");
        valueOut->setProperty("brandRole", "metricValue");
        valueOut->setWordWrap(true);
        box->addWidget(valueOut);
        hintOut = new QLabel;
        hintOut->setProperty("brandRole", "muted");
        hintOut->setWordWrap(true);
        box->addWidget(hintOut);
        cardOut = card;
        metricsLayout_->addWidget(card, 1);
    };
    makeMetricCard("overviewTodayMetric", "今日计划", todayCard_, todayValue_, todayHint_);
    makeMetricCard("overviewPendingMetric", "待办与逾期", pendingCard_, pendingValue_, pendingHint_);
    makeMetricCard("overviewNoticeMetric", "缓存与重点通知", noticeCard_, noticeValue_, noticeHint_);
    layout->addLayout(metricsLayout_);

    // Dual-column main workspace
    splitter_ = new QSplitter;
    splitter_->setObjectName("overviewSplitter");
    splitter_->setChildrenCollapsible(false);
    auto *splitter = splitter_;
    const auto section = [this, splitter](const QString &title, const QString &help,
                                          QListWidget *&list, const char *name) {
        auto *panel = new QWidget;
        auto *column = new QVBoxLayout(panel);
        panel->setObjectName("overviewPanel");
        column->setContentsMargins(16, 16, 16, 16);
        column->setSpacing(10);
        auto *heading = new QLabel(title);
        heading->setProperty("brandRole", "accessHeading");
        heading->setWordWrap(true);
        auto *row = new QHBoxLayout;
        row->addWidget(heading, 1);
        const bool isTask = &list == &taskList_;
        auto *open = new QPushButton(isTask ? "全部提醒" : "看通知");
        open->setObjectName(isTask ? "overviewTasksButton" : "overviewNoticesButton");
        open->setCursor(Qt::PointingHandCursor);
        connect(open, &QPushButton::clicked, this,
                isTask ? &OverviewPage::tasksRequested : &OverviewPage::noticesRequested);
        row->addWidget(open);
        column->addLayout(row);

        auto *description = new QLabel(help);
        description->setProperty("brandRole", "muted");
        description->setWordWrap(true);
        column->addWidget(description);

        if (isTask) {
            auto *filters = new QHBoxLayout;
            filters->setSpacing(6);
            auto *group = new QButtonGroup(panel);
            for (const auto &key : QStringList{"All", "Today", "Overdue"}) {
                auto *button = new QPushButton;
                button->setObjectName("overviewFilter" + key);
                button->setProperty("brandRole", "filterChip");
                button->setCheckable(true);
                button->setCursor(Qt::PointingHandCursor);
                group->addButton(button, group->buttons().size());
                filters->addWidget(button);
            }
            filters->addStretch(1);
            group->button(0)->setChecked(true);
            connect(group, &QButtonGroup::idClicked, this, [this](int id) {
                filter_ = id;
                filterTasks();
            });
            column->addLayout(filters);
        }

        list = new QListWidget;
        list->setObjectName(QString::fromLatin1(name));
        list->setAccessibleName(title);
        list->setWordWrap(true);
        list->setTextElideMode(Qt::ElideNone);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setUniformItemSizes(false);
        column->addWidget(list, 1);
        splitter->addWidget(panel);
    };
    section("我的待办与提醒", "按个人计划排列，今天与逾期优先。双击或按 Enter 查看详情。",
            taskList_, "overviewTasks");
    section("近期与重点通知", "本地缓存最近 8 条，自动高亮重修/补考/缴费。双击或按 Enter 阅读正文。",
            noticeList_, "overviewNotices");
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter, 1);

    // Bottom source health & trust boundary card
    auto *healthCard = new QWidget;
    healthCard->setObjectName("overviewHealthCard");
    healthCard->setProperty("brandRole", "subtleCard");
    auto *healthLayout = new QVBoxLayout(healthCard);
    healthLayout->setContentsMargins(16, 12, 16, 12);
    healthLayout->setSpacing(8);

    auto *secondaryActions = new QHBoxLayout;
    secondaryActions->setSpacing(10);
    health_ = new QLabel;
    health_->setObjectName("overviewSourceHealth");
    health_->setWordWrap(true);
    secondaryActions->addWidget(health_, 1);

    auto *sourcesButton = new QPushButton("来源与更新状态");
    sourcesButton->setObjectName("overviewSourcesButton");
    sourcesButton->setCursor(Qt::PointingHandCursor);
    connect(sourcesButton, &QPushButton::clicked, this, &OverviewPage::sourcesRequested);
    secondaryActions->addWidget(sourcesButton);
    healthLayout->addLayout(secondaryActions);

    auto *boundary = new QLabel(
        "提醒需要 CampusPulse 保持运行；办理期限请以官方原文为准。概览读取本地缓存，不会自动调用 AI。");
    boundary->setWordWrap(true);
    boundary->setProperty("brandRole", "muted");
    healthLayout->addWidget(boundary);
    layout->addWidget(healthCard);

    error_ = new QLabel;
    error_->setObjectName("overviewError");
    error_->setWordWrap(true);
    layout->addWidget(error_);
    error_->hide();

    connect(taskList_, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        if (!item->data(Qt::UserRole).toString().isEmpty())
            emit taskRequested(item->data(Qt::UserRole).toString());
    });
    connect(noticeList_, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        if (!item->data(Qt::UserRole).toString().isEmpty())
            emit noticeRequested(item->data(Qt::UserRole).toString());
    });

    auto *timer = new QTimer(this);
    timer->setInterval(60000);
    connect(timer, &QTimer::timeout, this, [this] {
        if (isVisible())
            reload();
    });
    timer->start();
    updateLayout();
    reload();
}

void OverviewPage::setResourcesAvailable(bool available) {
    auto *button = findChild<QPushButton *>("overviewResourcesButton");
    button->setEnabled(available);
    button->setToolTip(available ? "查看学习与办事入口" : "学校资源服务尚未启用");
}

void OverviewPage::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updateLayout();
}

void OverviewPage::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange)
        updateLayout();
}

void OverviewPage::updateLayout() {
    const int breakpoint =
        std::max(800, fontMetrics().horizontalAdvance(QString(58, QLatin1Char('M'))));
    const bool narrow = width() < breakpoint;
    actions_->setDirection(narrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    // Use one summary on small screens so today's items stay above the fold.
    for (auto *card : {todayCard_, pendingCard_, noticeCard_})
        card->setVisible(!narrow);
    summary_->setVisible(narrow);
    const auto orientation = narrow ? Qt::Vertical : Qt::Horizontal;
    if (splitter_->orientation() != orientation) {
        splitter_->setOrientation(orientation);
        splitter_->setSizes({500, 500});
    }
    const int listHeight = fontMetrics().lineSpacing() * 8;
    taskList_->setMinimumHeight(listHeight);
    noticeList_->setMinimumHeight(listHeight);
}

void OverviewPage::filterTasks() {
    int visible = 0;
    for (int i = taskList_->count() - 1; i >= 0; --i) {
        auto *item = taskList_->item(i);
        if (!item->data(Qt::UserRole).isValid()) {
            delete taskList_->takeItem(i);
            continue;
        }
        const bool show = !filter_ || item->data(Qt::UserRole + filter_).toBool();
        item->setHidden(!show);
        visible += show;
    }
    if (!visible) {
        const QString message = filter_ == 1
                                    ? "今天没有待办安排"
                                    : filter_ == 2
                                          ? "没有超过计划时间的待办"
                                          : "暂无未完成待办。点击上方“新建提醒”，或从通知页添加待办。";
        auto *empty = new QListWidgetItem(message, taskList_);
        empty->setFlags(Qt::NoItemFlags);
    }
}

void OverviewPage::reload() {
    try {
        error_->hide();
        const auto now = QDateTime::currentDateTimeUtc();
        const auto local = now.toTimeZone(QTimeZone(timeZone_.toUtf8()));
        date_->setText(schoolName_ + "  ·  " +
                       QLocale(QLocale::Chinese, QLocale::China)
                           .toString(local, "yyyy年M月d日 dddd"));

        auto tasks = tasks_.views();
        std::erase_if(tasks,
                      [](const TaskView &view) { return !TaskService::active(view.task.status); });
        const auto today = local.date().toString(Qt::ISODate).toStdString();
        const auto utcNow = now.toString(Qt::ISODate).toStdString();
        struct Entry {
            const TaskView *view;
            QDate day;
            bool late;
        };
        std::vector<Entry> entries;
        int overdue = 0, dueToday = 0, needsReviewCount = 0;
        for (const auto &view : tasks) {
            const auto &time = view.task.time;
            QDate day;
            if (time.precision == TimePrecision::DateTime)
                day = QDateTime::fromString(QString::fromStdString(time.utcDateTime), Qt::ISODate)
                          .toTimeZone(local.timeZone())
                          .date();
            else if (time.precision == TimePrecision::DateOnly)
                day = QDate::fromString(QString::fromStdString(time.date), Qt::ISODate);
            const bool late = TaskService::overdue(view.task, today, utcNow);
            entries.push_back({&view, day, late});
            overdue += late;
            dueToday += day == local.date();
            needsReviewCount += view.needsReview();
        }
        const auto rank = [&](QDate day) {
            if (!day.isValid())
                return 3;
            if (day == local.date())
                return 0;
            return day > local.date() ? 1 : 2;
        };
        std::stable_sort(entries.begin(), entries.end(), [&](const Entry &a, const Entry &b) {
            if (rank(a.day) != rank(b.day))
                return rank(a.day) < rank(b.day);
            if (a.day != b.day)
                return a.late ? a.day > b.day : a.day < b.day;
            return a.view->task.time.utcDateTime < b.view->task.time.utcDateTime;
        });

        const auto notices = notices_.list();
        int keyNoticeCount = 0;
        for (const auto &notice : notices)
            keyNoticeCount += isKeyActionNotice(QString::fromStdString(notice.title));

        summary_->setText(
            QString("今天 %1 项  ·  %2 项待办未完成  ·  %3 项已过计划时间  ·  已保存 %4 条通知")
                .arg(dueToday)
                .arg(tasks.size())
                .arg(overdue)
                .arg(notices.size()));

        // Update KPI metric cards and semantic tones
        todayValue_->setText(QString("%1 项").arg(dueToday));
        todayHint_->setText(dueToday > 0 ? QStringLiteral("今日有待办事项需按时确认")
                                         : QStringLiteral("今日暂无到期事项"));
        todayCard_->setProperty("tone", dueToday > 0 ? "accent" : "neutral");
        BrandTheme::polish(*todayCard_);

        pendingValue_->setText(QString("%1 项").arg(tasks.size()));
        pendingHint_->setText(overdue > 0
                                  ? QString("%1 项已过计划时间").arg(overdue)
                                  : (needsReviewCount > 0
                                         ? QString("%1 项原文更新待复核").arg(needsReviewCount)
                                         : QStringLiteral("全部待办均在计划时间内")));
        pendingCard_->setProperty("tone", overdue > 0 ? "warning" : "neutral");
        BrandTheme::polish(*pendingCard_);

        noticeValue_->setText(QString("%1 条").arg(notices.size()));
        noticeHint_->setText(keyNoticeCount > 0
                                 ? QString("含重修/补考/缴费重点通知 %1 条").arg(keyNoticeCount)
                                 : QStringLiteral("本机缓存随时离线可读"));
        noticeCard_->setProperty("tone", keyNoticeCount > 0 ? "accent" : "neutral");
        BrandTheme::polish(*noticeCard_);

        findChild<QPushButton *>("overviewFilterAll")
            ->setText(QString("全部 %1").arg(tasks.size()));
        findChild<QPushButton *>("overviewFilterToday")->setText(QString("今天 %1").arg(dueToday));
        findChild<QPushButton *>("overviewFilterOverdue")
            ->setText(QString("已过计划 %1").arg(overdue));

        taskList_->clear();
        for (const auto &entry : entries) {
            const auto &view = *entry.view;
            const bool todayItem = entry.day == local.date();
            QStringList tags;
            if (todayItem)
                tags.push_back(QStringLiteral("【今天】"));
            if (entry.late)
                tags.push_back(QStringLiteral("【已过计划】"));
            if (view.needsReview())
                tags.push_back(QStringLiteral("【需复核】"));
            const QString prefix =
                tags.isEmpty() ? QString() : (tags.join(QString()) + QStringLiteral(" "));
            auto *item = new QListWidgetItem(
                prefix + QString::fromStdString(view.task.title) + "\n" +
                    taskTimeText(view.task.time) +
                    (view.needsReview() ? " · 原文有变化，请复核" : ""),
                taskList_);
            item->setData(Qt::UserRole, QString::fromStdString(view.task.id));
            item->setData(Qt::UserRole + 1, todayItem);
            item->setData(Qt::UserRole + 2, entry.late);
        }
        filterTasks();

        noticeList_->clear();
        for (std::size_t i = 0; i < std::min<std::size_t>(notices.size(), 8); ++i) {
            const auto &notice = notices[i];
            const QString titleText = QString::fromStdString(notice.title);
            const QString badge = noticeHighlightBadge(titleText);
            const QString head = badge.isEmpty() ? titleText : (badge + " " + titleText);
            auto *item = new QListWidgetItem(
                head + "\n" +
                    QString::fromStdString(notice.publishedDate.empty() ? "日期待核实"
                                                                        : notice.publishedDate) +
                    " · " + QString::fromStdString(notice.sourceName),
                noticeList_);
            item->setData(Qt::UserRole, QString::fromStdString(notice.id));
        }
        if (notices.empty()) {
            auto *item = new QListWidgetItem("尚无本地通知。先选择学校，再在通知页或顶部点击更新官网。",
                                             noticeList_);
            item->setFlags(Qt::NoItemFlags);
        }

        int ready = 0, pending = 0, failed = 0, updating = 0, paused = 0;
        for (const auto &source : sources_.list()) {
            const auto status = source.effectiveStatus();
            ready += sources_.isRunnable(source.description.id);
            pending += status == "not_ready" || status == "login_required";
            failed +=
                status == "failure" || status == "partial_success" || status == "interrupted";
            updating += status == "updating";
            paused += status == "paused";
        }
        health_->setText(
            QString("来源状态：%1 个可更新 · %2 个正在更新 · %3 个待接入或需登录 · %4 个已暂停 · "
                    "%5 个存在更新问题。")
                .arg(ready)
                .arg(updating)
                .arg(pending)
                .arg(paused)
                .arg(failed));
    } catch (const std::exception &error) {
        taskList_->clear();
        noticeList_->clear();
        summary_->clear();
        health_->clear();
        error_->show();
        error_->setText("概览读取失败：" + QString::fromUtf8(error.what()));
    }
}
} // namespace campus
