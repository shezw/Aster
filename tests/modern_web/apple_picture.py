# Aster | Apple MacBook Air picture replay against explicit selected assets | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import hashlib
import html
from html.parser import HTMLParser
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

class Pictures(HTMLParser):
    def __init__(self):
        super().__init__()
        self.groups={}
        self.sources=None

    def handle_starttag(self, tag, attrs):
        entry=dict(attrs)
        if tag=='picture':
            self.sources=[]
        elif tag=='source' and self.sources is not None:
            srcset=entry.get('srcset','')
            if '/nav_mba_' in srcset or '/mba_13_15_' in srcset:
                pairs=[candidate.strip().split() for candidate in srcset.split(',')]
                entry['srcset']=', '.join(' '.join([Path(parts[0]).name,*parts[1:]]) for parts in pairs)
                self.sources.append(entry)
        elif tag=='img' and self.sources:
            kind='nav' if 'nav_mba_' in self.sources[0]['srcset'] else 'product'
            self.groups.setdefault(kind,self.sources)

    def handle_endtag(self, tag):
        if tag=='picture':self.sources=None


def main():
    parser=argparse.ArgumentParser()
    for name in ('binary','app','catalog','assets','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args()
    pics=Pictures();pics.feed(args.catalog.read_text())
    assert [len(pics.groups[k]) for k in ('nav','product')]==[1,3]
    args.output.mkdir(exist_ok=True,parents=True)
    rows=[]
    with TemporaryDirectory() as temp:
        app=Path(temp)
        for path in [*args.assets.glob('*.jpg'),*args.assets.glob('*.png'),*args.app.glob('*.ttf'),*args.app.glob('*.otf')]:
            shutil.copyfile(path,app/path.name)
        for backend in ('roman','cairo','thorvg'):
            for width,index in [(500,0),(900,1),(1366,2)]:
                expected=[pics.groups['nav'][0],pics.groups['product'][index]]
                marker=[]
                for explicit in (False,True):
                    tags=[]
                    for name,entry in zip(('nav','product'),expected):
                        if explicit:
                            attrs=f'src="{entry["srcset"].split(",")[0].strip()}" width="{entry["width"]}" height="{entry["height"]}"'
                            tags.append(f'<picture><img {attrs}></picture>')
                        else:
                            tags.append('<picture>')
                            for item in pics.groups[name]:
                                attrs=' '.join(f'{k}="{html.escape(v,quote=True)}"' for k,v in item.items())
                                tags.append(f'<source {attrs}>')
                            tags.append('<img></picture>')
                    script="""<script>onload=()=>console.log('APPLE_PICTURES '+JSON.stringify(
                        [...document.images].map(i=>[i.currentSrc.split('/').pop(),i.naturalWidth,i.naturalHeight,
                        i.getBoundingClientRect().width,i.getBoundingClientRect().height])))</script>"""
                    (app/'index.html').write_text('<!doctype html><style>body{margin:0;background:white}picture,img{display:block}</style>'+''.join(tags)+script)
                    raw=app/'frame'
                    proc=subprocess.run([args.binary,'--app',app,'--backend',backend,'--meditation','--viewport',f'{width}x340',
                                         '--budget-mib','unlimited','--dump',raw,'--run-ms','120'],capture_output=True,text=True,timeout=20,check=True)
                    log=proc.stdout+proc.stderr
                    got=json.loads(next(s.split('APPLE_PICTURES ')[1] for s in log.splitlines() if 'APPLE_PICTURES [' in s))
                    assert got==[[e['srcset'].split(',')[0].strip(),int(e['width']),int(e['height']),int(e['width']),int(e['height'])] for e in expected],got
                    frame=raw.read_bytes()
                    assert len(frame)==width*340*4 and len(set(frame[:width*64*4:4]))>30
                    marker.append(hashlib.sha256(frame).hexdigest())
                assert marker[0]==marker[1], (backend,width,marker)
                rows.append(dict(backend=backend,viewport=width,images=got,pixel_sha256=marker[0]))
    (args.output/'apple-assets.json').write_text(json.dumps(rows,indent=2)+'\n')
    print(f'{len(rows)} frames match explicit images, URLs, natural and layout dimensions.')


if __name__=='__main__':
    main()
