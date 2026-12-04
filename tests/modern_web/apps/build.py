# Aster | Build paired controlled directory and ASTP applications | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
from zipfile import ZipFile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[2] / "tools"))
from pack import pack

CASES = ("form", "react", "vue", "hydrate", "async", "live")
FONTS = (
    "NotoSans-Regular.ttf",
    "NotoSansCJKsc-Regular.otf",
    "NotoNaskhArabic-Regular.ttf",
)
VENDORS = {
    "react": (
        "react/umd/react.production.min.js",
        "react-dom/umd/react-dom.production.min.js",
    ),
    "vue": ("vue/dist/vue.runtime.global.prod.js",),
}
SSR = """const fs=require('node:fs'),vm=require('node:vm'),path=require('node:path');
const React=require(path.resolve(process.argv[1],'react')),server=require(path.resolve(process.argv[1],'react-dom/server'));
const form=vm.runInNewContext(fs.readFileSync(process.argv[2],'utf8')+';SearchForm',{React});
process.stdout.write(server.renderToString(React.createElement(form)));"""


def build(args):
    for lib, version in [
        ("vue", "3.5.22"),
        ("react", "18.3.1"),
        ("react-dom", "18.3.1"),
    ]:
        if (
            json.loads((args.modules / lib / "package.json").read_text())["version"]
            != version
        ):
            raise ValueError(f"Expected {lib} {version}")
    ssr = subprocess.check_output(
        ["node", "-e", SSR, str(args.modules), str(HERE / "hydrate.js")], text=True
    )
    manifest = {}
    for app in CASES:
        out = args.out / app
        out.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(HERE / "app.css", out / "app.css")
        for name in FONTS:
            shutil.copyfile(args.fonts / name, out / name)
        scripts = []
        shutil.copyfile(HERE / "witness.js", out / "witness.js")
        for vendor in VENDORS.get("react" if app == "hydrate" else app, ()):
            src = args.modules / vendor
            shutil.copyfile(src, out / src.name)
            scripts.append(src.name)

        def page(body, sources):
            return (
                '<!doctype html><meta charset="utf-8"><title>Controlled application</title>'
                '<link rel="stylesheet" href="app.css"><main id="mount">'
                + body
                + "</main>"
                + "".join(
                    '<script src="' + s + '"></script>'
                    for s in [*sources, "witness.js"]
                )
            )

        if app == "form":
            body = (HERE / "form.html").read_text()
            (out / "receipt.html").write_text(
                page((HERE / "receipt.html").read_text(), [])
            )
        else:
            body = ssr if app == "hydrate" else ""
            if app in ("async", "live"):
                (out / "service.js").write_text(
                    f"const service='http://127.0.0.1:{args.port}';"
                )
                scripts.append("service.js")
                body = (
                    '<h1>Weather desk</h1><p id="summary">Select a city</p><div class="actions"><button id="slow">Oslo</button><button id="fast">Bern</button></div>'
                    if app == "async"
                    else '<h1>Live readings</h1><p id="summary">Connecting</p><div class="rows" id="rows"></div>'
                )
            shutil.copyfile(HERE / (app + ".js"), out / "app.js")
            scripts.append("app.js")
        (out / "index.html").write_text(page(body, scripts))
        expected = {"index.html", "app.css", "witness.js", *FONTS, *scripts}
        if app == "form":
            expected.add("receipt.html")
        if {file.name for file in out.iterdir()} != expected:
            raise ValueError(
                f"Unexpected entries in {out}. Use a fresh output directory."
            )
        package = out.with_suffix(".astp")
        pack(out, package)
        with ZipFile(package) as z:
            for name in z.namelist():
                assert z.read(name) == (out / name).read_bytes()
        manifest[app] = hashlib.sha256(package.read_bytes()).hexdigest()
    (args.out / "packages.json").write_text(json.dumps(manifest, indent=2) + "\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    for name in ("fonts", "modules", "out"):
        p.add_argument(name, type=Path)
    p.add_argument("--port", type=int, default=18793)
    build(p.parse_args())
