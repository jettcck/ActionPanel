import {query, activate} from "./search.mjs";

const browser = navigator.userAgent.includes("Edg/") ? "msedge" : "chrome";
let port;
let version = "";
let attempt = 0;

async function hello() {
    const current = port;
    const {permissions} = await chrome.permissions.getAll();
    if (current && current === port) {
        current.postMessage({type: "hello", browser, history: permissions.includes("history"),
                             bookmarks: permissions.includes("bookmarks")});
    }
}

function connect() {
    if (port) return;
    const client = chrome.runtime.connectNative("org.actionpanel.browser");
    port = client;
    client.onMessage.addListener(async message => {
        if (client !== port) return;
        if (message.type === "connected") {
            version = message.version;
            attempt = 0;
        } else if (message.type === "search") {
            const reply = await query(chrome, message);
            if (client === port) client.postMessage(reply);
        } else if (message.type === "activate") {
            if (!await activate(chrome, message) && client === port)
                client.postMessage({type: "activationFailed"});
        }
    });
    client.onDisconnect.addListener(() => {
        void chrome.runtime.lastError;
        if (port !== client) return;
        port = undefined;
        version = "";
        if (++attempt < 4) setTimeout(connect, attempt * 2500);
    });
    hello();
}

chrome.runtime.onMessage.addListener((request, sender, respond) => {
    if (sender.id !== chrome.runtime.id || request.type !== "status") return;
    if (!port && request.refresh) connect();
    respond({browser, version, pending: Boolean(port)});
});
chrome.permissions.onAdded.addListener(hello);
chrome.permissions.onRemoved.addListener(hello);
chrome.alarms.onAlarm.addListener(alarm => {
    if (alarm.name === "connect") connect();
});
chrome.alarms.create("connect", {periodInMinutes: 1});
connect();
