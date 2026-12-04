/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "text_internal.h"
#include <math.h>
#include <float.h>
#include <limits.h>
#include "visibility.h"
#include "graphemebreak.h"
/* First grapheme whose end is strictly greater than offset. */
static size_t after(const TextCaretMap *m,uint32_t offset)
{
    size_t low=0,high=m->count;while(low<high){size_t middle=low+(high-low)/2;if(m->cells[middle].end<=offset)low=middle+1;else high=middle;}return low;
}
static AsterStatus valid(const AsterTextLayout *l)
{ return !l?ASTER_INVALID:!l->carets?ASTER_UNSUPPORTED:l->text->owner->closed?ASTER_CLOSED:ASTER_OK; }
AsterStatus aster_text_grapheme_boundary(const AsterTextLayout *l,uint32_t offset,bool next,uint32_t *out)
{
    AsterStatus s=valid(l);if(s!=ASTER_OK)return s;if(!out||offset>l->carets->length)return ASTER_INVALID;
    const TextCaretMap *m=l->carets;size_t i=after(m,offset);
    if(next)*out=i<m->count?m->cells[i].end:m->length;
    else *out=i<m->count&&offset>m->cells[i].begin?m->cells[i].begin:i?m->cells[i-1].begin:0;
    return ASTER_OK;
}
static void caret(const AsterTextLayout *l,const TextCaretCell *c,bool trailing,AsterTextCaret *out)
{
    const AsterTextLine *line=&l->lines[c->line];*out=(AsterTextCaret){trailing?c->trailing:c->leading,line->top,line->height,c->line};
}
AsterStatus aster_text_caret(const AsterTextLayout *l,AsterTextPosition p,AsterTextCaret *out)
{
    AsterStatus s=valid(l);if(s!=ASTER_OK)return s;
    if(!out||p.offset>l->carets->length||(p.affinity!=ASTER_TEXT_UPSTREAM&&p.affinity!=ASTER_TEXT_DOWNSTREAM))return ASTER_INVALID;
    const TextCaretMap *m=l->carets;size_t i=after(m,p.offset);bool downstream=p.affinity==ASTER_TEXT_DOWNSTREAM;
    if(i<m->count&&m->cells[i].begin<p.offset){const TextCaretCell *c=&m->cells[i];if(c->line!=UINT32_MAX){caret(l,c,downstream,out);return ASTER_OK;}p.offset=downstream?c->end:c->begin;i=after(m,p.offset);}
    if(!downstream&&i&&m->cells[i-1].end==p.offset&&m->cells[i-1].line!=UINT32_MAX){caret(l,&m->cells[i-1],true,out);return ASTER_OK;}
    if(i<m->count&&m->cells[i].begin==p.offset&&m->cells[i].line!=UINT32_MAX){caret(l,&m->cells[i],false,out);return ASTER_OK;}
    if(i&&m->cells[i-1].end==p.offset&&m->cells[i-1].line!=UINT32_MAX){caret(l,&m->cells[i-1],true,out);return ASTER_OK;}
    /* Empty lines and hard separators have no rendered grapheme. Their line
     * anchors remain usable without inventing a selectable newline width. */
    for(size_t j=0;j<l->metrics.lines;++j){const AsterTextLine *line=&l->lines[j];
        if(p.offset<=line->end||j+1==l->metrics.lines){*out=(AsterTextCaret){line->x,line->top,line->height,j};return ASTER_OK;}}
    return ASTER_NOT_FOUND;
}
typedef struct {float distance,x;unsigned rank;} HitEdge;
static void consider(float x,float candidate,uint32_t offset,AsterTextAffinity affinity,unsigned rank,HitEdge *best,AsterTextPosition *out)
{
    float distance=fabsf(x-candidate);
    /* Adjacent embedding runs can share a physical edge while naming distinct
     * logical positions. Prefer the paragraph writing direction at a shared
     * edge, including the end of LTR digits embedded in an RTL run. */
    if(distance<best->distance || (candidate==best->x && rank<best->rank)){
        *best=(HitEdge){distance,candidate,rank};*out=(AsterTextPosition){offset,affinity};
    }
}
static AsterStatus hit_test(const AsterTextLayout *l,float x,float y,bool primary,AsterTextPosition *out)
{
    AsterStatus s=valid(l);if(s!=ASTER_OK)return s;if(!out||!isfinite(x)||!isfinite(y))return ASTER_INVALID;
    if(!l->metrics.lines)return ASTER_NOT_FOUND;size_t line=0;float vertical=FLT_MAX;
    for(size_t i=0;i<l->metrics.lines;++i){const AsterTextLine *r=&l->lines[i];float d=y<r->top?r->top-y:y>r->top+r->height?y-r->top-r->height:0;
        if(d<vertical || (!d&&y>=r->top)){vertical=d;line=i;}if(y>=r->top&&y<r->top+r->height)break;}
    const AsterTextLine *r=&l->lines[line];*out=(AsterTextPosition){r->begin,ASTER_TEXT_DOWNSTREAM};HitEdge edge={FLT_MAX,0,UINT_MAX};
    for(size_t i=after(l->carets,r->begin);i<l->carets->count&&l->carets->cells[i].begin<r->end;++i){const TextCaretCell *c=&l->carets->cells[i];
        if(c->line!=line)continue;
        unsigned rank=primary?c->level+(((c->level&1)!=c->paragraph_rtl)?256u:0u):0;
        consider(x,c->leading,c->begin,ASTER_TEXT_DOWNSTREAM,rank,&edge,out);
        consider(x,c->trailing,c->end,ASTER_TEXT_UPSTREAM,rank,&edge,out);}
    return ASTER_OK;
}
AsterStatus aster_text_hit_test(const AsterTextLayout *l,float x,float y,AsterTextPosition *out)
{ return hit_test(l,x,y,false,out); }
AsterStatus text_document_hit_test(const AsterTextLayout *l,float x,float y,AsterTextPosition *out)
{ return hit_test(l,x,y,true,out); }
AsterStatus aster_text_selection(const AsterTextLayout *l,uint32_t begin,uint32_t end,AsterTextSelectionVisitor visit,void *context)
{
    AsterStatus s=valid(l);if(s!=ASTER_OK)return s;if(!visit||begin>end||end>l->carets->length)return ASTER_INVALID;if(begin==end)return ASTER_OK;
    AsterTextSelectionRect pending={0};bool have=false;
    for(size_t i=after(l->carets,begin);i<l->carets->count&&l->carets->cells[i].begin<end;++i){const TextCaretCell *c=&l->carets->cells[i];if(c->line==UINT32_MAX)continue;
        const AsterTextLine *line=&l->lines[c->line];float x=fminf(c->leading,c->trailing),right=fmaxf(c->leading,c->trailing);if(right<=x)continue;
        if(have&&pending.line==c->line&&x<=pending.x+pending.width+.001f&&right>=pending.x-.001f){float last=fmaxf(right,pending.x+pending.width);pending.x=fminf(x,pending.x);pending.width=last-pending.x;}
        else {if(have&&!visit(context,&pending))return ASTER_OK;pending=(AsterTextSelectionRect){x,line->top,right-x,line->height,c->line};have=true;}
    }
    if(have)visit(context,&pending);return ASTER_OK;
}

AsterStatus aster_text_graphemes(AsterText *t,const char *text,size_t length,AsterTextGraphemeVisitor visit,void *context)
{
    if(!t||(!text&&length)||!visit)return ASTER_INVALID;
    if(t->owner->closed)return ASTER_CLOSED;if(length>UINT32_MAX)return ASTER_LIMIT;
    /* libunibreak expects valid scalar UTF-8. Reject malformed input before its
     * decoder can stop early and leave an incomplete range map. */
    for(size_t i=0;i<length;){unsigned char first=(unsigned char)text[i++];if(first<128)continue;
        unsigned count=first>=0xc2&&first<=0xdf?1:first>=0xe0&&first<=0xef?2:first>=0xf0&&first<=0xf4?3:0;
        if(!count||count>length-i)return ASTER_INVALID;uint32_t cp=first&((1u<<(6-count))-1);
        for(unsigned j=0;j<count;++j){unsigned char next=(unsigned char)text[i++];if((next&0xc0)!=0x80)return ASTER_INVALID;cp=(cp<<6)|(next&63);}
        if(cp<(count==1?0x80u:count==2?0x800u:0x10000u)||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return ASTER_INVALID;
    }
    if(!length)return ASTER_OK;Aster *owner=t->owner;char *breaks=aster_allocate(owner,length);if(!breaks)return ASTER_NOMEM;
    set_graphemebreaks_utf8((const utf8_t *)text,length,NULL,breaks);
    ++owner->callback_depth;AsterStatus status=ASTER_OK;uint32_t begin=0;
    for(size_t i=0;i<length&&status==ASTER_OK&&!owner->closed;++i)if(breaks[i]==GRAPHEMEBREAK_BREAK){status=visit(context,begin,(uint32_t)i+1);begin=(uint32_t)i+1;}
    if(status==ASTER_OK&&!owner->closed&&begin<length)status=visit(context,begin,(uint32_t)length);
    aster_free(owner,breaks);--owner->callback_depth;
    if(owner->closed){aster_close(owner);return ASTER_CLOSED;}return status;
}
