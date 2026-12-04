# Aster | CSS image mask longhands | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the pinned image, position, repeat and size CSS mask parsing pages."""
import json
from pathlib import Path
from screen_markup_wpt import main, ScreenMarkupHandler

manifest = Path(__file__).resolve().parents[1] / 'css-mask-corpus.json'
pages = {row['path']: row['expected_tests'] for row in json.loads(manifest.read_text())['files']}

if __name__ == '__main__':
    raise SystemExit(main(pages, __doc__, ScreenMarkupHandler))
