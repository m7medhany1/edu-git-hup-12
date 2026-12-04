#include <algorithm>
#include <cassert>
#include <iostream>

#include "quality_pages.h"

using namespace eq;

int main() {
    // item flags
    ItemStat s;
    s.n = 12; s.hasDiff = true; s.diff = 0.25; s.hasDisc = true; s.disc = 0.5;
    auto f = itemFlags(s);
    assert(f.size() == 1 && f[0] == "too_hard");
    s.diff = 0.95; f = itemFlags(s);
    assert(f.size() == 1 && f[0] == "too_easy");
    s.diff = 0.6; s.disc = -0.1; f = itemFlags(s);
    assert(f.size() == 1 && f[0] == "negative_discrimination");
    s.disc = 0.1; f = itemFlags(s);
    assert(f.size() == 1 && f[0] == "low_discrimination");
    s.disc = 0.4; assert(itemFlags(s).empty());
    s.n = 3; s.diff = 0.0; f = itemFlags(s);
    assert(f.size() == 1 && f[0] == "small_sample");     // tiny samples are never judged
    s.n = 10; s.hasDisc = false; s.diff = 0.5; assert(itemFlags(s).empty());

    // alerts
    Kpi k;
    assert(kpiAlerts(k).empty());
    k.pending = 2; k.nGrades = 20; k.disputed = 3; k.hasGap = true; k.gapN = 6; k.gapBias = 0.15; k.gapAbs = 0.25;
    k.hasReviewH = true; k.reviewHours = 100; k.hasPass = true; k.passRate = 0.3; k.nGraded = 8;
    auto a = kpiAlerts(k);
    for (const char *want : {"backlog", "high_dispute", "ai_bias", "ai_gap", "slow_review", "low_pass"}) assert(std::find(a.begin(), a.end(), want) != a.end());
    k.disputed = 2; k.gapN = 4; k.nGraded = 3;     // below the sample limits: no alerts
    a = kpiAlerts(k);
    assert(std::find(a.begin(), a.end(), "high_dispute") == a.end() && std::find(a.begin(), a.end(), "ai_bias") == a.end() && std::find(a.begin(), a.end(), "low_pass") == a.end());

    assert(fmtPct(0.6042) == "60.4%" && fmtPct(0.6667) == "66.7%" && fmtPct(1) == "100.0%");

    // rule-based insights
    auto ins = ruleInsights("en", {{1, {"too_easy"}}, {2, {"too_hard", "low_discrimination"}}, {3, {}}});
    assert(ins.size() == 3 && ins[0].find("Question 1") == 0);
    assert(ruleInsights("ar", {{1, {}}}).size() == 1);
    assert(ruleInsights("ar", {{4, {"negative_discrimination"}}})[0].find("السؤال 4") == 0);

    // pages
    PageCtx c;
    c.loggedIn = true; c.csrf = "tok"; c.role = "admin";
    Kpi kk; kk.nSub = 12; kk.nGraded = 12; kk.hasAvg = true; kk.avgPct = 0.6042; kk.hasPass = true; kk.passRate = 0.6667; kk.pending = 1;
    QualityRow qr; qr.assessmentId = 7; qr.title = "<b>Mid</b>"; qr.code = "CS<1>"; qr.course = "Course"; qr.nSub = 12; qr.nGraded = 12; qr.hasAvg = true; qr.avg = 0.6042; qr.hasPass = true; qr.pass = 0.6667;
    for (const char *lang : {"ar", "en"}) {
        c.lang = lang;
        auto p = qualityPage(c, kk, {qr}, "");
        assert(p.find("60.4%") != std::string::npos && p.find("66.7%") != std::string::npos);
        assert(p.find("<b>Mid</b>") == std::string::npos && p.find("CS<1>") == std::string::npos);
        assert(p.find("/quality/assessment?id=7") != std::string::npos && p.find("data-alert=\"backlog\"") != std::string::npos);
        assert(qualityPage(c, Kpi{}, {}, "").find(tr4(lang, "no_data")) != std::string::npos);

        ItemRow it; it.qid = 1; it.number = 1; it.body = "Q <i>x</i>"; it.type = "mcq"; it.n = 12; it.hasDiff = true; it.diff = 0.25; it.hasDisc = true; it.disc = 0.41; it.flags = {"too_hard"};
        SnapRow sn; sn.at = "2026-12-02 10:00:00"; sn.hasAvg = true; sn.avg = 0.6042; sn.hasPass = true; sn.pass = 0.6667; sn.nGraded = 12;
        InsightRow ir; ir.content = "Fix <script>"; ir.day = "2026-12-02";
        auto d = assessmentQualityPage(c, qr, {it}, {sn}, {ir}, "saved");
        assert(d.find("data-flag=\"too_hard\"") != std::string::npos && d.find("25.0%") != std::string::npos && d.find("0.41") != std::string::npos);
        assert(d.find("<i>x</i>") == std::string::npos && d.find("<script>") == std::string::npos);
        assert(d.find("/quality/snapshot") != std::string::npos && d.find("/quality/insights") != std::string::npos);
        assert(d.find("66.7%") != std::string::npos && d.find("2026-12-02 10:00:00") != std::string::npos);
        auto empty = assessmentQualityPage(c, qr, {}, {}, {}, "");
        assert(empty.find(tr4(lang, "snapshot_empty")) != std::string::npos && empty.find(tr4(lang, "insights_empty")) != std::string::npos);
    }
    std::cout << "QUALITY OK\n";
}
