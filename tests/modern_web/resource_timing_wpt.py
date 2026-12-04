# Aster | Pinned Resource Timing buffer and clear WPT | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
from screen_markup_wpt import main

manifest = json.loads((Path(__file__).resolve().parents[1]/'resource-timing-corpus.json').read_text())
pages = {row['path']:row['expected_tests'] for row in manifest['files']}
# The upstream dynamic script helper resolves its cache-busted paths against
# location.origin. These two paths return 404 in the pinned WPT tree; the
# helper deliberately resolves on both load and error. Keep all other host
# errors (including synchronous XHR failures) as failures.
missing = ['script load /resources/empty.js: not found','script load /resources/empty_script.js: not found']
expected = {
    'resource-timing/buffer-full-'+name+'.html': missing + ([missing[0]] if count==3 else [])
    for name,count in [('decrease-buffer-during-callback',3),('increase-buffer-during-callback',2),
                       ('set-to-current-buffer',3),('store-and-clear-during-callback',2),
                       ('then-decreased',2),('when-populate-entries',3)]
}
if __name__ == '__main__':
    raise SystemExit(main(pages, 'Run every pinned buffer-full and clear-resource-timings page',
                          durations={'resource-timing/buffer-full-eventually.html':12000}, expected_errors=expected))
