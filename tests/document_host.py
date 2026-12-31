# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Exercise the delivered public-API host and compare directory/package results."""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

binary, example, pack = map(Path, sys.argv[1:4])
stack = sys.argv[4:]


def run(app, extra=(), ok=True):
    command = [str(binary), "--app", str(app), "--run-ms", "100", *stack, *extra]
    result = subprocess.run(command, text=True, capture_output=True)
    records = [json.loads(line) for line in result.stdout.splitlines()]
    if (result.returncode == 0) != ok:
        raise AssertionError((command, result.returncode, result.stdout, result.stderr))
    assert records[-1]["kind"] == "result", records
    return records


with tempfile.TemporaryDirectory(prefix="aster-document-") as temporary:
    package = Path(temporary) / "document.astp"
    subprocess.run([sys.executable, str(pack), str(example), str(package)], check=True)
    directory = run(example)
    archived = run(package)
    assert directory[:-1] == archived[:-1], (directory, archived)
    logs = [r["message"] for r in directory if r["kind"] == "console"]
    assert logs == ["classic", "module", "module microtask", "DOMContentLoaded", "timer: 3 rows", "load"], logs
    dom = [r["html"] for r in directory if r["kind"] == "dom"][0]
    assert '<p id="status">目录和 .astp 共用应用代码</p>' in dom, dom
    assert 'العربية' in dom and 'नमस्ते' in dom
    assert run(example, ["--entry", "missing.html"], ok=False)[-1]["status"] == "not found"
    assert run(example, ["--memory-limit", "16384"], ok=False)[-1]["status"] == "out of memory"
    (Path(temporary) / "index.html").write_text("<script>throw Error('expected-failure')</script>")
    failed = run(temporary, ok=False)
    assert any(r["kind"] == "exception" and "expected-failure" in r["message"] for r in failed)
    if os.environ.get("ASTER_TEST_BUILTIN_DEBUG_INFO", "LINES") != "NONE":
        (Path(temporary) / "index.html").write_text("<script>AbortSignal.timeout()</script>")
        failure = next(r["message"] for r in run(temporary, ok=False) if r["kind"] == "exception")
        frame = re.search(r"at timeout \(<aster-abort>:(\d+)", failure)
        assert frame, failure
        source = (Path(__file__).resolve().parents[1] / "src/script/abort.js").read_text().splitlines()
        line = int(frame[1])
        assert 1 <= line <= len(source) and "throw new TypeError(" in source[line - 1], failure
    with tempfile.TemporaryDirectory() as temp:
        fixture = Path(temp)
        source = Path(__file__).parent / "modern_web/class_collection.html"
        (fixture / "index.html").write_bytes(source.read_bytes())
        collection = run(fixture)
        messages = [r["message"] for r in collection if r["kind"] == "console"]
        assert messages == ["CATALOG_LOG debug", "CATALOG_LOG info", "CATALOG_LOG warn"], messages
        assert collection[-1]["exceptions"] == 0
        assert "<title>Collection ready</title>" in next(r["html"] for r in collection if r["kind"] == "dom")
        (fixture / "index.html").write_bytes((source.parent / "form_collections.html").read_bytes())
        controls = run(fixture)
        assert controls[-1]["exceptions"] == 0
        assert "<title>Form controls ready</title>" in next(r["html"] for r in controls if r["kind"] == "dom")
        # A formatting entry keeps the original start tag while script mutates the live node.
        # Reconstructed links own their inline handler just like normally parsed ones.
        (fixture / "index.html").write_text("""<!doctype html><title>Pending</title><body>
<p><a data-v="original" onclick="globalThis.seen=(globalThis.seen||0)+1">one<script>
document.querySelector('a').setAttribute('data-v','changed');
</script></p><p>two</a></p><script>
const links=document.querySelectorAll('a');
if(links.length!==2 || links[0].getAttribute('data-v')!=='changed' ||
   links[1].getAttribute('data-v')!=='original') throw Error('Formatting token reconstruction');
for(const link of links) link.dispatchEvent(new Event('click'));
if(globalThis.seen!==2) throw Error('Reconstructed content handlers');
document.title='Formatting ready';</script>""")
        formatting = run(fixture)
        assert formatting[-1]["exceptions"] == 0
        assert "<title>Formatting ready</title>" in next(r["html"] for r in formatting if r["kind"] == "dom")
        (fixture / "index.html").write_bytes((source.parent / "child_node.html").read_bytes())
        children = run(fixture)
        assert children[-1]["exceptions"] == 0 and children[-1]["closed_live"] <= children[-1]["instance_live"], children[-1]
        assert "<title>ChildNode ready</title>" in next(r["html"] for r in children if r["kind"] == "dom")
        (fixture / "index.html").write_bytes((source.parent / "constructed_sheets.html").read_bytes())
        sheets = run(fixture)
        assert sheets[-1]["exceptions"] == 0 and sheets[-1]["closed_live"] <= sheets[-1]["instance_live"], sheets[-1]
        assert "<title>Sheets ready</title>" in next(r["html"] for r in sheets if r["kind"] == "dom")
        (fixture / "catalog.css").write_text(".from-link { color: green }")
        (fixture / "index.html").write_bytes((source.parent / "associated_sheets.html").read_bytes())
        associated = run(fixture)
        checks = next(json.loads(row["message"].removeprefix("SHEET-CATALOG ")) for row in associated
                      if row.get("message", "").startswith("SHEET-CATALOG "))
        assert len(checks) >= 19 and all(row["passed"] for row in checks), checks
        assert associated[-1]["exceptions"] == 0 and associated[-1]["closed_live"] <= associated[-1]["instance_live"], associated[-1]
        page = (source.parent / "range_contents.html").read_text()
        (fixture / "index.html").write_text(page.replace("<!doctype html>", "<!doctype html><html data-matrix>", 1))
        contents = run(fixture, extra=("--run-ms", "1200"))
        checks = next(json.loads(row["message"].removeprefix("RANGE-CONTENTS ")) for row in contents
                      if row.get("message", "").startswith("RANGE-CONTENTS "))
        assert len(checks) == 18 and all(row["passed"] for row in checks), checks
        # Each reference digest covers source tree, fragment, node identity and two live ranges.
        expected = [("deleteContents", 4116180463), ("extractContents", 3108169008), ("cloneContents", 455159937)]
        assert [(r["name"], r["cases"], r["digest"]) for r in checks[-3:]] == [
            (op + " boundary matrix", 351, digest) for op, digest in expected], checks[-3:]
        assert contents[-1]["exceptions"] == 0 and contents[-1]["closed_live"] <= contents[-1]["instance_live"], contents[-1]
        (fixture / "index.html").write_bytes((source.parent / "rendered_text.html").read_bytes())
        rendered = run(fixture)
        assert rendered[-1]["exceptions"] == 0 and rendered[-1]["closed_live"] <= rendered[-1]["instance_live"], rendered[-1]
        assert "<title>Rendered text ready</title>" in next(r["html"] for r in rendered if r["kind"] == "dom")
        (fixture / "index.html").write_bytes((source.parent / "tree_walker.html").read_bytes())
        walker = run(fixture)
        assert walker[-1]["exceptions"] == 0 and walker[-1]["closed_live"] <= walker[-1]["instance_live"], walker[-1]
        assert "<title>Tree walker ready</title>" in next(r["html"] for r in walker if r["kind"] == "dom")
        (fixture / "index.html").write_bytes((source.parent / "named_form.html").read_bytes())
        named = run(fixture)
        assert named[-1]["exceptions"] == 0
        assert "<title>Named forms ready</title>" in next(r["html"] for r in named if r["kind"] == "dom")
    for result in (directory[-1], archived[-1]):
        assert result["exceptions"] == 0 and result["heap_peak"] < 8 * 1024 * 1024
        assert result["closed_live"] <= result["instance_live"], result
        print(json.dumps(result, ensure_ascii=False))
print("PASS: public document host, ordered events, equal directory/package DOM, failures")
