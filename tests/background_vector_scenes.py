# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Ordinary browser pages for the private native SVG background branch."""
def scenes(element):
    result={}
    box='position:absolute;left:20px;top:20px;width:100px;height:80px'
    def background(file='background-natural',**overrides):
        return dict({'background-image':f'url({file}.svg)','background-repeat':'no-repeat','background-position':'center'},**overrides)
    for name,file,size in [('natural','background-natural','auto'),('contain','background-natural','contain'),('cover','background-natural','cover'),
                           ('ratio','background-ratio','auto'),('fluid','background-fluid','auto'),('width','background-width','auto')]:
        result['svg-'+name]=element('target',box,background(file,**{'background-size':size}))
    result['svg-explicit']=element('target',box,background(**{'background-size':'40px 20px','background-position':'right bottom'}))
    result['svg-overflow']=element('target',box,background('background-overflow'))
    result['svg-fractional']=element('target',box,background('background-overflow',**{'background-size':'33.5px 19.25px','background-position':'10.25px 11.5px'}))
    result['svg-rotated']=element('target',box+';transform:translate(140px,0) rotate(90deg);transform-origin:0 0',background())
    scrollbox='position:absolute;left:20px;top:20px;width:100px;height:100px;box-sizing:border-box;overflow:hidden;border:1px solid black;padding:20px'
    result['svg-local']=element('target',scrollbox,background('background-fluid',**{'background-attachment':'local'}),'<div style="width:400px;height:400px"></div>',(130,130))
    result['svg-fixed']=element('target',box,background(**{'background-attachment':'fixed','background-size':'80px 40px','background-position':'30px 40px'}))
    result['svg-inline']='<div style="position:absolute;left:20px;top:20px;width:90px;line-height:30px">'+element('ink','',background(**{'background-size':'80px 20px','background-position':'left top'}),'<i></i>'*4,tag='span')+'</div>'
    result['svg-shared']=element('target',box,background('background-fluid'))+element('second','position:absolute;left:140px;top:20px;width:80px;height:40px',background('background-fluid'))
    result['svg-current-color']=element('target',box+';color:red',background('background-current'))
    result['svg-alpha']=element('target',box,background('background-alpha',**{'background-color':'blue'}))
    return result

def repeated_scenes(element):
    result={};box='position:absolute;left:20px;top:20px;width:100px;height:80px'
    def bg(**overrides):return dict({'background-image':'url(background-natural.svg)'},**overrides)
    for name,repeat,size in [('natural','repeat','auto'),('x','repeat-x','auto'),('y','repeat-y','auto'),
                            ('space','space no-repeat','30px 20px'),('round','round','25px 20px'),('round-fractional','round','30px 23px')]:
        result['repeat-'+name]=element('target',box,bg(**{'background-repeat':repeat,'background-size':size}))
    result['repeat-offset']=element('target',box,bg(**{'background-position':'13px 7px','background-size':'40px 20px'}))
    result['repeat-fractional']=element('target',box,bg(**{'background-position':'13.25px 7.5px','background-size':'40px 20px'}))
    result['repeat-rotated']=element('target',box+';transform:translate(140px,0) rotate(90deg);transform-origin:0 0',bg())
    result['repeat-scaled']=element('target',box+';transform:scale(2);transform-origin:0 0',bg())
    scrollbox='position:absolute;left:20px;top:20px;width:100px;height:100px;box-sizing:border-box;overflow:hidden;border:1px solid black;padding:20px'
    result['repeat-local']=element('target',scrollbox,bg(**{'background-attachment':'local','background-size':'40px 40px'}),'<div style="width:400px;height:400px"></div>',(43,37))
    result['repeat-fixed']=element('target',box,bg(**{'background-attachment':'fixed','background-position':'30px 40px'}))
    result['repeat-inline']='<div style="position:absolute;left:20px;top:20px;width:90px;line-height:30px">'+element('ink','',bg(**{'background-size':'40px 20px'}),'<i></i>'*4,tag='span')+'</div>'
    result['repeat-alpha']=element('target',box,{'background-image':'url(background-alpha.svg)','background-color':'blue','background-size':'20px 20px'})
    result['repeat-tiny']=element('target',box,{'background-image':'url(background-overflow.svg)','background-size':'.001px .001px'})
    result['repeat-large']=element('target',box,{'background-image':'url(background-fluid.svg)','background-size':'10000px 8000px'})
    return result
