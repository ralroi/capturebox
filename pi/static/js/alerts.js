// File version: 2
// CaptureBox — alert banner + pop-ups. Polls /api/v1/alerts every 15 s.
(function () {
  const POLL_MS = 15000;
  const SNOOZE_MS = 60 * 60 * 1000;           // "Snooze" hides an alert for 1 hour
  const banner = document.getElementById('alert-banner');
  const panel  = document.getElementById('alert-panel');
  const toasts = document.getElementById('toast-container');
  if (!banner) return;

  const seen = new Set(JSON.parse(sessionStorage.getItem('cb_seen') || '[]'));
  let snoozed = {};
  try { snoozed = JSON.parse(localStorage.getItem('cb_snooze') || '{}'); } catch (e) {}
  let current = [];
  let first = true;

  function saveSnooze() { try { localStorage.setItem('cb_snooze', JSON.stringify(snoozed)); } catch (e) {} }
  function esc(s) { return String(s).replace(/[&<>"]/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c])); }
  function icon(sev) { return sev === 'critical' ? '⛔' : sev === 'ok' ? '✅' : '⚠️'; }

  function toast(a) {
    const el = document.createElement('div');
    el.className = 'toast toast-' + a.severity;
    el.innerHTML = '<strong>' + icon(a.severity) + ' ' + esc(a.title) + '</strong><div>' + esc(a.detail) + '</div>';
    el.onclick = () => el.remove();
    toasts.appendChild(el);
    setTimeout(() => el.remove(), a.severity === 'critical' ? 20000 : 10000);
  }

  function render() {
    const now = Date.now();
    const visible = current.filter(a => !(snoozed[a.key] && snoozed[a.key] > now));
    if (!visible.length) { banner.style.display = 'none'; panel.style.display = 'none'; return; }
    const worst = visible.some(a => a.severity === 'critical') ? 'critical' : 'warning';
    banner.className = 'alert-banner alert-' + worst;
    banner.style.display = 'block';
    banner.innerHTML = icon(worst) + ' <strong>' + visible.length + ' alert' + (visible.length > 1 ? 's' : '') +
      '</strong> — ' + esc(visible[0].title) + (visible.length > 1 ? ' (+' + (visible.length - 1) + ' more)' : '') +
      ' <span class="alert-toggle">details ▾</span>';
    panel.innerHTML = visible.map(a =>
      '<div class="alert-row alert-' + a.severity + '"><div><strong>' + icon(a.severity) + ' ' + esc(a.title) +
      '</strong><div class="small">' + esc(a.detail) + '</div></div>' +
      '<button class="btn btn-sm btn-secondary" data-key="' + esc(a.key) + '">Snooze 1 h</button></div>').join('');
    panel.querySelectorAll('button').forEach(b => b.onclick = () => {
      snoozed[b.dataset.key] = Date.now() + SNOOZE_MS; saveSnooze(); render();
    });
  }

  banner.onclick = () => { panel.style.display = panel.style.display === 'block' ? 'none' : 'block'; };

  async function poll() {
    try {
      const res = await fetch('/api/v1/alerts', {cache: 'no-store'});
      const data = await res.json();
      const before = current;
      current = data.alerts || [];
      (data.boxes || []).forEach(b => {
        document.querySelectorAll('[data-box-status="' + CSS.escape(b.box_id) + '"]').forEach(el => {
          el.textContent = b.label; el.className = 'box-status status-' + b.status;
        });
        document.querySelectorAll('[data-box-seen="' + CSS.escape(b.box_id) + '"]').forEach(el => {
          el.textContent = b.seen;
        });
        if (b.status === 'online' && before.some(a => a.key === 'offline:' + b.box_id))
          toast({severity: 'ok', title: b.box_id + ' is back online', detail: b.seen});
      });
      const now = Date.now();
      const keys = new Set(current.map(a => a.key));
      current.forEach(a => {
        if (!seen.has(a.key) && !(snoozed[a.key] && snoozed[a.key] > now)) {
          if (!first || a.severity === 'critical') toast(a);   // pop up new alerts; on page load only critical ones
          seen.add(a.key);
        }
      });
      [...seen].forEach(k => { if (!keys.has(k)) seen.delete(k); });   // problem fixed: can alert again later
      sessionStorage.setItem('cb_seen', JSON.stringify([...seen]));
      first = false;
      render();
    } catch (e) { /* Pi busy: try again next time */ }
  }
  poll();
  setInterval(poll, POLL_MS);
})();
