#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-20
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Run the complete local Alpha dashboard on two separately built Release hosts."""
import argparse
import itertools
import json
import os
from pathlib import Path
import re
import subprocess
import sys

STACK_BYTES = 256 * 1024


def static_ram(host):
    # Include relocated read-only tables in writable mappings and one private
    # native TLS image for the single runtime thread. Charge whole mapped pages.
    if sys.platform == 'darwin':
        output = subprocess.check_output(['size', '-m', str(host)], text=True)
        segments = re.findall(r'^Segment (\S+): (\d+)', output, re.M)
        writable = sum(int(n) for name, n in segments if name.startswith(('__DATA', '__AUTH')))
        tls = sum(int(n) for n in re.findall(r'Section __thread_(?:data|bss): (\d+)', output))
    else:
        output = subprocess.check_output(['readelf', '-lW', str(host)], text=True)
        page = os.sysconf('SC_PAGE_SIZE')
        writable = tls = 0
        for line in output.splitlines():
            fields = line.split()
            if not fields or fields[0] not in ('LOAD', 'TLS'):
                continue
            start, size = int(fields[2], 16), int(fields[5], 16)
            if fields[0] == 'TLS':
                tls += size
            elif 'W' in ''.join(fields[6:-1]):
                writable += ((start + size + page - 1) // page - start // page) * page
    if not writable:
        raise ValueError('Could not identify writable image segments in ' + str(host))
    return {'writable_image': writable, 'thread_local': tls}, output


def run(network_off, network_on, destination, with_ui=False):
    destination.mkdir(parents=True, exist_ok=True)
    result = {'stack_bytes': STACK_BYTES, 'builds': {}, 'windows': []}
    for network, build in ((False, network_off.resolve()), (True, network_on.resolve())):
        label = 'net-on' if network else 'net-off'
        cache = (build / 'CMakeCache.txt').read_text().splitlines()
        wanted = ['CMAKE_BUILD_TYPE:STRING=Release', 'ASTER_SANITIZE:BOOL=OFF',
                  'NET_ENABLE:BOOL=' + ('ON' if network else 'OFF')]
        if network:
            wanted += [option + ':BOOL=ON' for option in ('HTTP_ENABLE', 'TLS_ENABLE', 'WEBSOCKET_ENABLE')]
        for entry in wanted:
            if entry not in cache:
                raise ValueError(f'{build} requires {entry}')
        host = build / 'runtime' / 'aster_view_demo'
        static, image = static_ram(host)
        reserved = sum(static.values()) + STACK_BYTES
        (destination / (label + '-image.txt')).write_text(image)
        result['builds'][label] = dict(static, reserved=reserved)
        for budget, backend, package in itertools.product((8, 16), ('cairo', 'thorvg'), (False, True)):
            name = f"{label}-{budget}-{backend}-{'package' if package else 'dir'}"
            case = destination / name
            cmd = [sys.executable, str(Path(__file__).with_name('alpha_window.py')), str(host),
                   str(build / 'runtime/alpha-fixtures/app'), str(case), '--backend', backend,
                   '--budget-mib', str(budget), '--reserved', str(reserved), '--stack-bytes', str(STACK_BYTES)]
            if with_ui:
                cmd.append('--with-ui')
            if package:
                cmd.append('--package')
            if network:
                cmd.append('--network')
            case.mkdir(parents=True, exist_ok=True)
            (case / 'result.json').unlink(missing_ok=True)
            with (case / 'runner.log').open('w') as log:
                trial = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT)
            row = {'case': name, 'exit': trial.returncode}
            if (case / 'result.json').exists():
                data = json.loads((case / 'result.json').read_text())
                row.update(memory=data.get('memory'), failures=data['failures'])
            result['windows'].append(row)
            (destination / 'matrix.json').write_text(json.dumps(result, indent=2) + '\n')
            print(json.dumps(row), flush=True)
    return int(any(row['exit'] for row in result['windows']))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('network_off', 'network_on', 'output'):
        parser.add_argument(arg, type=Path)
    parser.add_argument('--with-ui',action='store_true',help='Keep a built-in progress overlay visible during the application workload')
    args = parser.parse_args()
    sys.exit(run(args.network_off, args.network_on, args.output,args.with_ui))
