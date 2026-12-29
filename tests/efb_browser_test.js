"use strict";
// Exercise the production isolated content script and service worker together,
// without a real browser profile, aircraft, network request or microphone.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const source = file => fs.readFileSync(path.join(__dirname,"../tools/efb-touch",file),"utf8");
const manifest = JSON.parse(source("manifest.json"));
assert.deepEqual(manifest.host_permissions, ["http://127.0.0.1/*"]);
assert(!manifest.permissions);
const url = "http://127.0.0.1:17901/device/efb-1";
const sender = {url, id:"test", frameId:0, tab:{id:2, url, active:true}};
let f = [77712,17901,17,0,0,0,0,0,0,0,0,0];
const writes = [], requests = [];
let listener, stale = false, accept=true, autoAck=true, sent=0, ack=0;
async function fetch(address, options) {
  requests.push(address);
  assert.equal(options.credentials,"omit");
  assert.equal(options.redirect,"error");
  const base = "http://127.0.0.1:8086/api/v1/datarefs";
  const found = address === base + "?filter%5Bname%5D=crewlink777%2Fefb%2Fleft";
  assert(found || address === base + "/9123/value");
  if (options.method === "PATCH") {
    assert(!found);
    const v = JSON.parse(options.body).data;
    writes.push(v);
    if(v[5]===5) {f[3]=27;f[4]=v[4];}
    if(v[5]===2 && accept) {
      assert.equal(v[11],sent+1);
      sent++;
      if(autoAck) ack=sent;
    }
    if(v[5]===3) f.fill(0,5,11);
    if(v[5]===4) {f[3]=0;f[4]=0;}
  }
  if(f[4]) f[11]=1000000+1000*sent+ack;
  return {ok:true,json:async()=>({data:found ? [{name:stale ? "other" : "crewlink777/efb/left",
    id:9123,value_type:"int_array"}] : f.slice()})};
}
const worker = {URL,fetch,AbortSignal,chrome:{runtime:{id:"test",onMessage:{addListener(fn){listener=fn;}}}}};
vm.runInNewContext(source("background.js"),worker);
const request = (m,s=sender)=>new Promise(resolve=>listener(m,s,resolve));
const events = [], coords=[], handlers = {}, timers = [];
const target = {isConnected:true,style:{},addEventListener(k,fn){handlers[k]=fn;},
  attachShadow(){return this;},appendChild(){},
  getBoundingClientRect(){return {left:0,top:0,right:501,bottom:401,width:501,height:401};},
  dispatchEvent(ev){events.push(ev.type); coords.push([ev.clientX,ev.clientY]); handlers[ev.type]?.({...ev,target});}};
class Event {
  constructor(type,init){Object.assign(this,init,{type,isTrusted:false});}
}
const document = {visibilityState:"visible",documentElement:target,elementFromPoint:()=>target,
  createElement:()=>target,querySelectorAll:()=>[target],addEventListener:target.addEventListener};
let clock = 0;
const browser = {location:new URL(url),innerWidth:501,innerHeight:401,document,crypto:require("node:crypto").webcrypto,
  MouseEvent:Event,PointerEvent:Event,performance:{now:()=>clock},setTimeout:fn=>timers.push(fn),
  chrome:{runtime:{sendMessage:request}},getComputedStyle:()=>({visibility:"visible",opacity:"1",transform:"none"}),
  addEventListener:target.addEventListener};
browser.window=browser.self=browser.top=browser;
const flush = ()=>new Promise(resolve=>setImmediate(resolve));
async function step() { clock+=90; await timers.shift()(); await flush(); }
async function main() {
  for (const s of [{id:"foreign"},{frameId:1},{tab:{id:1,url,active:false}},...[
    url.replace("127.0.0.1","192.168.1.1"),url+"?other",url+"#copy",url.replace("efb-1","efb-3"),
    url.replace("17901","8086"),url.replace("http:","https:")].map(url=>({url,tab:{url,active:true,id:1}}))])
    assert.equal(await request({op:"read"},{...sender,...s}),null);
  for (const row of [[],f,[...f,0], [77712,17901,17,27,1,2,10001,0,0,0,1,0]])
    assert.equal(await request({op:"write",row}),null);
  assert(!requests.length);
  vm.runInNewContext(source("content.js"),browser);
  handlers.click({isTrusted:false});
  await flush();
  assert(!requests.length);
  handlers.click({isTrusted:true});
  await flush();
  await step();
  assert(f[4]>0);
  const pointer = {target,button:0,isTrusted:true,isPrimary:true,pointerId:3,clientX:250,clientY:100};
  handlers.pointerdown(pointer); clock+=50; handlers.pointerup(pointer);
  await step();
  const gesture = writes.filter(r=>r[5]===2);
  assert.equal(gesture.length,1);
  assert.deepEqual(gesture[0].slice(6,11),[5000,2500,5000,2500,50]);
  f.splice(5,6,1,2500,5000,2500,5000,65);
  await step();
  assert.deepEqual(events,["pointerdown","mousedown","pointerup","mouseup","click"]);
  assert.equal(writes.find(v=>v[5]===3)[11],1);
  f.splice(5,6,1,2500,5000,2500,5000,65);
  await step();
  assert.equal(events.length,5);
  f.splice(5,6,2,500,500,9200,9000,220);
  await step();
  assert(events.includes("pointermove") && events.at(-1)==="mouseup");
  assert.equal(writes.filter(r=>r[5]===2).length,1);
  const moved=(clientX,clientY)=>({...pointer,clientX,clientY});
  const pack=(x,y)=>10001*x+y;
  // A stroke ending on its starting point must remain a drag, never a click.
  handlers.pointerdown(moved(50,40));
  handlers.pointermove(moved(50,320));
  handlers.pointermove(moved(450,320));
  handlers.pointerup(moved(50,40));
  await step();await step();
  const curve=writes.filter(v=>v[5]===2).at(-1);
  assert.deepEqual(curve.slice(6,11),[pack(1000,1000),pack(1000,1000),pack(1000,8000),pack(9000,8000),8193]);
  const checkpoint=coords.length;
  f.splice(5,6,3,...curve.slice(6,11));
  await step();
  assert(coords.slice(checkpoint).some(([x,y])=>x===50&&y===320));
  assert(coords.slice(checkpoint).some(([x,y])=>x===450&&y===320));
  assert.equal(events.at(-1),"mouseup");
  const tap=x=>{handlers.pointerdown(moved(x,100)); handlers.pointerup(moved(x,100));};
  autoAck=false;
  tap(50);tap(100);tap(150);
  await step();await step();await step();await step();
  assert.equal(sent,3);
  ack=sent;autoAck=true;
  await step();await step();await step();await step();
  assert.equal(sent,5);
  assert.deepEqual(writes.filter(v=>v[5]===2).slice(-3).map(v=>v[6]),[1000,2000,3000]);
  for(const [i,value] of [[6,10001*10001],[8,-1],[10,3*4096+1],[10,4096],[10,4097],[11,0]]) {
    const bad=curve.slice();
    bad[i]=value;
    assert.equal(await request({op:"write",row:bad}),null);
  }
  // A successful PATCH with no matching local serial stops the bridge.
  accept=false;
  tap(200);tap(250);
  await step();await step();
  assert.equal(sent,5);
  assert.equal(writes.at(-1)[5],4);
  assert(target.textContent.includes("未接受"));
  const arm=async()=>{
    handlers.click({isTrusted:true});
    await flush();
    for(let i=0;i<3&&!target.textContent.includes("联动中");++i) await step();
    assert(f[4]>0 && target.textContent.includes("联动中"));
  };
  accept=true;autoAck=false;
  await arm();
  tap(200);tap(250);
  for(let i=0;i<17 && f[4];i++) await step();
  assert.equal(sent,6);
  assert.equal(writes.at(-1)[5],4);
  assert(target.textContent.includes("未收到"));
  ack=sent;autoAck=true;
  await arm();
  handlers.pointerdown(moved(100,100));
  for(let i=0;i<20;i++) await step();
  handlers.pointermove(moved(200,100));
  handlers.pointerup(moved(200,200));
  await step();
  assert.equal(writes.filter(v=>v[5]===2).at(-1)[10],4096+1800);
  await step();
  handlers.pointerdown(moved(100,100));
  handlers.pointerdown({...moved(200,100),isPrimary:false,pointerId:4});
  await flush();
  assert.equal(writes.at(-1)[5],4);
  await arm();
  document.elementFromPoint=(x,y)=>x===250&&y===200 ? null : target;
  const before=events.length;
  f.splice(5,6,4,pack(1000,1000),pack(9000,1000),pack(5000,5000),0,4096+200);
  await step();
  assert.equal(events.length,before); // Occluded bend cancels before pointerdown.
  assert.equal(writes.at(-1)[5],4);
  document.elementFromPoint=()=>target;
  f.fill(0,5,11);
  await arm();
  document.visibilityState="hidden"; handlers.visibilitychange();
  await flush();
  assert.equal(writes.at(-1)[5],4);
  stale=true;
  assert.equal(await request({op:"write",row:gesture[0]}),null);
  assert.equal(writes.at(-1)[5],4);
  console.log("EFB browser: explicit opt-in, source/port limits, read/write, tap burst, curved drag, ACK, ignored PATCH, stale ID, no echo, hidden tab passed");
}
main().catch(e=>{console.error(e);process.exitCode=1;});
