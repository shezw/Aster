# Aster | Manual slot assignment and notification WPT | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the complete pinned manual slot API, layout and notification documents."""
import json
from pathlib import Path
from screen_markup_wpt import main, ScreenMarkupHandler

manifest = Path(__file__).resolve().parents[1] / 'manual-slot-corpus.json'
pages = {row['path']: row['expected_tests'] for row in json.loads(manifest.read_text())['files']}

if __name__ == '__main__':
    raise SystemExit(main(pages, __doc__, ScreenMarkupHandler))
