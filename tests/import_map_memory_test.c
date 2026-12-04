/* Aster | Fault injection during import map registration | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "test_memory.h"

static void quiet(void *context, bool error, const char *message, size_t length)
{
    (void)context; (void)error; (void)message; (void)length;
}

int main(void)
{
    const char base[] = "https://example.test/page";
    char json[] = "{\"imports\":{\"a\":\"./a.js\",\"b\":\"./b.js\"},"
                  "\"scopes\":{\"./nested/\":{\"b\":\"./c.js\"}}}";
    HtmlBuffer input = {.data=json, .length=sizeof(json)-1};
    size_t allocations = 0, failed = 0;
    for (size_t offset = 0; offset <= allocations; ++offset) {
        TestMemory memory = {0};
        Aster *a = test_instance(&memory);
        AsterDocument *doc;
        AsterScript *script;
        OK(aster_document_create(a, &doc));
        AsterScriptConfig config = {.log=quiet};
        OK(aster_script_create(doc, &config, &script));
        size_t initial = memory.calls;
        memory.fail_at = offset ? initial + offset : 0;
        AsterStatus status = script_register_import_map(script, base, &input);
        memory.fail_at = 0;
        if (!offset) {
            CHECK(status == ASTER_OK);
            allocations = memory.calls - initial;
        }
        if (status != ASTER_OK) {
            CHECK(status == ASTER_NOMEM && !script->import_map);
            ++failed;
            OK(script_register_import_map(script, base, &input));
        }
        HtmlBuffer url = {0};
        OK(script_import_url(script, "https://example.test/nested/page", (AsterStringView){"b",1}, &url));
        CHECK(!strcmp(html_string(&url), "https://example.test/c.js"));
        html_buffer_free(a, &url);
        aster_close(a);
        OK(aster_destroy(a));
        CHECK(!memory.blocks && !memory.bytes);
    }
    CHECK(failed > 0);
    printf("Exercised %zu allocation positions, %zu reported failures and successful retries\n", allocations, failed);
    return 0;
}
