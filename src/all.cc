// Phase 8: goals, upcoming exams, pomodoro, group reports, knowledge topics,
// notebook document import (browser-side extraction) + note search, socratic tutor.
#include <drogon/drogon.h>
#include <string>
#include "routes.h"
#include "routes_util.h"
#include "security.h"
#include "web.h"
using namespace ru;
namespace { std::string T(bool ar, const char *a, const char *e) { return ar ? a : e; } }

void registerAllRoutes() {
    app().registerHandler("/goals", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT (SELECT string_agg(title || '|' || COALESCE(target_date::text,'') || '|' || done::text, E'\\n' ORDER BY id DESC)"
            "        FROM student_goals WHERE user_id=$1::bigint) AS goals,"
            " (SELECT string_agg(a.title || '|' || COALESCE(a.closes_at::date::text,''), E'\\n' ORDER BY a.closes_at)"
            "        FROM assessments a JOIN enrollments e ON e.course_id=a.course_id AND e.student_id=$1::bigint"
            "        WHERE a.published AND (a.closes_at IS NULL OR a.closes_at>now())) AS exams",
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar,"أهدافي وامتحاناتي القادمة","My goals & upcoming exams") + "</h1>"
                    "<div class=\"panel\"><form method=\"post\" action=\"/goals/add\" class=\"stack\">"
                    "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                    "<label>" + T(ar,"هدف جديد","New goal") + "<input name=\"title\" maxlength=\"200\" required></label>"
                    "<label>" + T(ar,"التاريخ المستهدف","Target date") + "<input type=\"date\" name=\"target_date\"></label>"
                    "<button class=\"btn\" type=\"submit\">" + T(ar,"أضف الهدف","Add goal") + "</button></form></div><h2>" +
                    T(ar,"أهدافي","My goals") + "</h2>";
                if (r[0]["goals"].isNull()) b += "<div class=\"panel\">" + T(ar,"لا أهداف بعد.","No goals yet.") + "</div>";
                else for (auto &line : splitLines(r[0]["goals"].as<std::string>())) b += "<div class=\"qcard\">" + eq::esc(line) + "</div>";
                b += "<h2>" + T(ar,"امتحانات منشورة قادمة في مقرراتي","Upcoming published exams in my courses") + "</h2>";
                if (r[0]["exams"].isNull()) b += "<div class=\"panel\">" + T(ar,"لا امتحانات قادمة.","No upcoming exams.") + "</div>";
                else for (auto &line : splitLines(r[0]["exams"].as<std::string>())) b += "<div class=\"qcard\">" + eq::esc(line) + "</div>";
                b += "</main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"أهدافي","Goals"), b)));
            }, onErr(shared, "/student"), std::to_string(u.id));
    }, {Get});

    app().registerHandler("/goals/add", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/goals")) return;
        std::string title = eq::trim(req->getParameter("title")), date = req->getParameter("target_date");
        if (title.empty() || title.size() > 200) { cb(redirect("/goals")); return; }
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "INSERT INTO student_goals(user_id,title,target_date) VALUES($1::bigint,$2::text,NULLIF($3::text,'')::date)",
            [shared](const orm::Result &) { (*shared)(redirect("/goals")); },
            onErr(shared, "/goals"), std::to_string(u.id), title, date);
    }, {Post});

    app().registerHandler("/timer", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        std::string b = "<main class=\"wrap\"><h1>" + T(ar,"مؤقّت بومودورو","Pomodoro timer") + "</h1><p class=\"muted\">" +
            T(ar,"ابدأ جلسة موثقة من EduForest عشان وقتك يتحسب XP من الخادم، واستخدم المؤقّت ده للتركيز.",
              "Start a verified session in EduForest so the server counts your XP; use this timer to focus.") +
            "</p><div class=\"panel\"><h2 id=\"clock\">25:00</h2>"
            "<button class=\"btn\" onclick=\"startT()\">" + T(ar,"ابدأ ٢٥ دقيقة","Start 25 min") + "</button> "
            "<button class=\"btn ghost\" onclick=\"resetT()\">" + T(ar,"تصفير","Reset") + "</button> "
            "<a class=\"btn ghost\" href=\"/forest\">EduForest</a></div>"
            "<script>var left=1500,timer=null;function show(){var m=Math.floor(left/60),s=left%60;"
            "document.getElementById('clock').textContent=(m<10?'0':'')+m+':'+(s<10?'0':'')+s;}"
            "function startT(){if(timer)return;timer=setInterval(function(){if(left>0){left--;show();}"
            "else{clearInterval(timer);timer=null;alert('Done');}},1000);}"
            "function resetT(){clearInterval(timer);timer=null;left=1500;show();}show();</script></main>";
        cb(htmlResp(lang, eq::layout(ctx, T(ar,"المؤقّت","Timer"), b)));
    }, {Get});

    app().registerHandler("/groups/report", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/groups")) return;
        long long gid = 0; std::string reason = eq::trim(req->getParameter("reason"));
        if (!eq::parseId(req->getParameter("group_id"), gid) || reason.empty() || reason.size() > 500) { cb(redirect("/groups")); return; }
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "INSERT INTO group_reports(group_id,reporter_id,reason) SELECT $1::bigint,$2::bigint,$3::text"
            " WHERE EXISTS(SELECT 1 FROM group_members WHERE group_id=$1::bigint AND user_id=$2::bigint)",
            [shared](const orm::Result &) { (*shared)(redirect("/groups")); },
            onErr(shared, "/groups"), std::to_string(gid), std::to_string(u.id), reason);
    }, {Post});

    app().registerHandler("/knowledge", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT c.title_ar, c.title_en, t.title, COALESCE(p.title,'') AS prereq"
            " FROM topics t JOIN courses c ON c.id=t.course_id"
            " JOIN enrollments e ON e.course_id=c.id AND e.student_id=$1::bigint"
            " LEFT JOIN topics p ON p.id=t.prereq_id ORDER BY c.id, t.id",
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar,"خريطة المعرفة","Knowledge graph") + "</h1><p class=\"muted\">" +
                    T(ar,"موضوعات مقرراتك ومتطلباتها السابقة كما يعرّفها المدرس. لو فارغة، لسه ما اتعرّفتش موضوعات.",
                      "Topics in your courses with prerequisites as defined by the teacher. Empty means no topics defined yet.") + "</p>";
                if (r.empty()) b += "<div class=\"panel\">" + T(ar,"لا موضوعات معرّفة بعد. شوف إتقانك بالاختبارات:","No topics defined yet. See mastery by assessment:") +
                                    " <a href=\"/topics\">/topics</a></div>";
                for (const auto &row : r)
                    b += "<div class=\"qcard\"><h3>" + eq::esc(row["title"].as<std::string>()) + "</h3><p class=\"muted\">" +
                         eq::esc(ar ? row["title_ar"].as<std::string>() : row["title_en"].as<std::string>()) +
                         (row["prereq"].as<std::string>().empty() ? "" : " ← " + eq::esc(row["prereq"].as<std::string>())) + "</p></div>";
                b += "</main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"خريطة المعرفة","Knowledge"), b)));
            }, onErr(shared, "/student"), std::to_string(u.id));
    }, {Get});

    app().registerHandler("/notebook/search", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        std::string q = eq::trim(req->getParameter("q"));
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT title, body FROM notes WHERE user_id=$1::bigint AND ($2::text='' OR body ILIKE '%'||$2::text||'%' OR title ILIKE '%'||$2::text||'%')"
            " ORDER BY id DESC LIMIT 10",
            [shared, ctx, lang, ar, q](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>" + T(ar,"اسأل دفترك","Ask your notebook") + "</h1><p class=\"muted\">" +
                    T(ar,"بحث في ملاحظاتك نفسها؛ النتائج من نصك حرفيًا، بلا إجابات مخترعة.",
                      "Search inside your own notes; results are verbatim from your text, nothing invented.") + "</p>"
                    "<div class=\"panel\"><form method=\"get\" action=\"/notebook/search\" class=\"stack\">"
                    "<label>" + T(ar,"كلمة أو سؤال","Keyword or question") + "<input name=\"q\" maxlength=\"200\" value=\"" + eq::esc(q) + "\"></label>"
                    "<button class=\"btn\" type=\"submit\">" + T(ar,"ابحث","Search") + "</button></form></div>";
                if (!q.empty() && r.empty()) b += "<div class=\"panel\">" + T(ar,"لا نتائج في دفترك.","No matches in your notebook.") + "</div>";
                for (const auto &row : r)
                    b += "<div class=\"qcard\"><h3>" + eq::esc(row["title"].as<std::string>()) + "</h3><p>" +
                         eq::esc(eq::shorten(row["body"].as<std::string>(), 600)) + "</p></div>";
                b += "</main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, T(ar,"اسأل دفترك","Notebook search"), b)));
            }, onErr(shared, "/notebook"), std::to_string(u.id), q);
    }, {Get});

    app().registerHandler("/notebook/doc", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u); const bool ar = lang != "en";
        std::string b = "<main class=\"wrap\"><h1>" + T(ar,"استيراد مستند","Import document") + "</h1><p class=\"muted\">" +
            T(ar,"DOCX وPDF وTXT تُستخرج في متصفحك (أفضل جهد؛ PDF الممسوح ضوئيًا لن يعمل). راجع النص قبل الحفظ.",
              "DOCX, PDF and TXT are extracted in your browser (best effort; scanned PDFs will not work). Review the text before saving.") +
            "</p><div class=\"panel\"><form method=\"post\" action=\"/notebook/add\" class=\"stack\">"
            "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
            "<label>" + T(ar,"الملف","File") + "<input type=\"file\" id=\"f\" accept=\".txt,.md,.docx,.pdf\"></label>"
            "<label>" + T(ar,"العنوان","Title") + "<input name=\"title\" id=\"t\" maxlength=\"200\" required></label>"
            "<label>" + T(ar,"النص المستخرج","Extracted text") + "<textarea name=\"body\" id=\"body\" rows=\"10\" maxlength=\"20000\" required></textarea></label>"
            "<button class=\"btn\" type=\"submit\">" + T(ar,"احفظ وحلّل","Save and analyse") + "</button></form></div>"
            "<script src=\"https://cdnjs.cloudflare.com/ajax/libs/pdf.js/3.11.174/pdf.min.js\"></script>"
            "<script>if(window.pdfjsLib)pdfjsLib.GlobalWorkerOptions.workerSrc=\"https://cdnjs.cloudflare.com/ajax/libs/pdf.js/3.11.174/pdf.worker.min.js\";</script>"
            "<p class=\"muted\" id=\"status\"></p><script>"

            "async function unzipText(buf,name){var v=new DataView(buf),u=new Uint8Array(buf);"
            "for(var i=0;i<u.length-30;i++){if(v.getUint32(i,true)!==0x04034b50)continue;"
            "var method=v.getUint16(i+8,true),csize=v.getUint32(i+18,true),nlen=v.getUint16(i+26,true),elen=v.getUint16(i+28,true);"
            "var fname=new TextDecoder().decode(u.slice(i+30,i+30+nlen));var start=i+30+nlen+elen;"
            "if(fname===name){var data=u.slice(start,start+csize);"
            "if(method===0)return new TextDecoder().decode(data);"
            "var ds=new DecompressionStream('deflate-raw');"
            "var out=await new Response(new Blob([data]).stream().pipeThrough(ds)).arrayBuffer();"
            "return new TextDecoder().decode(out);}}return '';}"
            "document.getElementById('f').addEventListener('change',async function(e){var file=e.target.files[0];if(!file)return;"
            "document.getElementById('t').value=file.name.replace(/\\.[^.]+$/,'');var buf=await file.arrayBuffer();var text='';"
            "if(/\\.docx$/i.test(file.name)){var xml=await unzipText(buf,'word/document.xml');"
            "text=xml.replace(/<w:p[ >]/g,'\\n').replace(/<[^>]+>/g,'');}"
            "else if(/\\.pdf$/i.test(file.name)){var st=document.getElementById('status');st.textContent='جارٍ استخراج نص PDF...';try{var pdf=await pdfjsLib.getDocument({data:buf}).promise;var pages=[];for(var pg=1;pg<=pdf.numPages;pg++){var page=await pdf.getPage(pg);var tc=await page.getTextContent();pages.push('[صفحة '+pg+'] '+tc.items.map(function(it){return it.str;}).join(' '));st.textContent='استُخرجت '+pg+' من '+pdf.numPages+' صفحة';}text=pages.join('\\n\\n');st.textContent=text.trim().length<200?'تنبيه: النص المستخرج قصير جدًا، الملف غالبًا ممسوح ضوئيًا (صور) ولن يصلح مصدرًا.':'تم الاستخراج: '+pdf.numPages+' صفحة، '+text.length+' حرف. راجع النص ثم احفظ.';}catch(err){st.textContent='تعذّر قراءة PDF: '+err.message;}}"
            "else text=new TextDecoder().decode(buf);"
            "document.getElementById('body').value=text.slice(0,20000);});"
            "</script></main>";
        cb(htmlResp(lang, eq::layout(ctx, T(ar,"استيراد مستند","Import document"), b)));
    }, {Get});

    app().registerHandler("/tutor/ask", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/tutor")) return;
        std::string q = eq::trim(req->getParameter("message"));
        if (q.empty() || q.size() > 1500) { cb(redirect("/tutor")); return; }
        // Socratic wrapper: the assistant is asked to hint and question, not answer.
        std::string wrapped = "You are a Socratic tutor. Do NOT give the final answer directly. "
            "Ask one guiding question, give a small hint, and let the student try. Student question: " + q;
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "WITH c AS (SELECT id FROM ai_chats WHERE user_id=$1::bigint ORDER BY id DESC LIMIT 1),"
            " n AS (INSERT INTO ai_chats(user_id) SELECT $1::bigint WHERE NOT EXISTS(SELECT 1 FROM c) RETURNING id)"
            " SELECT id FROM c UNION ALL SELECT id FROM n",
            [shared, wrapped](const orm::Result &cr) {
                if (cr.empty()) { (*shared)(redirect("/tutor")); return; }
                std::string cid = std::to_string(cr[0]["id"].as<int64_t>());
                app().getDbClient()->execSqlAsync(
                    "INSERT INTO ai_messages(chat_id,sender,content) VALUES($1::bigint,'user',$2::text)",
                    [shared](const orm::Result &) { (*shared)(redirect("/assistant")); },
                    onErr(shared, "/tutor"), cid, wrapped);
            }, onErr(shared, "/tutor"), std::to_string(u.id));
    }, {Post});
}
