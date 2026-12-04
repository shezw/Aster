# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify XML disabled means absent APIs and no parser/serializer linkage."""
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import argparse

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('binary', type=Path)
parser.add_argument('libraries', nargs='+')
parser.add_argument('--stack-limit', type=int, default=262144)
args = parser.parse_args()
binary = args.binary.resolve()
for file in [str(binary), *args.libraries]:
    symbols = subprocess.check_output(['nm', file], text=True)
    assert not re.search(r'\b_?(?:XML_[A-Za-z0-9_]+|dom_xml_(?:parse|serialize)|script_xml_[A-Za-z0-9_]+)\b', symbols), file
with tempfile.TemporaryDirectory(prefix='aster-no-xml-') as temporary:
    app = Path(temporary)
    (app/'index.html').write_text("""<!doctype html><body><script>
    for(const name of ['DOMParser','XMLSerializer','XMLDocument','CDATASection'])
      if(name in globalThis)throw Error('XML global present: '+name);
    for(const name of ['createDocument','createDocumentType'])
      if(name in document.implementation)throw Error('XML factory present: '+name);
    for(const name of ['createCDATASection','createProcessingInstruction'])
      if(name in document)throw Error('XML method present: '+name);
    const d=document.implementation.createHTMLDocument('local HTML');
    const svg=d.createElementNS('http://www.w3.org/2000/svg','svg');
    d.body.append(svg);document.body.append(document.importNode(d.body,true));
    if(document.body.lastChild.firstChild.namespaceURI!=='http://www.w3.org/2000/svg')throw Error('HTML namespace regression');
    console.log('XML_OFF_OK');
    </script>""")
    run = subprocess.run([str(binary),'--app',str(app),'--run-ms','0','--stack-limit',str(args.stack_limit)],capture_output=True,text=True,timeout=40)
    assert run.returncode == 0, run.stdout + run.stderr
    records = [json.loads(line) for line in run.stdout.splitlines()]
    assert any(r.get('message') == 'XML_OFF_OK' for r in records), records
    assert records[-1]['status'] == 'ok' and records[-1]['exceptions'] == 0, records
print('PASS: XML APIs and Expat linkage absent; local HTML namespace/document operations remain available')
