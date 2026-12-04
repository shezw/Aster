/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/aster.h"
#include "posix.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    const char *app = NULL, *resource = "index.html";
    AsterConfig config;
    aster_config_init(&config);
    config.platform = aster_posix_platform();
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--app") && i + 1 < argc) app = argv[++i];
        else if (!strcmp(argv[i], "--read") && i + 1 < argc) resource = argv[++i];
        else if (!strcmp(argv[i], "--memory-limit") && i + 1 < argc) {
            char *end;
            errno = 0;
            unsigned long long value = strtoull(argv[++i], &end, 10);
            if (argv[i][0] < '0' || argv[i][0] > '9') return 2;
            size_t scale = 1;
            if (*end == 'M' && !end[1]) scale = 1024 * 1024;
            else if (*end || !*argv[i]) return 2;
            if (errno || !value || value > SIZE_MAX / scale) return 2;
            config.memory_limit = (size_t)value * scale;
        } else {
            fprintf(stderr, "usage: aster_host --app directory|file.astp [--read path] [--memory-limit 8M]\n");
            return 2;
        }
    }
    if (!app) { fprintf(stderr, "--app is required\n"); return 2; }
    Aster *a = NULL;
    AsterStatus status = aster_create(&config, &a);
    if (status == ASTER_OK) status = aster_mount(a, app);
    AsterResource *r = NULL;
    if (status == ASTER_OK) status = aster_resource_open(a, resource, &r);
    unsigned char bytes[4096];
    while (status == ASTER_OK) {
        size_t n = 0;
        status = aster_resource_read(r, bytes, sizeof(bytes), &n);
        if (status == ASTER_OK && fwrite(bytes, 1, n, stdout) != n) status = ASTER_IO;
    }
    if (status == ASTER_EOF) status = ASTER_OK;
    aster_resource_close(r);
    if (a) {
        AsterMemoryStats stats = aster_memory_stats(a);
        fprintf(stderr, "\nAster resources: status=%s heap_peak=%zu heap_live=%zu limit=%zu reserved=%zu net=%s\n",
                aster_status_string(status), stats.peak_bytes, stats.live_bytes,
                stats.limit_bytes, stats.reserved_bytes, aster_network_compiled() ? "on" : "off");
        aster_destroy(a);
    } else fprintf(stderr, "Aster: %s\n", aster_status_string(status));
    return status == ASTER_OK ? 0 : 1;
}
