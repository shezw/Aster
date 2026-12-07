/*
 * Aster | A S T E R
 * Embedded bridge internal structures | 2026-12-06
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#ifndef ASTER_EMB_INTERNAL_H
#define ASTER_EMB_INTERNAL_H

#include "aster/emb.h"
#include "aster/emb_config.h"
#include "internal.h"

typedef struct EmbProviderNode EmbProviderNode;
typedef struct EmbRequestNode EmbRequestNode;
typedef struct EmbSubNode EmbSubNode;
typedef struct EmbEventItem EmbEventItem;
typedef struct EmbRingNode EmbRingNode;
typedef struct EmbSystem EmbSystem;

struct EmbProviderNode {
    EmbProviderNode *next;
    uint64_t reg_id;
    char *name;
    char *custom_namespace;
    char *capabilities_json;
    AsterEmbDomain domain;
    bool is_default;
    bool active;
    AsterEmbProviderOps ops;
    void *ctx;
    AsterEmbValue state;
    bool has_state;
};

struct AsterEmbHandle {
    AsterEmbHandle *next;
    EmbSystem *sys;
    EmbProviderNode *provider;
    void *user_ctx;
    bool closed;
};

struct EmbRequestNode {
    EmbRequestNode *next;
    EmbSystem *sys;
    AsterEmbHandle *handle;
    uint64_t id;
    AsterEmbCompletion cb;
    void *ctx;
    AsterEmbError err;
    AsterEmbValue result;
    bool has_result;
    bool completed;
    bool cancelled;
    AsterDeferred deferred;
};

struct EmbEventItem {
    EmbEventItem *next;
    char *name;
    AsterEmbValue payload;
};

struct EmbSubNode {
    EmbSubNode *next;
    EmbSystem *sys;
    AsterEmbHandle *handle;
    EmbProviderNode *provider;
    uint64_t id;
    char *event_name; /* "*" matches any event */
    AsterEmbEventCallback cb;
    void *ctx;
    EmbEventItem *q_head;
    EmbEventItem *q_tail;
    size_t q_count;
    bool cancelled;
    AsterDeferred deferred;
};

struct EmbRingNode {
    EmbRingNode *next;
    EmbSystem *sys;
    AsterEmbHandle *handle;
    EmbProviderNode *provider;
    uint64_t id;
    char *source_name;
    AsterRing *ring;
    AsterEmbRingWatermark cb;
    void *ctx;
    bool closed;
    bool watermark_queued;
    AsterDeferred deferred;
};

struct EmbSystem {
    Aster *owner;
    AsterEmbLimits limits;
    AsterEmbStats stats;
    uint64_t next_id;
    EmbProviderNode *providers;
    AsterEmbHandle *handles;
    EmbRequestNode *requests;
    EmbSubNode *subs;
    EmbRingNode *rings;
};

EmbSystem *emb_ensure_system(Aster *a, AsterStatus *out_status);
char *emb_strdup(Aster *a, const char *s);
char *emb_strndup(Aster *a, const char *s, size_t len);
void emb_pump(void *sys_ptr);
void emb_handle_detach_requests(EmbSystem *s, AsterEmbHandle *h, AsterEmbErrorCode reason);
void emb_handle_detach_subs(EmbSystem *s, AsterEmbHandle *h);
void emb_handle_detach_rings(EmbSystem *s, AsterEmbHandle *h);
void emb_ring_node_free(EmbSystem *s, EmbRingNode *rn);

#endif /* ASTER_EMB_INTERNAL_H */
