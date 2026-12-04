// Quality dashboard pages. No Drogon dependency.
#pragma once
#include "pages.h"
#include "quality_logic.h"

namespace eq {

struct QualityRow {
    long long assessmentId = 0, nSub = 0, nGraded = 0;
    std::string title, code, course;
    bool hasAvg = false, hasPass = false;
    double avg = 0, pass = 0;
};
struct ItemRow {
    long long qid = 0, n = 0;
    int number = 0;
    std::string body, type;
    bool hasDiff = false, hasDisc = false;
    double diff = 0, disc = 0;
    std::vector<std::string> flags;
};
struct SnapRow {
    std::string at;
    bool hasAvg = false, hasPass = false;
    double avg = 0, pass = 0, nGraded = 0;
};
struct InsightRow {
    std::string content, day;
};

inline std::string tr4(const std::string &lang, const std::string &key) {
    static const std::unordered_map<std::string, std::pair<std::string, std::string>> D = {
        {"quality_title", {"لوحة جودة التقييم", "Assessment quality dashboard"}},
        {"kpi_submissions", {"التسليمات (المصححة / الكل)", "Submissions (graded / all)"}},
        {"kpi_avg", {"متوسط الدرجات", "Average score"}},
        {"kpi_pass", {"نسبة النجاح (حد النجاح 50%)", "Pass rate (pass mark 50%)"}},
        {"kpi_pending", {"بانتظار المراجعة", "Waiting for review"}},
        {"kpi_dispute", {"نسبة الاعتراضات", "Dispute rate"}},
        {"kpi_ai_share", {"مقالي اعتمده الذكاء الاصطناعي", "Essays finalized by AI"}},
        {"kpi_gap", {"فرق الذكاء الاصطناعي عن المدرس", "AI vs teacher gap"}},
        {"kpi_gap_note", {"متوسط الفرق المطلق من الدرجة؛ الميل: موجب = الذكاء الاصطناعي أكرم", "mean absolute gap; bias: positive = AI more generous"}},
        {"kpi_sample", {"عينة", "sample"}},
        {"kpi_hours", {"متوسط زمن المراجعة", "Average review time"}},
        {"hours", {"ساعة", "h"}},
        {"alerts", {"تنبيهات", "Alerts"}},
        {"no_alerts", {"لا توجد تنبيهات حاليًا", "No alerts right now"}},
        {"al_backlog", {"توجد إجابات بانتظار المراجعة البشرية", "Answers are waiting for human review"}},
        {"al_high_dispute", {"أكثر من 10% من الدرجات تعرضت لاعتراض: راجع وضوح الأسئلة ومعايير التصحيح", "More than 10% of grades were disputed: check question clarity and rubrics"}},
        {"al_ai_bias", {"الذكاء الاصطناعي يميل باستمرار للتساهل أو التشدد مقارنة بالمدرسين: عدّل الحد أو راجع معايير التصحيح", "The AI is consistently more generous or stricter than teachers: adjust the threshold or the rubrics"}},
        {"al_ai_gap", {"الفرق بين درجات الذكاء الاصطناعي والمدرسين كبير: ارفع حد الثقة أو فعّل المراجعة", "Large gap between AI and teacher scores: raise the confidence threshold or review more"}},
        {"al_slow_review", {"متوسط زمن المراجعة أكثر من 3 أيام", "Average review time is above 3 days"}},
        {"al_low_pass", {"نسبة النجاح منخفضة (أقل من 40%)", "Low pass rate (below 40%)"}},
        {"per_assessment", {"الاختبارات", "Assessments"}},
        {"details", {"تفاصيل", "Details"}},
        {"q_stats", {"إحصاءات الأسئلة", "Question statistics"}},
        {"difficulty", {"نسبة الدرجة الكاملة (السهولة)", "Share of full marks (ease)"}},
        {"discrimination", {"التمييز", "Discrimination"}},
        {"n_answers", {"عدد الإجابات", "Answers"}},
        {"flags", {"ملاحظات", "Flags"}},
        {"flag_too_hard", {"صعب جدًا", "Very hard"}},
        {"flag_too_easy", {"سهل جدًا", "Very easy"}},
        {"flag_negative_discrimination", {"تمييز سالب: راجع مفتاح الإجابة", "Negative discrimination: check the key"}},
        {"flag_low_discrimination", {"تمييز ضعيف", "Weak discrimination"}},
        {"flag_small_sample", {"عينة صغيرة", "Small sample"}},
        {"legend", {"السهولة: متوسط الدرجة من الدرجة الكاملة (المعتدل بين 30% و90%). التمييز: ارتباط السؤال ببقية الاختبار (الأفضل فوق 0.2). النتائج تحت 5 إجابات غير موثوقة، وتحت 30 طالبًا تبقى تقديرية.", "Ease: average share of full marks (healthy between 30% and 90%). Discrimination: correlation of the question with the rest of the test (better above 0.2). Fewer than 5 answers is unreliable, and below 30 students results stay approximate."}},
        {"save_snapshot", {"حفظ لقطة من المؤشرات", "Save a snapshot of the metrics"}},
        {"snapshots", {"اللقطات المحفوظة", "Saved snapshots"}},
        {"snapshot_empty", {"لا توجد لقطات بعد", "No snapshots yet"}},
        {"date", {"التاريخ", "Date"}},
        {"gen_insights", {"اقتراح تحسينات", "Suggest improvements"}},
        {"insights", {"توصيات التحسين", "Improvement suggestions"}},
        {"insights_empty", {"لم تُنشأ توصيات بعد", "No suggestions yet"}},
        {"no_data", {"لا توجد بيانات كافية بعد: تظهر المؤشرات بعد أن يسلّم الطلاب ويُصحَّح عملهم", "Not enough data yet: metrics appear once students submit and their work is graded"}},
        {"kpi_sub_note", {"المؤشرات تحسب على التسليمات المصححة بالكامل فقط", "Averages use fully graded submissions only"}},
    };
    auto it = D.find(key);
    if (it == D.end()) return tr3(lang, key);
    return lang == "en" ? it->second.second : it->second.first;
}

inline std::string kpiCard(const std::string &label, const std::string &value, const std::string &note = "") {
    return "<div class=\"card kpi\"><div class=\"kpi-v\">" + value + "</div><div class=\"kpi-l\">" + label + "</div>" +
           (note.empty() ? "" : "<small class=\"muted\">" + note + "</small>") + "</div>";
}

inline std::string alertList(const PageCtx &c, const std::vector<std::string> &alerts) {
    if (alerts.empty()) return "<p class=\"muted\">" + tr4(c.lang, "no_alerts") + "</p>";
    std::string b = "<ul class=\"alerts\">";
    for (const auto &a : alerts) b += "<li class=\"alert err\" data-alert=\"" + esc(a) + "\">" + tr4(c.lang, "al_" + a) + "</li>";
    return b + "</ul>";
}

inline std::string qualityPage(const PageCtx &c, const Kpi &k, const std::vector<QualityRow> &rows, const std::string &msg) {
    std::string b = "<main class=\"wrap\"><h1>" + tr4(c.lang, "quality_title") + "</h1>" + msgBox(c.lang, msg);
    if (rows.empty()) b += "<p class=\"muted\">" + tr4(c.lang, "no_data") + "</p>";
    b += "<div class=\"cards left kpis\">";
    b += kpiCard(tr4(c.lang, "kpi_submissions"), std::to_string(k.nGraded) + " / " + std::to_string(k.nSub), tr4(c.lang, "kpi_sub_note"));
    b += kpiCard(tr4(c.lang, "kpi_avg"), k.hasAvg ? fmtPct(k.avgPct) : "-");
    b += kpiCard(tr4(c.lang, "kpi_pass"), k.hasPass ? fmtPct(k.passRate) : "-");
    b += kpiCard(tr4(c.lang, "kpi_pending"), std::to_string(k.pending));
    b += kpiCard(tr4(c.lang, "kpi_dispute"), k.nGrades > 0 ? fmtPct(static_cast<double>(k.disputed) / static_cast<double>(k.nGrades)) : "-");
    b += kpiCard(tr4(c.lang, "kpi_ai_share"), k.nEssay > 0 ? std::to_string(k.aiFinal) + " / " + std::to_string(k.nEssay) : "-");
    b += kpiCard(tr4(c.lang, "kpi_gap"), k.hasGap ? fmtPct(k.gapAbs) : "-",
                 k.hasGap ? tr4(c.lang, "kpi_sample") + " " + std::to_string(k.gapN) + " · " + tr4(c.lang, "kpi_gap_note") + " (" + fmtNum(k.gapBias * 100.0) + "%)" : "");
    b += kpiCard(tr4(c.lang, "kpi_hours"), k.hasReviewH ? fmtNum(k.reviewHours) + " " + tr4(c.lang, "hours") : "-");
    b += "</div><h2>" + tr4(c.lang, "alerts") + "</h2>" + alertList(c, kpiAlerts(k));
    b += "<h2>" + tr4(c.lang, "per_assessment") + "</h2>";
    if (!rows.empty()) {
        b += "<div class=\"scroll\"><table><thead><tr><th>" + tr3(c.lang, "course") + "</th><th>" + tr3(c.lang, "assessment") + "</th><th>" +
             tr4(c.lang, "kpi_submissions") + "</th><th>" + tr4(c.lang, "kpi_avg") + "</th><th>" + tr4(c.lang, "kpi_pass") + "</th><th></th></tr></thead><tbody>";
        for (const auto &r : rows) {
            b += "<tr><td>" + esc(r.code) + " · " + esc(r.course) + "</td><td>" + esc(r.title) + "</td><td>" + std::to_string(r.nGraded) + " / " + std::to_string(r.nSub) +
                 "</td><td>" + (r.hasAvg ? fmtPct(r.avg) : "-") + "</td><td>" + (r.hasPass ? fmtPct(r.pass) : "-") + "</td><td><a class=\"btn small\" href=\"/quality/assessment?id=" +
                 std::to_string(r.assessmentId) + "\">" + tr4(c.lang, "details") + "</a></td></tr>";
        }
        b += "</tbody></table></div>";
    }
    b += "</main>";
    return layout(c, tr4(c.lang, "quality_title"), b);
}

inline std::string assessmentQualityPage(const PageCtx &c, const QualityRow &q, const std::vector<ItemRow> &items, const std::vector<SnapRow> &snaps,
                                         const std::vector<InsightRow> &insights, const std::string &msg) {
    const std::string aid = std::to_string(q.assessmentId);
    std::string b = "<main class=\"wrap\"><h1>" + esc(q.title) + "</h1><p class=\"muted\">" + esc(q.code) + " · " + esc(q.course) + "</p>" + msgBox(c.lang, msg);
    b += "<div class=\"cards left kpis\">" + kpiCard(tr4(c.lang, "kpi_submissions"), std::to_string(q.nGraded) + " / " + std::to_string(q.nSub), tr4(c.lang, "kpi_sub_note")) +
         kpiCard(tr4(c.lang, "kpi_avg"), q.hasAvg ? fmtPct(q.avg) : "-") + kpiCard(tr4(c.lang, "kpi_pass"), q.hasPass ? fmtPct(q.pass) : "-") + "</div>";

    b += "<h2>" + tr4(c.lang, "q_stats") + "</h2>";
    if (items.empty()) b += "<p class=\"muted\">" + tr4(c.lang, "no_data") + "</p>";
    else {
        b += "<div class=\"scroll\"><table><thead><tr><th>#</th><th>" + tr3(c.lang, "question") + "</th><th>" + tr4(c.lang, "n_answers") + "</th><th>" + tr4(c.lang, "difficulty") +
             "</th><th>" + tr4(c.lang, "discrimination") + "</th><th>" + tr4(c.lang, "flags") + "</th></tr></thead><tbody>";
        for (const auto &it : items) {
            b += "<tr><td>" + std::to_string(it.number) + "</td><td>" + typeLabel(c, it.type) + ": " + esc(shorten(it.body, 70)) + "</td><td>" + std::to_string(it.n) + "</td><td>" +
                 (it.hasDiff ? fmtPct(it.diff) : "-") + "</td><td>" + (it.hasDisc ? fmtNum(it.disc) : "-") + "</td><td>";
            for (const auto &f : it.flags) b += "<span class=\"badge flag\" data-flag=\"" + esc(f) + "\">" + tr4(c.lang, "flag_" + f) + "</span> ";
            b += "</td></tr>";
        }
        b += "</tbody></table></div><p class=\"muted\"><small>" + tr4(c.lang, "legend") + "</small></p>";
    }

    b += "<h2>" + tr4(c.lang, "insights") + "</h2>";
    if (insights.empty()) b += "<p class=\"muted\">" + tr4(c.lang, "insights_empty") + "</p>";
    for (const auto &i : insights) b += "<div class=\"qcard\"><p>" + esc(i.content) + "</p><small class=\"muted\">" + esc(i.day) + "</small></div>";
    b += "<form class=\"inline\" method=\"post\" action=\"/quality/insights\">" + csrfField(c) + "<input type=\"hidden\" name=\"assessment_id\" value=\"" + aid +
         "\"><button class=\"btn\" type=\"submit\">" + tr4(c.lang, "gen_insights") + "</button></form> ";
    b += "<form class=\"inline\" method=\"post\" action=\"/quality/snapshot\">" + csrfField(c) + "<input type=\"hidden\" name=\"assessment_id\" value=\"" + aid +
         "\"><button class=\"btn ghost\" type=\"submit\">" + tr4(c.lang, "save_snapshot") + "</button></form>";

    b += "<h2>" + tr4(c.lang, "snapshots") + "</h2>";
    if (snaps.empty()) b += "<p class=\"muted\">" + tr4(c.lang, "snapshot_empty") + "</p>";
    else {
        b += "<div class=\"scroll\"><table class=\"snaps\"><thead><tr><th>" + tr4(c.lang, "date") + "</th><th>" + tr4(c.lang, "kpi_submissions") + "</th><th>" +
             tr4(c.lang, "kpi_avg") + "</th><th>" + tr4(c.lang, "kpi_pass") + "</th></tr></thead><tbody>";
        for (const auto &s : snaps)
            b += "<tr><td>" + esc(s.at) + "</td><td>" + fmtNum(s.nGraded) + "</td><td>" + (s.hasAvg ? fmtPct(s.avg) : "-") + "</td><td>" + (s.hasPass ? fmtPct(s.pass) : "-") + "</td></tr>";
        b += "</tbody></table></div>";
    }
    b += "<p><a href=\"/quality\">" + tr3(c.lang, "back") + "</a></p></main>";
    return layout(c, q.title, b);
}

}  // namespace eq
