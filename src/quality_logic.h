// Quality-analytics rules: thresholds, flags, alerts and rule-based insights. No Drogon dependency.
#pragma once
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace eq {

// Thresholds (documented in docs/QUALITY_METRICS.md)
constexpr double kPassMark = 0.5;        // a submission passes at >= 50%
constexpr long long kMinItemN = 5;       // below this, item statistics are not reliable
constexpr double kTooHard = 0.30;        // share of full marks below this => very hard
constexpr double kTooEasy = 0.90;        // above this => very easy
constexpr double kLowDisc = 0.20;        // correlation with the rest of the test below this => weak discrimination
constexpr double kDisputeAlert = 0.10;   // more than 10% of grades disputed
constexpr double kBiasAlert = 0.10;      // AI scores differ from teachers by > 10% of the marks on average (signed)
constexpr double kGapAlert = 0.20;       // mean absolute AI-teacher gap above 20% of the marks
constexpr double kSlowReviewHours = 72;  // average review turnaround above 3 days
constexpr double kLowPass = 0.40;

struct ItemStat {
    long long n = 0;
    bool hasDiff = false, hasDisc = false;
    double diff = 0, disc = 0;
};

struct Kpi {
    long long nSub = 0, nGraded = 0;
    bool hasAvg = false, hasPass = false;
    double avgPct = 0, passRate = 0;
    long long nGrades = 0, pending = 0, disputed = 0, nEssay = 0, aiScored = 0, aiFinal = 0, gapN = 0;
    double gapAbs = 0, gapBias = 0;
    bool hasGap = false, hasReviewH = false;
    double reviewHours = 0;
};

inline std::vector<std::string> itemFlags(const ItemStat &s) {
    std::vector<std::string> f;
    if (s.n < kMinItemN) { f.push_back("small_sample"); return f; }
    if (s.hasDiff && s.diff < kTooHard) f.push_back("too_hard");
    if (s.hasDiff && s.diff > kTooEasy) f.push_back("too_easy");
    if (s.hasDisc && s.disc < 0) f.push_back("negative_discrimination");
    else if (s.hasDisc && s.disc < kLowDisc) f.push_back("low_discrimination");
    return f;
}

inline std::vector<std::string> kpiAlerts(const Kpi &k) {
    std::vector<std::string> a;
    if (k.pending > 0) a.push_back("backlog");
    if (k.nGrades >= 10 && static_cast<double>(k.disputed) / static_cast<double>(k.nGrades) > kDisputeAlert) a.push_back("high_dispute");
    if (k.hasGap && k.gapN >= 5 && std::fabs(k.gapBias) > kBiasAlert) a.push_back("ai_bias");
    if (k.hasGap && k.gapN >= 5 && k.gapAbs > kGapAlert) a.push_back("ai_gap");
    if (k.hasReviewH && k.reviewHours > kSlowReviewHours) a.push_back("slow_review");
    if (k.hasPass && k.nGraded >= 5 && k.passRate < kLowPass) a.push_back("low_pass");
    return a;
}

inline std::string fmtPct(double v) {
    char b[24];
    std::snprintf(b, sizeof b, "%.1f%%", v * 100.0);
    return b;
}

// Plain-language recommendations built from item flags (used when the AI is off or fails).
// items: (question number, flags)
inline std::vector<std::string> ruleInsights(const std::string &lang, const std::vector<std::pair<int, std::vector<std::string>>> &items) {
    const bool en = (lang == "en");
    std::vector<std::string> out;
    for (const auto &it : items) {
        const std::string q = (en ? "Question " : "السؤال ") + std::to_string(it.first) + ": ";
        for (const auto &f : it.second) {
            if (f == "too_hard")
                out.push_back(q + (en ? "very hard (fewer than 30% got it right). Check the wording and whether the topic was covered in teaching."
                                      : "صعب جدًا (أقل من 30% أجابوا بشكل صحيح). راجع صياغته وتأكد أن الموضوع غُطّي في التدريس."));
            else if (f == "too_easy")
                out.push_back(q + (en ? "very easy (more than 90% got it right). It adds little information; consider raising its level."
                                      : "سهل جدًا (أكثر من 90% أجابوا بشكل صحيح) ولا يضيف معلومة عن الفروق بين الطلاب. فكّر في رفع مستواه."));
            else if (f == "negative_discrimination")
                out.push_back(q + (en ? "stronger students miss it more often than weaker ones. The answer key may be wrong or the wording misleading: review it first."
                                      : "الطلاب الأقوى يخطئون فيه أكثر من الأضعف. غالبًا مفتاح الإجابة خاطئ أو الصياغة مضللة: راجعه أولًا."));
            else if (f == "low_discrimination")
                out.push_back(q + (en ? "it separates strong and weak students poorly. Make the distractors or the rubric sharper."
                                      : "يميّز بين الطلاب الأقوياء والضعفاء تمييزًا ضعيفًا. حسّن الخيارات الخاطئة أو معايير التصحيح."));
        }
    }
    if (out.empty())
        out.push_back(en ? "No clear item problems were found. Keep monitoring as more students submit."
                         : "لا توجد مشكلات واضحة في الأسئلة. استمر في المتابعة كلما زاد عدد المسلّمين.");
    return out;
}

}  // namespace eq
