# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise four declared defects, then verify the affected assertions recover on a clean rerun."""
import argparse
import json
from assess import compare
from pathlib import Path


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('root',type=Path,help='contains blink, webkit, injected and restored captures')
    p.add_argument('out',type=Path)
    args=p.parse_args()
    rows={k:json.loads((args.root/k/'capture.json').read_text()) for k in ['blink','webkit','injected','restored']}
    proof={}
    for key,assertion in [('03-800','geometry'),('12-800','pixels/final'),('27-800','operation'),('31-800','intermediate-frame')]:
        bad=compare(args.root,rows,key,'injected',injected=True)
        good=compare(args.root,rows,key,'restored')
        detected=assertion in bad['issues']
        recovered=good['state']!='incomplete' and assertion not in good['issues']
        proof[key]=dict(assertion=assertion,detected=detected,recovered=recovered,bad=bad,good=good)
    args.out.write_text(json.dumps(proof,indent=2)+'\n')
    for k,v in proof.items():print(k,v['assertion'],v['detected'],v['recovered'])
    return int(not all(item['detected'] and item['recovered'] for item in proof.values()))


if __name__=='__main__':raise SystemExit(main())
