# Aster | A S T E R | 2026-11-21
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Package a trusted classic script using the matching host QuickJS compiler."""
from pathlib import Path
import subprocess
import sys

args = list(sys.argv[1:])
optimize = False
if "--optimize" in args:
    args.remove("--optimize")
    optimize = True
compiler, source, output = map(Path, args[0:3])
name, profile = args[3:5]
logical_name = args[5] if len(args) == 6 else "<aster-" + name.replace("_", "-") + ">"
if optimize:
    opt_tool = Path(__file__).resolve().parent / "js_o2_opt.mjs"
    tmp_js = output.with_suffix(".o2.js")
    tmp_js.parent.mkdir(parents=True, exist_ok=True)
    try:
        subprocess.run(["node", str(opt_tool), str(source), str(tmp_js), "--stats"], check=True)
        data = tmp_js.read_bytes()
    finally:
        if tmp_js.exists():
            tmp_js.unlink()
else:
    data = source.read_bytes()
bytecode = subprocess.run(
    [str(compiler), logical_name, str(len(data)), profile],
    input=data, stdout=subprocess.PIPE, check=True,
).stdout
# XJB stores 64-bit constants immediately after the padded instruction array.
alignment = 8 if bytecode.startswith(b"XJB") else 4
lines = ["/* Aster | generated script bytecode */",
         f"_Alignas({alignment}) static const unsigned char {name}_bytecode[] = {{"]
for start in range(0, len(bytecode), 24):
    lines.append("    " + ",".join(map(str, bytecode[start:start+24])) + ",")
lines.append("};\n")
temporary = output.with_suffix(".tmp")
temporary.write_text("\n".join(lines))
temporary.replace(output)
