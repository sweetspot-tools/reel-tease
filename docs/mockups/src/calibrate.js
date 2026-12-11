/* ======================= CALIBRATE ======================= */
beginView(['calibrate'],false);
/* ---- signal path, drawn like the Routing card of the back panel: white 2 px lines, arrows into blocks, sockets as rings ---- */
box(24,94,952,116,'SIGNAL PATH','bottom');
var NODES=[['APP OUT','PLAYER  ·  L R'],['INTERFACE OUT','OUT 3-4  ·  L R'],['DECK IN','LINE IN  ·  L R'],['TAPE','C90 TYPE II'],['DECK OUT / MONITOR','MONITOR  ·  L R'],['INTERFACE IN','IN 1-2  ·  L R'],['APP','RECORDER  ·  L R']];
var NG=[],CG=[],NX=function(i){return 41+135*i;},NY=122,NH=38,NW=108,LINEY=141;
NODES.forEach(function(n,i){var g=el('g',{},LY.scale);g.style.transition='opacity .2s';var x=NX(i);
  if(i===3){el('rect',{x:x,y:NY,width:NW,height:NH,rx:5,fill:ALU.base,stroke:'#4c4c50','stroke-width':1.6},g);
    [x+20,x+NW-20].forEach(function(rx){el('circle',{cx:rx,cy:NY+19,r:8,fill:'#3a2c20'},g);el('circle',{cx:rx,cy:NY+19,r:5,fill:'#d4d1c5'},g);el('circle',{cx:rx,cy:NY+19,r:3,fill:'#08080a'},g);});
    el('line',{x1:x+20,y1:NY+27,x2:x+NW-20,y2:NY+25,stroke:'#3a2c20','stroke-width':1.2},g);}
  else el('rect',{x:x,y:NY,width:NW,height:NH,rx:5,fill:'none',stroke:W,'stroke-width':2},g);
  txt(n[0],x+NW/2,NY+(i===3?12:16),n[0].length>14?9.5:11,W,'middle',800,g);
  txt(n[1],x+NW/2,NY+(i===3?NH+13:30),9,DIMW,'middle',700,g);
  NG.push(g);});
for(var ci=0;ci<6;ci++){(function(i){var g=el('g',{},LY.scale);g.style.transition='opacity .2s';var xs=NX(i)+NW,xe=NX(i+1);
  el('path',{d:'M'+xs+' '+LINEY+' H'+(xe-1),stroke:W,'stroke-width':2,fill:'none'},g);
  el('path',{d:'M'+(xe-7)+' '+(LINEY-4)+' L'+xe+' '+LINEY+' L'+(xe-7)+' '+(LINEY+4)+' Z',fill:W},g);
  txt('L R',(xs+xe)/2,LINEY-5,9,DIMW,'middle',700,g);
  if(i===1||i===4){el('circle',{cx:xs+1,cy:LINEY,r:3.6,fill:PANEL,stroke:W,'stroke-width':1.4},g);}
  CG.push(g);})(ci);}
/* the part of the path under test: amber dashed */
var cable=el('g',{},LY.scale),byp2=el('g',{},LY.scale);cable.style.transition=byp2.style.transition='opacity .2s';
(function(){var x1=NX(1)+NW/2,x5=NX(5)+NW/2;el('path',{d:'M'+x1+' '+(NY+NH)+' V190 H'+x5+' V'+(NY+NH),fill:'none',stroke:AMBL,'stroke-width':1.6,'stroke-dasharray':'6 4'},cable);txt('LOOPBACK CABLE  ·  INTERFACE OUT TO INTERFACE IN',(x1+x5)/2,185,9,AMBL,'middle',800,cable);
  var a=NX(2)+NW/2,b=NX(4)+NW/2;el('path',{d:'M'+a+' '+NY+' V111 H'+b+' V'+NY,fill:'none',stroke:AMBL,'stroke-width':1.6,'stroke-dasharray':'6 4'},byp2);txt('MONITOR PATH  ·  TAPE BYPASSED',(a+b)/2,107,9,AMBL,'middle',800,byp2);})();
function setStage(s){var dimN=[[],[3],[2,3,4]];dimN=[[2,3,4],[3],[]];
  NG.forEach(function(g,i){g.style.opacity=dimN[s].indexOf(i)>=0?.28:1;});
  CG.forEach(function(g,i){g.style.opacity=(dimN[s].indexOf(i)>=0||dimN[s].indexOf(i+1)>=0)?.28:1;});
  cable.style.opacity=s===0?1:0;byp2.style.opacity=s===1?1:0;}

/* ---- calibration controls ---- */
box(24,222,446,304,'CALIBRATION','bottom');
T('STAGE',40,246,9,DIMW,'start',700);
EX(262,[['INTERFACE LOOPBACK',106,132],['DECK PATH',221,90],['DECK + CASSETTE',324,116]],2,setStage);
setStage(2);
T('DECK HEADS',40,290,9,DIMW,'start',700);
EX(306,[['2 HEADS',75,70],['3 HEADS',151,70]],1);
T('3 HEADS: MONITOR OFF TAPE WHILE RECORDING',210,310,9,DIMW,'start',700);
var BIGB=[];
BIGB.push(bigChoice(135,356,'FULL CALIBRATION',false,function(b){BIGB[1]._on=false;BIGB[1]._paint(false);b._on=!b._on;b._paint(b._on);},190,40,13));
BIGB.push(bigChoice(307,356,'QUICK CHECK',false,function(b){BIGB[0]._on=false;BIGB[0]._paint(false);b._on=!b._on;b._paint(b._on);},130,40,13));
bigChoice(414,356,'STOP',false,function(){BIGB.forEach(function(b){b._on=false;b._paint(false);});},70,40,13,'#c4423a');
/* the test tone starts low and only rises after the user confirms they hear it */
knob(100,428,'TEST LEVEL',.2,'-60','0','',{r:19,def:.2,fmt:lin(-60,0,' dBFS',0)});
btn(212,426,'CONFIRM TONE',false,function(b){toggle(b);});
T('STARTS LOW',290,410,10,W,'start',800);T('RAISE ONLY AFTER CONFIRM TONE',290,424,9,DIMW,'start',700);T('STOP ALWAYS ABORTS THE TONE',290,438,9,DIMW,'start',700);
el('circle',{cx:46,cy:501,r:3.4,fill:GRN,stroke:'#000','stroke-width':.6},LY.scale);
T('LOOP / FEEDBACK CHECK',56,505,11,W,'start',800);T('OK',208,505,11,GRN,'start',800);T('RETURN IS NEVER MONITORED TO THE OUTPUT',236,505,9,DIMW,'start',700);

/* ---- results ---- */
box(482,222,494,304,'RESULTS','bottom');
T('LAST CALIBRATION',498,246,9,DIMW,'start',700);HV('MEASURED 2026-12-11',498,266,15,'start');
T('PROVENANCE',708,246,9,DIMW,'start',700);
EX(262,[['FACTORY',740,64],['MANUAL',806,60],['USER',864,48],['MEASURED',926,68]],3);
T('FREQUENCY RESPONSE (dB)',526,287,9,DIMW,'start',700);
(function(){var px=526,pw=212,py=292,ph=80,fx=function(f){return px+pw*Math.log(f/20)/Math.log(1000);},dy=function(d){return py+ph/2-d*ph/12;};
  el('rect',{x:px,y:py,width:pw,height:ph,fill:'none',stroke:DIMW,'stroke-width':1,opacity:.5},LY.scale);
  [-6,-3,0,3,6].forEach(function(d){el('path',{d:'M'+px+' '+dy(d)+' H'+(px+pw),stroke:DIMW,'stroke-width':d===0?1:.6,opacity:d===0?.45:.2},LY.scale);if(d%6===0||d===0)T((d>0?'+':'')+d,px-4,dy(d)+3,9,DIMW,'end',700);});
  [[100,'100'],[1000,'1k'],[10000,'10k']].forEach(function(f){el('path',{d:'M'+fx(f[0])+' '+py+' V'+(py+ph),stroke:DIMW,'stroke-width':.6,opacity:.2},LY.scale);T(f[1],fx(f[0]),py+ph+11,9,DIMW,'middle',700);});
  T('20',px,py+ph+11,9,DIMW,'middle',700);T('20k',px+pw,py+ph+11,9,DIMW,'middle',700);
  var pts=[];for(var k=0;k<=64;k++){var f=20*Math.pow(1000,k/64),l=Math.log10(f);
    var d=Math.exp(-Math.pow((l-1.9)/.22,2))-4*Math.exp(-(l-1.3)/.2)-5*Math.pow(Math.max(0,l-3.8)/.5,2)+.12*Math.sin(l*9);
    d=Math.max(-5.8,Math.min(5.8,d));pts.push(fx(f).toFixed(1)+','+dy(d).toFixed(1));}
  el('polyline',{points:pts.join(' '),fill:'none',stroke:AMBL,'stroke-width':1.6,'stroke-linejoin':'round'},LY.scale);})();
[['L/R DIFFERENCE','0.12 dB'],['NOISE FLOOR','-78.4 dBFS'],['DISTORTION (THD)','0.18 %'],['SATURATION ONSET','-5.5 dBFS']].forEach(function(m,i){var y=306+i*22;
  T(m[0],768,y,9,W,'start',800);HV(m[1],960,y+1,13,'end');if(i<3)hsep(768,960,y+7,.18);});
hsep(498,960,402,.3);
T('RECOMMENDED MARGIN',498,420,9,DIMW,'start',700);HV('+3.1 dB',498,442,17,'start');
T('RECOMMENDED TRIM',700,420,9,DIMW,'start',700);HV('-4.0 dB',700,442,17,'start');
hsep(498,960,454,.3);
T('QUICK CHECK',498,470,9,DIMW,'start',700);
['ROUTING OK','L/R OK','GAIN OK','NOISE OK'].forEach(function(s,i){var x=[500,596,672,750][i];el('circle',{cx:x+3,cy:488,r:3.4,fill:GRN,stroke:'#000','stroke-width':.6},LY.scale);T(s,x+11,492,11,W,'start',800);});
var pa=choice(910,488,'PROCEED ANYWAY',false,function(){},104);disable(pa,.3);
T('QUICK CHECK DOES NOT CHANGE THE MEASURED VALUES ABOVE',498,513,9,DIMW,'start',700);
endView();
