/* Aster | Order the active cascade layers within one tree scope | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "document_style_internal.h"
#include "media.h"

static bool dot(const CssSyntax *s,uint32_t i)
{ return s->tokens[i].kind==CSS_DELIM && css_equal(s,s->tokens[i].text,".",false); }

bool css_layer_names(const CssSyntax *s,CssRange range,bool list,bool anonymous)
{
    uint32_t i=css_space(s,range.begin,range.end);
    if(i==range.end)return anonymous;
    for(;;){
        if(i==range.end || s->tokens[i].kind!=CSS_IDENT || css_wide(s,(CssRange){i,i+1}))return false;
        ++i;
        if(i<range.end && dot(s,i)){++i;continue;}
        i=css_space(s,i,range.end);
        if(i==range.end)return true;
        if(!list || s->tokens[i].kind!=CSS_COMMA)return false;
        i=css_space(s,i+1,range.end);
    }
}

typedef struct {
    AsterStringView name;
    uint32_t parent,first,last,next,rank;
} LayerNode;
typedef struct {
    CssDocumentStyle *styles;
    CssShadowStyles *scope;
    LayerNode *nodes;
    size_t count,capacity;
} LayerTree;

struct CssLayerBinding {
    CssLayerBinding *next,*owned_next;
    const CssSheet *sheet;
    uint32_t block,order;
};

void css_layers_clear(Aster *a,CssShadowStyles *scope)
{
    while(scope->layer_storage){
        CssLayerBinding *b=scope->layer_storage;
        scope->layer_storage=b->owned_next;
        aster_free(a,b);
    }
}

static AsterStatus child(LayerTree *t,uint32_t parent,AsterStringView name,uint32_t *out)
{
    if(t->count && name.length){
        for(uint32_t i=t->nodes[parent].first;i;i=t->nodes[i].next){
            AsterStringView n=t->nodes[i].name;
            if(n.length==name.length && !memcmp(n.data,name.data,n.length)){*out=i;return ASTER_OK;}
        }
    }
    if(t->count+1>=t->capacity){
        size_t cap=t->capacity?t->capacity*2:8;
        if(cap>UINT32_MAX/sizeof(*t->nodes))return ASTER_LIMIT;
        LayerNode *nodes=aster_reallocate(t->styles->owner,t->nodes,cap*sizeof(*nodes));
        if(!nodes)return ASTER_NOMEM;
        if(!t->count)nodes[0]=(LayerNode){0};
        t->nodes=nodes;t->capacity=cap;
    }
    uint32_t i=(uint32_t)++t->count;
    t->nodes[i]=(LayerNode){.name=name,.parent=parent};
    if(t->nodes[parent].last)t->nodes[t->nodes[parent].last].next=i;
    else t->nodes[parent].first=i;
    t->nodes[parent].last=*out=i;
    return ASTER_OK;
}

/* The parser has validated names, dots and commas for the entire prelude. */
static AsterStatus declare(LayerTree *t,uint32_t parent,const CssSyntax *s,CssRange list,uint32_t *out)
{
    uint32_t i=css_space(s,list.begin,list.end);
    if(i==list.end)return child(t,parent,(AsterStringView){0},out);
    uint32_t current=parent;
    while(i<list.end){
        AsterStatus st=child(t,current,css_text(s,s->tokens[i++].text),&current);
        if(st!=ASTER_OK)return st;
        i=css_space(s,i,list.end);
        if(i==list.end)break;
        if(s->tokens[i].kind==CSS_COMMA)current=parent;
        i=css_space(s,i+1,list.end);
    }
    *out=current;return ASTER_OK;
}

static AsterStatus bind_layer(LayerTree *t,CssSource *source,CssSheet *sheet,uint32_t block,uint32_t node)
{
    CssLayerBinding *b=aster_allocate(t->styles->owner,sizeof(*b));
    if(!b)return ASTER_NOMEM;
    *b=(CssLayerBinding){.next=source->layers,.owned_next=t->scope->layer_storage,.sheet=sheet,.block=block,.order=node};
    source->layers=t->scope->layer_storage=b;
    return ASTER_OK;
}
uint32_t css_layer_order(const CssLayerBinding *b,const CssSheet *sheet,uint32_t block)
{
    for(;b;b=b->next)if(b->sheet==sheet && b->block==block)return b->order;
    return UINT32_MAX;
}

static AsterStatus collect(LayerTree *t,CssSource *src,CssSheet *s,uint32_t outer)
{
    if(!s)return ASTER_OK;
    if(outer){
        AsterStatus st=bind_layer(t,src,s,UINT32_MAX,outer);
        if(st!=ASTER_OK)return st;
    }
    if(!s->has_layers && !s->import_count)return ASTER_OK;
    const CssComputeEnvironment *env=&t->styles->environment;
    css_sheet_evaluate_conditions(s,env);
    size_t import=0;
    for(uint32_t i=0;;++i){
        while(import<s->import_count && s->imports[import].before_rule==i){
            CssImport *imp=&s->imports[import++];
            if(!imp->enabled || !css_media_matches(&s->syntax,imp->media,env))continue;
            uint32_t parent=outer;
            AsterStatus st=imp->layered?declare(t,outer,&s->syntax,imp->layer,&parent):ASTER_OK;
            if(st==ASTER_OK)st=collect(t,src,imp->sheet,parent);
            if(st!=ASTER_OK)return st;
        }
        if(i==s->rule_count)break;
        CssRule *r=&s->rules[i];
        if(r->kind!=CSS_LAYER_BLOCK && r->kind!=CSS_LAYER_STATEMENT)continue;
        if(r->excluded_by_group)continue;
        uint32_t parent=outer,group=css_rule_enclosing_layer(s,r);
        if(group!=UINT32_MAX)parent=css_layer_order(src->layers,s,group);
        uint32_t node;
        AsterStatus st=declare(t,parent,&s->syntax,r->prelude,&node);
        if(st==ASTER_OK && r->kind==CSS_LAYER_BLOCK)st=bind_layer(t,src,s,i,node);
        if(st!=ASTER_OK)return st;
    }
    return ASTER_OK;
}

AsterStatus css_layers_build(CssDocumentStyle *d,CssShadowStyles *scope)
{
    css_layers_clear(d->owner,scope);
    LayerTree t={.styles=d,.scope=scope};
    AsterStatus st=ASTER_OK;
    for(CssSource *s=scope->first;s;s=s->next){
        s->layers=NULL;
        if(st==ASTER_OK)st=collect(&t,s,s->sheet,0);
    }
    if(st==ASTER_OK && t.count){
        /* Postorder places a parent's own declarations after its sublayers,
         * even when a later sheet adds a child to an earlier root layer. */
        uint32_t n=t.nodes[0].first,rank=0;
        while(n){
            while(t.nodes[n].first)n=t.nodes[n].first;
            while(n){
                t.nodes[n].rank=++rank;
                if(t.nodes[n].next){n=t.nodes[n].next;break;}
                n=t.nodes[n].parent;
            }
        }
        for(CssLayerBinding *b=scope->layer_storage;b;b=b->owned_next)b->order=t.nodes[b->order].rank;
    }
    aster_free(d->owner,t.nodes);
    return st;
}
