// Run after tools/fo-station.py. All HTTP requests get synthetic responses;
// no real aircraft, instrument credentials or network services are required.
"use strict";
const assert = require("node:assert/strict");
const path = require("node:path");
const {pathToFileURL} = require("node:url");
const {chromium} = require("playwright-core");
const app = pathToFileURL(path.resolve(__dirname,"../dist/CrewLink777-FO.html")).href;
const chrome = process.env.CHROME_PATH || "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome";
const getFrame = async tile => (await tile.locator("iframe").elementHandle()).contentFrame();
async function run(){
  const browser = await chromium.launch({executablePath:chrome,headless:true,
    args:["--disable-background-networking","--disable-component-update"]});
  try {
    const ctx = await browser.newContext({serviceWorkers:"block",viewport:{width:1360,height:820}});
    const requests=[], observed=[],errors=[];
    const root = "http://192.168.1.21:";
    const valid = ["18387/","18388/","18389/",
      ...["foInbd","foOutbd","cUpr","cLwr","cptInbd","cptOutbd","efb-1","efb-2"].map(k=>"18390/device/"+k)];
    await ctx.route("**/*",async route=>{
      const u = route.request().url();
      if (u===app) return route.continue();
      if (u.endsWith("/favicon.ico")) return route.fulfill({status:204});
      if (!valid.includes(u.slice(root.length)) || !u.startsWith(root)) {
        errors.push("Unexpected URL");return route.abort();
      }
      if (route.request().headers().referer) errors.push("Sent referrer");
      requests.push(u.slice(root.length));
      return route.fulfill({contentType:"text/html",
        body:'<!doctype html><body style="background:#132534"><button style="width:95vw;height:90vh" onclick="document.title=String(Number(document.title)+1)">Test only</button><title>0</title></body>'});
    });
    const page=await ctx.newPage();
    page.setDefaultTimeout(20000);
    page.on("pageerror",e=>errors.push(e.name));
    await page.goto(app);
    console.log("Loaded local station");
    const value=()=>page.locator("#address").inputValue();
    assert.equal(await page.locator("#landscape img").count(),3);
    assert(await page.evaluate(()=>Array.from(document.images).every(i=>i.src.startsWith("data:image/jpeg;base64,")&&i.naturalWidth===1920)));
    for(const key of ["flightdeck","perth","sunset"]) {
      await page.click('[data-pic="'+key+'"]');
      assert.equal(await page.locator("#landscape img.active").getAttribute("id"),"bg-"+key);
      assert.equal(await page.locator("#photos [aria-pressed=true]").count(),1);
    }
    for(const trigger of ["#credits","#how","#locate"]){
      await page.click(trigger);
      assert.equal(await page.locator("dialog[open]").count(),1);
      await page.click("dialog[open] .dismiss");
    }
    assert.equal(await page.locator("#credit-list a").count(),6);
    console.log("Embedded photos, credits and connection help passed");
    const submit=async address=>{
      await page.fill("#address",address);
      await page.click("#enter");
    };
    for(const address of ["CL777-16 192.168.1.21 EXAMPLE","8.8.8.8","http://user:pass@192.168.1.21:18388/","http://192.168.1.21:18388/abc"]){
      await submit(address);
      assert(await page.isVisible("#entry"));
    }
    assert.equal(requests.length,0);
    await submit(root+"18388/");
    const tiles=page.locator(".panel");
    const tile=tiles.nth(2);
    async function ready(t,ending) {
      const f=await getFrame(t);
      await f.waitForURL(root+ending);
      await f.waitForSelector("button");
      assert.equal(await f.title(),"0");
      observed.push(ending);
      return f;
    }
    for(const [i,k] of ["18390/device/foInbd","18390/device/foOutbd","18388/"].entries())await ready(tiles.nth(i),k);
    assert.equal(await page.locator("iframe[inert]").count(),3);
    assert.equal(await tiles.nth(0).locator('option[value="cduR"]:disabled').count(),1);
    const f=await getFrame(tile);
    async function remoteClick(){
      const box=await tile.locator("iframe").boundingBox();
      await page.mouse.click(box.x+box.width/2,box.y+box.height/2);
      await page.waitForTimeout(220);
    }
    const enter=async t=>{await t.locator(".guard").click();await page.click("#yes")};
    await remoteClick();
    assert.equal(await f.title(),"0");
    await tile.locator(".guard").click(); await page.keyboard.press("Escape");
    assert.equal(await page.locator("iframe[inert]").count(),3);
    await enter(tile);
    // Let Chromium update the cross-process iframe hit testing after closing the dialog.
    await f.locator("button").click({trial:true});
    await remoteClick();
    await f.waitForFunction(()=>document.title==="1");
    assert.equal(await f.title(),"1");
    await page.click("#lockAll");
    await remoteClick();await page.keyboard.press("Space");assert.equal(await f.title(),"1");
    console.log("Initial click gate and re-lock passed");
    if (await page.isVisible("#fullscreen")) {
      await enter(tile);
      await page.click("#fullscreen");
      // macOS headless Chrome exposes the API but may return "not granted".
      await page.waitForFunction(()=>!!document.fullscreenElement ||
        document.getElementById("notice").textContent.includes("無法切換全螢幕"));
      assert.equal(await page.locator("iframe[inert]").count(),3);
      if (await page.evaluate(()=>!!document.fullscreenElement)) {
        await page.click("#fullscreen");
        await page.waitForFunction(()=>!document.fullscreenElement);
        console.log("Fullscreen entered and exited with controls locked");
      } else {
        assert.equal(await page.locator("#fullscreen").getAttribute("aria-label"),"全螢幕");
        console.log("Browser refused fullscreen. Fallback visible and all three controls locked");
      }
    }
    await enter(tile);await enter(tiles.first());
    assert.equal(await page.locator(".open").count(),1);
    assert(await tile.locator("iframe").evaluate(e=>e.inert));
    await page.evaluate(()=>dispatchEvent(new Event("offline")));
    assert.equal(await page.locator(".open").count(),0);
    await enter(tile);await tile.locator(".reload").click();
    const right=await ready(tile,"18388/");
    assert.equal(await page.locator(".open").count(),0);
    await enter(tile);
    // Simulate an instrument that is already on a particular page.
    await right.evaluate(()=>{document.title="PROG"});
    const rightLoads=()=>requests.filter(path=>path==="18388/").length;
    const loaded=rightLoads();
    const boardDisabled=key=>page.locator('#board option[value="'+key+'"]:disabled').count();
    for (const [mode,slot] of [["single",0],["duo",1],["flight",2],["single",0]]) {
      await page.locator('button[data-layout="'+mode+'"]').click();
      assert.equal(await tiles.count(),slot+1);
      assert.equal(await page.locator(".open").count(),0);
      assert(!right.isDetached(), "Layout dropped the active CDU connection");
      assert(await getFrame(tiles.nth(slot))===right);
      assert.equal(await right.title(),"PROG");
      assert.equal(rightLoads(),loaded);
      assert.equal(await page.locator("iframe[inert]").count(),slot+1);
      assert.equal(await boardDisabled("cduR"),slot);
      assert.equal(await boardDisabled("foInbd"),mode==="flight"?2:0);
    }
    console.log("Layout changes retained the locked right CDU without reconnects");
    for (const [i,k] of ["cduL","cduR","cduC","foInbd","foOutbd","cUpr","cLwr","cptInbd","cptOutbd","efbL","efbR"].entries()){
      await tiles.first().locator("select").selectOption(k);
      await ready(tiles.first(),valid[i]);
    }
    console.log("All 11 views opened against fixtures");
    await tiles.first().locator(".pop").click();await page.click("#no");
    assert.equal(ctx.pages().length,1);
    await tiles.first().locator(".pop").click();
    const next=ctx.waitForEvent("page");
    await page.click("#yes");
    const pop=await next;
    await pop.waitForURL(root+"18390/device/efb-2");
    assert.equal(await pop.evaluate(()=>window.opener),null);
    await pop.close();
    await page.locator('button[data-layout="duo"]').click();
    assert.equal(await tiles.count(),2);
    await ready(tiles.nth(0),"18390/device/cUpr");
    await page.click("#leave");
    assert.equal(await value(),"");
    assert.equal(await page.locator("iframe").count(),0);
    assert((await page.locator("#target").textContent()).includes("另行關閉"));
    console.log("Separate tab and teardown passed");
    for(const [type,count] of [["single",1],["duo",2],["flight",3]]){
      await page.click('input[value="'+type+'"]');
      await submit("192.168.1.21");
      assert.equal(await tiles.count(),count);
      assert.equal(await page.locator("iframe[inert]").count(),count);
      await page.click("#leave");
    }
    console.log("All three preselected layouts opened locked");
    for(const width of [320,390,768,1024,1440]){
      const height=width===1024?1366:860;
      await page.setViewportSize({width,height});
      const fits=()=>page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth);
      assert(await fits());
      // Resizing sets the viewport first. The browser reports the media query on the next render.
      await page.waitForFunction(view=>document.querySelector("input[name=view]:checked").value===view,
                                 width<=680?"single":"flight");
      console.log("Default layout",width);
      await submit("192.168.1.21");
      assert.equal(await tiles.count(),width<=680?1:3);
      for(const mode of ["flight","duo","single"]){
        await page.locator('button[data-layout="'+mode+'"]').click();
        assert(await fits(),width+" "+mode);
        assert(await tiles.evaluateAll(t=>t.every(el=>el.scrollWidth<=el.clientWidth)),width+" "+mode);
      }
      await page.click("#leave");
    }
    assert.deepEqual(new Set(observed),new Set(valid));
    assert.deepEqual(errors,[]);
    console.log("FO station passed. Offline start, 11 FF views, initial lock, click gate, keyboard, one unlock, cancel, offline, reload, no opener, teardown and 15 responsive layouts.");
  }finally{await browser.close()}
}
run().catch(e=>{console.error(e);process.exitCode=1;});
