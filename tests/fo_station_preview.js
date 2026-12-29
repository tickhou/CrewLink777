"use strict";
// Only in the test runner. Keep the offline instrument artwork out of the application.
const {chromium}=require("playwright-core");
const path=require("node:path"),fs=require("node:fs"),{pathToFileURL}=require("node:url");
const draw = require("./fo_sample_instruments");
const {strict:assert} = require("node:assert");
const target=path.resolve(__dirname,"../.build/station/preview");
fs.mkdirSync(target,{recursive:true});
const url=pathToFileURL(path.resolve(__dirname,"../dist/CrewLink777-FO.html")).href;
const chrome=process.env.CHROME_PATH || "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome";
(async()=>{
const browser=await chromium.launch({executablePath:chrome,headless:true,args:["--disable-background-networking","--disable-component-update"]});
try {
  const p=await browser.newPage({viewport:{width:1440,height:900},reducedMotion:"reduce"});
  p.setDefaultTimeout(25000);
  const errors = [];
  p.on("pageerror",e=>errors.push(e.message));
  let requests=0;
  await p.route("**/*",r=>{
    const u=new URL(r.request().url());
    if (u.href===url) return r.continue();
    if(u.hostname!=="192.168.1.20"){errors.push(u.protocol);return r.abort();}
    ++requests;
    return r.fulfill({contentType:"text/html",body:draw(u.port==="18388"?"cduR":u.pathname.split("/").pop())});
  });
  const shot = async (file)=>{
    await p.screenshot({path:path.join(target,file+".png"),fullPage:true});
    console.log("Saved",file);
  };
  await p.goto(url);
  await p.evaluate(()=>Promise.all(Array.from(document.images,img=>img.decode())));
  assert.equal(requests,0);
  await shot("connect");
  for(const id of ["flightdeck","perth","sunset"]){
    await p.click('[data-pic="'+id+'"]');
    if(id!=="sunset")await shot(id);
  }
  await p.setViewportSize({width:390,height:844});
  await shot("mobile");
  await p.setViewportSize({width:1366,height:768});
  await shot("laptop");
  assert.equal(requests,0);
  if(process.env.ENTRY_ONLY) return;
  await p.fill('#address','192.168.1.20');
  await p.click('#enter');
  await p.waitForSelector('iframe[inert]');
  const verify=async (count)=>{
    await p.waitForFunction(n=>document.querySelectorAll("iframe").length===n,count);
    const frames=await p.locator("iframe").elementHandles();
    for(const el of frames) await (await el.contentFrame()).waitForSelector("svg");
  };
  await verify(3);
  // Label sample views across all screenshots. No test data is injected in the release.
  await p.evaluate(()=>{
    const sample=document.createElement("strong");
    sample.setAttribute("style","display:inline-block;background:#343347;color:#e6dcff;border-radius:6px;padding:5px 8px;font-size:12px;white-space:nowrap");
    sample.textContent="離線示意 · 模擬數據";
    document.querySelector("footer").prepend(sample);
  });
  await shot("instruments");
  await p.setViewportSize({width:390,height:844});
  await p.click('button[data-layout=single]');
  await verify(1);await shot("single");
  await p.setViewportSize({width:1366,height:768});
  await p.click('button[data-layout=duo]');
  await verify(2);await shot("duo");
  await p.click('.panel:last-child .guard');
  await shot("confirm");
  await p.click('#yes');await shot("control");
  assert.deepEqual(errors,[]);
}finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1});
