/* Aster | Host XJS standard library XJB compiler | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "xjs.h"
#include "xjs_stdlib_scripts.h"
#include <stdio.h>
#include <stdlib.h>

static int emit(FILE *f, const char *name, const char *src, size_t len)
{
    uint8_t *buf = NULL;
    size_t size = 0;
    if (xjs_compile_bytecode(src, len, &buf, &size) != XJS_OK || !buf || !size) {
        fprintf(stderr, "compile_stdlib: failed to compile %s\n", name);
        return -1;
    }
    if (fprintf(f, "_Alignas(8) static const uint8_t %s[] = {\n", name) < 0) {
        xjs_free_bytecode(buf);
        return -1;
    }
    for (size_t i = 0; i < size; ++i) {
        const char *sep = (i + 1 == size) ? "\n" : ((i & 23u) == 23u ? ",\n" : ",");
        if (fprintf(f, "%u%s", (unsigned)buf[i], sep) < 0) {
            xjs_free_bytecode(buf);
            return -1;
        }
    }
    xjs_free_bytecode(buf);
    return fprintf(f, "};\n") < 0 ? -1 : 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s <output.inc>\n", argv[0]);
        return 1;
    }
    FILE *f = fopen(argv[1], "wb");
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    int rc = 0;
    if (emit(f, "prom_js", prom_js, sizeof(prom_js) - 1) < 0 ||
        emit(f, "from_async_js", from_async_js, sizeof(from_async_js) - 1) < 0 ||
        emit(f, "stack_js", stack_js, sizeof(stack_js) - 1) < 0 ||
        emit(f, "async_dispose", async_dispose, sizeof(async_dispose) - 1) < 0) {
        rc = 1;
    }
    if (fclose(f) != 0) rc = 1;
    return rc;
}
