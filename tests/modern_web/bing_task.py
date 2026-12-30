# Aster | Public Bing result, article and return | 2026-11-27
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Capture the four frozen Bing search states from actual Meditation input."""
import argparse
from collections import Counter
import json
import math
from pathlib import Path
import re
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

from PIL import Image, ImageChops, ImageFilter
from search_history import timed

SIZE = (1366, 768)
FIELD = '#sb_form_q,input[name=q],textarea[name=q]'
RESULT = '#b_results li.b_algo h2 a'
BOXES = '#sb_form_q, #b_results h2 a, #b_results .b_caption p, h1, article p, .asset-content p'


def replay(return_mode):
    key = 'w' if return_mode == 'close' else 'BrowserBack'
    actions = [(0, ('keyup', 'Shift')), (3500, ('down', 0, 0)), (3570, ('up', 0, 0)),
               (3950, ('text', 'CSS Grid')), (5250, ('keydown', 'Enter')), (5320, ('keyup', 'Enter')),
               (15500, ('down', 0, 0)), (15570, ('up', 0, 0)), (28000, ('keydown', key)),
               (28070, ('keyup', key)), (34000, ('keydown', 'Shift')), (34070, ('keyup', 'Shift'))]
    stream = bytearray()
    for ms, action in actions:
        event = bytearray(timed([(ms, action)]))
        if key == 'w' and action[1] == key:
            struct.pack_into('<I', event, 12, 8 if sys.platform == 'darwin' else 2)
        stream.extend(event)
    return stream


def capture(args):
    out = args.output
    out.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory() as temp:
        work = Path(temp)
        record = work/'input.ainp'
        record.write_bytes(replay(args.return_mode))
        command = [args.binary, '--meditation', '--app', args.app, '--ca', args.ca, '--entry',
                   'https://www.bing.com/', '--backend', args.backend, '--budget-mib', 'unlimited',
                   '--viewport', '1366x768', '--cache-dir', work/'cache', '--deny-remote-local',
                   '--replay-click-targets', FIELD, RESULT, '--trace-boxes', BOXES,
                   '--trace-navigation', '--timed-replay', record, '--replay-checkpoints', work,
                   '--run-ms', '65000']
        try:
            proc = subprocess.run(command, capture_output=True, text=True, errors='replace', timeout=140)
            log = proc.stdout + proc.stderr
        except subprocess.TimeoutExpired as error:
            log = ((error.stdout or b'')+(error.stderr or b'')).decode(errors='replace')+'\nobserver timeout after 140 seconds\n'
        (out/'host.log').write_text(log)
        images = {}
        for n, phase in [(1,'entry'), (4,'typed'), (6,'results'), (8,'article'), (10,'returned')]:
            raw = work/f'{n}.argb'
            if raw.is_file() and raw.stat().st_size == SIZE[0]*SIZE[1]*4:
                image = Image.frombytes('RGBA', SIZE, raw.read_bytes(), 'raw', 'BGRA').convert('RGB')
                image.save(out/(phase+'.png'))
                images[phase] = image
            else:
                (out/(phase+'.png')).unlink(missing_ok=True)
        return assess(out,log,images)


def rects(block, tags):
    pattern = r'^window-box tag=(?:'+tags+r') x=([-.\d]+) y=([-.\d]+) w=([.\d]+) h=([.\d]+) .*?point=\d+,\d+ '
    for group in re.findall(pattern,block,re.M):
        x,y,w,h = map(float,group)
        left, top = max(0, math.floor(x)), max(0, math.floor(y))
        right, bottom = min(SIZE[0], math.ceil(x+w)), min(SIZE[1], math.ceil(y+h))
        if left < right and top < bottom:
            yield left, top, right, bottom


def same_title_ink(before,after):
    def mask(image):
        background=Counter(image.getdata()).most_common(1)[0][0]
        r,g,b=ImageChops.difference(image,Image.new('RGB',image.size,background)).split()
        return ImageChops.lighter(ImageChops.lighter(r,g),b).point(lambda v:255 if v>=40 else 0)
    a,b=mask(before),mask(after)
    return bool(a.getbbox() and a.getbbox()==b.getbbox() and
                not ImageChops.subtract(a,b.filter(ImageFilter.MaxFilter(3))).getbbox() and
                not ImageChops.subtract(b,a.filter(ImageFilter.MaxFilter(3))).getbbox())


def assess(out,log,images):
    blocks = dict(re.findall(r'checkpoint-begin inputs=(\d+)\n(.*?)checkpoint-end inputs=\1', log, re.S))
    def texts(step, tag):
        return re.findall(r'^window-box tag='+tag+r' .*?point=\d+,\d+ text=(.+)$', blocks.get(str(step),''), re.M)
    headings = texts(6,'a')
    query = re.search(r'window-box tag=(?:input|textarea) x=([\d.]+) y=([\d.]+) w=([\d.]+) h=([\d.]+)', blocks.get('4',''))
    query_pixels = 0
    if query and 'entry' in images and 'typed' in images:
        x,y,w,h = map(float,query.groups())
        # The beginning of the text field, away from placeholder icons and page background.
        box = tuple(map(round,(x+3,y+2,x+min(180,w-3),y+h-2)))
        changed = ImageChops.difference(images['entry'].crop(box),images['typed'].crop(box)).convert('L')
        query_pixels = sum(changed.histogram()[32:])
    result = dict(host='meditation' if 'video=meditation ' in log else 'unknown',
                  typed_region_changed_pixels=query_pixels,
                  result_titles=headings, snippets=texts(6,'p'), article_headings=texts(8,'h1'),
                  article_paragraphs=texts(8,'p'), restored_titles=texts(10,'a'),
                  returned_results_region_identical=False, images=list(images),
                  documents=re.findall(r'^document nodes=\d+.*? title=(.*)$',log,re.M),
                  navigation=re.findall(r'^navigation status=.*$',log,re.M))
    position_and_ink = False
    if 'returned' in images and 'results' in images:
        rows = blocks.get('6','')
        field_box = next(rects(rows,'input|textarea'), None)
        titles = list(rects(rows,'a'))
        snippets = list(rects(rows,'p'))
        if field_box and titles and snippets:
            list_box = (min(r[0] for r in titles+snippets), min(r[1] for r in titles+snippets),
                        max(r[2] for r in titles+snippets), max(r[3] for r in titles+snippets))
            before,after = images['results'],images['returned']
            diff = ImageChops.difference(before.crop(list_box),after.crop(list_box))
            result['returned_results_region_identical'] = diff.getbbox() is None
            first = titles[0]
            unchanged_query = ImageChops.difference(before.crop(field_box),after.crop(field_box)).getbbox() is None
            same_ink = same_title_ink(before.crop(first),after.crop(first))
            result.update(query_frame_restored=unchanged_query,selected_title_ink_restored=same_ink,
                          list_difference_bounds=diff.getbbox(),list_region=list_box)
            # Visiting the article may recolor its link. Every pixel elsewhere
            # in the list, including the excerpts and other titles, must survive.
            diff.paste((0,0,0),(first[0]-list_box[0],first[1]-list_box[1],
                               first[2]-list_box[0],first[3]-list_box[1]))
            position_and_ink=(unchanged_query and same_ink and diff.getbbox() is None and
                              rows==blocks.get('10'))
    result['results_restored']=position_and_ink
    result['article_matches_selection']=bool(headings and any(
        heading.strip() and heading.strip() in headings[0] for heading in result['article_headings']))
    result['interaction']=bool(result['host']=='meditation' and len(images)==5 and query_pixels>40 and
                               any('CSS Grid' in title for title in result['documents']) and
                               result['snippets'] and result['article_matches_selection'] and
                               any(len(p)>24 for p in result['article_paragraphs']) and
                               headings==result['restored_titles'] and position_and_ink)
    (out/'result.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
    print(json.dumps({k:result[k] for k in ('host','images','typed_region_changed_pixels',
                                            'results_restored','interaction')},ensure_ascii=False))
    # The visible query and article are also reviewed against the reference frames.
    return not result['interaction']


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('binary','app','ca','output'):
        parser.add_argument(arg,type=Path)
    parser.add_argument('--backend',choices=('roman','cairo','thorvg'),required=True)
    parser.add_argument('--return-mode',choices=('close','back'),default='close')
    raise SystemExit(capture(parser.parse_args()))
