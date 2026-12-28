const element = id => document.getElementById(id);
const optional = ["bookmarks", "history"];
const tips = {
    register: "未找到消息程序，请在解压目录运行 browser-extension 下的 register.ps1。",
    host: "消息程序启动失败，请检查注册路径并重新加载扩展。",
    desktop: "消息程序已启动过，请打开同一目录的 ActionPanel，点击重新连接。",
    timeout: "连接超时，请检查桌面端是否运行并重新连接。",
    worker: "扩展未响应，请重新加载扩展。"
};
element("extension").textContent = chrome.runtime.getManifest().version;
let latest = 0;
async function status(refresh = false) {
    const request = ++latest;
    const state = await chrome.runtime.sendMessage({type: "status", refresh}).catch(() => null);
    if (request !== latest) return;
    const {browser, hostVersion, version, issue, pending} = state || {issue: "worker"};
    element("browser").textContent = !browser ? "未知" : browser === "msedge" ? "Edge" : "Chrome";
    function connection(id, online, number) {
        const label = element(id);
        label.textContent = online ? "已连接" : pending ? "连接中" : "未连接";
        label.classList.toggle("online", online);
        element(id + "Version").textContent = number || (online ? "版本未知" : "");
    }
    connection("host", Boolean(version || (pending && hostVersion)), hostVersion);
    connection("app", Boolean(version), version);
    element("tip").textContent = tips[issue] || "";
    element("tip").hidden = !tips[issue];
    element("retry").disabled = Boolean(pending || version);
}

let busy = false;
let revision = 0;
async function syncPermissions() {
    const current = ++revision;
    const {permissions} = await chrome.permissions.getAll();
    if (current !== revision) return;
    for (const name of optional) {
        element(name).checked = permissions.includes(name);
        element(name).disabled = busy;
    }
    element("allow").disabled = busy || optional.every(name => permissions.includes(name));
    element("deny").disabled = busy || !optional.some(name => permissions.includes(name));
}
async function change(permissions, enable) {
    if (busy) return;
    busy = true;
    const error = element("error");
    error.hidden = true;
    for (const id of [...optional, "allow", "deny"]) element(id).disabled = true;
    try {
        const changed = enable ? await chrome.permissions.request({permissions})
                               : await chrome.permissions.remove({permissions});
        if (!changed) {
            error.textContent = enable ? "未获得授权，已按实际权限显示。" : "权限未更改。";
            error.hidden = false;
        }
    } catch {
        error.textContent = "权限更新失败，请检查浏览器设置。";
        error.hidden = false;
    } finally {
        busy = false;
        await syncPermissions();
    }
}
for (const name of optional)
    element(name).addEventListener("change", () => change([name], element(name).checked));
element("allow").addEventListener("click", () => change(optional, true));
element("deny").addEventListener("click", () => change(optional, false));
element("retry").addEventListener("click", () => status(true));
chrome.permissions.onAdded.addListener(syncPermissions);
chrome.permissions.onRemoved.addListener(syncPermissions);
syncPermissions();
status(true);
setInterval(() => status(), 1000);
