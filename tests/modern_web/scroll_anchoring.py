# Aster | Compare the rendered reading position with synchronous scroll geometry | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory


def main():
    parser=argparse.ArgumentParser()
    for name in ('binary','app','backend'):
        parser.add_argument(name)
    parser.add_argument('--output',type=Path)
    parser.add_argument('--fixture',choices=('scroll_anchoring','scroll_into_view'),default='scroll_anchoring')
    args=parser.parse_args()
    with TemporaryDirectory() as tmp:
        root=Path(tmp)
        for font in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):
            shutil.copyfile(Path(args.app)/font,root/font)
        shutil.copyfile(Path(__file__).with_name(args.fixture+'.html'),root/'index.html')
        frame=root/'frame.argb'
        run=subprocess.run([args.binary,'--app',root,'--backend',args.backend,'--meditation',
            '--budget-mib','8','--viewport','320x240','--run-ms','4100','--dump',frame],capture_output=True,text=True,timeout=18)
        log=run.stdout+run.stderr
        match=re.search(r'^READING_RESULT (.+)$',log,re.M)
        if not match or run.returncode or 'status=ok exceptions=0' not in log:
            raise RuntimeError(log[-1800:])
        rows=json.loads(match[1])
        raw=frame.read_bytes()
        strip=[y for y in range(240) if raw[(y*320+230)*4:(y*320+230)*4+3]==bytes.fromhex('6a982e')]
        rows['pixels']={'ok':strip==list(range(24,74)),'first':strip[:1],'last':strip[-1:]}
        print(json.dumps(rows,ensure_ascii=False))
        if args.output:args.output.write_text(json.dumps(rows,indent=2)+'\n')
        return int(not all(r['ok'] for r in rows.values()))


if __name__=='__main__':
    raise SystemExit(main())
