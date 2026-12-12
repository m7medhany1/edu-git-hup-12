# Student experience — status (honest map of the master prompt)

## Implemented and wired
- Personal dashboard `/student`: readiness (transparent formula), average, XP/level,
  due revision cards, open tasks, recommended next action — all from real rows.
- Learning intelligence: mistake analysis `/mistakes` (cause, your answer, correct
  answer/rubric, AI feedback), recommendations from weak questions (Phase 5).
- Study planner `/planner`: tasks with course, minutes, due date, completion.
- Smart revision `/revision`: cards generated from real mistakes, SM-2-lite scheduling.
- EduForest `/forest` + leaderboard: server-verified XP only, daily cap, anti-fake timer.
- AI assistant `/assistant` + recommendations (provider optional, rule fallback).
- API: `/api/v1/forest`, `/api/v1/student/insights`, study start/finish.

## Not yet implemented (later phases, do not claim otherwise)
- AI Notebook (document upload/summaries/flashcards), knowledge graph, study groups,
  oral exam, career bridge, exam simulator, topic-level mastery (needs topics schema).
