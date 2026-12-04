# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Private bounded procedural fill hook for the pinned CPU renderer."""

def patch_raster(name, text, replace_once):
    if name == 'tvgFill.h':
        text = replace_once(text, '#include "tvgMath.h"', '#include "tvgMath.h"\n#include "raster.h"')
        text = replace_once(text, '    Point p1{}, p2{};',
            '    Point p1{}, p2{};\n    const AsterRasterSource* asterRaster = nullptr;')
        text = replace_once(text, '        LINEAR(ret)->p1 = p1;',
            '        LINEAR(ret)->asterRaster = asterRaster;\n        LINEAR(ret)->p1 = p1;')
        text = replace_once(text, '#endif  //_TVG_FILL_H_', '''inline const AsterRasterSource* asterRaster(const Fill* fill)
{
    return fill && fill->type()==Type::LinearGradient ? CONST_LINEAR(fill)->asterRaster : nullptr;
}
#endif  //_TVG_FILL_H_''')
    elif name == 'tvgFill.cpp':
        text += '''\nextern "C" void aster_tvg_gradient_raster(void* gradient,const AsterRasterSource* source)
{ LINEAR(static_cast<Fill*>(gradient))->asterRaster=source; }
'''
    elif name == 'tvgSwFill.cpp':
        text = replace_once(text, '    if (!fdata) return true;  // a normal case', '''    if (!fdata) return true;  // a normal case
    if (asterRaster(fdata)) { tvg::free(fill); fill=nullptr; return true; }''')
    elif name == 'tvgSwCommon.h':
        marker='bool rasterGradientShape(SwSurface* surface, SwShape* shape, const RenderRegion& bbox, const Fill* fdata, uint8_t opacity);'
        text = replace_once(text, marker, marker+'\nbool asterRasterShape(SwSurface*,SwShape*,const RenderRegion&,const AsterRasterSource*,const Matrix&,uint8_t);')
        text = replace_once(text, '#define _TVG_SW_COMMON_H_', '#define _TVG_SW_COMMON_H_\n#include "raster.h"')
    elif name == 'tvgSwRaster.cpp':
        marker='bool rasterGradientShape(SwSurface* surface, SwShape* shape, const RenderRegion& bbox, const Fill* fdata, uint8_t opacity)'
        text = replace_once(text, marker, '#include "thorvg_raster.hpp"\n\n'+marker)
    elif name == 'tvgSwRenderer.cpp':
        text = replace_once(text, '#include "tvgSwRenderer.h"', '#include "tvgSwRenderer.h"\n#include "tvgFill.h"')
        text = replace_once(text, '                rasterGradientShape(surface, &task->shape, bbox, fill, task->opacity);',
            '''                if(auto source=asterRaster(fill)) asterRasterShape(surface,&task->shape,bbox,source,task->transform,task->opacity);
                else rasterGradientShape(surface, &task->shape, bbox, fill, task->opacity);''')
    return text
