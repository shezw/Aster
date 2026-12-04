#!/usr/bin/env python3
# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Optional fixture authoring tool; Pillow11.3.0, not a build/runtime dependency."""
import hashlib
import json
from pathlib import Path
import PIL
from PIL import Image, features
assert PIL.__version__=='11.3.0', 'Regeneration requires the recorded encoder version'
root=Path(__file__).resolve().parents[1]/'tests/assets/jpeg'
image=Image.new('RGB',(32,24))
colors=[(224,32,16),(32,192,64),(16,48,224),(224,192,48)]
for y in range(24):
    for x in range(32):image.putpixel((x,y),colors[(x>=16)+2*(y>=12)])
for name,source,options in (
    ('baseline',image,{'subsampling':0}),('progressive',image,{'subsampling':0,'progressive':True}),
    ('subsample422',image,{'subsampling':1}),('subsample420',image,{'subsampling':2}),
    ('gray',image.convert('L'),{}),('cmyk',image.convert('CMYK'),{})):
    path=root/(name+'.jpg');source.save(path,format='JPEG',quality=92,**options)
    (root/(name+'.rgba')).write_bytes(Image.open(path).convert('RGBA').tobytes())
for width,height in ((256,256),(800,480)):
    raster=Image.new('RGB',(width,height))
    raster.putdata([((x*3+y)%256,(y*2+x//3)%256,(x^y)%256) for y in range(height) for x in range(width)])
    for progressive in (False,True):
        raster.save(root/f"raster-{width}-{'progressive' if progressive else 'baseline'}.jpg",format='JPEG',quality=85,subsampling=2,progressive=progressive)
manifest={'generator':'tools/make_jpeg_test_assets.py','Pillow':PIL.__version__,
          'jpeg_library':features.version_codec('jpg'),
          'oracle_dimensions':[32,24],'resource_dimensions':[[256,256],[800,480]],'provenance':'Generated geometric pixels, no external image assets',
          'sha256':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(root.iterdir()) if p.suffix in ('.jpg','.rgba')}}
(root/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
