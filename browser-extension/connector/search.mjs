const safe = url => {
    if (typeof url !== "string" || url.length > 4096) return false;
    try {
        const site = new URL(url);
        return ["https:", "http:"].includes(site.protocol) && !site.username && !site.password;
    } catch {
        return false;
    }
};

export async function query(api, message) {
    const answer = {type: "results", request: message.request, items: [], bookmarkSearch: false};
    const text = message.text.trim();
    const terms = text.toLowerCase().split(/\s+/);
    const sources = new Set(message.sources);
    const matches = row => {
        const value = [row.title, row.url, row.folder].join(" ").toLowerCase();
        return safe(row.url) && terms.every(part => value.includes(part));
    };
    const granted = name => api.permissions.contains({permissions: [name]});
    const append = (rows, source, accept = matches) => {
        let count = 0;
        for (const row of rows) {
            if (!accept(row)) continue;
            const hit = {source, url: row.url, title: (row.title || row.url).slice(0, 512)};
            if (source === "browserTabs") hit.tab = row.id;
            if (row.folder) hit.folder = row.folder.slice(0, 512);
            answer.items.push(hit);
            if (++count === 24) break;
        }
    };
    if (sources.has("browserTabs")) {
        const tabs = await api.tabs.query({windowType: "normal"}).catch(() => []);
        append(tabs.filter(tab => !tab.incognito && tab.id >= 0), "browserTabs");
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
            const ordered = (value, term) => {
                let next = 0;
                for (const char of term) {
                    const pos = value.indexOf(char, next);
                    if (pos === -1) return false;
                    next = pos + char.length;
                }
                return true;
            };
            if (stillAllowed) append(candidates, "browserHistory", row => {
                if (!safe(row.url) || row.lastVisitTime < startTime) return false;
                const host = new URL(row.url).hostname.toLowerCase();
                for (const domain of blocked) if (host.includes(domain)) return false;
                if (full) return true;
                const title = (row.title || "").toLowerCase();
                const url = row.url.toLowerCase();
                return terms.every(term => ordered(title, term) || ordered(url, term));
            });
        } catch { /* Permission may have been revoked while searching. */ }
    }
    if (sources.has("bookmarks") && await granted("bookmarks")) {
        try {
            const roots = await api.bookmarks.getTree();
            const rows = [];
            const visit = (node, folder) => {
                if (rows.length >= 24) return;
                if (node.url) {
                    const hit = {title: node.title, url: node.url, folder};
                    if (matches(hit)) rows.push(hit);
                } else {
                    const next = [folder, node.title].filter(Boolean).join(" / ");
                    for (const child of node.children || []) visit(child, next);
                }
            };
            for (const root of roots) visit(root, "");
            if (await granted("bookmarks")) {
                append(rows, "bookmarks");
                answer.bookmarkSearch = true;
            }
        } catch { /* Keep the desktop fallback available. */ }
    }
    const encoder = new TextEncoder();
    while (answer.items.length && encoder.encode(JSON.stringify(answer)).length > 480 * 1024)
        answer.items.pop();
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
