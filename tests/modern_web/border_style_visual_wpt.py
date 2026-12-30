# Aster | Pixel checks for ten original CSS2 WPT visual assertions | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import hashlib
from itertools import groupby
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


def check(raw, case):
    assert len(raw)==560*400*4
    def red(x,y):
        return raw[4*(560*y+x)+2]

    if case>8:
        # 20px black groove, straight or 20px radius. Opposite faces reverse shade.
        assert red(115,55)<red(115,65)<200 and red(115,230)<red(115,245)<200
        assert red(20,150)<red(34,150)<200 and red(195,150)<red(208,150)<200
        assert (red(19,55)>240)==(case==10)
        return

    pattern=(case-1)%4
    # Locate the bottom edge below the instruction paragraph. Its border box
    # contains one CSS inch of content and a 3px border on each side.
    rows=[y for y in range(115,240) if sum(red(x,y)<140 for x in range(24,536))>160]
    bottom=max(rows)
    top=bottom-101

    def runs(points):
        return [len(list(g)) for k,g in groupby(red(x,y)<140 for x,y in points) if k]
    def dashed(lengths):
        return len(lengths)>3 and 5<=max(lengths)<20
    def dotted(lengths):
        return len(lengths)>8 and 2<=max(lengths)<=4

    assert dashed(runs((x,top+1) for x in range(40,520)))
    right=runs((550,y) for y in range(top+8,top+95))
    left=runs((9,y) for y in range(top+8,top+95))
    assert (dashed if pattern==0 else dotted)(right), right
    if pattern==3:
        assert left==[87],left
    else:
        assert (dashed if pattern==0 else dotted)(left),left
    if pattern<2:
        assert dashed(runs((x,bottom-1) for x in range(40,520)))
    else:
        for x in (70,220,370,495):
            assert [red(x,bottom-k)<140 for k in range(3)]==[True,False,True]


def main():
    p=argparse.ArgumentParser()
    for name in ('binary','fonts','corpus'):
        p.add_argument(name,type=Path)
    p.add_argument('backend',choices=('roman','cairo','thorvg'))
    args=p.parse_args()
    manifest=json.loads(Path(__file__).parents[1].joinpath('border-style-visual-corpus.json').read_text())
    with TemporaryDirectory() as tmp:
        app=Path(tmp)
        for f in args.fonts.glob('Noto*'):
            (app/f.name).symlink_to(f.resolve())
        for case,item in enumerate(manifest['files'],1):
            original=(args.corpus/item['path']).read_bytes()
            assert hashlib.sha1(b'blob '+str(len(original)).encode()+b'\0'+original).hexdigest()==item['git_blob_sha']
            (app/'index.html').write_bytes(original)
            frame=app/'render.argb'
            proc=subprocess.run([args.binary.resolve(),'--meditation','--backend',args.backend,'--app',app,
                                 '--viewport','560x400','--frames','1','--dump',frame],
                                capture_output=True,text=True,timeout=15)
            assert proc.returncode==0 and 'status=ok exceptions=0' in proc.stdout+proc.stderr,proc.stderr
            check(frame.read_bytes(),case)
            print('PASS',item['path'])


if __name__=='__main__':
    main()
