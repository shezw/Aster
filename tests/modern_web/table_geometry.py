# Aster | Verify native and CSS table sizing using the view host | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

binary, fonts, backend = sys.argv[1:]
with TemporaryDirectory() as root:
    app = Path(root)
    for name in ('NotoSans-Regular.ttf', 'NotoNaskhArabic-Regular.ttf', 'NotoSansCJKsc-Regular.otf'):
        shutil.copyfile(Path(fonts) / name, app / name)
    shutil.copyfile(Path(__file__).with_suffix('.html'), app / 'index.html')
    proc = subprocess.run([binary, '--app', root, '--backend', backend, '--meditation', '--viewport',
                           '800x600', '--run-ms', '100'], capture_output=True, text=True, timeout=30)
    log = proc.stdout + proc.stderr
    print(log)
    result = next(json.loads(s.removeprefix('TABLE_GEOMETRY ')) for s in log.splitlines() if s.startswith('TABLE_GEOMETRY '))
    assert proc.returncode == 0 and 'status=ok exceptions=0' in log and 'closed_blocks=1' in log
    assert len(result['results']) == 28 and all(check['passed'] for check in result['results'])
