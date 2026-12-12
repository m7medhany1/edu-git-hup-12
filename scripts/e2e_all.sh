#!/usr/bin/env bash
set -euo pipefail
BASE=${BASE:-http://localhost:8080}
AE=${ADMIN_EMAIL:-admin@test.local}; AP=${ADMIN_PASSWORD:-Test-12345-Pass}
J=$(mktemp -d)
fail() { echo "E2E-ALL FAIL: $*"; exit 1; }
code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }
SE="all$RANDOM@test.local"
curl -s -c "$J/s" -o /dev/null -d "full_name=Phase8+Student&email=$SE&password=Student-12345" "$BASE/register"
for p in /goals /timer /knowledge /notebook/search /notebook/doc; do
  [ "$(code -b "$J/s" "$BASE$p")" = 200 ] || fail "$p must be 200 for student"
done
T=$(curl -s -b "$J/s" -c "$J/s" "$BASE/goals" | grep -o 'name="csrf" value="[a-f0-9]*"' | head -1 | sed 's/.*value="//;s/"//')
[ -n "$T" ] || fail "no csrf on /goals"
curl -s -b "$J/s" -o /dev/null -d "csrf=$T&title=Finish+algebra" "$BASE/goals/add"
curl -s -b "$J/s" "$BASE/goals" | grep -q 'Finish algebra' || fail "goal not listed"
curl -s -c "$J/a" -o /dev/null -d "email=$AE&password=$AP" "$BASE/login"
[ "$(code -b "$J/a" "$BASE/goals")" = 403 ] || fail "admin must get 403 on /goals"
echo "E2E-ALL OK"
