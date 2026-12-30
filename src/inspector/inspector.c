/* Aster | A S T E R | Remote Inspector session & router | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void on_frame_committed_cb(void *ctx, const AsterFrameProf *frame)
{
    AsterInspector *ins = ctx;
    if (!ins || !frame) return;
    /* Update optional JS hotpath frame delta inside the ring entry if enabled. */
    if (ins->prof.track_hotpath && ins->script) {
        AsterHotpathStats cur;
        aster_script_hotpath_snapshot(ins->script, &cur);
        if (ins->hotpath_primed) {
            AsterFrameProf *mutable_cur = &ins->prof.current;
            mutable_cur->has_hotpath = true;
            mutable_cur->js_dom_mut_cnt = (cur.create_el_cnt - ins->last_hotpath.create_el_cnt) +
                                          (cur.tree_mut_cnt - ins->last_hotpath.tree_mut_cnt) +
                                          (cur.set_attr_cnt - ins->last_hotpath.set_attr_cnt) +
                                          (cur.set_class_cnt - ins->last_hotpath.set_class_cnt) +
                                          (cur.set_text_cnt - ins->last_hotpath.set_text_cnt);
            mutable_cur->js_style_set_cnt = cur.set_style_cnt - ins->last_hotpath.set_style_cnt;
            mutable_cur->js_geom_read_cnt = cur.read_geom_cnt - ins->last_hotpath.read_geom_cnt;
            mutable_cur->js_gc_ns = cur.gc_ns - ins->last_hotpath.gc_ns;
            mutable_cur->js_event_ns = cur.event_disp_ns - ins->last_hotpath.event_disp_ns;
            uint32_t last_idx = (ins->prof.head + ASTER_PROF_RING_SIZE - 1u) % ASTER_PROF_RING_SIZE;
            ins->prof.frames[last_idx] = *mutable_cur;
            frame = &ins->prof.frames[last_idx];
        }
        ins->last_hotpath = cur;
        ins->hotpath_primed = true;
    }

    /* Stream Profiler.frame to subscribed clients respecting frame_every_n. */
    for (size_t i = 0; i < INS_MAX_CLIENTS; ++i) {
        InsClient *cl = &ins->clients[i];
        if (!cl->active || !(cl->subs & INS_SUB_PROFILER_FRAME)) continue;
        if (!ins_can_send_to_client(ins, cl->client_id)) continue;
        ++cl->frames_seen;
        uint32_t every = cl->frame_every_n ? cl->frame_every_n : 1u;
        if ((cl->frames_seen % every) != 0u) continue;
        ins_jw_reset(&ins->out);
        ins_jw_obj_begin(&ins->out);
        ins_jw_key(&ins->out, "jsonrpc"); ins_jw_str(&ins->out, "2.0");
        ins_jw_key(&ins->out, "method");  ins_jw_str(&ins->out, "Profiler.frame");
        ins_jw_key(&ins->out, "params");
        ins_write_frame_prof(&ins->out, frame);
        ins_jw_obj_end(&ins->out);
        if (!ins->out.oom) {
            (void)ins_send_to_client(ins, cl->client_id, ins->out.data, ins->out.len);
        }
    }
}

static void write_net_event(AsterInspector *ins, InsJsonWriter *w, const void *user)
{
    (void)ins;
    ins_write_net_record(w, (const AsterNetRecord *)user);
}

static void on_net_event_cb(void *ctx, AsterNetEventKind kind, const AsterNetRecord *rec)
{
    AsterInspector *ins = ctx;
    if (!ins || !rec) return;
    const char *method = "Network.requestFinished";
    if (kind == ASTER_NET_EVT_STARTED) method = "Network.requestStarted";
    else if (kind == ASTER_NET_EVT_UPDATED) method = "Network.requestUpdated";
    ins_send_event(ins, INS_SUB_NETWORK, method, write_net_event, rec);
}

static void on_net_record_cb(void *ctx, const AsterNetRecord *rec)
{
    on_net_event_cb(ctx, ASTER_NET_EVT_FINISHED, rec);
}

void ins_prof_attach(AsterInspector *ins)
{
    if (!ins || !ins->view || !ins->view->owner) return;
    ins->prof.on_frame_committed = on_frame_committed_cb;
    ins->prof.on_frame_ctx = ins;
    ins->prof.net_ring = ins->net_ring_storage;
    ins->prof.net_cap = ASTER_NET_RING_SIZE;
    ins->prof.on_net_record = on_net_record_cb;
    ins->prof.on_net_event = on_net_event_cb;
    ins->prof.on_net_ctx = ins;
    ins->prof_owner = ins->view->owner;
    ins->prof_owner->prof_recorder = &ins->prof;
}

void ins_prof_detach(AsterInspector *ins)
{
    if (!ins || !ins->prof_owner) return;
    if (ins->prof_owner->prof_recorder == &ins->prof) {
        ins->prof_owner->prof_recorder = NULL;
    }
    ins->prof_owner = NULL;
}

AsterStatus aster_inspector_create(const AsterInspectorConfig *config, AsterInspector **out)
{
    if (!config || !config->view || !out) return ASTER_INVALID;
    *out = NULL;
    AsterInspector *ins = calloc(1, sizeof(*ins));
    if (!ins) return ASTER_NOMEM;
    ins->view = config->view;
    ins->script = config->script;
    ins->target = config->target;
    ins->transport = config->transport;
    ins->paused = config->start_paused;
    ins->max_message_bytes = config->max_message_bytes ? config->max_message_bytes : INS_DEFAULT_MAX_MSG;
    ins->next_node_id = 1u;
    ins->ov_show_box = true;
    aster_prof_copy_str(ins->video_driver, sizeof(ins->video_driver),
                        config->video_driver ? config->video_driver : "meditation");
    ins_jw_init(&ins->out);
    if (getenv("ASTER_ACC2D_PROF") != NULL) {
        ins->prof.active = true;
        ins->prof.stderr_mirror = true;
    }
    ins_prof_attach(ins);
    *out = ins;
    return ASTER_OK;
}

void aster_inspector_destroy(AsterInspector *ins)
{
    if (!ins) return;
    ins_prof_detach(ins);
    ins_hotreload_shutdown(ins);
    if (ins->prof.track_hotpath && ins->script) {
        aster_script_hotpath_enable(ins->script, false);
    }
    free(ins->nodes);
    ins_jw_free(&ins->out);
    free(ins);
}

static void write_nav_event(AsterInspector *ins, InsJsonWriter *w, const void *user)
{
    (void)user;
    ins_jw_obj_begin(w);
    char *url = NULL;
    if (ins->view && ins->view->document && aster_document_current_url(ins->view->document, &url) == ASTER_OK && url) {
        ins_jw_key(w, "url"); ins_jw_str(w, url);
        aster_free(ins->view->owner, url);
    } else {
        ins_jw_key(w, "url"); ins_jw_str(w, "");
    }
    ins_jw_obj_end(w);
}

void aster_inspector_rebind(AsterInspector *ins, AsterView *view, AsterScript *script,
                            const AsterDrawTarget *target)
{
    if (!ins) return;
    /* Old ins->view may already have been destroyed during replace_document();
     * detach via ins->prof_owner (never dereferencing old ins->view). */
    if (!view || view->owner != ins->prof_owner) {
        ins_prof_detach(ins);
    }
    ins->view = view;
    ins->script = script;
    ins->target = target;
    ins->node_count = 0;
    ins->ov_selected_node = 0;
    ins->ov_hover_node = 0;
    ins->ov_dirty = true;
    ins->hotpath_primed = false;
    ins_prof_attach(ins);
    if (ins->prof.track_hotpath && ins->script) {
        aster_script_hotpath_enable(ins->script, true);
    }
    ins_send_event(ins, INS_SUB_PAGE, "Page.navigated", write_nav_event, NULL);
}

uint32_t ins_node_id(AsterInspector *ins, const AsterNode *node)
{
    if (!ins || !node) return 0u;
    for (size_t i = 0; i < ins->node_count; ++i) {
        if (ins->nodes[i].node == node) return ins->nodes[i].id;
    }
    if (ins->node_count == ins->node_cap) {
        size_t ncap = ins->node_cap ? ins->node_cap * 2u : 128u;
        InsNodeEntry *ne = realloc(ins->nodes, ncap * sizeof(*ne));
        if (!ne) return 0u;
        ins->nodes = ne;
        ins->node_cap = ncap;
    }
    uint32_t id = ins->next_node_id++;
    if (!id) id = ins->next_node_id++;
    ins->nodes[ins->node_count++] = (InsNodeEntry){ .id = id, .node = node };
    return id;
}

AsterNode *ins_resolve_node(const AsterInspector *ins, uint32_t node_id)
{
    if (!ins || !node_id || !ins->view || !ins->view->document) return NULL;
    const AsterNode *target = NULL;
    for (size_t i = 0; i < ins->node_count; ++i) {
        if (ins->nodes[i].id == node_id) { target = ins->nodes[i].node; break; }
    }
    if (!target) return NULL;
    /* Verify pointer is still live in current document's intrusive node list. */
    for (AsterNode *n = ins->view->document->nodes; n; n = n->all_next) {
        if (n == target) return n;
    }
    return NULL;
}

void ins_write_node_hint(InsJsonWriter *w, const AsterNode *node)
{
    if (!node) { ins_jw_null(w); return; }
    char buf[160];
    size_t pos = 0;
    const char *tag = aster_node_type(node) == ASTER_NODE_ELEMENT ? aster_node_name(node) : "#node";
    if (!tag) tag = "#node";
    int n = snprintf(buf + pos, sizeof(buf) - pos, "%s", tag);
    if (n > 0) pos += (size_t)n < sizeof(buf) - pos ? (size_t)n : sizeof(buf) - pos - 1u;
    bool present = false;
    AsterStringView idv = aster_node_attribute(node, "id", &present);
    if (present && idv.length && pos + 2u < sizeof(buf)) {
        size_t take = idv.length < 48u ? idv.length : 48u;
        if (pos + 1u + take >= sizeof(buf)) take = sizeof(buf) - pos - 2u;
        buf[pos++] = '#';
        memcpy(buf + pos, idv.data, take);
        pos += take;
        buf[pos] = '\0';
    }
    AsterStringView clsv = aster_node_attribute(node, "class", &present);
    if (present && clsv.length && pos + 2u < sizeof(buf)) {
        size_t i = 0;
        while (i < clsv.length && clsv.data[i] == ' ') ++i;
        size_t s = i;
        while (i < clsv.length && clsv.data[i] != ' ' && clsv.data[i] != '\t' && clsv.data[i] != '\n') ++i;
        if (i > s) {
            size_t take = (i - s) < 48u ? (i - s) : 48u;
            if (pos + 1u + take < sizeof(buf)) {
                buf[pos++] = '.';
                memcpy(buf + pos, clsv.data + s, take);
                pos += take;
                buf[pos] = '\0';
            }
        }
    }
    ins_jw_strn(w, buf, pos);
}

static InsClient *find_client(AsterInspector *ins, uint32_t client_id)
{
    for (size_t i = 0; i < INS_MAX_CLIENTS; ++i) {
        if (ins->clients[i].active && ins->clients[i].client_id == client_id)
            return &ins->clients[i];
    }
    return NULL;
}

InsClient *ins_find_or_add_client(AsterInspector *ins, uint32_t client_id)
{
    InsClient *cl = find_client(ins, client_id);
    if (cl) return cl;
    aster_inspector_client_connected(ins, client_id);
    return find_client(ins, client_id);
}

void aster_inspector_client_connected(AsterInspector *ins, uint32_t client_id)
{
    if (!ins || find_client(ins, client_id)) return;
    for (size_t i = 0; i < INS_MAX_CLIENTS; ++i) {
        if (!ins->clients[i].active) {
            ins->clients[i] = (InsClient){
                .active = true,
                .client_id = client_id,
                .subs = 0,
                .frame_every_n = 1u,
                .frames_seen = 0
            };
            return;
        }
    }
}

void aster_inspector_client_disconnected(AsterInspector *ins, uint32_t client_id)
{
    if (!ins) return;
    InsClient *cl = find_client(ins, client_id);
    if (cl) cl->active = false;
}

void aster_inspector_set_local_sink(AsterInspector *ins, uint32_t local_client_id,
                                    AsterInspectorLocalSend send_fn, void *context)
{
    if (!ins) return;
    if (ins->local_client_id && (!send_fn || ins->local_client_id != local_client_id)) {
        aster_inspector_client_disconnected(ins, ins->local_client_id);
        ins->ov_hover_node = 0u;
        ins->ov_selected_node = 0u;
        ins->ov_pick_mode = false;
        ins->ov_show_layers = false;
        ins->ov_show_damage = false;
        ins->ov_dirty = true;
    }
    ins->local_client_id = send_fn ? local_client_id : 0u;
    ins->local_send = send_fn;
    ins->local_send_ctx = context;
    if (send_fn && local_client_id) {
        aster_inspector_client_connected(ins, local_client_id);
    }
}

bool ins_can_send_to_client(const AsterInspector *ins, uint32_t client_id)
{
    if (!ins) return false;
    if (ins->local_send && client_id == ins->local_client_id) return true;
    return ins->transport.send_message != NULL;
}

AsterStatus ins_send_to_client(AsterInspector *ins, uint32_t client_id, const char *json, size_t len)
{
    if (!ins || !json) return ASTER_INVALID;
    if (ins->local_send && client_id == ins->local_client_id) {
        return ins->local_send(ins->local_send_ctx, json, len);
    }
    if (ins->transport.send_message) {
        return ins->transport.send_message(ins->transport.context, client_id, json, len);
    }
    return ASTER_OK;
}

void ins_send_event(AsterInspector *ins, uint32_t sub_mask, const char *method,
                    void (*write_params)(AsterInspector *, InsJsonWriter *, const void *),
                    const void *user)
{
    if (!ins) return;
    bool any = false;
    for (size_t i = 0; i < INS_MAX_CLIENTS; ++i) {
        if (ins->clients[i].active && (ins->clients[i].subs & sub_mask) &&
            ins_can_send_to_client(ins, ins->clients[i].client_id)) { any = true; break; }
    }
    if (!any) return;
    ins_jw_reset(&ins->out);
    ins_jw_obj_begin(&ins->out);
    ins_jw_key(&ins->out, "jsonrpc"); ins_jw_str(&ins->out, "2.0");
    ins_jw_key(&ins->out, "method");  ins_jw_str(&ins->out, method);
    ins_jw_key(&ins->out, "params");
    write_params(ins, &ins->out, user);
    ins_jw_obj_end(&ins->out);
    if (ins->out.oom) return;
    for (size_t i = 0; i < INS_MAX_CLIENTS; ++i) {
        if (ins->clients[i].active && (ins->clients[i].subs & sub_mask)) {
            (void)ins_send_to_client(ins, ins->clients[i].client_id, ins->out.data, ins->out.len);
        }
    }
}

typedef struct {
    bool error;
    const char *text;
    size_t length;
} ConsoleEventData;

static void write_console_event(AsterInspector *ins, InsJsonWriter *w, const void *user)
{
    const ConsoleEventData *ev = user;
    ins_jw_obj_begin(w);
    ins_jw_key(w, "level"); ins_jw_str(w, ev->error ? "error" : "log");
    ins_jw_key(w, "text");  ins_jw_strn(w, ev->text, ev->length);
    ins_jw_key(w, "timestampNs"); ins_jw_u64(w, ins->prof_owner ? aster_now_ns(ins->prof_owner) : 0u);
    ins_jw_obj_end(w);
}

void aster_inspector_on_console(AsterInspector *ins, bool error, const char *text, size_t length)
{
    if (!ins || !text) return;
    ConsoleEventData ev = { .error = error, .text = text, .length = length };
    ins_send_event(ins, INS_SUB_CONSOLE, "Runtime.console", write_console_event, &ev);
}

static void write_memory_pressure(AsterInspector *ins, InsJsonWriter *w, const void *user)
{
    (void)user;
    ins_write_memory_budget(ins, w);
}

void aster_inspector_on_frame(AsterInspector *ins)
{
    if (!ins || !ins->view || !ins->view->owner) return;
    ++ins->frame_counter;
    AsterMemoryStats ms = aster_memory_stats(ins->view->owner);
    bool pressure = (ms.allocation_failures > ins->last_alloc_failures) ||
                    (ms.limit_bytes != SIZE_MAX && ms.limit_bytes > 0 &&
                     (ms.live_bytes + ms.reserved_bytes) * 100u >= ms.limit_bytes * 85u &&
                     (ins->frame_counter % 30u) == 0u);
    ins->last_alloc_failures = ms.allocation_failures;
    if (pressure) {
        ins_send_event(ins, INS_SUB_MEMORY, "Memory.pressure", write_memory_pressure, NULL);
    }
    ins_screencast_on_frame(ins);
}

bool aster_inspector_paused(const AsterInspector *ins)
{
    return ins && ins->paused;
}

bool aster_inspector_quit_requested(const AsterInspector *ins)
{
    return ins && ins->quit_requested;
}

size_t aster_inspector_overhead_bytes(const AsterInspector *ins)
{
    if (!ins) return 0;
    return sizeof(*ins) + ins->node_cap * sizeof(*ins->nodes) + ins->out.cap;
}

static uint32_t parse_sub_mask(const InsJsonVal *arr)
{
    if (!arr || arr->kind != INS_JV_ARRAY) return 0u;
    uint32_t mask = 0u;
    for (size_t i = 0; i < arr->count; ++i) {
        const char *s = NULL;
        size_t sl = 0;
        if (!ins_jp_str(arr->items[i], &s, &sl)) continue;
        if (sl == 14 && memcmp(s, "Profiler.frame", 14) == 0) mask |= INS_SUB_PROFILER_FRAME;
        else if (sl == 15 && memcmp(s, "Runtime.console", 15) == 0) mask |= INS_SUB_CONSOLE;
        else if (sl == 4 && memcmp(s, "Page", 4) == 0) mask |= INS_SUB_PAGE;
        else if (sl == 15 && memcmp(s, "Memory.pressure", 15) == 0) mask |= INS_SUB_MEMORY;
        else if (sl == 7 && memcmp(s, "Network", 7) == 0) mask |= INS_SUB_NETWORK;
        else if (sl == 7 && memcmp(s, "Overlay", 7) == 0) mask |= INS_SUB_OVERLAY;
        else if (sl == 9 && memcmp(s, "HotReload", 9) == 0) mask |= INS_SUB_HOTRELOAD;
        else if (sl == 3 && memcmp(s, "all", 3) == 0) mask |= (INS_SUB_PROFILER_FRAME | INS_SUB_CONSOLE | INS_SUB_PAGE | INS_SUB_MEMORY | INS_SUB_NETWORK | INS_SUB_OVERLAY | INS_SUB_HOTRELOAD);
    }
    return mask;
}

static void write_hello(AsterInspector *ins, InsJsonWriter *w)
{
    AsterView *v = ins->view;
    AsterGraphics *g = v ? v->graphics : NULL;
    const char *backend = "unknown";
    if (g) backend = g->backend == ASTER_ROMAN ? "roman" : (g->backend == ASTER_CAIRO ? "cairo" : (g->backend == ASTER_THORVG ? "thorvg" : (g->backend == ASTER_GPU ? "gpu" : "other")));

    ins_jw_obj_begin(w);
    ins_jw_key(w, "protocolVersion"); ins_jw_str(w, "1.0");
    ins_jw_key(w, "runtime"); ins_jw_str(w, v && v->owner ? aster_user_agent(v->owner) : "Aster");
    ins_jw_key(w, "backend"); ins_jw_str(w, backend);
    ins_jw_key(w, "videoDriver"); ins_jw_str(w, ins->video_driver);
    ins_jw_key(w, "paused"); ins_jw_bool(w, ins->paused);
    ins_jw_key(w, "profilerActive"); ins_jw_bool(w, ins->prof.active);
    ins_jw_key(w, "viewport");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "width"); ins_jw_u64(w, v ? v->width : 0u);
    ins_jw_key(w, "height"); ins_jw_u64(w, v ? v->height : 0u);
    ins_jw_key(w, "pixelWidth"); ins_jw_u64(w, v ? v->pixel_width : 0u);
    ins_jw_key(w, "pixelHeight"); ins_jw_u64(w, v ? v->pixel_height : 0u);
    ins_jw_key(w, "dpr"); ins_jw_f64(w, v ? v->pixel_ratio : 1.0);
    ins_jw_obj_end(w);
    ins_jw_key(w, "features");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "acc2dActive"); ins_jw_bool(w, g && g->domain && g->domain->acc2d_active);
    ins_jw_key(w, "acc2dDriver"); ins_jw_str(w, (g && g->domain && g->domain->acc2d_active && g->domain->acc2d_caps.driver_name) ? g->domain->acc2d_caps.driver_name : NULL);
    ins_jw_key(w, "svg"); ins_jw_bool(w, SVG_ENABLE != 0);
    ins_jw_key(w, "backdropFilter"); ins_jw_bool(w, BACKDROP_FILTER_ENABLE != 0);
    ins_jw_key(w, "mcuOptimize"); ins_jw_bool(w, MCU_OPTIMIZE != 0);
    ins_jw_key(w, "net"); ins_jw_bool(w, NET_ENABLE != 0);
    ins_jw_key(w, "emb"); ins_jw_bool(w, EMB_ENABLE != 0);
    ins_jw_key(w, "capture"); ins_jw_bool(w, ins->target != NULL);
    ins_jw_key(w, "script"); ins_jw_bool(w, ins->script != NULL);
    ins_jw_obj_end(w);
    ins_jw_key(w, "domains");
    ins_jw_arr_begin(w);
    ins_jw_str(w, "Inspector");
    ins_jw_str(w, "DOM");
    ins_jw_str(w, "CSS");
    ins_jw_str(w, "Layers");
    ins_jw_str(w, "Memory");
    ins_jw_str(w, "Profiler");
    ins_jw_str(w, "Page");
    ins_jw_str(w, "Runtime");
    ins_jw_str(w, "Input");
    ins_jw_str(w, "Network");
    ins_jw_str(w, "Resources");
    ins_jw_str(w, "Application");
    ins_jw_str(w, "Overlay");
    ins_jw_str(w, "HotReload");
    ins_jw_arr_end(w);
    ins_jw_obj_end(w);
}

static void write_ai_snapshot(AsterInspector *ins, const InsJsonVal *params, InsJsonWriter *w)
{
    int64_t frame_limit = 16;
    if (params) (void)ins_jp_i64(ins_jp_get(params, "frames"), &frame_limit);
    if (frame_limit < 1) frame_limit = 1;
    if (frame_limit > ASTER_PROF_RING_SIZE) frame_limit = ASTER_PROF_RING_SIZE;

    ins_jw_obj_begin(w);
    ins_jw_key(w, "session");
    write_hello(ins, w);

    ins_jw_key(w, "page");
    ins_jw_obj_begin(w);
    char *url = NULL;
    if (ins->view && ins->view->document && aster_document_current_url(ins->view->document, &url) == ASTER_OK && url) {
        ins_jw_key(w, "url"); ins_jw_str(w, url);
        aster_free(ins->view->owner, url);
    } else {
        ins_jw_key(w, "url"); ins_jw_str(w, "");
    }
    ins_jw_key(w, "documentRevision"); ins_jw_u64(w, ins->view && ins->view->document ? ins->view->document->revision : 0u);
    ins_jw_key(w, "domNodeCount"); ins_jw_u64(w, ins->view && ins->view->document ? aster_document_node_count(ins->view->document) : 0u);
    ins_jw_key(w, "viewNodeCount"); ins_jw_u64(w, ins->view ? ins->view->count : 0u);
    ins_jw_key(w, "paintItemCount"); ins_jw_u64(w, ins->view ? ins->view->paint_count : 0u);
    ins_jw_key(w, "treeBuilds"); ins_jw_u64(w, ins->view ? ins->view->tree_builds : 0u);
    ins_jw_key(w, "sceneBuilds"); ins_jw_u64(w, ins->view ? ins->view->scene_builds : 0u);
    ins_jw_obj_end(w);

    ins_jw_key(w, "memory");
    ins_write_memory_budget(ins, w);

    ins_jw_key(w, "layers");
    ins_write_layers_tree(ins, w);

    ins_jw_key(w, "profiler");
    ins_write_prof_summary(ins, w, (uint32_t)frame_limit);

    ins_jw_key(w, "network");
    ins_jw_obj_begin(w);
    ins_jw_key(w, "totalRecorded"); ins_jw_u64(w, ins->prof.net_next_id);
    ins_jw_key(w, "buffered"); ins_jw_u64(w, ins->prof.net_count);
    uint32_t net_failed = 0;
    size_t net_bytes = 0;
    uint32_t nstart = (ins->prof.net_count < ins->prof.net_cap) ? 0u : ins->prof.net_head;
    for (uint32_t i = 0; i < ins->prof.net_count && ins->prof.net_cap; ++i) {
        const AsterNetRecord *r = &ins->prof.net_ring[(nstart + i) % ins->prof.net_cap];
        net_bytes += r->bytes;
        if (r->status != ASTER_OK || (r->http_status >= 400)) ++net_failed;
    }
    ins_jw_key(w, "failedCount"); ins_jw_u64(w, net_failed);
    ins_jw_key(w, "totalBytes"); ins_jw_u64(w, net_bytes);
    ins_jw_obj_end(w);
    ins_jw_obj_end(w);
}

static bool handle_inspector_domain(AsterInspector *ins, uint32_t client_id, const char *method,
                                    const InsJsonVal *params, InsJsonWriter *w,
                                    int *err_code, const char **err_msg)
{
    if (strcmp(method, "Inspector.hello") == 0) {
        write_hello(ins, w);
        return true;
    }
    if (strcmp(method, "Inspector.aiSnapshot") == 0) {
        write_ai_snapshot(ins, params, w);
        return true;
    }
    if (strcmp(method, "Inspector.subscribe") == 0) {
        InsClient *cl = find_client(ins, client_id);
        if (!cl) { aster_inspector_client_connected(ins, client_id); cl = find_client(ins, client_id); }
        if (!cl) { *err_code = -32000; *err_msg = "client table full"; return true; }
        uint32_t mask = parse_sub_mask(ins_jp_get(params, "events"));
        cl->subs |= mask;
        int64_t every = 0;
        if (ins_jp_i64(ins_jp_get(params, "frameEveryN"), &every) && every >= 1 && every <= 1000) {
            cl->frame_every_n = (uint32_t)every;
        }
        if (mask & INS_SUB_PROFILER_FRAME) {
            ins->prof.active = true;
        }
        ins_jw_obj_begin(w);
        ins_jw_key(w, "mask"); ins_jw_u64(w, cl->subs);
        ins_jw_key(w, "frameEveryN"); ins_jw_u64(w, cl->frame_every_n);
        ins_jw_obj_end(w);
        return true;
    }
    if (strcmp(method, "Inspector.unsubscribe") == 0) {
        InsClient *cl = find_client(ins, client_id);
        if (cl) {
            const InsJsonVal *ev = ins_jp_get(params, "events");
            if (!ev) cl->subs = 0u;
            else cl->subs &= ~parse_sub_mask(ev);
        }
        ins_jw_obj_begin(w);
        ins_jw_key(w, "mask"); ins_jw_u64(w, cl ? cl->subs : 0u);
        ins_jw_obj_end(w);
        return true;
    }
    return false;
}

static void write_id_field(InsJsonWriter *w, const InsJsonVal *id)
{
    ins_jw_key(w, "id");
    if (!id) { ins_jw_null(w); return; }
    if (id->kind == INS_JV_INT) ins_jw_i64(w, id->i);
    else if (id->kind == INS_JV_DOUBLE) ins_jw_f64(w, id->d);
    else if (id->kind == INS_JV_STRING) ins_jw_strn(w, id->s, id->s_len);
    else ins_jw_null(w);
}

AsterStatus aster_inspector_on_message(AsterInspector *ins, uint32_t client_id,
                                       const char *json, size_t length)
{
    if (!ins || !json) return ASTER_INVALID;
    if (length > ins->max_message_bytes) {
        if (ins_can_send_to_client(ins, client_id)) {
            ins_jw_reset(&ins->out);
            ins_jw_obj_begin(&ins->out);
            ins_jw_key(&ins->out, "jsonrpc"); ins_jw_str(&ins->out, "2.0");
            ins_jw_key(&ins->out, "id"); ins_jw_null(&ins->out);
            ins_jw_key(&ins->out, "error");
            ins_jw_obj_begin(&ins->out);
            ins_jw_key(&ins->out, "code"); ins_jw_i64(&ins->out, -32600);
            ins_jw_key(&ins->out, "message"); ins_jw_str(&ins->out, "message exceeds max_message_bytes");
            ins_jw_obj_end(&ins->out);
            ins_jw_obj_end(&ins->out);
            if (!ins->out.oom) {
                (void)ins_send_to_client(ins, client_id, ins->out.data, ins->out.len);
            }
        }
        return ASTER_LIMIT;
    }

    InsJsonDoc doc;
    if (!ins_jp_parse(json, length, &doc) || !doc.root || doc.root->kind != INS_JV_OBJECT) {
        ins_jp_free(&doc);
        if (ins_can_send_to_client(ins, client_id)) {
            ins_jw_reset(&ins->out);
            ins_jw_obj_begin(&ins->out);
            ins_jw_key(&ins->out, "jsonrpc"); ins_jw_str(&ins->out, "2.0");
            ins_jw_key(&ins->out, "id"); ins_jw_null(&ins->out);
            ins_jw_key(&ins->out, "error");
            ins_jw_obj_begin(&ins->out);
            ins_jw_key(&ins->out, "code"); ins_jw_i64(&ins->out, -32700);
            ins_jw_key(&ins->out, "message"); ins_jw_str(&ins->out, "parse error");
            ins_jw_obj_end(&ins->out);
            ins_jw_obj_end(&ins->out);
            if (!ins->out.oom) {
                (void)ins_send_to_client(ins, client_id, ins->out.data, ins->out.len);
            }
        }
        return ASTER_OK;
    }

    const InsJsonVal *id = ins_jp_get(doc.root, "id");
    const char *method = NULL;
    size_t method_len = 0;
    const InsJsonVal *params = ins_jp_get(doc.root, "params");
    bool has_method = ins_jp_str(ins_jp_get(doc.root, "method"), &method, &method_len) && method_len > 0;

    InsJsonWriter result_w;
    ins_jw_init(&result_w);
    int err_code = 0;
    const char *err_msg = NULL;

    if (!has_method) {
        err_code = -32600;
        err_msg = "invalid request: missing method";
    } else if (!ins->view) {
        err_code = -32001;
        err_msg = "no active view attached";
    } else {
        bool handled =
            handle_inspector_domain(ins, client_id, method, params, &result_w, &err_code, &err_msg) ||
            ins_handle_dom_css(ins, method, params, &result_w, &err_code, &err_msg) ||
            ins_handle_layers(ins, method, params, &result_w, &err_code, &err_msg) ||
            ins_handle_memory(ins, method, params, &result_w, &err_code, &err_msg) ||
            ins_handle_profiler(ins, method, params, &result_w, &err_code, &err_msg) ||
            ins_handle_page_runtime(ins, client_id, method, params, &result_w, &err_code, &err_msg) ||
            ins_handle_resources_network(ins, method, params, &result_w, &err_code, &err_msg) ||
            ins_handle_application(ins, method, params, &result_w, &err_code, &err_msg) ||
            ins_handle_overlay(ins, method, params, &result_w, &err_code, &err_msg) ||
            ins_handle_hotreload(ins, method, params, &result_w, &err_code, &err_msg);
        if (!handled) {
            err_code = -32601;
            err_msg = "method not found";
        }
    }

    /* JSON-RPC 2.0: omit response only for notifications without id (unless error). */
    AsterStatus st = ASTER_OK;
    if ((id || err_code) && ins_can_send_to_client(ins, client_id)) {
        ins_jw_reset(&ins->out);
        ins_jw_obj_begin(&ins->out);
        ins_jw_key(&ins->out, "jsonrpc"); ins_jw_str(&ins->out, "2.0");
        write_id_field(&ins->out, id);
        if (err_code || result_w.oom) {
            ins_jw_key(&ins->out, "error");
            ins_jw_obj_begin(&ins->out);
            ins_jw_key(&ins->out, "code"); ins_jw_i64(&ins->out, result_w.oom ? -32002 : err_code);
            ins_jw_key(&ins->out, "message"); ins_jw_str(&ins->out, result_w.oom ? "out of memory" : (err_msg ? err_msg : "internal error"));
            ins_jw_obj_end(&ins->out);
        } else {
            ins_jw_key(&ins->out, "result");
            if (result_w.len > 0) ins_jw_raw(&ins->out, result_w.data, result_w.len);
            else ins_jw_null(&ins->out);
        }
        ins_jw_obj_end(&ins->out);
        if (!ins->out.oom) {
            st = ins_send_to_client(ins, client_id, ins->out.data, ins->out.len);
        }
    }

    ins_jw_free(&result_w);
    ins_jp_free(&doc);
    return st;
}
