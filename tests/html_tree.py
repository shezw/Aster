# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run every pinned WPT .dat tree case; report exact tree and diagnostic differences."""
import json
from pathlib import Path
import re
import subprocess
import sys

executable, corpus, output = sys.argv[1:4]
def cases(path):
    # Split only at the section marker, preserving all input newlines and NULs.
    text=path.read_bytes().decode("utf-8",errors="surrogatepass")
    current=None; section=None
    for line in text.split("\n"):
        if line=="#data":
            if current is not None: yield current
            current={}; section="data"; current[section]=[]
        elif current is not None and line in ("#errors","#new-errors","#document-fragment","#document","#script-on","#script-off","#description"):
            section=line[1:]; current[section]=[]
        elif current is not None: current[section].append(line)
    if current is not None: yield current

def tree_dump(tree):
    rows=[]
    ns={0:"",1:"",2:"svg ",3:"math ",4:"xml ",5:"xmlns ",6:"xlink "}
    for node in tree:
        prefix="| "+"  "*node["depth"]; kind=node["type"]
        if kind=="content": rows.append(prefix+"content"); continue
        if kind==1:
            rows.append(prefix+"<"+ns[node["ns"]]+node["name"]+">")
            attrs=[(ns[a["ns"]]+a["name"],a["value"]) for a in node["attrs"]]
            for name,value in sorted(attrs,key=lambda item:item[0].encode("utf-16-be","surrogatepass")):
                rows.append(prefix+'  '+name+'="'+value+'"')
        elif kind==3: rows.append(prefix+'"'+node["data"]+'"')
        elif kind==8: rows.append(prefix+'<!-- '+node["data"]+' -->')
        elif kind==7: rows.append(prefix+'<?'+node["name"]+' '+node["data"]+'?>')
        elif kind==10:
            ids=(' "'+node["public"]+'" "'+node["system"]+'"') if node["public"] or node["system"] else ""
            rows.append(prefix+'<!DOCTYPE '+node["name"]+ids+'>')
        else: raise ValueError(kind)
    return "\n".join(rows)

process=subprocess.Popen([executable],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True,encoding="utf-8")
results=dict(cases=0,passed=0,tree_passed=0,diagnostic_count_passed=0,failures=[],files={})
try:
    for path in sorted(Path(corpus).glob("*.dat")):
        for index,case in enumerate(cases(path)):
            source="\n".join(case["data"])
            expected="\n".join(case["document"]).rstrip("\n")
            context="\n".join(case["document-fragment"]) if "document-fragment" in case else None
            modes=[True] if "script-on" in case else [False] if "script-off" in case else [False,True]
            error_count=sum(bool(s) for key in ("errors","new-errors") for s in case.get(key,[]))
            for scripting in modes:
                answers=[]
                for chunk in (1,7,4096):
                    request=dict(points=list(map(ord,source)),context=context,script=scripting,chunk=chunk)
                    process.stdin.write(json.dumps(request)+"\n"); process.stdin.flush()
                    reply=process.stdout.readline()
                    if not reply: raise RuntimeError("Document runner stopped at %s:%s script=%s"%(path.name,index,scripting))
                    answers.append(json.loads(reply))
                actual=answers[0]; dumped=tree_dump(actual["tree"])
                invariant=all((a["status"],a["tree"],a["errors"])==(actual["status"],actual["tree"],actual["errors"]) for a in answers)
                tree_ok=dumped==expected and actual["status"]=="ok" and invariant
                error_ok=len(actual["errors"])==error_count
                results["cases"]+=1; results["tree_passed"]+=tree_ok; results["diagnostic_count_passed"]+=error_ok
                results["passed"]+=tree_ok and error_ok
                stats=results["files"].setdefault(path.name,dict(cases=0,tree_passed=0))
                stats["cases"]+=1; stats["tree_passed"]+=tree_ok
                if not tree_ok or not error_ok:
                    results["failures"].append(dict(file=path.name,index=index,script=scripting,context=context,
                        input=source,expected=expected,actual=dumped,status=actual["status"],invariant=invariant,
                        expected_errors=error_count,errors=actual["errors"],tree_ok=tree_ok))
finally:
    process.stdin.close(); process.wait(timeout=30)
Path(output).write_text(json.dumps(results,ensure_ascii=True,indent=2)+"\n")
print(json.dumps({k:v for k,v in results.items() if k not in ("failures","files")},indent=2))
print(json.dumps({k:v for k,v in results["files"].items() if v["cases"]!=v["tree_passed"]},indent=2))
# Match the pinned browser WPT harness (test.js:149): checker diagnostics are
# reported separately; browser-observable construction gates on the exact tree.
sys.exit(results["tree_passed"]!=results["cases"] or process.returncode!=0)
