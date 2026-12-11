/* ======================= SETTINGS (back panel: box titles on the TOP border) ======================= */
/* cycle selector (design system type 3): label above, yellow LED lit when the value is not the default, value written under the LED */
function cycle(cx,cy,label,vals,idx,def,onChange){
  var vt=HV(vals[idx],cx,cy+38,14,'middle');
  var b=btn(cx,cy,label,idx!==def,function(){idx=(idx+1)%vals.length;vt.textContent=vals[idx];b._on=idx!==def;b._paint(b._on);if(onChange)onChange(vals[idx]);},YEL);
  var led=[].filter.call(b.children,function(c){return c.tagName==='circle';})[0],p0=b._paint;
  b._paint=function(o){p0(o);led.setAttribute('fill',o?YEL:'#3a3410');};b._paint(b._on);return b;}
beginView(['settings'],false);
/* ---- audio device ---- */
box(24,106,464,248,'AUDIO DEVICE','top');
T('BACKEND',40,142,9,DIMW,'start',700);
var BK=EX(158,[['ALSA',64,48],['JACK',117,48],['PIPEWIRE',190,72],['WASAPI',261,62],['ASIO',325,48],['CORE AUDIO',398,82]],2);
[3,4,5].forEach(function(i){disable(BK[i]);});
T('NOT AVAILABLE ON THIS SYSTEM',360,180,9,DIMW,'middle',700);
T('DEVICE',40,206,9,DIMW,'start',700);HV('RME UCX II',40,232,18,'start');T('14 IN  ·  20 OUT',472,230,10,DIMW,'end',700);
hsep(40,472,246,.3);
T('SAMPLE RATE',40,273,11,W,'start',800);
EX(290,[['44.1',63,46],['48',114,46],['96',165,46]],1);
cycle(262,290,'BUFFER',['64','128','256','512','1024'],2,2);
cycle(344,290,'OUTPUT PAIR',['1-2','3-4','5-6'],1,0);
cycle(426,290,'RETURN PAIR',['1-2','3-4','5-6'],0,0);
el('circle',{cx:46,cy:340,r:3.4,fill:AMBL,stroke:'#000','stroke-width':.6},LY.scale);
T('The return is never monitored to the output.',56,344,10,W,'start',800);

/* ---- presets ---- */
box(512,106,464,290,'PRESETS','top');
function presetList(y0,title,rows,sel){T(title,532,y0,9,DIMW,'start',700);hsep(532,960,y0+4,.3);var ds=[],ns=[];
  function pick2(i){ds.forEach(function(d,j){d.setAttribute('fill',j===i?AMBL:OFFL);});ns.forEach(function(n,j){n.setAttribute('fill',j===i?W:DIMW);});}
  rows.forEach(function(r,i){var y=y0+22+i*20;
    ds.push(el('circle',{cx:538,cy:y-4,r:3.4,stroke:'#000','stroke-width':.6},LY.scale));ns.push(T(r[0],550,y,12,W,'start',800));T(r[1],960,y,9,AMBL,'end',800);
    var hit=el('rect',{x:530,y:y-13,width:432,height:18,fill:'transparent',style:'cursor:pointer'});hit.addEventListener('click',function(){pick2(i);});});
  pick2(sel);}
presetList(140,'INTERFACE',[['Generic stereo interface','FACTORY'],['RME UCX II  (out 3-4, in 1-2)','MEASURED']],1);
presetList(206,'DECK',[['Generic 3-head deck','FACTORY'],['Technics RS-TR515','USER']],1);
presetList(272,'CASSETTE',[['TDK SA 90','MEASURED'],['Generic Type II','FACTORY']],0);
T('SELECTED PRESET',532,342,9,DIMW,'start',700);
EX(360,[['EDIT',568,72],['EXPORT',648,72],['IMPORT',728,72]],-1);

/* ---- deck control ---- */
box(24,374,464,224,'DECK CONTROL','top');
T('CONTROL',40,418,9,DIMW,'start',700);
EX(436,[['MANUAL DECK',88,96],['MIDI DECK',187,90]],0);
T('CAPABILITIES',40,472,9,DIMW,'start',700);
['PLAY','STOP','REW','FF','RECORD'].forEach(function(n,i){var x=40+i*86;
  el('rect',{x:x,y:480,width:80,height:52,rx:4,fill:'none',stroke:DIMW,'stroke-width':1,opacity:.4},LY.scale);
  T(n,x+40,498,12,W,'middle',800);hsep(x+10,x+70,505,.25);HV('manual',x+40,523,14,'middle');});
el('circle',{cx:46,cy:556,r:3.4,fill:AMBL,stroke:'#000','stroke-width':.6},LY.scale);
T('Record requires armed session + confirmation',56,560,11,W,'start',800);
T('A MIDI deck would send these commands; the manual deck waits for you.',40,582,9,DIMW,'start',700);

/* ---- behaviour ---- */
box(512,416,464,182,'BEHAVIOUR','top');
T('WEAR',528,453,11,W,'start',800);
EX(470,[['OFF',551,46],['LIGHT',607,56],['HEAVY',668,56]],['off','light','heavy'].indexOf(WEAR),function(i){WEAR=['off','light','heavy'][i];A={off:0,light:1,heavy:2.2}[WEAR];lsSet('rt_wear',WEAR);WEARL.forEach(drawWear);GRIME.forEach(function(f){f();});});
T('NOTES LAYER',730,453,11,W,'start',800);
EX(470,[['HIDE',756,52],['SHOW',813,52]],1);
var TF=Object.keys(TAPEFONTS);
cycle(912,470,'TAPE FONT',TF,TF.indexOf(TAPEFONT),0,function(v){TAPEFONT=v;lsSet('rt_tapefont',v);applyHW();fitTapes();});
T('Wear and tape font change the look only.',528,552,10,DIMW,'start',700);
T('The notes layer draws the recall marks over the knobs.',528,568,10,DIMW,'start',700);
endView();
