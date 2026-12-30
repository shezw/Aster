# Aster | Preferred aspect-ratio geometry | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise preferred ratios through real style reads, layout and dynamic invalidation."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path)
    parser.add_argument('fonts',type=Path)
    parser.add_argument('backend',choices=('roman','cairo','thorvg'))
    args=parser.parse_args()
    reference=json.loads(Path(__file__).with_name('aspect-ratio-reference.json').read_text())
    fixture=Path(__file__).with_name('aspect_ratio.html')
    assert sha256(fixture.read_bytes()).hexdigest()==reference['fixture_sha256']
    expected=reference['blink']
    with tempfile.TemporaryDirectory() as temp:
        app=Path(temp)
        for font in args.fonts.glob('Noto*'):
            (app/font.name).symlink_to(font.resolve())
        shutil.copyfile(Path(__file__).with_name('aspect_ratio.html'),app/'index.html')
        cmd=[args.binary,'--meditation','--app',app,'--backend',args.backend,'--viewport','800x480',
             '--budget-mib','unlimited','--run-ms','120']
        run=subprocess.run(cmd,check=True,capture_output=True,text=True,timeout=20)
        logs=run.stdout+run.stderr
        assert 'status=ok exceptions=0' in logs, logs[-600:]
        rows=json.loads(re.search(r'^ASPECT_RESULTS (.*)$',logs,re.M)[1])
        assert [r[0] for r in rows]==[r[0] for r in expected]
        for actual,ref in zip(rows,expected):
            for got,want in zip(actual[1:],ref[1:]):
                assert (got is None and want is None) or (got is not None and want is not None and abs(got-want)<=1/64), (actual,ref)
        print(len(rows),'geometry cases passed')


if __name__=='__main__':
    main()
