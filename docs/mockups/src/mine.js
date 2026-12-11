
/* ===================== Reel Tease: Arrange view ===================== */
/* printed text on the panel layer (below the wear); amber values use the tape handwriting like the knob readouts */
function T(s,x,y,sz,col,anchor,w,it){return txt(s,x,y,sz,col,anchor,w,LY.scale,it);}
function HV(s,x,y,sz,anchor){var t=T(s,x,y,sz,AMBL,anchor,700);HWTXT.push([t,sz]);return t;}
/* strip of tape paper: the polygon code of the Stripper model-name strip (stripper_rack.html), parametrised */
var STRIPS=[];
function tapeStrip(x,y,tw,th,rot,seed,label,sz,center,onEdit){
  var g=el('g',{transform:'translate('+x+' '+y+') rotate('+rot+' '+(tw/2)+' '+(th/2)+')'});
  var R=mulberry32(SEED^seed),pts=['0,'+rnd(R,0,2).toFixed(1)],k,q;
  for(k=1;k<=6;k++)pts.push((tw*k/6).toFixed(1)+','+rnd(R,-1,1).toFixed(1));
  for(q=0;q<=4;q++)pts.push((tw+rnd(R,-2.5,2.5)).toFixed(1)+','+(th*q/4).toFixed(1));
  for(k=5;k>=0;k--)pts.push((tw*k/6).toFixed(1)+','+(th+rnd(R,-1,1)).toFixed(1));
  for(q=3;q>=1;q--)pts.push(rnd(R,-2.5,2.5).toFixed(1)+','+(th*q/4).toFixed(1));
  el('polygon',{points:pts.join(' '),fill:'#000',opacity:.55,transform:'translate(.8 1.8)',filter:'url(#wb3)'},g);
  el('polygon',{points:pts.join(' '),fill:'#d9cfa6',opacity:.9},g);
  for(var f=0;f<6;f++)el('line',{x1:rnd(R,0,tw*.3),x2:rnd(R,tw*.6,tw),y1:rnd(R,2,th-2),y2:rnd(R,2,th-2),stroke:'#8f8560',opacity:rnd(R,.08,.2),'stroke-width':.5},g);
  var t=el('text',{x:center?tw/2:12,y:th*.68,'text-anchor':center?'middle':'start',fill:'#2b2620'},g);
  var S={t:t,max:tw-24,s:label,sz:sz,g:g};STRIPS.push(S);
  if(onEdit){g.style.cursor='text';el('title',{},g).textContent='Click to rename';
    g.addEventListener('click',function(e){e.stopPropagation();editText(g,S.s,function(v){S.s=v.slice(0,20)||S.s;onEdit(S.s);fitTapes();},{max:20,minw:120,color:'#2b2620',bg:'#d9cfa6',border:'#8f8560',font:'400 '+Math.round(16*TAPEFONTS[TAPEFONT])+'px \''+TAPEFONT+'\',cursive'});});}
  fitTapes();return S;
}
/* name cut by measured width (never by character count), ends with an ellipsis */
function fitTapes(){STRIPS.forEach(function(S){var t=S.t,fam="'"+TAPEFONT+"',cursive",k=NORM[TAPEFONT]||TAPEFONTS[TAPEFONT];
  t.setAttribute('font-family',fam);t.setAttribute('font-size',(S.sz*k).toFixed(1));t.setAttribute('font-weight',400);
  var base=S.s,txtv=base;t.textContent=txtv;
  if(t.getComputedTextLength()>S.max){var n=base.length;while(n>1){txtv=base.slice(0,n).replace(/[\s_\-.]+$/,'')+'…';t.textContent=txtv;if(t.getComputedTextLength()<=S.max)break;n--;}}});}
/* exclusive choice group */
function excl(items,sel,x,y,w,gap,on){var bs=[],cx=x;
  items.forEach(function(it,i){var ww=it[1]||w;cx+=ww/2;var b=choice(cx,y,it[0],i===sel,function(){if(on&&on(i)===false)return;bs.forEach(function(o,j){o._on=(j===i);o._paint(o._on);});},ww);bs.push(b);cx+=ww/2+gap;});return bs;}

/* ===================== view machinery =====================
   Every view owns its own box layer, silkscreen layer and control group; the wear, the screws and the header are shared.
   LY is swapped while a view is drawn, so box()/T()/btn() put their parts into that view. Hidden views are display:none. */
var LY0=LY,VW=[],VCUR=null,VNOW='arrange',LASTFRONT='arrange';
function beginView(vis,reuse){
  var v={vis:vis};
  if(reuse){v.box=LY0.box;v.scale=LY0.scale;}
  else{v.box=el('g',{},ROOT);v.scale=el('g',{},ROOT);ROOT.insertBefore(v.box,LY0.wear);ROOT.insertBefore(v.scale,LY0.wear);}
  v.ctl=el('g',{},ROOT);v.els=[v.box,v.scale,v.ctl];
  LY={box:v.box,scale:v.scale,wear:LY0.wear,screw:LY0.screw};CUR=v.ctl;VCUR=v.ctl;VW.push(v);return v;}
function endView(){CUR=null;VCUR=null;}
/* module group inside the current view (dims with its IN button, see reg/paint/byp of the Stripper) */
function sub(){var g=document.createElementNS(NS,'g');g.style.transition='opacity .15s';VCUR.appendChild(g);CUR=g;return g;}
function endSub(){CUR=VCUR;}
/* silkscreen text that follows its module when it dims */
function ST(s,x,y,sz,col,anchor,w,hv){var lg=el('g',{},LY.scale);lg.style.transition='opacity .15s';if(CUR)(CUR._x=CUR._x||[]).push(lg);var t=txt(s,x,y,sz,col,anchor,w,lg);if(hv)HWTXT.push([t,sz]);return t;}
/* exclusive-choice button with its own height and text size (copy of choice(), for the big FULL CALIBRATION / STOP buttons) */
function bigChoice(cx,cy,label,on,cb,w,h,fs,faceCol){var x=cx-w/2,y=cy-h/2;
  var g=el('g',{style:'cursor:pointer'});
  var bi=++CTRL;aluBtnGap(g,x,y,w,h,bi);var ps=pressShadow(g,x,y,w,h,2);
  var r=el('rect',{x:x,y:y,width:w,height:h,rx:2,stroke:'#b8b8bb'},ps.face);aluBtnOverlay(ps.face,x,y,w,h,bi);
  var t=txt(label,cx,cy+fs*.36,fs,'#1a1a1c','middle',900,ps.face);
  g._on=on;g._paint=function(o){r.setAttribute('fill',o?AMBL:(faceCol||'#9a9ca1'));t.setAttribute('fill',o?'#2a1d05':'#1a1a1c');ps.paint(o);};
  g._paint(on);g.addEventListener('click',function(){cb(g);});return g;
}
function disable(b,o){b.style.opacity=o||.32;b.style.pointerEvents='none';}
var VALIDV=['arrange','prepare','calibrate','settings'],HB=[];
function setView(n){
  if(VALIDV.indexOf(n)<0)n='arrange';
  VNOW=n;if(n!=='settings')LASTFRONT=n;
  VW.forEach(function(v){var on=v.vis.indexOf(n)>=0;v.els.forEach(function(e){e.style.display=on?'':'none';});});
  HB.forEach(function(b,i){b._on=(VALIDV[i]===n);b._paint(b._on);});
  HTITLE.textContent=n==='settings'?'SETTINGS':'REEL TEASE';
  HSUB.textContent=n==='settings'?'REEL TEASE  ·  CASSETTE PLANNER  ·  PLAYBACK DECK':'CASSETTE PLANNER  ·  PLAYBACK DECK';
  svg.setAttribute('aria-label','Reel Tease, '+n.charAt(0).toUpperCase()+n.slice(1)+' view, Fairy Tapes rack panel');
  fitTapes();
  try{var q=location.search.replace(/[?&]view=\w*/,'').replace(/^&/,'?');q+=(q?'&':'?')+'view='+n;history.replaceState(null,'',location.pathname+q+location.hash);}catch(e){}
}
function hlink(label,x,wd,tip,to,col){var g=el('g',{style:'cursor:pointer'});el('title',{},g).textContent=tip;
  el('rect',{x:x-wd,y:66,width:wd+2,height:18,fill:'transparent'},g);txt(label,x,78,11,col||DIMW,'end',700,g);
  if(to)g.addEventListener('click',function(){setView(to==='front'?LASTFRONT:to);});return g;}

/* ---- header (shared): subtitle; the three view buttons and the SETTINGS link on the front; tab + BACK on the back panel ---- */
beginView(VALIDV,false);
var HSUB=T('CASSETTE PLANNER  ·  PLAYBACK DECK',966,46,13,W,'end',700);
endView();
beginView(['arrange','prepare','calibrate'],false);
[['ARRANGE','arrange'],['PREPARE','prepare'],['CALIBRATE','calibrate']].forEach(function(a,i){
  HB.push(choice(632+i*98,70,a[0],i===0,function(){setView(a[1]);},92));});
hlink('SETTINGS  →',966,84,'Turn the panel around: audio device, presets, deck control','settings');
endView();
beginView(['settings'],false);
hlink('SETTINGS',900,60,'',null,W);
hlink('←  BACK',966,70,'Back to the front panel','front');
endView();

/* ======================= ARRANGE ======================= */
beginView(['arrange'],true);

/* ---- service strip ---- */
box(24,94,952,54,'SESSION','bottom');
T('PROJECT',48,112,9,DIMW,'start',700);tapeStrip(44,117,170,26,-1.2,0x99,'night drive',14,false,function(){});
T('CASSETTE',262,112,9,DIMW,'start',700);HV('C90 · TYPE II',262,134,15,'start');
T('OUTPUT',452,112,9,DIMW,'start',700);HV('RME UCX II · 3-4',452,134,15,'start');
T('QUICK CHECK',770,112,9,DIMW,'start',700);
el('circle',{cx:776,cy:130,r:3.4,fill:GRN,stroke:'#000','stroke-width':.6});T('CHAIN READY',788,134,13,W,'start',800);

/* ---- programs ---- */
var STC={READY:GRN,ADAPT:AMBL,FINISH:'#9fe03a',WARNING:RED};
var PROG=[
 {name:'PROGRAM A',x:24,used:'43:12',n:43,rows:[['1','Golden Brown','The Stranglers','3:27','2.0 s','READY'],['2','Spellbound','Siouxsie','3:18','3.5 s','ADAPT'],['3','Atmosphere','Joy Division','4:10','4.0 s','READY'],['4','Ghost Rider','Suicide','2:34','2.0 s','FINISH']]},
 {name:'PROGRAM B',x:512,used:'44:06',n:44,rows:[['1','A Forest','The Cure','5:54','2.5 s','READY'],['2','Marian','The Sisters of Mercy','5:42','4.0 s','ADAPT'],['3','All Cats Are Grey','The Cure','5:28','2.0 s','READY'],['4','In the Flat Field','Bauhaus','5:00','3.0 s','WARNING']]}];
PROG.forEach(function(p){var x0=p.x;box(x0,162,464,190,p.name,'bottom');
  T('CAPACITY',x0+16,187,9,DIMW,'start',700);
  for(var i=0;i<45;i++)el('rect',{x:x0+76+i*6,y:178,width:4.6,height:11,rx:.8,fill:i<p.n?AMBL:OFFL,stroke:'#000','stroke-width':.6});
  HV(p.used+' / 45:00',x0+448,189,13,'end');
  T('#',x0+18,208,9,DIMW,'start',700);T('TITLE',x0+44,208,9,DIMW,'start',700);T('TIME',x0+296,208,9,DIMW,'end',700);T('PAUSE',x0+352,208,9,DIMW,'end',700);T('STATUS',x0+372,208,9,DIMW,'start',700);
  p.rows.forEach(function(r,i){var y=214+i*30;
    T(r[0],x0+18,y+19,14,W,'start',900);T(r[1],x0+44,y+13,13,W,'start',800);T(r[2],x0+44,y+26,10,DIMW,'start',700);
    T(r[3],x0+296,y+19,13,W,'end',800);HV(r[4],x0+352,y+19,12,'end');
    el('circle',{cx:x0+376,cy:y+15,r:3.4,fill:STC[r[5]],stroke:'#000','stroke-width':.6});T(r[5],x0+386,y+19,11,W,'start',800);
    if(i<3)el('path',{d:'M'+(x0+16)+' '+(y+30)+' H'+(x0+448),stroke:DIMW,'stroke-width':1,opacity:.22},LY.scale);});});

/* ---- bottom row ---- */
var BY=366,BH=166;
/* PREVIEW */
box(24,BY,262,BH,'PREVIEW','bottom');
T('TRANSITION',40,388,9,DIMW,'start',700);HV('2 / 11',270,390,13,'end');
T('Spellbound',40,414,15,W,'start',800);T('Siouxsie',40,427,10,DIMW,'start',700);
T('Atmosphere',270,414,15,W,'end',800);T('Joy Division',270,427,10,DIMW,'end',700);
T('→',155,413,14,AMBL,'middle',800);
(function(){var x=40,w=230,tot=23.5,wt=10/tot*w,wg=3.5/tot*w,wi=10/tot*w,y=442;
  el('rect',{x:x,y:y,width:wt-2,height:16,rx:2,fill:'#d4d1c5',stroke:'#000','stroke-width':.6});
  el('rect',{x:x+wt,y:y,width:wg-2,height:16,rx:2,fill:OFFL,stroke:'#000','stroke-width':.6});
  el('rect',{x:x+wt+wg,y:y,width:wi,height:16,rx:2,fill:AMBL,stroke:'#000','stroke-width':.6});
  [['10 s','TAIL',x+wt/2],['3.5 s','GAP',x+wt+wg/2],['10 s','INTRO',x+wt+wg+wi/2]].forEach(function(c){HV(c[0],c[2],482,13,'middle');T(c[1],c[2],496,9,W,'middle',800);});})();

/* LEVEL TO TAPE */
box(714,BY,262,BH,'LEVEL TO TAPE','bottom');
var lmL=ledRow(394,'L',dbCol),lmR=ledRow(410,'R',dbCol);
setLeds(lmL,dbN(-9.5));setLeds(lmR,dbN(-11.5));
[-60,-36,-18,-6,0].forEach(function(d,i){var idx=Math.round((d+60)/(66/(N-1)));txt((d>0?'+':'')+d,LX+idx*STEP,430,9,DIMW,'middle',700);});
el('path',{d:'M730 446 H960',stroke:DIMW,'stroke-width':1,opacity:.25},LY.scale);
[['-15.8','LUFS-I',768],['-2.0','VU',845],['+3.1 dB','MARGIN',922]].forEach(function(c){HV(c[0],c[2],474,15,'middle');T(c[1],c[2],490,9,W,'middle',800);});
el('path',{d:'M806 456 V496 M883 456 V496',stroke:DIMW,'stroke-width':1,opacity:.22},LY.scale);

/* TRANSPORT: the cassette in the Fairy style, with the mechanical buttons under it */
box(298,BY,404,BH,'TRANSPORT','bottom');
(function(){var cx=500,x=350,y=378,cw=300,ch=100;
  el('rect',{x:x,y:y+4,width:cw,height:ch,rx:8,fill:'#000',opacity:.85,filter:'url(#bs)'});
  el('rect',{x:x,y:y,width:cw,height:ch,rx:8,fill:ALU.base,stroke:'#4c4c50','stroke-width':1.2});
  el('rect',{x:x+1,y:y+1,width:cw-2,height:ch-2,rx:7,fill:'none',stroke:'#fff','stroke-width':1,opacity:.07});
  [[x+11,y+11],[x+cw-11,y+11],[x+11,y+ch-11],[x+cw-11,y+ch-11]].forEach(function(p){el('circle',{cx:p[0],cy:p[1],r:3.4,fill:'#101011',stroke:'#4c4c50','stroke-width':.8});el('line',{x1:p[0]-2.4,y1:p[1],x2:p[0]+2.4,y2:p[1],stroke:'#4c4c50','stroke-width':.7});});
  tapeStrip(x+30,y+8,cw-60,34,-.6,0x5c,'NIGHT DRIVE · SIDE A · C90',13,true,null);
  /* window with the two reels */
  var wx=x+48,wy=y+48,ww=cw-96,wh=40;
  el('rect',{x:wx,y:wy,width:ww,height:wh,rx:10,fill:'#08080a',stroke:'#4c4c50','stroke-width':1.2});
  function reel(rx,ry,pack){
    el('circle',{cx:rx,cy:ry,r:pack,fill:'#3a2c20'});el('circle',{cx:rx,cy:ry,r:pack,fill:'none',stroke:'#000',opacity:.5,'stroke-width':1});
    el('circle',{cx:rx,cy:ry,r:11,fill:'#d4d1c5'});el('circle',{cx:rx,cy:ry,r:7.4,fill:'#08080a'});
    for(var i=0;i<6;i++){var a=polar(rx,ry,7.4,i*60),b=polar(rx,ry,4.2,i*60);el('line',{x1:a[0],y1:a[1],x2:b[0],y2:b[1],stroke:'#d4d1c5','stroke-width':2.2,'stroke-linecap':'butt'});}
    el('circle',{cx:rx,cy:ry,r:2.2,fill:'#08080a'});}
  reel(wx+34,wy+wh/2,18);reel(wx+ww-34,wy+wh/2,13);
  el('path',{d:'M'+(wx+34)+' '+(wy+wh/2+18)+' L'+(wx+ww-34)+' '+(wy+wh/2+13),stroke:'#3a2c20','stroke-width':1.4,fill:'none'});
  var c1=el('text',{x:cx,y:wy+19,'text-anchor':'middle','font-size':16,fill:AMBL,'font-weight':700,'font-family':FONT});c1.textContent='1:48';HWTXT.push([c1,16]);
  txt('REMAINING',cx,wy+31,8,DIMW,'middle',700);
  /* bottom trapezoid of the shell */
  el('path',{d:'M'+(x+36)+' '+(y+ch)+' L'+(x+52)+' '+(y+ch-9)+' H'+(x+cw-52)+' L'+(x+cw-36)+' '+(y+ch)+' Z',fill:'#161617',stroke:'#4c4c50','stroke-width':1});
  [x+84,x+cw-84].forEach(function(px){el('circle',{cx:px,cy:y+ch-4.5,r:2.2,fill:'#050505'});});
})();
var TR=excl([['STOP',54],['REW',54],['PLAY SIDE',96],['FF',54]],2,500-(54+54+96+54+30)/2,508,0,10);

/* ---- action row ---- */
box(24,544,952,54,'LAYOUT TOOLS','bottom');
(function(){var ws=[110,130,130,110,100],x=500-(110+130+130+110+100+4*14+16)/2,add=choice(x+55,570,'ADD TRACKS',false,function(){},110);
  el('path',{d:'M'+(x+110+14)+' 556 V584',stroke:DIMW,'stroke-width':1,opacity:.35});
  var cx=x+110+30;
  excl([['PRESERVE ORDER',130],['BALANCE SIDES',130],['FILL A FIRST',110],['OPTIMIZE',100]],1,cx,570,0,14);})();

endView();
