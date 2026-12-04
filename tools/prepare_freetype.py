# Aster | A S T E R | 2026-11-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Preserve pinned source; adapt OOM cleanup and stream CFF in a build copy."""
import hashlib
import json
from pathlib import Path
import shutil
import sys
import freetype_cff_patch
source,output=map(lambda value:Path(value).resolve(),sys.argv[1:])
relative=Path('src/base/ftgloadr.c');original=(source/relative).read_text();text=original
# Rewind after an allocation failure may retain use_extra with NULL tables.
# FreeType already uses FT_OFFSET for its other optional outline arrays.
for name in ('extra_points','extra_points2'):
    before='loader->base.'+name+' +\n                                      base->n_points'
    after='FT_OFFSET( loader->base.'+name+', base->n_points )'
    if text.count(before)!=1:raise RuntimeError('FreeType patch precondition changed: '+name)
    text=text.replace(before,after)
originals={str(relative):original,**{path:(source/path).read_text() for path in freetype_cff_patch.PATHS}}
adapted=dict(originals);adapted[str(relative)]=text;freetype_cff_patch.adapt(adapted)
signature=hashlib.sha256(Path(__file__).read_bytes()+Path(freetype_cff_patch.__file__).read_bytes()+
    (source/'.aster-source-sha256').read_bytes()+''.join(originals.values()).encode()).hexdigest()
stamp=output/'.aster-adapted'
if not stamp.exists() or stamp.read_text()!=signature:
    if output.exists():shutil.rmtree(output)
    shutil.copytree(source,output)
    for path,value in adapted.items():(output/path).write_text(value)
    (output/'aster-patches.json').write_text(json.dumps(dict(source=str(source),files=[dict(file=path,
        original_sha256=hashlib.sha256(originals[path].encode()).hexdigest(),adapted_sha256=hashlib.sha256(value.encode()).hexdigest())
        for path,value in adapted.items()],change='OOM glyph-loader rewind; demand-loaded CFF subroutines with interpreter-frame ownership.'),indent=2)+'\n')
    stamp.write_text(signature)
