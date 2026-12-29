import groups from "./pinyindata.mjs";
import phrases from "./pinyinphrases.mjs";

const paired = [new Map(), new Map()];
for (const [word, index, key] of phrases) paired[index].set(word, key);

const safe = url => {
    if (typeof url !== "string" || url.length > 4096) return false;
    try {
        const site = new URL(url);
        return ["https:", "http:"].includes(site.protocol) && !site.username && !site.password;
    } catch {
        return false;
    }
};

// Build the same GB2312 Level-1 index as src/pinyinsearch.cpp once per worker.
// TextDecoder is built into Chromium. No browsing data enters this table.
let letters;
function initialTable() {
    if (letters) return letters;
    const starts = [0xb0a1, 0xb0c5, 0xb2c1, 0xb4ee, 0xb6ea, 0xb7a2, 0xb8c1, 0xb9fe,
        0xbbf7, 0xbfa6, 0xc0ac, 0xc2e8, 0xc4c3, 0xc5b6, 0xc5be, 0xc6da, 0xc8bb,
        0xc8f6, 0xcbfa, 0xcdda, 0xcef4, 0xd1b9, 0xd4d1];
    const codes = [];
    let group = 0;
    const values = [];
    for (let high = 0xb0; high <= 0xd7; ++high) {
        for (let low = 0xa1; low <= 0xfe; ++low) {
            const code = high * 256 + low;
            if (code > 0xd7f9) break;
            if (code === starts[group + 1]) ++group;
            codes.push(high, low);
            values.push("abcdefghjklmnopqrstwxyz"[group]);
        }
    }
    const chars = new TextDecoder("gbk").decode(Uint8Array.from(codes));
    letters = new Map([["浏", "l"], ["亍", "y"]]);
    for (let i = 0; i < chars.length; ++i) letters.set(chars[i], values[i]);
    return letters;
}

function initials(value) {
    if (!/[\u4e00-\u9fff]/.test(value)) return "";
    const table = initialTable();
    let result = "";
    for (const ch of value) result += /[a-z0-9]/.test(ch) ? ch : table.get(ch) || "";
    return result;
}

// The generated lookup shares Unicode source data with src/pinyindata.inc.
let readings;
function mixedPinyin(value, term) {
    if (!/[\u3400-\u9fff]/.test(value) || term.length > value.length * 6) return false;
    if (!readings) {
        readings = new Map();
        for (const [key, chars] of groups)
            for (const ch of chars) readings.set(ch, key);
    }
    // Iterate backwards over the active offsets so a character can consume
    // either its initial or its full syllable, never both in one path.
    const active = new Uint8Array(term.length + 1);
    let last = 0;
    for (let i = 0; i < value.length; ++i) {
        const ch = value[i];
        const py = readings.get(ch) || (/[a-z0-9\u3400-\u9fff]/.test(ch) ? ch : "");
        if (!py) {
            if (/[\p{L}\p{N}]/u.test(ch)) {
                active.fill(0, 0, last + 1);
                last = 0;
            }
            continue;
        }
        const extra = ch.charCodeAt(0) < 0x3400 ? "" :
            (i && paired[1].get(value.slice(i-1, i+1))) || paired[0].get(value.slice(i, i+2)) || "";
        if (!last && term[0] !== ch && term[0] !== py[0] && term[0] !== extra[0]) continue;
        active[0] = 1;
        const bound = last;
        last = 0;
        for (let j = bound; j >= 0; --j) {
            if (!active[j]) continue;
            active[j] = 0;
            if (term[j] !== ch && term[j] !== py[0] && term[j] !== extra[0]) continue;
            active[j + 1] = 1;
            last = Math.max(last, j + 1);
            if (py.length > 1 && term.startsWith(py, j)) {
                active[j + py.length] = 1;
                last = Math.max(last, j + py.length);
            }
            if (extra.length > 1 && term.startsWith(extra, j)) {
                active[j + extra.length] = 1;
                last = Math.max(last, j + extra.length);
            }
        }
        if (last === term.length) return true;
    }
    return false;
}

function ordered(value, term) {
    let next = 0;
    for (const char of term) {
        const pos = value.indexOf(char, next);
        if (pos === -1) return false;
        next = pos + char.length;
    }
    return true;
}

// Sum per-word penalties so a common URL token cannot hide stronger title matches.
function relevance(row, terms, fuzzy) {
    const title = (row.title || "").toLowerCase();
    const folder = (row.folder || "").toLowerCase();
    const url = row.url.toLowerCase();
    let titleKey, folderKey;
    let rank = 0;
    for (const term of terms) {
        if (title.includes(term)) continue;
        const latin = /^[a-z0-9]+$/.test(term);
        const phonetic = latin || /^[a-z0-9\u3400-\u9fff]+$/.test(term);
        if ((latin && (titleKey ??= initials(title)).includes(term)) ||
            (phonetic && mixedPinyin(title, term))) rank += 1;
        else if (url.includes(term)) rank += 2;
        else if (folder.includes(term) || (latin && (folderKey ??= initials(folder)).includes(term)) ||
            (phonetic && mixedPinyin(folder, term))) rank += 3;
        else if (fuzzy && (ordered(title, term) || ordered(url, term))) rank += 4;
        else return -1;
    }
    return rank;
}

function* bookmarks(nodes, folder = "") {
    for (const node of nodes) {
        if (node.url) yield {title: node.title, url: node.url, folder};
        else yield* bookmarks(node.children || [], [folder, node.title].filter(Boolean).join(" / "));
    }
}

// Only ask Chromium's extension-local endpoint. Do not dereference a
// tab's favIconUrl or pass encoded page content to the desktop decoder.
async function sitePixels(api, page, signal) {
    const local = new URL(api.runtime.getURL("/_favicon/"));
    if (local.protocol !== "chrome-extension:" || local.hostname !== api.runtime.id) return "";
    local.searchParams.set("pageUrl", page);
    local.searchParams.set("size", "32");
    const response = await fetch(local.href, {signal, redirect: "error"});
    if (!response.ok) return "";
    const blob = await response.blob();
    if (blob.size > 65536 || signal.aborted) return "";
    const image = await createImageBitmap(blob, {resizeWidth:32, resizeHeight:32});
    try {
        if (signal.aborted) return "";
        const ctx = new OffscreenCanvas(32, 32).getContext("2d");
        ctx.drawImage(image, 0, 0, 32, 32);
        const rgba = ctx.getImageData(0, 0, 32, 32).data;
        if (!rgba.some((value, i) => (i & 3) === 3 && value > 0)) return "";
        return btoa(String.fromCharCode(...rgba));
    } finally {
        image.close();
    }
}

async function addSiteIcons(api, answer, remaining) {
    const cost = 5464 + ',"iconPixels":""'.length;
    if (remaining < cost || !answer.items.length || !api.runtime?.getURL) return;
    const pages = [...new Set(answer.items.map(row => row.url))].slice(0, Math.min(24, Math.floor(remaining / cost)));
    const images = new Map();
    const stop = new AbortController();
    let timer;
    const expired = new Promise(resolve => {
        timer = setTimeout(() => { stop.abort(); resolve(); }, 180);
    });
    try {
        const jobs = pages.map(async page => {
            try {
                const value = await sitePixels(api, page, stop.signal);
                if (value && !stop.signal.aborted) images.set(page, value);
            } catch { /* A missing icon must not suppress text results. */ }
        });
        await Promise.race([Promise.all(jobs), expired]);
    } finally {
        clearTimeout(timer);
    }
    for (const row of answer.items) {
        if (remaining < cost) break;
        if (!images.has(row.url)) continue;
        row.iconPixels = images.get(row.url);
        remaining -= cost;
    }
}

export async function query(api, message) {
    const answer = {type: "results", request: message.request, items: [], bookmarkSearch: false};
    const text = message.text.trim();
    const terms = text.toLowerCase().split(/\s+/);
    const sources = new Set(message.sources);
    const granted = name => api.permissions.contains({permissions: [name]});
    const append = (rows, source, accept = () => true, native = false) => {
        // Old desktop releases reject packets with more than 96 rows in total.
        const limit = source === "browserHistory" && message.historyLimit === 100 ? 100 : 24;
        const buckets = new Map();
        for (const row of rows) {
            if (!safe(row.url) || !accept(row)) continue;
            const rank = native ? 0 : relevance(row, terms, source === "browserHistory");
            if (rank < 0) continue;
            if (!buckets.has(rank)) buckets.set(rank, []);
            const bucket = buckets.get(rank);
            if (bucket.length < limit) bucket.push(row);
            if (rank === 0 && bucket.length === limit) break;
        }
        const ranked = [...buckets.keys()].sort((a, b) => a - b).flatMap(rank => buckets.get(rank));
        for (const row of ranked.slice(0, limit)) {
            const hit = {source, url: row.url, title: (row.title || row.url).slice(0, 512)};
            if (source === "browserTabs") hit.tab = row.id;
            if (source === "browserHistory" && Number.isFinite(row.lastVisitTime) &&
                row.lastVisitTime >= 1 && row.lastVisitTime < 253402300800000)
                hit.lastVisitTime = Math.trunc(row.lastVisitTime);
            if (row.folder) hit.folder = row.folder.slice(0, 512);
            answer.items.push(hit);
        }
    };
    if (sources.has("browserTabs")) {
        const tabs = await api.tabs.query({windowType: "normal"}).catch(() => []);
        append(tabs.filter(tab => !tab.incognito && tab.id >= 0 &&
            (!tab.pendingUrl || tab.pendingUrl === tab.url)), "browserTabs");
    }
    if (sources.has("browserHistory") && await granted("history")) {
        try {
            const full = Number.isInteger(message.historyDays) && message.historyDays > 0;
            const days = full ? message.historyDays : 4;
            const startTime = Math.max(0, Date.now() - days * 86400000);
            const blocked = new Set();
            for (const part of message.excludedDomains || []) {
                if (typeof part !== "string" || !part.trim()) continue;
                const fragment = part.trim().toLowerCase();
                blocked.add(fragment);
                if (/[^\x00-\x7f]/.test(fragment)) {
                    try { blocked.add(new URL("https://" + fragment).hostname); } catch { /* Partial label. */ }
                }
            }
            const candidates = await api.history.search({text: full ? text : "", startTime, maxResults: 1000});
            const stillAllowed = await granted("history");
            if (stillAllowed) append(candidates, "browserHistory", row => {
                if (row.lastVisitTime < startTime) return false;
                const host = new URL(row.url).hostname.toLowerCase();
                for (const domain of blocked) if (host.includes(domain)) return false;
                return true;
            }, full);
        } catch { /* Permission may have been revoked while searching. */ }
    }
    if (sources.has("bookmarks") && await granted("bookmarks")) {
        try {
            const roots = await api.bookmarks.getTree();
            if (await granted("bookmarks")) {
                append(bookmarks(roots), "bookmarks");
                answer.bookmarkSearch = true;
            }
        } catch { /* Keep the desktop fallback available. */ }
    }
    const encoder = new TextEncoder();
    // Do not let a batch of very long history URLs crowd out the other sources.
    const budget = 480 * 1024;
    const sizes = answer.items.map(row => encoder.encode(JSON.stringify(row)).length + 1);
    let remaining = budget - encoder.encode(JSON.stringify({...answer, items: []})).length;
    const keep = new Set();
    for (const history of [false, true]) {
        for (const [i, row] of answer.items.entries()) {
            if ((row.source === "browserHistory") !== history || sizes[i] > remaining) continue;
            remaining -= sizes[i];
            keep.add(i);
        }
    }
    answer.items = answer.items.filter((_, i) => keep.has(i));
    if (message.siteIcons === true) await addSiteIcons(api, answer, remaining);
    return answer;
}

export async function activate(api, message) {
    if (!Number.isInteger(message.tab) || message.tab < 0 || !safe(message.url)) return false;
    const same = tab => tab?.id === message.tab && !tab.incognito && tab.url === message.url &&
        (!tab.pendingUrl || tab.pendingUrl === message.url);
    try {
        const target = await api.tabs.get(message.tab);
        if (!same(target)) return false;
        const active = await api.tabs.update(target.id, {active: true});
        if (!same(active) || !active.active) return false;
        await api.windows.update(active.windowId, {focused: true});
        const current = await api.tabs.get(message.tab);
        return same(current) && current.active === true && current.windowId === active.windowId;
    } catch {
        return false;
    }
}
