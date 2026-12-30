# Aster | A S T E R | Replay Bootstrap's official 5.3.3 validation form
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Usage: python3 bootstrap_validation.py VIEW_DEMO FONT_DIR BOOTSTRAP_CHECKOUT BACKEND"""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import packet, text_packet


FILES = {
    'site/content/docs/5.3/forms/validation.md': '1eb5daca6c83cf973183678a2d48a02a74ae90fc3628c4c86db4f15083d50da1',
    'dist/css/bootstrap.min.css': '3c8f27e6009ccfd710a905e6dcf12d0ee3c6f2ac7da05b0572d3e0d12e736fc8',
    'site/static/docs/5.3/assets/js/validate-forms.js': '646963e25a3b21e173ba13a910d8741d7a10560736a65fc357897a552eea0d3e',
}

PROBE = """
const form=document.querySelector('.needs-validation'), city=document.querySelector('#validationCustom03');
function observe(phase) {
  const result={phase, activated:form.classList.contains('was-validated'), city:city.value,
    border:getComputedStyle(city).borderTopColor, message:getComputedStyle(city.nextElementSibling).display};
  console.log('BOOTSTRAP '+JSON.stringify(result));
}
window.addEventListener('load',()=>observe('initial'));
form.addEventListener('submit',()=>setTimeout(()=>observe('submit'),220));
city.addEventListener('input',()=>setTimeout(()=>observe('corrected'),220));
"""


def run(args, work):
    app = work/'app'
    frames = work/'frames'
    app.mkdir(parents=True, exist_ok=True)
    frames.mkdir(exist_ok=True)
    for name, digest in FILES.items():
        source = args.checkout/name
        data = source.read_bytes()
        assert sha256(data).hexdigest() == digest, f'expected Bootstrap v5.3.3: {name}'
        if source.suffix == '.md':
            docs = data.decode()
            start = docs.index('<form class="row g-3 needs-validation"')
            form = docs[start:docs.index('</form>', start) + len('</form>')]
        else:
            (app/source.name).write_bytes(data)
    for font in args.fonts.glob('Noto*'):
        shutil.copyfile(font, app/font.name)
    (app/'index.html').write_text('<!doctype html><meta charset=utf-8><title>Bootstrap validation</title>'
        '<link rel="stylesheet" href="bootstrap.min.css"><main class="container py-4">'+form+
        '</main><script src="validate-forms.js"></script><script>'+PROBE+'</script>')

    taps = work/'taps'
    taps.write_bytes(packet(1,1,1,0) + packet(0,137,259,120) + packet(2,137,259,160) +
                     packet(1,1,1,520) + packet(0,170,183,620) + packet(2,170,183,660) +
                     text_packet('Paris',760) + packet(1,1,1,1140))
    proc = subprocess.run([args.binary.resolve(),'--meditation','--app',app,'--backend',args.backend,
                           '--budget-mib','unlimited','--viewport','880x520','--run-ms','1350',
                           '--timed-replay',taps,'--replay-checkpoints',frames],
                          text=True,capture_output=True,timeout=30)
    log = proc.stdout + proc.stderr
    (work/'result.log').write_text(log)
    assert proc.returncode == 0 and 'exceptions=0' in log and 'video=meditation ' in log, log
    states = [json.loads(line[10:]) for line in log.splitlines() if line.startswith('BOOTSTRAP ')]
    expected = [
        (1,142,'initial',False,'','none',(222,226,230)),
        (4,167,'submit',True,'','block',(220,53,69)),
        (8,167,'corrected',True,'Paris','none',(25,135,84)),
    ]
    assert len(states) == len(expected), log
    for state, (i,y,phase,active,value,display,color) in zip(states,expected):
        assert state == dict(phase=phase,activated=active,city=value,message=display,border=f'rgb{color}'), state
        raw = (frames/f'{i}.argb').read_bytes()
        assert len(raw) == 880*520*4
        offset = (y*880+210)*4
        assert raw[offset:offset+3][::-1] == bytes(color), (i,color)
    print(f'{args.backend}: official submit, input correction, feedback and presented border passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path)
    parser.add_argument('fonts',type=Path)
    parser.add_argument('checkout',type=Path)
    parser.add_argument('backend',choices=('roman','cairo','thorvg'))
    parser.add_argument('--output',type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        run(args,args.output or Path(tmp))
