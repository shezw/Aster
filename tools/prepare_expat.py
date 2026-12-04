# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Private Expat ABI: per-parser allocator context; explicit host hash salt.

The locked source remains untouched. Generated copies and their hashes make
these portability changes reviewable. No TLS/global allocator or OS fallback.
"""
import hashlib
import json
from pathlib import Path
import re
import sys

source, output = map(Path, sys.argv[1:])
source = source / 'expat/lib'
output.mkdir(parents=True, exist_ok=True)
header = (source/'expat.h').read_text()
for before, after in [
    ('void *(*malloc_fcn)(size_t size);', 'void *context;\n  void *(*malloc_fcn)(void *context, size_t size);'),
    ('void *(*realloc_fcn)(void *ptr, size_t size);', 'void *(*realloc_fcn)(void *context, void *ptr, size_t size);'),
    ('void (*free_fcn)(void *ptr);', 'void (*free_fcn)(void *context, void *ptr);')]:
    assert header.count(before) == 1
    header = header.replace(before, after)
text = (source/'xmlparse.c').read_text()
start = text.index('#ifdef _WIN32\n#  define getpid')
end = text.index('#include "ascii.h"', start)
text = text[:start] + text[end:]
start = text.index('#if defined(HAVE_ARC4RANDOM)')
end = text.index('#endif', text.index('#  error You do not have support', start)) + len('#endif')
text = text[:start] + '/* Aster supplies a 128-bit salt before parsing. */' + text[end:]
text = text.replace('static struct sipkey generate_hash_secret_salt(void);', '')
start = text.index('#if ! defined(HAVE_ARC4RANDOM_BUF) && ! defined(HAVE_ARC4RANDOM)')
end = text.index('static void\nbeforeHandler', start)
text = text[:start] + 'static struct sipkey ENTROPY_DEBUG(const char *label, struct sipkey key) { (void)label; return key; }\n\n' + text[end:]
before = '    parser->m_hash_secret_salt_128 = generate_hash_secret_salt();\n    parser->m_hash_secret_salt_set = XML_TRUE;'
assert text.count(before) == 1
text = text.replace(before, '    return XML_FALSE; /* Missing host entropy: fail closed. */')
start = text.index('  } else {\n    XML_Memory_Handling_Suite *mtemp;', text.index('static XML_Parser\nparserCreate'))
end = text.index('  if (! parser)', start)
text = text[:start] + '  } else {\n    return NULL; /* Explicit Aster allocator required. */\n  }\n\n' + text[end:]
text = text.replace('      mtemp->malloc_fcn = memsuite->malloc_fcn;', '      mtemp->context = memsuite->context;\n      mtemp->malloc_fcn = memsuite->malloc_fcn;')
text = re.sub(r'parser->m_mem\.(malloc_fcn|realloc_fcn|free_fcn)\(', r'parser->m_mem.\1(parser->m_mem.context, ', text)
text = re.sub(r'memsuite->(malloc_fcn|realloc_fcn|free_fcn)\(', r'memsuite->\1(memsuite->context, ', text)
start = text.index('static unsigned long\ngetDebugLevel(')
text = text[:start] + '''static unsigned long
getDebugLevel(const char *variableName, unsigned long defaultDebugLevel) {
  (void)variableName; return defaultDebugLevel;
}
'''
manifest = {}
for name, data in [('expat.h', header), ('xmlparse.c', text)]:
    (output/name).write_text(data)
    manifest[name] = {'upstream': hashlib.sha256((source/name).read_bytes()).hexdigest(),
                      'adapted': hashlib.sha256(data.encode()).hexdigest()}
(output/'adaptation.json').write_text(json.dumps(manifest, indent=2)+'\n')
