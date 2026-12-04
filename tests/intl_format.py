# Aster | A S T E R | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

FIXTURE = Path(__file__).parent/'modern_web/intl_receipt/index.html'
with TemporaryDirectory() as temp:
    root = Path(temp)
    (root/'index.html').write_text(FIXTURE.read_text() + """<script>
const eq=(a,b,label)=>{if(JSON.stringify(a)!==JSON.stringify(b))throw Error(label+' '+JSON.stringify(a))};
const testError=(f,Type)=>{let e;try{f()}catch(error){e=error}if(!(e instanceof Type))throw Error('Expected '+Type.name)};
eq(Intl.getCanonicalLocales(['EN-us','en-US','iw-IL','sh']),['en-US','he-IL','sr-Latn'],'canonical forms');
eq(Intl.NumberFormat.supportedLocalesOf(['zz-ZZ','de','ar-EG']),['de','ar-EG'],'available');
eq(Intl.DateTimeFormat.supportedLocalesOf(['zz','zh-TW']),['zh-TW'],'date locales');
for(const id of ['en_US','x-private','abcd','en-u-00','en-abc','en-t-root'])
  testError(()=>Intl.getCanonicalLocales(id),RangeError);
const number=new Intl.NumberFormat('de-DE',{style:'currency',currency:'EUR'});
eq(number.formatToParts(1234.5).map(p=>[p.type,p.value]).filter(p=>p[0]!=='literal'),
 [['integer','1'],['group','.'],['integer','234'],['decimal',','],['fraction','50'],['currency','€']],'currency parts');
if(number.format!==number.format || number.format(-2)!==number.formatToParts(-2).map(p=>p.value).join(''))throw Error('bound format');
eq(new Intl.NumberFormat('ar-EG',{numberingSystem:'arab'}).format(1234.5),'١٬٢٣٤٫٥','Arabic digits');
eq(new Intl.NumberFormat('en',{useGrouping:false}).format(9007199254740993n),'9007199254740993','large BigInt');
eq(new Intl.NumberFormat('en',{useGrouping:false}).format('9007199254740993.125'),'9007199254740993.125','exact decimal');
eq((1234.5).toLocaleString('de-DE'),'1.234,5','numeric prototype');
eq((9007199254740993n).toLocaleString('en',{useGrouping:false}),'9007199254740993','BigInt prototype');
eq(new Intl.NumberFormat('en',{style:'percent',maximumFractionDigits:1}).format(0.125),'12.5%','percentage');
eq(new Intl.NumberFormat('en',{notation:'compact'}).format(15500),'16K','compact quantities');
const clock=new Intl.DateTimeFormat('en-GB',{timeZone:'+08',hour:'2-digit',minute:'2-digit',hourCycle:'h23'});
eq(clock.format(0),'08:00','UTC offset');eq(clock.formatToParts(0).map(p=>p.type),['hour','literal','minute'],'date parts');
eq(new Date(0).toLocaleTimeString('en-GB',{timeZone:'Asia/Tokyo',hourCycle:'h23'}),'09:00:00','date prototype');
testError(()=>clock.format(Infinity),RangeError);
testError(()=>new Intl.DateTimeFormat('en',{timeZone:'Middle/Nowhere'}),RangeError);
testError(()=>new Intl.NumberFormat('en',{style:'currency'}),TypeError);
testError(()=>new Intl.NumberFormat('en',{minimumFractionDigits:4,maximumFractionDigits:1}),RangeError);
const ordering=[];new Intl.DateTimeFormat('en',new Proxy({year:'numeric',timeZone:'UTC'},
 {get(target,k){ordering.push(k);return target[k]}}));
if(ordering.filter(k=>k==='year').length!==1)throw Error('component getter count');
document.querySelector('button').click();
if(!amount.textContent.endsWith('1,235') || issued.textContent!=='09:00 Asia/Tokyo')throw Error('invoice change');
console.log('INTL_FORMAT_OK');
</script>""")
    process = subprocess.run([sys.argv[1],'--app',root,'--memory-limit','unlimited','--run-ms','0'],capture_output=True,text=True,timeout=25)
    rows = [json.loads(line) for line in process.stdout.splitlines() if line.startswith('{')]
    assert process.returncode == 0 and any(row.get('message')=='INTL_FORMAT_OK' for row in rows), [
        row for row in rows if row.get('kind') in ('exception','result')]

    (root/'index.html').write_text('<script>console.log(typeof Intl)</script>')
    for budget in ('8M','16M'):
        bounded=subprocess.run([sys.argv[1],'--app',root,'--memory-limit',budget,'--run-ms','0'],check=True,capture_output=True,text=True)
        assert any(json.loads(row).get('message')=='undefined' for row in bounded.stdout.splitlines())
