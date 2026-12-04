# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Audit the resource-stage core's platform and NET_ENABLE=OFF boundary."""
import re
import subprocess
import sys


def symbols(path):
    output = subprocess.check_output(["nm", "-u", path], text=True)
    return {line.split()[-1].split("@")[0].lstrip("_")
            for line in output.splitlines() if line.strip() and not line.endswith(":")}


for archive in sys.argv[1:3]:
    forbidden = symbols(archive) & {
        "malloc", "calloc", "realloc", "free", "fopen", "open", "read",
        "pread", "close", "clock_gettime", "pthread_create", "socket", "connect"
    }
    if forbidden:
        raise SystemExit(f"core bypasses platform/budget: {archive}: {sorted(forbidden)}")

for name in symbols(sys.argv[3]):
    if re.match(r"(socket$|connect$|getaddrinfo$|SSL_|mbedtls_|llhttp_|SDL_)", name):
        raise SystemExit(f"unexpected resource-host dependency: {name}")
print("PASS: core/miniz use budget+platform hooks; resource host has no network/SDL symbols")
