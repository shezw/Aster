# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Build unmodified ICU sources for an independent host BiDi comparison."""
import os
from pathlib import Path
import shlex
import subprocess
import sys

source, output = (Path(v).resolve() for v in sys.argv[1:3])
common = source / 'source/common'
output.mkdir(parents=True, exist_ok=True)
compiler = shlex.split(os.environ.get('CXX', 'c++'))
flags = ['-std=c++17', '-Os', '-fPIC', '-ffunction-sections', '-fdata-sections',
         '-fno-exceptions', '-fno-rtti', '-DU_DISABLE_RENAMING=1',
         '-DU_STATIC_IMPLEMENTATION', '-DU_COMMON_IMPLEMENTATION', '-I' + str(common)]
for feature in ('COLLATION', 'FORMATTING', 'BREAK_ITERATION', 'REGULAR_EXPRESSIONS',
                'TRANSLITERATION', 'CONVERSION', 'NORMALIZATION'):
    flags.append('-DUCONFIG_NO_' + feature + '=1')
glue = output / 'reference_memory.cpp'
glue.write_text('''// Aster | Independent ICU probe | 2026-11-25
// @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
#include "cmemory.h"
#include <cstdlib>
U_CAPI void *U_EXPORT2 uprv_malloc(size_t n) { return malloc(n); }
U_CAPI void *U_EXPORT2 uprv_realloc(void *p,size_t n) { return realloc(p,n); }
U_CAPI void U_EXPORT2 uprv_free(void *p) { free(p); }
''')
sources = [common / (name + '.cpp') for name in
           ('ubidi', 'ubidiln', 'ubidiwrt', 'ubidi_props', 'uchar', 'ustring')]
objects = []
for path in [*sources, glue]:
    obj = output / (path.stem + '.o')
    subprocess.run([*compiler, *flags, '-c', str(path), '-o', str(obj)], check=True)
    objects.append(str(obj))
exports = ['ubidi_open', 'ubidi_close', 'ubidi_setPara', 'ubidi_getLevels',
           'ubidi_getParaLevel', 'ubidi_reorderVisual']
if sys.platform == 'darwin':
    export_file = output / 'exports.txt'
    export_file.write_text(''.join('_' + name + '\n' for name in exports))
    library = output / 'libicu-reference.dylib'
    link = ['-dynamiclib', '-Wl,-dead_strip', '-Wl,-exported_symbols_list,' + str(export_file)]
else:
    export_file = output / 'exports.map'
    export_file.write_text('{ global: ' + '; '.join(exports) + '; local: *; };\n')
    library = output / 'libicu-reference.so'
    link = ['-shared', '-Wl,--gc-sections', '-Wl,--version-script=' + str(export_file)]
subprocess.run([*compiler, *link, *objects, '-o', str(library)], check=True)
print(library)
