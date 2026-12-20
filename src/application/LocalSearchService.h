#pragma once

#include "application/NoticeService.h"
#include "application/ResourceService.h"
#include "domain/LocalSearch.h"
#include <string>
#include <vector>

namespace campus {

struct LocalSearchSnapshot {
    std::string schoolId;
    std::vector<Notice> notices;
    std::vector<SchoolResource> resources;
};

// Pure read-only local cache search service.
// Never performs network access, model calls, or database mutations.
class LocalSearchService {
  public:
    LocalSearchService(const NoticeService &notices, const ResourceService *resources,
                       std::string schoolId);

    const std::string &schoolId() const { return schoolId_; }

    // Captures a school-isolated read-only snapshot from NoticeService and optional ResourceService.
    LocalSearchSnapshot captureSnapshot() const;

    // Captures a fresh snapshot and executes the query.
    LocalSearchResponse search(const LocalSearchQuery &query) const;

    // Executes a query against a pre-captured snapshot (useful for hot queries & benchmarks).
    static LocalSearchResponse searchSnapshot(const LocalSearchSnapshot &snapshot,
                                              const LocalSearchQuery &query);

  private:
    const NoticeService &notices_;
    const ResourceService *resources_ = nullptr;
    std::string schoolId_;
};

} // namespace campus
