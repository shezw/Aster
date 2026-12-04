/* Aster | A S T E R | host bytecode compiler | 2026-11-21
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "quickjs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Link the same adapted QuickJS as the target. Compile-only evaluation has
 * no application, clock or entropy provider. */
int64_t aster_qjs_wall_time(void *owner) { (void)owner; return 0; }
int aster_qjs_timezone(void *owner, int64_t ms) { (void)owner; (void)ms; return 0; }
uint64_t aster_qjs_seed(void *owner) { (void)owner; return 1; }

static int compile(JSContext *ctx, const char *source, size_t size, const char *name)
{
    JSValue unit = JS_Eval(ctx, source, size, name, JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY);
    size_t length = 0;
    uint8_t *bytes = NULL;
    if (!JS_IsException(unit))
        bytes = JS_WriteObject(ctx, &length, unit, JS_WRITE_OBJ_BYTECODE);
    JS_FreeValue(ctx, unit);
    if (!bytes) {
        JSValue error = JS_GetException(ctx);
        const char *message = JS_ToCString(ctx, error);
        fprintf(stderr, "%s: %s\n", name, message ? message : "bytecode compilation failed");
        JS_FreeCString(ctx, message);
        JS_FreeValue(ctx, error);
        return 1;
    }
    int failed = fwrite(bytes, 1, length, stdout) != length || fflush(stdout) != 0;
    js_free(ctx, bytes);
    return failed;
}

int main(int argc, char **argv)
{
    if (argc != 4) return 1;
    int strip = 0;
    if (strcmp(argv[3], "LINES") == 0) strip = JS_STRIP_SOURCE;
    else if (strcmp(argv[3], "NONE") == 0) strip = JS_STRIP_DEBUG;
    else if (strcmp(argv[3], "FULL") != 0) {
        fprintf(stderr, "Unknown builtin debug info profile: %s\n", argv[3]);
        return 1;
    }
    /* The Python driver supplies the exact input byte count and logical name. */
    char *end;
    unsigned long long n = strtoull(argv[2], &end, 10);
    if (*end || n >= SIZE_MAX) return 1;
    char *source = malloc((size_t)n + 1);
    if (!source) return 1;
    int result = 1;
    if (fread(source, 1, (size_t)n, stdin) == n && fgetc(stdin) == EOF && !ferror(stdin)) {
        source[n] = '\0';
        JSRuntime *rt = JS_NewRuntime();
        if (rt) {
            JS_SetStripInfo(rt, strip);
            JSContext *ctx = JS_NewContext(rt);
            if (ctx) {
                result = compile(ctx, source, (size_t)n, argv[1]);
                JS_FreeContext(ctx);
            }
            JS_FreeRuntime(rt);
        }
    }
    free(source);
    return result;
}
