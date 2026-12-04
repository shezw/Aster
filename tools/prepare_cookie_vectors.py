# Aster | Compile byte-exact cookie parser cases for the native test | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import json
from pathlib import Path
import sys

def literal(text,encoding='utf-8'):
    return '"'+''.join('\\%03o'%n for n in text.encode(encoding))+'"'

data=json.loads(Path(sys.argv[1]).read_text())
lines=[]
for case in data['cases']:
    dom=case['kind']=='dom'
    args=','.join('{'+literal(s,'utf-8' if dom else 'latin-1')+',sizeof('+literal(s,'utf-8' if dom else 'latin-1')+')-1}' for s in case['inputs'])
    lines.append('    {'+','.join((literal(case['name']),literal(case['reader']),literal(case['expected']),
                              'true' if dom else 'false',str(len(case['inputs'])),'(const VectorInput[]){'+args+'}'))+'},')
Path(sys.argv[2]).write_text('static const CookieVector upstream[]={\n'+'\n'.join(lines)+'\n};\n')
