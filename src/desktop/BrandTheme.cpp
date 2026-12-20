#include "desktop/BrandTheme.h"
#include <QApplication>
#include <QCalendarWidget>
#include <QColor>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QLabel>
#include <QLayout>
#include <QPalette>
#include <QResource>
#include <QStyle>
#include <QStyleHints>
#include <QTextCharFormat>
#include <QWidget>
#include <algorithm>
#include <utility>

// The resource lives in a static library. This reference keeps its object linked in both
// the desktop executable and the Qt widget tests.
static void initializeCampusPulseResources() {
    static const bool initialized = [] {
        Q_INIT_RESOURCE(campuspulse);
        return true;
    }();
    Q_UNUSED(initialized);
}

namespace campus {
namespace {
struct Colors {
    QString canvas;
    QString surface;
    QString surfaceRaised;
    QString subtle;
    QString foreground;
    QString muted;
    QString border;
    QString borderSubtle;
    QString accent;
    QString accentHover;
    QString onAccent;
    QString selection;
    QString selectedText;
    QString informational;
    QString success;
    QString successBg;
    QString warning;
    QString warningBg;
    QString error;
    QString errorBg;
    QString disabled;
};

bool darkAppearance() {
    const auto scheme = QGuiApplication::styleHints()->colorScheme();
    if (scheme != Qt::ColorScheme::Unknown)
        return scheme == Qt::ColorScheme::Dark;
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}

// All foreground/background pairs maintain >= 4.5:1 WCAG AA contrast in both light and dark themes.
Colors colors() {
    if (darkAppearance()) {
        return {
            "#13161a", // canvas
            "#1c2026", // surface
            "#171b20", // surfaceRaised
            "#262c34", // subtle
            "#e6edf3", // foreground
            "#9ca6b2", // muted
            "#373e47", // border
            "#2a3038", // borderSubtle
            "#79b8ff", // accent
            "#a5d0ff", // accentHover
            "#0d1117", // onAccent
            "#1f3d66", // selection
            "#f0f6fc", // selectedText
            "#1d2633", // informational
            "#56d364", // success
            "#163320", // successBg
            "#f2cc60", // warning
            "#362a12", // warningBg
            "#ffa198", // error
            "#3c191a", // errorBg
            "#8b949e"  // disabled
        };
    }
    return {
        "#f4f5f7", // canvas
        "#ffffff", // surface
        "#f8f9fb", // surfaceRaised
        "#edf0f4", // subtle
        "#1a1d23", // foreground
        "#57606a", // muted
        "#d0d7de", // border
        "#e3e7ed", // borderSubtle
        "#1d5bbf", // accent
        "#164799", // accentHover
        "#ffffff", // onAccent
        "#dceaff", // selection
        "#0f3a7d", // selectedText
        "#eef3fa", // informational
        "#1a7f37", // success
        "#dafbe1", // successBg
        "#8a5300", // warning
        "#fff5cc", // warningBg
        "#b42318", // error
        "#fee4e2", // errorBg
        "#6e7781"  // disabled
    };
}

void setName(QWidget &window, const char *objectName, const QString &name) {
    if (auto *control = window.findChild<QWidget *>(QString::fromLatin1(objectName));
        control && control->accessibleName().isEmpty())
        control->setAccessibleName(name);
}

void applyApplicationColors(QApplication &application) {
    const auto c = colors();
    auto palette = application.palette();
    palette.setColor(QPalette::Window, QColor(c.canvas));
    palette.setColor(QPalette::WindowText, QColor(c.foreground));
    palette.setColor(QPalette::Base, QColor(c.surface));
    palette.setColor(QPalette::AlternateBase, QColor(c.subtle));
    palette.setColor(QPalette::Text, QColor(c.foreground));
    palette.setColor(QPalette::PlaceholderText, QColor(c.muted));
    palette.setColor(QPalette::Button, QColor(c.surface));
    palette.setColor(QPalette::ButtonText, QColor(c.foreground));
    palette.setColor(QPalette::Highlight, QColor(c.selection));
    palette.setColor(QPalette::HighlightedText, QColor(c.selectedText));
    palette.setColor(QPalette::Link, QColor(c.accent));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(c.disabled));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(c.disabled));
    application.setPalette(palette);
    application.setStyleSheet(BrandTheme::styleSheet());
}
} // namespace

bool BrandTheme::isDarkMode() { return darkAppearance(); }

void BrandTheme::polish(QWidget &widget) {
    if (auto *style = widget.style()) {
        style->unpolish(&widget);
        style->polish(&widget);
    }
    widget.update();
}

QIcon BrandTheme::applicationIcon() {
    initializeCampusPulseResources();
    QIcon icon;
    for (const int size : {16, 24, 32, 48, 64, 128, 256})
        icon.addFile(QString(":/campuspulse/icons/campuspulse-%1.png").arg(size),
                     QSize(size, size));
    return icon;
}

QIcon BrandTheme::navigationIcon(const QString &page) {
    initializeCampusPulseResources();
    QIcon icon;
    icon.addFile(":/campuspulse/navigation/" + page + "-24.png", QSize(24, 24));
    icon.addFile(":/campuspulse/navigation/" + page + "-48.png", QSize(48, 48));
    return icon;
}

QColor BrandTheme::statusColor(StatusTone tone) {
    const auto c = colors();
    switch (tone) {
    case StatusTone::Success:
        return QColor(c.success);
    case StatusTone::Warning:
        return QColor(c.warning);
    case StatusTone::Error:
        return QColor(c.error);
    case StatusTone::Neutral:
        return QColor(c.foreground);
    }
    return QColor(c.foreground);
}

void BrandTheme::installApplication(QApplication &application) {
    application.setWindowIcon(applicationIcon());
    auto font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    if (font.pointSizeF() > 0)
        font.setPointSizeF(std::max(font.pointSizeF(), 10.5));
    application.setFont(font);
    applyApplicationColors(application);
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, &application,
                     [&application] {
                         applyApplicationColors(application);
                         for (auto *window : QApplication::topLevelWidgets())
                             BrandTheme::applyWindow(*window);
                     });
}

QString BrandTheme::styleSheet() {
    const auto c = colors();
    const qreal base =
        QApplication::font().pointSizeF() > 0 ? QApplication::font().pointSizeF() : 10.5;
    QString sheet = QString::fromUtf8(R"QSS(
QMainWindow, QDialog { background: @canvas; }
QWidget { color: @foreground; }

/* Typography hierarchy */
QLabel#heading, QLabel[brandRole="heading"] {
    font-size: @headingpt; font-weight: 700; color: @foreground; padding-bottom: 2px;
}
QLabel#subtitle, QLabel[brandRole="subtitle"] { font-size: @subtitlept; color: @muted; }
QLabel#detailTitle { font-size: @detailpt; font-weight: 600; color: @foreground; }
QLabel[brandRole="accessHeading"], QLabel[brandRole="sectionHeading"] {
    font-size: @sectionpt; font-weight: 600; color: @foreground;
}
QLabel[brandRole="sectionCaption"] {
    font-size: @captionpt; font-weight: 600; color: @muted; padding: 6px 8px 2px 8px;
}
QLabel[brandRole="metricValue"] {
    font-size: @metricpt; font-weight: 700; color: @foreground;
}
QLabel[brandRole="metricLabel"] {
    font-size: @captionpt; font-weight: 600; color: @muted;
}
QLabel#campusBrand { font-size: @detailpt; font-weight: 700; color: @foreground; }
QLabel#overviewSummary { color: @muted; padding: 2px 0; }
QLabel#overviewSourceHealth, QLabel[brandRole="muted"] { color: @muted; }
QLabel#overviewError, QLabel#subscriptionError, QLabel#taskError, QLabel[brandRole="error"] {
    color: @error; font-weight: 600;
}
QLabel#noticeCount, QLabel#sourceSummary, QLabel#taskSummary, QLabel#subscriptionSummary,
QLabel#resourceSummary {
    font-weight: 600; color: @muted;
}

/* Surfaces, cards, and banners */
QWidget#overviewHero, QWidget[brandRole="heroCard"] {
    background: @surface; border: 1px solid @border; border-radius: 10px;
}
QWidget#overviewPanel, QWidget#overviewHealthCard, QWidget#taskCard, QFrame#taskCard,
QWidget[brandRole="card"], QFrame[brandRole="card"], QWidget[brandRole="panel"], QFrame[brandRole="panel"] {
    background: @surface; border: 1px solid @border; border-radius: 8px;
}
QFrame#taskCard[taskSelected="true"], QWidget#taskCard[taskSelected="true"] {
    background: @informational; border: 2px solid @accent; border-radius: 8px;
}
QWidget[brandRole="subtleCard"], QFrame[brandRole="subtleCard"], QWidget[brandRole="toolbarCard"] {
    background: @surfaceRaised; border: 1px solid @borderSubtle; border-radius: 8px;
}
QWidget[brandRole="metricCard"] {
    background: @surface; border: 1px solid @border; border-radius: 8px;
}
QWidget[brandRole="metricCard"][tone="accent"] {
    background: @informational; border: 1px solid @accent;
}
QWidget[brandRole="metricCard"][tone="warning"] {
    background: @warningBg; border: 1px solid @warning;
}
QWidget[brandRole="metricCard"][tone="danger"] {
    background: @errorBg; border: 1px solid @error;
}
QWidget[brandRole="metricCard"][tone="success"] {
    background: @successBg; border: 1px solid @success;
}
QWidget#sourceLoginPanel, QWidget#noticeEmptyState, QWidget#localSearchEmptyState,
QWidget[brandRole="emptyState"], QWidget[brandRole="infoBanner"] {
    background: @informational; border: 1px solid @border; border-radius: 8px;
}
QLabel#noticeEmptyMessage { color: @foreground; }
QLabel#scope {
    background: @informational; border: 1px solid @borderSubtle;
    padding: 10px 14px; border-radius: 8px; color: @foreground;
}

/* Semantic badges */
QLabel[brandRole="badge"], QLabel[brandRole="badgeNeutral"],
QLabel[brandRole="badge"][statusTone="neutral"] {
    background: @subtle; color: @foreground; border: 1px solid @border;
    border-radius: 9px; padding: 2px 8px; font-size: @captionpt; font-weight: 600;
}
QLabel[brandRole="badgeAccent"] {
    background: @selection; color: @selectedText; border: 1px solid @accent;
    border-radius: 9px; padding: 2px 8px; font-size: @captionpt; font-weight: 600;
}
QLabel[brandRole="badgeSuccess"], QLabel[brandRole="badge"][statusTone="success"] {
    background: @successBg; color: @success; border: 1px solid @success;
    border-radius: 9px; padding: 2px 8px; font-size: @captionpt; font-weight: 600;
}
QLabel[brandRole="badgeWarning"], QLabel[brandRole="badge"][statusTone="warning"] {
    background: @warningBg; color: @warning; border: 1px solid @warning;
    border-radius: 9px; padding: 2px 8px; font-size: @captionpt; font-weight: 600;
}
QLabel[brandRole="badgeError"], QLabel[brandRole="badgeDanger"],
QLabel[brandRole="badge"][statusTone="error"] {
    background: @errorBg; color: @error; border: 1px solid @error;
    border-radius: 9px; padding: 2px 8px; font-size: @captionpt; font-weight: 600;
}

/* Progress bars */
QProgressBar {
    background: @subtle; border: 1px solid @borderSubtle; border-radius: 4px; text-align: center;
}
QProgressBar::chunk { background: @accent; border-radius: 3px; }
QProgressBar#noticeUpdateProgress { background: @subtle; border: 0; border-radius: 3px; }
QProgressBar#noticeUpdateProgress::chunk { background: @accent; border-radius: 3px; }

/* Form inputs (padding preserved for compact dialog height contracts) */
QLineEdit, QComboBox, QAbstractSpinBox {
    background: @surface; border: 1px solid @border; border-radius: 6px; padding: 7px 9px;
    selection-background-color: @selection; selection-color: @selectedText;
}
QLineEdit:hover, QComboBox:hover, QAbstractSpinBox:hover { border-color: @muted; }
QLineEdit:focus, QComboBox:focus, QAbstractSpinBox:focus {
    border: 2px solid @accent; padding: 6px 8px;
}
QLineEdit:disabled, QComboBox:disabled, QAbstractSpinBox:disabled {
    background: @subtle; color: @disabled;
}
QComboBox QAbstractItemView {
    background: @surface; border: 1px solid @border; border-radius: 6px;
    selection-background-color: @selection; selection-color: @selectedText; padding: 4px;
}

/* Buttons */
QPushButton {
    background: @surface; color: @accent; border: 1px solid @border; border-radius: 6px;
    padding: 7px 12px;
}
QPushButton:hover { background: @subtle; border-color: @accent; }
QPushButton:pressed { background: @selection; color: @selectedText; }
QPushButton:focus { border: 2px solid @accent; padding: 6px 11px; }
QPushButton[brandRole="subtle"] {
    background: @subtle; color: @foreground; border: 1px solid @borderSubtle;
}
QPushButton[brandRole="subtle"]:hover { background: @selection; color: @selectedText; border-color: @accent; }

QPushButton#primary, QPushButton[brandRole="primary"],
QPushButton#loadUniversityButton, QPushButton#saveTaskButton,
QPushButton#saveSubscriptionDialogButton, QPushButton#newSubscriptionButton,
QPushButton#exportCalendarButton, QPushButton#newManualReminderButton {
    background: @accent; color: @onAccent; border-color: @accent; font-weight: 600;
}
QPushButton#primary:hover, QPushButton[brandRole="primary"]:hover,
QPushButton#loadUniversityButton:hover, QPushButton#saveTaskButton:hover,
QPushButton#saveSubscriptionDialogButton:hover, QPushButton#newSubscriptionButton:hover,
QPushButton#exportCalendarButton:hover, QPushButton#newManualReminderButton:hover {
    background: @accentHover; border-color: @accentHover;
}

/* Segmented filter chips & status pills */
QPushButton[brandRole="chip"], QPushButton[brandRole="filterChip"],
QPushButton#overviewFilterAll, QPushButton#overviewFilterToday, QPushButton#overviewFilterOverdue {
    background: @subtle; color: @foreground; border: 1px solid @borderSubtle;
    border-radius: 12px; padding: 4px 11px; font-size: @captionpt; font-weight: 600;
}
QPushButton[brandRole="chip"]:hover, QPushButton[brandRole="filterChip"]:hover,
QPushButton#overviewFilterAll:hover, QPushButton#overviewFilterToday:hover,
QPushButton#overviewFilterOverdue:hover {
    border-color: @accent;
}
QPushButton[brandRole="chip"]:checked, QPushButton[brandRole="filterChip"]:checked,
QPushButton#overviewFilterAll:checked, QPushButton#overviewFilterToday:checked,
QPushButton#overviewFilterOverdue:checked {
    background: @selection; color: @selectedText; border: 1px solid @accent;
}

QPushButton#globalSchoolPill, QPushButton[brandRole="pill"] {
    background: @informational; color: @selectedText; border: 1px solid @border;
    border-radius: 13px; padding: 5px 12px; font-weight: 600;
}
QPushButton#globalSchoolPill[draftSchool="true"], QPushButton[brandRole="pill"][draftSchool="true"] {
    background: @warningBg; color: @warning; border-color: @warning;
}
QPushButton#globalSchoolPill:hover, QPushButton[brandRole="pill"]:hover {
    border-color: @accent;
}

/* Shell: Sidebar & Top Command Bar */
QWidget#primaryNavigation { background: @surfaceRaised; border-bottom: 1px solid @border; }
QWidget#primaryNavigation[brandRole="sidebar"] {
    background: @surfaceRaised; border-right: 1px solid @border; border-bottom: 0;
}
QFrame#navigationDivider { background: @borderSubtle; border: 0; max-height: 1px; }
QPushButton[brandRole="navigation"] {
    background: transparent; color: @foreground; border: 1px solid transparent;
    border-radius: 6px; padding: 8px 10px; text-align: left; font-weight: 500;
}
QPushButton[brandRole="navigation"][collapsed="true"] {
    text-align: center; padding: 8px 4px;
}
QPushButton[brandRole="navigation"]:hover { background: @subtle; border-color: @borderSubtle; }
QPushButton[brandRole="navigation"]:checked {
    background: @selection; color: @selectedText; border-color: @accent; font-weight: 600;
}
QPushButton[brandRole="navigation"]:focus { border: 2px solid @accent; padding: 7px 9px; }

QWidget#globalTopBar, QWidget[brandRole="topbar"] {
    background: @surface; border-bottom: 1px solid @border;
}
QLineEdit#globalSearchInput {
    background: @subtle; border: 1px solid @border; border-radius: 14px; padding: 6px 13px;
}
QLineEdit#globalSearchInput:hover { border-color: @muted; }
QLineEdit#globalSearchInput:focus {
    background: @surface; border: 2px solid @accent; padding: 5px 12px;
}

QToolButton#secondaryNavigationButton {
    background: @surface; color: @foreground; border: 1px solid @border;
    border-radius: 6px; padding: 7px 12px;
}
QToolButton#secondaryNavigationButton:hover { background: @subtle; border-color: @accent; }
QToolButton#secondaryNavigationButton:focus { border: 2px solid @accent; padding: 6px 11px; }
QToolButton[brandRole="ghostIcon"], QToolButton#navigationCollapseButton {
    background: transparent; color: @muted; border: 1px solid transparent;
    border-radius: 5px; padding: 4px 7px; font-weight: 700;
}
QToolButton[brandRole="ghostIcon"]:hover, QToolButton#navigationCollapseButton:hover {
    background: @subtle; color: @foreground; border-color: @borderSubtle;
}
QToolButton[brandRole="ghostIcon"]:focus, QToolButton#navigationCollapseButton:focus {
    border: 2px solid @accent;
}

QMenu { background: @surface; color: @foreground; border: 1px solid @border; border-radius: 6px; padding: 4px 0; }
QMenu::item { padding: 8px 24px; }
QMenu::item:selected { background: @selection; color: @selectedText; }

/* Disabled states */
QPushButton:disabled {
    background: @subtle; color: @disabled; border: 1px solid @borderSubtle; font-weight: 400;
}
QPushButton#primary:disabled, QPushButton[brandRole="primary"]:disabled,
QPushButton#loadUniversityButton:disabled, QPushButton#saveTaskButton:disabled,
QPushButton#saveSubscriptionDialogButton:disabled, QPushButton#newSubscriptionButton:disabled,
QPushButton#exportCalendarButton:disabled, QPushButton#newManualReminderButton:disabled {
    background: @subtle; color: @disabled; border-color: @border;
}
QPushButton[brandRole="navigation"]:disabled {
    background: transparent; color: @disabled; border-color: transparent;
}

/* Data views, cards list, and readers */
QTableView, QListView, QTextBrowser, QTextEdit {
    background: @surface; alternate-background-color: @surfaceRaised; border: 1px solid @border;
    border-radius: 8px; selection-background-color: @selection; selection-color: @selectedText;
}
QTextBrowser, QTextEdit { padding: 10px; }
QTableView { gridline-color: @borderSubtle; }
QTableView::item { padding: 6px 8px; }
QTableView::item:selected, QListView::item:selected { background: @selection; color: @selectedText; }
QTableView:focus, QListView:focus, QTextBrowser:focus, QTextEdit:focus { border: 2px solid @accent; }
QListView::item { padding: 9px 11px; border-bottom: 1px solid @borderSubtle; }
QListView::item:hover { background: @subtle; }
QListView::item:selected:hover { background: @selection; }
QListWidget#overviewTasks, QListWidget#overviewNotices {
    border: 1px solid @borderSubtle; border-radius: 6px; background: @surfaceRaised; padding: 3px;
}
QListWidget#overviewTasks::item, QListWidget#overviewNotices::item {
    background: @surface; border: 1px solid @borderSubtle; border-radius: 6px;
    padding: 9px 11px; margin: 3px 2px;
}
QListWidget#overviewTasks::item:hover, QListWidget#overviewNotices::item:hover {
    background: @subtle; border-color: @accent;
}
QListWidget#overviewTasks::item:selected, QListWidget#overviewNotices::item:selected {
    background: @selection; color: @selectedText; border-color: @accent;
}
QHeaderView::section {
    background: @subtle; color: @foreground; padding: 8px 8px; border: 0;
    border-bottom: 1px solid @border; font-weight: 600;
}

/* Tabs, Splitters, Scroll, Calendar & Tooltips */
QTabWidget::pane { border: 0; background: @canvas; }
QTabBar::tab {
    background: @subtle; color: @muted; border: 1px solid transparent;
    border-top-left-radius: 6px; border-top-right-radius: 6px;
    padding: 9px 15px; margin: 3px 2px 0 2px;
}
QTabBar::tab:selected { background: @surface; color: @accent; border-bottom: 2px solid @accent; font-weight: 600; }
QTabBar::tab:hover:!selected { background: @informational; color: @foreground; }
QTabBar::tab:focus { border: 1px solid @accent; }
QCheckBox { spacing: 7px; padding: 4px 0; }
QCheckBox:disabled { color: @disabled; }
QSplitter::handle { background: @canvas; width: 10px; height: 10px; }
QSplitter::handle:hover { background: @border; border-radius: 3px; }
QScrollArea { border: 0; background: @canvas; }
QCalendarWidget QWidget { background: @surface; }
QCalendarWidget QAbstractItemView {
    background: @surface; color: @foreground; selection-background-color: @selection;
    selection-color: @selectedText; border: 1px solid @border; border-radius: 6px;
}
QCalendarWidget QToolButton {
    color: @accent; background: @subtle; border: 1px solid transparent;
    border-radius: 5px; padding: 5px 8px; font-weight: 600;
}
QCalendarWidget QToolButton:hover, QCalendarWidget QToolButton:focus { border-color: @accent; }
QToolTip {
    background: @surface; color: @foreground; border: 1px solid @border;
    border-radius: 5px; padding: 6px 8px;
}
)QSS");
    const std::pair<const char *, QString> replacements[] = {
        {"@canvas", c.canvas},
        {"@surfaceRaised", c.surfaceRaised},
        {"@surface", c.surface},
        {"@subtle", c.subtle},
        {"@foreground", c.foreground},
        {"@muted", c.muted},
        {"@borderSubtle", c.borderSubtle},
        {"@border", c.border},
        {"@accentHover", c.accentHover},
        {"@accent", c.accent},
        {"@onAccent", c.onAccent},
        {"@selection", c.selection},
        {"@selectedText", c.selectedText},
        {"@informational", c.informational},
        {"@successBg", c.successBg},
        {"@success", c.success},
        {"@warningBg", c.warningBg},
        {"@warning", c.warning},
        {"@errorBg", c.errorBg},
        {"@error", c.error},
        {"@disabled", c.disabled},
        {"@headingpt", QString::number(base * 1.75, 'f', 1) + "pt"},
        {"@metricpt", QString::number(base * 1.65, 'f', 1) + "pt"},
        {"@detailpt", QString::number(base * 1.22, 'f', 1) + "pt"},
        {"@sectionpt", QString::number(base * 1.12, 'f', 1) + "pt"},
        {"@subtitlept", QString::number(base * 1.02, 'f', 1) + "pt"},
        {"@captionpt", QString::number(std::max(8.5, base * 0.90), 'f', 1) + "pt"}};
    for (const auto &[key, value] : replacements)
        sheet.replace(QString::fromLatin1(key), value);
    return sheet;
}

void BrandTheme::applyWindow(QWidget &window) {
    window.setWindowIcon(applicationIcon());
    const auto c = colors();
    for (auto *calendar : window.findChildren<QCalendarWidget *>())
        for (const auto day : {Qt::Saturday, Qt::Sunday}) {
            auto format = calendar->weekdayTextFormat(day);
            format.setForeground(QColor(c.error));
            calendar->setWeekdayTextFormat(day, format);
        }
    for (const auto *id : {"taskError", "subscriptionError"})
        if (auto *error = window.findChild<QLabel *>(QString::fromLatin1(id)))
            error->setStyleSheet("color:" + c.error + ";");
    if (auto *ai = window.findChild<QWidget *>("aiSourcesPage"); ai && ai->layout())
        if (auto *label = qobject_cast<QLabel *>(ai->layout()->itemAt(0)->widget()))
            label->setProperty("brandRole", "heading");
    setName(window, "keywordSearch", "搜索通知标题与来源");
    setName(window, "yearSelector", "通知发布年份");
    setName(window, "themeSelector", "通知主题");
    setName(window, "noticeSourceSelector", "通知信息来源");
    setName(window, "taskSearch", "搜索我的待办");
    setName(window, "taskStatusFilter", "待办办理状态");
    setName(window, "taskDateFilter", "待办日期范围");
    setName(window, "universityUrlInput", "大学官方网站地址");
    setName(window, "deepseekApiKey", "DeepSeek API Key，仅本次进程有效");
    setName(window, "deepseekModel", "DeepSeek 检索模型");
    setName(window, "noticeTable", "官方通知列表");
    setName(window, "sourceTable", "官网采集来源与更新状态");
    setName(window, "taskTable", "我的办理事项列表");
    setName(window, "calendarWidget", "办理事项日历");
    setName(window, "universityDirectory", "已验证的大学社区目录");
    setName(window, "resourceCategoryFilter", "学校资源类别");
    setName(window, "resourceStageFilter", "学校资源适用学习阶段");
    setName(window, "resourceSearch", "搜索学校资源名称、用途与提供方");
    setName(window, "resourceFavoritesOnly", "仅显示已收藏的学校资源");
    setName(window, "resourceTable", "学校资源列表");
    setName(window, "resourceDetail", "所选资源用途、访问要求与官方发现出处");
    setName(window, "discoverResourcesButton", "在后台发现学校官网中的实用资源");
    setName(window, "cancelResourceDiscoveryButton", "取消当前资源发现并保留已缓存结果");
    setName(window, "openResourceButton", "在系统浏览器打开所选学校资源");
    setName(window, "favoriteResourceButton", "收藏或取消收藏所选学校资源");
    setName(window, "globalSearchInput", "统一搜索本机缓存的通知、正文与学校资源");
    window.setStyleSheet(styleSheet());
}
} // namespace campus
