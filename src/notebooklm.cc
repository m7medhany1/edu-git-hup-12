// NotebookLM-style: answers grounded only in the student's own notes.
#include <drogon/drogon.h>
#include <string>
#include <vector>
#include "ai.h"
#include "routes.h"
#include "routes_util.h"
#include "web.h"
using namespace ru;
void registerNotebookLmRoutes() {
    app().registerHandler("/notebooklm", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en";
        std::string b = "<main class=\"wrap\"><h1>NotebookLM</h1><p class=\"muted\">" +
            std::string(ar ? "اسأل عن ملاحظاتك؛ الإجابة من مصادرك فقط مع ذكر عنوان المصدر، ولو المعلومة مش موجودة هيقول كده." :
                             "Ask about your notes; answers come only from your sources, citing the source title.") +
            "</p><div class=\"panel\"><form method=\"post\" action=\"/notebooklm/ask\" class=\"stack\">"
            "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
            "<label>" + (ar ? "سؤالك" : "Your question") + "<input name=\"q\" maxlength=\"500\" required></label>"
            "<button class=\"btn\" type=\"submit\">" + (ar ? "اسأل مصادري" : "Ask my sources") + "</button></form></div>"
            "<p><a href=\"/notebook\">" + (ar ? "إضافة مصدر" : "Add a source") + "</a> · <a href=\"/notebook/doc\">" +
            (ar ? "استيراد PDF/Word" : "Import PDF/Word") + "</a></p></main>";
        cb(htmlResp(lang, eq::layout(ctx, "NotebookLM", b)));
    }, {Get});
    app().registerHandler("/notebooklm/ask", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/notebooklm")) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en";
        std::string q = eq::trim(req->getParameter("q")), uid = std::to_string(u.id);
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT title, body FROM notes WHERE user_id=$1::bigint ORDER BY id DESC LIMIT 10",
            [shared, ctx, lang, ar, q](const orm::Result &r) {
                std::string sources;
                for (auto &row : r) sources += "\n[SOURCE: " + row["title"].as<std::string>() + "]\n" + eq::shorten(row["body"].as<std::string>(), 3000);
                auto render = [shared, ctx, lang, ar, q](const std::string &ans) {
                    std::string b = "<main class=\"wrap\"><h1>NotebookLM</h1><div class=\"panel\"><p><b>" + eq::esc(q) +
                        "</b></p><p>" + eq::esc(ans) + "</p></div><p><a href=\"/notebooklm\">" +
                        (ar ? "سؤال جديد" : "New question") + "</a></p></main>";
                    (*shared)(htmlResp(lang, eq::layout(ctx, "NotebookLM", b)));
                };
                if (sources.empty()) { render(ar ? "لا توجد مصادر بعد. أضف ملاحظة أولًا." : "No sources yet. Add a note first."); return; }
                if (!ai::enabled()) { render(ar ? "الذكاء الاصطناعي غير مفعّل حاليًا." : "AI is not enabled."); return; }
                std::string sys = "Answer ONLY from the sources below. Cite the source title in [brackets] for every claim. "
                                  "If the answer is not in the sources, say so clearly and do not invent. Sources:" + sources;
                ai::complete(sys, {{"user", q}}, 700, [render, ar](bool ok, std::string text) {
                    render(ok ? text : (ar ? "تعذّر الاتصال بالذكاء الاصطناعي." : "AI request failed."));
                });
            }, onErr(shared, "/notebooklm"), uid);
    }, {Post});
}
