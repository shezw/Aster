/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "reference.h"
#include "aster/resource.h"
static AsterStringView attribute(const AsterNode *n,AsterNamespace ns,const char *name,bool *present)
{
    if(present)*present=false;
    for(size_t i=0;i<n->attribute_count;++i){const DomAttribute *a=n->attributes+i;
        if(a->ns==ns && !strcmp(html_string(&a->name),name)){
            if(present)*present=true;return (AsterStringView){html_string(&a->value),a->value.length};}}
    return (AsterStringView){"",0};
}
AsterStringView svg_href(const AsterNode *n)
{
    bool present=false;AsterStringView value=attribute(n,ASTER_NS_NONE,"href",&present);
    return present?value:attribute(n,ASTER_NS_XLINK,"href",NULL);
}
static uint64_t hash(AsterStringView id)
{uint64_t value=14695981039346656037ull;for(size_t i=0;i<id.length;++i){value^=(unsigned char)id.data[i];value*=1099511628211ull;}return value;}
static bool equal(AsterStringView a,AsterStringView b)
{return a.length==b.length && !memcmp(a.data,b.data,a.length);}
static AsterNode *next(AsterNode *n,AsterNode *root)
{if(n->first)return n->first;while(n!=root && !n->next)n=n->parent;return n==root?NULL:n->next;}
static AsterStatus index_ids(SvgReferences *r)
{
    if(r->indexed)return ASTER_OK;size_t ids=0,visited=0;AsterNode *root=r->document->root;
    for(AsterNode *n=root;n;n=next(n,root)){
        if(++visited>65536)return ASTER_LIMIT;
        if(n->type==ASTER_NODE_ELEMENT && attribute(n,ASTER_NS_NONE,"id",NULL).length)++ids;}
    if(!ids){r->indexed=true;return ASTER_OK;}
    size_t capacity=16;while(capacity<ids*2)capacity*=2;
    AsterNode **slots=aster_allocate(r->document->owner,capacity*sizeof(*slots));if(!slots)return ASTER_NOMEM;
    memset(slots,0,capacity*sizeof(*slots));
    for(AsterNode *n=root;n;n=next(n,root)){
        if(n->type!=ASTER_NODE_ELEMENT)continue;AsterStringView id=attribute(n,ASTER_NS_NONE,"id",NULL);if(!id.length)continue;
        size_t slot=(size_t)hash(id)&(capacity-1);
        while(slots[slot] && !equal(attribute(slots[slot],ASTER_NS_NONE,"id",NULL),id))slot=(slot+1)&(capacity-1);
        if(!slots[slot])slots[slot]=n;
    }
    r->slots=slots;r->capacity=capacity;r->indexed=true;return ASTER_OK;
}
static int hex(unsigned char c)
{return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
/* URL fragment percent-decode followed by UTF-8 decode with replacement. A bad
 * continuation is reprocessed, and a valid prefix is one maximal subpart. */
static AsterStatus fragment(Aster *a,char *input,size_t size,HtmlBuffer *out)
{
    size_t count=0;
    for(size_t i=0;i<size;++i){unsigned char c=(unsigned char)input[i];
        if(c=='%' && i+2<size){int high=hex((unsigned char)input[i+1]),low=hex((unsigned char)input[i+2]);
            if(high>=0 && low>=0){c=(unsigned char)(high*16+low);i+=2;}}
        input[count++]=(char)c;
    }
    for(size_t i=0;i<count;){unsigned char c=(unsigned char)input[i++];uint32_t cp=c;unsigned more=0;unsigned char low=0x80,high=0xbf;
        if(c>=0xc2 && c<=0xdf){cp=c&31;more=1;}
        else if(c>=0xe0 && c<=0xef){cp=c&15;more=2;if(c==0xe0)low=0xa0;if(c==0xed)high=0x9f;}
        else if(c>=0xf0 && c<=0xf4){cp=c&7;more=3;if(c==0xf0)low=0x90;if(c==0xf4)high=0x8f;}
        else if(c>=0x80)cp=0xfffd;
        for(unsigned j=0;j<more;++j){
            if(i==count || (unsigned char)input[i]<low || (unsigned char)input[i]>high){cp=0xfffd;break;}
            cp=(cp<<6)|((unsigned char)input[i++]&63);low=0x80;high=0xbf;
        }
        if(!html_buffer_cp(a,out,cp))return ASTER_NOMEM;
    }
    return ASTER_OK;
}
AsterStatus svg_reference_find(SvgReferences *r,AsterStringView value,AsterNode **out)
{
    if(out)*out=NULL;if(!r || !r->document || !out || (!value.data && value.length))return ASTER_INVALID;
    if(value.length>4096)return ASTER_LIMIT;Aster *a=r->document->owner;if(a->closed)return ASTER_CLOSED;
    while(value.length && (unsigned char)value.data[0]<=32){++value.data;--value.length;}
    while(value.length && (unsigned char)value.data[value.length-1]<=32)--value.length;
    if(!value.length)return ASTER_NOT_FOUND;
    char *text=aster_allocate(a,value.length+1);if(!text)return ASTER_NOMEM;size_t length=0;
    for(size_t i=0;i<value.length;++i)if(value.data[i]!='\t' && value.data[i]!='\r' && value.data[i]!='\n')text[length++]=value.data[i];
    text[length]=0;char *mark=memchr(text,'#',length);AsterStatus status=ASTER_OK;HtmlBuffer id={0};
    if(!mark || mark==text+length-1)status=ASTER_NOT_FOUND;
    if(status==ASTER_OK && mark!=text){
        /* The shared URL resolver takes C strings. Do not accidentally treat
         * an embedded NUL before the fragment as an end-of-URL shortcut. */
        if(memchr(text,0,(size_t)(mark-text)))status=ASTER_INVALID;
        const char *base=r->document->source_path.length?html_string(&r->document->source_path):"index.html";
        char *url=NULL;bool remote=false;
        if(status==ASTER_OK && !r->url)status=aster_resource_resolve(a,base,"",&r->url,&remote);
        if(status==ASTER_OK)status=aster_resource_resolve(a,base,text,&url,&remote);
        if(status==ASTER_OK && strcmp(url,r->url))status=ASTER_UNSUPPORTED;
        aster_free(a,url);
    }
    if(status==ASTER_OK)status=fragment(a,mark+1,length-(size_t)(mark-text)-1,&id);
    if(status==ASTER_OK)status=index_ids(r);
    if(status==ASTER_OK){
        status=ASTER_NOT_FOUND;
        if(r->capacity){AsterStringView key={html_string(&id),id.length};size_t slot=(size_t)hash(key)&(r->capacity-1);
            while(r->slots[slot]){AsterNode *n=r->slots[slot];
                if(equal(attribute(n,ASTER_NS_NONE,"id",NULL),key)){status=n->ns==ASTER_NS_SVG?ASTER_OK:ASTER_UNSUPPORTED;if(status==ASTER_OK)*out=n;break;}
                slot=(slot+1)&(r->capacity-1);}}
    }
    html_buffer_free(a,&id);aster_free(a,text);return status;
}
void svg_references_destroy(SvgReferences *r)
{if(r && r->document){aster_free(r->document->owner,r->slots);aster_free(r->document->owner,r->url);*r=(SvgReferences){0};}}
