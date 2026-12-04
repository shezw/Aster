# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Common HTML sources for native and browser raster witnesses."""
SCENES=[
 ('outer','box-shadow:12px 6px 10px rgba(40,80,160,.65)'),
 ('spread','border-radius:8px;box-shadow:4px 3px 8px 6px rgba(180,40,20,.6)'),
 ('negative','border-radius:12px;box-shadow:18px 8px 6px -7px #4080c0'),
 ('elliptical','border-radius:3px 24px 17px 9px / 19px 8px 16px 6px;box-shadow:8px 8px 4px 8px #2860a0'),
 ('inset','background-color:#80b0e0;box-shadow:10px 6px 8px rgba(160,20,10,.8) inset'),
 ('inset-border','border:5px solid #346;border-radius:20px 8px;box-shadow:4px 8px 6px 3px #a53 inset'),
 ('inset-negative','background-color:#80b0e0;border-radius:12px;box-shadow:14px 10px 6px -5px #a43 inset'),
 ('empty-hole','background-color:#80b0e0;border-radius:12px;box-shadow:0 0 8px 40px rgba(180,40,20,.5) inset'),
 ('collapsed','box-shadow:12px 6px 8px -50px black'),
 ('multiple','background-color:#8c8;box-shadow:8px 6px 3px rgba(220,0,0,.6),18px 10px 6px rgba(0,0,220,.8),4px 4px 3px #a40 inset'),
 ('fractional','left:40.25px;top:30.75px;width:60.5px;height:35.25px;border-radius:8px;box-shadow:5.5px 3.25px 5px 2.5px rgba(120,0,200,.7)'),
 ('rotated','background-color:#bcd;border-radius:12px;transform:rotate(18deg);box-shadow:8px 6px 8px 4px rgba(200,0,0,.7)'),
 ('small-blur','box-shadow:8px 4px 1px black'),
 ('sharp','border-radius:12px;box-shadow:7px 7px 0 6px #256'),
 ('current-color','color:#c38;box-shadow:10px 5px 6px'),
 ('opacity','opacity:.5;background-color:#246;box-shadow:10px 5px 8px #c38'),
]
def body():
    parts=[]
    for i,(name,style) in enumerate(SCENES):
        parts.append(f'<div data-scene="{name}" style="position:absolute;left:{i%4*200}px;top:{i//4*120}px;width:200px;height:120px"><div style="position:absolute;left:40px;top:30px;width:60px;height:35px;{style}"></div></div>')
    return ''.join(parts)
def native():return '<!doctype html><!-- Aster | A S T E R | @author shezw | https://shezw.com --><html><body style="margin:0">'+body()+'</body></html>'
