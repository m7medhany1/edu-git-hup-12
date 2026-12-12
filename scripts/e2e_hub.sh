#!/usr/bin/env bash
set -euo pipefail
BASE=${BASE:-http://localhost:8080}
AE=${ADMIN_EMAIL:-admin@test.local}; AP=${ADMIN_PASSWORD:-Test-12345-Pass}
J=$(mktemp -d)
fail() { echo "E2E-HUB FAIL: $*"; exit 1; }
code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }
SE="hub$RANDOM@test.local"
curl -s -c "$J/s" -o /dev/null -d "full_name=Phase7+Student&email=$SE&password=Student-12345" "$BASE/register"
for p in /hub /analytics; do
  [ "$(code -b "$J/s" "$BASE$p")" = 200 ] || fail "$p must be 200 for student"
done
curl -s -b "$J/s" "$BASE/hub" | grep -q '/simulator' || fail "hub must link simulator"
curl -s -c "$J/a" -o /dev/null -d "email=$AE&password=$AP" "$BASE/login"
[ "$(code -b "$J/a" "$BASE/hub")" = 403 ] || fail "admin must get 403 on /hub"
echo "E2E-HUB OK"
