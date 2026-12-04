# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check compiled implementations, independently of the public feature flags."""
import subprocess
import sys
text = subprocess.check_output(['nm','-g',sys.argv[1]],text=True)
defined = {parts[-1].lstrip('_') for line in text.splitlines()
           if len(parts := line.split()) >= 3 and parts[-2] in ('T','D','B','S','R')}
for flag, symbols in zip(sys.argv[2:], (
        {'http_build','http_parse','http_tick','cookie_bind','cookie_response_headers','net_cookie_document_get'},
        {'ws_frames','ws_upgrade','ws_tick'},
        {'net_tls_connect','net_tls_handshake','net_tls_write'})):
    found = symbols & defined
    assert found == (symbols if flag == 'ON' else set()), (flag,symbols,found)
print('PASS: HTTP, WebSocket and TLS implementations match independent build options')
