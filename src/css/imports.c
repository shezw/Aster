/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "imports.h"
#include "media.h"
#include "layers.h"
#include "supports.h"
AsterStatus css_import_parse(CssSheet *sheet,CssRange range)
{
    CssSyntax *s=&sheet->syntax;uint32_t at=css_space(s,range.begin,range.end);
    if(at==range.end)return ASTER_OK;
    const CssToken *token=&s->tokens[at];CssImport entry={.enabled=true};
    if(token->kind==CSS_STRING || token->kind==CSS_URL){entry.url=token->text;++at;}
    else if(token->kind==CSS_FUNCTION && css_equal(s,token->text,"url",true) && token->match<=range.end){
        uint32_t value=css_space(s,at+1,token->match);
        if(value==token->match || s->tokens[value].kind!=CSS_STRING || css_space(s,value+1,token->match)!=token->match)return ASTER_OK;
        entry.url=s->tokens[value].text;at=token->match<range.end?token->match+1:range.end;
    }else return ASTER_OK;
    at=css_space(s,at,range.end);
    if(at<range.end && (s->tokens[at].kind==CSS_IDENT || s->tokens[at].kind==CSS_FUNCTION) && css_equal(s,s->tokens[at].text,"layer",true)){
        entry.layered=true;
        if(s->tokens[at].kind==CSS_FUNCTION){
            uint32_t end=s->tokens[at].match;
            if(end>range.end)return ASTER_OK;
            entry.layer=(CssRange){at+1,end};
            if(!css_layer_names(s,entry.layer,false,false))return ASTER_OK;
            at=end<range.end?end+1:end;
        }else ++at;
        at=css_space(s,at,range.end);
    }
    entry.before_rule=(uint32_t)sheet->rule_count;
    if(at<range.end && s->tokens[at].kind==CSS_FUNCTION && css_equal(s,s->tokens[at].text,"supports",true)){
        uint32_t end=s->tokens[at].match;if(end>range.end)return ASTER_OK;bool valid=false;
        AsterStatus status=css_supports_condition(s,(CssRange){at+1,end},true,&valid,&entry.enabled);
        if(status!=ASTER_OK)return status;if(!valid)return ASTER_OK;
        at=css_space(s,end<range.end?end+1:range.end,range.end);
    }
    entry.media=(CssRange){at,range.end};
    if(sheet->import_count==sheet->import_capacity){
        size_t capacity=sheet->import_capacity?sheet->import_capacity*2:4;
        if(capacity>UINT32_MAX/sizeof(*sheet->imports))return ASTER_LIMIT;
        CssImport *next=aster_reallocate(sheet->owner,sheet->imports,capacity*sizeof(*next));if(!next)return ASTER_NOMEM;
        sheet->imports=next;sheet->import_capacity=capacity;
    }
    sheet->imports[sheet->import_count++]=entry;return ASTER_OK;
}
AsterStatus css_sheet_visit(CssSheet *sheet,const CssComputeEnvironment *env,CssSheetVisitor visitor,void *context)
{
    if(!sheet)return ASTER_OK;
    for(size_t i=0;i<sheet->import_count;++i){CssImport *entry=&sheet->imports[i];
        if(entry->enabled && entry->sheet && css_media_matches(&sheet->syntax,entry->media,env)){
            AsterStatus status=css_sheet_visit(entry->sheet,env,visitor,context);if(status!=ASTER_OK)return status;}
    }
    return visitor(sheet,context);
}
