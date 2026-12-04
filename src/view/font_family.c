/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "font_family.h"
static bool generic_name(const CssSyntax *s,CssSpan word)
{
    const char *names[]={"serif","sans-serif","monospace","cursive","fantasy","system-ui",
        "ui-serif","ui-sans-serif","ui-monospace","ui-rounded","math","fangsong"};
    for(size_t i=0;i<sizeof(names)/sizeof(*names);++i)if(css_equal(s,word,names[i],true))return true;
    return false;
}
void view_font_families_release(ViewFontFamilies *f)
{
    if(!f || --f->references)return;
    html_buffer_free(f->owner,&f->source);html_buffer_free(f->owner,&f->names);
    aster_free(f->owner,f->families);aster_free(f->owner,f);
}
void view_font_families_clear(ViewFontFamilyCache *c)
{for(unsigned i=0;i<8;++i){view_font_families_release(c->entries[i]);c->entries[i]=NULL;}c->next=0;}
AsterStatus view_font_families(Aster *a,ViewFontFamilyCache *cache,AsterStringView source,ViewFontFamilies **out)
{
    *out=NULL;
    for(unsigned i=0;i<8;++i){ViewFontFamilies *f=cache->entries[i];
        if(f && f->source.length==source.length && !memcmp(html_string(&f->source),source.data,source.length)){
            ++f->references;*out=f;return ASTER_OK;}}
    ViewFontFamilies *f=aster_allocate(a,sizeof(*f));if(!f)return ASTER_NOMEM;
    *f=(ViewFontFamilies){.owner=a,.references=1};
    CssSyntax syntax={0};HtmlBuffer name={0};AsterStatus status=css_tokenize(a,source.data,source.length,false,&syntax);
    if(status==ASTER_OK && !html_buffer_append(a,&f->source,source.data,source.length))status=ASTER_NOMEM;
    for(uint32_t at=0;status==ASTER_OK && at+1<syntax.count;){
        at=css_space(&syntax,at,(uint32_t)syntax.count-1);uint32_t first=at;size_t parts=0;bool quoted=false;
        html_buffer_clear(&name);
        while(at+1<syntax.count && syntax.tokens[at].kind!=CSS_COMMA){
            const CssToken *token=&syntax.tokens[at++];if(token->kind==CSS_SPACE)continue;
            quoted|=token->kind==CSS_STRING;AsterStringView part=css_text(&syntax,token->text);
            if((parts++ && !html_buffer_append(a,&name," ",1)) || !html_buffer_append(a,&name,part.data,part.length)){status=ASTER_NOMEM;break;}}
        if(status!=ASTER_OK)break;
        if(f->count==f->capacity){size_t capacity=f->capacity?f->capacity*2:4;
            if(capacity<f->capacity || capacity>SIZE_MAX/sizeof(*f->families)){status=ASTER_LIMIT;break;}
            ViewFontFamily *next=aster_reallocate(a,f->families,capacity*sizeof(*next));if(!next){status=ASTER_NOMEM;break;}
            f->families=next;f->capacity=capacity;}
        size_t offset=f->names.length;
        status=view_font_fold(a,(AsterStringView){html_string(&name),name.length},&f->names);if(status!=ASTER_OK)break;
        f->families[f->count++]=(ViewFontFamily){offset,f->names.length-offset,!quoted && parts==1 && generic_name(&syntax,syntax.tokens[first].text)};
        if(at+1<syntax.count)++at;
    }
    html_buffer_free(a,&name);css_syntax_destroy(&syntax);
    if(status!=ASTER_OK){view_font_families_release(f);return status;}
    /* Huge author lists still work but do not displace the bounded cache. */
    if(f->source.capacity+f->names.capacity+f->capacity*sizeof(*f->families)<=4096){
        unsigned slot=cache->next++%8;view_font_families_release(cache->entries[slot]);cache->entries[slot]=f;++f->references;}
    *out=f;return ASTER_OK;
}
