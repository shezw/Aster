# Aster | A S T E R | 2026-11-21
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Stable Device wire IDs, method bits, typed parameters and results.
s/v are two uint32 arguments, b is a byte slice, t is UTF-8, n is a
caller-specified result capacity. Legacy a/o obtain an argument from options.
Method bits are scoped to the device kind; the ABI v3 prefix keeps bits 0..9.
"""
from dataclasses import dataclass

KINDS = {
    'gpio': 1, 'uart': 2, 'ble': 3, 'wlan': 4, 'i2c': 5, 'spi': 6,
    'pwm': 7, 'adc': 8, 'dac': 9, 'can': 10, 'block': 11, 'kv': 12,
    'sensor': 13, 'power': 14,
}
# Existing event IDs 1..6 cannot be reassigned. 6 is the common statechange.
EVENTS = {
    'gpio': {'change': 1}, 'uart': {'data': 2, 'error': 7},
    'ble': {'advertisement': 3, 'notification': 4, 'disconnect': 5},
    'wlan': {'network': 8}, 'adc': {'sample': 9}, 'can': {'frame': 10, 'error': 11},
    'block': {'media': 12}, 'sensor': {'sample': 13, 'alarm': 14}, 'power': {'alarm': 15},
}

@dataclass(frozen=True)
class Method:
    kind: str
    bit: int
    op: int
    name: str
    args: tuple
    result: str
    legacy: bool

    @property
    def cname(self):
        return self.kind + '_' + self.name

    @property
    def symbol(self):
        return 'ASTER_' + {'ble_read_characteristic': 'BLE_GATT_READ',
                           'ble_write_characteristic': 'BLE_GATT_WRITE'}.get(self.cname, self.cname.upper())

    @property
    def field(self):
        return self.cname if self.legacy else f'extra.{self.kind}.{self.name}'

    @property
    def js(self):
        if self.name in ('start_ap', 'stop_ap'):
            return self.name.split('_')[0] + 'AP'
        first, *tail = self.name.split('_')
        return first + ''.join(s.title() for s in tail)

# bit, opcode within kind, method, result, parameters (in public API order).
# New kind-local bits start at 10. New opcodes on old kinds follow existing IDs.
SPEC = {
'gpio': '''
0 1 read number s:pin
1 2 write void s:pin v:level
10 3 configure void s:pin v:flags
''',
'uart': '''
2 1 write written b:bytes
10 2 configure void s:baudRate v:format
11 3 read bytes n:capacity
12 4 drain void
13 5 flush void s:directions
14 6 set_signals void s:mask v:levels
''',
'ble': '''
3 1 scan number
4 2 connect void b:address a:addressType
5 3 disconnect void
6 4 read_characteristic bytes s:characteristic o:capacity
7 5 write_characteristic void s:characteristic b:bytes
10 6 discover_services bytes n:capacity
11 7 discover_characteristics bytes s:service n:capacity
12 8 set_notify void s:characteristic v:enabled
13 9 pair void
''',
'wlan': '''
8 1 connect void t:ssid
9 2 disconnect void
10 3 scan number
11 4 set_credentials void t:credential
12 5 start_ap void t:ssid s:channel
13 6 stop_ap void
''',
'i2c': '''
10 1 configure void s:frequency
11 2 scan bytes n:capacity
12 3 read exact s:address n:capacity
13 4 write written s:address b:bytes
14 5 transfer exact s:address b:bytes n:capacity
15 6 recover void
''',
'spi': '''
10 1 configure void s:frequency v:mode
11 2 read exact s:chipSelect n:capacity
12 3 write written s:chipSelect b:bytes
13 4 transfer duplex s:chipSelect b:bytes
''',
'pwm': '''
10 1 configure void s:channel v:frequency
11 2 set_duty void s:channel v:permille
12 3 set_frequency void s:channel v:frequency
13 4 start void s:channel
14 5 stop void s:channel
''',
'adc': '''
10 1 configure void s:channel v:bits
11 2 read number s:channel
12 3 start_sampling void s:channel v:rate
13 4 stop_sampling void s:channel
''',
'dac': '''
10 1 configure void s:channel v:bits
11 2 write void s:channel v:code
''',
'can': '''
10 1 configure void s:nominalRate v:dataRate
11 2 write void s:identifier v:flags b:bytes
12 3 read bytes n:capacity
13 4 start void
14 5 stop void
15 6 recover void
''',
'block': '''
10 1 read_blocks exact s:firstBlock n:capacity
11 2 write_blocks written s:firstBlock b:bytes
12 3 erase void s:firstBlock v:blockCount
13 4 sync void
''',
'kv': '''
10 1 get bytes t:key n:capacity
11 2 set void s:keyLength b:entry
12 3 remove void t:key
13 4 commit void
''',
'sensor': '''
10 1 configure void s:channel v:rate
11 2 read bytes s:channel n:capacity
12 3 start_sampling void s:channel v:rate
13 4 stop_sampling void s:channel
14 5 calibrate void s:channel
''',
'power': '''
10 1 read number s:channel
11 2 set_charge_mode void s:mode
12 3 set_output void s:channel v:enabled
13 4 sleep void s:milliseconds
''',
}
METHODS = []
for kind, spec in SPEC.items():
    for line in spec.strip().splitlines():
        bit, local, name, result, *params = line.split()
        METHODS.append(Method(kind, int(bit), ((KINDS[kind]-1) << 8) + int(local),
                              name, tuple(p.split(':') for p in params), result, int(bit) < 10))
