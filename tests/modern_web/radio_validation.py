# Aster | Native radio validation and Meditation input regression | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from govuk_task import packet

EXPECTED = {
    'disabledRequired':'b', 'bothCandidates':'a b', 'selectedOptional':'submit',
    'disabledSelected':'submit', 'fieldset':'b', 'datalist':'b', 'unnamed':'submit',
    'emptyName':'submit', 'unnamedOnly':'submit', 'readonlyMember':'b', 'datalistChecked':'submit',
    'firstLegend':'b', 'changedOwner':'submit a', 'caseSensitive':'a', 'external':'a b',
    'otherOwner':'a', 'interleaved':'b text a', 'groupChanges':'a b submit a submit',
    'formNoValidate':'submit', 'many':True,
    # HTML's static validation snapshots invalid controls before dispatching events.
    'mutationSnapshot':'a b submit',
    'sameValidity':True,'brands':True,'detachedLive':'true false false true false false',
    'eligibility':'false true false false true true',
    'date':'2000-02-29|||12024-02-29|','month':'2024-01|||',
    'week':'2015-W53||2020-W53||2022-W01','time':'00:00|23:59:58.100||||',
    'local':'2020-02-29T10:23|2020-02-29T10:23:20.1|2020-02-29T12:05:00.003|',
    'dirtyClone':'2024-02-29 2020-02-29',
}


def check(binary, fonts, backend, work):
    work.mkdir(exist_ok=True, parents=True)
    app = work/'app'
    app.mkdir(exist_ok=True)
    shutil.copyfile(Path(__file__).with_suffix('.html'), app/'index.html')
    for font in ('NotoSans-Regular.ttf','NotoNaskhArabic-Regular.ttf','NotoSansCJKsc-Regular.otf'):
        dest = app/font
        if not dest.exists():
            dest.symlink_to((fonts/font).resolve())
    events = [(1,4,4,0), (0,59,115,120), (2,59,115,170), (0,18,77,290),
              (2,18,77,340), (0,59,115,460), (2,59,115,510)]
    taps = work/'input'
    taps.write_bytes(b''.join(packet(*event) for event in events))
    cmd = [binary,'--app',app,'--backend',backend,'--meditation','--viewport','300x148',
           '--run-ms','650','--timed-replay',taps,'--replay-checkpoints',work]
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=20)
    log = proc.stdout + proc.stderr
    (work/'result.log').write_text(log)
    assert proc.returncode==0 and 'exceptions=0' in log and 'video=meditation' in log, log
    results = json.loads(next(line[11:] for line in log.splitlines() if line.startswith('RADIOGROUP ')))
    assert results==EXPECTED, {k:(v,results.get(k)) for k,v in EXPECTED.items() if results.get(k)!=v}
    assert [line for line in log.splitlines() if line.startswith('BOOKING ')]==['BOOKING missing','BOOKING confirmed'], log
    for index, rgb in [(1,'dce4e9'),(3,'953449'),(5,'953449'),(7,'206746')]:
        frame = (work/f'{index}.argb').read_bytes()
        assert len(frame)==300*148*4
        for y in range(109,124):
            for x in range(256,272):
                i = (y*300+x)*4
                assert frame[i:i+3][::-1].hex()==rgb,(index,x,y,rgb)
    print(f'{backend}: {len(results)} form checks and 4 presented feedback states passed')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('binary',type=Path)
    parser.add_argument('fonts',type=Path)
    parser.add_argument('backend',choices=['roman','cairo','thorvg'])
    parser.add_argument('--output',type=Path)
    args=parser.parse_args()
    with TemporaryDirectory() as tmp:
        check(args.binary.resolve(),args.fonts,args.backend,args.output or Path(tmp))
