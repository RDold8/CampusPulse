#include "application/LocalSearchService.h"
#include "application/NoticeMatcher.h"
#include "application/SearchText.h"
#include <QtTest>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

using namespace campus;

namespace {

class MemoryNoticeRepository final : public NoticeRepository {
  public:
    std::vector<Notice> items;
    mutable int writeCalls = 0;

    std::vector<Notice> list() const override { return items; }
    void upsertBatch(const std::vector<Notice> &) override { ++writeCalls; }
    void saveDetail(const Notice &) override { ++writeCalls; }
};

class MemoryResourceRepository final : public ResourceRepository {
  public:
    std::vector<SchoolResource> items;
    mutable int writeCalls = 0;

    std::vector<SchoolResource> list(const std::string &) const override { return items; }
    void upsert(const std::string &, const std::vector<SchoolResource> &) override { ++writeCalls; }
    void setFavorite(const std::string &, const std::string &, bool) override { ++writeCalls; }
};

Notice makeNotice(const std::string &id, const std::string &schoolId, const std::string &title,
                  const std::string &sourceName, const std::string &publishedDate,
                  const std::string &body = {}, const std::string &url = {}) {
    Notice n;
    n.id = id;
    n.schoolId = schoolId;
    n.sourceId = "src-" + id;
    n.sourceName = sourceName;
    n.title = title;
    n.url = url.empty() ? ("https://school.edu.cn/notice/" + id) : url;
    n.publishedDate = publishedDate;
    n.body = body;
    return n;
}

SchoolResource makeResource(const std::string &id, const std::string &schoolId,
                            const std::string &title, const std::string &description,
                            const std::string &provider, const std::string &accessNote = {},
                            std::vector<std::string> tags = {}, const std::string &url = {}) {
    SchoolResource r;
    r.id = id;
    r.schoolId = schoolId;
    r.title = title;
    r.url = url.empty() ? ("https://school.edu.cn/res/" + id) : url;
    r.description = description;
    r.provider = provider;
    r.accessNote = accessNote;
    r.tags = std::move(tags);
    r.lastCheckedAt = "2026-10-18T08:00:00Z";
    r.status = "verified";
    return r;
}

bool isValidUtf8(const std::string &s) {
    std::size_t i = 0;
    while (i < s.size()) {
        const auto c = static_cast<unsigned char>(s[i]);
        if ((c & 0x80u) == 0) {
            ++i;
        } else if ((c & 0xE0u) == 0xC0u) {
            if (i + 1 >= s.size() || (static_cast<unsigned char>(s[i + 1]) & 0xC0u) != 0x80u)
                return false;
            i += 2;
        } else if ((c & 0xF0u) == 0xE0u) {
            if (i + 2 >= s.size() || (static_cast<unsigned char>(s[i + 1]) & 0xC0u) != 0x80u ||
                (static_cast<unsigned char>(s[i + 2]) & 0xC0u) != 0x80u)
                return false;
            i += 3;
        } else if ((c & 0xF8u) == 0xF0u) {
            if (i + 3 >= s.size() || (static_cast<unsigned char>(s[i + 1]) & 0xC0u) != 0x80u ||
                (static_cast<unsigned char>(s[i + 2]) & 0xC0u) != 0x80u ||
                (static_cast<unsigned char>(s[i + 3]) & 0xC0u) != 0x80u)
                return false;
            i += 4;
        } else {
            return false;
        }
    }
    return true;
}

} // namespace

class LocalSearchTests final : public QObject {
    Q_OBJECT

  private slots:
    void crossFieldAndChinesePhrasesAndFullWidthSpace() {
        MemoryNoticeRepository nRepo;
        MemoryResourceRepository rRepo;
        nRepo.items = {
            makeNotice("n1", "neepu", "关于本学期重修报名的通知", "教务处", "2026-10-12",
                       "请在截止前通过财务系统完成网上缴费，逾期不再补办。"),
            makeNotice("n2", "neepu", "关于重修缴费时间调整的通知", "教务处", "2026-10-10",
                       "请及时查看教务处最新安排。"),
        };

        NoticeService notices(nRepo, "neepu");
        ResourceService resources(rRepo, "neepu");
        LocalSearchService service(notices, &resources, "neepu");

        // Space-separated AND matches across title + body.
        LocalSearchQuery q1;
        q1.schoolId = "neepu";
        q1.rawQuery = "重修 缴费";
        const auto r1 = service.search(q1);
        QCOMPARE(r1.totalHits, std::size_t{2});

        // Full-width space U+3000 splits identically to ASCII whitespace.
        LocalSearchQuery q2;
        q2.schoolId = "neepu";
        q2.rawQuery = "重修\xE3\x80\x80缴费";
        const auto r2 = service.search(q2);
        QCOMPARE(r2.totalHits, std::size_t{2});
        QCOMPARE(r2.summary.terms.size(), std::size_t{2});

        // Continuous Chinese phrase "重修缴费" must NOT match separated "重修 ... 缴费".
        LocalSearchQuery q3;
        q3.schoolId = "neepu";
        q3.rawQuery = "重修缴费";
        const auto r3 = service.search(q3);
        QCOMPARE(r3.totalHits, std::size_t{1});
        QCOMPARE(r3.hits.front().key.entityId, std::string("n2"));
        QVERIFY(r3.hits.front().titleMatched);

        // Verify zero mutations (pure read-only).
        QCOMPARE(nRepo.writeCalls, 0);
        QCOMPARE(rRepo.writeCalls, 0);
    }

    void resourceMultiWordAcrossFieldsAndNoPublicationDate() {
        MemoryNoticeRepository nRepo;
        MemoryResourceRepository rRepo;
        rRepo.items = {
            makeResource("r1", "neepu", "图书馆校外访问入口",
                         "通过 WebVPN 或 CARSI 访问中文外文电子期刊数据库。", "图书馆",
                         "校外访问请使用统一身份认证账号登录。", {"校外访问", "期刊", "CARSI"}),
        };

        NoticeService notices(nRepo, "neepu");
        ResourceService resources(rRepo, "neepu");
        LocalSearchService service(notices, &resources, "neepu");

        LocalSearchQuery q;
        q.schoolId = "neepu";
        q.rawQuery = "图书馆 carsi 统一身份认证";
        q.yearPolicy = YearPolicy::FixedYear;
        q.fixedYear = 2025; // Year filter applies ONLY to notices; must NOT drop resources!
        const auto res = service.search(q);
        QCOMPARE(res.totalHits, std::size_t{1});
        const auto &hit = res.hits.front();
        QCOMPARE(hit.key.kind, LocalSearchKind::Resource);
        QCOMPARE(hit.key.entityId, std::string("r1"));
        QCOMPARE(hit.dateState, LocalSearchDateState::NotApplicable);
        QVERIFY(hit.publishedDate.empty());
        QVERIFY(res.summary.scopeNote.find("资源不按发布日期筛选") != std::string::npos);
    }

    void schoolIsolationAndSameIdAcrossSchools() {
        MemoryNoticeRepository nRepo;
        MemoryResourceRepository rRepo;
        nRepo.items = {
            makeNotice("same-id", "neepu", "数学建模竞赛报名通知", "教务处", "2026-09-01", "本校正文"),
            makeNotice("same-id", "buct", "数学建模竞赛报名通知", "教务处", "2026-09-01", "他校正文"),
        };
        rRepo.items = {
            makeResource("same-id", "neepu", "数学建模真题库", "本校资源", "教务处"),
            makeResource("same-id", "buct", "数学建模真题库", "他校资源", "教务处"),
        };

        NoticeService notices(nRepo, "neepu");
        ResourceService resources(rRepo, "neepu");
        LocalSearchService service(notices, &resources, "neepu");

        // Empty schoolId rejected.
        LocalSearchQuery emptySchool;
        emptySchool.rawQuery = "数学建模";
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, service.search(emptySchool));

        // Mismatched schoolId rejected.
        LocalSearchQuery wrongSchool;
        wrongSchool.schoolId = "buct";
        wrongSchool.rawQuery = "数学建模";
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, service.search(wrongSchool));

        // Direct snapshot with mixed rows still enforces row-level isolation.
        LocalSearchSnapshot mixed;
        mixed.schoolId = "neepu";
        mixed.notices = nRepo.items;
        mixed.resources = rRepo.items;
        LocalSearchQuery ok;
        ok.schoolId = "neepu";
        ok.rawQuery = "数学建模";
        const auto res = LocalSearchService::searchSnapshot(mixed, ok);
        QCOMPARE(res.totalHits, std::size_t{2});
        for (const auto &hit : res.hits)
            QCOMPARE(hit.key.schoolId, std::string("neepu"));
    }

    void crossTypeSameUrlDistinguishedByKey() {
        const std::string sharedUrl = "https://school.edu.cn/shared/entry";
        LocalSearchSnapshot snap;
        snap.schoolId = "neepu";
        snap.notices = {
            makeNotice("id-1", "neepu", "数学建模专题入口通知", "团委", "2026-08-15", {}, sharedUrl),
        };
        snap.resources = {
            makeResource("id-1", "neepu", "数学建模专题入口", "官方报名与资料入口", "团委", {}, {},
                         sharedUrl),
        };

        LocalSearchQuery q;
        q.schoolId = "neepu";
        q.rawQuery = "数学建模";
        const auto res = LocalSearchService::searchSnapshot(snap, q);
        QCOMPARE(res.totalHits, std::size_t{2});
        QVERIFY(res.hits[0].key != res.hits[1].key);
        QCOMPARE(res.hits[0].key.kind, LocalSearchKind::Notice);
        QCOMPARE(res.hits[1].key.kind, LocalSearchKind::Resource);
    }

    void emptyBodyAndBodyToggleAndLegacyNoticeMatcherUnchanged() {
        LocalSearchSnapshot snap;
        snap.schoolId = "neepu";
        snap.notices = {
            makeNotice("n-empty", "neepu", "选课通知", "教务处", "2026-10-01", ""),
            makeNotice("n-body", "neepu", "教学安排", "教务处", "2026-10-02",
                       "本次仅正文提到特殊关键词：量子力学补考缴费。"),
        };

        // Empty body notice reports "无可搜索正文".
        LocalSearchQuery qEmpty;
        qEmpty.schoolId = "neepu";
        qEmpty.rawQuery = "选课";
        const auto rEmpty = LocalSearchService::searchSnapshot(snap, qEmpty);
        QCOMPARE(rEmpty.totalHits, std::size_t{1});
        QCOMPARE(rEmpty.hits.front().bodySearchable, false);
        QCOMPARE(rEmpty.hits.front().bodyStatusNote, std::string("无可搜索正文"));

        // Body-only match works when includeNoticeBody = true.
        LocalSearchQuery qBody;
        qBody.schoolId = "neepu";
        qBody.rawQuery = "量子力学补考缴费";
        qBody.includeNoticeBody = true;
        const auto rBody = LocalSearchService::searchSnapshot(snap, qBody);
        QCOMPARE(rBody.totalHits, std::size_t{1});
        QCOMPARE(rBody.hits.front().key.entityId, std::string("n-body"));
        QCOMPARE(rBody.hits.front().titleMatched, false);
        QVERIFY(rBody.hits.front().bodySearchable);
        QVERIFY(rBody.hits.front().bodyStatusNote.empty());

        // Disabling body search excludes body-only hit.
        qBody.includeNoticeBody = false;
        const auto rNoBody = LocalSearchService::searchSnapshot(snap, qBody);
        QCOMPARE(rNoBody.totalHits, std::size_t{0});

        // Legacy NoticeMatcher subscription semantics MUST remain unchanged (title + sourceName only).
        NoticeQuery subQuery;
        subQuery.schoolId = "neepu";
        subQuery.yearPolicy = YearPolicy::AllYears;
        subQuery.keywordAll = {"量子力学补考缴费"};
        QCOMPARE(NoticeMatcher::matches(snap.notices[1], subQuery, 2026), false);
    }

    void dateValidationRejectsInvalidAndNeverGuessesFromTitle() {
        LocalSearchSnapshot snap;
        snap.schoolId = "neepu";
        snap.notices = {
            makeNotice("valid", "neepu", "2026学年通知", "教务处", "2026-02-28", "正文"),
            makeNotice("invalid", "neepu", "2026学年通知", "教务处", "2026-02-30", "正文"),
            makeNotice("empty", "neepu", "2026学年通知", "教务处", "", "正文"),
        };

        LocalSearchQuery qAll;
        qAll.schoolId = "neepu";
        qAll.rawQuery = "2026学年";
        qAll.yearPolicy = YearPolicy::AllYears;
        const auto rAll = LocalSearchService::searchSnapshot(snap, qAll);
        QCOMPARE(rAll.totalHits, std::size_t{3});
        QCOMPARE(rAll.hits[0].key.entityId, std::string("valid"));
        QCOMPARE(rAll.hits[0].dateState, LocalSearchDateState::Valid);
        QCOMPARE(rAll.hits[0].publishedDate, std::string("2026-02-28"));

        for (std::size_t i = 1; i < rAll.hits.size(); ++i) {
            QCOMPARE(rAll.hits[i].dateState, LocalSearchDateState::Unknown);
            QVERIFY(rAll.hits[i].publishedDate.empty());
        }

        // UnknownDate policy captures both invalid and empty dates.
        LocalSearchQuery qUnknown = qAll;
        qUnknown.yearPolicy = YearPolicy::UnknownDate;
        const auto rUnknown = LocalSearchService::searchSnapshot(snap, qUnknown);
        QCOMPARE(rUnknown.totalHits, std::size_t{2});

        // CurrentYear policy matches ONLY valid 2026 date.
        LocalSearchQuery qCur = qAll;
        qCur.yearPolicy = YearPolicy::CurrentYear;
        qCur.currentYear = 2026;
        const auto rCur = LocalSearchService::searchSnapshot(snap, qCur);
        QCOMPARE(rCur.totalHits, std::size_t{1});
        QCOMPARE(rCur.hits.front().key.entityId, std::string("valid"));
    }

    void literalPunctuationAndUtf8BoundarySafeSnippet() {
        std::string longChinese;
        for (int i = 0; i < 60; ++i)
            longChinese += "东北电力大学教务处通知正文内容";
        longChinese += "【关键项】C++20 [a*b] 2026-10 报名缴费要求";
        for (int i = 0; i < 60; ++i)
            longChinese += "后续说明与注意事项详情";

        LocalSearchSnapshot snap;
        snap.schoolId = "neepu";
        snap.notices = {
            makeNotice("punct", "neepu", "程序设计竞赛通知", "教务处", "2026-10-05", longChinese),
        };

        LocalSearchQuery q;
        q.schoolId = "neepu";
        q.rawQuery = "c++20 [a*b] 2026-10";
        const auto res = LocalSearchService::searchSnapshot(snap, q);
        QCOMPARE(res.totalHits, std::size_t{1});
        const auto &snippet = res.hits.front().snippet;
        QVERIFY(!snippet.empty());
        QVERIFY(isValidUtf8(snippet));
        QVERIFY(snippet.find("C++20") != std::string::npos);
        QVERIFY(snippet.find("[a*b]") != std::string::npos);
    }

    void stableSortingAndPagination() {
        LocalSearchSnapshot snap;
        snap.schoolId = "neepu";
        snap.notices = {
            makeNotice("n-body-new", "neepu", "常规通知", "教务处", "2026-10-18", "包含奖学金说明"),
            makeNotice("n-title-old", "neepu", "奖学金评定通知", "学工处", "2026-09-01", "正文"),
            makeNotice("n-title-new", "neepu", "奖学金公示通知", "学工处", "2026-10-15", "正文"),
            makeNotice("n-title-unk", "neepu", "奖学金说明", "学工处", "", "正文"),
        };
        snap.resources = {
            makeResource("r-b", "neepu", "奖学金系统 B", "入口", "学工处"),
            makeResource("r-a", "neepu", "奖学金系统 A", "入口", "学工处"),
        };

        LocalSearchQuery q;
        q.schoolId = "neepu";
        q.rawQuery = "奖学金";
        q.offset = 0;
        q.limit = 10;
        const auto all = LocalSearchService::searchSnapshot(snap, q);
        QCOMPARE(all.totalHits, std::size_t{6});
        QCOMPARE(all.hasMore, false);
        // Title hits first: Notices (valid desc, then unknown), then Resources (title asc), then body-only.
        QCOMPARE(all.hits[0].key.entityId, std::string("n-title-new"));
        QCOMPARE(all.hits[1].key.entityId, std::string("n-title-old"));
        QCOMPARE(all.hits[2].key.entityId, std::string("n-title-unk"));
        QCOMPARE(all.hits[3].key.entityId, std::string("r-a"));
        QCOMPARE(all.hits[4].key.entityId, std::string("r-b"));
        QCOMPARE(all.hits[5].key.entityId, std::string("n-body-new"));

        // Pagination slice.
        q.offset = 2;
        q.limit = 2;
        const auto page = LocalSearchService::searchSnapshot(snap, q);
        QCOMPARE(page.totalHits, std::size_t{6});
        QCOMPARE(page.hits.size(), std::size_t{2});
        QCOMPARE(page.hasMore, true);
        QCOMPARE(page.hits[0].key.entityId, std::string("n-title-unk"));
        QCOMPARE(page.hits[1].key.entityId, std::string("r-a"));
    }

    void seededHotSnapshotPerformanceSanity() {
        const auto runBench = [](std::size_t noticeCount, std::size_t resourceCount, int iters) {
            LocalSearchSnapshot snap;
            snap.schoolId = "neepu";
            snap.notices.reserve(noticeCount);
            snap.resources.reserve(resourceCount);
            for (std::size_t i = 0; i < noticeCount; ++i) {
                const bool hit = (i % 100 == 7);
                snap.notices.push_back(makeNotice(
                    "n-" + std::to_string(i), "neepu",
                    hit ? "关于2026年秋季重修报名通知" : "常规教学运行安排通知 #" + std::to_string(i),
                    "教务处", "2026-10-12",
                    hit ? "请在规定时间内完成网上缴费并核对选课结果。"
                        : "请各学院按照教务处统一安排做好教学保障与考务组织工作。"));
            }
            for (std::size_t i = 0; i < resourceCount; ++i) {
                snap.resources.push_back(makeResource(
                    "r-" + std::to_string(i), "neepu",
                    i == 0 ? "图书馆校外访问" : "校园服务入口 #" + std::to_string(i),
                    "常用学习与办事入口说明", "信息化中心"));
            }

            LocalSearchQuery q;
            q.schoolId = "neepu";
            q.rawQuery = "重修 缴费";
            q.limit = 20;

            std::vector<double> samplesMs;
            samplesMs.reserve(static_cast<std::size_t>(iters));
            for (int iter = 0; iter < iters; ++iter) {
                const auto t0 = std::chrono::steady_clock::now();
                const auto res = LocalSearchService::searchSnapshot(snap, q);
                const auto t1 = std::chrono::steady_clock::now();
                QVERIFY(res.totalHits > 0);
                samplesMs.push_back(
                    std::chrono::duration<double, std::milli>(t1 - t0).count());
            }
            std::sort(samplesMs.begin(), samplesMs.end());
            const double median = samplesMs[samplesMs.size() / 2];
            const double p95 = samplesMs[std::min(samplesMs.size() - 1,
                                                  (samplesMs.size() * 95) / 100)];
            qInfo("LocalSearch hot-snapshot (%zu notices, %zu resources): median=%.2fms p95=%.2fms",
                  noticeCount, resourceCount, median, p95);
        };

        // Always verify 1k in default CTest; set CAMPUS_SEARCH_BENCH=1 for 1k/10k/50k profiling.
        runBench(1000, 200, 5);
        if (qEnvironmentVariableIsSet("CAMPUS_SEARCH_BENCH")) {
            runBench(10000, 1000, 5);
            runBench(50000, 2000, 5);
        }
    }
};

QTEST_GUILESS_MAIN(LocalSearchTests)
#include "LocalSearchTests.moc"
