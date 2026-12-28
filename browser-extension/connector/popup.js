const element = id => document.getElementById(id);
async function status(refresh = false) {
    const state = await chrome.runtime.sendMessage({type: "status", refresh});
    element("browser").textContent = state.browser === "msedge" ? "Edge" : "Chrome";
    element("host").textContent = state.version ? "已连接" : state.pending ? "连接中" : "未连接";
    element("app").textContent = state.version ? "已连接  " + state.version : "未连接";
    for (const id of ["host", "app"]) element(id).classList.toggle("online", Boolean(state.version));
    element("tip").hidden = Boolean(state.version);
}
for (const name of ["bookmarks", "history"]) {
    const input = element(name);
    const spec = {permissions: [name]};
    const sync = async () => { input.checked = await chrome.permissions.contains(spec); };
    input.addEventListener("change", async () => {
        try {
            if (input.checked) await chrome.permissions.request(spec);
            else await chrome.permissions.remove(spec);
        } finally {
            await sync();
        }
    });
    sync();
}
element("retry").addEventListener("click", () => status(true));
status(true);
setInterval(() => status(), 1000);
