"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const source = file => fs.readFileSync(path.join(__dirname, "..", file), "utf8");
const api = vm.runInNewContext(source("tools/fo-address.js") + "\nFFAddress", {});
const {parse, url, devices} = api;
let rejected = 0;
function deny(fn) {
  assert.throws(fn, error => error.name === "Error" && /[\u4e00-\u9fff]/.test(error.message) &&
    !/CL777|DO_NOT_ECHO|http:|@|\d+\.\d+\.\d+\.\d+/.test(error.message));
  ++rejected;
}

// Match names too, so swapping the left/right CDU ports cannot pass by count alone.
const labels = {
  "FO outer":"foOutbd", "FO inner":"foInbd", "Upper center":"cUpr", "Lower center":"cLwr",
  "CAPT inner":"cptInbd", "CAPT outer":"cptOutbd", "Left EFB":"efbL", "Right EFB":"efbR",
  "Left CDU":"cduL", "Right CDU":"cduR", "Center CDU":"cduC"
};
const table = source("src/ff_devices.hpp").match(/FFDevice ffDevices\[\]\s*=\s*\{([\s\S]*?)\};/)[1];
const entries = [...table.matchAll(/\{\s*"([^"]+)",\s*"([^"]*)",\s*(\d+)\s*\}/g)];
assert.equal(entries.length, 11);
assert.deepEqual(entries.map(row => row[1]).sort(), Object.keys(labels).sort());
assert.deepEqual(Object.keys(devices).sort(), Object.values(labels).sort());
assert(Object.isFrozen(api) && Object.isFrozen(devices));

const ip = "192.168.1.27";
for (const [, label, suffix, delta] of entries) {
  const key = labels[label];
  assert(Object.isFrozen(devices[key]));
  assert.deepEqual({...devices[key]}, {offset:Number(delta), path:suffix || "/"});
  for (const base of [1024, 18387, 41051, 65532]) {
    const parsed = parse(ip, String(base));
    assert(Object.isFrozen(parsed));
    assert.deepEqual({...parsed}, {ip, base});
    const href = url(parsed, key);
    assert.equal(href, "http://" + ip + ":" + (base + Number(delta)) + (suffix || "/"));
    if (suffix || key === "cduR") {
      assert.deepEqual(parse(href, "ignore this field for full URLs"), parsed);
      if (!suffix) assert.deepEqual(parse(href.slice(0, -1)), parsed);
    }
  }
}
for (const host of ["10.0.0.1", "10.255.255.254", "172.16.0.1", "172.31.255.254",
                    "192.168.255.1", "100.64.0.1", "100.127.255.254", "100.77.1.0",
                    "100.126.0.255", "127.0.0.1"]) {
  assert.deepEqual({...parse(host)}, {ip:host, base:18387});
  assert.equal(url(parse(host), "cduR"), "http://" + host + ":18388/");
  assert.deepEqual(parse("http://" + host + ":18390/device/foInbd"), parse(host));
}
for (const host of ["0.0.0.0", "127.0.0.2", "127.1", "localhost", "localhost.local", "[::1]",
  "255.255.255.255", "192.168.1.255", "10.1.2.0", "169.254.1.1", "100.100.100.100",
  "100.64.0.0", "100.127.255.255", "100.63.255.254", "100.128.0.1", "8.8.8.8",
  "172.15.255.254", "172.32.0.1", "192.169.0.1", "192.168.256.1", "10.0.1.999",
  "10.0.0.01", "010.0.0.1", "0xa.0.0.1", "167772161", "10..0.1", "10.0.1.1.",
  "10.0.0.1/24", "10.0.0.1:18388", " 10.0.0.1", "10.0.0.1\n", "10.0.0.1\u0000",
  "10.0.0.1#DO_NOT_ECHO", "10.0.0.1@8.8.8.8", "DO_NOT_ECHO@10.0.0.1",
  "CL777-17 10.0.0.1 DO_NOT_ECHO", "１０.０.０.１", "10。0。0。1", "10.%30.0.1"]) {
  deny(() => parse(host));
  deny(() => parse("http://" + host + ":18388/"));
  deny(() => url({ip:host, base:18387}, "foInbd"));
}
for (const text of [null, undefined, {}, [ip], 100, "", "x".repeat(1024), "https://" + ip + ":18388/",
                    "HTTP://" + ip + ":18388/", "//" + ip + ":18388", "http://" + ip])
  deny(() => parse(text));
for (const tail of ["1024/", "65534/", "65535/", "65536/", "1026/device/foInbd", "65536/device/cUpr",
                    "18388//", "018388", "+18388", "18388.0", "18388?DO_NOT_ECHO", "18388/#",
                    "18390/DEVICE/efb-1", "18390/device/efb-1/", "18390/device/efb-3",
                    "18390/device/cUpr?x", "18390/device/../device/foInbd", "18390/device/foOutbd\n",
                    "18390/device/foInbd#x", "18390/device%2fcLwr", "18390\\device\\cUpr"])
  deny(() => parse("http://" + ip + ":" + tail));
for (const port of [null, 18387, "", "1023", "65533", "018387", "1e4", "18000.0", "18387\n", " 18387", ["18387"]])
  deny(() => parse(ip, port));
for (const base of [null, undefined, "18387", -1, 1023, 65533, 2000.5, NaN, Infinity, [18387]])
  deny(() => url({ip, base}, "cduR"));
for (const key of ["__proto__", "constructor", "toString", "cduR/", "cduX", "", null, 3, ["cduR"]])
  deny(() => url(parse(ip), key));
for (const input of [null, ip, {}, Object.create({ip,base:18387}), {ip:[ip],base:18387},
                     {get ip() { throw Error("DO_NOT_ECHO"); }, base:18387}])
  deny(() => url(input, "foOutbd"));
console.log("FF address checks passed for 11 native devices, port boundaries and " + rejected + " invalid inputs");
