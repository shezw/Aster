/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "block_internal.h"
#include "capabilities.h"
static void release(CssValueArena *arena)
{ if (arena && --arena->references==0) { css_syntax_destroy(&arena->syntax); aster_free(arena->owner,arena); } }
static AsterStatus arena_create(Aster *owner,AsterStringView text,CssValueArena **out)
{
    *out=NULL; CssValueArena *arena=aster_allocate(owner,sizeof(*arena)); if (!arena) return ASTER_NOMEM;
    *arena=(CssValueArena){.owner=owner,.references=1}; AsterStatus status=css_tokenize(owner,text.data,text.length,false,&arena->syntax);
    if (status!=ASTER_OK) { release(arena); return status; }
    *out=arena; return ASTER_OK;
}
size_t css_block_length(const CssDeclarationBlock *b) { return b ? b->count : 0; }
AsterStringView css_block_item(const CssDeclarationBlock *b,size_t at)
{
    if (!b || at>=b->count) return (AsterStringView){"",0};
    const CssBlockEntry *entry=&b->entries[at]; CssProperty p=entry->assignment.property;
    if (p==CSS_CUSTOM_PROPERTY) return css_text(&entry->arena->syntax,entry->custom_name);
    const char *name=css_property_name(p); return (AsterStringView){name,strlen(name)};
}
size_t css_block_find(const CssDeclarationBlock *b,CssProperty p,AsterStringView name)
{
    for (size_t i=0;i<b->count;++i) if (b->entries[i].assignment.property==p) {
        if (p!=CSS_CUSTOM_PROPERTY) return i;
        AsterStringView existing=css_block_item(b,i); if (name.length==existing.length && !memcmp(name.data,existing.data,name.length)) return i;
    }
    return SIZE_MAX;
}
static bool later_mapped_property(const CssDeclarationBlock *b,size_t index,CssProperty name)
{
    for(size_t i=index+1;i<b->count;++i)
        if(css_mapping_conflict(name,b->entries[i].assignment.property))return true;
    return false;
}
static AsterStatus reserve(CssDeclarationBlock *b,size_t count)
{
    if (count<=b->capacity) return ASTER_OK;
    size_t cap=b->capacity ? b->capacity : 8;
    while (cap<count) { if (cap>SIZE_MAX/2) return ASTER_LIMIT; cap*=2; }
    if (cap>SIZE_MAX/sizeof(*b->entries)) return ASTER_LIMIT;
    CssBlockEntry *entries=aster_reallocate(b->owner,b->entries,cap*sizeof(*entries)); if (!entries) return ASTER_NOMEM;
    b->entries=entries; b->capacity=cap; return ASTER_OK;
}
static bool same_bytes(const char *left,size_t left_size,const char *right,size_t right_size)
{
    return left_size==right_size && (!left_size || !memcmp(left,right,left_size));
}
/* Compare the specified component values. Numeric spelling is immaterial for
 * a typed, single dimension. Custom properties retain their author text. */
static bool same_range(const CssSyntax *a,CssRange left,const CssSyntax *b,CssRange right)
{
    if(left.begin==left.end || right.begin==right.end)
        return left.begin==left.end && right.begin==right.end;
    const CssToken *x=&a->tokens[left.begin],*y=&b->tokens[right.begin];
    if(left.end==left.begin+1 && right.end==right.begin+1 &&
       x->kind==CSS_DIMENSION && y->kind==CSS_DIMENSION && x->number==y->number){
        AsterStringView xunit=css_text(a,x->text),yunit=css_text(b,y->text);
        return same_bytes(xunit.data,xunit.length,yunit.data,yunit.length);
    }
    return same_bytes(html_string(&a->input)+x->start,a->tokens[left.end-1].end-x->start,
                      html_string(&b->input)+y->start,b->tokens[right.end-1].end-y->start);
}
static bool same_assignment(const CssBlockEntry *old,const CssSyntax *s,const CssAssignment *next,
                            CssSpan raw,bool important)
{
    const CssAssignment *prev=&old->assignment;
    const CssSyntax *prior=&old->arena->syntax;
    if(old->important!=important || prev->source!=next->source || prev->pending!=next->pending)
        return false;
    if(next->property==CSS_CUSTOM_PROPERTY)
        return same_bytes(html_string(&prior->input)+old->raw_custom.offset,old->raw_custom.length,
                          html_string(&s->input)+raw.offset,raw.length);
    if(prev->literal || next->literal)
        return prev->literal && next->literal && !strcmp(prev->literal,next->literal);
    return same_range(prior,prev->value,s,next->value) && same_range(prior,prev->second,s,next->second);
}
static AsterStatus assign_prop(CssDeclarationBlock *b,CssValueArena *arena,CssProperty property,CssSpan name,CssRange value,bool important,bool parsing,bool *changed)
{
    CssSyntax *s=&arena->syntax; AsterStringView key=property==CSS_CUSTOM_PROPERTY?css_text(s,name):(AsterStringView){"",0}; CssExpansion expansion={0};
    CssSpan raw={0};
    if (property==CSS_CUSTOM_PROPERTY) {
        if (!css_variable_value(s,value,NULL)) return ASTER_OK;
        size_t begin=0,end=s->input.length;
        if (parsing) {
            uint32_t before=value.begin,after=value.end;
            while (before && s->tokens[before-1].kind==CSS_SPACE) --before;
            if (before && s->tokens[before-1].kind==CSS_COLON) begin=s->tokens[before-1].end;
            while (after<s->count-1 && s->tokens[after].kind==CSS_SPACE) ++after;
            end=s->tokens[after].start;
        }
        while (begin<end && html_space((unsigned char)s->input.data[begin])) ++begin;
        while (end>begin && html_space((unsigned char)s->input.data[end-1])) --end;
        raw=(CssSpan){(uint32_t)begin,(uint32_t)(end-begin)};
        value.begin=css_space(s,value.begin,value.end);
        while (value.end>value.begin && s->tokens[value.end-1].kind==CSS_SPACE) --value.end;
        expansion.entries[0]=(CssAssignment){.property=property,.source=property,.value=value}; expansion.count=1;
    } else if (!css_expand(property,s,value,&expansion) || !css_expansion_supported(s,&expansion)) return ASTER_OK;
    if (property==CSS_ALL) {
        size_t write=0;
        for (size_t i=0;i<expansion.count;++i) if (css_property_supported(expansion.entries[i].property)) expansion.entries[write++]=expansion.entries[i];
        expansion.count=write;
    }
    size_t indexes[CSS_LONGHAND_COUNT],needed=b->count;
    bool unchanged=!parsing;
    for(size_t i=0;i<expansion.count;++i){
        const CssAssignment *next=&expansion.entries[i];
        size_t at=indexes[i]=css_block_find(b,next->property,key);
        if(at==SIZE_MAX){++needed;unchanged=false;}
        else if(unchanged && (later_mapped_property(b,at,next->property) ||
                !same_assignment(&b->entries[at],s,next,raw,important)))unchanged=false;
    }
    /* Keep a shorthand atomic. Its pending-substitution entries must share
     * an arena when one of its constituent declarations really changes. */
    if(unchanged)return ASTER_OK;
    AsterStatus status=reserve(b,needed); if (status!=ASTER_OK) return status;
    /* No allocation follows reservation, so replacement is atomic on OOM. */
    bool moved=false;
    for (size_t i=0;i<expansion.count;++i) {
        CssProperty prop=expansion.entries[i].property;
        size_t index=moved ? css_block_find(b,prop,key) : indexes[i];
        if (index==SIZE_MAX) { index=b->count++; b->entries[index]=(CssBlockEntry){0}; }
        else if (parsing && b->entries[index].important && !important) continue;
        else if (index+1<b->count && (parsing || later_mapped_property(b,index,prop))) {
            CssBlockEntry old=b->entries[index];
            memmove(b->entries+index,b->entries+index+1,(b->count-index-1)*sizeof(*b->entries));
            index=b->count-1; b->entries[index]=old; moved=true;
        }
        release(b->entries[index].arena); ++arena->references;
        b->entries[index]=(CssBlockEntry){.arena=arena,.assignment=expansion.entries[i],.custom_name=name,.raw_custom=raw,.important=important};
        if (changed) *changed=true;
    }
    return ASTER_OK;
}
static AsterStatus assign(CssDeclarationBlock *b,CssValueArena *arena,CssSpan name,CssRange value,bool important,bool parsing,bool *changed)
{
    CssProperty property=css_property_find(css_text(&arena->syntax,name));
    return assign_prop(b,arena,property,name,value,important,parsing,changed);
}
AsterStatus css_block_parse(Aster *owner,const char *text,size_t length,CssDeclarationBlock **out)
{
    if (out) *out=NULL;
    if (!owner || !out || (!text && length)) return ASTER_INVALID;
    CssDeclarationBlock *b=aster_allocate(owner,sizeof(*b)); if (!b) return ASTER_NOMEM;
    *b=(CssDeclarationBlock){.owner=owner}; CssValueArena *arena=NULL;
    AsterStatus status=arena_create(owner,(AsterStringView){text,length},&arena);
    if (status==ASTER_OK) {
        /* CSSOM's specified order: last winning normal declarations, followed
         * by last winning important declarations. API setters keep their slot. */
        for (unsigned important=0;important<2 && status==ASTER_OK;++important) {
            CssRange range={0,(uint32_t)arena->syntax.count-1}; CssItem item;
            while (status==ASTER_OK && css_next_item(&arena->syntax,&range,CSS_DECLARATIONS,&item))
                if (item.kind==CSS_DECLARATION && item.important==(important!=0))
                    status=assign(b,arena,item.name,item.prelude,item.important,true,NULL);
        }
    }
    release(arena);
    if (status!=ASTER_OK) { css_block_destroy(b); return status; }
    *out=b; return ASTER_OK;
}
AsterStatus css_block_clone(const CssDeclarationBlock *source,CssDeclarationBlock **out)
{
    if (out) *out=NULL;
    if (!source || !out) return ASTER_INVALID;
    CssDeclarationBlock *b=aster_allocate(source->owner,sizeof(*b)); if (!b) return ASTER_NOMEM;
    *b=(CssDeclarationBlock){.owner=source->owner}; AsterStatus status=reserve(b,source->count);
    if (status!=ASTER_OK) { css_block_destroy(b); return status; }
    for (size_t i=0;i<source->count;++i) { b->entries[b->count++]=source->entries[i]; ++b->entries[i].arena->references; }
    *out=b; return ASTER_OK;
}
void css_block_destroy(CssDeclarationBlock *b)
{
    if (!b) return;
    for (size_t i=0;i<b->count;++i) release(b->entries[i].arena);
    aster_free(b->owner,b->entries); aster_free(b->owner,b);
}
bool css_block_remove_prop(CssDeclarationBlock *b,CssProperty p,AsterStringView name)
{
    if (!b || p==CSS_UNKNOWN_PROPERTY) return false;
    CssProperty properties[CSS_LONGHAND_COUNT]; size_t count=css_supported_longhands(p,properties),write=0; bool changed=false;
    if (p==CSS_CUSTOM_PROPERTY) { properties[0]=p; count=1; }
    for (size_t i=0;i<b->count;++i) {
        bool remove=false;
        for (size_t n=0;n<count;++n) if (b->entries[i].assignment.property==properties[n]) {
            AsterStringView existing=p==CSS_CUSTOM_PROPERTY ? css_block_item(b,i) : (AsterStringView){"",0};
            remove=p!=CSS_CUSTOM_PROPERTY || (existing.length==name.length && !memcmp(existing.data,name.data,name.length)); break;
        }
        if (remove) { release(b->entries[i].arena); changed=true; } else b->entries[write++]=b->entries[i];
    }
    b->count=write; return changed;
}
bool css_block_remove(CssDeclarationBlock *b,AsterStringView name)
{
    if (!b) return false;
    return css_block_remove_prop(b,css_property_find(name),name);
}
AsterStatus css_block_set_prop(CssDeclarationBlock *b,CssProperty p,AsterStringView name,AsterStringView value,bool important,bool *changed)
{
    if (changed) *changed=false;
    if (!b || (!name.data && name.length) || (!value.data && value.length)) return ASTER_INVALID;
    if (p==CSS_UNKNOWN_PROPERTY) return ASTER_OK;
    if (!value.length) { bool removed=css_block_remove_prop(b,p,name); if (changed) *changed=removed; return ASTER_OK; }
    CssValueArena *arena; AsterStatus status=arena_create(b->owner,value,&arena); if (status!=ASTER_OK) return status;
    CssSpan key={0,0};
    if (p==CSS_CUSTOM_PROPERTY) {
        key=(CssSpan){(uint32_t)arena->syntax.strings.length,(uint32_t)name.length};
        if (name.length>UINT32_MAX-arena->syntax.strings.length) status=ASTER_LIMIT;
        else if (!html_buffer_append(b->owner,&arena->syntax.strings,name.data,name.length)) status=ASTER_NOMEM;
    }
    if (status==ASTER_OK) status=assign_prop(b,arena,p,key,(CssRange){0,(uint32_t)arena->syntax.count-1},important,false,changed);
    release(arena); return status;
}
AsterStatus css_block_set(CssDeclarationBlock *b,AsterStringView name,AsterStringView value,bool important,bool *changed)
{
    if (changed) *changed=false;
    if (!b || (!name.data && name.length) || (!value.data && value.length)) return ASTER_INVALID;
    return css_block_set_prop(b,css_property_find(name),name,value,important,changed);
}
bool css_block_priority(const CssDeclarationBlock *b,AsterStringView name)
{
    if (!b) return false;
    CssProperty p=css_property_find(name),properties[CSS_LONGHAND_COUNT]; size_t count=css_supported_longhands(p,properties);
    if (p==CSS_CUSTOM_PROPERTY) { properties[0]=p; count=1; }
    if (!count) return false;
    for (size_t i=0;i<count;++i) { size_t index=css_block_find(b,properties[i],name); if (index==SIZE_MAX || !b->entries[index].important) return false; }
    return true;
}
AsterStatus css_block_apply(const CssDeclarationBlock *b,CssCascade *cascade,CssOrigin origin,uint64_t specificity,bool inline_style)
{
    if (!b || !cascade) return ASTER_INVALID;
    for (size_t i=0;i<b->count;++i) {
        const CssBlockEntry *entry=&b->entries[i];
        AsterStatus status=css_cascade_offer(cascade,origin,&entry->arena->syntax,&entry->assignment,css_block_item(b,i),entry->important,specificity,inline_style);
        if (status!=ASTER_OK) return status;
    }
    return ASTER_OK;
}
