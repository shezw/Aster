# Aster | Original document collection WPT | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
from screen_markup_wpt import main

if __name__ == '__main__':
    manifest = Path(__file__).resolve().parents[1]/'document-collections-corpus.json'
    pages = {row['path']: row['expected_tests'] for row in json.loads(manifest.read_text())['files']}
    raise SystemExit(main(pages, 'Run all pinned Document collection pages'))
