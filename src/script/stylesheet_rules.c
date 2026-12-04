/* Aster | Rule enumeration, serialization and copy-on-write CSSOM edits | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "stylesheet_internal.h"
#include "serialize.h"

static uint32_t flat(const SheetBinding *b,uint32_t ordinal){return b->top?b->top[ordinal]:ordinal;}
static CssSheet *parsed(const SheetRule *r){return r->sheet?r->sheet->sheet->parsed:r->snapshot;}
static bool append(Aster *a,HtmlBuffer *out,AsterStringView s){return !s.length || html_buffer_append(a,out,s.data,s.length);}
static bool literal(Aster *a,HtmlBuffer *out,const char *s){return html_buffer_append(a,out,s,strlen(s));}
static AsterStringView bytes(const CssSyntax *s,uint32_t first,uint32_t end)
{
    uint32_t start=s->tokens[first].start,stop=s->tokens[end].start;
    return (AsterStringView){html_string(&s->input)+start,stop-start};
}
/* Serialize the decoded part identifiers. Token offsets keep quoted text,
 * attribute selectors and other unmodified selector syntax intact. */
static AsterStatus append_selector(CssSheet *sheet,CssRange range,HtmlBuffer *out)
{
    const CssSyntax *s=&sheet->syntax;
    uint32_t start=range.begin;
    for(uint32_t i=start;i+2<range.end;++i){
        const CssToken *name=&s->tokens[i+2];
        if(s->tokens[i].kind!=CSS_COLON || s->tokens[i+1].kind!=CSS_COLON ||
           name->kind!=CSS_FUNCTION || !css_equal(s,name->text,"part",true) ||
           name->match>=range.end)continue;
        if(!append(sheet->owner,out,bytes(s,start,i)) || !literal(sheet->owner,out,"::part("))return ASTER_NOMEM;
        bool spaced=false;
        for(uint32_t j=i+3;j<name->match;++j){
            const CssToken *t=&s->tokens[j];
            if(t->kind!=CSS_IDENT)continue;
            if(spaced && !literal(sheet->owner,out," "))return ASTER_NOMEM;
            AsterStatus status=css_serialize_identifier(sheet->owner,css_text(s,t->text),out);
            if(status!=ASTER_OK)return status;
            spaced=true;
        }
        if(!literal(sheet->owner,out,")"))return ASTER_NOMEM;
        i=name->match;start=i+1;
    }
    return append(sheet->owner,out,bytes(s,start,range.end))?ASTER_OK:ASTER_NOMEM;
}
typedef struct { uint32_t first,open,close; } Bounds;
static Bounds bounds(const CssSheet *s,uint32_t ix)
{
    const CssSyntax *syntax=&s->syntax;
    const CssRule *r=&s->rules[ix];
    uint32_t first=r->prelude.begin,open=r->prelude.end;
    if(r->kind!=CSS_STYLE_RULE && r->kind!=CSS_KEYFRAME_RULE){
        while(first && syntax->tokens[first].kind!=CSS_AT)--first;
    }
    if(r->kind==CSS_LAYER_STATEMENT)return (Bounds){first,open,open};
    while(open+1<syntax->count && syntax->tokens[open].kind!=CSS_OPEN_CURLY)++open;
    return (Bounds){first,open,syntax->tokens[open].match};
}
static AsterStringView rule_source(const CssSheet *s,uint32_t ix)
{
    Bounds b=bounds(s,ix);
    const CssSyntax *syntax=&s->syntax;
    uint32_t last=b.close+1<syntax->count?b.close+1:(uint32_t)syntax->count-1;
    return bytes(syntax,b.first,last);
}
/* A CSS block can end at EOF. Close the parser's outstanding blocks before
 * concatenating a later CSSOM rule, so the two rules stay independent. */
static bool append_parsed(Aster *a,HtmlBuffer *out,const CssSheet *sheet,uint32_t index)
{
    const CssSyntax *s=&sheet->syntax;Bounds b=bounds(sheet,index);
    if(s->tokens[b.close].kind!=CSS_EOF)return append(a,out,rule_source(sheet,index));
    if(sheet->rules[index].kind==CSS_LAYER_STATEMENT)return append(a,out,rule_source(sheet,index)) && literal(a,out,";");
    const CssToken *last=&s->tokens[b.close-1];
    uint32_t start=s->tokens[b.first].start;
    uint32_t stop=last->end;
    bool quoted=(last->flags&CSS_EOF_ERROR) && (last->kind==CSS_STRING || last->kind==CSS_URL);
    if(quoted)stop=last->start;
    if(!html_buffer_append(a,out,html_string(&s->input)+start,stop-start))return false;
    if(quoted){
        if(last->kind==CSS_URL && !literal(a,out,"url("))return false;
        if(css_serialize_string(a,css_text(s,last->text),out)!=ASTER_OK)return false;
        if(last->kind==CSS_URL && !literal(a,out,")"))return false;
    }
    for(uint32_t i=b.close;i>b.first;){
        const CssToken *t=&s->tokens[--i];
        if(css_open(t->kind) && t->match==b.close){
            char close=t->kind==CSS_OPEN_CURLY?'}':t->kind==CSS_OPEN_SQUARE?']':')';
            if(!html_buffer_append(a,out,&close,1))return false;
        }
    }
    return true;
}
static AsterStatus block(const CssSheet *s,uint32_t ix,CssDeclarationBlock **out)
{
    Bounds b=bounds(s,ix);
    AsterStringView text=bytes(&s->syntax,b.open+1,b.close);
    return css_block_parse(s->owner,text.data,text.length,out);
}

void script_rule_final(JSRuntime *rt,JSValue obj)
{
    SheetRule *r=JS_GetOpaque(obj,script_rule_class);
    if(!r)return;
    if(r->sheet){
        SheetRule **slot=&r->sheet->held;
        while(*slot && *slot!=r)slot=&(*slot)->next;
        if(*slot)*slot=r->next;
    }
    css_sheet_destroy(r->snapshot);
    JS_FreeValueRT(rt,r->parent);
    JS_FreeValueRT(rt,r->state);
    js_free_rt(rt,r);
}
void script_rule_mark(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *visit)
{
    SheetRule *r=JS_GetOpaque(obj,script_rule_class);
    if(r){JS_MarkValue(rt,r->parent,visit);JS_MarkValue(rt,r->state,visit);}
}

static JSValue wrap_rule(JSContext *ctx,SheetBinding *b,CssSheet *snapshot,JSValueConst sheet_js,uint32_t ordinal,uint32_t ix,JSValueConst protos)
{
    if(b){
        for(SheetRule *r=b->held;r;r=r->next)if(r->index==ix)return JS_DupValue(ctx,r->self);
    }
    CssSheet *s=b?b->sheet->parsed:snapshot;
    JSValue proto=JS_GetPropertyUint32(ctx,protos,s->rules[ix].kind);
    if(JS_IsException(proto))return proto;
    JSValue obj=JS_NewObjectProtoClass(ctx,proto,script_rule_class);
    JS_FreeValue(ctx,proto);
    if(JS_IsException(obj))return obj;
    SheetRule *r=js_mallocz(ctx,sizeof(*r));
    if(!r){JS_FreeValue(ctx,obj);return JS_EXCEPTION;}
    *r=(SheetRule){.sheet=b,.parent=b?JS_DupValue(ctx,sheet_js):JS_NULL,.self=obj,.state=JS_UNDEFINED,
                   .snapshot=b?NULL:snapshot,.ordinal=ordinal,.index=ix,.next=b?b->held:NULL};
    if(!b && snapshot)css_sheet_retain(snapshot);
    if(b)b->held=r;
    JS_SetOpaque(obj,r);return obj;
}
JSValue script_sheet_item(JSContext *ctx,SheetBinding *b,JSValueConst self,uint32_t index,JSValueConst protos)
{
    if(index>=b->count)return JS_NULL;
    return wrap_rule(ctx,b,NULL,self,index,flat(b,index),protos);
}

/* Keep wrappers for untouched rules, and retain the old arena for detached rules. */
int script_sheet_index(JSContext *ctx,const CssSheet *next,uint32_t *count_out,uint32_t **top_out)
{
    uint32_t count=0,*top=NULL;
    for(size_t i=0;i<next->rule_count;++i)if(next->rules[i].parent==UINT32_MAX)++count;
    if(count<next->rule_count && count){
        top=js_malloc(ctx,(size_t)count*sizeof(*top));
        if(!top)return -1;
        size_t pos=0;
        for(uint32_t i=0;i<next->rule_count;++i)if(next->rules[i].parent==UINT32_MAX)top[pos++]=i;
    }
    *count_out=count;*top_out=top;return 0;
}
int script_sheet_commit(JSContext *ctx,SheetBinding *b,CssSheet *next,int op,uint32_t index)
{
    uint32_t count,*top;
    if(script_sheet_index(ctx,next,&count,&top)<0){css_sheet_destroy(next);return -1;}
    if(op!=SHEET_REPLACE && count!=(op==SHEET_INSERT?b->count+1:op==SHEET_DELETE?b->count-1:b->count)){
        js_free(ctx,top);css_sheet_destroy(next);return 1;
    }
    for(SheetRule **slot=&b->held;*slot;){
        SheetRule *r=*slot;
        if(op==SHEET_REPLACE || r->ordinal==UINT32_MAX || (op==SHEET_DELETE && index==r->ordinal)){
            *slot=r->next;r->sheet=NULL;r->next=NULL;
            r->snapshot=b->sheet->parsed;css_sheet_retain(r->snapshot);
            JS_FreeValue(ctx,r->parent);r->parent=JS_NULL;
        }else{
            if(op==SHEET_INSERT && r->ordinal>=index)++r->ordinal;
            if(op==SHEET_DELETE && r->ordinal>index)--r->ordinal;
            r->index=top?top[r->ordinal]:r->ordinal;
            slot=&r->next;
        }
    }
    js_free(ctx,b->top);b->top=top;b->count=count;
    css_constructed_replace(b->sheet,next);
    return 0;
}

JSValue script_sheet_edit(JSContext *ctx,SheetBinding *b,int op,uint32_t index,AsterStringView change)
{
    /* Import requests own slots inside the parsed arena until their response arrives. */
    if(b->sheet->associated && b->sheet->parsed->import_count)
        return script_dom_error(ctx,"NotSupportedError","Editing stylesheets containing imports");
    if(b->locked)return script_dom_error(ctx,"NotAllowedError","Stylesheet replacement pending");
    if(index>b->count || (op!=SHEET_INSERT && index==b->count))
        return script_dom_error(ctx,"IndexSizeError","Rule index outside stylesheet");
    Aster *owner=b->sheet->parsed->owner;CssSheet *added=NULL;
    if(op==SHEET_INSERT){
        CssSyntax syntax={0};CssItem item;
        AsterStatus st=css_tokenize(owner,change.data,change.length,false,&syntax);
        if(st!=ASTER_OK)return script_status(ctx,st);
        CssRange range={0,(uint32_t)syntax.count-1};
        bool one=css_next_item(&syntax,&range,CSS_RULE_LIST,&item);
        bool imported=one && item.kind==CSS_AT_RULE && css_equal(&syntax,item.name,"import",true);
        CssItem extra;one=one && !css_next_item(&syntax,&range,CSS_RULE_LIST,&extra);
        css_syntax_destroy(&syntax);
        if(!one)return script_dom_error(ctx,"SyntaxError","Expected one rule");
        if(imported)return script_dom_error(ctx,"SyntaxError","Import in constructed stylesheet");
        st=css_constructed_parse(b->sheet,change,&added);
        if(st!=ASTER_OK)return script_status(ctx,st);
        bool valid=added->rule_count>0;
        if(!valid){css_sheet_destroy(added);return script_dom_error(ctx,"SyntaxError","Invalid rule");}
    }
    HtmlBuffer source={0};bool ok=true;
    for(uint32_t i=0;i<=b->count && ok;++i){
        if(i==index && op!=SHEET_DELETE)
            ok=(added?append_parsed(owner,&source,added,0):append(owner,&source,change)) && literal(owner,&source,"\n");
        if(i==b->count || (i==index && op!=SHEET_INSERT))continue;
        if(ok)ok=append_parsed(owner,&source,b->sheet->parsed,flat(b,i)) && literal(owner,&source,"\n");
    }
    css_sheet_destroy(added);
    CssSheet *next=NULL;
    AsterStatus st=ok?css_constructed_parse(b->sheet,(AsterStringView){html_string(&source),source.length},&next):ASTER_NOMEM;
    html_buffer_free(owner,&source);
    if(st!=ASTER_OK)return script_status(ctx,st);
    int result=script_sheet_commit(ctx,b,next,op,index);
    if(result<0)return JS_EXCEPTION;
    if(result>0 && op==SHEET_INSERT)return script_dom_error(ctx,"SyntaxError","Invalid rule");
    return op==SHEET_INSERT?JS_NewUint32(ctx,index):JS_UNDEFINED;
}

static JSValue edit_rule(JSContext *ctx,SheetRule *r,AsterStringView selector,AsterStringView declarations)
{
    CssSheet *s=parsed(r);HtmlBuffer text={0};Aster *a=s->owner;
    bool ok=append(a,&text,selector) && literal(a,&text," {") && append(a,&text,declarations) && literal(a,&text,"}");
    JSValue result=JS_UNDEFINED;
    if(!ok)result=JS_ThrowOutOfMemory(ctx);
    else if(r->sheet)result=script_sheet_edit(ctx,r->sheet,RULE_SET_SELECTOR,r->ordinal,(AsterStringView){text.data,text.length});
    else{
        CssSheet *next=NULL;AsterStatus st=css_sheet_parse(a,text.data,text.length,&next);
        if(st!=ASTER_OK)result=script_status(ctx,st);
        else if(next->rule_count==1 && next->rules[0].kind==CSS_STYLE_RULE){css_sheet_destroy(r->snapshot);r->snapshot=next;r->index=0;}
        else css_sheet_destroy(next);
    }
    html_buffer_free(a,&text);return result;
}

static bool keyframe_key_match(const CssSheet *s,CssRange prelude,AsterStringView target)
{
    while(prelude.begin<prelude.end && s->syntax.tokens[prelude.begin].kind==CSS_SPACE)++prelude.begin;
    while(prelude.end>prelude.begin && s->syntax.tokens[prelude.end-1].kind==CSS_SPACE)--prelude.end;
    AsterStringView got=bytes(&s->syntax,prelude.begin,prelude.end);
    if(got.length==target.length && (!got.length || !memcmp(got.data,target.data,got.length)))return true;
    const char *a=got.length==4 && !memcmp(got.data,"from",4)?"0%":got.length==2 && !memcmp(got.data,"to",2)?"100%":NULL;
    const char *b=target.length==4 && !memcmp(target.data,"from",4)?"0%":target.length==2 && !memcmp(target.data,"to",2)?"100%":NULL;
    const char *pa=a?a:got.data; size_t la=a?strlen(a):got.length;
    const char *pb=b?b:target.data; size_t lb=b?strlen(b):target.length;
    return la==lb && !memcmp(pa,pb,la);
}
static JSValue edit_group_children(JSContext *ctx,SheetRule *r,int op,uint32_t target_index,AsterStringView add_text)
{
    CssSheet *s=parsed(r); Aster *a=s->owner;
    if(!r->sheet || r->ordinal==UINT32_MAX)return script_dom_error(ctx,"NotSupportedError","Cannot mutate detached or nested grouping rule");
    uint32_t child_count=0;
    for(uint32_t i=0;i<s->rule_count;++i)if(s->rules[i].parent==r->index)++child_count;
    if(op==RULE_INSERT && target_index>child_count)return script_dom_error(ctx,"IndexSizeError","Rule index outside grouping rule");
    if(op==RULE_DELETE && target_index>=child_count)return script_dom_error(ctx,"IndexSizeError","Rule index outside grouping rule");
    if(op==RULE_KEYFRAME_APPEND)target_index=child_count;
    Bounds raw=bounds(s,r->index);
    HtmlBuffer text={0};
    bool ok=append(a,&text,bytes(&s->syntax,raw.first,raw.open)) && literal(a,&text,"{\n");
    uint32_t pos=0;
    for(uint32_t i=0;i<s->rule_count && ok;++i){
        if(s->rules[i].parent!=r->index)continue;
        if((op==RULE_INSERT || op==RULE_KEYFRAME_APPEND) && pos==target_index)
            ok=append(a,&text,add_text) && literal(a,&text,"\n");
        if(ok && !(op==RULE_DELETE && pos==target_index))
            ok=append_parsed(a,&text,s,i) && literal(a,&text,"\n");
        ++pos;
    }
    if(ok && (op==RULE_INSERT || op==RULE_KEYFRAME_APPEND) && target_index==child_count)
        ok=append(a,&text,add_text) && literal(a,&text,"\n");
    if(ok)ok=literal(a,&text,"}");
    JSValue res=ok?script_sheet_edit(ctx,r->sheet,RULE_SET_SELECTOR,r->ordinal,(AsterStringView){text.data,text.length}):JS_ThrowOutOfMemory(ctx);
    html_buffer_free(a,&text);
    if(JS_IsException(res))return res;
    JS_FreeValue(ctx,res);
    return op==RULE_INSERT?JS_NewUint32(ctx,target_index):JS_UNDEFINED;
}
JSValue script_rule_read(JSContext *ctx,SheetRule *r,int op,int argc,JSValueConst *argv)
{
    if(op==RULE_PARENT)return JS_DupValue(ctx,r->parent);
    CssSheet *s=parsed(r);const CssRule *rule=&s->rules[r->index];
    if(op==RULE_PARENT_RULE){
        if(rule->parent==UINT32_MAX || !argc)return JS_NULL;
        uint32_t parent_ix=rule->parent,parent_ord=UINT32_MAX;
        if(r->sheet && s->rules[parent_ix].parent==UINT32_MAX){
            for(uint32_t i=0;i<r->sheet->count;++i)if(flat(r->sheet,i)==parent_ix){parent_ord=i;break;}
        }
        return wrap_rule(ctx,r->sheet,r->snapshot,r->parent,parent_ord,parent_ix,argv[0]);
    }
    if(op==RULE_CHILD_COUNT){
        uint32_t count=0;
        for(uint32_t i=0;i<s->rule_count;++i)if(s->rules[i].parent==r->index)++count;
        return JS_NewUint32(ctx,count);
    }
    if(op==RULE_CHILD_ITEM){
        uint32_t want=0;
        if(argc<2 || JS_ToUint32(ctx,&want,argv[0])<0)return JS_EXCEPTION;
        uint32_t pos=0;
        for(uint32_t i=0;i<s->rule_count;++i){
            if(s->rules[i].parent!=r->index)continue;
            if(pos==want)return wrap_rule(ctx,r->sheet,r->snapshot,r->parent,UINT32_MAX,i,argv[1]);
            ++pos;
        }
        return JS_NULL;
    }
    if(op==RULE_INSERT || op==RULE_KEYFRAME_APPEND){
        if(!argc)return JS_ThrowTypeError(ctx,"Rule text required");
        size_t len=0;const char *text=JS_ToCStringLen(ctx,&len,argv[0]);if(!text)return JS_EXCEPTION;
        uint32_t idx=0;
        if(op==RULE_INSERT && argc>1 && JS_ToUint32(ctx,&idx,argv[1])<0){JS_FreeCString(ctx,text);return JS_EXCEPTION;}
        JSValue res=edit_group_children(ctx,r,op,idx,(AsterStringView){text,len});
        JS_FreeCString(ctx,text);return res;
    }
    if(op==RULE_DELETE){
        uint32_t idx=0;if(!argc || JS_ToUint32(ctx,&idx,argv[0])<0)return JS_EXCEPTION;
        return edit_group_children(ctx,r,RULE_DELETE,idx,(AsterStringView){0});
    }
    if(op==RULE_KEYFRAME_DELETE || op==RULE_KEYFRAME_FIND){
        if(!argc)return JS_ThrowTypeError(ctx,"Keyframe selector required");
        size_t len=0;const char *key=JS_ToCStringLen(ctx,&len,argv[0]);if(!key)return JS_EXCEPTION;
        uint32_t found_pos=UINT32_MAX,found_ix=UINT32_MAX,pos=0;
        for(uint32_t i=0;i<s->rule_count;++i){
            if(s->rules[i].parent!=r->index)continue;
            if(keyframe_key_match(s,s->rules[i].prelude,(AsterStringView){key,len})){found_pos=pos;found_ix=i;}
            ++pos;
        }
        JS_FreeCString(ctx,key);
        if(found_ix==UINT32_MAX)return op==RULE_KEYFRAME_FIND?JS_NULL:JS_UNDEFINED;
        if(op==RULE_KEYFRAME_FIND)return argc>1?wrap_rule(ctx,r->sheet,r->snapshot,r->parent,UINT32_MAX,found_ix,argv[1]):JS_NULL;
        return edit_group_children(ctx,r,RULE_DELETE,found_pos,(AsterStringView){0});
    }
    if(op==RULE_LAYER_NAMES){
        JSValue arr=JS_NewArray(ctx);if(JS_IsException(arr))return arr;
        CssRange p=rule->prelude;uint32_t out_i=0;
        for(uint32_t i=p.begin;i<p.end;){
            while(i<p.end && s->syntax.tokens[i].kind==CSS_SPACE)++i;
            uint32_t end=i;
            while(end<p.end && s->syntax.tokens[end].kind!=CSS_COMMA)++end;
            uint32_t trim_end=end;
            while(trim_end>i && s->syntax.tokens[trim_end-1].kind==CSS_SPACE)--trim_end;
            if(trim_end>i){
                AsterStringView name=bytes(&s->syntax,i,trim_end);
                JSValue str=JS_NewStringLen(ctx,name.data,name.length);
                if(JS_IsException(str) || JS_DefinePropertyValueUint32(ctx,arr,out_i++,str,JS_PROP_C_W_E)<0){JS_FreeValue(ctx,arr);return JS_EXCEPTION;}
            }
            i=end<p.end?end+1:end;
        }
        return arr;
    }
    static const uint8_t types[]={1,4,5,7,8,12,0,0,0};
    if(op==RULE_TYPE)return JS_NewInt32(ctx,types[rule->kind]);
    CssRange prelude=rule->prelude;
    while(prelude.begin<prelude.end && s->syntax.tokens[prelude.begin].kind==CSS_SPACE)++prelude.begin;
    while(prelude.end>prelude.begin && s->syntax.tokens[prelude.end-1].kind==CSS_SPACE)--prelude.end;
    AsterStringView sel=bytes(&s->syntax,prelude.begin,prelude.end);
    if(op==RULE_SELECTOR){
        if(rule->kind!=CSS_STYLE_RULE || !s->has_parts)return JS_NewStringLen(ctx,sel.data,sel.length);
        HtmlBuffer out={0};
        AsterStatus status=append_selector(s,prelude,&out);
        JSValue result=status==ASTER_OK?JS_NewStringLen(ctx,html_string(&out),out.length):script_status(ctx,status);
        html_buffer_free(s->owner,&out);return result;
    }
    if(op==RULE_SET_SELECTOR && argc){
        size_t len;const char *v=JS_ToCStringLen(ctx,&len,argv[0]);if(!v)return JS_EXCEPTION;
        AsterSelector *selector=NULL;AsterStatus st=aster_selector_compile(s->owner,v,len,&selector);
        aster_selector_destroy(selector);
        Bounds raw=bounds(s,r->index);
        JSValue value=st==ASTER_OK?edit_rule(ctx,r,(AsterStringView){v,len},bytes(&s->syntax,raw.open+1,raw.close)):
                      st==ASTER_INVALID?JS_UNDEFINED:script_status(ctx,st);
        JS_FreeCString(ctx,v);return value;
    }
    if(rule->kind!=CSS_STYLE_RULE){
        AsterStringView raw=rule_source(s,r->index);return JS_NewStringLen(ctx,raw.data,raw.length);
    }
    CssDeclarationBlock *decl=NULL;HtmlBuffer body={0},out={0};
    AsterStatus st=block(s,r->index,&decl);
    if(st==ASTER_OK)st=css_block_serialize(decl,&body);
    if(st==ASTER_OK)st=s->has_parts?append_selector(s,prelude,&out):
        (append(s->owner,&out,sel)?ASTER_OK:ASTER_NOMEM);
    if(st==ASTER_OK && !(literal(s->owner,&out," { ") &&
        append(s->owner,&out,(AsterStringView){body.data,body.length}) && literal(s->owner,&out,body.length?" }":"}")))st=ASTER_NOMEM;
    JSValue result=st==ASTER_OK?JS_NewStringLen(ctx,html_string(&out),out.length):script_status(ctx,st);
    html_buffer_free(s->owner,&out);html_buffer_free(s->owner,&body);css_block_destroy(decl);return result;
}

JSValue script_rule_declaration(JSContext *ctx,JSValueConst unused,int argc,JSValueConst *argv)
{
    (void)unused;
    if(argc<2)return JS_ThrowTypeError(ctx,"Rule and operation required");
    SheetRule *r=JS_GetOpaque2(ctx,argv[0],script_rule_class);if(!r)return JS_EXCEPTION;
    int32_t op;if(JS_ToInt32(ctx,&op,argv[1])<0)return JS_EXCEPTION;
    CssSheet *s=parsed(r);Aster *a=s->owner;
    CssDeclarationBlock *decl=NULL;AsterStatus st=block(s,r->index,&decl);
    HtmlBuffer out={0},edited={0};
    JSValue result=JS_UNDEFINED;const char *key=NULL,*value=NULL;
    size_t len=0,size=0;bool changed=false;
    if(st!=ASTER_OK)goto done;
    if(op==STYLE_LENGTH){result=JS_NewInt64(ctx,css_block_length(decl));goto done;}
    if(op==STYLE_ITEM){
        uint32_t i;if(argc<3 || JS_ToUint32(ctx,&i,argv[2])<0){result=JS_EXCEPTION;goto done;}
        AsterStringView v=css_block_item(decl,i);result=JS_NewStringLen(ctx,v.data,v.length);goto done;
    }
    if(op!=STYLE_TEXT && argc>=3){key=JS_ToCStringLen(ctx,&len,argv[2]);if(!key){result=JS_EXCEPTION;goto done;}}
    AsterStringView name={key,len};
    if(op==STYLE_PRIORITY){result=JS_NewString(ctx,css_block_priority(decl,name)?"important":"");goto done;}
    if(op==STYLE_VALUE || op==STYLE_REMOVE)st=css_block_value(decl,name,&out);
    else if(op==STYLE_TEXT)st=css_block_serialize(decl,&out);
    if(st!=ASTER_OK)goto done;
    if(op==STYLE_REMOVE)changed=css_block_remove(decl,name);
    if(op==STYLE_SET && argc>=5){
        value=JS_ToCStringLen(ctx,&size,argv[3]);if(!value){result=JS_EXCEPTION;goto done;}
        st=css_block_set(decl,name,(AsterStringView){value,size},JS_ToBool(ctx,argv[4]),&changed);
    }
    if(op==STYLE_REPLACE){css_block_destroy(decl);decl=NULL;st=css_block_parse(a,key,len,&decl);changed=true;}
    if(st==ASTER_OK && changed){
        st=css_block_serialize(decl,&edited);
        if(st==ASTER_OK){
            CssRange prelude=s->rules[r->index].prelude;
            result=edit_rule(ctx,r,bytes(&s->syntax,prelude.begin,prelude.end),(AsterStringView){edited.data,edited.length});
        }
    }
    if(st==ASTER_OK && !JS_IsException(result) && (op==STYLE_VALUE || op==STYLE_REMOVE || op==STYLE_TEXT))
        result=JS_NewStringLen(ctx,html_string(&out),out.length);
done:
    html_buffer_free(a,&out);html_buffer_free(a,&edited);css_block_destroy(decl);
    JS_FreeCString(ctx,key);JS_FreeCString(ctx,value);
    return st==ASTER_OK?result:script_status(ctx,st);
}
