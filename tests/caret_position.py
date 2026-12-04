# Aster | Verify local caret queries under the default budget | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    shutil.copyfile(Path(__file__).parent/'modern_web/caret_position.html', root/'index.html')
    shutil.copyfile(Path(sys.argv[2])/'NotoSans-Regular.ttf', root/'NotoSans-Regular.ttf')
    run = subprocess.run([sys.argv[1], '--app', tmp, '--run-ms', '80', '--stack-limit', '4194304'],
                         capture_output=True, text=True, timeout=15)
    rows = [json.loads(line) for line in run.stdout.splitlines()]
    result = next((row for row in rows if row['kind'] == 'result'), {})
    passed = (run.returncode == 0 and any(row.get('message') == 'CARET_POSITION_PASS' for row in rows)
              and result.get('budget') == 8388608 and result.get('closed_live') == result.get('instance_live'))
    if not passed:
        sys.exit(str([row for row in rows if row['kind'] != 'dom']) + run.stderr)
    print(json.dumps(result))
