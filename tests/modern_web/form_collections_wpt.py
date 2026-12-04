# Aster | WPT form collections and adjacent form getters | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the ten original form pages, including shadow-tree and form named-property gaps."""
from screen_markup_wpt import main

BASE = 'html/semantics/forms/the-form-element/'
PAGES = {
    'form-elements-filter.html': 2,
    'form-elements-form-owner.html': 1,
    'form-elements-interfaces-01.html': 3,
    'form-elements-matches.html': 2,
    'form-elements-nameditem-01.html': 3,
    'form-elements-nameditem-02.html': 1,
    'form-elements-sameobject.html': 1,
    'form-length.html': 1,
    'form-indexed-element.html': 2,
    'form-nameditem.html': 17,
}

if __name__ == '__main__':
    raise SystemExit(main({BASE + path: count for path, count in PAGES.items()}, __doc__))
