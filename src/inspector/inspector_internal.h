/* Aster | A S T E R | Remote Inspector internals | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_INSPECTOR_INTERNAL_H
#define ASTER_INSPECTOR_INTERNAL_H

#include "aster/inspector.h"
#include "aster/acc2d.h"
#include "aster/selector.h"
#include "internal.h"
#include "prof_internal.h"
#include "view_internal.h"
#include "dom_internal.h"
#include "document_style.h"
#include "computed.h"
#include "properties.h"
#include "gfx_internal.h"
#include "meditation.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    INS_MAX_CLIENTS = 8,
    INS_MAX_HOT_UPLOADS = 4,
    INS_DEFAULT_MAX_MSG = 2 * 1024 * 1024,
    INS_JSON_MAX_DEPTH = 16,
    INS_SUB_PROFILER_FRAME = 1u << 0,
    INS_SUB_CONSOLE        = 1u << 1,
    INS_SUB_PAGE           = 1u << 2,
    INS_SUB_MEMORY         = 1u << 3,
    INS_SUB_SCREENCAST     = 1u << 4,
    INS_SUB_NETWORK        = 1u << 5,
    INS_SUB_OVERLAY        = 1u << 6,
    INS_SUB_HOTRELOAD      = 1u << 7
};

/* Host-heap growable byte buffer (never charged to inspected Aster instance). */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
    bool oom;
    bool need_comma[32];
    unsigned depth;
} InsJsonWriter;

void ins_jw_init(InsJsonWriter *w);
void ins_jw_reset(InsJsonWriter *w);
void ins_jw_free(InsJsonWriter *w);
void ins_jw_obj_begin(InsJsonWriter *w);
void ins_jw_obj_end(InsJsonWriter *w);
void ins_jw_arr_begin(InsJsonWriter *w);
void ins_jw_arr_end(InsJsonWriter *w);
void ins_jw_key(InsJsonWriter *w, const char *key);
void ins_jw_str(InsJsonWriter *w, const char *s);
void ins_jw_strn(InsJsonWriter *w, const char *s, size_t n);
void ins_jw_u64(InsJsonWriter *w, uint64_t v);
void ins_jw_i64(InsJsonWriter *w, int64_t v);
void ins_jw_f64(InsJsonWriter *w, double v);
void ins_jw_bool(InsJsonWriter *w, bool v);
void ins_jw_null(InsJsonWriter *w);
void ins_jw_raw(InsJsonWriter *w, const char *raw, size_t len);

/* Minimal safe JSON DOM for inbound JSON-RPC 2.0 requests. */
typedef enum {
    INS_JV_NULL = 0,
    INS_JV_BOOL,
    INS_JV_INT,
    INS_JV_DOUBLE,
    INS_JV_STRING,
    INS_JV_ARRAY,
    INS_JV_OBJECT
} InsJsonKind;

typedef struct InsJsonVal InsJsonVal;
typedef struct {
    char *key;
    size_t key_len;
    InsJsonVal *val;
} InsJsonProp;

struct InsJsonVal {
    InsJsonKind kind;
    bool b;
    int64_t i;
    double d;
    char *s;
    size_t s_len;
    InsJsonVal **items;
    size_t count;
    InsJsonProp *props;
};

typedef struct {
    InsJsonVal *root;
    /* Flat pool of allocated nodes for O(1) teardown */
    InsJsonVal **pool;
    size_t pool_len, pool_cap;
    char **strings;
    size_t str_len, str_cap;
} InsJsonDoc;

bool ins_jp_parse(const char *src, size_t len, InsJsonDoc *doc);
void ins_jp_free(InsJsonDoc *doc);
const InsJsonVal *ins_jp_get(const InsJsonVal *obj, const char *key);
bool ins_jp_str(const InsJsonVal *v, const char **out, size_t *out_len);
bool ins_jp_i64(const InsJsonVal *v, int64_t *out);
bool ins_jp_f64(const InsJsonVal *v, double *out);
bool ins_jp_bool(const InsJsonVal *v, bool *out);

typedef struct {
    uint32_t id;
    const AsterNode *node;
} InsNodeEntry;

typedef struct {
    bool active;
    uint32_t client_id;
    uint32_t subs;
    uint32_t frame_every_n;
    uint64_t frames_seen;
    bool sc_only_dirty;
    bool sc_force_next;
    uint64_t sc_min_interval_ns;
    uint64_t sc_last_sent_ns;
} InsClient;

typedef struct {
    bool active;
    uint32_t id;
    char *path;
    char sha256_hex[65];
    bool has_sha256;
    uint64_t expected_bytes;
    bool has_expected_bytes;
    uint8_t *data;
    size_t len;
    size_t cap;
} InsHotUpload;

struct AsterInspector {
    AsterView *view;
    Aster *prof_owner;
    AsterScript *script;
    const AsterDrawTarget *target;
    char video_driver[32];
    AsterInspectorTransport transport;
    size_t max_message_bytes;
    bool paused;
    bool quit_requested;
    uint32_t next_node_id;
    InsNodeEntry *nodes;
    size_t node_count, node_cap;
    InsClient clients[INS_MAX_CLIENTS];
    AsterProfRecorder prof;
    AsterNetRecord net_ring_storage[ASTER_NET_RING_SIZE];
    AsterHotpathStats last_hotpath;
    bool hotpath_primed;
    uint64_t last_alloc_failures;
    uint64_t frame_counter;
    uint64_t last_sc_paint_gen;
    uint64_t last_sc_doc_rev;
    uint32_t last_sc_w, last_sc_h;
    bool ov_show_box;
    bool ov_show_layers;
    bool ov_show_damage;
    bool ov_pick_mode;
    bool ov_dirty;
    uint32_t ov_selected_node;
    uint32_t ov_hover_node;
    uint32_t local_client_id;
    AsterInspectorLocalSend local_send;
    void *local_send_ctx;
    uint32_t next_upload_id;
    InsHotUpload uploads[INS_MAX_HOT_UPLOADS];
    InsJsonWriter out;
};

/* Shared helpers in inspector.c */
InsClient *ins_find_or_add_client(AsterInspector *ins, uint32_t client_id);
uint32_t ins_node_id(AsterInspector *ins, const AsterNode *node);
AsterNode *ins_resolve_node(const AsterInspector *ins, uint32_t node_id);
void ins_write_node_hint(InsJsonWriter *w, const AsterNode *node);
void ins_send_event(AsterInspector *ins, uint32_t sub_mask, const char *method,
                    void (*write_params)(AsterInspector *, InsJsonWriter *, const void *),
                    const void *user);
AsterStatus ins_send_to_client(AsterInspector *ins, uint32_t client_id, const char *json, size_t len);
bool ins_can_send_to_client(const AsterInspector *ins, uint32_t client_id);
void ins_write_error(InsJsonWriter *w, int code, const char *message);

/* Domain dispatchers (return true if handled; write result object or error into w) */
bool ins_handle_dom_css(AsterInspector *ins, const char *method, const InsJsonVal *params,
                        InsJsonWriter *w, int *err_code, const char **err_msg);
bool ins_handle_layers(AsterInspector *ins, const char *method, const InsJsonVal *params,
                       InsJsonWriter *w, int *err_code, const char **err_msg);
bool ins_handle_memory(AsterInspector *ins, const char *method, const InsJsonVal *params,
                       InsJsonWriter *w, int *err_code, const char **err_msg);
bool ins_handle_profiler(AsterInspector *ins, const char *method, const InsJsonVal *params,
                         InsJsonWriter *w, int *err_code, const char **err_msg);
bool ins_handle_page_runtime(AsterInspector *ins, uint32_t client_id, const char *method,
                             const InsJsonVal *params, InsJsonWriter *w,
                             int *err_code, const char **err_msg);
bool ins_handle_resources_network(AsterInspector *ins, const char *method, const InsJsonVal *params,
                                  InsJsonWriter *w, int *err_code, const char **err_msg);
bool ins_handle_application(AsterInspector *ins, const char *method, const InsJsonVal *params,
                            InsJsonWriter *w, int *err_code, const char **err_msg);
bool ins_handle_overlay(AsterInspector *ins, const char *method, const InsJsonVal *params,
                        InsJsonWriter *w, int *err_code, const char **err_msg);
bool ins_handle_hotreload(AsterInspector *ins, const char *method, const InsJsonVal *params,
                          InsJsonWriter *w, int *err_code, const char **err_msg);
void ins_hotreload_shutdown(AsterInspector *ins);
void ins_write_net_record(InsJsonWriter *w, const AsterNetRecord *r);
void ins_screencast_on_frame(AsterInspector *ins);

/* Shared snapshot writers for Inspector.aiSnapshot */
void ins_write_memory_budget(AsterInspector *ins, InsJsonWriter *w);
void ins_write_layers_tree(AsterInspector *ins, InsJsonWriter *w);
void ins_write_prof_summary(const AsterInspector *ins, InsJsonWriter *w, uint32_t limit);
void ins_write_frame_prof(InsJsonWriter *w, const AsterFrameProf *fp);
void ins_prof_attach(AsterInspector *ins);
void ins_prof_detach(AsterInspector *ins);

#endif /* ASTER_INSPECTOR_INTERNAL_H */
