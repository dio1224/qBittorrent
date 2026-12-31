"use strict";
// Mediawright on the phone. The Mac does the work; this shows it and passes on what you tap.
// The same page, with only the torrents, is in Sharewright (data-only in its index.html).
const $ = (s) => document.querySelector(s), esc = (t) => String(t ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
const I = {
  down: '<path d="M12 4v11m0 0-4.5-4.5M12 15l4.5-4.5M5 19.5h14"/>', nas: '<rect x="4" y="4" width="16" height="7" rx="2"/><rect x="4" y="13" width="16" height="7" rx="2"/><path d="M8 7.5h.01M8 16.5h.01"/>',
  mag: '<path d="M6 4v7a6 6 0 0 0 12 0V4h-4v7a2 2 0 0 1-4 0V4zM6 8h4M14 8h4"/>', clock: '<circle cx="12" cy="12" r="8"/><path d="M12 8v4.5l3 1.8"/>', gear: '<path d="M4 7h9m5 0h2M4 17h3m5 0h8"/><circle cx="15.5" cy="7" r="2.3"/><circle cx="9.5" cy="17" r="2.3"/>',
  pause: '<path d="M9 6v12M15 6v12"/>', play: '<path d="M8 5.5v13l10.5-6.5z" fill="currentColor"/>', more: '<path d="M6 12h.01M12 12h.01M18 12h.01" stroke-width="3"/>', x: '<path d="m7 7 10 10M17 7 7 17"/>', stop: '<rect x="7" y="7" width="10" height="10" rx="1.5" fill="currentColor"/>',
  look: '<circle cx="11" cy="11" r="5.5"/><path d="m15.5 15.5 4 4"/>', found: '<path d="m5 12.5 4.5 4.5L19 7.5"/>', name: '<path d="m12 4 2.4 5 5.4.7-4 3.8 1 5.4-4.8-2.7-4.8 2.7 1-5.4-4-3.8L9.600 9z" fill="currentColor"/>', no: '<circle cx="12" cy="12" r="7.500"/><path d="M8.500 12h7"/>', next: '<path d="m9.500 6 6 6-6 6"/>',
  film: '<rect x="3.500" y="6" width="17" height="12" rx="2.500"/><path d="M10.500 9.500v5l4-2.500z" fill="currentColor"/>', note: '<path d="M9.500 17V6.500l8-1.500v10"/><circle cx="7.300" cy="17" r="2.200" fill="currentColor"/><circle cx="15.300" cy="15" r="2.200" fill="currentColor"/>', file: '<path d="M7 4h6.500L18 8.500V20H7zM13.500 4v4.500H18"/>',
};
I.rows = '<path d="M9 6h11M9 12h11M9 18h11M4.5 6h.01M4.5 12h.01M4.5 18h.01"/>'; I.tiles = '<rect x="4" y="4" width="6.5" height="6.5" rx="1.6"/><rect x="13.5" y="4" width="6.5" height="6.5" rx="1.6"/><rect x="4" y="13.5" width="6.5" height="6.5" rx="1.6"/><rect x="13.5" y="13.5" width="6.5" height="6.5" rx="1.6"/>';
const svg = (n) => `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${I[n]}</svg>`;
const ic = (n, label, act, id = "") => `<button class="ic" aria-label="${label}" data-act="${act}" data-id="${id}">${svg(n)}</button>`;
const size = (b) => b >= 1e9 ? (b / 1e9).toFixed(b >= 1e10 ? 1 : 2) + " GB" : b >= 1e6 ? Math.round(b / 1e6) + " MB" : Math.round(b / 1e3) + " KB";

const ONLY = document.documentElement.dataset.only === "torrents", APP = ONLY ? "Sharewright" : "Mediawright";
let S = ONLY ? { downloads: [], lookups: [] } : null, tab = ONLY ? "torrents" : "downloads", open = null, L = null, menu = null, T = null, H = null, lost = 0, paired = true, hash = "", lookHash = "", pic = {}, filter = "", nasFind = "", nasShow = "all", sound = false, to = "", steps = false, typing = {};
try { to = localStorage.getItem("to") || ""; } catch {}

async function api(path, body) {
  const r = await fetch("/api/" + path, body ? { method: "POST", headers: { "Content-Type": ONLY ? "application/x-www-form-urlencoded" : "application/json", "X-Mediawright": "1" }, body: ONLY ? "j=" + encodeURIComponent(JSON.stringify(body)) : JSON.stringify(body) } : {});
  const d = await r.json();
  if (r.status === 401) { if (d.why === "pair") { paired = false; draw(); } }
  return d;
}
let toastEnd;
function say(t) { const e = $("#toast"); e.textContent = t; e.classList.add("on"); clearTimeout(toastEnd); toastEnd = setTimeout(() => e.classList.remove("on"), 3200); }
async function act(what, more = {}, done = "") {
  try {
    const r = await api("do", { do: what, ...more });
    if (!r.ok) say(r.why || "That didn't work"); else if (done) say(done);
    tick(true);
    return r.ok;
  } catch { say("Your Mac didn't answer"); return false; }
}

// What is on screen changes only where it differs, so a field you're typing in stays as it is.
function patch(a, b) {
  if (a.nodeType !== b.nodeType || a.nodeName !== b.nodeName || (a.dataset?.key || "") !== (b.dataset?.key || "")) { a.replaceWith(b.cloneNode(true)); return; }
  if (a.nodeType === 3) { if (a.data !== b.data) a.data = b.data; return; }
  if (a.nodeType !== 1) return;
  for (const n of [...a.attributes]) if (!b.hasAttribute(n.name) && !(a.nodeName === "IMG" && (n.name === "src" || n.name === "data-bad")) && !(/^(DETAILS|DIALOG)$/.test(a.nodeName) && n.name === "open")) a.removeAttribute(n.name);
  for (const n of [...b.attributes]) if (a.getAttribute(n.name) !== n.value) a.setAttribute(n.name, n.value);
  if (a.nodeName === "INPUT") {
    if (a.type === "checkbox") a.checked = b.hasAttribute("checked"); else if (a !== document.activeElement && a.value !== b.value) a.value = b.value;
    return;
  }
  if (a.nodeName === "SELECT" && a === document.activeElement) return;
  const x = [...a.childNodes], y = [...b.childNodes];
  for (let i = 0; i < Math.max(x.length, y.length); i++) { if (!x[i]) a.append(y[i].cloneNode(true)); else if (!y[i]) x[i].remove(); else patch(x[i], y[i]); }
  if (a.nodeName === "SELECT") a.value = b.querySelector("[selected]")?.value ?? a.value;
}
function put(html) { const n = document.createElement("div"); n.id = "app"; n.innerHTML = html; patch($("#app"), n); const d = $("dialog"); if (d && !d.open) d.showModal(); if (V?.jump) { V.jump = false; slideTo(V.at, true); } keepStrips(); }

const picture = (u) => /^https?:/.test(u) && !pic[u] ? `<img class="pic" src="${esc(u)}" alt="" loading="lazy" referrerpolicy="no-referrer">` : `<div class="pic"></div>`;
const bar = (p, still) => p >= 0 ? `<div class="bar ${still ? "still" : ""}"><i style="transform:scaleX(${Math.min(1, p)})"></i></div>` : "";

function draw() {
  if (!paired) return put(pairing());
  if (!S) return put(`<div class="pairing"><img src="/icon.png" alt=""><p>${lost > 2 ? "Your Mac isn't answering. It has to be on, awake and on the same network." : "Connecting to your Mac…"}</p></div>`);
  if (ONLY) return put(`<header ${V ? "inert" : ""}><div class="row"><h1>Sharewright</h1></div></header><main style="padding-bottom:40px" ${V ? "inert" : ""}>${lostNote()}${torrents()}</main>${V ? viewer() : ""}${menuBox()}`);
  const n = S.downloads.filter((d) => d.phase === "working" || d.phase === "saving").length + S.lookups.length;
  const tabs = [["downloads", "Downloads", "down", n], ["nas", "NAS", "nas", 0], ["torrents", "Torrents", "mag", 0], ["history", "History", "clock", 0], ["settings", "Settings", "gear", 0]];
  put(`<header ${open || V ? "inert" : ""}><div class="row"><h1>${tabs.find((t) => t[0] === tab)[1] === "Downloads" ? "Mediawright" : tabs.find((t) => t[0] === tab)[1]}</h1><div class="nas"><span class="dot ${S.nasOK ? "on" : ""}"></span>${S.nasOK ? "NAS connected" : S.nasBusy ? "Connecting…" : "NAS not connected"}</div></div></header>
  <main data-key="${tab}" ${open || V ? "inert" : ""}>${lostNote()}${{ downloads, nas, torrents, history: past, settings }[tab]()}</main>
  <nav ${open || V ? "inert" : ""}>${tabs.map(([k, t, i, c]) => `<button data-act="tab" data-id="${k}" ${k === tab ? 'aria-current="page"' : ""}>${svg(i)}${t}${c ? `<b>${c}</b>` : ""}</button>`).join("")}</nav>
  ${open ? sheet() : ""}${V ? viewer() : ""}${menuBox()}`);
}
const lostNote = () => lost > 2 ? '<div class="lost">Your Mac stopped answering. It may be asleep, or this phone may be away from home without Tailscale. This picks up again by itself.</div>' : "";
const menuBox = () => menu ? `<dialog class="veil" data-act="shut" aria-label="Choices"><div>${menu()}</div></dialog>` : "";

const pairing = () => `<div class="pairing"><img src="/icon.png" alt=""><h1>${APP}</h1><p>On your Mac, ${ONLY ? "open the Tools menu in Sharewright, choose Control From Phone" : "open Mediawright, then Settings, then Phone"}, and click Show a Code.</p>
  <form data-act="pair"><input type="text" name="code" inputmode="numeric" autocomplete="one-time-code" maxlength="7" aria-label="Six-digit code" placeholder="······"><p style="height:16px"></p><button class="main wide">Pair This Phone</button></form></div>`;

// ---- Downloads

function downloads() {
  const D = S.downloads, done = D.some((d) => d.phase === "done");
  return `<form class="ask" data-act="add"><input type="text" name="text" autocapitalize="off" autocorrect="off" spellcheck="false" enterkeyhint="go" placeholder="Paste a link or type a title" aria-label="A link, or a title to look for"><button class="main">Find</button></form>
  ${S.resting.length ? `<p class="d" style="margin-top:9px">${S.resting.join(" and ")} won't take more searches for now, so another search site is used.</p>` : ""}
  ${S.lookups.length ? `<section style="margin-top:22px"><div class="head"><h2>Looking up</h2></div><div class="card list">${S.lookups.map((w) => `<button class="item" data-key="${w.id}" data-act="look" data-id="${w.id}">${picture(w.picture)}<div><div class="t">${esc(w.title)}</div><div class="d ${w.phase === "failed" ? "bad" : ""}">${w.busy ? '<span class="spin"></span>' : ""}${esc(w.phase === "ready" && !w.busy ? "Ready. Tap to choose and download" : w.line || "Looking…")}</div></div><span class="ic" style="margin:-4px -8px 0 0">${svg("next")}</span></button>`).join("")}</div></section>` : ""}
  <section style="margin-top:22px"><div class="head"><h2>Downloads</h2><div class="links">${S.canPause ? '<button class="link" data-act="web.pauseAll">Pause All</button>' : ""}${S.canResume ? '<button class="link" data-act="web.resumeAll">Resume All</button>' : ""}${done ? '<button class="link" data-act="web.clearFinished">Clear Done</button>' : ""}</div></div>
  <div class="card list">${D.length ? D.map(download).join("") : '<div class="none">Nothing here yet. Paste a link above and it downloads on your Mac.</div>'}</div></section>`;
}
function download(d) {
  const m = { waiting: "Waiting its turn", working: esc(d.message), saving: esc(d.message), paused: "Paused", done: `<span class="good">${esc(d.message || "Saved")}</span>`, failed: `<span class="bad">${esc(d.message)}</span>` }[d.phase];
  const b = d.live && d.phase === "working" ? ic("stop", "Stop and save", "job.stop", d.id) : !d.live && (d.phase === "working" || d.phase === "waiting") ? ic("pause", "Pause", "job.pause", d.id) : d.phase === "paused" || d.phase === "failed" ? ic("play", "Resume", "job.resume", d.id) : "";
  return `<div class="item" data-key="${d.id}">${picture(d.picture)}<div><div class="t">${esc(d.title)}</div><div class="d">${esc(d.detail)}</div></div><div class="acts">${b}${ic("more", "More", "jobMenu", d.id)}</div><div class="wide">${d.phase === "done" || d.phase === "failed" ? "" : bar(d.p, d.phase !== "working")}<div class="d">${m}</div></div></div>`;
}

// ---- One video that is looked up

function sheet() {
  const top = `<div class="top"><button class="link" data-act="back">Back</button><button class="link" data-act="look.close">Remove</button></div>`;
  if (!L) return `<div class="sheet" data-key="wait">${top}<div class="none"><span class="spin"></span>Loading…</div></div>`;
  let b = "";
  if (L.phase === "failed") b = `<div class="card box"><p class="bad">${esc(L.message)}</p><p class="d">${esc(L.address)}</p><button class="plain" data-act="look.again">Try Again</button></div>`;
  else if (L.phase !== "ready") b = `<div class="card box"><p><span class="spin"></span>${esc(L.wanted ? L.message || "Searching…" : L.message || "Looking for the video…")}</p><p class="d">${esc(L.wanted || L.address)}</p>${L.wanted ? '<button class="plain" data-act="look.enough">Stop Here</button>' : ""}</div>${stepsBox()}${liveBox()}`;
  else b = L.all.length > 1 ? many() : one();
  const f = S.folders, dest = f[to] ? to : "downloads";
  return `<div class="sheet" data-key="${L.id}">${top}<div class="body">${b}</div>${L.phase === "ready" ? `<div class="foot"><div>
    <select data-act="to" aria-label="Save to">${[["downloads", "Downloads on the Mac"], ["movies", "Movies on the NAS"], ["shows", "TV Shows on the NAS"]].filter(([k]) => f[k]).map(([k, t]) => `<option value="${k}" ${k === dest ? "selected" : ""}>${t}</option>`).join("")}</select>
    <button class="main" data-act="get" ${L.chosen.length ? "" : "disabled"}>Download${L.all.length > 1 ? " " + L.chosen.length : ""}</button>
    <label class="d" style="display:flex;align-items:center;gap:9px;min-height:30px"><input type="checkbox" data-act="sound" style="width:20px;height:20px" ${sound ? "checked" : ""}>Sound only</label></div></div>` : ""}</div>`;
}
const version = (v) => v.choices.length > 1 ? `<select data-act="version" data-id="${v.id}" aria-label="Version">${v.choices.map((c, i) => `<option value="${i ? c.h : 0}" ${(v.pick || 0) === (i ? c.h : 0) ? "selected" : ""}>${i ? "" : "Best: "}${esc(c.t)}</option>`).join("")}</select>` : "";
function one() {
  const v = L.all[0], B = L.better, P = L.page;
  return `<div class="hero">${/^https?:/.test(v.picture) && !pic[v.picture] ? `<img src="${esc(v.picture)}" alt="" referrerpolicy="no-referrer">` : ""}<h2>${esc(v.title)}</h2><p class="d">${esc(v.detail)}${v.by ? " · " + esc(v.by) : ""}</p>${version(v)}
    ${L.others.length || L.canMore ? '<button class="plain" data-act="others">Not This One?</button>' : ""}
    ${v.live ? '<p class="d">This is live. It records until you stop it or the stream ends.</p>' : ""}
    ${L.person ? '<p class="d warn">This site wants to check that you\'re a person. Open the page in Chrome on your Mac, answer it, and press the Mediawright button there.</p>' : ""}
    ${L.refused ? `<p class="d">This page also lists ${L.refused}p, but the site didn't hand it over.</p>` : ""}${L.unmet ? `<p class="d">The page's download button also lists “${esc(L.unmet)}”, but no address for it could be found.</p>` : ""}${L.note ? `<p class="d good">${esc(L.note)}</p>` : ""}${L.before ? `<p class="d good">${esc(L.before)}</p>` : ""}</div>
  ${B.kind === "looking" ? `<div class="card box"><p><span class="spin"></span>${esc(L.searched ? L.comparing || "Searching…" : "Looking for a better version…")}</p>${L.left ? `<p class="d">${esc(L.left)}</p>` : ""}<button class="plain" data-act="look.enough">Stop Here</button></div>` : ""}
  ${B.kind === "found" ? `<div class="card box"><h3>${B.longer ? (B.sure ? "This one was cut. Here is the whole video" : "This may be a clip. A longer one was found") : B.sure ? "Better version found. The pictures match" : "Probably the same video, in better quality"}</h3><p class="d">${B.video.height}p on ${esc(B.video.by)}${B.was ? `, instead of ${B.longer ? "a cut in " : ""}${B.was}p` : ""} · ${esc(B.video.detail)}</p><p class="d">${esc(B.video.title)}</p><div class="pair2"><button class="main" data-act="look.better">Use This One</button><button class="plain" data-act="page" data-id="${esc(B.video.page)}">Open Page</button></div></div>` : ""}
  ${B.kind === "nothing" ? `<p class="d">${esc(L.searched && L.comparing ? L.comparing : "No better version was found.")}</p>` : ""}
  ${stepsBox()}
  ${P && P.show ? `<div class="card box"><p>${esc(P.line)}</p><dl class="facts">${P.facts.map(([k, t]) => `<dt>${esc(k)}</dt><dd>${esc(t)}</dd>`).join("")}</dl>${P.answer ? `<p class="d">${esc(P.answer)}</p>` : ""}<div class="pair2"><button class="plain" data-act="page" data-id="${esc(P.url)}">Open Studio Page</button><button class="plain" data-act="look.studio" ${P.asking || !P.login ? "disabled" : ""}>${P.asking ? '<span class="spin"></span>Asking…' : "Get It With My Login"}</button></div></div>` : ""}
  ${liveBox()}
  <div><div class="pair2">${L.names.length ? '<button class="plain" data-act="which">Which One Is It?</button>' : ""}<button class="plain" data-act="look.search">Search the Web</button>${L.hasNames ? `<button class="plain" data-act="look.names">${L.studio ? "Search by Studio and Actors" : "Search by Actors"}</button>` : ""}</div>${L.next ? `<p class="d" style="margin-top:8px">${esc(L.next)}</p>` : ""}</div>
  <div><div class="head"><h2>Details</h2>${L.more.length ? '<button class="link" data-act="addField">Add Detail</button>' : ""}</div><div class="fields">${L.fields.map((f) => `<label data-key="${esc(f.k)}"><span>${esc(f.k)}</span><input type="text" data-act="field" data-id="${esc(f.k)}" value="${esc(typing[f.k] ?? f.v)}" placeholder="${esc(f.hint)}">${ic("x", "Remove " + esc(f.k), "unfield", esc(f.k))}</label>`).join("")}</div></div>`;
}
function stepsBox() {
  if (!L.steps.length) return "";
  const s = steps ? L.steps : L.busy ? L.steps.slice(-4) : L.steps.filter((x) => x.k === "name").slice(-1);
  return `<div class="card box"><div class="steps">${s.map((x) => `<p class="${x.k}"><span class="${{ found: "good", name: "warn" }[x.k] || ""}">${svg(I[x.k] && ["found", "name", "no"].includes(x.k) ? x.k : "look")}</span><span>${esc(x.t)}</span></p>`).join("")}</div>${L.steps.length > s.length || steps ? `<button class="link" style="justify-self:start" data-act="steps">${steps ? "Show Less" : `Show All ${L.steps.length} Steps`}</button>` : ""}</div>`;
}
const picks = () => L.live.length ? L.live : L.maybe || [];
const liveBox = () => picks().length ? `<div><div class="head"><h2>${L.live.length ? `${L.live.length} found so far` : `It could also be ${picks().length === 1 ? "this one" : `one of these ${picks().length}`}`}</h2></div><div class="card list">${picks().map((v) => `<div class="item slim" data-key="${v.id}"><div><div class="t">${esc(v.title)}</div><div class="d">${esc(v.detail)}${v.by ? " · " + esc(v.by) : ""}</div></div><div class="pair2" style="flex-wrap:nowrap">${L.live.length ? "" : `<button class="plain" data-act="page" data-id="${esc(v.page)}">Open</button>`}<button class="plain" data-act="take" data-id="${v.id}">Use</button></div></div>`).join("")}</div></div>` : "";

// "word -not 10-20", as on the Mac
function fits(title, typed) {
  const t = title.toLowerCase();
  return typed.toLowerCase().split(/\s+/).filter(Boolean).every((w) => {
    if (w.length > 1 && w[0] === "-") return !t.includes(w.slice(1));
    const m = w.match(/^(\d+)-(\d+)$/);
    if (m && +m[1] <= +m[2]) return (t.replace(/\[[^\]]*\]|\([^)]*\)|\b\d+(p|i|k|bit|fps)\b/g, " ").match(/\d+/g) || []).some((n) => +n >= +m[1] && +n <= +m[2]);
    return t.includes(w);
  });
}
function many() {
  const c = new Set(L.chosen), l = L.all.filter((v) => fits(v.title + " " + v.by, filter)), all = l.length && l.every((v) => c.has(v.id));
  return `<div><h2 style="font-size:20px">${l.length === L.all.length ? `${L.all.length} videos found` : `${l.length} of ${L.all.length} shown`}, ${c.size} selected</h2><p class="d">${esc(L.address)}</p></div>
  <input type="search" data-act="filter" value="${esc(filter)}" placeholder="Filter by words, or numbers like 10-20" aria-label="Filter">
  <div><div class="head"><span></span><button class="link" data-act="all" data-id="${all ? "" : "1"}">${all ? "Select None" : l.length === L.all.length ? "Select All" : "Select These"}</button></div>
  <div class="card list">${l.map((v) => `<label class="tick" data-key="${v.id}"><input type="checkbox" data-act="tick" data-id="${v.id}" ${c.has(v.id) ? "checked" : ""}><span><span class="t">${esc(v.title)}</span><span class="d">${esc(v.detail)}</span></span></label>`).join("") || '<div class="none">Nothing fits the filter</div>'}</div></div>`;
}

// ---- The NAS list

const state = (i) => i.held ? "held" : i.work === "running" || i.upload === "copying" || i.upload === "verifying" || i.status === "checking" ? "running" : i.upload === "failed" || i.status === "damaged" || i.status === "error" ? "trouble" : i.work === "finished" || i.upload === "done" ? "done" : "waiting";
function nas() {
  const A = S.items, n = (k) => A.filter((i) => state(i) === k).length, l = A.filter((i) => (nasShow === "all" || state(i) === nasShow) && fits(i.name, nasFind));
  const off = S.nasOK ? "" : `<div class="card box" style="margin-bottom:14px"><h3 style="font-size:16px">The NAS isn't connected</h3><p>${{ off: "Your Mac can't reach it. Check that the NAS is on and that your Mac is on your home network.", dropped: "The NAS is on, but your Mac lost its connection to it.", stuck: "Your Mac is connected to it, but it stopped answering.", permission: "The NAS is on and connected. Your Mac is asking whether this new version of Mediawright may open it. Only you can answer that, on the Mac: unlock it and click Allow.", denied: "The NAS is on, but your Mac was told not to let Mediawright open it. On the Mac, open System Settings, Privacy & Security, Files & Folders, Mediawright, and turn on Network Volumes.", login: "The NAS is on, but the password saved on your Mac didn't work. On the Mac, choose Connect to NAS in Mediawright and sign in once." }[S.nasWhy] || "Checking why…"}</p>${S.nasWhy === "permission" || S.nasWhy === "denied" ? "" : `<button class="main wide" data-act="nas.connect" ${S.nasBusy ? "disabled" : ""}>${S.nasBusy ? '<span class="spin"></span>Connecting…' : "Connect NAS"}</button>`}</div>`;
  return off + `<div class="card box"><p>${esc(S.busy || (S.paused ? "Paused" : S.lanes || (A.length ? "Nothing is running" : "The list is empty")))}</p><div class="pair2"><button class="plain" data-act="${S.paused ? "nas.resume" : "nas.pause"}">${S.paused ? "Resume All" : "Pause All"}</button>${A.some((i) => i.status === "waiting") && !S.busy ? '<button class="plain" data-act="nas.check">Check</button>' : ""}${S.canCopy ? '<button class="plain" data-act="nas.copy">Copy to NAS</button>' : ""}</div></div>
  ${A.length ? `<section><div class="ask" style="margin-bottom:10px"><input type="search" data-act="nasFind" value="${esc(nasFind)}" placeholder="Filter" aria-label="Filter"><select data-act="nasShow" style="width:auto;flex:none" aria-label="Show">${[["all", "All", A.length], ["running", "Running", n("running")], ["waiting", "Waiting", n("waiting")], ["held", "Paused", n("held")], ["trouble", "Trouble", n("trouble")], ["done", "Done", n("done")]].map(([k, t, c]) => `<option value="${k}" ${k === nasShow ? "selected" : ""}>${t} (${c})</option>`).join("")}</select></div>
  <div class="card list">${l.slice(0, 200).map(item).join("") || '<div class="none">Nothing fits</div>'}</div></section>` : `<div class="none">Add movies on your Mac and they show up here.</div>`}`;
}
function item(i) {
  const s = state(i), w = s === "held" ? "Paused" : i.status === "checking" ? i.phase || "Checking" : i.status === "damaged" || i.status === "error" ? i.problems.join(". ") || i.phase : i.upload === "failed" ? i.uploadMessage : [i.stage, i.message].filter(Boolean).join(" · ") || i.uploadMessage || i.plan || "Waiting";
  return `<div class="item slim" data-key="${i.id}"><div><div class="t">${esc(i.name)}</div><div class="d">${esc(i.size)}</div>${bar(i.status === "checking" ? i.check : i.p)}<div class="d ${{ trouble: "bad", done: "good" }[s] || ""}">${esc(w)}</div></div><div class="acts">${s === "held" ? ic("play", "Resume", "item.resume", i.id) : s === "running" && i.work === "running" || s === "waiting" && i.work === "queued" ? ic("pause", "Pause", "item.pause", i.id) : ""}${ic("more", "More", "itemMenu", i.id)}</div></div>`;
}

// ---- Torrents

// How the lists look on this phone, and in which order the torrents are
let LK = { tor: { tiles: false, list: 0, grid: 25, sort: "new" }, res: { tiles: false, list: 0, grid: 25 } };
try { const had = JSON.parse(localStorage.getItem("looks") || "{}"); for (const k in LK) Object.assign(LK[k], had[k]); } catch {}
const keepLooks = () => { try { localStorage.setItem("looks", JSON.stringify(LK)); } catch {} };
const wide = (l) => l.tiles ? 104 + l.grid * 2.6 : 76 + l.list * .74;            // of a picture, or of a tile at least
const sizer = (which) => `<input type="range" min="0" max="100" value="${LK[which].tiles ? LK[which].grid : LK[which].list}" data-act="wide" data-id="${which}" aria-label="Size of the pictures">`;
const views = (which) => { const on = LK[which].tiles; return `<div class="seg" role="group" aria-label="View"><button data-act="tiles" data-id="${which}:" aria-label="List" aria-pressed="${!on}">${svg("rows")}</button><button data-act="tiles" data-id="${which}:1" aria-label="Grid" aria-pressed="${on}">${svg("tiles")}</button></div>`; };
const listOf = (which) => { const l = LK[which]; return `class="card list ${l.tiles ? "tiles" : l.list > 25 ? "large" : ""}" style="--w:${wide(l)}px"`; };
const ORDER = { new: ["Newest first", null], done: ["Progress, highest first", (a, b) => b.progress - a.progress], todo: ["Progress, lowest first", (a, b) => a.progress - b.progress], fast: ["Fastest first", (a, b) => b.dlspeed - a.dlspeed || b.upspeed - a.upspeed],
  soon: ["Finished soonest", (a, b) => left(a) - left(b)], big: ["Largest first", (a, b) => b.size - a.size], name: ["Name", (a, b) => a.name.localeCompare(b.name, undefined, { numeric: true, sensitivity: "base" })] };
const left = (t) => t.progress >= 1 ? 1e12 : t.eta > 0 && t.eta < 8640000 ? t.eta : 1e11;
const inOrder = (l) => { const by = ORDER[LK.tor.sort]?.[1]; return by ? l.map((t, i) => [t, i]).sort((a, b) => by(a[0], b[0]) || a[1] - b[1]).map((x) => x[0]) : l; };

const TS = { downloading: "Downloading", forcedDL: "Downloading", metaDL: "Getting details", stalledDL: "Waiting for sources", uploading: "Sharing", forcedUP: "Sharing", stalledUP: "Finished", pausedDL: "Paused", stoppedDL: "Paused", pausedUP: "Finished", stoppedUP: "Finished", queuedDL: "Waiting its turn", queuedUP: "Finished", checkingDL: "Checking", checkingUP: "Checking", checkingResumeData: "Checking", moving: "Moving", error: "Error", missingFiles: "Files are missing" };
const eta = (s) => s <= 0 || s >= 8640000 ? "" : s >= 3600 ? `${Math.floor(s / 3600)} h ${Math.floor(s % 3600 / 60)} min left` : s >= 90 ? `${Math.round(s / 60)} min left` : `${s} s left`;
function torrents() { return (T?.on && T.search ? `<div class="seg" role="group" aria-label="Torrents or search"><button data-act="part" data-id="" aria-pressed="${!finding}">Torrents</button><button data-act="part" data-id="1" aria-pressed="${finding}">Search</button></div>` : "") + (finding && T?.on && T.search ? search() : torrentList()); }
function torrentList() {
  if (!T) return '<div class="none"><span class="spin"></span>Asking Sharewright…</div>';
  if (!T.on) return `<div class="card box"><h2 style="font-size:17px">Sharewright isn't answering</h2><p>Open it on your Mac and your torrents show up here by themselves.</p><details><summary>I use the official qBittorrent</summary><div style="display:grid;gap:9px;margin-top:10px"><p>In its Settings, under Web UI, turn on <b>Web User Interface</b>, set the IP address to <b>127.0.0.1</b> and turn on <b>Bypass authentication for clients on localhost</b>.</p><form class="ask" data-act="port"><input type="text" inputmode="numeric" name="text" value="${T.port}" aria-label="Port"><button class="plain">Use This Port</button></form></div></details></div>`;
  return `<form class="ask" data-act="torrent"><input type="text" name="text" autocapitalize="off" autocorrect="off" spellcheck="false" placeholder="Paste a magnet link" aria-label="A magnet link or the address of a torrent file"><button class="main">Add</button></form>
  <section style="margin-top:22px"><div class="head"><h2>${T.list.length} torrent${T.list.length === 1 ? "" : "s"}</h2><span class="d">↓ ${size(T.down)}/s · ↑ ${size(T.up)}/s</span></div><div class="links" style="margin-bottom:10px"><button class="link" data-act="tor.pause" data-id="all">Pause All</button><button class="link" data-act="tor.resume" data-id="all">Resume All</button>${sizer("tor")}</div>
  <div class="looks"><select data-act="torSort" aria-label="Order">${opts(Object.entries(ORDER).map(([k, v]) => [k, v[0]]), LK.tor.sort)}</select>${views("tor")}</div>
  <div ${listOf("tor")}>${inOrder(T.list).map((t) => { const off = /^(paused|stopped)/.test(t.state), end = t.progress >= 1; return `<div class="item ${t.pics ? "" : "slim"}" data-key="${t.hash}">${t.pics ? shot("t", t.hash, t) : ""}<div><div class="t">${esc(t.name)}</div>${end ? "" : bar(t.progress, off)}<div class="d ${/error|missing/i.test(t.state) ? "bad" : end ? "good" : ""}">${[TS[t.state] || t.state, end ? size(t.size) : `${(t.progress * 100).toFixed(1)}% of ${size(t.size)}`, t.dlspeed > 1000 ? size(t.dlspeed) + "/s" : "", off || end ? "" : eta(t.eta), off || end ? "" : `${t.num_seeds} sources`].filter(Boolean).join(" · ")}</div>${t.doing ? `<div class="d" role="status">${t.busy ? '<span class="spin"></span>' : ""}${esc(t.doing)}</div>` : ""}${t.nas ? `<div class="d ${/needs you/.test(t.nas) ? "bad" : ""}">${esc(t.nas)}</div>` : (ONLY ? t.send : end && T.nas) && !/missing/i.test(t.state) ? `<button class="plain" style="margin-top:9px" data-act="toNAS" data-id="${t.hash}">Send to NAS</button>` : ""}</div><div class="acts">${ic(off ? "play" : "pause", off ? "Resume" : "Pause", off ? "tor.resume" : "tor.pause", t.hash)}${ic("more", "More", "torMenu", t.hash)}</div></div>`; }).join("") || '<div class="none">No torrents</div>'}</div></section>`;
}

// ---- Pictures of a torrent, and a sample of it before (or while) it's downloaded

let V = null, tries = {};
const clock = (s) => { s = Math.max(0, Math.floor(s || 0)); const m = Math.floor(s / 60), two = (n) => String(n).padStart(2, "0"); return (m >= 60 ? Math.floor(m / 60) + ":" + two(m % 60) : m) + ":" + two(s % 60); };
const mark = (t) => svg(t.music ? "note" : t.play ? "film" : "file"), turning = '<span class="spin"></span>';
const AT = {};      // which picture of each one is shown in the list
const shot = (from, id, t) => {
  const key = from + id, P = t.pics, at = Math.max(0, P.indexOf(AT[key])), size = wide(LK[from === "t" ? "tor" : "res"]) * devicePixelRatio > 640 ? "b" : "s";
  const img = (p) => `<img src="/api/pic/${p}/${size}" alt="" loading="lazy">`;
  if (P.length < 2) return `<button class="shot ${t.music ? "square" : ""}" data-key="one" data-act="view" data-id="${key}" aria-label="${P.length ? "Picture" : "No pictures yet"}: ${esc(t.name)}">${P.length ? img(P[0]) : t.looking || t.making ? turning : mark(t)}</button>`;
  return `<div class="shot many ${t.music ? "square" : ""}" data-key="many"><div class="strip" data-id="${key}" role="group" aria-roledescription="carousel" aria-label="${P.length} pictures: ${esc(t.name)}">${P.map((p, i) => `<button data-key="${p}" data-act="view" data-id="${key}" aria-label="Picture ${i + 1} of ${P.length}">${img(p)}</button>`).join("")}</div><b aria-hidden="true">${at + 1}/${P.length}</b></div>`;
};
// The list is drawn again all the time, and pictures arrive before the one you're at: it stays in view
let held = 0;
function keepStrips() {
  if (Date.now() - held < 700) return;
  for (const s of document.querySelectorAll(".strip")) {
    const i = AT[s.dataset.id] ? [...s.children].findIndex((b) => b.dataset.key === AT[s.dataset.id]) : -1;
    if (i >= 0 && s.clientWidth && Math.abs(s.scrollLeft - i * s.clientWidth) > s.clientWidth / 2) s.scrollLeft = i * s.clientWidth;
  }
}
const rowOf = (row) => R?.rows.find((x) => x.row === +row) || (V?.from === "s" && V.id === +row ? V.last : null);
const shown = () => (V.from === "s" ? R?.rows.find((x) => x.row === V.id && x.name === V.name) : T?.list?.find((x) => x.hash === V.id)) || V.last;
const good = (t) => t.quality.filter((q) => q !== "SDR");
const about = (t) => V.from === "s" ? [[t.size, t.seeds < 0 ? "" : `${t.seeds} seeder${t.seeds === 1 ? "" : "s"}`, t.site, t.user].filter(Boolean).join(" · "), good(t).join(" · ")] : [`${size(t.size)} · ${TS[t.state] || t.state}${t.progress < 1 ? `, ${(t.progress * 100).toFixed(1)}%` : ""}`, ""];
function viewer() {
  const t = V.last = shown(), P = t.pics || [], X = V.sample, mine = V.from === "s", [line, more] = about(t), live = X && !X.why, film = live && X.video && X.src, wait = live && X.state === "loading";
  // the same picture stays in view when others arrive before it
  if (V.pic && P[V.at] !== V.pic && P.includes(V.pic)) { V.at = P.indexOf(V.pic); V.jump = true; }
  V.at = Math.max(0, Math.min(V.at, P.length - 1)); V.pic = P[V.at];
  const note = X ? X.why || (wait ? X.text : X.over ? `That was the sample.${X.length > 12 ? " Move the slider for another part of it." : ""}` : "") : t.looking ? "Reading its page…" : t.making || t.doing || t.hint || (P.length ? "" : mine ? "There are no pictures of it." : t.play ? "No pictures yet. They're taken from the video as soon as enough of it is there." : "There are no pictures of it.");
  return `<section class="sheet view" aria-roledescription="carousel" aria-label="Pictures of ${esc(t.name)}"><div class="top"><button class="link" data-act="viewEnd">Close</button><span class="d" aria-live="polite">${P.length > 1 && !film ? `${V.at + 1} of ${P.length}` : ""}</span></div>
  <div class="stage ${t.music ? "square" : ""}">${P.length ? `<div class="swipe" data-key="swipe" tabindex="0" role="group" aria-label="Pictures" ${film ? "inert" : ""}>${P.map((p, i) => `<div data-key="${p}" role="group" aria-roledescription="slide" aria-label="${i + 1} of ${P.length}" style="background-image:url(/api/pic/${p}/s)"><img src="/api/pic/${p}/b" alt="" loading="lazy"></div>`).join("")}</div>` : `<div class="empty" data-key="empty">${mark(t)}</div>`}<video data-key="clip" playsinline controls ${film ? `src="${X.src}"` : "hidden"}></video><div class="wait" ${wait ? "" : "hidden"}>${turning}</div></div>
  <div class="body"><audio data-key="sound" controls ${live && !X.video && X.src ? `src="${X.src}"` : "hidden"}></audio>
  ${note ? `<p class="d ${X?.why ? "bad" : ""}" role="status">${!X && (t.looking || t.making || t.busy) ? turning : ""}${esc(note)}</p>` : ""}
  ${X && X.length > 12 ? `<label class="spot"><input type="range" data-act="spot" min="0" max="${Math.floor(X.length - 6)}" step="1" value="${Math.floor(X.drag ?? X.at)}" aria-label="Part to play"><span class="d">From ${clock(X.drag ?? X.at)} of ${clock(X.length)}</span></label>` : ""}
  ${X?.files?.length > 1 ? `<select data-act="clipFile" aria-label="Which file">${opts(X.files, X.file)}</select>` : ""}
  ${!live && P.length > 1 ? `<div class="thumbs" data-key="thumbs">${P.map((p, i) => `<button data-key="${p}" data-act="viewAt" data-id="${i}" ${i === V.at ? 'aria-current="true"' : ""} aria-label="Picture ${i + 1}"><img src="/api/pic/${p}/s" alt="" loading="lazy"></button>`).join("")}</div>` : ""}
  <div><h2 style="font-size:18px;line-height:1.3">${esc(t.name)}</h2><p class="d" style="margin-top:4px">${esc(line)}</p>${more ? `<p class="d">${esc(more)}</p>` : ""}${t.warning ? `<p class="d warn">${esc(t.warning.replace(/\n/g, ". "))}</p>` : ""}${mine && t.added && !/^add(ed|ing)$/.test(t.added) ? `<p class="d bad">${esc(t.added)}</p>` : ""}</div>
  <div class="pair2">${mine ? (t.added === "added" ? '<span class="d good" style="padding:12px 0">Added to your downloads</span>' : `<button class="main" data-act="fetch" data-id="${V.id}" ${t.added === "adding" ? "disabled" : ""}>Download</button>`) : ""}${t.play ? live ? '<button class="plain" data-act="sampleEnd">Stop the Sample</button>' : `<button class="plain" data-act="sample">${X ? "Try the Sample Again" : "Play a Sample"}</button>` : ""}
  ${mine && !live && t.page && (t.asks || !P.length) ? `<button class="plain" data-act="rowLook" data-id="${V.id}" ${t.looking ? "disabled" : ""}>Look Up Details</button>` : ""}${mine && !live && t.play && !t.music && P.length < 3 ? `<button class="plain" data-act="rowStills" data-id="${V.id}" ${t.making ? "disabled" : ""}>Get Stills From the File</button>` : ""}${t.page ? `<button class="plain" data-act="page" data-id="${esc(t.page)}">Open Page</button>` : ""}${!mine && !live && t.stills ? `<button class="plain" data-act="tor.stills" data-id="${V.id}" ${t.busy ? "disabled" : ""}>Get ${P.length ? "Other " : ""}Stills</button>` : ""}${!mine && !live && t.lookup ? `<button class="plain" data-act="tor.lookup" data-id="${V.id}" ${t.busy ? "disabled" : ""}>Look Up Screenshots</button>` : ""}</div></div></section>`;
}
// far away it's there at once, next to it it slides over
function slideTo(i, now) {
  const e = $(".swipe"), slide = !now && Math.abs(i - V.at) < 3 && !matchMedia("(prefers-reduced-motion: reduce)").matches;
  if (!e || !e.children[i]) return;
  V.at = i; V.pic = (V.last.pics || [])[i]; V.going = i;
  e.scrollTo({ left: i * e.clientWidth, behavior: slide ? "smooth" : "instant" });
  clearTimeout(V.settle); V.settle = setTimeout(() => { if (V) V.going = null; }, slide ? 700 : 60);
  follow(now);
}
function follow(now) { const b = $(".thumbs"), on = b?.children[V.at]; if (on) b.scrollTo({ left: on.offsetLeft - (b.clientWidth - on.offsetWidth) / 2, behavior: now ? "instant" : "smooth" }); }
// the phone only lets a player start by itself after a tap on the page has started it once
const players = () => ["video", "audio"].map($).filter(Boolean), wake = () => players().forEach((e) => e.play().catch(() => {}));
function begin() { const X = V?.sample; X.src = `/api/clip/${X.key}/${X.turn}/index.m3u8`; draw(); $(X.video ? "video" : "audio")?.play().catch(() => {}); }
function told(X, r, mine) {
  if (V?.sample !== X || !mine && r.turn < X.turn) return;
  if (r.gone) return Object.assign(X, { why: r.why, state: "failed" });
  if (!r.ok) return Object.assign(X, { why: r.why || "Your Mac didn't answer" });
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

// ---- Searching for a torrent, on Sharewright's own search. A search made here is a tab there, with the same filters.

let finding = false, Q = null, F = null, R = null, D = null, more = 50, showF = false, rules = [], anyRule = false, beat = 0, ruleN = 0, fresh = 0, picsN = 0;
const ask = async (what, body = {}) => { try { const r = await api("search", { do: what, ...body }); if (!r.ok && !r.gone) say(r.why || "That didn't work"); return r; } catch { say("Your Mac didn't answer"); return {}; } };
// a rule is "field|condition|size unit|value", as Sharewright keeps it
const ruleOf = (t) => { const p = t.split("|"); return { n: ++ruleN, f: +p[0], o: +p[1], u: +p[2], v: p.slice(3).join("|") }; };
const texts = (l) => l.filter((x) => String(x.v).trim() !== "").map((x) => [x.f, x.o, x.u, x.v].join("|"));
const kind = (x) => Q.words.fields.find((f) => f[0] === x.f)?.[2] || "text", inDays = (x) => Q.words.days.includes(x.o);
const opts = (l, on) => l.map(([k, t]) => `<option value="${esc(k)}" ${String(k) === String(on) ? "selected" : ""}>${esc(t)}</option>`).join("");
function ruleBox(x) {
  const k = kind(x), day = k === "date" && inDays(x);
  return `<div class="rule" data-key="r${x.n}"><select data-act="ruleF" data-id="${x.n}" aria-label="What to filter by">${opts(Q.words.fields, x.f)}</select><select data-act="ruleO" data-id="${x.n}" aria-label="Condition">${opts(Q.words[k], x.o)}</select>${ic("x", "Remove this filter", "unrule", x.n)}
    <div class="val"><input type="${k === "date" && !day ? "date" : "text"}" data-key="${k + day}" data-act="ruleV" data-id="${x.n}" value="${esc(x.v)}" ${k === "number" || day ? 'inputmode="decimal"' : 'autocapitalize="off" autocorrect="off" spellcheck="false"'} placeholder="${k === "text" ? "e.g. REMUX" : day ? "30" : "0"}" aria-label="Value">${x.f === 1 ? `<select data-act="ruleU" data-id="${x.n}" aria-label="Size unit">${opts(Q.words.units.map((u, i) => [i, u]), x.u)}</select>` : day ? '<span class="d">days</span>' : ""}</div></div>`;
}
const rulesBox = () => `${rules.map(ruleBox).join("")}${rules.length > 1 ? `<select data-act="ruleAll" aria-label="How filters combine">${opts([["1", "Every filter must match"], ["", "Any one filter is enough"]], anyRule ? "" : "1")}</select>` : ""}
  <div class="pair2"><button class="plain" data-act="rule">Add Filter</button><button class="plain" data-act="presets">Presets</button>${rules.length ? '<button class="plain" data-act="unrules">Clear</button>' : ""}</div>`;
const sendBox = () => rules.some((x) => x.f === 0 && (x.o === 0 || x.o === 2)) ? `<label class="tick" style="padding:4px 0"><input type="checkbox" data-act="send" ${D.send ? "checked" : ""}><span>Also search the sites for the words above</span></label>` : "";

function search() {
  if (!Q || F && !R) return '<div class="none"><span class="spin"></span>Loading…</div>';
  if (F) return results();
  const on = D.sites || Q.sites.filter((s) => s[2]).map((s) => s[0]);
  return `<div data-key="find"><form class="ask" data-act="find"><input type="search" name="text" value="${esc(D.text)}" data-act="findText" autocapitalize="off" autocorrect="off" spellcheck="false" enterkeyhint="search" placeholder="Movie, show or anything else" aria-label="What to search for"><button class="main">Search</button></form>
  <div class="two"><select data-act="category" aria-label="Category">${opts(Q.categories, D.category)}</select><button class="plain" data-act="sites">${on.length} site${on.length === 1 ? "" : "s"}</button></div>
  <section><div class="head"><h2>Filters</h2></div><div class="card box">${rulesBox()}${sendBox()}</div></section>
  <section><div class="head"><h2>Your searches</h2></div><div class="card list">${Q.tabs.map((t) => `<div class="item slim" data-key="${t.id}"><button data-act="openFind" data-id="${t.id}" style="text-align:left;min-height:44px"><div class="t">${esc(t.pattern)}</div><div class="d">${t.busy ? '<span class="spin"></span>Searching, ' : ""}${t.shown} result${t.shown === 1 ? "" : "s"}</div></button><div class="acts">${ic("x", "Close this search", "closeFind", t.id)}</div></div>`).join("") || '<div class="none">Nothing yet</div>'}</div></section></div>`;
}
const ago = (t) => { const d = (Date.now() - new Date(t)) / 864e5; return !(d >= 0) ? "" : d < 1 ? "today" : d < 60 ? `${Math.floor(d)} day${d < 2 ? "" : "s"} old` : d < 730 ? `${Math.floor(d / 30.4)} months old` : `${Math.floor(d / 365.25)} years old`; };
const limited = () => R.columns.reduce((n, c) => n + c.values.some((v) => v[2]), 0) + rules.length;
function results() {
  const S1 = R.sort[0], S2 = R.sort[1], ways = R.sortColumns.flatMap(([k, t, text]) => text ? [[k + ":0", t + " A–Z"], [k + ":1", t + " Z–A"]] : [[k + ":1", t + " ↓"], [k + ":0", t + " ↑"]]), at = (k) => k ? k[0] + ":" + +k[1] : "";
  return `<div data-key="res"><div class="head" style="margin:0"><button class="link" data-act="findBack">Back</button><div class="links">${R.busy ? '<button class="link" data-act="findStop">Stop</button>' : '<button class="link" data-act="findAgain">Search Again</button>'}</div></div>
  <h2 style="font-size:20px;line-height:1.25">${esc(R.pattern)}</h2><p class="d" style="margin:3px 0 12px">${R.busy ? '<span class="spin"></span>Searching. ' : ""}${R.shown === R.total ? `${R.total} result${R.total === 1 ? "" : "s"}` : `${R.shown} of ${R.total} fit your filters`}</p>
  ${R.trouble ? `<div class="card box" style="margin-bottom:12px"><p class="d">${esc(R.trouble)}</p>${R.busy ? "" : '<button class="plain" data-act="findRetry">Retry These Sites</button>'}</div>` : ""}
  <div class="two" style="margin-top:0"><button class="plain" data-act="showF" aria-expanded="${showF}">${showF ? "Hide Filters" : "Filters"}${limited() ? ` (${limited()})` : ""}</button><select data-act="sort1" aria-label="Sort by">${S1 ? "" : '<option value="" selected>Sort by</option>'}${opts(ways, at(S1))}</select></div>
  ${showF ? `<div class="card box" style="margin-top:10px">${rulesBox()}${sendBox()}${R.columns.filter((c) => c.values.length > 1 || c.values.some((v) => v[2])).map((c) => `<details data-key="c${c.id}"><summary>${esc(c.name)}${c.values.some((v) => v[2]) ? `: ${esc(c.values.filter((v) => v[2]).map((v) => v[0] || "blank").join(", "))}` : ""}</summary>${c.values.map(([v, n, on]) => `<label class="tick" data-key="${esc(v)}" style="padding:9px 0"><input type="checkbox" data-act="value" data-id="${c.id}" data-v="${esc(v)}" ${on ? "checked" : ""}><span>${esc(v || "Blank")} <span class="d">${n}</span></span></label>`).join("")}</details>`).join("")}
    <select data-act="sort2" aria-label="Then sort by">${opts([["", "Then sort by"], ...ways.filter((w) => w[0].split(":")[0] !== at(S1).split(":")[0])], at(S2))}</select>
    <label class="tick" style="padding:4px 0"><input type="checkbox" data-act="names" ${R.names ? "checked" : ""}><span>Only names with every word I typed</span></label></div>` : ""}
  <div class="looks" style="margin-top:10px">${sizer("res")}${views("res")}</div>
  <div ${listOf("res")}>${R.rows.map((t) => `<div class="item ${t.pics ? "" : "slim"}" data-key="${t.row}">${t.pics ? shot("s", t.row, t) : ""}<div><div class="t">${esc(t.name)}</div>${good(t).length ? `<div class="d" style="color:var(--ink)">${esc(good(t).join(" · "))}</div>` : ""}<div class="d">${esc([t.size, `${t.seeds < 0 ? "?" : t.seeds} seeder${t.seeds === 1 ? "" : "s"}`, t.site, t.user, ago(t.date)].filter(Boolean).join(" · "))}</div>${t.have ? `<div class="d good">${esc(t.have)}</div>` : ""}${t.warning ? `<div class="d warn">${esc(t.warning.replace(/\n/g, ". "))}</div>` : ""}${t.added && !/^add(ed|ing)$/.test(t.added) ? `<div class="d bad">${esc(t.added)}</div>` : ""}</div>
    <div class="acts" style="margin:0;flex-direction:column;align-items:center">${t.added === "added" ? '<span class="d good" style="padding:11px 0">Added</span>' : t.added === "adding" ? '<span style="padding:11px 0"><span class="spin"></span></span>' : ic("down", "Download " + esc(t.name), "fetch", t.row)}${t.pics ? ic("more", "More", "rowMenu", t.row) : t.page ? `<button class="link" style="font-size:14px;margin:0" data-act="page" data-id="${esc(t.page)}">Page</button>` : ""}</div></div>`).join("") || `<div class="none">${R.busy ? "Results show up here as the sites answer" : R.total ? "Nothing fits your filters" : "Nothing was found"}</div>`}</div>
  ${R.shown > R.rows.length ? '<p style="height:12px"></p><button class="plain" style="width:100%" data-act="moreFind">Show More</button>' : ""}</div>`;
}
async function sendRules() { if (F) { await ask("filter", { id: F, rows: texts(rules), all: !anyRule }); tick(true); } }
async function sortBy(a, b) { await ask("sort", { id: F, keys: [a, b].filter(Boolean).map((k) => { const [c, d] = k.split(":"); return [+c, d === "1"]; }) }); tick(true); }
async function readSearch(now) {
  if (!Q || !F && (now || ++beat % 4 === 0)) {
    const q = await api("search", { do: "home" });
    if (q.ok) { Q = q; if (!D) { D = { text: "", category: "all", sites: null, send: q.send }; rules = q.rows.map(ruleOf); anyRule = !q.all; } }
  }
  if (F && (now || !R || R.busy || Date.now() - fresh < 9000 || R.rows.some((x) => x.added === "adding" || x.looking || x.making) || ++beat % 4 === 0)) {
    const id = F, t = await api("search", { do: "tab", id, limit: more });
    if (id !== F) return;
    if (t.ok) { if (!R) { D.home ||= [rules, anyRule]; rules = t.filters.map(ruleOf); anyRule = !t.all; } R = t; const n = t.rows.reduce((n, x) => n + (x.pics?.length || 0), t.busy ? -1 : 0); if (n !== picsN) { picsN = n; fresh = Date.now(); } } else if (t.gone) does.findBack();
  }
}

// ---- History and settings

function past() {
  if (!H) return '<div class="none"><span class="spin"></span>Loading…</div>';
  let day = "";
  return `<div class="head"><span></span><button class="link" data-act="clearMenu">Clear History</button></div>${H.length ? `<div class="card list">${H.map((e) => { const d = new Date(e.date * 1000), n = d.toLocaleDateString([], { weekday: "long", month: "long", day: "numeric" }), h = n !== day ? `<div class="d" data-key="${n}" style="padding:12px 12px 8px;font-weight:600">${(day = n)}</div>` : ""; return h + `<div class="item slim" data-key="${e.id}"><div><div class="t">${esc(e.title)}</div><div class="d ${e.ok ? "" : "bad"}">${esc([d.toLocaleTimeString([], { hour: "numeric", minute: "2-digit" }), e.detail].filter(Boolean).join(" · "))}</div></div><div class="acts">${ic("more", "More", "pastMenu", e.id)}</div></div>`; }).join("")}</div>` : '<div class="card none">Nothing yet</div>'}`;
}
function settings() {
  return `<div class="card list"><label class="sw">Look for a better version on other sites<input type="checkbox" data-act="better" ${S.settings.findBetter ? "checked" : ""}></label><label class="sw">Use my Chrome login when it helps<input type="checkbox" data-act="login" ${S.settings.login ? "checked" : ""}></label></div>
  <section><div class="head"><h2>Way to the NAS</h2></div><div class="card box"><p class="d">${S.switching ? '<span class="spin"></span>Switching…' : S.route ? `Your Mac uses ${S.route === "wifi" ? "Wi-Fi" : "the cable"} now.` : "Not known right now."}</p><div class="pair2"><button class="plain" data-act="route" data-id="wifi" ${S.route === "wifi" || S.switching ? "disabled" : ""}>Use Wi-Fi</button><button class="plain" data-act="route" data-id="wired" ${S.route === "wired" || S.switching ? "disabled" : ""}>Use Cable</button></div></div></section>
  <section><p class="d">Connected to ${esc(S.name)}. To use this away from home, turn on Tailscale on your Mac and this phone, then pair again with a new code. To keep this on your Home Screen, open it in Safari, tap Share, then Add to Home Screen. To remove this phone, use Settings, then Phone on the Mac.</p></section>`;
}

// ---- Menus

const pick = (title, rows) => () => `<h3>${esc(title)}</h3><div class="menu">${rows.filter(Boolean).map(([t, a, id, bad]) => `<button data-act="${a}" data-id="${esc(id)}" class="${bad ? "bad" : ""}">${esc(t)}</button>`).join("")}<button data-act="shut">Cancel</button></div>`;
const byId = (l, id) => l.find((x) => x.id === id);

const does = {
  tiles(id) { const [which, on] = id.split(":"); LK[which].tiles = !!on; keepLooks(); draw(); },
  part(on) { finding = !!on; scrollTo(0, 0); draw(); tick(true); },
  rule() { rules.push({ n: ++ruleN, f: 0, o: 0, u: 1, v: "" }); draw(); $(`[data-act=ruleV][data-id="${ruleN}"]`)?.focus(); },
  unrule(n) { rules = rules.filter((x) => x.n !== +n); draw(); sendRules(); },
  unrules() { rules = []; draw(); sendRules(); },
  presets() { menu = pick("Filter presets", [...Object.keys(Q.presets).map((n) => [n, "preset", n]), texts(rules).length && ["Save These Filters", "savePreset", ""], Object.keys(Q.presets).length && ["Delete a Preset", "oldPresets", "", true]]); draw(); },
  preset(n) { const p = Q.presets[n]; menu = null; rules = p.rules.map(ruleOf); anyRule = p.matchAll === false; draw(); sendRules(); },
  savePreset() { menu = () => `<h3>Save these filters</h3><form class="pad" data-act="presetName"><input type="text" name="text" aria-label="Name" placeholder="Name"><button class="main wide">Save</button></form>`; draw(); $(".veil input")?.focus(); },
  oldPresets() { menu = pick("Delete a preset", Object.keys(Q.presets).map((n) => [n, "dropPreset", n, true])); draw(); },
  async dropPreset(n) { menu = null; delete Q.presets[n]; draw(); await ask("preset", { name: n, rows: [] }); },
  sites() { menu = () => { const on = D.sites || Q.sites.filter((s) => s[2]).map((s) => s[0]); return `<h3>Sites to search</h3><div class="pad" style="gap:0">${Q.sites.map(([k, t]) => `<label class="tick" data-key="${esc(k)}" style="padding:11px 0"><input type="checkbox" data-act="site" data-id="${esc(k)}" ${on.includes(k) ? "checked" : ""}><span>${esc(t)}</span></label>`).join("")}</div><div class="pad"><button class="main wide" data-act="shut">Done</button></div>`; }; draw(); },
  openFind(id) { F = id; R = null; more = 50; showF = false; scrollTo(0, 0); draw(); tick(true); },
  findBack() { if (F && D.home) { [rules, anyRule] = D.home; D.home = null; } F = R = null; scrollTo(0, 0); draw(); tick(true); },
  async closeFind(id) { Q.tabs = Q.tabs.filter((t) => t.id !== id); draw(); await ask("close", { id }); },
  async findStop() { await ask("stop", { id: F }); tick(true); },
  async findRetry() { await ask("retry", { id: F }); tick(true); },
  async findAgain() { await ask("again", { id: F, send: D.send }); tick(true); },
  showF() { showF = !showF; draw(); },
  moreFind() { more += 100; tick(true); },
  async fetch(row) { const t = rowOf(row); if (!t) return; t.added = "adding"; draw(); const r = await ask("get", { id: F, row: +row, name: t.name }); if (r.ok) say("Downloading on your Mac"); else t.added = ""; tick(true); },
  rowMenu(row) { const t = rowOf(row); menu = pick(t.name, [t.play && ["Play a Sample", "rowSample", row], t.pics.length && ["Look at the Pictures", "view", "s" + row], t.page && ["Look Up Details", "rowLook", row], t.play && !t.music && ["Get Stills From the File", "rowStills", row], t.page && ["Open Page", "page", t.page], ...(t.more || []).map((m) => [m, "moreRow", row + ":" + m])]); draw(); },
  async moreRow(id) { menu = null; const at = id.indexOf(":"), r = await ask("more", { id: F, row: +id.slice(0, at), which: id.slice(at + 1) }); if (r.ok) does.openMore(r.id); else draw(); },
  openMore(id) { if (V) does.viewEnd(); finding = true; does.openFind(id); },
  view(id) { menu = null; const from = id[0], key = from === "s" ? +id.slice(1) : id.slice(1), t = from === "s" ? rowOf(key) : T.list.find((x) => x.hash === key); if (!t) return draw(); V = { from, id: key, name: t.name, at: Math.max(0, (t.pics || []).indexOf(AT[id])), last: t, sample: null, beat: 0, jump: true }; draw(); $(".view").scrollTo(0, 0); $(".view .link").focus({ preventScroll: true }); },
  viewAt(i) { slideTo(+i); draw(); },
  viewEnd() { does.sampleEnd(); const id = V.from + V.id; if (V.pic) AT[id] = V.pic; V = null; held = 0; draw(); $(`[data-act=view][data-id="${id}"]`)?.focus({ preventScroll: true }); },
  rowSample(row) { does.view("s" + row); does.sample(); },
  torSample(hash) { does.view("t" + hash); does.sample(); },
  async sample() {
    if (V.sample?.key) api("sample", { do: "stop", key: V.sample.key }).catch(() => {});
    const X = V.sample = { state: "loading", text: "Getting the torrent…", turn: 1, at: 0, length: 0, video: !V.last.music };
    draw(); wake();
    const r = await (V.from === "s" ? api("search", { do: "sample", id: F, row: V.id, name: V.name }) : api("sample", { do: "start", hash: V.id })).catch(() => ({}));
    if (V?.sample !== X) { if (r.key) api("sample", { do: "stop", key: r.key }).catch(() => {}); return; }
    if (r.ok) X.key = r.key; else X.why = r.why || "Your Mac didn't answer";
    draw(); tick(true);
  },
  sampleEnd() { const X = V?.sample; if (!X) return; V.sample = null; if (X.key) api("sample", { do: "stop", key: X.key }).catch(() => {}); players().forEach((e) => e.pause()); V.jump = true; draw(); players().forEach((e) => e.load()); },
  async rowLook(row) { menu = null; const t = rowOf(row); if (!t) return draw(); t.looking = true; draw(); const r = await ask("look", { id: F, row: +row, name: t.name }); if (r.ok) say("Your Mac is reading its page"); else t.looking = false; tick(true); },
  async rowStills(row) { menu = null; const t = rowOf(row); if (!t) return draw(); t.making = "Getting the torrent…"; if (!V) does.view("s" + row); draw(); const r = await ask("stills", { id: F, row: +row, name: t.name }); if (!r.ok) t.making = ""; tick(true); },
  tab(id) { tab = id; menu = null; scrollTo(0, 0); if (id === "history") H = null; draw(); tick(true); },
  look(id) { open = id; L = null; lookHash = ""; filter = ""; steps = false; typing = {}; draw(); tick(true); },
  back() { open = null; draw(); },
  shut() { menu = null; draw(); },
  async "look.close"() { const id = open; open = null; draw(); act("look.close", { id }); },
  steps() { steps = !steps; draw(); },
  page(u) { if (/^https?:/.test(u)) window.open(u, "_blank", "noopener"); },
  jobMenu(id) { const d = byId(S.downloads, id); menu = pick(d.title, [!d.live && d.phase !== "waiting" && ["Start Over", "job.restart", id], d.phase === "failed" && ["Change Options", "job.options", id], ["Remove", "job.remove", id, true]]); draw(); },
  itemMenu(id) { const i = byId(S.items, id); menu = pick(i.name, [["Process Again", "item.again", id], ["Check Again", "item.recheck", id], ["Set Name", "nameIt", id], ["Move to Top", "item.top", id], ["Move to Bottom", "item.bottom", id], i.from && ["Download Again", "item.download", id], ["Remove from List", "item.remove", id, true]]); draw(); },
  nameIt(id) { const i = byId(S.items, id); menu = () => `<h3>${esc(i.name)}</h3><form class="pad" data-act="name" data-id="${id}"><p>Type the title and year, like Klaus (2019). For an episode, the show's name and year.</p><input type="text" name="text" aria-label="Name"><button class="main wide">Try This Name</button></form>`; draw(); $(".veil input")?.focus(); },
  toNAS(id) { const t = T.list.find((x) => x.hash === id); menu = () => `<h3>${esc(t.name)}</h3><div class="pad"><p>Mediawright checks it, finishes it and copies it to the NAS. When every video in it is confirmed there, the torrent and all its files are deleted from your Mac.</p><button class="main wide" data-act="${ONLY ? "tor.tonas" : "tor.nas"}" data-id="${id}">Send to NAS</button></div><div class="menu"><button data-act="shut">Cancel</button></div>`; draw(); },
  torMenu(id) { const t = T.list.find((x) => x.hash === id); menu = pick(t.name, [t.play && ["Play a Sample", "torSample", id], t.pics?.length && ["Look at the Pictures", "view", "t" + id], t.stills && ["Get Stills from the Video", "tor.stills", id], t.lookup && ["Look Up Screenshots and Details", "tor.lookup", id], t.page && ["Open Its Page", "page", t.page], T.search && t.lookup && ["More From…", "moreMenu", id], ["Move to Top", "tor.top", id], ["Check Files", "tor.recheck", id], ["Remove, Keep the Files", "tor.remove", id, true]]); draw(); },
  async moreMenu(id) {
    const t = T.list.find((x) => x.hash === id), r = await ask("who", { hash: id });
    if (!r.ok) { menu = null; return draw(); }
    menu = pick("More from", r.more.length ? r.more.map((m) => [m, "moreTor", id + ":" + m]) : [["Find Out Who Uploaded It", "tor.lookup", id]]); draw();
  },
  async moreTor(id) { menu = null; const at = id.indexOf(":"), r = await ask("more", { hash: id.slice(0, at), which: id.slice(at + 1) }); if (r.ok) does.openMore(r.id); else draw(); },
  pastMenu(id) { const e = byId(H, id); menu = pick(e.title, [e.from && ["Open Page", "page", e.from], e.from && ["Download Again", "history.again", id], ["Remove from History", "history.remove", id, true]]); draw(); },
  clearMenu() { menu = pick("Clear what was added in the", ["Last Hour", "Last 24 Hours", "Last 7 Days", "Last 30 Days", "Last Year", "All Time"].map((t) => [t, "clear", t, true])); draw(); },
  async clear(t) { menu = null; await act("history.clear", { text: t }, "Cleared"); H = null; tick(true); },
  others() { menu = pick("Other videos on this page", [...L.others.map((v) => [`${v.title} (${v.detail})`, "swap", v.id]), L.canMore && ["Look for More on This Page", "look.more", ""]]); draw(); },
  swap(v) { menu = null; act("look.swap", { id: open, video: v }); },
  take(v) { act("look.take", { id: open, video: v }); },
  which() { menu = pick("Which one is it?", L.names.map((n) => [n, "really", n])); draw(); },
  really(n) { menu = null; act("look.really", { id: open, text: n }); },
  addField() { menu = pick("Add a detail", L.more.map((k) => [k, "newField", k])); draw(); },
  newField(k) { menu = null; act("look.field", { id: open, field: k, text: "" }); },
  unfield(k) { delete typing[k]; act("look.unfield", { id: open, field: k }); },
  route(r) { act("nas.route", { text: r }, "Switching. Copies wait and carry on"); },
  all(on) { const l = L.all.filter((v) => fits(v.title + " " + v.by, filter)).map((v) => v.id); L.chosen = on ? [...new Set([...L.chosen, ...l])] : L.chosen.filter((x) => !l.includes(x)); draw(); act("look.choose", { id: open, videos: l, on: !!on }); },
  async get() { const id = open, dest = S.folders[to] ? to : "downloads"; await flush(); if (await act("look.download", { id, to: dest, sound }, "Downloading on your Mac")) { open = null; sound = false; draw(); } },
};
let last = null, pendingField = null;
async function flush() { if (pendingField) { const [k, v] = pendingField; pendingField = null; await act("look.field", { id: open, field: k, text: v }); } }

const said = { "tor.nas": "On its way to the NAS", "tor.tonas": "On its way to the NAS", "tor.stills": "Your Mac is getting stills", "tor.lookup": "Your Mac is looking for its page" };
document.addEventListener("click", async (e) => {
  const b = e.target.closest("[data-act]");
  if (!b || b.matches("form, input, select") || b.classList.contains("veil") && e.target !== b) return;
  const a = b.dataset.act, id = b.dataset.id || "";
  if (does[a]) return does[a](id);
  menu = null;
  if (a.startsWith("tor.")) { const r = await api("torrents", { do: a.slice(4), hash: id }).catch(() => ({ why: "Your Mac didn't answer" })); if (!r.ok) say(r.why); else if (said[a]) say(said[a]); draw(); return tick(true); }
  if (a.startsWith("look.")) { await flush(); draw(); return act(a, { id: open }); }
  draw();
  await act(a, { id }, { "job.remove": "Removed", "item.remove": "Removed from the list", "history.again": "Added to Downloads", "item.download": "Added to Downloads" }[a]);
  if (a.startsWith("history.")) { H = null; tick(true); }
});
// Esc, or the phone's own way back
document.addEventListener("cancel", (e) => { e.preventDefault(); does.shut(); }, true);
document.addEventListener("submit", async (e) => {
  e.preventDefault();
  const f = e.target, a = f.dataset.act, box = f.querySelector("input"), text = box.value.trim();
  if (a === "presetName" && text) { menu = null; draw(); if ((await ask("preset", { name: text, rows: texts(rules), all: !anyRule })).ok) { Q.presets[text] = { rules: texts(rules), matchAll: !anyRule }; say("Saved"); } return; }
  if (a === "find" && text) { box.blur(); const r = await ask("start", { text, category: D.category, sites: D.sites || [], rows: texts(rules), all: !anyRule, send: D.send }); if (r.ok) does.openFind(r.id); return; }
  if (a === "pair") return pairWith(text);
  if (!text) return box.focus();
  if (a === "add") { box.blur(); if (await act("web.open", { text })) box.value = ""; }
  if (a === "name") { const id = f.dataset.id; menu = null; draw(); act("item.name", { id, text }, "Trying that name"); }
  if (a === "torrent" || a === "port") { box.blur(); const r = await api("torrents", { do: a === "port" ? "port" : "add", text }).catch(() => ({ why: "Your Mac didn't answer" })); if (r.ok) { if (a === "torrent") { box.value = ""; say("Added"); } } else say(r.why); tick(true); }
});
document.addEventListener("input", (e) => {
  const b = e.target, a = b.dataset?.act;
  if (a === "filter") { filter = b.value; draw(); }
  if (a === "findText") D.text = b.value;
  if (a === "ruleV") { const x = rules.find((x) => x.n === +b.dataset.id); if (x) x.v = kind(x) === "number" || inDays(x) && kind(x) === "date" ? b.value.replace(",", ".").replace(/[^0-9.]/g, "") : b.value; }
  if (a === "nasFind") { nasFind = b.value; draw(); }
  if (a === "wide") { const l = LK[b.dataset.id]; l[l.tiles ? "grid" : "list"] = +b.value; keepLooks(); draw(); }
  if (a === "spot") { V.sample.drag = +b.value; draw(); }
  if (a === "field") { typing[b.dataset.id] = b.value; pendingField = [b.dataset.id, b.value]; }
});
document.addEventListener("change", (e) => {
  const b = e.target, a = b.dataset?.act;
  if (a === "field") flush();
  if (a === "spot") { b.blur(); sampleFrom(+b.value); }
  if (a === "clipFile") { b.blur(); sampleFrom(-1, +b.value); }
  if (/^rule/.test(a || "")) {
    const x = rules.find((x) => x.n === +b.dataset.id);
    if (a === "ruleAll") anyRule = !b.value;
    if (a === "ruleF") { const was = kind(x); x.f = +b.value; if (kind(x) !== was) { x.o = Q.words[kind(x)][0][0]; x.v = ""; } }
    if (a === "ruleO") { const was = inDays(x); x.o = +b.value; if (kind(x) === "date" && inDays(x) !== was) x.v = ""; }
    if (a === "ruleU") x.u = +b.value;
    if (b.nodeName === "SELECT") b.blur();
    draw(); sendRules();
  }
  if (a === "category") { D.category = b.value; b.blur(); }
  if (a === "send") D.send = b.checked;
  if (a === "site") { const on = new Set(D.sites || Q.sites.filter((s) => s[2]).map((s) => s[0])); b.checked ? on.add(b.dataset.id) : on.delete(b.dataset.id); D.sites = on.size ? [...on] : null; draw(); }
  if (a === "names") ask("names", { id: F, on: b.checked }).then(() => tick(true));
  if (a === "value") { const c = R.columns.find((c) => c.id === +b.dataset.id), v = c.values.find((v) => v[0] === b.dataset.v); v[2] = b.checked; draw(); ask("values", { id: F, column: c.id, values: c.values.filter((v) => v[2]).map((v) => v[0]) }).then(() => tick(true)); }
  if (a === "sort1" || a === "sort2") { const k = (s) => s ? s[0] + ":" + +s[1] : ""; b.blur(); a === "sort1" ? sortBy(b.value, k(R.sort.slice(1).find((s) => s[0] !== +b.value.split(":")[0]))) : sortBy(k(R.sort[0]), b.value); }
  if (a === "torSort") { LK.tor.sort = b.value; keepLooks(); b.blur(); draw(); }
  if (a === "to") { to = b.value; try { localStorage.setItem("to", to); } catch {} b.blur(); }
  if (a === "sound") sound = b.checked;
  if (a === "nasShow") { nasShow = b.value; b.blur(); draw(); }
  if (a === "version") { flush(); act("look.version", { id: open, video: b.dataset.id, height: +b.value }); b.blur(); }
  if (a === "tick") { const id = b.dataset.id; L.chosen = b.checked ? [...L.chosen, id] : L.chosen.filter((x) => x !== id); draw(); act("look.choose", { id: open, videos: [id], on: b.checked }); }
  if (a === "better") act("set.findBetter", { on: b.checked });
  if (a === "login") act("set.login", { text: b.checked ? "auto" : "" });
});
// The next pictures of a result are fetched as soon as a finger is on it
document.addEventListener("pointerdown", (e) => { const s = e.target.closest?.(".strip"); if (s) for (const i of s.querySelectorAll("img[loading=lazy]")) i.loading = "eager"; }, { passive: true });
let frame = 0;
document.addEventListener("scroll", (e) => {
  const s = e.target;
  if (s.classList?.contains("strip")) {
    const i = s.clientWidth ? Math.round(s.scrollLeft / s.clientWidth) : 0, b = s.children[i], n = s.nextElementSibling;
    held = Date.now();
    if (b && b.dataset.key !== AT[s.dataset.id]) { AT[s.dataset.id] = b.dataset.key; if (n) n.textContent = `${i + 1}/${s.children.length}`; }
    return;
  }
  if (frame || !V || V.going != null || !s.classList?.contains("swipe")) return;
  frame = requestAnimationFrame(() => {
    frame = 0;
    const i = s.clientWidth ? Math.round(s.scrollLeft / s.clientWidth) : -1;
    if (!V || V.going != null || i < 0 || i === V.at) return;
    V.at = i; V.pic = (V.last.pics || [])[i]; draw(); follow();
  });
}, true);
addEventListener("resize", () => { if (V) { V.jump = true; draw(); } });
for (const on of ["ended", "playing", "error"]) document.addEventListener(on, (e) => {
  const X = V?.sample, el = e.target;
  if (!X?.src || !/^(VIDEO|AUDIO)$/.test(el.nodeName) || el.getAttribute("src") !== X.src || X.state !== "ready") return;
  if (on === "error") X.why = "Your phone couldn't play this sample"; else X.over = on === "ended";
  draw();
}, true);
document.addEventListener("keydown", (e) => { if (!V || menu || /^(INPUT|SELECT|VIDEO|AUDIO)$/.test(e.target.nodeName)) return; const by = { ArrowRight: 1, ArrowLeft: -1 }[e.key]; if (by && !V.sample) { e.preventDefault(); does.viewAt(V.at + by); } if (e.key === "Escape") does.viewEnd(); });
document.addEventListener("load", (e) => { if (e.target.nodeName === "IMG") e.target.removeAttribute("data-bad"); }, true);
document.addEventListener("error", (e) => {
  const i = e.target, u = i.nodeName === "IMG" && i.getAttribute("src");
  if (!u || !u.startsWith("/api/pic/")) return;
  // it may still be on its way to your Mac
  i.setAttribute("data-bad", ""); const n = tries[u] = (tries[u] || 0) + 1;
  if (n < 7) setTimeout(() => { if (i.isConnected && i.getAttribute("src") === u) i.src = u; }, 900 * n);
}, true);
document.addEventListener("error", (e) => { if (e.target.nodeName === "IMG" && e.target.src && !e.target.getAttribute("src").startsWith("/api/pic/")) { pic[e.target.getAttribute("src")] = 1; draw(); } }, true);

async function pairWith(code) {
  code = code.replace(/\D/g, "");
  if (code.length !== 6) return say("The code has six digits");
  const name = /iPhone/.test(navigator.userAgent) ? "iPhone" : /iPad|Macintosh.*Mobile/.test(navigator.userAgent) ? "iPad" : /Android/.test(navigator.userAgent) ? "Android phone" : "Browser";
  try { const r = await api("pair", { code, name }); if (!r.ok) return say(r.why); paired = true; if (!ONLY) S = null; hash = ""; draw(); tick(true); } catch { say("Your Mac didn't answer"); }
}

let going = false, again = false, timer;
async function tick(now) {
  clearTimeout(timer);
  if (going) { again ||= now; return; }
  if (!document.hidden && paired) {
    going = true;
    try {
      if (!ONLY) {
        const r = await api("state?h=" + (S ? hash : ""));
        if (r.d) { S = r.d; hash = r.h; }
      }
      if (open && paired) {
        const id = open, l = await api(`lookup?id=${id}&h=${L ? lookHash : ""}`);
        if (id === open) { if (l.d) { L = l.d; lookHash = l.h; for (const f of L.fields) if (typing[f.k] === f.v) delete typing[f.k]; } else if (!l.same) { open = null; L = null; } }
      }
      if (tab === "torrents") { if (!finding || !T || beat % 3 === 0) { const t = await api("torrents"); if ("on" in t) T = t; } if (finding && T?.search && paired) await readSearch(now); }
      const X = V?.sample;
      if (X?.key && !X.why && (X.state === "loading" || ++V.beat % 5 === 0)) told(X, await api("sample", { do: "state", key: X.key }));
      if (tab === "history" && !H) H = (await api("history")).entries || [];
      lost = 0;
    } catch { lost++; }
    going = false;
    draw();
  }
  timer = setTimeout(() => tick(), again ? (again = false, 60) : V?.sample?.state === "loading" ? 700 : open ? 1000 : lost ? 3000 : 1600);
}
document.addEventListener("visibilitychange", () => { if (!document.hidden) tick(true); });
const code = location.hash.slice(1);
if (/^\d{6}$/.test(code)) { history.replaceState(null, "", "/"); pairWith(code); } else { draw(); tick(true); }
