#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Verify selected TLS archives cannot bypass platform/budget boundaries."""
import subprocess
import sys
for path in sys.argv[1:]:
    output=subprocess.check_output(['nm','-u',path],text=True)
    symbols={line.split()[-1].split('@')[0].lstrip('_') for line in output.splitlines() if line.strip() and not line.endswith(':')}
    forbidden=symbols & {'malloc','calloc','realloc','free','aligned_alloc','posix_memalign',
        'time','gettimeofday','clock_gettime','gmtime','gmtime_r','localtime','localtime_r',
        'socket','connect','send','recv','getaddrinfo','getrandom','getentropy','arc4random_buf',
        'open','fopen','fread','read','write','close','pthread_create','pthread_mutex_lock',
        'printf','fprintf','vprintf','vfprintf','puts'}
    assert not forbidden,(path,forbidden)
    all_symbols=subprocess.check_output(['nm',path],text=True)
    mutable={'global_data','psa_interruptible_max_ops','ecp_max_ops'}
    for line in all_symbols.splitlines():
        columns=line.split()
        if len(columns)>=3 and columns[-2] in ('b','B','d','D','s','S'):
            assert columns[-1].lstrip('_') not in mutable,(path,line)
print('PASS: TLS/PSA/X509 and core use budget/platform hooks; original mutable PSA state is absent')
