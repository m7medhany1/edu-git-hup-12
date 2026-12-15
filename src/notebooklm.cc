// NotebookLM-style: answers grounded only in the student's own notes.
#include <drogon/drogon.h>
#include <string>
#include <vector>
#include "ai.h"
#include "routes.h"
#include "routes_util.h"
#include "web.h"
using namespace ru;

static std::string askForm(const std::string &csrf, bool ar, const std::string &q) {
    return "<div class=\"panel\"><form method=\"post\" action=\"/notebooklm/ask\" class=\"stack\">"
           "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(csrf) + "\">"
           "<label>" + (ar ? "سؤالك" : "Your question") +
           "<textarea name=\"q\" maxlength=\"500\" rows=\"3\" required>" + eq::esc(q) + "</textarea></label>"
           "<button class=\"btn\" type=\"submit\">" + (ar ? "اسأل مصادري" : "Ask my sources") +
           "</button></form></div>";
}

void registerNotebookLmRoutes() {
    app().registerHandler("/notebooklm", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en";
        auto shared = std::make_shared<Cb>(std::move(cb));
        app().getDbClient()->execSqlAsync(
            "SELECT title FROM notes WHERE user_id=$1::bigint ORDER BY id DESC LIMIT 10",
            [shared, ctx, lang, ar](const orm::Result &r) {
                std::string b = "<main class=\"wrap\"><h1>NotebookLM</h1><p class=\"muted\">" +
                    std::string(ar ? "اسأل عن ملاحظاتك؛ الإجابة من مصادرك فقط مع ذكر عنوان المصدر، ولو المعلومة مش موجودة هيقول كده."
                                   : "Ask about your notes; answers come only from your sources, citing the source title.") + "</p>";
                if (r.empty()) {
                    b += "<div class=\"panel\"><p>" + std::string(ar ? "لا توجد مصادر بعد. أضف ملاحظة أولًا من دفتري أو استورد ملفًا."
                                                                     : "No sources yet. Add a note or import a file first.") + "</p></div>";
                } else {
                    b += "<div class=\"panel\"><b>" + std::string(ar ? "مصادرك" : "Your sources") + " (" +
                         std::to_string(r.size()) + ")</b><ul>";
                    for (auto &row : r) b += "<li>" + eq::esc(row["title"].as<std::string>()) + "</li>";
                    b += "</ul></div>";
                }
                b += askForm(ctx.csrf, ar, "");
                b += "<div class=\"panel\"><b>" + std::string(ar ? "أدوات المصادر" : "Source tools") + "</b>"
                     "<form method=\"post\" action=\"/notebooklm/tool\" style=\"display:inline-block;margin:6px\">"
                     "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                     "<input type=\"hidden\" name=\"mode\" value=\"summarize\">"
                     "<button class=\"btn\" type=\"submit\">" + std::string(ar ? "لخّص ملفاتي" : "Summarize my files") + "</button></form>"
                     "<form method=\"post\" action=\"/notebooklm/tool\" style=\"display:inline-block;margin:6px\">"
                     "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                     "<input type=\"hidden\" name=\"mode\" value=\"explain\">"
                     "<button class=\"btn\" type=\"submit\">" + std::string(ar ? "اشرح ملفاتي" : "Explain my files") + "</button></form>"
                     "<form method=\"post\" action=\"/notebooklm/tool\" style=\"display:inline-block;margin:6px\">"
                     "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
                     "<input type=\"hidden\" name=\"mode\" value=\"quiz\">"
                     "<button class=\"btn\" type=\"submit\">" + std::string(ar ? "أسئلة من ملفاتي" : "Quiz from my files") + "</button></form></div>";
                b += "<p><a href=\"/notebook\">" + std::string(ar ? "إضافة مصدر" : "Add a source") +
                     "</a> · <a href=\"/notebook/doc\">" + std::string(ar ? "استيراد PDF/Word" : "Import PDF/Word") +
                     "</a></p></main>";
                (*shared)(htmlResp(lang, eq::layout(ctx, "NotebookLM", b)));
            }, onErr(shared, "/notebooklm"), std::to_string(u.id));
    }, {Get});

    app().registerHandler("/notebooklm/ask", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/notebooklm")) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en";
        std::string q = eq::trim(req->getParameter("q"));
        auto shared = std::make_shared<Cb>(std::move(cb));
        auto render = [shared, ctx, lang, ar, q](const std::string &ans) {
            std::string b = "<main class=\"wrap\"><h1>NotebookLM</h1><div class=\"panel\"><p><b>" + eq::esc(q) +
                "</b></p><div style=\"white-space:pre-wrap;line-height:1.9\">" + eq::esc(ans) + "</div></div>" +
                askForm(ctx.csrf, ar, "") + "</main>";
            (*shared)(htmlResp(lang, eq::layout(ctx, "NotebookLM", b)));
        };
        if (q.empty()) { render(ar ? "اكتب سؤالًا أولًا." : "Write a question first."); return; }
        app().getDbClient()->execSqlAsync(
            "SELECT title, body FROM notes WHERE user_id=$1::bigint ORDER BY id DESC LIMIT 5",
            [render, ar, q](const orm::Result &r) {
                std::string sources;
                for (auto &row : r)
                    sources += "\n[SOURCE: " + row["title"].as<std::string>() + "]\n" +
                               eq::shorten(row["body"].as<std::string>(), 2000);
                if (sources.empty()) { render(ar ? "لا توجد مصادر بعد. أضف ملاحظة أولًا من دفتري." : "No sources yet. Add a note first."); return; }
                if (!ai::enabled()) { render(ar ? "الذكاء الاصطناعي غير مفعّل حاليًا على الخادم." : "AI is not enabled on the server."); return; }
                std::string sys = "Answer ONLY from the sources below. Cite the source title in [brackets] for every claim. "
                                  "If the answer is not in the sources, say so clearly and do not invent. "
                                  "Answer in the same language as the question, in short clear paragraphs. Sources:" + sources;
                ai::complete(sys, {{"user", q}}, 900, [render, ar](bool ok, std::string text) {
                    render(ok && !text.empty() ? text
                           : (ar ? "تعذّر الاتصال بالذكاء الاصطناعي الآن، حاول مرة أخرى بعد لحظات."
                                 : "AI request failed, please try again in a moment."));
                });
            }, onErr(shared, "/notebooklm"), std::to_string(u.id));
    }, {Post});

    app().registerHandler("/notebooklm/tool", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/notebooklm")) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en";
        std::string mode = req->getParameter("mode");
        std::string title = mode == "explain" ? (ar ? "شرح ملفاتي" : "Explain my files")
                          : mode == "quiz"    ? (ar ? "أسئلة من ملفاتي" : "Quiz from my files")
                                              : (ar ? "تلخيص ملفاتي" : "Summarize my files");
        auto shared = std::make_shared<Cb>(std::move(cb));
        auto render = [shared, ctx, lang, ar, title](const std::string &ans) {
            std::string b = "<main class=\"wrap\"><h1>NotebookLM</h1><div class=\"panel\"><p><b>" + eq::esc(title) +
                "</b></p><div style=\"white-space:pre-wrap;line-height:1.9\">" + eq::esc(ans) + "</div></div>" +
                askForm(ctx.csrf, ar, "") +
                "<p><a href=\"/notebooklm\">" + std::string(ar ? "رجوع لأدوات المصادر" : "Back to source tools") + "</a></p></main>";
            (*shared)(htmlResp(lang, eq::layout(ctx, "NotebookLM", b)));
        };
        app().getDbClient()->execSqlAsync(
            "SELECT title, body FROM notes WHERE user_id=$1::bigint ORDER BY id DESC LIMIT 5",
            [render, ar, mode](const orm::Result &r) {
                std::string sources;
                for (auto &row : r)
                    sources += "\n[SOURCE: " + row["title"].as<std::string>() + "]\n" +
                               eq::shorten(row["body"].as<std::string>(), 2500);
                if (sources.empty()) { render(ar ? "لا توجد ملفات بعد. أضف ملاحظة أو استورد ملفًا أولًا." : "No files yet. Add a note or import a file first."); return; }
                if (!ai::enabled()) { render(ar ? "الذكاء الاصطناعي غير مفعّل حاليًا على الخادم." : "AI is not enabled on the server."); return; }
                std::string task = mode == "explain"
                    ? "Explain the sources below simply, concept by concept, with a short example for each main idea. "
                    : mode == "quiz"
                    ? "Create 10 practice questions with answers from the sources below, numbered, answer after each question. "
                    : "Summarize the sources below: main idea first, then the key points as short bullets, then important terms. ";
                std::string sys = task +
                    "Use ONLY the sources. Cite the source title in [brackets] for every part. Do not invent anything not in the sources. "
                    "Write in " + std::string(ar ? "Arabic" : "English") + ", clear and organized. Sources:" + sources;
                ai::complete(sys, {{"user", ar ? "نفّذ المطلوب على مصادري" : "Do it on my sources"}}, 1400,
                    [render, ar](bool ok, std::string text) {
                        render(ok && !text.empty() ? text
                               : (ar ? "تعذّر الاتصال بالذكاء الاصطناعي الآن، حاول مرة أخرى بعد لحظات."
                                     : "AI request failed, please try again in a moment."));
                    });
            }, onErr(shared, "/notebooklm"), std::to_string(u.id));
    }, {Post});
}
