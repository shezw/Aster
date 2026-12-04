/* Aster | A S T E R | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 * Precompile static CSS stylesheets and inline HTML <style> blocks into styles.astc. */
#include "aster/aster.h"
#include "posix.h"
#include "aster/document.h"
#include "dom_internal.h"
#include "sheet.h"
#include "sheet_cache.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *read_file_all(const char *path,size_t *out_len)
{
    FILE *f=fopen(path,"rb");
    if(!f)return NULL;
    if(fseek(f,0,SEEK_END)!=0){fclose(f);return NULL;}
    long sz=ftell(f);
    if(sz<0){fclose(f);return NULL;}
    rewind(f);
    char *buf=malloc((size_t)sz+1);
    if(!buf){fclose(f);return NULL;}
    size_t n=sz ? fread(buf,1,(size_t)sz,f) : 0;
    fclose(f);
    if(n!=(size_t)sz){free(buf);return NULL;}
    buf[n]=0;
    *out_len=n;
    return buf;
}

typedef struct {
    char **sources;
    size_t *lengths;
    CssSheet **sheets;
    size_t count,cap;
} SheetList;

static bool list_push(SheetList *l,char *src,size_t len,CssSheet *sheet)
{
    if(l->count==l->cap){
        size_t ncap=l->cap ? l->cap*2 : 8;
        char **ns=realloc(l->sources,ncap*sizeof(*ns));
        size_t *nl=realloc(l->lengths,ncap*sizeof(*nl));
        CssSheet **nsh=realloc(l->sheets,ncap*sizeof(*nsh));
        if(!ns || !nl || !nsh){free(ns);free(nl);free(nsh);return false;}
        l->sources=ns;l->lengths=nl;l->sheets=nsh;l->cap=ncap;
    }
    l->sources[l->count]=src;
    l->lengths[l->count]=len;
    l->sheets[l->count]=sheet;
    ++l->count;
    return true;
}

static bool add_css_bytes(Aster *a,SheetList *list,const char *bytes,size_t len)
{
    if(len>=3 && !memcmp(bytes,"\xef\xbb\xbf",3)){bytes+=3;len-=3;}
    CssSheet *sheet=NULL;
    if(css_sheet_parse(a,bytes,len,&sheet)!=ASTER_OK || !sheet)return false;
    char *copy=malloc(len+1);
    if(!copy){css_sheet_destroy(sheet);return false;}
    if(len)memcpy(copy,bytes,len);
    copy[len]=0;
    if(!list_push(list,copy,len,sheet)){free(copy);css_sheet_destroy(sheet);return false;}
    return true;
}

static void collect_html_styles(Aster *a,SheetList *list,const char *html_path)
{
    size_t len=0;
    char *html=read_file_all(html_path,&len);
    if(!html)return;
    AsterDocument *doc=NULL;
    if(aster_document_create(a,&doc)==ASTER_OK){
        AsterHTMLParser *parser=NULL;
        if(aster_html_parser_create(doc,NULL,NULL,&parser)==ASTER_OK){
            if(aster_html_parser_feed(parser,html,len,true)==ASTER_OK){
                for(AsterNode *n=doc->nodes;n;n=n->all_next){
                    if(n->type!=ASTER_NODE_ELEMENT || n->ns!=ASTER_NS_HTML || !dom_is(n,"style"))continue;
                    HtmlBuffer text={0};
                    for(AsterNode *ch=n->first;ch;ch=ch->next){
                        if(ch->type==ASTER_NODE_TEXT)
                            (void)html_buffer_append(a,&text,html_string(&ch->data),ch->data.length);
                    }
                    if(text.length)add_css_bytes(a,list,html_string(&text),text.length);
                    html_buffer_free(a,&text);
                }
            }
            aster_html_parser_destroy(parser);
        }
        aster_document_destroy(doc);
    }
    free(html);
}

int main(int argc,char **argv)
{
    if(argc<3){
        fprintf(stderr,"usage: %s [--cssb] <output.astc|cssb> [--html index.html] [file.css ...]\n",argv[0]);
        return 1;
    }
    bool emit_cssb=false;
    int argi=1;
    if(!strcmp(argv[argi],"--cssb")){emit_cssb=true;++argi;}
    if(argi+1>=argc){
        fprintf(stderr,"usage: %s [--cssb] <output.astc|cssb> [--html index.html] [file.css ...]\n",argv[0]);
        return 1;
    }
    const char *out_path=argv[argi++];
    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform=aster_posix_platform();
    cfg.memory_limit=64u*1024u*1024u;
    Aster *a=NULL;
    if(aster_create(&cfg,&a)!=ASTER_OK){
        fprintf(stderr,"aster-compile-css: aster_create failed\n");
        return 1;
    }
    SheetList list={0};
    for(int i=argi;i<argc;++i){
        if(!strcmp(argv[i],"--html") && i+1<argc){
            collect_html_styles(a,&list,argv[++i]);
        }else{
            size_t len=0;
            char *bytes=read_file_all(argv[i],&len);
            if(!bytes){fprintf(stderr,"aster-compile-css: cannot read %s\n",argv[i]);continue;}
            add_css_bytes(a,&list,bytes,len);
            free(bytes);
        }
    }
    unsigned char *bundle=NULL;size_t bundle_size=0;
    uint32_t static_cnt=0,dynamic_cnt=0;
    AsterStatus st=ASTER_INVALID;
    if(emit_cssb){
        if(list.count!=1){
            fprintf(stderr,"aster-compile-css: --cssb requires exactly 1 stylesheet (got %zu)\n",list.count);
        }else{
            st=css_pbt_serialize_cssb(a,list.sources[0],list.lengths[0],list.sheets[0],
                                      &bundle,&bundle_size,&static_cnt,&dynamic_cnt);
        }
    }else{
        st=css_astc_bundle_serialize(a,(const char *const *)list.sources,list.lengths,
                                     list.sheets,list.count,&bundle,&bundle_size);
    }
    int rc=0;
    if(st!=ASTER_OK){
        fprintf(stderr,"aster-compile-css: serialize failed (%d)\n",(int)st);
        rc=1;
    }else{
        FILE *out=fopen(out_path,"wb");
        if(!out || (bundle_size && fwrite(bundle,1,bundle_size,out)!=bundle_size)){
            fprintf(stderr,"aster-compile-css: write failed: %s\n",out_path);
            rc=1;
        }
        if(out)fclose(out);
        if(!rc){
            if(emit_cssb)
                printf("[precompile-cssb] 1 sheet (%u static / %u dynamic decls) -> %zu B => %s\n",
                       (unsigned)static_cnt,(unsigned)dynamic_cnt,bundle_size,out_path);
            else
                printf("[precompile-css] %zu sheet(s) -> %zu B => %s\n",list.count,bundle_size,out_path);
        }
    }
    aster_free(a,bundle);
    for(size_t i=0;i<list.count;++i){free(list.sources[i]);css_sheet_destroy(list.sheets[i]);}
    free(list.sources);free(list.lengths);free(list.sheets);
    aster_destroy(a);
    return rc;
}
