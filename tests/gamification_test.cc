#include <cassert>
#include <iostream>
#include "gamification.h"
using namespace eq;
int main() {
    assert(studyXp(25, 25) == 5 && studyXp(25, 19.9) == 0 && studyXp(25, 20) == 4);   // 80% rule
    assert(studyXp(60, 500) == 18 && studyXp(0, 30) == 0);                           // capped at 90 minutes
    assert(assessmentXp(0, 10) == 10 && assessmentXp(10, 10) == 30 && assessmentXp(5, 10) == 20 && assessmentXp(1, 0) == 0 && assessmentXp(99, 10) == 30);
    assert(stageFor(0) == 0 && stageFor(19) == 0 && stageFor(20) == 1 && stageFor(60) == 2 && stageFor(150) == 3 && stageFor(300) == 4 && stageFor(9999) == 4);
    assert(nextStageXp(0) == 20 && nextStageXp(3) == 300 && nextStageXp(4) == -1);
    assert(levelFor(0) == 1 && levelFor(10) == 2 && levelFor(-5) == 1);
    LoginLimiter l;
    for (int i = 0; i < 4; ++i) l.fail("a", 100 + i);
    assert(!l.blocked("a", 110));
    l.fail("a", 111);
    assert(l.blocked("a", 112) && !l.blocked("b", 112));      // per key
    assert(!l.blocked("a", 111 + 900));                        // window expires
    l.fail("c", 1); l.clear("c"); assert(!l.blocked("c", 2));
    std::cout << "GAMIFICATION OK\n";
}
