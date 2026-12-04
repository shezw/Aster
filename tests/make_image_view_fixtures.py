# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""PNG view fixture keeps fonts stored for random access in the package."""
from pathlib import Path
import shutil,struct,sys,zlib,zipfile
root,images,fonts=map(Path,sys.argv[1:]);app=root/'app';app.mkdir(parents=True,exist_ok=True)
for name in ['baseline.jpg','orient-6-le.jpg','progressive.jpg','pixels.png','wide.png','invalid.png','image-0.png','image-1.png','image-2.png','image-3.png']:shutil.copyfile(images/name,app/name)
shutil.copyfile(fonts/'NotoSans-Regular.ttf',app/'NotoSans-Regular.ttf')
svg_body='<rect width="100%" height="100%" fill="#2060c0"/><rect x="25%" y="25%" width="50%" height="50%" fill="red"/>'
for name,attributes in [('background-natural','width="80" height="40"'),('background-ratio','viewBox="0 0 80 40"'),('background-fluid',''),('background-width','width="80"')]:
    (app/(name+'.svg')).write_text('<svg xmlns="http://www.w3.org/2000/svg" '+attributes+'>'+svg_body+'</svg>')
(app/'background-overflow.svg').write_text('<svg xmlns="http://www.w3.org/2000/svg" width="80" height="40" style="overflow:visible"><rect x="-100" y="-100" width="1000" height="1000" fill="red"/></svg>')
(app/'background-current.svg').write_text('<svg xmlns="http://www.w3.org/2000/svg" width="80" height="40"><rect width="80" height="40" fill="currentColor"/></svg>')
(app/'background-alpha.svg').write_text('<svg xmlns="http://www.w3.org/2000/svg" width="80" height="40"><g opacity=".5"><rect width="80" height="40" fill="red"/></g></svg>')
def chunk(name,data):return struct.pack('>I',len(data))+name+data+struct.pack('>I',zlib.crc32(name+data))
(app/'alpha.png').write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',80,40,8,6,0,0,0))+chunk(b'IDAT',zlib.compress((b'\0'+bytes([255,0,0,128])*80)*40))+chunk(b'IEND',b''))
(app/'index.html').write_text('''<!doctype html><style>body{margin:0;background:white}img{position:absolute;width:40px;height:40px}#jpeg{left:170px;top:10px;width:32px;height:24px}#a{left:10px;top:10px}#alpha{left:60px;top:10px}#round{left:110px;top:10px;border-radius:20px}#clip{position:absolute;left:10px;top:70px;width:40px;height:40px;overflow:hidden}#clip img{width:80px;left:0;top:0}#op{position:absolute;left:70px;top:70px;width:40px;height:40px;opacity:.5}#op img{left:0;top:0}#fallback{left:10px;top:130px;width:110px;height:24px;font:16px Test;color:black}#rotate{left:200px;top:70px;width:80px;height:40px;transform:rotate(90deg);transform-origin:0 0}</style><img id=jpeg src=baseline.jpg><img id=a src=wide.png><img id=alpha src=alpha.png><img id=round src=wide.png><div id=clip><img src=wide.png></div><div id=op><img src=wide.png></div><img id=rotate src=wide.png><img id=fallback src=invalid.png alt="Offline e&#x301;">''')
with zipfile.ZipFile(root/'app.astp','w') as z:
    for file in sorted(app.iterdir()):z.write(file,file.name,compress_type=zipfile.ZIP_STORED if file.suffix=='.ttf' else zipfile.ZIP_DEFLATED)
(root/'ready').write_text('ready\n')
