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
    const append = (rows, source) => {
        for (const row of rows.filter(matches).slice(0, 24)) {
            const hit = {source, url: row.url, title: (row.title || row.url).slice(0, 512)};
            if (source === "browserTabs") hit.tab = row.id;
            if (row.folder) hit.folder = row.folder.slice(0, 512);
            answer.items.push(hit);
        }
    };
    if (sources.has("browserTabs")) {
        const tabs = await api.tabs.query({windowType: "normal"}).catch(() => []);
        append(tabs.filter(tab => !tab.incognito && tab.id >= 0), "browserTabs");
    }
    if (sources.has("browserHistory") && await granted("history")) {
        try {
            append(await api.history.search({text, startTime: 0, maxResults: 64}), "browserHistory");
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
            append(rows, "bookmarks");
            answer.bookmarkSearch = true;
        } catch { /* Keep the desktop fallback available. */ }
    }
    const encoder = new TextEncoder();
    while (answer.items.length && encoder.encode(JSON.stringify(answer)).length > 480 * 1024)
        answer.items.pop();
    return answer;
}

export async function activate(api, message) {
    if (!Number.isInteger(message.tab) || !safe(message.url)) return false;
    try {
        const target = await api.tabs.get(message.tab);
        if (target.incognito || target.url !== message.url) return false;
        const active = await api.tabs.update(target.id, {active: true});
        if (!active?.active || active.incognito || active.url !== message.url) return false;
        await api.windows.update(active.windowId, {focused: true});
        const current = await api.tabs.get(message.tab);
        return current.active === true && !current.incognito && current.url === message.url;
    } catch {
        return false;
    }
}
