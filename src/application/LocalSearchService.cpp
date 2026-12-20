#include "application/LocalSearchService.h"
#include "application/NoticeMatcher.h"
#include "application/SearchText.h"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace campus {
namespace {

bool includesNotices(LocalSearchScope scope) {
    return scope == LocalSearchScope::All || scope == LocalSearchScope::Notices;
}

bool includesResources(LocalSearchScope scope) {
    return scope == LocalSearchScope::All || scope == LocalSearchScope::Resources;
}

bool matchesYearPolicy(int publishedYear, const LocalSearchQuery &query) {
    switch (query.yearPolicy) {
    case YearPolicy::AllYears:
        return true;
    case YearPolicy::CurrentYear:
        return publishedYear > 0 && publishedYear == query.currentYear;
    case YearPolicy::FixedYear:
        return publishedYear > 0 && publishedYear == query.fixedYear;
    case YearPolicy::UnknownDate:
        return publishedYear == 0;
    }
    return false;
}

void validateQuery(const LocalSearchQuery &query, const std::string &expectedSchoolId) {
    if (query.schoolId.empty())
        throw std::invalid_argument("本地搜索必须指定学校范围，不允许跨校混搜");
    if (!expectedSchoolId.empty() && query.schoolId != expectedSchoolId)
        throw std::invalid_argument("本地搜索学校范围与当前服务学校不一致");
    if (query.yearPolicy == YearPolicy::CurrentYear && query.currentYear <= 0)
        throw std::invalid_argument("按当年筛选通知时必须提供有效年份");
    if (query.yearPolicy == YearPolicy::FixedYear && query.fixedYear <= 0)
        throw std::invalid_argument("按指定年份筛选通知时必须提供有效年份");
}

struct RankedHit {
    LocalSearchHit hit;
    std::string foldedTitle;
};

bool compareRankedHits(const RankedHit &lhs, const RankedHit &rhs) {
    if (lhs.hit.titleMatched != rhs.hit.titleMatched)
        return lhs.hit.titleMatched;
    if (lhs.hit.key.kind == LocalSearchKind::Notice && rhs.hit.key.kind == LocalSearchKind::Notice) {
        const bool lhsValid = lhs.hit.dateState == LocalSearchDateState::Valid;
        const bool rhsValid = rhs.hit.dateState == LocalSearchDateState::Valid;
        if (lhsValid != rhsValid)
            return lhsValid;
        if (lhsValid && lhs.hit.publishedDate != rhs.hit.publishedDate)
            return lhs.hit.publishedDate > rhs.hit.publishedDate;
    } else if (lhs.hit.key.kind == LocalSearchKind::Resource &&
               rhs.hit.key.kind == LocalSearchKind::Resource) {
        if (lhs.foldedTitle != rhs.foldedTitle)
            return lhs.foldedTitle < rhs.foldedTitle;
        if (lhs.hit.title != rhs.hit.title)
            return lhs.hit.title < rhs.hit.title;
    }
    if (lhs.hit.key.kind != rhs.hit.key.kind)
        return static_cast<int>(lhs.hit.key.kind) < static_cast<int>(rhs.hit.key.kind);
    return lhs.hit.key.entityId < rhs.hit.key.entityId;
}

std::string buildScopeNote(const LocalSearchSummary &summary, LocalSearchScope scope) {
    std::string note = "仅搜索本机已缓存内容（不联网、不调用 AI）";
    if (scope == LocalSearchScope::Notices)
        note += "；范围：仅通知";
    else if (scope == LocalSearchScope::Resources)
        note += "；范围：仅学校资源";
    else
        note += "；范围：通知与学校资源";
    if (includesNotices(scope)) {
        if (!summary.bodySearchEnabled)
            note += "；已关闭通知正文搜索";
        else if (summary.scannedNotices > summary.noticesWithBody)
            note += "；部分通知无可搜索正文";
        if (summary.noticeYearFiltered && includesResources(scope))
            note += "；年份筛选仅作用于通知，资源不按发布日期筛选";
        else if (summary.noticeYearFiltered)
            note += "；已按通知发布年份筛选";
    }
    return note;
}

} // namespace

LocalSearchService::LocalSearchService(const NoticeService &notices,
                                       const ResourceService *resources, std::string schoolId)
    : notices_(notices), resources_(resources), schoolId_(std::move(schoolId)) {
    if (schoolId_.empty())
        throw std::invalid_argument("本地搜索服务必须绑定有效学校标识");
}

LocalSearchSnapshot LocalSearchService::captureSnapshot() const {
    LocalSearchSnapshot snapshot;
    snapshot.schoolId = schoolId_;
    for (auto &notice : notices_.list()) {
        if (notice.schoolId == schoolId_)
            snapshot.notices.push_back(std::move(notice));
    }
    if (resources_ != nullptr) {
        for (auto &resource : resources_->list()) {
            if (resource.schoolId == schoolId_)
                snapshot.resources.push_back(std::move(resource));
        }
    }
    return snapshot;
}

LocalSearchResponse LocalSearchService::search(const LocalSearchQuery &query) const {
    validateQuery(query, schoolId_);
    return searchSnapshot(captureSnapshot(), query);
}

LocalSearchResponse LocalSearchService::searchSnapshot(const LocalSearchSnapshot &snapshot,
                                                       const LocalSearchQuery &query) {
    validateQuery(query, snapshot.schoolId);

    const auto terms = tokenizeSearchQuery(query.rawQuery);
    LocalSearchResponse response;
    response.summary.schoolId = query.schoolId;
    response.summary.terms = terms;
    response.summary.bodySearchEnabled = query.includeNoticeBody;
    response.summary.noticeYearFiltered =
        includesNotices(query.scope) && query.yearPolicy != YearPolicy::AllYears;

    std::vector<RankedHit> ranked;

    if (includesNotices(query.scope)) {
        for (const auto &notice : snapshot.notices) {
            if (notice.schoolId != query.schoolId)
                continue;
            ++response.summary.scannedNotices;
            const bool hasBody = !notice.body.empty();
            if (hasBody)
                ++response.summary.noticesWithBody;

            const int year = NoticeMatcher::publishedYear(notice.publishedDate);
            if (!matchesYearPolicy(year, query))
                continue;

            const auto foldedTitle = foldAscii(notice.title);
            const auto foldedSource = foldAscii(notice.sourceName);
            const std::string foldedBody =
                (query.includeNoticeBody && hasBody) ? foldAscii(notice.body) : std::string{};

            bool titleHit = false;
            bool sourceHit = false;
            bool bodyHit = false;
            bool allMatched = true;

            for (const auto &term : terms) {
                const bool inTitle = foldedTitle.find(term) != std::string::npos;
                const bool inSource = foldedSource.find(term) != std::string::npos;
                const bool inBody =
                    !foldedBody.empty() && foldedBody.find(term) != std::string::npos;
                if (!inTitle && !inSource && !inBody) {
                    allMatched = false;
                    break;
                }
                titleHit = titleHit || inTitle;
                sourceHit = sourceHit || inSource;
                bodyHit = bodyHit || inBody;
            }
            if (!allMatched)
                continue;

            ++response.summary.matchedNotices;
            LocalSearchHit hit;
            hit.key = {notice.schoolId, LocalSearchKind::Notice, notice.id};
            hit.title = notice.title;
            hit.sourceOrProvider = notice.sourceName;
            hit.url = notice.url;
            hit.category = notice.category;
            hit.titleMatched = titleHit;
            hit.bodySearchable = hasBody;
            if (!hasBody)
                hit.bodyStatusNote = "无可搜索正文";
            if (year > 0) {
                hit.dateState = LocalSearchDateState::Valid;
                hit.publishedDate = notice.publishedDate;
            } else {
                hit.dateState = LocalSearchDateState::Unknown;
            }
            if (titleHit)
                hit.matchedFields.push_back(LocalSearchField::Title);
            if (sourceHit)
                hit.matchedFields.push_back(LocalSearchField::Source);
            if (bodyHit)
                hit.matchedFields.push_back(LocalSearchField::Body);

            if (bodyHit)
                hit.snippet = makeUtf8Snippet(notice.body, terms);
            else if (titleHit)
                hit.snippet = makeUtf8Snippet(notice.title, terms);
            else if (sourceHit)
                hit.snippet = makeUtf8Snippet(notice.sourceName, terms);
            else if (hasBody)
                hit.snippet = makeUtf8Snippet(notice.body, {});
            else
                hit.snippet = makeUtf8Snippet(notice.title, {});

            ranked.push_back(RankedHit{std::move(hit), foldedTitle});
        }
    }

    if (includesResources(query.scope)) {
        for (const auto &resource : snapshot.resources) {
            if (resource.schoolId != query.schoolId)
                continue;
            ++response.summary.scannedResources;

            const auto foldedTitle = foldAscii(resource.title);
            const auto foldedDesc = foldAscii(resource.description);
            const auto foldedProvider = foldAscii(resource.provider);
            const auto foldedAccess = foldAscii(resource.accessNote);
            std::vector<std::string> foldedTags;
            foldedTags.reserve(resource.tags.size());
            for (const auto &tag : resource.tags)
                foldedTags.push_back(foldAscii(tag));

            bool titleHit = false;
            bool descHit = false;
            bool providerHit = false;
            bool accessHit = false;
            bool tagHit = false;
            bool allMatched = true;

            for (const auto &term : terms) {
                const bool inTitle = foldedTitle.find(term) != std::string::npos;
                const bool inDesc = foldedDesc.find(term) != std::string::npos;
                const bool inProvider = foldedProvider.find(term) != std::string::npos;
                const bool inAccess = foldedAccess.find(term) != std::string::npos;
                const bool inTag = std::any_of(
                    foldedTags.begin(), foldedTags.end(),
                    [&](const auto &tag) { return tag.find(term) != std::string::npos; });
                if (!inTitle && !inDesc && !inProvider && !inAccess && !inTag) {
                    allMatched = false;
                    break;
                }
                titleHit = titleHit || inTitle;
                descHit = descHit || inDesc;
                providerHit = providerHit || inProvider;
                accessHit = accessHit || inAccess;
                tagHit = tagHit || inTag;
            }
            if (!allMatched)
                continue;

            ++response.summary.matchedResources;
            LocalSearchHit hit;
            hit.key = {resource.schoolId, LocalSearchKind::Resource, resource.id};
            hit.title = resource.title;
            hit.sourceOrProvider = resource.provider;
            hit.url = resource.url;
            hit.category = resource.category;
            hit.status = resource.status;
            hit.favorite = resource.favorite;
            hit.titleMatched = titleHit;
            hit.dateState = LocalSearchDateState::NotApplicable;
            // Resources have no publication date; never substitute lastCheckedAt.

            if (titleHit)
                hit.matchedFields.push_back(LocalSearchField::Title);
            if (descHit)
                hit.matchedFields.push_back(LocalSearchField::Description);
            if (providerHit)
                hit.matchedFields.push_back(LocalSearchField::Provider);
            if (accessHit)
                hit.matchedFields.push_back(LocalSearchField::AccessNote);
            if (tagHit)
                hit.matchedFields.push_back(LocalSearchField::Tag);

            if (descHit) {
                hit.snippet = makeUtf8Snippet(resource.description, terms);
            } else if (accessHit) {
                hit.snippet = makeUtf8Snippet(resource.accessNote, terms);
            } else if (tagHit) {
                std::string joinedTags;
                for (std::size_t i = 0; i < resource.tags.size(); ++i) {
                    if (i > 0)
                        joinedTags += " · ";
                    joinedTags += resource.tags[i];
                }
                hit.snippet = makeUtf8Snippet(joinedTags, terms);
            } else if (providerHit) {
                hit.snippet = makeUtf8Snippet(resource.provider, terms);
            } else if (!resource.description.empty()) {
                hit.snippet = makeUtf8Snippet(resource.description, {});
            } else if (!resource.accessNote.empty()) {
                hit.snippet = makeUtf8Snippet(resource.accessNote, {});
            } else {
                hit.snippet = makeUtf8Snippet(resource.title, {});
            }

            ranked.push_back(RankedHit{std::move(hit), foldedTitle});
        }
    }

    std::stable_sort(ranked.begin(), ranked.end(), compareRankedHits);

    response.totalHits = ranked.size();
    const std::size_t start = std::min(query.offset, ranked.size());
    const std::size_t count = std::min(query.limit, ranked.size() - start);
    response.hits.reserve(count);
    for (std::size_t i = 0; i < count; ++i)
        response.hits.push_back(std::move(ranked[start + i].hit));
    response.hasMore = (start + count) < response.totalHits;
    response.summary.scopeNote = buildScopeNote(response.summary, query.scope);
    return response;
}

} // namespace campus
