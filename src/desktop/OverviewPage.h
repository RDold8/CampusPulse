#pragma once
#include <QWidget>

class QLabel;
class QListWidget;
class QSplitter;
class QBoxLayout;
namespace campus {
struct SchoolPackage;
class NoticeService;
class SourceService;
class TaskService;
class OverviewPage final : public QWidget {
    Q_OBJECT
  public:
    OverviewPage(const SchoolPackage &school, NoticeService &notices, SourceService &sources,
                 TaskService &tasks, QWidget *parent = nullptr);
    void reload();
    void setResourcesAvailable(bool available);
  signals:
    void noticesRequested();
    void sourcesRequested();
    void tasksRequested();
    void resourcesRequested();
    void newReminderRequested();
    void noticeRequested(QString id);
    void taskRequested(QString id);
  protected:
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
  private:
    void updateLayout();
    void filterTasks();
    int filter_ = 0;
    QSplitter *splitter_ = nullptr;
    QBoxLayout *actions_ = nullptr;
    QBoxLayout *metricsLayout_ = nullptr;
    NoticeService &notices_;
    SourceService &sources_;
    TaskService &tasks_;
    QString timeZone_, schoolName_;
    bool draftSchool_ = false;
    QLabel *date_ = nullptr, *summary_ = nullptr, *health_ = nullptr, *error_ = nullptr;
    QWidget *todayCard_ = nullptr, *pendingCard_ = nullptr, *noticeCard_ = nullptr;
    QLabel *todayValue_ = nullptr, *todayHint_ = nullptr;
    QLabel *pendingValue_ = nullptr, *pendingHint_ = nullptr;
    QLabel *noticeValue_ = nullptr, *noticeHint_ = nullptr;
    QListWidget *taskList_ = nullptr, *noticeList_ = nullptr;
};
} // namespace campus
