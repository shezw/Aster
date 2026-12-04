# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run unchanged pinned engine regressions through Aster's actual JS runtime."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

binary, source = map(Path, sys.argv[1:3])
for name in ("test_language.js", "test_loop.js", "test_closure.js", "test_bigint.js", "test_builtin.js"):
    with tempfile.TemporaryDirectory(prefix="aster-engine-") as temporary:
        root = Path(temporary)
        shutil.copyfile(source / "tests" / name, root / name)
        (root / "index.html").write_text('<!doctype html><script src="' + name + '"></script>')
        # Upstream engine stress is independent of the 8 MiB application gate.
        result = subprocess.run([str(binary), "--app", str(root), "--memory-limit", "64M",
                                 "--execution-limit-ms", "30000", "--stack-limit", "4194304"],
                                capture_output=True, text=True, timeout=60)
        if result.returncode:
            raise AssertionError((name, result.returncode, result.stdout, result.stderr))
        record = json.loads(result.stdout.splitlines()[-1])
        assert record["exceptions"] == 0
        print(json.dumps({"file": name, "sha256": hashlib.sha256((root / name).read_bytes()).hexdigest(),
                          "result": record}))
print("PASS: five unchanged QuickJS engine regression files; test-only std.gc and os.setTimeout use Aster collection/tasks")
