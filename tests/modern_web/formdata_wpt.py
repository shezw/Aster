# Aster | FormData entries and HTML form construction WPT | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
from xhr_wpt import XhrHandler,corpus,main

pages,scripts=corpus('formdata-corpus.json')

class FormDataHandler(XhrHandler):
    any_scripts=scripts

if __name__=='__main__':
    raise SystemExit(main(pages,'FormData WPT',FormDataHandler))
