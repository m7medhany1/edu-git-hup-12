// Fills the student's level card from the real EduForest API (no placeholder numbers).
(function () {
  var card = document.getElementById('xpcard'); if (!card) return;
  fetch('/api/v1/forest').then(function (r) { return r.ok ? r.json() : Promise.reject(); }).then(function (j) {
    var L = j.level, lo = 10 * (L - 1) * (L - 1), hi = 10 * L * L;
    document.getElementById('lvl').textContent = L;
    document.getElementById('xp').textContent = j.total_xp + ' XP';
    document.getElementById('xpbar').style.width = Math.min(100, Math.round(100 * (j.total_xp - lo) / (hi - lo))) + '%';
    var t = document.getElementById('trees'); if (t) t.textContent = j.courses.length + (j.free_xp > 0 ? 1 : 0);
  }).catch(function () { card.hidden = true; });
})();
