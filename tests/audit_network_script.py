#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check JS bridge selection and the actual local-only document executable."""
import re
import subprocess
import sys
library,host,net,ws=sys.argv[1:5]
inputs=sys.argv[5:]
def symbol_rows(path):
    text=subprocess.check_output(['nm','-g',path],text=True)
    return [parts for line in text.splitlines() if len(parts:=line.split())>=2 and len(parts[-2])==1]
def symbols(path):
    return {p[-1].lstrip('_').split('@')[0] for p in symbol_rows(path)}
def forbidden(name):
    return re.match(r'^(socket|connect|recv|send|getaddrinfo|SSL_|mbedtls_|llhttp_|aster_posix_network_install)',name)
names=symbols(library)
assert 'script_fetch_access' in names and 'script_network_init' in names
assert ('script_socket_access' in names)==(net=='ON' and ws=='ON')
if net!='ON':
    # Inspect application link inputs before ASan binds socket references to
    # weak interceptors; merely ignoring final weak symbols could hide a leak.
    assert inputs, 'NET OFF audit requires application objects and archives'
    for path in [library,*inputs]:
        bad={n for n in symbols(path) if forbidden(n)}
        assert not bad,(path,bad)
    rows=symbol_rows(host);addresses={p[-1]:p[0] for p in rows if len(p)>=3}
    bad=set()
    for p in rows:
        name=p[-1].lstrip('_').split('@')[0]
        if not forbidden(name):continue
        # Clang on Linux statically links weak socket aliases at the exact
        # ASan interceptor trampoline addresses, even for local-only programs.
        if p[-2]=='W' and len(p)>=3 and addresses.get('__interceptor_trampoline_'+p[-1])==p[0]:continue
        bad.add(name)
    assert not bad,bad
print('PASS: JS WebSocket matches switches'+('; Aster link inputs have no network calls; final audit excludes verified ASan trampoline aliases' if net!='ON' else ''))
