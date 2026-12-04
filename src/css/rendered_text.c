/* Aster | HTML rendered text in DOM order | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "document_style_internal.h"
#include "dom_internal.h"

/* Values follow the keyword order in properties.def. */
enum { DISPLAY_NONE, DISPLAY_INLINE, DISPLAY_BLOCK, DISPLAY_INLINE_BLOCK,
       DISPLAY_FLEX, DISPLAY_INLINE_FLEX, DISPLAY_FLOW_ROOT, DISPLAY_GRID,
       DISPLAY_INLINE_GRID, DISPLAY_CONTENTS };
enum { SPACE_NORMAL, SPACE_PRE, SPACE_NOWRAP, SPACE_PRE_WRAP, SPACE_PRE_LINE };

typedef struct {
    AsterNode *element,*next;
    unsigned display,space,breaks;
    bool visible,atomic;
} TextFrame;

typedef struct {
    Aster *owner;
    CssDocumentStyle *styles;
    HtmlBuffer *out;
    unsigned breaks;
    bool space,line_started;
} TextCollector;

static bool replaced(const AsterNode *n)
{
    return dom_name_in(n,"img input textarea iframe canvas audio video embed object");
}

static bool svg_name(const AsterNode *n,const char *name)
{
    return n->ns==ASTER_NS_SVG && !strcmp(html_string(&n->name),name);
}

static AsterStatus style_for(TextCollector *c,AsterNode *n,const CssComputed **out)
{
    /* The cascade was flushed once on entry. A contained subtree may need
     * materialization on demand, like a computed-style query. */
    NodeStyle *data=n->style_data;
    if(data && data->generation==c->styles->generation){*out=data->computed;return ASTER_OK;}
    return css_document_style_get(c->styles,n,out);
}

static void required_break(TextCollector *c,unsigned count)
{
    if(count>c->breaks)c->breaks=count;
    c->space=false;
    c->line_started=false;
}

static bool literal(TextCollector *c,const char *s,size_t len)
{
    if(c->out->length && c->breaks && !html_buffer_append(c->owner,c->out,"\n\n",c->breaks))return false;
    c->breaks=0;
    if(c->space && c->line_started && !html_buffer_append(c->owner,c->out," ",1))return false;
    c->space=false;
    return html_buffer_append(c->owner,c->out,s,len);
}

static bool characters(TextCollector *c,const HtmlBuffer *data,unsigned mode)
{
    bool collapse=mode==SPACE_NORMAL || mode==SPACE_NOWRAP || mode==SPACE_PRE_LINE;
    bool preserve_break=mode!=SPACE_NORMAL && mode!=SPACE_NOWRAP;
    const char *s=html_string(data);
    for(size_t i=0;i<data->length;){
        size_t start=i;
        while(i<data->length && s[i]!='\r' && s[i]!='\n' &&
              (!collapse || (s[i]!=' ' && s[i]!='\t')))++i;
        if(i>start){
            if(!literal(c,s+start,i-start))return false;
            c->line_started=true;
        }
        if(i==data->length)break;
        char ch=s[i++];
        if(ch=='\r' && i<data->length && s[i]=='\n')++i;
        if(preserve_break && (ch=='\r' || ch=='\n')){
            c->space=false;
            if(!literal(c,"\n",1))return false;
            c->line_started=false;
        }else c->space=true;
    }
    return true;
}

static bool row_group(unsigned display)
{
    return display>=CSS_DISPLAY_TABLE_ROW_GROUP && display<=CSS_DISPLAY_TABLE_FOOTER_GROUP;
}

/* Find the following cell or row of this table, across row group boundaries.
 * Insignificant table whitespace and elements with display:none have no box. */
static AsterStatus table_separator(TextCollector *c,TextFrame *frame)
{
    bool row=frame->display==CSS_DISPLAY_TABLE_ROW;
    AsterNode *n=frame->element;
    for(;;){
        for(AsterNode *s=n->next;s;s=s->next){
            if(s->type!=ASTER_NODE_ELEMENT)continue;
            const CssComputed *style=NULL;
            AsterStatus st=style_for(c,s,&style);
            if(st==ASTER_NOT_FOUND)continue;
            if(st!=ASTER_OK)return st;
            unsigned display=style->values[CSS_DISPLAY].keyword;
            if(row && row_group(display)){
                for(AsterNode *child=s->first;child;child=child->next){
                    if(child->type!=ASTER_NODE_ELEMENT)continue;
                    st=style_for(c,child,&style);
                    if(st==ASTER_NOT_FOUND)continue;
                    if(st!=ASTER_OK)return st;
                    if(style->values[CSS_DISPLAY].keyword==CSS_DISPLAY_TABLE_ROW){
                        display=CSS_DISPLAY_TABLE_ROW;
                        break;
                    }
                }
            }
            if(display==frame->display){
                c->space=false;
                if(!literal(c,row?"\n":"\t",1))return ASTER_NOMEM;
                c->line_started=false;
                return ASTER_OK;
            }
            if(display!=DISPLAY_NONE && !(row && row_group(display)))return ASTER_OK;
        }
        if(!row || !n->parent || n->parent->type!=ASTER_NODE_ELEMENT)break;
        const CssComputed *parent=NULL;
        AsterStatus st=style_for(c,n->parent,&parent);
        if(st==ASTER_NOT_FOUND)break;
        if(st!=ASTER_OK)return st;
        if(!row_group(parent->values[CSS_DISPLAY].keyword))break;
        n=n->parent;
    }
    return ASTER_OK;
}

static bool block(unsigned display)
{
    return display==DISPLAY_BLOCK || display==DISPLAY_FLEX || display==DISPLAY_GRID ||
           display==DISPLAY_FLOW_ROOT || display==CSS_DISPLAY_TABLE || display==CSS_DISPLAY_TABLE_CAPTION;
}

static AsterStatus enter(TextCollector *c,AsterNode *node,const TextFrame *parent,TextFrame *f)
{
    const CssComputed *style=NULL;
    AsterStatus st=style_for(c,node,&style);
    if(st!=ASTER_OK)return st;
    unsigned display=style->values[CSS_DISPLAY].keyword;
    if(display==DISPLAY_NONE || svg_name(node,"defs"))return ASTER_NOT_FOUND;
    if(parent && dom_is(parent->element,"select") && !dom_name_in(node,"option optgroup"))return ASTER_NOT_FOUND;
    if(parent && dom_is(parent->element,"optgroup") && dom_is(parent->element->parent,"select") &&
       !dom_is(node,"option"))return ASTER_NOT_FOUND;
    bool is_replaced=replaced(node);
    bool flex_item=parent && (parent->display==DISPLAY_FLEX || parent->display==DISPLAY_INLINE_FLEX ||
                              parent->display==DISPLAY_GRID || parent->display==DISPLAY_INLINE_GRID);
    bool blockified=display!=DISPLAY_CONTENTS && (flex_item || !css_computed_keyword(style,CSS_FLOAT,"none") ||
                    css_computed_keyword(style,CSS_POSITION,"absolute") || css_computed_keyword(style,CSS_POSITION,"fixed"));
    *f=(TextFrame){.element=node,.next=(is_replaced || dom_is(node,"br"))?NULL:node->first,.display=display,
        .space=style->values[CSS_WHITE_SPACE].keyword,.visible=css_computed_keyword(style,CSS_VISIBILITY,"visible")};
    if(!parent || !f->visible)return ASTER_OK;
    if(display!=DISPLAY_CONTENTS){
        f->breaks=dom_is(node,"p")?2:(block(display)||blockified);
        f->atomic=!f->breaks && (is_replaced || display==DISPLAY_INLINE_BLOCK || display==DISPLAY_INLINE_FLEX ||
                                display==DISPLAY_INLINE_GRID || display==CSS_DISPLAY_INLINE_TABLE);
    }
    if(f->breaks)required_break(c,f->breaks);
    else if(f->atomic){
        /* The atomic box occupies inline space even if it has no text. */
        if(c->space && c->line_started && !literal(c,"",0))return ASTER_NOMEM;
        c->space=false;
        c->line_started=false;
    }
    return ASTER_OK;
}

static AsterStatus leave(TextCollector *c,TextFrame *f)
{
    if(!f->visible)return ASTER_OK;
    if(dom_is(f->element,"br")){
        c->space=false;
        if(!literal(c,"\n",1))return ASTER_NOMEM;
        c->line_started=false;
    }
    if(f->display==CSS_DISPLAY_TABLE_CELL || f->display==CSS_DISPLAY_TABLE_ROW)
        return table_separator(c,f);
    if(f->breaks)required_break(c,f->breaks);
    else if(f->atomic){c->space=false;c->line_started=true;}
    return ASTER_OK;
}

AsterStatus css_rendered_text(AsterNode *root,HtmlBuffer *out)
{
    AsterDocument *d=root->document;
    if(dom_tree_root(root,true)!=d->root)return ASTER_NOT_FOUND;
    TextCollector c={.owner=d->owner,.out=out};
    AsterStatus st=css_document_style_acquire(d,&c.styles);
    if(st==ASTER_OK)st=css_document_style_flush(c.styles);
    if(st!=ASTER_OK)return st;
    AsterNode *ancestor=root;
    while(ancestor && ancestor->type==ASTER_NODE_ELEMENT){
        const CssComputed *style=NULL;
        st=style_for(&c,ancestor,&style);
        if(st!=ASTER_OK)return st;
        if(style->values[CSS_DISPLAY].keyword==DISPLAY_NONE || (ancestor!=root && replaced(ancestor)))
            return ASTER_NOT_FOUND;
        ancestor=dom_flat_parent(ancestor);
    }
    if(ancestor!=d->root)return ASTER_NOT_FOUND;

    TextFrame local[8],*stack=local;
    size_t depth=1,capacity=sizeof local/sizeof *local;
    st=enter(&c,root,NULL,stack);
    while(st==ASTER_OK && depth){
        TextFrame *f=&stack[depth-1];
        AsterNode *n=f->next;
        if(!n){
            if(depth>1)st=leave(&c,f);
            --depth;
            continue;
        }
        f->next=n->next;
        if(n->type==ASTER_NODE_TEXT || n->type==ASTER_NODE_CDATA){
            bool table_space=row_group(f->display) || f->display==CSS_DISPLAY_TABLE_ROW ||
                             f->display==CSS_DISPLAY_TABLE || f->display==CSS_DISPLAY_INLINE_TABLE;
            if(f->visible && !table_space && !dom_is(f->element,"select") &&
               !(dom_is(f->element,"optgroup") && dom_is(f->element->parent,"select")) &&
               (f->element->ns!=ASTER_NS_SVG || svg_name(f->element,"text") || svg_name(f->element,"tspan")) &&
               !(dom_shadow_root(f->element) && !dom_assigned_slot(n)) &&
               !characters(&c,&n->data,f->space))st=ASTER_NOMEM;
            continue;
        }
        if(n->type!=ASTER_NODE_ELEMENT || (dom_shadow_root(f->element) && !dom_assigned_slot(n)))continue;
        TextFrame child;
        st=enter(&c,n,f,&child);
        if(st==ASTER_NOT_FOUND){st=ASTER_OK;continue;}
        if(st!=ASTER_OK)break;
        if(depth==capacity){
            if(capacity>SIZE_MAX/2/sizeof *stack){st=ASTER_LIMIT;break;}
            size_t bytes=2*capacity*sizeof *stack;
            TextFrame *more=stack==local?aster_allocate(c.owner,bytes):aster_reallocate(c.owner,stack,bytes);
            if(!more){st=ASTER_NOMEM;break;}
            if(stack==local)memcpy(more,local,sizeof local);
            stack=more;
            capacity*=2;
        }
        stack[depth++]=child;
    }
    if(stack!=local)aster_free(c.owner,stack);
    return st;
}
