"use strict";
// Only the extension's top-level isolated script on a loopback FF device may
// request a read or full-array write. Never accept URLs, paths or IDs as input.
const api = "http://127.0.0.1:8086/api/v1/datarefs";
const integer = x => Number.isInteger(x) && x >= 0 && x <= 2147483647;
function valid(row) {
  return Array.isArray(row) && row.length === 12 && row.every(integer);
}
// Full precision for single taps and endpoints. Curves use one XY pair per
// integer (base 10001), with the bend count stored above the duration.
function validPath(row, required) {
  const bends = Math.floor(row[10]/4096), ms = row[10]%4096;
  if (!required) return row.slice(6,11).every(x => x===0);
  return ms > 0 && ms <= 3000 && bends <= 2 &&
    row.slice(6,10).every(x => x < (bends ? 10001*10001 : 10001)) &&
    (bends !== 1 || row[9] === 0);
}
async function request(url, data) {
  const r = await fetch(url, {
    credentials: "omit", cache: "no-store", redirect: "error", referrerPolicy: "no-referrer",
    signal: AbortSignal.timeout(500),
    headers: {"Content-Type":"application/json", Accept:"application/json"},
    method: data ? "PATCH" : "GET", body: data ? JSON.stringify({data}) : undefined
  });
  if (!r.ok) throw Error("API unavailable");
  if (!data) return (await r.json()).data;
}
async function serve(message, sender) {
  if (sender.id !== chrome.runtime.id || sender.frameId !== 0 || sender.tab?.id == null ||
      !sender.url || sender.tab.url !== sender.url || !sender.tab.active) return null;
  const url = new URL(sender.url);
  const match = /^\/device\/efb-([12])$/.exec(url.pathname);
  const port = Number(url.port);
  if (!match || url.hostname !== "127.0.0.1" || url.protocol !== "http:" ||
      url.search || url.hash || url.username || url.password || port < 1027 || port === 8086) return null;
  const name = "crewlink777/efb/" + (match[1] === "1" ? "left" : "right");
  if (message?.op !== "read" && message?.op !== "write") return null;
  const write = message.op === "write";
  const v = message.row;
  if (write && !(valid(v) && v[0] === 77712 && v[1] === port && v[2] && v[4] &&
      [2,3,4,5].includes(v[5]) && validPath(v,v[5]===2) &&
      (v[5] <= 3 ? v[3] && v[11] && v[11] < 1000 : v[11] === 0))) return null;
  // Resolve again even for a PATCH. IDs are scoped to the running XP instance.
  const list = await request(api + "?filter%5Bname%5D=" + encodeURIComponent(name));
  if (!Array.isArray(list) || list.length !== 1 || list[0].name !== name ||
      list[0].value_type !== "int_array" || !Number.isSafeInteger(list[0].id) || list[0].id < 0)
    return null;
  const address = api + "/" + list[0].id + "/value";
  if (write) {
    await request(address, v);
    return true;
  }
  const row = await request(address);
  if (!valid(row) || row[0] !== 77712 || row[1] !== port || !row[2] || row[5] >= 1000 ||
      !validPath(row,!!row[5]) || (row[5] && (!row[3] || !row[4])) ||
      (row[11] >= 1000 && (row[11]<1000000 || row[11]>=2000000 ||
       row[11]%1000 > Math.floor(row[11]/1000)-1000))) return null;
  return row;
}
chrome.runtime.onMessage.addListener((message, sender, reply) => {
  serve(message, sender).then(reply, () => reply(null));
  return true;
});
