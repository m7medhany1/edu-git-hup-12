-- Phase 6: quality analytics. Views keep the "effective score" rule in ONE place:
-- a grade counts when it is final / auto_graded / disputed; a teacher review always wins.

CREATE OR REPLACE VIEW v_grade_effective AS
SELECT g.id AS grade_id, an.id AS answer_id, an.submission_id, an.question_id,
       s.assessment_id, s.student_id, s.submitted_at,
       q.type AS qtype, q.max_score::float8 AS max_score,
       g.status, g.auto_score::float8 AS auto_score, g.confidence::float8 AS confidence, g.disputed_at,
       rv.final_score::float8 AS review_score, rv.reviewed_at,
       COALESCE(rv.final_score, CASE WHEN g.status IN ('final', 'auto_graded', 'disputed') THEN g.auto_score END)::float8 AS eff_score
FROM grades g
JOIN answers an ON an.id = g.answer_id
JOIN questions q ON q.id = an.question_id
JOIN submissions s ON s.id = an.submission_id
LEFT JOIN LATERAL (
    SELECT final_score, reviewed_at FROM reviews WHERE grade_id = g.id ORDER BY reviewed_at DESC LIMIT 1
) rv ON TRUE;

CREATE OR REPLACE VIEW v_submission_totals AS
SELECT ge.submission_id, ge.assessment_id, ge.student_id,
       SUM(ge.eff_score) AS total,
       SUM(ge.max_score) AS max_total,
       COUNT(*) FILTER (WHERE ge.eff_score IS NULL) AS pending
FROM v_grade_effective ge
GROUP BY ge.submission_id, ge.assessment_id, ge.student_id;

-- One row per published assessment. Averages use fully graded submissions only. Pass mark = 50%.
CREATE OR REPLACE VIEW v_assessment_quality AS
SELECT a.id AS assessment_id, a.title, c.id AS course_id, c.code, c.title_ar, c.title_en, c.teacher_id,
       COUNT(t.submission_id) AS n_sub,
       COUNT(t.submission_id) FILTER (WHERE t.pending = 0) AS n_graded,
       AVG(t.total / NULLIF(t.max_total, 0)) FILTER (WHERE t.pending = 0) AS avg_pct,
       AVG(((t.total / NULLIF(t.max_total, 0)) >= 0.5)::int::float8) FILTER (WHERE t.pending = 0) AS pass_rate
FROM assessments a
JOIN courses c ON c.id = a.course_id
LEFT JOIN v_submission_totals t ON t.assessment_id = a.id
WHERE a.published
GROUP BY a.id, c.id;
