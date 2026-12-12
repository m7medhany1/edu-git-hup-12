// Phase 7: one hub for every student section + analytics from real rows.
#include <drogon/drogon.h>
#include <string>
#include <vector>
#include "routes.h"
#include "routes_util.h"
#include "security.h"
#include "web.h"
using namespace ru;
namespace { std::string T(bool ar, const char *a, const char *e) { return ar ? a : e; } }

void registerHubRoutes() {
    app().registerHandler("/hub", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        struct S { const char *url, *a, *e; };
        std::vector<S> secs = {
            {"/student","لوحتي الذكية","Dashboard"},{"/courses","مقرراتي","My learning"},
            {"/tutor","المدرس الذكي","AI tutor"},{"/notebook","دفتري الذكي","AI notebook"},
            {"/notebook/import","استيراد ملف","Import file"},{"/planner","المخطط","Study planner"},
            {"/revision","المراجعة الذكية","Smart revision"},{"/quiz","مركز الاختبارات","Quiz center"},
            {"/simulator","محاكاة الامتحان","Exam simulator"},{"/topics","إتقان الموضوعات","Topic mastery"},
            {"/graph","خريطة المعرفة","Knowledge graph"},{"/analytics","تحليلات التعلم","Learning analytics"},
            {"/forest","EduForest","EduForest"},{"/leaderboard","لوحة الترتيب","Leaderboard"},
            {"/groups","مجموعات المذاكرة","Study groups"},{"/match","زملاء مذاكرة","Study match"},
            {"/career","المهارات والمهنة","Skills & career"},{"/achievements","إنجازاتي","Achievements"},
            {"/challenges","التحديات","Challenges"},{"/mistakes","تحليل أخطائي","Mistake analysis"},
            {"/oral","تدريب شفهي","Oral practice"},{"/recovery","خطة الاسترداد","Recovery"},
            {"/recommendations","توصياتي","Recommendations"},{"/assistant","المساعد الذكي","AI assistant"},
            {"/settings","الإعدادات","Settings"}};
        std::string b = "<main class=\"wrap\"><h1>" + T(ar,"كل أقسام الطالب","All student sections") + "</h1><div class=\"grid\">";
        for (auto &s : secs)
            b += "<a class=\"card link\" href=\"" + std::string(s.url) + "\"><h3>" + T(ar,s.a,s.e) + "</h3></a>";
        b += "</div></main>";
        cb(htmlResp(lang, eq::layout(ctx, T(ar,"أقسام الطالب","Student hub"), b)));
    }, {Get});

    app().registerHandler("/analytics", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT (SELECT COALESCE(SUM(xp),0) FROM xp_events WHERE user_id=$1::bigint AND created_at>=now()-interval '7 days') AS xp7,"
            " (SELECT count(*) FROM study_tasks WHERE user_id=$1::bigint AND status='done' AND completed_at>=now()-interval '7 days') AS tasks7,"
            " (SELECT count(*) FROM study_sessions WHERE user_id=$1::bigint AND finished_at>=now()-interval '7 days') AS sess7,"
            " (SELECT COALESCE(SUM(reps),0) FROM revision_cards WHERE user_id=$1::bigint) AS reviews,"
            " (SELECT count(*) FROM submissions WHERE student_id=$1::bigint AND status<>'in_progress') AS exams,"
            " (SELECT count(*) FROM notes WHERE user_id=$1::bigint) AS notes",
            [shared, ctx, lang, ar](const orm::Result &r) {
                auto card=[&](const char* a, const char* e, const char* col){
                    return std::string("<div class=\"qcard\"><h3>") + std::to_string(r[0][col].as<int64_t>()) +
                           "</h3><p class=\"muted\">" + T(ar,a,e) + "</p></div>"; };
                std::string b = "<main class=\"wrap\"><h1>" + T(ar,"تحليلات التعلم","Learning analytics") + "</h1><p class=\"muted\">" +
                    T(ar,"آخر ٧ أيام من نشاطك الحقيقي، بلا أرقام تقديرية.","Last 7 days of your real activity, no estimated numbers.") + "</p>" +
                    card("نقطة خبرة هذا الأسبوع","XP this week","xp7") +
                    card("مهمة أنجزتها هذا الأسبوع","Tasks done this week","tasks7") +
                    card("جلسة مذاكرة موثقة هذا الأسبوع","Verified sessions this week","sess7") +
                    card("مراجعة متباعدة إجمالًا","Spaced reviews total","reviews") +
                    card("اختبار مسلّم إجمالًا","Exams submitted total","exams") +
                    card("ملاحظة في دفترك","Notes in your notebook","notes") +
                    "<p><a class=\"btn\" href=\"/topics\">" + T(ar,"إتقان الموضوعات","Topic mastery") + "</a> "
                    "<a class=\"btn ghost\" href=\"/student\">" + T(ar,"جاهزيتي","Readiness") + "</a></p></main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"تحليلات التعلم","Analytics"), b)));
            }, onErr(shared, "/student"), std::to_string(u.id));
    }, {Get});
}
