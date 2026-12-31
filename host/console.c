/* Aster | Live page console for the POSIX desktop host | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "console.h"
#include "meditation.h"
#include <ctype.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include "../src/script/inspect.h"
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef ASTER_CONSOLE_LIBEDIT
#ifdef __APPLE__
#include <readline/readline.h>
#else
#include <editline/readline.h>
#endif
#endif

enum { COMMAND_LIMIT=65536 };
typedef struct {
    char *data;
    size_t size,capacity;
} Buffer;
struct HostConsole {
    Buffer line,block;
    char *capture;
    char input[4096];
    size_t offset,count;
    bool tty,multiline,discard_line,discard_block,eof,quit;
};

static bool append(Buffer *b,const char *text,size_t length)
{
    if(length>COMMAND_LIMIT-b->size)return false;
    size_t needed=b->size+length+1;
    if(needed>b->capacity){
        size_t capacity=b->capacity ? b->capacity*2 : 128;
        if(capacity<needed)capacity=needed;
        if(capacity>COMMAND_LIMIT+1)capacity=COMMAND_LIMIT+1;
        char *data=realloc(b->data,capacity);
        if(!data)return false;
        b->data=data;b->capacity=capacity;
    }
    memcpy(b->data+b->size,text,length);
    b->size+=length;b->data[b->size]=0;
    return true;
}
static void write_preview(void *stream,const char *s,size_t n)
{
    fwrite(s,1,n,stream);
}
static void print_attribute(const AsterNode *node,const char *name)
{
    bool present=false;
    AsterStringView value=aster_node_attribute(node,name,&present);
    if(!present)return;
    printf(" %s=\"",name);
    for(size_t i=0;i<value.length && i<120;++i){
        unsigned char ch=(unsigned char)value.data[i];
        if(ch=='"')fputs("&quot;",stdout);
        else if(ch=='&')fputs("&amp;",stdout);
        else if(ch=='<')fputs("&lt;",stdout);
        else putchar(ch<32 || ch==127?' ':ch);
    }
    if(value.length>120)fputs("...",stdout);
    putchar('"');
}
static void inspect(JSContext *ctx,JSValueConst value,bool threw,const AsterNode *node,void *opaque)
{
    (void)opaque;
    if(threw)fputs("Uncaught ",stdout);
    if(node && aster_node_type(node)==ASTER_NODE_ELEMENT){
        printf("<%s",aster_node_name(node));
        print_attribute(node,"id");print_attribute(node,"class");putchar('>');
    }else{
#if defined(ASTER_JS_ENGINE_XJS)
        (void)write_preview;
        size_t len=0;
        const char *str=JS_ToCStringLen(ctx,&len,value);
        if(str){fwrite(str,1,len,stdout);JS_FreeCString(ctx,str);}
        else fputs("[object]",stdout);
#else
        JSPrintValueOptions options;
        JS_PrintValueSetDefaultOptions(&options);
        options.max_depth=2;options.max_item_count=12;options.max_string_length=400;
        if(threw && JS_IsError(ctx,value))JS_PrintValue(ctx,write_preview,stdout,value,&options);
        else JS_PrintValueRT(JS_GetRuntime(ctx),write_preview,stdout,value,&options);
#endif
    }
    if(JS_HasException(ctx))JS_FreeValue(ctx,JS_GetException(ctx));
    putchar('\n');fflush(stdout);
}
/* Only a submitted console command can request a host file. Page JS can
 * supply the options expression, but never receives the writer capability. */
static void capture_options(JSContext *ctx,JSValueConst value,bool threw,const AsterNode *node,void *opaque)
{
    HostConsole *c=opaque;
    if(threw){inspect(ctx,value,true,node,NULL);return;}
    JSValue path=JS_IsObject(value)?JS_GetPropertyStr(ctx,value,"path"):JS_UNDEFINED;
    size_t n=0;const char *name=JS_IsString(path)?JS_ToCStringLen(ctx,&n,path):NULL;
    if(name && n && !memchr(name,0,n)){
        c->capture=malloc(n+1);
        if(c->capture)memcpy(c->capture,name,n+1);
        else fputs("capture: out of memory\n",stderr);
    }else fputs("capture: expected a nonempty string path\n",stderr);
    if(name)JS_FreeCString(ctx,name);
    JS_FreeValue(ctx,path);
    if(JS_HasException(ctx))JS_FreeValue(ctx,JS_GetException(ctx));
}
static void evaluate(HostConsole *c,AsterScript *script,const char *source,size_t size)
{
    const char *start=source;
    while(isspace((unsigned char)*start))++start;
    const char command[]="aster.capture";
    bool capture=!strncmp(start,command,sizeof(command)-1);
    if(capture){
        start+=sizeof(command)-1;
        while(isspace((unsigned char)*start))++start;
        capture=*start=='(';
    }
    if(capture){
        /* The argument list is also a parenthesized JS expression. Evaluating
         * it in the current page supports shorthand and lexical variables. */
        size-=(size_t)(start-source);
        source=start;
    }
    AsterStatus status=script_run_classic(script,source,size,"<console>",(AsterScriptBytecode){0},false,0,0,
                                         capture?capture_options:inspect,c);
    if(status!=ASTER_OK && status!=ASTER_INVALID)
        fprintf(stderr,"console: %s\n",aster_status_string(status));
}
static bool write_png(void *file,const void *data,size_t size)
{return fwrite(data,1,size,file)==size;}
void host_console_capture_frame(HostConsole *c,AsterDrawTarget target)
{
    char *path=c->capture;if(!path)return;
    c->capture=NULL;
    const char suffix[]=".XXXXXX";
    char *tmp=malloc(strlen(path)+sizeof(suffix));
    AsterStatus status=tmp?ASTER_IO:ASTER_NOMEM;
    if(tmp){
        strcpy(tmp,path);strcat(tmp,suffix);
        int fd=mkstemp(tmp);
        if(fd>=0){
            FILE *f=fdopen(fd,"wb");
            if(f){
                status=aster_meditation_png(target,write_png,f);
                if(fclose(f))status=ASTER_IO;
            }else close(fd);
            if(status==ASTER_OK && rename(tmp,path))status=ASTER_IO;
            if(status!=ASTER_OK)unlink(tmp);
        }
    }
    if(status==ASTER_OK){printf("Captured %ux%u PNG: %s\n",target.width,target.height,path);fflush(stdout);}
    else fprintf(stderr,"capture %s: %s\n",path,aster_status_string(status));
    free(tmp);free(path);
}
char *host_console_default_app(void)
{
    char *exe=NULL;
#ifdef __APPLE__
    uint32_t size=0;
    _NSGetExecutablePath(NULL,&size);
    exe=malloc(size);
    if(!exe || _NSGetExecutablePath(exe,&size)){free(exe);return NULL;}
#else
    for(size_t size=256;;size*=2){
        exe=malloc(size+1);if(!exe)return NULL;
        ssize_t n=readlink("/proc/self/exe",exe,size);
        if(n>=0 && (size_t)n<size){exe[n]=0;break;}
        free(exe);if(n<0 || size>SIZE_MAX/2-1)return NULL;
    }
#endif
    char *resolved=realpath(exe,NULL);free(exe);if(!resolved)return NULL;
    char *slash=strrchr(resolved,'/');if(!slash){free(resolved);return NULL;}
    slash[1]=0;
    char *path=malloc(strlen(resolved)+sizeof("console-app"));
    if(path){strcpy(path,resolved);strcat(path,"console-app");}
    free(resolved);return path;
}
static const char *prompt(const HostConsole *c)
{
    return c->multiline ? "... " : "aster> ";
}
static void submit(HostConsole *c,AsterScript *script,const char *s,size_t n)
{
    if(c->discard_line || memchr(s,'\0',n)){
        fputs("console: discarded oversized or invalid input\n",stderr);
        c->discard_block=c->multiline;c->discard_line=false;
        return;
    }
    if(c->multiline){
        if(!strcmp(s,".end") || !strcmp(s,".cancel")){
            if(!strcmp(s,".end") && !c->discard_block && c->block.size)
                evaluate(c,script,c->block.data,c->block.size);
            c->block.size=0;c->multiline=false;c->discard_block=false;
        }else if(!c->discard_block && (!append(&c->block,s,n) || !append(&c->block,"\n",1))){
            fputs("console: multiline input exceeds buffer limit\n",stderr);
            c->discard_block=true;
        }
    }else if(!strcmp(s,".exit"))c->quit=true;
    else if(!strcmp(s,".multi"))c->multiline=true;
    else if(!strcmp(s,".help")){
        puts("Enter page JavaScript.  .multi / .end: enter and run a block  .cancel: discard block  .exit: quit  aster.capture({path}): save PNG");
        fflush(stdout);
    }else if(n)evaluate(c,script,s,n);
}
#ifdef ASTER_CONSOLE_LIBEDIT
/* libedit's callback ABI has no context argument. Only one terminal owns stdin. */
static HostConsole *terminal;
static char *completed_line;
static bool completed;
static void receive_line(char *s)
{
    completed_line=s;completed=true;
    rl_callback_handler_remove();
}
static void edit_prompt(HostConsole *c)
{
    rl_callback_handler_install(prompt(c),receive_line);
}
#endif
static void show_prompt(HostConsole *c)
{
    if(!c->tty || c->quit || c->eof)return;
#ifdef ASTER_CONSOLE_LIBEDIT
    edit_prompt(c);
#else
    fputs(prompt(c),stdout);fflush(stdout);
#endif
}
HostConsole *host_console_open(void)
{
    HostConsole *c=calloc(1,sizeof(*c));
    if(!c)return NULL;
    c->tty=isatty(STDIN_FILENO) && isatty(STDOUT_FILENO);
    if(c->tty){
        puts("Aster page console   .help for commands");
#ifdef ASTER_CONSOLE_LIBEDIT
        terminal=c;using_history();stifle_history(100);
#endif
        show_prompt(c);
    }
    return c;
}
static AsterStatus poll_input(HostConsole *c,AsterScript *script)
{
    struct pollfd fd={.fd=STDIN_FILENO,.events=POLLIN};
    int ready=poll(&fd,1,0);
    if(ready<0)return errno==EINTR?ASTER_OK:ASTER_IO;
    if(!ready)return ASTER_OK;
    if(fd.revents&(POLLERR|POLLNVAL))return ASTER_IO;
#ifdef ASTER_CONSOLE_LIBEDIT
    if(c->tty){
        for(unsigned i=0;i<256;++i){
            rl_callback_read_char();
            if(completed || poll(&fd,1,0)<=0 || !(fd.revents&POLLIN))break;
        }
        if(completed){
            completed=false;
            if(completed_line){
                size_t n=strlen(completed_line);
                c->discard_line=n>COMMAND_LIMIT;
                if(n && !c->discard_line)add_history(completed_line);
                submit(c,script,completed_line,n);
                free(completed_line);completed_line=NULL;
                show_prompt(c);
            }else c->eof=true;
        }
        return ASTER_OK;
    }
#else
    (void)script;
#endif
    ssize_t count=read(STDIN_FILENO,c->input,sizeof(c->input));
    if(count<0)return errno==EINTR || errno==EAGAIN ? ASTER_OK : ASTER_IO;
    c->offset=0;c->count=(size_t)count;c->eof=count==0;
    return ASTER_OK;
}
bool host_console_interactive(const HostConsole *c){return c->tty;}
AsterStatus host_console_poll(HostConsole *c,AsterScript *script,bool *quit)
{
    if(c->offset==c->count && !c->eof){
        AsterStatus status=poll_input(c,script);
        if(status!=ASTER_OK)return status;
    }
    /* At most one command per turn. The normal pump and rendering run between commands. */
    if(c->offset<c->count){
        const char *start=c->input+c->offset;
        size_t available=c->count-c->offset;
        const char *newline=memchr(start,'\n',available);
        size_t n=newline?(size_t)(newline-start):available;
        if(!c->discard_line && !append(&c->line,start,n))c->discard_line=true;
        c->offset+=n+(newline!=NULL);
        if(newline){
            if(c->line.size && c->line.data[c->line.size-1]=='\r')c->line.data[--c->line.size]=0;
            submit(c,script,c->line.data ? c->line.data : "",c->line.size);
            c->line.size=0;show_prompt(c);
        }
    }else if(c->eof){
        if(c->line.size || c->discard_line){
            submit(c,script,c->line.data ? c->line.data : "",c->line.size);c->line.size=0;
        }else{
            if(c->multiline)fputs("console: discarded incomplete multiline input at EOF\n",stderr);
            c->quit=true;
        }
    }
    if(c->quit)*quit=true;
    return ASTER_OK;
}
void host_console_close(HostConsole *c)
{
    if(!c)return;
#ifdef ASTER_CONSOLE_LIBEDIT
    if(terminal==c){
        if(!c->quit && !c->eof)rl_callback_handler_remove();
        clear_history();terminal=NULL;
    }
#endif
    free(c->capture);free(c->line.data);free(c->block.data);free(c);
}
