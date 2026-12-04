# Aster | Upstream HTML disclosure and fragment navigation tests | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the pinned details documents with the upstream asynchronous harness."""
import json
from pathlib import Path
from screen_markup_wpt import main, ScreenMarkupHandler

manifest = Path(__file__).resolve().parents[1] / 'disclosure-corpus.json'
pages = {row['path']: row['expected_tests'] for row in json.loads(manifest.read_text())['files']
         if 'expected_tests' in row}

if __name__ == '__main__':
    raise SystemExit(main(pages, __doc__, ScreenMarkupHandler, durations={page: 3300 for page in pages}))
