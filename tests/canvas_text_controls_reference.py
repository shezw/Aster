#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check single-line controls, with explicit browser mappings for differences."""
import json
from pathlib import Path
import sys
results, references, output = map(Path, sys.argv[1:])
rows = []
for backend in ('roman','cairo','thorvg'):
    actual = json.loads((results/f'canvas-text-controls-{backend}.json').read_text())
    assert actual['errors'] == [] and len(actual['metrics']) == 11
    for engine in ('webkit', 'blink'):
        ref = json.loads((references/f'{engine}.json').read_text())['results']
        assert ref['errors'] == (['separator becomes one space 2', 'separator becomes one space 3',
            'one replacement per lone surrogate', 'replaced intrinsic'] if engine == 'webkit' else [])
        for index, (native, browser) in enumerate(zip(actual['metrics'], ref['metrics'])):
            assert native['text'] == browser['text']
            # Preserve differences as observations; compare them against the
            # actual space/FFFD/notdef witness rather than a broad tolerance.
            mapped = 1 if engine == 'webkit' and index in (2, 3) else 10 if engine == 'webkit' and index == 9 else index
            witness = ref['metrics'][mapped]
            note = None
            if mapped != index:
                note = 'Aster space or U+FFFD witness; WebKit uses zero-width or notdef'
            if engine == 'blink' and index == 6:
                witness = json.loads((references/'webkit.json').read_text())['results']['metrics'][6]
                note = 'U+0085 uses notdef in Aster/WebKit; Blink uses replacement advance'
            for key in ('width', 'ascent', 'descent'):
                assert abs(native[key]-witness[key]) <= .06, (backend, engine, index, key)
            rows.append(dict(backend=backend, engine=engine, index=index, native=native,
                             browser=browser, witness_index=mapped, note=note))
output.write_text(json.dumps(rows, ensure_ascii=True, indent=2)+'\n')
print(json.dumps(dict(comparisons=len(rows), explicit_differences=sum(r['note'] is not None for r in rows), passed=True)))
