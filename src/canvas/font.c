/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "font.h"
#include "internal.h"
AsterStatus canvas_font_create(Aster *a,const char *name,size_t length,void *value,void (*destroy)(void *),CanvasFont **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;
    if(!a || !name || !value || !destroy)return ASTER_INVALID;
    if(a->closed)return ASTER_CLOSED;if(length>SIZE_MAX-sizeof(CanvasFont)-1)return ASTER_LIMIT;
    CanvasFont *f=aster_allocate(a,sizeof(*f)+length+1);if(!f)return ASTER_NOMEM;
    *f=(CanvasFont){a,1,length,value,destroy};memcpy(f->name,name,length);f->name[length]=0;*out=f;return ASTER_OK;
}
void canvas_font_retain(CanvasFont *f){if(f)++f->references;}
void canvas_font_release(CanvasFont *f){if(f && !--f->references){f->destroy(f->value);aster_free(f->owner,f);}}
