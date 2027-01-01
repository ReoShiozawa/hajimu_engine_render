"""Japanese public APIs, old/new logical layout and actual GPU alpha coverage; no font copy."""
import json,subprocess,sys,tempfile
from pathlib import Path
rt,old,new,latin,jp=map(lambda x:Path(x).resolve(),sys.argv[1:6])
q=lambda x:json.dumps(str(x),ensure_ascii=False)
def run(lib,script):
    with tempfile.TemporaryDirectory() as d:
        p=Path(d)/"font.jp"
        p.write_text(f'import {q(lib)} as E\n'+script,encoding="utf-8")
        r=subprocess.run([rt,p],cwd=d,capture_output=True,text=True,timeout=30)
        assert r.returncode==0,(r.stdout,r.stderr)
        return r.stdout.splitlines()
baseline=f'''
E["オフスクリーン作成"](128,64)
var f=E["フォント読込"]({q(jp)},28)
var t=E["描画先作成"](128,64)
E["描画先開始"](t,0,0,0,0)
E["テキスト描画"](f,"日本語ABC123",8,32,1,1,1,1)
E["描画先終了"]()
print(E["テキスト幅"](f,"日本語ABC123"))
var pixels=E["描画先画素"](t,0,0,128,64)
var i=0
while i < len(pixels):
    print(pixels[i])
    i+=1
end
E["ウィンドウ削除"]()
'''
a,b=run(old,baseline),run(new,baseline)
assert abs(float(a[0])-float(b[0]))<1e-4
a,b=bytes(map(int,a[1:])),bytes(map(int,b[1:]))
assert len(a)==len(b)==32768 and a[3::4]==b[3::4]
alpha_count=sum(0<x<255 for x in b[3::4])
assert alpha_count>100
changed=sum(x!=y for x,y in zip(a,b))
assert changed>0 # RGB coverage squared is intentionally fixed
assert all(min(b[i:i+3])>=252 for i in range(0,len(b),4) if b[i+3])
print(f"PASS old/new Japanese text logical width within 1e-4; {len(b)//4} alpha samples identical; corrected {changed} RGB bytes")
public=f'''
function verify(ok,s):
    if not ok:
        print(s)
        exit(1)
    end
end
E["オフスクリーン作成"](128,64)
var primary=E["フォント読込"]({q(latin)},28)
var fallback=E["フォント読込"]({q(jp)},28)
verify(primary>0 and fallback>0,"font")
verify(E["フォント字形元"](primary,26085)==0,"no JP in Latin")
verify(E["フォント代替設定"](primary,[fallback]),"fallback")
verify(E["フォント字形元"](primary,26085)==fallback,"actual JP fallback")
var before=E["テキスト計測"](primary,"A日")
verify(before[3]==1 and before[4]==0,"metrics")
verify(E["フォント倍率設定"](primary,1) and E["フォント倍率設定"](fallback,1),"1x")
var m1=E["テキスト計測"](primary,"A日")
verify(E["フォント倍率設定"](primary,2) and E["フォント倍率設定"](fallback,2),"2x")
var m2=E["テキスト計測"](primary,"A日")
verify(m1[0]==m2[0] and m2[0]==before[0],"logical width")
verify(not E["フォント倍率設定"](primary,0),"invalid ratio")
verify(E["フォントアトラス再構築"](fallback),"rebuild atlas")
var target=E["描画先作成"](128,64)
verify(E["描画先開始"](target,0,0,0,0),"begin")
E["テキスト描画"](primary,"A日",8,32,1,1,1,1)
verify(E["描画先終了"](),"end")
verify(E["描画先無効化"](target) and E["描画先画素"](target,0,0,1,1)==null,"invalidate")
verify(not E["描画先部分開始"](target,0,0,1,1,0,0,0,0),"no incomplete partial update")
var new_target=E["描画先再構築"](target,96,48)
verify(new_target>0 and new_target!=target,"new id")
verify(E["描画先画素"](target,0,0,1,1)==null,"old id")
E["フォント削除"](fallback)
verify(E["フォント字形元"](primary,26085)==0,"stale fallback")
E["ウィンドウ削除"]()
E["オフスクリーン作成"](64,64)
var fresh=E["描画先作成"](96,48)
verify(fresh>0 and fresh!=target and fresh!=new_target,"context generations")
verify(E["描画先再構築"](new_target,32,32)==0,"context old target")
E["ウィンドウ削除"]()
print("font API: PASS")
'''
assert run(new,public)[-1]=="font API: PASS"
print("PASS Japanese fallback/metrics/density/invalidate/rebuild/closed cross-context resource API")
