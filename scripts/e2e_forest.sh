#!/usr/bin/env bash
# EduForest end-to-end: API access control, CSRF, server-measured study XP, idempotent assessment XP, login lockout.
set -euo pipefail
BASE=${BASE:-http://localhost:8080}
AE=${ADMIN_EMAIL:-admin@test.local}; AP=${ADMIN_PASSWORD:-Test-12345-Pass}
J=$(mktemp -d)
fail() { echo "E2E-FOREST FAIL: $*"; exit 1; }
code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }
tok() { curl -s -b "$1" -c "$1" "$BASE/forest" | grep -o 'data-csrf="[a-f0-9]*"' | head -1 | sed 's/.*="//;s/"//'; }

[ "$(code "$BASE/api/v1/forest")" = 401 ] || fail "anonymous API must be 401"

# login lockout: 5 failures, then the account+IP is locked even with the right password
E="lock$RANDOM@test.local"
for i in 1 2 3 4 5; do curl -s -o /dev/null -d "email=$E&password=wrong-pass-$i" "$BASE/login"; done
L=$(curl -s -o /dev/null -D - -d "email=$E&password=wrong-again" "$BASE/login" | grep -i '^location:' | tr -d '\r')
grep -q 'err=locked' <<<"$L" || fail "6th attempt should be locked: $L"

# a fresh student
SE="forest$RANDOM@test.local"
curl -s -c "$J/s" -o /dev/null -d "full_name=Forest+Student&email=$SE&password=Student-12345" "$BASE/register"
T=$(tok "$J/s"); [ -n "$T" ] || fail "no csrf on /forest page"
R=$(curl -s -b "$J/s" "$BASE/api/v1/forest"); grep -q '"total_xp":0' <<<"$R" || fail "new student has 0 XP: $R"
[ "$(code -b "$J/s" -X POST -d 'planned_minutes=25' "$BASE/api/v1/study/start")" = 403 ] || fail "POST without CSRF header must be 403"
S=$(curl -s -b "$J/s" -H "X-CSRF-Token: $T" -d 'planned_minutes=25' "$BASE/api/v1/study/start"); SID=$(sed -n 's/.*"session_id":\([0-9]*\).*/\1/p' <<<"$S")
[ -n "$SID" ] || fail "start: $S"
# finishing immediately: the SERVER sees ~0 minutes, so no XP, whatever the client says
F=$(curl -s -b "$J/s" -H "X-CSRF-Token: $T" -d "session_id=$SID" "$BASE/api/v1/study/finish")
grep -q '"awarded_xp":0' <<<"$F" || fail "an instant session must earn 0 XP: $F"
[ "$(code -b "$J/s" -H "X-CSRF-Token: $T" -d "session_id=$SID" "$BASE/api/v1/study/finish")" = 409 ] || fail "finishing twice must be 409"
[ "$(code -b "$J/s" -H "X-CSRF-Token: $T" -d 'planned_minutes=3' "$BASE/api/v1/study/start")" = 400 ] || fail "planned_minutes < 5 must be 400"
[ "$(code -b "$J/s" -H "X-CSRF-Token: $T" -d 'planned_minutes=25&course_id=999999' "$BASE/api/v1/study/start")" = 403 ] || fail "course without enrollment must be 403"

# XP for graded exams: given once, however many times the API is called
SEED_ESSAY=0 SEED_PENDING=0 SEED_STUDENTS=12 SEED_OUT="$J/seed.env" ADMIN_EMAIL=$AE ADMIN_PASSWORD=$AP BASE=$BASE bash "$(dirname "$0")/seed_demo.sh" >/dev/null
. "$J/seed.env"
for pair in "12 30" "1 10"; do set -- $pair
  curl -s -c "$J/d$1" -o /dev/null -d "email=demo_student_$1_$SFX@demo.local&password=Demo-Student-123" "$BASE/login"
  for k in 1 2 3; do R=$(curl -s -b "$J/d$1" "$BASE/api/v1/forest"); done
  grep -q "\"total_xp\":$2" <<<"$R" || fail "student $1 should have exactly $2 XP (idempotent): $R"
done
# the strongest student's tree is a sapling (30 XP => stage 1) and the API exposes the stage
grep -q '"stage":1' <<<"$(curl -s -b "$J/d12" "$BASE/api/v1/forest")" || fail "30 XP should be stage 1"

curl -s -c "$J/a" -o /dev/null -d "email=$AE&password=$AP" "$BASE/login"
[ "$(code -b "$J/a" "$BASE/api/v1/forest")" = 403 ] || fail "admins are not students: 403"
[ "$(code -b "$J/s" "$BASE/app/forest.js")" = 200 ] || fail "forest.js must be served"
echo "E2E-FOREST OK"
