# Aster | Unicode decode boundaries and Web IDL buffer views | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

PAGE = r"""<!doctype html><meta charset="utf-8"><script>
const check=(value,name)=>{if(!value)throw Error(name)};
const throws=(type,fn)=>{try{fn()}catch(e){return e instanceof type}return false};
class Decoder extends TextDecoder {}
const le=new Decoder(' \tCsUnicode\r');
check(le instanceof Decoder && le.encoding==='utf-16le','subclass and label');
const opts=[];
new TextDecoder({toString(){opts.push('label');return 'utf8'}},{
    get fatal(){opts.push('fatal')}, get ignoreBOM(){opts.push('bom')}});
check(opts.join()==='label,fatal,bom','options order');
check(throws(RangeError,()=>new TextDecoder('utf-8\0x')),'embedded null');
check(throws(TypeError,()=>TextEncoder.prototype.encode.call({})),'encoder brand');
check(throws(TypeError,()=>TextDecoder.prototype.decode.call({})),'decoder brand');
const points=[
 ['utf8',[239,187,191,65,240,159,142,181,0,237,160,128,66],'A🎵\0���B'],
 ['unicodefffe',[254,255,0,65,216,60,223,181,0,0,216,0,0,66,0],'A🎵\0�B�'],
 ['utf-16',[255,254,65,0,60,216,181,223,0,0,0,216,66,0,0],'A🎵\0�B�']];
for(const [name,bytes,expected] of points){
  for(let a=0;a<=bytes.length;a++)for(let b=a;b<=bytes.length;b++){
    const data=Uint8Array.of(59,...bytes,60), dec=new TextDecoder(name);
    const range=(i,j)=>new DataView(data.buffer,1+i,j-i);
    const actual=dec.decode(range(0,a),{stream:true})+dec.decode(range(a,b),{stream:true})+dec.decode(range(b,bytes.length));
    check(actual===expected,'chunk '+[name,a,b]);
    check(dec.decode(range(0,bytes.length))===actual,'stream reset');
  }
}
const enc=new TextEncoder();
for(const target of [new Uint8ClampedArray(4),new Int8Array(4),new DataView(new ArrayBuffer(4)),{},null])
    check(throws(TypeError,()=>enc.encodeInto('Z',target)),'destination brand');
const storage=new Uint8Array(6).fill(65),dest=storage.subarray(1,5);
const result=enc.encodeInto('🎵A',dest);
check(result.read===2 && result.written===4 && String(storage)==='65,240,159,142,181,65','encodeInto slice');
const split=new TextDecoder('utf8');
check(split.decode(Uint8Array.of(0xef,0xbb),{stream:true})==='','partial bom');
check(split.decode(Uint8Array.of(0xbf,0xef,0xbb,0xbf))==='\uFEFF','only first BOM removed');
const strict=new TextDecoder('utf-16le',{fatal:true});
check(throws(TypeError,()=>strict.decode(Uint8Array.of(65,0,0,216,97,0),{stream:true})),'fatal stream');
check(strict.decode(Uint8Array.of(255,254,65,0))==='A','no partial output or unit after fatal');
console.log('UNICODE_ENCODING_PASS');
</script>"""

with TemporaryDirectory() as tmp:
    path=Path(tmp)
    (path/'index.html').write_text(PAGE)
    proc=subprocess.run([sys.argv[1],'--app',path,'--run-ms','0'],capture_output=True,text=True,timeout=25)
    rows=[json.loads(line) for line in proc.stdout.splitlines()]
    assert proc.returncode==0 and any(row.get('message')=='UNICODE_ENCODING_PASS' for row in rows), [
        row for row in rows if row.get('kind') in ('result','exception')]
