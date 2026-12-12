// Phase 6: recovery plan, study match, topic mastery, notebook file import.
#include <drogon/drogon.h>
#include <string>
#include "routes.h"
#include "routes_util.h"
#include "security.h"
#include "web.h"
using namespace ru;
namespace { std::string T(bool ar, const char *a, const char *e) { return ar ? a : e; } }

void registerMoreRoutes() {
    app().registerHandler("/recovery", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT (SELECT count(*) FROM revision_cards WHERE user_id=$1::bigint AND due_at<=now()) AS due,"
            " (SELECT count(*) FROM study_tasks WHERE user_id=$1::bigint AND status='todo') AS tasks,"
            " (SELECT count(*) FROM submissions WHERE student_id=$1::bigint AND status<>'in_progress') AS exams",
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar,"خطة الاسترداد","Learning recovery") + "</h1><p class=\"muted\">" +
                    T(ar,"لو تراكمت عليك المراجعات أو المهام، امشِ بالترتيب ده — كل خطوة من بياناتك الحقيقية.",
                      "If revision or tasks piled up, follow this order; every step uses your real data.") + "</p>"
                    "<div class=\"qcard\"><h3>1. " + T(ar,"راجع البطاقات المستحقة","Clear due revision cards") + " (" +
                    std::to_string(r[0]["due"].as<int64_t>()) + ")</h3><a class=\"btn\" href=\"/revision\">" + T(ar,"المراجعة","Revision") + "</a></div>"
                    "<div class=\"qcard\"><h3>2. " + T(ar,"افهم أخطاءك قبل أي اختبار جديد","Understand mistakes before new quizzes") + "</h3>"
                    "<a class=\"btn\" href=\"/mistakes\">" + T(ar,"تحليل الأخطاء","Mistakes") + "</a></div>"
                    "<div class=\"qcard\"><h3>3. " + T(ar,"أنجز مهامك المفتوحة","Finish open tasks") + " (" +
                    std::to_string(r[0]["tasks"].as<int64_t>()) + ")</h3><a class=\"btn\" href=\"/planner\">" + T(ar,"المخطط","Planner") + "</a></div>"
                    "<div class=\"qcard\"><h3>4. " + T(ar,"جلسة مذاكرة موثقة قصيرة","One short verified study session") + "</h3>"
                    "<a class=\"btn\" href=\"/forest\">EduForest</a></div>"
                    "<div class=\"qcard\"><h3>5. " + T(ar,"اختبر نفسك من جديد","Test yourself again") + " (" +
                    std::to_string(r[0]["exams"].as<int64_t>()) + " " + T(ar,"اختبار مسلّم","submitted") + ")</h3>"
                    "<a class=\"btn\" href=\"/simulator\">" + T(ar,"المحاكاة","Simulator") + "</a></div></main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"خطة الاسترداد","Recovery"), b)));
            }, onErr(shared, "/student"), std::to_string(u.id));
    }, {Get});

    app().registerHandler("/match", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT c.id, c.title_ar, c.title_en,"
            " EXISTS(SELECT 1 FROM match_optin m WHERE m.user_id=$1::bigint AND m.course_id=c.id) AS mine,"
            " (SELECT string_agg(u2.full_name, '، ') FROM match_optin m2 JOIN users u2 ON u2.id=m2.user_id"
            "   WHERE m2.course_id=c.id AND m2.user_id<>$1::bigint) AS peers"
            " FROM courses c JOIN enrollments e ON e.course_id=c.id AND e.student_id=$1::bigint ORDER BY c.id",
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar,"زملاء مذاكرة","Study match") + "</h1><p class=\"muted\">" +
                    T(ar,"اختياري تمامًا: اسمك يظهر فقط لزملاء نفس المقرر لو فعّلت الظهور، وتقدر تلغيه أي وقت.",
                      "Fully opt-in: your name shows only to classmates in the same course, and you can turn it off anytime.") + "</p>";
                if (r.empty()) b += "<div class=\"panel\">" + T(ar,"سجّل في مقرر أولًا.","Enrol in a course first.") + "</div>";
                for (const auto &row : r) {
                    bool mine = row["mine"].as<bool>();
                    b += "<div class=\"qcard\"><h3>" + eq::esc(ar ? row["title_ar"].as<std::string>() : row["title_en"].as<std::string>()) + "</h3><p>" +
                         (row["peers"].isNull() ? T(ar,"لا زملاء ظاهرين بعد.","No visible peers yet.") : eq::esc(row["peers"].as<std::string>())) + "</p>"
                         "<form method=\"post\" action=\"/match/toggle\"><input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                         "<input type=\"hidden\" name=\"course_id\" value=\"" + std::to_string(row["id"].as<int64_t>()) + "\">"
                         "<button class=\"btn\" type=\"submit\">" + (mine ? T(ar,"إخفاء اسمي","Hide my name") : T(ar,"إظهار اسمي للزملاء","Show my name to peers")) + "</button></form></div>";
                }
                b += "</main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"زملاء مذاكرة","Study match"), b)));
            }, onErr(shared, "/student"), std::to_string(u.id));
    }, {Get});

    app().registerHandler("/match/toggle", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/match")) return;
        long long cid = 0; if (!eq::parseId(req->getParameter("course_id"), cid)) { cb(redirect("/match")); return; }
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "WITH del AS (DELETE FROM match_optin WHERE user_id=$1::bigint AND course_id=$2::bigint RETURNING 1)"
            " INSERT INTO match_optin(user_id,course_id) SELECT $1::bigint,$2::bigint"
            " WHERE NOT EXISTS(SELECT 1 FROM del)"
            " AND EXISTS(SELECT 1 FROM enrollments WHERE student_id=$1::bigint AND course_id=$2::bigint)",
            [shared](const orm::Result &) { (*shared)(redirect("/match")); },
            onErr(shared, "/match"), std::to_string(u.id), std::to_string(cid));
    }, {Post});

    app().registerHandler("/topics", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT c.title_ar, c.title_en, a.title,"
            " CASE WHEN t.max_total>0 THEN round(100*t.total/t.max_total) ELSE NULL END AS pct"
            " FROM v_submission_totals t JOIN assessments a ON a.id=t.assessment_id"
            " JOIN courses c ON c.id=a.course_id WHERE t.student_id=$1::bigint ORDER BY c.id, a.id",
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar,"إتقان الموضوعات","Topic mastery") + "</h1><p class=\"muted\">" +
                    T(ar,"كل اختبار مسلّم يمثل موضوعًا؛ النسبة من درجتك الفعلية فيه. الأضعف أولًا في أولوياتك.",
                      "Each submitted assessment is a topic; the percent is your actual score in it.") + "</p>";
                if (r.empty()) b += "<div class=\"panel\">" + T(ar,"لا اختبارات مسلّمة بعد — الإتقان يظهر بعد أول تسليم.","No submitted assessments yet; mastery appears after your first submission.") + "</div>";
                for (const auto &row : r) {
                    std::string pct = row["pct"].isNull() ? "—" : std::to_string((long long)row["pct"].as<double>()) + "%";
                    b += "<div class=\"qcard\"><h3>" + eq::esc(row["title"].as<std::string>()) + " · " + pct + "</h3><p class=\"muted\">" +
                         eq::esc(ar ? row["title_ar"].as<std::string>() : row["title_en"].as<std::string>()) + "</p></div>";
                }
                b += "<p><a class=\"btn\" href=\"/mistakes\">" + T(ar,"عالج الأضعف: تحليل الأخطاء","Fix the weakest: mistakes") + "</a></p></main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"إتقان الموضوعات","Topic mastery"), b)));
            }, onErr(shared, "/student"), std::to_string(u.id));
    }, {Get});

    app().registerHandler("/notebook/import", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        std::string b = "<main class=\"wrap\"><h1>" + T(ar,"استيراد ملف للدفتر","Import a file to notebook") + "</h1><p class=\"muted\">" +
            T(ar,"ملفات نصية .txt و .md تُقرأ في متصفحك وتُحفظ كملاحظة بملخص وبطاقات. PDF وWord: انسخ النص والصقه في الدفتر.",
              ".txt and .md files are read in your browser and saved as a note with summary and flashcards. For PDF/Word, copy the text into the notebook.") +
            "</p><div class=\"panel\"><form method=\"post\" action=\"/notebook/add\" class=\"stack\">"
            "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
            "<label>" + T(ar,"الملف","File") + "<input type=\"file\" id=\"f\" accept=\".txt,.md,text/plain\"></label>"
            "<label>" + T(ar,"العنوان","Title") + "<input name=\"title\" id=\"t\" maxlength=\"200\" required></label>"
            "<label>" + T(ar,"النص","Text") + "<textarea name=\"body\" id=\"body\" rows=\"8\" maxlength=\"20000\" required></textarea></label>"
            "<button class=\"btn\" type=\"submit\">" + T(ar,"احفظ وحلّل","Save and analyse") + "</button></form></div>"
            "<script>document.getElementById('f').addEventListener('change',function(e){var file=e.target.files[0];if(!file)return;"
            "document.getElementById('t').value=file.name.replace(/\\.[^.]+$/,'');var rd=new FileReader();"
            "rd.onload=function(){document.getElementById('body').value=String(rd.result).slice(0,20000);};rd.readAsText(file);});</script></main>";
        cb(htmlResp(lang, eq::layout(ctx, T(ar,"استيراد ملف","Import"), b)));
    }, {Get});
}
