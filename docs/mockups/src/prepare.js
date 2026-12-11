/* ======================= PREPARE ======================= */
function sg(n,d){d=d===undefined?1:d;return (n>0?'+':'')+n.toFixed(d);}
function lin(a,b,unit,dec){return withNum(function(v){return sg(a+v*(b-a),dec)+unit;},function(v){return a+v*(b-a);});}
/* exclusive choice at explicit centres: items [label,cx,w] */
function EX(y,items,sel,on){var bs=[];items.forEach(function(it,i){bs.push(choice(it[1],y,it[0],i===sel,function(){bs.forEach(function(o,j){o._on=(j===i);o._paint(o._on);});if(on)on(i);},it[2]));});return bs;}
function vsep(x,y0,y1){el('path',{d:'M'+x+' '+y0+' V'+y1,stroke:DIMW,'stroke-width':1,opacity:.22},LY.scale);}
function hsep(x0,x1,y,o){el('path',{d:'M'+x0+' '+y+' H'+x1,stroke:DIMW,'stroke-width':1,opacity:o||.22},LY.scale);}

beginView(['prepare'],false);
/* ---- flow and trim controls ---- */
box(24,94,952,62,'FLOW','bottom');
T('ANALYZE  →  PREPARE  →  PLAY TO TAPE',40,112,9,DIMW,'start',700);
EX(130,[['ANALYZE',78,76],['PREPARE ALL',186,96],['APPLY ALL',300,88]],2);
T('→',127,134,12,DIMW,'middle',800);T('→',245,134,12,DIMW,'middle',800);
vsep(358,106,146);
T('INTENSITY',372,112,9,DIMW,'start',700);
EX(130,[['GENTLE',401,58],['NORMAL',462,58],['STRONG',523,58]],1);
vsep(566,106,146);
T('LEVEL-MATCHED  A / B',580,112,9,DIMW,'start',700);
EX(130,[['ORIGINAL',616,72],['PREPARED',691,72]],1);
vsep(740,106,146);
T('TRIM TARGET',754,112,9,DIMW,'start',700);
var trimV=HV('-16.0',892,112,13,'end');
EX(130,[['PEAK',774,40],['RMS',817,40],['LUFS-I',866,52]],2,function(i){trimV.textContent=['-1.0 dBFS','-18.0 dB','-16.0 LU'][i];});
trimV.textContent='-16.0 LU';
vsep(906,106,146);
var linkB=btn(930,124,'LINKED',true,function(b){toggle(b);});

/* ---- track table ---- */
var TK=[
 ['A','1','Golden Brown','The Stranglers','3:27',-14.2,-16.0,-1.8,-0.4,'READY',-2.4,3.4,true, {g:-1.8,t:0,gl:0,d:0,pk:0}],
 ['A','2','Spellbound','Siouxsie','3:18',-12.6,-16.0,-3.4,-0.1,'ADAPT',-2.0,2.8,false,{g:-3.4,t:1.0,gl:1.2,d:0,pk:0}],
 ['A','3','Atmosphere','Joy Division','4:10',-19.8,-16.0,3.8,-1.2,'READY',-1.7,4.1,true, {g:3.8,t:0,gl:0,d:0,pk:0}],
 ['A','4','Ghost Rider','Suicide','2:34',-11.4,-16.0,-4.6,-0.2,'FINISH',-2.2,2.6,true, {g:-4.6,t:-0.5,gl:2.0,d:25,pk:1.4}],
 ['B','1','A Forest','The Cure','5:54',-17.1,-16.0,1.1,-0.8,'READY',-2.8,3.9,true, {g:1.1,t:0,gl:0,d:0,pk:0}],
 ['B','2','Marian','The Sisters of Mercy','5:42',-13.8,-16.0,-2.2,-0.3,'ADAPT',-2.1,3.0,true, {g:-2.2,t:1.5,gl:1.0,d:0,pk:0}],
 ['B','3','All Cats Are Grey','The Cure','5:28',-16.4,-16.0,0.4,-0.9,'READY',-2.5,3.5,true, {g:0.4,t:0,gl:0,d:0,pk:0}],
 ['B','4','In the Flat Field','Bauhaus','5:00',-9.8,-16.0,-6.2,0.6,'WARNING',0.4,-0.6,true, {g:-6.2,t:1.0,gl:1.8,d:20,pk:2.0}]];
box(24,166,952,156,'TRACK TABLE','bottom');
T('LUFS-I',420,176,9,DIMW,'middle',700);T('ESTIMATED AT THE DECK',773,176,9,DIMW,'middle',700);
[['SIDE',38,'start'],['#',68,'start'],['TITLE',84,'start'],['ARTIST',196,'start'],['TIME',322,'end'],['MEASURED',388,'end'],['SUGGESTED',462,'end'],['GAIN',522,'end'],['TP SRC',582,'end'],['CLASS',596,'start'],['DECK VU',740,'end'],['MARGIN',806,'end'],['TRIM',828,'start']].forEach(function(h){T(h[0],h[1],187,9,DIMW,h[2],700);});
T('→',402,187,10,DIMW,'middle',800);
hsep(36,964,192,.4);
function rowY(i){return 206+i*14+(i>=4?8:0);}
var SEL=7,selHL=el('rect',{x:33,y:rowY(7)-11,width:934,height:13.5,rx:3,fill:'none',stroke:AMBL,'stroke-width':1,opacity:.7},LY.scale);
var APIS={gain:{},tone:{},glue:{},dens:{},pk:{}},REPL,REPT;
function selectTrack(i){SEL=i;selHL.setAttribute('y',rowY(i)-11);var t=TK[i],p=t[13];
  APIS.gain.set((p.g+12)/24);APIS.tone.set((p.t+6)/12);APIS.glue.set(p.gl/4);APIS.dens.set(p.d/100);APIS.pk.set(p.pk/2);
  REPL.textContent='REPORT · '+t[0]+t[1]+' '+t[2].toUpperCase()+':';
  var a=['DC 20 Hz','GAIN '+sg(p.g)+' dB'];if(p.t)a.push('TONE '+sg(p.t)+' dB @ 8 kHz');if(p.gl)a.push('GLUE '+p.gl.toFixed(1)+' dB GR');if(p.d)a.push('DENSITY '+p.d+' %');if(p.pk)a.push('PEAK CONTROL '+p.pk.toFixed(1)+' dB'+(p.pk>=2?' (CAP)':''));a.push('CAL OUT -4.0 dB');
  if(t[9]==='WARNING')a.push('STILL > 0 dBFS');
  REPT.textContent=a.join('  ·  ');}
TK.forEach(function(t,i){var y=rowY(i);
  T(t[0],44,y,11,W,'start',900);T(t[1],70,y,11,W,'start',800);T(t[2],84,y,11,W,'start',800);T(t[3],196,y,9,DIMW,'start',700);T(t[4],322,y,11,W,'end',800);
  T(t[5].toFixed(1),386,y,11,W,'end',800);HV(t[6].toFixed(1),458,y+1,13,'end');T(sg(t[7]),522,y,11,W,'end',800);
  T(sg(t[8]),582,y,11,t[8]>0?RED:W,'end',800);
  el('circle',{cx:602,cy:y-3.5,r:3.2,fill:STC[t[9]],stroke:'#000','stroke-width':.6},LY.scale);T(t[9],610,y,11,t[9]==='WARNING'?RED:W,'start',800);
  T(sg(t[10]),740,y,11,t[10]>0?RED:W,'end',800);T(sg(t[11])+' dB',806,y,11,t[11]<0?RED:W,'end',800);
  /* link indicator: two rings overlapping = linked to the group trim, two rings apart (amber) = unlinked */
  var lc=t[12]?DIMW:AMBL,d=t[12]?3:5.5;
  el('circle',{cx:834-d/2,cy:y-3.5,r:3.2,fill:'none',stroke:lc,'stroke-width':1.1},LY.scale);el('circle',{cx:834+d/2,cy:y-3.5,r:3.2,fill:'none',stroke:lc,'stroke-width':1.1},LY.scale);
  T(t[12]?'LINKED':'UNLINKED',846,y,9,t[12]?DIMW:AMBL,'start',800);
  if(i!==3&&i!==7)hsep(36,964,y+3.5,.14);
  var hit=el('rect',{x:33,y:y-11,width:934,height:13.5,fill:'transparent',style:'cursor:pointer'});hit.addEventListener('click',function(){selectTrack(i);});
});

/* ---- guard: a track clips, playback is blocked until it is fixed or overridden ---- */
box(24,336,952,30,'PLAYBACK GUARD','bottom');
el('circle',{cx:44,cy:351,r:4,fill:RED,stroke:'#000','stroke-width':.6},LY.scale);
T('1 TRACK CLIPS > 0 dBFS — PLAYBACK BLOCKED',56,355,11,RED,'start',800);
el('circle',{cx:560,cy:351,r:3.4,fill:AMBL,stroke:'#000','stroke-width':.6},LY.scale);
T('DIGITAL ESTIMATES  ·  ANALOG: NOT CALIBRATED',570,355,10,W,'start',800);
choice(930,351,'OVERRIDE',false,function(b){toggle(b);},84);

/* ---- advanced chain ---- */
box(24,376,952,150,'ADVANCED CHAIN','bottom');
var STG=['DC / SUBSONIC','GAIN','TONE','GLUE','DENSITY','PEAK CONTROL','CAL OUT'],KCY=430;
STG.forEach(function(nm,i){var x0=40+131*i,kx=x0+82,g=sub();
  if(i>0)el('path',{d:'M'+(x0-9)+' 394 l4 4 l-4 4',fill:'none',stroke:DIMW,'stroke-width':1.4,'stroke-linecap':'round','stroke-linejoin':'round',opacity:.7},LY.scale);
  ST(nm,x0+4,398,11,W,'start',800);
  var K={r:15};
  if(i===0){ST('20 Hz',kx,KCY+6,14,AMBL,'middle',700,true);ST('HIGH-PASS',kx,KCY+22,9,DIMW,'middle',700);}
  if(i===1)knob(kx,KCY,'GAIN',.5,'-12','+12','',{r:15,def:.5,fmt:lin(-12,12,' dB',1),api:APIS.gain});
  if(i===2)knob(kx,KCY,'TILT',.5,'-6','+6','',{r:15,def:.5,fmt:lin(-6,6,' dB',1),api:APIS.tone});
  if(i===3)knob(kx,KCY,'AMOUNT',0,'0','4','',{r:15,def:0,fmt:lin(0,4,' dB',1),api:APIS.glue});
  if(i===4)knob(kx,KCY,'AMOUNT',0,'0','100','',{r:15,def:0,fmt:withNum(function(v){return Math.round(v*100)+' %';},function(v){return v*100;}),api:APIS.dens});
  if(i===5)knob(kx,KCY,'REDUCTION',0,'0','2','',{r:15,def:0,fmt:lin(0,2,' dB',1),api:APIS.pk});
  if(i===6){ST('-4.0 dB',kx,KCY+6,14,AMBL,'middle',700,true);ST('FROM CALIBRATION',kx,KCY+22,9,DIMW,'middle',700);}
  endSub();byp(x0+22,KCY,g);});
hsep(40,960,492,.3);
var RT0=T('',40,510,10,W,'start',700);REPL=el('tspan',{fill:AMBL,'font-weight':800},RT0);REPT=el('tspan',{dx:12},RT0);
selectTrack(7);
endView();

/* ======================= TRANSPORT + LEVEL STRIP (Prepare and Calibrate): transport and meter stay visible while working ======================= */
beginView(['prepare','calibrate'],false);
box(24,538,576,60,'TRANSPORT','bottom');
(function(){var x=40,y=548,cw=150,ch=42;
  el('rect',{x:x,y:y+3,width:cw,height:ch,rx:5,fill:'#000',opacity:.85,filter:'url(#bs)'});
  el('rect',{x:x,y:y,width:cw,height:ch,rx:5,fill:ALU.base,stroke:'#4c4c50','stroke-width':1.2});
  el('rect',{x:x+1,y:y+1,width:cw-2,height:ch-2,rx:4,fill:'none',stroke:'#fff','stroke-width':1,opacity:.07});
  tapeStrip(x+10,y+3,cw-20,17,-.4,0x5d,'NIGHT DRIVE · A · C90',9,true,null);
  var wx=x+24,wy=y+23,ww=cw-48,wh=15;
  el('rect',{x:wx,y:wy,width:ww,height:wh,rx:6,fill:'#08080a',stroke:'#4c4c50','stroke-width':1});
  [[wx+18,6.8],[wx+ww-18,5.4]].forEach(function(r){el('circle',{cx:r[0],cy:wy+wh/2,r:r[1],fill:'#3a2c20'});el('circle',{cx:r[0],cy:wy+wh/2,r:4.2,fill:'#d4d1c5'});el('circle',{cx:r[0],cy:wy+wh/2,r:2.6,fill:'#08080a'});});
})();
HV('1:48',232,568,17,'middle');T('REMAINING',232,583,9,DIMW,'middle',700);
vsep(268,552,588);
excl([['STOP',54],['REW',54],['PLAY SIDE',96],['FF',54]],2,292,568,0,10);
box(612,538,364,60,'LEVEL TO TAPE','bottom');
LX=640;STEP=12;
var smL=ledRow(556,'L',dbCol),smR=ledRow(570,'R',dbCol);setLeds(smL,dbN(-9.5));setLeds(smR,dbN(-11.5));
[-60,-36,-18,-6,0].forEach(function(d,i){var idx=Math.round((d+60)/(66/(N-1)));T((d>0?'+':'')+d,LX+idx*STEP,586,9,DIMW,'middle',700);});
vsep(824,548,588);
[['-15.8','LUFS-I',855],['-2.0','VU',900],['+3.1','MARGIN dB',947]].forEach(function(c){HV(c[0],c[2],570,14,'middle');T(c[1],c[2],584,9,W,'middle',800);});
endView();
