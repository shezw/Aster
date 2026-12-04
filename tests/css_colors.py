# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check supported sRGB color syntax against every case in seven pinned files."""
import json
from pathlib import Path
import re
import subprocess
import sys

binary, corpus, output = map(Path, sys.argv[1:])
process = subprocess.Popen([str(binary)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
reports = []
files = ('color_keywords_3', 'color_keywords_4', 'color_hexadecimal_3', 'color_hexadecimal_4',
         'color_hsl_3', 'color_hsl_4', 'color_hwb_4')
for filename in files:
    cases = json.loads((corpus / (filename + '.json')).read_text())
    failures = []
    for index in range(0, len(cases), 2):
        source, expected = cases[index:index+2]
        process.stdin.write(json.dumps(dict(text=source, mode='color')) + '\n'); process.stdin.flush()
        line = process.stdout.readline()
        if not line: raise RuntimeError('Color runner stopped: ' + source)
        reply = json.loads(line); actual = reply.get('color')
        if isinstance(expected, str) and expected.startswith(('rgb(', 'rgba(')):
            components = [float(v) for v in re.findall(r'[-+]?(?:\d+(?:\.\d*)?|\.\d+)', expected)]
            expected_value = [v / 255 for v in components[:3]] + [components[3] if len(components)>3 else 1]
            # Corpus serializes RGB to integer channels. Compare within half
            # one 8-bit step; alpha remains a separate 1e-6 numeric check.
            passed = isinstance(actual, list) and all(abs(actual[i]-expected_value[i]) <= (0.501/255 if i<3 else 1e-6) for i in range(4))
        else: passed = actual == expected
        if not passed: failures.append(dict(index=index//2, input=source, expected=expected, actual=actual))
    report = dict(file=filename + '.json', cases=len(cases)//2, passed=len(cases)//2-len(failures), failures=failures)
    reports.append(report); print(json.dumps({k:v for k,v in report.items() if k != 'failures'}))
process.stdin.close(); code = process.wait()
output.write_text(json.dumps(reports, ensure_ascii=False, indent=2) + '\n')
sys.exit(bool(code or any(r['failures'] for r in reports)))
