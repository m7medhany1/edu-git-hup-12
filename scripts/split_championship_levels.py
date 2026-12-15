#!/usr/bin/env python3
"""Split CS-CHAMP 1000-question assessment into 10 published levels of 100.
Idempotent: if level assessments already exist, does nothing.
Uses DB_HOST/DB_USER/DB_NAME/DB_PASSWORD env like the server."""
import os, subprocess, sys

def psql(sql):
    env = dict(os.environ, PGPASSWORD=os.environ.get("DB_PASSWORD", "eduquality"))
    r = subprocess.run(["psql", "-h", os.environ.get("DB_HOST", "127.0.0.1"),
                        "-U", os.environ.get("DB_USER", "eduquality"),
                        "-d", os.environ.get("DB_NAME", "eduquality"),
                        "-v", "ON_ERROR_STOP=1", "-qAtc", sql],
                       capture_output=True, text=True, env=env)
    if r.returncode:
        print(r.stderr); sys.exit(1)
    return r.stdout.strip()

cid = psql("SELECT id FROM courses WHERE code='CS-CHAMP'")
if not cid:
    print("CS-CHAMP course not found"); sys.exit(1)
levels = int(psql(f"SELECT count(*) FROM assessments WHERE course_id={cid} AND title LIKE '%مستوى%'") or 0)
if levels >= 10:
    print(f"Levels already exist: {levels}"); sys.exit(0)
src = psql(f"""SELECT a.id FROM assessments a WHERE a.course_id={cid}
               ORDER BY (SELECT count(*) FROM questions q WHERE q.assessment_id=a.id) DESC LIMIT 1""")
total = int(psql(f"SELECT count(*) FROM questions WHERE assessment_id={src}") or 0)
if total < 1000:
    print(f"Source assessment has only {total} questions"); sys.exit(1)
admin = psql("SELECT id FROM users WHERE role='admin' ORDER BY id LIMIT 1")
for lvl in range(1, 11):
    aid = psql(f"INSERT INTO assessments(course_id,title,duration_minutes,created_by) "
               f"VALUES({cid},'بطولة حاسبات — مستوى {lvl}',30,{admin}) RETURNING id")
    psql(f"""INSERT INTO questions(assessment_id,type,body,options,correct_answer,rubric,max_score,position)
             SELECT {aid},type,body,options,correct_answer,rubric,max_score,position-{(lvl-1)*100}
             FROM questions WHERE assessment_id={src}
             ORDER BY position LIMIT 100 OFFSET {(lvl-1)*100}""")
    psql(f"UPDATE assessments SET published=true WHERE id={aid}")
    print(f"level {lvl}: assessment={aid} questions=100")
psql(f"UPDATE assessments SET published=false WHERE id={src}")
print("Championship split into 10 levels; original 1000-question assessment unpublished.")
