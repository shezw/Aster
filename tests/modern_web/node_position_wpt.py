# Aster | Native document order against WPT | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
from screen_markup_wpt import main

manifest=Path(__file__).resolve().parents[1]/'node-position-corpus.json'
pages={row['path']:row['expected_tests'] for row in json.loads(manifest.read_text())['files']}

if __name__=='__main__':
    raise SystemExit(main(pages,'Node.compareDocumentPosition',durations={page:5000 for page in pages}))
