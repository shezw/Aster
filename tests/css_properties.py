# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Property grammar and shorthand witnesses; optional actual WebKit/Blink comparison."""
import argparse
import html
import json
import re
import subprocess
import tempfile
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("binary", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--webkit", type=Path)
parser.add_argument("--chromium", type=Path)
args = parser.parse_args()
cases = []


def samples(prop, good, bad):
    for expected, values in [(True, good), (False, bad)]:
        cases.extend({"property": prop, "text": value, "valid": expected} for value in values)


samples("width", ["0", "2px", "50%", "2em", "auto", "min-content", "calc(50% - 2rem)",
                  "calc(-2px)", "min(10px, 30%)", "var(--width)", "initial", "revert-layer"],
        ["2", "-2px", "-2%", "red", "calc(1px + 2)", "var(--)", "var(width)", "1px !", "inherit auto"])
samples("margin", ["auto", "1px 2px 3px 4px", "-1px 20%", "var(--m)", "0 0", "revert"],
        ["1px 2px 3px 4px 5px", "1", "red", "var(--x y)"])
samples("padding", ["0", "1px 2%", "calc(-1px)"], ["auto", "-1px", "1px -2%"])
samples("border", ["solid", "1px solid red", "red 2px dashed", "currentcolor", "var(--border)"],
        ["solid dashed", "1px 2px", "red blue", "auto", "2% solid"])
samples("border-radius", ["4px", "1px 2px / 3px 4px", "50%", "1px 2px 3px 4px/5px 6px"],
        ["1px /", "/ 1px", "1px / 2px / 3px", "-1px", "1px 2px 3px 4px 5px"])
samples("box-shadow", ["none", "1px 2px", "inset red 1em -2px 3px -4px", "1px 2px blue inset", "0 0 calc(-1px)",
                       "1px 2px, currentColor -3px 4px 5px 6px", "var(--shadow)", "inherit"],
        ["1px", "red", "1px 2px -1px", "1% 2px", "1px red 2px", "1px 2px red 3px", "inset inset 1px 2px", "none,0 0", "0 0,"])
samples("flex", ["1", "2 3", "2 3 10%", "2 10px", "10px 2", "10px 2 3", "auto", "none", "0 0 auto"],
        ["-1", "2 -1", "1 auto 2", "auto auto", "1 2 3px 4", "-2px"])
samples("flex-flow", ["row", "wrap", "wrap column-reverse"], ["row column", "wrap wrap", "1"])
samples("gap", ["1px", "1px 2%", "normal", "normal 2px"], ["-1px", "1px 2px 3px", "auto"])
samples("overflow", ["hidden", "scroll auto", "clip hidden"], ["none", "auto auto auto"])
samples("opacity", ["0.3", "50%", "-1", "2", "calc(3 / 2)", "calc(50% + 10%)", "calc(.2 + .3)"], ["auto", "1px", "calc(50% + .1)"])
samples("z-index", ["auto", "1", "-2", "calc(1.5)"], ["1.5", "2px"])
samples("font-weight", ["normal", "bolder", "200", "450.5", "1000", "calc(-1)"], ["0", "1001", "20%"])
samples("font-style", ["italic", "oblique", "oblique 20deg", "oblique -90deg"], ["oblique 91deg", "italic 20deg", "oblique 20"])
samples("font-family", ["serif", "'My Font', sans-serif", "My Font", '"inherit"', "inherit Foo", "Foo inherit", "Foo serif", r"Foo\,Bar"],
        ["", "serif,", "12px", "inherit, serif", "serif Foo"])
samples("line-height", ["normal", "1.5", "120%", "20px", "calc(1.2)"], ["-1", "-2px", "1px 2px"])
samples("justify-content", ["center", "space-between", "safe center"], ["safe space-between", "baseline", "first baseline"])
samples("align-items", ["stretch", "baseline", "last baseline", "unsafe flex-end"], ["space-between", "auto", "safe baseline"])
samples("all", ["initial", "unset", "inherit", "revert", "var(--reset)"], ["auto", "none", "red"])
samples("unknown-property", [], ["1px", "initial", "var(--x)"])

requests = [dict(mode="property", property=c["property"], text=c["text"]) for c in cases]
run = subprocess.run([str(args.binary.resolve())], input="\n".join(map(json.dumps, requests))+"\n",
                     capture_output=True, text=True, check=True)
actual = list(map(json.loads, run.stdout.splitlines()))
assert len(actual) == len(cases)
failures = []
for i, (case, result) in enumerate(zip(cases, actual)):
    if result["valid"] != case["valid"]:
        failures.append(dict(index=i, **case, aster=result["valid"]))


def expanded(prop, text):
    return next(result["items"] for case, result in zip(cases, actual) if case["property"] == prop and case["text"] == text)


assert [v["value"] for v in expanded("margin", "1px 2px 3px 4px")] == ["1px", "2px", "3px", "4px"]
assert [v["value"] for v in expanded("margin", "-1px 20%")] == ["-1px", "20%", "-1px", "20%"]
assert [v["value"] for v in expanded("flex", "1")] == ["1", "1", "0%"]
assert [v["value"] for v in expanded("flex", "none")] == ["0", "0", "auto"]
assert [v["value"] for v in expanded("border-radius", "1px 2px / 3px 4px")] == ["1px", "2px", "1px", "2px"]
assert [v["second"] for v in expanded("border-radius", "1px 2px / 3px 4px")] == ["3px", "4px", "3px", "4px"]
assert all(v["pending"] for v in expanded("border", "var(--border)"))
assert len(expanded("border", "solid")) == 12
assert {v["property"] for v in expanded("all", "initial")}.isdisjoint({"direction", "unicode-bidi"})

report = dict(tests=len(cases), passed=len(cases)-len(failures), failures=failures, browsers={})
with tempfile.TemporaryDirectory(prefix="aster-property-reference-") as tmp:
    page = Path(tmp)/"index.html"
    page.write_text("<!doctype html><meta charset=utf-8><body><script>const cases=" + json.dumps(cases) + """;
const element=document.createElement('div');
window.__wptResults=cases.map((c,i)=>{element.style.cssText='';element.style.setProperty(c.property,c.text);
 const valid=element.style.length>0;
 return {name:String(i),passed:valid===c.valid,actual:valid};});
window.__wptFinished=true;
const out=document.createElement('pre');out.id='__aster_wpt_output';out.textContent=JSON.stringify(__wptResults);document.body.appendChild(out);
</script>""", encoding="utf-8")
    if args.webkit:
        result = subprocess.run([str(args.webkit.resolve()), page.as_uri()], capture_output=True, text=True, check=True, timeout=40)
        report["browsers"]["webkit"] = json.loads(result.stdout)
    if args.chromium:
        result = subprocess.run([str(args.chromium), "--headless=new", "--disable-gpu", "--no-first-run", "--disable-background-networking",
                                 "--user-data-dir="+str(Path(tmp)/"chrome"), "--dump-dom", page.as_uri()],
                                capture_output=True, text=True, check=True, timeout=40)
        match = re.search(r'<pre id="__aster_wpt_output">(.*?)</pre>', result.stdout, re.S)
        assert match, result.stdout
        report["browsers"]["blink"] = dict(results=json.loads(html.unescape(match.group(1))))
for name, result in report["browsers"].items():
    assert len(result["results"]) == len(cases)
    result["differences"] = [dict(index=i, **cases[i], aster=actual[i]["valid"], browser=r["actual"])
                             for i,r in enumerate(result["results"]) if r["actual"] != actual[i]["valid"] or not r["passed"]]
args.output.parent.mkdir(parents=True, exist_ok=True)
args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2)+"\n")
print(json.dumps(dict(tests=len(cases), failures=failures, browsers={k:v["differences"] for k,v in report["browsers"].items()})))
raise SystemExit(bool(failures or any(v["differences"] for v in report["browsers"].values())))
