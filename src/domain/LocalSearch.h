#pragma once

#include "domain/NoticeQuery.h"
#include <cstddef>
#include <string>
#include <vector>

namespace campus {

enum class LocalSearchKind { Notice, Resource };

enum class LocalSearchScope { All, Notices, Resources };

enum class LocalSearchDateState { Valid, Unknown, NotApplicable };

enum class LocalSearchField {
    Title,
    Source,
    Body,
    Description,
    Provider,
    AccessNote,
    Tag
};

// Stable cross-type entity identity: (schoolId, kind, entityId).
struct LocalSearchKey {
    std::string schoolId;
    LocalSearchKind kind = LocalSearchKind::Notice;
    std::string entityId;
    bool operator==(const LocalSearchKey &) const = default;
};

struct LocalSearchQuery {
    std::string schoolId; // Required; empty schoolId is rejected to prevent cross-school mixing.
    std::string rawQuery;
    LocalSearchScope scope = LocalSearchScope::All;
    bool includeNoticeBody = true;
    // Year filter applies to notices only; resources have no publication date.
    YearPolicy yearPolicy = YearPolicy::AllYears;
    int fixedYear = 0;
    int currentYear = 0;
    std::size_t offset = 0;
    std::size_t limit = 50;
};

struct LocalSearchHit {
    LocalSearchKey key;
    std::string title;
    std::string sourceOrProvider;
    std::string url;
    std::vector<LocalSearchField> matchedFields;
    std::string snippet; // UTF-8 boundary-safe plain text excerpt.
    LocalSearchDateState dateState = LocalSearchDateState::Unknown;
    std::string publishedDate; // Valid YYYY-MM-DD only when dateState == Valid; empty otherwise.
    bool bodySearchable = false;
    std::string bodyStatusNote; // "无可搜索正文" when a notice has no cached searchable body.
    std::string category;
    std::string status; // Resource status (e.g. verified/login_required); empty for notices.
    bool favorite = false;
    bool titleMatched = false;
    bool operator==(const LocalSearchHit &) const = default;
};

struct LocalSearchSummary {
    std::string schoolId;
    std::vector<std::string> terms;
    std::size_t scannedNotices = 0;
    std::size_t noticesWithBody = 0;
    std::size_t scannedResources = 0;
    std::size_t matchedNotices = 0;
    std::size_t matchedResources = 0;
    bool noticeYearFiltered = false;
    bool bodySearchEnabled = true;
    std::string scopeNote;
};

struct LocalSearchResponse {
    std::vector<LocalSearchHit> hits;
    std::size_t totalHits = 0;
    bool hasMore = false;
    LocalSearchSummary summary;
};

} // namespace campus
