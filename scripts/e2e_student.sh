#!/usr/bin/env bash
# Phase 3 e2e: insights API, planner CRUD, revision, mistakes, access control.
set -euo pipefail
BASE=${BASE:-http://localhost:8080}
AE=${ADMIN_EMAIL:-admin@test.local}; AP=${ADMIN_PASSWORD:-Test-12345-Pass}
J=$(mktemp -d)
fail() { echo "E2E-STUDENT FAIL: $*"; exit 1; }
code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }
csrf() { curl -s -b "$1" -c "$1" "$BASE/planner" | grep -o 'name="csrf" value="[a-f0-9]*"' | head -1 | sed 's/.*value="//;s/"//'; }

[ "$(code "$BASE/api/v1/student/insights")" = 401 ] || fail "anonymous insights must be 401"
SE="student$RANDOM@test.local"
curl -s -c "$J/s" -o /dev/null -d "full_name=Phase3+Student&email=$SE&password=Student-12345" "$BASE/register"
R=$(curl -s -b "$J/s" "$BASE/api/v1/student/insights")
grep -q '"graded_assessments":0' <<<"$R" || fail "new student insights: $R"
grep -q '"readiness_percent":-1' <<<"$R" || fail "no evidence => readiness -1: $R"
for p in /student /planner /revision /mistakes; do
  [ "$(code -b "$J/s" "$BASE$p")" = 200 ] || fail "$p must be 200 for student"
done
T=$(csrf "$J/s"); [ -n "$T" ] || fail "no csrf on /planner"
curl -s -b "$J/s" -o /dev/null -d "csrf=$T&title=Review+algebra&planned_minutes=25" "$BASE/planner/add"
curl -s -b "$J/s" "$BASE/planner" | grep -q 'Review algebra' || fail "task not listed"
R=$(curl -s -b "$J/s" "$BASE/api/v1/student/insights")
grep -q '"open_tasks":1' <<<"$R" || fail "open_tasks should be 1: $R"
curl -s -b "$J/s" -o /dev/null -d "csrf=$T" "$BASE/revision/generate"
[ "$(code -b "$J/s" "$BASE/revision")" = 200 ] || fail "revision page after generate"
curl -s -c "$J/a" -o /dev/null -d "email=$AE&password=$AP" "$BASE/login"
[ "$(code -b "$J/a" "$BASE/student")" = 403 ] || fail "admin must get 403 on /student"
[ "$(code -b "$J/a" "$BASE/api/v1/student/insights")" = 403 ] || fail "admin insights must be 403"
echo "E2E-STUDENT OK"
