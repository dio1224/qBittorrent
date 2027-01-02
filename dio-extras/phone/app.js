"use strict";
// Mediawright on the phone. The Mac does the work; this shows it and passes on what you tap.
// The same page, with only the torrents, is in Sharewright (data-only in its index.html).
const $ = (s, e = document) => e.querySelector(s), $$ = (s, e = document) => [...e.querySelectorAll(s)], root = document.documentElement;
const esc = (t) => String(t ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);

// ---- Symbols, drawn here: the phone's own may not be used by a page

const solid = (d) => `<path d="${d}" fill="currentColor" stroke="none" fill-rule="evenodd"/>`, RING = "M12 2.8a9.200 9.200 0 1 0 0 18.400a9.200 9.200 0 1 0 0-18.400z";
const I = {
  plus: '<path d="M12 5v14M5 12h14"/>', x: '<path d="m6.500 6.500 11 11M17.500 6.500l-11 11"/>', check: '<path d="m5 12.800 4.600 4.700L19 7.200"/>', back: '<path d="M14.800 5 7.800 12l7 7"/>', next: '<path d="m9 5.500 6.500 6.500L9 18.500"/>', chev: '<path d="m5.500 9 6.500 6.500L18.500 9"/>', fold: '<path d="m5.500 15.200 6.500-6.500 6.500 6.500"/>', unfold: '<path d="m6 5.800 6 6 6-6M6 12.700l6 6 6-6"/>',
  more: '<path d="M5.500 12h.01M12 12h.01M18.500 12h.01" stroke-width="3.200"/>', gear: '<path d="M10.340 5.300L10.540 3.220L13.460 3.220L13.660 5.300L15.560 6.090L17.170 4.760L19.240 6.830L17.910 8.440L18.700 10.340L20.780 10.540L20.780 13.460L18.700 13.660L17.910 15.560L19.240 17.170L17.170 19.240L15.560 17.910L13.660 18.700L13.460 20.780L10.540 20.780L10.340 18.700L8.440 17.910L6.830 19.240L4.760 17.170L6.090 15.560L5.300 13.660L3.220 13.460L3.220 10.540L5.300 10.340L6.090 8.440L4.760 6.830L6.830 4.760L8.440 6.090z"/><circle cx="12" cy="12" r="3"/>',
  look: '<circle cx="10.500" cy="10.500" r="6.200"/><path d="m15.200 15.200 5 5"/>', link: '<path d="M10 14a4.300 4.300 0 0 0 6.200.200l2.700-2.700a4.300 4.300 0 0 0-6.100-6.100l-1.300 1.300M14 10a4.300 4.300 0 0 0-6.200-.200l-2.700 2.700a4.300 4.300 0 0 0 6.100 6.100l1.300-1.300"/>', go: '<path d="M12 19V5.500M6 11l6-6 6 6"/>',
  rows: '<path d="M9 6h11M9 12h11M9 18h11M4.500 6h.01M4.500 12h.01M4.500 18h.01"/>', tiles: '<rect x="4" y="4" width="6.500" height="6.500" rx="1.700"/><rect x="13.500" y="4" width="6.500" height="6.500" rx="1.700"/><rect x="4" y="13.500" width="6.500" height="6.500" rx="1.700"/><rect x="13.500" y="13.500" width="6.500" height="6.500" rx="1.700"/>', big: '<rect x="3.500" y="4.500" width="17" height="10.500" rx="2.300"/><path d="M6 19h.01M10 19h.01M14 19h.01M18 19h.01" stroke-width="2.600"/>',
  sort: '<path d="M7.500 5v14m0 0-3.500-3.500M7.500 19l3.500-3.500M16.500 19V5m0 0L13 8.500M16.500 5 20 8.500"/>', sliders: '<path d="M4 7.500h9m5 0h2M4 16.500h2m5 0h9"/><circle cx="15.500" cy="7.500" r="2.300"/><circle cx="8.500" cy="16.500" r="2.300"/>', photo: '<rect x="3.500" y="5" width="17" height="14" rx="2.600"/><path d="m4 17 4.800-4.800 3.700 3.600 2.500-2.300 5 4.500"/><circle cx="15.500" cy="9.300" r="1.200"/>',
  pause: solid("M7.200 5.500h3.300v13H7.200zM13.500 5.500h3.300v13h-3.300z"), play: solid("M7.500 5.200v13.600c0 .8.900 1.300 1.600.900l10.700-6.800c.700-.400.700-1.400 0-1.800L9.100 4.300c-.700-.400-1.600.100-1.600.900z"), stop: solid("M8 6.500h8A1.500 1.500 0 0 1 17.500 8v8a1.500 1.500 0 0 1-1.500 1.500H8A1.500 1.500 0 0 1 6.500 16V8A1.500 1.500 0 0 1 8 6.500z"), down: '<path d="M12 4.500v11m0 0-4.600-4.600M12 15.500l4.600-4.600M5.500 19.500h13"/>',
  t_down: solid(RING + "M11.100 7h1.800v6l2.150-2.150 1.250 1.250L12 16.450 7.700 12.100l1.250-1.250L11.100 13z"), t_done: solid(RING + "M16.900 9.250 15.600 8.050l-4.750 5.350-2.500-2.500-1.250 1.250 3.850 3.850z"), t_film: solid("M6 4.600h12a2.600 2.600 0 0 1 2.600 2.600v9.600a2.600 2.600 0 0 1-2.600 2.600H6a2.600 2.600 0 0 1-2.600-2.600V7.200A2.600 2.600 0 0 1 6 4.600zM5.200 7v2h1.900V7zM5.200 11v2h1.900v-2zM5.200 15v2h1.900v-2zM16.900 7v2h1.900V7zM16.900 11v2h1.900v-2zM16.900 15v2h1.900v-2zM8.900 11.250v1.500h6.200v-1.500z"), t_mag: solid("M4.800 3.600h5v3.600h-5zM14.200 3.600h5v3.600h-5zM4.800 8.700h5v4.100a2.200 2.200 0 0 0 4.400 0V8.700h5v4.300a7.200 7.200 0 0 1-14.400 0z"),
  t_page: solid("M6 3.600h12A2.400 2.400 0 0 1 20.400 6v12a2.400 2.400 0 0 1-2.400 2.400H6A2.400 2.400 0 0 1 3.600 18V6A2.400 2.400 0 0 1 6 3.600zM7.200 7.700v1.700h1.700V7.700zM10.400 7.700v1.700h6.400V7.700zM7.200 11.150v1.700h1.700v-1.700zM10.400 11.150v1.700h6.400v-1.700zM7.200 14.600v1.700h1.700v-1.700zM10.400 14.600v1.700h6.400v-1.700z"),
  eye: '<path d="M2.800 12S6.200 5.800 12 5.800 21.200 12 21.200 12 17.800 18.200 12 18.200 2.800 12 2.800 12z"/><circle cx="12" cy="12" r="2.800"/>', found: '<path d="m5 12.500 4.500 4.500L19 7.500"/>', ok: solid(RING + "M16.900 9.250 15.600 8.050l-4.750 5.350-2.500-2.500-1.250 1.250 3.850 3.850z"), alert: solid("M10.350 4.300 2.700 17.700A1.900 1.900 0 0 0 4.350 20.500h15.300a1.900 1.900 0 0 0 1.650-2.800L13.650 4.300a1.900 1.900 0 0 0-3.300 0zM11.100 9h1.800l-.250 5.300h-1.300zM12 15.600a1.050 1.050 0 1 1 0 2.100a1.050 1.050 0 1 1 0-2.100z"), ask: solid(RING + "M8.900 9.900C9 8.200 10.200 7.100 12.100 7.100c1.850 0 3.150 1.050 3.150 2.600 0 1.100-.550 1.800-1.550 2.450-.850.550-1.050.850-1.050 1.650h-1.500c-.050-1.450.350-2.050 1.350-2.700.750-.500 1.050-.850 1.050-1.350 0-.700-.600-1.200-1.450-1.200-.950 0-1.550.500-1.650 1.350zM11.900 15.200a1 1 0 1 1 0 2a1 1 0 1 1 0-2z"),
  info: '<circle cx="12" cy="12" r="8.700"/><path d="M12 11.300v5M12 7.900h.01" stroke-width="2.100"/>', nope: solid(RING + "M9 7.700 7.700 9l3 3-3 3L9 16.300l3-3 3 3 1.300-1.300-3-3 3-3L15 7.700l-3 3z"), clock: '<circle cx="12" cy="12" r="8.700"/><path d="M12 7v5.300l3.300 2"/>', no: '<circle cx="12" cy="12" r="8"/><path d="M8.500 12h7"/>', name: '<path d="m12 4 2.400 5 5.400.700-4 3.800 1 5.400-4.800-2.700-4.800 2.700 1-5.400-4-3.800L9.600 9z" fill="currentColor"/>', star: '<path d="m12 3.500 2.600 5.300 5.800.800-4.200 4.100 1 5.800-5.200-2.750-5.200 2.750 1-5.800-4.200-4.100 5.800-.800z" fill="currentColor" stroke="none"/>',
  flame: '<path d="M12 3.500c.500 3.500 5.500 5 5.500 10.200A5.500 5.500 0 0 1 12 20.500a5.500 5.500 0 0 1-5.500-5.700c0-2.300 1.300-3.800 2.200-4.800.200 1.500.900 2.300 1.700 2.600C10.200 9.500 10.300 6 12 3.500z"/>', bolt: '<path d="M13 3.500 6 13.500h5l-1 7 7.500-10.500h-5.200z"/>', drive: '<rect x="3.500" y="4.500" width="17" height="6.500" rx="2"/><rect x="3.500" y="13" width="17" height="6.500" rx="2"/><path d="M7.300 7.750h.01M7.300 16.250h.01" stroke-width="2.600"/>', mac: '<rect x="5" y="5" width="14" height="9.700" rx="1.700"/><path d="M2.800 18h18.400"/>', rec: '<circle cx="12" cy="12" r="8.700"/><circle cx="12" cy="12" r="4.200" fill="currentColor" stroke="none"/>', wifi: '<path d="M3.500 9.500a12.500 12.500 0 0 1 17 0M6.600 13a8 8 0 0 1 10.800 0M9.600 16.400a3.700 3.700 0 0 1 4.800 0M12 19.300h.01"/>', cable: '<path d="M5 3.500v3.300a5 5 0 0 0 5 5h4a5 5 0 0 1 5 5v3.700M3 3.500h4M17 20.500h4"/>',
  film: '<rect x="3.500" y="5.500" width="17" height="13" rx="2.600"/><path d="M10.300 9.300v5.400l4.500-2.700z" fill="currentColor"/>', note: '<path d="M9.500 17V6.300l8-1.600v10.500"/><circle cx="7.200" cy="17" r="2.300" fill="currentColor"/><circle cx="15.200" cy="15.200" r="2.300" fill="currentColor"/>', file: '<path d="M7 3.800h6.700L18.500 8.600v10a1.600 1.600 0 0 1-1.600 1.600H7a1.600 1.600 0 0 1-1.500-1.600V5.400A1.600 1.600 0 0 1 7 3.800zM13.500 4v4.800h4.800"/>', people: '<circle cx="9" cy="8.700" r="3.200"/><path d="M3.200 19c.300-3.500 2.600-5.500 5.800-5.500s5.500 2 5.800 5.500M15.500 6a3 3 0 0 1 0 5.700M17 14c2.200.600 3.600 2.300 3.800 5"/>',
  phone: '<rect x="6.800" y="2.800" width="10.400" height="18.400" rx="2.700"/><path d="M10.800 18.300h2.400"/>',
  folder: '<path d="M3.500 7.200a2 2 0 0 1 2-2h4l2 2.200h7a2 2 0 0 1 2 2v7.800a2 2 0 0 1-2 2h-13a2 2 0 0 1-2-2z"/>', cloud: '<path d="M7 18.500a4 4 0 0 1-.500-7.970A5.500 5.500 0 0 1 17 9.700a4.400 4.400 0 0 1 .200 8.800z"/>', home: '<path d="m4 11.500 8-7 8 7M6.500 10v9h11v-9"/>', bin: '<path d="M4.500 6.500h15M9.500 6.300V4.800a1.300 1.300 0 0 1 1.300-1.300h2.400a1.300 1.300 0 0 1 1.300 1.300v1.500M6.500 6.800l.800 12a1.700 1.700 0 0 0 1.700 1.600h6a1.700 1.700 0 0 0 1.700-1.600l.800-12M10 10.500l.200 6M14 10.500l-.200 6"/>', again: '<path d="M5 8.500A8 8 0 1 1 4 12.500M5 4v4.500h4.500"/>', safari: '<circle cx="12" cy="12" r="8.700"/><path d="m15.500 8.500-2 5-5 2 2-5z"/>', top: '<path d="M5 4.500h14M12 20V9m0 0-4.500 4.500M12 9l4.500 4.500"/>', low: '<path d="M5 19.500h14M12 4v11m0 0-4.500-4.500M12 15l4.500-4.500"/>', shield: '<path d="M12 3.500 5 6v5.500c0 4.300 2.800 7.300 7 9 4.200-1.700 7-4.700 7-9V6zM9 12l2.300 2.300L15.300 10"/>', gears: '<path d="M4.500 12a7.500 7.500 0 0 1 13-5.100M19.500 12a7.500 7.500 0 0 1-13 5.100M17.800 3.500v3.700h-3.700M6.200 20.500v-3.700h3.700"/>', pen: '<path d="m4.500 19.500 1-4L16 5a2.100 2.100 0 0 1 3 3L8.500 18.500zM14 7l3 3"/>', wave: '<path d="M4 10.500v3M8 7v10M12 4v16M16 8v8M20 10.500v3"/>', send: '<rect x="3.500" y="12.500" width="17" height="7" rx="2"/><path d="M7.300 16h.01" stroke-width="2.600"/><path d="M12 3v6.500m0 0L9.300 7M12 9.500 14.700 7"/>', swap: '<path d="M4.500 8.500h13m0 0L14 5m3.500 3.500L14 12M19.500 15.500h-13m0 0L10 12m-3.500 3.500L10 19"/>', save: '<path d="M6 4.500h12v15l-6-4-6 4z"/>', globe: '<circle cx="12" cy="12" r="8.700"/><path d="M3.500 12h17M12 3.300c5.300 5 5.300 12.400 0 17.400-5.300-5-5.300-12.400 0-17.400z"/>',
};
const svg = (n, c = "") => `<svg ${c ? `class="${c}"` : ""} viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.900" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${I[n] || ""}</svg>`;
const SPIN = `<svg class="spin" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.600" stroke-linecap="round" aria-hidden="true">${[...Array(8)].map((_, i) => `<path d="M12 2.600v4.400" opacity="${(.2 + .8 * i / 7).toFixed(2)}" transform="rotate(${i * 45} 12 12)"/>`).join("")}</svg>`;
const GLIDER = '<svg viewBox="-52 -44 104 88" stroke-linejoin="round" aria-hidden="true"><defs><linearGradient id="g1" gradientUnits="userSpaceOnUse" x1="-40" y1="20" x2="46" y2="-36"><stop stop-color="#4376fa"/><stop offset="1" stop-color="#80dcfe"/></linearGradient><linearGradient id="g2" gradientUnits="userSpaceOnUse" x1="-10" y1="36" x2="46" y2="-36"><stop stop-color="#1b3fb4"/><stop offset="1" stop-color="#3d7cf0"/></linearGradient></defs><path d="M46-36-46-4-16 9zM46-36 2 17 27 28z" fill="url(#g1)" stroke="url(#g1)" stroke-width="2.400"/><path d="M46-36-16 9-11 36 2 17z" fill="url(#g2)" stroke="url(#g2)" stroke-width="2"/><path d="m-46 30.500 12-8.300" stroke="#4376fa" stroke-opacity=".5" stroke-width="3" stroke-linecap="round"/><path d="m-28 24 8-6.800" stroke="#4376fa" stroke-opacity=".35" stroke-width="3" stroke-linecap="round"/></svg>';
// what the Mac calls its symbols
const SF = { clock: "clock", flame: "flame", bolt: "bolt", "checkmark.circle.fill": "ok", "exclamationmark.triangle.fill": "alert", "questionmark.circle.fill": "ask", "pause.fill": "pause", "info.circle": "info", "xmark.circle.fill": "nope", externaldrive: "drive", "record.circle": "rec", film: "film", waveform: "wave", "music.note": "note", "person.2": "people", "arrow.down.circle": "down", iphone: "phone" };

const near = (b) => b >= 1e12 ? (b / 1e12).toFixed(1) + " TB" : Math.round(b / 1e9) + " GB";
const size = (b) => b >= 1e12 ? (b / 1e12).toFixed(2) + " TB" : b >= 1e9 ? (b / 1e9).toFixed(b >= 1e10 ? 1 : 2) + " GB" : b >= 1e6 ? Math.round(b / 1e6) + " MB" : Math.round(b / 1e3) + " KB";
const part = (p) => Math.min(1, Math.max(0, p || 0)), count = (n, one, many = one + "s") => `${n} ${n === 1 ? one : many}`;
const tidy = (t) => esc(t).replace(/([._])(?=\S)/g, "$1\u200b");           // the names of releases break at their dots
const keep = (k, v) => { try { v === undefined ? 0 : localStorage.setItem(k, v); return localStorage.getItem(k); } catch { return null; } };

// ---- What's known, and where we are

// Beside a page in Chrome it's the same again, with the torrents of that page in front (extension/panel.js).
const ONLY = root.dataset.only === "torrents", IN = root.dataset.in === "chrome", WHOLE = !!root.dataset.whole, ICON = IN ? chrome.runtime.getURL("icon128.png") : "/icon.png", APP = ONLY ? "Sharewright" : "Mediawright", TAP = IN ? "Click" : "Tap", MAC = IN ? APP + " didn't answer" : "Your Mac didn't answer";
// A file can also be kept on the phone this runs on: its own browser loads it from the Mac. In Chrome's panel that would be the Mac itself
const AGENT = navigator.userAgent, PHONE = ONLY || IN ? "" : /iPhone/.test(AGENT) ? "iPhone" : /iPad/.test(AGENT) || /Macintosh/.test(AGENT) && navigator.maxTouchPoints > 1 ? "iPad" : /Android/.test(AGENT) ? "Phone" : "This Device", MINE = PHONE === "This Device" ? "This Device" : "My " + PHONE;
const BROWSER = /CriOS|Chrome\//.test(AGENT) ? "Chrome" : /FxiOS|Firefox\//.test(AGENT) ? "Firefox" : /EdgiOS|Edg\//.test(AGENT) ? "Edge" : /Safari\//.test(AGENT) ? "Safari" : "your browser";
let S = ONLY ? { downloads: [], lookups: [], items: [] } : null, T = null, H = null, HT = [], L = null;          // the Mac, its torrents, what has finished, the look-up that's open
const ME = Date.now().toString(36) + Math.random().toString(36).slice(2, 8);
let tab = IN && !WHOLE ? "page" : ONLY ? "torrents" : "downloads", open = null, panel = null, menu = null, anchor = null, scope = keep("scope") || "web";
let lost = 0, paired = true, hash = "", lookHash = "", bad = {}, filter = "", nasFind = "", nasShow = "all", pastFind = "", pastShow = "all", sound = false, to = keep("to") || "", steps = false, typing = {}, KINDS = {};
if (ONLY) scope = "torrents";
if (!("switch" in HTMLInputElement.prototype)) root.classList.add("old");
try { history.scrollRestoration = "manual"; } catch {}

// An answer can get lost: the app restarts, the phone sleeps, you look at something else for a moment. A question is given up after a few seconds and asked again; before
// that the whole page stood still for a minute or two (Jan 1). What you do carries a number, so the Mac does it once, however often it's sent.
const LIMIT = { state: 5000, lookup: 5000, torrents: 9000, history: 9000 }, limit = (ms) => AbortSignal.timeout?.(ms);
let wire = new AbortController(), sent = 0;
async function once(path, body) {
  const ms = body ? 12000 : LIMIT[path.split("?")[0]] || 20000, slow = /^(search|folders)/.test(path) ? 40000 : ms, ends = limit(slow);
  const how = body ? { method: "POST", headers: { "Content-Type": ONLY ? "application/x-www-form-urlencoded" : "application/json", "X-Mediawright": "1" }, body: ONLY ? "j=" + encodeURIComponent(JSON.stringify(body)) : JSON.stringify(body), signal: ends }
    : { signal: AbortSignal.any && ends ? AbortSignal.any([wire.signal, ends]) : ends };
  const r = await fetch("/api/" + path, how);
  return [r, await r.json()];
}
async function api(path, body, again) {
  const safe = body && !ONLY;
  if (safe) body = { ...body, n: `${ME}.${++sent}` };
  let r, d;
  for (let i = 0; ; i++) {
    try { [r, d] = await once(path, body); break; } catch (e) { if (!safe || i > 2) throw e; await new Promise((k) => setTimeout(k, 700 + 900 * i)); }
  }
  if (r.status === 401 && d.why === "pair") { if (IN && !again && await knock()) return api(path, body, true); paired = false; draw(); }
  return d;
}
let toastEnd;
function say(t) { const e = $("#toast"); e.textContent = t; e.classList.add("on"); clearTimeout(toastEnd); toastEnd = setTimeout(() => e.classList.remove("on"), 3000); }
async function act(what, more = {}, done = "") {
  try {
    const r = await api("do", { do: what, ...more });
    if (!r.ok) say(r.why || "That didn't work"); else if (done) say(done);
    tick(true);
    return r.ok;
  } catch { say(MAC); return false; }
}

// ---- Drawing. Only what differs is changed: a field you're typing in stays as it is, and a row stays the same row wherever it goes.

function patch(a, b) {
  if (a.nodeType !== b.nodeType || a.nodeName !== b.nodeName || (a.dataset?.key || "") !== (b.dataset?.key || "")) { a.replaceWith(b); return; }
  if (a.nodeType === 3) { if (a.data !== b.data) a.data = b.data; return; }
  if (a.nodeType !== 1) return;
  for (const n of [...a.attributes]) if (!b.hasAttribute(n.name) && !(a.nodeName === "IMG" && n.name === "data-bad") && !(/^(DETAILS|DIALOG)$/.test(a.nodeName) && n.name === "open") && !(a.dataset.placed && (n.name === "style" || n.name === "data-placed"))) a.removeAttribute(n.name);
  for (const n of [...b.attributes]) if (a.getAttribute(n.name) !== n.value) a.setAttribute(n.name, n.value);
  if (a.nodeName === "INPUT") {
    if (b.dataset.free !== undefined) return;             // in a question: what's typed or switched there is only read when it's answered
    if (a.type === "checkbox") a.checked = b.hasAttribute("checked"); else if (a !== document.activeElement && a.value !== b.value) a.value = b.value;
    return;
  }
  if (a.nodeName === "SELECT" && a === document.activeElement) return;
  kids(a, b);
  if (a.nodeName === "SELECT") a.value = $("[selected]", a)?.value ?? a.value;
}
function kids(a, b) {
  const id = (n) => n.nodeType === 1 && n.dataset?.key ? n.nodeName + n.dataset.key : "", next = [...b.childNodes], stays = new Set(next.map(id).filter(Boolean)), old = new Map();
  for (const n of [...a.childNodes]) { const k = id(n); if (k) { if (stays.has(k) && !old.has(k)) old.set(k, n); else n.remove(); } }
  let at = a.firstChild;
  for (const y of next) {
    const k = id(y), x = k && old.get(k);
    if (x) { old.delete(k); if (x === at) at = at.nextSibling; else a.insertBefore(x, at); patch(x, y); }
    else if (!k && at && !id(at)) { const after = at.nextSibling; patch(at, y); at = after; }
    else a.insertBefore(y, at);
  }
  while (at) { const after = at.nextSibling; at.remove(); at = after; }
}
function put(html) {
  const n = document.createElement("div"), was = $("dialog"); n.innerHTML = html;
  // what closes shrinks away
  if (was && !$("dialog", n)) { const m = was.firstElementChild, r = m.getBoundingClientRect(), g = m.cloneNode(true); g.style.cssText += `;position:fixed;left:${r.left}px;top:${r.top}px;width:${r.width}px;height:${r.height}px;margin:0;z-index:60;animation:none;pointer-events:none`; document.body.append(g); g.animate([{}, { opacity: 0, scale: .82 }], { duration: calm.matches ? 1 : 150, easing: "ease-in" }).finished.then(() => g.remove()); }
  kids($("#app"), n);
  const d = $("dialog");
  if (d && !d.open) { d.showModal(); if (!d.contains(document.activeElement) || document.activeElement.nodeName === "BUTTON") $(".menu, .alert", d)?.focus({ preventScroll: true }); place(d); }
  const k = reel();
  if (k?.jump) { k.jump = false; slideTo(k.at, true); }
  keepStrips(); watch(); remember(); $$(".sheet").forEach(grip);
  $(".sheet.last")?.classList.toggle("up", $(".sheet.last").scrollTop > 130);
}
// A menu grows out of the button it belongs to
function place(d) {
  const m = $(".menu", d); if (!m) return;
  const a = anchor || { left: innerWidth / 2, right: innerWidth / 2, top: innerHeight / 2, bottom: innerHeight / 2 }, w = m.offsetWidth, h = m.offsetHeight, up = parseFloat(getComputedStyle(root).getPropertyValue("--up")) || 0;
  const x = Math.max(12, Math.min(innerWidth - w - 12, (a.left + a.right) / 2 > innerWidth / 2 ? a.right - w : a.left)), below = innerHeight - a.bottom > h + 24 || innerHeight - a.bottom > a.top, y = below ? Math.min(a.bottom + 8, innerHeight - h - 12) : Math.max(up + 12, a.top - h - 8);
  m.dataset.placed = "1"; m.style.cssText = `--x:${x}px;--y:${Math.max(up + 12, y)}px;--ox:${(a.left + a.right) / 2 - x}px;--oy:${below ? 0 : h}px`;
}

// ---- How it moves: pages slide over, sheets come up, a picture grows into the large one, rows glide to their new place

const calm = matchMedia("(prefers-reduced-motion: reduce)");
let moving = null, still = 0;
function go(change, kind, cls = kind === "push" || kind === "pop" || kind === "tab" ? "goes" : "rises") {
  if (!document.startViewTransition || calm.matches || document.hidden) return change();
  moving?.skipTransition();
  root.classList.add(...cls.split(" "));
  // until what's there has been looked at, nothing else is drawn
  const mine = still = Date.now() + Math.random(), run = () => { if (still === mine) still = 0; change(); };
  setTimeout(() => { if (still === mine) still = 0; }, 900);
  let t; try { t = document.startViewTransition({ update: run, types: [kind] }); } catch { t = document.startViewTransition(run); }
  moving = t; t.ready?.catch(() => {});
  t.finished.catch(() => {}).finally(() => { if (moving === t) { moving = null; root.classList.remove("goes", "rises", "zooms", "keeps"); } });
}
function glide(change) {
  if (!document.startViewTransition || calm.matches) return change();
  const names = () => { let n = 0; for (const e of $$(".list > [data-key]")) { const r = e.getBoundingClientRect(); if (r.bottom > -60 && r.top < innerHeight + 60 && n++ < 40) e.style.viewTransitionName = "k" + e.dataset.key.replace(/[^\w-]/g, "_"); } };
  names();
  go(() => { for (const e of $$(".list > [data-key]")) e.style.viewTransitionName = ""; change(); names(); }, "lists", "keeps");
  moving?.finished.catch(() => {}).finally(() => { for (const e of $$(".list > [data-key]")) e.style.viewTransitionName = ""; });
}
// The phone's own way back closes what's on top: as many steps in its history as things that are open
let depth = history.state?.depth || 0, away = {};
const layers = () => (menu ? 0 : 0) + (F && tab === "search" ? 1 : 0) + (open ? 1 : 0) + (V ? 1 : 0) + (panel ? 1 : 0) + (W ? 1 : 0);
function remember() {
  const n = paired && S ? layers() : 0;
  if (n === depth) return;
  try { if (n > depth) while (depth < n) history.pushState({ depth: ++depth }, ""); else { const by = n - depth; depth = n; history.go(by); } } catch {}
}
addEventListener("popstate", (e) => { depth = e.state?.depth || 0; let n = 9; while (layers() > depth && n--) closeTop(e.hasUAVisualTransition); });
function closeTop(now) {
  const end = W ? does.folderEnd : panel ? does.panelEnd : V ? does.viewEnd : open ? does.back : F ? does.findBack : null;
  if (now && end) { const s = document.startViewTransition; document.startViewTransition = null; try { end(); } finally { document.startViewTransition = s; } } else end?.();
}

function draw() {
  if (still || drag?.isConnected) return;
  if (!paired) return put(pairing());
  if (!S && IN) return put(unanswered());
  if (!S) return put(`<div class="pairing" data-key="wait"><img src="/icon.png" alt=""><h1>${APP}</h1><p>${lost > 2 ? "Your Mac isn't answering. It has to be on, awake and on the same network." : "Connecting to your Mac…"}</p>${lost > 2 ? "" : SPIN}</div>`);
  const over = !!(open || V || W || panel), n = S.downloads.filter((d) => d.phase === "working" || d.phase === "saving").length + S.lookups.length + waitsHere().length, page = { page: here, downloads, nas, torrents, history: past, search }[tab]();
  const tabs = ONLY ? [...(IN && !WHOLE ? [["page", "Page", "t_page", 0]] : []), ["torrents", "Torrents", "t_mag", 0]] : [...(IN && !WHOLE ? [["page", "Page", "t_page", 0]] : []), ["downloads", "Downloads", "t_down", n], ["nas", IN ? "NAS" : "Movies & TV", "t_film", 0], ["torrents", "Torrents", "t_mag", 0], ["history", "Finished", "t_done", 0]], at = tabs.findIndex((t) => t[0] === tab), can = !ONLY || !T || T.search;
  const sheets = [open && sheet(), V && viewer(), panel && panels[panel](), W && folderSheet()].filter(Boolean);
  put(`<div data-key="page" ${over ? "inert" : ""}><div class="top"><div>${page.left || (ONLY ? "" : round("gear", "Settings", "panel", "settings"))}</div><b aria-hidden="true"><span>${esc(page.title)}</span></b><div class="end">${page.right || ""}</div></div>
    <main data-key="${tab}${F && tab === "search" ? F : ""}"><h1>${esc(page.title)}</h1>${lostNote()}${page.body}</main><div class="under ${page.bar ? "more" : ""}"></div>${page.bar || ""}
    <nav class="tabs"><div class="gl" style="--n:${tabs.length};${ONLY ? `max-width:${75 * tabs.length}px` : ""}"><i class="lens ${at < 0 ? "off" : ""}" style="--at:${Math.max(0, at)}"></i>${tabs.map(([k, t, i, c]) => `<button data-act="tab" data-id="${k}" ${k === tab ? 'aria-current="page"' : ""}>${svg(i)}<span>${t}</span>${c ? `<em aria-label="${c} running">${c}</em>` : ""}</button>`).join("")}</div>${can ? `<button class="gl round" data-act="tab" data-id="search" aria-label="Search" ${tab === "search" ? 'aria-current="page"' : ""}>${svg("look")}</button>` : ""}</nav></div>
    ${over ? '<div class="shade" data-key="shade" data-act="closeTop"></div>' : ""}${sheets.map((s, i) => i === sheets.length - 1 ? s.replace('class="sheet', 'class="sheet last') : s.replace('class="sheet', 'inert class="sheet')).join("")}${menu ? menu() : ""}`);
}

// ---- Pieces

const round = (icon, label, a, id = "", cls = "gl") => `<button class="${cls} round" aria-label="${esc(label)}" data-act="${a}" data-id="${esc(id)}">${svg(icon)}</button>`;
const pair = (...l) => { const b = l.filter(Boolean); return b.length ? `<div class="gl pair">${b.map(([icon, label, a, id = ""]) => `<button aria-label="${esc(label)}" data-act="${a}" data-id="${esc(id)}">${svg(icon)}</button>`).join("")}</div>` : ""; };
const ic = (n, label, a, id = "", c = "") => `<button class="ic ${c}" aria-label="${esc(label)}" data-act="${a}" data-id="${esc(id)}">${svg(n)}</button>`;
const opts = (l, on) => l.map(([k, t]) => `<option value="${esc(k)}" ${String(k) === String(on) ? "selected" : ""}>${esc(t)}</option>`).join("");
const said = (l, on) => l.find((x) => String(x[0]) === String(on))?.[1] ?? "";
const section = (title, body, link = "", foot = "") => `<section>${title || link ? `<div class="head"><h2>${title}</h2>${link}</div>` : ""}${body}${foot ? `<p class="foot">${foot}</p>` : ""}</section>`;
const group = (l, cls = "") => `<div class="group ${cls}">${l.filter(Boolean).join("")}</div>`;
const link = (t, a, id = "") => `<button class="link" data-act="${a}" data-id="${esc(id)}">${t}</button>`;
const cell = (t, v, o = {}) => `<${o.act ? "button" : "div"} class="cell ${o.cls || ""}" ${o.key ? `data-key="${esc(o.key)}"` : ""} ${o.act ? `data-act="${o.act}" data-id="${esc(o.id || "")}"` : ""}>${o.icon ? svg(o.icon) : ""}<div>${t}${o.sub ? `<p>${o.sub}</p>` : ""}</div>${v || o.next ? `<span class="v">${v ? `<span>${v}</span>` : ""}${o.next ? svg("next") : ""}</span>` : ""}</${o.act ? "button" : "div"}>`;
const choose = (t, a, l, on, id = "", icon = "") => `<label class="cell choose">${icon ? svg(icon) : ""}<div>${t}</div><span class="v"><span>${esc(said(l, on))}</span>${svg("chev")}</span><select class="pick" data-act="${a}" data-id="${esc(id)}" aria-label="${esc(t)}">${opts(l, on)}</select></label>`;
const flip = (t, a, on, sub = "") => `<label class="cell"><div>${t}${sub ? `<p>${sub}</p>` : ""}</div><input type="checkbox" switch data-act="${a}" ${on ? "checked" : ""}></label>`;
const nothing = (t, s, more = "") => `<div class="none">${GLIDER}<h2>${t}</h2><p>${s}</p>${more}</div>`, waiting = (t) => `<div class="none">${SPIN}<p>${t}</p></div>`;
const field = (a, name, value, hint, o = {}) => `<form class="field" ${o.id ? `id="${o.id}"` : ""} data-act="${a}" ${o.style ? `style="${o.style}"` : ""}>${svg(o.icon || "look")}<input type="${o.type || "search"}" name="${name}" ${o.live ? `data-act="${o.live}"` : ""} value="${esc(value)}" autocapitalize="off" autocorrect="off" spellcheck="false" enterkeyhint="${o.key || "search"}" placeholder="${esc(hint)}" aria-label="${esc(o.label || hint)}">${o.wipe ? `<button type="button" class="round wipe" data-act="wipe" data-id="${o.live}" aria-label="Clear">${svg("nope")}</button>` : `<button class="round go" aria-label="${o.go || "Search"}">${svg("go")}</button>`}</form>`;
// a number stays with what it counts, and a dot with what's before it, so no line begins with one
const tie = (t) => esc(t).replace(/ ·/g, "\u00a0·").replace(/(\d) (?=(?:[KMGT]B(?:\/s)?|hr|min|sec|days?)\b)/g, "$1\u00a0");
const line = (t, tone = "", icon = "") => t ? `<p class="d ${tone}">${icon}${tie(t)}</p>` : "";
const act_ = (a, id, label, glyph) => `<button class="act_" data-act="${a}" data-id="${esc(id)}" aria-label="${label}">${svg(glyph)}</button>`;
const meter = (p) => `<span class="meter"><i style="transform:scaleX(${part(p).toFixed(3)})"></i></span>`;
// How far something is: the same green bar as on the Mac, at the lower edge of its picture or between its lines
const gauge = (p, rest) => `<span class="meter going ${rest ? "rest" : ""}" role="progressbar" aria-label="Progress" aria-valuemin="0" aria-valuemax="100" aria-valuenow="${Math.round(part(p) * 100)}"><i style="transform:scaleX(${part(p).toFixed(3)})"></i></span>`;
const lostNote = () => lost > 2 ? '<div class="lost" role="alert">Your Mac stopped answering. It may be asleep, or this phone may be away from home without Tailscale. This picks up again by itself.</div>' : "";

// The Mac's own words about something: [text, symbol, tone, how far, at work]
const note = (n) => n[0] ? line(n[0], n[2] === "plain" ? "" : n[2], n[4] ? SPIN : n[1] ? svg(SF[n[1]] || "info") : "") : "";
const stand = (brief) => { const R = ONLY ? T?.room : S.room, o = ONLY || S.nasOK, one = (k) => { const d = R?.find((d) => d.k === k); return d ? `<span class="${d.low ? "low" : ""}">${k === "mac" ? "Mac" : "NAS"} ${near(d.free)} free</span>` : ""; }; return `<button class="status" data-act="panel" data-id="settings">${ONLY ? "" : `<i class="dot ${o ? "on" : S.nasBusy ? "wait" : ""}"></i>`}<span>${[o ? brief ? `NAS connected${{ wifi: " by Wi-Fi", wired: " by cable" }[S.route] || ""}` : one("nas") || (ONLY ? "" : "NAS connected") : S.nasBusy ? "Connecting to the NAS…" : "NAS not connected", brief ? "" : one("mac")].filter(Boolean).join(" · ")}</span>${svg("next")}</button>`; };
const rooms = () => { const R = ONLY ? T?.room : S.room; return R?.length ? `<div class="rooms">${R.map((d) => `<div class="${d.low ? "low" : ""}"><b>${svg(d.k === "mac" ? "mac" : "drive")}${d.k === "mac" ? "Mac" : "NAS"}<small>${near(d.total)}</small></b><p><strong>${size(d.free)}</strong> free</p>${meter(d.total ? 1 - d.free / d.total : 0)}</div>`).join("")}</div>` : ""; };

// ---- How the lists look on this phone: rows, tiles or large pictures, as large as you like them

const LK = { web: { way: "list", list: 24, grid: 25 }, nas: { way: "list", list: 24, grid: 25 }, tor: { way: "list", list: 24, grid: 25, sort: "new" }, res: { way: "list", list: 24, grid: 25 }, past: { way: "list", list: 24, grid: 25 } };
try { const had = JSON.parse(keep("looks") || "{}"); for (const k in LK) if (had[k]) { if ("tiles" in had[k]) { had[k].way = had[k].tiles ? "grid" : "list"; delete had[k].tiles; } Object.assign(LK[k], had[k]); } } catch {}
const keepLooks = () => keep("looks", JSON.stringify(LK)), WAYS = [["list", "List", "rows"], ["grid", "Icons", "tiles"], ["big", "Gallery", "big"]];
const wide = (k) => { const l = LK[k]; return l.way === "big" ? 360 : l.way === "grid" ? 104 + l.grid * 2.6 : 84 + l.list * .9; };
const listOf = (k) => `class="list ${LK[k].way === "grid" ? "tiles" : LK[k].way === "big" ? "big" : "group" + (wide(k) > 128 ? " large" : "")}" style="--w:${wide(k)}px"`;
const viewIcon = (k) => [WAYS.find((w) => w[0] === LK[k].way)[2], "View", "views", k];
const viewPart = (k) => { const l = LK[k]; return `<div class="seg" role="group" aria-label="View" style="--n:3;--at:${WAYS.findIndex((w) => w[0] === l.way)}">${WAYS.map(([w, t, i]) => `<button data-act="way" data-id="${k}:${w}" aria-label="${t}" aria-pressed="${l.way === w}">${svg(i)}</button>`).join("")}</div>${l.way === "big" ? "" : `<label class="sizer">${svg("photo")}<input type="range" min="0" max="100" value="${l.way === "grid" ? l.grid : l.list}" style="--p:${l.way === "grid" ? l.grid : l.list}%" data-act="wide" data-id="${k}" aria-label="Size of the pictures">${svg("photo")}</label>`}`; };

// Pictures of something. Which one of each is in view stays the same while others arrive.
const AT = {}, tries = {}, PX = {}, mine = (p) => !/[/:]/.test(p);
const src = (p, large) => mine(p) ? `/api/pic/${p}/${large ? "b" : "s"}` : p;
function shot(key, name, P, o = {}) {
  const at = Math.max(0, P.indexOf(AT[key])), large = o.in && LK[o.in].way !== "list" && wide(o.in) * devicePixelRatio > 640, img = (p) => `<img src="${esc(src(p, large))}" alt="" loading="lazy" referrerpolicy="no-referrer">`, more = `${o.square ? "square" : ""}" data-of="${esc(key)}" ${o.ask ? `data-pics="${esc(o.ask === true ? key : o.ask)}"` : ""}`;
  if (P.length < 2) return `<div class="shot ${more} data-key="one"><button data-act="${o.tap || "view"}" data-id="${esc(o.tap ? o.id : key)}" tabindex="-1" aria-label="${P.length ? "Picture" : "No pictures yet"}: ${esc(name)}">${P.length ? img(P[0]) : o.busy ? SPIN : svg(o.glyph || "film")}</button>${o.bar || ""}</div>`;
  const n = Math.min(9, P.length), dot = Math.round(at * (n - 1) / (P.length - 1));
  return `<div class="shot ${more} data-key="many"><div class="strip" data-id="${esc(key)}" role="group" aria-roledescription="carousel" aria-label="${P.length} pictures: ${esc(name)}">${P.map((p, i) => `<button data-key="${esc(p)}" data-act="${o.tap || "view"}" data-id="${esc(o.tap ? o.id : key)}" tabindex="-1" aria-label="Picture ${i + 1} of ${P.length}">${img(p)}</button>`).join("")}</div><div class="dots" aria-hidden="true">${[...Array(n)].map((_, i) => `<i class="${i === dot ? "on" : ""}"></i>`).join("")}</div>${o.bar || ""}</div>`;
}
let held = 0;
function keepStrips() {
  if (Date.now() - held < 700) return;
  for (const s of $$(".strip")) {
    const i = AT[s.dataset.id] ? [...s.children].findIndex((b) => b.dataset.key === AT[s.dataset.id]) : -1;
    if (i >= 0 && s.clientWidth && Math.abs(s.scrollLeft - i * s.clientWidth) > s.clientWidth / 2) s.scrollLeft = i * s.clientWidth;
  }
}
const row = (o) => `<article class="row ${o.P ? "" : "bare"} ${o.lead ? "led" : ""} ${o.stack ? "stack" + (o.on ? " opened" : "") : o.on ? "on" : ""} ${o.level ? "deep" : ""}" ${o.level ? `style="--deep:${o.level}"` : ""} data-key="${esc(o.key)}" ${o.menu ? `data-hold="${o.menu}" data-id="${esc(o.id)}"` : ""}>${o.lead || ""}${o.P ? shot(o.key, o.name, o.P, o) : ""}<div class="txt"><button class="t" data-act="${o.tap || "view"}" data-id="${esc(o.tap ? o.id : o.key)}"><span>${tidy(o.name)}</span></button>${o.lines.filter(Boolean).join("")}</div><div class="ends ${o.ends ? "has" : ""}">${o.ends || ""}${o.menu ? ic("more", "More", o.menu, o.id, "dim any") : ""}</div></article>`;

// What belongs together is one row that opens: a show, an album, a series of films. The Mac works out what that is, here it's only cut down to what's on the page
const OPEN = new Set((() => { try { return JSON.parse(keep("opened") || "[]"); } catch { return []; } })()), BUNCH = {};
const OF = { show: ["episode", "episodes"], season: ["episode", "episodes"], films: ["movie", "movies"], album: ["song", "songs"], artist: ["album", "albums"] };
const unfold = (ids, on) => { for (const i of ids) OPEN[on ? "add" : "delete"](i); keep("opened", JSON.stringify([...OPEN].slice(-300))); };
const WHERE = { j: "web", m: "nas", h: "past" }, within = (b) => [b.b, ...b.l.filter((n) => n.b).flatMap(within)], whole = (b) => b.l.reduce((n, x) => n + (x.b ? whole(x) : 1), 0);
function grow(l, letter, trees, typed, name) {
  const by = new Map(l.map((x, i) => [letter + x.id, { x, at: i }])), used = new Set(), out = [];
  const cut = (n, over) => {
    if (n.i) { const e = by.get(n.i); if (!e) return null; used.add(n.i); return over || !typed || fits(name(e.x), typed) ? { ...e, n: n.n } : null; }
    const all = over || !!typed && fits(n.t, typed);
    let kids = n.l.map((m) => cut(m, all)).filter(Boolean);
    if (kids.length === 1 && kids[0].kids) { const [k] = kids; kids = k.b.k === "season" ? k.kids.map((m) => m.n ? { ...m, n: k.b.t + ", " + m.n } : m) : k.kids; }      // one season is no reason for a row of its own
    const leaves = kids.flatMap((m) => m.leaves || [m]);
    return leaves.length > 1 ? { b: n, kids, leaves, at: Math.min(...leaves.map((m) => m.at)), found: !!typed && !all } : leaves.length ? { ...leaves[0], n: "" } : null;
  };
  const tops = (trees || []).map((n) => cut(n)).filter(Boolean);
  for (const [k, e] of by) if (!used.has(k) && (!typed || fits(name(e.x), typed))) tops.push({ ...e, n: "" });
  tops.sort((a, b) => a.at - b.at);
  const walk = (l, level) => { for (const m of l) { if (!m.b) { out.push({ ...m, level }); continue; } const on = OPEN.has(m.b.b) || m.found; BUNCH[m.b.b] = { ...m, letter }; out.push({ ...m, level, on }); if (on) walk(m.kids, level + 1); } };
  walk(tops, 0);
  return out;
}
// In a list what's in it is moved in a little, among pictures it lies on a sheet of its own
function grown(l, letter, one) {
  const flat = LK[WHERE[letter]].way === "list"; let html = "", deep = 0, last = "";
  for (const m of l.slice(0, 260)) {
    for (; deep > m.level; deep--) if (!flat) html += "</div>";
    for (; deep < m.level; deep++) if (!flat) html += `<div class="inner" data-key="in ${esc(last)}">`;
    html += m.b ? bunch(m, letter) : one(m.x, m); if (m.b) last = m.b.b;
  }
  for (; deep > 0; deep--) if (!flat) html += "</div>";
  return html;
}
function bunch(m, letter) {
  const b = m.b, n = m.leaves.length, all = whole(b), x = m.leaves[0].x, first = letter + x.id, music = b.k === "album" || b.k === "artist", P = b.pic && !bad[b.pic] ? [b.pic] : own(first, x.picture).slice(0, 1), p = b.notes.find((n) => typeof n[3] === "number")?.[3], bar = n === all && p >= 0 ? gauge(p) : "";
  return row({ key: b.b, id: b.b, tap: "bunch", menu: "bunchMenu", name: b.t, P, ask: first, square: music, glyph: music ? "note" : "film", in: WHERE[letter], level: m.level, stack: true, on: m.on, bar,
    lines: n < all ? [line(`${n} of ${count(all, ...(OF[b.k] || ["item"]))}`)] : [line(b.line), bar, ...b.notes.map(note)], ends: `<button class="ic turn" aria-expanded="${!!m.on}" aria-label="${m.on ? "Hide" : "Show"} what's in ${esc(b.t)}" data-act="bunch" data-id="${esc(b.b)}">${svg("chev")}</button>` });
}

// Stills are made on the Mac when somebody looks: what's on screen is asked for
const seen = new Set(), watched = new WeakSet();
const eye = new IntersectionObserver((l) => { let fresh = false; for (const e of l) { const k = e.target.dataset.pics; if (!k) continue; if (e.isIntersecting) { seen.add(k); fresh ||= !PX[k]; } else seen.delete(k); } if (fresh) { clearTimeout(eyeSoon); eyeSoon = setTimeout(readPics, 120); } }, { rootMargin: "260px" });
let eyeSoon, reading = false;
function watch() { for (const e of $$("[data-pics]")) if (!watched.has(e)) { watched.add(e); eye.observe(e); } }
async function readPics() {
  if (ONLY || reading || !paired) return;
  const now = Date.now(), ids = [...seen, ...(web() ? [V.from + V.id] : [])].filter((k) => !PX[k] || now - PX[k].at > (PX[k].b ? 1500 : 20000)).slice(0, 40);
  if (!ids.length) return;
  reading = true;
  try { const r = await api("pics", { ids }); for (const k of ids) PX[k] = { p: [], ...(PX[k] || {}), ...(r.pics?.[k] || {}), at: Date.now() }; draw(); } catch {}
  reading = false;
}
const own = (key, first) => { const p = PX[key]?.p; return p?.length ? p : first && /^https?:/.test(first) && !bad[first] ? [first] : []; };

// ---- Pairing

const pairing = () => IN ? `<div class="pairing" data-key="pairing"><img src="${ICON}" alt=""><h1>${APP}</h1><p>Mediawright doesn't know this browser yet. Open any page with a video, click the Mediawright button in the toolbar once, and then try again.</p><button class="main wide" data-act="tryAgain">Try Again</button></div>` : `<div class="pairing" data-key="pairing"><img src="/icon.png" alt=""><h1>${APP}</h1><p>On your Mac, ${ONLY ? "open the Tools menu in Sharewright, choose Control From Phone" : "open Mediawright, then Settings, then Phone"}, and click Show a Code.</p>
  <form data-act="pair"><input type="text" name="code" inputmode="numeric" autocomplete="one-time-code" maxlength="7" aria-label="Six-digit code" placeholder="000000"><button class="main wide">Pair This Phone</button></form></div>`;

// ---- Downloads

const linkField = (style = "") => field("add", "text", "", "Paste a link or type a title", { icon: "link", type: "text", key: "go", go: "Find", label: "A link, or a title to look for", style });
const posted = () => sending() ? [row({ key: "post", id: "", tap: post.bad ? "postAgain" : "", name: post.text, busy: !post.bad, lines: [line(post.bad ? `Your Mac didn't answer. ${TAP} to try again` : "Sending it to your Mac…", post.bad ? "bad" : "", post.bad ? svg("alert") : SPIN)], ends: post.bad ? ic("nope", "Forget it", "postEnd", "", "dim") : " " })] : [];
const lookups = () => group([...posted(), ...S.lookups.map((w) => row({ key: "w" + w.id, id: w.id, tap: "look", name: w.title, P: /^(https?:|\/api\/)/.test(w.picture) && !bad[w.picture] ? [w.picture] : [], busy: w.busy, lines: [line(w.phase === "ready" && !w.busy ? `Ready. ${TAP} to choose and download` : w.line || "Looking…", w.phase === "failed" ? "bad" : w.phase === "ready" && !w.busy ? "good" : "", w.busy ? SPIN : "")], ends: `<span class="ic dim">${svg("next")}</span>` }))], "list").replace("<div", '<div style="--w:96px"');
const sending = () => !!post && !S.lookups.some((w) => w.asked === post.n);
const looking = () => S.lookups.length || S.many || sending() ? section("Looking Up", S.lookups.length || sending() ? lookups() : "", S.many ? link("Drop the Rest", "web.dropMany") : S.lookups.some((w) => !w.busy) ? link("Clear", "clearLooks") : "", S.many ? `${count(S.many, "more video")} ${S.many === 1 ? "waits for its" : "wait for their"} turn.` : "") : "";
// What's new on the pages you follow, the newest page first
const newOnes = (l = S.follows || []) => l.flatMap((p) => p.new.map((v) => ({ ...v, of: p })));
const newOne = (v) => row({ key: "f" + v.key, id: v.of.id + " " + v.key, tap: "followGet", name: v.title, P: v.pic && !bad[v.pic] ? [v.pic] : [], menu: "followMenu", lines: [line([v.seconds ? clock(v.seconds) : "", v.of.title].filter(Boolean).join(" \u00b7 "))], ends: ic("down", "Download", "followGet", v.of.id + " " + v.key) });
// A page you follow: its name, and its newest videos side by side. What you do with the page itself is in its menu.
let Y = null, yHash = ""; const wholly = new Set();
const followed = (p) => { const l = p.videos || [], whole = wholly.has(p.id), news = l.filter((v) => v.new).length;
  return `<section class="followed" data-key="${p.id}"><div class="head">${p.face && !bad[p.face] ? `<img class="face" src="${esc(p.face)}" alt="" referrerpolicy="no-referrer">` : ""}<div><h2>${esc(p.title)}</h2><p class="d">${esc([p.title === p.site ? "" : p.site, l.length ? count(l.length, "video") : p.busy ? "checking now" : ""].filter(Boolean).join(" \u00b7 "))}</p></div>${p.busy ? SPIN : ""}${l.length > 4 ? link(whole ? "Show Less" : "Show All", "followAll", p.id) : ""}${ic("more", "More", "followPage", p.id, "dim any")}</div>
    ${p.trouble ? `<p class="d bad">${svg("alert")}${esc(p.trouble)}</p>` : ""}${news > 1 ? `<button class="main wide" data-act="follow.get" data-id="${p.id}">Download ${news} New</button>` : ""}
    ${l.length ? `<div class="${whole ? "vids" : "vids shelf"}">${(whole ? l : l.slice(0, 20)).map((v) => vid(v, p)).join("")}</div>` : p.videos && !p.busy || p.trouble ? "" : `<div class="vids shelf" aria-hidden="true">${[1, 2, 3].map((n) => `<article class="vid" data-key="${n}"><div class="shot"></div></article>`).join("")}</div>`}</section>`; };
const vid = (v, p) => `<article class="vid" data-key="${esc(v.key)}" data-hold="followMenu" data-id="${esc(p.id + " " + v.key)}"><button data-act="followLook" data-id="${esc(v.url)}"><div class="shot">${v.pic && !bad[v.pic] ? `<img src="${esc(v.pic)}" alt="" loading="lazy" referrerpolicy="no-referrer">` : svg("film")}${v.new ? '<b class="new">New</b>' : ""}${v.seconds ? `<span class="len">${clock(v.seconds)}</span>` : ""}</div><span class="t">${esc(v.title)}</span></button><div class="below"><p class="d ${v.saved ? "good" : ""}">${v.busy ? SPIN + "Downloading" : v.saved ? svg("ok") + "Saved" : v.date ? esc(since(v.date)) : ""}</p>${v.busy || v.saved ? "" : ic("down", "Download " + esc(v.title), "followGet", p.id + " " + v.key)}</div></article>`;
function downloads() {
  const news = newOnes(), D = S.downloads, now = D.filter((d) => d.phase !== "done"), done = D.filter((d) => d.phase === "done");
  return { title: "Downloads", right: pair(D.length && viewIcon("web"), ["more", "More", "webMenu"]), body: `${stand()}${linkField("margin-top:10px")}
    ${S.resting.length ? `<p class="foot">${esc(S.resting.join(" and "))} won't take more searches for now, so another search site is used.</p>` : ""}
    ${saving(true)}
    ${looking()}
    ${news.length ? section("New on Your Pages", `<div ${listOf("web")}>${news.slice(0, 6).map(newOne).join("")}</div>`, link(news.length > 6 ? `Show All ${news.length}` : "Show Pages", "panel", "follows")) : ""}
    ${now.length ? section(S.lookups.length || sending() || done.length || news.length ? "Downloading" : "", `<div ${listOf("web")}>${grown(grow(now, "j", S.trees?.web), "j", download)}</div>`) : ""}
    ${done.length ? section("Done", `<div ${listOf("web")}>${grown(grow(done, "j", S.trees?.web), "j", download)}</div>`, link("Clear", "web.clearFinished")) : ""}
    ${D.length || S.lookups.length || sending() || news.length ? "" : nothing("No Downloads", "Paste the address of a page with a video, or type a title. It downloads on your Mac.")}` };
}
const jobAct = (d) => d.live && d.phase === "working" ? ["Stop and Save", "job.stop", "stop"] : !d.live && (d.phase === "working" || d.phase === "waiting") ? ["Pause", "job.pause", "pause"] : d.phase === "paused" || d.phase === "failed" ? ["Resume", "job.resume", d.phase === "failed" ? "again" : "play"] : null;
function download(d, m = {}) {
  const a = jobAct(d), key = "j" + d.id, on = d.phase === "working" || d.phase === "saving", bar = (on || d.phase === "paused") && d.p > 0 ? gauge(d.p, !on) : "";
  return row({ key, id: d.id, level: m.level, menu: "jobMenu", name: m.n || d.title, P: own(key, d.picture), ask: true, in: "web", bar, lines: [line(d.line || d.detail), bar, ...(d.notes || [[{ waiting: "Waiting its turn", paused: "Paused" }[d.phase] || d.message, "", { done: "good", failed: "bad" }[d.phase] || "plain"]]).map(note)], ends: a ? act_(a[1], d.id, a[0], a[2]) : "" });
}

// ---- From the Mac onto this phone. The Mac gives each file an address, the phone's browser loads it like any other download and asks where to put it, and the Mac
// says here how much of it has arrived. A browser can take one at a time, so they go one after the other.

let K = null, later = false;                                    // what's being chosen to be saved, and whether a look-up's video comes here afterwards
const hither = new Set();                                       // searches whose torrents come here
const line_ = new Set(), went = new Set((() => { try { return JSON.parse(sessionStorage.getItem("went") || "[]"); } catch { return []; } })());
let latest = null;
const waitsHere = () => PHONE ? (S?.saves || []).filter((s) => !s.done && !s.gone) : [];
const hint_ = () => `${BROWSER === "your browser" ? "Your browser" : BROWSER} asks where to put ${K?.on.size > 1 ? "each of them, one after the other" : "it"}. Leave it open until it's through.`;
function saveRow(s) {
  const some = Math.min(2e7, s.size / 20), still_ = s.quiet > (s.got > some ? 5 : 1.3), at = `${Math.floor(100 * s.got / Math.max(1, s.size))}%`, left = s.rate > 1e4 ? eta(Math.round((s.size - s.got) / s.rate)) : "";
  const [t, tone, i] = s.gone ? ["It isn't on your Mac any more", "bad", "alert"] : s.done ? [`On your ${PHONE === "This Device" ? "device" : PHONE}${s.after ? ". " + s.after : ""}`, /^It's/.test(s.after) ? "warn" : "good", "ok"]
    : s.live && !still_ ? [[`${size(s.got)} of ${size(s.size)}`, s.rate > 1e4 ? size(s.rate) + "/s" : "", left].filter(Boolean).join(" · "), "", ""]
    : s.live ? s.got > some ? [`Waiting at ${at}. Leave ${BROWSER} open`, "", "clock"] : [`Tap Download in ${BROWSER}`, "ink", "down"]
    : s.got > some ? [`Stopped at ${at}. Tap to start it again`, "bad", "alert"] : [`Ready, ${size(s.size)}. Tap to save it here`, "good", "down"];
  return row({ key: "k" + s.id, id: s.id, tap: s.done || s.gone ? "saveMenu" : "saveGo", menu: "saveMenu", name: s.name, lines: [s.live && s.got > some ? gauge(s.got / Math.max(1, s.size), still_) : "", line(t, tone, i ? svg(i) : SPIN)], ends: s.done || s.gone ? ic("nope", "Take it off this list", "saveDrop", s.id, "dim") : s.live ? act_("saveStop", s.id, "Stop", "stop") : ic("down", "Save it here", "saveGo", s.id) });
}
function saving(all) {
  const l = PHONE ? (S.saves || []).filter((s) => all || !s.done && !s.gone) : [], over = l.filter((s) => s.done).length;
  return l.length ? section(`Saving to ${PHONE}`, group(l.map(saveRow), "list"), over > 1 ? link("Clear", "saveClear") : "") : "";
}
// The next one starts by itself when the one before is through, and only what was asked for here or was meant for here from the start
function handOver() {
  const l = waitsHere();
  if (!l.length || document.hidden || menu || l.some((s) => s.live)) return;
  const before = latest && byId(S.saves, latest);
  if (before && !before.done && !before.gone) return;
  const s = l.find((s) => (line_.has(s.id) || s.self) && !went.has(s.id));
  if (s) does.saveGo(s.id);
}
function saveSheet() {
  const one = K.files.length === 1, l = K.files.filter((f) => K.on.has(f.k)), all = l.length === K.files.length, b = l.reduce((n, f) => n + f.size, 0), near_ = K.files.every((f) => f.here), way = K.of[0][0] === "m";
  const why = K.may ? all || K.of[0][0] !== "t" ? "" : "Choose all of them to have the torrent deleted afterwards." : near_ ? way ? `It stays on your Mac too, because it's on its way to the NAS.` : one ? "It stays on your Mac too." : "They stay on your Mac too." : `${one ? "It stays" : "They stay"} on your NAS too.`;
  const off_ = why ? `<p class="foot">${esc(why)}</p>` : `<section style="margin-top:16px">${group([flip("Delete From My Mac Afterwards", "saveOff", K.clears, `Once ${l.length > 1 ? "they have" : "it has"} arrived here, and only into the Trash`)])}</section>`;
  return `<section class="sheet barred" data-key="save" role="dialog" aria-modal="true" aria-label="Save to ${PHONE}">${panelHead(`Save to ${PHONE}`)}<div class="body">${one ? "" : off_}
    ${one ? "" : `<div class="head" style="margin-top:14px"><span class="d">${l.length} of ${K.files.length} chosen${b ? ", " + size(b) : ""}</span>${link(all ? "Select None" : "Select All", "saveAll", all ? "" : "1")}</div>`}
    <section style="margin-top:${one ? 16 : 8}px"><div class="group">${K.files.map((f) => one ? `<div class="cell">${svg(fileIcon(f.name))}<div>${tidy(f.name)}</div><span class="v whole">${size(f.size)}</span></div>`
      : `<label class="cell choose" style="--in:54px" data-key="${esc(f.k)}"><input type="checkbox" data-act="saveOne" data-id="${esc(f.k)}" ${K.on.has(f.k) ? "checked" : ""}><span class="mark">${svg("check")}</span><div>${tidy(f.name)}<p>${size(f.size)}</p></div></label>`).join("")}</div></section>
    ${one ? off_ : ""}</div>
    <footer class="one"><button class="main wide" data-act="saveNow" ${l.length && !K.busy ? "" : "disabled"}>${svg("down")}Save${one ? "" : " " + count(l.length, "File")}</button><p class="foot" style="text-align:center;margin:0">${esc(hint_())}</p></footer></section>`;
}
const comesHere = (on, a = "later") => `<label class="cell here"><div>Then Move It to ${MINE}<p>It's deleted from your Mac afterwards</p></div><input type="checkbox" switch data-act="${a}" ${on ? "checked" : ""}></label>`;

// ---- Movies and shows on their way to the NAS

const state = (i) => i.held ? "held" : i.work === "running" || i.upload === "copying" || i.upload === "verifying" || i.status === "checking" ? "running" : i.upload === "failed" || i.status === "damaged" || i.status === "error" ? "trouble" : i.work === "finished" || i.upload === "done" ? "done" : "waiting";
const NAS = { off: "Your Mac can't reach it. Check that the NAS is on and that your Mac is on your home network.", dropped: "The NAS is on, but your Mac lost its connection to it.", stuck: "Your Mac is connected to it, but it stopped answering.", permission: "The NAS is on and connected, but macOS keeps this new version of Mediawright out until you allow it. Only you can do that, on the Mac: unlock it and click Allow. To end this for good, open System Settings, Privacy & Security, Full Disk Access, and turn on Mediawright.", jammed: "The NAS is on and connected, but macOS keeps Mediawright out without asking whether that's all right. Restart your Mac, then it goes on by itself. Nothing on the list is lost.", denied: "The NAS is on, but your Mac was told not to let Mediawright open it. On the Mac, open System Settings, Privacy & Security, Full Disk Access, and turn on Mediawright.", login: "The NAS is on, but the password saved on your Mac didn't work. On the Mac, choose Connect to NAS in Mediawright and sign in once." };
const nasCard = () => S.nasOK ? "" : `<div class="card" style="margin-top:12px"><h3>The NAS Isn't Connected</h3><p>${NAS[S.nasWhy] || "Checking why…"}</p>${["permission", "denied", "jammed"].includes(S.nasWhy) ? "" : `<button class="main wide" data-act="nas.connect" ${S.nasBusy ? "disabled" : ""}>${S.nasBusy ? "Connecting…" : "Connect NAS"}</button>`}</div>`;
function nas() {
  const A = S.items.filter((i) => !gone.has(i.id)), n = (k) => A.filter((i) => state(i) === k).length, l = grow(A.filter((i) => nasShow === "all" || state(i) === nasShow), "m", S.trees?.nas, nasFind, (i) => i.name + " " + (i.title || "")), now = S.busy || (S.paused ? "Paused" : S.lanes || (A.length ? "Nothing is running" : ""));
  const ready = A.some((i) => i.status === "waiting") && !S.busy, kinds = [["all", "All", A.length], ["running", "Running", n("running")], ["waiting", "Waiting", n("waiting")], ["held", "Paused", n("held")], ["trouble", "Trouble", n("trouble")], ["done", "Done", n("done")]].filter((k) => k[2] || k[0] === nasShow);
  return { title: "Movies & TV", right: pair(A.length && viewIcon("nas"), ["more", "More", "nasMenu"]), body: `${stand(true)}${nasCard()}${saving()}${rooms()}
    ${now || ready || S.canCopy ? `<div class="card" style="margin-top:12px"><p class="ink">${esc(now)}</p>${ready || S.canCopy || S.paused ? `<div class="pack even">${S.paused ? '<button class="main small" data-act="nas.resume">Resume All</button>' : ""}${ready ? '<button class="plain small" data-act="nas.check">Check Now</button>' : ""}${S.canCopy ? '<button class="main small" data-act="nas.copy">Copy to NAS</button>' : ""}</div>` : ""}</div>` : ""}
    ${A.length ? `${A.length > 7 || nasFind ? field("none", "text", nasFind, "Search Movies & TV", { live: "nasFind", wipe: true, style: "margin-top:14px" }) : ""}${kinds.length > 2 ? `<div class="pills">${kinds.map(([k, t, c]) => `<button class="pill" data-act="nasShow" data-id="${k}" aria-pressed="${k === nasShow}">${t}<i>${c}</i></button>`).join("")}</div>` : ""}
    <section style="margin-top:16px">${nasShow === "done" && A.some(arrived) ? `<div class="head"><h2>Done</h2>${link("Clear", "clearDone")}</div>` : ""}<div ${listOf("nas")}>${grown(l, "m", item)}</div>${l.length ? "" : '<div class="none"><p>Nothing fits.</p></div>'}</section>` : nothing("Nothing on Its Way", "Add movies on your Mac and they show up here.")}` };
}
// Off the list once they've arrived. They stay on the NAS, and under Finished. The Mac notes an arrival every few seconds, so one that has only just come waits that long
const came = {}, gone = new Set(), arrived = (i) => state(i) === "done" && i.upload === "done";
async function clearDone() {
  const l = S.items.filter((i) => arrived(i) && !gone.has(i.id)), all = l.length;
  if (!all) return;
  l.forEach((i) => gone.add(i.id)); glide(() => { menu = null; if (nasShow === "done") nasShow = "all"; draw(); });
  say(`${count(all, "movie or episode", "movies and episodes")} cleared`);
  if ((await api("do", { do: "nas.clearDone" }).catch(() => ({}))).ok) return tick(true);              // the app as it was before Dec 31 only takes them one by one
  for (const i of l.sort((a, b) => came[a.id] - came[b.id])) {
    await new Promise((r) => setTimeout(r, Math.max(0, came[i.id] + 9000 - Date.now())));
    const r = await api("do", { do: "item.remove", id: i.id }).catch(() => ({ why: MAC }));
    if (!r.ok) { gone.delete(i.id); say(r.why || "That didn't work"); }
  }
  tick(true);
}
const itemAct = (i) => { const s = state(i); return s === "held" ? ["Resume", "item.resume", "play"] : i.work === "running" || s === "waiting" && i.work === "queued" ? ["Pause", "item.pause", "pause"] : i.upload === "failed" ? ["Try Again", "item.again", "again"] : null; };
function item(i, m = {}) {
  const a = itemAct(i), key = "m" + i.id, s = state(i), p = i.status === "checking" ? i.check : i.p, w = s === "held" ? "Paused" : i.status === "checking" ? i.phase || "Checking" : i.status === "damaged" || i.status === "error" ? i.problems.join(". ") || i.phase : i.upload === "failed" ? i.uploadMessage : [i.stage, i.message].filter(Boolean).join(" · ") || i.uploadMessage || i.plan || "Waiting", bar = s === "running" && p > 0 ? gauge(p) : "";
  return row({ key, id: i.id, level: m.level, menu: "itemMenu", name: m.n || i.title || i.name, P: own(key), ask: true, in: "nas", busy: PX[key]?.b, bar, lines: [line(i.line || i.size), bar, ...(i.notes || [[w, "", { trouble: "bad", done: "good" }[s] || "plain"]]).map(note)], ends: a ? act_(a[1], i.id, a[0], a[2]) : "" });
}

// ---- Torrents

const left = (t) => t.progress >= 1 ? 1e12 : t.eta > 0 && t.eta < 8640000 ? t.eta : 1e11;
const ORDER = { new: ["Newest First", null], done: ["Progress, Highest First", (a, b) => b.progress - a.progress], todo: ["Progress, Lowest First", (a, b) => a.progress - b.progress], fast: ["Fastest First", (a, b) => b.dlspeed - a.dlspeed || b.upspeed - a.upspeed], soon: ["Finished Soonest", (a, b) => left(a) - left(b)], big: ["Largest First", (a, b) => b.size - a.size], name: ["Name", (a, b) => a.name.localeCompare(b.name, undefined, { numeric: true, sensitivity: "base" })] };
const inOrder = (l) => { const by = ORDER[LK.tor.sort]?.[1]; return by ? l.map((t, i) => [t, i]).sort((a, b) => by(a[0], b[0]) || a[1] - b[1]).map((x) => x[0]) : l; };
const TS = { downloading: "Downloading", forcedDL: "Downloading", metaDL: "Getting details", stalledDL: "Waiting for sources", uploading: "Sharing", forcedUP: "Sharing", stalledUP: "Finished", pausedDL: "Paused", stoppedDL: "Paused", pausedUP: "Finished", stoppedUP: "Finished", queuedDL: "Waiting its turn", queuedUP: "Finished", checkingDL: "Checking", checkingUP: "Checking", checkingResumeData: "Checking", moving: "Moving", error: "Error", missingFiles: "Files are missing" };
// with the minutes up to 23 hours, from 23 and a half on days and hours, and beyond two days only days (Dio, Jan 1)
const lasts = (s) => { const m = Math.round(s / 60), h = Math.round(m / 60); return s < 90 ? `${Math.round(s)} sec` : m < 60 ? `${m} min` : m < 1410 ? `${Math.floor(m / 60)} hr${m % 60 ? ` ${m % 60} min` : ""}` : h > 24 && h < 48 ? `1 day ${h - 24} hr` : count(Math.round(m / 1440), "day"); };
const eta = (s) => s <= 0 || s >= 8640000 ? "" : lasts(s) + " left";
const off = (t) => /^(paused|stopped)/.test(t.state), ended = (t) => t.progress >= 1;
const torLine = (t, brief) => [brief && t.dlspeed > 1000 && /^(downloading|forcedDL)$/.test(t.state) ? "" : t.nas && t.state === "missingFiles" ? "With Mediawright" : TS[t.state] || t.state, ended(t) ? size(t.size) : t.size > 0 && !/^(meta|forcedMeta)DL$/.test(t.state) ? `${(t.progress * 100).toFixed(1)}% of ${size(t.size)}` : "", t.dlspeed > 1000 ? size(t.dlspeed) + "/s" : "", off(t) || ended(t) ? "" : eta(t.eta), off(t) || ended(t) || brief && t.dlspeed > 1000 ? "" : count(t.num_seeds, "source")].filter(Boolean).join(" · ");
const canKeep = (t) => PHONE && T.nas && ended(t) && !/missing|moving|checking/i.test(t.state);
const canSend = (t) => (ONLY ? t.send : ended(t) && T.nas) && !t.nas && !/missing/i.test(t.state);
function torrents() {
  if (!T) return { title: "Torrents", body: waiting("Asking Sharewright…") };
  if (!T.on) return { title: "Torrents", body: `<div class="card" style="margin-top:16px"><h3>Sharewright Isn't Answering</h3><p>Open it on your Mac and your torrents show up here by themselves.</p></div><section><div class="group"><details><summary class="cell"><div>I use the official qBittorrent</div><span class="v">${svg("next")}</span></summary><div class="card"><p>In its Settings, under Web UI, turn on <b>Web User Interface</b>, set the IP address to <b>127.0.0.1</b> and turn on <b>Bypass authentication for clients on localhost</b>.</p></div></details><form class="cell" data-act="port"><div>Port</div><input type="text" inputmode="numeric" name="text" value="${esc(T.port)}" aria-label="Port"><button class="plain small">Use</button></form></div></section>` };
  const l = inOrder(T.list), run = T.list.some((t) => !off(t)), R = ONLY ? stand() : "";
  return { title: "Torrents", right: `${T.list.length ? pair(viewIcon("tor"), ["more", "More", "torsMenu"]) : ""}${round("plus", "Add Torrent", "addTorrent")}`, body: `${R}<p class="status" style="cursor:default">${count(T.list.length, "torrent")}${run && (T.down > 1000 || T.up > 1000) ? ` · ↓ ${size(T.down)}/s · ↑ ${size(T.up)}/s` : ""}</p>${T.waits ? '<div class="lost" role="status">Waiting for the VPN on your Mac. Torrents only go through it, and go on by themselves once it\'s on.</div>' : ""}${saving()}
    ${T.list.length ? `<section style="margin-top:10px"><div ${listOf("tor")}>${l.map(torrent).join("")}</div></section>` : nothing("No Torrents", "Search for one, or add a magnet link with the plus button.")}` };
}
function torrent(t) {
  const end = ended(t), done = off(t), key = "t" + t.hash, bar = end || !t.progress ? "" : gauge(t.progress, done);
  return row({ key, id: t.hash, menu: "torMenu", name: t.name, P: t.pics || null, square: t.music, busy: t.busy, glyph: t.music ? "note" : t.play === false ? "file" : "film", in: "tor", bar, lines: [bar, line(torLine(t, true), /error/i.test(t.state) || /missing/i.test(t.state) && !t.nas ? "bad" : end ? "good" : ""), t.doing ? line(t.doing, "", t.busy ? SPIN : "") : "", t.nas ? line(t.nas, /needs you/.test(t.nas) ? "bad" : "", svg("drive")) : "", t.save || t.phone ? line(t.save || `Then to ${MINE.replace("My", "your")}`, "", svg("phone")) : ""],
    ends: canSend(t) ? ic("send", "Send to NAS", "toNAS", t.hash) : end ? "" : act_(done ? "tor.resume" : "tor.pause", t.hash, done ? "Resume" : "Pause", done ? "play" : "pause") });
}

// ---- One of them, large: its pictures, a sample, what it is, who's in it, what's inside

let V = null;
const timeOf = (t) => { const p = t.trim().replace(/,/g, ".").split(":"); return p.length < 4 && p.every((x) => /^\d+(\.\d+)?$/.test(x)) ? p.reduce((n, x) => n * 60 + +x, 0) : -1; };
// Just a part of a video: from and to, as they're typed
let piece = { on: false, from: "", to: "" };
const pieceOf = () => piece.on ? [piece.from, piece.to].map((t) => t.trim() ? timeOf(t) : 0) : [];
function pieceWrong(v) {
  const [a, b] = pieceOf();
  return !piece.on ? "" : a < 0 || b < 0 ? "Write times as 1:20" : v.seconds && a >= v.seconds ? `It's only ${clock(v.seconds)} long` : b && b - a < 1 ? "The end comes before the start" : !a && !b ? "Choose where it starts or ends" : "";
}
const clock = (s) => { s = Math.max(0, Math.floor(s || 0)); const m = Math.floor(s / 60), two = (n) => String(n).padStart(2, "0"); return (m >= 60 ? Math.floor(m / 60) + ":" + two(m % 60) : m) + ":" + two(s % 60); };
const byId = (l, id) => l?.find((x) => x.id === id), rowOf = (r) => R?.rows.find((x) => x.row === +r) || (V?.from === "s" && V.id === +r ? V.last : null);
const shown = () => ({ s: () => R?.rows.find((x) => x.row === V.id && x.name === V.name), t: () => T?.list?.find((x) => x.hash === V.id), j: () => byId(S.downloads, V.id), m: () => byId(S.items, V.id), h: () => byId(H, V.id), f: () => byId(founds(), V.id) })[V.from]() || V.last;
// what a look-up has found: the one it's about, and every other one it could be
const founds = () => L ? [...(L.live || []), ...(L.maybe || []), ...(L.doubts || []), ...(L.others || []), ...(L.all || []), L.better?.video].filter(Boolean) : [];
const web = () => V && V.from !== "s" && V.from !== "t";             // Mediawright plays these itself, Sharewright the others
const shape = {}, odd = (p) => shape[p] && Math.abs(shape[p] - 16 / 9) > .16;           // one of another shape than its frame lies on a soft copy of itself
// what a torrent holds: films first, the folder they all share left out
function inside(l) {
  const rank = (n) => { const i = FILES.findIndex((f) => f[0].test(n)); return i < 0 ? 2 : i > 1 ? 3 : i; }, dirs = l.map((f) => f[0].split("/").slice(0, -1)), all = dirs[0] || []; let n = 0;
  while (n < all.length && dirs.every((d) => d[n] === all[n])) n++;
  return l.map((f) => ({ at: f[0], name: f[0].split("/").pop(), dir: f[0].split("/").slice(n, -1).join("/"), size: f[1], done: f[2] })).sort((a, b) => rank(a.at) - rank(b.at) || a.at.localeCompare(b.at, undefined, { numeric: true, sensitivity: "base" }));
}
const good = (t) => (t.quality || []).filter((q) => q !== "SDR");
// What others thought of it: the number, and under it whose it is. Each leads to the page that says so (Dio, Jan 1)
const scores = (l) => l?.length ? `<div class="scores">${l.map(([by, n, at]) => { const t = by ? `<b>${esc(n)}</b><span>${esc(by)}</span>` : `<b>${svg("star")}${esc(n)}</b>`; return at ? `<a href="${esc(at)}" target="_blank" rel="noopener" aria-label="${esc(by)}: ${esc(n)}">${t}</a>` : `<div>${t}</div>`; }).join("")}</div>` : "";

// Pictures side by side, how far you are, and small ones to jump to: for what's looked at large, and for a look-up
const reels = {}, reel = () => V || (open && L && L.phase === "ready" && L.all.length === 1 ? reels[open] ||= { at: 0 } : null), swiper = () => $(".sheet.last .swipe") || $(".swipe");
function keepPlace(k, P) { if (k.pic && P[k.at] !== k.pic && P.includes(k.pic)) { k.at = P.indexOf(k.pic); k.jump = true; } k.at = Math.max(0, Math.min(k.at, P.length - 1)); k.pic = P[k.at]; }      // the same picture stays in view when others arrive before it
const swipe = (P, more = "") => `<div class="swipe" data-key="swipe" tabindex="0" role="group" aria-roledescription="carousel" aria-label="Pictures" ${more}>${P.map((p, i) => `<div data-key="${esc(p)}" role="group" aria-roledescription="slide" aria-label="${i + 1} of ${P.length}" ${odd(p) ? 'class="odd"' : ""} style="background-image:url(${esc(src(p))})"><img data-of="${esc(p)}" src="${esc(src(p, true))}" alt="" loading="lazy" referrerpolicy="no-referrer"></div>`).join("")}</div>`;
const far = (P, at, busy) => P.length > 1 || busy ? `<span class="count ${busy ? "on" : ""}" data-key="count" aria-live="polite">${busy ? SPIN : ""}${P.length > 1 ? `${at + 1} of ${P.length}` : ""}</span>` : "";
const thumbs = (P, at) => P.length > 1 ? `<div class="thumbs" data-key="thumbs">${P.map((p, i) => `<button data-key="${esc(p)}" data-act="viewAt" data-id="${i}" ${i === at ? 'aria-current="true"' : ""} aria-label="Picture ${i + 1}"><img data-of="${esc(p)}" src="${esc(src(p))}" alt="" loading="lazy" referrerpolicy="no-referrer"></button>`).join("")}</div>` : "";
const slides = () => { const t = V.last, A = V.about?.art || {}, P = V.from === "s" || V.from === "t" ? t.art && A.wide ? [] : t.pics || [] : own(V.from + V.id, t.picture), more = [A.wide, P.length || A.wide ? "" : A.poster].filter((p) => p && !bad[p]); return V.about?.square || t.music ? P.length ? P : [A.poster].filter((p) => p && !bad[p]) : [...more, ...P]; };
const FILES = [[/\.(mkv|mp4|avi|m4v|ts|m2ts|mov|wmv|webm|mpe?g)$/i, "film"], [/\.(mp3|flac|m4a|m4b|ogg|opus|aac|wav|wma|alac|aiff?)$/i, "note"], [/\.(jpe?g|png|gif|webp|bmp)$/i, "photo"]], fileIcon = (n) => FILES.find((f) => f[0].test(n))?.[1] || "file";
function viewer() {
  const t = V.last = shown(), A = V.about || {}, P = slides(), X = V.sample, from = V.from, live = X && !X.why, film = live && X.video && X.src, wait = live && X.state === "loading", cover = (A.square || t.music) && !film, key = from + V.id;
  V.looks = [];
  keepPlace(V, P);
  const leads = (x, cls = "") => x?.[1] ? `<button class="${cls}" data-act="find" data-id="${V.looks.push(x[1]) - 1}">${esc(x[0])}</button>` : esc(x?.[0]), names = (l) => l.map((x) => leads(x)).join(", ");
  const hint = X ? X.why || (wait ? X.text : X.over && !X.web ? `That was the sample.${X.length > 12 ? " Move the slider for another part of it." : ""}` : "") : from === "f" ? A.busy ? P.length > 1 ? "" : "Getting stills from the video…" : P.length ? "" : A.why || "" : t.looking ? "Reading its page…" : t.making || t.doing || t.hint || (P.length || !"st".includes(from) ? "" : from === "s" ? "There are no pictures of it." : t.play ? "No pictures yet. They're taken from the video as soon as enough of it is there." : "");
  // what can be done with it, the most wanted first
  const a = from === "j" ? jobAct(t) : from === "m" ? itemAct(t) : null, busy = !X && (t.looking || t.making || t.busy || from === "f" && A.busy);
  const first = from === "f" ? L?.all.some((x) => x.id === V.id) ? "" : `<button class="main" data-act="use" data-id="${V.id}">${svg("ok")}Use This One</button>` : from === "s" ? t.added === "added" ? '<button class="plain" disabled>Added</button>' : `<button class="main" data-act="fetch" data-id="${V.id}" ${t.added === "adding" ? "disabled" : ""}>${svg("down")}Download</button>` : from === "t" ? canSend(t) ? `<button class="main" data-act="toNAS" data-id="${t.hash}">${svg("send")}Send to NAS</button>` : ended(t) ? "" : off(t) ? `<button class="main" data-act="tor.resume" data-id="${t.hash}">${svg("play")}Resume</button>` : `<button class="plain" data-act="tor.pause" data-id="${t.hash}">${svg("pause")}Pause</button>` : t.nas === "can" && "jh".includes(from) && S.nasOK ? `<button class="main" data-act="nasMenu" data-id="move ${from} ${t.id}">${svg("drive")}Move to NAS</button>` : a ? `<button class="${a[0] === "Pause" ? "plain" : "main"}" data-act="${a[1]}" data-id="${t.id}">${svg(a[2])}${a[0]}</button>` : from === "h" && t.from ? `<button class="plain" data-act="history.again" data-id="${t.id}">${svg("down")}Download Again</button>` : "";
  const second = !(from === "f" ? !t.live : web() ? A.play : t.play) ? "" : live ? `<button class="plain" data-act="sampleEnd">${X.web ? "Stop" : "Stop Sample"}</button>` : `<button class="${first ? "plain" : "main"}" data-act="sample">${svg("play")}${X ? "Try Again" : web() ? "Play" : "Sample"}</button>`;
  const third = PHONE && (from === "j" && t.phase === "done" || from === "h" && t.there || from === "t" && canKeep(t)) ? `<button class="${first || second ? "plain" : "main"}" data-act="saveTo" data-id="${key}">${svg("phone")}Save to ${PHONE}</button>` : "";
  const offer = from === "s" ? [t.size, t.seeds < 0 ? "" : count(t.seeds, "seeder"), t.site, t.user, ago(t.date)].filter(Boolean) : [];
  const facts = A.facts?.length ? A.facts : from === "s" ? offer : from === "t" ? [torLine(t)] : from === "f" ? [aboutIt(t)] : [t.line || t.detail || t.size];
  const badges = scores(A.scores) + (A.badges?.length ? `<div class="badges">${A.badges.map((b) => `<span>${esc(b)}</span>`).join("")}</div>` : good(t).length ? `<div class="badges">${good(t).map((b) => `<span>${esc(b)}</span>`).join("")}</div>` : "");
  const notes = [...(from === "t" ? [[A.facts?.length ? torLine(t) : "", ended(t) ? "checkmark.circle.fill" : "", ended(t) ? "good" : "plain", ended(t) ? null : t.progress], [t.nas, "externaldrive", /needs you/.test(t.nas || "") ? "bad" : "plain"]] : from === "s" ? [[A.facts?.length ? offer.join(" · ") : "", "arrow.down.circle", "plain"], [t.have, "checkmark.circle.fill", "good"], [t.warning?.replace(/\n/g, ". "), "exclamationmark.triangle.fill", "warn"], [t.added && !/^add(ed|ing)$/.test(t.added) ? t.added : "", "exclamationmark.triangle.fill", "bad"]] : t.notes || []), [hint, X?.why ? "exclamationmark.triangle.fill" : "", X?.why ? "bad" : "plain", null, busy]].filter((n) => n[0]);
  const who = (A.rows || []).filter((r) => r.who), rest = (A.rows || []).filter((r) => !r.who), Pa = A.parts || [], few = V.all || Pa.length < 11 ? Pa : Pa.slice(0, 8), Fi = from === "s" ? V.files : A.files?.length ? { state: "known", files: A.files } : null;
  return `<section class="sheet view ${cover || film ? "" : "pictured"}" data-key="view" role="dialog" aria-modal="true" aria-label="${esc(t.name || t.title)}"><header>${round("x", "Close", "viewEnd")}<b></b><div>${round("more", "More", { s: "rowMenu", t: "torMenu", j: "jobMenu", m: "itemMenu", h: "pastMenu", f: "foundMenu" }[from], V.id)}</div></header>
  <div class="stage ${cover ? "cover" : ""}" data-key="stage">${P.length ? swipe(P, film ? "inert" : "") : `<div class="empty" data-key="empty">${PX[key]?.b || busy ? SPIN : svg(t.music || A.square ? "note" : t.play === false ? "file" : "film")}</div>`}<video data-key="clip" playsinline controls ${film ? `src="${X.src}"` : "hidden"}></video>${film ? "" : far(P, V.at)}<div class="wait" data-key="wait" ${wait ? "" : "hidden"}>${SPIN}</div></div>
  <div class="body"><audio data-key="sound" controls ${live && !X.video && X.src ? `src="${X.src}"` : "hidden"}></audio>
  ${X && X.length > 12 ? `<label class="spot"><input type="range" data-act="spot" min="0" max="${Math.floor(X.length - 6)}" step="1" value="${Math.floor(X.drag ?? X.at)}" style="--p:${100 * part((X.drag ?? X.at) / Math.max(1, X.length - 6))}%" aria-label="Part to play"><span class="d">From ${clock(X.drag ?? X.at)} of ${clock(X.length)}</span></label>` : ""}
  ${X?.files?.length > 1 ? group([choose(...filesOf(X.files).flatMap((x, i) => i ? [x] : [x, "clipFile"]), X.file)]) : ""}
  ${live ? "" : thumbs(P, V.at)}
  <div class="what" data-key="what"><h2>${A.title ? leads(A.title) + (A.title[1] ? svg("next", "go-on") : "") : tidy(t.name || t.title)}</h2>${A.second?.length ? `<p class="${A.byName ? "by" : ""}">${A.second.map((x) => leads(x)).join("")}</p>` : ""}<p>${tie(facts.filter(Boolean).join(" · "))}</p>${badges}</div>
  <div class="buttons" data-key="buttons">${first}${second}${third}</div>${from === "s" && PHONE && !t.added ? group([comesHere(hither.has(F), "findHere")]).replace("<div", '<div style="margin-top:10px"') : ""}
  ${notes.length ? `<div class="notes" data-key="notes" role="status">${notes.map((n) => `<p class="${n[2] === "plain" ? "" : n[2]}">${n[4] ? SPIN : svg(SF[n[1]] || (n[3] != null ? "down" : "info"))}<span>${tie(n[0])}</span>${n[3] != null ? gauge(n[3], from === "t" && off(t)) : ""}</p>`).join("")}</div>` : ""}
  ${A.story ? `<button class="story ${V.long ? "long" : ""}" data-key="story" data-act="story"><span>${esc(A.story)}</span>${A.story.length > 170 ? `<i>${V.long ? "LESS" : "MORE"}</i>` : ""}</button>` : ""}
  ${who.map((r) => `<section data-key="w${esc(r.k)}"><div class="head"><h2>${esc(r.k)}</h2></div><div class="who">${r.v.map((x) => `<button ${x[1] ? `data-act="find" data-id="${V.looks.push(x[1]) - 1}"` : "disabled"}><i aria-hidden="true">${esc(x[0].split(/\s+/).filter(Boolean).map((w) => w[0]).filter((_, i, l) => !i || i === l.length - 1).join("").toUpperCase())}${x[2] && !bad[x[2]] ? `<img src="${esc(src(x[2]))}" alt="" loading="lazy" referrerpolicy="no-referrer">` : ""}</i>${esc(x[0])}</button>`).join("")}</div></section>`).join("")}
  ${Pa.length ? section(leads(A.partsTitle || ["What's in It"]), group([...few.map((p) => p[5] ? `<div class="cell part title">${leads([p[1], p[6]])}</div>` : `<${p[6] ? "button" : "div"} class="cell part ${p[4] ? "now" : ""}" style="--in:50px" ${p[6] ? `data-act="find" data-id="${V.looks.push(p[6]) - 1}"` : ""}><i>${esc(p[0])}</i><div>${esc(p[1])}${p[3] ? `<p>${esc(p[3])}</p>` : ""}</div><span class="v whole">${esc(p[2])}</span></${p[6] ? "button" : "div"}>`), few.length < Pa.length && `<button class="cell act" data-act="allParts">Show All ${Pa.length}</button>`])) : ""}
  ${rest.length ? section("Information", `<dl class="group">${rest.map((r) => `<div class="said" data-key="${esc(r.k)}"><dt>${esc(r.k)}</dt><dd class="names">${r.link ? `<button data-act="page" data-id="${esc(r.link)}">${esc(r.v[0][0])}</button>` : names(r.v)}</dd></div>`).join("")}</dl>`) : ""}
  ${Fi ? section(Fi.files?.length ? count(Fi.files.length, "File") : "Files", Fi.state === "looking" ? group([`<div class="cell">${SPIN}<div>${esc(Fi.text || "Asking what's inside…")}</div></div>`]) : Fi.state === "failed" ? group([cell(esc(Fi.text || "Nobody answered"), "", { icon: "info" }), '<button class="cell act" data-act="files">Try Again</button>']) : group([...inside(Fi.files).slice(0, V.allFiles ? 1e4 : 8).map((f) => `<div class="cell" style="--in:52px">${svg(fileIcon(f.name))}<div>${tidy(f.name)}${f.dir ? `<p>${tidy(f.dir)}</p>` : ""}</div><span class="v whole">${size(f.size)}${f.done >= 0 && f.done < 1 ? ` · ${Math.floor(f.done * 100)}%` : ""}</span></div>`), !V.allFiles && Fi.files.length > 8 && `<button class="cell act" data-act="allFiles">Show All ${Fi.files.length}</button>`])) : from === "s" ? `<section>${group(['<button class="cell act" data-act="files">Show What\'s Inside</button>'])}<p class="foot">The list of files is asked for before anything is downloaded.</p></section>` : ""}
  </div></section>`;
}
// far away it's there at once, next to it it slides over
function slideTo(i, now) {
  const e = swiper(), k = reel(), slide = !now && Math.abs(i - k.at) < 3 && !calm.matches;
  if (!e || !e.children[i]) return;
  k.at = i; k.pic = e.children[i].dataset.key; k.going = i;
  e.scrollTo({ left: i * e.clientWidth, behavior: slide ? "smooth" : "instant" });
  clearTimeout(k.settle); k.settle = setTimeout(() => { k.going = null; }, slide ? 700 : 60);
  follow(now);
}
function follow(now) { const b = $(".sheet.last .thumbs") || $(".thumbs"), on = b?.children[reel()?.at]; if (on) b.scrollTo({ left: on.offsetLeft - (b.clientWidth - on.offsetWidth) / 2, behavior: now ? "instant" : "smooth" }); }
// the phone only lets a player start by itself after a tap on the page has started it once
const players = () => ["video", "audio"].map((s) => $(s)).filter(Boolean), wake = () => players().forEach((e) => e.play().catch(() => {}));
// The videos in a torrent, for the choice which one plays: a season's by their number, the others without what all names end with
function filesOf(l) {
  const e = l.map(([, n]) => n.match(/\bS(\d{1,2})[ ._-]?E(\d{1,3})(?!\d)/i)), two = (n) => String(+n).padStart(2, "0"), all = e.every(Boolean) ? e.map((m) => `S${two(m[1])} E${two(m[2])}`) : [];
  if (all.length && new Set(all).size === l.length) return ["Episode", l.map(([i], k) => [i, new Set(e.map((m) => +m[1])).size === 1 ? String(+e[k][2]) : all[k]])];
  return ["Video", l.map(([i, n]) => [i, n.replace(/\.\w{2,4}$/, "")])];
}
function begin() { const X = V?.sample; X.src = X.web ? `/api/film/${X.key}/v.m3u8` : `/api/clip/${X.key}/${X.turn}/index.m3u8`; draw(); $(X.video ? "video" : "audio")?.play().catch(() => {}); }
function told(X, r, own) {
  if (V?.sample !== X || !own && r.turn < X.turn) return;
  if (r.gone) return Object.assign(X, { why: r.why, state: "failed" });
  if (!r.ok) return Object.assign(X, { why: r.why || MAC });
  const was = X.state, turn = X.turn;
  Object.assign(X, r, { why: r.state === "failed" ? r.text : "" });
  if (r.state === "ready" && (was !== "ready" || r.turn !== turn)) begin();
}
async function sampleFrom(at, file) {
  const X = V.sample;
  Object.assign(X, { state: "loading", text: "Loading…", over: false, why: "", at: Math.max(0, at), drag: undefined, turn: X.turn + 1 });       // answers about the part before don't count any more
  wake(); players().forEach((e) => e.pause()); draw();
  const r = await api("sample", { do: "play", key: X.key, at, ...(file === undefined ? {} : { file }) }).catch(() => ({}));
  if (r.gone && V?.sample === X) { V.sample = null; return does.sample(); }
  told(X, r, true); draw(); tick(true);
}
async function readAbout() {
  const v = V; if (!v || v.asking || v.told && Date.now() - v.told < (v.about?.busy ? 2000 : 9000)) return;
  v.asking = true;
  try { const r = await (v.from === "t" ? api("search", { do: "about", hash: v.id }) : v.from === "s" ? api("search", { do: "about", id: F, row: v.id, name: v.name }) : api("about?id=" + v.from + v.id)); if (r.ok && V === v) { v.about = r; draw(); } } catch {}
  v.asking = false; v.told = Date.now();
}

// ---- Searching for a torrent, on Sharewright's own search. A search made here is a tab there, with the same filters.

let Q = null, F = null, R = null, D = { text: "", category: "all", sites: null, send: true }, more = 50, rules = [], anyRule = false, beat = 0, ruleN = 0, fresh = 0, picsN = 0;
// What you know about a video before it's searched for (the same details a look-up has). It counts as certain
const KNOW = [["Actors", "Separated by commas"], ["Studio", ""], ["Date or year", "2026-03-19 or 2026"], ["Full length", "29:49"], ["Tags", "Separated by commas"]], MORE = [["Movie title", ""], ["TV show", ""], ["Season", ""], ["Episode", ""], ["Director", ""]];
let know = { on: false, more: [], v: {} }, post = null;
const facts = () => know.on ? Object.fromEntries(Object.entries(know.v).map(([k, v]) => [k, v.trim()]).filter((x) => x[1])) : {};
const knowBox = () => `<section style="margin-top:14px" data-key="know">${group([flip("Add Details", "knowOn", know.on, know.on ? "" : "Actors, studio, length and more, if you know them"), ...(know.on ? [...[...KNOW, ...MORE.filter(([k]) => know.more.includes(k))].map(([k, h]) => `<label class="cell" data-key="know-${esc(k)}"><div>${esc(k)}</div><input type="text" form="find" data-act="know" data-id="${esc(k)}" value="${esc(know.v[k] || "")}" placeholder="${esc(h || "None")}" aria-label="${esc(k)}" autocapitalize="${/Date|length|Season|Episode/.test(k) ? "off" : "words"}" autocorrect="off" spellcheck="false" autocomplete="off" enterkeyhint="search">${know.v[k] ? ic("nope", "Clear " + k, "unknow", k) : ""}</label>`), know.more.length < MORE.length && '<button class="cell act" data-act="knowMore">Add Another Detail</button>'] : [])])}${know.on ? `<p class="foot">What you fill in counts as certain. A video with other people in it, or of another length, is left out.</p>` : ""}</section>`;
const ask = async (what, body = {}) => { try { const r = await api("search", { do: what, ...body }); if (!r.ok && !r.gone) say(r.why || "That didn't work"); return r; } catch { say(MAC); return {}; } };
// a rule is "field|condition|size unit|value", as Sharewright keeps it
const ruleOf = (t) => { const p = t.split("|"); return { n: ++ruleN, f: +p[0], o: +p[1], u: +p[2], v: p.slice(3).join("|") }; };
const texts = (l) => l.filter((x) => String(x.v).trim() !== "").map((x) => [x.f, x.o, x.u, x.v].join("|"));
const kind = (x) => Q.words.fields.find((f) => f[0] === x.f)?.[2] || "text", inDays = (x) => Q.words.days.includes(x.o);
const since = (s) => { const m = (Date.now() / 1000 - s) / 60; return m < 2 ? "just now" : m < 60 ? `${Math.round(m)} minutes ago` : m < 1410 ? `${count(Math.round(m / 60), "hour")} ago` : `${count(Math.round(m / 1440), "day")} ago`; };
const ago = (t) => { const d = (Date.now() - new Date(t)) / 864e5; return !(d >= 0) ? "" : d < 1 ? "today" : `${d < 61 ? count(Math.floor(d), "day") : d < 730 ? count(Math.floor(d / 30.4), "month") : count(Math.floor(d / 365), "year")} old`; };
const sitesOn = () => D.sites || Q.sites.filter((s) => s[2]).map((s) => s[0]);

function search() {
  if (F) return results();
  const web = scope === "web" && !ONLY, tabs = (Q?.tabs || []).map((t) => row({ key: "q" + t.id, id: t.id, tap: "openFind", name: t.pattern, lines: [line(count(t.shown, "result"), "", t.busy ? SPIN : "")], ends: ic("nope", "Close this search", "closeFind", t.id, "dim") }));
  const torr = !T ? waiting("Asking Sharewright…") : !T.on ? nothing("Sharewright Isn't Answering", "Open it on your Mac to search for torrents from here.") : !T.search ? nothing("Search Is Off", "Turn it on in Sharewright on your Mac.") : !Q ? waiting("Loading…") : `<section style="margin-top:16px">${group([choose("Category", "category", Q.categories, D.category), cell("Sites", `${sitesOn().length} of ${Q.sites.length}`, { act: "panel", id: "sites", next: true }), cell("Filters", rules.length ? count(texts(rules).length, "filter") : "None", { act: "panel", id: "filters", next: true })])}</section>
    ${Q?.follows?.length ? section("Following", group(Q.follows.map((p) => row({ key: "q" + p.id, id: p.id, tap: "openFind", menu: "whoMenu", name: p.name, lines: [line([p.site ? "On " + p.site : "Release group", p.count ? count(p.count, "release") : "", p.fresh ? `${p.fresh} new` : ""].filter(Boolean).join(" \u00b7 "), p.fresh ? "ink" : "", p.busy ? SPIN : "")] })), "list")) : ""}
    ${tabs.length ? section("Your Searches", group(tabs, "list")) : ""}`;
  return { title: "Search", body: `${field("find", "text", D.text, web ? "Link or title" : "Movie, show or anything else", { style: "margin-top:12px", live: "findText", id: "find" })}
    ${ONLY ? "" : `<div class="seg" role="group" aria-label="Where to search" style="margin-top:12px;--n:2;--at:${web ? 0 : 1}"><button data-act="scope" data-id="web" aria-pressed="${web}">${svg("globe")}Videos</button><button data-act="scope" data-id="torrents" aria-pressed="${!web}">${svg("t_mag")}Torrents</button></div>`}
    ${web ? knowBox() : ""}
    ${web ? looking() || nothing("Find a Video", "Paste the address of a page, or type what you're looking for. The best version is searched for on your Mac.") : torr}` };
}

// "You only want names that contain “2160p”."
function wanted_() {
  const l = rules.filter((x) => String(x.v).trim()), say_ = (x) => `${said(Q.words.fields, x.f)} ${said(Q.words[kind(x)], x.o)} “${x.v}”`;
  return l.length ? `Your ${l.length === 1 ? "filter is" : "filters are"}: ${l.map(say_).join(anyRule ? " or " : ", ")}.` : "The values you chose under Filters leave nothing over.";
}
// Sites that want to check for a person, and nobody is at the Mac: you learn what the search goes without, and why
function missing() {
  const M = R.missing || [], asks = M.filter((x) => x[1] === "asks").map((x) => x[0]), rest = M.filter((x) => x[1] !== "asks").map((x) => x[0]), and = (l) => l.length < 2 ? l.join("") : l.slice(0, -1).join(", ") + " and " + l.at(-1);
  if (!R.missing) return R.trouble ? `<div class="card" style="margin-top:8px"><p>${esc(R.trouble)}</p>${R.busy ? "" : '<button class="plain small" data-act="findRetry">Retry These Sites</button>'}</div>` : "";
  if (!M.length) return "";
  return `<div class="card" data-key="missing" style="margin-top:8px"><p class="ink">${esc(`Without ${and([...asks, ...rest])}`)}</p>${asks.length ? `<p>${esc(`${and(asks)} ${asks.length > 1 ? "want" : "wants"} to check that you're a person first. That only works on your Mac: open ${asks.length > 1 ? "them" : "it"} there once, then try again.`)}</p>` : ""}${rest.length ? `<p>${esc(`${and(rest)} didn't answer.`)}</p>` : ""}${R.busy ? "" : '<button class="plain small" data-act="findRetry">Try Them Again</button>'}</div>`;
}
const limited = () => R.columns.reduce((n, c) => n + c.values.some((v) => v[2]), 0) + texts(rules).length;
const sortWays = () => R.sortColumns.flatMap(([k, t, text]) => text ? [[k + ":0", t + ", A to Z"], [k + ":1", t + ", Z to A"]] : [[k + ":1", t + ", Highest First"], [k + ":0", t + ", Lowest First"]]), sortAt = (k) => k ? k[0] + ":" + +k[1] : "";
// Several at once: always on a page's list, and in a search after Select
const picked = new Set();
let choosing = false, shift = false, pickedAt = -1;
const oops = new Map();                   // what stood in the way of a download, until it's tried again
const canPick = (t) => !/^add/.test(t.added || "") && !t.mine, chosen = () => R.rows.filter((t) => picked.has(t.row));
function bar() {
  const l = chosen(), b = l.reduce((n, t) => n + Math.max(0, t.bytes || 0), 0);
  return l.length || choosing ? `<div class="bar gl" data-key="bar" role="toolbar" aria-label="Selected">${ic("x", "Select nothing", "pickEnd", "", "dim")}<div><b>${l.length} Selected</b>${b ? `<p>${size(b)}</p>` : ""}</div><button class="main" data-act="pickGet" ${l.length ? "" : "disabled"}>${svg("down")}Download</button></div>` : "";
}
function here() {
  const P = globalThis.mwHere || {}, title = P.title || "This Page";
  if (P.id && R && Q) return results();
  if (!P.id && !P.wait && !P.why && !ONLY && (P.videos?.length || P.player)) return besideVideos();
  return { title, body: P.wait ? waiting(P.wait) : P.why ? nothing(P.head || "That Didn't Work", esc(P.why), `<button class="plain" data-act="hereAgain">Try Again</button>`) : P.id ? waiting("Comparing them with what you have…") : nothing(P.saved ? "You Have This Video" : "No Torrents on This Page", P.saved ? esc(P.saved) : "Open a page that lists torrents. They show up here with pictures, their quality and what you already have.", `<div class="two">${ONLY ? "" : `<button class="main" data-act="hereVideo">${P.saved ? "Get It Again" : "Get This Page's Video"}</button>`}<button class="plain" data-act="hereAgain">Look Again</button></div>`) };
}
function results() {
  const P = tab === "page" && globalThis.mwHere, back = P ? "" : round("back", "Back", "findBack");
  if (!R || !Q) return { title: byId(Q?.tabs, F)?.pattern || "Search", left: back, body: waiting("Loading…") };
  const n = limited(), S1 = R.sort[0], on = R.columns.flatMap((c) => c.values.filter((v) => v[2]).map((v) => [c.id, v[0]]));
  const all = R.rows.filter(canPick), every = all.length > 0 && all.every((t) => picked.has(t.row));
  return { title: P ? P.title : R.pattern, left: back, right: pair(R.rows.length && viewIcon("res"), ["more", "More", P ? "hereMenu" : "resMenu"]), bar: bar(), body: `<p class="status" style="cursor:default">${R.busy || P?.reading ? SPIN : ""}${R.busy ? "Searching. " : ""}${R.shown === R.total ? count(R.total, P ? "torrent" : "result") : `${R.shown} of ${R.total} fit your filters`}${P ? esc(` on ${P.site}`) + (P.reading ? `, ${P.read} of ${P.read + P.reading} read` : "") : ""}</p>
    ${P?.stuck ? `<div class="card" style="margin-top:8px"><p>${esc(P.stuck)}</p><button class="plain small" data-act="hereOn">Go On</button></div>` : ""}
    ${missing()}
    ${R.from?.length && R.rows.length === 1 ? `<section style="margin-top:12px" data-key="from">${group(R.from.map((w) => `<div class="cell"><div>${esc(w.name)}<p>${esc(w.detail)}</p></div><span class="v"><button class="pill ${w.on ? "" : "go"}" data-act="moreRow" data-id="${esc(R.rows[0].row + ":" + w.label)}" aria-label="${esc(w.label)}">${w.on ? "Following" : "Follow"}</button></span></div>`))}</section>` : ""}
    <div class="pills">${(P || choosing) && all.length ? `<button class="pill" data-act="pickAll" aria-pressed="${every}">${svg("check")}${every ? "All Selected" : "Select All"}</button>` : ""}${PHONE && !P ? `<button class="pill" data-act="findHere" aria-pressed="${hither.has(F)}">${svg("phone")}To ${MINE}</button>` : ""}<button class="pill" data-act="panel" data-id="filters" aria-pressed="${!!n}">${svg("sliders")}Filters${n ? `<i>${n}</i>` : ""}</button><label class="pill">${svg("sort")}<span>${S1 ? esc(sortWays().find((w) => w[0] === sortAt(S1))?.[1] || "Sort") : "Sort"}</span>${svg("chev")}<select class="pick" data-act="sort1" aria-label="Sort by">${S1 ? "" : '<option value="" selected>Sort by</option>'}${opts(sortWays(), sortAt(S1))}</select></label>${on.map(([c, v]) => `<button class="pill" data-act="unvalue" data-id="${c}:${esc(v)}" aria-label="Remove ${esc(v || "Blank")}">${esc(v || "Blank")}${svg("x")}</button>`).join("")}</div>
    ${R.rows.length ? `<section style="margin-top:14px"><div ${listOf("res")}>${R.rows.map(result).join("")}</div></section>` : R.total ? `<div class="none"><h2>${R.total === 1 ? "The Only Result Doesn't Fit" : `None of the ${R.total} Results Fit`}</h2><p>${esc(wanted_())}${R.busy ? " The search is still going." : ""}</p><button class="plain" data-act="showAll">Show ${R.total === 1 ? "It" : `All ${R.total}`}</button></div>` : `<div class="none"><p>${R.busy ? "Results show up here as the sites answer." : "Nothing was found."}</p></div>`}
    ${R.shown > R.rows.length ? '<button class="plain wide" style="margin-top:16px" data-act="moreFind">Show More</button>' : P?.next ? `<button class="plain wide" style="margin-top:16px" data-act="hereNext" ${P.nexting ? "disabled" : ""}>${P.nexting ? SPIN : ""}Load the Next Page</button>` : ""}` };
}
const tickBox = (t) => canPick(t) ? `<button class="tick" data-act="pick" data-id="${t.row}" role="checkbox" aria-checked="${picked.has(t.row)}" aria-label="Select ${esc(t.name)}">${svg("check")}</button>` : '<span class="tick blank"></span>';
const result = (t) => row({ key: "s" + t.row, id: String(t.row), lead: tab === "page" || choosing ? tickBox(t) : "", on: picked.has(t.row), menu: "rowMenu", name: t.name, P: t.pics || [], square: t.music, busy: t.looking || t.making, glyph: t.music ? "note" : t.play ? "film" : "file", in: "res",
  lines: [line([t.new && "New", ...good(t)].filter(Boolean).join(" · "), "ink"), line([t.size, `${t.seeds < 0 ? "?" : t.seeds} seeder${t.seeds === 1 ? "" : "s"}`, tab === "page" ? "" : t.site, t.user, ago(t.date)].filter(Boolean).join(" · ")), line(t.have, "good", svg("ok")), t.mine && !t.have && !t.added ? line("In your torrents", "good", svg("ok")) : "", line(t.warning?.replace(/\n/g, ". "), "warn", svg("alert")), t.added && !/^add(ed|ing)$/.test(t.added) ? line(t.added, "bad") : !t.added && oops.has(F + ":" + t.row) ? line(oops.get(F + ":" + t.row), "bad", svg("alert")) : ""],
  ends: t.mine && !t.added ? " " : t.added === "added" ? `<span class="ic good" role="img" aria-label="Added">${svg("ok")}</span>` : t.added === "adding" ? `<span class="ic">${SPIN}</span>` : ic("down", "Download " + t.name, "fetch", t.row) });

// The filters on the form are Sharewright's own as well, so a change goes there, or the next visit would bring the old ones back. In a search's results the filters are
// that search's. One that came from the form is the same one, though: taken away or changed there, it's gone or changed here too (Jan 1)
let tellForm = 0;
const same_ = (x, y) => x.f === y.f && x.o === y.o && x.u === y.u && String(x.v).trim() === String(y.v).trim();
function pairRules() {
  const left = [...D.home[0]];
  for (const x of rules) { const i = left.findIndex((y) => same_(x, y)); if (i >= 0) x.twin = left.splice(i, 1)[0]; }
  D.tied = D.home[0].filter((y) => rules.some((x) => x.twin === y));
}
async function sendRules(form) {
  const in_ = F && D.home;
  if (in_ && !form) {
    for (const x of rules) if (x.twin) Object.assign(x.twin, { f: x.f, o: x.o, u: x.u, v: x.v });
    D.home[0] = D.home[0].filter((y) => !D.tied?.includes(y) || rules.some((x) => x.twin === y));
  }
  const [l, any] = in_ ? D.home : [rules, anyRule], now = texts(l);
  clearTimeout(tellForm);
  tellForm = setTimeout(async () => { const r = await api("search", { do: "rules", rows: now, all: !any, send: D.send }).catch(() => ({})); if (r.ok && Q) { Q.rows = now; Q.all = !any; Q.send = D.send; } }, 350);
  if (F && !form) { await ask("filter", { id: F, rows: texts(rules), all: !anyRule }); tick(true); }
}
async function sortBy(a, b) { await ask("sort", { id: F, keys: [a, b].filter(Boolean).map((k) => { const [c, d] = k.split(":"); return [+c, d === "1"]; }) }); tick(true); }
async function readSearch(now) {
  if (!Q || !F && (now || ++beat % 4 === 0)) {
    const q = await api("search", { do: "home" });
    if (q.ok) {
      const new_ = !Q || String(q.rows) !== String(Q.rows) || q.all !== Q.all || q.send !== Q.send;      // also when they were changed on the Mac meanwhile
      if (new_ && !F && !D.home && panel !== "filters") { D.send = q.send; rules = q.rows.map(ruleOf); anyRule = !q.all; }
      Q = q;
    }
  }
  if (F && (now || !R || R.busy || Date.now() - fresh < 9000 || R.wants?.length || R.rows.some((x) => x.added === "adding" || x.looking || x.making) || ++beat % 4 === 0)) {
    const id = F, t = await api("search", { do: "tab", id, limit: more });
    if (id !== F) return;
    if (t.ok) { if (!R) { D.home ||= [rules, anyRule]; rules = t.filters.map(ruleOf); anyRule = !t.all; pairRules(); } R = t; const n = t.rows.reduce((n, x) => n + (x.pics?.length || 0), t.busy ? -1 : 0); if (n !== picsN) { picsN = n; fresh = Date.now(); } if (IN) feed(); } else if (t.gone) tab === "page" ? does.hereAgain() : does.findBack();
  }
}

// ---- What has finished

function past() {
  if (!H) return { title: "Finished", body: waiting("Loading…") };
  const l = [...H].sort((a, b) => b.date - a.date).filter((e) => pastShow === "all" || e.kind === pastShow), kinds = Object.keys(KINDS).filter((k) => H.some((e) => e.kind === k)), days = [];
  for (const e of l) { const d = new Date(e.date * 1000), y = Math.round((new Date().setHours(0, 0, 0, 0) - new Date(d).setHours(0, 0, 0, 0)) / 864e5), n = y === 0 ? "Today" : y === 1 ? "Yesterday" : d.toLocaleDateString([], { weekday: "long", month: "long", day: "numeric", ...(d.getFullYear() === new Date().getFullYear() ? {} : { year: "numeric" }) }); if (days.at(-1)?.[0] !== n) days.push([n, []]); days.at(-1)[1].push(e); }
  return { title: "Finished", right: H.length ? pair(viewIcon("past"), ["more", "More", "pastsMenu"]) : "", body: H.length ? `${field("none", "text", pastFind, "Search Finished", { live: "pastFind", wipe: true, style: "margin-top:12px" })}${saving()}
    ${kinds.length > 1 ? `<div class="pills">${[["all", "All"], ...kinds.map((k) => [k, KINDS[k]])].map(([k, t]) => `<button class="pill" data-act="pastShow" data-id="${k}" aria-pressed="${k === pastShow}">${esc(t)}</button>`).join("")}</div>` : ""}
    ${days.map(([n, l]) => [n, grow(l, "h", HT, pastFind, (e) => e.title + " " + (e.name || ""))]).filter((d) => d[1].length).map(([n, l]) => `<div data-key="${esc(n)}"><h2 class="day">${n}</h2><div ${listOf("past")}>${grown(l, "h", finished)}</div></div>`).join("") || '<div class="none"><p>Nothing fits.</p></div>'}` : nothing("Nothing Yet", "What has been downloaded, copied to the NAS or added shows up here.") };
}
const finished = (e, m = {}) => row({ key: "h" + e.id, id: e.id, level: m.level, menu: "pastMenu", name: m.n || e.name || e.title, P: own("h" + e.id, e.picture), ask: true, square: e.kind === "music", glyph: e.kind === "music" ? "note" : "film", busy: PX["h" + e.id]?.b, in: "past", lines: [line([new Date(e.date * 1000).toLocaleTimeString([], { hour: "numeric", minute: "2-digit" }), e.ok ? e.detail : ""].filter(Boolean).join(" · ")), ...(e.ok ? (e.notes || []).map(note) : [line(e.detail || "It didn't work", "warn", svg("alert"))])] });

// ---- One video that is looked up

const version = (v) => v.choices.length > 1 ? choose("Version", "version", v.choices.map((c, i) => [i ? c.h : 0, (i ? "" : "Best: ") + c.t]), v.pick || 0, v.id) : "";
function sheet() {
  const head = (cls, b, foot = "") => `<section class="sheet ${cls}" data-key="look${open}" role="dialog" aria-modal="true" aria-label="Look-up"><header>${round("x", "Close", "back")}<b></b><div>${round("bin", "Remove This Look-Up", "look.close")}</div></header>${b}${foot}</section>`;
  if (!L) return head("", `<div class="body">${waiting("Loading…")}</div>`);
  if (L.phase === "failed") return head("", `<div class="body"><div class="none">${svg("alert")}<h2>That Didn't Work</h2><p>${esc(L.message)}</p><p class="d">${esc(L.address)}</p><button class="main" data-act="look.again">Try Again</button>${/^https?:/.test(L.address) ? "" : '<button class="plain" data-act="withDetails">Search With Details</button>'}</div></div>`);
  // it isn't clear which one is meant, or none of its pages would open: what there is, never one of them as if it had been found
  if (L.phase === "which") return head("", `<div class="body"><h2 class="big-title">${esc(L.wanted)}</h2><section><div class="card"><p class="ink">${esc(L.message)}</p><div class="pack even"><button class="plain small" data-act="look.again">Search Again</button><button class="plain small" data-act="withDetails">Add Details</button>${L.answer ? '<button class="plain small" data-act="look.answer">Answer Pages in Chrome</button>' : ""}</div>${L.answer ? `<p>${esc(L.answer)}</p>` : ""}</div></section>${liveBox()}${stepsBox()}</div>`);
  if (L.phase !== "ready") return head("", `<div class="body"><h2 class="big-title">${esc(L.wanted || "Looking for the Video")}</h2><p class="d">${esc(L.wanted ? "" : L.address)}</p><section><div class="card"><div class="notes" style="margin:0"><p>${SPIN}<span>${esc(L.message || "Searching…")}</span></p></div>${L.wanted ? '<button class="plain small" data-act="look.enough">Stop Here</button>' : ""}</div></section>${stepsBox()}${liveBox()}</div>`);
  const l = S.places, dest = l.some((p) => p.k === to) ? to : "downloads", v = L.all[0], k = reel(), comes = PHONE && later, P = k ? [...new Set([v.picture, ...(L.shots || [])])].filter((p) => /^(https?:|\/api\/)/.test(p) && !bad[p]) : [], wait = k && L.drawing;
  if (k) keepPlace(k, P);
  return head(`barred ${P.length || wait ? "pictured" : ""}`, `${P.length || wait ? `<div class="stage" data-key="stage">${P.length ? swipe(P) : `<div class="empty" data-key="empty">${SPIN}</div>`}${far(P, k.at, wait && P.length)}</div>` : ""}<div class="body">${k ? thumbs(P, k.at) : ""}${L.all.length > 1 ? many() : one(v)}</div>`,
    `<footer class="${["", "three", "four"][!!PHONE + (L.all.length > 1)]}">${PHONE ? comesHere(later) : ""}<div class="pack even">${comes ? "" : `<label class="pill gl" style="flex:1 1 0;min-width:0">${svg("folder")}<span style="overflow:hidden;text-overflow:ellipsis">${esc(l.find((p) => p.k === dest)?.t || "Downloads")}</span>${svg("chev")}<select class="pick" data-act="to" aria-label="Save to">${opts(l.map((p) => [p.k, p.t]), dest)}<option value="choose">Choose a Folder…</option></select></label>`}<button class="pill gl" style="flex:none" data-act="sound" aria-pressed="${sound}">${svg("wave")}Sound Only</button></div>
    ${L.all.length > 1 ? `<button class="plain wide" data-act="alone" ${L.chosen.length ? "" : "disabled"}>${svg("look")}Find Better Version${L.chosen.length > 1 ? "s" : ""}</button>` : ""}<button class="main wide" data-act="get" ${L.chosen.length && !(L.all.length === 1 && pieceWrong(v)) ? "" : "disabled"}>${svg("down")}Download${L.all.length > 1 ? ` ${count(L.chosen.length, "Video")}` : ""}</button></footer>`);
}
function one(v) {
  const same = copies(), more = otherOnes(), B = L.better, P = L.page, W2 = B.video, where = W2 ? [W2.detail.includes(W2.by) ? "" : "on " + W2.by, B.was ? `instead of ${B.longer ? "a cut in " : ""}${B.was}p` : ""].filter(Boolean).join(", ") : "";
  const W = L.what || { people: [] }, faces = W.people.some((x) => x[1]), day = /^\d{4}-\d\d-\d\d$/.test(W.date) ? new Date(W.date + "T12:00").toLocaleDateString([], { year: "numeric", month: "short", day: "numeric" }) : W.date, short = (t) => plainly(t).replace(/full|video|hd/g, "");
  return `<div class="what" data-key="what"><h2>${esc(W.title || v.title)}</h2>${[W.show, W.by, day].some(Boolean) ? `<p>${esc([W.show, W.by, day, (W.genres || []).slice(0, 2).join(", ")].filter(Boolean).join(" · "))}</p>` : ""}${W.people.length && !faces ? `<p>With ${esc(W.people.slice(0, 6).map((x) => x[0]).join(", "))}</p>` : ""}<p class="ink">${esc(aboutIt(v))}</p>${L.typed && L.note ? `<p class="sure ${L.doubt ? "warn" : ""}">${svg(L.doubt ? "ask" : "ok")}${esc(L.note)}</p>` : ""}${scores(W.scores)}${L.typed && short(L.typed) !== short(W.title || v.title) ? `<p class="d">You searched for “${esc(L.typed)}”</p>` : ""}</div>
  ${v.live ? "" : `<div class="buttons" data-key="buttons"><button class="plain" data-act="playThis" data-id="${v.id}">${svg("play")}Play</button></div>`}
  ${doubtBox()}
  ${v.choices.length > 1 || L.others.length || L.canMore ? `<section style="margin-top:14px">${group([version(v), same.length && choose("From", "from", [v, ...same].map((c) => [c.id, [siteOf(c.page) || c.by, c.height && c.height !== v.height ? c.height + "p" : ""].filter(Boolean).join(", ")]), v.id), (more.length || L.canMore) && cell("Not This One?", more.length ? count(more.length, "other") : "", { act: "others", next: true })])}</section>` : ""}
  ${v.live || !(v.seconds > 5) ? "" : `<section data-key="piece">${group([flip("Just a Part", "piece", piece.on), ...(piece.on ? [["Starts At", "from", "0:00"], ["Ends At", "to", clock(v.seconds)]].map(([t, k, h]) => `<label class="cell" data-key="piece-${k}"><div>${t}</div><input type="text" data-act="pieceAt" data-id="${k}" value="${esc(piece[k])}" placeholder="${h}" aria-label="${t}" autocomplete="off"></label>`) : [])])}${piece.on ? `<p class="foot" ${pieceWrong(v) ? 'style="color:var(--bad)"' : ""}>${pieceWrong(v) || "It can start a few seconds early, where the picture can be cut without losing anything."}</p>` : ""}</section>`}
  ${[[v.live && "This is live. It records until you stop it or the stream ends.", "rec", "bad"], [L.refused && `This page also lists ${L.refused}p, but the site didn't hand it over.`, "info"], [L.unmet && `The page's download button also lists “${L.unmet}”, but no address for it could be found.`, "info"], [L.typed ? "" : L.note, "ok", "good"], [L.had, "ok", "good"], [L.before, "ok", "good"], [B.kind === "nothing" && (L.searched && L.comparing ? L.comparing : "No better version was found."), "info"]].filter((n) => n[0]).map((n, i, l) => `${i ? "" : '<div class="notes" data-key="notes">'}<p class="${n[2] || ""}">${svg(n[1])}<span>${esc(n[0])}</span></p>${i === l.length - 1 ? "</div>" : ""}`).join("")}
  ${W.story ? `<button class="story ${reel()?.long ? "long" : ""}" data-key="story" data-act="story"><span>${esc(W.story)}</span>${W.story.length > 170 ? `<i>${reel()?.long ? "LESS" : "MORE"}</i>` : ""}</button>` : ""}
  ${L.person ? `<section><div class="card"><p class="ink">${L.age ? "This site asks how old you are first. With your birth date in the extension's settings, it answers that by itself." : "This site wants to check that you're a person first."}</p><button class="plain small" data-act="look.answerHere">Answer It in Chrome on the Mac</button></div></section>` : ""}
  ${B.kind === "looking" ? `<section data-key="better"><div class="card"><div class="notes" style="margin:0"><p>${SPIN}<span>${esc(L.searched ? L.comparing || "Searching…" : "Looking for a better version…")}</span></p></div>${L.left ? `<p>${esc(L.left)}</p>` : ""}<button class="plain small" data-act="look.enough">Stop Here</button></div></section>` : ""}
  ${B.kind === "found" ? `<section data-key="better"><div class="card"><h3>${B.longer ? (B.sure ? "This One Was Cut. Here Is the Whole Video" : "This May Be a Clip. A Longer One Was Found") : B.sure ? "Better Version Found. The Pictures Match" : "Probably the Same Video, in Better Quality"}</h3><p class="ink">${esc(W2.title)}</p><p>${esc(W2.detail)}</p>${where ? `<p>${esc(where[0].toUpperCase() + where.slice(1))}</p>` : ""}<div class="pack even"><button class="main small" data-act="look.better">Use This One</button><button class="plain small" data-act="page" data-id="${esc(W2.page)}">Open Page</button></div></div></section>` : ""}
  ${L.answer ? `<section><div class="card"><p class="ink">${esc(L.answer)}</p><button class="plain small" data-act="look.answer">Answer Them in Chrome on the Mac</button></div></section>` : ""}
  ${stepsBox()}
  ${faces ? `<section data-key="cast"><div class="head"><h2>Cast</h2></div><div class="who">${W.people.map((x) => `<button disabled><i aria-hidden="true">${esc(x[0].split(/\s+/).filter(Boolean).map((w) => w[0]).filter((_, i, l) => !i || i === l.length - 1).join("").toUpperCase())}${/^https?:/.test(x[1]) && !bad[x[1]] ? `<img src="${esc(x[1])}" alt="" loading="lazy" referrerpolicy="no-referrer">` : ""}</i>${esc(x[0])}</button>`).join("")}</div></section>` : ""}
  ${P && P.show ? `<section data-key="studio"><div class="group"><div class="cell"><div>${esc(P.line)}</div></div>${P.facts.map(([k, t]) => `<div class="cell"><div>${esc(k)}</div><span class="v"><span>${esc(t)}</span></span></div>`).join("")}${P.answer ? `<div class="cell"><div><p>${esc(P.answer)}</p></div></div>` : ""}<button class="cell act" data-act="page" data-id="${esc(P.url)}">Open Studio Page</button><button class="cell act" data-act="look.studio" ${P.asking || !P.login ? "disabled" : ""}>${P.asking ? SPIN : ""}<div>${P.asking ? "Asking…" : "Get It With My Login"}</div></button></div></section>` : ""}
  ${liveBox()}
  <section data-key="again">${group([L.names.length && '<button class="cell act" data-act="which">Which One Is It?</button>', '<button class="cell act" data-act="look.search">Search the Web</button>', L.hasNames && `<button class="cell act" data-act="look.names">${L.studio ? "Search by Studio and Actors" : "Search by Actors"}</button>`])}${L.next ? `<p class="foot">${esc(L.next)}</p>` : ""}</section>
  ${section("Details", group([...L.fields.map((f) => `<label class="cell ${f.mine || typing[f.k] !== undefined ? "mine" : ""}" data-key="${esc(f.k)}"><div>${esc(f.k)}</div><input type="text" data-act="field" data-id="${esc(f.k)}" value="${esc(typing[f.k] ?? f.v)}" placeholder="${esc(f.hint || "None")}" aria-label="${esc(f.k)}">${ic("nope", "Remove " + f.k, "unfield", f.k)}</label>`), L.more.length && '<button class="cell act" data-act="addField">Add Detail</button>', '<button class="cell act" data-act="anew">Search Again With These Details</button>']), "", "Searches, the file's name and its labels go by what stands here. Searching again starts a new search, and this one stays in your list. What you changed yourself counts as certain in it.")}`;
}
function stepsBox() {
  if (!L.steps.length) return "";
  const s = steps ? L.steps : L.busy ? L.steps.slice(-4) : L.steps.filter((x) => x.k === "name").slice(-1);
  return s.length || L.steps.length ? `<section data-key="steps"><div class="card">${s.length ? `<div class="steps">${s.map((x) => `<p class="${x.k}"><span class="${{ found: "good", name: "warn" }[x.k] || "d"}" style="margin:0">${svg({ found: "found", name: "name", no: "no" }[x.k] || "look")}</span><span>${esc(x.t)}</span></p>`).join("")}</div>` : ""}${L.steps.length > s.length || steps ? `<button class="link" data-act="steps">${steps ? "Show Less" : `Show All ${L.steps.length} Steps`}</button>` : ""}</div></section>` : "";
}
const aboutIt = (v) => [v.detail, v.detail.includes(v.by) ? "" : v.by].filter(Boolean).join(" · "), siteOf = (u) => { try { return new URL(u).hostname.replace(/^(www|m)\./, ""); } catch { return ""; } };
// The same video on another site isn't another video: just as long, and as large or called the same
const plainly = (t) => t.toLowerCase().replace(/[^\p{L}\p{N}]+/gu, ""), twin = (a, b) => a.seconds > 0 && Math.abs(a.seconds - b.seconds) <= Math.max(2, .002 * a.seconds) && (a.bytes > 0 && a.bytes === b.bytes || plainly(a.title) === plainly(b.title));
const apart = (l, ...had) => l.filter((v) => !had.some((x) => x.id === v.id || twin(x, v)) && had.push(v));
const copies = () => L.all.length === 1 ? L.others.filter((v) => twin(L.all[0], v)) : [], otherOnes = () => apart(L.others, ...L.all);
const picks = () => L.live.length ? apart(L.live) : apart(L.maybe || [], ...L.all, ...(L.doubts || []));
const options = (l) => `<div class="group">${l.map((v) => `<div class="cell option" data-key="${v.id}" data-act="view" data-id="f${v.id}" role="button" tabindex="0" aria-label="${esc(v.title)}">${/^https?:/.test(v.picture) && !bad[v.picture] ? `<img src="${esc(v.picture)}" alt="" loading="lazy" referrerpolicy="no-referrer">` : ""}<div><b>${esc(v.title)}</b><p>${esc(aboutIt(v))}</p></div><div class="pack even">${/^https?:/.test(v.page) ? `<button class="plain small" data-act="page" data-id="${esc(v.page)}">Open Page</button>` : ""}<button class="plain small" data-act="take" data-id="${v.id}">Use This One</button></div></div>`).join("")}</div>`;
const liveBox = () => { const l = picks(); return l.length ? `<section data-key="live"><div class="head"><h2>${L.live.length ? `${l.length} Found So Far` : L.phase === "which" ? l.some((v) => v.height) ? "Is It One of These?" : "Pages That Have It" : `It Could Also Be ${l.length === 1 ? "This One" : `One of These ${l.length}`}`}</h2></div>${options(l)}</section>` : ""; };
// It isn't certain which one was meant: the others it could be, right under it
const doubtBox = () => { const l = apart(L.doubts || [], ...L.all); return l.length ? `<section data-key="doubt"><div class="head"><h2>${l.length === 1 ? "Or Is It This One?" : "Or Is It One of These?"}</h2></div>${options(l)}</section>` : ""; };

// "word -not 10-20", as on the Mac
function fits(title, typed) {
  const t = title.toLowerCase() + " " + title.toLowerCase().replace(/[._]+/g, " ");           // "two towers" finds The.Two.Towers as well
  return typed.toLowerCase().split(/\s+/).filter(Boolean).every((w) => {
    if (w.length > 1 && w[0] === "-") return !t.includes(w.slice(1));
    const m = w.match(/^(\d+)-(\d+)$/);
    if (m && +m[1] <= +m[2]) return (t.replace(/\[[^\]]*\]|\([^)]*\)|\b\d+(p|i|k|bit|fps)\b/g, " ").match(/\d+/g) || []).some((n) => +n >= +m[1] && +n <= +m[2]);
    return t.includes(w);
  });
}
function many() {
  const c = new Set(L.chosen), l = L.all.filter((v) => fits(v.title + " " + v.by, filter)), every = l.length && l.every((v) => c.has(v.id));
  return `<h2 class="big-title">${count(L.all.length, "Video")}</h2><p class="d">${esc(L.address)}</p>
  ${field("none", "text", filter, "Words, or numbers like 10-20", { live: "filter", wipe: true, style: "margin-top:14px" })}
  <section style="margin-top:16px"><div class="head"><span class="d">${l.length === L.all.length ? "" : `${l.length} shown, `}${c.size} selected</span>${link(every ? "Select None" : l.length === L.all.length ? "Select All" : "Select These", "all", every ? "" : "1")}</div>
  ${l.length ? `<div class="group">${l.map((v) => `<label class="cell choose" style="--in:54px" data-key="${v.id}"><input type="checkbox" data-act="tick" data-id="${v.id}" ${c.has(v.id) ? "checked" : ""}><span class="mark">${svg("check")}</span><div>${esc(v.title)}<p>${esc(v.detail)}</p></div></label>`).join("")}</div>` : '<div class="none"><p>Nothing fits the filter.</p></div>'}</section>`;
}

// ---- Choosing a folder yourself: on the Mac, in iCloud Drive or on the NAS

let W = null, goal = null;
/** What a finished file can do about the NAS: go there, or stop on its way. */
const nasRows = (l, letter) => {
  const of = (s) => l.filter((x) => x.nas === s).map((x) => x.id), can = of("can"), on = of("going"), bad_ = of("failed"), n = can.length > 1 ? can.length + " " : "";
  return [on.length && ["Stop Moving", "nasStop", `stop ${letter} ${on.join(" ")}`, icon("nope")], bad_.length && ["Try the NAS Again", "nasStop", `again ${letter} ${bad_.join(" ")}`, icon("again")], bad_.length && ["Leave It on the Mac", "nasStop", `stop ${letter} ${bad_.join(" ")}`, icon("mac")],
    can.length && S.nasOK && [`Move ${n}to NAS…`, "nasMenu", `move ${letter} ${can.join(" ")}`, icon("drive")], can.length && S.nasOK && [`Copy ${n}to NAS…`, "nasMenu", `keep ${letter} ${can.join(" ")}`, icon("file")]];
};
async function browse(at, make) {
  const own = W = { ...(W || {}), at, busy: true, why: "" };
  if (own.r) draw();
  const r = await (make ? api("folders", { at, name: make }) : api("folders?at=" + encodeURIComponent(at))).catch(() => ({ why: MAC })), first = !own.r;
  if (W !== own) return;
  const next = { ...own, busy: false, ...(r.ok ? { r, at: r.at } : { why: r.why || "That didn't work" }) };
  if (first) { W = null; go(() => { W = next; draw(); }, "rise"); } else { W = next; draw(); }
  if (r.ok) $("[data-key=folders]")?.scrollTo(0, 0);
}
function folderSheet() {
  const r = W.r || { list: [], at: "", name: "Choose a Folder" }, K = { cloud: "cloud", nas: "drive", disk: "drive", down: "down", home: "home" };
  return `<section class="sheet ${r.can ? "barred" : ""}" data-key="folders" role="dialog" aria-modal="true" aria-label="Choose a folder"><header>${r.at ? round("back", "Back", "folderUp") : round("x", "Cancel", "folderEnd")}<b></b><div>${W.busy ? `<span class="round">${SPIN}</span>` : ""}${r.can ? round("plus", "New Folder", "folderNew") : ""}</div></header>
  <div class="body"><h2 class="big-title">${esc(r.name)}</h2><p class="d">${esc(r.where || "On your Mac, in iCloud Drive or on the NAS")}</p>${W.why ? `<p class="d bad" role="alert">${esc(W.why)}</p>` : ""}
  ${W.r ? r.list.length ? `<section style="margin-top:16px"><div class="group iconed">${r.list.map((f) => cell(esc(f.name), "", { icon: K[f.kind] || "folder", act: "folder", id: f.path, key: f.path, next: true })).join("")}</div></section>` : '<div class="none"><p>No folders in here.</p></div>' : ""}</div>
  ${r.can ? `<footer class="one"><button class="main wide" data-act="folderUse">${goal ? goal.startsWith("keep") ? "Copy Here" : "Move Here" : "Save Here"}</button></footer>` : ""}</section>`;
}

// ---- Settings, filters, sites

const panelHead = (t, end = "") => `<header>${round("x", "Close", "panelEnd")}<b>${t}</b><div>${end}</div></header>`;
const panels = {
  settings: () => { const R = ONLY ? T?.room : S.room, rest = (R || []).map((d) => d.rest).filter(Boolean)[0];
    return `<section class="sheet" data-key="settings" role="dialog" aria-modal="true" aria-label="Settings">${panelHead(ONLY ? "Storage" : "Settings")}<div class="body">${rooms()}${rest ? `<p class="foot">${esc(rest)}</p>` : ""}
    ${ONLY ? "" : `${section("NAS", `${group([cell("Connection", S.nasOK ? "Connected" : S.nasBusy ? "Connecting…" : "Not Connected", { icon: "drive" }), !S.nasOK && !/permission|denied/.test(S.nasWhy) && `<button class="cell act" data-act="nas.connect" ${S.nasBusy ? "disabled" : ""}>Connect Now</button>`], "iconed")}<div class="seg" role="group" aria-label="Way to the NAS" style="margin-top:12px;--n:2;--at:${S.route === "wifi" ? 0 : 1}">${[["wifi", "Wi-Fi", "wifi"], ["wired", "Cable", "cable"]].map(([k, t, i]) => `<button data-act="route" data-id="${k}" aria-pressed="${S.route === k}" ${S.switching ? "disabled" : ""}>${svg(i)}${t}</button>`).join("")}</div>`, "", S.switching ? "Switching. Copies wait and carry on." : "Which way your Mac goes to the NAS. Copies wait while it changes and carry on.")}
    ${section("Finding Videos", group([flip("Look for a Better Version", "better", S.settings.findBetter, "Searches other sites for the same video in better quality"), flip("Use My Sign-In", "login", !!S.settings.login, "On sites where you're a member. It comes from Chrome on your Mac")]))}${section("History", group(['<button class="cell act" data-act="forget">Clear All History…</button>']), "", "Everything that was downloaded, looked up or searched for, here and on your Mac.")}`}
    ${IN ? "" : section("This Phone", group([cell("Connected To", esc(S.name || "Your Mac"), { icon: "mac" })], "iconed"), "", `To use this away from home, turn on Tailscale on your Mac and this phone, then pair again with a new code. To keep it on your Home Screen, open it in Safari, tap Share, then Add to Home Screen. ${ONLY ? "" : "To remove this phone, use Settings, then Phone on the Mac."}`)}</div></section>`; },
  save: () => K ? saveSheet() : "",
  follows: () => { const l = Y?.length === (S.follows || []).length ? Y : (S.follows || []).map((p) => ({ ...p, videos: null })); return `<section class="sheet" data-key="follows" role="dialog" aria-modal="true" aria-label="Following">${panelHead("Following", `${l.length ? round("again", "Check Now", "follow.all") : ""}${round("plus", "Follow a Page", "followNew")}`)}<div class="body">${l.length ? l.map(followed).join("") : nothing("No Pages Yet", IN ? "On a channel, a studio's page or a search, choose Follow This Page from the menu beside it. Its newest videos are shown here." : "Follow a channel, a studio or a search. Its newest videos are shown here, and what comes out later is marked as new.", '<button class="main" data-act="followNew">Follow a Page</button>')}</div></section>`; },
  sites: () => { const on = sitesOn(); return `<section class="sheet" data-key="sites" role="dialog" aria-modal="true" aria-label="Sites">${panelHead("Sites")}<div class="body"><section><div class="group">${Q.sites.map(([k, t]) => `<label class="cell choose" data-key="${esc(k)}"><input type="checkbox" data-act="site" data-id="${esc(k)}" ${on.includes(k) ? "checked" : ""}><div>${esc(t)}</div><span class="check">${svg("check")}</span></label>`).join("")}</div><p class="foot">For the next search you start here.</p></section></div></section>`; },
  filters: () => `<section class="sheet barred" data-key="filters" role="dialog" aria-modal="true" aria-label="Filters">${panelHead("Filters", rules.length ? round("bin", "Remove All Filters", "unrules") : "")}<div class="body"><section>${group([...rules.map(ruleBox), rules.length > 1 && choose("Match", "ruleAll", [["1", "Every filter"], ["", "Any one filter"]], anyRule ? "" : "1"), `<button class="cell act" data-act="rule">Add Filter</button>`, `<button class="cell act" data-act="presets">Presets</button>`])}</section>
    ${rules.some((x) => x.f === 0 && (x.o === 0 || x.o === 2)) ? `<section>${group([flip("Search the Sites for These Words Too", "send", D.send)])}</section>` : ""}
    ${F && R ? `<section>${group(R.columns.filter((c) => c.values.length > 1 || c.values.some((v) => v[2])).map((c) => { const on = c.values.filter((v) => v[2]).map((v) => v[0] || "Blank"); return `<details data-key="c${c.id}" class="cell-box"><summary class="cell"><div>${esc(c.name)}</div><span class="v"><span>${esc(on.join(", ") || "All")}</span>${svg("next")}</span></summary>${c.values.map(([v, n, y]) => `<label class="cell choose" style="padding-left:30px" data-key="${esc(v)}"><input type="checkbox" data-act="value" data-id="${c.id}" data-v="${esc(v)}" ${y ? "checked" : ""}><div>${esc(v || "Blank")} <span class="d">${n}</span></div><span class="check">${svg("check")}</span></label>`).join("")}</details>`; }))}</section>
    <section>${group([choose("Then Sort By", "sort2", [["", "Nothing"], ...sortWays().filter((w) => w[0].split(":")[0] !== sortAt(R.sort[0]).split(":")[0])], sortAt(R.sort[1])), flip("Only Names with Every Word I Typed", "names", R.names)])}</section>` : ""}</div>
    <footer class="one"><button class="main wide" data-act="panelEnd">${F && R ? `Show ${count(R.shown, "Result")}` : "Done"}</button></footer></section>`,
};
const box = (t, a, id, l, on, cls = "") => `<label class="box ${cls}"><span>${esc(said(l, on))}</span>${svg("chev")}<select class="pick" data-act="${a}" data-id="${id}" aria-label="${t}">${opts(l, on)}</select></label>`;
function ruleBox(x) {
  const k = kind(x), day = k === "date" && inDays(x);
  return `<div class="rule cell-box" data-key="r${x.n}">${box("What to filter by", "ruleF", x.n, Q.words.fields, x.f)}${box("Condition", "ruleO", x.n, Q.words[k], x.o)}${ic("nope", "Remove this filter", "unrule", x.n, "dim")}
    <div class="val"><div class="box"><input type="${k === "date" && !day ? "date" : "text"}" data-key="${k + day}" data-act="ruleV" data-id="${x.n}" value="${esc(x.v)}" ${k === "number" || day ? 'inputmode="decimal"' : 'autocapitalize="off" autocorrect="off" spellcheck="false"'} placeholder="${k === "text" ? "e.g. REMUX" : day ? "30" : "0"}" aria-label="Value"></div>${x.f === 1 ? box("Size unit", "ruleU", x.n, Q.words.units.map((u, i) => [i, u]), x.u, "unit") : day ? '<span class="d">days</span>' : ""}</div></div>`;
}

// ---- Menus and questions

const pick = (title, l) => () => `<dialog class="veil" data-key="menu" data-act="shut" aria-label="${esc(title || "Choices")}"><div class="menu gl" tabindex="-1" autofocus>${title ? `<h3>${esc(title)}</h3>` : ""}${l.filter(Boolean).map((r) => typeof r === "string" ? r : `<button class="m ${r[3]?.bad ? "bad" : ""} ${r[3]?.on ? "on" : ""}" data-act="${r[1]}" data-id="${esc(r[2])}">${r[3]?.icon ? svg(r[3].icon) : ""}<span>${esc(r[0])}${r[3]?.sub ? `<small>${esc(r[3].sub)}</small>` : ""}</span>${r[3]?.on ? `<span class="check">${svg("check")}</span>` : ""}</button>`).join("")}</div></dialog>`;
const LINE = "<hr>", icon = (i, bad) => ({ icon: i, bad });
const question = (title, text, label, a, id = "", o = {}) => () => `<dialog class="veil dim" data-key="ask" data-act="shut" aria-label="${esc(title)}"><form class="alert gl" data-act="${a}" data-id="${esc(id)}" ${o.hint === undefined ? 'tabindex="-1" autofocus' : ""}><h3>${esc(title)}</h3>${text ? `<p>${esc(text)}</p>` : ""}${o.hint !== undefined ? `<input type="text" name="text" data-free aria-label="${esc(o.hint || title)}" placeholder="${esc(o.hint)}" autocapitalize="${o.caps || "off"}" autocorrect="off" spellcheck="false" autofocus>` : ""}${o.more || ""}<div class="pack even"><button type="button" class="plain" data-act="shut">Cancel</button><button class="main" ${o.bad ? 'style="background:#e0283c"' : ""}>${esc(label)}</button></div></form></dialog>`;
const show = (m) => { menu = m; draw(); }, askFor = (...q) => { show(question(...q)); $(".alert input")?.focus(); };
const zoomFrom = (key) => { const e = $(`.shot[data-of="${CSS.escape(key)}"]`), r = e?.getBoundingClientRect(); return e && $("img", e) && r.bottom > 40 && r.top < innerHeight - 40 ? e : null; };
const SC = {}, place_ = () => tab + (tab === "search" && F ? F : "");
const stopSample = () => { const X = V?.sample; if (!X) return; V.sample = null; if (X.key) api(X.web ? "play" : "sample", { do: "stop", key: X.key }).catch(() => {}); players().forEach((e) => e.pause()); };

const kept = {};                          // the page's list while a search is open, and the other way round
const does = {
  // several at once
  pick(r) {
    const t = rowOf(+r), l = R.rows, a = l.findIndex((x) => x.row === pickedAt), b = l.findIndex((x) => x.row === +r), on = !picked.has(+r); if (!t) return;
    for (const x of shift && a >= 0 ? l.slice(Math.min(a, b), Math.max(a, b) + 1) : [t]) if (canPick(x)) picked[on ? "add" : "delete"](x.row);
    pickedAt = +r; draw();
  },
  pickAll() { const l = R.rows.filter(canPick), all = l.every((t) => picked.has(t.row)); for (const t of l) picked[all ? "delete" : "add"](t.row); draw(); },
  pickSome() { menu = null; choosing = true; draw(); },
  pickEnd(quiet) { picked.clear(); choosing = false; pickedAt = -1; if (quiet !== true) draw(); },
  async pickGet() {
    const l = chosen().filter(canPick); let n = 0;
    for (const t of l) t.added = "adding"; does.pickEnd();
    for (const t of l) if (await does.fetch(t.row, true)) n++;
    say(n === l.length ? `Downloading ${n} on your Mac` : `${n} of ${l.length} are downloading. The others say why`);
  },
  closeTop() { closeTop(); }, shut() { menu = null; draw(); },
  tab(id) {
    menu = null;
    if (id === tab) { if (scrollY > 4) return scrollTo({ top: 0, behavior: calm.matches ? "instant" : "smooth" }); if (id === "search") return F ? does.findBack() : $(".field input")?.focus(); return draw(); }
    SC[place_()] = scrollY; does.pickEnd(true);
    if (IN && (tab === "page" || id === "page")) { kept[tab === "page"] = [F, R]; [F, R] = kept[id === "page"] || [null, null]; }
    go(() => { tab = id; if (id === "history") H = null; draw(); scrollTo(0, SC[place_()] || 0); }, "tab"); tick(true);
  },
  panel(id) { menu = null; go(() => { panel = id; draw(); $(".sheet.last")?.scrollTo(0, 0); if (/^(sites|filters|follows)$/.test(id)) tick(true); }, "rise"); },
  panelEnd() { document.activeElement?.blur(); if (panel === "follows" && S.follows?.some((p) => p.new.length)) act("follow.seen"); go(() => { panel = null; draw(); }, "fall"); },
  wipe(a) { if (a === "nasFind") nasFind = ""; if (a === "pastFind") pastFind = ""; if (a === "filter") filter = ""; draw(); const e = $(`input[data-act="${a}"]`); if (e) { e.value = ""; e.focus(); } },
  views(k) { show(pick("", [viewPart(k), ...(k === "tor" ? [LINE, "<h3>Sort By</h3>", ...Object.entries(ORDER).map(([o, v]) => [v[0], "sortTor", o, { on: LK.tor.sort === o }])] : [])])); },
  way(id) { const [k, w] = id.split(":"); if (LK[k].way === w) return; glide(() => { LK[k].way = w; keepLooks(); if (menu) menu = pick("", [viewPart(k)]); draw(); if (menu) menu = null; }); setTimeout(() => { if (!menu) draw(); }, 420); },
  sortTor(o) { glide(() => { menu = null; LK.tor.sort = o; keepLooks(); draw(); }); },
  scope(s) { scope = s; keep("scope", s); draw(); tick(true); },
  unknow(k) { delete know.v[k]; draw(); const e = $(`[data-act=know][data-id="${CSS.escape(k)}"]`); if (e) { e.value = ""; e.focus(); } },
  knowMore() { show(pick("Add a detail", MORE.filter(([k]) => !know.more.includes(k)).map(([k]) => [k, "knowNew", k]))); },
  knowNew(k) { menu = null; know.more.push(k); draw(); $(`[data-act=know][data-id="${CSS.escape(k)}"]`)?.focus(); },
  clearLooks() { const n = S.lookups.filter((w) => !w.busy).length; show(pick(`Clear ${n === 1 ? "the finished search" : `${n} finished searches`}? What was found is gone then.`, [["Clear", "web.clearLooks", "", icon("bin"), { bad: true }]])); },
  postAgain() { const p = post; if (p) send_(p.body.text, p.body.known); }, postEnd() { post = null; draw(); },
  nasShow(k) { glide(() => { nasShow = k; draw(); }); }, pastShow(k) { glide(() => { pastShow = k; draw(); }); },
  // everything in a list at once
  webMenu() { const D = S.downloads; show(pick("", [S.canPause && ["Pause All", "web.pauseAll", "", icon("pause")], S.canResume && ["Resume All", "web.resumeAll", "", icon("play")], D.some((d) => d.phase === "done") && ["Clear Done", "web.clearFinished", "", icon("check")], (S.canPause || S.canResume || D.some((d) => d.phase === "done")) && LINE, ["Pages You Follow", "panel", "follows", icon("eye")]])); },
  nasMenu() { show(pick("", [S.paused ? ["Resume All", "nas.resume", "", icon("play")] : ["Pause All", "nas.pause", "", icon("pause")], S.items.some((i) => i.status === "waiting") && !S.busy && ["Check Now", "nas.check", "", icon("shield")], S.canCopy && ["Copy to NAS", "nas.copy", "", icon("send")], S.items.some((i) => arrived(i) && !gone.has(i.id)) && ["Clear Done", "clearDone", "", icon("check")], LINE, ["Way to the NAS", "panel", "settings", icon("drive")]])); },
  clearDone,
  // onto this phone
  async saveTo(ids) {
    menu = null; draw(); const of = ids.split(" "), r = await api("saves", { do: "what", of }).catch(() => ({ why: MAC }));
    if (!r.ok) return say(r.why || "That didn't work");
    go(() => { K = { of, files: r.files, title: r.title, may: r.may, on: new Set(r.files.map((f) => f.k)), clears: false, busy: false }; panel = "save"; draw(); $(".sheet.last")?.scrollTo(0, 0); }, "rise");
  },
  saveAll(on) { K.on = new Set(on ? K.files.map((f) => f.k) : []); draw(); },
  async saveNow() {
    const k = K; k.busy = true; draw();
    const all = k.on.size === k.files.length, r = await api("saves", { do: "begin", of: k.of, files: all ? undefined : [...k.on], clears: k.clears && k.may && (all || k.of[0][0] !== "t") }).catch(() => ({ why: MAC }));
    k.busy = false; if (!r.ok) { draw(); return say(r.why || "That didn't work"); }
    for (const i of r.ids) { line_.add(i); went.delete(i); } if (!waitsHere().some((s) => s.live)) latest = null;
    does.panelEnd(); await tick(true); handOver();
  },
  saveGo(id) {
    const s = byId(S.saves, id); menu = null; if (!s || s.done || s.gone) return draw();
    latest = id; went.add(id); try { sessionStorage.setItem("went", JSON.stringify([...went].slice(-200))); } catch {}
    const a = document.createElement("a"); a.href = s.url; document.body.append(a); a.click(); a.remove(); draw(); setTimeout(() => tick(true), 700);
  },
  saveStop(id) { const s = byId(S.saves, id); if (s) show(pick(`Stop saving “${s.name}”? It stays on your Mac.`, [["Stop", "saveDrop", id, icon("stop", true)]])); },
  saveMenu(id) { const s = byId(S.saves, id); if (s) show(pick(s.name, [!s.done && !s.gone && [s.live ? "Start Again" : "Save It Here", "saveGo", id, icon("down")], !s.done && !s.gone && LINE, [s.done || s.gone ? "Take Off This List" : "Don't Save It", "saveDrop", id, icon("bin", true)]])); },
  async saveDrop(id) { menu = null; if (latest === id) latest = null; line_.delete(id); glide(() => { S.saves = S.saves.filter((s) => s.id !== id); hash = ""; draw(); }); await api("saves", { do: "drop", id }).catch(() => say(MAC)); tick(true); },
  async saveClear() { glide(() => { S.saves = S.saves.filter((s) => !s.done); hash = ""; draw(); }); await api("saves", { do: "dropDone" }).catch(() => say(MAC)); tick(true); },
  findHere() { hither[hither.has(F) ? "delete" : "add"](F); draw(); if (hither.has(F)) say(`What you download from this search comes to ${MINE.replace("My", "your").replace("This", "this")} afterwards`); },
  jobHere(id) { const d = byId(S.downloads, id), on = !d?.phone; return act("job.phone", { id, phone: on }, on ? `It comes here when it's finished` : "It stays on your Mac"); },
  async torHere(id) { const t = T.list.find((x) => x.hash === id), on = !t?.phone; menu = null; draw(); const r = await api("torrents", { do: "phone", hash: id, phone: on }).catch(() => ({ why: MAC })); say(r.ok ? on ? "It comes here when it's finished" : "It stays on your Mac" : r.why || "That didn't work"); tick(true); },
  fetchHere(r) { menu = null; draw(); return does.fetch(r, false, true); },
  followNew() { askFor("Follow a Page", "Paste the address of a channel, a studio's page or a search. It's looked at once a day.", "Follow", "followAt", "", { hint: "https://\u2026" }); },
  async followGet(k) { const [id, ...key] = k.split(" "); menu = null; if (await act("follow.get", { id, keys: [key.join(" ")] }, "Getting it")) tick(true); },
  followMenu(k) { const [id, ...key] = k.split(" "), is = (v) => v.key === key.join(" "), isNew = S.follows.find((p) => p.id === id)?.new.find(is), v = isNew || Y?.find((p) => p.id === id)?.videos.find(is); if (v) show(pick(v.title, [["Look It Up", "followLook", v.url, icon("search")], ["Download", "followGet", k, icon("down")], ["Open Page", "page", v.url, icon("link")], isNew && LINE, isNew && ["Not This One", "followDrop", k, icon("bin", true)]])); },
  followPage(id) { const p = S.follows.find((p) => p.id === id); if (p) show(pick(p.title, [["Download New Videos Automatically", "followAuto", id, { on: p.auto, icon: "down" }], ["Check Now", "follow.now", id, { icon: "again", sub: p.busy ? "It's being checked now" : p.looked ? "Checked " + since(p.looked) : "" }], ["Open Page", "page", p.url, icon("link")], LINE, ["Stop Following", "follow.remove", id, icon("bin", true)]])); },
  followAuto(id) { const p = S.follows.find((p) => p.id === id); menu = null; draw(); return act("follow.auto", { id, on: !p?.auto }, p?.auto ? "New videos are only shown" : "New videos download by themselves"); },
  followAll(id) { wholly[wholly.has(id) ? "delete" : "add"](id); glide(draw); },
  followLook(url) { menu = null; go(() => { panel = null; tab = "downloads"; draw(); scrollTo(0, 0); }, "fall"); return send_(url); },
  async followDrop(k) { const [id, ...key] = k.split(" "); menu = null; draw(); if (await act("follow.drop", { id, keys: [key.join(" ")] })) tick(true); },
  torsMenu() { show(pick("", [["Pause All", "tor.pause", "all", icon("pause")], ["Resume All", "tor.resume", "all", icon("play")]])); },
  resMenu() { show(pick("", [R.busy ? ["Stop Searching", "findStop", "", icon("stop")] : ["Search Again", "findAgain", "", icon("again")], ["Filters", "panel", "filters", icon("sliders")], R.rows.some(canPick) && ["Select Several", "pickSome", "", icon("check")], LINE, ["Close This Search", "closeThis", "", icon("bin", true)]])); },
  pastsMenu() { show(pick("Clear what was added in the", ["Last Hour", "Last 24 Hours", "Last 7 Days", "Last 30 Days", "Last Year", "All Time"].map((t) => [t, t === "All Time" ? "clearAll" : "clear", t, { bad: true }]))); },
  clearAll() { show(question("Clear the Whole List?", "The files themselves stay where they are.", "Clear", "clear", "All Time", { bad: true })); },
  addTorrent() { askFor("Add a Torrent", "Paste a magnet link or the address of a torrent file.", "Add", "torrent", "", { hint: "magnet:?xt=…", more: PHONE ? `<label class="cell here"><div>Then Move It to ${MINE}</div><input type="checkbox" switch name="phone" data-free></label>` : "" }); },
  // filters
  rule() { rules.push({ n: ++ruleN, f: 0, o: 0, u: 1, v: "" }); draw(); $(`[data-act=ruleV][data-id="${ruleN}"]`)?.focus(); },
  unrule(n) { rules = rules.filter((x) => x.n !== +n); draw(); sendRules(); }, unrules() { rules = []; draw(); sendRules(); },
  presets() { const l = Object.keys(Q.presets); show(pick(l.length ? "Presets" : "No presets yet", [...l.map((n) => [n, "preset", n, icon("save")]), l.length && LINE, texts(rules).length && ["Save These Filters…", "savePreset", "", icon("plus")], l.length && ["Delete a Preset…", "oldPresets", "", icon("bin", true)]])); },
  preset(n) { const p = Q.presets[n]; menu = null; rules = p.rules.map(ruleOf); anyRule = p.matchAll === false; draw(); sendRules(); },
  savePreset() { askFor("Save These Filters", "", "Save", "presetName", "", { hint: "Name", caps: "words" }); },
  oldPresets() { show(pick("Delete a preset", Object.keys(Q.presets).map((n) => [n, "dropPreset", n, icon("bin", true)]))); },
  async dropPreset(n) { menu = null; delete Q.presets[n]; draw(); await ask("preset", { name: n, rows: [] }); },
  async unvalue(id) { const at = id.indexOf(":"), c = R.columns.find((c) => c.id === +id.slice(0, at)), v = c?.values.find((v) => v[0] === id.slice(at + 1)); if (!v) return; v[2] = false; draw(); await ask("values", { id: F, column: c.id, values: c.values.filter((v) => v[2]).map((v) => v[0]) }); tick(true); },
  // a search
  openFind(id) { SC[place_()] = scrollY; go(() => { tab = "search"; F = id; R = null; more = 50; panel = null; draw(); scrollTo(0, 0); }, "push"); tick(true); },
  findBack() { if (!F) return; if (R?.followed?.fresh) ask("seen", { id: F }); go(() => { if (D.home) { [rules, anyRule] = D.home; D.home = null; } F = R = null; draw(); scrollTo(0, SC.search || 0); }, "pop"); tick(true); },
  // a group or an uploader that's followed
  whoMenu(id) { const p = byId(Q?.follows, id); if (p) show(pick(p.name, [["Check Now", "whoNow", id, icon("again")], LINE, ["Stop Following", "whoStop", id, icon("nope", true)]])); },
  async whoNow(id) { menu = null; draw(); await ask("again", { id }); tick(true); },
  async whoStop(id) { menu = null; glide(() => { Q.follows = Q.follows.filter((p) => p.id !== id); draw(); }); await ask("close", { id }); },
  async closeFind(id) { glide(() => { Q.tabs = Q.tabs.filter((t) => t.id !== id); draw(); }); await ask("close", { id }); },
  async closeThis() { const id = F; menu = null; if (Q) Q.tabs = Q.tabs.filter((t) => t.id !== id); does.findBack(); await ask("close", { id }); },
  async findStop() { menu = null; draw(); await ask("stop", { id: F }); tick(true); },
  async showAll() { rules = []; anyRule = false; if (D.home) D.tied = []; draw(); await ask("clear", { id: F }); tick(true); },
  async findRetry() { await ask("retry", { id: F }); tick(true); },
  async findAgain() { menu = null; draw(); await ask("again", { id: F, send: D.send }); tick(true); },
  moreFind() { more += 100; tick(true); },
  async fetch(r, quiet, here_) {
    const t = rowOf(r), id = F, me = F + ":" + r; if (!t) return false; oops.delete(me); t.added = "adding"; draw();
    const more = IN ? await bring(t) : {};              // what only the browser can get: the page that says where it is, a file behind a sign-in
    if (PHONE) more.phone = !!here_ || hither.has(id);
    const a = more.why ? more : quiet ? await api("search", { do: "get", id, row: +r, name: t.name, ...more }).catch(() => ({ why: MAC })) : await ask("get", { id, row: +r, name: t.name, ...more });
    if (!a.ok) { const why = more.else || a.why || "That didn't work"; t.added = ""; oops.set(me, why); if ((more.why || more.else) && !quiet) say(why); } else if (!quiet) say(more.phone ? "Downloading on your Mac, then it comes here" : "Downloading on your Mac");
    if (!quiet || !a.ok) draw(); tick(true); return !!a.ok;
  },
  rowMenu(r) { const t = rowOf(r); if (!t) return; const l = !!V; show(pick(t.name, [!l && t.play && ["Play a Sample", "rowSample", r, icon("play")], t.page && ["Look Up Details", "rowLook", r, icon("look")], t.play && !t.music && ["Get Stills From the File", "rowStills", r, icon("photo")], ["Show What's Inside", "rowFiles", r, icon("file")], PHONE && canPick(t) && !hither.has(F) && [`Download, Then to ${MINE}`, "fetchHere", r, icon("phone")], t.page && ["Open Page", "page", t.page, icon("safari")], t.more?.length && LINE, ...(t.more || []).map((m) => [m, "moreRow", r + ":" + m, icon("people")])])); },
  async moreRow(id) { menu = null; draw(); const at = id.indexOf(":"), r = await ask("more", { id: F, row: +id.slice(0, at), which: id.slice(at + 1) }); if (r.said) { say(r.said); tick(true); } else if (r.ok) does.openMore(r.id); },
  openMore(id) { stopSample(); if (V?.pic) AT[V.from + V.id] = V.pic; if (D.home) { [rules, anyRule] = D.home; D.home = null; } go(() => { V = null; panel = null; menu = null; scope = "torrents"; tab = "search"; F = id; R = null; more = 50; draw(); scrollTo(0, 0); }, "push"); tick(true); },
  async find(i) { const look = V?.looks[+i]; if (!look) return; say("Searching for it…"); const r = await ask("find", { look }); if (r.ok) does.openMore(r.id); },
  // one of them, large
  view(id, then) {
    const from = id[0], key = from === "s" ? +id.slice(1) : id.slice(1), t = { s: () => rowOf(key), t: () => T.list.find((x) => x.hash === key), j: () => byId(S.downloads, key), m: () => byId(S.items, key), h: () => byId(H, key), f: () => byId(founds(), key) }[from]();
    if (!t) { menu = null; return draw(); }
    const e = zoomFrom(id); if (e) e.style.viewTransitionName = "hero";
    go(() => { if (e) e.style.viewTransitionName = ""; menu = null; V = { from, id: key, name: t.name, at: 0, pic: AT[id], last: t, sample: null, beat: 0, jump: true, looks: [] }; V.at = Math.max(0, slides().indexOf(AT[id])); V.pic = undefined; draw(); $(".view").scrollTo(0, 0); }, "rise", e ? "rises zooms" : "rises");
    then?.(); readAbout(); readPics(); tick(true);
    if (IN && tab === "page" && from === "s" && t.way === false) bring(t, true).then(() => tick(true));
  },
  viewAt(i) { slideTo(+i); draw(); },
  viewEnd() {
    if (!V) return; stopSample();
    const id = V.from + V.id; if (V.pic) AT[id] = V.pic;
    let e = zoomFrom(id);
    go(() => { V = null; held = 0; draw(); e = e && zoomFrom(id); if (e) e.style.viewTransitionName = "hero"; }, "fall", e ? "rises zooms" : "rises");
    moving?.finished.catch(() => {}).finally(() => { if (e) e.style.viewTransitionName = ""; });
  },
  story() { const k = reel(); k.long = !k.long; draw(); }, allParts() { V.all = true; draw(); }, allFiles() { V.allFiles = true; draw(); },
  async files() { const v = V, name = v.last.name; v.files = { state: "looking" }; draw(); while (V === v && v.files?.state === "looking") { const r = await api("search", { do: "files", id: F, row: v.id, name }).catch(() => ({})); if (V !== v) return; v.files = r.ok ? r : { state: "failed", text: r.why || MAC }; draw(); if (v.files.state === "looking") await new Promise((d) => setTimeout(d, 1100)); } },
  rowFiles(r) { if (V) { menu = null; does.files(); } else does.view("s" + r, () => setTimeout(() => does.files(), 60)); setTimeout(() => $(".view")?.scrollTo({ top: 1e5, behavior: "smooth" }), 620); },
  rowSample(r) { does.view("s" + r, () => does.sample()); }, torSample(h) { does.view("t" + h, () => does.sample()); },
  async sample() {
    const by = web() ? "play" : "sample";
    if (V.sample?.key) api(by, { do: "stop", key: V.sample.key }).catch(() => {});
    const X = V.sample = { state: "loading", text: web() ? "Opening it…" : "Getting the torrent…", turn: 1, at: 0, length: 0, video: !V.last.music, web: web() };
    draw(); wake();
    const r = await (V.from === "s" ? api("search", { do: "sample", id: F, row: V.id, name: V.name }) : api(by, web() ? { do: "start", id: V.from + V.id } : { do: "start", hash: V.id })).catch(() => ({}));
    if (V?.sample !== X) { if (r.key) api(by, { do: "stop", key: r.key }).catch(() => {}); return; }
    if (r.ok) X.key = r.key; else X.why = r.why || MAC;
    draw(); tick(true);
  },
  sampleEnd() { if (!V?.sample) return; stopSample(); V.jump = true; draw(); players().forEach((e) => e.load()); },
  async rowLook(r) { menu = null; const t = rowOf(r); if (!t) return draw(); t.looking = true; draw(); const a = await ask("look", { id: F, row: +r, name: t.name }); if (a.ok) say("Your Mac is reading its page"); else t.looking = false; tick(true); },
  async rowStills(r) { menu = null; const t = rowOf(r); if (!t) return draw(); t.making = "Getting the torrent…"; if (!V) does.view("s" + r); else draw(); const a = await ask("stills", { id: F, row: +r, name: t.name }); if (!a.ok) t.making = ""; tick(true); },
  page(u) { if (menu) { menu = null; draw(); } if (/^https?:/.test(u)) window.open(u, "_blank", "noopener"); },
  // a look-up
  async look(id) {
    const r = await Promise.race([api(`lookup?id=${id}&h=`).catch(() => null), new Promise((d) => setTimeout(d, 600))]), e = r?.d?.phase === "ready" && r.d.all.length === 1 ? zoomFrom("w" + id) : null;
    if (e) e.style.viewTransitionName = "hero";
    go(() => { if (e) e.style.viewTransitionName = ""; open = id; L = r?.d || null; lookHash = r?.h || ""; filter = ""; steps = false; later = false; typing = {}; piece = { on: false, from: "", to: "" }; piecesOf(L); draw(); $(".sheet.last")?.scrollTo(0, 0); }, "rise", e ? "rises zooms" : "rises"); tick(true);
  },
  back() { go(() => { open = null; draw(); }, "fall"); },
  async "look.close"() { const id = open; go(() => { open = null; S.lookups = S.lookups.filter((w) => w.id !== id); draw(); }, "fall"); act("look.close", { id }); },
  steps() { steps = !steps; draw(); }, sound() { sound = !sound; draw(); },
  others() { const l = otherOnes(), here = siteOf(L.address); show(pick(l.length ? l.every((v) => siteOf(v.page) === here) ? "Other videos on this page" : "Others that were found" : "", [...l.map((v) => [v.title, "swap", v.id, { sub: aboutIt(v) }]), l.length && L.canMore && LINE, L.canMore && ["Look for More on This Page", "look.more", "", icon("look")]])); },
  swap(v) { menu = null; act("look.swap", { id: open, video: v }); }, take(v) { act("look.take", { id: open, video: v }); },
  use(v) { const l = [...L.live, ...(L.maybe || []), ...(L.doubts || [])].some((x) => x.id === v), best = L.better?.video?.id === v; does.viewEnd(); best ? act("look.better", { id: open }) : act(l ? "look.take" : "look.swap", { id: open, video: v }); },
  foundMenu(v) { const t = byId(founds(), v); if (t) show(pick(t.title, [/^https?:/.test(t.page) && ["Open Page", "page", t.page, icon("safari")], !L.all.some((x) => x.id === v) && ["Use This One", "use", v, icon("ok")]])); },
  playThis(v) { does.view("f" + v, () => does.sample()); },
  which() { show(pick("Which one is it?", L.names.map((n) => [n, "really", n]))); }, really(n) { menu = null; act("look.really", { id: open, text: n }); },
  withDetails() { const t = L.wanted || L.typed || L.address; go(() => { open = null; L = null; tab = "search"; scope = "web"; D.text = t; know.on = true; draw(); scrollTo(0, 0); }, "fall"); $("[data-act=know]")?.focus(); },
  async anew() { await flush(); const id = open; if (await act("look.anew", { id }, "Searching again. This one stays in your list")) does.back(); },
  addField() { show(pick("Add a detail", L.more.map((k) => [k, "newField", k]))); }, newField(k) { menu = null; act("look.field", { id: open, field: k, text: "" }); }, unfield(k) { delete typing[k]; act("look.unfield", { id: open, field: k }); },
  all(on) { const l = L.all.filter((v) => fits(v.title + " " + v.by, filter)).map((v) => v.id); L.chosen = on ? [...new Set([...L.chosen, ...l])] : L.chosen.filter((x) => !l.includes(x)); draw(); act("look.choose", { id: open, videos: l, on: !!on }); },
  async alone() { const id = open, n = L.chosen.length; await flush(); if (await act("look.alone", { id }, n > 1 ? "Each has a search of its own now" : "It has a search of its own now")) does.back(); },
  async get() { const id = open, dest = S.places.some((p) => p.k === to) ? to : "downloads"; await flush(); const here_ = !!PHONE && later; if (await act("look.download", { id, to: here_ ? "downloads" : dest, sound, part: pieceOf(), phone: here_ }, here_ ? "Downloading on your Mac, then it comes here" : "Downloading on your Mac")) go(() => { open = null; sound = false; draw(); }, "fall"); },
  folder(p) { browse(p); }, folderUp() { browse(W.r.up); }, folderEnd() { go(() => { W = goal = null; draw(); }, "fall"); },
  folderNew() { askFor("New Folder", `In ${W.r.name}`, "Create", "folderName", "", { hint: "Name", caps: "words" }); },
  folderUse() { const p = W.r; if (goal) { const w = goal; return go(() => { W = goal = null; draw(); does.nasGo(w + "|" + p.at); }, "fall"); } if (!S.places.some((x) => x.k === p.at)) S.places.push({ k: p.at, t: p.name }); saveTo(p.at); go(() => { W = null; draw(); }, "fall"); },
  // a row that opens
  bunch(id) { const m = BUNCH[id]; if (!m) return; menu = null; if (m.found) return; glide(() => { unfold([id], !OPEN.has(id)); draw(); }); },
  bunchAll(id) { const m = BUNCH[id]; menu = null; if (m) glide(() => { const l = within(m.b); unfold(l, l.some((i) => !OPEN.has(i))); draw(); }); },
  bunchMenu(id) {
    const m = BUNCH[id]; if (!m) return;
    const l = m.leaves.map((x) => x.x), all = within(m.b), on = OPEN.has(id) || m.found, k = { j: "job", m: "item", h: "history" }[m.letter], n = l.length, can = (f) => l.some(f), failed = l.filter((i) => i.upload === "failed").length, here_ = !PHONE ? [] : k === "item" ? l : l.filter((x) => k === "job" ? x.phase === "done" : x.there);
    const act = (t, a, i, bad) => [t, "bunchDo", a + " " + id, icon(i, bad)];
    show(pick(m.b.t, [[on ? "Collapse" : "Expand", "bunch", id, icon(on ? "fold" : "chev")], all.length > 1 && all.some((i) => !OPEN.has(i)) && ["Expand All", "bunchAll", id, icon("unfold")], LINE,
      k === "item" && can((i) => !i.held && ["queued", "running", "paused"].includes(i.work)) && act("Pause", "item.pause", "pause"), k === "item" && can((i) => i.held) && act("Resume", "item.resume", "play"), failed && act(failed > 1 ? `Try ${failed} Again` : "Try Again", "item.again", "again"),
      k === "job" && can((d) => !d.live && /^(working|waiting)$/.test(d.phase)) && act("Pause", "job.pause", "pause"), k === "job" && can((d) => /^(paused|failed)$/.test(d.phase)) && act("Resume", "job.resume", "play"),
      ...(k === "item" ? [] : nasRows(l, m.letter)),
      here_.length && [here_.length > 1 ? `Save ${here_.length} to ${PHONE}…` : `Save to ${PHONE}…`, "saveTo", here_.map((x) => m.letter + x.id).join(" "), icon("phone")],
      k === "item" && S.items.length > n && act("Move to Top", "item.top", "top"), k === "item" && S.items.length > n && act("Move to Bottom", "item.bottom", "low"), LINE, [`Remove ${n} from List…`, "bunchGone", id, icon("bin", true)]]));
  },
  async bunchDo(w) { const [a, ...r] = w.split(" "), m = BUNCH[r.join(" ")]; menu = null; draw(); if (m) await act(a, { ids: m.leaves.map((x) => x.x.id) }); },
  bunchGone(id) { const m = BUNCH[id], n = m.leaves.length; show(question(`Remove ${n} from the List?`, `All ${n} of \u201c${m.b.t}\u201d come off this list. Files that were saved stay where they are.`, "Remove", "bunchOff", id, { bad: true })); },
  async bunchOff(id) {
    const m = BUNCH[id], ids = m.leaves.map((x) => x.x.id), k = { j: "job", m: "item", h: "history" }[m.letter]; menu = null; draw();
    if (await act(k + ".remove", { ids }, "Removed from the list")) { if (k === "history") H = H?.filter((e) => !ids.includes(e.id)); hash = ""; }
    if (k === "history") { H = null; tick(true); }
  },
  // one row
  jobMenu(id) { const d = byId(S.downloads, id); if (!d) return; const a = jobAct(d); show(pick(d.title, [a && [a[0], a[1], id, icon(a[2])], !d.live && d.phase !== "waiting" && ["Start Over", "job.restart", id, icon("again")], d.phase === "failed" && ["Change Options", "job.options", id, icon("sliders")], ...nasRows([d], "j"), PHONE && (d.phase === "done" ? [`Save to ${PHONE}…`, "saveTo", "j" + id, icon("phone")] : d.phone ? ["Keep It on the Mac", "jobHere", id, icon("mac")] : [`Then Move It to ${MINE}`, "jobHere", id, icon("phone")]), d.page && ["Open Page", "page", d.page, icon("safari")], LINE, ["Remove", "job.remove", id, icon("bin", true)]])); },
  itemMenu(id) { const i = byId(S.items, id); if (!i) return; const a = itemAct(i); show(pick(i.title || i.name, [a && [a[0], a[1], id, icon(a[2])], ["Process Again", "item.again", id, icon("gears")], ["Check Again", "item.recheck", id, icon("shield")], ["Set Name…", "nameIt", id, icon("pen")], PHONE && [`Save to ${PHONE}…`, "saveTo", "m" + id, icon("phone")], LINE, ["Move to Top", "item.top", id, icon("top")], ["Move to Bottom", "item.bottom", id, icon("low")], i.from && ["Download Again", "item.download", id, icon("down")], LINE, ["Remove from List", "item.remove", id, icon("bin", true)]])); },
  // from the Mac to the NAS: into a folder that's known, or one you look for
  nasMenu(w) { const [how] = w.split(" "); show(pick(how === "keep" ? "Copy to NAS" : "Move to NAS", [...(S.nasPlaces || []).map((p) => [p.t, "nasGo", w + "|" + p.k, icon("drive")]), LINE, ["Choose Folder…", "nasPick", w, icon("folder")]])); },
  async nasGo(w) { const at = w.indexOf("|"), [how, letter, ...ids] = w.slice(0, at).split(" "); menu = null; draw(); await act((letter === "j" ? "job" : "history") + ".nas", { ids, to: w.slice(at + 1), keep: how === "keep" }, how === "keep" ? "Copying to the NAS" : "On its way to the NAS"); if (letter === "h") { H = null; tick(true); } },
  nasPick(w) { menu = null; W = null; goal = w; browse(S.nasPlaces?.[0]?.k.split("/").slice(0, 3).join("/") || ""); },
  async nasStop(w) { const [how, letter, ...ids] = w.split(" "); menu = null; draw(); await act((letter === "j" ? "job" : "history") + ".nas", { ids, [how]: true }, how === "stop" ? "Stopped. It stays on the Mac" : ""); if (letter === "h") { H = null; tick(true); } },
  nameIt(id) { askFor(byId(S.items, id).name, "Type the title and year, like Klaus (2019). For an episode, the show's name and year.", "Try This", "name", id, { hint: "Title (Year)", caps: "words" }); },
  toNAS(id) { const t = T.list.find((x) => x.hash === id); show(question("Send to NAS?", `Mediawright checks “${t.name}”, finishes it and copies it to the NAS. When every video in it is confirmed there, the torrent and all its files are deleted from your Mac.`, "Send", ONLY ? "tor.tonas" : "tor.nas", id)); },
  torMenu(id) { const t = T.list.find((x) => x.hash === id); if (!t) return; const l = !!V; show(pick(t.name, [off(t) ? ["Resume", "tor.resume", id, icon("play")] : !ended(t) && ["Pause", "tor.pause", id, icon("pause")], !l && t.play && ["Play a Sample", "torSample", id, icon("play")], t.stills && [`Get ${t.pics?.length ? "Other " : ""}Stills from the Video`, "tor.stills", id, icon("photo")], t.lookup && ["Look Up Screenshots and Details", "tor.lookup", id, icon("look")], t.page && ["Open Its Page", "page", t.page, icon("safari")], T.search && t.lookup && ["More From…", "moreMenu", id, icon("people")], LINE, canSend(t) && ["Send to NAS…", "toNAS", id, icon("send")], canKeep(t) ? [`Save to ${PHONE}…`, "saveTo", "t" + id, icon("phone")] : PHONE && T.nas && !ended(t) && (t.phone ? ["Keep It on the Mac", "torHere", id, icon("mac")] : [`Then Move It to ${MINE}`, "torHere", id, icon("phone")]), ["Move to Top", "tor.top", id, icon("top")], ["Check Files", "tor.recheck", id, icon("shield")], LINE, ["Remove, Keep the Files", "tor.remove", id, icon("bin", true)]])); },
  async moreMenu(id) { const r = await ask("who", { hash: id }); if (!r.ok) { menu = null; return draw(); } show(pick("More from", r.more.length ? r.more.map((m) => [m, "moreTor", id + ":" + m, icon("people")]) : [["Find Out Who Uploaded It", "tor.lookup", id, icon("look")]])); },
  async moreTor(id) { menu = null; draw(); const at = id.indexOf(":"), r = await ask("more", { hash: id.slice(0, at), which: id.slice(at + 1) }); if (r.ok) does.openMore(r.id); },
  pastMenu(id) { const e = byId(H, id); if (!e) return; show(pick(e.name || e.title, [e.from && ["Open Page", "page", e.from, icon("safari")], e.from && ["Download Again", "history.again", id, icon("down")], ...nasRows([e], "h"), PHONE && e.there && [`Save to ${PHONE}…`, "saveTo", "h" + id, icon("phone")], (e.from || e.nas || PHONE && e.there) && LINE, ["Remove from List", "history.remove", id, icon("bin", true)]])); },
  forget() { show(question("Clear All History?", "Finished and failed downloads leave the lists, and open searches close, in Mediawright and in Sharewright. What was kept of them on your Mac is deleted. This can't be undone. Your files, running downloads, torrents and the pages you follow stay.", "Clear History", "forgetAll", "", { bad: true })); },
  async forgetAll() { menu = null; draw(); await act("set.forget", { on: true }, "The history is cleared"); H = null; tick(true); },
  async clear(t) { menu = null; await act("history.clear", { text: t }, "Cleared"); H = null; tick(true); },
  route(r) { if (r !== S.route) act("nas.route", { text: r }, "Switching. Copies wait and carry on"); },
};
const saveTo = (k) => { to = k; keep("to", k); };
let pendingField = null;
// what was chosen in Chrome, with Start Here and End Here
function piecesOf(l) { const [a, b] = l?.part || []; if (a || b) piece = { on: true, from: a ? clock(a) : "", to: b ? clock(b) : "" }; }
async function flush() { if (pendingField) { const [k, v] = pendingField; pendingField = null; await act("look.field", { id: open, field: k, text: v }); } }

// To the Mac with it. Until it has it, it stands in the list as being sent, and if the Mac can't be reached it stays there to be tried again
async function send_(text, known = {}) {
  const mine = post = { n: ME + "-" + Date.now(), text: text || Object.values(known).join(", "), body: { text, known }, bad: false };
  draw();
  const r = await api("do", { do: "web.open", asked: mine.n, ...mine.body }).catch(() => null);
  if (!r) { if (post === mine) post.bad = true; return draw(); }
  if (!r.ok) { if (post === mine) post = null; say(r.why || "That didn't work"); }
  await tick(true); if (post === mine) setTimeout(() => { if (post === mine) { post = null; draw(); } }, 2500);      // the list has it by then
}
const SAID = { "tor.nas": "On its way to the NAS", "tor.tonas": "On its way to the NAS", "tor.stills": "Your Mac is getting stills", "tor.lookup": "Your Mac is looking for its page", "job.remove": "Removed", "item.remove": "Removed from the list", "history.again": "Added to Downloads", "follow.get": "Getting them", "follow.remove": "You don't follow it any more", "follow.all": "Looking at all of them", "item.download": "Added to Downloads" };
async function run(a, id) {
  if (does[a]) return does[a](id);
  const goneFrom = { "job.remove": ["downloads", "j"], "item.remove": ["items", "m"], "history.remove": ["", "h"], "tor.remove": ["", "t"] }[a];
  if (V && goneFrom && goneFrom[1] === V.from) { menu = null; does.viewEnd(); }
  if (a.startsWith("tor.")) {
    menu = null; draw();
    const r = await api("torrents", { do: a.slice(4), hash: id }).catch(() => ({ why: MAC }));
    if (!r.ok) say(r.why || "That didn't work"); else { if (SAID[a]) say(SAID[a]); if (a === "tor.remove") glide(() => { T.list = T.list.filter((t) => t.hash !== id); draw(); }); }
    return tick(true);
  }
  if (a.startsWith("look.")) { menu = null; await flush(); draw(); return act(a, { id: open }); }
  menu = null; draw();
  if (await act(a, { id }, SAID[a]) && goneFrom) glide(() => { if (goneFrom[0]) S[goneFrom[0]] = S[goneFrom[0]].filter((x) => x.id !== id); else H = H?.filter((x) => x.id !== id); hash = ""; draw(); });
  if (a === "history.again") { H = null; tick(true); }
}

// ---- Fingers and keys

let swallow = false, hold = 0, holdAt = null, drag = null;
document.addEventListener("click", (e) => {
  if (swallow) { swallow = false; e.preventDefault(); e.stopPropagation(); return; }
  const b = e.target.closest("[data-act]");
  if (!b || b.matches("form, input, select") || b.classList.contains("veil") && e.target !== b) return;
  if (b.closest(".veil") === null || !anchor) { const r = b.getBoundingClientRect(); anchor = r; }
  run(b.dataset.act, b.dataset.id || "");
}, true);
// holding a row opens what its button with the dots does
document.addEventListener("pointerdown", (e) => {
  const r = e.target.closest?.("[data-hold]");
  // the next pictures are fetched as soon as a finger is on them
  const s = e.target.closest?.(".strip"); if (s) for (const i of $$("img[loading=lazy]", s)) i.loading = "eager";
  if (r && e.pointerType !== "mouse") { holdAt = [e.clientX, e.clientY]; clearTimeout(hold); hold = setTimeout(() => { swallow = true; anchor = { left: e.clientX, right: e.clientX, top: e.clientY - 12, bottom: e.clientY + 12 }; does[r.dataset.hold]?.(r.dataset.id); setTimeout(() => swallow = false, 900); }, 430); }
}, { passive: true });
document.addEventListener("pointermove", (e) => {
  if (holdAt && Math.hypot(e.clientX - holdAt[0], e.clientY - holdAt[1]) > 9) { clearTimeout(hold); holdAt = null; }
}, { passive: true });
for (const on of ["pointerup", "pointercancel"]) document.addEventListener(on, () => {
  clearTimeout(hold); holdAt = null;
});
// A finger that goes down from the top of a sheet takes it along, wherever on it that is
function grip(s) {
  if (s.gripped) return; s.gripped = true; let g = null;
  s.addEventListener("touchstart", (e) => { const t = e.touches[0]; g = e.touches.length > 1 || e.target.closest("input, select, video, audio") ? null : { x: t.clientX, y: t.clientY, by: 0, way: [] }; }, { passive: true });
  s.addEventListener("touchmove", (e) => {
    if (!g) return;
    const t = e.touches[0], dx = t.clientX - g.x, dy = t.clientY - g.y;
    if (!drag) {
      if (Math.hypot(dx, dy) < 4) return;
      if (s.scrollTop > 0 || dy <= Math.abs(dx) || !e.cancelable || !s.classList.contains("last") || menu) return void (g = null);
      drag = s; clearTimeout(hold); holdAt = null; g.way.push([e.timeStamp - 16, g.y]);
    }
    e.preventDefault(); g.by = Math.max(0, t.clientY - g.y); g.way.push([e.timeStamp, t.clientY]); if (g.way.length > 5) g.way.shift();
    s.style.translate = `0 ${g.by}px`; const v = $(".shade"); if (v) v.style.opacity = 1 - .8 * g.by / innerHeight;
  }, { passive: false });
  for (const on of ["touchend", "touchcancel"]) s.addEventListener(on, (e) => {
    const d = g; g = null; if (!d || drag !== s) return; drag = null;
    const [t0, y0] = d.way[0], [t1, y1] = d.way.at(-1), speed = e.timeStamp - t1 > 90 ? 0 : (y1 - y0) / Math.max(1, t1 - t0);
    if (on === "touchend" && (speed > .5 && d.by > 16 || d.by > Math.min(220, s.offsetHeight * .4) && speed > -.2)) return closeTop();
    const back = { duration: calm.matches ? 1 : 380, easing: "cubic-bezier(.2, .85, .25, 1)" }, v = $(".shade");
    s.animate([{ translate: `0 ${d.by}px` }, { translate: "0 0" }], back); s.style.translate = ""; if (v) { v.animate([{ opacity: v.style.opacity }, { opacity: 1 }], back); v.style.opacity = ""; }
  });
}
document.addEventListener("cancel", (e) => { e.preventDefault(); does.shut(); }, true);         // Esc, or the phone's own way back
document.addEventListener("contextmenu", (e) => { const r = e.target.closest("[data-hold]"); if (r) { e.preventDefault(); if (e.pointerType === "mouse" || !("ontouchstart" in window)) { anchor = { left: e.clientX, right: e.clientX, top: e.clientY, bottom: e.clientY }; does[r.dataset.hold]?.(r.dataset.id); } } });
document.addEventListener("submit", async (e) => {
  e.preventDefault();
  const f = e.target, a = f.dataset.act, box = $("input", f), text = (box?.value || "").trim(), id = f.dataset.id || "";
  if (a === "none") return box.blur();
  if (a === "clear" || a === "bunchOff" || a.startsWith("tor.")) return run(a, id);
  if (a === "presetName" && text) { menu = null; draw(); if ((await ask("preset", { name: text, rows: texts(rules), all: !anyRule })).ok) { Q.presets[text] = { rules: texts(rules), matchAll: !anyRule }; say("Saved"); } return; }
  if (a === "pair") return pairWith(text);
  if (a === "followAt" && text) { menu = null; draw(); if (await act("follow.add", { text }, "You follow this page now")) tick(true); return; }
  if (a === "folderName" && text) { menu = null; return browse(W.r.at, text); }
  if (!text && !(a === "find" && scope === "web" && !ONLY && Object.keys(facts()).length)) return box.focus();
  if (a === "name") { menu = null; draw(); return act("item.name", { id, text }, "Trying that name"); }
  // a magnet link or a torrent file goes to Sharewright, whichever field it was put in
  const isTorrent = /^magnet:/i.test(text) || /^https?:\S+\.torrent(\?\S*)?$/i.test(text), isLink = /^https?:\/\/\S+/i.test(text);
  if (a === "torrent" || a === "port" || (a === "add" || a === "find") && (isTorrent || ONLY && isLink)) {
    box.blur(); const here_ = !!$("input[name=phone]", f)?.checked, r = await api("torrents", { do: a === "port" ? "port" : "add", text, ...(here_ ? { phone: true } : {}) }).catch(() => ({ why: MAC }));
    if (r.ok) { if (a !== "port") { box.value = D.text = ""; menu = null; say(here_ ? "Added. It comes here when it's finished" : "Added to Sharewright"); } } else say(r.why || "That didn't work");
    draw(); return tick(true);
  }
  if (a === "find" && (isLink || scope === "web" && !ONLY) || a === "add") { document.activeElement?.blur(); box.value = ""; const f = a === "find" ? facts() : {}; if (a === "find") { D.text = ""; know.v = {}; know.more = []; } return send_(text, f); }
  if (a === "find") { box.blur(); if (!Q) return; const r = await ask("start", { text, category: D.category, sites: D.sites || [], rows: texts(rules), all: !anyRule, send: D.send }); if (r.ok) does.openFind(r.id); }
});
document.addEventListener("input", (e) => {
  const b = e.target, a = b.dataset?.act;
  if (a === "filter") { filter = b.value; draw(); } if (a === "nasFind") { nasFind = b.value; draw(); } if (a === "pastFind") { pastFind = b.value; draw(); }
  if (a === "findText") D.text = b.value;
  if (a === "know") { const had = !!know.v[b.dataset.id]; know.v[b.dataset.id] = b.value; if (had !== !!b.value) draw(); }
  if (a === "ruleV") { const x = rules.find((x) => x.n === +b.dataset.id); if (x) x.v = kind(x) === "number" || inDays(x) && kind(x) === "date" ? b.value.replace(",", ".").replace(/[^0-9.]/g, "") : b.value; }
  if (b.type === "range") b.style.setProperty("--p", 100 * (b.value - b.min) / Math.max(1, b.max - b.min) + "%");
  if (a === "wide") { const l = LK[b.dataset.id]; l[l.way === "grid" ? "grid" : "list"] = +b.value; keepLooks(); draw(); }
  if (a === "spot") { V.sample.drag = +b.value; draw(); }
  if (a === "pieceAt") { piece[b.dataset.id] = b.value; draw(); }
  if (a === "field") { typing[b.dataset.id] = b.value; pendingField = [b.dataset.id, b.value]; }
});
document.addEventListener("change", (e) => {
  const b = e.target, a = b.dataset?.act;
  if (b.nodeName === "SELECT") b.blur();
  if (a === "field") flush();
  if (a === "spot") { b.blur(); sampleFrom(+b.value); } if (a === "clipFile") sampleFrom(-1, +b.value);
  if (/^rule/.test(a || "")) {
    const x = rules.find((x) => x.n === +b.dataset.id);
    if (a === "ruleAll") anyRule = !b.value;
    if (a === "ruleF") { const was = kind(x); x.f = +b.value; if (kind(x) !== was) { x.o = Q.words[kind(x)][0][0]; x.v = ""; } }
    if (a === "ruleO") { const was = inDays(x); x.o = +b.value; if (kind(x) === "date" && inDays(x) !== was) x.v = ""; }
    if (a === "ruleU") x.u = +b.value;
    draw(); sendRules();
  }
  if (a === "category") { D.category = b.value; draw(); } if (a === "send") { D.send = b.checked; sendRules(true); }
  if (a === "knowOn") { know.on = b.checked; draw(); if (know.on) $("[data-act=know]")?.focus(); }
  if (a === "site") { const on = new Set(sitesOn()); b.checked ? on.add(b.dataset.id) : on.delete(b.dataset.id); D.sites = on.size ? [...on] : null; draw(); }
  if (a === "names") ask("names", { id: F, on: b.checked }).then(() => tick(true));
  if (a === "value") { const c = R.columns.find((c) => c.id === +b.dataset.id), v = c.values.find((v) => v[0] === b.dataset.v); v[2] = b.checked; draw(); ask("values", { id: F, column: c.id, values: c.values.filter((v) => v[2]).map((v) => v[0]) }).then(() => tick(true)); }
  if (a === "sort1") sortBy(b.value, sortAt(R.sort.slice(1).find((s) => s[0] !== +b.value.split(":")[0]))); if (a === "sort2") sortBy(sortAt(R.sort[0]), b.value);
  if (a === "to") { if (b.value === "choose") { b.value = S.places.some((p) => p.k === to) ? to : "downloads"; browse(""); } else { saveTo(b.value); draw(); } }
  if (a === "from") does.swap(b.value);
  if (a === "version") { flush(); act("look.version", { id: open, video: b.dataset.id, height: +b.value }); }
  if (a === "tick") { const id = b.dataset.id; L.chosen = b.checked ? [...L.chosen, id] : L.chosen.filter((x) => x !== id); draw(); act("look.choose", { id: open, videos: [id], on: b.checked }); }
  if (a === "piece") { piece.on = b.checked; draw(); }
  if (a === "later") { later = b.checked; draw(); } if (a === "findHere") does.findHere();
  if (a === "saveOff") { K.clears = b.checked; draw(); } if (a === "saveOne") { K.on[b.checked ? "add" : "delete"](b.dataset.id); draw(); }
  if (a === "better") act("set.findBetter", { on: b.checked }); if (a === "login") act("set.login", { text: b.checked ? "auto" : "" });
});
let frame = 0, resting = 0;
document.addEventListener("scroll", (e) => {
  const s = e.target;
  if (s === document) { root.classList.toggle("up", scrollY > 40); clearTimeout(hold); return; }
  if (s.classList?.contains("sheet")) return void s.classList.toggle("up", s.scrollTop > 130);
  if (s.classList?.contains("strip")) {
    const n = s.children.length, i = s.clientWidth ? Math.round(s.scrollLeft / s.clientWidth) : 0, b = s.children[i], box = s.parentNode;
    held = Date.now(); clearTimeout(hold); box.classList.add("moving"); clearTimeout(resting); resting = setTimeout(() => $$(".shot.moving").forEach((x) => x.classList.remove("moving")), 1200);
    if (b && b.dataset.key !== AT[s.dataset.id]) { AT[s.dataset.id] = b.dataset.key; const d = [...(s.nextElementSibling?.children || [])], on = n > 1 ? Math.round(i * (d.length - 1) / (n - 1)) : 0; d.forEach((x, k) => x.classList.toggle("on", k === on)); }
    return;
  }
  const k = reel();
  if (!k || !s.classList?.contains("swipe")) return;
  const st = s.parentNode; st.classList.add("moving"); clearTimeout(resting); resting = setTimeout(() => st.classList.remove("moving"), 1300);
  if (frame || k.going != null) return;
  frame = requestAnimationFrame(() => {
    frame = 0;
    const i = s.clientWidth ? Math.round(s.scrollLeft / s.clientWidth) : -1;
    if (k !== reel() || k.going != null || i < 0 || i === k.at) return;
    k.at = i; k.pic = s.children[i]?.dataset.key; draw(); st.classList.add("moving"); follow();
  });
}, true);
addEventListener("resize", () => { const k = reel(); if (k) { k.jump = true; draw(); } });
for (const on of ["ended", "playing", "error"]) document.addEventListener(on, (e) => {
  const X = V?.sample, el = e.target;
  if (!X?.src || !/^(VIDEO|AUDIO)$/.test(el.nodeName) || el.getAttribute("src") !== X.src || X.state !== "ready") return;
  if (on === "error") X.why = X.web ? "Your phone couldn't play it" : "Your phone couldn't play this sample"; else X.over = on === "ended";
  draw();
}, true);
document.addEventListener("keydown", (e) => { if (menu || /^(INPUT|SELECT|VIDEO|AUDIO)$/.test(e.target.nodeName)) return; if (e.key === "Escape") return closeTop(); const by = { ArrowRight: 1, ArrowLeft: -1 }[e.key]; if (V && by && !V.sample) { e.preventDefault(); does.viewAt(V.at + by); } });
document.addEventListener("load", (e) => {
  const i = e.target; if (i.nodeName !== "IMG") return;
  i.removeAttribute("data-bad"); const p = i.dataset.of; if (p) { shape[p] = i.naturalWidth / i.naturalHeight; $$(".swipe > div").find((d) => d.dataset.key === p)?.classList.toggle("odd", !!odd(p)); }
}, true);
document.addEventListener("error", (e) => {
  const i = e.target, u = i.nodeName === "IMG" && i.getAttribute("src");
  if (!u) return;
  if (!u.startsWith("/api/pic/")) { bad[u] = 1; return draw(); }
  // it may still be on its way to your Mac
  i.setAttribute("data-bad", ""); const n = tries[u] = (tries[u] || 0) + 1;
  if (n < 7) setTimeout(() => { if (i.isConnected && i.getAttribute("src") === u) i.src = u; }, 900 * n);
}, true);

async function pairWith(code) {
  code = code.replace(/\D/g, "");
  if (code.length !== 6) return say("The code has six digits");
  const name = /iPhone/.test(navigator.userAgent) ? "iPhone" : /iPad|Macintosh.*Mobile/.test(navigator.userAgent) ? "iPad" : /Android/.test(navigator.userAgent) ? "Android phone" : "Browser";
  try { const r = await api("pair", { code, name }); if (!r.ok) return say(r.why); paired = true; if (!ONLY) S = null; hash = ""; draw(); tick(true); } catch { say(MAC); }
}

// ---- Asking the Mac what's new, again and again while this is on screen

// Where you are, for an hour: a phone puts pages away when it needs the room, and the page starts anew when the app was updated
function keepHere() { if (!IN) try { sessionStorage.setItem("here", JSON.stringify({ t: Date.now(), tab, scope, text: D.text, know, F: tab === "search" ? F : null, open, y: scrollY })); } catch {} }
function comeBack() {
  if (IN) return;
  try {
    const p = JSON.parse(sessionStorage.getItem("here") || "null");
    if (!p || Date.now() - p.t > 36e5 || !["downloads", "nas", "torrents", "history", "search"].includes(p.tab) || ONLY && !["torrents", "search"].includes(p.tab)) return;
    tab = p.tab; D.text = p.text || ""; if (p.know?.v) know = p.know; if (p.F) F = p.F; if (!ONLY) { open = p.open || null; scope = p.scope || scope; }
    setTimeout(() => scrollTo(0, p.y || 0), 900);
  } catch {}
}
let going = false, again = false, timer, build = "", renewing = 0;
function renewed() {                      // the app was updated: so is this page. It waits while you're typing or something is on its way, and isn't stuck when that doesn't work
  if ($("input:focus, textarea:focus") || post || Date.now() - renewing < 20000) return false;
  renewing = Date.now(); keepHere(); location.reload(); return true;
}
async function tick(now) {
  clearTimeout(timer);
  if (going) { again ||= now; return; }
  if (!document.hidden && paired) {
    going = true;
    try {
      if (!ONLY) {
        const r = await api("state?h=" + (S ? hash : ""));
        if (r.d) { S = r.d; hash = r.h; for (const i of S.items) if (arrived(i)) came[i.id] ||= Date.now(); build ||= S.build; if (S.build !== build) renewed(); }
      }
      if (open && paired) {
        const id = open, l = await api(`lookup?id=${id}&h=${L ? lookHash : ""}`);
        if (id === open) { if (l.d) { if (!L) piecesOf(l.d); L = l.d; lookHash = l.h; for (const f of L.fields) if (typing[f.k] === f.v) delete typing[f.k]; } else if (!l.same) { does.back(); L = null; } }
      }
      const torrentsShown = tab === "torrents" || tab === "search" && scope === "torrents" || tab === "page" && F;
      if (torrentsShown) { if (tab === "torrents" || !T || beat % 3 === 0) { const t = await api("torrents"); if ("on" in t) T = t; } if ((tab === "search" && T?.search || tab === "page") && paired) await readSearch(now); }
      const X = V?.sample;
      if (X?.key && !X.why && (X.state === "loading" || ++V.beat % 5 === 0)) told(X, await api(X.web ? "play" : "sample", { do: "state", key: X.key }));
      if (panel === "follows" && paired) { const r = await api("follows?h=" + (Y ? yHash : "")); if (r.d) { Y = r.d.list; yHash = r.h; } }
      if (tab === "history" && !H) { const r = await api("history"); H = r.entries || []; HT = r.tree || []; KINDS = Object.fromEntries(r.kinds || [["nas", "On the NAS"], ["download", "Downloaded"], ["recording", "Recordings"], ["music", "Music"], ["video", "Adult Videos"]]); }
      lost = 0; readAbout(); readPics(); handOver();
    } catch { lost++; }
    going = false;
    draw();
  }
  timer = setTimeout(() => tick(), again ? (again = false, 60) : V?.sample?.state === "loading" ? 700 : open ? 1000 : lost ? 3000 : 1600);
}
document.addEventListener("visibilitychange", () => {
  if (document.hidden) return keepHere();
  wire.abort(); wire = new AbortController();      // what was on its way when the phone went to sleep doesn't come any more
  tick(true);
});
addEventListener("pagehide", keepHere); addEventListener("pageshow", (e) => { if (e.persisted) tick(true); });
comeBack();
const code = location.hash.slice(1);
if (/^\d{6}$/.test(code)) { history.replaceState(null, "", "/"); pairWith(code); } else { draw(); tick(true); }
