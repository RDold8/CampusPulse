#include "adapters/OnboardingReport.h"
#include "adapters/PublicUniversityNetwork.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>

namespace campus {
OnboardingReport OnboardingReport::read(const QString &filename, const QString &expectedSchool,
                                        const QUrl &homepage, int algorithmVersion) {
    OnboardingReport r;
    const auto reject = [&](State state, const QString &reason) {
        r.state = state; r.reason = reason; return r;
    };
    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 2 * 1024 * 1024)
        return reject(State::Invalid, "report_unreadable_or_too_large");
    QJsonParseError error;
    const auto doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return reject(State::Invalid, "report_invalid_json");
    r.evidence = doc.object();
    const auto &o = r.evidence;
    const auto integer = [](const QJsonValue &v, int minimum, int maximum) {
        return v.isDouble() && v.toDouble() >= minimum && v.toDouble() <= maximum &&
               v.toDouble() == v.toInt(-1);
    };
    const auto safeUrl = [](const QString &raw, const QString &root) {
        static const QRegularExpression authority("^https://([^/?#]+)");
        const auto match = authority.match(raw);
        return match.hasMatch() && !match.captured(1).contains('@') &&
               !match.captured(1).contains(':') &&
               !raw.contains(QRegularExpression("[\\s\\\\]")) &&
               PublicUniversityNetwork::withinUniversity(QUrl(raw, QUrl::StrictMode), root);
    };
    r.schoolId = o.value("school_id").toString();
    if (r.schoolId != expectedSchool || expectedSchool.isEmpty())
        return reject(State::IdentityMismatch, "report_school_mismatch");
    r.fetchedPages = o.value("fetched_pages").toInt();
    r.readySources = o.value("ready_sources").toInt();
    r.listRows = o.value("list_rows").toInt();
    r.failures = o.value("failures").toArray();
    r.budgetExhausted = o.value("budget_exhausted").toBool();
    r.frontierTruncated = o.value("pending_frontier_truncated").toBool();
    r.discoveryComplete = o.value("discovery_complete").toBool();
    for (const auto &failure : r.failures)
        if (failure.toObject().value("login_required").toBool() ||
            failure.toObject().value("error").toString().contains("登录")) ++r.loginRestrictions;
    for (const auto &value : o.value("pending_frontier").toArray()) {
        Entry entry;
        entry.evidence = value.toObject();
        entry.url = QUrl(entry.evidence.value("url").toString());
        entry.listEntryUrl = QUrl(entry.evidence.value("list_entry_url").toString());
        entry.kind = entry.evidence.value("kind").toString();
        entry.label = entry.evidence.value("label").toString();
        entry.reason = entry.evidence.value("reason").toString();
        entry.depth = entry.evidence.value("depth").toInt(-1);
        entry.candidate = entry.evidence.value("candidate").toBool();
        if (entry.kind == "detail_validation") ++r.pendingDetails;
        else ++r.pendingNavigation;
        r.entries.push_back(entry);
    }
    if (!o.contains("report_version"))
        return reject(State::Legacy, r.pendingDetails ? "legacy_report_requires_list_rediscovery" :
                                                       "legacy_report_has_no_resume_identity");
    r.reportVersion = o.value("report_version").toInt(-1);
    r.onboardingVersion = o.value("onboarding_version").toInt(-1);
    if (!integer(o.value("report_version"), 1, 1000000) ||
        !integer(o.value("onboarding_version"), 1, 1000000) ||
        r.reportVersion != ReportVersion || r.onboardingVersion != algorithmVersion)
        return reject(State::UnsupportedVersion, "report_version_mismatch");
    auto root = homepage.host().toLower();
    if (root.startsWith("www.")) root.remove(0, 4);
    r.officialRoot = o.value("official_root").toString();
    if (r.officialRoot != root || !PublicUniversityNetwork::withinUniversity(homepage, root))
        return reject(State::IdentityMismatch, "report_official_root_mismatch");
    r.finishedAt = QDateTime::fromString(o.value("finished_at").toString(), Qt::ISODate);
    r.requestLimit = o.value("request_limit").toInt(-1);
    if (!r.finishedAt.isValid() || !integer(o.value("request_limit"), 1, 48) ||
        !integer(o.value("fetched_pages"), 0, r.requestLimit) ||
        !integer(o.value("ready_sources"), 0, 1000000) ||
        !integer(o.value("list_rows"), 0, 100000000) ||
        !o.value("pending_frontier").isArray() || r.entries.size() > 304 ||
        !o.value("failures").isArray() || !o.value("pending_frontier_truncated").isBool() ||
        !o.value("budget_exhausted").isBool() || !o.value("discovery_complete").isBool())
        return reject(State::Invalid, "report_invalid_metadata");
    for (const auto &entry : r.entries) {
        const auto &e = entry.evidence;
        const auto depth = e.value("depth");
        if (!e.value("url").isString() || !e.value("candidate").isBool() ||
            !depth.isDouble() || depth.toDouble() != entry.depth || entry.depth < 0 ||
            (entry.kind != "navigation" && entry.kind != "detail_validation") ||
            !safeUrl(e.value("url").toString(), root))
            return reject(State::Invalid, "report_invalid_or_foreign_frontier");
        if (entry.kind == "detail_validation" &&
            !safeUrl(e.value("list_entry_url").toString(), root))
            return reject(State::Invalid, "detail_requires_list_rediscovery");
    }
    r.state = State::Ready;
    return r;
}
} // namespace campus
