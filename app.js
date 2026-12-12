"use strict";
const $ = (s) => document.querySelector(s),
  page = $("#page"),
  dialog = $("dialog");
const icons = {
  repo: "M5 20V5a2 2 0 0 1 2-2h12v18H7a2 2 0 0 1 0-4h12M9 7h6",
  pr: "M6 8v8M3 5a3 3 0 1 0 6 0a3 3 0 1 0-6 0M3 19a3 3 0 1 0 6 0a3 3 0 1 0-6 0M15 19a3 3 0 1 0 6 0a3 3 0 1 0-6 0M18 16V9q0-4-4-4h-1m3-3-3 3 3 3",
  branch: "M6 3v12m0 0a3 3 0 1 0 0 6a3 3 0 1 0 0-6M9 17Q18 17 18 9m-3-3a3 3 0 1 0 6 0a3 3 0 1 0-6 0",
  star: "m12 2 3 6.5 7 .9-5 5 1.3 7L12 18l-6.3 3.4 1.3-7-5-5 7-.9z",
  right: "m9 5 7 7-7 7",
  down: "m5 9 7 7 7-7",
  search: "M18 10a8 8 0 1 0-16 0 8 8 0 1 0 16 0m-2 6 6 6",
  refresh: "M20 11a8 8 0 1 0-1 6m1-13v7h-7",
  menu: "M3 5h18M3 12h18M3 19h18",
  close: "m5 5 14 14M5 19 19 5",
  theme: "M22 12A10 10 0 1 0 2 12a10 10 0 1 0 20 0M12 2v20M16 4v16m3-14v12",
  link: "M9 15l6-6m-5-2 3-3a5 5 0 1 1 7 7l-3 3m-3 3-3 3a5 5 0 1 1-7-7l3-3",
  external: "M14 3h7v7M21 3 10 14M10 5H4v15h15v-6",
  file: "M5 2h9l5 5v15H5zM14 2v6h5",
  folder: "M2 5h8l3 3h9v12H2z",
  code: "m7 6-6 6 6 6m10-12 6 6-6 6M14 3l-4 18",
  check: "m3 12 6 6 12-12",
  add: "M12 4v16M4 12h16",
  copy: "M8 8h13v13H8zM4 15H3V3h12v1",
  back: "M21 12H3m7-7-7 7 7 7",
  chat: "M3 4h18v13H9l-6 4z",
  clock: "M22 12A10 10 0 1 0 2 12a10 10 0 1 0 20 0M12 6v6l4 2",
};
const icon = (name, cls = "") =>
  '<svg aria-hidden="true" class="' +
  cls +
  '" width="20" height="20" fill="none" viewBox="0 0 24 24" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round"><path d="' +
  icons[name] +
  '"/></svg>';
const esc = (v) =>
  String(v ?? "").replace(
    /[&<>"']/g,
    (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c],
  );
const E = encodeURIComponent,
  pathURL = (p) => p.split("/").map(E).join("/");
const valid = (x) => typeof x === "string" && /^[a-z0-9_-][a-z0-9_-]{0,99}$/i.test(x);
const repoOK = (x) =>
  typeof x === "string" && /^[\w-]+\/[\w.-]+$/.test(x) && ![".", ".."].includes(x.split("/")[1]);
const avatar = (user) =>
  '<img class="avatar" alt="" src="https://avatars.githubusercontent.com/' + E(user) + '?s=112">';
const GH = "https://github.com/";
const external = (url, label, primary = false) =>
  '<a rel="noreferrer noopener" target="_blank" class="btn ' +
  (primary ? "primary" : "") +
  '" href="' +
  esc(url) +
  '">' +
  label +
  icon("external") +
  "</a>";
const action = (id, label, cls = "") =>
  '<button data-action="' + id + '" class="' + cls + '">' + label + "</button>";
function read(key, fallback) {
  try {
    return JSON.parse(localStorage.getItem("qg." + key)) ?? fallback;
  } catch {
    return fallback;
  }
}
function save(key, val) {
  try {
    localStorage.setItem("qg." + key, JSON.stringify(val));
  } catch {}
}
const themes = ["dark", "light", "midnight", "system"],
  media = matchMedia("(prefers-color-scheme: dark)");
let theme = read("theme", "dark");
if (!themes.includes(theme)) theme = "dark";
function paint() {
  document.documentElement.dataset.mode = theme === "system" ? (media.matches ? "dark" : "light") : theme;
  $("#appearance").innerHTML =
    icon("theme") +
    'Appearance<span class="push muted">' +
    theme[0].toUpperCase() +
    theme.slice(1) +
    "</span>";
}
media.addEventListener("change", paint);
paint();
function savedList(key, check) {
  const a = read(key, []);
  return Array.isArray(a) ? a.filter(check) : [];
}
let accounts = savedList("profiles", valid),
  recent = savedList("recent", repoOK);
if (!accounts.length) accounts = ["stmSi"];
let profile = accounts[0];
const cache = new Map();
let epoch = 0,
  controller,
  timer,
  homePath,
  currentRepo;
const data = new Map();
function toast(v) {
  clearTimeout(timer);
  $("#toast").hidden = false;
  $("#toast").textContent = v;
  timer = setTimeout(() => ($("#toast").hidden = true), 2500);
}
async function copy(text) {
  try {
    await navigator.clipboard.writeText(text);
    toast("Copied to clipboard");
  } catch {
    toast("Clipboard permission needed");
  }
}
async function api(path, signal = controller?.signal, raw = false) {
  const previous = cache.get(path);
  if (previous?.until > Date.now()) return previous.value;
  const response = await fetch("https://api.github.com/" + path, {
    signal,
    credentials: "omit",
    headers: { Accept: raw ? "application/vnd.github.raw+json" : "application/vnd.github+json" },
  });
  if (!response.ok) {
    if (response.headers.get("x-ratelimit-remaining") === "0")
      throw Error(
        "GitHub’s public API limit was reached. Try again after " +
          new Date(+response.headers.get("x-ratelimit-reset") * 1000).toLocaleTimeString() +
          ".",
      );
    if (response.status === 404)
      throw Error("No public result found. Private repositories require GitHub sign-in.");
    throw Error("GitHub returned " + response.status + ". Try again shortly.");
  }
  const value = await response[raw ? "text" : "json"]();
  if (signal?.aborted) throw new DOMException("Cancelled", "AbortError");
  if (cache.size >= 30) cache.delete(cache.keys().next().value);
  cache.set(path, { value, until: Date.now() + 60000 });
  return value;
}
function age(iso) {
  const d = Math.max(0, (Date.now() - Date.parse(iso)) / 1000);
  for (const [v, u] of [
    [31536000, "y"],
    [2592000, "mo"],
    [86400, "d"],
    [3600, "h"],
    [60, "m"],
  ])
    if (d >= v) return Math.floor(d / v) + u + " ago";
  return "just now";
}
function sidebar(view) {
  $("#navigation").innerHTML = ["Repositories", "Pull requests"]
    .map(
      (label, i) =>
        '<a href="#' +
        (i ? "pulls" : "") +
        '" class="' +
        (view === (i ? "pulls" : "") ? "active" : "") +
        '">' +
        icon(i ? "pr" : "repo") +
        label +
        "</a>",
    )
    .join("");
  $("#recent").innerHTML =
    '<div class="micro">' +
    (recent.length ? "Recently opened" : "Quick access") +
    "</div>" +
    (recent.length ? recent : ["stmSi/quickgit"])
      .map((r) => '<a href="#' + r + '">' + icon("repo") + "<span>" + esc(r) + "</span></a>")
      .join("");
  $("#profile").innerHTML =
    avatar(profile) +
    '<span class="cut"><b>' +
    esc(profile) +
    "</b><small>Public profile</small></span>" +
    icon("down");
}
function closeMenu() {
  document.body.classList.remove("menu-open");
}
$("#menu").innerHTML = icon("menu");
$("#menu").onclick = () => document.body.classList.toggle("menu-open");
$("#shade").onclick = closeMenu;
$("aside").addEventListener("click", (e) => {
  if (e.target.closest("a")) closeMenu();
});
$("#refresh").innerHTML = icon("refresh");
$("#refresh").onclick = () => {
  cache.clear();
  route();
};
$("#jump").innerHTML = icon("search") + "<span>Open repository or PR</span><kbd>⌘ K</kbd>";
$("#jump").onclick = () => panel("jump");
$("#profile").onclick = () => panel("profiles");
$("#appearance").onclick = () => panel("themes");
function navigate(hash) {
  if (location.hash === "#" + hash || (!location.hash && !hash)) route();
  else location.hash = hash;
}
function panel(which) {
  closeMenu();
  const form = (placeholder, label) =>
    '<form><input autocomplete="off" aria-label="' +
    placeholder +
    '" placeholder="' +
    placeholder +
    '" maxlength="1024" required><button class="primary">' +
    label +
    '</button></form><p class="red" id="problem"></p>';
  const content = {
    themes:
      '<p>Choose a theme for this browser.</p><div class="themes">' +
      themes
        .map((t) =>
          action(
            "theme-" + t,
            '<span class="swatch ' + t + '"></span>' + t[0].toUpperCase() + t.slice(1),
            t === theme ? "active" : "",
          ),
        )
        .join("") +
      "</div>",
    profiles:
      "<p>Switch public workspaces on this device. Private repositories and publishing use your GitHub session on github.com.</p>" +
      [...new Set([profile, ...accounts])]
        .map((u) =>
          action(
            "user-" + u,
            avatar(u) + esc(u) + (u === profile ? icon("check", "push") : ""),
            "choice " + (u === profile ? "active" : ""),
          ),
        )
        .join("") +
      form("GitHub username", "Add profile") +
      external(GH + "login", "Sign in on GitHub"),
    jump:
      form("owner/repo or GitHub URL", "Open") +
      "<p>Enter an owner/repo, owner/repo#123 or a link to a pull request.</p>",
  };
  $("#panel").innerHTML =
    '<div class="titleline flex"><h2>' +
    { themes: "Appearance", profiles: "GitHub profiles", jump: "Quick open" }[which] +
    "</h2>" +
    action("close", icon("close"), "square") +
    "</div>" +
    content[which];
  dialog.showModal();
  dialog.querySelector("input")?.focus();
  const formEl = dialog.querySelector("form");
  if (!formEl) return;
  formEl.onsubmit = async (e) => {
    e.preventDefault();
    const v = formEl
      .querySelector("input")
      .value.trim()
      .replace(/^https?:\/\/github\.com\//i, "")
      .replace(/^@/, "")
      .replace(/\/$/, "");
    try {
      if (which === "profiles") {
        if (!valid(v)) throw Error("Enter a GitHub username.");
        const user = await api("users/" + v);
        if (dialog.open && formEl.isConnected) switchUser(user.login);
      } else {
        const m = v.match(/^([\w-]+\/[\w.-]+)(?:(?:#|\/pull\/)(\d+)(?:[/?#].*)?)?$/);
        if (!m || !repoOK(m[1])) throw Error("Enter a repository name or a pull request link.");
        dialog.close();
        navigate(m[1] + (m[2] ? "/pull/" + m[2] : ""));
      }
    } catch (err) {
      if (formEl.isConnected) $("#problem").textContent = err.message;
    }
  };
}
function switchUser(name) {
  if (!valid(name)) return;
  profile = name;
  accounts = [name, ...accounts.filter((x) => x.toLowerCase() !== name.toLowerCase())].slice(0, 24);
  save("profiles", accounts);
  dialog.close();
  navigate("");
}
dialog.onclick = (e) => {
  const a = e.target.closest("button")?.dataset.action;
  if (e.target === dialog || a === "close") dialog.close();
  if (a?.startsWith("theme-")) {
    theme = a.slice(6);
    save("theme", theme);
    paint();
    dialog.close();
  }
  if (a?.startsWith("user-")) switchUser(a.slice(5));
};
function title(name, buttons = "") {
  return (
    '<div class="flex titleline"><h1>' + esc(name) + '</h1><div class="actions">' + buttons + "</div></div>"
  );
}
function filters(placeholder, options) {
  return (
    '<div class="tools"><input id="filter" aria-label="' +
    placeholder +
    '" placeholder="' +
    placeholder +
    '"><select id="sort" aria-label="Filter or sort">' +
    options.map((t) => "<option>" + t + "</option>").join("") +
    '</select></div><div id="results"></div>'
  );
}
function showList(items, row, key, modify, path) {
  const filter = $("#filter"),
    sort = $("#sort"),
    target = $("#results"),
    id = epoch;
  let p = 1,
    last = items.length;
  function update() {
    const q = filter.value.trim().toLowerCase();
    const list = modify(
      items.filter((i) => key(i).toLowerCase().includes(q)),
      sort.selectedIndex,
    );
    target.innerHTML = list.map(row).join("") || '<p class="empty">No matches in this list.</p>';
    if (last === 50 && path) {
      target.insertAdjacentHTML("beforeend", '<div class="empty"><button>Load more</button></div>');
      target.querySelector("button").onclick = async (e) => {
        e.currentTarget.disabled = true;
        try {
          const result = await api(path + "&page=" + (p + 1));
          if (id !== epoch) return;
          const next = result.items || result;
          items.push(...next);
          p++;
          last = next.length;
          update();
        } catch (err) {
          if (id === epoch) {
            toast(err.message);
            update();
          }
        }
      };
    }
  }
  filter.oninput = sort.onchange = update;
  update();
}
const pill = (v, c = "") => '<span class="pill ' + c + '">' + esc(v) + "</span>";
function repoRow(r) {
  const lang = r.language || "";
  return (
    '<a class="row" href="#' +
    esc(r.full_name) +
    '"><span class="iconbox">' +
    icon("repo") +
    '</span><div class="main"><strong>' +
    esc(r.name) +
    '</strong><div class="cut">' +
    esc(r.description || r.full_name) +
    '</div></div><span class="stat language">' +
    (lang ? icon("code", "blue") + esc(lang) : "") +
    '</span><span class="stat stars">' +
    icon("star") +
    r.stargazers_count +
    '</span><span class="stat date">' +
    age(r.pushed_at) +
    "</span>" +
    icon("right", "muted") +
    "</a>"
  );
}
function prRow(p) {
  const r = p.repository_url?.split("/").slice(-2).join("/") || currentRepo;
  const state =
    p.merged_at || p.pull_request?.merged_at
      ? "Merged"
      : p.state === "closed"
        ? "Closed"
        : p.draft
          ? "Draft"
          : "Open";
  const c = { Open: "green", Closed: "red", Merged: "purple", Draft: "muted" }[state];
  return (
    '<a class="row" href="#' +
    esc(r) +
    "/pull/" +
    p.number +
    '">' +
    icon("pr", c) +
    '<div class="main"><strong>' +
    esc(p.title) +
    '</strong><div class="meta"><span>' +
    avatar(p.user.login) +
    esc(p.user.login) +
    "</span><span>" +
    esc(r) +
    " #" +
    p.number +
    "</span></div></div>" +
    pill(state, c) +
    '<span class="stat date">' +
    age(p.updated_at) +
    "</span>" +
    icon("right", "muted") +
    "</a>"
  );
}
function showPRs(items, path) {
  showList(
    items,
    prRow,
    (p) => p.title + " #" + p.number + " " + p.user.login,
    (v, n) => v.filter((p) => !n || p.state === (n === 1 ? "open" : "closed")),
    path,
  );
}
async function workspace(isPR) {
  const user = profile;
  const path = isPR
    ? "search/issues?q=type:pr+author:" + user + "&sort=updated&per_page=50"
    : "users/" + user + "/repos?sort=pushed&per_page=50";
  const data = await api(path),
    items = isPR ? data.items : data;
  page.innerHTML =
    '<div class="flex titleline"><div class="info">' +
    avatar(user) +
    "<div><h1>" +
    esc(user) +
    "</h1><small>Public GitHub profile</small></div></div>" +
    action("switch", icon("down") + "Switch profile") +
    '</div><div class="tabs"><a class="' +
    (!isPR ? "active" : "") +
    '" href="#">' +
    icon("repo") +
    'Repositories</a><a class="' +
    (isPR ? "active" : "") +
    '" href="#pulls">' +
    icon("pr") +
    "Pull requests</a></div>" +
    filters(
      isPR ? "Filter pull requests" : "Find a repository",
      isPR ? ["All states", "Open", "Closed"] : ["Recent", "Name", "Most stars", "Originals", "Forks"],
    );
  if (isPR) showPRs(items.slice(), path);
  else
    showList(
      items.slice(),
      repoRow,
      (r) => r.full_name + " " + r.language + " " + r.description,
      (v, n) =>
        n === 1
          ? v.sort((a, b) => a.name.localeCompare(b.name))
          : n === 2
            ? v.sort((a, b) => b.stargazers_count - a.stargazers_count)
            : n === 3
              ? v.filter((r) => !r.fork)
              : n === 4
                ? v.filter((r) => r.fork)
                : v,
      path,
    );
}
function routeTo(repo, ref, path = "") {
  return repo + "/code?" + new URLSearchParams({ ref, path });
}
function repoTop(r, pulls) {
  const base = "#" + r;
  return (
    title(r, external(GH + r + "/compare", "New PR", true)) +
    '<div class="tabs"><a href="' +
    base +
    '" class="' +
    (!pulls ? "active" : "") +
    '">' +
    icon("code") +
    'Code</a><a href="' +
    base +
    '/pulls" class="' +
    (pulls ? "active" : "") +
    '">' +
    icon("pr") +
    "Pull requests</a></div>"
  );
}
function lines(text, isDiff) {
  let old = 0,
    now = 1;
  const values = text.replace(/\r?\n$/, "").split(/\r?\n/);
  return values.map((t) => {
    if (!isDiff) return { t, now: now++, c: "" };
    const m = t.match(/^@@ -(\d+)(?:,\d+)? \+(\d+)/);
    if (m) {
      old = Number(m[1]);
      now = Number(m[2]);
      return { t, c: "hunk" };
    }
    if (t.startsWith("+")) return { t: t.slice(1), c: "add", now: now++ };
    if (t.startsWith("-")) return { t: t.slice(1), c: "del", old: old++ };
    if (t.startsWith(" ")) return { t: t.slice(1), old: old++, now: now++, c: "" };
    return { t, c: "hunk" };
  });
}
function highlight(text) {
  if (text.length > 1200) return esc(text);
  return text
    .split(
      /(\/\/.*|# .*|"(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*'|\b(?:const|async|function|fn|static|void|int|return|if|else|var|let|for|class|import|from|def|true|false|struct|pub|export|await|type|enum|new)\b)/g,
    )
    .map((v, i) =>
      i % 2
        ? '<span class="' +
          (/^(\/\/|#)/.test(v) ? "muted" : /^['"]/.test(v) ? "gold" : "purple") +
          '">' +
          esc(v) +
          "</span>"
        : esc(v),
    )
    .join("");
}
function viewer(el, source, meta) {
  const diff = !!meta.base,
    rows = lines(source, diff),
    index = data.size;
  let a = -1,
    b = -1,
    end = 0;
  el.innerHTML =
    '<div class="codehead flex"><strong>' +
    (diff ? "Select lines to copy" : esc(meta.path)) +
    "</strong>" +
    action("copy", icon("copy") + "Code") +
    action("permalink", icon("link") + "Link") +
    '</div><div class="viewer"><pre></pre></div>';
  const pre = el.querySelector("pre"),
    view = el.querySelector(".viewer");
  function render() {
    const start = end;
    end = Math.min(rows.length, end + 600);
    pre.insertAdjacentHTML(
      "beforeend",
      rows
        .slice(start, end)
        .map(
          ({ t, old, now, c }, i) =>
            '<span class="line ' +
            c +
            '" data-i="' +
            (start + i) +
            '">' +
            (diff ? '<span class="num">' + (old || "") + "</span>" : "") +
            '<span class="num">' +
            (now || "") +
            '</span><span class="source">' +
            (diff ? (c === "add" ? "+ " : c === "del" ? "- " : "  ") : "") +
            highlight(t) +
            "</span></span>",
        )
        .join(""),
    );
  }
  render();
  view.onscroll = () => {
    if (end < rows.length && view.scrollTop + view.clientHeight > view.scrollHeight - 400) render();
  };
  function select(i) {
    for (const entry of data.values()) if (entry.el !== el) entry.clear();
    b = i;
    const low = Math.min(a, b),
      high = Math.max(a, b);
    for (const row of pre.querySelectorAll(".chosen")) row.classList.remove("chosen");
    for (let j = low; j <= high; j++) pre.children[j]?.classList.add("chosen");
  }
  let dragging = false;
  pre.onpointerdown = (e) => {
    const row = e.target.closest(".line");
    if (!row || e.button !== 0) return;
    if (e.pointerType === "touch" && !e.target.closest(".num")) return;
    e.preventDefault();
    const i = +row.dataset.i;
    if (!e.shiftKey || a < 0) a = i;
    select(i);
    dragging = true;
  };
  pre.onpointerover = (e) => {
    if (!(e.buttons & 1)) dragging = false;
    const row = e.target.closest(".line");
    if (dragging && row && +row.dataset.i !== b) select(+row.dataset.i);
  };
  pre.onpointerup = () => (dragging = false);
  async function link() {
    if (a < 0) {
      if (diff) {
        toast("Select a line in the patch first");
        return;
      }
      return copy(GH + meta.repo + "/blob/" + meta.sha + "/" + pathURL(meta.path));
    }
    const part = rows.slice(Math.min(a, b), Math.max(a, b) + 1);
    const deleted = part.some((row) => !row.now),
      side = deleted ? "old" : "now";
    if (part.some((row) => !row[side])) return toast("Choose a contiguous range on one side of the diff.");
    const start = part[0][side],
      finish = part.at(-1)[side];
    let commit = meta.sha;
    if (deleted) {
      try {
        commit = (
          await api("repos/" + meta.repo + "/compare/" + meta.base + "..." + meta.sha + "?per_page=1")
        ).merge_base_commit.sha;
      } catch {
        return toast("Could not resolve the original commit.");
      }
    }
    return copy(
      GH +
        (deleted ? meta.repo : meta.headRepo || meta.repo) +
        "/blob/" +
        commit +
        "/" +
        pathURL(deleted ? meta.before || meta.path : meta.path) +
        "#L" +
        start +
        (finish === start ? "" : "-L" + finish),
    );
  }
  const code = () =>
    copy(
      a < 0
        ? source
        : rows
            .slice(Math.min(a, b), Math.max(a, b) + 1)
            .map((r) => r.t)
            .join("\n"),
    );
  el.querySelector("[data-action=copy]").onclick = code;
  el.querySelector("[data-action=permalink]").onclick = link;
  pre.oncontextmenu = (e) => {
    const row = e.target.closest(".line");
    if (!row) return;
    e.preventDefault();
    const i = +row.dataset.i;
    if (i < Math.min(a, b) || i > Math.max(a, b)) {
      a = i;
      select(i);
    }
    link();
  };
  data.set(index, {
    el,
    code,
    link,
    clear() {
      if (a >= 0) {
        a = b = -1;
        pre.querySelectorAll(".chosen").forEach((n) => n.classList.remove("chosen"));
      }
    },
  });
}
async function repository(r, view, params) {
  if (view === "pulls") {
    const path = "repos/" + r + "/pulls?state=all&sort=updated&per_page=50";
    const prs = await api(path);
    page.innerHTML = repoTop(r, true) + filters("Filter pull requests", ["All states", "Open", "Closed"]);
    showPRs(prs.slice(), path);
    return;
  }
  const ref = params.get("ref") || "HEAD",
    path = params.get("path") || "";
  if (path.split("/").some((v) => v === "." || v === "..")) throw Error("Invalid path.");
  const root = "repos/" + r;
  const commit = await api(root + "/commits/" + E(ref));
  const id = commit.sha,
    where = root + "/contents/" + pathURL(path) + "?ref=" + id;
  const items = await api(where);
  const crumbs = path
    ? '<a class="btn" href="#' +
      esc(routeTo(r, ref, path.split("/").slice(0, -1).join("/"))) +
      '">' +
      icon("back") +
      "Parent</a>"
    : "";
  page.innerHTML =
    repoTop(r, false) +
    '<div class="actions titleline">' +
    action("branches", icon("branch") + esc(ref === "HEAD" ? "Default branch" : ref) + icon("down")) +
    crumbs +
    '<span class="cut">' +
    esc(path) +
    '</span><span class="push muted">' +
    esc(id.slice(0, 8)) +
    '</span></div><div class="files" id="content"></div>';
  $("#page [data-action=branches]").onclick = async () => {
    const rev = epoch;
    try {
      const branches = await api(root + "/branches?per_page=100");
      if (rev !== epoch) return;
      $("#panel").innerHTML =
        '<div class="flex titleline"><h2>Switch branch</h2>' +
        action("close", icon("close"), "square") +
        '</div><form><input aria-label="Branch" placeholder="Branch or commit" required><button>Open</button></form>' +
        branches
          .map(
            (b) =>
              '<a class="choice" href="#' +
              esc(routeTo(r, b.name)) +
              '">' +
              icon("branch") +
              esc(b.name) +
              "</a>",
          )
          .join("");
      $("#panel form").onsubmit = (e) => {
        e.preventDefault();
        dialog.close();
        navigate(routeTo(r, $("#panel input").value.trim()));
      };
      dialog.showModal();
    } catch (err) {
      if (rev === epoch) toast(err.message);
    }
  };
  if (Array.isArray(items)) {
    $("#content").innerHTML =
      items
        .slice()
        .sort((a, b) => Number(b.type === "dir") - Number(a.type === "dir") || a.name.localeCompare(b.name))
        .map(
          (item) =>
            '<a class="row" href="#' +
            esc(routeTo(r, ref, item.path)) +
            '">' +
            (item.type === "dir" ? icon("folder", "blue") : icon("file", "muted")) +
            '<span class="cut">' +
            esc(item.name) +
            '</span><span class="push muted">' +
            (item.type === "dir" ? icon("right") : Math.ceil(item.size / 1024) + " KB") +
            "</span></a>",
        )
        .join("") || '<div class="empty">Empty directory</div>';
  } else {
    const link = GH + r + "/blob/" + id + "/" + pathURL(path);
    if (items.size > 2000000 || items.type !== "file") {
      $("#content").innerHTML =
        '<div class="empty">Preview unavailable. ' + external(link, "Open on GitHub") + "</div>";
      return;
    }
    const source =
      items.encoding === "base64"
        ? new TextDecoder().decode(Uint8Array.from(atob(items.content), (v) => v.charCodeAt(0)))
        : await api(where + "&raw=1", undefined, true);
    if (source.includes("\0"))
      $("#content").innerHTML =
        '<div class="empty">Binary file. ' + external(link, "Open on GitHub") + "</div>";
    else viewer($("#content"), source, { repo: r, path, sha: id });
  }
}
async function review(r, n) {
  const path = "repos/" + r + "/pulls/" + n,
    link = GH + r + "/pull/" + n;
  const [pr, files] = await Promise.all([api(path), api(path + "/files?per_page=100")]);
  page.innerHTML =
    '<div class="flex titleline"><a href="#' +
    r +
    '/pulls" class="btn">' +
    icon("back") +
    'Pull requests</a><span class="spacer"></span>' +
    action("prlink", icon("link") + "PR link") +
    external(link + "/files", "Review on GitHub", true) +
    "</div><h1>" +
    esc(pr.title) +
    ' <span class="muted">#' +
    n +
    '</span></h1><br><div class="meta">' +
    pill(pr.merged ? "Merged" : pr.state, pr.merged ? "purple" : pr.state === "open" ? "green" : "red") +
    avatar(pr.user.login) +
    esc(pr.user.login) +
    '<span class="cut">' +
    esc(pr.head.label) +
    " → " +
    esc(pr.base.ref) +
    '</span><b class="green">+' +
    pr.additions +
    '</b><b class="red">−' +
    pr.deletions +
    '</b></div><div class="tabs">' +
    action("changes", icon("code") + "Files changed " + pr.changed_files, "active") +
    action("discussion", icon("chat") + "Discussion") +
    '</div><div id="patches"></div><div id="discussion" hidden></div>';
  $("[data-action=prlink]").onclick = () => copy(link);
  const target = $("#patches");
  let next = 2,
    shown = 0;
  function append(list) {
    for (const file of list) {
      const detail = document.createElement("details");
      detail.className = "files";
      detail.innerHTML =
        "<summary>" +
        icon("right") +
        '<span class="cut">' +
        esc(file.filename) +
        '</span><b class="green push">+' +
        file.additions +
        '</b><b class="red">−' +
        file.deletions +
        "</b></summary><div></div>";
      target.append(detail);
      detail.ontoggle = () => {
        const slot = detail.querySelector("div");
        if (!detail.open || slot.childNodes.length || !detail.isConnected) return;
        if (!file.patch) slot.innerHTML = '<p class="empty">No text patch available.</p>';
        else
          viewer(slot, file.patch, {
            repo: r,
            headRepo: pr.head.repo?.full_name,
            path: file.filename,
            before: file.previous_filename,
            sha: pr.head.sha,
            base: pr.base.sha,
          });
      };
      if (shown++ === 0) detail.open = true;
    }
    if (shown < pr.changed_files && list.length) {
      const button = document.createElement("button");
      button.textContent = "More changed files";
      target.append(button);
      button.onclick = async () => {
        button.disabled = true;
        try {
          const more = await api(path + "/files?per_page=100&page=" + next);
          next++;
          button.remove();
          append(more);
        } catch (e) {
          button.disabled = false;
          toast(e.message);
        }
      };
    }
  }
  append(files);
  const talk = $("#discussion"),
    a = $("[data-action=changes]"),
    b = $("[data-action=discussion]");
  function tab(isTalk) {
    talk.hidden = !isTalk;
    target.hidden = isTalk;
    a.classList.toggle("active", !isTalk);
    b.classList.toggle("active", isTalk);
  }
  a.onclick = () => tab(false);
  b.onclick = async () => {
    tab(true);
    if (talk.childNodes.length) return;
    const item = (c) =>
      '<article class="thread"><div class="meta">' +
      avatar(c.user?.login || "ghost") +
      "<b>" +
      esc(c.user?.login || "ghost") +
      "</b>" +
      esc(c.path || c.state || "") +
      "</div><p>" +
      esc(c.body || "") +
      "</p></article>";
    talk.innerHTML = item(pr);
    try {
      const comments = await Promise.all([
        api("repos/" + r + "/issues/" + n + "/comments?per_page=100"),
        api(path + "/reviews?per_page=100"),
        api(path + "/comments?per_page=100"),
      ]);
      talk.insertAdjacentHTML(
        "beforeend",
        comments
          .flat()
          .sort(
            (a, b) => Date.parse(a.created_at || a.submitted_at) - Date.parse(b.created_at || b.submitted_at),
          )
          .map(item)
          .join("") + external(link, "Full discussion on GitHub"),
      );
    } catch {
      talk.insertAdjacentHTML("beforeend", external(link, "Continue on GitHub"));
    }
  };
}
async function route() {
  controller?.abort();
  controller = new AbortController();
  const current = ++epoch;
  dialog.close();
  closeMenu();
  data.clear();
  scrollTo(0, 0);
  const [slug, query] = location.hash.slice(1).split("?"),
    [owner, repo, view, n] = slug.split("/");
  const r = owner + "/" + repo;
  const inRepo = !!repo && repoOK(r);
  currentRepo = inRepo ? r : "";
  if (inRepo) {
    recent = [r, ...recent.filter((x) => x !== r)].slice(0, 8);
    save("recent", recent);
  }
  sidebar(slug);
  const name = inRepo ? r : profile;
  homePath = GH + name + (inRepo && view === "pull" && /^\d+$/.test(n) ? "/pull/" + n : "");
  document.title = name + " · QuickGit";
  $("#crumb").innerHTML = inRepo
    ? icon("repo") + '<a class="cut" href="#' + esc(r) + '">' + esc(r) + "</a>"
    : icon(slug ? "pr" : "repo") + (slug ? "Pull requests" : "Repositories");
  page.innerHTML = '<p class="empty loading">Loading ' + esc(name) + "…</p>";
  try {
    if (!slug || slug === "pulls") await workspace(!!slug);
    else if (inRepo && view === "pull" && /^\d+$/.test(n)) await review(r, n);
    else if (inRepo) await repository(r, view, new URLSearchParams(query));
    else throw Error("Invalid repository link.");
  } catch (e) {
    if (current !== epoch) return;
    page.innerHTML =
      '<div class="empty"><p>' +
      esc(e.message) +
      "</p>" +
      action("retry", "Try again") +
      external(homePath, "Open GitHub") +
      "</div>";
  }
}
page.onclick = (e) => {
  const id = e.target.closest("button")?.dataset.action;
  if (id === "switch") panel("profiles");
  if (id === "retry") route();
};
document.addEventListener("keydown", (e) => {
  if (e.key === "Escape") closeMenu();
  if (dialog.open || !(e.metaKey || e.ctrlKey)) return;
  const key = e.key.toLowerCase();
  if (key === "k" || key === ",") {
    e.preventDefault();
    panel(key === "k" ? "jump" : "themes");
  }
  if (key === "f" && $("#filter")) {
    e.preventDefault();
    $("#filter").focus();
  }
  if (key === "c" && !getSelection().toString()) {
    const viewer = [...data.values()]
      .reverse()
      .find((v) => v.el.querySelector(".chosen")?.getClientRects().length);
    if (viewer) {
      e.preventDefault();
      if (e.shiftKey) viewer.link();
      else viewer.code();
    }
  }
});
addEventListener("hashchange", route);
route();
