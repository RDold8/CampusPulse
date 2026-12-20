#pragma once
#include <QDateTime>
#include <QJsonObject>
#include <QJsonArray>
#include <QString>
#include <QUrl>
#include <vector>

namespace campus {
// Reading a report never activates a source. Only the collector's list/body
// checks may do that. Legacy reports remain inspectable, but are not executable.
struct OnboardingReport {
    static constexpr int ReportVersion = 1;
    enum class State { Ready, Legacy, Invalid, IdentityMismatch, UnsupportedVersion };
    struct Entry {
        QUrl url, listEntryUrl;
        QString label, kind, reason;
        int depth = 0;
        bool candidate = false;
        QJsonObject evidence;
    };
    State state = State::Invalid;
    QString reason, schoolId, officialRoot;
    int reportVersion = 0, onboardingVersion = 0, requestLimit = 0;
    QDateTime finishedAt;
    int fetchedPages = 0, readySources = 0, listRows = 0;
    int pendingNavigation = 0, pendingDetails = 0, loginRestrictions = 0;
    bool budgetExhausted = false, frontierTruncated = false, discoveryComplete = false;
    QJsonArray failures;
    std::vector<Entry> entries;
    QJsonObject evidence;
    bool canResume() const { return state == State::Ready; }
    static OnboardingReport read(const QString &filename, const QString &schoolId,
                                 const QUrl &officialHomepage, int algorithmVersion);
};
} // namespace campus
