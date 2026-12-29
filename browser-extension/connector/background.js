import {query, activate} from "./search.mjs";

const browser = navigator.userAgent.includes("Edg/") ? "msedge" : "chrome";
let port;
let version = "";
let hostVersion = "";
let issue = "";
let permissionRevision = 0;
let attempt = 0;

async function hello() {
    const current = port;
    const revision = ++permissionRevision;
    const {permissions} = await chrome.permissions.getAll();
    if (current && current === port && revision === permissionRevision) {
        current.postMessage({type: "hello", browser, confirmActivation: true, history: permissions.includes("history"),
                             bookmarks: permissions.includes("bookmarks")});
    }
}

function connect() {
    if (port) return;
    const client = chrome.runtime.connectNative("org.actionpanel.browser");
    port = client;
    hostVersion = "";
    issue = "";
    const watchdog = setTimeout(() => {
        if (port !== client || version) return;
        client.disconnect();
        disconnected("timeout");
    }, 5000);
    function disconnected(reason) {
        clearTimeout(watchdog);
        if (port !== client) return;
        issue = reason;
        port = undefined;
        version = "";
        if (++attempt < 4) setTimeout(connect, attempt * 2500);
    }
    client.onMessage.addListener(async message => {
        if (client !== port) return;
        if (message.type === "hostReady") {
            hostVersion = message.version;
        } else if (message.type === "connected") {
            clearTimeout(watchdog);
            version = message.version;
            attempt = 0;
        } else if (message.type === "search") {
            const revision = permissionRevision;
            const reply = await query(chrome, message);
            if (client === port && revision === permissionRevision) client.postMessage(reply);
        } else if (message.type === "activate") {
            const ok = await activate(chrome, message);
            if (client !== port) return;
            if (message.request) client.postMessage({type: "activationResult", request: message.request, ok});
            else if (!ok) client.postMessage({type: "activationFailed"});
        }
    });
    client.onDisconnect.addListener(() => {
        const detail = chrome.runtime.lastError?.message || "";
        disconnected(hostVersion ? "desktop" : /not found|not registered/i.test(detail) ? "register" : "host");
    });
    hello();
}

chrome.runtime.onMessage.addListener((request, sender, respond) => {
    if (sender.id !== chrome.runtime.id || request.type !== "status") return;
    if (!port && request.refresh) connect();
    respond({browser, hostVersion, version, issue, pending: Boolean(port && !version)});
});
chrome.permissions.onAdded.addListener(hello);
chrome.permissions.onRemoved.addListener(hello);
chrome.alarms.onAlarm.addListener(alarm => {
    if (alarm.name === "connect") connect();
});
chrome.alarms.create("connect", {periodInMinutes: 1});
connect();
