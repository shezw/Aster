# Aster | Compile pinned public suffix rules for the HTTP runtime | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
import hashlib
from pathlib import Path
import sys
import unicodedata

data=Path(sys.argv[1]).read_bytes()
if hashlib.sha256(data).hexdigest()!='ecf3c3c35a67ac01841c951a57509ff40b12bcb18effd349df1528653356a5be':
    raise ValueError('Unexpected Public Suffix List revision')
rules=[]
for line in data.decode().splitlines():
    if not line or line.startswith('//'):continue
    prefix='!' if line.startswith('!') else ''
    labels=unicodedata.normalize('NFC',line[len(prefix):].lower()).split('.')
    rule=prefix+'.'.join(label if label.isascii() else 'xn--'+label.encode('punycode').decode('ascii') for label in labels)
    if any(c not in 'abcdefghijklmnopqrstuvwxyz0123456789._!-*' for c in rule):raise ValueError(rule)
    rules.append(rule)
rules.sort()
groups=[rules[n:n+32] for n in range(0,len(rules),32)]
text='/* Generated from the MPL-2.0 publicsuffix.org list, revision 14661f11. */\n'
text+='static const char *const suffix_blocks[]={\n'
for group in groups:text+='    "'+'\\0'.join(group)+'\\0",\n'
Path(sys.argv[2]).write_text(text+'};\n')
