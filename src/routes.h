#pragma once
#include <string>

void registerCourseRoutes();  // courses, assessments, questions, submissions (Phase 3)
void registerReviewRoutes();  // review queue and disputes (Phase 4)
void registerQualityRoutes();  // quality dashboard (Phase 6)
void registerAiRoutes();      // AI assistant and recommendations (Phase 5)
// Grades newly submitted essays with the AI in the background (Phase 5). No-op when the AI is not configured.
void registerForestRoutes();  // EduForest, study sessions, XP, leaderboard

void registerStudentRoutes();  // insights, planner, revision, mistakes (Phase 3)

void registerExtraRoutes();
void registerFinalRoutes();
void registerMoreRoutes();
void registerHubRoutes();
void registerAllRoutes();  // goals, timer, reports, knowledge, doc import (Phase 8)  // student hub + analytics (Phase 7)  // recovery, match, topics, notebook import (Phase 6)  // quiz, simulator, achievements, settings, oral, tutor (Phase 5)  // notebook, groups, career, graph, challenges (Phase 4)

void scheduleEssayGrading(long long assessmentId, long long studentId, const std::string &lang);
void registerNotebookLmRoutes();
