"use strict";
// Mediawright on the phone. The Mac does the work; this shows it and passes on what you tap.
// The same page, with only the torrents, is in Sharewright (data-only in its index.html).
const $ = (s) => document.querySelector(s), esc = (t) => String(t ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);
const I = {
  down: '<path d="M12 4v11m0 0-4.5-4.5M12 15l4.5-4.5M5 19.5h14"/>', nas: '<rect x="4" y="4" width="16" height="7" rx="2"/><rect x="4" y="13" width="16" height="7" rx="2"/><path d="M8 7.5h.01M8 16.5h.01"/>',
  mag: '<path d="M6 4v7a6 6 0 0 0 12 0V4h-4v7a2 2 0 0 1-4 0V4zM6 8h4M14 8h4"/>', clock: '<circle cx="12" cy="12" r="8"/><path d="M12 8v4.5l3 1.8"/>', gear: '<path d="M4 7h9m5 0h2M4 17h3m5 0h8"/><circle cx="15.5" cy="7" r="2.3"/><circle cx="9.5" cy="17" r="2.3"/>',
  pause: '<path d="M9 6v12M15 6v12"/>', play: '<path d="M8 5.5v13l10.5-6.5z" fill="currentColor"/>', more: '<path d="M6 12h.01M12 12h.01M18 12h.01" stroke-width="3"/>', x: '<path d="m7 7 10 10M17 7 7 17"/>', stop: '<rect x="7" y="7" width="10" height="10" rx="1.5" fill="currentColor"/>',
  look: '<circle cx="11" cy="11" r="5.5"/><path d="m15.5 15.5 4 4"/>', found: '<path d="m5 12.5 4.5 4.5L19 7.5"/>', name: '<path d="m12 4 2.4 5 5.4.7-4 3.8 1 5.4-4.8-2.7-4.8 2.7 1-5.4-4-3.8L9.600 9z" fill="currentColor"/>', no: '<circle cx="12" cy="12" r="7.500"/><path d="M8.500 12h7"/>', next: '<path d="m9.500 6 6 6-6 6"/>',
};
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
  for (const n of [...a.attributes]) if (!b.hasAttribute(n.name) && !(a.nodeName === "IMG" && n.name === "src") && !(/^(DETAILS|DIALOG)$/.test(a.nodeName) && n.name === "open")) a.removeAttribute(n.name);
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
function put(html) { const n = document.createElement("div"); n.id = "app"; n.innerHTML = html; patch($("#app"), n); const d = $("dialog"); if (d && !d.open) d.showModal(); }

const picture = (u) => /^https?:/.test(u) && !pic[u] ? `<img class="pic" src="${esc(u)}" alt="" loading="lazy" referrerpolicy="no-referrer">` : `<div class="pic"></div>`;
const bar = (p, still) => p >= 0 ? `<div class="bar ${still ? "still" : ""}"><i style="transform:scaleX(${Math.min(1, p)})"></i></div>` : "";

function draw() {
  if (!paired) return put(pairing());
  if (!S) return put(`<div class="pairing"><img src="/icon.png" alt=""><p>${lost > 2 ? "Your Mac isn't answering. It has to be on, awake and on the same network." : "Connecting to your Mac…"}</p></div>`);
  if (ONLY) return put(`<header><div class="row"><h1>Sharewright</h1></div></header><main style="padding-bottom:40px">${lostNote()}${torrents()}</main>${menuBox()}`);
  const n = S.downloads.filter((d) => d.phase === "working" || d.phase === "saving").length + S.lookups.length;
  const tabs = [["downloads", "Downloads", "down", n], ["nas", "NAS", "nas", 0], ["torrents", "Torrents", "mag", 0], ["history", "History", "clock", 0], ["settings", "Settings", "gear", 0]];
  put(`<header ${open ? "inert" : ""}><div class="row"><h1>${tabs.find((t) => t[0] === tab)[1] === "Downloads" ? "Mediawright" : tabs.find((t) => t[0] === tab)[1]}</h1><div class="nas"><span class="dot ${S.nasOK ? "on" : ""}"></span>${S.nasOK ? "NAS connected" : "NAS away"}</div></div></header>
  <main data-key="${tab}" ${open ? "inert" : ""}>${lostNote()}${{ downloads, nas, torrents, history: past, settings }[tab]()}</main>
  <nav ${open ? "inert" : ""}>${tabs.map(([k, t, i, c]) => `<button data-act="tab" data-id="${k}" ${k === tab ? 'aria-current="page"' : ""}>${svg(i)}${t}${c ? `<b>${c}</b>` : ""}</button>`).join("")}</nav>
  ${open ? sheet() : ""}${menuBox()}`);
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
    ${L.refused ? `<p class="d">This page also lists ${L.refused}p, but the site didn't hand it over.</p>` : ""}${L.note ? `<p class="d good">${esc(L.note)}</p>` : ""}${L.before ? `<p class="d good">${esc(L.before)}</p>` : ""}</div>
  ${B.kind === "looking" ? `<div class="card box"><p><span class="spin"></span>${esc(L.searched ? L.comparing || "Searching…" : "Looking for a better version…")}</p>${L.left ? `<p class="d">${esc(L.left)}</p>` : ""}<button class="plain" data-act="look.enough">Stop Here</button></div>` : ""}
  ${B.kind === "found" ? `<div class="card box"><h3>${B.longer ? "This may be a clip. A longer one was found" : B.sure ? "Better version found" : "Probably the same video, in better quality"}</h3><p class="d">${B.video.height}p on ${esc(B.video.by)}${B.was ? `, instead of ${B.was}p` : ""} · ${esc(B.video.detail)}</p><p class="d">${esc(B.video.title)}</p><div class="pair2"><button class="main" data-act="look.better">Use This One</button><button class="plain" data-act="page" data-id="${esc(B.video.page)}">Open Page</button></div></div>` : ""}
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
const liveBox = () => L.live.length ? `<div><div class="head"><h2>${L.live.length} found so far</h2></div><div class="card list">${L.live.map((v) => `<div class="item slim" data-key="${v.id}"><div><div class="t">${esc(v.title)}</div><div class="d">${esc(v.detail)}${v.by ? " · " + esc(v.by) : ""}</div></div><button class="plain" data-act="take" data-id="${v.id}">Use</button></div>`).join("")}</div></div>` : "";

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
  return `<div class="card box"><p>${esc(S.busy || (S.paused ? "Paused" : S.lanes || (A.length ? "Nothing is running" : "The list is empty")))}</p><div class="pair2"><button class="plain" data-act="${S.paused ? "nas.resume" : "nas.pause"}">${S.paused ? "Resume All" : "Pause All"}</button>${A.some((i) => i.status === "waiting") && !S.busy ? '<button class="plain" data-act="nas.check">Check</button>' : ""}${S.canCopy ? '<button class="plain" data-act="nas.copy">Copy to NAS</button>' : ""}</div></div>
  ${A.length ? `<section><div class="ask" style="margin-bottom:10px"><input type="search" data-act="nasFind" value="${esc(nasFind)}" placeholder="Filter" aria-label="Filter"><select data-act="nasShow" style="width:auto;flex:none" aria-label="Show">${[["all", "All", A.length], ["running", "Running", n("running")], ["waiting", "Waiting", n("waiting")], ["held", "Paused", n("held")], ["trouble", "Trouble", n("trouble")], ["done", "Done", n("done")]].map(([k, t, c]) => `<option value="${k}" ${k === nasShow ? "selected" : ""}>${t} (${c})</option>`).join("")}</select></div>
  <div class="card list">${l.slice(0, 200).map(item).join("") || '<div class="none">Nothing fits</div>'}</div></section>` : `<div class="none">Add movies on your Mac and they show up here.</div>`}`;
}
function item(i) {
  const s = state(i), w = s === "held" ? "Paused" : i.status === "checking" ? i.phase || "Checking" : i.status === "damaged" || i.status === "error" ? i.problems.join(". ") || i.phase : i.upload === "failed" ? i.uploadMessage : [i.stage, i.message].filter(Boolean).join(" · ") || i.uploadMessage || i.plan || "Waiting";
  return `<div class="item slim" data-key="${i.id}"><div><div class="t">${esc(i.name)}</div><div class="d">${esc(i.size)}</div>${bar(i.status === "checking" ? i.check : i.p)}<div class="d ${{ trouble: "bad", done: "good" }[s] || ""}">${esc(w)}</div></div><div class="acts">${s === "held" ? ic("play", "Resume", "item.resume", i.id) : s === "running" && i.work === "running" || s === "waiting" && i.work === "queued" ? ic("pause", "Pause", "item.pause", i.id) : ""}${ic("more", "More", "itemMenu", i.id)}</div></div>`;
}

// ---- Torrents

const TS = { downloading: "Downloading", forcedDL: "Downloading", metaDL: "Getting details", stalledDL: "Waiting for sources", uploading: "Sharing", forcedUP: "Sharing", stalledUP: "Finished", pausedDL: "Paused", stoppedDL: "Paused", pausedUP: "Finished", stoppedUP: "Finished", queuedDL: "Waiting its turn", queuedUP: "Finished", checkingDL: "Checking", checkingUP: "Checking", checkingResumeData: "Checking", moving: "Moving", error: "Error", missingFiles: "Files are missing" };
const eta = (s) => s <= 0 || s >= 8640000 ? "" : s >= 3600 ? `${Math.floor(s / 3600)} h ${Math.floor(s % 3600 / 60)} min left` : s >= 90 ? `${Math.round(s / 60)} min left` : `${s} s left`;
function torrents() {
  if (!T) return '<div class="none"><span class="spin"></span>Asking Sharewright…</div>';
  if (!T.on) return `<div class="card box"><h2 style="font-size:17px">Sharewright isn't answering</h2><p>Open it on your Mac and your torrents show up here by themselves.</p><details><summary>I use the official qBittorrent</summary><div style="display:grid;gap:9px;margin-top:10px"><p>In its Settings, under Web UI, turn on <b>Web User Interface</b>, set the IP address to <b>127.0.0.1</b> and turn on <b>Bypass authentication for clients on localhost</b>.</p><form class="ask" data-act="port"><input type="text" inputmode="numeric" name="text" value="${T.port}" aria-label="Port"><button class="plain">Use This Port</button></form></div></details></div>`;
  return `<form class="ask" data-act="torrent"><input type="text" name="text" autocapitalize="off" autocorrect="off" spellcheck="false" placeholder="Paste a magnet link" aria-label="A magnet link or the address of a torrent file"><button class="main">Add</button></form>
  <section style="margin-top:22px"><div class="head"><h2>${T.list.length} torrent${T.list.length === 1 ? "" : "s"}</h2><span class="d">↓ ${size(T.down)}/s · ↑ ${size(T.up)}/s</span></div><div class="links" style="margin-bottom:8px"><button class="link" data-act="tor.pause" data-id="all">Pause All</button><button class="link" data-act="tor.resume" data-id="all">Resume All</button></div>
  <div class="card list">${T.list.map((t) => { const off = /^(paused|stopped)/.test(t.state), end = t.progress >= 1; return `<div class="item slim" data-key="${t.hash}"><div><div class="t">${esc(t.name)}</div>${end ? "" : bar(t.progress, off)}<div class="d ${/error|missing/i.test(t.state) ? "bad" : end ? "good" : ""}">${[TS[t.state] || t.state, end ? size(t.size) : `${(t.progress * 100).toFixed(1)}% of ${size(t.size)}`, t.dlspeed > 1000 ? size(t.dlspeed) + "/s" : "", off || end ? "" : eta(t.eta), off || end ? "" : `${t.num_seeds} sources`].filter(Boolean).join(" · ")}</div>${t.nas ? `<div class="d ${/needs you/.test(t.nas) ? "bad" : ""}">${esc(t.nas)}</div>` : end && T.nas && !ONLY && !/missing/i.test(t.state) ? `<button class="plain" style="margin-top:9px" data-act="toNAS" data-id="${t.hash}">Send to NAS</button>` : ""}</div><div class="acts">${ic(off ? "play" : "pause", off ? "Resume" : "Pause", off ? "tor.resume" : "tor.pause", t.hash)}${ic("more", "More", "torMenu", t.hash)}</div></div>`; }).join("") || '<div class="none">No torrents</div>'}</div></section>`;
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
  toNAS(id) { const t = T.list.find((x) => x.hash === id); menu = () => `<h3>${esc(t.name)}</h3><div class="pad"><p>Mediawright checks it, finishes it and copies it to the NAS. When every video in it is confirmed there, the torrent and all its files are deleted from your Mac.</p><button class="main wide" data-act="tor.nas" data-id="${id}">Send to NAS</button></div><div class="menu"><button data-act="shut">Cancel</button></div>`; draw(); },
  torMenu(id) { const t = T.list.find((x) => x.hash === id); menu = pick(t.name, [["Move to Top", "tor.top", id], ["Check Files", "tor.recheck", id], ["Remove, Keep the Files", "tor.remove", id, true]]); draw(); },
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

document.addEventListener("click", async (e) => {
  const b = e.target.closest("[data-act]");
  if (!b || b.matches("form, input, select") || b.classList.contains("veil") && e.target !== b) return;
  const a = b.dataset.act, id = b.dataset.id || "";
  if (does[a]) return does[a](id);
  menu = null;
  if (a.startsWith("tor.")) { const r = await api("torrents", { do: a.slice(4), hash: id }).catch(() => ({ why: "Your Mac didn't answer" })); if (!r.ok) say(r.why); else if (a === "tor.nas") say("On its way to the NAS"); draw(); return tick(true); }
  if (a.startsWith("look.")) { await flush(); draw(); return act(a, { id: open }); }
  draw();
  const said = { "job.remove": "Removed", "item.remove": "Removed from the list", "history.again": "Added to Downloads", "item.download": "Added to Downloads" }[a];
  await act(a, { id }, said);
  if (a.startsWith("history.")) { H = null; tick(true); }
});
// Esc, or the phone's own way back
document.addEventListener("cancel", (e) => { e.preventDefault(); does.shut(); }, true);
document.addEventListener("submit", async (e) => {
  e.preventDefault();
  const f = e.target, a = f.dataset.act, box = f.querySelector("input"), text = box.value.trim();
  if (a === "pair") return pairWith(text);
  if (!text) return box.focus();
  if (a === "add") { box.blur(); if (await act("web.open", { text })) box.value = ""; }
  if (a === "name") { const id = f.dataset.id; menu = null; draw(); act("item.name", { id, text }, "Trying that name"); }
  if (a === "torrent" || a === "port") { box.blur(); const r = await api("torrents", { do: a === "port" ? "port" : "add", text }).catch(() => ({ why: "Your Mac didn't answer" })); if (r.ok) { if (a === "torrent") { box.value = ""; say("Added"); } } else say(r.why); tick(true); }
});
document.addEventListener("input", (e) => {
  const b = e.target, a = b.dataset?.act;
  if (a === "filter") { filter = b.value; draw(); }
  if (a === "nasFind") { nasFind = b.value; draw(); }
  if (a === "field") { typing[b.dataset.id] = b.value; pendingField = [b.dataset.id, b.value]; }
});
document.addEventListener("change", (e) => {
  const b = e.target, a = b.dataset?.act;
  if (a === "field") flush();
  if (a === "to") { to = b.value; try { localStorage.setItem("to", to); } catch {} b.blur(); }
  if (a === "sound") sound = b.checked;
  if (a === "nasShow") { nasShow = b.value; b.blur(); draw(); }
  if (a === "version") { flush(); act("look.version", { id: open, video: b.dataset.id, height: +b.value }); b.blur(); }
  if (a === "tick") { const id = b.dataset.id; L.chosen = b.checked ? [...L.chosen, id] : L.chosen.filter((x) => x !== id); draw(); act("look.choose", { id: open, videos: [id], on: b.checked }); }
  if (a === "better") act("set.findBetter", { on: b.checked });
  if (a === "login") act("set.login", { text: b.checked ? "auto" : "" });
});
document.addEventListener("error", (e) => { if (e.target.nodeName === "IMG" && e.target.src) { pic[e.target.getAttribute("src")] = 1; draw(); } }, true);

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
      if (tab === "torrents") { const t = await api("torrents"); if ("on" in t) T = t; }
      if (tab === "history" && !H) H = (await api("history")).entries || [];
      lost = 0;
    } catch { lost++; }
    going = false;
    draw();
  }
  timer = setTimeout(() => tick(), again ? (again = false, 60) : open ? 1000 : lost ? 3000 : 1600);
}
document.addEventListener("visibilitychange", () => { if (!document.hidden) tick(true); });
const code = location.hash.slice(1);
if (/^\d{6}$/.test(code)) { history.replaceState(null, "", "/"); pairWith(code); } else { draw(); tick(true); }
