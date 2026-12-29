"use strict";
// Original, static UI fixtures for the station's labelled offline previews.
// No FF screens, scripts, aircraft data or remote resources are used.
const white = "#f4f7ff", black = "#020407", green = "#3cf489", magenta = "#fd58f1";
const cyan = "#56e3ff", muted = "#92a4ba", steel = "#293646";
const seq = (n, draw) => Array.from({length:n}, (_,i) => draw(i)).join("");
const rect = (x,y,w,h,c,stroke="none",r=0,s=1.6) =>
  `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}" fill="${c}" stroke="${stroke}" stroke-width="${s}"/>`;
const label = (x,y,t,size=18,color=white,anchor="middle",weight=600) =>
  `<text x="${x}" y="${y}" text-anchor="${anchor}" font-weight="${weight}" fill="${color}" font-size="${size}">${t}</text>`;
const path = (d,c=white,s=2,f="none",dash="") =>
  `<path d="${d}" stroke="${c}" fill="${f}" stroke-width="${s}" ${dash?'stroke-dasharray="'+dash+'"':""}/>`;
const line = (x,y,X,Y,c=white,s=2,dash="") => path(`M${x} ${y}L${X} ${Y}`,c,s,"none",dash);
const circle = (x,y,r,c=white,s=2,f="none") =>
  `<circle cx="${x}" cy="${y}" r="${r}" fill="${f}" stroke="${c}" stroke-width="${s}"/>`;
const rotate = (x,y,a,inside) => `<g transform="rotate(${a} ${x} ${y})">${inside}</g>`;
const clip = (id,shape,inside) => `<clipPath id="${id}">${shape}</clipPath><g clip-path="url(#${id})">${inside}</g>`;
const polar = (x,y,r,a) => [x+r*Math.sin(a*Math.PI/180),y-r*Math.cos(a*Math.PI/180)];
const arc = (x,y,r,a,b,col,sw=2) => {
  const [sx,sy]=polar(x,y,r,a),[ex,ey]=polar(x,y,r,b);
  return path(`M${sx} ${sy} A${r} ${r} 0 ${b-a>180?1:0} 1 ${ex} ${ey}`,col,sw);
};
const star = (x,y,c) => path(`M${x} ${y-9}l3 6 6 3 -6 3 -3 6 -3 -6 -6 -3 6 -3Z`,c,2,black);
function navigation() {
  const x=280,y=452,r=352;
  let a = label(14,31,"GS",15,white,"start")+label(45,31,475,21,white,"start")
    +label(98,31,"TAS",15,white,"start")+label(138,31,472,21,white,"start")
    +label(14,57,"084°/03",18,white,"start")
    +rotate(53,88,0,path("M53 106V72 M45 81L53 72 61 81"))
    +label(546,30,"DODVE",21,magenta,"end")+label(546,55,"1405.3Z",19,white,"end")
    +label(546,78,"42.0 NM",18,white,"end")
    +label(222,46,"TRK",18,green,"end")+rect(236,18,88,41,black,white)
    +label(280,48,"264",30)+label(338,46,"MAG",18,green,"start")
    +path("M271 60L280 73 289 60Z",white,1.8,white);
  // The upper part of the compass card, rotated to the present track.
  a+=arc(x,y,r,-51,51,white)+seq(21,i=>{
    const hdg=215+i*5,d=hdg-264,major=hdg%10===0;
    return rotate(x,y,d,line(x,100,x,major?84:92,white,2.3)
      +(major?label(x,78,hdg/10,hdg%30===0?23:18):""));
  });
  a+=path("M267 86L267 100 275 100 280 94 285 100 293 100 293 86Z",magenta,2.3)
    +line(x,100,x,430,white,1.5)+line(x,100,x,425,magenta,1.9,"13 8")
    +arc(x,y,r/2,-90,90,"#a5afc0",1.5)
    +label(251,281,"40",17)+label(251,125,"80",17)
    +seq(3,i=>line(271,364-88*i,289,364-88*i,white,2));
  // Selected route, active fix and nearby navaids.
  a+=path("M280 432L280 267Q280 253 270 238L191 113",magenta,4)
    +star(280,267,magenta)+label(295,259,"DODVE",20,magenta,"start")
    +label(295,281,"FL350",16,magenta,"start");
  for(const [sx,sy,name] of [[107,202,"OTHEL"],[436,175,"GEG"],[169,357,"PUW"],[418,369,"COE"]]){
    a+=path(`M${sx-7} ${sy}l4 -7h7l4 7-4 7h-7Z`,cyan,1.7,black)
      +circle(sx,sy,1.5,cyan,1,cyan)+label(sx+11,sy+6,name,16,cyan,"start",500);
  }
  for(const [sx,sy,name] of [[71,303,"KPSC"],[478,246,"KSKA"]])
    a+=circle(sx,sy,8,cyan,1.5)+label(sx+13,sy+6,name,16,cyan,"start",500);
  a+=path("M280 429L266 463H294Z",white,3,black)
    +label(16,443,"MAP",16,green,"start")+label(16,466,"STA",16,cyan,"start")
    +label(16,489,"ARPT",16,cyan,"start")
    +label(16,524,"VOR L",16,cyan,"start")+label(16,548,"GEG",21,cyan,"start")
    +label(544,524,"VOR R",16,cyan,"end")+label(544,548,"PUW",21,cyan,"end")
    +label(x,540,"14:00:00 Z",17,white);
  return a;
}

function primary() {
  const x=254,y=257;
  let a=rect(86,7,347,45,"#111921")
    +line(194,7,194,52,muted,1.5)+line(310,7,310,52,muted,1.5)
    +label(140,35,"SPD",21,green)+label(252,35,"LNAV",21,green)+label(371,35,"VNAV PTH",20,green)
    +label(254,78,"A/P",21,green)+label(52,79,275,26,magenta)+label(450,79,35000,26,magenta);
  // Attitude horizon and pitch ladder, nose two degrees above the horizon.
  let sky=rect(107,94,294,341,"#176fb2")+rect(107,272,294,164,"#8a4d29")
    +line(107,272,401,272,white,3);
  sky+=seq(17,i=>{
    if(i<2||i===8)return "";
    const h=272+(i-8)*17.5,major=i%4===0,l=major?46:i%2?14:25;
    return line(x-l,h,x+l,h,white,major?2.6:1.7)+(major?
      label(x-l-6,h+6,Math.abs(i-8)*2.5,16,white,"end")+label(x+l+6,h+6,Math.abs(i-8)*2.5,16,white,"start"):"");
  });
  a+=clip("horizon",rect(107,94,294,341,"white","none",9),sky)
    +arc(x,y,130,-60,60,white,2)
    +[-60,-45,-30,-20,-10,10,20,30,45,60].map(d=>rotate(x,y,d,line(x,127,x,d%30?119:111))).join("")
    +path("M245 110L254 127 263 110Z",white,1.3,white)
    +path("M245 142L254 128 263 142Z M245 147H263V152H245Z",white,2,black)
    +line(151,257,357,257,magenta,4)+line(x,177,x,337,magenta,4)
    +path("M123 253H195V271H187V261H123Z M385 253H313V271H321V261H385Z",white,2,black)
    +rect(249,252,10,10,black,white);
  a+=rect(9,94,83,341,steel)+rect(413,94,81,341,steel);
  for(let k=0;k<14;k++){
    const speed=340-k*10,h=257+(275-speed)*2.45;
    a+=line(speed%20===0?74:80,h,92,h,white,1.7);
    if(speed%20===0)a+=label(69,h+7,speed,21,white,"end");
    const alt=35600-k*100,fy=257+(35000-alt)*.248;
    if(fy>430)continue;
    a+=line(413,fy,alt%200?421:426,fy,white,1.7);
    if(alt%200===0 && alt!==35000)
      a+=label(488,fy+6,alt,18,white,"end")+line(428,fy-12,488,fy-12,muted,1.3)+line(428,fy+12,488,fy+12,muted,1.3);
  }
  a+=path("M9 234H69L89 257 69 280H9Z",white,2,black)+label(42,267,"275",31)
    +path("M404 244H395L389 257 395 270H404 M92 244H100V270H92",magenta,2.8)
    +path("M493 232H431L414 257 431 282H493Z",white,2,black)
    +label(458,265,"35000",21)+label(50,465,".816",22,white)
    +label(454,466,"STD",22,green)
    +path("M505 120H528L553 222V292L528 394H505Z","none",0,steel)
    +line(506,257,545,257,white,4);
  for(const side of [-1,1]){
    for(const [d,t] of [[23,""],[48,"1"],[67,""],[85,"2"],[105,""],[124,"6"]]){
      a+=line(505,y+d*side,513,y+d*side,white,1.6)+label(523,y+side*d+6,t,16);
    }
  }
  // Heading arc and magenta selection bug.
  a+=arc(x,688,214,-41,41,white,1.8);
  for(let h=225;h<=305;h+=5)
    a+=rotate(x,688,h-264,line(x,474,x,h%10?481:487,white,1.7)+(h%10===0?label(x,505,h/10,17):""));
  return a+path("M245 459L254 473 263 459Z",white,1,white)
    +path("M243 485V474H249L254 480 259 474H265V485Z",magenta,2)
    +label(253,543,"264° MAG",19,magenta);
}

function engines() {
  let a=label(21,34,"TAT",17,cyan,"start")+label(75,34,"−28°C",19,white,"start")
    +label(200,34,"CRZ",19,green)+label(538,34,"14:00Z",18,white,"end");
  for(const [x,n1,egt] of [[93,"88.4",623],[285,"88.3",624]]){
    a+=label(x+11,69,"94.5",21,green);
    for(const [cy,p,value] of [[145,.835,n1],[307,.64,egt]]){
      const start=90,end=90+226*p;
      const [ex,ey]=polar(x,cy,64,end);
      a+=path(`M${x} ${cy}h64 A64 64 0 ${end-start>180?1:0} 1 ${ex} ${ey}Z`,"none",0,"#4b5660")
        +arc(x,cy,64,90,316,white,2.3)+arc(x,cy,65,307,317,"#ff5151",5)
        +line(x,cy,ex,ey,white,3)+rect(x-14,cy-37,87,37,black,white)
        +label(x+65,cy-10,value,25,white,"end");
      if(cy===145)a+=rotate(x,cy,291,path(`M${x} ${cy-77}v23`,green,4));
    }
  }
  a+=label(189,164,"N1",20,cyan)+label(189,326,"EGT",20,cyan);
  for(const [i,key,n,m] of [[0,"N2","93.7","93.7"],[1,"FF","3.4","3.4"]]){
    const h=411+i*48;
    a+=label(189,h,key,20,cyan);
    for(const [x,val] of [[92,n],[287,m]])a+=rect(x-43,h-26,86,36,black,white)+label(x,h,val,23);
  }
  a+=line(384,74,384,467,steel,1.5)+label(460,316,"FLAPS",17,cyan)
    +rect(426,330,68,39,black,green)+label(460,357,"UP",22,green)
    +label(460,413,"GEAR",17,cyan)+rect(426,425,68,39,black,green)+label(460,452,"UP",22,green)
    +line(21,487,539,487,steel,2)+label(22,524,"FUEL QTY",18,cyan,"start")+label(132,524,"26.5",24,white,"start")
    +label(208,524,"KG × 1000",16,cyan,"start")+label(540,524,"TOTAL",16,cyan,"end");
  return a;
}

function cdu() {
  let a=rect(5,3,550,724,"#2c2d2e","#53565b",20,3)
    +rect(56,22,448,353,"#121518","#515458",11,2)+rect(66,32,428,333,"#010506","#080b0d",6);
  const row=(n,left,middle,right,c=white,small=false)=>{
    const h=59+n*22.4,sz=small?14.5:21;
    return label(78,h,left,sz,c,"start")+label(280,h,middle,sz,c)+label(482,h,right,sz,c,"end");
  };
  a+=row(0,"","PROGRESS","1/3")
    +row(1,"FROM   ALT","ATA","FUEL",cyan,true)+row(2,"MLP  35000","1348Z","27.9")
    +row(3,"TO     DTG","ETA","FUEL",cyan,true)+row(4,"DODVE   42","1405Z","25.9",magenta)
    +row(5,"NEXT","ETA","FUEL",cyan,true)+row(6,"EPH    123","1416Z","24.7")
    +row(7,"DEST","ETA","FUEL",cyan,true)+row(8,"KSEA   233","1430Z","23.2")
    +row(9,"WIND","","TAS",cyan,true)+row(10,"084°/03","","472KT",green)
    +row(11,"FUEL QTY","","T/D",cyan,true)+row(12,"26.5","","1419Z/150NM");
  for(let i=0;i<6;i++)for(const x of [16,510]){
    let h=97+44.8*i;
    a+=rect(x,h-12,34,24,"#111315","#575b60",4,1.3)+line(x+7,h,x+27,h,"#bfc7c7",2);
  }
  function key(x,y,w,h,s,round=false,sz=16){
    let k=rect(x,y+2,w,h,"#08090a","none",round?h/2:5)
      +rect(x,y,w,h,round?"#27282a":"#171a1c","#636567",round?h/2:5,1.4);
    const rows=s.split("|");
    return k+rows.map((t,i)=>label(x+w/2,y+h/2+sz*.35+(i-(rows.length-1)/2)*(sz+1),t,sz,"#f0f1e8")).join("");
  }
  for (const [i,k] of ["INIT|REF","RTE","DEP|ARR","ALTN","VNAV","FIX","LEGS","HOLD","COMM","PROG"].entries())
    a+=key(20+i%5*81,392+Math.floor(i/5)*43,72,36,k,false,14);
  a+=rect(457,418,54,6,"#121619","none",2)+key(448,435,73,34,"EXEC",false,15);
  a+=key(20,480,72,36,"MENU",false,14)+key(101,480,72,36,"NAV|RAD",false,14)
    +key(20,524,72,36,"PREV|PAGE",false,14)+key(101,524,72,36,"NEXT|PAGE",false,14);
  for(const [i,k] of [..."123456789.0±"].entries())
    a+=key(21+54*(i%3),570+37*Math.floor(i/3),35,33,k,true,18);
  const alpha=[..."ABCDEFGHIJKLMNOPQRSTUVWXYZ","SP","DEL","/","CLR"];
  for(const [i,k] of alpha.entries())
    a+=key(222+64*(i%5),480+40*Math.floor(i/5),55,32,k,false,k.length>1?14:18);
  return a;
}

module.exports = key => {
  const render = {foInbd:navigation,foOutbd:primary,cUpr:engines};
  const draw = Object.hasOwn(render,key) ? render[key] : cdu;
  return `<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<style>html,body{margin:0;height:100%;overflow:hidden;background:#000}svg{display:block;width:100%;height:100%;font-family:Menlo,Consolas,"Courier New",monospace;white-space:pre;font-variant-numeric:tabular-nums}</style></head>
<body><svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 560 ${draw===cdu?730:560}" preserveAspectRatio="xMidYMid meet">${draw()}</svg></body></html>`;
};
