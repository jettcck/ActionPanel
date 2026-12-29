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
        if (latin && (titleKey ??= initials(title)).includes(term)) rank += 1;
        else if (url.includes(term)) rank += 2;
        else if (folder.includes(term) || (latin && (folderKey ??= initials(folder)).includes(term)))
            rank += 3;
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
