#pragma once
#include <QString>
#include <QVector>
#include <QWidget>

class QAction;
class QLabel;
class QPushButton;
class QTabWidget;
class QToolButton;

namespace campus {

struct NavigationTargets {
    QWidget *overview = nullptr;
    QWidget *notices = nullptr;
    QWidget *tasks = nullptr;
    QWidget *calendar = nullptr;
    QWidget *resources = nullptr;
    QWidget *subscriptions = nullptr;
    QWidget *sources = nullptr;
    QWidget *universities = nullptr;
    QWidget *ai = nullptr;
};

// Persistent left navigation rail (v0.3 redesign).
// Drives the hidden-tab QTabWidget stack while preserving all legacy objectNames
// (navigate*Button and navigate*Action) expected by DesktopTests and shortcuts.
class NavigationSidebar final : public QWidget {
    Q_OBJECT
  public:
    NavigationSidebar(QTabWidget &pages, const NavigationTargets &targets,
                      QWidget *parent = nullptr);

    bool isCollapsed() const { return collapsed_; }
    void setCollapsed(bool collapsed);
    void adaptToWindowWidth(int windowWidth);
    void setResourcesAvailable(bool available, QWidget *resourceTarget = nullptr);

  signals:
    void collapsedChanged(bool collapsed);

  private:
    struct Item {
        QPushButton *button = nullptr;
        QWidget *target = nullptr;
        QString label;
    };

    QPushButton *addNavButton(const char *objectName, const QString &label,
                              const QString &iconKey, QWidget *target,
                              const QString &disabledTip = {});
    QAction *addCompatAction(const char *objectName, const QString &label, QWidget *target);
    void syncCheckedState();
    void applyCollapseVisuals();

    QTabWidget &pages_;
    QVector<Item> items_;
    QLabel *brandTitle_ = nullptr;
    QLabel *primaryHeader_ = nullptr;
    QLabel *manageHeader_ = nullptr;
    QToolButton *collapseButton_ = nullptr;
    QPushButton *resourcesButton_ = nullptr;
    bool collapsed_ = false;
    bool manualOverride_ = false;
};

} // namespace campus
