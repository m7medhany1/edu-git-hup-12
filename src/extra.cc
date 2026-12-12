// Phase 4: notebook, study groups, career bridge, knowledge graph, challenges.
// All figures come from real rows; suggestions are rule-based and labelled as such.
#include <drogon/drogon.h>
#include <json/json.h>
#include <algorithm>
#include <string>
#include <vector>
#include "gamification.h"
#include "routes.h"
#include "routes_util.h"
#include "security.h"
#include "web.h"

using namespace ru;
namespace {
std::string T(bool ar, const char *a, const char *e) { return ar ? a : e; }
std::vector<std::string> sentences(const std::string &body) {
    std::vector<std::string> out; std::string cur;
    for (char c : body) {
        cur += c;
        if (c == '.' || c == '\n') { std::string t = eq::trim(cur); if (t.size() > 3) out.push_back(t); cur.clear(); }
    }
    std::string t = eq::trim(cur); if (t.size() > 3) out.push_back(t);
    return out;
}
}  // namespace

void registerExtraRoutes() {
    // ---------- Notebook ----------
    app().registerHandler("/notebook", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en"; std::string uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT id, title, body, created_at::date::text AS day FROM notes WHERE user_id=$1::bigint ORDER BY id DESC LIMIT 20",
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar, "دفتري الذكي", "AI notebook") + "</h1>"
                    "<p class=\"muted\">" + T(ar, "الصق ملاحظاتك أو نص محاضرة؛ الملخص استخراجي من نصك نفسه، والبطاقات من سطور «مصطلح: تعريف».",
                    "Paste notes or lecture text; the summary is extractive from your own text, flashcards from 'term: definition' lines.") + "</p>"
                    "<div class=\"panel\"><form method=\"post\" action=\"/notebook/add\" class=\"stack\">"
                    "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                    "<label>" + T(ar, "العنوان", "Title") + "<input name=\"title\" maxlength=\"200\" required></label>"
                    "<label>" + T(ar, "النص", "Text") + "<textarea name=\"body\" rows=\"8\" maxlength=\"20000\" required></textarea></label>"
                    "<button class=\"btn\" type=\"submit\">" + T(ar, "احفظ وحلّل", "Save and analyse") + "</button></form></div>";
                if (r.empty()) b += "<div class=\"panel\">" + T(ar, "لا ملاحظات بعد.", "No notes yet.") + "</div>";
                for (const auto &row : r) {
                    std::string body = row["body"].as<std::string>();
                    auto ss = sentences(body);
                    b += "<div class=\"qcard\"><h3>" + eq::esc(row["title"].as<std::string>()) + "</h3>"
                         "<p class=\"muted\">" + eq::esc(row["day"].as<std::string>()) + "</p><p><strong>" +
                         T(ar, "ملخص: ", "Summary: ") + "</strong>";
                    for (size_t i = 0; i < ss.size() && i < 3; ++i) b += eq::esc(ss[i]) + " ";
                    b += "</p>";
                    int cards = 0;
                    for (auto &line : splitLines(body)) {
                        auto pos = line.find(':');
                        if (pos != std::string::npos && pos > 0 && pos < 80 && cards < 10) {
                            b += "<details><summary>🃏 " + eq::esc(eq::trim(line.substr(0, pos))) + "</summary><p>" +
                                 eq::esc(eq::trim(line.substr(pos + 1))) + "</p></details>";
                            ++cards;
                        }
                    }
                    if (cards == 0 && !ss.empty())
                        b += "<details><summary>🃏 " + T(ar, "اشرح الفكرة الرئيسية", "Explain the main idea") + "</summary><p>" +
                             eq::esc(ss[0]) + "</p></details>";
                    b += "</div>";
                }
                b += "</main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar, "دفتري الذكي", "Notebook"), b)));
            }, onErr(shared, "/student"), uid);
    }, {Get});

    app().registerHandler("/notebook/add", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/notebook")) return;
        std::string title = eq::trim(req->getParameter("title")), body = eq::trim(req->getParameter("body"));
        if (title.empty() || title.size() > 200 || body.empty() || body.size() > 20000) { cb(redirect("/notebook")); return; }
        std::string uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "INSERT INTO notes (user_id, title, body) VALUES ($1::bigint, $2, $3)",
            [shared](const orm::Result &) { (*shared)(redirect("/notebook")); },
            onErr(shared, "/notebook"), uid, title, body);
    }, {Post});

    // ---------- Study groups ----------
    app().registerHandler("/groups", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en"; std::string uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT g.id, g.name, (SELECT COUNT(*) FROM group_members m WHERE m.group_id=g.id)::int AS members, "
            "EXISTS (SELECT 1 FROM group_members m WHERE m.group_id=g.id AND m.user_id=$1::bigint) AS joined "
            "FROM study_groups g ORDER BY g.id DESC LIMIT 50",
            [shared, ctx, lang, ar, uid](const orm::Result &r) {
                app().getDbClient()->execSqlAsync(
                    "SELECT gm.body, u.full_name, g.name AS gname FROM group_messages gm "
                    "JOIN users u ON u.id=gm.user_id JOIN study_groups g ON g.id=gm.group_id "
                    "WHERE EXISTS (SELECT 1 FROM group_members m WHERE m.group_id=gm.group_id AND m.user_id=$1::bigint) "
                    "ORDER BY gm.id DESC LIMIT 30",
                    [shared, ctx, lang, ar, r](const orm::Result &mr) {
                        std::string b = "<main class=\"wrap\"><h1>" + T(ar, "مجموعات الدراسة", "Study groups") + "</h1>"
                            "<div class=\"panel\"><form method=\"post\" action=\"/groups/create\" class=\"stack\">"
                            "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                            "<label>" + T(ar, "اسم مجموعة جديدة", "New group name") + "<input name=\"name\" maxlength=\"120\" required></label>"
                            "<button class=\"btn\" type=\"submit\">" + T(ar, "أنشئ", "Create") + "</button></form></div>";
                        if (r.empty()) b += "<div class=\"panel\">" + T(ar, "لا مجموعات بعد. أنشئ أول مجموعة.", "No groups yet. Create the first.") + "</div>";
                        for (const auto &row : r) {
                            bool joined = row["joined"].as<bool>();
                            std::string gid = std::to_string(row["id"].as<int64_t>());
                            b += "<div class=\"qcard\"><strong>" + eq::esc(row["name"].as<std::string>()) + "</strong> "
                                 "<span class=\"badge\">" + std::to_string(row["members"].as<int>()) + " " + T(ar, "أعضاء", "members") + "</span> ";
                            if (!joined)
                                b += "<form class=\"inline\" method=\"post\" action=\"/groups/join\">"
                                     "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                                     "<input type=\"hidden\" name=\"id\" value=\"" + gid + "\">"
                                     "<button class=\"btn small\" type=\"submit\">" + T(ar, "انضم", "Join") + "</button></form>";
                            else
                                b += "<form method=\"post\" action=\"/groups/message\" class=\"stack\">"
                                     "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                                     "<input type=\"hidden\" name=\"id\" value=\"" + gid + "\">"
                                     "<label>" + T(ar, "رسالة للمجموعة", "Message the group") + "<input name=\"body\" maxlength=\"1000\" required></label>"
                                     "<button class=\"btn small\" type=\"submit\">" + T(ar, "أرسل", "Send") + "</button></form>";
                            b += "</div>";
                        }
                        b += "<h2>" + T(ar, "أحدث رسائل مجموعاتي", "Latest messages in my groups") + "</h2>";
                        if (mr.empty()) b += "<p class=\"muted\">" + T(ar, "لا رسائل بعد.", "No messages yet.") + "</p>";
                        for (const auto &m : mr)
                            b += "<div class=\"bubble\"><div class=\"who\">" + eq::esc(m["full_name"].as<std::string>()) +
                                 " · " + eq::esc(m["gname"].as<std::string>()) + "</div>" + eq::esc(m["body"].as<std::string>()) + "</div>";
                        b += "</main>";
                        (*shared)(htmlResp(lang, eq::layout(ctx, T(ar, "مجموعات الدراسة", "Groups"), b)));
                    }, onErr(shared, "/student"), std::string(uid));
            }, onErr(shared, "/student"), uid);
    }, {Get});

    app().registerHandler("/groups/create", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/groups")) return;
        std::string name = eq::trim(req->getParameter("name"));
        if (name.empty() || name.size() > 120) { cb(redirect("/groups")); return; }
        std::string uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "WITH g AS (INSERT INTO study_groups (name, owner_id) VALUES ($2, $1::bigint) RETURNING id) "
            "INSERT INTO group_members (group_id, user_id) SELECT id, $1::bigint FROM g",
            [shared](const orm::Result &) { (*shared)(redirect("/groups")); },
            onErr(shared, "/groups"), uid, name);
    }, {Post});

    app().registerHandler("/groups/join", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/groups")) return;
        long long id = 0;
        if (!eq::parseId(req->getParameter("id"), id)) { cb(redirect("/groups")); return; }
        std::string uid = std::to_string(u.id), gid = std::to_string(id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "INSERT INTO group_members (group_id, user_id) VALUES ($2::bigint, $1::bigint) ON CONFLICT DO NOTHING",
            [shared](const orm::Result &) { (*shared)(redirect("/groups")); },
            onErr(shared, "/groups"), uid, gid);
    }, {Post});

    app().registerHandler("/groups/message", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/groups")) return;
        long long id = 0;
        std::string body = eq::trim(req->getParameter("body"));
        if (!eq::parseId(req->getParameter("id"), id) || body.empty() || body.size() > 1000) { cb(redirect("/groups")); return; }
        std::string uid = std::to_string(u.id), gid = std::to_string(id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "INSERT INTO group_messages (group_id, user_id, body) SELECT $2::bigint, $1::bigint, $3 "
            "WHERE EXISTS (SELECT 1 FROM group_members WHERE group_id=$2::bigint AND user_id=$1::bigint)",
            [shared](const orm::Result &) { (*shared)(redirect("/groups")); },
            onErr(shared, "/groups"), uid, gid, body);
    }, {Post});

    // ---------- Career bridge + challenges + knowledge graph (one aggregate page each) ----------
    app().registerHandler("/career", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en"; std::string uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT (SELECT COUNT(*) FROM enrollments WHERE student_id=$1::bigint)::int AS courses, "
            "(SELECT COALESCE(SUM(xp),0) FROM xp_events WHERE user_id=$1::bigint)::int AS xp, "
            "(SELECT COUNT(*) FROM study_tasks WHERE user_id=$1::bigint AND status='done')::int AS done_tasks, "
            "(SELECT COALESCE(SUM(reps),0) FROM revision_cards WHERE user_id=$1::bigint)::int AS reps, "
            "COALESCE((SELECT AVG(total/NULLIF(max_total,0)*100) FROM v_submission_totals "
            "WHERE student_id=$1::bigint AND pending=0 AND max_total>0),0)::float8 AS avg_pct",
            [shared, ctx, lang, ar](const orm::Result &r) {
                int courses = r[0]["courses"].as<int>(), xp = r[0]["xp"].as<int>();
                int done = r[0]["done_tasks"].as<int>(), reps = r[0]["reps"].as<int>();
                double avg = r[0]["avg_pct"].as<double>();
                std::string b = "<main class=\"wrap\"><h1>" + T(ar, "مهاراتي والمسار المهني", "Skills and career") + "</h1>"
                    "<p class=\"muted\">" + T(ar, "مهارات موثقة من نشاطك داخل المنصة فقط، واقتراحات إرشادية لا وعود توظيف.",
                    "Skills evidenced by your platform activity only; suggestions are guidance, not job promises.") + "</p>"
                    "<div class=\"cards kpis\">"
                    "<div class=\"card kpi\"><div class=\"kpi-v\">" + std::to_string(courses) + "</div><div class=\"kpi-l\">" + T(ar, "مقررات", "Courses") + "</div></div>"
                    "<div class=\"card kpi\"><div class=\"kpi-v\">" + std::to_string(xp) + "</div><div class=\"kpi-l\">XP</div></div>"
                    "<div class=\"card kpi\"><div class=\"kpi-v\">" + std::to_string(done) + "</div><div class=\"kpi-l\">" + T(ar, "مهام منجزة", "Tasks done") + "</div></div>"
                    "<div class=\"card kpi\"><div class=\"kpi-v\">" + std::to_string(reps) + "</div><div class=\"kpi-l\">" + T(ar, "مراجعات", "Reviews") + "</div></div></div>"
                    "<div class=\"panel\"><h2>" + T(ar, "خطوات مقترحة", "Suggested next steps") + "</h2><ul>";
                if (avg > 0 && avg < 70) b += "<li>" + T(ar, "ارفع متوسطك فوق ٧٠٪ بمراجعة الأخطاء قبل التقديم على تدريب.", "Raise your average above 70% by reviewing mistakes before applying for internships.") + "</li>";
                if (done < 5) b += "<li>" + T(ar, "أنجز ٥ مهام مخطط لبناء عادة موثقة.", "Complete 5 planner tasks to build a documented habit.") + "</li>";
                if (reps < 20) b += "<li>" + T(ar, "أكمل ٢٠ مراجعة متباعدة لتثبيت الأساسيات.", "Complete 20 spaced reviews to consolidate fundamentals.") + "</li>";
                b += "<li>" + T(ar, "وثّق مشروعًا من مقرراتك واعرضه في ملف أعمالك.", "Document a project from your courses for your portfolio.") + "</li>"
                     "</ul></div></main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar, "المسار المهني", "Career"), b)));
            }, onErr(shared, "/student"), uid);
    }, {Get});

    app().registerHandler("/challenges", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en"; std::string uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT (SELECT COUNT(*) FROM study_tasks WHERE user_id=$1::bigint AND status='done' "
            "AND completed_at>=date_trunc('week',now()))::int AS tasks, "
            "(SELECT COUNT(*) FROM study_sessions WHERE user_id=$1::bigint AND finished_at>=date_trunc('week',now()))::int AS sessions, "
            "(SELECT COALESCE(SUM(xp),0) FROM xp_events WHERE user_id=$1::bigint AND created_at>=date_trunc('week',now()))::int AS xp",
            [shared, ctx, lang, ar](const orm::Result &r) {
                auto bar = [](int v, int target) {
                    int pct = target ? std::min(100, v * 100 / target) : 0;
                    return "<div style=\"background:var(--brand-soft);border-radius:8px;height:12px\">"
                           "<div style=\"background:var(--accent);height:12px;border-radius:8px;width:" +
                           std::to_string(pct) + "%\"></div></div><p class=\"muted\">" +
                           std::to_string(v) + " / " + std::to_string(target) + "</p>";
                };
                std::string b = "<main class=\"wrap\"><h1>" + T(ar, "تحديات الأسبوع", "Weekly challenges") + "</h1>"
                    "<div class=\"qcard\"><h3>" + T(ar, "أنجز ٥ مهام", "Finish 5 tasks") + "</h3>" + bar(r[0]["tasks"].as<int>(), 5) + "</div>"
                    "<div class=\"qcard\"><h3>" + T(ar, "٣ جلسات دراسة موثقة", "3 verified study sessions") + "</h3>" + bar(r[0]["sessions"].as<int>(), 3) + "</div>"
                    "<div class=\"qcard\"><h3>" + T(ar, "اجمع ١٠٠ XP", "Earn 100 XP") + "</h3>" + bar(r[0]["xp"].as<int>(), 100) + "</div>"
                    "<p class=\"muted\">" + T(ar, "التقدم من نشاطك الحقيقي هذا الأسبوع فقط.", "Progress from your real activity this week only.") + "</p></main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar, "التحديات", "Challenges"), b)));
            }, onErr(shared, "/student"), uid);
    }, {Get});

    app().registerHandler("/graph", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en"; std::string uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT c.title_ar, c.title_en, "
            "(SELECT COUNT(*) FROM assessments a WHERE a.course_id=c.id)::int AS exams, "
            "(SELECT COALESCE(SUM(x.xp),0) FROM xp_events x WHERE x.user_id=$1::bigint AND x.course_id=c.id)::int AS xp "
            "FROM enrollments e JOIN courses c ON c.id=e.course_id WHERE e.student_id=$1::bigint ORDER BY c.id",
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar, "خريطة معرفتي", "My knowledge map") + "</h1>"
                    "<p class=\"muted\">" + T(ar, "مقرراتك واختباراتها ونقاطك فيها. حجم النمو من XP الموثق.",
                    "Your courses, their exams and your XP in each. Growth from verified XP.") + "</p>";
                if (r.empty()) b += "<div class=\"panel\">" + T(ar, "سجّل في مقرر أولًا.", "Enrol in a course first.") + "</div>";
                for (const auto &row : r) {
                    int xp = row["xp"].as<int>();
                    b += "<div class=\"qcard\"><strong>🌿 " + eq::esc(ar ? row["title_ar"].as<std::string>() : row["title_en"].as<std::string>()) +
                         "</strong> <span class=\"badge\">" + std::to_string(row["exams"].as<int>()) + " " + T(ar, "اختبارات", "exams") + "</span>"
                         " <span class=\"badge ok\">" + std::to_string(xp) + " XP · " + T(ar, "مرحلة الشجرة ", "tree stage ") +
                         std::to_string(eq::stageFor(xp)) + "</span></div>";
                }
                b += "</main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar, "خريطة معرفتي", "Knowledge map"), b)));
            }, onErr(shared, "/student"), uid);
    }, {Get});
}
