/* Aster | A S T E R | 2026-11-18
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "document.h"
#include "element.h"
enum { SVG_DOCUMENT_BYTES=256*1024 };
bool svg_document_mime(const char *type)
{
    if(!type)return false;while(html_space((unsigned char)*type))++type;
    const char expected[]="image/svg+xml";
    for(size_t i=0;i<sizeof(expected)-1;++i){unsigned char c=(unsigned char)*type++;
        if(c>='A' && c<='Z')c=(unsigned char)(c+('a'-'A'));if(c!=(unsigned char)expected[i])return false;}
    while(html_space((unsigned char)*type))++type;return !*type || *type==';';
}
AsterStatus dom_image_document_create(Aster *a,AsterDocument **out)
{
    if(!out || !a)return ASTER_INVALID;
    *out=NULL;if(a->closed)return ASTER_CLOSED;
    SvgImageDocument *image=aster_allocate(a,sizeof(*image));
    if(!image)return ASTER_NOMEM;
    AsterDocument *d=&image->document;
    AsterStatus status=dom_document_init(a,d);
    if(status!=ASTER_OK){aster_free(a,image);return status;}
    image->intrinsic_known=false;
    d->image_document=true;d->script_created=true;d->xml_interface=true;d->xml_kind=4;
    *out=d;
    return ASTER_OK;
}
AsterNode *svg_document_root(AsterDocument *d)
{
    for(AsterNode *n=d->root->first;n;n=n->next)if(n->type==ASTER_NODE_ELEMENT)return svg_element(n,"svg")?n:NULL;
    return NULL;
}
static bool candidate(const unsigned char *p,size_t n)
{
    size_t i=n>=3 && !memcmp(p,"\xef\xbb\xbf",3)?3:0;
    while(i<n && html_space(p[i]))++i;
    return i<n && p[i]=='<';
}
AsterStatus svg_document_decode(Aster *a,const void *data,size_t length,const char *url,AsterDocument **out)
{
    *out=NULL;if(length>SVG_DOCUMENT_BYTES)return ASTER_LIMIT;
    if(!data || !candidate(data,length))return ASTER_CORRUPT;
    AsterDocument *d=NULL;AsterStatus status=dom_image_document_create(a,&d);if(status!=ASTER_OK)return status;
    size_t base=strcspn(url,"#");
    if(!html_buffer_append(a,&d->source_path,url,base))status=ASTER_NOMEM;
    if(status==ASTER_OK && url[base] && !html_buffer_append(a,&d->fragment,url+base+1,strlen(url+base+1)))status=ASTER_NOMEM;
    AsterNode *fragment=NULL;
    if(status==ASTER_OK)status=dom_xml_parse(d,NULL,data,length,&fragment);
    if(status==ASTER_OK){
        while(fragment->first){AsterNode *child=fragment->first;dom_unlink(child);dom_insert(d->root,child,NULL);}
        dom_discard(fragment);
        if(!svg_document_root(d))status=ASTER_CORRUPT;
    }
    if(status!=ASTER_OK){dom_document_destroy(d);return status==ASTER_INVALID?ASTER_CORRUPT:status;}
    *out=d;return ASTER_OK;
}
AsterStatus svg_document_load(Aster *a,const char *path,const char *url,AsterDocument **out)
{
    *out=NULL;AsterResource *r=NULL;AsterStatus status=aster_resource_open(a,path,&r);if(status!=ASTER_OK)return status;
    /* Probe a short prefix before buffering: damaged bitmap input must not
     * turn into an allocation for an entire encoded bitmap. Whitespace may
     * span reads; UTF-8 BOM is collected before interpreting the prefix. */
    unsigned char first[3];size_t used=0;
    while(status==ASTER_OK && used<sizeof(first)){size_t got=0;status=aster_resource_read(r,first+used,sizeof(first)-used,&got);used+=got;if(status==ASTER_OK && !got)status=ASTER_IO;}
    bool xml=false;
    if(status==ASTER_OK || status==ASTER_EOF){
        size_t i=used==3 && !memcmp(first,"\xef\xbb\xbf",3)?3:0;
        while(i<used && html_space(first[i]))++i;
        if(i<used)xml=first[i]=='<';
        else while(status==ASTER_OK){
            /* Do not scan an oversized whitespace-only file until EOF. */
            if(aster_resource_size(r)>SVG_DOCUMENT_BYTES){status=ASTER_LIMIT;break;}
            unsigned char part[128];size_t got=0;status=aster_resource_read(r,part,sizeof(part),&got);
            size_t at=0;while(at<got && html_space(part[at]))++at;
            if(at<got){xml=part[at]=='<';break;}if(status==ASTER_OK && !got){status=ASTER_IO;break;}}
    }
    aster_resource_close(r);
    if(status!=ASTER_OK && status!=ASTER_EOF)return status;
    if(!xml)return ASTER_CORRUPT;
    unsigned char *bytes=NULL;size_t length=0;status=aster_resource_read_all(a,path,SVG_DOCUMENT_BYTES,&bytes,&length);
    if(status==ASTER_OK)status=svg_document_decode(a,bytes,length,url,out);
    aster_free(a,bytes);return status;
}
