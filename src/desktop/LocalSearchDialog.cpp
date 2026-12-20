#include "desktop/LocalSearchDialog.h"
#include "application/LocalSearchService.h"
#include "application/SearchText.h"
#include "domain/LocalSearch.h"
#include "domain/Theme.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDesktopServices>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMetaMethod>
#include <QPushButton>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <exception>

namespace campus {
namespace {
constexpr std::size_t kPageSize = 30;

QString formatDateState(const LocalSearchHit &hit) {
    switch (hit.dateState) {
    case LocalSearchDateState::Valid:
        return QString::fromStdString(hit.publishedDate);
    case LocalSearchDateState::Unknown:
        return "日期未知";
    case LocalSearchDateState::NotApplicable:
        return "无发布日期";
    }
    return "日期未知";
}

QString formatMatchedFields(const LocalSearchHit &hit) {
    QStringList labels;
    for (const auto field : hit.matchedFields)
        labels.push_back(QString::fromStdString(localSearchFieldLabel(field)));
    return labels.join("、");
}

QString buildItemText(const LocalSearchHit &hit) {
    const bool isNotice = hit.key.kind == LocalSearchKind::Notice;
    QString header = isNotice ? "[通知] " : "[资源] ";
    if (hit.favorite)
        header += "★ ";
    header += QString::fromStdString(hit.title);

    QStringList meta;
    if (!hit.sourceOrProvider.empty())
        meta.push_back(QString::fromStdString(hit.sourceOrProvider));
    meta.push_back(formatDateState(hit));
    if (isNotice && !hit.category.empty()) {
        const auto label = themeLabel(hit.category);
        if (label != hit.category)
            meta.push_back(QString::fromUtf8(label.data(), static_cast<qsizetype>(label.size())));
    }
    if (isNotice && !hit.bodySearchable)
        meta.push_back(hit.bodyStatusNote.empty() ? QString("无可搜索正文")
                                                  : QString::fromStdString(hit.bodyStatusNote));
    if (!isNotice && hit.status == "login_required")
        meta.push_back("需登录访问");

    const QString fields = formatMatchedFields(hit);
    if (!fields.isEmpty())
        meta.push_back("命中：" + fields);

    QString text = header + "\n" + meta.join(" · ");
    const QString snippet = QString::fromStdString(hit.snippet).trimmed();
    if (!snippet.isEmpty() && snippet != QString::fromStdString(hit.title))
        text += "\n" + snippet;
    return text;
}
} // namespace

struct LocalSearchDialog::SnapshotCache {
    bool valid = false;
    QString schoolId;
    LocalSearchSnapshot snapshot;
};

LocalSearchDialog::LocalSearchDialog(const QString &schoolId, const QString &schoolName,
                                     LocalSearchService *service, QWidget *parent)
    : QDialog(parent), cache_(std::make_unique<SnapshotCache>()), schoolId_(schoolId),
      schoolName_(schoolName), service_(service) {
    setObjectName("localSearchDialog");
    setWindowTitle("统一本地搜索 · " + (schoolName_.isEmpty() ? schoolId_ : schoolName_));
    resize(820, 620);
    setMinimumSize(560, 440);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 16);
    root->setSpacing(12);

    // Header row: title + school isolation pill
    auto *headerRow = new QHBoxLayout;
    headerRow->setSpacing(10);
    auto *heading = new QLabel("统一本地搜索");
    heading->setProperty("brandRole", "heading");
    headerRow->addWidget(heading);

    schoolBadge_ = new QLabel;
    schoolBadge_->setObjectName("localSearchSchoolBadge");
    schoolBadge_->setProperty("brandRole", "badge");
    schoolBadge_->setTextFormat(Qt::PlainText);
    schoolBadge_->setText(schoolName_.isEmpty() ? schoolId_ : schoolName_);
    headerRow->addWidget(schoolBadge_);
    headerRow->addStretch();

    auto *hint = new QLabel("仅检索本机已缓存内容 · Esc 关闭");
    hint->setProperty("brandRole", "muted");
    hint->setTextFormat(Qt::PlainText);
    headerRow->addWidget(hint);
    root->addLayout(headerRow);

    // Search input
    queryInput_ = new QLineEdit;
    queryInput_->setObjectName("localSearchInput");
    queryInput_->setAccessibleName("统一本地搜索关键词");
    queryInput_->setPlaceholderText("搜索通知标题/来源/正文或学校资源（如：重修 缴费、数学建模、图书馆）");
    queryInput_->setClearButtonEnabled(true);
    queryInput_->installEventFilter(this);
    root->addWidget(queryInput_);

    // Filter toolbar: scope pills + body toggle + year selector (applies to notices only)
    auto *filterRow = new QHBoxLayout;
    filterRow->setSpacing(8);
    scopeGroup_ = new QButtonGroup(this);
    scopeGroup_->setExclusive(true);

    const auto makeScopeButton = [this, filterRow](const char *name, const QString &text,
                                                   int id, bool checked) {
        auto *button = new QPushButton(text);
        button->setObjectName(QString::fromLatin1(name));
        button->setProperty("brandRole", "chip");
        button->setCheckable(true);
        button->setChecked(checked);
        scopeGroup_->addButton(button, id);
        filterRow->addWidget(button);
        return button;
    };
    scopeAll_ = makeScopeButton("localSearchScopeAll", "全部", 0, true);
    scopeNotices_ = makeScopeButton("localSearchScopeNotices", "通知", 1, false);
    scopeResources_ = makeScopeButton("localSearchScopeResources", "学校资源", 2, false);

    filterRow->addSpacing(8);
    includeBody_ = new QCheckBox("含已缓存正文");
    includeBody_->setObjectName("localSearchIncludeBody");
    includeBody_->setChecked(true);
    filterRow->addWidget(includeBody_);

    filterRow->addStretch();
    auto *yearLabel = new QLabel("通知年份");
    yearLabel->setProperty("brandRole", "muted");
    filterRow->addWidget(yearLabel);

    yearFilter_ = new QComboBox;
    yearFilter_->setObjectName("localSearchYearCombo");
    yearFilter_->setAccessibleName("通知年份筛选（资源不按发布日期筛选）");
    yearFilter_->setToolTip("年份筛选仅作用于通知；学校资源无发布日期，始终参与搜索。");
    const int currentYear = QDate::currentDate().year();
    yearFilter_->addItem("全部年份", QStringLiteral("all"));
    yearFilter_->addItem(QString("今年（%1）").arg(currentYear), QStringLiteral("current"));
    for (int y = currentYear - 1; y >= currentYear - 4; --y)
        yearFilter_->addItem(QString::number(y), y);
    yearFilter_->addItem("日期未知", QStringLiteral("unknown"));
    yearLabel->setBuddy(yearFilter_);
    filterRow->addWidget(yearFilter_);
    root->addLayout(filterRow);

    // Summary & cache boundary line
    summaryLabel_ = new QLabel;
    summaryLabel_->setObjectName("localSearchSummary");
    summaryLabel_->setProperty("brandRole", "muted");
    summaryLabel_->setTextFormat(Qt::PlainText);
    summaryLabel_->setWordWrap(true);
    root->addWidget(summaryLabel_);

    // Empty / guidance card
    emptyState_ = new QWidget;
    emptyState_->setObjectName("localSearchEmptyState");
    emptyState_->setProperty("brandRole", "card");
    auto *emptyLayout = new QVBoxLayout(emptyState_);
    emptyLayout->setContentsMargins(18, 22, 18, 22);
    emptyMessage_ = new QLabel;
    emptyMessage_->setObjectName("localSearchEmptyMessage");
    emptyMessage_->setTextFormat(Qt::PlainText);
    emptyMessage_->setWordWrap(true);
    emptyMessage_->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(emptyMessage_);
    root->addWidget(emptyState_);

    // Results list
    resultsList_ = new QListWidget;
    resultsList_->setObjectName("localSearchResults");
    resultsList_->setAccessibleName("统一本地搜索结果");
    resultsList_->setWordWrap(true);
    resultsList_->setTextElideMode(Qt::ElideNone);
    resultsList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    resultsList_->setUniformItemSizes(false);
    resultsList_->setSpacing(4);
    resultsList_->installEventFilter(this);
    root->addWidget(resultsList_, 1);

    // Footer actions
    auto *footerRow = new QHBoxLayout;
    footerRow->setSpacing(8);
    loadMoreButton_ = new QPushButton("加载更多");
    loadMoreButton_->setObjectName("localSearchLoadMoreButton");
    loadMoreButton_->hide();
    footerRow->addWidget(loadMoreButton_);
    footerRow->addStretch();

    openOriginalButton_ = new QPushButton("打开原文");
    openOriginalButton_->setObjectName("localSearchOpenOriginalButton");
    openOriginalButton_->setEnabled(false);
    footerRow->addWidget(openOriginalButton_);

    openButton_ = new QPushButton("查看详情");
    openButton_->setObjectName("localSearchOpenButton");
    openButton_->setProperty("brandRole", "primary");
    openButton_->setEnabled(false);
    footerRow->addWidget(openButton_);

    closeButton_ = new QPushButton("关闭");
    closeButton_->setObjectName("localSearchCloseButton");
    footerRow->addWidget(closeButton_);
    root->addLayout(footerRow);

    debounceTimer_ = new QTimer(this);
    debounceTimer_->setSingleShot(true);
    debounceTimer_->setInterval(120);

    connect(debounceTimer_, &QTimer::timeout, this, [this] { runSearch(0, false); });
    connect(queryInput_, &QLineEdit::textChanged, this, [this] { debounceTimer_->start(); });
    connect(queryInput_, &QLineEdit::returnPressed, this, [this] {
        debounceTimer_->stop();
        if (resultsList_->currentRow() >= 0)
            activateCurrent();
        else
            runSearch(0, false);
    });
    connect(scopeGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        const bool resourcesOnly = id == 2;
        includeBody_->setEnabled(!resourcesOnly);
        yearFilter_->setEnabled(!resourcesOnly);
        runSearch(0, false);
    });
    connect(includeBody_, &QCheckBox::toggled, this, [this] { runSearch(0, false); });
    connect(yearFilter_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this] { runSearch(0, false); });
    connect(resultsList_, &QListWidget::currentRowChanged, this,
            [this](int) { updateSelectionActions(); });
    connect(resultsList_, &QListWidget::itemActivated, this,
            [this](QListWidgetItem *) { activateCurrent(); });
    connect(loadMoreButton_, &QPushButton::clicked, this, &LocalSearchDialog::loadMore);
    connect(openButton_, &QPushButton::clicked, this, &LocalSearchDialog::activateCurrent);
    connect(openOriginalButton_, &QPushButton::clicked, this,
            &LocalSearchDialog::openCurrentOriginal);
    connect(closeButton_, &QPushButton::clicked, this, &QDialog::reject);

    updateEmptyState(false, false, "输入关键词检索本机已缓存的通知和学校资源；支持空格分隔多词（AND）与中文连续词。");
}

LocalSearchDialog::~LocalSearchDialog() = default;

void LocalSearchDialog::setSearchService(LocalSearchService *service) {
    service_ = service;
    invalidateCache();
}

void LocalSearchDialog::setSchool(const QString &schoolId, const QString &schoolName) {
    if (schoolId_ == schoolId && schoolName_ == schoolName)
        return;
    schoolId_ = schoolId;
    schoolName_ = schoolName;
    const QString display = schoolName_.isEmpty() ? schoolId_ : schoolName_;
    setWindowTitle("统一本地搜索 · " + display);
    schoolBadge_->setText(display);
    invalidateCache();
}

void LocalSearchDialog::invalidateCache() {
    ++generation_;
    cache_->valid = false;
    cache_->schoolId.clear();
    cache_->snapshot = {};
}

void LocalSearchDialog::openWithQuery(const QString &initialQuery) {
    if (!initialQuery.isNull())
        queryInput_->setText(initialQuery);
    show();
    raise();
    activateWindow();
    queryInput_->setFocus(Qt::ShortcutFocusReason);
    queryInput_->selectAll();
    runSearch(0, false);
}

void LocalSearchDialog::refreshResults() {
    invalidateCache();
    runSearch(0, false);
}

void LocalSearchDialog::showEvent(QShowEvent *event) {
    QDialog::showEvent(event);
    queryInput_->setFocus(Qt::ShortcutFocusReason);
    if (!cache_->valid && service_)
        runSearch(0, false);
}

bool LocalSearchDialog::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (watched == queryInput_ && key->key() == Qt::Key_Down && resultsList_->count() > 0) {
            resultsList_->setFocus();
            if (resultsList_->currentRow() < 0)
                resultsList_->setCurrentRow(0);
            return true;
        }
        if (watched == resultsList_ && key->key() == Qt::Key_Up &&
            resultsList_->currentRow() <= 0) {
            queryInput_->setFocus();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void LocalSearchDialog::runSearch(int offset, bool append) {
    debounceTimer_->stop();
    const quint64 gen = ++generation_;

    if (!append) {
        items_.clear();
        resultsList_->clear();
        nextOffset_ = 0;
        hasMore_ = false;
        loadMoreButton_->hide();
    }

    if (schoolId_.trimmed().isEmpty()) {
        summaryLabel_->setText("未选定当前学校，已阻止跨校检索。");
        updateEmptyState(false, false, "请先选择或接入一所大学，再执行本地搜索。");
        updateSelectionActions();
        return;
    }

    if (!service_) {
        summaryLabel_->setText("统一本地搜索服务尚未接入。");
        updateEmptyState(false, false, "搜索服务未就绪，请稍后重试。");
        updateSelectionActions();
        return;
    }

    const QString rawQuery = queryInput_->text().trimmed();
    if (rawQuery.isEmpty()) {
        summaryLabel_->setText(
            QString("当前学校：%1 · 本地缓存只读检索，不会联网或调用 AI。")
                .arg(schoolName_.isEmpty() ? schoolId_ : schoolName_));
        updateEmptyState(false, false,
                         "输入关键词开始检索（如：重修 缴费、数学建模、图书馆校外访问）。");
        updateSelectionActions();
        return;
    }

    try {
        if (!cache_->valid || cache_->schoolId != schoolId_) {
            cache_->snapshot = service_->captureSnapshot();
            cache_->schoolId = schoolId_;
            cache_->valid = true;
        }
        if (gen != generation_)
            return;

        LocalSearchQuery query;
        query.schoolId = schoolId_.toStdString();
        query.rawQuery = rawQuery.toStdString();
        const int scopeId = scopeGroup_->checkedId();
        query.scope = scopeId == 1 ? LocalSearchScope::Notices
                    : scopeId == 2 ? LocalSearchScope::Resources
                                   : LocalSearchScope::All;
        query.includeNoticeBody = includeBody_->isChecked();
        query.currentYear = QDate::currentDate().year();
        const QVariant yearData = yearFilter_->currentData();
        if (yearData.typeId() == QMetaType::Int) {
            query.yearPolicy = YearPolicy::FixedYear;
            query.fixedYear = yearData.toInt();
        } else if (yearData.toString() == "current") {
            query.yearPolicy = YearPolicy::CurrentYear;
        } else if (yearData.toString() == "unknown") {
            query.yearPolicy = YearPolicy::UnknownDate;
        } else {
            query.yearPolicy = YearPolicy::AllYears;
        }
        query.offset = static_cast<std::size_t>(offset < 0 ? 0 : offset);
        query.limit = kPageSize;

        const LocalSearchResponse response =
            LocalSearchService::searchSnapshot(cache_->snapshot, query);
        if (gen != generation_)
            return;

        for (const auto &hit : response.hits) {
            ResultItem entry;
            entry.kind = hit.key.kind == LocalSearchKind::Notice ? ResultKind::Notice
                                                                 : ResultKind::Resource;
            entry.schoolId = QString::fromStdString(hit.key.schoolId);
            entry.entityId = QString::fromStdString(hit.key.entityId);
            entry.title = QString::fromStdString(hit.title);
            entry.sourceOrProvider = QString::fromStdString(hit.sourceOrProvider);
            entry.url = QUrl(QString::fromStdString(hit.url));
            entry.dateText = formatDateState(hit);
            entry.matchedFieldsText = formatMatchedFields(hit);
            entry.snippet = QString::fromStdString(hit.snippet);
            entry.bodySearchable = hit.bodySearchable;
            entry.favorite = hit.favorite;
            entry.badgeText = entry.kind == ResultKind::Notice ? "通知" : "资源";
            items_.push_back(entry);

            auto *item = new QListWidgetItem(buildItemText(hit), resultsList_);
            item->setToolTip(entry.url.isValid() ? entry.url.toString() : entry.title);
        }

        nextOffset_ = static_cast<int>(items_.size());
        hasMore_ = response.hasMore;
        loadMoreButton_->setVisible(hasMore_);

        const auto &s = response.summary;
        QString summary =
            QString("找到 %1 条（通知 %2 · 资源 %3） · 已扫描通知 %4（有正文 %5）/ 资源 %6")
                .arg(response.totalHits)
                .arg(s.matchedNotices)
                .arg(s.matchedResources)
                .arg(s.scannedNotices)
                .arg(s.noticesWithBody)
                .arg(s.scannedResources);
        if (s.noticeYearFiltered)
            summary += " · 年份仅筛选通知";
        if (!s.scopeNote.empty())
            summary += " · " + QString::fromStdString(s.scopeNote);
        summaryLabel_->setText(summary);

        if (items_.empty()) {
            updateEmptyState(true, false,
                             "本机缓存中未找到匹配项；可尝试放宽年份、启用正文检索或先更新官网来源。");
        } else {
            updateEmptyState(true, true, {});
            if (!append)
                resultsList_->setCurrentRow(0);
        }
    } catch (const std::exception &error) {
        summaryLabel_->setText("搜索失败：" + QString::fromUtf8(error.what()));
        updateEmptyState(true, false, "无法执行本次本地搜索：" + QString::fromUtf8(error.what()));
    }
    updateSelectionActions();
}

void LocalSearchDialog::loadMore() {
    if (hasMore_)
        runSearch(nextOffset_, true);
}

void LocalSearchDialog::updateSelectionActions() {
    const int row = resultsList_->currentRow();
    const bool valid = row >= 0 && static_cast<std::size_t>(row) < items_.size();
    openButton_->setEnabled(valid);
    const bool canOpenUrl = valid && items_[row].url.isValid() &&
                            (items_[row].url.scheme() == "https" ||
                             items_[row].url.scheme() == "http");
    openOriginalButton_->setEnabled(canOpenUrl);
}

void LocalSearchDialog::activateCurrent() {
    const int row = resultsList_->currentRow();
    if (row < 0 || static_cast<std::size_t>(row) >= items_.size())
        return;
    const auto &entry = items_[row];
    if (entry.kind == ResultKind::Notice)
        emit noticeRequested(entry.entityId);
    else
        emit resourceRequested(entry.entityId);
    accept();
}

void LocalSearchDialog::openCurrentOriginal() {
    const int row = resultsList_->currentRow();
    if (row < 0 || static_cast<std::size_t>(row) >= items_.size())
        return;
    const auto &url = items_[row].url;
    if (!url.isValid() || (url.scheme() != "https" && url.scheme() != "http"))
        return;
    if (isSignalConnected(QMetaMethod::fromSignal(&LocalSearchDialog::openUrlRequested)))
        emit openUrlRequested(url);
    else
        QDesktopServices::openUrl(url);
}

void LocalSearchDialog::updateEmptyState(bool, bool hasResults, const QString &message) {
    emptyState_->setVisible(!hasResults);
    resultsList_->setVisible(hasResults);
    if (!message.isEmpty())
        emptyMessage_->setText(message);
}
} // namespace campus
