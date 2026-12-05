#!/usr/bin/env bash
# Phase 6 end-to-end: seeds a demo exam with known answers, then checks the quality dashboard numbers and the access scope.
# With 12 students and the seed's answer pattern: scores are 0,1,1,1,2,2,3,3,3,4,4,4 out of 4 => average 58.3%, pass rate 66.7%.
set -euo pipefail
BASE=${BASE:-http://localhost:8080}
AE=${ADMIN_EMAIL:-admin@test.local}; AP=${ADMIN_PASSWORD:-Test-12345-Pass}
J=$(mktemp -d)
fail() { echo "E2E-QUALITY FAIL: $*"; exit 1; }
code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }
csrf() { curl -s -b "$1" -c "$1" "$BASE/courses" | grep -o 'name="csrf" value="[a-f0-9]*"' | head -1 | sed 's/.*value="//;s/"//'; }
post() { local jar=$1; shift; curl -s -b "$jar" -c "$jar" -o /dev/null -D - "$@" | grep -i '^location:' | head -1 | tr -d '\r' | sed 's/^[Ll]ocation: *//'; }
idof() { sed -n 's/.*[?&]id=\([0-9]*\).*/\1/p' <<<"$1"; }

SEED_ESSAY=0 SEED_PENDING=0 SEED_STUDENTS=12 SEED_OUT="$J/seed.env" ADMIN_EMAIL=$AE ADMIN_PASSWORD=$AP BASE=$BASE bash "$(dirname "$0")/seed_demo.sh" >/dev/null
. "$J/seed.env"

curl -s -c "$J/a" -o /dev/null -d "email=$AE&password=$AP" "$BASE/login"
TA=$(csrf "$J/a")

# --- admin overview and detail ---
Q=$(curl -s -b "$J/a" "$BASE/quality")
grep -q "$CODE" <<<"$Q" || fail "demo course should be listed for the admin"
D=$(curl -s -b "$J/a" "$BASE/quality/assessment?id=$AID")
grep -q '58.3%' <<<"$D" || fail "average should be 58.3%"
grep -q '66.7%' <<<"$D" || fail "pass rate should be 66.7%"
grep -q '12 / 12' <<<"$D" || fail "12 graded submissions expected"
grep -q 'data-flag="too_easy"' <<<"$D" || fail "q1 (11/12 correct) should be flagged very easy"
grep -q 'data-flag="too_hard"' <<<"$D" || fail "q2 (3/12 correct) should be flagged very hard"
grep -q '25.0%' <<<"$D" || fail "q2 correct-rate 25.0%"
grep -q '91.7%' <<<"$D" || fail "q1 correct-rate 91.7%"

# --- snapshot ---
L=$(post "$J/a" --data-urlencode "csrf=$TA" --data-urlencode "assessment_id=$AID" "$BASE/quality/snapshot")
grep -q 'msg=saved' <<<"$L" || fail "snapshot: $L"
D=$(curl -s -b "$J/a" "$BASE/quality/assessment?id=$AID")
grep -q 'class="snaps"' <<<"$D" && grep -q '66.7%' <<<"$D" || fail "snapshot history should be listed"

# --- insights (AI mock answers when AI is configured; otherwise rule-based text) ---
L=$(post "$J/a" --data-urlencode "csrf=$TA" --data-urlencode "assessment_id=$AID" "$BASE/quality/insights")
grep -q 'msg=insights_saved' <<<"$L" || fail "insights: $L"
D=$(curl -s -b "$J/a" "$BASE/quality/assessment?id=$AID")
if [ -n "${AI_API_KEY:-}" ]; then grep -q 'Revise the hardest question' <<<"$D" || fail "AI insights should be listed"
else grep -q 'Question' <<<"$D" || fail "rule-based insights should be listed"; fi

# --- access scope ---
[ "$(code "$BASE/quality")" = 302 ] || fail "anonymous must be redirected"
EMAIL="teacher$RANDOM@test.local"
curl -s -c "$J/t0" -o /dev/null -d "full_name=Scope+Teacher&email=$EMAIL&password=Teacher-12345" "$BASE/register"
TID=$(curl -s -b "$J/a" "$BASE/admin/users" | grep -o "<td>[0-9]*</td><td>[^<]*</td><td>$EMAIL</td>" | head -1 | sed 's/<td>\([0-9]*\)<\/td>.*/\1/')
[ -n "$TID" ] || fail "could not find the new teacher id"
L=$(post "$J/a" --data-urlencode "csrf=$TA" --data-urlencode "id=$TID" --data-urlencode "role=teacher" "$BASE/admin/users/role"); grep -q 'msg=ok' <<<"$L" || fail "promote teacher: $L"
curl -s -c "$J/t" -o /dev/null -d "email=$EMAIL&password=Teacher-12345" "$BASE/login"
TT=$(csrf "$J/t")
[ "$(code -b "$J/t" "$BASE/quality")" = 200 ] || fail "teacher dashboard"
T=$(curl -s -b "$J/t" "$BASE/quality")
grep -q "$CODE" <<<"$T" && fail "a teacher must not see another teacher's course"
[ "$(code -b "$J/t" "$BASE/quality/assessment?id=$AID")" = 302 ] || fail "a teacher must not open another teacher's assessment"
L=$(post "$J/t" --data-urlencode "csrf=$TT" --data-urlencode "assessment_id=$AID" "$BASE/quality/snapshot"); grep -q 'msg=invalid' <<<"$L" || fail "snapshot outside scope must be rejected: $L"
L=$(post "$J/t" --data-urlencode "csrf=$TT" --data-urlencode "assessment_id=$AID" "$BASE/quality/insights"); grep -q 'msg=invalid' <<<"$L" || fail "insights outside scope must be rejected: $L"

# the teacher's own published exam appears on the teacher's dashboard only
MY="MY$RANDOM"
L=$(post "$J/t" --data-urlencode "csrf=$TT" --data-urlencode "code=$MY" --data-urlencode "title_ar=مقرري" --data-urlencode "title_en=Mine" "$BASE/courses/new"); MCID=$(idof "$L"); [ -n "$MCID" ] || fail "teacher course: $L"
L=$(post "$J/t" --data-urlencode "csrf=$TT" --data-urlencode "course_id=$MCID" --data-urlencode "title=Mine exam" "$BASE/assessments/new"); MAID=$(idof "$L")
post "$J/t" --data-urlencode "csrf=$TT" --data-urlencode "assessment_id=$MAID" --data-urlencode "type=true_false" --data-urlencode "body=x" --data-urlencode "correct=true" --data-urlencode "max_score=1" "$BASE/questions/new" >/dev/null
post "$J/t" --data-urlencode "csrf=$TT" --data-urlencode "id=$MAID" --data-urlencode "publish=true" "$BASE/assessments/publish" >/dev/null
T=$(curl -s -b "$J/t" "$BASE/quality")
grep -q "$MY" <<<"$T" || fail "the teacher should see their own course"
grep -q "$CODE" <<<"$T" && fail "still must not see the other course"
A=$(curl -s -b "$J/a" "$BASE/quality"); grep -q "$MY" <<<"$A" && grep -q "$CODE" <<<"$A" || fail "admin sees all courses"

# students cannot open the dashboard
curl -s -c "$J/s" -o /dev/null -d "full_name=Q+Student&email=qs$RANDOM@test.local&password=Student-12345" "$BASE/register"
[ "$(code -b "$J/s" "$BASE/quality")" = 403 ] || fail "student must get 403"
echo "E2E-QUALITY OK"
