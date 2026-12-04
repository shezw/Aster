/* Aster | CSS Grid definition shorthands | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "grid_definition.h"
#include "grid_areas.h"
#include "grid_tracks.h"
#include "serialize.h"

static CssRange trimmed(const CssSyntax *s,uint32_t first,uint32_t end)
{
    first=css_space(s,first,end);
    while(end>first && s->tokens[end-1].kind==CSS_SPACE)--end;
    return (CssRange){first,end};
}
static bool word(const CssSyntax *s,uint32_t i,const char *text)
{ return s->tokens[i].kind==CSS_IDENT && css_equal(s,s->tokens[i].text,text,true); }
static bool function(const CssSyntax *s,uint32_t i,const char *text)
{ return s->tokens[i].kind==CSS_FUNCTION && css_equal(s,s->tokens[i].text,text,true); }
bool css_grid_has_area_rows(const CssSyntax *s,CssRange r)
{
    for(uint32_t i=r.begin;i<r.end;i=css_skip(s,i))if(s->tokens[i].kind==CSS_STRING)return true;
    return false;
}
static void assign(CssExpansion *e,size_t index,CssRange r)
{
    e->entries[index].literal=NULL;
    e->entries[index].value=r;
}
static bool tracks(CssExpansion *e,size_t index,const CssSyntax *s,CssRange r)
{
    if(!css_property_value_valid(e->entries[index].property,s,r))return false;
    assign(e,index,r);return true;
}
/* One optional line-name group on each side of each quoted row. At an
 * interior boundary the end of one row and the start of the next can meet. */
static bool area_rows(const CssSyntax *s,CssRange r)
{
    uint32_t i=r.begin;
    while(i<r.end){
        if(s->tokens[i].kind==CSS_OPEN_SQUARE)i=css_space(s,css_skip(s,i),r.end);
        if(i==r.end || s->tokens[i].kind!=CSS_STRING)return false;
        i=css_space(s,i+1,r.end);
        if(i<r.end && s->tokens[i].kind!=CSS_OPEN_SQUARE && s->tokens[i].kind!=CSS_STRING){
            uint32_t end=css_skip(s,i);
            if(!css_property_value_valid(CSS_GRID_AUTO_ROWS,s,(CssRange){i,end}))return false;
            i=css_space(s,end,r.end);
        }
        if(i<r.end && s->tokens[i].kind==CSS_OPEN_SQUARE)i=css_space(s,css_skip(s,i),r.end);
    }
    for(i=r.begin;i<r.end;i=css_skip(s,i))if(s->tokens[i].kind==CSS_OPEN_SQUARE){
        uint32_t end=s->tokens[i].match;
        for(uint32_t n=css_space(s,i+1,end);n<end;n=css_space(s,n+1,end))
            if(!css_grid_ident(s,n))return false;
    }
    return css_grid_template_area_rows_valid(s,r);
}
static bool flow_start(const CssSyntax *s,CssRange r)
{ return r.begin<r.end && (word(s,r.begin,"auto-flow") || word(s,r.begin,"dense")); }
static bool flow_side(const CssSyntax *s,CssRange r,bool column,CssExpansion *e)
{
    uint32_t i=r.begin;
    bool dense=word(s,i,"dense");
    if(dense)i=css_space(s,i+1,r.end);
    if(i==r.end || !word(s,i,"auto-flow"))return false;
    i=css_space(s,i+1,r.end);
    if(!dense && i<r.end && word(s,i,"dense")){dense=true;i=css_space(s,i+1,r.end);}
    e->entries[3].literal=column?(dense?"column dense":"column"):(dense?"dense":"row");
    return i==r.end || tracks(e,column?5:4,s,(CssRange){i,r.end});
}
bool css_grid_definition_expand(CssProperty p,const CssSyntax *s,CssRange r,CssExpansion *e)
{
    if(r.end==r.begin+1 && word(s,r.begin,"none"))return true;
    uint32_t slash=r.end;
    for(uint32_t i=r.begin;i<r.end;i=css_skip(s,i)){
        if(s->tokens[i].kind!=CSS_DELIM || !css_equal(s,s->tokens[i].text,"/",false))continue;
        if(slash!=r.end)return false;
        slash=i;
    }
    CssRange left=trimmed(s,r.begin,slash),right=trimmed(s,slash+(slash<r.end),r.end);
    if(left.begin==left.end || (slash<r.end && right.begin==right.end))return false;
    if(p==CSS_GRID && slash<r.end){
        if(flow_start(s,left))return flow_side(s,left,false,e) && tracks(e,1,s,right);
        if(flow_start(s,right))return flow_side(s,right,true,e) && tracks(e,0,s,left);
    }
    if(!css_grid_has_area_rows(s,left))
        return slash<r.end && tracks(e,0,s,left) && tracks(e,1,s,right);
    if(!area_rows(s,left))return false;
    assign(e,0,left);assign(e,2,left);
    if(slash==r.end)return true;
    for(uint32_t i=right.begin;i<right.end;i=css_skip(s,i))
        if(word(s,i,"none") || function(s,i,"repeat") || word(s,i,"subgrid"))return false;
    return tracks(e,1,s,right);
}
static AsterStatus put(Aster *a,HtmlBuffer *out,const char *text)
{ return html_buffer_append(a,out,text,strlen(text))?ASTER_OK:ASTER_NOMEM; }
static AsterStatus space(Aster *a,HtmlBuffer *out)
{ return out->length?put(a,out," "):ASTER_OK; }
/* Omit empty line-name groups and merge adjacent groups between template
 * strings. An omitted row size projects to auto in grid-template-rows. */
AsterStatus css_grid_track_text(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    for(uint32_t i=css_space(s,r.begin,r.end);i<r.end;){
        uint32_t end=css_skip(s,i);
        AsterStatus st=ASTER_OK;
        if(s->tokens[i].kind==CSS_OPEN_SQUARE){
            bool open=false;
            do{
                uint32_t close=s->tokens[i].match;
                for(uint32_t k=css_space(s,i+1,close);k<close;k=css_space(s,k+1,close)){
                    st=space(a,out);
                    if(st==ASTER_OK && !open)st=put(a,out,"[");
                    if(st==ASTER_OK)st=css_serialize_identifier(a,css_text(s,s->tokens[k].text),out);
                    if(st!=ASTER_OK)return st;
                    open=true;
                }
                i=css_space(s,close+1,r.end);
            }while(i<r.end && s->tokens[i].kind==CSS_OPEN_SQUARE);
            if(open && put(a,out,"]")!=ASTER_OK)return ASTER_NOMEM;
            continue;
        }
        if(s->tokens[i].kind==CSS_STRING){
            i=css_space(s,end,r.end);
            if(i<r.end && s->tokens[i].kind!=CSS_OPEN_SQUARE && s->tokens[i].kind!=CSS_STRING)continue;
            st=space(a,out);if(st==ASTER_OK)st=put(a,out,"auto");
        }else{
            st=space(a,out);
            if(st==ASTER_OK){
                if(s->tokens[i].kind==CSS_NUMBER && s->tokens[i].number==0)
                    st=put(a,out,"0px");
                else st=css_serialize_tokens(a,s,(CssRange){i,end},false,false,out);
            }
            i=css_space(s,end,r.end);
        }
        if(st!=ASTER_OK)return st;
    }
    return ASTER_OK;
}
static bool is(const HtmlBuffer *b,const char *s){return !strcmp(html_string(b),s);}
static bool has_repeat(const CssSyntax *s)
{
    for(uint32_t i=0;i+1<s->count;i=css_skip(s,i))if(function(s,i,"repeat") || word(s,i,"subgrid"))return true;
    return false;
}
static AsterStatus join_areas(Aster *a,const HtmlBuffer *parts,HtmlBuffer *out)
{
    CssSyntax rows={0},areas={0},cols={0};HtmlBuffer value={0};
    AsterStatus st=css_tokenize(a,html_string(parts),parts[0].length,false,&rows);
    if(st==ASTER_OK)st=css_tokenize(a,html_string(parts+2),parts[2].length,false,&areas);
    if(st==ASTER_OK)st=css_tokenize(a,html_string(parts+1),parts[1].length,false,&cols);
    if(st!=ASTER_OK || has_repeat(&rows) || has_repeat(&cols) || is(parts,"none"))goto done;
    uint32_t i=0,j=0,end=(uint32_t)areas.count-1;
    while(i+1<rows.count){
        uint32_t next=css_skip(&rows,i);
        if(rows.tokens[i].kind!=CSS_OPEN_SQUARE){
            if(j>=end || areas.tokens[j].kind!=CSS_STRING)goto done;
            st=space(a,&value);
            if(st==ASTER_OK)st=css_serialize_string(a,css_text(&areas,areas.tokens[j].text),&value);
            if(st!=ASTER_OK)goto done;
            j=css_space(&areas,j+1,end);
        }
        if(!word(&rows,i,"auto")){
            st=space(a,&value);
            if(st==ASTER_OK)st=css_serialize_tokens(a,&rows,(CssRange){i,next},false,false,&value);
            if(st!=ASTER_OK)goto done;
        }
        i=css_space(&rows,next,(uint32_t)rows.count-1);
    }
    if(j!=end)goto done;
    st=put(a,out,html_string(&value));
    if(st==ASTER_OK && !is(parts+1,"none")){
        st=put(a,out," / ");if(st==ASTER_OK)st=put(a,out,html_string(parts+1));
    }
done:
    html_buffer_free(a,&value);css_syntax_destroy(&rows);css_syntax_destroy(&cols);css_syntax_destroy(&areas);
    return st;
}
AsterStatus css_grid_definition_join(Aster *a,CssProperty p,const HtmlBuffer *b,HtmlBuffer *out)
{
    bool implicit=p==CSS_GRID && !(is(b+3,"row") && is(b+4,"auto") && is(b+5,"auto"));
    if(!implicit && !is(b+2,"none"))return join_areas(a,b,out);
    if(!implicit && is(b,"none") && is(b+1,"none"))return put(a,out,"none");
    if(implicit && !is(b+2,"none"))return ASTER_OK;
    bool column=implicit && (!strcmp(html_string(b+3),"column") || !strcmp(html_string(b+3),"column dense"));
    if(implicit && (!is(b+(column?1:0),"none") || !is(b+(column?4:5),"auto")))return ASTER_OK;
    AsterStatus st=ASTER_OK;
    for(unsigned axis=0;axis<2 && st==ASTER_OK;++axis){
        if(axis)st=put(a,out," / ");
        if(st!=ASTER_OK)break;
        if(!implicit || axis!=(unsigned)column){st=put(a,out,html_string(b+axis));continue;}
        st=put(a,out,"auto-flow");
        if(st==ASTER_OK && strstr(html_string(b+3),"dense"))st=put(a,out," dense");
        if(st==ASTER_OK && !is(b+4+axis,"auto")){
            st=put(a,out," ");if(st==ASTER_OK)st=put(a,out,html_string(b+4+axis));
        }
    }
    return st;
}
