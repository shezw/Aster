/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_vector.h"
#include "../svg/image_style.h"
#include "../svg/render.h"
AsterStatus view_background_vector_texture(AsterView *v,AsterDocument *document,const CssBackgroundGeometry *geometry,AsterVectorTexture **out)
{
    *out=NULL;CssDocumentStyle *styles=NULL;
    AsterStatus status=svg_image_styles(document,geometry->size[0],geometry->size[1],&styles);
    AsterVectorTexture *texture=NULL;
    if(status==ASTER_OK)status=aster_vector_texture_create(v->graphics,geometry->size[0],geometry->size[1],&texture);
    if(status==ASTER_OK){AsterGraphics *g=aster_vector_texture_scene(texture);
        status=svg_render_image(g,styles,svg_document_root(document),geometry->size[0],geometry->size[1],aster_graphics_root(g));}
    if(status!=ASTER_OK){aster_vector_texture_destroy(texture);return status;}
    *out=texture;return ASTER_OK;
}
AsterStatus view_background_vector(AsterView *v,AsterDocument *document,AsterPath *clip,AsterDrawNode *parent,
    const CssBackgroundGeometry *geometry,CssAffine map,AsterDrawNode **out)
{
    *out=NULL;
    /* The direct path draws one image; repetition uses vector_texture. */
    if(geometry->repeat[0] || geometry->repeat[1])return ASTER_UNSUPPORTED;
    CssDocumentStyle *styles=NULL;AsterDrawNode *group=NULL,*image=NULL;AsterPath *viewport=NULL;
    AsterStatus status=svg_image_styles(document,geometry->size[0],geometry->size[1],&styles);
    if(status==ASTER_OK)status=aster_draw_group(v->graphics,&group);
    if(status==ASTER_OK)status=aster_draw_append(parent,group);
    if(status==ASTER_OK)status=aster_draw_clip(group,clip,ASTER_FILL_NONZERO);
    if(status==ASTER_OK)status=aster_draw_group(v->graphics,&image);
    if(status==ASTER_OK)status=aster_draw_append(group,image);
    if(status==ASTER_OK)status=view_background_tile_map(image,geometry,map);
    /* An image cannot paint outside its concrete object rectangle, even if
     * the standalone SVG root requests overflow:visible. Split the rectangle
     * edge to preserve subpixel clipping through both native backends. */
    float w=geometry->size[0],h=geometry->size[1];
    AsterPathCommand commands[]={{ASTER_MOVE,{0,0}},{ASTER_LINE,{w*.5f,0}},{ASTER_LINE,{w,0}},
        {ASTER_LINE,{w,h}},{ASTER_LINE,{0,h}},{ASTER_CLOSE,{0}}};
    if(status==ASTER_OK)status=aster_path_create(v->graphics,&viewport);
    if(status==ASTER_OK)status=aster_path_set(viewport,commands,6);
    if(status==ASTER_OK)status=aster_draw_clip(image,viewport,ASTER_FILL_NONZERO);
    if(status==ASTER_OK)status=svg_render_image(v->graphics,styles,svg_document_root(document),w,h,image);
    if(status==ASTER_OK)*out=image;
    return status;
}
