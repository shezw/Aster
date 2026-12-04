/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/aster.h"
#include "posix.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)
#define OK(c) CHECK((c) == ASTER_OK)
typedef union { max_align_t alignment; size_t bytes; } Block;
typedef struct {
    size_t allocations, outstanding, live, fail_at, max_read, opens, reads, fail_read_at;
    uint64_t now;
    int order[16], count;
    uint64_t repeating;
} Host;
static void *allocate(void *ctx, size_t bytes)
{
    Host *h = ctx;
    h->allocations++;
    if (h->fail_at && h->allocations == h->fail_at) return NULL;
    Block *p = malloc(sizeof(*p) + bytes);
    CHECK(p);
    p->bytes = bytes;
    h->outstanding++;
    h->live += bytes;
    return p + 1;
}
static void deallocate(void *ctx, void *ptr)
{
    Host *h = ctx;
    Block *p = (Block *)ptr - 1;
    CHECK(h->outstanding && h->live >= p->bytes);
    h->outstanding--;
    h->live -= p->bytes;
    free(p);
}
static uint64_t now_ns(void *ctx) { return ((Host *)ctx)->now; }
static AsterStatus file_open(void *ctx, const char *path, void **file, uint64_t *size)
{
    AsterStatus s = aster_posix_platform().file_open(NULL, path, file, size);
    if (s == ASTER_OK) ((Host *)ctx)->opens++;
    return s;
}
static AsterStatus file_read(void *ctx, void *file, uint64_t offset, void *buf, size_t size, size_t *got)
{
    Host *h = ctx;
    if (++h->reads == h->fail_read_at) { *got = 0; return ASTER_EOF; }
    if (h->max_read && size > h->max_read) size = h->max_read;
    return aster_posix_platform().file_read_at(NULL, file, offset, buf, size, got);
}
static void file_close(void *ctx, void *file)
{
    CHECK(((Host *)ctx)->opens);
    ((Host *)ctx)->opens--;
    aster_posix_platform().file_close(NULL, file);
}
static AsterConfig config_for(Host *h)
{
    AsterConfig c;
    aster_config_init(&c);
    c.platform = (AsterPlatform){.context = h, .allocate = allocate, .deallocate = deallocate,
        .now_ns = now_ns, .file_open = file_open, .file_read_at = file_read, .file_close = file_close};
    return c;
}
static void clean(Host *h) { CHECK(!h->outstanding && !h->live && !h->opens); }
static void path(char *out, size_t cap, const char *root, const char *name)
{
    CHECK(snprintf(out, cap, "%s/%s", root, name) < (int)cap);
}

static void user_agent_test(void)
{
    static const char product[] = "Aster/" ASTER_TEST_VERSION;
    static const struct {
        AsterPlatformIdentity identity;
        const char *suffix;
    } profiles[] = {
        {{0}, ""},
        {{.os="Linux", .architecture="armv7"}, " (Linux; armv7)"},
        {{.os="macOS", .architecture="arm64", .form_factor=ASTER_FORM_DESKTOP}, " (macOS; arm64; Desktop)"},
        {{"Linux", "armv7", ASTER_FORM_EMBEDDED, "RK3506"}, " (Linux; armv7; Embedded; RK3506)"},
        {{"FreeRTOS", "xtensa", ASTER_FORM_EMBEDDED, "VaporKit Dew"}, " (FreeRTOS; xtensa; Embedded; VaporKit Dew)"},
        {{.os="", .form_factor=ASTER_FORM_MOBILE}, " (Mobile)"}
    };
    Host h = {0};
    AsterConfig c = config_for(&h);
    Aster *a;
    CHECK(!aster_user_agent(NULL));
    for (size_t i=0; i<sizeof(profiles)/sizeof(profiles[0]); ++i) {
        c.platform.identity = profiles[i].identity;
        OK(aster_create(&c, &a));
        char expected[128];
        CHECK(snprintf(expected, sizeof(expected), "%s%s", product, profiles[i].suffix) < (int)sizeof(expected));
        CHECK(!strcmp(aster_user_agent(a), expected));
        OK(aster_destroy(a));
    }
    char family[128];
    const size_t max_field = 127 - strlen(product) - 3;
    memset(family, 'D', sizeof(family));
    family[max_field] = '\0';
    c.platform.identity = (AsterPlatformIdentity){.device_family=family};
    OK(aster_create(&c, &a));
    CHECK(strlen(aster_user_agent(a)) == 127);
    family[max_field] = 'X';
    family[max_field+1] = '\0';
    Aster *other;
    CHECK(aster_create(&c, &other) == ASTER_LIMIT && !other);
    strcpy(family, "New family");
    OK(aster_create(&c, &other));
    CHECK(strstr(aster_user_agent(other), family) && strlen(aster_user_agent(a)) == 127);
    OK(aster_destroy(other));
    OK(aster_destroy(a));
    const char *bad[] = {"a\r\nb", "a\tb", "a;b", "(Dew)", "a\\b", "\x7f", "\xc3\xa9"};
    for (size_t i=0; i<sizeof(bad)/sizeof(bad[0]); ++i) {
        c.platform.identity.device_family = bad[i];
        CHECK(aster_create(&c, &a) == ASTER_INVALID && !a);
    }
    c.platform.identity = (AsterPlatformIdentity){.form_factor=(AsterFormFactor)99};
    CHECK(aster_create(&c, &a) == ASTER_INVALID && !a);
    clean(&h);
}

static void budget_test(void)
{
    Host h = {0};
    AsterConfig c = config_for(&h);
    Aster *a;
    c.preferred_language="en,zh";CHECK(aster_create(&c,&a)==ASTER_INVALID && !a);
    c.preferred_language="zh-Hant-TW";
    c.memory_limit = 4096;
    c.reserved_bytes = 512;
    OK(aster_create(&c, &a));
    size_t base = aster_memory_stats(a).live_bytes;
    unsigned char *p = aster_allocate(a, 64);
    CHECK(p && (uintptr_t)p % _Alignof(max_align_t) == 0);
    memset(p, 0x55, 64);
    CHECK(!aster_allocate(a, SIZE_MAX));
    CHECK(!aster_reallocate(a, p, 8192));
    CHECK(p[0] == 0x55 && p[63] == 0x55);
    p = aster_reallocate(a, p, 256);
    CHECK(p && p[63] == 0x55);
    CHECK(aster_memory_stats(a).live_bytes == h.live);
    CHECK(aster_memory_stats(a).peak_bytes + c.reserved_bytes <= c.memory_limit);
    aster_free(a, p);
    CHECK(aster_memory_stats(a).live_bytes == base);
    aster_close(a);
    CHECK(!aster_allocate(a, 1));
    OK(aster_destroy(a));
    clean(&h);
    c.memory_limit = 1;
    CHECK(aster_create(&c, &a) == ASTER_NOMEM && a == NULL);
    clean(&h);
}
static void first(Aster *a, void *ctx) { (void)a; Host *h = ctx; h->order[h->count++] = 1; }
static void second(Aster *a, void *ctx) { (void)a; Host *h = ctx; h->order[h->count++] = 2; }
static void repeat(Aster *a, void *ctx)
{
    Host *h = ctx;
    h->count++;
    CHECK(aster_pump(a, 1, NULL) == ASTER_BUSY);
    CHECK(aster_destroy(a) == ASTER_BUSY);
    CHECK(aster_timer_cancel(a, h->repeating));
}
static void close_from_callback(Aster *a, void *ctx) { (void)ctx; aster_close(a); }
static void timer_test(void)
{
    Host h = {0};
    AsterConfig c = config_for(&h);
    Aster *a;
    OK(aster_create(&c, &a));
    uint64_t x, y, delay;
    OK(aster_timer_start(a, 10, 0, first, &h, &x));
    OK(aster_timer_start(a, 10, 0, second, &h, &y));
    OK(aster_pump(a, 10, &delay));
    CHECK(h.count == 0 && delay == 10);
    h.now = 10;
    OK(aster_pump(a, 1, &delay));
    CHECK(h.count == 1 && delay == 0);
    OK(aster_pump(a, 1, &delay));
    CHECK(h.count == 2 && h.order[0] == 1 && h.order[1] == 2 && delay == UINT64_MAX);
    OK(aster_timer_start(a, 0, 1, repeat, &h, &h.repeating));
    OK(aster_pump(a, 20, &delay));
    CHECK(h.count == 3 && delay == UINT64_MAX);
    OK(aster_timer_start(a, 0, 1, close_from_callback, NULL, &x));
    OK(aster_timer_start(a, 0, 0, second, &h, &y));
    CHECK(aster_pump(a, 20, &delay) == ASTER_CLOSED && h.count == 3);
    OK(aster_destroy(a));
    clean(&h);
}

static void resource_test(const char *root, bool zip, bool short_reads)
{
    Host h = {.max_read = short_reads ? 7 : 0};
    AsterConfig c = config_for(&h);
    Aster *a;
    char app[4096];
    path(app, sizeof(app), root, zip ? "app.astp" : "app");
    OK(aster_create(&c, &a));
    OK(aster_mount(a, app));
    size_t base = aster_memory_stats(a).live_bytes;
    unsigned char *data;
    size_t size;
    OK(aster_resource_read_all(a, "./index.html", 1024, &data, &size));
    CHECK(size && strstr((const char *)data, "Aster"));
    aster_free(a, data);
    OK(aster_resource_read_all(a, "empty.txt", 1, &data, &size));
    CHECK(size == 0 && data[0] == 0);
    aster_free(a, data);
    CHECK(aster_resource_read_all(a, "stored.bin", 8, &data, &size) == ASTER_LIMIT);
    AsterResource *r;
    CHECK(aster_resource_open(a, "../index.html", &r) == ASTER_DENIED);
    CHECK(aster_resource_open(a, "https://example.com/a", &r) == ASTER_UNSUPPORTED);
    CHECK(aster_resource_open(a, "missing", &r) == ASTER_NOT_FOUND);
    OK(aster_resource_open(a, "other/../stored.bin", &r));
    OK(aster_resource_seek(r, 255));
    unsigned char small[5];
    OK(aster_resource_read(r, small, sizeof(small), &size));
    CHECK(size == 5 && small[0] == 255 && small[1] == 0 && small[4] == 3);
    OK(aster_resource_seek(r, aster_resource_size(r)));
    CHECK(aster_resource_read(r, small, sizeof(small), &size) == ASTER_EOF);
    OK(aster_resource_seek(r, 255)); h.fail_read_at=h.reads+1;
    CHECK(aster_resource_read(r, small, sizeof(small), &size)==ASTER_IO && !size);
    h.fail_read_at=0; size_t previous_reads=h.reads;
    CHECK(aster_resource_read(r, small, sizeof(small), &size)==ASTER_IO && !size && h.reads==previous_reads);
    OK(aster_resource_seek(r, 255)); OK(aster_resource_read(r, small, sizeof(small), &size));
    CHECK(size==5 && small[0]==255 && small[1]==0 && small[4]==3);
    aster_resource_close(r);
    OK(aster_resource_read_all(a, "large.txt", 1024 * 1024, &data, &size));
    CHECK(size > 300000 && memcmp(data, "Aster ", 6) == 0);
    aster_free(a, data);
    CHECK(aster_memory_stats(a).live_bytes == base);
    CHECK(h.live == base);
    /* Destruction closes resources the caller has not explicitly closed. */
    OK(aster_resource_open(a, "large.txt", &r));
    OK(aster_destroy(a));
    clean(&h);
}

static void failure_test(const char *root)
{
    const char *names[] = {"bad.astp", "missing.astp", "bad-stored.astp", "bad-deflate.astp"};
    for (size_t n = 0; n < sizeof(names)/sizeof(names[0]); n++) {
        Host h = {0};
        AsterConfig c = config_for(&h);
        Aster *a;
        char app[4096];
        path(app, sizeof(app), root, names[n]);
        OK(aster_create(&c, &a));
        AsterStatus s = aster_mount(a, app);
        if (n < 2) CHECK(s == (n ? ASTER_NOT_FOUND : ASTER_CORRUPT));
        else {
            OK(s);
            unsigned char *bytes;
            size_t size;
            s = aster_resource_read_all(a, n == 2 ? "stored.bin" : "large.txt", 1024 * 1024, &bytes, &size);
            CHECK(s == ASTER_CORRUPT);
        }
        OK(aster_destroy(a));
        clean(&h);
    }
    /* Every allocation position encountered during creation/mount/read is
     * failed in turn. The host independently checks all allocations and FDs. */
    for (size_t fail = 1; fail < 80; fail++) {
        Host h = {.fail_at = fail};
        AsterConfig c = config_for(&h);
        Aster *a = NULL;
        char app[4096];
        path(app, sizeof(app), root, "app.astp");
        AsterStatus s = aster_create(&c, &a);
        if (s == ASTER_OK) s = aster_mount(a, app);
        unsigned char *data = NULL;
        size_t size = 0;
        if (s == ASTER_OK) s = aster_resource_read_all(a, "large.txt", 1024 * 1024, &data, &size);
        CHECK(s == ASTER_OK || s == ASTER_NOMEM);
        aster_free(a, data);
        OK(aster_destroy(a));
        clean(&h);
    }
    Host h = {0};
    AsterConfig c = config_for(&h);
    Aster *a;
    char app[4096];
    path(app, sizeof(app), root, "app");
    OK(aster_create(&c, &a));
    OK(aster_mount(a, app));
    h.fail_read_at = h.reads + 1;
    unsigned char *data;
    size_t size;
    CHECK(aster_resource_read_all(a, "index.html", 1024, &data, &size) == ASTER_IO);
    OK(aster_destroy(a));
    clean(&h);
}
static void streaming_test(const char *root)
{
    Host h = {0};
    AsterConfig c = config_for(&h);
    c.memory_limit = 192 * 1024;
    Aster *a;
    char app[4096];
    path(app, sizeof(app), root, "app.astp");
    OK(aster_create(&c, &a));
    OK(aster_mount(a, app));
    AsterResource *r;
    OK(aster_resource_open(a, "large.txt", &r));
    CHECK(aster_resource_seek(r, 1) == ASTER_UNSUPPORTED);
    unsigned char buffer[257];
    size_t total = 0, got;
    AsterStatus s;
    while ((s = aster_resource_read(r, buffer, sizeof(buffer), &got)) == ASTER_OK) total += got;
    CHECK(s == ASTER_EOF && total == aster_resource_size(r));
    CHECK(aster_memory_stats(a).peak_bytes <= c.memory_limit);
    printf("streamed %zu bytes with heap peak %zu\n", total, aster_memory_stats(a).peak_bytes);
    OK(aster_destroy(a));
    clean(&h);
}
static void equivalence_test(const char *root)
{
    Host hosts[2] = {{0}, {0}};
    Aster *instances[2];
    char app[4096];
    for (int i = 0; i < 2; ++i) {
        AsterConfig c = config_for(&hosts[i]);
        OK(aster_create(&c, &instances[i]));
        path(app, sizeof(app), root, i ? "app.astp" : "app");
        OK(aster_mount(instances[i], app));
    }
    const char *names[] = {"index.html", "large.txt", "stored.bin", "empty.txt"};
    for (size_t n = 0; n < sizeof(names)/sizeof(names[0]); ++n) {
        AsterResource *r[2];
        for (int i = 0; i < 2; ++i) OK(aster_resource_open(instances[i], names[n], &r[i]));
        CHECK(aster_resource_size(r[0]) == aster_resource_size(r[1]));
        for (;;) {
            unsigned char bytes[2][509];
            size_t got[2];
            AsterStatus s[2];
            for (int i = 0; i < 2; ++i) s[i] = aster_resource_read(r[i], bytes[i], sizeof(bytes[i]), &got[i]);
            CHECK(s[0] == s[1] && got[0] == got[1]);
            CHECK(memcmp(bytes[0], bytes[1], got[0]) == 0);
            if (s[0] == ASTER_EOF) break;
            OK(s[0]);
        }
        for (int i = 0; i < 2; ++i) aster_resource_close(r[i]);
    }
    for (int i = 0; i < 2; ++i) { OK(aster_destroy(instances[i])); clean(&hosts[i]); }
}
static void policy_recovery_test(const char *root)
{
    Host h = {0};
    AsterConfig c = config_for(&h);
    Aster *a;
    char app[4096];
    path(app, sizeof(app), root, "app.astp");
    c.policy.local_files = false;
    OK(aster_create(&c, &a));
    CHECK(aster_mount(a, app) == ASTER_DENIED);
    OK(aster_destroy(a));
    clean(&h);
    c.policy.local_files = true;
    c.memory_limit = 8192;
    OK(aster_create(&c, &a));
    CHECK(aster_mount(a, app) == ASTER_NOMEM);
    CHECK(h.opens == 0);
    path(app, sizeof(app), root, "app");
    OK(aster_mount(a, app));
    unsigned char *data;
    size_t size;
    h.fail_read_at = h.reads + 1;
    CHECK(aster_resource_read_all(a, "index.html", 1024, &data, &size) == ASTER_IO);
    OK(aster_resource_read_all(a, "index.html", 1024, &data, &size));
    aster_free(a, data);
    OK(aster_destroy(a));
    clean(&h);
}
int main(int argc, char **argv)
{
    CHECK(argc == 2);
    user_agent_test();
    budget_test();
    timer_test();
    resource_test(argv[1], false, false);
    resource_test(argv[1], true, false);
    resource_test(argv[1], true, true);
    failure_test(argv[1]);
    streaming_test(argv[1]);
    equivalence_test(argv[1]);
    policy_recovery_test(argv[1]);
    for (int i = 0; i < 100; i++) {
        Host h = {0};
        AsterConfig c = config_for(&h);
        Aster *a;
        char app[4096];
        path(app, sizeof(app), argv[1], "app.astp");
        OK(aster_create(&c, &a));
        OK(aster_mount(a, app));
        OK(aster_destroy(a));
        clean(&h);
    }
    CHECK((aster_network_compiled()==(NET_ENABLE!=0)));
    puts("Aster stage 1: PASS");
    return 0;
}
