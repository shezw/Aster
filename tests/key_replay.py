# Aster | A S T E R | 2026-11-20
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Encode keyboard down/up pairs in the public AIN1 replay format."""
import struct


def write_keys(path, keys):
    with path.open('wb') as output:
        for key in keys:
            name = key.encode('ascii')
            if len(name) >= 32:
                raise ValueError(key)
            for kind in (5, 6):
                packet = bytearray(156)
                packet[:4] = b'AIN1'
                struct.pack_into('<II', packet, 4, len(packet), kind)
                for index in (92, 124):
                    packet[index:index+len(name)] = name
                output.write(packet)
