import { INPUT_EXTENSIONS, OUTPUT_FORMATS, SAMPLE_RATES, inputClass } from "./formats.js";
import { I18N, LANGS, detectLang } from "./i18n.js";
import { buildArgs, outputPath, parseDuration, parseEncoders, parseProgress, splitPath } from "./core.js";

const APP_NAME = "Fuzzy Audio Converter";
const T = window.__TAURI__;
const { Command } = T.shell;
const { invoke } = T.core;

// ---------- réglages persistants ----------
const store = {
  get(k, d) { try { const v = localStorage.getItem("fuzzy." + k); return v === null ? d : JSON.parse(v); } catch { return d; } },
  set(k, v) { try { localStorage.setItem("fuzzy." + k, JSON.stringify(v)); } catch { /* ignoré */ } }
};
const S = {
  lang: store.get("lang", detectLang()),
  theme: store.get("theme", "system"),
  format: store.get("format", "mp3"),
  bitrate: store.get("bitrate", null),
  sampleRate: store.get("sampleRate", "auto"),
  channels: store.get("channels", "auto"),
  outDir: store.get("outDir", null),
  convertOnAdd: store.get("convertOnAdd", false) // décochée par défaut
};
const save = (k) => store.set(k, S[k]);

let formats = OUTPUT_FORMATS.slice();
let jobs = [];
let nextId = 1;
let running = false;
let version = "";

const $ = (id) => document.getElementById(id);
const t = (k, v = {}) => (I18N[S.lang]?.[k] ?? I18N.en[k] ?? k).replace(/\{(\w+)\}/g, (_, n) => v[n] ?? "");
const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
const fmtById = (id) => formats.find((f) => f.id === id) || formats[0];
const clsLabel = (c) => t({ low: "legendLow", mid: "legendMid", high: "legendHigh" }[c]);
const dot = (c) => `<span class="dot ${c}" title="${esc(clsLabel(c))}"></span>`;

// ---------- apparence ----------
async function applyTheme() {
  const root = document.documentElement;
  if (S.theme === "system") root.removeAttribute("data-theme"); else root.setAttribute("data-theme", S.theme);
  try { await T.window.getCurrentWindow().setTheme(S.theme === "system" ? null : S.theme); } catch { /* facultatif */ }
}

// ---------- textes de l'interface ----------
function applyTexts() {
  document.documentElement.lang = S.lang;
  $("btnAdd").textContent = t("add");
  $("lblFormat").textContent = t("format");
  $("lblQuality").textContent = t("quality");
  $("lblRate").textContent = t("sampleRate");
  $("lblChannels").textContent = t("channels");
  $("lblOut").textContent = t("outFolder");
  $("lblAuto").textContent = t("convertOnAdd");
  $("btnSaveAll").textContent = t("saveAll");
  $("btnClear").textContent = t("clear");
  $("btnSettings").textContent = t("settings");
  $("btnAbout").textContent = t("about");
  $("tSettings").textContent = t("settings");
  $("lblLang").textContent = t("language");
  $("lblTheme").textContent = t("theme");
  $("btnSettingsClose").textContent = t("close");
  $("tAbout").textContent = t("aboutTitle");
  $("aVersionL").textContent = t("version");
  $("aPublisherL").textContent = t("publisher");
  $("aEngineL").textContent = t("engine");
  $("btnAboutClose").textContent = t("close");
  $("legend").innerHTML = ["low", "mid", "high"].map((c) => `<span>${dot(c)}${esc(clsLabel(c))}</span>`).join("");
  fillSelect($("selLang"), LANGS.map((l) => [l.code, l.name]), S.lang);
  fillSelect($("selTheme"), [["system", t("themeSystem")], ["dark", t("themeDark")], ["light", t("themeLight")]], S.theme);
  renderOptions();
  renderPicker();
  renderOut();
  renderList();
  renderFooter();
}

function fillSelect(sel, items, value) {
  sel.innerHTML = items.map(([v, l]) => `<option value="${esc(v)}">${esc(l)}</option>`).join("");
  sel.value = String(value);
}

function renderOptions() {
  const f = fmtById(S.format);
  const q = $("fieldQuality");
  q.hidden = !f.bitrates;
  if (f.bitrates) {
    if (!f.bitrates.includes(S.bitrate)) S.bitrate = f.defaultBitrate;
    fillSelect($("selQuality"), f.bitrates.map((b) => [b, `${b} kbit/s`]), S.bitrate);
  }
  fillSelect($("selRate"), [["auto", t("same")], ...SAMPLE_RATES.map((r) => [r, `${r} Hz`])], f.fixedRate ? "auto" : S.sampleRate);
  fillSelect($("selChannels"), [["auto", t("same")], ["1", t("mono")], ["2", t("stereo")]], f.fixedChannels ? "auto" : S.channels);
  $("selRate").disabled = !!f.fixedRate;
  $("selChannels").disabled = !!f.fixedChannels;
}

function renderOut() {
  $("btnOut").textContent = S.outDir ? S.outDir : t("sameFolder");
  $("btnOut").title = S.outDir || "";
  $("btnOutReset").hidden = !S.outDir;
  $("chkAuto").checked = S.convertOnAdd;
}

// ---------- sélecteur de format avec pastilles de couleur ----------
let menuOpen = false;
function renderPicker() {
  const f = fmtById(S.format);
  const p = $("formatPicker");
  p.innerHTML = `<button type="button" aria-haspopup="listbox" aria-expanded="${menuOpen}">${dot(f.cls)}<span>${esc(f.label)}</span></button>` +
    (menuOpen
      ? `<div class="menu" role="listbox">${formats.map((x) =>
          `<button type="button" class="opt" role="option" data-id="${x.id}" aria-selected="${x.id === S.format}">${dot(x.cls)}<span>${esc(x.label)}</span></button>`
        ).join("")}</div>`
      : "");
}
$("formatPicker").addEventListener("click", (e) => {
  const opt = e.target.closest(".opt");
  if (opt) { S.format = opt.dataset.id; save("format"); menuOpen = false; renderOptions(); }
  else if (e.target.closest("button")) menuOpen = !menuOpen;
  renderPicker(); renderList();
  e.stopPropagation();
});
document.addEventListener("click", () => { if (menuOpen) { menuOpen = false; renderPicker(); } });
document.addEventListener("keydown", (e) => { if (e.key === "Escape" && menuOpen) { menuOpen = false; renderPicker(); } });

// ---------- liste des fichiers ----------
const statusKey = { pending: "stWaiting", queued: "stQueued", converting: "stConverting", done: "stDone", error: "stError", cancelled: "stCancelled" };

function renderList() {
  const list = $("list");
  if (!jobs.length) {
    list.innerHTML = `<div class="empty"><img class="pub-logo drop-logo" src="assets/publisher-logo.png" alt="Fuzzy Turtle Software" />
      <div class="t">${esc(t("dropTitle"))}</div><div>${esc(t("dropSub"))}</div></div>`;
    return;
  }
  const out = fmtById(S.format);
  list.innerHTML = jobs.map((j) => {
    const busy = j.status === "converting" || j.status === "queued";
    const canSave = j.status === "pending" || j.status === "error" || j.status === "cancelled";
    return `<div class="item ${j.status}" data-id="${j.id}">
      <div><div class="name" title="${esc(j.path)}">${esc(j.file)}</div>
        <div class="sub">${dot(j.cls)}<b>${esc((j.ext || "?").toUpperCase())}</b> → ${dot(out.cls)}<b>${esc(out.label)}</b>
        · <span class="st">${esc(t(statusKey[j.status]))}${j.status === "error" && j.error ? " — " + esc(j.error) : ""}</span></div></div>
      <div class="acts">
        ${canSave ? `<button data-act="save">${esc(t("save"))}</button>` : ""}
        ${busy ? `<button data-act="cancel">${esc(t("cancel"))}</button>` : ""}
        ${!busy ? `<button class="icon" data-act="remove" title="${esc(t("remove"))}" aria-label="${esc(t("remove"))}">×</button>` : ""}
      </div>
      ${j.status === "converting" ? `<div class="bar2"><i style="width:${Math.round(j.progress * 100)}%"></i></div>` : ""}
    </div>`;
  }).join("");
}

function updateProgress(j) {
  const el = document.querySelector(`.item[data-id="${j.id}"] .bar2 i`);
  if (el) el.style.width = Math.round(j.progress * 100) + "%";
}

function renderFooter() {
  const pending = jobs.filter((j) => j.status === "pending").length;
  const done = jobs.filter((j) => j.status === "done").length;
  // « Enregistrer tout » n'apparaît que si « Convertir dès l'ajout » est décochée
  $("btnSaveAll").hidden = S.convertOnAdd;
  $("btnSaveAll").disabled = pending === 0;
  $("btnClear").disabled = jobs.length === 0;
  $("summary").textContent = jobs.length ? (done ? t("doneCount", { done, total: jobs.length }) : t("filesCount", { n: jobs.length })) : "";
}

$("list").addEventListener("click", (e) => {
  const btn = e.target.closest("button[data-act]");
  if (!btn) return;
  const j = jobs.find((x) => x.id === Number(btn.closest(".item").dataset.id));
  if (!j) return;
  if (btn.dataset.act === "save") { j.status = "queued"; j.error = ""; processQueue(); }
  if (btn.dataset.act === "cancel") cancelJob(j);
  if (btn.dataset.act === "remove") jobs = jobs.filter((x) => x !== j);
  renderList(); renderFooter();
});

// ---------- ajout de fichiers ----------
function addPaths(paths) {
  for (const p of paths) {
    if (jobs.some((j) => j.path === p)) continue;
    const { file, ext } = splitPath(p);
    jobs.push({ id: nextId++, path: p, file, ext, cls: inputClass(ext), status: S.convertOnAdd ? "queued" : "pending", progress: 0, duration: null, error: "", child: null });
  }
  renderList(); renderFooter();
  if (S.convertOnAdd) processQueue();
}

async function pickFiles() {
  const paths = await T.dialog.open({ multiple: true, filters: [{ name: "Audio", extensions: INPUT_EXTENSIONS }, { name: "*", extensions: ["*"] }] });
  if (paths) addPaths(Array.isArray(paths) ? paths : [paths]);
}
async function pickOutDir() {
  const dir = await T.dialog.open({ directory: true, title: t("pickFolder") });
  if (dir) { S.outDir = Array.isArray(dir) ? dir[0] : dir; save("outDir"); renderOut(); }
}

// ---------- conversion ----------
async function processQueue() {
  if (running) return;
  running = true;
  try {
    for (let j; (j = jobs.find((x) => x.status === "queued")); ) await runJob(j);
  } finally { running = false; }
}

function cancelJob(j) {
  if (j.status === "queued") { j.status = "pending"; return; }
  j.cancelled = true;
  if (j.child) j.child.kill().catch(() => {});
}

async function runJob(j) {
  j.status = "converting"; j.progress = 0; j.cancelled = false; j.error = "";
  renderList();
  const fmt = fmtById(S.format);
  let tail = [];
  try {
    const target = await invoke("unique_path", { path: outputPath(j.path, fmt, S.outDir) });
    const args = buildArgs({ input: j.path, output: target, fmt, bitrate: S.bitrate, sampleRate: S.sampleRate, channels: S.channels });
    const code = await new Promise((resolve, reject) => {
      const cmd = Command.sidecar("binaries/ffmpeg", args);
      cmd.stdout.on("data", (line) => {
        const s = parseProgress(line);
        if (s !== null && j.duration) { j.progress = Math.min(1, s / j.duration); updateProgress(j); }
      });
      cmd.stderr.on("data", (line) => {
        const d = parseDuration(line);
        if (d) j.duration = d;
        if (line.trim()) tail = [...tail.slice(-3), line.trim()];
      });
      cmd.on("error", reject);
      cmd.on("close", (r) => resolve(r.code));
      cmd.spawn().then((c) => { j.child = c; }).catch(reject);
    });
    j.child = null;
    if (j.cancelled) j.status = "cancelled";
    else if (code === 0) { j.status = "done"; j.progress = 1; }
    else { j.status = "error"; j.error = tail[tail.length - 1] || t("errFailed"); }
  } catch (e) {
    j.child = null;
    j.status = "error";
    j.error = /not found|sidecar|binaries/i.test(String(e)) ? t("errMissing") : String(e).slice(0, 160);
  }
  renderList(); renderFooter();
}

// ---------- détection des encodeurs disponibles ----------
async function probeEncoders() {
  try {
    const r = await Command.sidecar("binaries/ffmpeg", ["-hide_banner", "-encoders"]).execute();
    const enc = parseEncoders(r.stdout || "");
    if (enc.size) formats = OUTPUT_FORMATS.filter((f) => enc.has(f.codec));
  } catch { /* FFmpeg absent : on garde la liste complète, l'erreur s'affichera à la conversion */ }
  if (!formats.some((f) => f.id === S.format)) S.format = formats[0].id;
  renderOptions(); renderPicker(); renderList();
}

// ---------- fenêtres (réglages, à propos) et menu ----------
const openSettings = () => $("dlgSettings").showModal();
const openAbout = () => { $("aVersion").textContent = version || "—"; $("dlgAbout").showModal(); };

async function buildMenu() {
  try {
    const { Menu, Submenu, MenuItem, PredefinedMenuItem } = T.menu;
    const pre = (item, text) => PredefinedMenuItem.new({ item, text });
    const sep = () => PredefinedMenuItem.new({ item: "Separator" });
    const appMenu = await Submenu.new({ text: APP_NAME, items: [
      await MenuItem.new({ id: "about", text: `${t("about")} ${APP_NAME}`, action: openAbout }),
      await sep(),
      await MenuItem.new({ id: "prefs", text: t("menuPrefs"), accelerator: "CmdOrCtrl+,", action: openSettings }),
      await sep(),
      await pre("Hide", t("hide")), await pre("HideOthers", t("hideOthers")), await pre("ShowAll", t("showAll")),
      await sep(), await pre("Quit", t("quit"))
    ] });
    const fileMenu = await Submenu.new({ text: t("menuFile"), items: [
      await MenuItem.new({ id: "add", text: t("add"), accelerator: "CmdOrCtrl+O", action: pickFiles }),
      await MenuItem.new({ id: "outdir", text: `${t("outFolder")} — ${t("choose")}`, action: pickOutDir })
    ] });
    const editMenu = await Submenu.new({ text: t("menuEdit"), items: [
      await pre("Undo", t("undo")), await pre("Redo", t("redo")), await sep(),
      await pre("Cut", t("cut")), await pre("Copy", t("copy")), await pre("Paste", t("paste")), await pre("SelectAll", t("selectAll"))
    ] });
    const winMenu = await Submenu.new({ text: t("menuWindow"), items: [await pre("Minimize", t("minimize")), await pre("CloseWindow", t("closeWin"))] });
    const menu = await Menu.new({ items: [appMenu, fileMenu, editMenu, winMenu] });
    await menu.setAsAppMenu();
  } catch (e) { console.warn("Menu natif indisponible :", e); }
}

// ---------- branchements ----------
$("btnAdd").onclick = pickFiles;
$("btnOut").onclick = pickOutDir;
$("btnOutReset").onclick = () => { S.outDir = null; save("outDir"); renderOut(); };
$("btnSettings").onclick = openSettings;
$("btnAbout").onclick = openAbout;
$("btnSettingsClose").onclick = () => $("dlgSettings").close();
$("btnAboutClose").onclick = () => $("dlgAbout").close();
$("btnClear").onclick = () => { jobs.filter((j) => j.child).forEach(cancelJob); jobs = jobs.filter((j) => j.child); renderList(); renderFooter(); };
$("btnSaveAll").onclick = () => { jobs.forEach((j) => { if (j.status === "pending") j.status = "queued"; }); renderList(); renderFooter(); processQueue(); };
$("chkAuto").onchange = (e) => {
  S.convertOnAdd = e.target.checked; save("convertOnAdd"); renderFooter();
  if (S.convertOnAdd) { jobs.forEach((j) => { if (j.status === "pending") j.status = "queued"; }); renderList(); processQueue(); }
};
$("selQuality").onchange = (e) => { S.bitrate = Number(e.target.value); save("bitrate"); };
$("selRate").onchange = (e) => { S.sampleRate = e.target.value; save("sampleRate"); };
$("selChannels").onchange = (e) => { S.channels = e.target.value; save("channels"); };
$("selLang").onchange = (e) => { S.lang = e.target.value; save("lang"); applyTexts(); buildMenu(); };
$("selTheme").onchange = (e) => { S.theme = e.target.value; save("theme"); applyTheme(); };

// glisser-déposer natif Tauri (chemins complets des fichiers)
T.webview.getCurrentWebview().onDragDropEvent((ev) => {
  const p = ev.payload;
  if (p.type === "enter" || p.type === "over") document.body.classList.add("dragging");
  else document.body.classList.remove("dragging");
  if (p.type === "drop" && p.paths?.length) addPaths(p.paths);
});

// ---------- démarrage ----------
(async function init() {
  try { version = await T.app.getVersion(); } catch { /* ignoré */ }
  await applyTheme();
  applyTexts();
  buildMenu();
  probeEncoders();
})();
