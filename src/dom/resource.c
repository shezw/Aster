/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "dom_internal.h"
/* Package loaders use mount-relative paths. A same-document rewrite on HTTP
 * changes the base for new relative requests, even while the original source
 * bytes, outstanding fetches and the loaded module graph keep their URLs. */
const char *dom_resource_path(const AsterDocument *d)
{
    if(d->address && (!strncmp(d->address,"https://",8) || !strncmp(d->address,"http://",7)))return d->address;
    return d->source_path.length?html_string(&d->source_path):"index.html";
}
#include "../resource/resource_internal.h"
/* Local resource identity shared by document/script/style loaders. Preserve
 * query/fragment for identity; callers omit them when opening a file entry. */
AsterStatus dom_resource_name(Aster *owner,const char *base,const char *request,HtmlBuffer *out)
{
    if (!owner || !request || !*request || !out) return ASTER_INVALID;
    if(strstr(request,"://") || (base && strstr(base,"://")) || !strncmp(request,"//",2)){
        char *url=NULL,*path=NULL;bool remote=false;
        AsterStatus status=aster_resource_resolve(owner,base,request,&url,&remote);
        bool remote_source=base && (!strncmp(base,"http://",7) || !strncmp(base,"https://",8));
        if(status==ASTER_OK && remote && (!owner->config.policy.network || !owner->config.policy.remote_resources))status=ASTER_DENIED;
        if(status==ASTER_OK && !remote && remote_source && !owner->config.policy.remote_to_local)status=ASTER_DENIED;
        if(status==ASTER_OK && !remote)status=resource_local_path(owner,url,&path);
        if(status==ASTER_OK){const char *value=remote?url:path;
            if(!html_buffer_append(owner,out,value,strlen(value)))status=ASTER_NOMEM;
            const char *query=!remote?strchr(url,'?'):NULL;
            if(status==ASTER_OK && query && !html_buffer_append(owner,out,query,strlen(query)))status=ASTER_NOMEM;
            const char *fragment=strchr(request,'#');
            if(status==ASTER_OK && fragment && !html_buffer_append(owner,out,fragment,strlen(fragment)))status=ASTER_NOMEM;
        }
        aster_free(owner,path);aster_free(owner,url);return status;
    }
    if (strchr(request,':') || strchr(request,'\\')) return ASTER_DENIED;
    HtmlBuffer joined={0}; AsterStatus status=ASTER_OK;
    if (request[0]!='/' && base) {
        size_t path_length=strcspn(base,"?#"),directory=0;
        for (size_t i=0;i<path_length;++i) if (base[i]=='/') directory=i+1;
        if (directory && !html_buffer_append(owner,&joined,base,directory)) status=ASTER_NOMEM;
    }
    if (status==ASTER_OK && !html_buffer_append(owner,&joined,request,strlen(request))) status=ASTER_NOMEM;
    size_t path_end=strcspn(html_string(&joined),"?#");
    for (size_t at=0;status==ASTER_OK && at<path_end;) {
        while (at<path_end && joined.data[at]=='/') ++at;
        size_t end=at; while (end<path_end && joined.data[end]!='/') ++end;
        size_t length=end-at;
        if (length==2 && !memcmp(joined.data+at,"..",2)) {
            if (!out->length) { status=ASTER_DENIED; break; }
            while (out->length && out->data[out->length-1]!='/') --out->length;
            if (out->length) --out->length;
            out->data[out->length]=0;
        } else if (length && !(length==1 && joined.data[at]=='.')) {
            if ((out->length && !html_buffer_cp(owner,out,'/')) || !html_buffer_append(owner,out,joined.data+at,length)) status=ASTER_NOMEM;
        }
        at=end;
    }
    if (status==ASTER_OK && !out->length) status=ASTER_INVALID;
    if (status==ASTER_OK && !html_buffer_append(owner,out,html_string(&joined)+path_end,joined.length-path_end)) status=ASTER_NOMEM;
    html_buffer_free(owner,&joined); return status;
}
