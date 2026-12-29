(() => {
  "use strict";
  const $ = id => document.getElementById(id);
  const layouts = {flight:["foInbd","foOutbd","cduR"], duo:["cUpr","cduR"], single:["cduR"]};
  const labels = {
    foInbd:"副駕內側 · ND", foOutbd:"副駕外側 · PFD", cUpr:"上中央 · EICAS",
    cLwr:"下中央 · MFD", cptInbd:"機長內側 · ND", cptOutbd:"機長外側 · PFD",
    cduR:"右 CDU", cduL:"左 CDU", cduC:"中央 CDU", efbR:"右 EFB", efbL:"左 EFB"
  };
  const board = $("board"), promptBox = $("prompt");
  let current = null, proceed = null, outside = false;
  const initial = $("target").textContent;
  const photos = {
    sunset: ["Boeing 777-300ER", "SVO  ·  莫斯科謝列梅捷沃機場", "Simply Aviation",
      "Aeroflot_Boeing_777-300ER_at_Moscow_Sheremtyevo_Airport_during_sunset.jpg","by/2.0","72%"],
    flightdeck: ["Boeing 777", "駕駛艙  ·  副駕駛座", "Artem Katranzhi",
      "Domodedovo_IMG_2571_(8062177133).jpg","by-sa/2.0","69%"],
    perth: ["Boeing 777-300ER", "PER  ·  澳洲珀斯機場", "Bahnfrend",
      "Cathay_Pacific_Boeing_777_B-KQV_Perth_2024_(01).jpg","by-sa/4.0","68%"]
  };
  function attribution(url,label) {
    const a=document.createElement("a");
    a.href=url;
    a.textContent=label;
    a.target="_blank";
    a.rel="noopener noreferrer";
    return a;
  }
  const thumbs = Array.from($("photos").querySelectorAll("button"));
  function choosePhoto(active) {
    const [plane,place] = photos[active];
    $("entry").dataset.scene = active;
    $("subject").textContent = plane;
    $("location").textContent = place;
    for(const thumb of thumbs) {
      const use = thumb.dataset.pic===active;
      thumb.setAttribute("aria-pressed",String(use));
      $("bg-"+thumb.dataset.pic).classList.toggle("active",use);
    }
  }
  for(const thumb of thumbs) {
    const key=thumb.dataset.pic;
    const [plane,place,author,source,license,x] = photos[key];
    const image=thumb.querySelector("img").cloneNode();
    image.id="bg-"+key;
    image.style.setProperty("--focal",x);
    $("landscape").append(image);
    thumb.onclick=()=>choosePhoto(key);
    const item = document.createElement("div"), text=document.createElement("div");
    const heading = document.createElement("strong");
    heading.textContent=plane+" · "+place.split("  ")[0];
    item.className="credit";
    text.append(heading,attribution("https://commons.wikimedia.org/wiki/File:"+source,author)," · ",
      attribution("https://creativecommons.org/licenses/"+license+"/","CC "+license.toUpperCase().replace("/"," ")));
    item.append(thumb.querySelector("img").cloneNode(),text);
    $("credit-list").append(item);
  }
  choosePhoto("sunset");
  $("credits").onclick=()=>$("sources").showModal();
  $("locate").onclick=$("how").onclick=()=>$("guide").showModal();
  for (const button of document.querySelectorAll(".dismiss")) button.onclick=()=>button.closest("dialog").close();
  function clock(){
    if(!$("entry").hidden) $("zulu").textContent=new Date().toISOString().slice(11,16);
  }
  setInterval(clock,10000);
  const compact = window.matchMedia("(max-width:680px)");
  const preferLayout = () => { $("join").elements.view.value = compact.matches ? "single" : "flight"; };
  let manualLayout = false;
  $("layouts").onchange=()=>{ manualLayout = true; };
  compact.addEventListener("change",()=>{if(!manualLayout && !current) preferLayout();});
  const full=$("fullscreen");
  if (document.fullscreenEnabled && document.documentElement.requestFullscreen) {
    full.hidden=false;
    document.addEventListener("fullscreenchange",()=>{
      const open=!!document.fullscreenElement;
      full.querySelector("use").setAttribute("href",open?"#shrink":"#expand");
      full.title=open ? "退出全螢幕" : "全螢幕";
      full.setAttribute("aria-label",full.title);
    });
    full.onclick=async()=>{
      lock();
      try {
        if (document.fullscreenElement) await document.exitFullscreen();
        else await document.documentElement.requestFullscreen();
      } catch { $("notice").textContent="無法切換全螢幕，請使用瀏覽器的檢視選單。"; }
    };
  }
  function parse() {
    const raw = $("address").value.trim();
    const url = raw.startsWith("http://");
    $("base").disabled = url;
    $("target").className = "";
    $("address").removeAttribute("aria-invalid");
    if (!raw) { $("target").textContent = initial; return null; }
    try {
      const result = FFAddress.parse(raw, $("base").value);
      if (url) $("base").value = result.base;
      $("target").className="good";
      $("target").textContent = "右 CDU " + result.ip + " · TCP " + (result.base + 1) +
        (result.ip === "127.0.0.1" ? "（僅供本機）" : "");
      return result;
    } catch (e) {
      $("target").className = "error";
      $("address").setAttribute("aria-invalid","true");
      $("target").textContent = e.message;
      return null;
    }
  }
  function confirmAction(title, text, button, task) {
    if (promptBox.open) return;
    $("ask").textContent = title;
    $("warning").textContent = text;
    $("yes").textContent = button;
    proceed = task;
    promptBox.showModal();
  }
  function cancelAction() {
    proceed = null;
    if (promptBox.open) promptBox.close();
  }
  $("no").onclick = cancelAction;
  promptBox.oncancel = () => { proceed = null; };
  $("yes").onclick = () => {
    const fn = proceed;
    cancelAction();
    if (current && fn) fn();
  };
  function announce() {
    const active = board.querySelector(".open select");
    $("notice").textContent = active ?
      "已解鎖" + labels[active.value] + "。操作直接送往機長，請在按鍵後核對原廠畫面。" :
      "僅檢視。請和機長核對即時數值，螢幕內容以 FF 實際設定為準。";
    $("notice").classList.toggle("warn", !!active);
    $("lockAll").disabled = !active;
  }
  function guard(tile, allow) {
    const frame = tile.querySelector("iframe");
    if (!allow && document.activeElement === frame) $("leave").focus({preventScroll:true});
    frame.inert = !allow;
    frame.tabIndex = allow ? 0 : -1;
    tile.classList.toggle("open",allow);
    tile.querySelector(".guard span").textContent = allow ? "立即鎖定" : "解鎖操作";
    tile.querySelector(".guard use").setAttribute("href",allow ? "#padlock" : "#unlocked");
    tile.querySelector(".state use").setAttribute("href",allow ? "#unlocked" : "#padlock");
    tile.querySelector(".status").textContent = allow ? "可直接操作機長端" : "僅檢視";
  }
  function lock() {
    cancelAction();
    board.querySelectorAll(".open").forEach(tile => guard(tile, false));
    announce();
  }
  function updateChoices() {
    const selected = Array.from(board.querySelectorAll("select"), item => item.value);
    for (const option of board.querySelectorAll("option"))
      option.disabled = !option.selected && selected.includes(option.value);
  }
  function mount(key, before) {
    const tile = $("tile").content.firstElementChild.cloneNode(true);
    const choose = tile.querySelector("select");
    for (const [id, title] of Object.entries(labels)) choose.add(new Option(title, id));
    choose.value = key;
    const slot = tile.querySelector(".slot");
    function load() {
      lock();
      key = choose.value;
      const frame = document.createElement("iframe");
      frame.setAttribute("sandbox", "allow-scripts allow-same-origin");
      frame.setAttribute("referrerpolicy", "no-referrer");
      frame.setAttribute("allow", "camera 'none'; microphone 'none'; geolocation 'none'; clipboard-read 'none'; clipboard-write 'none'");
      frame.title = labels[key] + " · 機長端原廠頁面";
      frame.inert = true;
      frame.tabIndex = -1;
      frame.onload = () => {
        // An onload event cannot establish cross-origin device or socket health.
        if (slot.firstChild === frame && tile.isConnected) {
          guard(tile,false);
          announce();
        }
      };
      frame.src = FFAddress.url(current, key);
      tile.dataset.kind = key.startsWith("cdu") || key.startsWith("efb") ? "tall" : "du";
      slot.replaceChildren(frame);
      updateChoices();
    }
    choose.onchange = load;
    tile.querySelector(".reload").onclick = load;
    tile.querySelector(".guard").onclick = () => {
      if (tile.classList.contains("open")) { lock(); return; }
      lock();
      const src = slot.firstChild;
      confirmAction("解鎖" + labels[key] + "？",
        "這是機長飛機的原廠網頁。按鍵可能立即改動航路、執行 EXEC 或改變飛機狀態。請先取得機長同意，並確認這台儀表正在更新。", "允許操作", () => {
          if (tile.isConnected && slot.firstChild === src) {
            guard(tile,true);
            announce();
          }
        });
    };
    tile.querySelector(".pop").onclick = () => {
      lock();
      const url = FFAddress.url(current,key);
      confirmAction("另開" + labels[key] + "？",
        "原廠分頁可直接操作機長的飛機。這裡的鎖定和結束按鈕都無法控制新分頁。請先徵得機長同意，用完另外關閉。","開啟原廠分頁", () => {
          outside = true;
          window.open(url, "_blank", "noopener,noreferrer");
          $("notice").textContent = "請另外關閉原廠分頁，工作台的鎖定只適用於這個視窗。";
        });
    };
    board.insertBefore(tile,before);
    load();
    return tile;
  }
  function layout(id) {
    const list = layouts[id];
    if (!current || !list || board.dataset.layout === id) return;
    lock();
    // Moving or reattaching an iframe resets its document and FF connection.
    // Keep shared panels in place, preferring the right CDU in the last slot.
    const previous = Array.from(board.children);
    const keys = previous.map(tile=>tile.querySelector("select").value);
    const keep = new Map();
    let limit = previous.length;
    const fromRight = list.slice().reverse();
    for (const key of fromRight) {
      const index = keys.indexOf(key);
      if (index>=0 && index<limit) {
        keep.set(key,previous[index]);
        limit = index;
      }
    }
    previous.forEach((tile,i)=>{if (!keep.has(keys[i])) tile.remove();});
    board.dataset.layout = id;
    board.style.setProperty("--n",list.length);
    for (const b of document.querySelectorAll("button[data-layout]"))
      b.setAttribute("aria-pressed",String(b.dataset.layout === id));
    let before = null;
    for (const key of fromRight) before = keep.get(key) || mount(key,before);
    updateChoices();
  }
  function end() {
    lock();
    board.replaceChildren();
    delete board.dataset.layout;
    current = null;
    $("station").hidden = true;
    $("entry").hidden = false;
    clock();
    manualLayout=false;
    preferLayout();
    $("address").value = "";
    $("address").removeAttribute("aria-invalid");
    $("base").disabled = false;
    $("base").value = "18387";
    $("help").hidden = true;
    $("advice").setAttribute("aria-expanded","false");
    $("target").className = "";
    $("target").textContent = outside ? "工作台已結束。請另行關閉所有已開啟的原廠分頁。" : initial;
    outside = false;
  }
  $("join").onsubmit = event => {
    event.preventDefault();
    if (current) return;
    const config = parse();
    if (!config) { $("address").focus(); return; }
    if (!("inert" in HTMLElement.prototype) || !promptBox.showModal || window.top !== window.self) {
      $("target").textContent = "請在新版 Chrome、Edge 或 Safari 獨立開啟工作台。";
      return;
    }
    // A submit can coincide with rotation, before the media query change event.
    if (!manualLayout) preferLayout();
    current = config;
    $("entry").hidden = true;
    $("station").hidden = false;
    layout($("join").elements.view.value);
    $("leave").focus({preventScroll:true});
    window.scrollTo(0,0);
  };
  $("base").oninput = $("address").oninput = parse;
  for (const b of document.querySelectorAll("button[data-layout]"))
    b.onclick = () => layout(b.dataset.layout);
  $("advice").onclick = () => {
    $("help").hidden = !$("help").hidden;
    $("advice").setAttribute("aria-expanded",String(!$("help").hidden));
    if (!$("help").hidden) $("help").scrollIntoView({block:"nearest"});
  };
  $("lockAll").onclick = lock;
  $("leave").onclick = () => {
    if(document.fullscreenElement) document.exitFullscreen().catch(()=>{});
    end();
  };
  document.addEventListener("visibilitychange",() => { if (document.hidden) lock(); });
  window.addEventListener("offline",() => {
    if (!current) return;
    lock();
    $("notice").textContent = "網路已離線，工作台已鎖定。重新連線後，請先核對機長端的畫面。";
  });
  window.addEventListener("pagehide",end);
  end();
})();
