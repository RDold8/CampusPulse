#pragma once
#include <QString>
#include <QWidget>

class QLineEdit;
class QPushButton;
class QResizeEvent;

namespace campus {

struct SchoolPackage;

// Top global command bar (v0.3 redesign).
// Left: active university identity pill (community-verified vs. local draft) -> UniversityPage.
// Center: unified local search box + Ctrl+K shortcut -> LocalSearchDialog.
// Right: quick "更新官网" sync button + primary "新建提醒" CTA (uses brandRole="primary",
//        never objectName("primary") which is reserved for NoticePage's refresh button).
class GlobalTopBar final : public QWidget {
    Q_OBJECT
  public:
    explicit GlobalTopBar(const SchoolPackage &school, QWidget *parent = nullptr);
    GlobalTopBar(const QString &schoolName, bool automaticallyIdentified = false,
                 QWidget *parent = nullptr);

    void setSchool(const SchoolPackage &school);
    void setSchool(const QString &schoolName, bool automaticallyIdentified);
    void setRefreshing(bool refreshing);
    void focusSearch();

  signals:
    void universityRequested();
    void searchRequested(QString initialQuery);
    void newReminderRequested();
    void refreshRequested();

  protected:
    void resizeEvent(QResizeEvent *event) override;

  private:
    void buildUi();
    void updateResponsiveLabels();
    void triggerSearch();

    QString schoolName_;
    bool automaticallyIdentified_ = false;
    bool refreshing_ = false;
    QPushButton *schoolPill_ = nullptr;
    QLineEdit *searchInput_ = nullptr;
    QPushButton *searchButton_ = nullptr;
    QPushButton *refreshButton_ = nullptr;
    QPushButton *newReminderButton_ = nullptr;
};

} // namespace campus
