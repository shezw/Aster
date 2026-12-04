# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check that DEVICE_ENABLE=OFF removes native implementation and JS exposure."""
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

host, *archives = sys.argv[1:]
for archive in archives:
    symbols = subprocess.check_output(["nm", "-g", archive], text=True)
    names = set(re.findall(r"\b_?(aster_device_\w+|script_devices_\w+)\b", symbols))
    assert names <= {"aster_device_compiled", "aster_device_kind_compiled"}, (archive, names)
with tempfile.TemporaryDirectory(prefix="aster-device-off-") as temporary:
    Path(temporary, "index.html").write_text('''<!doctype html><script>
if (typeof aster.device !== 'undefined') throw new Error('Disabled Device Access exposed');
if (typeof aster.ui?.confirm !== 'function' || confirm('No view') !== false ||
    prompt('No view','initial') !== null || alert() !== undefined)
    throw new Error('Independent UI fallback');
aster.ui.prompt('No view').then(value=>{
    if(value!==null)throw new Error('Unexpected headless response');
    console.log('DEVICE_OFF_PASS');
});
</script>''')
    run = subprocess.run([host, "--app", temporary, "--stack-limit", "1048576"],
                         text=True, capture_output=True, timeout=30)
    assert run.returncode == 0, run.stdout + run.stderr
    rows = [json.loads(line) for line in run.stdout.splitlines()]
    assert any(row.get("message") == "DEVICE_OFF_PASS" for row in rows)
    assert rows[-1]["closed_live"] == rows[-1]["instance_live"]
print("PASS: DEVICE_ENABLE=OFF native symbols absent and local JS still runs")
