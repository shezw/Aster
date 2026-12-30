# Aster | Embedded script profile task in Meditation | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the offline application, apply its profile by pointer, and check the presented result."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from govuk_task import packet


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('binary',type=Path)
    cli.add_argument('fonts',type=Path)
    cli.add_argument('backend',choices=['roman','cairo','thorvg','blink'])
    cli.add_argument('--image',type=Path)
    cli.add_argument('--digests',choices=['ON','OFF'],default='ON')
    args=cli.parse_args()
    with TemporaryDirectory() as folder:
        root=Path(folder)
        page=root/'index.html'
        shutil.copyfile(Path(__file__).with_suffix('.html'),page)
        image=args.image or root/'profile.png'
        if args.backend=='blink':
            replay=root/'click.json'
            replay.write_text(json.dumps([
                {'method':'Input.dispatchMouseEvent','params':{'type':event,'x':46,'y':73,'button':'left','clickCount':1}}
                for event in ('mousePressed','mouseReleased')]))
            runner=Path(__file__).resolve().parents[2]/'tools/chromium_reference.mjs'
            env=dict(os.environ,ASTER_REFERENCE_VIEWPORT='160x96',ASTER_REFERENCE_PNG=str(image.resolve()))
            proc=subprocess.run(['node',runner,args.binary,page.as_uri(),replay],capture_output=True,text=True,env=env,timeout=35)
            assert proc.returncode==0,proc.stderr
            result=json.loads(proc.stdout)['results']
            assert not result['failures'],result
        else:
            for font in args.fonts.iterdir():
                if font.suffix in ('.ttf','.otf'):
                    shutil.copyfile(font,root/font.name)
            replay=root/'click'
            replay.write_bytes(packet(0,46,73,600)+packet(2,46,73,650))
            pixels=root/'frame.argb'
            cmd=[args.binary.resolve(),'--app',root,'--meditation','--deny-network','--viewport','160x96',
                 '--budget-mib','8','--backend',args.backend,'--run-ms','1000','--timed-replay',replay,
                 '--trace-navigation','--dump',pixels]
            proc=subprocess.run(cmd,cwd=root,capture_output=True,text=True,timeout=20)
            log=proc.stdout+proc.stderr
            rows=[json.loads(line.split('DATA_SCRIPTS ',1)[1]) for line in log.splitlines() if 'DATA_SCRIPTS ' in line]
            expected=['JS: corrupt resource']+['JS: unsupported']*3
            expected+=['JS: denied']*2 if args.digests=='ON' else ['JS: unsupported']*3
            assert proc.returncode==1 and len(rows)==1 and f'status=ok exceptions={len(expected)} ' in log and 'closed_blocks=1' in log,(proc.returncode,log)
            assert [line for line in log.splitlines() if line.startswith('JS: ')]==expected,log
            assert 'title=Profile applied' in log and 'video=meditation' in log,log
            assert not (root/'aster_cache').exists()
            if 'network-file-cache' in log:
                assert 'network-file-cache hits=0 decoded=0 validated=0' in log,log
            result=rows[0]
            frame=pixels.read_bytes()
            assert len(frame)==160*96*4 and frame[:160*56*4]==bytes.fromhex('527828ff')*(160*56)
            if args.image:
                from PIL import Image
                Image.frombytes('RGBA',(160,96),frame,'raw','BGRA').save(image)
        if args.backend=='blink' or args.image:
            from PIL import Image
            with Image.open(image) as shot:
                assert shot.size==(160,96) and shot.convert('RGB').crop((0,0,160,56)).getcolors()==[(8960,(40,120,82))]
        assert not result['failures'] and len(result['mediaProbes'])==2,result
        assert result['signedClassic']==['error','load' if args.digests=='ON' else 'error'],result
        assert result['seen'].count('verified')==(1 if args.digests=='ON' else 0),result
        if args.backend!='blink':
            assert result['mediaProbes']==['error','error'],result
        for outcome,marker in zip(result['mediaProbes'],['image-probe','csv-probe']):
            assert outcome in ('load','error') and (marker in result['seen'])==(outcome=='load'),result
        print(json.dumps(result,ensure_ascii=False))


if __name__=='__main__':
    main()
