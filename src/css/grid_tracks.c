/* Aster | CSS Grid track sizing functions | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "grid_definition.h"
#include "grid_tracks.h"
#include "serialize.h"
#include <math.h>
/* CSS Grid permits UAs to limit very large grids. Validate the entire
 * declaration even if the used explicit track list reaches this limit. */
#define TRACK_LIMIT 1000u
typedef struct {
    Aster *owner;
    const CssSyntax *syntax;
    const CssNumericContext *context;
    CssGridTracks *list;
    size_t count;
} Builder;
static bool named(const CssSyntax *s,uint32_t at,CssTokenKind kind,const char *name)
{ return s->tokens[at].kind==kind && css_equal(s,s->tokens[at].text,name,true); }
bool css_grid_ident(const CssSyntax *s,uint32_t at)
{
    return s->tokens[at].kind==CSS_IDENT && !css_wide(s,(CssRange){at,at+1}) &&
        !named(s,at,CSS_IDENT,"span") && !named(s,at,CSS_IDENT,"auto") && !named(s,at,CSS_IDENT,"default");
}
static AsterStatus append_name(CssGridTracks *list,CssGridName entry)
{
    if(list->line_count==list->line_capacity){
        size_t n=list->line_capacity?list->line_capacity*2:8;
        if(n<list->line_capacity || n>SIZE_MAX/sizeof(CssGridName))return ASTER_LIMIT;
        CssGridName *next=aster_reallocate(list->owner,list->lines,n*sizeof(*next));
        if(!next)return ASTER_NOMEM;
        list->lines=next;list->line_capacity=n;
    }
    list->lines[list->line_count++]=entry;return ASTER_OK;
}
static AsterStatus breadth(Builder *b,uint32_t at,bool allow_flex,CssGridBreadth *value)
{
    const CssSyntax *s=b->syntax;
    const CssToken *t=s->tokens+at;
    CssGridBreadth out={0};
    if(named(s,at,CSS_IDENT,"auto")) out.kind=GRID_AUTO;
    else if(named(s,at,CSS_IDENT,"min-content")) out.kind=GRID_MIN_CONTENT;
    else if(named(s,at,CSS_IDENT,"max-content")) out.kind=GRID_MAX_CONTENT;
    else if(named(s,at,CSS_DIMENSION,"fr") && allow_flex && t->number>=0) {
        out.kind=GRID_FLEX;out.amount=t->number;
    } else {
        CssRange range={at,css_skip(s,at)};
        CssNumeric n;
        if(!css_numeric(s,range,CSS_LENGTH_VALUE,true,b->context,&n) || (!n.math && n.value<0)) return ASTER_INVALID;
        if(t->kind==CSS_PERCENTAGE) {out.kind=GRID_PERCENT;out.amount=t->number/100;}
        else if(n.percentage){
            out.kind=GRID_MATH;
            if(value){
                AsterStatus st=css_numeric_compile(b->owner,s,range,CSS_LENGTH_VALUE,true,b->context,&out.expression);
                if(st!=ASTER_OK)return st;
            }
        }else {out.kind=GRID_LENGTH;out.amount=fmax(0,n.value);}
    }
    if(value)*value=out;
    return ASTER_OK;
}
static AsterStatus tracks(Builder *b,CssRange range,bool repeated)
{
    const CssSyntax *s=b->syntax;
    uint32_t at=css_space(s,range.begin,range.end);
    bool saw_track=false,previous_names=false;
    if(at==range.end)return ASTER_INVALID;
    while(at<range.end){
        uint32_t next=css_skip(s,at);
        const CssToken *token=s->tokens+at;
        if(next>range.end)return ASTER_INVALID;
        if(token->kind==CSS_OPEN_SQUARE){
            if(previous_names)return ASTER_INVALID;
            previous_names=true;
            for(uint32_t i=css_space(s,at+1,token->match);i<token->match;i=css_space(s,i+1,token->match)){
                if(!css_grid_ident(s,i))return ASTER_INVALID;
                if(!b->list)continue;
                AsterStringView name=css_text(s,s->tokens[i].text);
                CssGridName entry={b->list->names.length,name.length,(int)b->count};
                if(!html_buffer_append(b->owner,&b->list->names,name.data,name.length))return ASTER_NOMEM;
                AsterStatus st=append_name(b->list,entry);
                if(st!=ASTER_OK)return st;
            }
            at=css_space(s,next,range.end);continue;
        }
        previous_names=false;saw_track=true;
        if(named(s,at,CSS_FUNCTION,"repeat")){
            if(repeated)return ASTER_INVALID;
            uint32_t end=token->match;
            uint32_t number=css_space(s,at+1,end);
            if(number==end || s->tokens[number].kind!=CSS_NUMBER || !(s->tokens[number].flags&CSS_INTEGER) || s->tokens[number].number<1)return ASTER_INVALID;
            uint32_t comma=css_space(s,number+1,end);
            if(comma==end || s->tokens[comma].kind!=CSS_COMMA)return ASTER_INVALID;
            size_t first=b->count,first_name=b->list?b->list->line_count:0;
            AsterStatus st=tracks(b,(CssRange){comma+1,end},true);
            if(st!=ASTER_OK)return st;
            size_t group=b->count-first,end_name=b->list?b->list->line_count:0;
            size_t copies=(size_t)fmin(TRACK_LIMIT,s->tokens[number].number);
            for(size_t i=1;i<copies && b->count<TRACK_LIMIT && group;++i){
                size_t size=group<TRACK_LIMIT-b->count?group:TRACK_LIMIT-b->count;
                if(b->list)for(size_t j=0;j<size;++j){
                    CssGridTrack *track=b->list->tracks+b->count+j;
                    *track=b->list->tracks[first+j];
                    css_numeric_retain(track->minimum.expression);css_numeric_retain(track->maximum.expression);
                }
                if(b->list)for(size_t k=first_name;k<end_name;++k){
                    CssGridName entry=b->list->lines[k];entry.line+=(int)(b->count-first);
                    if(entry.line>(int)TRACK_LIMIT)continue;
                    st=append_name(b->list,entry);if(st!=ASTER_OK)return st;
                }
                b->count+=size;
            }
        }else{
            CssGridTrack *track=b->list && b->count<TRACK_LIMIT?b->list->tracks+b->count:NULL;
            if(b->count<TRACK_LIMIT)++b->count;
            if(named(s,at,CSS_FUNCTION,"minmax")){
                uint32_t end=token->match,lo=css_space(s,at+1,end);
                if(lo==end)return ASTER_INVALID;
                uint32_t comma=css_space(s,css_skip(s,lo),end);
                if(comma==end || s->tokens[comma].kind!=CSS_COMMA)return ASTER_INVALID;
                uint32_t hi=css_space(s,comma+1,end);
                if(hi==end || css_space(s,css_skip(s,hi),end)!=end)return ASTER_INVALID;
                AsterStatus st=breadth(b,lo,false,track?&track->minimum:NULL);
                if(st==ASTER_OK)st=breadth(b,hi,true,track?&track->maximum:NULL);
                if(st!=ASTER_OK)return st;
            }else{
                AsterStatus st=breadth(b,at,true,track?&track->maximum:NULL);
                if(st!=ASTER_OK)return st;
                if(track && track->maximum.kind!=GRID_FLEX){
                    track->minimum=track->maximum;
                    css_numeric_retain(track->minimum.expression);
                }
            }
        }
        at=css_space(s,next,range.end);
    }
    return saw_track?ASTER_OK:ASTER_INVALID;
}
bool css_grid_tracks_valid(const CssSyntax *s,CssRange range)
{
    const CssNumericContext context={.font_size=16,.root_font_size=16,.viewport_width=800,.viewport_height=480,.percent_basis=100};
    Builder b={.syntax=s,.context=&context};
    return tracks(&b,range,false)==ASTER_OK;
}
void css_grid_tracks_release(CssGridTracks *list)
{
    if(!list || --list->references)return;
    for(size_t i=0;i<list->count;++i){
        css_numeric_release(list->tracks[i].minimum.expression);
        css_numeric_release(list->tracks[i].maximum.expression);
    }
    html_buffer_free(list->owner,&list->names);aster_free(list->owner,list->lines);
    html_buffer_free(list->owner,&list->serialization);aster_free(list->owner,list);
}
AsterStatus css_grid_tracks_compute(Aster *owner,const CssSyntax *s,CssRange range,const CssNumericContext *context,CssGridTracks **out)
{
    *out=NULL;
    if(css_grid_has_area_rows(s,range)){
        HtmlBuffer rows={0};CssSyntax projected={0};
        AsterStatus st=css_grid_track_text(owner,s,range,&rows);
        if(st==ASTER_OK)st=css_tokenize(owner,html_string(&rows),rows.length,false,&projected);
        if(st==ASTER_OK)st=css_grid_tracks_compute(owner,&projected,(CssRange){0,(uint32_t)projected.count-1},context,out);
        html_buffer_free(owner,&rows);css_syntax_destroy(&projected);return st;
    }
    Builder b={.owner=owner,.syntax=s,.context=context};
    AsterStatus st=tracks(&b,range,false);
    if(st!=ASTER_OK)return st;
    size_t size=sizeof(CssGridTracks)+b.count*sizeof(CssGridTrack);
    CssGridTracks *list=aster_allocate(owner,size);
    if(!list)return ASTER_NOMEM;
    memset(list,0,size);list->owner=owner;list->references=1;list->count=b.count;
    b.list=list;b.count=0;
    st=tracks(&b,range,false);
    if(st==ASTER_OK)st=css_serialize_tokens(owner,s,range,false,false,&list->serialization);
    if(st!=ASTER_OK){css_grid_tracks_release(list);return st;}
    *out=list;return ASTER_OK;
}
bool css_grid_line(const CssSyntax *s,CssRange range,const CssNumericContext *ctx,CssGridLine *line)
{
    *line=(CssGridLine){0};
    size_t parts=0,span_at=0;
    bool has_number=false;
    CssNumericContext fallback={.font_size=16,.root_font_size=16,.viewport_width=800,.viewport_height=480};
    for(uint32_t at=css_space(s,range.begin,range.end);at<range.end;at=css_space(s,css_skip(s,at),range.end)){
        const CssToken *t=s->tokens+at;
        ++parts;
        if(named(s,at,CSS_IDENT,"span") && !line->span){line->span=true;span_at=parts;}
        else if(!has_number && (t->kind==CSS_NUMBER || t->kind==CSS_FUNCTION)){
            double n=t->number;
            if(t->kind==CSS_FUNCTION){
                line->math=(CssRange){at,css_skip(s,at)};
                CssNumeric value;
                if(!css_numeric(s,line->math,CSS_NUMBER_VALUE,false,ctx?ctx:&fallback,&value))return false;
                n=floor(value.value+.5);
            }else if(!(t->flags&CSS_INTEGER) || !n)return false;
            line->number=(int)fmax(-(double)TRACK_LIMIT,fmin(TRACK_LIMIT,n));has_number=true;
        }else if(!line->name.length && css_grid_ident(s,at))line->name=css_text(s,t->text);
        else return false;
    }
    if(line->span && line->math.end && line->number<1)line->number=1;
    if(line->math.end && !line->number)line->number=1;
    return (has_number || line->name.length) && (!line->span || ((span_at==1 || span_at==parts) && line->number>=0));
}
AsterStatus css_grid_line_specified(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    if(r.end==r.begin+1 && named(s,r.begin,CSS_IDENT,"auto"))return html_buffer_append(a,out,"auto",4)?ASTER_OK:ASTER_NOMEM;
    CssGridLine line;
    if(!css_grid_line(s,r,NULL,&line))return ASTER_INVALID;
    if(line.span && !html_buffer_append(a,out,"span ",5))return ASTER_NOMEM;
    AsterStatus st=ASTER_OK;
    if(line.math.end)st=css_numeric_specified(a,s,line.math,CSS_NUMBER_VALUE,false,out);
    else if(line.number && !(line.number==1 && line.span && line.name.length))st=css_serialize_number(a,line.number,out);
    if(st!=ASTER_OK || !line.name.length)return st;
    if(out->length && out->data[out->length-1]!=' ' && !html_buffer_append(a,out," ",1))return ASTER_NOMEM;
    return css_serialize_identifier(a,line.name,out);
}
AsterStatus css_grid_flow_specified(Aster *a,const CssSyntax *s,CssRange r,HtmlBuffer *out)
{
    bool column=false,dense=false;
    for(uint32_t i=r.begin;i<r.end;++i){column|=named(s,i,CSS_IDENT,"column");dense|=named(s,i,CSS_IDENT,"dense");}
    const char *value=column?(dense?"column dense":"column"):(dense?"dense":"row");
    return html_buffer_append(a,out,value,strlen(value))?ASTER_OK:ASTER_NOMEM;
}
static bool breadth_equal(CssGridBreadth a,CssGridBreadth b)
{
    return a.kind==b.kind && a.amount==b.amount && (a.expression==b.expression || (a.expression && b.expression &&
            css_numeric_equal(a.expression,b.expression)));
}
bool css_grid_tracks_equal(const CssGridTracks *a,const CssGridTracks *b)
{
    if(a==b)return true;
    if(a->count!=b->count || a->serialization.length!=b->serialization.length ||
        memcmp(a->serialization.data,b->serialization.data,a->serialization.length))return false;
    for(size_t i=0;i<a->count;++i)if(!breadth_equal(a->tracks[i].minimum,b->tracks[i].minimum) ||
        !breadth_equal(a->tracks[i].maximum,b->tracks[i].maximum))return false;
    return true;
}
static bool omitted(const HtmlBuffer *value,const HtmlBuffer *source)
{
    const char *p=html_string(source);
    bool pure_ident=source->length && (p[0]=='-'?source->length>1 && !(p[1]>='0'&&p[1]<='9'):!(p[0]>='0'&&p[0]<='9')) &&
        !(source->length==4 && !memcmp(p,"auto",4)) && strncmp(p,"span ",5) && !strchr(p,'(');
    if(pure_ident)return source->length==value->length && !memcmp(p,html_string(value),value->length);
    return value->length==4 && !memcmp(html_string(value),"auto",4);
}
AsterStatus css_grid_join(Aster *a,const HtmlBuffer *parts,size_t count,HtmlBuffer *out)
{
    if(count==4 && omitted(parts+3,parts+1))--count;
    if(count==3 && omitted(parts+2,parts))--count;
    if(count==2 && omitted(parts+1,parts))--count;
    for(size_t i=0;i<count;++i){
        if(i && !html_buffer_append(a,out," / ",3))return ASTER_NOMEM;
        if(!html_buffer_append(a,out,parts[i].data,parts[i].length))return ASTER_NOMEM;
    }
    return ASTER_OK;
}
