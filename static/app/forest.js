// EduForest UI. The client only DISPLAYS a countdown: XP is decided by the server from its own clock.
(function () {
  var root = document.getElementById('forest'); if (!root) return;
  var csrf = root.dataset.csrf, ar = root.dataset.lang !== 'en';
  var T = ar ? { stages: ['بذرة', 'برعم', 'شتلة', 'شجرة فتيّة', 'شجرة ناضجة'], xp: 'XP', toNext: 'للمرحلة التالية', free: 'دراسة حرة', empty: 'سجّل في مقرر لتزرع شجرتك الأولى', level: 'المستوى', started: 'بدأت الجلسة. أبقِ الصفحة مفتوحة.', short: 'انتهت الجلسة قبل 80% من مدتها: لا نقاط.', gained: 'نقاط أضافها الخادم', err: 'تعذّر الاتصال بالخادم', all: 'دراسة حرة (بدون مقرر)' }
                 : { stages: ['Seed', 'Sprout', 'Sapling', 'Young tree', 'Mature tree'], xp: 'XP', toNext: 'to next stage', free: 'Free study', empty: 'Enroll in a course to plant your first tree', level: 'Level', started: 'Session started. Keep this page open.', short: 'Ended before 80% of the planned time: no XP.', gained: 'XP added by the server', err: 'Could not reach the server', all: 'Free study (no course)' };
  var esc = function (s) { return String(s).replace(/[&<>"']/g, function (c) { return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]; }); };
  function tree(stage) {
    var g = '<ellipse cx="60" cy="128" rx="44" ry="8" fill="#84cc16" opacity=".35"/>', t = '#92400e';
    if (stage === 0) g += '<ellipse cx="60" cy="120" rx="9" ry="6" fill="' + t + '"/><circle cx="60" cy="112" r="3" fill="#22c55e"/>';
    if (stage === 1) g += '<rect x="58" y="92" width="4" height="30" rx="2" fill="#16a34a"/><ellipse cx="49" cy="96" rx="10" ry="6" fill="#22c55e" transform="rotate(-25 49 96)"/><ellipse cx="71" cy="90" rx="10" ry="6" fill="#4ade80" transform="rotate(25 71 90)"/>';
    if (stage === 2) g += '<rect x="56" y="80" width="8" height="42" rx="3" fill="' + t + '"/><circle cx="60" cy="68" r="24" fill="#16a34a"/><circle cx="48" cy="76" r="14" fill="#22c55e"/><circle cx="73" cy="74" r="15" fill="#15803d"/>';
    if (stage >= 3) g += '<rect x="54" y="70" width="12" height="52" rx="4" fill="' + t + '"/><circle cx="60" cy="48" r="' + (stage === 3 ? 30 : 36) + '" fill="#15803d"/><circle cx="38" cy="62" r="20" fill="#16a34a"/><circle cx="82" cy="62" r="20" fill="#22c55e"/><circle cx="60" cy="34" r="20" fill="#4ade80" opacity=".9"/>';
    if (stage === 4) g += '<circle cx="44" cy="48" r="4" fill="#facc15"/><circle cx="76" cy="40" r="4" fill="#facc15"/><circle cx="62" cy="62" r="4" fill="#facc15"/><circle cx="88" cy="64" r="4" fill="#facc15"/>';
    return '<svg viewBox="0 0 120 140" role="img" aria-label="' + T.stages[stage] + '">' + g + '</svg>';
  }
  function api(path, opt) { return fetch(path, opt).then(function (r) { return r.json().then(function (j) { if (!r.ok) throw new Error(j.error || r.status); return j; }); }); }
  function post(path, data) { return api(path, { method: 'POST', headers: { 'X-CSRF-Token': csrf, 'Content-Type': 'application/x-www-form-urlencoded' }, body: new URLSearchParams(data) }); }
  function card(title, xp, stage, next) {
    var pct = next > 0 ? Math.min(100, Math.round(100 * xp / next)) : 100;
    return '<div class="card tree-card">' + tree(stage) + '<h3>' + esc(title) + '</h3><p class="sm">' + T.stages[stage] + ' · ' + xp + ' ' + T.xp + (next > 0 ? ' · ' + (next - xp) + ' ' + T.toNext : '') + '</p><div class="bar"><i style="width:' + pct + '%"></i></div></div>';
  }
  var courses = [];
  function load() {
    return api('/api/v1/forest').then(function (j) {
      courses = j.courses;
      var h = j.courses.map(function (c) { return card(ar ? c.title_ar : c.title_en, c.xp, c.stage, c.next_stage_xp); }).join('');
      h += card(T.free, j.free_xp, j.free_stage, j.free_stage >= 4 ? -1 : [20, 60, 150, 300][j.free_stage]);
      document.getElementById('trees').innerHTML = (h || '<p class="muted">' + T.empty + '</p>') + '<p class="muted">' + T.level + ' ' + j.level + ' · ' + j.total_xp + ' ' + T.xp + '</p>';
      document.getElementById('course').innerHTML = '<option value="">' + T.all + '</option>' + j.courses.map(function (c) { return '<option value="' + c.id + '">' + esc(ar ? c.title_ar : c.title_en) + '</option>'; }).join('');
    }).catch(function () { document.getElementById('msg').textContent = T.err; });
  }
  var timer = null, sid = null, endAt = 0;
  var clock = document.getElementById('clock'), msg = document.getElementById('msg'), startB = document.getElementById('start'), finB = document.getElementById('finish');
  var startedAt = 0, plannedMs = 0;
  var grow = document.createElement('div'); grow.id='growTree'; grow.style.cssText='text-align:center;margin:12px 0';
  clock.parentNode.insertBefore(grow, clock);
  function drawGrow(pct){ var st = pct<.2?0:pct<.45?1:pct<.7?2:pct<.95?3:4;
    grow.innerHTML = '<div style="width:'+(120+pct*140)+'px;margin:auto;transition:width 1s">'+tree(st)+'</div>'
      + '<p class="muted">'+T.stages[st]+' · '+Math.round(pct*100)+'%</p>'; }
  drawGrow(0);
  function fmt(ms) { var s = Math.max(0, Math.round(ms / 1000)); return String(Math.floor(s / 60)).padStart(2, '0') + ':' + String(s % 60).padStart(2, '0'); }
  function finish() {
    if (!sid) return; clearInterval(timer); finB.disabled = true;
    post('/api/v1/study/finish', { session_id: sid }).then(function (j) { msg.textContent = j.awarded_xp > 0 ? '+' + j.awarded_xp + ' ' + T.gained + (ar ? ' — زُرعت شجرتك في غابتك 🌳' : ' — your tree is planted in your forest 🌳') : T.short; drawGrow(1); document.getElementById('trees').scrollIntoView({behavior:'smooth'}); }).catch(function (e) { msg.textContent = e.message; })
      .then(function () { sid = null; startB.disabled = false; return load(); });
  }
  startB.addEventListener('click', function () {
    var m = parseInt(document.getElementById('minutes').value, 10) || 25; startB.disabled = true;
    post('/api/v1/study/start', { planned_minutes: m, course_id: document.getElementById('course').value }).then(function (j) {
      sid = j.session_id; startedAt = Date.now(); plannedMs = m * 60000; endAt = startedAt + plannedMs; drawGrow(0); finB.disabled = false; msg.textContent = T.started;
      timer = setInterval(function () { var left = endAt - Date.now(); clock.textContent = fmt(left); drawGrow(Math.min(1,(Date.now()-startedAt)/plannedMs)); if (left <= 0) finish(); }, 500);
    }).catch(function (e) { msg.textContent = e.message; startB.disabled = false; });
  });
  finB.addEventListener('click', finish);
  document.getElementById('minutes').addEventListener('input', function () { if (!sid) clock.textContent = fmt((parseInt(this.value, 10) || 25) * 60000); });
  load();
})();
