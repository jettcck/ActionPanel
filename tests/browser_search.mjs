import assert from "node:assert/strict";
import {createHash} from "node:crypto";
import {readFile} from "node:fs/promises";
import {query, activate} from "../browser-extension/connector/search.mjs";

const manifest = JSON.parse(await readFile(new URL("../browser-extension/connector/manifest.json",import.meta.url)));
const id = [...createHash("sha256").update(Buffer.from(manifest.key,"base64")).digest("hex").slice(0,32)]
    .map(hex => String.fromCharCode(97+parseInt(hex,16))).join("");
assert.equal(id, "odkdbapimmjcmddkdkkfpidajefeebhl");
assert.deepEqual(manifest.optional_permissions,["history","bookmarks"]);
const granted = new Set();
const log = [];
const tab = {title:"示例 标签",url:"https://example.org/page",windowId:9,id:7};
const api = {
    permissions:{contains:async ({permissions})=>granted.has(permissions[0])},
    tabs:{
        query:async()=>[tab,{...tab,incognito:true},{...tab,url:"file:///d:/demo"},{...tab,url:"javascript:alert(1)"}],
        get:async()=>({...tab,active:true}),
        update:async (id,changes)=>{log.push({id,...changes});return {...tab,active:true};}
    },
    windows:{update:async (window,changes)=>log.push({window,...changes})},
    history:{search:async ({text})=>{log.push(text);return [{...tab,title:"示例 历史"}];}},
    bookmarks:{getTree:async()=>[{title:"资料",children:[{...tab,title:"示例 书签"}]}]}
};
const sources=["browserTabs","bookmarks","browserHistory"];
const search=text=>query(api,{text,sources,request:"9"});
assert.equal((await search("示例")).items.length,1);
assert.deepEqual(log,[]);
granted.add("history");
granted.add("bookmarks");
const reply=await search("示例");
assert.equal(reply.items.length,3);
assert.equal(reply.request,"9");
assert.equal(reply.bookmarkSearch,true);
assert.equal(reply.items.at(-1).folder,"资料");
assert.equal((await search("资料")).items.length,1);
assert.equal((await search("示例 example")).items.length,3);
assert.equal((await search("no-such-hit")).items.length,0);
log.length=0;
assert.equal(await activate(api,{tab:7,url:"https://example.org/other"}),false);
assert.equal(await activate(api,{tab:7,url:tab.url}),true);
assert.deepEqual(log,[{id:7,active:true},{window:9,focused:true}]);
const activateTab = () => activate(api,{tab:7,url:tab.url});
api.tabs.get=async()=>{throw new Error("closed");};
assert.equal(await activateTab(),false);
api.tabs.get=async()=>({...tab,incognito:true});
assert.equal(await activateTab(),false);
api.tabs.get=async()=>tab;
api.tabs.update=async()=>({...tab,active:true,url:"https://example.org/changed"});
assert.equal(await activateTab(),false);
api.tabs.update=async()=>({...tab,active:true});
assert.equal(await activateTab(),false);
granted.clear();
assert.equal((await search("示例")).items.length,1);
assert.equal((await search("资料")).bookmarkSearch,false);

assert.ok(manifest.permissions.includes("favicon"));
{
    const saved = [globalThis.fetch, globalThis.createImageBitmap, globalThis.OffscreenCanvas];
    const calls = [];
    const icons = {...api,runtime:{id,getURL:path=>"chrome-extension://"+id+path}};
    const find = options=>query(icons,{request:"icons",text:"示例",sources,siteIcons:true,...options});
    let closed = 0;
    try {
        globalThis.fetch = async (href,options)=>{
            const target=new URL(href);
            assert.equal(options.redirect,"error");
            calls.push(target);
            return {ok:true,blob:async()=>new Blob(["sample"])};
        };
        globalThis.createImageBitmap=async()=>({close(){++closed;}});
        globalThis.OffscreenCanvas=class {
            getContext(){return {drawImage(){},getImageData(){return {data:new Uint8ClampedArray(4096).fill(255)};}};}
        };
        const pages=await find({});
        assert.equal(calls.length,1);
        assert.equal(calls[0].protocol,"chrome-extension:");
        assert.equal(calls[0].hostname,id);
        assert.equal(calls[0].pathname,"/_favicon/");
        assert.equal(calls[0].searchParams.get("pageUrl"),tab.url);
        assert.equal(pages.items[0].iconPixels.length,5464);
        assert.equal(closed,1);
        const previous=await find({siteIcons:false});
        assert.equal(calls.length,1);
        assert.equal(previous.items[0].iconPixels,undefined);
        granted.add("history");
        granted.add("bookmarks");
        const all=await find({});
        assert.equal(calls.length,2);
        assert.equal(all.items.length,3);
        assert.ok(all.items.every(item=>item.iconPixels===pages.items[0].iconPixels));
        icons.history={search:async()=>Array.from({length:100},(_,i)=>({
            title:"示例",url:"https://example.org/"+i+"/"+"x".repeat(3980)}))};
        calls.length=0;
        const large=await find({historyLimit:100});
        assert.equal(large.items.length,102);
        assert.ok(calls.length>0 && calls.length<=24);
        assert.ok(new TextEncoder().encode(JSON.stringify(large)).length<=480*1024);
        granted.clear();
        globalThis.fetch=async()=>{throw new Error("no icon");};
        assert.deepEqual(await find({}),previous);
        let aborted=false;
        globalThis.fetch=(_,options)=>new Promise(resolve=>{
            options.signal.addEventListener("abort",()=>{aborted=true;resolve({ok:false});});
        });
        assert.deepEqual(await find({}),previous);
        assert.equal(aborted,true);
        console.log("PASS site icons, filtering, reuse, legacy mode, byte budget, missing icons and deadline");
    } finally {
        [globalThis.fetch,globalThis.createImageBitmap,globalThis.OffscreenCanvas]=saved;
    }
}

// Verify ranking before truncation, including a literal hit after 30 weaker ones.
{
    const page = {title:"搜索功能 · 中文手册", id:101, url:"https://example.org/manual"};
    const weak = Array.from({length:30},(_,i)=>({...page,id:i,title:"其他",url:"https://example.org/ssgn/"+i}));
    const exact = {...page,id:102,title:"SSGN",url:"https://example.org/exact"};
    const pages = [...weak,page,exact,{...page,incognito:true,id:103},{...page,url:"file:///local",id:104}];
    const indexed = {
        permissions:api.permissions,
        tabs:{query:async()=>pages},
        bookmarks:{getTree:async()=>[{title:"浏览器",children:[...weak,page,exact]}]},
        history:{search:async ({text})=>[...weak,page,exact].filter(row=>row.title.includes(text))}
    };
    const find = (text, opts={})=>query(indexed,{text,sources,request:"pinyin",historyLimit:100,...opts});
    assert.deepEqual((await find("ssgn")).items.map(hit=>hit.tab).slice(0,2),[102,101]);
    granted.add("bookmarks");
    granted.add("history");
    for (const source of sources) {
        const rows = (await find("SsGn EXAMPLE")).items.filter(row=>row.source===source);
        assert.equal(rows.length, source==="browserHistory" ? 32 : 24);
        assert.deepEqual(rows.slice(0,2).map(row=>row.title),["SSGN",page.title]);
        assert.ok(rows.every(row=>row.tab!==103 && row.tab!==104));
    }
    assert.equal((await find("ssgn 中文")).items.length,3);
    assert.equal((await find("llq ssgn 中文")).items.length,1);
    assert.equal((await find("ssgn 中文",{historyDays:10})).items.length,2);
    assert.equal((await find("ssgn 中文",{excludedDomains:["example"]})).items.length,2);
    assert.equal((await find("ssgn 缺失")).items.length,0);
    granted.clear();
    console.log("PASS browser initials, multi-field terms, native history, exclusions and ranked limits");
}

{
    const title = "搜索功能 · 重庆银行";
    const page = {id: 71, title, url: "https://example.org/docs"};
    const rows = Array.from({length: 28}, (_, i) => ({...page, title: "Other", id: i}));
    rows.push(page);
    const fixture = {
        permissions: api.permissions,
        tabs: {query: async () => [...rows, {...page, incognito: true, id: 99}]},
        bookmarks: {getTree: async () => [{title: "音乐", children: rows}]},
        history: {search: async () => rows}
    };
    const find = async text => (await query(fixture, {request:"han", text, sources})).items;
    assert.deepEqual((await find("搜suog能")).map(row => row.tab), [71]);
    granted.add("bookmarks");
    granted.add("history");
    for (const text of ["搜suog能", "搜Suo功n", "搜索gn", "重qing银hang", "chong庆银H example"]) {
        const hits = await find(text);
        assert.equal(hits.length, 3, text);
        assert.ok(hits.every(hit => hit.title === title));
    }
    assert.deepEqual((await find("搜s功n 音yue")).map(row => row.source), ["bookmarks"]);
    assert.equal((await find("搜sou索")).length, 0);
    assert.equal((await find("搜sug能")).length, 0);
    granted.clear();
    console.log("PASS han pinyin, literal characters, positions, permissions, folders and boundaries");
}

// Do not add every pronunciation of a character in unrelated contexts.
{
    const titles = ["音乐", "银行", "重庆", "重新加载", "长按", "运行", "重量", "快乐", "音-乐", "換行"];
    const rows = titles.map((title, id) => ({title, id, url: "https://example.org/"+id}));
    const fixture = {
        permissions: api.permissions, tabs: {query: async () => rows},
        bookmarks: {getTree: async () => [{title: "银行", children: rows}]},
        history: {search: async () => rows}
    };
    const find = async (text, sources=["browserTabs"]) =>
        (await query(fixture, {request:"phrase", text, sources})).items;
    for (const [i, term] of ["yinyue", "yinhang", "chongqing", "chongxinjiazai", "changan",
                             "yunxing", "zhongliang", "kuaile", "", "huanhang"].entries()) {
        if (term) assert.deepEqual((await find(term)).map(row => row.tab), [i], term);
    }
    for (const term of ["kuaiyue", "yunhang", "chongliang"]) assert.equal((await find(term)).length, 0);
    assert.deepEqual((await find("CHONGq")).map(row => row.tab), [2]);
    assert.deepEqual((await find("yy")).map(row => row.tab), [0]);
    assert.deepEqual((await find("yinle")).map(row => row.tab), [0,8]);
    granted.add("bookmarks");
    granted.add("history");
    assert.equal((await find("yinyue yinhang", ["bookmarks"])).length, 1);
    assert.equal((await find("chongqing", ["browserHistory"])).length, 1);
    granted.clear();
    console.log("PASS phrase pinyin, adjacent characters, legacy spelling, tabs, folders and history");
}

// Late title hits must survive the 24-row cutoff even with mixed spelling.
{
    const title = "搜索功能 · A2绿色";
    const url = "https://example.org/manual";
    const page = {title, url, id: 35};
    const weak = Array.from({length: 30}, (_, id) => ({title: "其他", id, url: url+"/sousgn/"+id}));
    const rows = [...weak, page];
    const fixture = {
        permissions: api.permissions,
        tabs: {query: async () => [...rows, {...page, incognito: true, id: 36}]},
        bookmarks: {getTree: async () => [{title: "浏览器", children: rows}]},
        history: {search: async ({text}) => rows.filter(row => row.title.includes(text))}
    };
    const find = async (text, extra = {}) =>
        (await query(fixture, {request: "mixed", text, sources, historyLimit: 100, ...extra})).items;
    assert.deepEqual((await find("SSuoGongN")).map(x => x.tab), [35]);
    granted.add("bookmarks");
    granted.add("history");
    for (const word of ["sousuogongneng", "SOUsGn", "ssuogongn", "gonga", "nengA2lvse", "suogn example"]) {
        const hits = await find(word);
        for (const source of sources) {
            const filtered = hits.filter(row => row.source === source);
            if (word === "gonga") assert.equal(filtered.length, 0);
            else {
                assert.equal(filtered[0].title, title);
                // History also matches s-u-o-g-n as an ordered subsequence in /sousgn/.
                const weakMatch = word === "SOUsGn" || (source === "browserHistory" && word === "suogn example");
                assert.equal(filtered.length, weakMatch ? (source === "browserHistory" ? 31 : 24) : 1);
            }
        }
    }
    assert.deepEqual((await find("liuLq ssuoGN")).map(row => row.source), ["bookmarks"]);
    assert.equal((await find("ousuogong")).length, 0);
    assert.equal((await find("sousuogongneng", {historyDays: 10})).length, 2);
    assert.equal((await find("sousuogongneng", {excludedDomains: ["example"]})).length, 2);
    granted.clear();
    console.log("PASS mixed pinyin, boundaries, title limits, permissions, folders, history and umlauts");
}

// Search the recent candidate set locally; full mode delegates text search.
const historyCalls=[];
const now=Date.now();
const visit=(host,title,hours=2)=>({title,url:"https://"+host+"/blocked",lastVisitTime:now-hours*3600000});
const historyRows=[...Array.from({length:26},()=>visit("news.Blocked.org","报告")),
    visit("other.org","浏览器工作报告"),visit("old.org","工作报告",150),visit("example.org","无关")];
const historyApi={...api,history:{search:async options=>{
    historyCalls.push(options);
    return historyRows.filter(row=>row.title.includes(options.text));
}}};
const historyQuery=options=>query(historyApi,{request:"h",text:"工作报告",sources:["browserHistory"],
    excludedDomains:[" BLOCKED ",""],...options});
assert.equal((await historyQuery({})).items.length,0);
assert.equal(historyCalls.length,0);
granted.add("history");
assert.deepEqual((await historyQuery({text:"工报"})).items.map(row=>row.url),["https://other.org/blocked"]);
assert.equal(historyCalls[0].text,"");
assert.equal(historyCalls[0].maxResults,1000);
assert.ok(Math.abs(historyCalls[0].startTime-(now-4*86400000))<5000);
assert.equal((await historyQuery({text:"报告"})).items.length,1);
assert.equal((await historyQuery({text:"工报",historyDays:10})).items.length,0);
assert.equal(historyCalls.at(-1).text,"工报");
assert.ok(Math.abs(historyCalls.at(-1).startTime-(now-10*86400000))<5000);
assert.deepEqual((await historyQuery({historyDays:10})).items.map(row=>row.url),
    ["https://other.org/blocked","https://old.org/blocked"]);
assert.equal((await historyQuery({text:"报告",excludedDomains:[]})).items.length,24);
assert.equal((await historyQuery({text:"",excludedDomains:["other","blocked","example"]})).items.length,0);
const recent=Array.from({length:121},(_,i)=>({...visit("report.org","工作报告 "+i),
    lastVisitTime:now-i*1000+0.25,url:"https://report.org/"+i}));
const batchApi={...api,history:{search:async()=>[...historyRows.slice(0,26),...recent]}};
const fetchBatch=historyLimit=>query(batchApi,{text:"",request:"batch",sources,historyLimit,
    excludedDomains:["blocked"]});
const batch=await fetchBatch(100);
assert.equal(batch.items.length,101);
assert.equal(batch.items[0].source,"browserTabs");
assert.ok(!("lastVisitTime" in batch.items[0]));
assert.equal(batch.items[1].lastVisitTime,now);
assert.equal(batch.items.at(-1).url,"https://report.org/99");
assert.equal((await fetchBatch(undefined)).items.length,25);
assert.equal((await fetchBatch(101)).items.length,25);
granted.add("bookmarks");
batchApi.history.search=async()=>recent.map(row=>({...row,title:"测".repeat(512),url:row.url+"/"+"a".repeat(3980)}));
const big=await fetchBatch(100);
assert.ok(new TextEncoder().encode(JSON.stringify(big)).length<=480*1024);
assert.ok(big.items.length<102 && big.items.length>24);
assert.equal(big.items.at(-1).source,"bookmarks");
assert.equal(big.bookmarkSearch,true);
granted.delete("bookmarks");
console.log("PASS history timestamps, 100 results, legacy limit, mixed packet size");
historyApi.history.search=async()=>{granted.delete("history");return historyRows;};
assert.equal((await historyQuery({})).items.length,0);
assert.equal(granted.size,0);
console.log("PASS history range, fuzzy search, exclusions before limit, permission revocation");

granted.add("bookmarks");
const bookmarkQuery=getTree=>query({...api,bookmarks:{getTree}},
    {request:"book",text:"report",sources:["bookmarks"]});
const empty=await bookmarkQuery(async()=>[]);
assert.equal(empty.bookmarkSearch,true);
assert.deepEqual(empty.items,[]);
const failed=await bookmarkQuery(async()=>{throw new Error("unavailable");});
assert.equal(failed.bookmarkSearch,false);
const revoked=await bookmarkQuery(async()=>{
    granted.delete("bookmarks");
    return [{title:"report",url:"https://example.org/report"}];
});
assert.deepEqual(revoked.items,[]);
assert.equal(revoked.bookmarkSearch,false);
assert.equal(granted.size,0);
console.log("PASS bookmark fallback, empty success, failure and permission revocation");

const events = () => ({
    handlers:[],
    addListener(fn){this.handlers.push(fn);},
    fire(...args){return Promise.all(this.handlers.map(fn=>fn(...args)));}
});
const runtime = {id, onMessage:events(), getManifest:()=>manifest};
const permissions = {
    contains:api.permissions.contains,
    getAll:async()=>({permissions:[...granted]}),
    onAdded:events(), onRemoved:events(),
    request:async spec=>{spec.permissions.forEach(p=>granted.add(p));return true;},
    remove:async spec=>{spec.permissions.forEach(p=>granted.delete(p));return true;}
};
const rows = new Map();
globalThis.document={getElementById(name){
    if(!rows.has(name)) rows.set(name,{classList:{toggle(){}},addEventListener(type,fn){this[type]=fn;}});
    return rows.get(name);
}};
let port;
const packets=[];
runtime.connectNative=()=>port={postMessage:m=>packets.push(m),onMessage:events(),onDisconnect:events()};
const tabEvents={onRemoved:events(),onReplaced:events(),onUpdated:events()};
globalThis.chrome={...api,tabs:{...api.tabs,...tabEvents},runtime,permissions,alarms:{onAlarm:events(),create(){}}};
const status=(refresh=false)=>new Promise(resolve=>runtime.onMessage.fire({type:"status",refresh},{id},resolve));
runtime.sendMessage=({refresh})=>status(refresh);
const schedule=globalThis.setTimeout;
const interval=globalThis.setInterval;
globalThis.setTimeout=()=>0;
globalThis.setInterval=fn=>{runtime.refresh=fn;};
try {
    await import("../browser-extension/connector/background.js");
    assert.equal(packets[0].confirmActivation,true);
    const listTabs=request=>port.onMessage.fire({type:"search",request,text:"示例",sources:["browserTabs"]});
    await listTabs("initial");
    assert.equal(packets.at(-1).items[0].tab,7);
    const start=packets.length;
    await tabEvents.onUpdated.fire(7,{title:"changed"});
    await tabEvents.onUpdated.fire(7,{url:tab.url});
    await tabEvents.onRemoved.fire(88);
    assert.equal(packets.length,start);
    await tabEvents.onUpdated.fire(7,{url:"https://example.org/new"});
    await tabEvents.onRemoved.fire(7);
    assert.deepEqual(packets.slice(start),[{type:"tabClosed",request:"initial",tab:7}]);
    await listTabs("next");
    await tabEvents.onReplaced.fire(99,7);
    assert.deepEqual(packets.at(-1),{type:"tabClosed",request:"next",tab:7});
    await listTabs("removed");
    await tabEvents.onRemoved.fire(7);
    assert.deepEqual(packets.at(-1),{type:"tabClosed",request:"removed",tab:7});
    await listTabs("old");
    await port.onMessage.fire({type:"search",request:"empty",text:"nothing",sources:["browserTabs"]});
    await tabEvents.onRemoved.fire(7);
    assert.equal(packets.at(-1).type,"results");
    assert.equal(packets.at(-1).request,"empty");
    const mismatch={...api,tabs:{...api.tabs,get:async()=>({...tab,id:12})}};
    assert.equal(await activate(mismatch,{tab:7,url:tab.url}),false);
    mismatch.tabs.get=async()=>({...tab,pendingUrl:"https://example.org/new"});
    assert.equal(await activate(mismatch,{tab:7,url:tab.url}),false);
    console.log("PASS tab invalidation, request scope, replacement and pending navigation");
    // Hold the bookmark promise to reproduce tab changes after the tab snapshot.
    {
        granted.add("bookmarks");
        const originalTabs = chrome.tabs;
        const many = [7,8,9,10,11,12].map(id=>({...tab,id}));
        many[4].pendingUrl="https://example.org/redirect";
        chrome.tabs={...originalTabs,query:async()=>many};
        const delayed=async request=>{
            let finish,flight;
            await new Promise(entered=>{
                chrome.bookmarks={getTree:()=>new Promise(resolve=>{finish=resolve;entered();})};
                flight=port.onMessage.fire({type:"search",request,text:"示例",sources:["browserTabs","bookmarks"]});
            });
            return async()=>{finish([{title:"示例 书签",url:tab.url}]);await flight;};
        };
        const before=packets.length;
        const complete=await delayed("slow");
        await tabEvents.onRemoved.fire(7,{windowId:2,isWindowClosing:false});
        await tabEvents.onUpdated.fire(7,{url:tab.url});
        await tabEvents.onReplaced.fire(88,8);
        await tabEvents.onUpdated.fire(9,{url:"https://example.org/new"});
        await tabEvents.onUpdated.fire(10,{url:tab.url});
        await tabEvents.onUpdated.fire(12,{title:"new"});
        assert.equal(packets.length,before);
        await complete();
        assert.equal(packets.at(-1).request,"slow");
        assert.deepEqual(packets.at(-1).items.map(row=>row.tab ?? row.source),[10,12,"bookmarks"]);
        await tabEvents.onRemoved.fire(10,{windowId:2});
        assert.deepEqual(packets.at(-1),{type:"tabClosed",request:"slow",tab:10});
        const outdated=await delayed("outdated");
        await tabEvents.onRemoved.fire(7);
        await listTabs("current");
        await outdated();
        assert.equal(packets.at(-1).request,"current");
        assert.equal(packets.at(-1).items[0].tab,7);
        assert.ok(!packets.some(item=>item.request==="outdated"));
        chrome.tabs=originalTabs;
        chrome.bookmarks=api.bookmarks;
        granted.clear();
        console.log("PASS pending tabs, mixed replies, same URL, navigation, replacement and superseded search");
    }
    let finishTree;
    const entered=new Promise(resolve=>{
        chrome.bookmarks={getTree:()=>new Promise(done=>{finishTree=done;resolve();})};
    });
    granted.add("bookmarks");
    const inflight=port.onMessage.fire({type:"search",request:"discard",text:"report",sources:["bookmarks"]});
    await entered;
    granted.delete("bookmarks");
    await permissions.onRemoved.fire();
    finishTree([{title:"report",url:"https://example.org/report"}]);
    await inflight;
    assert.ok(!packets.some(item=>item.request==="discard"));
    chrome.bookmarks=api.bookmarks;
    await port.onMessage.fire({type:"hostReady",version:"1.2.3"});
    assert.equal((await status()).hostVersion,"1.2.3");
    port.onDisconnect.fire();
    assert.equal((await status()).issue,"desktop");
    await status(true);
    runtime.lastError={message:"Specified native messaging host not found."};
    port.onDisconnect.fire();
    assert.equal((await status()).issue,"register");
    delete runtime.lastError;
    await import("../browser-extension/connector/popup.js");
    await runtime.refresh();
    assert.equal(rows.get("extension").textContent,manifest.version);
    assert.equal(rows.get("app").textContent,"连接中");
    await port.onMessage.fire({type:"hostReady",version:"1.2.3"});
    await port.onMessage.fire({type:"connected",version:"1.2.4"});
    await runtime.refresh();
    assert.equal(rows.get("hostVersion").textContent,"1.2.3");
    assert.equal(rows.get("appVersion").textContent,"1.2.4");
    await rows.get("allow").click();
    assert.deepEqual([...granted].sort(),["bookmarks","history"]);
    assert.equal(rows.get("allow").disabled,true);
    await permissions.onAdded.fire();
    assert.equal(packets.at(-1).history,true);
    await rows.get("deny").click();
    await permissions.onRemoved.fire();
    assert.equal(packets.at(-1).bookmarks,false);
    assert.equal(granted.size,0);
    permissions.request=async()=>false;
    rows.get("history").checked=true;
    await rows.get("history").change();
    assert.equal(rows.get("history").checked,false);
    assert.equal(rows.get("error").hidden,false);
    for(const ok of [true,false]) {
        chrome.tabs.get=async()=>({...tab,active:ok});
        await port.onMessage.fire({type:"activate",tab:7,url:tab.url,request:"21"});
        assert.deepEqual(packets.at(-1),{type:"activationResult",request:"21",ok});
    }
} finally {
    globalThis.setTimeout=schedule;
    globalThis.setInterval=interval;
}
console.log("PASS browser search, permissions, identity, tab activation and updated URL handling");
