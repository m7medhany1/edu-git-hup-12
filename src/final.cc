// Phase 5: quiz center, exam simulator, achievements, settings, oral practice, tutor.
// Practice pages are labelled as practice; official grades only come from assessments.
#include <drogon/drogon.h>
#include <string>
#include "gamification.h"
#include "routes.h"
#include "routes_util.h"
#include "security.h"
#include "web.h"
using namespace ru;
namespace {
std::string T(bool ar, const char *a, const char *e) { return ar ? a : e; }
const char *kQuizSql =
  "SELECT a.id, a.title, COALESCE(a.duration_minutes,0) AS mins, c.title_ar, c.title_en,"
  " (SELECT count(*) FROM questions q WHERE q.assessment_id=a.id) AS qn,"
  " EXISTS(SELECT 1 FROM submissions s WHERE s.assessment_id=a.id AND s.student_id=$1::bigint"
  "        AND s.status<>'in_progress') AS done"
  " FROM assessments a JOIN courses c ON c.id=a.course_id"
  " JOIN enrollments e ON e.course_id=c.id AND e.student_id=$1::bigint"
  " WHERE a.published ORDER BY a.id DESC LIMIT 30";
std::string quizList(const orm::Result &r, bool ar, bool sim) {
    std::string b;
    if (r.empty()) b += "<div class=\"panel\">" + T(ar,"لا اختبارات منشورة في مقرراتك بعد. سجّل في مقرر أولًا.","No published assessments in your courses yet. Enrol in a course first.") + "</div>";
    for (const auto &row : r) {
        std::string id = std::to_string(row["id"].as<int64_t>());
        bool done = row["done"].as<bool>();
        b += "<div class=\"qcard\"><h3>" + eq::esc(row["title"].as<std::string>()) + "</h3><p class=\"muted\">" +
             eq::esc(ar ? row["title_ar"].as<std::string>() : row["title_en"].as<std::string>()) + " · " +
             std::to_string(row["qn"].as<int64_t>()) + T(ar," سؤال"," questions");
        if (sim) b += " · " + std::to_string(row["mins"].as<int64_t>()) + T(ar," دقيقة (محاكاة بوقت الاختبار الرسمي)"," minutes (timed like the official exam)");
        b += "</p><a class=\"btn\" href=\"" + std::string(done ? "/result?id=" : "/assessment?id=") + id + "\">" +
             (done ? T(ar,"عرض النتيجة","View result") : (sim ? T(ar,"ابدأ المحاكاة","Start simulation") : T(ar,"ابدأ الاختبار","Start quiz"))) + "</a></div>";
    }
    return b;
}
}  // namespace

void registerFinalRoutes() {
    app().registerHandler("/quiz", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(kQuizSql, [shared, ctx, lang, ar](const orm::Result &r) {
            std::string b = "<main class=\"wrap\"><h1>" + T(ar,"مركز الاختبارات","Quiz center") + "</h1>" + quizList(r, ar, false) + "</main>";
            (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"مركز الاختبارات","Quiz center"), b)));
        }, onErr(shared, "/student"), std::to_string(u.id));
    }, {Get});

    app().registerHandler("/simulator", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(kQuizSql, [shared, ctx, lang, ar](const orm::Result &r) {
            std::string b = "<main class=\"wrap\"><h1>" + T(ar,"محاكاة الامتحان","Exam simulator") + "</h1><p class=\"muted\">" +
                T(ar,"نفس اختباراتك المنشورة وبنفس مدتها. راجع جاهزيتك أولًا من لوحتك الذكية، وبعد الحل راجع أخطاءك.",
                  "Your published assessments at their real duration. Check readiness on your dashboard first, then review mistakes after.") +
                "</p><p><a class=\"btn ghost\" href=\"/student\">" + T(ar,"جاهزيتي","My readiness") + "</a> "
                "<a class=\"btn ghost\" href=\"/mistakes\">" + T(ar,"تحليل أخطائي","My mistakes") + "</a></p>" + quizList(r, ar, true) + "</main>";
            (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"محاكاة الامتحان","Exam simulator"), b)));
        }, onErr(shared, "/student"), std::to_string(u.id));
    }, {Get});

    app().registerHandler("/achievements", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT (SELECT COALESCE(SUM(xp),0) FROM xp_events WHERE user_id=$1::bigint) AS xp,"
            " (SELECT count(*) FROM study_tasks WHERE user_id=$1::bigint AND status='done') AS tasks,"
            " (SELECT count(*) FROM study_sessions WHERE user_id=$1::bigint AND finished_at IS NOT NULL) AS sessions,"
            " (SELECT COALESCE(SUM(reps),0) FROM revision_cards WHERE user_id=$1::bigint) AS reviews,"
            " (SELECT count(*) FROM submissions WHERE student_id=$1::bigint AND status<>'in_progress') AS exams",
            [shared, ctx, lang, ar](const orm::Result &r) {
                long long xp=r[0]["xp"].as<int64_t>(), tasks=r[0]["tasks"].as<int64_t>(), sess=r[0]["sessions"].as<int64_t>(),
                          rev=r[0]["reviews"].as<int64_t>(), exams=r[0]["exams"].as<int64_t>();
                auto badge=[&](bool got, const char* a, const char* e, long long cur, long long goal){
                    return std::string("<div class=\"qcard\"><h3>") + (got?"🏆 ":"🔒 ") + T(ar,a,e) + "</h3><p class=\"muted\">" +
                           std::to_string(cur) + " / " + std::to_string(goal) + "</p></div>"; };
                std::string b = "<main class=\"wrap\"><h1>" + T(ar,"إنجازاتي","Achievements") + "</h1><p class=\"muted\">" +
                    T(ar,"كلها من نشاطك الحقيقي الموثّق في المنصة.","All from your real, verified activity on the platform.") + "</p>" +
                    badge(xp>=100,"١٠٠ نقطة خبرة","100 XP",xp,100) + badge(xp>=500,"٥٠٠ نقطة خبرة","500 XP",xp,500) +
                    badge(tasks>=10,"أنجزت ١٠ مهام","10 tasks done",tasks,10) + badge(sess>=5,"٥ جلسات مذاكرة موثقة","5 verified study sessions",sess,5) +
                    badge(rev>=20,"٢٠ مراجعة متباعدة","20 spaced reviews",rev,20) + badge(exams>=3,"سلّمت ٣ اختبارات","3 exams submitted",exams,3) + "</main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"إنجازاتي","Achievements"), b)));
            }, onErr(shared, "/student"), std::to_string(u.id));
    }, {Get});

    app().registerHandler("/settings", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT full_name, email, lang::text AS lang FROM users WHERE id=$1::bigint",
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar,"الإعدادات","Settings") + "</h1><div class=\"panel\">"
                    "<form method=\"post\" action=\"/settings/save\" class=\"stack\">"
                    "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                    "<label>" + T(ar,"الاسم","Name") + "<input name=\"full_name\" maxlength=\"120\" required value=\"" +
                    eq::esc(r[0]["full_name"].as<std::string>()) + "\"></label>"
                    "<p class=\"muted\">" + eq::esc(r[0]["email"].as<std::string>()) + "</p>"
                    "<label>" + T(ar,"اللغة","Language") + "<select name=\"lang\">"
                    "<option value=\"ar\"" + std::string(r[0]["lang"].as<std::string>()=="ar"?" selected":"") + ">العربية</option>"
                    "<option value=\"en\"" + std::string(r[0]["lang"].as<std::string>()=="en"?" selected":"") + ">English</option></select></label>"
                    "<button class=\"btn\" type=\"submit\">" + T(ar,"حفظ","Save") + "</button></form></div></main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"الإعدادات","Settings"), b)));
            }, onErr(shared, "/student"), std::to_string(u.id));
    }, {Get});

    app().registerHandler("/settings/save", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/settings")) return;
        std::string name = eq::trim(req->getParameter("full_name")), lg = req->getParameter("lang");
        if (name.empty() || name.size() > 120 || (lg != "ar" && lg != "en")) { cb(redirect("/settings")); return; }
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "UPDATE users SET full_name=$2::text, lang=$3::lang_code WHERE id=$1::bigint",
            [shared](const orm::Result &) { (*shared)(redirect("/settings")); },
            onErr(shared, "/settings"), std::to_string(u.id), name, lg);
    }, {Post});

    app().registerHandler("/oral", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT q.body, COALESCE(q.correct_answer,'') AS ans, COALESCE(q.rubric,'') AS rubric"
            " FROM questions q JOIN assessments a ON a.id=q.assessment_id"
            " JOIN enrollments e ON e.course_id=a.course_id AND e.student_id=$1::bigint"
            " WHERE a.published ORDER BY random() LIMIT 5",
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar,"تدريب شفهي","Oral practice") + "</h1><p class=\"muted\">" +
                    T(ar,"اقرأ السؤال بصوت عالٍ وأجب، ثم اكشف الإجابة النموذجية وقارن. تدريب فقط — ليست درجة رسمية.",
                      "Read aloud, answer, then reveal the model answer and compare. Practice only, not an official grade.") + "</p>";
                if (r.empty()) b += "<div class=\"panel\">" + T(ar,"لا أسئلة بعد في مقرراتك.","No questions in your courses yet.") + "</div>";
                for (const auto &row : r)
                    b += "<div class=\"qcard\"><h3>" + eq::esc(row["body"].as<std::string>()) + "</h3>"
                         "<textarea rows=\"3\" placeholder=\"" + T(ar,"اكتب إجابتك بعد قولها بصوت عالٍ","Type your answer after saying it aloud") + "\"></textarea>"
                         "<details><summary>" + T(ar,"الإجابة النموذجية","Model answer") + "</summary><p>" +
                         eq::esc(row["ans"].as<std::string>()) + "</p><p class=\"muted\">" + eq::esc(row["rubric"].as<std::string>()) + "</p></details></div>";
                b += "</main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"تدريب شفهي","Oral practice"), b)));
            }, onErr(shared, "/student"), std::to_string(u.id));
    }, {Get});

    app().registerHandler("/tutor", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        std::string b = "<main class=\"wrap\"><h1>" + T(ar,"المدرس الذكي","AI tutor") + "</h1><p class=\"muted\">" +
            T(ar,"اطلب تلميحًا قبل الإجابة: «اشرح لي خطوة بخطوة ولا تعطني الإجابة مباشرة». ابدأ من أخطائك الحقيقية.",
              "Ask for a hint before the answer: 'guide me step by step, do not give the answer directly'. Start from your real mistakes.") +
            "</p><p><a class=\"btn\" href=\"/assistant\">" + T(ar,"افتح المساعد الذكي","Open AI assistant") + "</a> "
            "<a class=\"btn ghost\" href=\"/mistakes\">" + T(ar,"أخطائي","My mistakes") + "</a> "
            "<a class=\"btn ghost\" href=\"/revision\">" + T(ar,"المراجعة المتباعدة","Spaced revision") + "</a></p></main>";
        cb(htmlResp(lang, eq::layout(ctx, T(ar,"المدرس الذكي","AI tutor"), b)));
    }, {Get});
}
