# Aster | CSS relational selector WPT | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the pinned WPT pages for matching, scope, specificity and computed style."""
import json
from pathlib import Path

from screen_markup_wpt import main, ScreenMarkupHandler

if __name__ == '__main__':
    manifest = Path(__file__).resolve().parents[1] / 'relational-selectors-corpus.json'
    pages = {row['path']: row['expected_tests'] for row in json.loads(manifest.read_text())['files']}
    raise SystemExit(main(pages, __doc__, ScreenMarkupHandler))
