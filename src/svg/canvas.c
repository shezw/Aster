/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "canvas.h"
#include "image_style.h"
#include "render.h"
#include "../canvas/renderer.h"
static AsterStatus paint(void *source,AsterGraphics *graphics,AsterDrawNode *parent,double width,double height)
{
    AsterDocument *document=source;CssDocumentStyle *styles=NULL;
    AsterStatus status=svg_image_styles(document,width,height,&styles);
    return status==ASTER_OK?svg_render_image(graphics,styles,svg_document_root(document),width,height,parent):status;
}
void svg_canvas_install(AsterGraphics *graphics)
{aster_canvas_vector_provider(graphics,paint);}
