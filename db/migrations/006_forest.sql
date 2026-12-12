-- EduForest: study sessions and server-validated XP. xp_events is the single source of truth for rewards;
-- UNIQUE (user_id, kind, ref_id) makes a duplicate reward impossible.
CREATE TABLE IF NOT EXISTS study_sessions (
    id BIGSERIAL PRIMARY KEY,
    user_id BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    course_id BIGINT REFERENCES courses(id) ON DELETE SET NULL,
    planned_minutes INT NOT NULL CHECK (planned_minutes BETWEEN 5 AND 120),
    started_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    finished_at TIMESTAMPTZ
);
CREATE TABLE IF NOT EXISTS xp_events (
    id BIGSERIAL PRIMARY KEY,
    user_id BIGINT NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    course_id BIGINT REFERENCES courses(id) ON DELETE SET NULL,
    kind TEXT NOT NULL CHECK (kind IN ('study', 'assessment')),
    ref_id BIGINT NOT NULL,
    xp INT NOT NULL CHECK (xp BETWEEN 0 AND 100),
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    UNIQUE (user_id, kind, ref_id)
);
CREATE INDEX IF NOT EXISTS idx_xp_user_course ON xp_events(user_id, course_id);
CREATE INDEX IF NOT EXISTS idx_study_user ON study_sessions(user_id, started_at DESC);
