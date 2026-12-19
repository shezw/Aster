/* Aster | A S T E R | Build profile, Desktop layering & budget tier test | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/aster.h"
#include "posix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)
#define OK(c) CHECK((c) == ASTER_OK)

static void check_build_info(void)
{
    AsterBuildInfo info = aster_build_info();
    CHECK(info.profile != NULL);
    CHECK(strcmp(info.profile, ASTER_TEST_PROFILE_NAME) == 0);
    CHECK(info.max_fps == (uint16_t)ASTER_MAX_FPS);
    CHECK(info.audio_tier == (uint8_t)ASTER_AUDIO_SOLUTION);
    CHECK(info.video_tier == (uint8_t)ASTER_VIDEO_SOLUTION);

    /* Mutual exclusion invariant: MCU_OPTIMIZE and ASTER_DESKTOP_ENABLE/ENABLE_IFRAME never coexist. */
    CHECK(!((info.features & ASTER_FEATURE_MCU_OPTIMIZE) &&
            (info.features & ASTER_FEATURE_DESKTOP)));
    CHECK(!((info.features & ASTER_FEATURE_MCU_OPTIMIZE) &&
            (info.features & ASTER_FEATURE_IFRAME)));

    CHECK(((info.features & ASTER_FEATURE_DESKTOP) != 0u) == (ASTER_DESKTOP_ENABLE != 0));
    CHECK(((info.features & ASTER_FEATURE_MCU_OPTIMIZE) != 0u) == (MCU_OPTIMIZE != 0));
    CHECK(((info.features & ASTER_FEATURE_IFRAME) != 0u) == (ENABLE_IFRAME != 0));
    CHECK(((info.features & ASTER_FEATURE_CAIRO) != 0u) == (ASTER_BACKEND_CAIRO_COMPILED != 0));
    CHECK(((info.features & ASTER_FEATURE_THORVG) != 0u) == (ASTER_BACKEND_THORVG_COMPILED != 0));
    CHECK(((info.features & ASTER_FEATURE_GPU) != 0u) == (ASTER_BACKEND_GPU_COMPILED != 0));
    CHECK(((info.features & ASTER_FEATURE_SVG) != 0u) == (SVG_ENABLE != 0));
    CHECK(((info.features & ASTER_FEATURE_XML) != 0u) == (ASTER_TEST_XML_ENABLE != 0));
    CHECK(((info.features & ASTER_FEATURE_NET) != 0u) == (NET_ENABLE != 0));
    CHECK(((info.features & ASTER_FEATURE_HTTP) != 0u) == (NET_ENABLE != 0 && HTTP_ENABLE != 0));
    CHECK(((info.features & ASTER_FEATURE_WEBSOCKET) != 0u) == (NET_ENABLE != 0 && WEBSOCKET_ENABLE != 0));
    CHECK(((info.features & ASTER_FEATURE_TLS) != 0u) == (NET_ENABLE != 0 && TLS_ENABLE != 0));
    CHECK(((info.features & ASTER_FEATURE_WOFF2) != 0u) == (ASTER_WOFF2_COMPILED != 0));
    CHECK(((info.features & ASTER_FEATURE_WEBP) != 0u) == (ASTER_WEBP_COMPILED != 0));
    CHECK(((info.features & ASTER_FEATURE_BACKDROP) != 0u) == (BACKDROP_FILTER_ENABLE != 0));
    CHECK(((info.features & ASTER_FEATURE_SYSTEM_INTL) != 0u) == (ASTER_TEST_SYSTEM_INTL != 0));
    CHECK(((info.features & ASTER_FEATURE_INDEXED_DB) != 0u) == (ASTER_TEST_INDEXED_DB != 0));
    CHECK(((info.features & ASTER_FEATURE_EMB) != 0u) == (EMB_ENABLE != 0));
    CHECK(((info.features & ASTER_FEATURE_INSPECTOR) != 0u) == (ASTER_INSPECTOR_ENABLE != 0));
    CHECK(((info.features & ASTER_FEATURE_CMD_CONSOLE) != 0u) == (ENABLE_CMD_CONSOLE != 0));
    CHECK(((info.features & ASTER_FEATURE_PBT_JIT) != 0u) == (ASTER_PBT_JIT_ENABLE != 0));
    CHECK(((info.features & ASTER_FEATURE_HEADLESS_ONLY) != 0u) == (ASTER_HEADLESS_ONLY != 0));

    printf("BUILD_INFO profile=%s features=0x%06x desktop=%u mcu_opt=%u pbt_jit=%u audio=%u video=%u max_fps=%u\n",
           info.profile, info.features,
           (unsigned)((info.features & ASTER_FEATURE_DESKTOP) != 0u),
           (unsigned)((info.features & ASTER_FEATURE_MCU_OPTIMIZE) != 0u),
           (unsigned)((info.features & ASTER_FEATURE_PBT_JIT) != 0u),
           (unsigned)info.audio_tier, (unsigned)info.video_tier, (unsigned)info.max_fps);
}

static void check_budget_tiers(void)
{
    CHECK(aster_budget_tier(NULL) == ASTER_BUDGET_TIER_CONSTRAINED);

    static const struct {
        size_t limit;
        AsterBudgetTier expected;
    } cases[] = {
        { (size_t)4u * 1024u * 1024u, ASTER_BUDGET_TIER_CONSTRAINED },
        { ASTER_DEFAULT_MEMORY_LIMIT, ASTER_BUDGET_TIER_CONSTRAINED },
        { (size_t)12u * 1024u * 1024u, ASTER_BUDGET_TIER_STANDARD },
        { ASTER_STANDARD_MEMORY_LIMIT, ASTER_BUDGET_TIER_STANDARD },
        { (size_t)32u * 1024u * 1024u, ASTER_BUDGET_TIER_DESKTOP },
        { SIZE_MAX, ASTER_BUDGET_TIER_DESKTOP }
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        AsterConfig c;
        aster_config_init(&c);
        c.platform = aster_posix_platform();
        c.memory_limit = cases[i].limit;
        Aster *a = NULL;
        OK(aster_create(&c, &a));
        CHECK(aster_budget_tier(a) == cases[i].expected);
        OK(aster_destroy(a));
    }
}

static void check_reserved_and_oom_recovery(void)
{
    AsterConfig c;
    aster_config_init(&c);
    c.platform = aster_posix_platform();
    c.memory_limit = ASTER_DEFAULT_MEMORY_LIMIT; /* 8 MiB */
    c.reserved_bytes = (size_t)1u * 1024u * 1024u; /* 1 MiB reserved for static/stack */
    Aster *a = NULL;
    OK(aster_create(&c, &a));
    CHECK(aster_budget_tier(a) == ASTER_BUDGET_TIER_CONSTRAINED);

    /* Request exceeding remaining 7 MiB must fail closed cleanly. */
    void *too_big = aster_allocate(a, (size_t)7u * 1024u * 1024u);
    CHECK(too_big == NULL);
    AsterMemoryStats s1 = aster_memory_stats(a);
    CHECK(s1.allocation_failures >= 1u);
    CHECK(s1.reserved_bytes == c.reserved_bytes);

    /* Valid allocation inside remaining headroom must still succeed and clean up cleanly. */
    void *ok_buf = aster_allocate(a, 65536u);
    CHECK(ok_buf != NULL);
    memset(ok_buf, 0x5a, 65536u);
    aster_free(a, ok_buf);

    aster_close(a);
    AsterMemoryStats closed = aster_memory_stats(a);
    CHECK(closed.live_blocks == 1u);
    OK(aster_destroy(a));
}

int main(void)
{
    check_build_info();
    check_budget_tiers();
    check_reserved_and_oom_recovery();
    puts("PASS: build profile, desktop/MCU_OPTIMIZE layering, budget tiers, and reserved OOM guard");
    return 0;
}
