#!/usr/bin/env bash
set -euo pipefail
BASE=${BASE:-http://localhost:8080}
AE=${ADMIN_EMAIL:-admin@test.local}; AP=${ADMIN_PASSWORD:-Test-12345-Pass}
J=$(mktemp -d)
fail() { echo "E2E-EXTRA FAIL: $*"; exit 1; }
code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }
csrf() { curl -s -b "$1" -c "$1" "$BASE/notebook" | grep -o 'name="csrf" value="[a-f0-9]*"' | head -1 | sed 's/.*value="//;s/"//'; }
SE="extra$RANDOM@test.local"
curl -s -c "$J/s" -o /dev/null -d "full_name=Phase4+Student&email=$SE&password=Student-12345" "$BASE/register"
for p in /notebook /groups /career /challenges /graph; do
  [ "$(code -b "$J/s" "$BASE$p")" = 200 ] || fail "$p must be 200"
done
T=$(csrf "$J/s"); [ -n "$T" ] || fail "no csrf"
curl -s -b "$J/s" -o /dev/null --data-urlencode "csrf=$T" --data-urlencode "title=Algebra" \
  --data-urlencode "body=Equations balance both sides. Variable: a symbol for an unknown value." "$BASE/notebook/add"
curl -s -b "$J/s" "$BASE/notebook" | grep -q 'Algebra' || fail "note not listed"
curl -s -b "$J/s" -o /dev/null -d "csrf=$T&name=Study+Buddies" "$BASE/groups/create"
curl -s -b "$J/s" "$BASE/groups" | grep -q 'Study Buddies' || fail "group not listed"
curl -s -c "$J/a" -o /dev/null -d "email=$AE&password=$AP" "$BASE/login"
[ "$(code -b "$J/a" "$BASE/notebook")" = 403 ] || fail "admin notebook must be 403"
echo "E2E-EXTRA OK"
