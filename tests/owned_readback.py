"""Actual hidden GL readback into the already-loaded system provider."""
import json,subprocess,sys,tempfile
from pathlib import Path
rt,system,render=map(lambda s:Path(s).resolve(),sys.argv[1:4])
q=lambda x:json.dumps(str(x),ensure_ascii=False)
code=f'''import {q(render)} as E
function verify(ok,s):
    if not ok:
        print(s)
        exit(1)
    end
end
E["オフスクリーン作成"](64,64)
var target=E["描画先作成"](16,12)
verify(E["描画先開始"](target,0,0,0,0),"begin")
verify(E["矩形群塗潰"]([0,0,8,6,1,0,0,1,8,0,8,6,0,1,0,0.5,0,6,8,6,0,0,1,1]),"mosaic")
verify(E["描画先終了"](),"end")
verify(E["描画先共有RGBA"]({q(system)},target,0,0,16,12)==null,"not imported")
import {q(system)} as S
verify(E["描画先共有RGBA"]({q(system)},target,15,11,2,2)==null,"invalid region")
var buf=E["描画先共有RGBA"]({q(system)},target,0,0,16,12)
verify(buf>0,"readback")
var raw=E["描画先画素"](target,0,0,16,12)
var i=0
while i < 768:
    verify(S["buffer_get"](buf,i)==raw[i],"pixel equality")
    i+=1
end
E["テクスチャ削除"](target)
E["ウィンドウ削除"]()
verify(S["buffer_get"](buf,0)==255,"independent after GPU destroy")
verify(S["buffer_close"](buf),"buffer freed")
print("owned readback: PASS")
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/"readback.jp";p.write_text(code,encoding="utf-8")
    r=subprocess.run([rt,p],cwd=d,capture_output=True,text=True,timeout=30)
    assert r.returncode==0 and "owned readback: PASS" in r.stdout,(r.returncode,r.stdout,r.stderr)
print("PASS 768 GPU→owned buffer bytes, rejected unloaded provider/invalid rect, independent after target + context destroy")
