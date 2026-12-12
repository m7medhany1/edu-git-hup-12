// XP rules, tree stages and the login rate limiter. Pure C++ (no Drogon): unit-testable.
#pragma once
#include <algorithm>
#include <cmath>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>

namespace eq {

constexpr int kDailyStudyXpCap = 60;

// Server-side study reward: 5 XP per 25 minutes of REAL elapsed time (server clock), cap 90 min per session.
// A session ended before 80% of the planned time earns nothing.
inline int studyXp(double plannedMin, double actualMin) {
    if (plannedMin <= 0 || actualMin < 0.8 * plannedMin) return 0;
    return static_cast<int>(std::min(actualMin, 90.0) / 5.0);
}
inline int assessmentXp(double total, double maxTotal) {
    if (maxTotal <= 0) return 0;
    return 10 + static_cast<int>(std::lround(std::clamp(total / maxTotal, 0.0, 1.0) * 20.0));
}
// 0 seed, 1 sprout, 2 sapling, 3 young tree, 4 mature tree
inline int stageFor(int xp) { return xp >= 300 ? 4 : xp >= 150 ? 3 : xp >= 60 ? 2 : xp >= 20 ? 1 : 0; }
inline int nextStageXp(int stage) { static const int t[] = {20, 60, 150, 300}; return stage >= 4 ? -1 : t[stage]; }
inline int levelFor(int xp) { return 1 + static_cast<int>(std::sqrt(std::max(xp, 0) / 10.0)); }

// 5 failed logins per 15 minutes for the same account+IP => locked until the window passes.
class LoginLimiter {
public:
    bool blocked(const std::string &key, long long now) {
        std::lock_guard<std::mutex> g(m_);
        auto &q = f_[key];
        while (!q.empty() && now - q.front() >= kWindow) q.pop_front();
        return static_cast<int>(q.size()) >= kMax;
    }
    void fail(const std::string &key, long long now) {
        std::lock_guard<std::mutex> g(m_);
        auto &q = f_[key];
        q.push_back(now);
        if (f_.size() > 20000) f_.clear();  // memory guard
    }
    void clear(const std::string &key) { std::lock_guard<std::mutex> g(m_); f_.erase(key); }
    static constexpr int kMax = 5;
    static constexpr long long kWindow = 900;
private:
    std::mutex m_;
    std::unordered_map<std::string, std::deque<long long>> f_;
};

}  // namespace eq
