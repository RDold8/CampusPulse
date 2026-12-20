#include "desktop/UniversityPage.h"
#include "adapters/UniversityRegistry.h"
#include "adapters/UnknownUniversityDiscovery.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QTimeZone>
#include <QVBoxLayout>
#include <stdexcept>

namespace campus {
namespace {
QString reportStateLabel(OnboardingReport::State state) {
    switch (state) {
    case OnboardingReport::State::Ready:
        return "可继续发现";
    case OnboardingReport::State::Legacy:
        return "旧格式摘要";
    case OnboardingReport::State::Invalid:
        return "报告无效";
    case OnboardingReport::State::IdentityMismatch:
        return "学校身份不匹配";
    case OnboardingReport::State::UnsupportedVersion:
        return "版本不支持";
    }
    return "未知状态";
}

QString reportToneKey(const OnboardingReport &report) {
    switch (report.state) {
    case OnboardingReport::State::Ready:
        if (report.failures.size() > 0 || report.budgetExhausted || report.frontierTruncated)
            return "warning";
        return report.discoveryComplete ? "success" : "neutral";
    case OnboardingReport::State::Legacy:
        return "warning";
    case OnboardingReport::State::Invalid:
    case OnboardingReport::State::IdentityMismatch:
    case OnboardingReport::State::UnsupportedVersion:
        return "error";
    }
    return "neutral";
}

void repolish(QWidget *widget) {
    if (!widget)
        return;
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}
} // namespace

UniversityPage::UniversityPage(const UniversityRegistry &registry, const QString &currentSchoolId,
                               QWidget *parent)
    : QWidget(parent), registry_(registry) {
    setObjectName("universityPage");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 16);
    layout->setSpacing(14);

    auto *heading = new QLabel("添加 / 切换大学");
    heading->setObjectName("heading");
    layout->addWidget(heading);

    auto *subtitle = new QLabel("输入大学官网首页，接入公开通知与学校资源");
    subtitle->setObjectName("subtitle");
    layout->addWidget(subtitle);

    auto *scope = new QLabel(
        "输入学校官网首页地址或域名。已有社区配置优先加载；陌生大学可从公开的 .edu.cn "
        "官网识别学校、发现栏目并生成本地草案。自动识别结果待社区核验，公开栏目覆盖会逐步完善。");
    scope->setObjectName("scope");
    scope->setWordWrap(true);
    scope->setTextFormat(Qt::PlainText);
    layout->addWidget(scope);

    // Search / onboarding input card
    auto *inputCard = new QWidget;
    inputCard->setObjectName("universityInputCard");
    inputCard->setProperty("brandRole", "card");
    auto *inputCardLayout = new QVBoxLayout(inputCard);
    inputCardLayout->setContentsMargins(16, 14, 16, 14);
    inputCardLayout->setSpacing(10);

    auto *controls = new QHBoxLayout;
    controls->setSpacing(8);
    auto *label = new QLabel("大学官网");
    controls->addWidget(label);
    url_ = new QLineEdit;
    url_->setObjectName("universityUrlInput");
    url_->setPlaceholderText("例如 https://www.neepu.edu.cn/ 或 www.neepu.edu.cn");
    url_->setClearButtonEnabled(true);
    url_->setMaxLength(2048);
    label->setBuddy(url_);
    controls->addWidget(url_, 1);
    load_ = new QPushButton("接入 / 切换大学");
    load_->setObjectName("loadUniversityButton");
    controls->addWidget(load_);
    inputCardLayout->addLayout(controls);

    feedback_ = new QLabel("选择已有大学，或输入新大学的官网首页开始发现。");
    feedback_->setObjectName("universityFeedback");
    feedback_->setTextFormat(Qt::PlainText);
    feedback_->setWordWrap(true);
    feedback_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    feedback_->setAccessibleName("学校接入状态");
    feedback_->setAccessibleDescription(feedback_->text());
    inputCardLayout->addWidget(feedback_);

    progress_ = new QProgressBar;
    progress_->setObjectName("universityProgress");
    progress_->setAccessibleName("学校接入进度");
    progress_->setRange(0, 100);
    progress_->setValue(0);
    progress_->setTextVisible(false);
    progress_->setFixedHeight(6);
    progress_->hide();
    inputCardLayout->addWidget(progress_);
    layout->addWidget(inputCard);

    // Persistent onboarding report & bounded resume card (Package A)
    onboardingCard_ = new QWidget;
    onboardingCard_->setObjectName("universityOnboardingCard");
    onboardingCard_->setProperty("brandRole", "card");
    auto *onboardingLayout = new QVBoxLayout(onboardingCard_);
    onboardingLayout->setContentsMargins(16, 14, 16, 14);
    onboardingLayout->setSpacing(8);

    auto *onboardingHeader = new QHBoxLayout;
    onboardingHeader->setSpacing(10);
    auto *onboardingTitle = new QLabel("最近接入摘要（通知来源发现）");
    onboardingTitle->setProperty("brandRole", "accessHeading");
    onboardingHeader->addWidget(onboardingTitle);

    onboardingBadge_ = new QLabel("尚无记录");
    onboardingBadge_->setObjectName("universityOnboardingBadge");
    onboardingBadge_->setProperty("brandRole", "badge");
    onboardingBadge_->setTextFormat(Qt::PlainText);
    onboardingHeader->addWidget(onboardingBadge_);
    onboardingHeader->addStretch();

    resumeButton_ = new QPushButton("继续发现");
    resumeButton_->setObjectName("resumeDiscoveryButton");
    resumeButton_->setProperty("brandRole", "primary");
    resumeButton_->setToolTip("按有界预算继续扫描剩余待导航与待正文校验入口；不自动循环。");
    resumeButton_->setEnabled(false);
    onboardingHeader->addWidget(resumeButton_);
    onboardingLayout->addLayout(onboardingHeader);

    onboardingSummary_ = new QLabel("尚未读取到本机的自动接入报告。资源发现状态请在“学校资源”页单独查看。");
    onboardingSummary_->setObjectName("universityOnboardingSummary");
    onboardingSummary_->setTextFormat(Qt::PlainText);
    onboardingSummary_->setWordWrap(true);
    onboardingLayout->addWidget(onboardingSummary_);

    onboardingDetails_ = new QLabel;
    onboardingDetails_->setObjectName("universityOnboardingDetails");
    onboardingDetails_->setProperty("brandRole", "muted");
    onboardingDetails_->setTextFormat(Qt::PlainText);
    onboardingDetails_->setWordWrap(true);
    onboardingDetails_->hide();
    onboardingLayout->addWidget(onboardingDetails_);
    layout->addWidget(onboardingCard_);

    auto *directoryLabel = new QLabel("社区配置与本地识别的大学");
    directoryLabel->setProperty("brandRole", "accessHeading");
    layout->addWidget(directoryLabel);

    directory_ = new QListWidget;
    directory_->setObjectName("universityDirectory");
    for (const auto &university : registry_.list()) {
        const QString homepage = university.homepage.toString();
        auto *item = new QListWidgetItem(
            university.name + (university.id == currentSchoolId ? "（当前）" : "") +
                (university.automaticallyIdentified ? " · 自动识别，待核验" : " · 社区配置") +
                "\n" + homepage,
            directory_);
        item->setData(Qt::UserRole, homepage);
        item->setToolTip(university.id);
        if (university.id == currentSchoolId) {
            url_->setText(homepage);
            directory_->setCurrentItem(item);
        }
    }
    layout->addWidget(directory_, 1);

    auto *note = new QLabel(
        "选择目录中的条目会填入官网地址；点击“接入 / 切换大学”继续。"
        "当前学校的通知缓存和本机来源偏好会保留。");
    note->setProperty("brandRole", "muted");
    note->setWordWrap(true);
    note->setTextFormat(Qt::PlainText);
    layout->addWidget(note);

    connect(directory_, &QListWidget::itemClicked, this,
            [this](QListWidgetItem *item) { url_->setText(item->data(Qt::UserRole).toString()); });
    connect(load_, &QPushButton::clicked, this, &UniversityPage::loadUniversity);
    connect(url_, &QLineEdit::returnPressed, this, &UniversityPage::loadUniversity);
    connect(resumeButton_, &QPushButton::clicked, this, [this] {
        if (!busy_ && canResume_)
            emit resumeDiscoveryRequested();
    });
}

void UniversityPage::setBusy(bool busy) {
    onboardingBusy_ = busy;
    applyBusy();
}

void UniversityPage::setRefreshing(bool refreshing) {
    refreshing_ = refreshing;
    applyBusy();
}

void UniversityPage::applyBusy() {
    const bool busy = onboardingBusy_ || refreshing_;
    const bool changed = busy_ != busy;
    busy_ = busy;
    url_->setEnabled(!busy);
    load_->setEnabled(!busy);
    directory_->setEnabled(!busy);
    if (resumeButton_)
        resumeButton_->setEnabled(!busy && canResume_);
    load_->setText(busy ? "正在处理……" : "接入 / 切换大学");
    if (busy) {
        progress_->setRange(0, 0);
        progress_->show();
        if (changed) {
            feedback_->setText("正在检查学校公开信息，请稍候……");
            feedback_->setAccessibleDescription(feedback_->text());
            progress_->setAccessibleDescription(feedback_->text());
        }
    } else {
        // Leave indeterminate mode as well as hiding the widget so the native
        // style's animation cannot continue after a run finishes or fails.
        progress_->setRange(0, 100);
        progress_->setValue(0);
        progress_->hide();
        progress_->setAccessibleDescription({});
        if (changed) {
            // Preserve the last explicit status/report message instead of wiping it.
            const QString restored = hasCustomFeedback_
                                         ? lastFeedback_
                                         : QString("可输入大学官网首页，或从当前社区目录选择大学。");
            feedback_->setText(restored);
            feedback_->setAccessibleDescription(restored);
        }
    }
}

void UniversityPage::setFeedback(const QString &message) {
    hasCustomFeedback_ = true;
    lastFeedback_ = message;
    feedback_->setText(message);
    feedback_->setAccessibleDescription(message);
    if (busy_)
        progress_->setAccessibleDescription(message);
}

void UniversityPage::setOnboardingReport(const OnboardingReport &report) {
    canResume_ = report.canResume() && !report.entries.empty();
    if (resumeButton_)
        resumeButton_->setEnabled(!busy_ && canResume_);

    onboardingBadge_->setText(report.canResume() && !canResume_ ? QString("无待扫描入口")
                                                               : reportStateLabel(report.state));
    onboardingBadge_->setProperty("statusTone", reportToneKey(report));
    repolish(onboardingBadge_);

    const QString finishedText = report.finishedAt.isValid()
                                     ? report.finishedAt.toLocalTime().toString("yyyy-MM-dd HH:mm")
                                     : QString("时间未知");
    QString summary =
        QString("报告版本 v%1 · 最近运行：%2 · 请求 %3 次 · 验证通过来源 %4 个 · 列表行数 %5")
            .arg(report.reportVersion)
            .arg(finishedText)
            .arg(report.fetchedPages)
            .arg(report.readySources)
            .arg(report.listRows);
    summary += QString("\n待导航入口：%1 · 待正文校验：%2 · 需登录限制：%3 · 失败记录：%4")
                   .arg(report.pendingNavigation)
                   .arg(report.pendingDetails)
                   .arg(report.loginRestrictions)
                   .arg(report.failures.size());
    onboardingSummary_->setText(summary);

    QStringList notes;
    if (report.budgetExhausted && canResume_)
        notes << QString("已达单轮请求上限（%1 次），可点击“继续发现”执行下一批有界扫描。")
                     .arg(report.requestLimit);
    if (report.frontierTruncated)
        notes << "待扫描队列曾发生截断，未检查的分支不会自动计为已覆盖。";
    if (report.discoveryComplete && report.pendingNavigation == 0 && report.pendingDetails == 0) {
        if (report.failures.size() > 0 || report.loginRestrictions > 0)
            notes << "本轮没有剩余待扫描入口，但存在访问失败或登录限制，不代表全校已覆盖。";
        else
            notes << "本轮没有剩余待扫描入口；受官网结构与公开权限限制，仍不保证全校已覆盖。";
    }
    if (!report.reason.isEmpty())
        notes << "说明：" + report.reason;
    if (!report.canResume())
        notes << "当前报告不可安全自动续跑（损坏、旧格式、版本不兼容或学校身份不匹配）；已有学校与缓存已保留。";
    notes << "注：以上仅统计通知来源接入，资源扫描请查看“学校资源”页。";

    onboardingDetails_->setText(notes.join("\n"));
    onboardingDetails_->show();
}

void UniversityPage::clearOnboardingReport() {
    canResume_ = false;
    if (resumeButton_)
        resumeButton_->setEnabled(false);
    onboardingBadge_->setText("尚无记录");
    onboardingBadge_->setProperty("statusTone", "neutral");
    repolish(onboardingBadge_);
    onboardingSummary_->setText(
        "尚未读取到本机的自动接入报告。资源发现状态请在“学校资源”页单独查看。");
    onboardingDetails_->clear();
    onboardingDetails_->hide();
}

void UniversityPage::loadUniversity() {
    if (!load_->isEnabled())
        return;
    try {
        const auto university = registry_.resolve(url_->text());
        setFeedback("已匹配：" + university.name + "。正在加载该校配置……");
        emit universitySelected(university.configFile);
    } catch (const std::exception &error) {
        try {
            const auto home = UnknownUniversityDiscovery::normalizedHomepage(url_->text());
            setFeedback("正在检查新大学的公开官网与学校身份……");
            emit homepageDiscoveryRequested(home.toString());
        } catch (const std::exception &unknownError) {
            setFeedback(QString::fromUtf8(error.what()) + "\n" +
                        QString::fromUtf8(unknownError.what()));
        }
    }
}
} // namespace campus
