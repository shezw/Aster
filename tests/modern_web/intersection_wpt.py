# Aster | Intersection Observer API, ownership and event WPT | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the pinned Intersection Observer documents, including partially supported pages."""
import json
from pathlib import Path
from screen_markup_wpt import main, ScreenMarkupHandler

manifest = Path(__file__).resolve().parents[1] / 'intersection-corpus.json'
pages = {row['path']: row['expected_tests'] for row in json.loads(manifest.read_text())['files']}

if __name__ == '__main__':
    raise SystemExit(main(pages, __doc__, ScreenMarkupHandler))
