# Aster | Named document properties and form ownership WPT | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Pinned WPT 049a18c650baf0c98541fa043188514f7452c08b, including iframe and Shadow DOM cases."""
from form_collections_wpt import BASE as FORM_BASE, PAGES as FORM_PAGES
from screen_markup_wpt import main

BASE = 'html/dom/documents/dom-tree-accessors/'
DOCUMENT = {
    'nameditem-01.html': 7, 'nameditem-02.html': 12, 'nameditem-03.html': 1, 'nameditem-04.html': 12,
    'nameditem-05.html': 12, 'nameditem-06.html': 9, 'nameditem-07.html': 14, 'nameditem-08.html': 2,
    'nameditem-adoption.html': 1, 'nameditem-empty-name-dynamic-crash.html': None,
    'nameditem-img-name-added-cached-list.html': 1, 'nameditem-img-name-added.html': 1,
    'nameditem-img-name-dynamic.html': 1, 'nameditem-img-name-removed.html': 1,
    'nameditem-insertion-attr-mutation.html': 1, 'nameditem-names.html': 21,
    'nameditem-no-shadowing.tentative.html': 8, 'nameditem-setattribute-attr-mutation.html': 4,
    'nameditem-supported-property-names-order.html': 1, 'nameditem-tree-order.html': 1,
    'nameditem-tree-transitions.html': 2,
}
for test in ('case.html','case-xhtml.xhtml','id.html','id-xhtml.xhtml'):
    DOCUMENT['document.getElementsByName/document.getElementsByName-'+test] = 1

if __name__ == '__main__':
    pages = {BASE + path: count for path,count in DOCUMENT.items()}
    pages.update({FORM_BASE + path: count for path,count in FORM_PAGES.items()})
    raise SystemExit(main(pages,__doc__))
