#!/usr/bin/env bash
set -euo pipefail
BASE=${BASE:-http://localhost:8080}
AE=${ADMIN_EMAIL:-admin@test.local}; AP=${ADMIN_PASSWORD:-Test-12345-Pass}
J=$(mktemp -d)
fail() { echo "E2E-MORE FAIL: $*"; exit 1; }
code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }
SE="more$RANDOM@test.local"
curl -s -c "$J/s" -o /dev/null -d "full_name=Phase6+Student&email=$SE&password=Student-12345" "$BASE/register"
for p in /recovery /match /topics /notebook/import; do
  [ "$(code -b "$J/s" "$BASE$p")" = 200 ] || fail "$p must be 200 for student"
done
curl -s -c "$J/a" -o /dev/null -d "email=$AE&password=$AP" "$BASE/login"
[ "$(code -b "$J/a" "$BASE/recovery")" = 403 ] || fail "admin must get 403 on /recovery"
echo "E2E-MORE OK"
