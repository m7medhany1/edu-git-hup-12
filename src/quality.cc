// EduQuality - Phase 6: quality dashboard for teachers (own courses) and admins (everything).
// The heavy lifting is done by the SQL views in db/migrations/005_quality_views.sql.
#include <drogon/drogon.h>
#include <json/json.h>

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

#include "ai.h"
#include "ai_logic.h"
#include "pages.h"
#include "quality_logic.h"
#include "quality_pages.h"
#include "routes.h"
#include "routes_util.h"
#include "security.h"
#include "web.h"

using namespace ru;

namespace {

const char *kOverviewSelect =
    "SELECT assessment_id, title, course_id, code, title_ar, title_en, n_sub, n_graded, "
    "avg_pct::float8 AS avg_pct, pass_rate::float8 AS pass_rate FROM v_assessment_quality ";

const char *kItemsSql =
    "SELECT q.id AS qid, q.body, q.type::text AS type, q.position, COUNT(ge.eff_score) AS n, "
    "AVG(ge.eff_score / NULLIF(ge.max_score, 0))::float8 AS difficulty, "
    "(corr(ge.eff_score / NULLIF(ge.max_score, 0), (t.total - ge.eff_score) / NULLIF(t.max_total - ge.max_score, 0)) FILTER (WHERE t.pending = 0))::float8 AS discrimination "
    "FROM questions q LEFT JOIN v_grade_effective ge ON ge.question_id = q.id "
    "LEFT JOIN v_submission_totals t ON t.submission_id = ge.submission_id "
    "WHERE q.assessment_id = $1::bigint GROUP BY q.id ORDER BY q.position, q.id";

const char *kKpiSql =
    "SELECT COUNT(*) AS n_grades, "
    "COUNT(*) FILTER (WHERE ge.status IN ('needs_review', 'in_review', 'disputed')) AS pending, "
    "COUNT(*) FILTER (WHERE ge.disputed_at IS NOT NULL) AS disputed, "
    "COUNT(*) FILTER (WHERE ge.qtype = 'essay') AS n_essay, "
    "COUNT(*) FILTER (WHERE ge.qtype = 'essay' AND ge.auto_score IS NOT NULL) AS ai_scored, "
    "COUNT(*) FILTER (WHERE ge.qtype = 'essay' AND ge.status = 'auto_graded') AS ai_final, "
    "COUNT(*) FILTER (WHERE ge.qtype = 'essay' AND ge.auto_score IS NOT NULL AND ge.review_score IS NOT NULL) AS gap_n, "
    "(AVG(ABS(ge.auto_score - ge.review_score) / NULLIF(ge.max_score, 0)) FILTER (WHERE ge.qtype = 'essay' AND ge.auto_score IS NOT NULL AND ge.review_score IS NOT NULL))::float8 AS gap_abs, "
    "(AVG((ge.auto_score - ge.review_score) / NULLIF(ge.max_score, 0)) FILTER (WHERE ge.qtype = 'essay' AND ge.auto_score IS NOT NULL AND ge.review_score IS NOT NULL))::float8 AS gap_bias, "
    "(AVG(EXTRACT(EPOCH FROM (ge.reviewed_at - ge.submitted_at)) / 3600.0) FILTER (WHERE ge.review_score IS NOT NULL))::float8 AS review_hours "
    "FROM v_grade_effective ge JOIN assessments a ON a.id = ge.assessment_id JOIN courses c ON c.id = a.course_id "
    "WHERE ($2::boolean OR c.teacher_id = $1::bigint)";

eq::QualityRow toQualityRow(const orm::Row &row, const std::string &lang) {
    eq::QualityRow x;
    x.assessmentId = row["assessment_id"].as<int64_t>();
    x.title = row["title"].as<std::string>();
    x.code = row["code"].as<std::string>();
    x.course = row[std::string(lang == "en" ? "title_en" : "title_ar")].as<std::string>();
    x.nSub = row["n_sub"].as<int64_t>();
    x.nGraded = row["n_graded"].as<int64_t>();
    if (!row["avg_pct"].isNull()) { x.hasAvg = true; x.avg = row["avg_pct"].as<double>(); }
    if (!row["pass_rate"].isNull()) { x.hasPass = true; x.pass = row["pass_rate"].as<double>(); }
    return x;
}

using LoadCb = std::function<void(bool, const eq::QualityRow &, const std::vector<eq::ItemRow> &)>;

// Loads one assessment's overview + question statistics. Scope (own courses vs all) is enforced in SQL.
void loadAssessmentQuality(const std::string &uid, const std::string &all, const std::string &aid, const std::string &lang, const CbP &shared, LoadCb done) {
    app().getDbClient()->execSqlAsync(
        std::string(kOverviewSelect) + "WHERE assessment_id = $3::bigint AND ($2::boolean OR teacher_id = $1::bigint)",
        [aid, lang, shared, done](const orm::Result &r) {
            if (r.empty()) { done(false, eq::QualityRow{}, {}); return; }
            eq::QualityRow q = toQualityRow(r[0], lang);
            app().getDbClient()->execSqlAsync(
                kItemsSql,
                [q, done](const orm::Result &ir) {
                    std::vector<eq::ItemRow> items;
                    int n = 0;
                    for (const auto &row : ir) {
                        eq::ItemRow it;
                        it.qid = row["qid"].as<int64_t>();
                        it.number = ++n;
                        it.body = row["body"].as<std::string>();
                        it.type = row["type"].as<std::string>();
                        it.n = row["n"].as<int64_t>();
                        eq::ItemStat st;
                        st.n = it.n;
                        if (!row["difficulty"].isNull()) { it.hasDiff = st.hasDiff = true; it.diff = st.diff = row["difficulty"].as<double>(); }
                        if (!row["discrimination"].isNull()) { it.hasDisc = st.hasDisc = true; it.disc = st.disc = row["discrimination"].as<double>(); }
                        it.flags = eq::itemFlags(st);
                        items.push_back(std::move(it));
                    }
                    done(true, q, items);
                },
                onErr(shared, "/quality?msg=invalid"), std::string(aid));
        },
        onErr(shared, "/quality?msg=invalid"), std::string(uid), std::string(all), std::string(aid));
}

}  // namespace

void registerQualityRoutes() {
    // ---------------- GET /quality : overview ----------------
    app().registerHandler(
        "/quality",
        [](const HttpRequestPtr &req, Cb &&cb) {
            Auth u;
            if (!guard(req, cb, u, kTeacher | kAdmin)) return;
            auto lang = detectLang(req);
            auto ctx = makeCtx(req, lang, u);
            std::string msg = req->getParameter("msg"), uid = std::to_string(u.id), all = boolStr(u.role == "admin");
            auto shared = std::make_shared<Cb>(std::move(cb));
            app().getDbClient()->execSqlAsync(
                std::string(kOverviewSelect) + "WHERE ($2::boolean OR teacher_id = $1::bigint) ORDER BY course_id, assessment_id",
                [shared, ctx, lang, msg, uid, all](const orm::Result &r) {
                    std::vector<eq::QualityRow> rows;
                    eq::Kpi k;
                    double avgSum = 0, passSum = 0;
                    long long avgW = 0, passW = 0;
                    for (const auto &row : r) {
                        auto q = toQualityRow(row, lang);
                        k.nSub += q.nSub;
                        k.nGraded += q.nGraded;
                        if (q.hasAvg) { avgSum += q.avg * static_cast<double>(q.nGraded); avgW += q.nGraded; }
                        if (q.hasPass) { passSum += q.pass * static_cast<double>(q.nGraded); passW += q.nGraded; }
                        rows.push_back(std::move(q));
                    }
                    if (avgW > 0) { k.hasAvg = true; k.avgPct = avgSum / static_cast<double>(avgW); }
                    if (passW > 0) { k.hasPass = true; k.passRate = passSum / static_cast<double>(passW); }
                    app().getDbClient()->execSqlAsync(
                        kKpiSql,
                        [shared, ctx, lang, msg, rows, k](const orm::Result &kr) mutable {
                            if (!kr.empty()) {
                                const auto &row = kr[0];
                                k.nGrades = row["n_grades"].as<int64_t>();
                                k.pending = row["pending"].as<int64_t>();
                                k.disputed = row["disputed"].as<int64_t>();
                                k.nEssay = row["n_essay"].as<int64_t>();
                                k.aiScored = row["ai_scored"].as<int64_t>();
                                k.aiFinal = row["ai_final"].as<int64_t>();
                                k.gapN = row["gap_n"].as<int64_t>();
                                if (!row["gap_abs"].isNull()) { k.hasGap = true; k.gapAbs = row["gap_abs"].as<double>(); k.gapBias = row["gap_bias"].as<double>(); }
                                if (!row["review_hours"].isNull()) { k.hasReviewH = true; k.reviewHours = row["review_hours"].as<double>(); }
                            }
                            (*shared)(htmlResp(lang, eq::qualityPage(ctx, k, rows, msg)));
                        },
                        onErr(shared, "/dashboard"), std::string(uid), std::string(all));
                },
                onErr(shared, "/dashboard"), uid, all);
        },
        {Get});

    // ---------------- GET /quality/assessment?id= ----------------
    app().registerHandler(
        "/quality/assessment",
        [](const HttpRequestPtr &req, Cb &&cb) {
            Auth u;
            if (!guard(req, cb, u, kTeacher | kAdmin)) return;
            long long aid = 0;
            if (!eq::parseId(req->getParameter("id"), aid)) { cb(redirect("/quality")); return; }
            auto lang = detectLang(req);
            auto ctx = makeCtx(req, lang, u);
            std::string msg = req->getParameter("msg"), uid = std::to_string(u.id), all = boolStr(u.role == "admin"), aids = std::to_string(aid);
            auto shared = std::make_shared<Cb>(std::move(cb));
            loadAssessmentQuality(uid, all, aids, lang, shared, [shared, ctx, lang, msg, uid, aids](bool found, const eq::QualityRow &q, const std::vector<eq::ItemRow> &items) {
                if (!found) { (*shared)(redirect("/quality?msg=invalid")); return; }
                app().getDbClient()->execSqlAsync(
                    "SELECT computed_at::timestamp(0)::text AS at, (MAX(value) FILTER (WHERE metric = 'avg_pct'))::float8 AS avg_pct, "
                    "(MAX(value) FILTER (WHERE metric = 'pass_rate'))::float8 AS pass_rate, (MAX(value) FILTER (WHERE metric = 'n_graded'))::float8 AS n_graded "
                    "FROM quality_metrics WHERE assessment_id = $1::bigint GROUP BY computed_at ORDER BY computed_at DESC LIMIT 10",
                    [shared, ctx, lang, msg, uid, aids, q, items](const orm::Result &sr) {
                        std::vector<eq::SnapRow> snaps;
                        for (const auto &row : sr) {
                            eq::SnapRow s;
                            s.at = row["at"].as<std::string>();
                            if (!row["avg_pct"].isNull()) { s.hasAvg = true; s.avg = row["avg_pct"].as<double>(); }
                            if (!row["pass_rate"].isNull()) { s.hasPass = true; s.pass = row["pass_rate"].as<double>(); }
                            if (!row["n_graded"].isNull()) s.nGraded = row["n_graded"].as<double>();
                            snaps.push_back(std::move(s));
                        }
                        app().getDbClient()->execSqlAsync(
                            "SELECT content, created_at::date::text AS day FROM recommendations WHERE user_id = $1::bigint AND assessment_id = $2::bigint ORDER BY id",
                            [shared, ctx, lang, msg, q, items, snaps](const orm::Result &ir) {
                                std::vector<eq::InsightRow> insights;
                                for (const auto &row : ir) insights.push_back({row["content"].as<std::string>(), row["day"].as<std::string>()});
                                (*shared)(htmlResp(lang, eq::assessmentQualityPage(ctx, q, items, snaps, insights, msg)));
                            },
                            onErr(shared, "/quality"), std::string(uid), std::string(aids));
                    },
                    onErr(shared, "/quality"), std::string(aids));
            });
        },
        {Get});

    // ---------------- POST /quality/snapshot ----------------
    app().registerHandler(
        "/quality/snapshot",
        [](const HttpRequestPtr &req, Cb &&cb) {
            Auth u;
            if (!guardPost(req, cb, u, kTeacher | kAdmin, "/quality?msg=invalid")) return;
            long long aid = 0;
            if (!eq::parseId(req->getParameter("assessment_id"), aid)) { cb(redirect("/quality?msg=invalid")); return; }
            std::string aids = std::to_string(aid), uid = std::to_string(u.id), all = boolStr(u.role == "admin");
            auto shared = std::make_shared<Cb>(std::move(cb));
            app().getDbClient()->execSqlAsync(
                "INSERT INTO quality_metrics (course_id, assessment_id, metric, value) "
                "SELECT v.course_id, v.assessment_id, m.metric, m.val FROM v_assessment_quality v "
                "CROSS JOIN LATERAL (VALUES ('avg_pct', v.avg_pct::float8), ('pass_rate', v.pass_rate::float8), "
                "('n_graded', v.n_graded::float8), ('n_submissions', v.n_sub::float8)) AS m(metric, val) "
                "WHERE v.assessment_id = $3::bigint AND ($2::boolean OR v.teacher_id = $1::bigint) AND m.val IS NOT NULL RETURNING id",
                [shared, aids](const orm::Result &r) {
                    (*shared)(redirect(r.empty() ? "/quality?msg=invalid" : "/quality/assessment?id=" + aids + "&msg=saved"));
                },
                onErr(shared, "/quality?msg=invalid"), uid, all, aids);
        },
        {Post});

    // ---------------- POST /quality/insights ----------------
    app().registerHandler(
        "/quality/insights",
        [](const HttpRequestPtr &req, Cb &&cb) {
            Auth u;
            if (!guardPost(req, cb, u, kTeacher | kAdmin, "/quality?msg=invalid")) return;
            long long aid = 0;
            if (!eq::parseId(req->getParameter("assessment_id"), aid)) { cb(redirect("/quality?msg=invalid")); return; }
            std::string aids = std::to_string(aid), uid = std::to_string(u.id), all = boolStr(u.role == "admin"), lang = detectLang(req);
            auto shared = std::make_shared<Cb>(std::move(cb));
            loadAssessmentQuality(uid, all, aids, lang, shared, [shared, uid, aids, lang](bool found, const eq::QualityRow &q, const std::vector<eq::ItemRow> &items) {
                if (!found) { (*shared)(redirect("/quality?msg=invalid")); return; }

                auto store = [shared, uid, aids](const std::vector<std::string> &tips, const std::string &reason) {
                    Json::Value arr(Json::arrayValue);
                    for (const auto &t : tips) {
                        Json::Value j;
                        j["content"] = t;
                        j["reason"] = reason;
                        arr.append(j);
                    }
                    Json::StreamWriterBuilder w;
                    w["indentation"] = "";
                    std::string js = Json::writeString(w, arr);
                    app().getDbClient()->execSqlAsync(
                        "WITH del AS (DELETE FROM recommendations WHERE user_id = $1::bigint AND assessment_id = $2::bigint RETURNING id) "
                        "INSERT INTO recommendations (user_id, assessment_id, content, reason) "
                        "SELECT $1::bigint, $2::bigint, x.content, NULLIF(x.reason, '') FROM jsonb_to_recordset($3::jsonb) AS x(content text, reason text) RETURNING id",
                        [shared, aids](const orm::Result &) { (*shared)(redirect("/quality/assessment?id=" + aids + "&msg=insights_saved")); },
                        onErr(shared, "/quality/assessment?id=" + aids + "&msg=invalid"), std::string(uid), std::string(aids), js);
                };

                std::vector<std::pair<int, std::vector<std::string>>> flagged;
                for (const auto &it : items) flagged.push_back({it.number, it.flags});
                auto fallback = eq::ruleInsights(lang, flagged);
                if (!ai::enabled()) { store(fallback, "rules"); return; }

                std::string facts = "Exam: " + eq::cutUtf8(q.title, 200) + "\nGraded submissions: " + std::to_string(q.nGraded) + " of " + std::to_string(q.nSub) +
                                    "\nAverage score: " + (q.hasAvg ? eq::fmtPct(q.avg) : "n/a") + "\nPass rate: " + (q.hasPass ? eq::fmtPct(q.pass) : "n/a") + "\nQuestions:\n";
                for (const auto &it : items) {
                    facts += "Q" + std::to_string(it.number) + " (" + it.type + ") \"" + eq::cutUtf8(it.body, 120) + "\": answers " + std::to_string(it.n) + ", correct-rate " +
                             (it.hasDiff ? eq::fmtPct(it.diff) : "n/a") + ", discrimination " + (it.hasDisc ? eq::fmtNum(it.disc) : "n/a");
                    if (!it.flags.empty()) {
                        facts += ", flags:";
                        for (const auto &f : it.flags) facts += " " + f;
                    }
                    facts += "\n";
                }
                std::vector<eq::ChatMsg> msgs;
                msgs.push_back(eq::ChatMsg{"user", facts});
                ai::complete(eq::insightsSystemPrompt(lang), msgs, 600, [store, fallback](bool ok, std::string text) {
                    std::vector<std::string> tips;
                    if (ok) tips = eq::parseTips(text);
                    if (tips.empty()) store(fallback, "rules");
                    else store(tips, "ai");
                });
            });
        },
        {Post});
}
