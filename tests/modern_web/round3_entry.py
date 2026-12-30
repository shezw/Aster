# Aster | Round 3 100-site (80 dev + 20 blind) entry and telemetry runner | 2026-12-01
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run Round 3 frozen 100-site (80 dev + 20 blind) entry telemetry with zero-crash checks."""
import argparse
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import public_entry


def load_sites(corpus):
    dev = json.loads((HERE / 'round3_dev_sites.json').read_text())
    blind = json.loads((HERE / 'round3_blind_sites.json').read_text())
    assert len(dev) == 80 and len(blind) == 20, (len(dev), len(blind))
    assert not ({s['id'] for s in dev} & {s['id'] for s in blind}), 'duplicate ids between dev and blind'
    if corpus == 'dev':
        return dev
    if corpus == 'blind':
        return blind
    return dev + blind


def classify_failure(record):
    status = record.get('status')
    if record.get('exit_code', 0) not in (0, 1) and status is None:
        if 'timeout' in str(record.get('error', '')).lower():
            return 'driver-timeout'
        return 'crash-or-signal'
    if status == 'timed out':
        return 'network-timeout'
    if status != 'ok':
        return f'host-{status or "error"}'
    if not record.get('has_frame'):
        return 'no-frame'
    if record.get('uniform_rgb') is not None:
        return 'uniform-frame'
    return 'rendered'


def summarize(sites, records):
    by_id = {s['id']: s for s in sites}
    cat_stats = defaultdict(lambda: {'total': 0, 'rendered': 0, 'zero_exc': 0, 'crashes': 0, 'external_timeout': 0})
    group_stats = defaultdict(lambda: {'total': 0, 'rendered': 0, 'zero_exc': 0, 'crashes': 0, 'external_timeout': 0})
    exc_clusters = Counter()
    crashes = []
    for r in records:
        meta = by_id[r['site']]
        cls = classify_failure(r)
        r['classification'] = cls
        r['group'] = meta['group']
        r['category'] = meta['category']
        r['blind'] = meta['blind']
        for bucket in (cat_stats[meta['category']], group_stats[meta['group']]):
            bucket['total'] += 1
            if cls == 'rendered':
                bucket['rendered'] += 1
                if r.get('exceptions', 0) == 0:
                    bucket['zero_exc'] += 1
            elif cls in ('network-timeout', 'driver-timeout'):
                bucket['external_timeout'] += 1
            elif cls == 'crash-or-signal':
                bucket['crashes'] += 1
        if cls == 'crash-or-signal':
            crashes.append(r['site'])
        fe = r.get('first_exception')
        if fe:
            norm = re.sub(r'https?://\S+', '<url>', fe)
            norm = re.sub(r'\b0x[0-9a-f]+\b|\b\d{4,}\b', '<n>', norm)
            exc_clusters[norm[:140]] += 1
    return {
        'total': len(records),
        'rendered': sum(1 for r in records if r['classification'] == 'rendered'),
        'rendered_zero_exc': sum(1 for r in records if r['classification'] == 'rendered' and r.get('exceptions', 0) == 0),
        'external_timeouts': sum(1 for r in records if r['classification'] in ('network-timeout', 'driver-timeout')),
        'uniform_frames': sum(1 for r in records if r['classification'] == 'uniform-frame'),
        'crashes': crashes,
        'groups': dict(group_stats),
        'categories': dict(cat_stats),
        'top_exceptions': exc_clusters.most_common(25),
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary', type=Path)
    p.add_argument('output', type=Path)
    p.add_argument('--app', type=Path, required=True)
    p.add_argument('--ca', type=Path, required=True)
    p.add_argument('--backend', choices=('roman','cairo','thorvg'), default='cairo')
    p.add_argument('--corpus', choices=('dev', 'blind', 'all'), default='dev')
    p.add_argument('--workers', type=int, default=4)
    p.add_argument('--sites', nargs='+')
    args = p.parse_args()
    args.engine = 'aster'
    args.host = 'meditation'
    args.output.mkdir(parents=True, exist_ok=True)
    sites = load_sites(args.corpus)
    if args.sites:
        wanted = set(args.sites)
        sites = [s for s in sites if s['id'] in wanted]
    if args.ca.stat().st_size > 262144:
        public_entry.prepare_roots(args)
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        records = list(pool.map(lambda s: public_entry.run(args, s), sites))
    summary = summarize(sites, records)
    (args.output / 'entries.json').write_text(json.dumps(records, indent=2, ensure_ascii=False) + '\n')
    (args.output / 'summary.json').write_text(json.dumps(summary, indent=2, ensure_ascii=False) + '\n')
    print(f"ROUND3 [{args.corpus}/{args.backend}] rendered={summary['rendered']}/{summary['total']} "
          f"zero_exc={summary['rendered_zero_exc']}/{summary['rendered']} "
          f"timeouts={summary['external_timeouts']} uniform={summary['uniform_frames']} "
          f"crashes={len(summary['crashes'])}", flush=True)
    for g, st in summary['groups'].items():
        print(f"  group {g}: rendered={st['rendered']}/{st['total']} zero_exc={st['zero_exc']} timeouts={st['external_timeout']} crashes={st['crashes']}")
    for c, st in summary['categories'].items():
        print(f"  cat {c}: rendered={st['rendered']}/{st['total']} zero_exc={st['zero_exc']} timeouts={st['external_timeout']}")
    if summary['top_exceptions']:
        print('  top exceptions:')
        for msg, cnt in summary['top_exceptions'][:15]:
            print(f'    [{cnt}x] {msg}')
    return 1 if summary['crashes'] else 0


if __name__ == '__main__':
    raise SystemExit(main())
