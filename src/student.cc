// Student Intelligence: insights/readiness, planner, spaced revision, mistake analysis.
// Every number comes from the student's real rows; nothing is invented.
#include <drogon/drogon.h>
#include <json/json.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include "gamification.h"
#include "routes.h"
#include "routes_util.h"
#include "security.h"
#include "web.h"

using namespace ru;

namespace {
std::string num(double v) { char b[32]; std::snprintf(b, sizeof b, "%.0f", v); return b; }
std::string T(bool ar, const char *a, const char *e) { return ar ? a : e; }

// Effective score expression shared with ai_routes: teacher review wins, else final auto grade.
const char *kScore =
    "COALESCE(r.final_score, CASE WHEN g.status IN ('final','auto_graded','disputed') THEN g.auto_score END)::float8";
const char *kWeakJoin =
    "FROM submissions s JOIN answers an ON an.submission_id = s.id "
    "JOIN questions q ON q.id = an.question_id JOIN grades g ON g.answer_id = an.id "
    "LEFT JOIN LATERAL (SELECT final_score FROM reviews WHERE grade_id = g.id "
    "ORDER BY reviewed_at DESC LIMIT 1) r ON TRUE ";

const char *kAgg =
    "SELECT "
    "(SELECT COUNT(*) FROM v_submission_totals WHERE student_id=$1::bigint AND pending=0)::int AS graded, "
    "COALESCE((SELECT AVG(total/NULLIF(max_total,0)*100) FROM v_submission_totals "
    "WHERE student_id=$1::bigint AND pending=0 AND max_total>0),0)::float8 AS avg_pct, "
    "(SELECT COALESCE(SUM(xp),0) FROM xp_events WHERE user_id=$1::bigint)::int AS xp, "
    "(SELECT COUNT(*) FROM study_sessions WHERE user_id=$1::bigint AND finished_at IS NOT NULL)::int AS sessions, "
    "(SELECT COUNT(*) FROM study_tasks WHERE user_id=$1::bigint AND status='todo')::int AS open_tasks, "
    "(SELECT COUNT(*) FROM revision_cards WHERE user_id=$1::bigint AND due_at<=now())::int AS due_cards, "
    "(SELECT COUNT(*) FROM recommendations WHERE user_id=$1::bigint)::int AS recs, "
    "(SELECT COUNT(*) FROM enrollments WHERE student_id=$1::bigint)::int AS courses";

// Transparent readiness: 70% average score + 30% evidence volume (5 graded exams = full).
// Returns -1 when there is no graded evidence yet. Not a guarantee of any result.
int readiness(int graded, double avgPct) {
    if (graded <= 0) return -1;
    double evidence = std::min(100.0, graded * 20.0);
    return static_cast<int>(std::lround(0.7 * std::clamp(avgPct, 0.0, 100.0) + 0.3 * evidence));
}
}  // namespace

void registerStudentRoutes() {
    // ---------- GET /student : intelligence profile ----------
    app().registerHandler("/student", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en";
        std::string uid = std::to_string(u.id), name = u.name;
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(kAgg,
            [shared, ctx, lang, ar, uid, name](const orm::Result &r) {
                int graded = r[0]["graded"].as<int>(), xp = r[0]["xp"].as<int>();
                int sessions = r[0]["sessions"].as<int>(), tasks = r[0]["open_tasks"].as<int>();
                int due = r[0]["due_cards"].as<int>(), recs = r[0]["recs"].as<int>();
                int courses = r[0]["courses"].as<int>();
                double avg = r[0]["avg_pct"].as<double>();
                int ready = readiness(graded, avg);
                std::string b = "<main class=\"wrap\"><h1>" + T(ar, "لوحتي الذكية", "My learning dashboard") + "</h1>";
                b += "<p class=\"muted\">" + T(ar, "مرحبًا ", "Welcome ") + eq::esc(name) + " — " +
                     T(ar, "كل رقم هنا من بياناتك الحقيقية فقط.", "every number here comes from your real data only.") + "</p>";
                b += "<div class=\"cards kpis\">";
                auto kpi = [&b](const std::string &v, const std::string &l) {
                    b += "<div class=\"card kpi\"><div class=\"kpi-v\">" + v + "</div><div class=\"kpi-l\">" + l + "</div></div>";
                };
                kpi(ready < 0 ? "—" : std::to_string(ready) + "%", T(ar, "جاهزية الامتحان", "Exam readiness"));
                kpi(graded ? num(avg) + "%" : "—", T(ar, "متوسط درجاتك", "Average score"));
                kpi(std::to_string(graded), T(ar, "اختبارات مصححة", "Graded exams"));
                kpi(std::to_string(xp) + " XP", T(ar, "المستوى ", "Level ") + std::to_string(eq::levelFor(xp)));
                kpi(std::to_string(due), T(ar, "بطاقات مراجعة مستحقة", "Revision cards due"));
                kpi(std::to_string(tasks), T(ar, "مهام مذاكرة مفتوحة", "Open study tasks"));
                b += "</div>";
                b += "<div class=\"panel\"><h2>" + T(ar, "الخطوة التالية المقترحة", "Recommended next action") + "</h2><p>";
                if (due > 0) b += T(ar, "عندك بطاقات مراجعة مستحقة الآن. ", "You have revision cards due now. ") +
                                  "<a class=\"btn\" href=\"/revision\">" + T(ar, "ابدأ المراجعة", "Start revision") + "</a>";
                else if (graded > 0 && avg < 70) b += T(ar, "متوسطك أقل من ٧٠٪؛ راجع أخطاءك أولًا. ", "Your average is below 70%; review your mistakes first. ") +
                                  "<a class=\"btn\" href=\"/mistakes\">" + T(ar, "تحليل الأخطاء", "Mistake analysis") + "</a>";
                else if (tasks > 0) b += T(ar, "أكمل مهمة من مخططك. ", "Finish a task from your planner. ") +
                                  "<a class=\"btn\" href=\"/planner\">" + T(ar, "المخطط", "Planner") + "</a>";
                else b += T(ar, "ابدأ جلسة دراسة موثقة في غابتك. ", "Start a verified study session in your forest. ") +
                                  "<a class=\"btn\" href=\"/forest\">EduForest</a>";
                b += "</p><p class=\"muted\">" +
                     T(ar, "الجاهزية = ٧٠٪ متوسط الدرجات + ٣٠٪ حجم الأدلة (٥ اختبارات مصححة = كامل). مؤشر إرشادي، لا يضمن نتيجة. "
                           "المقررات المسجلة: ", "Readiness = 70% average score + 30% evidence volume (5 graded exams = full). "
                           "A guide only, never a guarantee. Enrolled courses: ") +
                     std::to_string(courses) + " · " + T(ar, "جلسات دراسة منتهية: ", "Finished study sessions: ") +
                     std::to_string(sessions) + " · " + T(ar, "توصيات محفوظة: ", "Saved recommendations: ") +
                     std::to_string(recs) + "</p></div>";
                b += "<div class=\"cards\">"
                     "<a class=\"card link\" href=\"/planner\">🗓<h3>" + T(ar, "مخطط المذاكرة", "Study planner") + "</h3></a>"
                     "<a class=\"card link\" href=\"/revision\">🔁<h3>" + T(ar, "المراجعة المتباعدة", "Smart revision") + "</h3></a>"
                     "<a class=\"card link\" href=\"/mistakes\">🔍<h3>" + T(ar, "تحليل الأخطاء", "Mistake analysis") + "</h3></a>"
                     "<a class=\"card link\" href=\"/forest\">🌲<h3>EduForest</h3></a></div></main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar, "لوحتي الذكية", "My dashboard"), b)));
            }, onErr(shared, "/dashboard"), uid);
    }, {Get});

    // ---------- GET /api/v1/student/insights ----------
    app().registerHandler("/api/v1/student/insights", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u = currentUser(req);
        if (!u.ok) { auto r = HttpResponse::newHttpResponse(); r->setStatusCode(k401Unauthorized);
                      r->setBody("{\"error\":\"login required\"}"); r->setContentTypeCode(CT_APPLICATION_JSON); cb(r); return; }
        if (u.role != "student") { auto r = HttpResponse::newHttpResponse(); r->setStatusCode(k403Forbidden);
                      r->setBody("{\"error\":\"students only\"}"); r->setContentTypeCode(CT_APPLICATION_JSON); cb(r); return; }
        std::string uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(kAgg,
            [shared](const orm::Result &r) {
                Json::Value j;
                int graded = r[0]["graded"].as<int>(); double avg = r[0]["avg_pct"].as<double>();
                j["graded_assessments"] = graded;
                j["average_percent"] = graded ? avg : 0;
                j["readiness_percent"] = readiness(graded, avg);
                j["readiness_basis"] = "70% average score + 30% evidence volume; -1 means no graded evidence";
                j["xp"] = r[0]["xp"].as<int>();
                j["level"] = eq::levelFor(r[0]["xp"].as<int>());
                j["finished_study_sessions"] = r[0]["sessions"].as<int>();
                j["open_tasks"] = r[0]["open_tasks"].as<int>();
                j["revision_due"] = r[0]["due_cards"].as<int>();
                j["recommendations"] = r[0]["recs"].as<int>();
                j["enrolled_courses"] = r[0]["courses"].as<int>();
                (*shared)(HttpResponse::newHttpJsonResponse(j));
            },
            [shared](const orm::DrogonDbException &e) {
                LOG_ERROR << "insights: " << e.base().what();
                auto r = HttpResponse::newHttpResponse(); r->setStatusCode(k500InternalServerError);
                r->setBody("{\"error\":\"database error\"}"); r->setContentTypeCode(CT_APPLICATION_JSON); (*shared)(r);
            }, uid);
    }, {Get});

    // ---------- GET /mistakes ----------
    app().registerHandler("/mistakes", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en";
        std::string uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        std::string sql = std::string("SELECT q.body, q.type::text AS qtype, q.correct_answer, q.rubric, "
            "an.answer_text, g.ai_feedback, a.title AS atitle, ") + kScore + " AS score, q.max_score::float8 AS max_score " +
            kWeakJoin +
            "JOIN assessments a ON a.id = s.assessment_id "
            "WHERE s.student_id=$1::bigint AND " + kScore + " IS NOT NULL AND " + kScore + " < q.max_score "
            "ORDER BY (" + kScore + " / NULLIF(q.max_score,0)) ASC LIMIT 50";
        app().getDbClient()->execSqlAsync(sql,
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar, "تحليل الأخطاء", "Mistake analysis") + "</h1>"
                    "<p class=\"muted\">" + T(ar, "أسئلة فقدت فيها درجات، مع إجابتك والإجابة الصحيحة وسبب محتمل. راجعها ثم حوّلها لبطاقات مراجعة.",
                    "Questions where you lost points, with your answer, the correct answer and a likely cause.") + "</p>"
                    "<form method=\"post\" action=\"/revision/generate\"><input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) +
                    "\"><button class=\"btn\" type=\"submit\">" + T(ar, "حوّل أخطائي إلى بطاقات مراجعة", "Turn my mistakes into revision cards") + "</button></form>";
                if (r.empty()) b += "<div class=\"panel\">" + T(ar, "لا أخطاء مصححة بعد. حل اختبارًا أولًا.", "No graded mistakes yet. Take an exam first.") + "</div>";
                for (const auto &row : r) {
                    double sc = row["score"].as<double>(), mx = row["max_score"].as<double>();
                    std::string ans = textOrEmpty(row["answer_text"]), type = row["qtype"].as<std::string>();
                    std::string cause = ans.empty() ? T(ar, "إجابة فارغة", "Blank answer")
                        : (sc == 0 ? T(ar, "مفهوم غير متقن بعد", "Concept not mastered yet")
                                   : T(ar, "إجابة جزئية: راجع عناصر الإجابة النموذجية", "Partial answer: check the model-answer elements"));
                    b += "<div class=\"qcard\"><div class=\"qhead\"><span class=\"badge flag\">" + eq::esc(cause) + "</span>"
                         "<span class=\"badge\">" + num(sc) + " / " + num(mx) + "</span>"
                         "<span class=\"muted\">" + eq::esc(textOrEmpty(row["atitle"])) + "</span></div>"
                         "<p><strong>" + eq::esc(row["body"].as<std::string>()) + "</strong></p>"
                         "<p>" + T(ar, "إجابتك: ", "Your answer: ") + eq::esc(ans.empty() ? "—" : ans) + "</p>";
                    std::string correct = textOrEmpty(row["correct_answer"]), rubric = textOrEmpty(row["rubric"]);
                    std::string fb = textOrEmpty(row["ai_feedback"]);
                    if (!correct.empty()) b += "<p>" + T(ar, "الإجابة الصحيحة: ", "Correct answer: ") + eq::esc(correct) + "</p>";
                    if (!rubric.empty()) b += "<p class=\"muted\">" + T(ar, "معيار التصحيح: ", "Rubric: ") + eq::esc(rubric) + "</p>";
                    if (!fb.empty()) b += "<p class=\"note\">" + eq::esc(fb) + "</p>";
                    b += "</div>";
                }
                b += "</main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar, "تحليل الأخطاء", "Mistakes"), b)));
            }, onErr(shared, "/student"), uid);
    }, {Get});

    // ---------- GET /planner ----------
    app().registerHandler("/planner", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en";
        std::string uid = std::to_string(u.id), msg = req->getParameter("msg");
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT t.id, t.title, t.planned_minutes, COALESCE(t.due_date::text,'') AS due, t.status, "
            "COALESCE(c.title_ar,'') AS car, COALESCE(c.title_en,'') AS cen FROM study_tasks t "
            "LEFT JOIN courses c ON c.id = t.course_id WHERE t.user_id=$1::bigint "
            "ORDER BY (t.status='done'), t.due_date NULLS LAST, t.id LIMIT 100",
            [shared, ctx, lang, ar, uid, msg](const orm::Result &r) {
                app().getDbClient()->execSqlAsync(
                    "SELECT c.id, c.title_ar, c.title_en FROM enrollments e JOIN courses c ON c.id=e.course_id "
                    "WHERE e.student_id=$1::bigint ORDER BY c.id",
                    [shared, ctx, lang, ar, msg, r](const orm::Result &cr) {
                        std::string b = "<main class=\"wrap\"><h1>" + T(ar, "مخطط المذاكرة", "Study planner") + "</h1>";
                        if (msg == "ok") b += "<div class=\"alert ok\">" + T(ar, "تم الحفظ", "Saved") + "</div>";
                        if (msg == "invalid") b += "<div class=\"alert err\">" + T(ar, "تحقق من البيانات", "Check your input") + "</div>";
                        b += "<div class=\"panel\"><form method=\"post\" action=\"/planner/add\" class=\"stack\">"
                             "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                             "<label>" + T(ar, "المهمة", "Task") + "<input name=\"title\" maxlength=\"200\" required></label>"
                             "<label>" + T(ar, "المقرر (اختياري)", "Course (optional)") + "<select name=\"course_id\"><option value=\"\">—</option>";
                        for (const auto &c : cr)
                            b += "<option value=\"" + std::to_string(c["id"].as<int64_t>()) + "\">" +
                                 eq::esc(ar ? c["title_ar"].as<std::string>() : c["title_en"].as<std::string>()) + "</option>";
                        b += "</select></label><label>" + T(ar, "الدقائق", "Minutes") +
                             "<input name=\"planned_minutes\" type=\"number\" min=\"5\" max=\"240\" value=\"25\" required></label>"
                             "<label>" + T(ar, "تاريخ الاستحقاق", "Due date") + "<input name=\"due_date\" type=\"date\"></label>"
                             "<button class=\"btn\" type=\"submit\">" + T(ar, "أضف مهمة", "Add task") + "</button></form></div>";
                        if (r.empty()) b += "<div class=\"panel\">" + T(ar, "لا مهام بعد. أضف أول مهمة فوق.", "No tasks yet. Add your first above.") + "</div>";
                        for (const auto &row : r) {
                            bool done = row["status"].as<std::string>() == "done";
                            std::string course = ar ? row["car"].as<std::string>() : row["cen"].as<std::string>();
                            b += "<div class=\"qcard\"><strong>" + eq::esc(row["title"].as<std::string>()) + "</strong> "
                                 "<span class=\"badge" + std::string(done ? " ok" : "") + "\">" +
                                 (done ? T(ar, "منجزة", "Done") : T(ar, "مفتوحة", "Open")) + "</span>"
                                 "<p class=\"muted\">" + std::to_string(row["planned_minutes"].as<int>()) + " " + T(ar, "دقيقة", "min") +
                                 (course.empty() ? "" : " · " + eq::esc(course)) +
                                 (row["due"].as<std::string>().empty() ? "" : " · " + eq::esc(row["due"].as<std::string>())) + "</p>";
                            if (!done) b += "<form class=\"inline\" method=\"post\" action=\"/planner/done\">"
                                 "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                                 "<input type=\"hidden\" name=\"id\" value=\"" + std::to_string(row["id"].as<int64_t>()) + "\">"
                                 "<button class=\"btn small\" type=\"submit\">" + T(ar, "أنجزتها", "Mark done") + "</button></form> "
                                 "<a class=\"btn ghost small\" href=\"/forest\">" + T(ar, "ادرسها في غابتي", "Study it in my forest") + "</a>";
                            b += "</div>";
                        }
                        b += "</main>";
                        (*shared)(htmlResp(lang, eq::layout(ctx, T(ar, "مخطط المذاكرة", "Planner"), b)));
                    }, onErr(shared, "/student"), std::string(uid));
            }, onErr(shared, "/student"), uid);
    }, {Get});

    app().registerHandler("/planner/add", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/planner?msg=invalid")) return;
        std::string title = eq::trim(req->getParameter("title"));
        std::string course = req->getParameter("course_id"), due = req->getParameter("due_date");
        long long minutes = 0, tmp = 0;
        if (title.empty() || title.size() > 200 ||
            !eq::parseId(req->getParameter("planned_minutes"), minutes) || minutes < 5 || minutes > 240 ||
            (!course.empty() && !eq::parseId(course, tmp)) ||
            (!due.empty() && due.size() != 10)) { cb(redirect("/planner?msg=invalid")); return; }
        std::string uid = std::to_string(u.id), mins = std::to_string(minutes);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "INSERT INTO study_tasks (user_id, course_id, title, planned_minutes, due_date) "
            "SELECT $1::bigint, NULLIF($2::text,'')::bigint, $3, $4::int, NULLIF($5::text,'')::date "
            "WHERE NULLIF($2::text,'') IS NULL OR EXISTS (SELECT 1 FROM enrollments "
            "WHERE student_id=$1::bigint AND course_id=NULLIF($2::text,'')::bigint) RETURNING id",
            [shared](const orm::Result &r) { (*shared)(redirect(r.empty() ? "/planner?msg=invalid" : "/planner?msg=ok")); },
            onErr(shared, "/planner?msg=invalid"), uid, course, title, mins, due);
    }, {Post});

    app().registerHandler("/planner/done", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/planner?msg=invalid")) return;
        long long id = 0;
        if (!eq::parseId(req->getParameter("id"), id)) { cb(redirect("/planner?msg=invalid")); return; }
        std::string uid = std::to_string(u.id), ids = std::to_string(id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "UPDATE study_tasks SET status='done', completed_at=now() WHERE id=$2::bigint AND user_id=$1::bigint",
            [shared](const orm::Result &) { (*shared)(redirect("/planner?msg=ok")); },
            onErr(shared, "/planner?msg=invalid"), uid, ids);
    }, {Post});

    // ---------- Revision: generate from mistakes, list due, grade (SM-2 lite) ----------
    app().registerHandler("/revision/generate", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/mistakes")) return;
        std::string uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        std::string sql = std::string("INSERT INTO revision_cards (user_id, question_id) "
            "SELECT DISTINCT $1::bigint, q.id ") + kWeakJoin +
            "WHERE s.student_id=$1::bigint AND " + kScore + " IS NOT NULL AND " + kScore + " < q.max_score "
            "ON CONFLICT (user_id, question_id) DO NOTHING";
        app().getDbClient()->execSqlAsync(sql,
            [shared](const orm::Result &) { (*shared)(redirect("/revision")); },
            onErr(shared, "/mistakes"), uid);
    }, {Post});

    app().registerHandler("/revision", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en";
        std::string uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT rc.id, rc.interval_days, rc.reps, q.body, q.correct_answer, q.rubric "
            "FROM revision_cards rc JOIN questions q ON q.id = rc.question_id "
            "WHERE rc.user_id=$1::bigint AND rc.due_at<=now() ORDER BY rc.due_at LIMIT 20",
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar, "المراجعة المتباعدة", "Smart revision") + "</h1>"
                    "<p class=\"muted\">" + T(ar, "بطاقات من أخطائك الحقيقية. أجب في ذهنك، اكشف الإجابة، ثم قيّم نفسك بصدق؛ الخادم يجدول الموعد التالي.",
                    "Cards from your real mistakes. Answer mentally, reveal, then grade honestly; the server schedules the next review.") + "</p>"
                    "<form method=\"post\" action=\"/revision/generate\"><input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) +
                    "\"><button class=\"btn ghost\" type=\"submit\">" + T(ar, "حدّث البطاقات من أخطائي", "Refresh cards from my mistakes") + "</button></form>";
                if (r.empty()) b += "<div class=\"panel\">" + T(ar, "لا بطاقات مستحقة الآن. أحسنت — أو حدّث البطاقات بعد اختبار جديد.",
                    "Nothing due right now. Well done — or refresh after a new exam.") + "</div>";
                for (const auto &row : r) {
                    std::string correct = textOrEmpty(row["correct_answer"]), rubric = textOrEmpty(row["rubric"]);
                    b += "<div class=\"qcard\"><p><strong>" + eq::esc(row["body"].as<std::string>()) + "</strong></p>"
                         "<details><summary>" + T(ar, "اكشف الإجابة", "Reveal answer") + "</summary><p>" +
                         eq::esc(correct.empty() ? rubric : correct) + "</p></details>"
                         "<form method=\"post\" action=\"/revision/review\" class=\"inline\">"
                         "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                         "<input type=\"hidden\" name=\"id\" value=\"" + std::to_string(row["id"].as<int64_t>()) + "\">";
                    const char *grades[4] = {"again", "hard", "good", "easy"};
                    const char *arL[4] = {"نسيت", "صعب", "جيد", "سهل"};
                    const char *enL[4] = {"Again", "Hard", "Good", "Easy"};
                    for (int i = 0; i < 4; ++i)
                        b += "<button class=\"btn ghost small\" type=\"submit\" name=\"grade\" value=\"" + std::string(grades[i]) + "\">" +
                             (ar ? arL[i] : enL[i]) + "</button> ";
                    b += "</form></div>";
                }
                b += "</main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar, "المراجعة المتباعدة", "Revision"), b)));
            }, onErr(shared, "/student"), uid);
    }, {Get});

    app().registerHandler("/revision/review", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/revision")) return;
        long long id = 0;
        std::string grade = req->getParameter("grade");
        if (!eq::parseId(req->getParameter("id"), id) ||
            (grade != "again" && grade != "hard" && grade != "good" && grade != "easy")) {
            cb(redirect("/revision")); return;
        }
        std::string uid = std::to_string(u.id), ids = std::to_string(id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "UPDATE revision_cards SET reps=reps+1, last_grade=$3, updated_at=now(), "
            "lapses=lapses + CASE WHEN $3='again' THEN 1 ELSE 0 END, "
            "ease=LEAST(2.80, GREATEST(1.30, ease + CASE $3 WHEN 'again' THEN -0.20 WHEN 'hard' THEN -0.05 "
            "WHEN 'easy' THEN 0.10 ELSE 0 END)), "
            "interval_days=CASE $3 WHEN 'again' THEN 0 WHEN 'hard' THEN GREATEST(1, interval_days) "
            "WHEN 'easy' THEN CASE WHEN interval_days=0 THEN 3 ELSE ROUND(interval_days*ease*1.3)::int END "
            "ELSE CASE WHEN interval_days=0 THEN 1 WHEN interval_days=1 THEN 3 "
            "ELSE ROUND(interval_days*ease)::int END END, "
            "due_at=CASE WHEN $3='again' THEN now() + interval '10 minutes' "
            "ELSE now() + (CASE $3 WHEN 'hard' THEN GREATEST(1, interval_days) "
            "WHEN 'easy' THEN CASE WHEN interval_days=0 THEN 3 ELSE ROUND(interval_days*ease*1.3)::int END "
            "ELSE CASE WHEN interval_days=0 THEN 1 WHEN interval_days=1 THEN 3 "
            "ELSE ROUND(interval_days*ease)::int END END) * interval '1 day' END "
            "WHERE id=$2::bigint AND user_id=$1::bigint",
            [shared](const orm::Result &) { (*shared)(redirect("/revision")); },
            onErr(shared, "/revision"), uid, ids, grade);
    }, {Post});
}
