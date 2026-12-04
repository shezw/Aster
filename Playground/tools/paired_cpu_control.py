# Aster | A S T E R
# Interleaved automatic-vectorization control | 2026-11-15
# @link: https://shezw.com
# @author: shezw
# @email: hello@shezw.com
import argparse
import hashlib
import json
import pathlib
import statistics
from single_frame import run, binary


def main():
    p=argparse.ArgumentParser()
    p.add_argument('--off',type=pathlib.Path,required=True)
    p.add_argument('--on',type=pathlib.Path,required=True)
    p.add_argument('--output',type=pathlib.Path,required=True)
    args=p.parse_args();args.output.mkdir(parents=True,exist_ok=False)
    builds={'off':args.off.resolve(),'on':args.on.resolve()}
    summary={'protocol':'100 fresh native samples per cell, four-way interleaved; same CPU 0; zero warmup',
        'binaries':{mode:{e:hashlib.sha256(binary(b,e,'native').read_bytes()).hexdigest() for e in ['thorvg','cairo']} for mode,b in builds.items()},
        'rows':[]}
    order=[('off','thorvg'),('on','thorvg'),('off','cairo'),('on','cairo')]
    with (args.output/'raw.jsonl').open('w') as raw:
        for scene in ['rects','curves_static','blur']:
            cells={key:[] for key in order}; hashes={}
            for repeat in range(100):
                rotated=order[repeat%4:]+order[:repeat%4]
                if repeat%2:rotated=rotated[::-1]
                for mode,engine in rotated:
                    sample=run(builds[mode],engine,'native',scene,'fresh',1,800,480,True)
                    assert sample['execution']['auto_vectorization_disabled']==(mode=='off')
                    hashes.setdefault(engine,sample['first_hash']);assert hashes[engine]==sample['first_hash']
                    cells[mode,engine].append(sample)
                    raw.write(json.dumps({'scene':scene,'repeat':repeat,'autovector':mode,'engine':engine,'sample':sample},separators=(',',':'))+'\n')
            for (mode,engine),samples in cells.items():
                summary['rows'].append({'scene':scene,'autovector':mode,'engine':engine,'count':len(samples),
                    'mean_ms':statistics.mean(s['cold_render_ns'] for s in samples)/1e6,
                    'median_ms':statistics.median(s['cold_render_ns'] for s in samples)/1e6,
                    'thread_cpu_mean_ms':statistics.mean(s['execution']['cold_thread_cpu_ns'] for s in samples)/1e6})
            print('PASS paired',scene,flush=True)
    (args.output/'summary.json').write_text(json.dumps(summary,indent=2)+'\n')
    for row in summary['rows']:print(row)


if __name__=='__main__':main()
