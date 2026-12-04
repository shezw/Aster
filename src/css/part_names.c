/* Aster | CSS Shadow part forwarding microsyntax | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "part_names.h"

static void skip_space(AsterStringView text,size_t *at)
{
    while(*at<text.length && html_space((unsigned char)text.data[*at]))++*at;
}
static AsterStringView token(AsterStringView text,size_t *at)
{
    skip_space(text,at);
    size_t begin=*at;
    while(*at<text.length && text.data[*at]!=':' && !html_space((unsigned char)text.data[*at]))++*at;
    AsterStringView word={text.data+begin,*at-begin};
    skip_space(text,at);
    return word;
}
/* Ignore each invalid mapping individually. Multiple aliases can expose one
 * element under several names, including a name already forwarded by a peer. */
AsterStatus css_forward_part_names(Aster *a,AsterStringView names,AsterStringView mappings,HtmlBuffer *out)
{
    for(size_t start=0;start<mappings.length;){
        size_t end=start;
        while(end<mappings.length && mappings.data[end]!=',')++end;
        AsterStringView pair={mappings.data+start,end-start};
        start=end+(end<mappings.length);
        size_t at=0;
        AsterStringView from=token(pair,&at),to=from;
        if(at<pair.length && pair.data[at]==':'){++at;to=token(pair,&at);}
        if(at!=pair.length || !to.length || !dom_contains_token(names,from,false))continue;
        if(dom_contains_token((AsterStringView){out->data,out->length},to,false))continue;
        if((out->length && !html_buffer_append(a,out," ",1)) ||
           !html_buffer_append(a,out,to.data,to.length))return ASTER_NOMEM;
    }
    return ASTER_OK;
}
