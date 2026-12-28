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
        get:async()=>tab,
        update:async (id,changes)=>log.push({id,...changes})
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
console.log("PASS browser search, permissions, identity, tab activation and updated URL handling");
