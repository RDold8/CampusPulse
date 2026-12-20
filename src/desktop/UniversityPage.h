#pragma once
#include "adapters/OnboardingReport.h"
#include <QWidget>

class QLineEdit;
class QPushButton;
class QLabel;
class QListWidget;
class QProgressBar;

namespace campus {
class UniversityRegistry;

class UniversityPage final : public QWidget {
    Q_OBJECT
  public:
    UniversityPage(const UniversityRegistry &registry, const QString &currentSchoolId,
                   QWidget *parent = nullptr);
    void setBusy(bool busy);
    void setRefreshing(bool refreshing);
    void setFeedback(const QString &message);
    void setOnboardingReport(const OnboardingReport &report);
    void clearOnboardingReport();

  signals:
    void universitySelected(QString configFile);
    void homepageDiscoveryRequested(QString homepage);
    void resumeDiscoveryRequested();

  private:
    const UniversityRegistry &registry_;
    QLineEdit *url_;
    QPushButton *load_;
    QLabel *feedback_;
    QListWidget *directory_;
    QProgressBar *progress_;
    QWidget *onboardingCard_ = nullptr;
    QLabel *onboardingBadge_ = nullptr;
    QLabel *onboardingSummary_ = nullptr;
    QLabel *onboardingDetails_ = nullptr;
    QPushButton *resumeButton_ = nullptr;
    bool busy_ = false;
    bool onboardingBusy_ = false;
    bool refreshing_ = false;
    bool canResume_ = false;
    bool hasCustomFeedback_ = false;
    QString lastFeedback_;
    void applyBusy();
    void loadUniversity();
};
} // namespace campus
