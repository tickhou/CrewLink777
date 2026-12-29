// Only literal private IPv4 addresses and the FF endpoints in src/ff_devices.hpp.
// Reject noncanonical input before a browser can reinterpret it as another host.
const FFAddress = (() => {
  "use strict";
  const device = (offset, path = "/") => Object.freeze({offset, path});
  const devices = Object.freeze({
    foOutbd: device(3, "/device/foOutbd"),
    foInbd: device(3, "/device/foInbd"),
    cUpr: device(3, "/device/cUpr"),
    cLwr: device(3, "/device/cLwr"),
    cptInbd: device(3, "/device/cptInbd"),
    cptOutbd: device(3, "/device/cptOutbd"),
    efbL: device(3, "/device/efb-1"),
    efbR: device(3, "/device/efb-2"),
    cduL: device(0),
    cduR: device(1),
    cduC: device(2)
  });
  const paths = Object.values(devices).filter(d => d.offset === 3).map(d => d.path);
  const badAddress = () => new Error("請輸入機長的私網 IPv4、右 CDU 網址或 FF 儀表網址。");
  const badPort = () => new Error("FF 起始埠須為 1024 至 65532 的十進位整數。");

  function validate(ip, base) {
    if (typeof ip !== "string" || ip.length > 15 ||
        !/^(?:0|[1-9][0-9]{0,2})(?:\.(?:0|[1-9][0-9]{0,2})){3}$/.test(ip))
      throw badAddress();
    const octets = ip.split(".").map(Number);
    const [a, b, , last] = octets;
    const lan = a === 10 || (a === 172 && b >= 16 && b <= 31) || (a === 192 && b === 168);
    // Tailscale peers can have a final octet of 0 or 255. Exclude its service IP.
    const vpn = a === 100 && b >= 64 && b <= 127 && ip !== "100.100.100.100" &&
                ip !== "100.64.0.0" && ip !== "100.127.255.255";
    if (octets.some(n => n > 255) ||
        !(ip === "127.0.0.1" || vpn || (lan && last !== 0 && last !== 255)))
      throw badAddress();
    if (!Number.isInteger(base) || base < 1024 || base > 65532) throw badPort();
  }

  function parse(text, baseString = "18387") {
    if (typeof text !== "string" || text.length > 64) throw badAddress();
    let ip = text, base;
    if (text.startsWith("http://")) {
      const parts = /^http:\/\/([0-9.]{7,15}):([1-9][0-9]{3,4})(\/[A-Za-z0-9/-]*)?$/.exec(text);
      if (!parts) throw badAddress();
      const [, host, port, path = "/"] = parts;
      // CDU URLs have no unit identifier. Only paste the RIGHT CDU here.
      if (path !== "/" && !paths.includes(path)) throw badAddress();
      ip = host;
      base = Number(port) - (path === "/" ? 1 : 3);
    } else {
      if (typeof baseString !== "string" || !/^[1-9][0-9]{3,4}$/.test(baseString)) throw badPort();
      base = Number(baseString);
    }
    validate(ip, base);
    return Object.freeze({ip, base});
  }

  function url(parsed, key) {
    if (typeof key !== "string" || !Object.prototype.hasOwnProperty.call(devices, key))
      throw new Error("請選擇清單中的 FF 儀表。");
    if (!parsed || typeof parsed !== "object") throw badAddress();
    // Revalidate a single snapshot. Never concatenate a second property read.
    const ip = Object.getOwnPropertyDescriptor(parsed, "ip")?.value;
    const base = Object.getOwnPropertyDescriptor(parsed, "base")?.value;
    validate(ip, base);
    const {offset, path} = devices[key];
    return "http://" + ip + ":" + (base + offset) + path;
  }
  return Object.freeze({parse, url, devices});
})();
