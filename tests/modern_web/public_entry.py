# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the first viewport of a frozen public task. Entry observations do not award task passes."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

from PIL import Image

HERE = Path(__file__).resolve().parent
SIZE = (1366, 768)


def frame_metrics(image):
    rgb = image.convert('RGB')
    extrema = rgb.getextrema()
    uniform = [low for low, high in extrema] if all(low == high for low, high in extrema) else None
    return dict(uniform_rgb=uniform, thumbnail_colors=len(set(rgb.resize((120, 68)).getdata())))


def prepare_roots(args):
    """Keep only individually parseable certificates from the supplied trust store."""
    anchors=re.findall(br'-----BEGIN CERTIFICATE-----\s+.*?-----END CERTIFICATE-----',args.ca.read_bytes(),re.S)
    if not anchors: raise ValueError('no PEM certificates in supplied bundle')
    accepted, rejected=[], []
    with tempfile.TemporaryDirectory() as temporary:
        work=Path(temporary)
        (work/'index.html').write_text('<!doctype html><title>CA parser probe</title>')
        for font in args.app.iterdir():
            if font.suffix in ('.ttf','.otf'):shutil.copyfile(font,work/font.name)
        def check(group):
            pem=work/'probe.pem'
            pem.write_bytes(b'\n'.join(group)+b'\n')
            # The host accepts up to 256 KiB of CA input in one configuration.
            if pem.stat().st_size<=262144:
                p=subprocess.run([args.binary,'--app',work,'--ca',pem,'--budget-mib','unlimited','--meditation',
                                  '--frames','1'],capture_output=True,text=True,timeout=10)
                if not p.returncode:
                    accepted.extend(group)
                    return
                if 'status=corrupt resource ' not in p.stdout:raise RuntimeError(p.stdout+p.stderr)
            if len(group)==1:
                rejected.append(hashlib.sha256(group[0]).hexdigest())
                return
            middle=len(group)//2
            check(group[:middle]);check(group[middle:])
        check(anchors)
    data=b'\n'.join(accepted)+b'\n'
    if not accepted or len(data)>262144:raise ValueError('accepted bundle does not fit this host')
    manifest=dict(system_roots=len(anchors),accepted=len(accepted),excluded_pem_sha256=rejected,
                  accepted_bundle_sha256=hashlib.sha256(data).hexdigest())
    (args.output/'trust.json').write_text(json.dumps(manifest,indent=2)+'\n')
    args.ca=args.output/'accepted-roots.pem'
    args.ca.write_bytes(data)


def run(args, site):
    name = site['id']
    record = dict(site=name, engine=args.engine, url=site['url'], task_result='unassessed')
    png = args.output / (name + '.png')
    if png.exists():
        png.unlink()
    start = time.monotonic()
    with tempfile.TemporaryDirectory() as work:
        raw = Path(work) / 'frame.argb'
        command = ([args.binary, '--app', args.app, '--entry', site['url'], '--ca', args.ca,
                    '--budget-mib','unlimited','--backend',args.backend,'--viewport','1366x768',
                    '--run-ms','2500','--deny-remote-local','--trace-navigation','--dump',raw]
                   if args.engine == 'aster' else
                   [args.binary,site['url'],'--public-entry',HERE/'public_sites.json'] if args.engine=='webkit' else
                   ['node', HERE.parents[1]/'tools/chromium_reference.mjs', args.binary, site['url'], '--public-entry'])
        env = dict(os.environ, ASTER_REFERENCE_VIEWPORT='1366x768', ASTER_REFERENCE_PNG=str(png))
        if args.engine == 'aster':
            command.extend(['--cache-dir', Path(work) / 'cache'])
            if args.host != 'window':
                command.append('--' + args.host)
        elif args.engine == 'webkit':
            command.append('--show-window' if args.host=='window' else '--background')
        try:
            proc = subprocess.run(command, capture_output=True, text=True, errors='replace', timeout=40, env=env)
            record['exit_code'] = proc.returncode
            if args.engine == 'webkit' and args.host != 'window' and proc.returncode == 0:
                if 'WEBKIT_HOST presentation=background visible=0' not in proc.stderr:
                    raise RuntimeError('expected a background WebKit reference')
            if args.engine == 'aster':
                summary = re.search(r'^status=(.+?) exceptions=(\d+) backend=\d+ video=(\S+) frames=(\d+) heap_peak=(\d+)',proc.stdout,re.M)
                doc = re.search(r'^document nodes=(\d+)(?: received=(\d+))? title=(.*)$',proc.stderr,re.M)
                if summary:
                    record.update(status=summary[1],exceptions=int(summary[2]),video=summary[3],
                                  iterations=int(summary[4]),heap_peak=int(summary[5]))
                if args.host == 'meditation' and summary and summary[1] == 'ok' and summary[3] != 'meditation':
                    raise RuntimeError('entry sample used the wrong host')
                if doc:
                    record.update(nodes=int(doc[1]),received=int(doc[2] or 0),title=doc[3][:180])
                error = next((s[:160] for s in proc.stderr.splitlines() if s.startswith('JS:')),None)
                if error:
                    record['first_exception'] = error
                if raw.is_file() and raw.stat().st_size == SIZE[0]*SIZE[1]*4:
                    Image.frombytes('RGBA',SIZE,raw.read_bytes(),'raw','BGRA').convert('RGB').save(png)
            elif proc.returncode == 0:
                record.update(json.loads(proc.stdout))
            else:
                record['driver_error'] = '\n'.join(proc.stderr.splitlines()[:5])[:450]
        except subprocess.TimeoutExpired:
            record['observer_timeout_seconds'] = 40
    record['elapsed_seconds'] = round(time.monotonic()-start,2)
    record['has_frame'] = png.is_file()
    if record['has_frame']:
        with Image.open(png) as image:
            record.update(frame_metrics(image))
        record['png_sha256'] = hashlib.sha256(png.read_bytes()).hexdigest()
    (args.output / (name+'.json')).write_text(json.dumps(record,ensure_ascii=False,indent=2)+'\n')
    print(name,record.get('status',record.get('http_status','unavailable')),record['has_frame'],flush=True)
    return record


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine',choices=['aster','blink','webkit'])
    p.add_argument('binary',type=Path)
    p.add_argument('output',type=Path)
    p.add_argument('--app',type=Path)
    p.add_argument('--ca',type=Path)
    p.add_argument('--derive-ca',action='store_true',help='test trusted PEM anchors with Aster and record any exclusions')
    p.add_argument('--backend',choices=['roman','cairo','thorvg'],default='cairo')
    host=p.add_mutually_exclusive_group()
    host.add_argument('--host', choices=('meditation','window','headless'), default='meditation')
    host.add_argument('--headless', dest='host', action='store_const', const='headless',
                      help=argparse.SUPPRESS)
    p.add_argument('--site',action='append')
    p.add_argument('--jobs',type=int,choices=(1,2,3),default=1)
    args=p.parse_args()
    if args.engine=='aster' and not(args.app and args.ca):
        p.error('Aster requires its font mount and a trusted CA bundle')
    args.output.mkdir(parents=True,exist_ok=True)
    if args.derive_ca:
        if args.engine!='aster':p.error('--derive-ca needs Aster')
        prepare_roots(args)
    sites=json.loads((HERE/'public_sites.json').read_text())
    if args.site:
        ids=set(args.site)
        if ids.difference(s['id'] for s in sites):p.error('unknown site ID')
        sites=[s for s in sites if s['id'] in ids]
    with ThreadPoolExecutor(max_workers=args.jobs) as workers:
        rows=list(workers.map(lambda site:run(args,site),sites))
    (args.output/'entries.json').write_text(json.dumps(rows,ensure_ascii=False,indent=2)+'\n')


if __name__=='__main__':
    main()
