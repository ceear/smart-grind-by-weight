/* ============================================================
   GBW Settings Menu Redesign — app logic
   Data-driven build of three settings-menu proposals.
   Device: Waveshare AMOLED 1.64", 280×456 portrait.
   ============================================================ */

/* ---- icon set (clean monochrome line glyphs, 24px grid) ---- */
const ICONS = {
  scale:    '<path d="M12 3v18"/><path d="M5 7h14"/><path d="M5 7 2.4 13.5a3.2 3.2 0 0 0 6 0L5 7Z"/><path d="M19 7l-2.6 6.5a3.2 3.2 0 0 0 6 0L19 7Z"/>',
  target:   '<circle cx="12" cy="12" r="8.2"/><circle cx="12" cy="12" r="3"/><path d="M12 1.4v3M12 19.6v3M1.4 12h3M19.6 12h3"/>',
  pulse:    '<path d="M2 12h4.2l2.6-7 4 15 2.6-8H22"/>',
  gear:     '<circle cx="12" cy="12" r="3.2"/><path d="M12 2.5v3M12 18.5v3M21.5 12h-3M5.5 12h-3M18.7 5.3l-2.1 2.1M7.4 16.6l-2.1 2.1M18.7 18.7l-2.1-2.1M7.4 7.4 5.3 5.3"/>',
  bluetooth:'<path d="M7.5 7.5 16.5 16.5 12 21V3l4.5 4.5L7.5 16.5"/>',
  wifi:     '<path d="M4.5 11.5a11 11 0 0 1 15 0"/><path d="M7.8 14.8a6.4 6.4 0 0 1 8.4 0"/><circle cx="12" cy="18.4" r="1.2" fill="currentColor" stroke="none"/>',
  sun:      '<circle cx="12" cy="12" r="4"/><path d="M12 2v2.4M12 19.6V22M2 12h2.4M19.6 12H22M4.6 4.6l1.7 1.7M17.7 17.7l1.7 1.7M19.4 4.6l-1.7 1.7M6.3 17.7l-1.7 1.7"/>',
  tune:     '<path d="M4 7h9M17 7h3M4 17h3M11 17h9"/><circle cx="15" cy="7" r="2.3"/><circle cx="9" cy="17" r="2.3"/>',
  gauge:    '<path d="M4 18a8 8 0 1 1 16 0"/><path d="M12 18l4.2-4.6"/><circle cx="12" cy="18" r="1.2" fill="currentColor" stroke="none"/>',
  info:     '<circle cx="12" cy="12" r="9"/><path d="M12 11v5.2"/><circle cx="12" cy="7.7" r="1.1" fill="currentColor" stroke="none"/>',
  doc:      '<path d="M6 3h8l4 4v14a0 0 0 0 1 0 0H6Z"/><path d="M14 3v4h4"/><path d="M9 12h6M9 16h4"/>',
  chart:    '<path d="M5 21V11M12 21V4M19 21v-7"/><path d="M3.5 21h17"/>',
};
function svg(name, size = 22, sw = 1.7) {
  return `<span class="ic"><svg width="${size}" height="${size}" viewBox="0 0 24 24" fill="none"
    stroke="currentColor" stroke-width="${sw}" stroke-linecap="round" stroke-linejoin="round">${ICONS[name]||''}</svg></span>`;
}
const chev = (c = 'var(--text-3)', s = 16) =>
  `<span class="chev"><svg width="${s}" height="${s}" viewBox="0 0 24 24" fill="none" stroke="${c}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="m9 6 6 6-6 6"/></svg></span>`;
const backChev = () =>
  `<svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"><path d="m15 6-6 6 6 6"/></svg>`;

/* ---- shared content model (mirrors the firmware's real items) ---- */
const SECTIONS = [
  { id: 'tools', label: 'Tools', items: [
    { id: 'scale',     label: 'Scale',        icon: 'scale',  type: 'nav', sub: 'Live weight & tare' },
    { id: 'calibrate', label: 'Calibrate',    icon: 'target', type: 'nav', sub: 'Load cell reference' },
    { id: 'pulses',    label: 'Tune Pulses',  icon: 'pulse',  type: 'nav', sub: 'Auto-tune motor' },
    { id: 'motor',     label: 'Motor Test',   icon: 'gear',   type: 'nav', sub: 'Run 1 s pulse' },
  ]},
  { id: 'settings', label: 'Settings', items: [
    { id: 'bluetooth', label: 'Bluetooth',     icon: 'bluetooth', type: 'toggle', value: true,  sub: 'Advertising' },
    { id: 'wifi',      label: 'WiFi',          icon: 'wifi',      type: 'toggle', value: false, sub: 'Off' },
    { id: 'display',   label: 'Display',       icon: 'sun',       type: 'slider', value: 80,    sub: 'Brightness' },
    { id: 'grind',     label: 'Grind Settings',icon: 'tune',      type: 'nav',    sub: 'Mode, auto, purge' },
  ]},
  { id: 'system', label: 'System', items: [
    { id: 'diagnostics', label: 'Diagnostics',   icon: 'gauge', type: 'nav', status: 'OK',  sub: 'Load cell · noise · motor' },
    { id: 'info',        label: 'System Info',   icon: 'info',  type: 'nav', sub: 'Firmware, uptime, RAM' },
    { id: 'logs',        label: 'Logs & Data',   icon: 'doc',   type: 'nav', sub: 'Sessions & export' },
    { id: 'stats',       label: 'Lifetime Stats',icon: 'chart', type: 'nav', sub: 'Totals & accuracy' },
  ]},
];
const ALL = SECTIONS.flatMap(s => s.items);
const byId = id => ALL.find(i => i.id === id);

/* ---- detail page body (demonstrates drill-in transition) ---- */
function detailBody(item) {
  if (item.id === 'display') {
    return `
      <div class="dRow col"><div class="k">Brightness</div>
        <div class="slider-line" style="display:flex;align-items:center;gap:12px">
          <input type="range" class="rng" min="15" max="100" value="80" oninput="this.nextElementSibling.textContent=this.value+'%'">
          <span class="rng-val">80%</span></div></div>
      <div class="dRow col"><div class="k">Screensaver dim</div>
        <div class="slider-line" style="display:flex;align-items:center;gap:12px">
          <input type="range" class="rng" min="15" max="100" value="30" oninput="this.nextElementSibling.textContent=this.value+'%'">
          <span class="rng-val" style="color:var(--warning)">30%</span></div></div>`;
  }
  if (item.id === 'diagnostics') {
    return `
      <div class="dRow"><div class="k">Status</div><div class="v" style="color:var(--success)">OK</div></div>
      <div class="dRow"><div class="k">Cal. factor</div><div class="v">1023.84</div></div>
      <div class="dRow"><div class="k">Std Dev (g)</div><div class="v">0.0123</div></div>
      <div class="dRow"><div class="k">Noise level</div><div class="v" style="color:var(--success)">OK</div></div>
      <div class="dRow"><div class="k">Motor latency</div><div class="v">72 ms</div></div>`;
  }
  if (item.id === 'scale') {
    return `
      <div style="text-align:center;padding:34px 0 26px">
        <div style="font-size:13px;color:var(--text-2)">Live weight</div>
        <div style="font-size:56px;font-weight:700;letter-spacing:-.02em;margin-top:6px">0.0<span style="font-size:30px;color:var(--text-2)">g</span></div>
      </div>
      <div style="padding:0 20px"><div class="tap" style="background:var(--accent);color:#000;font-weight:700;text-align:center;padding:16px;border-radius:14px">TARE</div></div>`;
  }
  return `
    <div class="dRow"><div class="k">${item.sub || 'Setting'}</div><div class="v">—</div></div>
    <div class="dRow"><div class="k">Option</div><div class="v">Default</div></div>
    <div class="dRow"><div class="k">Option</div><div class="v">Default</div></div>
    <p style="padding:18px 20px 0;color:var(--text-3);font-size:12px;line-height:1.5">Sub-page content unchanged — only the menu shell is redesigned.</p>`;
}

/* ---- wire a device's detail overlay + nav rows ---- */
function wireDevice(screen) {
  const detail = screen.querySelector('.detail');
  function open(id) {
    const item = byId(id); if (!item) return;
    detail.querySelector('.badge').innerHTML = svg(item.icon, 24, 1.7);
    detail.querySelector('h3').textContent = item.label;
    detail.querySelector('.big p').textContent = item.sub || '';
    detail.querySelector('.detail .scroll .stub')?.remove();
    const holder = document.createElement('div');
    holder.className = 'stub';
    holder.innerHTML = detailBody(item);
    detail.querySelector('.scroll').appendChild(holder);
    requestAnimationFrame(() => detail.classList.add('open'));
  }
  detail.querySelector('.chev-back').addEventListener('click', () => detail.classList.remove('open'));
  screen.addEventListener('click', e => {
    const nav = e.target.closest('[data-nav]');
    if (nav && screen.contains(nav) && !detail.contains(nav)) open(nav.dataset.nav);
  });
}

function detailShell() {
  return `
    <div class="detail">
      <div class="appbar"><div class="chev-back tap">${backChev()}</div>
        <div class="title" style="font-size:0"></div></div>
      <div class="scroll">
        <div class="big"><div class="badge"></div><div><h3></h3><p></p></div></div>
      </div>
    </div>`;
}

/* ============================================================
   VARIANT A — Compact List
   ============================================================ */
function buildA(host) {
  let rows = '';
  SECTIONS.forEach(sec => {
    rows += `<div class="overline">${sec.label}</div>`;
    sec.items.forEach((it, i) => {
      const last = i === sec.items.length - 1 ? ' last' : '';
      let trailing = chev();
      if (it.type === 'toggle') trailing = `<span class="val">${it.value ? 'On' : 'Off'}</span>` + chev();
      if (it.type === 'slider') trailing = `<span class="val">${it.value}%</span>` + chev();
      if (it.status) trailing = `<span class="statusdot"></span>` + chev();
      rows += `<div class="rowA${last}" data-nav="${it.id}">
        ${svg(it.icon, 21)}<span class="label">${it.label}</span>${trailing}</div>`;
    });
  });
  host.innerHTML = `
    <div class="pane">
      <div class="appbar"><div class="title">Settings</div><div class="grow"></div>
        <div class="hint">12 items</div></div>
      <div class="scroll">${rows}<div style="height:8px"></div></div>
    </div>
    ${detailShell()}`;
}

/* ============================================================
   VARIANT B — Springboard Grid
   ============================================================ */
function buildB(host) {
  let body = '';
  SECTIONS.forEach((sec, si) => {
    const tone = si === 1 ? '' : (si === 2 ? ' plain' : '');
    body += `<div class="overline">${sec.label}</div><div class="grid">`;
    sec.items.forEach(it => {
      body += `<div class="cardB${tone}" data-nav="${it.id}">
        <div class="badge">${svg(it.icon, 26, 1.7)}</div>
        <div class="name">${it.label}</div></div>`;
    });
    body += `</div>`;
  });
  host.innerHTML = `
    <div class="pane">
      <div class="appbar"><div class="title">Settings</div><div class="grow"></div></div>
      <div class="scroll"><div class="gridwrap">${body}</div></div>
    </div>
    ${detailShell()}`;
}

/* ============================================================
   VARIANT C — Segmented Hub + inline controls
   ============================================================ */
function buildC(host) {
  host.innerHTML = `
    <div class="pane">
      <div class="appbar"><div class="title">Settings</div></div>
      <div class="segwrap"><div class="seg">
        ${SECTIONS.map((s, i) => `<button data-seg="${i}" class="${i === 0 ? 'on' : ''}">${s.label}</button>`).join('')}
      </div></div>
      <div class="scroll"><div class="cListC"></div></div>
    </div>
    ${detailShell()}`;

  const list = host.querySelector('.cListC');
  function render(idx) {
    const sec = SECTIONS[idx];
    list.innerHTML = sec.items.map(it => {
      let ctrl = chev();
      if (it.type === 'toggle') ctrl = `<div class="sw ${it.value ? 'on' : ''}" data-sw></div>`;
      if (it.type === 'slider')
        ctrl = `<div class="slider-line"><input type="range" class="rng" min="15" max="100" value="${it.value}"
                  oninput="this.parentElement.querySelector('.rng-val').textContent=this.value+'%'">
                  <span class="rng-val">${it.value}%</span></div>`;
      const navAttr = it.type === 'nav' ? `data-nav="${it.id}"` : '';
      const subline = it.sub ? `<span class="sub">${it.sub}</span>` : '';
      return `<div class="rowC ${it.type === 'slider' ? 'has-slider' : ''}" ${navAttr}>
        ${svg(it.icon, 22)}
        <div class="body"><span class="label">${it.label}</span>${it.type === 'slider' ? '' : subline}</div>
        ${it.type === 'slider' ? '' : ctrl}
        ${it.type === 'slider' ? ctrl : ''}
      </div>`;
    }).join('');
  }
  render(0);

  host.querySelectorAll('[data-seg]').forEach(btn => {
    btn.addEventListener('click', () => {
      host.querySelectorAll('[data-seg]').forEach(b => b.classList.remove('on'));
      btn.classList.add('on');
      render(+btn.dataset.seg);
      host.querySelector('.scroll').scrollTop = 0;
    });
  });
  // inline toggles (stop them from triggering nav)
  list.addEventListener('click', e => {
    const sw = e.target.closest('[data-sw]');
    if (sw) { e.stopPropagation(); sw.classList.toggle('on'); }
  });
}

/* ---- boot ---- */
buildA(document.getElementById('screenA'));
buildB(document.getElementById('screenB'));
buildC(document.getElementById('screenC'));
document.querySelectorAll('.screen').forEach(wireDevice);
