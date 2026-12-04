#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Linux-only headless Chromium page pixels, independent of PDF patterns.
Development dependency: playwright==1.56.0 and its chromium-headless-shell.
This does not capture a macOS display or substitute for Aster window testing.
"""
import argparse,hashlib,json,os,sys
from pathlib import Path
from playwright.sync_api import sync_playwright
if sys.platform!='linux':raise SystemExit('This page-pixel witness runs only in the Linux test environment')
p=argparse.ArgumentParser(description=__doc__);p.add_argument('scenes',type=Path);p.add_argument('output',type=Path)
p.add_argument('--pdf',action='store_true');p.add_argument('--case',action='append');a=p.parse_args()
root=a.scenes.resolve();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
viewport=[800,480] if a.pdf else [240,180]
metadata={'playwright':'1.56.0','viewport':viewport,'capture':[240,180],'platform':sys.platform,'binaries':{}}
cache=Path(os.environ['PLAYWRIGHT_BROWSERS_PATH'])
for binary in cache.rglob('headless_shell'):
    if binary.is_file():metadata['binaries'][str(binary)]=hashlib.sha256(binary.read_bytes()).hexdigest()
with sync_playwright() as p:
    browser=p.chromium.launch(headless=True,args=['--disable-gpu','--no-sandbox','--disable-background-networking','--force-color-profile=srgb'])
    metadata['browser_version']=browser.version
    context=browser.new_context(viewport={'width':viewport[0],'height':viewport[1]},device_scale_factor=1)
    context.route('http://**/*',lambda route:route.abort());context.route('https://**/*',lambda route:route.abort())
    page=context.new_page()
    if a.pdf:page.emulate_media(media='screen')
    for source in sorted(root.glob('*/app/index.html')):
        name=source.parent.parent.name
        if a.case and name not in a.case:continue
        directory=out/name;directory.mkdir(exist_ok=True)
        page.goto(source.as_uri(),wait_until='load');page.wait_for_function('globalThis.__wptFinished===true')
        page.screenshot(path=str(directory/'chromium.png'),animations='disabled',clip={'x':0,'y':0,'width':240,'height':180})
        if a.pdf:page.pdf(path=str(directory/'chromium.pdf'),width='800px',height='480px',print_background=True,
            margin={'top':'0','right':'0','bottom':'0','left':'0'})
        data=page.evaluate('({userAgent:navigator.userAgent,results:globalThis.__wptResults})')
        (directory/'metadata.json').write_text(json.dumps(data,indent=2)+'\n');print(name,flush=True)
    context.close();browser.close()
(out/'environment.json').write_text(json.dumps(metadata,indent=2)+'\n')
