/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background_resource.h"
AsterStatus css_background_resource_load(AsterDocument *document,const CssBackgroundImages *images,size_t layer,
    DomImageLoaded callback,void *context,DomImageLoad **out)
{
    if(out)*out=NULL;
    if(!document||!images||images->owner!=document->owner||layer>=images->count||!images->items[layer].has_url)return ASTER_INVALID;
    const HtmlBuffer *url=&images->items[layer].url;
    DomImageOptions options={.base=images->base.length?html_string(&images->base):NULL,
        .url={html_string(url),url->length},.block_document_load=true,.css=true,.anonymous=images->mask_source};
    /* Resolve through the original consuming base, not only the absolute
     * computed URL: remote-to-local policy needs its initiator provenance. */
    return dom_image_load_create(document,&options,callback,context,out);
}
