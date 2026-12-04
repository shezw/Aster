/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "background.h"
#include "serialize.h"
#include "../dom/dom_internal.h"
static uint64_t bytes(uint64_t h,const void *data,size_t n)
{const unsigned char *p=data;while(n--){h^=*p++;h*=UINT64_C(1099511628211);}return h;}
static uint64_t number(uint64_t h,double value)
{double n=value==0?0:value;return bytes(h,&n,sizeof(n));}
static uint64_t length_hash(uint64_t h,const CssLengthValue *v)
{uint64_t n=css_length_hash(v);return bytes(h,&n,sizeof(n));}
static bool length_equal(const CssLengthValue *a,const CssLengthValue *b)
{return a->kind==b->kind&&css_length_equal(a,b);}
uint64_t css_gradient_hash(const CssGradient *g)
{
    uint64_t h=UINT64_C(14695981039346656037);h=bytes(h,&g->count,sizeof(g->count));
    const unsigned flags[]={g->radial,g->conic,g->repeating,g->circle,g->extent};h=bytes(h,flags,sizeof(flags));
    h=bytes(h,g->direction,sizeof(g->direction));h=number(h,g->angle);h=css_position_hash(h,&g->center);
    for(unsigned i=0;i<2;++i)h=length_hash(h,g->radius+i);
    for(size_t i=0;i<g->count;++i){const CssGradientStop *s=g->stops+i;unsigned f[]={s->specified,s->hint,s->current_color,s->is_angle,s->color_space,s->missing};
        h=bytes(h,f,sizeof(f));h=bytes(h,s->color,sizeof(s->color));h=length_hash(h,&s->position);}
    return h;
}
bool css_gradient_equal(const CssGradient *a,const CssGradient *b)
{
    if(a==b)return true;if(!a||!b||a->count!=b->count||a->radial!=b->radial||a->conic!=b->conic||a->repeating!=b->repeating||a->circle!=b->circle||a->extent!=b->extent||
       a->angle!=b->angle||memcmp(a->direction,b->direction,sizeof(a->direction))||!css_position_equal(&a->center,&b->center))return false;
    for(unsigned i=0;i<2;++i)if(!length_equal(a->radius+i,b->radius+i))return false;
    for(size_t i=0;i<a->count;++i){const CssGradientStop *x=a->stops+i,*y=b->stops+i;
        if(x->specified!=y->specified||x->hint!=y->hint||x->current_color!=y->current_color||x->is_angle!=y->is_angle||x->color_space!=y->color_space||x->missing!=y->missing||memcmp(x->color,y->color,sizeof(x->color))||!length_equal(&x->position,&y->position))return false;}
    return true;
}
static bool buffer_equal(const HtmlBuffer *a,const HtmlBuffer *b)
{return a->length==b->length&&(!a->length||!memcmp(a->data,b->data,a->length));}
static AsterStatus item(Aster *a,CssProperty property,bool is_mask,const CssSyntax *s,CssRange r,const CssNumericContext *context,CssBackgroundItem *out)
{
    if(r.begin==r.end){
        if(property==CSS_BACKGROUND_POSITION)out->position.offset[0].kind=out->position.offset[1].kind=CSS_LENGTH_PERCENT;
        else if(property==CSS_BACKGROUND_SIZE)out->size.automatic[0]=out->size.automatic[1]=true;
        else if(property==CSS_BACKGROUND_ORIGIN && !is_mask)out->keyword=CSS_BACKGROUND_PADDING_BOX;
        return ASTER_OK;
    }
    if(property==CSS_BACKGROUND_POSITION)return css_position_parse(a,s,r,context,&out->position);
    if(property==CSS_BACKGROUND_SIZE)return css_background_size_parse(a,s,r,context,&out->size);
    if(property==CSS_BACKGROUND_REPEAT)return css_background_repeat_parse(s,r,out->repeat)?ASTER_OK:ASTER_INVALID;
    const char *const attachment[]={"scroll","fixed","local"},*const box[]={"border-box","padding-box","content-box"};
    const char *const *names=property==CSS_BACKGROUND_ATTACHMENT?attachment:box;
    for(unsigned i=0;i<3;++i)if(r.end==r.begin+1&&s->tokens[r.begin].kind==CSS_IDENT&&css_equal(s,s->tokens[r.begin].text,names[i],true)){out->keyword=(uint8_t)i;return ASTER_OK;}
    return ASTER_INVALID;
}
static uint64_t hash(const CssBackgroundList *list)
{
    uint64_t h=UINT64_C(14695981039346656037);h=bytes(h,&list->property,sizeof(list->property));h=bytes(h,&list->count,sizeof(list->count));
    if(list->images){h=bytes(h,&list->images->mask_source,sizeof(bool));h=bytes(h,html_string(&list->images->base),list->images->base.length);
        for(size_t i=0;i<list->count;++i){const CssBackgroundImage *v=list->images->items+i;
            h=bytes(h,&v->has_url,sizeof(v->has_url));h=bytes(h,html_string(&v->url),v->url.length);h=bytes(h,html_string(&v->resolved),v->resolved.length);
            h=bytes(h,&v->resolution,sizeof(v->resolution));uint64_t g=v->gradient?css_gradient_hash(v->gradient):0;h=bytes(h,&g,sizeof(g));}
    }else for(size_t i=0;i<list->count;++i){const CssBackgroundItem *v=list->items+i;
        if(list->property==CSS_BACKGROUND_POSITION)h=css_position_hash(h,&v->position);
        else if(list->property==CSS_BACKGROUND_SIZE){h=bytes(h,&v->size.mode,sizeof(v->size.mode));h=bytes(h,v->size.automatic,sizeof(v->size.automatic));
            for(unsigned k=0;k<2;++k)h=length_hash(h,v->size.axis+k);}
        else if(list->property==CSS_BACKGROUND_REPEAT)h=bytes(h,v->repeat,sizeof(v->repeat));
        else h=bytes(h,&v->keyword,sizeof(v->keyword));}
    return h;
}
AsterStatus css_background_compute(Aster *a,CssProperty p,bool shorthand,const CssSyntax *s,CssRange r,const CssNumericContext *context,const AsterNode *element,CssBackgroundList **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;if(!css_background_property(p))return ASTER_INVALID;
    bool is_mask=p>=CSS_MASK_IMAGE && p<=CSS_MASK_CLIP;
    if(shorthand?(is_mask?!css_mask_shorthand(s,r):!css_background_shorthand(s,r,NULL)):!css_background_valid(p,s,r))return ASTER_INVALID;
    CssRange remaining=r,part;bool last;size_t count=0;while(css_background_next(s,&remaining,&part,&last)==ASTER_OK)++count;
    bool mask=p==CSS_MASK_IMAGE;
    CssProperty orig_p=p;
    p=css_layer_grammar(p);
    size_t size=sizeof(CssBackgroundList)+(p==CSS_BACKGROUND_IMAGE?0:count*sizeof(CssBackgroundItem));
    CssBackgroundList *list=aster_allocate(a,size);if(!list)return ASTER_NOMEM;memset(list,0,size);
    list->owner=a;list->references=1;list->count=count;list->property=p;AsterStatus status=ASTER_OK;
    if(p==CSS_BACKGROUND_IMAGE){size_t n=sizeof(CssBackgroundImages)+count*sizeof(CssBackgroundImage);list->images=aster_allocate(a,n);
        if(!list->images)status=ASTER_NOMEM;else{memset(list->images,0,n);list->images->owner=a;list->images->references=1;list->images->count=count;list->images->mask_source=mask;}}
    remaining=r;
    for(size_t i=0;i<count&&status==ASTER_OK;++i){status=css_background_next(s,&remaining,&part,&last);if(status!=ASTER_OK)break;
        if(shorthand){
            if(is_mask){CssRange slots[6];if(!css_mask_layer(s,part,slots)){status=ASTER_INVALID;break;}part=slots[orig_p-CSS_MASK_IMAGE];}
            else{CssRange slots[8];if(!css_background_layer(s,part,last,slots)){status=ASTER_INVALID;break;}part=slots[p-CSS_BACKGROUND_IMAGE];}
        }
        status=p==CSS_BACKGROUND_IMAGE?css_background_image_item(a,s,part,context,list->images->items+i):item(a,p,is_mask,s,part,context,list->items+i);
    }
    if(status==ASTER_OK&&list->images){bool urls=false;for(size_t i=0;i<count;++i)urls|=list->images->items[i].has_url;
        if(urls){const HtmlBuffer *base=s->base&&s->base->length?s->base:element?&element->document->source_path:NULL;
            const char *text=base&&base->length?html_string(base):"index.html";
            if(!html_buffer_append(a,&list->images->base,text,strlen(text)))status=ASTER_NOMEM;
            if(status==ASTER_OK)status=css_background_image_resolve(list->images);}}
    if(status!=ASTER_OK){css_background_release(list);return status;}
    list->hash=hash(list);*out=list;return ASTER_OK;
}
void css_background_retain(CssBackgroundList *list){if(list)++list->references;}
void css_background_release(CssBackgroundList *list)
{
    if(!list||--list->references)return;
    if(list->property==CSS_BACKGROUND_IMAGE)css_background_image_release(list->images);
    else for(size_t i=0;i<list->count;++i){if(list->property==CSS_BACKGROUND_POSITION)css_position_clear(&list->items[i].position);
        else if(list->property==CSS_BACKGROUND_SIZE)css_background_size_clear(&list->items[i].size);}
    aster_free(list->owner,list);
}
bool css_background_equal(const CssBackgroundList *a,const CssBackgroundList *b)
{
    if(a==b)return true;if(!a||!b||a->property!=b->property||a->count!=b->count||a->hash!=b->hash)return false;
    if(a->images){if(!b->images||a->images->mask_source!=b->images->mask_source||!buffer_equal(&a->images->base,&b->images->base))return false;
        for(size_t i=0;i<a->count;++i){const CssBackgroundImage *x=a->images->items+i,*y=b->images->items+i;
            if(x->has_url!=y->has_url||x->resolution!=y->resolution||!buffer_equal(&x->url,&y->url)||!buffer_equal(&x->resolved,&y->resolved)||!css_gradient_equal(x->gradient,y->gradient))return false;}}
    else for(size_t i=0;i<a->count;++i){const CssBackgroundItem *x=a->items+i,*y=b->items+i;
        if(a->property==CSS_BACKGROUND_POSITION){if(!css_position_equal(&x->position,&y->position))return false;}
        else if(a->property==CSS_BACKGROUND_SIZE){if(x->size.mode!=y->size.mode||memcmp(x->size.automatic,y->size.automatic,sizeof(x->size.automatic))||!length_equal(x->size.axis,y->size.axis)||!length_equal(x->size.axis+1,y->size.axis+1))return false;}
        else if(a->property==CSS_BACKGROUND_REPEAT){if(memcmp(x->repeat,y->repeat,sizeof(x->repeat)))return false;}
        else if(x->keyword!=y->keyword)return false;}
    return true;
}
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *text)
{return html_buffer_append(a,out,text,strlen(text))?ASTER_OK:ASTER_NOMEM;}
AsterStatus css_background_serialize_layers(const CssBackgroundList *list,const float current[4],size_t layers,HtmlBuffer *out)
{
    if(!list||!list->count||!layers||layers>256)return ASTER_INVALID;
    Aster *a=list->owner;AsterStatus status=ASTER_OK;
    for(size_t layer=0;layer<layers&&status==ASTER_OK;++layer){size_t i=layer%list->count;if(layer)status=put(a,out,", ");if(status!=ASTER_OK)break;
        if(list->images){const CssBackgroundImage *v=list->images->items+i;
            if(v->gradient)status=css_gradient_serialize(v->gradient,current,out);
            else if(v->has_url){const HtmlBuffer *url=v->resolution==ASTER_OK?&v->resolved:&v->url;status=put(a,out,"url(");
                if(status==ASTER_OK)status=css_serialize_string(a,(AsterStringView){html_string(url),url->length},out);if(status==ASTER_OK)status=put(a,out,")");}
            else status=put(a,out,"none");
        }else{const CssBackgroundItem *v=list->items+i;
            if(list->property==CSS_BACKGROUND_POSITION)status=css_position_serialize(a,&v->position,out);
            else if(list->property==CSS_BACKGROUND_SIZE)status=css_background_size_serialize(a,&v->size,out);
            else if(list->property==CSS_BACKGROUND_REPEAT)status=css_background_repeat_serialize(a,v->repeat,out);
            else{const char *const attachment[]={"scroll","fixed","local"},*const boxes[]={"border-box","padding-box","content-box"};
                status=put(a,out,list->property==CSS_BACKGROUND_ATTACHMENT?attachment[v->keyword]:boxes[v->keyword]);}}
    }
    return status;
}
AsterStatus css_background_serialize(const CssBackgroundList *list,const float current[4],HtmlBuffer *out)
{return list?css_background_serialize_layers(list,current,list->count,out):ASTER_INVALID;}
