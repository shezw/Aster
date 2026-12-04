# Aster | Locale identity, region data and keyword preservation | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

SCENE = """<script>
const eq=(a,b)=>{if(JSON.stringify(a)!==JSON.stringify(b))throw Error(JSON.stringify([a,b]))};
const Locale=Intl.Locale;
const remote=$262.createRealm().global.Intl.Locale;
const foreign=new remote('en-u-fw-YES-kn-yes-zz-yes-x-u-xx-yes');
foreign.toString=()=>{throw Error('touched user toString')};
eq(Intl.getCanonicalLocales(foreign),['en-u-fw-yes-kn-zz-yes-x-u-xx-yes']);
const normalized=new Locale(foreign,{firstDayOfWeek:true});
eq(normalized.toString(),'en-u-fw-kn-zz-yes-x-u-xx-yes');
eq(normalized.minimize().maximize().firstDayOfWeek,'');
eq(new Locale('en-u-fw-fw-yes').firstDayOfWeek,'');
eq(new Locale('ar').getTextInfo().direction,'rtl');
eq(new Locale('en-US-u-fw-tue').getWeekInfo().firstDay,2);
eq(new Locale('en-US-u-rg-gbzzzz').getWeekInfo().firstDay,1);
eq(Locale.prototype.getWeekInfo.call(new remote('en-US')).firstDay,7);
const localized=new Locale('de-DE-u-co-phonebk');
Intl.Locale=function(){throw Error('exposed constructor read')};
eq(localized.maximize().collation,'phonebk');
console.log('INTL_LOCALE_OK');
</script>"""
with TemporaryDirectory() as app:
    Path(app,'index.html').write_text(SCENE)
    proc=subprocess.run([sys.argv[1],'--app',app,'--memory-limit','unlimited','--run-ms','0'],capture_output=True,text=True,timeout=20)
    entries=[json.loads(line) for line in proc.stdout.splitlines() if line.startswith('{')]
    errors=[row['message'] for row in entries if row.get('kind')=='exception']
    assert proc.returncode==0 and not errors and any(row.get('message')=='INTL_LOCALE_OK' for row in entries), (errors,proc.stderr)
