# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run every pinned tokenizer case and initial state, retaining every failure."""
import json
from pathlib import Path
import re
import subprocess
import sys

executable, corpus, output = sys.argv[1:4]
diagnostics=json.loads(Path(__file__).with_name("html-diagnostics.json").read_text())
known={(x["file"],x["index"],x["state"]):x for x in diagnostics["known_position_differences"]}
def unescape(value):
    if isinstance(value, str):
        return re.sub(r"\\u([0-9a-fA-F]{4})", lambda m: chr(int(m[1],16)), value)
    if isinstance(value, list): return [unescape(v) for v in value]
    if isinstance(value, dict): return {unescape(k):unescape(v) for k,v in value.items()}
    return value

process = subprocess.Popen([executable], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8")
results = dict(cases=0, passed=0, tokens_passed=0, unexpected_html_failures=0, known_position_differences=0, failures=[], profiles={})
try:
    for path in sorted(Path(corpus).glob("*.test")):
        suite=json.loads(path.read_text())
        for profile, cases in suite.items():
            if profile not in ("tests", "xmlViolationTests"): continue
            for index, case in enumerate(cases):
                if case.get("doubleEscaped"): case=unescape(case)
                for state in case.get("initialStates",["Data state"]):
                    answers=[]
                    for chunk in (1,7,4096):
                        request=dict(points=list(map(ord,case["input"])),state=state,
                                     lastStartTag=case.get("lastStartTag",""),chunk=chunk)
                        process.stdin.write(json.dumps(request)+"\n"); process.stdin.flush()
                        answer=process.stdout.readline()
                        if not answer: raise RuntimeError("Tokenizer runner stopped at %s:%s %s" % (path.name,index,state))
                        answers.append(json.loads(answer))
                    actual=answers[0]; token_ok=actual["output"]==case["output"]
                    error_ok=actual["errors"]==case.get("errors",[])
                    invariant=all((a["status"],a["output"],a["errors"])==(actual["status"],actual["output"],actual["errors"]) for a in answers)
                    passed=token_ok and error_ok and invariant and actual["status"]=="ok"
                    allowed=known.get((path.name,index,state))
                    position_difference=bool(allowed and profile=="tests" and token_ok and invariant and actual["status"]=="ok"
                        and case["input"]==allowed["input"] and case.get("errors",[])==allowed["expected_errors"]
                        and actual["errors"]==allowed["actual_errors"])
                    results["known_position_differences"]+=position_difference
                    results["unexpected_html_failures"]+=profile=="tests" and not passed and not position_difference
                    results["cases"]+=1; results["passed"]+=passed; results["tokens_passed"]+=token_ok
                    stat=results["profiles"].setdefault(profile,dict(cases=0,passed=0))
                    stat["cases"]+=1; stat["passed"]+=passed
                    if not passed:
                        results["failures"].append(dict(file=path.name,index=index,state=state,profile=profile,
                            description=case["description"],input=case["input"],expected=case["output"],
                            expected_errors=case.get("errors",[]),actual=actual,invariant=invariant))
finally:
    process.stdin.close(); process.wait(timeout=30)
Path(output).write_text(json.dumps(results,ensure_ascii=True,indent=2)+"\n")
print(json.dumps({k:v for k,v in results.items() if k!="failures"},indent=2))
for failure in results["failures"][:12]:
    print(failure["file"],failure["index"],failure["state"],failure["description"])
sys.exit(bool(results["unexpected_html_failures"]) or process.returncode!=0)
