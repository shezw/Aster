/* Aster | local classic script bytecode | 2026-11-22 | shezw | https://shezw.com */
#include "aster/script.h"
#include "test_memory.h"
#include "classic_probe_bytecode.inc"

typedef struct {
    uint8_t *expected_source;
    size_t expected_size;
    unsigned lookups, hits, errors;
} Probe;
static AsterScriptBytecode lookup(void *context, const char *name, const uint8_t *source, size_t length)
{
    Probe *probe=context;
    ++probe->lookups;
    CHECK(source && length);
    if (strcmp(name,"classic_script.js") != 0 || length!=probe->expected_size ||
        memcmp(source,probe->expected_source,length)!=0) return (AsterScriptBytecode){0};
    ++probe->hits;
    return (AsterScriptBytecode){classic_probe_bytecode,sizeof(classic_probe_bytecode)};
}
static void message(void *context,bool error,const char *text,size_t length)
{
    if (error) {
        ++((Probe *)context)->errors;
        fprintf(stderr,"%.*s\n",(int)length,text);
    }
}
int main(int argc,char **argv)
{
    CHECK(argc==2);
    TestMemory memory={0};
    Probe probe={0};
    Aster *instance=test_instance(&memory);
    OK(aster_mount(instance,argv[1]));
    OK(aster_resource_read_all(instance,"classic_script.js",4096,&probe.expected_source,&probe.expected_size));
    AsterDocument *document;
    OK(aster_document_create(instance,&document));
    AsterScriptConfig config={.context=&probe,.lookup_classic=lookup,.log=message,.stack_limit=ASTER_TEST_STACK_LIMIT};
    AsterScript *script;
    OK(aster_script_create(document,&config,&script));
    OK(aster_document_load(document,NULL,NULL));
    OK(aster_script_checkpoint(script));
    const char check[]="if(trace.join(',')!=='a-lines,a-job,b-source,b-job,inline,d-lines,d-job')"
        "throw Error(trace.join(','))";
    OK(aster_script_evaluate(script,check,sizeof(check)-1,"check.js",false));
    CHECK(probe.lookups==3 && probe.hits==2 && probe.errors==0);
    aster_free(instance,probe.expected_source);
    OK(aster_destroy(instance));
    CHECK(!memory.bytes && !memory.blocks);
    return 0;
}
