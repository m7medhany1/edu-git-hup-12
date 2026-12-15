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
                b += "<p><a class=\"btn\" href=\"/notebooklm/upload\">" + std::string(ar ? "ارفع ملفًا دون حفظه" : "Upload a file without saving it") + "</a></p>"
                "<p><a href=\"/notebook\">" + std::string(ar ? "إضافة مصدر" : "Add a source") +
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

    // Ephemeral upload: text is extracted in the browser, sent once for
    // analysis, and never stored in the database or on disk.
    app().registerHandler("/notebooklm/upload", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guard(req, cb, u, kStudent)) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en";
        std::string b = "<main class=\"wrap\"><h1>" + std::string(ar ? "ارفع ملفًا دون حفظه" : "Upload without saving") + "</h1>"
            "<p class=\"muted\">" + std::string(ar ? "النص يُستخرج في متصفحك ويُرسل مرة واحدة للتلخيص أو الشرح، ولا يُحفظ في الموقع ولا في قاعدة البيانات."
                                                   : "Text is extracted in your browser and sent once for analysis; it is not saved on the site or in the database.") + "</p>"
            "<div class=\"panel\"><form method=\"post\" action=\"/notebooklm/ephemeral\" class=\"stack\">"
            "<input type=\"hidden\" name=\"csrf\" value=\"" + eq::esc(ctx.csrf) + "\">"
            "<label>" + std::string(ar ? "الملف (PDF أو Word أو TXT)" : "File (PDF, Word or TXT)") +
            "<input type=\"file\" id=\"f\" accept=\".txt,.md,.docx,.pdf\"></label>"
            "<p class=\"muted\" id=\"status\"></p>"
            "<textarea name=\"body\" id=\"body\" rows=\"6\" maxlength=\"30000\" required placeholder=\"" +
            std::string(ar ? "النص المستخرج سيظهر هنا — راجعه قبل الإرسال" : "Extracted text appears here — review before sending") + "\"></textarea>"
            "<label>" + std::string(ar ? "سؤال اختياري عن الملف" : "Optional question about the file") +
            "<input name=\"q\" maxlength=\"500\"></label>"
            "<div>"
            "<button class=\"btn\" name=\"mode\" value=\"summarize\" type=\"submit\">" + std::string(ar ? "لخّص" : "Summarize") + "</button> "
            "<button class=\"btn\" name=\"mode\" value=\"explain\" type=\"submit\">" + std::string(ar ? "اشرح" : "Explain") + "</button> "
            "<button class=\"btn\" name=\"mode\" value=\"quiz\" type=\"submit\">" + std::string(ar ? "أسئلة" : "Quiz") + "</button> "
            "<button class=\"btn ghost\" name=\"mode\" value=\"ask\" type=\"submit\">" + std::string(ar ? "اسأل" : "Ask") + "</button>"
            "</div></form></div>"
            "<script src=\"https://cdnjs.cloudflare.com/ajax/libs/pdf.js/3.11.174/pdf.min.js\"></script>"
            "<script>if(window.pdfjsLib)pdfjsLib.GlobalWorkerOptions.workerSrc=\"https://cdnjs.cloudflare.com/ajax/libs/pdf.js/3.11.174/pdf.worker.min.js\";</script>"
            "<script>"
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
            "var st=document.getElementById('status');var buf=await file.arrayBuffer();var text='';"
            "try{"
            "if(/\\.docx$/i.test(file.name)){var xml=await unzipText(buf,'word/document.xml');"
            "text=xml.replace(/<w:p[ >]/g,'\\n').replace(/<[^>]+>/g,'');}"
            "else if(/\\.pdf$/i.test(file.name)){st.textContent='جارٍ استخراج نص PDF...';"
            "var pdf=await pdfjsLib.getDocument({data:buf}).promise;var pages=[];"
            "for(var pg=1;pg<=pdf.numPages;pg++){var page=await pdf.getPage(pg);var tc=await page.getTextContent();"
            "pages.push('[صفحة '+pg+'] '+tc.items.map(function(it){return it.str;}).join(' '));"
            "st.textContent='استُخرجت '+pg+' من '+pdf.numPages+' صفحة';}"
            "text=pages.join('\\n\\n');}"
            "else text=new TextDecoder().decode(buf);"
            "document.getElementById('body').value=text.slice(0,30000);"
            "st.textContent=text.trim().length<200?'تنبيه: النص قصير جدًا، الملف غالبًا صور ممسوحة.':"
            "'تم الاستخراج: '+text.length+' حرف. لن يُحفظ أي شيء — اختر لخّص أو اشرح.';"
            "}catch(err){st.textContent='تعذّر قراءة الملف: '+err.message;}});"
            "</script></main>";
        cb(htmlResp(lang, eq::layout(ctx, "NotebookLM", b)));
    }, {Get});

    app().registerHandler("/notebooklm/ephemeral", [](const HttpRequestPtr &req, Cb &&cb) {
        Auth u; if (!guardPost(req, cb, u, kStudent, "/notebooklm/upload")) return;
        auto lang = detectLang(req); auto ctx = makeCtx(req, lang, u);
        const bool ar = lang != "en";
        std::string mode = req->getParameter("mode");
        std::string q = eq::trim(req->getParameter("q"));
        std::string body = eq::trim(req->getParameter("body"));
        auto shared = std::make_shared<Cb>(std::move(cb));
        auto render = [shared, ctx, lang, ar](const std::string &ans) {
            std::string b = "<main class=\"wrap\"><h1>NotebookLM</h1><div class=\"panel\">"
                "<div style=\"white-space:pre-wrap;line-height:1.9\">" + eq::esc(ans) + "</div></div>"
                "<p class=\"muted\">" + std::string(ar ? "لم يُحفظ الملف ولا نصه في الموقع." : "The file and its text were not saved.") + "</p>"
                "<p><a class=\"btn\" href=\"/notebooklm/upload\">" + std::string(ar ? "ملف آخر" : "Another file") + "</a></p></main>";
            (*shared)(htmlResp(lang, eq::layout(ctx, "NotebookLM", b)));
        };
        if (body.size() < 50) { render(ar ? "النص قصير جدًا أو لم يُستخرج. ارفع ملفًا فيه نص فعلي." : "Text is too short or was not extracted."); return; }
        if (!ai::enabled()) { render(ar ? "الذكاء الاصطناعي غير مفعّل حاليًا على الخادم." : "AI is not enabled on the server."); return; }
        std::string task = mode == "explain"
            ? "Explain the document below simply, concept by concept, with a short example for each main idea. "
            : mode == "quiz"
            ? "Create 10 practice questions with answers from the document below, numbered, answer after each question. "
            : mode == "ask"
            ? "Answer this question using ONLY the document below; if not in it, say so clearly. Question: " + q + " "
            : "Summarize the document below: main idea first, then key points as short bullets, then important terms. ";
        std::string sys = task + "Use ONLY the document. Cite page numbers like [صفحة 3] when present. Do not invent. "
                          "Write in " + std::string(ar ? "Arabic" : "English") + ", clear and organized. Document:\n" +
                          eq::shorten(body, 12000);
        ai::complete(sys, {{"user", ar ? "نفّذ المطلوب على المستند" : "Do it on the document"}}, 1400,
            [render, ar](bool ok, std::string text) {
                render(ok && !text.empty() ? text
                       : (ar ? "تعذّر الاتصال بالذكاء الاصطناعي الآن، حاول مرة أخرى بعد لحظات."
                             : "AI request failed, please try again in a moment."));
            });
    }, {Post});
}
