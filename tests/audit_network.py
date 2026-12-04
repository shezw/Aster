# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Separate budgeted protocol code from the explicitly selected POSIX transport."""
import subprocess
import sys

def undefined(path):
    data = subprocess.check_output(['nm','-u',path],text=True)
    return {line.split()[-1].split('@')[0].lstrip('_') for line in data.splitlines() if line.strip() and not line.endswith(':')}
for path in sys.argv[1:3]:
    names = undefined(path)
    forbidden = names & {'malloc','calloc','realloc','free','socket','connect','recv','send','poll',
                         'getaddrinfo','gethostbyname','DNSServiceGetAddrInfo','DNSServiceProcessResult',
                         'DNSServiceRefSockFD','DNSServiceRefDeallocate','pthread_create','fopen','open','read','close','clock_gettime'}
    assert not forbidden, (path,forbidden)
transport = undefined(sys.argv[3])
assert not transport & {'malloc','calloc','realloc','free','fopen','getaddrinfo','gethostbyname','pthread_create'}, transport
assert {'socket','connect','recv','send','poll'} <= transport, transport
print('PASS: protocol/llhttp have no OS or allocator bypass; POSIX adapter has no blocking resolver or worker thread')
