# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Deterministic PNG inputs, also usable without the graphics/font build."""
from pathlib import Path
import struct,sys,zlib,zipfile,shutil,hashlib,json
root=Path(sys.argv[1]);app=root/'app';app.mkdir(parents=True,exist_ok=True)
def png(width,height,pixels):
    def chunk(name,data):return struct.pack('>I',len(data))+name+data+struct.pack('>I',zlib.crc32(name+data))
    raw=b''.join(b'\0'+pixels[y*width*4:(y+1)*width*4] for y in range(height))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',width,height,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(raw))+chunk(b'IEND',b'')
(app/'index.html').write_text('<!doctype html><title>Image fixtures</title>')
data=png(2,2,bytes([255,0,0,255,0,255,0,128,0,0,255,0,255,255,255,255]))
(app/'pixels.png').write_bytes(data);(app/'truncated.png').write_bytes(data[:25]);(app/'invalid.png').write_bytes(b'not PNG')
# Independent Adam7 indexed/tRNS input. Each pass has its own packed scanlines.
def png_chunk(name,payload):
    return struct.pack('>I',len(payload))+name+payload+struct.pack('>I',zlib.crc32(name+payload))
def png_file(w,h,depth,color,interlace,raw,extras=b''):
    ihdr=struct.pack('>IIBBBBB',w,h,depth,color,0,0,interlace)
    return b'\x89PNG\r\n\x1a\n'+png_chunk(b'IHDR',ihdr)+extras+png_chunk(b'IDAT',zlib.compress(raw))+png_chunk(b'IEND',b'')
raw=bytearray()
for x0,y0,dx,dy in ((0,0,8,8),(4,0,8,8),(0,4,4,8),(2,0,4,4),(0,2,2,4),(1,0,2,2),(0,1,1,2)):
    for y in range(y0,7,dy):
        raw.append(0)
        raw.extend((x+2*y)%3 for x in range(x0,9,dx))
palette=png_chunk(b'PLTE',bytes.fromhex('443322 01a0df ffeebb'))+png_chunk(b'tRNS',bytes([0,128,255]))
(app/'palette-adam7.png').write_bytes(png_file(9,7,8,3,1,raw,palette))
(app/'gray16.png').write_bytes(png_file(3,1,16,0,0,bytes.fromhex('00 0000 80ff ffff')))
(app/'gray1.png').write_bytes(png_file(4,1,1,0,0,bytes.fromhex('00 50')))
(app/'wide.png').write_bytes(png(80,40,bytes([32,96,192,255])*80*40))
for i in range(4):
    pixels=bytearray()
    for y in range(256):
        for x in range(256):pixels.extend(((x+i*47)%256,(y+i*67)%256,((x^y)+i*31)%256,255 if i!=3 else (x+y)%256))
    (app/f'image-{i}.png').write_bytes(png(256,256,pixels))
# Fixed independently encoded JPEGs; standard builds do not need Pillow.
assets=Path(__file__).parent/'assets/jpeg'
manifest=json.loads((assets/'manifest.json').read_text())
for name,digest in manifest['sha256'].items():
    source=assets/name;assert hashlib.sha256(source.read_bytes()).hexdigest()==digest
    shutil.copyfile(source,app/name)
for source in (Path(__file__).parent/'assets/webp').iterdir():
    shutil.copyfile(source,app/source.name)
base=(app/'baseline.jpg').read_bytes()
future_jfif=bytearray(base)
future_jfif[base.index(b'JFIF\0')+5]=2
(app/'future-jfif.jpg').write_bytes(future_jfif)
def exif(orientation,endian='<',offset=8):
    tiff=(b'II' if endian=='<' else b'MM')+struct.pack(endian+'HI',42,offset)
    tiff+=b'\0'*(offset-8)+struct.pack(endian+'H',1)+struct.pack(endian+'HHIHHI',0x112,3,1,orientation,0,0)
    data=b'Exif\0\0'+tiff
    return base[:2]+b'\xff\xe1'+struct.pack('>H',len(data)+2)+data+base[2:]
for orientation in range(1,9):
    for endian,tag in (('<','le'),('>','be')):(app/f'orient-{orientation}-{tag}.jpg').write_bytes(exif(orientation,endian))
(app/'exif-far.jpg').write_bytes(exif(6,offset=60000))
(app/'exif-invalid.jpg').write_bytes(exif(9))
malformed=bytearray(exif(6));malformed[16:20]=b'\xff'*4
(app/'exif-bad-offset.jpg').write_bytes(malformed)
(app/'no-eoi.jpg').write_bytes(base[:-2]);(app/'empty-scan.jpg').write_bytes(b'\xff\xd8\xff\xd9')
(app/'truncated-app.jpg').write_bytes(base[:2]+b'\xff\xe1\xff\xff'+base[2:])
(app/'image.gif').write_bytes(b'GIF89a\x01\x00\x01\x00\x80\x00\x00'+b'\0'*6+b';')
(app/'misnamed.png').write_bytes(base)
(app/'trailing.jpg').write_bytes(base+b'trailing data'*100)
(app/'trailing.png').write_bytes(data+b'trailing data'*100)
(app/'large-metadata.jpg').write_bytes(base[:2]+(b'\xff\xe2\xff\xff'+b'\0'*65533)*16+base[2:])
# A huge legal SOF dimension must fail under the normal8MiB allocator.
huge=bytearray(base);sof=huge.index(b'\xff\xc0');huge[sof+5:sof+9]=b'\xff'*4
(app/'huge.jpg').write_bytes(huge)
huge[sof+5:sof+9]=struct.pack('>HH',8192,8192)
(app/'over-budget.jpg').write_bytes(huge)
for method,name in ((zipfile.ZIP_STORED,'store.astp'),(zipfile.ZIP_DEFLATED,'deflate.astp')):
    with zipfile.ZipFile(root/name,'w',compression=method) as z:
        for p in sorted(app.iterdir()):z.write(p,p.name)
with zipfile.ZipFile(root/'bad-crc.astp','w',compression=zipfile.ZIP_DEFLATED) as z:
    z.write(app/'index.html','index.html');z.write(app/'baseline.jpg','baseline.jpg')
corrupt=bytearray((root/'bad-crc.astp').read_bytes());central=corrupt.index(b'PK\x01\x02',corrupt.index(b'PK\x01\x02')+4)
corrupt[central+16:central+20]=struct.pack('<I',zlib.crc32(base)^1)
(root/'bad-crc.astp').write_bytes(corrupt)
with zipfile.ZipFile(root/'bad-webp-crc.astp','w',compression=zipfile.ZIP_DEFLATED) as z:
    z.write(app/'index.html','index.html')
    z.write(app/'opaque.webp','opaque.webp')
with zipfile.ZipFile(root/'bad-webp-crc.astp') as z:
    directory=z.start_dir
    info=z.getinfo('opaque.webp')
broken=bytearray((root/'bad-webp-crc.astp').read_bytes())
entry=broken.index(b'PK\x01\x02',directory+4)
struct.pack_into('<I',broken,entry+16,info.CRC^1)
(root/'bad-webp-crc.astp').write_bytes(broken)
(root/'ready').write_text('ready\n')
