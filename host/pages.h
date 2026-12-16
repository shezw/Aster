/* Aster | Top-level document contexts in the desktop host | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_HOST_PAGES_H
#define ASTER_HOST_PAGES_H
#include "aster/script.h"
#include "aster/view.h"
#include "display.h"
#include "../src/dom/navigation_source.h"

/* Soft limit on batching ordinary tasks in an interactive host turn. */
#define HOST_TASK_BATCH_NS UINT64_C(8000000)
/* Soft turn budget for interactive/responsive aster_pump_turn scheduling. */
#define HOST_TURN_BUDGET_NS UINT64_C(4000000)

typedef struct {
    struct HostPage *active;
    uint32_t last_id;
    Aster *budget_owner;
    HostDisplay *display;
    AsterConfig config;
    const char *app, *ca, *connect_proxy;
    bool network, mock_emb, cleanup_failed, proxy_bypass_loopback;
    int dns_profile; /* 0=default(compile-time), 1=system, 2=global, 3=apac */
    void (*wait_tick)(void *ctx, bool navigating);
    void (*wait_sleep)(void *ctx, uint64_t delay_ns);
    void (*on_page_rebound)(void *ctx, struct HostPage *page);
    void *wait_tick_ctx;
    uint64_t turn_budget_ns;
    size_t turn_max_microtasks;
    bool use_turn_budget;
} HostPageSetup;

typedef struct HostPage {
    Aster *owner;
    struct HostPage *previous, *pending;
    uint32_t id, opener_id, group;
    AsterStringView name; /* Bytes follow the allocated child descriptor. */
    HostPageSetup *setup;
    char *url;
    AsterResourceLoadOptions source; /* URL, base and referrer share the queued allocation. */
    DomNavigationSource incoming;
    char *incoming_url; /* Destination owned until commit, failure or supersession. */
    bool trace, closing, discarding, entry_done;
    AsterStatus entry_status;
    AsterDocument *document;
    AsterScript *script;
    AsterView *view;
    AsterScriptConfig js;
    AsterViewConfig graphics;
} HostPage;

AsterStatus host_page_install(HostPageSetup *, Aster *);
AsterStatus host_page_create(HostPage *);
AsterStatus host_page_load(HostPage *, HostDisplay *, bool headless,const AsterResourceLoadOptions *source);
bool host_page_has_work(const HostPage *);
AsterStatus host_page_dispatch(HostPage **, HostDisplay *, bool headless, AsterDrawTarget, bool wait_for_response);
void host_page_trace(HostPage *);
void host_page_trace_images(HostPage *);
AsterStatus host_page_trace_boxes(HostPage *,const char *selector,AsterDrawTarget);
AsterStatus host_page_click_point(HostPage *,const char *selector,AsterDrawTarget,int point[2]);
void host_page_close_children(HostPage **);
#endif
