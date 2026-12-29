"use strict";
(() => {
  const device = /^\/device\/efb-([12])$/.exec(location.pathname);
  if (!device || self !== top || location.hostname !== "127.0.0.1" ||
      location.protocol !== "http:" || location.search || location.hash) return;
  const host = document.createElement("div");
  host.style.cssText = "position:fixed;right:6px;top:6px;z-index:2147483647;display:block";
  const box = host.attachShadow({mode:"closed"});
  const btn = document.createElement("button");
  btn.type = "button";
  btn.style.cssText = "border:1px solid #8baed4;border-radius:14px;padding:7px 12px;color:white;background:#16385e;font:600 13px system-ui;cursor:pointer";
  box.appendChild(btn);
  document.documentElement.appendChild(host);
  const locationAtStart = location.href;
  const title = (device[1] === "1" ? "左" : "右") + " EFB · ";
  const label = text => { btn.textContent = title + text; };
  label("已对好页面，开启联动");
  let id = 0;
  const clock = () => performance.now();
  let seq = 0, active = false, dev = null, row = null, tracking = null, pending = null;
  const queue = [];
  let sentAt = -10000, receivedAt = -10000;
  let last = 0, fresh = 0, pulse = -10000, expire = 0, seenPeer = 0;
  const call = async msg => {
    try { return await chrome.runtime.sendMessage(msg); } catch { return null; }
  };
  function send(action, v, values = [0,0,0,0,0], ack = 0) {
    return call({op:"write",row:[...v.slice(0,4),id,action,...values,ack]});
  }
  function off(why) {
    if (active && row && row[4] === id) void send(4, row);
    seq++;
    active = false;
    row = dev = tracking = pending = null;
    queue.length = 0;
    seenPeer = last = 0;
    btn.style.background = "#16385e";
    label(why + " · 重新开启");
  }
  function surface() {
    const list = [...document.querySelectorAll("canvas,img")].filter(el => {
      const r = el.getBoundingClientRect(), style = getComputedStyle(el);
      return r.width >= 240 && r.height >= 180 && r.left < innerWidth && r.top < innerHeight &&
        r.right > 0 && r.bottom > 0 && style.visibility === "visible" && +style.opacity > 0 &&
        style.pointerEvents !== "none" && style.transform === "none" &&
        (!style.objectFit || style.objectFit === "fill");
    });
    return list.length === 1 ? list[0] : null;
  }
  const visible = () => host.isConnected && document.visibilityState === "visible" && location.href === locationAtStart;
  const same = (a,b) => ["left","top","width","height"].every(k => Math.abs(a[k]-b[k]) < 1);
  function point(r, x, y) {
    return [r.left + (r.width-1) * x/10000, r.top + (r.height-1) * y/10000];
  }
  const hit = ([x,y]) => document.elementFromPoint(x,y) === dev;
  function normalize(e,r) {
    return [Math.round(10000 * (e.clientX-r.left) / (r.width-1)),
            Math.round(10000 * (e.clientY-r.top) / (r.height-1))].map(n => Math.max(0,Math.min(n,10000)));
  }
  // Split the stroke at the largest deviation from its chord twice. Measure
  // errors in screen pixels so a slightly shaky tap stays a tap.
  function stroke(points, r, ms) {
    const indices = [0,points.length-1];
    const pixels = points.map(p => point(r,...p));
    for (let split=0;split<2;split++) {
      let largest = 4, index = -1, slot;
      for (let j=1;j<indices.length;j++) {
        const a = pixels[indices[j-1]], b = pixels[indices[j]];
        const dx = b[0]-a[0], dy = b[1]-a[1];
        for (let k=indices[j-1]+1;k<indices[j];k++) {
          const x = pixels[k][0]-a[0], y = pixels[k][1]-a[1];
          const t = Math.min(1,Math.max(0,(x*dx+y*dy)/(dx*dx+dy*dy || 1)));
          const d = Math.hypot(x-t*dx,y-t*dy);
          if (d > largest) { largest=d; index=k; slot=j; }
        }
      }
      if (index<0) break;
      indices.splice(slot,0,index);
    }
    if (indices.length===2) return [...points[0],...points.at(-1),ms];
    const pack = i => points[i][0]*10001 + points[i][1];
    return [pack(0),pack(points.length-1),pack(indices[1]),
      indices.length===4 ? pack(indices[2]) : 0,ms+4096*(indices.length-2)];
  }
  function play(v) {
    if (tracking || pending || queue.length || !v[10] || !visible() || surface() !== dev) return false;
    const r = dev.getBoundingClientRect(), bends = Math.floor(v[10]/4096);
    const unpack = n => point(r, Math.floor(n/10001), n%10001);
    const a = bends ? unpack(v[6]) : point(r,v[6],v[7]);
    const b = bends ? unpack(v[7]) : point(r,v[8],v[9]);
    const drag = bends || Math.hypot(b[0]-a[0], b[1]-a[1]) >= 4;
    const path = [a];
    for (const end of [...v.slice(8,8+bends).map(unpack),b]) {
      const start = path.at(-1), dx = end[0]-start[0], dy = end[1]-start[1];
      const count = drag ? Math.max(2,Math.min(24,Math.ceil(Math.hypot(dx,dy)/12))) : 1;
      for (let n=1;n<=count;n++) path.push([start[0]+dx*n/count,start[1]+dy*n/count]);
    }
    if (!path.every(hit)) return false;
    const dispatch = (type, p, buttons) => {
      const pointer = type.startsWith("pointer");
      const EventType = pointer ? PointerEvent : MouseEvent;
      dev.dispatchEvent(new EventType(type, {bubbles:true,cancelable:true,composed:true,
        view:window,clientX:p[0],clientY:p[1],button:0,buttons,pointerId:1,pointerType:"mouse",
        isPrimary:true,pressure:buttons ? 0.5 : 0,detail:type === "click" ? 1 : 0}));
    };
    // Complete the sequence within one task so blur cannot strand a held press.
    dispatch("pointerdown",a,1);
    dispatch("mousedown",a,1);
    if (drag) for (const p of path.slice(1)) {
      dispatch("pointermove",p,1);
      dispatch("mousemove",p,1);
    }
    dispatch("pointerup",b,0);
    dispatch("mouseup",b,0);
    if (!drag) dispatch("click",b,0);
    return true;
  }
  async function tick(token) {
    if (!active || token !== seq) return;
    if (!visible() || clock() >= expire || dev !== surface()) return off("页面不可用或已到期");
    const start = clock(), v = await call({op:"read"});
    if (!active || token !== seq) return;
    if (!v || !visible() || dev!==surface() || clock()-start > 350 || clock() >= expire ||
        (row && row[2] !== v[2]) || v[1] !== Number(location.port)) return off("检查插件授权和本机 API");
    if (v[4] && v[4] !== id) return off("已有联动标签页");
    if (tracking && clock()-tracking.time>3000) return off("拖曳超过三秒");
    if (!v[4] && pulse>=0 && clock()-pulse>=330) return off("请核对扩展与插件版本");
    if (seenPeer && (v[3] !== seenPeer || v[4] !== id)) return off("对方已离开");
    row = v;
    fresh = clock();
    if (v[4] === id && v[3]) {
      seenPeer = v[3];
      if (v[11]<1000000) return off("请更新两端插件");
      const sent = Math.floor(v[11]/1000)-1000, ack = v[11]%1000;
      if (pending) {
        if (sent!==pending.serial) return off("本机未接受操作");
        if (ack===sent) pending = null;
        else if (clock()-pending.time>1050) return off("未收到操作回执");
      }
      label("联动中 · ACK " + ack + (pending || queue.length ? " · 等待" : "") + " · 停止");
      if (v[5] && v[5] > last) {
        if (!play(v)) return off("请核对两端页面");
        last = v[5];
        receivedAt = clock();
        if (!await send(3, v, undefined, last) && token === seq) return off("回执失败");
      } else if (queue.length && !pending && !v[5] && clock()-Math.max(sentAt,receivedAt)>=175) {
        const next = queue.shift();
        if (clock()-next.time > 850 || sent>=999 || !same(dev.getBoundingClientRect(),next.r))
          return off("操作过期，请核对页面");
        sentAt = clock();
        pending = {time:sentAt, serial:sent+1};
        if (!await send(2, v, next.values, pending.serial)) {
          if (token === seq) off("操作未送达");
          return;
        }
        if (token === seq) sentAt=clock();
      }
    } else label("等候另一端 · 停止");
    if (!active || token !== seq) return;
    if (clock()-pulse >= 330) {
      pulse = clock();
      if (!await send(5,v) && token === seq) return off("请检查本机连接");
    }
    if (token === seq) setTimeout(() => tick(token).catch(() => {
      if (token === seq) off("联动已停");
    }), 82);
  }
  btn.addEventListener("click", e => {
    if (!e.isTrusted) return;
    if (active) return off("已停止");
    dev = surface();
    if (!visible() || !dev) return off("需要单一可见的 EFB 画面");
    id = (crypto.getRandomValues(new Uint32Array(1))[0] & 0x7fffffff) || 1;
    pulse = -10000;
    expire = clock()+60000;
    active = true;
    btn.style.background = "#97530c";
    label("正在连接 · 停止");
    const token = ++seq;
    void tick(token).catch(() => { if (token === seq) off("联动已停"); });
  });
  window.addEventListener("pointerdown", e => {
    if (!active || !e.isTrusted || e.target !== dev || !seenPeer) return;
    if (clock()-fresh>300 || !visible()) return off("连接过期");
    const r = dev.getBoundingClientRect();
    if (tracking || !e.isPrimary || e.button!==0 || !hit([e.clientX,e.clientY]))
      return off("请使用单指操作");
    tracking = {pointer:e.pointerId, r, points:[normalize(e,r)], time:clock()};
  }, true);
  window.addEventListener("pointermove", e => {
    if (!tracking || !e.isTrusted || e.pointerId!==tracking.pointer) return;
    const {r,points} = tracking;
    if (!hit([e.clientX,e.clientY]) || !same(r,dev.getBoundingClientRect()))
      return off("拖曳已离开画面");
    if (points.length>=96) tracking.points = points.filter((_,i) => !(i%2));
    tracking.points.push(normalize(e,r));
  }, true);
  window.addEventListener("pointerup", e => {
    if (!tracking || !e.isTrusted || e.pointerId !== tracking.pointer) return;
    const {r,points,time} = tracking;
    tracking = null;
    if (!active || !visible() || e.button !== 0 || e.target !== dev || !hit([e.clientX,e.clientY]) ||
        clock()-time > 3000 || queue.length>=3 || !same(r,dev.getBoundingClientRect())) return off("请核对本次操作");
    points.push(normalize(e,r));
    queue.push({r,time:clock(),values:stroke(points,r,Math.max(1,Math.round(clock()-time)))});
  }, true);
  window.addEventListener("pointercancel", e => {
    if (e.isTrusted && tracking && e.pointerId===tracking.pointer) off("操作已取消");
  },true);
  document.addEventListener("visibilitychange", () => { if (active && !visible()) off("已暂停"); });
  window.addEventListener("pagehide", () => { if (active) off("已暂停"); });
})();
