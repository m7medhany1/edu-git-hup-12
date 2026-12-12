<p align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/img/logo-dark.svg"><img src="docs/img/logo.svg" alt="EduQuality" width="380"></picture></p>

# EduQuality

**EduQuality** منصة تقييم وضمان جودة التعليم: اختبارات بتصحيح آلي، ومراجعة بشرية، ومساعد ذكي، ولوحة تحليل جودة للأسئلة والتصحيح.
*An assessment and education-quality platform: automatic grading, human review, an AI assistant, and a quality-analytics dashboard.*

مبنية بـ **C++20 (Drogon)** و**PostgreSQL**، بواجهة عربية/إنجليزية (RTL/LTR) متجاوبة مع الهاتف والكمبيوتر.

## ماذا تقدم لكل مستخدم؟
| الدور | الإمكانات |
|---|---|
| **الطالب** | التسجيل في المقررات، حل الاختبارات، نتيجة فورية، الاعتراض على درجة (مرة واحدة)، توصيات مذاكرة، مساعد ذكي |
| **المدرس** | إنشاء المقررات والاختبارات (4 أنواع أسئلة)، نشرها، طابور المراجعة، عينة تدقيق للتصحيح الآلي، لوحة جودة مقرراته، مساعد ذكي |
| **المدير** | كل ما سبق على كل المقررات، إدارة المستخدمين والأدوار، لوحة جودة المنصة |

## كيف يعمل التقييم؟
1. **موضوعي** (اختيار متعدد، صح/خطأ): يُصحَّح فورًا.
2. **إجابة قصيرة:** مقارنة بالإجابات المقبولة (مع توحيد الحروف العربية)، وغير المطابق يذهب للمراجعة.
3. **مقالي:** يقترح الذكاء الاصطناعي درجة + ثقة. الثقة العالية تُعتمد، والمنخفضة تذهب للمدرس.
4. **مراجعة بشرية:** المدرس يحدد الدرجة النهائية، والطالب يستطيع الاعتراض.
5. **تحليل الجودة:** صعوبة كل سؤال وقدرته على التمييز، ونسب النجاح، وفرق الذكاء الاصطناعي عن المدرس، وتنبيهات تلقائية.

## التشغيل السريع
**من المتصفح (GitHub Codespaces):** Code ← Codespaces ← Create codespace، ثم بعد انتهاء الإعداد:
```bash
ADMIN_EMAIL=admin@eduquality.local ADMIN_PASSWORD='ChangeMe-12345' ./build/eduquality
```
افتح المنفذ 8080 من تبويب Ports.

**بـ Docker:** `docker compose up --build` ثم http://localhost:8080

**بيانات تجريبية للعرض** (والخادم يعمل):
```bash
ADMIN_EMAIL=admin@eduquality.local ADMIN_PASSWORD='ChangeMe-12345' bash scripts/seed_demo.sh
```
تنشئ مقررًا واختبارًا و12 طالبًا بتسليمات متنوعة، فتمتلئ لوحة الجودة. (كلمة مرور الطلاب التجريبيين: `Demo-Student-123`.)

## الموقع على الإنترنت
- **الموقع التعريفي:** `docs/index.html` على **GitHub Pages** (Settings ← Pages ← Deploy from a branch ← main ← /docs).
- **التطبيق الحي:** يحتاج خادمًا وقاعدة بيانات، فيُنشر على Render أو غيره (GitHub Pages لا يشغّل C++).
- التفاصيل وتفعيل الذكاء الاصطناعي: [docs/DEPLOYMENT.md](docs/DEPLOYMENT.md).
- للتحقق أن مفتاح الذكاء الاصطناعي مقروء: `curl localhost:8080/health` يعرض `"ai":true`.

## الإعدادات (متغيرات بيئة)
| المتغير | المعنى | الافتراضي |
|---|---|---|
| `DB_HOST` `DB_PORT` `DB_NAME` `DB_USER` `DB_PASSWORD` | PostgreSQL | localhost / 5432 / eduquality ×3 |
| `PORT` | منفذ الخادم | 8080 |
| `ADMIN_EMAIL` `ADMIN_PASSWORD` | ينشئ أول مدير عند التشغيل | — |
| `AI_PROVIDER` | `groq` (مجاني) / `gemini` (مجاني) / `ollama` (محلي) / `openai` (أي خدمة متوافقة) / `anthropic` | `anthropic` |
| `AI_API_KEY` | مفتاح المزوّد. فارغ = الميزات الذكية متوقفة | — |
| `AI_MODEL` | يغيّر النموذج الافتراضي للمزوّد | بحسب المزوّد |
| `AI_BASE_URL` | عنوان الخدمة (مطلوب مع `openai`) | بحسب المزوّد |
| `AI_AUTOGRADE` | `on` يعتمد المقالي واثق الدرجة، `off` اقتراح فقط | on مع Claude، off مع غيره |

قاعدة البيانات: الهجرات في `db/migrations/*.sql` تُطبَّق بالترتيب (001 إلى 006). في Docker تُطبَّق تلقائيًا عند أول إنشاء. وفي قاعدة موجودة:
```bash
for f in db/migrations/*.sql; do PGPASSWORD=eduquality psql -h localhost -U eduquality -d eduquality -f "$f"; done
```
(الملفات السابقة تُظهر أخطاء "already exists" غير ضارة.)

## الاختبارات
تعمل كلها تلقائيًا في GitHub Actions عند كل رفع:
- اختبارات وحدات: التصحيح، الصفحات (ومنع XSS)، تحليل ردود الذكاء الاصطناعي، منطق الجودة.
- اختبارات شاملة على PostgreSQL حقيقي: `scripts/smoke.sh` و`e2e.sh` و`e2e_ai.sh` (مع خادم ذكاء اصطناعي وهمي بلا تكلفة) و`e2e_quality.sh` و`e2e_forest.sh`.

## الوثائق
| الملف | المحتوى |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | المعمارية ومسارات البيانات والذكاء الاصطناعي |
| [docs/DATABASE.md](docs/DATABASE.md) | مخطط قاعدة البيانات والمشاهد |
| [docs/USER_GUIDE.md](docs/USER_GUIDE.md) | دليل المستخدم لكل دور |
| [docs/QUALITY_METRICS.md](docs/QUALITY_METRICS.md) | تعريف مؤشرات الجودة وحدودها |
| [docs/SECURITY_AND_PRODUCTION.md](docs/SECURITY_AND_PRODUCTION.md) | الأمان، والقيود الحالية، وما يلزم للإنتاج |
| [docs/TESTING.md](docs/TESTING.md) | استراتيجية الاختبار |
| [docs/DEPLOYMENT.md](docs/DEPLOYMENT.md) | النشر على GitHub Pages وRender، وتفعيل الذكاء الاصطناعي |
| [docs/PRESENTATION.md](docs/PRESENTATION.md) | خطة عرض التخرج وسيناريو العرض وأسئلة اللجنة |
| [docs/PHASES.md](docs/PHASES.md) | سجل المراحل |

## هيكل المستودع
```
src/        كود C++ (المسارات، الصفحات، التصحيح، منطق الذكاء الاصطناعي والجودة)
db/         الهجرات
static/     CSS
scripts/    بيانات تجريبية واختبارات شاملة وخادم ذكاء اصطناعي وهمي
tests/      اختبارات الوحدات
docs/       الوثائق
.github/    البناء والاختبار التلقائي
```
