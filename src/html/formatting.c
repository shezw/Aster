/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "tree_internal.h"
/* Store just the start tag. Copying a DOM element would install its inline
 * handlers and expose a parser-private snapshot to the script runtime. */
static HtmlBuffer copy_string(char **next,const HtmlBuffer *source)
{
    size_t length=source->length;
    char *dest=*next;
    memcpy(dest,html_string(source),length);
    dest[length]=0;*next+=length+1;
    return (HtmlBuffer){dest,length,length+1};
}
static bool add_string_size(size_t *bytes,size_t length)
{
    if(length>=SIZE_MAX-*bytes)return false;
    *bytes+=length+1;
    return true;
}
static HtmlToken *freeze_token(AsterHTMLParser *p,const HtmlToken *source)
{
    size_t count=0,bytes=sizeof(HtmlToken);
    if(!add_string_size(&bytes,source->name.length))goto limit;
    for(size_t i=0;i<source->attribute_count;++i){
        const HtmlAttribute *at=&source->attributes[i];
        if(at->duplicate)continue;
        if(!add_string_size(&bytes,at->name.length) || !add_string_size(&bytes,at->value.length))goto limit;
        ++count;
    }
    if(count>(SIZE_MAX-bytes)/sizeof(HtmlAttribute))goto limit;
    HtmlToken *token=aster_allocate(p->document->owner,bytes+count*sizeof(HtmlAttribute));
    if(!token){p->status=ASTER_NOMEM;return NULL;}
    *token=(HtmlToken){.type=HTML_START_TAG,.attributes=(HtmlAttribute *)(token+1),.attribute_capacity=count};
    char *next=(char *)(token->attributes+count);
    token->name=copy_string(&next,&source->name);
    for(size_t i=0;i<source->attribute_count;++i){
        const HtmlAttribute *at=&source->attributes[i];
        if(at->duplicate)continue;
        HtmlAttribute *saved=&token->attributes[token->attribute_count++];
        *saved=(HtmlAttribute){.name=copy_string(&next,&at->name)};
        saved->value=copy_string(&next,&at->value);
    }
    return token;
limit:
    p->status=ASTER_LIMIT;
    return NULL;
}
static bool equal_attributes(const HtmlToken *a,const HtmlToken *b)
{
    if(strcmp(html_string(&a->name),html_string(&b->name)) || a->attribute_count!=b->attribute_count)return false;
    for(size_t i=0;i<a->attribute_count;++i){
        const HtmlAttribute *x=&a->attributes[i];
        bool found=false;
        for(size_t j=0;j<b->attribute_count;++j){
            const HtmlAttribute *y=&b->attributes[j];
            if(!strcmp(html_string(&x->name),html_string(&y->name)) && x->value.length==y->value.length &&
               !memcmp(html_string(&x->value),html_string(&y->value),x->value.length)){found=true;break;}
        }
        if(!found)return false;
    }
    return true;
}
static AsterNode *restore_element(AsterHTMLParser *p,AsterDocument *document,const HtmlToken *token)
{
    AsterNode *node=dom_new(document,ASTER_NODE_ELEMENT,ASTER_NS_HTML,html_string(&token->name),NULL,0);
    if(!node){p->status=ASTER_NOMEM;return NULL;}
    node->attributes_initializing=true;
    tree_merge_attributes(p,node,token,false);
    node->attributes_initializing=false;
    return p->status==ASTER_OK?node:NULL;
}
static bool format_reserve(AsterHTMLParser *p)
{
    if (p->formatting.count<p->formatting.capacity) return true;
    size_t capacity=p->formatting.capacity ? p->formatting.capacity*2 : 8;
    if (capacity<p->formatting.capacity || capacity>SIZE_MAX/sizeof(HtmlFormattingEntry)) {
        p->status=ASTER_LIMIT; return false;
    }
    void *items=aster_reallocate(p->document->owner,p->formatting.items,capacity*sizeof(HtmlFormattingEntry));
    if (!items) { p->status=ASTER_NOMEM; return false; }
    p->formatting.items=items; p->formatting.capacity=capacity; return true;
}
ptrdiff_t tree_format_index(AsterHTMLParser *p,AsterNode *n)
{
    for (size_t i=0;i<p->formatting.count;++i) if (p->formatting.items[i].node==n) return (ptrdiff_t)i;
    return -1;
}
void tree_format_remove(AsterHTMLParser *p,size_t i)
{
    if (i>=p->formatting.count) return;
    aster_free(p->document->owner,p->formatting.items[i].token);
    memmove(p->formatting.items+i,p->formatting.items+i+1,
            (--p->formatting.count-i)*sizeof(HtmlFormattingEntry));
}
void tree_format_push(AsterHTMLParser *p,AsterNode *n,const HtmlToken *t)
{
    if (!format_reserve(p)) return;
    HtmlToken *snapshot=t ? freeze_token(p,t) : NULL;
    if (t && !snapshot) return;
    if (n) {
        size_t count=0,earliest=0;
        for (size_t i=p->formatting.count;i;) {
            HtmlToken *entry=p->formatting.items[--i].token; if (!entry) break;
            if (equal_attributes(entry,snapshot)) { ++count; earliest=i; }
        }
        if (count>=3) tree_format_remove(p,earliest);
    }
    p->formatting.items[p->formatting.count++]=(HtmlFormattingEntry){n,snapshot};
}
void tree_format_clear(AsterHTMLParser *p)
{
    while (p->formatting.count) {
        bool marker=!p->formatting.items[p->formatting.count-1].node;
        tree_format_remove(p,p->formatting.count-1);
        if (marker) break;
    }
}
void tree_reconstruct(AsterHTMLParser *p)
{
    size_t i=p->formatting.count;
    if (!i) return;
    AsterNode *last=p->formatting.items[i-1].node;
    if (!last || nodes_index(&p->open,last)>=0) return;
    while (i && p->formatting.items[i-1].node && nodes_index(&p->open,p->formatting.items[i-1].node)<0) --i;
    for (;i<p->formatting.count && p->status==ASTER_OK;++i) {
        HtmlLocation place=tree_location(p,NULL);
        AsterDocument *document=place.parent ? place.parent->document : p->document;
        AsterNode *copy=restore_element(p,document,p->formatting.items[i].token);
        if (!copy) return;
        if (!nodes_push(p,&p->open,copy)) return;
        if (place.parent) {
            AsterStatus status=aster_node_insert(place.parent,copy,place.before);
            if (status!=ASTER_OK) { p->status=status; return; }
        }
        p->formatting.items[i].node=copy;
    }
}
void tree_generic_end(AsterHTMLParser *p,const HtmlToken *t)
{
    for (size_t i=p->open.count;i;) {
        AsterNode *n=p->open.items[--i];
        if (dom_is(n,html_string(&t->name))) {
            tree_implied(p,html_string(&t->name),false);
            if (current(p)!=n) tree_error(p,"misnested-end-tag");
            p->open.count=i; return;
        }
        if (tree_special(n)) { tree_error(p,"unmatched-end-tag"); return; }
    }
}
void tree_adoption(AsterHTMLParser *p,const HtmlToken *t)
{
    const char *name=html_string(&t->name);
    if (dom_is(current(p),name) && tree_format_index(p,current(p))<0) { tree_pop(p); return; }
    for (unsigned outer=0;outer<8 && p->status==ASTER_OK;++outer) {
        ptrdiff_t fi=-1;
        for (size_t i=p->formatting.count;i;) {
            --i; AsterNode *entry=p->formatting.items[i].node; if (!entry) break;
            if (dom_is(entry,name)) { fi=(ptrdiff_t)i; break; }
        }
        if (fi<0) { tree_generic_end(p,t); return; }
        AsterNode *format=p->formatting.items[fi].node; ptrdiff_t oi=nodes_index(&p->open,format);
        if (oi<0) { tree_error(p,"formatting-element-not-open"); tree_format_remove(p,(size_t)fi); return; }
        if (!tree_scope(p,NULL,format,HS_NORMAL)) { tree_error(p,"formatting-element-out-of-scope"); return; }
        if (current(p)!=format) tree_error(p,"misnested-formatting-element");
        AsterNode *block=NULL;
        for (size_t i=(size_t)oi+1;i<p->open.count;++i) if (tree_special(p->open.items[i])) { block=p->open.items[i]; break; }
        if (!block) { p->open.count=(size_t)oi; tree_format_remove(p,(size_t)fi); return; }
        AsterNode *common=oi>0 ? p->open.items[oi-1] : NULL;
        size_t bookmark=(size_t)fi, inner=0;
        AsterNode *last=block; ptrdiff_t node_index=nodes_index(&p->open,block);
        for (;;) {
            ++inner;
            if (node_index<=0) break;
            AsterNode *node=p->open.items[--node_index];
            if (node==format) break;
            ptrdiff_t at=tree_format_index(p,node);
            if (inner>3 && at>=0) {
                if ((size_t)at<bookmark) --bookmark;
                tree_format_remove(p,(size_t)at); at=-1;
            }
            if (at<0) { nodes_remove(&p->open,(size_t)node_index); continue; }
            AsterNode *copy=restore_element(p,common?common->document:p->document,p->formatting.items[at].token);
            if (!copy) return;
            p->formatting.items[at].node=copy; p->open.items[node_index]=copy;
            if (last==block) bookmark=(size_t)at+1;
            AsterStatus status=aster_node_insert(copy,last,NULL);
            if (status!=ASTER_OK) { if (status==ASTER_INVALID) tree_error(p,"adoption-insertion-rejected"); else p->status=status; return; }
            last=copy;
        }
        HtmlLocation place=tree_location(p,common);
        if (place.parent) {
            AsterStatus status=aster_node_insert(place.parent,last,place.before);
            if (status!=ASTER_OK) { if (status==ASTER_INVALID) tree_error(p,"adoption-insertion-rejected"); else p->status=status; return; }
        }
        fi=tree_format_index(p,format);
        HtmlToken *original=p->formatting.items[fi].token;
        AsterNode *replacement=restore_element(p,block->document,original);
        if (!replacement) return;
        while (block->first) dom_insert(replacement,block->first,NULL);
        dom_insert(block,replacement,NULL);
        fi=tree_format_index(p,format);
        if (fi>=0) { p->formatting.items[fi].token=NULL; if ((size_t)fi<bookmark) --bookmark; tree_format_remove(p,(size_t)fi); }
        if (bookmark>p->formatting.count) bookmark=p->formatting.count;
        /* Replacement reuses the removed entry's slot and frozen token. */
        ++p->formatting.count;
        memmove(p->formatting.items+bookmark+1,p->formatting.items+bookmark,
                (p->formatting.count-bookmark-1)*sizeof(HtmlFormattingEntry));
        p->formatting.items[bookmark]=(HtmlFormattingEntry){replacement,original};
        oi=nodes_index(&p->open,format); if (oi>=0) nodes_remove(&p->open,(size_t)oi);
        ptrdiff_t block_index=nodes_index(&p->open,block);
        if (block_index<0 || !nodes_push(p,&p->open,NULL)) return;
        size_t after=(size_t)block_index+1;
        memmove(p->open.items+after+1,p->open.items+after,(p->open.count-after-1)*sizeof(AsterNode *));
        p->open.items[after]=replacement;
    }
}
