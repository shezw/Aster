# Aster | Node equality and identity in HTML and XHTML | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
from screen_markup_wpt import ScreenMarkupHandler, main


class EqualityHandler(ScreenMarkupHandler):
    report_setup=ScreenMarkupHandler.report_setup+b"""
add_result_callback(t=>console.log('WPT_PARTIAL '+JSON.stringify([t.name,t.status,t.message])));
"""


manifest=Path(__file__).resolve().parents[1]/'node-equality-corpus.json'
pages={row['path']:row['expected_tests'] for row in json.loads(manifest.read_text())['files']}

if __name__=='__main__':
    raise SystemExit(main(pages,'Node equality and identity',EqualityHandler,
                          {page:2200 for page in pages}))
