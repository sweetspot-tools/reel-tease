import re
SRC='/srv/http/sweetspot-tools/fairy-tapes/src/the-stripper/docs/mockups/stripper_rack.html'
OUT='/srv/http/sweetspot-tools/reel-tease/docs/mockups/reel-tease-fairy-rack.html'
L=open(SRC,encoding='utf-8').read().split('\n')
def S(a,b): return '\n'.join(L[a-1:b])   # 1-indexed inclusive
A=S(36,290)
A=A.replace("'st_","'rt_")
A=A.replace("var SEED=+lsGet('rt_seed',0);","var SEED=(+((location.search.match(/seed=(\\d+)/)||[])[1]))||REELSEED;")
assert 'REELSEED' in A
A=A.replace("computeNorm();applyHW();fitName();","computeNorm();applyHW();fitTapes();")
assert 'fitTapes' in A
HDR=S(292,294).replace('THE STRIPPER','REEL TEASE').replace("txt('REEL TEASE'","var HTITLE=txt('REEL TEASE'")
assert 'var HTITLE' in HDR
B=S(301,331)
K=S(337,362)
C=S(382,387)+'\n'+S(406,407)
head='''<!doctype html>
<html><head><meta charset="utf-8"><title>Reel Tease (Fairy Tapes rack)</title>
<link rel="preconnect" href="https://fonts.googleapis.com"><link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link href="https://fonts.googleapis.com/css2?family=Zeyada&family=Rock+Salt&family=Homemade+Apple&display=swap" rel="stylesheet">
<style>
html,body{-webkit-user-select:none;user-select:none;-webkit-touch-callout:none}
input,select,textarea{-webkit-user-select:text;user-select:text}
svg,svg *{-webkit-user-select:none;user-select:none}
svg{touch-action:none}
body{margin:0;padding:16px;background:#e9e8e4;font-family:system-ui,sans-serif;color:#222}
.stage{background:#d8d6d0;border-radius:12px;padding:12px;max-width:1040px;margin:auto}
.stage svg{width:100%;height:auto;display:block}
</style></head><body>
<div class="stage"><svg id="ui" viewBox="0 0 1000 628" role="img" aria-label="Reel Tease, Arrange view, Fairy Tapes rack panel"></svg></div>
<script>
var REELSEED=%SEED%;
'''
D='/tmp/claude-1000/s/908871337167/scratchpad/'
mine=''.join(open(D+f,encoding='utf-8').read()+'\n' for f in ['mine.js','prepare.js','calibrate.js','settings.js','final.js'])
out=head+A+'\n\n/* header */\n'+HDR+'\n\n/* helpers copied verbatim from stripper_rack.html: box, btn, choice, toggle */\n'+B+'\n\n/* knob (verbatim, lines 337-362) */\n'+K+'\n\n/* LED row helpers (verbatim) */\nvar LX=760,STEP=13,N=15;\n'+C+'\n'+mine+'\n</script></body></html>\n'
out=out.replace('%SEED%','11')
open(OUT,'w',encoding='utf-8').write(out)
print(len(out))
