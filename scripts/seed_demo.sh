#!/usr/bin/env bash
# Creates a demo course, a published exam and N students with graded submissions, through the real HTTP endpoints.
# Needs the server running and ADMIN_EMAIL / ADMIN_PASSWORD. DEMO DATA ONLY: all demo students share one known password.
#   SEED_STUDENTS=12  SEED_ESSAY=1 (adds an essay: AI or a teacher grades it)  SEED_OUT=/tmp/seed.env
set -euo pipefail
BASE=${BASE:-http://localhost:8080}
AE=${ADMIN_EMAIL:?set ADMIN_EMAIL}; AP=${ADMIN_PASSWORD:?set ADMIN_PASSWORD}
N=${SEED_STUDENTS:-12}; ESSAY=${SEED_ESSAY:-1}; SFX=${SEED_SUFFIX:-$RANDOM}; OUT=${SEED_OUT:-/tmp/seed.env}
PW='Demo-Student-123'
# SEED_PENDING=0: wrong short answers are left blank (graded 0 automatically) so every submission is fully graded.
# Default (1): a wrong-looking short answer and every essay wait in the teacher's review queue, as in real use.
WRONG=wrong; [ "${SEED_PENDING:-1}" = 0 ] && WRONG=""
J=$(mktemp -d)
fail() { echo "SEED FAIL: $*"; exit 1; }
csrf() { curl -s -b "$1" -c "$1" "$BASE/courses" | grep -o 'name="csrf" value="[a-f0-9]*"' | head -1 | sed 's/.*value="//;s/"//'; }
post() { local jar=$1; shift; curl -s -b "$jar" -c "$jar" -o /dev/null -D - "$@" | grep -i '^location:' | head -1 | tr -d '\r' | sed 's/^[Ll]ocation: *//'; }
idof() { sed -n 's/.*[?&]id=\([0-9]*\).*/\1/p' <<<"$1"; }

curl -s -c "$J/a" -o /dev/null -d "email=$AE&password=$AP" "$BASE/login"
TA=$(csrf "$J/a"); [ -n "$TA" ] || fail "admin login failed"
CODE="DEMO$SFX"
L=$(post "$J/a" --data-urlencode "csrf=$TA" --data-urlencode "code=$CODE" --data-urlencode "title_ar=مقدمة في البرمجة (تجريبي)" --data-urlencode "title_en=Intro to Programming (demo)" --data-urlencode "description=Demo data" "$BASE/courses/new")
CID=$(idof "$L"); [ -n "$CID" ] || fail "course: $L"
L=$(post "$J/a" --data-urlencode "csrf=$TA" --data-urlencode "course_id=$CID" --data-urlencode "title=Demo midterm" --data-urlencode "duration=45" --data-urlencode "threshold=0.75" "$BASE/assessments/new")
AID=$(idof "$L"); [ -n "$AID" ] || fail "assessment: $L"
addq() { post "$J/a" --data-urlencode "csrf=$TA" --data-urlencode "assessment_id=$AID" "$@" "$BASE/questions/new" | grep -q 'msg=saved' || fail "question: $*"; }
addq --data-urlencode "type=mcq" --data-urlencode "body=Which keyword declares a constant in C++?" --data-urlencode $'options=var\nconst\nlet' --data-urlencode "correct=2" --data-urlencode "max_score=1"
addq --data-urlencode "type=mcq" --data-urlencode "body=What is the time complexity of binary search?" --data-urlencode $'options=O(n)\nO(log n)\nO(n log n)\nO(1)' --data-urlencode "correct=2" --data-urlencode "max_score=1"
addq --data-urlencode "type=true_false" --data-urlencode "body=A C++ reference can be re-seated to another object." --data-urlencode "correct=false" --data-urlencode "max_score=1"
addq --data-urlencode "type=short" --data-urlencode "body=Which header provides std::vector?" --data-urlencode "correct=vector|<vector>" --data-urlencode "max_score=1"
[ "$ESSAY" = 1 ] && addq --data-urlencode "type=essay" --data-urlencode "body=Explain the difference between a stack and a heap allocation." --data-urlencode "rubric=Mention lifetime, speed, and manual management." --data-urlencode "max_score=4"
post "$J/a" --data-urlencode "csrf=$TA" --data-urlencode "id=$AID" --data-urlencode "publish=true" "$BASE/assessments/publish" | grep -q 'msg=published' || fail "publish"

IDS=()
for i in $(seq 1 "$N"); do
  EMAIL="demo_student_${i}_$SFX@demo.local"
  curl -s -c "$J/s$i" -o /dev/null -d "full_name=Demo+Student+$i&email=$EMAIL&password=$PW" "$BASE/register"
  TS=$(csrf "$J/s$i"); [ -n "$TS" ] || fail "student $i registration"
  post "$J/s$i" --data-urlencode "csrf=$TS" --data-urlencode "course_id=$CID" "$BASE/courses/enroll" >/dev/null
  if [ ${#IDS[@]} -eq 0 ]; then
    PAGE=$(curl -s -b "$J/s$i" "$BASE/assessment?id=$AID")
    IDS=($(grep -o 'name="q_[0-9]*"' <<<"$PAGE" | sed 's/[^0-9]//g' | sort -un))
    [ ${#IDS[@]} -ge 4 ] || fail "expected at least 4 questions"
  fi
  # "ability" i/N decides which questions a student gets right (for N=12): q1 if i>=2 (easy), q2 if i>=10 (hard), q3 if i>=5, q4 if i>=7
  right() { [ $((i * 12)) -ge $(($1 * N)) ]; }
  A1=0; right 2 && A1=1
  A2=0; right 10 && A2=1
  A3=true; right 5 && A3=false
  A4=$WRONG; right 7 && A4=vector
  ARGS=(--data-urlencode "csrf=$TS" --data-urlencode "id=$AID" --data-urlencode "q_${IDS[0]}=$A1" --data-urlencode "q_${IDS[1]}=$A2" --data-urlencode "q_${IDS[2]}=$A3" --data-urlencode "q_${IDS[3]}=$A4")
  if [ "$ESSAY" = 1 ]; then
    if [ $((i % 3)) -eq 0 ]; then ESS="Stack memory is automatic and fast, heap needs manual management and lives longer."; else ESS="Both store data."; fi
    ARGS+=(--data-urlencode "q_${IDS[4]}=$ESS")
  fi
  post "$J/s$i" "${ARGS[@]}" "$BASE/assessment/submit" | grep -q "/result?id=$AID" || fail "submit student $i"
done
{ echo "CID=$CID"; echo "AID=$AID"; echo "CODE=$CODE"; echo "SFX=$SFX"; } > "$OUT"
echo "Seeded course $CODE (id $CID), assessment $AID, $N students (password: $PW). Details in $OUT"
