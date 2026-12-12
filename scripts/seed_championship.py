#!/usr/bin/env python3
"""Seed a separate 1000-question CS championship. Run once: python3 scripts/seed_championship.py
Uses PGPASSWORD/DB env like the server. Questions are generated from verified templates
(binary/hex, complexity, data structures, SQL, OS, networks, OOP, algorithms, logic, security)."""
import json, os, random, subprocess, sys
random.seed(42)
Q=[]
def add(body, opts, correct):  # correct = index in opts
    opts=list(opts); random.shuffle(opts)
    Q.append((body, opts, opts.index(correct)))
for i in range(100):
    n=random.randint(2,255); add(f"What is {n} in binary?", [format(n,'b'),format(n+1,'b'),format(n-1,'b'),format(n*2,'b')], format(n,'b'))
    n=random.randint(16,4095); add(f"What is {n} in hexadecimal?", [format(n,'X'),format(n+16,'X'),format(n-16,'X'),format(n,'o')], format(n,'X'))
    a,b=random.randint(2,30),random.randint(2,30); add(f"In C++, what is {a} % {b}?", [str(a%b),str(a//b),str(a*b),str(a+b)], str(a%b))
    n=random.choice([8,16,32,64,128,256,512,1024]); add(f"How many bits are needed to represent {n} distinct values?", [str(n.bit_length()-1),str(n),str(n//2),str(n.bit_length())], str(n.bit_length()-1))
    x=random.randint(2,20); add(f"If f(x)=x*x+1, what is f({x})?", [str(x*x+1),str(2*x+1),str(x*x),str(x+1)], str(x*x+1))
facts=[
 ("Which data structure uses LIFO order?",["Stack","Queue","Heap","Graph"],"Stack"),
 ("Which data structure uses FIFO order?",["Queue","Stack","Tree","Set"],"Queue"),
 ("Average time complexity of quicksort?",["O(n log n)","O(n)","O(n^2)","O(log n)"],"O(n log n)"),
 ("Worst-case time complexity of quicksort?",["O(n^2)","O(n log n)","O(n)","O(1)"],"O(n^2)"),
 ("Which SQL clause filters groups after GROUP BY?",["HAVING","WHERE","ORDER BY","LIMIT"],"HAVING"),
 ("Which SQL keyword removes duplicate rows?",["DISTINCT","UNIQUE ROWS","ONLY","SINGLE"],"DISTINCT"),
 ("A primary key must be...",["Unique and not null","Nullable","Duplicated","Text only"],"Unique and not null"),
 ("Which protocol is connection-oriented?",["TCP","UDP","ICMP","ARP"],"TCP"),
 ("Which layer does IP belong to?",["Network","Transport","Application","Physical"],"Network"),
 ("HTTP status code for Not Found?",["404","200","500","301"],"404"),
 ("Which OOP principle hides internal state?",["Encapsulation","Inheritance","Polymorphism","Abstraction only"],"Encapsulation"),
 ("In C++, which keyword creates a class instance on the heap?",["new","malloc only","create","alloc"],"new"),
 ("Which scheduling algorithm can cause starvation?",["Priority scheduling","Round robin","FCFS","Multilevel feedback"],"Priority scheduling"),
 ("Deadlock requires which condition?",["Circular wait","Preemption","Sharing","Paging"],"Circular wait"),
 ("Which memory is fastest?",["Cache","RAM","SSD","HDD"],"Cache"),
 ("Binary search requires the array to be...",["Sorted","Reversed","Unique","Small"],"Sorted"),
 ("Which traversal visits root before children?",["Preorder","Inorder","Postorder","Level order only"],"Preorder"),
 ("A hash table average lookup time is...",["O(1)","O(n)","O(log n)","O(n log n)"],"O(1)"),
 ("Which normal form removes transitive dependencies?",["3NF","1NF","2NF","BCNF only"],"3NF"),
 ("HTTPS default port?",["443","80","22","3306"],"443"),
 ("Which attack injects SQL through input?",["SQL injection","XSS","CSRF","DDoS"],"SQL injection"),
 ("Git command to create a branch?",["git branch name","git make name","git new name","git fork name"],"git branch name"),
 ("Which sort is stable by default in typical implementations?",["Merge sort","Quick sort","Heap sort","Selection sort"],"Merge sort"),
 ("Recursion must have...",["A base case","A loop","A global variable","A pointer"],"A base case"),
 ("Which device forwards packets between networks?",["Router","Switch","Hub","Repeater"],"Router"),
]
while len(Q)<1000:
    body,opts,correct=random.choice(facts)
    add(body,opts,correct)
Q=Q[:1000]
def psql(sql):
    env=dict(os.environ, PGPASSWORD=os.environ.get("DB_PASSWORD","eduquality"))
    r=subprocess.run(["psql","-h",os.environ.get("DB_HOST","127.0.0.1"),"-U",os.environ.get("DB_USER","eduquality"),
                      "-d",os.environ.get("DB_NAME","eduquality"),"-v","ON_ERROR_STOP=1","-qAtc",sql],
                     capture_output=True,text=True,env=env)
    if r.returncode: print(r.stderr); sys.exit(1)
    return r.stdout.strip()
admin=psql("SELECT id FROM users WHERE role='admin' ORDER BY id LIMIT 1")
if not admin: print("No admin user yet: start the server once first."); sys.exit(1)
cid=psql(f"INSERT INTO courses(code,title_ar,title_en,description,teacher_id) VALUES('CS-CHAMP','بطولة كلية حاسبات ومعلومات','Computer Science Championship','1000-question championship',{admin}) ON CONFLICT(code) DO UPDATE SET title_ar=EXCLUDED.title_ar RETURNING id")
aid=psql(f"INSERT INTO assessments(course_id,title,duration_minutes,created_by,published) VALUES({cid},'بطولة حاسبات — 1000 سؤال',180,{admin},true) RETURNING id") if False else None
# published column may not exist in older schema: insert plainly, then publish if column exists
aid=psql(f"INSERT INTO assessments(course_id,title,duration_minutes,created_by) VALUES({cid},'بطولة حاسبات — 1000 سؤال',180,{admin}) RETURNING id")
psql(f"UPDATE assessments SET published=true WHERE id={aid}") if psql("SELECT 1 FROM information_schema.columns WHERE table_name='assessments' AND column_name='published'") else None
existing=int(psql(f"SELECT count(*) FROM questions WHERE assessment_id IN (SELECT id FROM assessments WHERE course_id={cid})") or 0)
if existing>=1000:
    print(f"Championship already seeded: course={cid} questions={existing}"); sys.exit(0)
vals=[]
for i,(body,opts,correct) in enumerate(Q):
    b=body.replace("'","''"); o=json.dumps(opts).replace("'","''")
    vals.append(f"({aid},'mcq','{b}','{o}'::jsonb,'{correct}','',1,{i})")
for i in range(0,len(vals),200):
    psql("INSERT INTO questions(assessment_id,type,body,options,correct_answer,rubric,max_score,position) VALUES "+",".join(vals[i:i+200]))
print(f"Championship ready: course={cid} assessment={aid} questions={len(Q)}")
