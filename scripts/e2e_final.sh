#!/usr/bin/env bash
set -euo pipefail
BASE=${BASE:-http://localhost:8080}
AE=${ADMIN_EMAIL:-admin@test.local}; AP=${ADMIN_PASSWORD:-Test-12345-Pass}
J=$(mktemp -d)
fail() { echo "E2E-FINAL FAIL: $*"; exit 1; }
code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }
SE="final$RANDOM@test.local"
curl -s -c "$J/s" -o /dev/null -d "full_name=Phase5+Student&email=$SE&password=Student-12345" "$BASE/register"
for p in /quiz /simulator /achievements /settings /oral /tutor; do
  [ "$(code -b "$J/s" "$BASE$p")" = 200 ] || fail "$p must be 200 for student"
done
T=$(curl -s -b "$J/s" -c "$J/s" "$BASE/settings" | grep -o 'name="csrf" value="[a-f0-9]*"' | head -1 | sed 's/.*value="//;s/"//')
[ -n "$T" ] || fail "no csrf on /settings"
curl -s -b "$J/s" -o /dev/null -d "csrf=$T&full_name=Phase5+Renamed&lang=en" "$BASE/settings/save"
curl -s -b "$J/s" "$BASE/settings" | grep -q 'Phase5 Renamed' || fail "settings save"
curl -s -c "$J/a" -o /dev/null -d "email=$AE&password=$AP" "$BASE/login"
[ "$(code -b "$J/a" "$BASE/quiz")" = 403 ] || fail "admin must get 403 on /quiz"
echo "E2E-FINAL OK"
