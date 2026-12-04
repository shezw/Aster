/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "font_shorthand.h"
#include "serialize.h"
#include "computed_value.h"
#include "document_style_internal.h"
AsterStatus css_canvas_font(Aster *a,AsterStringView value,const CssComputed *parent,const CssComputed *initial,const CssComputeEnvironment *env,CssComputed **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;if(!a || !env || (!value.data && value.length))return ASTER_INVALID;
    CssSyntax syntax;AsterStatus status=css_tokenize(a,value.data,value.length,false,&syntax);CssAssignment parts[5];
    if(status==ASTER_OK){CssRange range={0,(uint32_t)syntax.count-1};while(range.end && syntax.tokens[range.end-1].kind==CSS_SPACE)--range.end;
        if(!css_font_expansion(&syntax,range,parts))status=ASTER_INVALID;
        /* CanvasRenderingContext2D.font disregards a parsed line height. */
        parts[3]=(CssAssignment){.property=CSS_LINE_HEIGHT,.source=CSS_LINE_HEIGHT,.literal="normal"};}
    if(status==ASTER_OK){CssCascadeResult *cascade=aster_allocate(a,sizeof(*cascade));if(!cascade)status=ASTER_NOMEM;
        else{*cascade=(CssCascadeResult){.owner=a};for(unsigned i=0;i<CSS_PHYSICAL_COUNT;++i)cascade->values[i].wide=CSS_INITIAL;
            for(unsigned i=0;i<5;++i)cascade->values[parts[i].property]=(CssCascadedValue){.syntax=&syntax,.assignment=parts[i],.specified=true};
            status=css_computed_create(a,cascade,parent,initial,env,out);css_cascade_result_destroy(cascade);}
    }
    css_syntax_destroy(&syntax);return status;
}
static AsterStatus append(const CssComputed *s,HtmlBuffer *out,const char *value)
{return html_buffer_append(s->owner,out,value,strlen(value))?ASTER_OK:ASTER_NOMEM;}
AsterStatus css_canvas_font_serialize(const CssComputed *s,HtmlBuffer *out)
{
    if(!s || !out)return ASTER_INVALID;AsterStatus status=ASTER_OK;
    if(!css_computed_keyword(s,CSS_FONT_STYLE,"normal")){status=css_value_serialize(s,CSS_FONT_STYLE,&s->values[CSS_FONT_STYLE],out);if(status==ASTER_OK)status=append(s,out," ");}
    if(status==ASTER_OK && s->values[CSS_FONT_WEIGHT].data.number!=400){
        status=s->values[CSS_FONT_WEIGHT].data.number==700?append(s,out,"bold"):css_serialize_number(s->owner,s->values[CSS_FONT_WEIGHT].data.number,out);if(status==ASTER_OK)status=append(s,out," ");}
    if(status==ASTER_OK)status=css_serialize_number(s->owner,s->values[CSS_FONT_SIZE].data.number,out);
    if(status==ASTER_OK)status=append(s,out,"px ");
    if(status==ASTER_OK)status=css_value_serialize(s,CSS_FONT_FAMILY,&s->values[CSS_FONT_FAMILY],out);return status;
}
static void destroy_font(void *value){css_computed_destroy(value);}
AsterStatus css_canvas_font_node(AsterNode *node,AsterStringView source,CanvasFont **out)
{
    if(!out)return ASTER_INVALID;*out=NULL;if(!node)return ASTER_INVALID;
    AsterDocument *doc=node->document;Aster *a=doc->owner;CssDocumentStyle *styles=NULL;
    CssComputeEnvironment env={.initial_font_size=10};const CssComputed *parent=NULL;
    AsterStatus status=ASTER_OK;AsterNode *root=node;while(root->parent)root=root->parent;
    if(root==doc->root){
        status=css_document_style_acquire(doc,&styles);
        if(status==ASTER_OK && doc->view_flush && css_document_style_needs_update(styles))status=doc->view_flush(doc->view,false);
        if(status==ASTER_OK)status=css_document_style_get(styles,node,&parent);
        if(status==ASTER_NOT_FOUND)status=ASTER_OK;
        if(status==ASTER_OK && parent){
            for(AsterNode *n=node;n && n->type==ASTER_NODE_ELEMENT;n=n->parent){const CssComputed *ancestor=NULL;
                status=css_document_style_get(styles,n,&ancestor);if(status!=ASTER_OK)break;
                if(ancestor && css_computed_keyword(ancestor,CSS_DISPLAY,"none")){parent=NULL;break;}}
        }
        if(status==ASTER_OK){env=styles->environment;env.initial_font_size=10;env.element=node;
            const CssComputed *document_root=NULL;
            for(AsterNode *n=doc->root->first;n;n=n->next)if(n->type==ASTER_NODE_ELEMENT){
                AsterStatus found=css_document_style_get(styles,n,&document_root);if(found!=ASTER_OK && found!=ASTER_NOT_FOUND)status=found;break;}
            if(document_root){env.root_font_size=document_root->values[CSS_FONT_SIZE].data.number;env.root_line_height=document_root->used_line_height;env.root_style=document_root;}
        }
    }
    CssComputed *computed=NULL;HtmlBuffer name={0};
    const CssDocumentStyle *shared=doc->style;
    if(status==ASTER_OK)status=css_canvas_font(a,source,parent,shared?shared->initial:NULL,&env,&computed);
    if(status==ASTER_OK)status=css_canvas_font_serialize(computed,&name);
    if(status==ASTER_OK)status=canvas_font_create(a,name.data,name.length,computed,destroy_font,out);
    if(status!=ASTER_OK)css_computed_destroy(computed);html_buffer_free(a,&name);return status;
}
