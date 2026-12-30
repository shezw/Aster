# Aster | WPT block aspect-ratio reftests | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Render the upstream block tests and their actual reference pages on the same backend."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from PIL import Image, ImageChops


def html_reference(source):
    # The desktop local HTML entry uses the HTML parser. Decode the upstream
    # XHTML reference as XML first so its CDATA CSS becomes a style text node.
    element=ET.parse(source).getroot()
    for node in element.iter():
        node.tag=node.tag.removeprefix('{http://www.w3.org/1999/xhtml}')
    return '<!doctype html>\n'+ET.tostring(element,encoding='unicode',method='html')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('binary', 'fonts', 'corpus', 'output'):
        parser.add_argument(arg, type=Path)
    parser.add_argument('--backend', choices=['roman','cairo','thorvg'], default='cairo')
    args = parser.parse_args()
    corpus = json.loads((Path(__file__).resolve().parents[1]/'aspect-ratio-block-corpus.json').read_text())
    output = args.output.resolve()
    output.mkdir(exist_ok=True,parents=True)
    with tempfile.TemporaryDirectory() as folder:
        app = Path(folder)
        (app/'index.html').write_text('<!doctype html>')
        (app/'css').symlink_to((args.corpus/'css').resolve(),target_is_directory=True)
        for font in args.fonts.glob('Noto*'):
            (app/font.name).symlink_to(font.resolve())
        def render(entry):
            raw = app/'pixels.argb'
            raw.unlink(missing_ok=True)
            cmd = [args.binary,'--meditation','--app',app,'--entry',entry,'--budget-mib','unlimited',
                   '--backend',args.backend,'--viewport','400x320','--run-ms','160','--dump',raw]
            result = subprocess.run(cmd,text=True,capture_output=True,timeout=15)
            if result.returncode or not re.search(r'status=ok exceptions=0\b', result.stderr+result.stdout):
                raise ValueError(f'{entry}: {result.stderr[-400:]}')
            return Image.frombytes('RGBA',(400,320),raw.read_bytes(),'raw','BGRA').convert('RGB')
        refs = {}
        results = []
        for case in corpus['files']:
            ref = case['reference']
            if ref not in refs:
                entry=ref
                if ref.endswith('.xht'):
                    entry=Path(ref).stem+'.html'
                    (app/entry).write_text(html_reference(args.corpus/ref))
                im = render(entry)
                assert im.getcolors(400*320) and (0,128,0) in im.getdata(), ref
                refs[ref] = im
            actual = render(case['path'])
            diff = ImageChops.difference(actual,refs[ref])
            colors = dict((color,count) for count,color in diff.getcolors(400*320))
            differences = 400*320-colors.get((0,0,0),0)
            results.append(dict(path=case['path'],reference=ref,different_pixels=differences))
            if differences:
                actual.save(output/(Path(case['path']).stem+'.png'))
                refs[ref].save(output/(Path(ref).stem+'-reference.png'))
        (output/'results.json').write_text(json.dumps(results,indent=2)+'\n')
        passed = sum(r['different_pixels']==0 for r in results)
        print(f'{args.backend}: {passed}/{len(results)} exact reference frames')
        return int(passed!=len(results))


if __name__=='__main__':
    raise SystemExit(main())
