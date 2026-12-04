# قاعدة البيانات (PostgreSQL)

```mermaid
erDiagram
  users ||--o{ courses : "يدرّس"
  users ||--o{ enrollments : "يسجَّل"
  courses ||--o{ enrollments : ""
  courses ||--o{ assessments : ""
  assessments ||--o{ questions : ""
  assessments ||--o{ submissions : ""
  users ||--o{ submissions : "يسلّم"
  submissions ||--o{ answers : ""
  questions ||--o{ answers : ""
  answers ||--|| grades : ""
  grades ||--o{ reviews : ""
  users ||--o{ reviews : "يراجع"
  courses ||--o{ quality_metrics : ""
  assessments ||--o{ quality_metrics : ""
  users ||--o{ recommendations : ""
  assessments ||--o{ recommendations : ""
  users ||--o{ ai_chats : ""
  ai_chats ||--o{ ai_messages : ""
```

## الجداول
| الجدول | الغرض | أهم الأعمدة |
|---|---|---|
| `users` | الحسابات | `role` (student/teacher/admin)، `lang`، `password_hash` (PBKDF2) |
| `courses`, `enrollments` | المقررات وتسجيل الطلاب | `code` فريد، `teacher_id` |
| `assessments` | الاختبارات | `published`، `review_threshold` (حد الثقة)، `duration_minutes` |
| `questions` | الأسئلة | `type`، `options` (JSONB)، `correct_answer`، `rubric`، `max_score` |
| `submissions` | تسليم طالب لاختبار | فريد على (اختبار، طالب)، `status` |
| `answers` | إجابة لكل سؤال | `answer_text` |
| `grades` | درجة كل إجابة | `auto_score`، `confidence`، `ai_feedback`، `status`، `dispute_reason`، `disputed_at` |
| `reviews` | قرارات المدرس | `final_score`، `notes` (آخر مراجعة تُعتمد) |
| `quality_metrics` | لقطات مؤشرات محفوظة | `metric`، `value`، `computed_at` |
| `recommendations` | توصيات الطالب وتوصيات تحسين المدرس | `assessment_id`، `content`، `reason` |
| `ai_chats`, `ai_messages` | محادثات المساعد | |

## المشاهد (الهجرة 005)
- `v_grade_effective`: **قاعدة الدرجة الفعلية في مكان واحد**: مراجعة المدرس تتقدم، وإلا الدرجة الآلية إن كانت `final/auto_graded/disputed`.
- `v_submission_totals`: مجموع كل تسليم وعدد الدرجات المعلّقة.
- `v_assessment_quality`: مؤشرات كل اختبار منشور (المحسوبة على التسليمات المصححة بالكامل فقط).

## الهجرات
| الملف | المحتوى |
|---|---|
| 001 | المخطط الأساسي |
| 002 | `assessments.published` |
| 003 | الاعتراض: `dispute_reason`, `disputed_at` |
| 004 | `recommendations.assessment_id` |
| 005 | مشاهد الجودة |

> ملاحظة إنتاج: التطبيق لا يملك مشغّل هجرات تلقائي بعد (انظر `SECURITY_AND_PRODUCTION.md`).
