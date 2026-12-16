/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "sheet.h"
#include "invalidation.h"
#include "supports.h"
#include "layers.h"
#include "selector_internal.h"
static AsterStatus reserve(Aster *a,void *old,size_t count,size_t *capacity,size_t size,void **out)
{
    *out=old; if (count<*capacity) return ASTER_OK;
    size_t cap=*capacity ? *capacity*2 : 8;
    if (cap>UINT32_MAX/size) return ASTER_LIMIT;
    void *next=aster_reallocate(a,old,cap*size); if (!next) return ASTER_NOMEM;
    *out=next; *capacity=cap; return ASTER_OK;
}
void css_sheet_classify_box_shadow(const CssSyntax *syntax,CssRange value,CssRule *rule)
{
    rule->has_box_shadow=1;
    bool has_layer=false,layer_inset=false,layer_none=false;
    uint32_t depth=0;
    for(uint32_t t=value.begin;t<=value.end && t<syntax->count;++t){
        if(t==value.end){
            if(has_layer && !layer_none){
                if(layer_inset)rule->has_inset_shadow=1;
                else rule->has_outset_shadow=1;
            }
            return;
        }
        const CssToken *tok=&syntax->tokens[t];
        if(tok->kind==CSS_FUNCTION && css_equal(syntax,tok->text,"var",true)){
            rule->has_inset_shadow=1;rule->has_outset_shadow=1;return;
        }
        if(tok->kind==CSS_FUNCTION || tok->kind==CSS_OPEN_PAREN ||
           tok->kind==CSS_OPEN_SQUARE || tok->kind==CSS_OPEN_CURLY){
            if(!depth){has_layer=true;layer_none=false;}
            ++depth;
            continue;
        }
        if(tok->kind==CSS_CLOSE_PAREN || tok->kind==CSS_CLOSE_SQUARE ||
           tok->kind==CSS_CLOSE_CURLY){
            if(depth)--depth;
            continue;
        }
        if(depth)continue;
        if(tok->kind==CSS_COMMA){
            if(has_layer && !layer_none){
                if(layer_inset)rule->has_inset_shadow=1;
                else rule->has_outset_shadow=1;
            }
            has_layer=false;layer_inset=false;layer_none=false;
            continue;
        }
        if(tok->kind==CSS_SPACE)continue;
        if(tok->kind==CSS_IDENT && css_equal(syntax,tok->text,"inset",true))layer_inset=true;
        else if(!has_layer && tok->kind==CSS_IDENT &&
                (css_equal(syntax,tok->text,"none",true) || css_equal(syntax,tok->text,"initial",true) ||
                 css_equal(syntax,tok->text,"unset",true) || css_equal(syntax,tok->text,"revert",true)))
            layer_none=true;
        else layer_none=false;
        has_layer=true;
    }
    if(has_layer && !layer_none){
        if(layer_inset)rule->has_inset_shadow=1;
        else rule->has_outset_shadow=1;
    }
}
static AsterStatus append_declaration(CssSheet *sheet,uint32_t rule,const CssItem *item)
{
    void *array; AsterStatus status=reserve(sheet->owner,sheet->declarations,sheet->declaration_count,
        &sheet->declaration_capacity,sizeof(*sheet->declarations),&array);
    if (status!=ASTER_OK) return status;
    sheet->declarations=array;
    sheet->declarations[sheet->declaration_count++]=(CssDeclaration){.name=item->name,.value=item->prelude,.important=item->important};
    ++sheet->rules[rule].declaration_count;
    if(sheet->rules[rule].kind==CSS_KEYFRAME_RULE){
        AsterStringView dname=css_text(&sheet->syntax,item->name);
        if(dname.length>=2 && dname.data[0]=='-' && dname.data[1]=='-')sheet->has_custom_keyframes=true;
    }
    if(css_equal(&sheet->syntax,item->name,"content",true)){
        for(uint32_t t=item->prelude.begin;t<item->prelude.end;++t){
            const CssToken *tok=&sheet->syntax.tokens[t];
            if(tok->kind==CSS_FUNCTION && css_equal(&sheet->syntax,tok->text,"attr",true)){
                sheet->observed_attributes=UINT64_MAX;break;
            }
        }
    }
    if(!css_equal(&sheet->syntax,item->name,"background-color",true) &&
       !css_equal(&sheet->syntax,item->name,"transform",true) &&
       !css_equal(&sheet->syntax,item->name,"transition-duration",true))sheet->rules[rule].local_effect_only=false;
    if(css_equal(&sheet->syntax,item->name,"background-color",true) ||
       css_equal(&sheet->syntax,item->name,"background",true))sheet->rules[rule].has_bg_color=1;
    if(css_equal(&sheet->syntax,item->name,"box-shadow",true))
        css_sheet_classify_box_shadow(&sheet->syntax,item->prelude,&sheet->rules[rule]);
    return ASTER_OK;
}
static AsterStatus declarations(CssSheet *sheet,CssRange range,uint32_t rule,CssParseMode mode)
{
    CssItem item; sheet->rules[rule].first_declaration=(uint32_t)sheet->declaration_count;
    sheet->rules[rule].local_effect_only=true;
    sheet->rules[rule].has_bg_color=0;
    sheet->rules[rule].has_box_shadow=0;
    sheet->rules[rule].has_inset_shadow=0;
    sheet->rules[rule].has_outset_shadow=0;
    while (css_next_item(&sheet->syntax,&range,mode,&item)) {
        if (item.kind!=CSS_DECLARATION) continue;
        AsterStatus status=append_declaration(sheet,rule,&item);
        if (status!=ASTER_OK) return status;
    }
    return ASTER_OK;
}
static void record_selector_flags(CssSheet *sheet,const AsterSelector *selector)
{
    sheet->relational_attributes |= selector->relational_attributes;
    sheet->observed_attributes |= selector->observed_attributes;
    if(selector->pseudo_mask & (1u<<CSS_PSEUDO_SELECTION))
        sheet->selection_states |= selector->related_states;
    sheet->style_attribute_siblings |= selector->style_attribute_siblings;
    sheet->sibling_selectors |= selector->sibling_dependency;
    sheet->has_parts |= selector->has_parts;
    sheet->pseudo_mask |= selector->pseudo_mask;
}
static bool selector_has_host(AsterStringView s)
{
    for(size_t i=0;i+5<=s.length;++i){
        if(s.data[i]==':' &&
           (s.data[i+1]=='h'||s.data[i+1]=='H') &&
           (s.data[i+2]=='o'||s.data[i+2]=='O') &&
           (s.data[i+3]=='s'||s.data[i+3]=='S') &&
           (s.data[i+4]=='t'||s.data[i+4]=='T'))return true;
    }
    return false;
}
static void analyze_parent_selector(AsterStringView s,bool *has_comma,bool *has_combinator)
{
    *has_comma=false;*has_combinator=false;
    unsigned depth=0;char quote=0;
    size_t start=0,end=s.length;
    while(start<end && (s.data[start]==' '||s.data[start]=='\t'||s.data[start]=='\n'||s.data[start]=='\r'||s.data[start]=='\f'))++start;
    while(end>start && (s.data[end-1]==' '||s.data[end-1]=='\t'||s.data[end-1]=='\n'||s.data[end-1]=='\r'||s.data[end-1]=='\f'))--end;
    for(size_t i=start;i<end;++i){
        char c=s.data[i];
        if(quote){if(c=='\\'&&i+1<end){++i;continue;}if(c==quote)quote=0;continue;}
        if(c=='\\'&&i+1<end){++i;continue;}
        if(c=='"'||c=='\''){quote=c;continue;}
        if(c=='('||c=='[')++depth;
        else if((c==')'||c==']') && depth)--depth;
        else if(!depth){
            if(c==',')*has_comma=true;
            else if(c==' '||c=='\t'||c=='\n'||c=='\r'||c=='\f'||c=='>'||c=='+'||c=='~')*has_combinator=true;
        }
    }
}
static AsterStatus append_branch_substituted(Aster *owner,const CssSyntax *syntax,CssRange branch,
    AsterStringView replacement,bool wrap_is,bool has_amp,HtmlBuffer *out)
{
    if(!has_amp){
        if(wrap_is && !html_buffer_append(owner,out,":is(",4))return ASTER_NOMEM;
        if(!html_buffer_append(owner,out,replacement.data,replacement.length))return ASTER_NOMEM;
        if(wrap_is && !html_buffer_append(owner,out,")",1))return ASTER_NOMEM;
        if(!html_buffer_append(owner,out," ",1))return ASTER_NOMEM;
        uint32_t bs=syntax->tokens[branch.begin].start,be=syntax->tokens[branch.end].start;
        return html_buffer_append(owner,out,syntax->input.data+bs,be-bs)?ASTER_OK:ASTER_NOMEM;
    }
    uint32_t cursor=syntax->tokens[branch.begin].start,end_byte=syntax->tokens[branch.end].start;
    for(uint32_t t=branch.begin;t<branch.end;++t){
        const CssToken *tok=&syntax->tokens[t];
        if(tok->kind==CSS_DELIM && css_equal(syntax,tok->text,"&",false)){
            if(tok->start>cursor && !html_buffer_append(owner,out,syntax->input.data+cursor,tok->start-cursor))return ASTER_NOMEM;
            if(wrap_is && !html_buffer_append(owner,out,":is(",4))return ASTER_NOMEM;
            if(!html_buffer_append(owner,out,replacement.data,replacement.length))return ASTER_NOMEM;
            if(wrap_is && !html_buffer_append(owner,out,")",1))return ASTER_NOMEM;
            cursor=syntax->tokens[t+1].start;
        }
    }
    if(end_byte>cursor && !html_buffer_append(owner,out,syntax->input.data+cursor,end_byte-cursor))return ASTER_NOMEM;
    return ASTER_OK;
}
static AsterStringView trim_selector(AsterStringView s)
{
    size_t start=0,end=s.length;
    while(start<end && (s.data[start]==' '||s.data[start]=='\t'||s.data[start]=='\n'||s.data[start]=='\r'||s.data[start]=='\f'))++start;
    while(end>start && (s.data[end-1]==' '||s.data[end-1]=='\t'||s.data[end-1]=='\n'||s.data[end-1]=='\r'||s.data[end-1]=='\f'))--end;
    return (AsterStringView){s.data+start,end-start};
}
static AsterStatus expand_nested_selector(Aster *owner,AsterStringView parent_sel,const CssSyntax *syntax,CssRange child,HtmlBuffer *out)
{
    parent_sel=trim_selector(parent_sel);
    if(!parent_sel.length)return ASTER_INVALID;
    bool has_comma=false,has_comb=false,has_host=selector_has_host(parent_sel);
    analyze_parent_selector(parent_sel,&has_comma,&has_comb);
    size_t emitted=0;
    uint32_t begin=child.begin;
    while(begin<child.end){
        uint32_t end=begin;
        while(end<child.end && syntax->tokens[end].kind!=CSS_COMMA)end=css_skip(syntax,end);
        if(end>child.end)end=child.end;
        uint32_t b=css_space(syntax,begin,end),e=end;
        while(e>b && syntax->tokens[e-1].kind==CSS_SPACE)--e;
        if(b==e)return ASTER_INVALID;
        bool has_amp=false;
        for(uint32_t t=b;t<e;++t)
            if(syntax->tokens[t].kind==CSS_DELIM && css_equal(syntax,syntax->tokens[t].text,"&",false)){has_amp=true;break;}
        bool starts_amp=syntax->tokens[b].kind==CSS_DELIM && css_equal(syntax,syntax->tokens[b].text,"&",false);
        if(has_host && has_comma){
            size_t p=0;unsigned depth=0;char quote=0;
            for(size_t i=0;i<=parent_sel.length;++i){
                char c=i<parent_sel.length?parent_sel.data[i]:',';
                if(i<parent_sel.length && quote){if(c=='\\'&&i+1<parent_sel.length){++i;continue;}if(c==quote)quote=0;continue;}
                if(i<parent_sel.length && c=='\\'&&i+1<parent_sel.length){++i;continue;}
                if(i<parent_sel.length && (c=='"'||c=='\'')){quote=c;continue;}
                if(i<parent_sel.length && (c=='('||c=='['))++depth;
                else if(i<parent_sel.length && (c==')'||c==']') && depth)--depth;
                else if(!depth && c==','){
                    size_t ps=p,pe=i;
                    while(ps<pe && (parent_sel.data[ps]==' '||parent_sel.data[ps]=='\t'||parent_sel.data[ps]=='\n'||parent_sel.data[ps]=='\r'))++ps;
                    while(pe>ps && (parent_sel.data[pe-1]==' '||parent_sel.data[pe-1]=='\t'||parent_sel.data[pe-1]=='\n'||parent_sel.data[pe-1]=='\r'))--pe;
                    if(ps<pe){
                        if(emitted++ && !html_buffer_append(owner,out,", ",2))return ASTER_NOMEM;
                        AsterStatus st=append_branch_substituted(owner,syntax,(CssRange){b,e},(AsterStringView){parent_sel.data+ps,pe-ps},false,has_amp,out);
                        if(st!=ASTER_OK)return st;
                    }
                    p=i+1;
                }
            }
        }else{
            bool wrap_is=!has_host && (has_comma || (has_comb && has_amp && !starts_amp));
            if(emitted++ && !html_buffer_append(owner,out,", ",2))return ASTER_NOMEM;
            AsterStatus st=append_branch_substituted(owner,syntax,(CssRange){b,e},parent_sel,wrap_is,has_amp,out);
            if(st!=ASTER_OK)return st;
        }
        if(end==child.end)break;
        begin=end+1;
    }
    return emitted?ASTER_OK:ASTER_INVALID;
}
static AsterStatus push_style_rule(CssSheet *sheet,uint32_t group_parent,CssRange prelude,AsterStringView source,uint32_t *out_index)
{
    *out_index=UINT32_MAX;
    CssRule rule={.kind=CSS_STYLE_RULE,.parent=group_parent,.prelude=prelude};
    AsterStatus status=aster_selector_compile(sheet->owner,source.data,source.length,&rule.selector);
    if(status==ASTER_INVALID)return ASTER_OK;
    if(status!=ASTER_OK)return status;
    record_selector_flags(sheet,rule.selector);
    void *array; status=reserve(sheet->owner,sheet->rules,sheet->rule_count,
        &sheet->rule_capacity,sizeof(*sheet->rules),&array);
    if(status!=ASTER_OK){aster_selector_destroy(rule.selector);return status;}
    sheet->rules=array;
    uint32_t index=(uint32_t)sheet->rule_count;
    rule.first_declaration=(uint32_t)sheet->declaration_count;
    rule.local_effect_only=true;
    sheet->rules[sheet->rule_count++]=rule;
    *out_index=index;
    return ASTER_OK;
}
static AsterStatus style_block(CssSheet *sheet,CssRange range,uint32_t rule_index,uint32_t group_parent,AsterStringView parent_sel,unsigned depth)
{
    if(depth>64)return ASTER_LIMIT;
    CssSyntax *syntax=&sheet->syntax;CssItem item;
    if(rule_index!=UINT32_MAX){
        sheet->rules[rule_index].first_declaration=(uint32_t)sheet->declaration_count;
        sheet->rules[rule_index].local_effect_only=true;
    }
    bool saw_nested=false;
    while(css_next_item(syntax,&range,CSS_BLOCK_CONTENTS,&item)){
        if(item.kind==CSS_DECLARATION){
            if(rule_index==UINT32_MAX || saw_nested){
                AsterStatus st=push_style_rule(sheet,group_parent,(CssRange){0,0},parent_sel,&rule_index);
                if(st!=ASTER_OK)return st;
                if(rule_index==UINT32_MAX)continue;
                saw_nested=false;
            }
            AsterStatus st=append_declaration(sheet,rule_index,&item);
            if(st!=ASTER_OK)return st;
        }else if(item.kind==CSS_RULE && item.has_block){
            saw_nested=true;
            HtmlBuffer expanded={0};
            AsterStatus st=expand_nested_selector(sheet->owner,parent_sel,syntax,item.prelude,&expanded);
            if(st==ASTER_OK){
                uint32_t nested=UINT32_MAX;
                st=push_style_rule(sheet,group_parent,item.prelude,(AsterStringView){expanded.data,expanded.length},&nested);
                if(st==ASTER_OK && nested!=UINT32_MAX)
                    st=style_block(sheet,item.block,nested,group_parent,(AsterStringView){expanded.data,expanded.length},depth+1);
            }else if(st==ASTER_INVALID)st=ASTER_OK;
            html_buffer_free(sheet->owner,&expanded);
            if(st!=ASTER_OK)return st;
        }else if(item.kind==CSS_AT_RULE && item.has_block){
            CssRule rule={.parent=group_parent,.prelude=item.prelude};
            if(css_equal(syntax,item.name,"media",true)){rule.kind=CSS_MEDIA_RULE;sheet->has_conditions=true;}
            else if(css_equal(syntax,item.name,"supports",true)){
                bool valid=false,matches=false;rule.kind=CSS_SUPPORTS_RULE;
                AsterStatus st=css_supports_condition(syntax,item.prelude,false,&valid,&matches);
                if(st!=ASTER_OK)return st;
                if(!valid)continue;
                rule.condition_matches=matches;sheet->has_conditions=true;
            }else if(css_equal(syntax,item.name,"layer",true)){
                if(!css_layer_names(syntax,item.prelude,false,true))continue;
                rule.kind=CSS_LAYER_BLOCK;sheet->has_layers=true;
            }else if(css_equal(syntax,item.name,"container",true)){
                rule.kind=CSS_CONTAINER_RULE;sheet->has_containers=true;sheet->has_conditions=true;
            }else continue;
            saw_nested=true;
            void *array; AsterStatus st=reserve(sheet->owner,sheet->rules,sheet->rule_count,
                &sheet->rule_capacity,sizeof(*sheet->rules),&array);
            if(st!=ASTER_OK)return st;
            sheet->rules=array;uint32_t nested_group=(uint32_t)sheet->rule_count;
            sheet->rules[sheet->rule_count++]=rule;
            st=style_block(sheet,item.block,UINT32_MAX,nested_group,parent_sel,depth+1);
            if(st!=ASTER_OK)return st;
        }
    }
    return ASTER_OK;
}
static AsterStatus rules(CssSheet *sheet,CssRange range,uint32_t parent,unsigned depth,bool keyframes)
{
    if (depth>64) return ASTER_LIMIT;
    CssSyntax *syntax=&sheet->syntax; CssItem item;bool imports=parent==UINT32_MAX;
    while (css_next_item(syntax,&range,parent==UINT32_MAX ? CSS_STYLESHEET : CSS_RULE_LIST,&item)) {
        if(item.kind==CSS_AT_RULE && css_equal(syntax,item.name,"import",true)){
            if(imports && !item.has_block){AsterStatus status=css_import_parse(sheet,item.prelude);if(status!=ASTER_OK)return status;}
            continue;
        }
        if(item.kind==CSS_AT_RULE && css_equal(syntax,item.name,"namespace",true))imports=false;
        bool layer=!keyframes && item.kind==CSS_AT_RULE && css_equal(syntax,item.name,"layer",true);
        if ((!item.has_block && !layer) || item.kind==CSS_INVALID_ITEM) continue;
        CssRule rule={.parent=parent,.prelude=item.prelude};
        if (item.kind==CSS_RULE) {
            if (keyframes) rule.kind=CSS_KEYFRAME_RULE;
            else {
                rule.kind=CSS_STYLE_RULE;
                uint32_t start=syntax->tokens[item.prelude.begin].start,end=syntax->tokens[item.prelude.end].start;
                AsterStatus status=aster_selector_compile(sheet->owner,syntax->input.data+start,end-start,&rule.selector);
                if (status==ASTER_INVALID) continue;
                if (status!=ASTER_OK) return status;
                sheet->relational_attributes |= rule.selector->relational_attributes;
                sheet->observed_attributes |= rule.selector->observed_attributes;
                if(rule.selector->pseudo_mask & (1u<<CSS_PSEUDO_SELECTION))
                    sheet->selection_states |= rule.selector->related_states;
                sheet->style_attribute_siblings |= rule.selector->style_attribute_siblings;
                sheet->sibling_selectors |= rule.selector->sibling_dependency;
                sheet->has_parts |= rule.selector->has_parts;
                sheet->pseudo_mask |= rule.selector->pseudo_mask;
            }
        } else if (keyframes) continue;
        else if (layer) {
            if (!css_layer_names(syntax,item.prelude,!item.has_block,item.has_block)) continue;
            rule.kind=item.has_block?CSS_LAYER_BLOCK:CSS_LAYER_STATEMENT;
            sheet->has_layers=true;
        }
        else if (css_equal(syntax,item.name,"media",true)) rule.kind=CSS_MEDIA_RULE;
        else if (css_equal(syntax,item.name,"container",true)) { rule.kind=CSS_CONTAINER_RULE; sheet->has_containers=true; }
        else if (css_equal(syntax,item.name,"supports",true)) {
            bool valid=false,matches=false; rule.kind=CSS_SUPPORTS_RULE;
            AsterStatus status=css_supports_condition(syntax,item.prelude,false,&valid,&matches);
            if (status!=ASTER_OK) return status;
            if (!valid) continue;
            rule.condition_matches=matches;
        }
        else if (css_equal(syntax,item.name,"font-face",true)) rule.kind=CSS_FONT_FACE_RULE;
        else if (css_equal(syntax,item.name,"keyframes",true)) rule.kind=CSS_KEYFRAMES_RULE;
        else continue; /* Unknown at-rules are discarded as complete blocks. */
        if(rule.kind==CSS_MEDIA_RULE || rule.kind==CSS_SUPPORTS_RULE || rule.kind==CSS_CONTAINER_RULE)sheet->has_conditions=true;
        if (rule.kind!=CSS_LAYER_STATEMENT || sheet->import_count) imports=false;
        void *array; AsterStatus status=reserve(sheet->owner,sheet->rules,sheet->rule_count,
            &sheet->rule_capacity,sizeof(*sheet->rules),&array);
        if (status!=ASTER_OK) { aster_selector_destroy(rule.selector); return status; }
        sheet->rules=array; uint32_t index=(uint32_t)sheet->rule_count; sheet->rules[sheet->rule_count++]=rule;
        if (rule.kind==CSS_LAYER_STATEMENT) continue;
        if (rule.kind==CSS_LAYER_BLOCK || rule.kind==CSS_MEDIA_RULE || rule.kind==CSS_SUPPORTS_RULE || rule.kind==CSS_KEYFRAMES_RULE || rule.kind==CSS_CONTAINER_RULE)
            status=rules(sheet,item.block,index,depth+1,rule.kind==CSS_KEYFRAMES_RULE);
        else if (rule.kind==CSS_STYLE_RULE) {
            uint32_t start=syntax->tokens[item.prelude.begin].start,end=syntax->tokens[item.prelude.end].start;
            status=style_block(sheet,item.block,index,parent,(AsterStringView){syntax->input.data+start,end-start},depth+1);
        } else status=declarations(sheet,item.block,index,CSS_BLOCK_CONTENTS);
        if (status!=ASTER_OK) return status;
    }
    return ASTER_OK;
}
uint32_t css_rule_enclosing_layer(const CssSheet *sheet,const CssRule *rule)
{
    if(sheet->has_layers){
        for(uint32_t p=rule->parent;p!=UINT32_MAX;p=sheet->rules[p].parent)
            if(sheet->rules[p].kind==CSS_LAYER_BLOCK)return p;
    }
    return UINT32_MAX;
}
/* Rules stay in source order. Each bit may belong to several pseudo lists,
 * for example in ".icon, .title::before, .title::after". */
static void index_pseudo_rules(CssSheet *sheet)
{
    if(!sheet->pseudo_mask || sheet->rule_count<64)return;
    size_t count=(sheet->rule_count+63)/64;
    sheet->pseudo_blocks=aster_allocate(sheet->owner,count*sizeof(*sheet->pseudo_blocks));
    if(!sheet->pseudo_blocks)return;
    memset(sheet->pseudo_blocks,0,count*sizeof(*sheet->pseudo_blocks));
    for(size_t i=0;i<sheet->rule_count;++i){
        const CssRule *rule=&sheet->rules[i];
        if(!rule->selector)continue;
        for(CssPseudo p=CSS_PSEUDO_BEFORE;p<=CSS_PSEUDO_SELECTION;++p)
            if(rule->selector->pseudo_mask&(1u<<p))
                sheet->pseudo_blocks[i/64].rules[p-1]|=UINT64_C(1)<<(i%64);
    }
}
AsterStatus css_sheet_parse(Aster *owner,const char *text,size_t length,CssSheet **out)
{
    if (out) *out=NULL;
    if (!owner || !out || (!text && length)) return ASTER_INVALID;
    CssSheet *sheet=aster_allocate(owner,sizeof(*sheet)); if (!sheet) return ASTER_NOMEM;
    *sheet=(CssSheet){.owner=owner,.references=1}; AsterStatus status=css_tokenize(owner,text,length,false,&sheet->syntax);
    sheet->syntax.base=&sheet->base;
    if (status==ASTER_OK) status=rules(sheet,(CssRange){0,(uint32_t)sheet->syntax.count-1},UINT32_MAX,0,false);
    if (status!=ASTER_OK) { css_sheet_destroy(sheet); return status; }
    index_pseudo_rules(sheet);*out=sheet; return ASTER_OK;
}
void css_sheet_retain(CssSheet *sheet) { if (sheet) ++sheet->references; }
void css_sheet_destroy(CssSheet *sheet)
{
    if (!sheet || --sheet->references) return;
    Aster *owner=sheet->owner;
    aster_free(owner,sheet->pseudo_blocks);aster_free(owner,sheet->candidates);
    css_invalidation_destroy(owner,sheet->invalidation);
    aster_free(owner,sheet->expanded);
    aster_free(owner,sheet->direct_static);
    aster_free(owner,sheet->rule_patches);
    aster_free(owner,sheet->patch_entries);
    for (size_t i=0;i<sheet->rule_count;++i) aster_selector_destroy(sheet->rules[i].selector);
    for(size_t i=0;i<sheet->import_count;++i)css_sheet_destroy(sheet->imports[i].sheet);
    aster_free(owner,sheet->imports);html_buffer_free(owner,&sheet->base);
    aster_free(owner,sheet->rules); aster_free(owner,sheet->declarations); css_syntax_destroy(&sheet->syntax); aster_free(owner,sheet);
}
AsterStatus css_declarations_parse(Aster *owner,const char *text,size_t length,CssSheet **out)
{
    if (out) *out=NULL;
    if (!owner || !out || (!text && length)) return ASTER_INVALID;
    CssSheet *sheet=aster_allocate(owner,sizeof(*sheet)); if (!sheet) return ASTER_NOMEM;
    *sheet=(CssSheet){.owner=owner,.references=1}; AsterStatus status=css_tokenize(owner,text,length,false,&sheet->syntax);
    sheet->syntax.base=&sheet->base;
    if (status==ASTER_OK) {
        sheet->rules=aster_allocate(owner,sizeof(*sheet->rules));
        if (!sheet->rules) status=ASTER_NOMEM;
        else {
            sheet->rule_count=sheet->rule_capacity=1; *sheet->rules=(CssRule){.kind=CSS_STYLE_RULE,.parent=UINT32_MAX};
            status=declarations(sheet,(CssRange){0,(uint32_t)sheet->syntax.count-1},0,CSS_DECLARATIONS);
        }
    }
    if (status!=ASTER_OK) { css_sheet_destroy(sheet); return status; }
    *out=sheet; return ASTER_OK;
}
