// EduForest: learning progress grows trees. XP comes only from verified events and is computed on the server.
#include <drogon/drogon.h>
#include <json/json.h>

#include <string>

#include "gamification.h"
#include "routes.h"
#include "routes_util.h"
#include "security.h"
#include "web.h"

using namespace ru;

namespace {
HttpResponsePtr jsonErr(HttpStatusCode code, const std::string &msg) {
    Json::Value j;
    j["error"] = msg;
    auto r = HttpResponse::newHttpJsonResponse(j);
    r->setStatusCode(code);
    return r;
}
// API guard: 401 when logged out, 403 for non-students. POSTs also need the X-CSRF-Token header.
bool apiGuard(const HttpRequestPtr &req, Cb &cb, Auth &u, bool post) {
    u = currentUser(req);
    if (!u.ok) { cb(jsonErr(k401Unauthorized, "login required")); return false; }
    if (u.role != "student") { cb(jsonErr(k403Forbidden, "students only")); return false; }
    if (post) {
        auto s = req->session();
        if (!s || !eq::safeEqual(req->getHeader("X-CSRF-Token"), s->get<std::string>("csrf"))) { cb(jsonErr(k403Forbidden, "bad csrf token")); return false; }
    }
    return true;
}
}  // namespace

void registerForestRoutes() {
    // ---- page shell ----
    app().registerHandler(
        "/forest",
        [](const HttpRequestPtr &req, Cb &&cb) {
            Auth u;
            if (!guard(req, cb, u, kStudent)) return;
            auto lang = detectLang(req);
            auto ctx = makeCtx(req, lang, u);
            const bool ar = lang != "en";
            std::string b = "<main class=\"wrap\" id=\"forest\" data-csrf=\"" + eq::esc(ctx.csrf) + "\" data-lang=\"" + lang + "\"><h1>" + std::string(ar ? "غابتي" : "My forest") + "</h1>";
            b += "<p class=\"muted\">" + std::string(ar ? "تنمو أشجارك بنقاط XP يمنحها الخادم فقط بعد نشاط موثّق: جلسات دراسة حقيقية واختبارات مُصحَّحة." : "Your trees grow with XP that only the server awards for verified activity: real study sessions and graded exams.") + "</p>";
            b += "<div id=\"trees\" class=\"cards left\"></div><h2>" + std::string(ar ? "جلسة دراسة" : "Study session") + "</h2>";
            b += "<div class=\"panel\"><div class=\"stack\"><label>" + std::string(ar ? "المقرر" : "Course") + "<select id=\"course\"></select></label><label>" + std::string(ar ? "المدة بالدقائق" : "Minutes") +
                 "<input id=\"minutes\" type=\"number\" min=\"5\" max=\"120\" value=\"25\"></label><div id=\"clock\" class=\"clock\">25:00</div><div><button id=\"start\" class=\"btn\" type=\"button\">" + std::string(ar ? "ابدأ" : "Start") +
                 "</button> <button id=\"finish\" class=\"btn ghost\" type=\"button\" disabled>" + std::string(ar ? "أنهِ الجلسة" : "Finish") + "</button></div><p id=\"msg\" class=\"muted\"></p></div></div></main>";
            b += "<script src=\"/app/forest.js\" defer></script>";
            cb(htmlResp(lang, eq::layout(ctx, ar ? "غابتي" : "My forest", b)));
        },
        {Get});

    // ---- GET /api/v1/forest ----
    app().registerHandler(
        "/api/v1/forest",
        [](const HttpRequestPtr &req, Cb &&cb) {
            Auth u;
            if (!apiGuard(req, cb, u, false)) return;
            std::string uid = std::to_string(u.id);
            auto shared = std::make_shared<Cb>(std::move(cb));
            auto fail = [shared](const orm::DrogonDbException &e) { LOG_ERROR << "forest: " << e.base().what(); (*shared)(jsonErr(k500InternalServerError, "database error")); };
            // 1) idempotent backfill: every fully graded submission earns its XP exactly once
            app().getDbClient()->execSqlAsync(
                "INSERT INTO xp_events (user_id, course_id, kind, ref_id, xp) "
                "SELECT t.student_id, a.course_id, 'assessment', t.submission_id, 10 + ROUND(20 * LEAST(GREATEST(t.total / NULLIF(t.max_total, 0), 0), 1))::int "
                "FROM v_submission_totals t JOIN assessments a ON a.id = t.assessment_id WHERE t.student_id = $1::bigint AND t.pending = 0 ON CONFLICT DO NOTHING",
                [shared, uid, fail](const orm::Result &) {
                    app().getDbClient()->execSqlAsync(
                        "SELECT c.id, c.title_ar, c.title_en, COALESCE(SUM(x.xp), 0)::int AS xp FROM enrollments e JOIN courses c ON c.id = e.course_id "
                        "LEFT JOIN xp_events x ON x.user_id = e.student_id AND x.course_id = c.id WHERE e.student_id = $1::bigint GROUP BY c.id ORDER BY c.id",
                        [shared, uid, fail](const orm::Result &r) {
                            Json::Value j;
                            j["courses"] = Json::Value(Json::arrayValue);
                            int total = 0;
                            for (const auto &row : r) {
                                int xp = row["xp"].as<int>();
                                total += xp;
                                Json::Value c;
                                c["id"] = Json::Int64(row["id"].as<int64_t>());
                                c["title_ar"] = row["title_ar"].as<std::string>();
                                c["title_en"] = row["title_en"].as<std::string>();
                                c["xp"] = xp;
                                c["stage"] = eq::stageFor(xp);
                                c["next_stage_xp"] = eq::nextStageXp(eq::stageFor(xp));
                                j["courses"].append(c);
                            }
                            app().getDbClient()->execSqlAsync(
                                "SELECT COALESCE(SUM(xp), 0)::int AS xp FROM xp_events WHERE user_id = $1::bigint AND course_id IS NULL",
                                [shared, j, total](const orm::Result &fr) mutable {
                                    int freeXp = fr.empty() ? 0 : fr[0]["xp"].as<int>();
                                    j["free_xp"] = freeXp;
                                    j["free_stage"] = eq::stageFor(freeXp);
                                    j["total_xp"] = total + freeXp;
                                    j["level"] = eq::levelFor(total + freeXp);
                                    (*shared)(HttpResponse::newHttpJsonResponse(j));
                                },
                                fail, std::string(uid));
                        },
                        fail, std::string(uid));
                },
                fail, uid);
        },
        {Get});

    // ---- POST /api/v1/study/start ----
    app().registerHandler(
        "/api/v1/study/start",
        [](const HttpRequestPtr &req, Cb &&cb) {
            Auth u;
            if (!apiGuard(req, cb, u, true)) return;
            long long minutes = 0;
            if (!eq::parseId(req->getParameter("planned_minutes"), minutes) || minutes < 5 || minutes > 120) { cb(jsonErr(k400BadRequest, "planned_minutes must be 5..120")); return; }
            std::string course = req->getParameter("course_id"), uid = std::to_string(u.id), mins = std::to_string(minutes);
            long long tmp = 0;
            if (!course.empty() && !eq::parseId(course, tmp)) { cb(jsonErr(k400BadRequest, "bad course_id")); return; }
            auto shared = std::make_shared<Cb>(std::move(cb));
            app().getDbClient()->execSqlAsync(
                "INSERT INTO study_sessions (user_id, course_id, planned_minutes) SELECT $1::bigint, NULLIF($2::text, '')::bigint, $3::int "
                "WHERE NULLIF($2::text, '') IS NULL OR EXISTS (SELECT 1 FROM enrollments WHERE student_id = $1::bigint AND course_id = NULLIF($2::text, '')::bigint) RETURNING id",
                [shared](const orm::Result &r) {
                    if (r.empty()) { (*shared)(jsonErr(k403Forbidden, "not enrolled in this course")); return; }
                    Json::Value j;
                    j["session_id"] = Json::Int64(r[0]["id"].as<int64_t>());
                    (*shared)(HttpResponse::newHttpJsonResponse(j));
                },
                [shared](const orm::DrogonDbException &e) { LOG_ERROR << "study start: " << e.base().what(); (*shared)(jsonErr(k500InternalServerError, "database error")); },
                uid, course, mins);
        },
        {Post});

    // ---- POST /api/v1/study/finish : the SERVER measures the time, the client cannot claim XP ----
    app().registerHandler(
        "/api/v1/study/finish",
        [](const HttpRequestPtr &req, Cb &&cb) {
            Auth u;
            if (!apiGuard(req, cb, u, true)) return;
            long long sid = 0;
            if (!eq::parseId(req->getParameter("session_id"), sid)) { cb(jsonErr(k400BadRequest, "bad session_id")); return; }
            std::string uid = std::to_string(u.id), sids = std::to_string(sid);
            auto shared = std::make_shared<Cb>(std::move(cb));
            auto fail = [shared](const orm::DrogonDbException &e) { LOG_ERROR << "study finish: " << e.base().what(); (*shared)(jsonErr(k500InternalServerError, "database error")); };
            app().getDbClient()->execSqlAsync(
                "UPDATE study_sessions SET finished_at = now() WHERE id = $2::bigint AND user_id = $1::bigint AND finished_at IS NULL "
                "RETURNING COALESCE(course_id::text, '') AS course, planned_minutes, (EXTRACT(EPOCH FROM (now() - started_at)) / 60.0)::float8 AS mins",
                [shared, uid, sids, fail](const orm::Result &r) {
                    if (r.empty()) { (*shared)(jsonErr(k409Conflict, "session not found or already finished")); return; }
                    std::string course = r[0]["course"].as<std::string>();
                    double mins = r[0]["mins"].as<double>();
                    int xp = eq::studyXp(r[0]["planned_minutes"].as<int>(), mins);
                    std::string xps = std::to_string(xp), cap = std::to_string(eq::kDailyStudyXpCap);
                    // daily cap enforced in the same statement; ON CONFLICT blocks any duplicate reward
                    app().getDbClient()->execSqlAsync(
                        "INSERT INTO xp_events (user_id, course_id, kind, ref_id, xp) SELECT $1::bigint, NULLIF($2::text, '')::bigint, 'study', $3::bigint, "
                        "LEAST($4::int, GREATEST(0, $5::int - COALESCE((SELECT SUM(xp) FROM xp_events WHERE user_id = $1::bigint AND kind = 'study' AND created_at >= date_trunc('day', now())), 0))) "
                        "ON CONFLICT DO NOTHING RETURNING xp",
                        [shared, mins](const orm::Result &xr) {
                            Json::Value j;
                            j["awarded_xp"] = xr.empty() ? 0 : xr[0]["xp"].as<int>();
                            j["minutes"] = mins;
                            (*shared)(HttpResponse::newHttpJsonResponse(j));
                        },
                        fail, std::string(uid), course, std::string(sids), xps, cap);
                },
                fail, uid, sids);
        },
        {Post});

    // ---- GET /leaderboard : students ranked by server-verified XP ----
    app().registerHandler(
        "/leaderboard",
        [](const HttpRequestPtr &req, Cb &&cb) {
            Auth u;
            if (!guard(req, cb, u, kStudent)) return;
            auto lang = detectLang(req);
            auto ctx = makeCtx(req, lang, u);
            const bool ar = lang != "en";
            auto shared = std::make_shared<Cb>(std::move(cb));
            app().getDbClient()->execSqlAsync(
                "SELECT u.full_name, COALESCE(SUM(x.xp), 0)::int AS xp "
                "FROM users u LEFT JOIN xp_events x ON x.user_id = u.id "
                "WHERE u.role = 'student' GROUP BY u.id "
                "ORDER BY xp DESC, u.full_name LIMIT 50",
                [shared, ctx, lang, ar](const orm::Result &r) {
                    std::string b = "<main class=\"wrap\"><h1>" +
                        std::string(ar ? "لوحة الترتيب" : "Leaderboard") + "</h1>";
                    b += "<p class=\"muted\">" + std::string(ar
                        ? "الترتيب بنقاط XP الموثقة من الخادم: جلسات دراسة حقيقية واختبارات مصححة."
                        : "Ranked by server-verified XP: real study sessions and graded exams.") + "</p>";
                    b += "<div class=\"scroll\"><table><thead><tr><th>#</th><th>" +
                        std::string(ar ? "الطالب" : "Student") + "</th><th>XP</th><th>" +
                        std::string(ar ? "المستوى" : "Level") + "</th></tr></thead><tbody>";
                    int rank = 0;
                    for (const auto &row : r) {
                        int xp = row["xp"].as<int>();
                        b += "<tr><td>" + std::to_string(++rank) + "</td><td>" +
                             eq::esc(row["full_name"].as<std::string>()) + "</td><td>" +
                             std::to_string(xp) + "</td><td>" +
                             std::to_string(eq::levelFor(xp)) + "</td></tr>";
                    }
                    if (rank == 0)
                        b += "<tr><td colspan=\"4\">" +
                             std::string(ar ? "لا نقاط بعد. ابدأ جلسة دراسة في غابتك." : "No XP yet. Start a study session in your forest.") +
                             "</td></tr>";
                    b += "</tbody></table></div></main>";
                    (*shared)(htmlResp(lang, eq::layout(ctx, ar ? "لوحة الترتيب" : "Leaderboard", b)));
                },
                [shared](const orm::DrogonDbException &e) {
                    LOG_ERROR << "leaderboard: " << e.base().what();
                    (*shared)(jsonErr(k500InternalServerError, "database error"));
                });
        },
        {Get});
}
