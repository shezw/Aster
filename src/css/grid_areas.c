/* Aster | Named CSS Grid areas | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "grid_areas.h"
#include <limits.h>
typedef struct { AsterStringView name;size_t cells;int left,right,top,bottom; } Bounds;
typedef struct {
    Bounds names[16];
    size_t count,skip,resume,runs;
    int width,rows;
} Pass;
static bool name_byte(unsigned char c)
{ return c>=128 || (c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='_' || c=='-'; }
static bool match(AsterStringView a,AsterStringView b)
{ return a.length==b.length && (!a.length || !memcmp(a.data,b.data,a.length)); }
static bool space(unsigned char c)
{ return c==' ' || c=='\t' || c=='\n' || c=='\r' || c=='\f'; }
const CssGridArea *css_grid_area(const CssGridAreas *a,AsterStringView name)
{
    if(a)for(size_t i=0;i<a->count;++i){
        const CssGridArea *r=a->areas+i;
        if(match((AsterStringView){html_string(&a->names)+r->name,r->length},name))return r;
    }
    return NULL;
}
static void record(Pass *p,AsterStringView name,int left,int right)
{
    if(!name.length || p->runs++<p->skip)return;
    size_t i=0;
    while(i<p->count && !match(p->names[i].name,name))++i;
    if(i==p->count){
        if(i==sizeof(p->names)/sizeof(p->names[0])){
            if(!p->resume)p->resume=p->runs;
            return;
        }
        ++p->count;p->names[i]=(Bounds){.name=name,.left=left,.right=right,.top=p->rows};
    }
    Bounds *b=p->names+i;
    if(left<b->left)b->left=left;
    if(right>b->right)b->right=right;
    b->bottom=p->rows+1;b->cells+=(size_t)(right-left);
}
static AsterStatus row(Pass *p,AsterStringView s,Aster *owner,HtmlBuffer *text)
{
    int col=0,from=0;
    AsterStringView last={0};
    if(text && (!html_buffer_append(owner,text,p->rows?" \"":"\"",p->rows?2:1)))return ASTER_NOMEM;
    for(size_t i=0;i<s.length;){
        unsigned char c=(unsigned char)s.data[i];
        if(space(c)){++i;continue;}
        size_t start=i++;
        bool hole=c=='.';
        if(hole){while(i<s.length && s.data[i]=='.')++i;}
        else if(name_byte(c)){while(i<s.length && name_byte((unsigned char)s.data[i]))++i;}
        else return ASTER_INVALID;
        AsterStringView name={hole?"":s.data+start,hole?0:i-start};
        if(col==INT_MAX)return ASTER_LIMIT;
        if(!col || !match(name,last)){record(p,last,from,col);from=col;last=name;}
        if(text && ((col && !html_buffer_append(owner,text," ",1)) ||
            !html_buffer_append(owner,text,hole?".":name.data,hole?1:name.length)))return ASTER_NOMEM;
        ++col;
    }
    record(p,last,from,col);
    if(!col || (p->rows && col!=p->width))return ASTER_INVALID;
    if(text && !html_buffer_append(owner,text,"\"",1))return ASTER_NOMEM;
    p->width=col;++p->rows;return ASTER_OK;
}
static AsterStatus parse(const CssSyntax *s,CssRange r,CssGridAreas *out,Aster *owner,HtmlBuffer *text,bool interleaved)
{
    size_t skip=0;
    do{
        Pass p={.skip=skip};
        for(uint32_t at=css_space(s,r.begin,r.end);at<r.end;at=css_space(s,css_skip(s,at),r.end)){
            if(interleaved && s->tokens[at].kind!=CSS_STRING)continue;
            if(s->tokens[at].kind!=CSS_STRING || p.rows==INT_MAX)return ASTER_INVALID;
            AsterStatus st=row(&p,css_text(s,s->tokens[at].text),owner,skip?NULL:text);
            if(st!=ASTER_OK)return st;
        }
        if(!p.rows)return ASTER_INVALID;
        for(size_t i=0;i<p.count;++i){
            Bounds *b=p.names+i;
            uint64_t rectangle=(uint64_t)(b->right-b->left)*(unsigned)(b->bottom-b->top);
            if(rectangle!=b->cells)return ASTER_INVALID;
            if(out && !css_grid_area(out,b->name)){
                CssGridArea *areas=aster_reallocate(owner,out->areas,(out->count+1)*sizeof(*areas));
                if(!areas)return ASTER_NOMEM;
                out->areas=areas;
                areas[out->count++]=(CssGridArea){out->names.length,b->name.length,{b->left,b->top},{b->right,b->bottom}};
                if(!html_buffer_append(owner,&out->names,b->name.data,b->name.length))return ASTER_NOMEM;
            }
        }
        if(out){out->columns=p.width;out->rows=p.rows;}
        /* For unusually many distinct names, check another batch of whole
         * horizontal runs. Each name is validated from its first run through
         * the end. Normal templates validate in one pass with no allocation. */
        skip=p.resume?p.resume-1:0;
    }while(skip);
    return ASTER_OK;
}
bool css_grid_areas_valid(const CssSyntax *s,CssRange r)
{ return parse(s,r,NULL,NULL,NULL,false)==ASTER_OK; }
bool css_grid_template_area_rows_valid(const CssSyntax *s,CssRange r)
{ return parse(s,r,NULL,NULL,NULL,true)==ASTER_OK; }
void css_grid_areas_release(CssGridAreas *areas)
{
    if(!areas || --areas->references)return;
    html_buffer_free(areas->owner,&areas->names);html_buffer_free(areas->owner,&areas->serialization);
    aster_free(areas->owner,areas->areas);aster_free(areas->owner,areas);
}
AsterStatus css_grid_areas_compute(Aster *a,const CssSyntax *s,CssRange r,CssGridAreas **ret)
{
    *ret=NULL;
    CssGridAreas *areas=aster_allocate(a,sizeof(*areas));
    if(!areas)return ASTER_NOMEM;
    *areas=(CssGridAreas){.owner=a,.references=1};
    AsterStatus st=parse(s,r,areas,a,&areas->serialization,true);
    if(st!=ASTER_OK){css_grid_areas_release(areas);return st;}
    *ret=areas;return ASTER_OK;
}
AsterStatus css_grid_areas_specified(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *text)
{
    if(r.end==r.begin+1 && s->tokens[r.begin].kind==CSS_IDENT && css_equal(s,s->tokens[r.begin].text,"none",true))
        return html_buffer_append(a,text,"none",4)?ASTER_OK:ASTER_NOMEM;
    return parse(s,r,NULL,a,text,true);
}
