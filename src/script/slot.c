/* Aster | Kernel SLOT ABI v1 Runtime | 2026-12-03
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "script_internal.h"
#include "qjs_modules.h"
#include "aster/slot_abi.h"
#include "document_style.h"
#include "../dom/edit.h"
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct AsterSlotRuntime AsterSlotRuntime;

typedef struct {
    uint16_t name_str;
    uint16_t val_str;
} SlotAttrDef;

typedef struct {
    uint8_t  kind;
    uint8_t  attr_count;
    uint16_t parent_idx;
    uint16_t name_or_text;
    uint16_t static_class;
    uint16_t action_mask;
    uint16_t action_id;
    uint32_t attr_offset;
} SlotNodeDef;

typedef struct {
    uint16_t node_count;
    uint16_t slot_count;
    uint16_t str_count;
    char *str_blob;
    uint32_t *str_offs;
    uint32_t *str_lens;
    SlotNodeDef *nodes;
    SlotAttrDef *attrs;
    uint16_t *slot_map;
    /* Recycled contiguous base_slot blocks for this blueprint */
    uint32_t *free_bases;
    uint32_t free_count;
    uint32_t free_cap;
} SlotBlueprint;

/* Compact 16-byte entry on 32-bit ARM -> 4 entries per 64B cache line */
typedef struct {
    AsterNode *node;
    uint32_t bp_id;
    uint16_t action_mask;
    uint16_t action_id;
    int32_t  item_key;
} SlotEntry;

typedef struct {
    int32_t  key;
    AsterNode *root;
    uint32_t base_slot;
} SlotListItem;

typedef struct {
    int32_t key;
    int32_t index; /* -1 = empty */
} SlotKeyBucket;

typedef struct {
    uint32_t list_slot;
    uint32_t anchor_slot;
    uint32_t bp_id;
    SlotListItem *items;
    uint32_t count;
    uint32_t cap;
    SlotListItem *pool;
    uint32_t pool_count;
    uint32_t pool_cap;
} SlotList;

typedef struct {
    uint32_t bp_id;
    AsterNode *root;
    uint32_t base_slot;
} SlotBranchEntry;

typedef struct {
    uint32_t branch_id;
    uint32_t active_bp;
    AsterNode *active_root;
    uint32_t active_base;
    SlotBranchEntry *cached;
    uint32_t cached_count;
    uint32_t cached_cap;
} SlotBranch;

struct AsterSlotRuntime {
    AsterScript *script;
    SlotBlueprint *bps;
    uint32_t bp_count;
    uint32_t bp_cap;

    SlotEntry *slots;
    uint32_t slot_count; /* 1-based slot IDs: valid range [1..slot_count] */
    uint32_t slot_cap;

    SlotList *lists;
    uint32_t list_count;
    uint32_t list_cap;

    SlotBranch *branches;
    uint32_t branch_count;
    uint32_t branch_cap;

    /* Reusable scratch buffers for listSync LIS (zero per-frame malloc) */
    int32_t *scratch_old_pos;
    int32_t *scratch_tails;
    int32_t *scratch_prev;
    uint8_t *scratch_in_lis;
    uint8_t *scratch_used_old;
    SlotListItem *scratch_next_items;
    uint32_t scratch_cap;
    SlotKeyBucket *scratch_ht;
    uint32_t scratch_ht_cap;

    /* Reusable scratch buffer for instantiate node pointers */
    AsterNode **inst_nodes;
    uint32_t inst_cap;

    JSValue action_handler;
    uint16_t active_action_mask;
};

static uint16_t rd_u16(const uint8_t *p)
{ return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); }

static uint32_t rd_u32(const uint8_t *p)
{ return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

static uint8_t *typed_array_bytes(JSContext *ctx, JSValueConst val, size_t *out_len, size_t expect_bpe)
{
    if (JS_IsNull(val) || JS_IsUndefined(val)) { *out_len = 0; return NULL; }
    size_t boff = 0, blen = 0, bpe = 0;
    JSValue ab = JS_GetTypedArrayBuffer(ctx, val, &boff, &blen, &bpe);
    if (JS_IsException(ab)) {
        /* Also accept raw ArrayBuffer */
        JS_FreeValue(ctx, JS_GetException(ctx));
        size_t sz = 0;
        uint8_t *ptr = JS_GetArrayBuffer(ctx, &sz, val);
        if (!ptr) { *out_len = 0; return NULL; }
        *out_len = sz;
        return ptr;
    }
    if (expect_bpe && bpe != expect_bpe) {
        JS_FreeValue(ctx, ab);
        *out_len = 0;
        return NULL;
    }
    size_t ab_sz = 0;
    uint8_t *base = JS_GetArrayBuffer(ctx, &ab_sz, ab);
    JS_FreeValue(ctx, ab);
    if (!base || boff + blen > ab_sz) { *out_len = 0; return NULL; }
    *out_len = blen;
    return base + boff;
}

static bool ensure_slot_cap(AsterSlotRuntime *rt, uint32_t need)
{
    if (need <= rt->slot_cap) return true;
    uint32_t cap = rt->slot_cap ? rt->slot_cap : 256u;
    while (cap < need) {
        if (cap > UINT32_MAX / 2u) return false;
        cap *= 2u;
    }
    SlotEntry *next = aster_reallocate(rt->script->owner, rt->slots, (size_t)cap * sizeof(*next));
    if (!next) return false;
    memset(next + rt->slot_cap, 0, (size_t)(cap - rt->slot_cap) * sizeof(*next));
    rt->slots = next;
    rt->slot_cap = cap;
    return true;
}

static uint32_t alloc_single_slot(AsterSlotRuntime *rt, AsterNode *node)
{
    if (!ensure_slot_cap(rt, rt->slot_count + 2u)) return 0;
    uint32_t id = ++rt->slot_count;
    if (aster_node_retain(node) != ASTER_OK) { --rt->slot_count; return 0; }
    rt->slots[id] = (SlotEntry){ .node = node, .bp_id = 0, .action_mask = 0, .action_id = 0, .item_key = 0 };
    node->slot_id = id;
    return id;
}

static SlotEntry *slot_get(AsterSlotRuntime *rt, uint32_t id)
{
    if (!id || id > rt->slot_count) return NULL;
    SlotEntry *e = &rt->slots[id];
    return e->node ? e : NULL;
}

static AsterStatus slot_set_inline_prop(AsterScript *s, AsterNode *node, CssProperty prop,
                                        AsterStringView key, AsterStringView val)
{
    CssDocumentStyle *styles = NULL;
    AsterStatus status = css_document_style_acquire(node->document, &styles);
    if (status != ASTER_OK) return status;
    bool fast_used = false;
    status = css_document_inline_set_prop(styles, node, prop, key, val, false, &fast_used);
    if (!fast_used && status == ASTER_OK) {
        const CssDeclarationBlock *block = NULL;
        status = css_document_inline(styles, node, &block);
        CssDeclarationBlock *replacement = NULL;
        if (status == ASTER_OK) status = css_block_clone(block, &replacement);
        bool changed = false;
        if (status == ASTER_OK) status = css_block_set_prop(replacement, prop, key, val, false, &changed);
        if (status == ASTER_OK && changed) {
            status = css_document_inline_commit(styles, node, replacement);
            if (status == ASTER_OK) replacement = NULL;
        }
        css_block_destroy(replacement);
    }
    (void)s;
    return status;
}

static AsterStatus slot_set_text_inplace(AsterNode *n, const char *text, size_t len)
{
    if (n->type == ASTER_NODE_TEXT) {
        if (n->data.length == len && (!len || !memcmp(html_string(&n->data), text, len)))
            return ASTER_OK;
        return aster_node_set_data(n, text, len);
    }
    if (n->first && n->first == n->last && n->first->type == ASTER_NODE_TEXT) {
        if (n->first->data.length == len && (!len || !memcmp(html_string(&n->first->data), text, len)))
            return ASTER_OK;
        if (len) return aster_node_set_data(n->first, text, len);
    }
    if (!n->first && len) {
        AsterNode *child = dom_new(n->document, ASTER_NODE_TEXT, ASTER_NS_NONE, NULL, text, len);
        if (!child) return ASTER_NOMEM;
        dom_insert(n, child, NULL);
        return ASTER_OK;
    }
    AsterNode *child = len ? dom_new(n->document, ASTER_NODE_TEXT, ASTER_NS_NONE, NULL, text, len) : NULL;
    if (len && !child) return ASTER_NOMEM;
    return dom_replace_all(n, child);
}

static AsterStatus slot_set_attr_checked(AsterNode *n, const char *name, const char *val, size_t len)
{
    bool present = false;
    AsterStringView cur = aster_node_attribute(n, name, &present);
    if (present && cur.length == len && (!len || !memcmp(cur.data, val, len))) return ASTER_OK;
    return aster_node_set_attribute(n, name, val, len);
}

static AsterStatus slot_toggle_class_token(AsterNode *n, const char *tok, size_t tok_len, bool enable)
{
    if (!tok_len) return ASTER_OK;
    bool present = false;
    AsterStringView cur = aster_node_attribute(n, "class", &present);
    const char *p = cur.data;
    size_t rem = cur.length;
    bool found = false;
    size_t match_start = 0, match_end = 0;
    size_t off = 0;
    while (off < rem) {
        while (off < rem && (p[off] == ' ' || p[off] == '\t' || p[off] == '\n' || p[off] == '\r')) ++off;
        size_t st = off;
        while (off < rem && p[off] != ' ' && p[off] != '\t' && p[off] != '\n' && p[off] != '\r') ++off;
        if (off - st == tok_len && !memcmp(p + st, tok, tok_len)) {
            found = true;
            match_start = st;
            match_end = off;
            break;
        }
    }
    if (enable && found) return ASTER_OK;
    if (!enable && !found) return ASTER_OK;

    char stack_buf[256];
    char *buf = stack_buf;
    size_t need = cur.length + tok_len + 2u;
    bool heap = need > sizeof(stack_buf);
    if (heap) {
        buf = aster_allocate(n->document->owner, need);
        if (!buf) return ASTER_NOMEM;
    }
    size_t out_len = 0;
    if (enable) {
        if (cur.length) {
            memcpy(buf, cur.data, cur.length);
            out_len = cur.length;
            buf[out_len++] = ' ';
        }
        memcpy(buf + out_len, tok, tok_len);
        out_len += tok_len;
    } else {
        size_t s0 = match_start;
        size_t e0 = match_end;
        if (s0 > 0 && p[s0 - 1] == ' ') --s0;
        else if (e0 < cur.length && p[e0] == ' ') ++e0;
        if (s0 > 0) { memcpy(buf, p, s0); out_len = s0; }
        if (e0 < cur.length) {
            memcpy(buf + out_len, p + e0, cur.length - e0);
            out_len += cur.length - e0;
        }
    }
    AsterStatus st = aster_node_set_attribute(n, "class", buf, out_len);
    if (heap) aster_free(n->document->owner, buf);
    return st;
}

static void destroy_bp_instance(AsterSlotRuntime *rt, uint32_t bp_id, uint32_t base_slot, AsterNode *root_opt);

static void purge_slot_list(AsterSlotRuntime *rt, SlotList *lst)
{
    if (!lst) return;
    /* Copy pointers out before recursive destroy_bp_instance (nested lists may touch rt->lists) */
    uint32_t bp_id = lst->bp_id;
    uint32_t cnt = lst->count;
    uint32_t pcnt = lst->pool_count;
    SlotListItem *items = lst->items;
    SlotListItem *pool = lst->pool;
    lst->count = 0;
    lst->pool_count = 0;
    lst->items = NULL;
    lst->cap = 0;
    lst->pool = NULL;
    lst->pool_cap = 0;
    for (uint32_t i = 0; i < cnt; ++i) {
        destroy_bp_instance(rt, bp_id, items[i].base_slot, items[i].root);
        if (items[i].root) aster_node_release(items[i].root);
    }
    for (uint32_t i = 0; i < pcnt; ++i) {
        destroy_bp_instance(rt, bp_id, pool[i].base_slot, pool[i].root);
        if (pool[i].root) aster_node_release(pool[i].root);
    }
    Aster *a = rt->script->owner;
    aster_free(a, items);
    aster_free(a, pool);
}

static void purge_lists_in_range(AsterSlotRuntime *rt, uint32_t base_slot, uint32_t slot_count)
{
    if (!slot_count || !rt->list_count) return;
    uint32_t end_slot = base_slot + slot_count - 1u;
    for (uint32_t i = 0; i < rt->list_count; ++i) {
        uint32_t ls = rt->lists[i].list_slot;
        if (ls >= base_slot && ls <= end_slot) {
            rt->lists[i].list_slot = 0;
            purge_slot_list(rt, &rt->lists[i]);
        }
    }
}

static AsterStatus instantiate_bp(AsterSlotRuntime *rt, uint32_t bp_id, AsterNode *parent, AsterNode *anchor,
                                  int32_t item_key, AsterNode **out_root, uint32_t *out_base)
{
    if (!bp_id || bp_id > rt->bp_count) return ASTER_INVALID;
    SlotBlueprint *bp = &rt->bps[bp_id - 1u];
    Aster *a = rt->script->owner;
    AsterDocument *doc = rt->script->document;

    if (bp->node_count > rt->inst_cap) {
        uint32_t cap = rt->inst_cap ? rt->inst_cap : 64u;
        while (cap < bp->node_count) cap *= 2u;
        AsterNode **arr = aster_reallocate(a, rt->inst_nodes, (size_t)cap * sizeof(*arr));
        if (!arr) return ASTER_NOMEM;
        rt->inst_nodes = arr;
        rt->inst_cap = cap;
    }

    uint32_t base = 0;
    bool reused_base = false;
    if (bp->slot_count) {
        if (bp->free_count) {
            base = bp->free_bases[--bp->free_count];
            reused_base = true;
        } else {
            if (!ensure_slot_cap(rt, rt->slot_count + bp->slot_count + 1u)) return ASTER_NOMEM;
            base = rt->slot_count + 1u;
            rt->slot_count += bp->slot_count;
        }
    }

    AsterNode *root = NULL;
    for (uint32_t i = 0; i < bp->node_count; ++i) {
        const SlotNodeDef *nd = &bp->nodes[i];
        AsterNode *n = NULL;
        const char *str = bp->str_blob + bp->str_offs[nd->name_or_text];
        size_t slen = bp->str_lens[nd->name_or_text];
        if (nd->kind == ASTER_SLOT_NODE_HTML) {
            n = dom_new(doc, ASTER_NODE_ELEMENT, ASTER_NS_HTML, str, NULL, 0);
        } else if (nd->kind == ASTER_SLOT_NODE_SVG) {
            n = dom_new(doc, ASTER_NODE_ELEMENT, ASTER_NS_SVG, str, NULL, 0);
        } else if (nd->kind == ASTER_SLOT_NODE_TEXT) {
            n = dom_new(doc, ASTER_NODE_TEXT, ASTER_NS_NONE, NULL, str, slen);
        } else {
            n = dom_new(doc, ASTER_NODE_COMMENT, ASTER_NS_NONE, NULL, str, slen);
        }
        if (!n) {
            if (root) dom_discard(root);
            if (bp->slot_count && !reused_base) rt->slot_count -= bp->slot_count;
            else if (reused_base) bp->free_bases[bp->free_count++] = base;
            return ASTER_NOMEM;
        }
        rt->inst_nodes[i] = n;
        n->slot_managed = true;
        if (nd->kind == ASTER_SLOT_NODE_HTML || nd->kind == ASTER_SLOT_NODE_SVG) {
            if (nd->static_class != 0xFFFFu) {
                const char *cls = bp->str_blob + bp->str_offs[nd->static_class];
                size_t clen = bp->str_lens[nd->static_class];
                AsterStatus st = aster_node_set_attribute(n, "class", cls, clen);
                if (st != ASTER_OK) {
                    if (root) dom_discard(root); else dom_discard(n);
                    if (bp->slot_count && !reused_base) rt->slot_count -= bp->slot_count;
                    else if (reused_base) bp->free_bases[bp->free_count++] = base;
                    return st;
                }
            }
            for (uint32_t k = 0; k < nd->attr_count; ++k) {
                const SlotAttrDef *ad = &bp->attrs[nd->attr_offset + k];
                const char *an = bp->str_blob + bp->str_offs[ad->name_str];
                const char *av = bp->str_blob + bp->str_offs[ad->val_str];
                size_t avl = bp->str_lens[ad->val_str];
                AsterStatus st = aster_node_set_attribute(n, an, av, avl);
                if (st != ASTER_OK) {
                    if (root) dom_discard(root); else dom_discard(n);
                    if (bp->slot_count && !reused_base) rt->slot_count -= bp->slot_count;
                    else if (reused_base) bp->free_bases[bp->free_count++] = base;
                    return st;
                }
            }
        }
        if (nd->parent_idx == 0xFFFFu) {
            root = n;
        } else {
            dom_insert(rt->inst_nodes[nd->parent_idx], n, NULL);
        }
    }

    for (uint32_t k = 0; k < bp->slot_count; ++k) {
        uint16_t nidx = bp->slot_map[k];
        AsterNode *n = rt->inst_nodes[nidx];
        const SlotNodeDef *nd = &bp->nodes[nidx];
        uint32_t sid = base + k;
        if (aster_node_retain(n) != ASTER_OK) {
            for (uint32_t r = 0; r < k; ++r) {
                AsterNode *rn = rt->slots[base + r].node;
                rn->slot_id = 0;
                aster_node_release(rn);
                rt->slots[base + r].node = NULL;
            }
            if (root) dom_discard(root);
            return ASTER_NOMEM;
        }
        n->slot_id = sid;
        rt->slots[sid] = (SlotEntry){
            .node = n,
            .bp_id = bp_id,
            .action_mask = nd->action_mask,
            .action_id = nd->action_id,
            .item_key = item_key
        };
        if (nd->action_mask) rt->active_action_mask |= nd->action_mask;
    }

    if (parent && root) dom_insert(parent, root, anchor);
    if (out_root) {
        if (root && aster_node_retain(root) != ASTER_OK) {
            destroy_bp_instance(rt, bp_id, base, root);
            return ASTER_NOMEM;
        }
        *out_root = root;
    }
    if (out_base) *out_base = base;
    return ASTER_OK;
}

static void destroy_bp_instance(AsterSlotRuntime *rt, uint32_t bp_id, uint32_t base_slot, AsterNode *root_opt)
{
    if (!bp_id || bp_id > rt->bp_count) return;
    SlotBlueprint *bp = &rt->bps[bp_id - 1u];
    bool owns_slots = bp->slot_count && base_slot && base_slot + bp->slot_count - 1u <= rt->slot_count &&
                      rt->slots[base_slot].bp_id == bp_id;
    AsterNode *root = root_opt;
    if (!root && owns_slots && rt->slots[base_slot].node) {
        root = rt->slots[base_slot].node;
    }
    if (owns_slots) {
        /* Purge any SlotLists owned by slots inside this instance BEFORE recycling its slot IDs */
        purge_lists_in_range(rt, base_slot, bp->slot_count);
    }
    if (root && root->parent) dom_unlink(root);
    if (owns_slots) {
        for (uint32_t k = 0; k < bp->slot_count; ++k) {
            SlotEntry *e = &rt->slots[base_slot + k];
            if (e->node) {
                if (e->node->slot_id == base_slot + k) e->node->slot_id = 0;
                aster_node_release(e->node);
                e->node = NULL;
            }
            e->action_mask = 0;
            e->action_id = 0;
            e->bp_id = 0;
            e->item_key = 0;
        }
        if (bp->free_count == bp->free_cap) {
            uint32_t ncap = bp->free_cap ? bp->free_cap * 2u : 32u;
            uint32_t *nb = aster_reallocate(rt->script->owner, bp->free_bases, (size_t)ncap * sizeof(*nb));
            if (nb) { bp->free_bases = nb; bp->free_cap = ncap; }
        }
        if (bp->free_count < bp->free_cap) bp->free_bases[bp->free_count++] = base_slot;
    }
}

static void retag_instance_key(AsterSlotRuntime *rt, uint32_t bp_id, uint32_t base_slot, int32_t key)
{
    if (!bp_id || bp_id > rt->bp_count || !base_slot) return;
    uint32_t sc = rt->bps[bp_id - 1u].slot_count;
    if (base_slot + sc - 1u > rt->slot_count) return;
    for (uint32_t k = 0; k < sc; ++k) rt->slots[base_slot + k].item_key = key;
}

/* ── JS API Methods ──────────────────────────────────────────────────────── */

static JSValue js_slot_define_blueprint(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = script_context(ctx);
    AsterSlotRuntime *rt = s->slot;
    if (!rt || argc < 1) return JS_ThrowTypeError(ctx, "Blueprint bytes required");

    size_t len = 0;
    const uint8_t *buf = typed_array_bytes(ctx, argv[0], &len, 1);
    if (!buf || len < 16u) return JS_ThrowTypeError(ctx, "Invalid ASTB blueprint buffer");
    if (buf[0] != ASTER_SLOT_ASTB_MAGIC0 || buf[1] != ASTER_SLOT_ASTB_MAGIC1 ||
        buf[2] != ASTER_SLOT_ASTB_MAGIC2 || buf[3] != ASTER_SLOT_ASTB_MAGIC3) {
        return JS_ThrowTypeError(ctx, "Invalid ASTB magic");
    }
    uint16_t ver = rd_u16(buf + 4);
    if (ver != ASTER_SLOT_ABI_VERSION) return JS_ThrowRangeError(ctx, "Unsupported ASTB version");
    uint16_t node_count = rd_u16(buf + 8);
    uint16_t slot_count = rd_u16(buf + 10);
    uint16_t str_count  = rd_u16(buf + 12);
    uint32_t str_bytes  = rd_u32(buf + 14);
    /* Wait: header is 18 bytes! Let's check exact layout:
     * 0..3: magic (4), 4..5: ver (2), 6..7: flags (2), 8..9: node_count (2),
     * 10..11: slot_count (2), 12..13: str_count (2), 14..17: str_bytes (4) -> total 18 bytes!
     * Wait: align header to 20 bytes (pad u16 at 18..19) so offsets[] is 4-byte aligned! */
    if (len < 20u) return JS_ThrowTypeError(ctx, "Truncated ASTB header");
    size_t pos = 20u;
    size_t offs_bytes = (size_t)(str_count + 1u) * 4u;
    if (pos + offs_bytes + str_bytes > len) return JS_ThrowRangeError(ctx, "Truncated ASTB string table");

    Aster *a = s->owner;
    SlotBlueprint bp;
    memset(&bp, 0, sizeof(bp));
    bp.node_count = node_count;
    bp.slot_count = slot_count;
    bp.str_count  = str_count;

    /* Copy strings with NUL terminators so every entry is a safe C string */
    bp.str_offs = aster_allocate(a, (size_t)(str_count ? str_count : 1u) * sizeof(uint32_t));
    bp.str_lens = aster_allocate(a, (size_t)(str_count ? str_count : 1u) * sizeof(uint32_t));
    bp.str_blob = aster_allocate(a, (size_t)str_bytes + (size_t)str_count + 1u);
    if (!bp.str_offs || !bp.str_lens || !bp.str_blob) goto nomem;

    const uint8_t *raw_offs = buf + pos;
    const uint8_t *raw_blob = buf + pos + offs_bytes;
    uint32_t dst_off = 0;
    for (uint32_t i = 0; i < str_count; ++i) {
        uint32_t o0 = rd_u32(raw_offs + (size_t)i * 4u);
        uint32_t o1 = rd_u32(raw_offs + (size_t)(i + 1u) * 4u);
        if (o1 < o0 || o1 > str_bytes) goto bad;
        uint32_t sl = o1 - o0;
        bp.str_offs[i] = dst_off;
        bp.str_lens[i] = sl;
        if (sl) memcpy(bp.str_blob + dst_off, raw_blob + o0, sl);
        bp.str_blob[dst_off + sl] = '\0';
        dst_off += sl + 1u;
    }
    pos += offs_bytes + str_bytes;

    /* First pass: parse nodes and count total static attributes */
    bp.nodes = node_count ? aster_allocate(a, (size_t)node_count * sizeof(*bp.nodes)) : NULL;
    if (node_count && !bp.nodes) goto nomem;

    size_t scan = pos;
    uint32_t total_attrs = 0;
    for (uint32_t i = 0; i < node_count; ++i) {
        if (scan + 12u > len) goto bad;
        uint8_t ac = buf[scan + 1];
        scan += 12u + (size_t)ac * 4u;
        if (scan > len) goto bad;
        total_attrs += ac;
    }
    if (scan + (size_t)slot_count * 2u > len) goto bad;

    bp.attrs = total_attrs ? aster_allocate(a, (size_t)total_attrs * sizeof(*bp.attrs)) : NULL;
    if (total_attrs && !bp.attrs) goto nomem;

    uint32_t attr_cur = 0;
    for (uint32_t i = 0; i < node_count; ++i) {
        uint8_t kind = buf[pos];
        uint8_t ac   = buf[pos + 1];
        uint16_t par = rd_u16(buf + pos + 2);
        uint16_t nm  = rd_u16(buf + pos + 4);
        uint16_t cls = rd_u16(buf + pos + 6);
        uint16_t am  = rd_u16(buf + pos + 8);
        uint16_t aid = rd_u16(buf + pos + 10);
        pos += 12u;
        if (kind > ASTER_SLOT_NODE_COMMENT || nm >= str_count) goto bad;
        if (par != 0xFFFFu && par >= i) goto bad;
        if (cls != 0xFFFFu && cls >= str_count) goto bad;
        bp.nodes[i] = (SlotNodeDef){
            .kind = kind, .attr_count = ac, .parent_idx = par,
            .name_or_text = nm, .static_class = cls,
            .action_mask = am, .action_id = aid, .attr_offset = attr_cur
        };
        for (uint32_t k = 0; k < ac; ++k) {
            uint16_t an = rd_u16(buf + pos);
            uint16_t av = rd_u16(buf + pos + 2);
            pos += 4u;
            if (an >= str_count || av >= str_count) goto bad;
            bp.attrs[attr_cur++] = (SlotAttrDef){ .name_str = an, .val_str = av };
        }
    }

    bp.slot_map = slot_count ? aster_allocate(a, (size_t)slot_count * sizeof(uint16_t)) : NULL;
    if (slot_count && !bp.slot_map) goto nomem;
    for (uint32_t k = 0; k < slot_count; ++k) {
        uint16_t idx = rd_u16(buf + pos);
        pos += 2u;
        if (idx >= node_count) goto bad;
        bp.slot_map[k] = idx;
    }

    if (rt->bp_count == rt->bp_cap) {
        uint32_t ncap = rt->bp_cap ? rt->bp_cap * 2u : 16u;
        SlotBlueprint *nb = aster_reallocate(a, rt->bps, (size_t)ncap * sizeof(*nb));
        if (!nb) goto nomem;
        rt->bps = nb;
        rt->bp_cap = ncap;
    }
    rt->bps[rt->bp_count++] = bp;
    return JS_NewUint32(ctx, rt->bp_count);

bad:
    aster_free(a, bp.str_offs); aster_free(a, bp.str_lens); aster_free(a, bp.str_blob);
    aster_free(a, bp.nodes); aster_free(a, bp.attrs); aster_free(a, bp.slot_map);
    return JS_ThrowRangeError(ctx, "Malformed ASTB blueprint");
nomem:
    aster_free(a, bp.str_offs); aster_free(a, bp.str_lens); aster_free(a, bp.str_blob);
    aster_free(a, bp.nodes); aster_free(a, bp.attrs); aster_free(a, bp.slot_map);
    return JS_ThrowOutOfMemory(ctx);
}

static JSValue js_slot_mount_root(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = script_context(ctx);
    AsterSlotRuntime *rt = s->slot;
    if (!rt || argc < 1) return JS_ThrowTypeError(ctx, "Root node required");
    AsterNode *n = script_node(ctx, argv[0]);
    if (!n) return JS_EXCEPTION;
    if (n->slot_id) return JS_NewUint32(ctx, n->slot_id);
    uint32_t id = alloc_single_slot(rt, n);
    if (!id) return JS_ThrowOutOfMemory(ctx);
    return JS_NewUint32(ctx, id);
}

static JSValue js_slot_instantiate(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = script_context(ctx);
    AsterSlotRuntime *rt = s->slot;
    if (!rt || argc < 2) return JS_ThrowTypeError(ctx, "bpId and parentSlot required");
    uint32_t bp_id = 0, parent_slot = 0, anchor_slot = 0;
    if (JS_ToUint32(ctx, &bp_id, argv[0]) < 0 || JS_ToUint32(ctx, &parent_slot, argv[1]) < 0) return JS_EXCEPTION;
    if (argc >= 3 && !JS_IsUndefined(argv[2]) && !JS_IsNull(argv[2])) {
        if (JS_ToUint32(ctx, &anchor_slot, argv[2]) < 0) return JS_EXCEPTION;
    }
    SlotEntry *pe = slot_get(rt, parent_slot);
    if (!pe) return JS_ThrowRangeError(ctx, "Invalid parentSlot");
    AsterNode *parent_node = pe->node;
    AsterNode *anchor = anchor_slot ? (slot_get(rt, anchor_slot) ? slot_get(rt, anchor_slot)->node : NULL) : NULL;
    uint32_t base = 0;
    AsterStatus st = instantiate_bp(rt, bp_id, parent_node, anchor, 0, NULL, &base);
    if (st != ASTER_OK) return script_status(ctx, st);
    return JS_NewUint32(ctx, base);
}

static JSValue js_slot_destroy_instance(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = script_context(ctx);
    AsterSlotRuntime *rt = s->slot;
    if (!rt || argc < 2) return JS_UNDEFINED;
    uint32_t bp_id = 0, base_slot = 0;
    if (JS_ToUint32(ctx, &bp_id, argv[0]) < 0 || JS_ToUint32(ctx, &base_slot, argv[1]) < 0) return JS_EXCEPTION;
    destroy_bp_instance(rt, bp_id, base_slot, NULL);
    return JS_UNDEFINED;
}

static JSValue js_slot_set_action(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = script_context(ctx);
    AsterSlotRuntime *rt = s->slot;
    if (!rt || argc < 3) return JS_ThrowTypeError(ctx, "slotId, mask, actionId required");
    uint32_t sid = 0, mask = 0, aid = 0;
    int32_t key = 0;
    if (JS_ToUint32(ctx, &sid, argv[0]) < 0 || JS_ToUint32(ctx, &mask, argv[1]) < 0 || JS_ToUint32(ctx, &aid, argv[2]) < 0)
        return JS_EXCEPTION;
    if (argc >= 4 && !JS_IsUndefined(argv[3])) {
        if (JS_ToInt32(ctx, &key, argv[3]) < 0) return JS_EXCEPTION;
    }
    SlotEntry *e = slot_get(rt, sid);
    if (!e) return JS_ThrowRangeError(ctx, "Invalid slotId");
    e->action_mask = (uint16_t)mask;
    e->action_id = (uint16_t)aid;
    e->item_key = key;
    rt->active_action_mask |= (uint16_t)mask;
    return JS_UNDEFINED;
}

static JSValue js_slot_set_action_handler(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = script_context(ctx);
    AsterSlotRuntime *rt = s->slot;
    if (!rt) return JS_UNDEFINED;
    JS_FreeValue(ctx, rt->action_handler);
    if (argc >= 1 && JS_IsFunction(ctx, argv[0])) {
        rt->action_handler = JS_DupValue(ctx, argv[0]);
    } else {
        rt->action_handler = JS_UNDEFINED;
    }
    return JS_UNDEFINED;
}

static bool get_str_elem(JSContext *ctx, JSValueConst strs, uint32_t idx,
                         JSValue *out_val, const char **out_ptr, size_t *out_len, bool *out_free)
{
    *out_val = JS_GetPropertyUint32(ctx, strs, idx);
    if (JS_IsException(*out_val)) return false;
    if (aster_qjs_ascii_view(*out_val, out_ptr, out_len)) {
        *out_free = false;
        return true;
    }
    *out_ptr = JS_ToCStringLen(ctx, out_len, *out_val);
    if (!*out_ptr) { JS_FreeValue(ctx, *out_val); *out_val = JS_UNDEFINED; return false; }
    *out_free = true;
    return true;
}

static void free_str_elem(JSContext *ctx, JSValue val, const char *ptr, bool need_free)
{
    if (need_free) JS_FreeCString(ctx, ptr);
    JS_FreeValue(ctx, val);
}

static size_t format_f32_clean(char *buf, size_t cap, float v)
{
    float r = roundf(v);
    if (fabsf(v - r) < 1e-4f && fabsf(r) < 1e7f) {
        int n = snprintf(buf, cap, "%d", (int)r);
        return n > 0 ? (size_t)n : 0;
    }
    int n = snprintf(buf, cap, "%.2f", (double)v);
    return n > 0 ? (size_t)n : 0;
}

static JSValue js_slot_commit(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = script_context(ctx);
    AsterSlotRuntime *rt = s->slot;
    if (!rt || argc < 1) return JS_UNDEFINED;

    size_t ops_bytes = 0, f32_bytes = 0;
    const uint32_t *ops = (const uint32_t *)typed_array_bytes(ctx, argv[0], &ops_bytes, 4);
    if (!ops || !ops_bytes) return JS_UNDEFINED;
    const float *f32s = (argc >= 2) ? (const float *)typed_array_bytes(ctx, argv[1], &f32_bytes, 4) : NULL;
    uint32_t f32_count = (uint32_t)(f32_bytes / 4u);
    JSValueConst strs = (argc >= 3) ? argv[2] : JS_UNDEFINED;
    uint32_t op_count = (uint32_t)(ops_bytes / 16u);
    if (argc >= 4 && !JS_IsUndefined(argv[3])) {
        uint32_t req = 0;
        if (JS_ToUint32(ctx, &req, argv[3]) < 0) return JS_EXCEPTION;
        if (req < op_count) op_count = req;
    }

    uint64_t hp0 = s->hotpath_enabled ? aster_now_ns(s->owner) : 0;
    AsterStatus st = ASTER_OK;

    for (uint32_t i = 0; i < op_count && st == ASTER_OK; ++i) {
        uint32_t hdr = ops[i * 4u + 0u];
        uint32_t sid = ops[i * 4u + 1u];
        uint32_t a   = ops[i * 4u + 2u];
        uint32_t b   = ops[i * 4u + 3u];
        uint32_t op  = hdr & 0xFFu;
        uint32_t sub = (hdr >> 8) & 0xFFu;
        uint32_t aux = (hdr >> 16) & 0xFFFFu;
        if (op == ASTER_SLOT_OP_NOP) continue;

        SlotEntry *e = slot_get(rt, sid);
        if (!e) continue;
        AsterNode *n = e->node;

        switch (op) {
        case ASTER_SLOT_OP_SET_TEXT: {
            JSValue sv = JS_UNDEFINED; const char *sp = NULL; size_t sl = 0; bool fr = false;
            if (!get_str_elem(ctx, strs, a, &sv, &sp, &sl, &fr)) return JS_EXCEPTION;
            st = slot_set_text_inplace(n, sp, sl);
            free_str_elem(ctx, sv, sp, fr);
            break;
        }
        case ASTER_SLOT_OP_SET_TEXT_I32: {
            char buf[24];
            int len = snprintf(buf, sizeof(buf), "%" PRId32, (int32_t)a);
            if (len > 0) st = slot_set_text_inplace(n, buf, (size_t)len);
            break;
        }
        case ASTER_SLOT_OP_SET_TEXT_FMT: {
            JSValue sv = JS_UNDEFINED; const char *tpl = NULL; size_t tlen = 0; bool fr = false;
            if (!get_str_elem(ctx, strs, a, &sv, &tpl, &tlen, &fr)) return JS_EXCEPTION;
            char out[256];
            size_t opos = 0;
            uint32_t argi = 0;
            for (size_t ti = 0; ti < tlen && opos + 1u < sizeof(out); ) {
                if (tpl[ti] == '%' && ti + 1u < tlen) {
                    char c1 = tpl[ti + 1u];
                    if (c1 == '%') {
                        out[opos++] = '%';
                        ti += 2u;
                        continue;
                    }
                    if (c1 == 'd' || c1 == 'f') {
                        float fv = (f32s && b + argi < f32_count && argi < sub) ? f32s[b + argi] : 0.0f;
                        ++argi;
                        int w = (c1 == 'd')
                            ? snprintf(out + opos, sizeof(out) - opos, "%d", (int)roundf(fv))
                            : snprintf(out + opos, sizeof(out) - opos, "%.1f", (double)fv);
                        if (w > 0) opos += ((size_t)w < sizeof(out) - opos) ? (size_t)w : (sizeof(out) - opos - 1u);
                        ti += 2u;
                        continue;
                    }
                }
                out[opos++] = tpl[ti++];
            }
            free_str_elem(ctx, sv, tpl, fr);
            st = slot_set_text_inplace(n, out, opos);
            break;
        }
        case ASTER_SLOT_OP_SET_CLASS: {
            JSValue sv = JS_UNDEFINED; const char *sp = NULL; size_t sl = 0; bool fr = false;
            if (!get_str_elem(ctx, strs, a, &sv, &sp, &sl, &fr)) return JS_EXCEPTION;
            st = slot_set_attr_checked(n, "class", sp, sl);
            free_str_elem(ctx, sv, sp, fr);
            break;
        }
        case ASTER_SLOT_OP_TOGGLE_CLASS: {
            JSValue sv = JS_UNDEFINED; const char *sp = NULL; size_t sl = 0; bool fr = false;
            if (!get_str_elem(ctx, strs, a, &sv, &sp, &sl, &fr)) return JS_EXCEPTION;
            st = slot_toggle_class_token(n, sp, sl, b != 0);
            free_str_elem(ctx, sv, sp, fr);
            break;
        }
        case ASTER_SLOT_OP_SET_ATTR: {
            JSValue nv = JS_UNDEFINED; const char *np = NULL; size_t nl = 0; bool nfr = false;
            if (!get_str_elem(ctx, strs, a, &nv, &np, &nl, &nfr)) return JS_EXCEPTION;
            if (b == 0xFFFFFFFFu) {
                st = aster_node_remove_attribute(n, np);
            } else {
                JSValue vv = JS_UNDEFINED; const char *vp = NULL; size_t vl = 0; bool vfr = false;
                if (!get_str_elem(ctx, strs, b, &vv, &vp, &vl, &vfr)) {
                    free_str_elem(ctx, nv, np, nfr);
                    return JS_EXCEPTION;
                }
                st = slot_set_attr_checked(n, np, vp, vl);
                free_str_elem(ctx, vv, vp, vfr);
            }
            free_str_elem(ctx, nv, np, nfr);
            break;
        }
        case ASTER_SLOT_OP_SET_STYLE_F32: {
            if (!f32s || b >= f32_count) break;
            float v0 = f32s[b];
            char buf[80];
            size_t bl = 0;
            CssProperty prop = CSS_PROPERTY_COUNT;
            AsterStringView key = { "", 0 };
            switch (a) {
            case ASTER_SLOT_STYLE_OPACITY:
                prop = CSS_OPACITY; key = (AsterStringView){ "opacity", 7 };
                bl = format_f32_clean(buf, sizeof(buf), v0);
                break;
            case ASTER_SLOT_STYLE_WIDTH_PX:
                prop = CSS_WIDTH; key = (AsterStringView){ "width", 5 };
                bl = (size_t)snprintf(buf, sizeof(buf), "%.2fpx", (double)v0);
                break;
            case ASTER_SLOT_STYLE_HEIGHT_PX:
                prop = CSS_HEIGHT; key = (AsterStringView){ "height", 6 };
                bl = (size_t)snprintf(buf, sizeof(buf), "%.2fpx", (double)v0);
                break;
            case ASTER_SLOT_STYLE_LEFT_PX:
                prop = CSS_LEFT; key = (AsterStringView){ "left", 4 };
                bl = (size_t)snprintf(buf, sizeof(buf), "%.2fpx", (double)v0);
                break;
            case ASTER_SLOT_STYLE_TOP_PX:
                prop = CSS_TOP; key = (AsterStringView){ "top", 3 };
                bl = (size_t)snprintf(buf, sizeof(buf), "%.2fpx", (double)v0);
                break;
            case ASTER_SLOT_STYLE_TRANSLATE_X:
                prop = CSS_TRANSFORM; key = (AsterStringView){ "transform", 9 };
                bl = (size_t)snprintf(buf, sizeof(buf), "translateX(%.2fpx)", (double)v0);
                break;
            case ASTER_SLOT_STYLE_TRANSLATE_Y:
                prop = CSS_TRANSFORM; key = (AsterStringView){ "transform", 9 };
                bl = (size_t)snprintf(buf, sizeof(buf), "translateY(%.2fpx)", (double)v0);
                break;
            case ASTER_SLOT_STYLE_ROTATE_DEG:
                prop = CSS_TRANSFORM; key = (AsterStringView){ "transform", 9 };
                bl = (size_t)snprintf(buf, sizeof(buf), "rotate(%.2fdeg)", (double)v0);
                break;
            case ASTER_SLOT_STYLE_TX_ROTATE: {
                float v1 = (b + 1u < f32_count) ? f32s[b + 1u] : 0.0f;
                prop = CSS_TRANSFORM; key = (AsterStringView){ "transform", 9 };
                bl = (size_t)snprintf(buf, sizeof(buf), "translateX(%.1fpx) rotate(%.1fdeg)", (double)v0, (double)v1);
                break;
            }
            case ASTER_SLOT_STYLE_TX_TY: {
                float v1 = (b + 1u < f32_count) ? f32s[b + 1u] : 0.0f;
                prop = CSS_TRANSFORM; key = (AsterStringView){ "transform", 9 };
                bl = (size_t)snprintf(buf, sizeof(buf), "translate3d(%.1fpx,%.1fpx,0)", (double)v0, (double)v1);
                break;
            }
            case ASTER_SLOT_STYLE_SCALE:
                prop = CSS_TRANSFORM; key = (AsterStringView){ "transform", 9 };
                bl = (size_t)snprintf(buf, sizeof(buf), "scale(%.3f)", (double)v0);
                break;
            default:
                break;
            }
            if (key.length && bl < sizeof(buf)) {
                st = slot_set_inline_prop(s, n, prop, key, (AsterStringView){ buf, bl });
            }
            break;
        }
        case ASTER_SLOT_OP_SET_STYLE_VAR: {
            if (!f32s || b >= f32_count) break;
            JSValue nv = JS_UNDEFINED; const char *np = NULL; size_t nl = 0; bool nfr = false;
            if (!get_str_elem(ctx, strs, a, &nv, &np, &nl, &nfr)) return JS_EXCEPTION;
            char buf[48];
            size_t bl = format_f32_clean(buf, sizeof(buf) - 4u, f32s[b]);
            if (sub == ASTER_SLOT_UNIT_PX) { memcpy(buf + bl, "px", 2); bl += 2; }
            else if (sub == ASTER_SLOT_UNIT_PCT) { buf[bl++] = '%'; }
            else if (sub == ASTER_SLOT_UNIT_DEG) { memcpy(buf + bl, "deg", 3); bl += 3; }
            buf[bl] = '\0';
            st = slot_set_inline_prop(s, n, CSS_PROPERTY_COUNT, (AsterStringView){ np, nl }, (AsterStringView){ buf, bl });
            free_str_elem(ctx, nv, np, nfr);
            break;
        }
        case ASTER_SLOT_OP_SET_SVG_F32: {
            if (!f32s || b >= f32_count) break;
            char buf[80];
            size_t bl = 0;
            const char *aname = NULL;
            JSValue nv = JS_UNDEFINED; const char *np = NULL; size_t nl = 0; bool nfr = false;
            switch (a) {
            case ASTER_SLOT_SVG_STROKE_DASHOFFSET:
                aname = "stroke-dashoffset";
                bl = format_f32_clean(buf, sizeof(buf), f32s[b]);
                break;
            case ASTER_SLOT_SVG_ROTATE_3: {
                float d = f32s[b];
                float cx = (b + 1u < f32_count) ? f32s[b + 1u] : 0.0f;
                float cy = (b + 2u < f32_count) ? f32s[b + 2u] : 0.0f;
                aname = "transform";
                bl = (size_t)snprintf(buf, sizeof(buf), "rotate(%.1f %.1f %.1f)", (double)d, (double)cx, (double)cy);
                break;
            }
            case ASTER_SLOT_SVG_CX:     aname = "cx";     bl = format_f32_clean(buf, sizeof(buf), f32s[b]); break;
            case ASTER_SLOT_SVG_CY:     aname = "cy";     bl = format_f32_clean(buf, sizeof(buf), f32s[b]); break;
            case ASTER_SLOT_SVG_R:      aname = "r";      bl = format_f32_clean(buf, sizeof(buf), f32s[b]); break;
            case ASTER_SLOT_SVG_X:      aname = "x";      bl = format_f32_clean(buf, sizeof(buf), f32s[b]); break;
            case ASTER_SLOT_SVG_Y:      aname = "y";      bl = format_f32_clean(buf, sizeof(buf), f32s[b]); break;
            case ASTER_SLOT_SVG_WIDTH:  aname = "width";  bl = format_f32_clean(buf, sizeof(buf), f32s[b]); break;
            case ASTER_SLOT_SVG_HEIGHT: aname = "height"; bl = format_f32_clean(buf, sizeof(buf), f32s[b]); break;
            default:
                if (!get_str_elem(ctx, strs, aux, &nv, &np, &nl, &nfr)) return JS_EXCEPTION;
                aname = np;
                bl = format_f32_clean(buf, sizeof(buf), f32s[b]);
                break;
            }
            if (aname && bl < sizeof(buf)) st = slot_set_attr_checked(n, aname, buf, bl);
            if (np) free_str_elem(ctx, nv, np, nfr);
            break;
        }
        case ASTER_SLOT_OP_SET_CTRL_VAL: {
            JSValue sv = JS_UNDEFINED; const char *sp = NULL; size_t sl = 0; bool fr = false;
            if (!get_str_elem(ctx, strs, a, &sv, &sp, &sl, &fr)) return JS_EXCEPTION;
            st = dom_edit_set(n, sp, sl);
            free_str_elem(ctx, sv, sp, fr);
            break;
        }
        case ASTER_SLOT_OP_SET_VISIBLE: {
            st = slot_toggle_class_token(n, "is-hidden", 9u, a == 0);
            break;
        }
        case ASTER_SLOT_OP_SET_STYLE_STR: {
            JSValue nv = JS_UNDEFINED, vv = JS_UNDEFINED;
            const char *np = NULL, *vp = NULL; size_t nl = 0, vl = 0; bool nfr = false, vfr = false;
            if (!get_str_elem(ctx, strs, a, &nv, &np, &nl, &nfr)) return JS_EXCEPTION;
            if (!get_str_elem(ctx, strs, b, &vv, &vp, &vl, &vfr)) {
                free_str_elem(ctx, nv, np, nfr);
                return JS_EXCEPTION;
            }
            AsterStringView kv = { np, nl };
            st = slot_set_inline_prop(s, n, css_property_find(kv), kv, (AsterStringView){ vp, vl });
            free_str_elem(ctx, vv, vp, vfr);
            free_str_elem(ctx, nv, np, nfr);
            break;
        }
        default:
            break;
        }
    }

    if (hp0) {
        s->hotpath.set_attr_ns += aster_now_ns(s->owner) - hp0;
        s->hotpath.set_attr_cnt += op_count;
    }
    return st == ASTER_OK ? JS_UNDEFINED : script_status(ctx, st);
}

/* ── Keyed List Sync with C-Side O(N log N) LIS + Detached Instance Pool ─── */

static bool ensure_list_scratch(AsterSlotRuntime *rt, uint32_t n, uint32_t old_n)
{
    Aster *a = rt->script->owner;
    uint32_t need = n > old_n ? n : old_n;
    if (need < 16u) need = 16u;
    if (need > rt->scratch_cap) {
        uint32_t cap = rt->scratch_cap ? rt->scratch_cap : 64u;
        while (cap < need) cap *= 2u;
        int32_t *op = aster_reallocate(a, rt->scratch_old_pos, (size_t)cap * sizeof(*op));
        int32_t *tl = aster_reallocate(a, rt->scratch_tails, (size_t)cap * sizeof(*tl));
        int32_t *pr = aster_reallocate(a, rt->scratch_prev, (size_t)cap * sizeof(*pr));
        uint8_t *il = aster_reallocate(a, rt->scratch_in_lis, (size_t)cap * sizeof(*il));
        uint8_t *uo = aster_reallocate(a, rt->scratch_used_old, (size_t)cap * sizeof(*uo));
        SlotListItem *ni = aster_reallocate(a, rt->scratch_next_items, (size_t)cap * sizeof(*ni));
        if (!op || !tl || !pr || !il || !uo || !ni) return false;
        rt->scratch_old_pos = op;
        rt->scratch_tails = tl;
        rt->scratch_prev = pr;
        rt->scratch_in_lis = il;
        rt->scratch_used_old = uo;
        rt->scratch_next_items = ni;
        rt->scratch_cap = cap;
    }
    uint32_t ht_need = old_n * 2u + 8u;
    uint32_t ht_cap = 32u;
    while (ht_cap < ht_need) ht_cap *= 2u;
    if (ht_cap > rt->scratch_ht_cap) {
        SlotKeyBucket *ht = aster_reallocate(a, rt->scratch_ht, (size_t)ht_cap * sizeof(*ht));
        if (!ht) return false;
        rt->scratch_ht = ht;
        rt->scratch_ht_cap = ht_cap;
    }
    return true;
}

static uint32_t key_hash(int32_t k)
{
    uint32_t x = (uint32_t)k;
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static SlotList *find_or_create_list(AsterSlotRuntime *rt, uint32_t list_slot, uint32_t anchor_slot, uint32_t bp_id)
{
    SlotList *free_slot = NULL;
    for (uint32_t i = 0; i < rt->list_count; ++i) {
        if (rt->lists[i].list_slot == list_slot && rt->lists[i].anchor_slot == anchor_slot) return &rt->lists[i];
        if (rt->lists[i].list_slot == 0 && !free_slot) free_slot = &rt->lists[i];
    }
    if (free_slot) {
        memset(free_slot, 0, sizeof(*free_slot));
        free_slot->list_slot = list_slot;
        free_slot->anchor_slot = anchor_slot;
        free_slot->bp_id = bp_id;
        return free_slot;
    }
    if (rt->list_count == rt->list_cap) {
        uint32_t ncap = rt->list_cap ? rt->list_cap * 2u : 8u;
        SlotList *nl = aster_reallocate(rt->script->owner, rt->lists, (size_t)ncap * sizeof(*nl));
        if (!nl) return NULL;
        rt->lists = nl;
        rt->list_cap = ncap;
    }
    SlotList *lst = &rt->lists[rt->list_count++];
    memset(lst, 0, sizeof(*lst));
    lst->list_slot = list_slot;
    lst->anchor_slot = anchor_slot;
    lst->bp_id = bp_id;
    return lst;
}

static JSValue js_slot_list_sync(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = script_context(ctx);
    AsterSlotRuntime *rt = s->slot;
    if (!rt || argc < 5) return JS_ThrowTypeError(ctx, "listSync(listSlot, bpId, keys, count, outBaseSlots[, outFlags[, anchorSlot]])");

    uint32_t list_slot = 0, bp_id = 0, count = 0, anchor_slot = 0;
    if (JS_ToUint32(ctx, &list_slot, argv[0]) < 0 ||
        JS_ToUint32(ctx, &bp_id, argv[1]) < 0 ||
        JS_ToUint32(ctx, &count, argv[3]) < 0) return JS_EXCEPTION;
    if (argc >= 7 && !JS_IsUndefined(argv[6]) && !JS_IsNull(argv[6])) {
        if (JS_ToUint32(ctx, &anchor_slot, argv[6]) < 0) return JS_EXCEPTION;
    }

    SlotEntry *le = slot_get(rt, list_slot);
    if (!le || !bp_id || bp_id > rt->bp_count) return JS_ThrowRangeError(ctx, "Invalid listSlot or bpId");
    AsterNode *parent = le->node;
    AsterNode *tail_anchor = anchor_slot ? (slot_get(rt, anchor_slot) ? slot_get(rt, anchor_slot)->node : NULL) : NULL;

    size_t kbytes = 0, obytes = 0, fbytes = 0;
    const int32_t *keys = count ? (const int32_t *)typed_array_bytes(ctx, argv[2], &kbytes, 4) : NULL;
    uint32_t *out_bases = count ? (uint32_t *)typed_array_bytes(ctx, argv[4], &obytes, 4) : NULL;
    uint8_t *out_flags = (argc >= 6 && count) ? typed_array_bytes(ctx, argv[5], &fbytes, 1) : NULL;
    if (count && (!keys || kbytes < (size_t)count * 4u || !out_bases || obytes < (size_t)count * 4u))
        return JS_ThrowRangeError(ctx, "keys/outBaseSlots buffer too small");
    if (out_flags && fbytes < count) out_flags = NULL;

    SlotList *lst = find_or_create_list(rt, list_slot, anchor_slot, bp_id);
    if (!lst) return JS_ThrowOutOfMemory(ctx);
    if (lst->bp_id != bp_id) {
        purge_slot_list(rt, lst);
        lst->bp_id = bp_id;
    }

    uint32_t old_n = lst->count;
    if (!ensure_list_scratch(rt, count, old_n)) return JS_ThrowOutOfMemory(ctx);

    Aster *a = s->owner;
    if (count > lst->cap) {
        uint32_t ncap = lst->cap ? lst->cap : 64u;
        while (ncap < count) ncap *= 2u;
        SlotListItem *ni = aster_reallocate(a, lst->items, (size_t)ncap * sizeof(*ni));
        if (!ni) return JS_ThrowOutOfMemory(ctx);
        lst->items = ni;
        lst->cap = ncap;
    }

    uint64_t hp0 = s->hotpath_enabled ? aster_now_ns(a) : 0;
    uint32_t ht_mask = 31u;
    while (ht_mask + 1u < old_n * 2u + 8u) ht_mask = ht_mask * 2u + 1u;
    uint32_t ht_size = ht_mask + 1u;
    for (uint32_t i = 0; i < ht_size; ++i) rt->scratch_ht[i].index = -1;

    for (uint32_t i = 0; i < old_n; ++i) {
        rt->scratch_used_old[i] = 0;
        uint32_t h = key_hash(lst->items[i].key) & ht_mask;
        while (rt->scratch_ht[h].index != -1) h = (h + 1u) & ht_mask;
        rt->scratch_ht[h].key = lst->items[i].key;
        rt->scratch_ht[h].index = (int32_t)i;
    }

    /* Map new index -> old index (-1 if brand new) */
    uint32_t tails_len = 0;
    for (uint32_t i = 0; i < count; ++i) {
        int32_t k = keys[i];
        int32_t found = -1;
        if (old_n) {
            uint32_t h = key_hash(k) & ht_mask;
            while (rt->scratch_ht[h].index != -1) {
                int32_t cand = rt->scratch_ht[h].index;
                if (rt->scratch_ht[h].key == k && !rt->scratch_used_old[cand]) { found = cand; break; }
                h = (h + 1u) & ht_mask;
            }
        }
        rt->scratch_old_pos[i] = found;
        rt->scratch_in_lis[i] = 0;
        if (found >= 0) {
            rt->scratch_used_old[found] = 1;
            /* Binary search LIS over old_pos values */
            uint32_t lo = 0, hi = tails_len;
            while (lo < hi) {
                uint32_t mid = lo + (hi - lo) / 2u;
                if (rt->scratch_old_pos[rt->scratch_tails[mid]] < found) lo = mid + 1u;
                else hi = mid;
            }
            rt->scratch_prev[i] = lo > 0 ? rt->scratch_tails[lo - 1u] : -1;
            rt->scratch_tails[lo] = (int32_t)i;
            if (lo == tails_len) ++tails_len;
        }
    }

    /* Backtrack LIS indices */
    if (tails_len > 0) {
        int32_t cur = rt->scratch_tails[tails_len - 1u];
        while (cur >= 0) {
            rt->scratch_in_lis[cur] = 1;
            cur = rt->scratch_prev[cur];
        }
    }

    /* Unlink removed old items and push into detached instance pool (up to 512) */
    uint32_t removed_cnt = 0;
    for (uint32_t i = 0; i < old_n; ++i) {
        if (!rt->scratch_used_old[i]) {
            SlotListItem it = lst->items[i];
            if (it.root && it.root->parent) dom_unlink(it.root);
            if (lst->pool_count < 512u) {
                if (lst->pool_count == lst->pool_cap) {
                    uint32_t pcap = lst->pool_cap ? lst->pool_cap * 2u : 64u;
                    if (pcap > 512u) pcap = 512u;
                    SlotListItem *np = aster_reallocate(a, lst->pool, (size_t)pcap * sizeof(*np));
                    if (np) { lst->pool = np; lst->pool_cap = pcap; }
                }
                if (lst->pool_count < lst->pool_cap) {
                    lst->pool[lst->pool_count++] = it;
                    ++removed_cnt;
                    continue;
                }
            }
            destroy_bp_instance(rt, bp_id, it.base_slot, it.root);
            if (it.root) aster_node_release(it.root);
            ++removed_cnt;
        }
    }

    /* Walk backward to insert new & moved items with minimal DOM moves */
    AsterNode *anchor = tail_anchor;
    uint32_t created_cnt = 0, moved_cnt = 0;
    AsterStatus st = ASTER_OK;

    for (int64_t idx = (int64_t)count - 1; idx >= 0; --idx) {
        uint32_t i = (uint32_t)idx;
        int32_t old_i = rt->scratch_old_pos[i];
        SlotListItem item;
        if (old_i >= 0) {
            item = lst->items[old_i];
            if (!rt->scratch_in_lis[i]) {
                dom_insert(parent, item.root, anchor);
                ++moved_cnt;
            }
            if (out_flags) out_flags[i] = 0;
        } else {
            if (lst->pool_count > 0) {
                item = lst->pool[--lst->pool_count];
                item.key = keys[i];
                retag_instance_key(rt, bp_id, item.base_slot, keys[i]);
                dom_insert(parent, item.root, anchor);
            } else {
                AsterNode *root = NULL;
                uint32_t base = 0;
                st = instantiate_bp(rt, bp_id, parent, anchor, keys[i], &root, &base);
                if (st != ASTER_OK) break;
                item = (SlotListItem){ .key = keys[i], .root = root, .base_slot = base };
            }
            ++created_cnt;
            if (out_flags) out_flags[i] = 1;
        }
        rt->scratch_next_items[i] = item;
        out_bases[i] = item.base_slot;
        anchor = item.root;
    }

    if (st == ASTER_OK) {
        if (count) memcpy(lst->items, rt->scratch_next_items, (size_t)count * sizeof(*lst->items));
        lst->count = count;
    }
    if (hp0) {
        s->hotpath.tree_mut_ns += aster_now_ns(a) - hp0;
        s->hotpath.tree_mut_cnt += created_cnt + moved_cnt + removed_cnt;
    }
    if (st != ASTER_OK) return script_status(ctx, st);
    return JS_NewUint32(ctx, (created_cnt & 0xFFFFu) | ((moved_cnt & 0xFFFFu) << 16));
}

/* ── Branch / Portal Switch ──────────────────────────────────────────────── */

static SlotBranch *find_or_create_branch(AsterSlotRuntime *rt, uint32_t branch_id)
{
    for (uint32_t i = 0; i < rt->branch_count; ++i) {
        if (rt->branches[i].branch_id == branch_id) return &rt->branches[i];
    }
    if (rt->branch_count == rt->branch_cap) {
        uint32_t ncap = rt->branch_cap ? rt->branch_cap * 2u : 8u;
        SlotBranch *nb = aster_reallocate(rt->script->owner, rt->branches, (size_t)ncap * sizeof(*nb));
        if (!nb) return NULL;
        rt->branches = nb;
        rt->branch_cap = ncap;
    }
    SlotBranch *br = &rt->branches[rt->branch_count++];
    memset(br, 0, sizeof(*br));
    br->branch_id = branch_id;
    return br;
}

static JSValue js_slot_branch_switch(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = script_context(ctx);
    AsterSlotRuntime *rt = s->slot;
    if (!rt || argc < 5) return JS_ThrowTypeError(ctx, "branchSwitch(branchId, parentSlot, anchorSlot, activeBpId, mode)");

    uint32_t branch_id = 0, parent_slot = 0, anchor_slot = 0, active_bp = 0, mode = 0;
    if (JS_ToUint32(ctx, &branch_id, argv[0]) < 0 ||
        JS_ToUint32(ctx, &parent_slot, argv[1]) < 0 ||
        JS_ToUint32(ctx, &anchor_slot, argv[2]) < 0 ||
        JS_ToUint32(ctx, &active_bp, argv[3]) < 0 ||
        JS_ToUint32(ctx, &mode, argv[4]) < 0) return JS_EXCEPTION;

    SlotEntry *pe = slot_get(rt, parent_slot);
    if (!pe) return JS_ThrowRangeError(ctx, "Invalid parentSlot");
    AsterNode *parent_node = pe->node;
    AsterNode *anchor = anchor_slot ? (slot_get(rt, anchor_slot) ? slot_get(rt, anchor_slot)->node : NULL) : NULL;

    SlotBranch *br = find_or_create_branch(rt, branch_id);
    if (!br) return JS_ThrowOutOfMemory(ctx);
    if (br->active_bp == active_bp && !(mode == ASTER_SLOT_BRANCH_DISPOSE && active_bp == 0 && br->cached_count > 0))
        return JS_NewUint32(ctx, br->active_base);

    /* Detach or dispose current branch */
    if (br->active_bp && br->active_root) {
        if (mode == ASTER_SLOT_BRANCH_KEEP) {
            if (br->active_root->parent) dom_unlink(br->active_root);
            bool already = false;
            for (uint32_t i = 0; i < br->cached_count; ++i) {
                if (br->cached[i].bp_id == br->active_bp) { already = true; break; }
            }
            if (!already) {
                if (br->cached_count == br->cached_cap) {
                    uint32_t ncap = br->cached_cap ? br->cached_cap * 2u : 4u;
                    SlotBranchEntry *nc = aster_reallocate(s->owner, br->cached, (size_t)ncap * sizeof(*nc));
                    if (nc) { br->cached = nc; br->cached_cap = ncap; }
                }
                if (br->cached_count < br->cached_cap) {
                    br->cached[br->cached_count++] = (SlotBranchEntry){
                        .bp_id = br->active_bp, .root = br->active_root, .base_slot = br->active_base
                    };
                } else {
                    destroy_bp_instance(rt, br->active_bp, br->active_base, br->active_root);
                    aster_node_release(br->active_root);
                }
            }
        } else {
            for (uint32_t i = 0; i < br->cached_count; ++i) {
                if (br->cached[i].root == br->active_root) {
                    br->cached[i] = br->cached[--br->cached_count];
                    break;
                }
            }
            destroy_bp_instance(rt, br->active_bp, br->active_base, br->active_root);
            aster_node_release(br->active_root);
        }
    }
    br->active_bp = 0;
    br->active_root = NULL;
    br->active_base = 0;

    if (!active_bp) {
        if (mode == ASTER_SLOT_BRANCH_DISPOSE && br->cached_count > 0) {
            for (uint32_t i = 0; i < br->cached_count; ++i) {
                destroy_bp_instance(rt, br->cached[i].bp_id, br->cached[i].base_slot, br->cached[i].root);
                if (br->cached[i].root) aster_node_release(br->cached[i].root);
            }
            br->cached_count = 0;
        }
        return JS_NewUint32(ctx, 0);
    }

    /* Restore from cache if KEEP hit */
    for (uint32_t i = 0; i < br->cached_count; ++i) {
        if (br->cached[i].bp_id == active_bp) {
            br->active_bp = active_bp;
            br->active_root = br->cached[i].root;
            br->active_base = br->cached[i].base_slot;
            dom_insert(parent_node, br->active_root, anchor);
            return JS_NewUint32(ctx, br->active_base);
        }
    }

    AsterNode *root = NULL;
    uint32_t base = 0;
    AsterStatus st = instantiate_bp(rt, active_bp, parent_node, anchor, 0, &root, &base);
    if (st != ASTER_OK) return script_status(ctx, st);
    br->active_bp = active_bp;
    br->active_root = root;
    br->active_base = base;
    return JS_NewUint32(ctx, base);
}

/* ── Readback Guard (Zero-Reflow Cached Rect) & Escape Hatch ─────────────── */

static JSValue js_slot_read_rect_cached(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = script_context(ctx);
    AsterSlotRuntime *rt = s->slot;
    if (!rt || argc < 2) return JS_ThrowTypeError(ctx, "readRectCached(slotId, outF32x4)");
    uint32_t sid = 0;
    if (JS_ToUint32(ctx, &sid, argv[0]) < 0) return JS_EXCEPTION;
    SlotEntry *e = slot_get(rt, sid);
    if (!e) return JS_FALSE;
    size_t blen = 0;
    float *out = (float *)typed_array_bytes(ctx, argv[1], &blen, 4);
    if (!out || blen < 16u) return JS_ThrowRangeError(ctx, "Float32Array(>=4) required");

    AsterDocument *d = e->node->document;
    double r[4] = { 0, 0, 0, 0 };
    if (!d->view_rect_cached || !d->view_rect_cached(d->view, e->node, r)) {
        out[0] = out[1] = out[2] = out[3] = 0.0f;
        return JS_FALSE;
    }
    out[0] = (float)r[0];
    out[1] = (float)r[1];
    out[2] = (float)r[2];
    out[3] = (float)r[3];
    return JS_TRUE;
}

static JSValue js_slot_get_node(JSContext *ctx, JSValueConst this_val, int argc, JSValueConst *argv)
{
    (void)this_val;
    AsterScript *s = script_context(ctx);
    AsterSlotRuntime *rt = s->slot;
    if (!rt || argc < 1) return JS_NULL;
    uint32_t sid = 0;
    if (JS_ToUint32(ctx, &sid, argv[0]) < 0) return JS_EXCEPTION;
    SlotEntry *e = slot_get(rt, sid);
    if (!e) return JS_NULL;
    return script_wrap(s, e->node);
}

/* ── Host->JS Zero-Wrapper Action Dispatch ───────────────────────────────── */

static uint16_t event_type_to_action_bit(const char *type)
{
    if (!type) return 0;
    switch (type[0]) {
    case 'c':
        if (!strcmp(type, "click")) return ASTER_SLOT_ACT_CLICK;
        if (!strcmp(type, "change")) return ASTER_SLOT_ACT_CHANGE;
        return 0;
    case 'p':
        if (!strcmp(type, "pointermove")) return ASTER_SLOT_ACT_POINTER_MOVE;
        if (!strcmp(type, "pointerdown")) return ASTER_SLOT_ACT_POINTER_DOWN;
        if (!strcmp(type, "pointerup")) return ASTER_SLOT_ACT_POINTER_UP;
        return 0;
    case 'i':
        if (!strcmp(type, "input")) return ASTER_SLOT_ACT_INPUT;
        return 0;
    case 'k':
        if (!strcmp(type, "keydown")) return ASTER_SLOT_ACT_KEY_DOWN;
        return 0;
    default:
        return 0;
    }
}

bool script_slot_dispatch_ui_event(AsterScript *s, AsterNode *node, const char *type,
                                   const DomUIEvent *event, bool *handled)
{
    *handled = false;
    AsterSlotRuntime *rt = s ? s->slot : NULL;
    if (!rt || !rt->active_action_mask || !JS_IsFunction(s->context, rt->action_handler)) return false;
    uint16_t bit = event_type_to_action_bit(type);
    if (!bit || !(rt->active_action_mask & bit)) return false;

    for (AsterNode *p = node; p; ) {
        AsterNode *next_parent = p->parent;
        uint32_t sid = p->slot_id;
        if (!sid || sid > rt->slot_count) { p = next_parent; continue; }
        SlotEntry *e = &rt->slots[sid];
        if (e->node != p || !(e->action_mask & bit)) { p = next_parent; continue; }

        if (next_parent) aster_node_retain(next_parent);
        uint64_t hp0 = s->hotpath_enabled ? aster_now_ns(s->owner) : 0;
        JSContext *ctx = s->context;
        script_enter(s);
        double x = event && event->input ? event->input->x : (event ? event->page_x : 0.0);
        double y = event && event->input ? event->input->y : (event ? event->page_y : 0.0);
        JSValue args[5] = {
            JS_NewUint32(ctx, e->action_id),
            JS_NewInt32(ctx, e->item_key),
            JS_NewFloat64(ctx, x),
            JS_NewFloat64(ctx, y),
            JS_NewUint32(ctx, sid)
        };
        JSValue res = JS_Call(ctx, rt->action_handler, JS_UNDEFINED, 5, args);
        for (int k = 0; k < 5; ++k) JS_FreeValue(ctx, args[k]);
        bool stop = true;
        if (JS_IsException(res)) {
            script_report_exception(s);
        } else {
            if (JS_IsBool(res) && !JS_ToBool(ctx, res)) stop = false;
            JS_FreeValue(ctx, res);
        }
        script_leave(s);
        if (s->executing == 0 && !s->owner->closed) {
            AsterStatus cp = aster_script_checkpoint(s);
            (void)cp;
        }
        if (hp0) {
            uint64_t dt = aster_now_ns(s->owner) - hp0;
            ++s->hotpath.event_disp_cnt;
            s->hotpath.event_listener_ns += dt;
            s->hotpath.event_disp_ns += dt;
        }
        if (stop || s->owner->closed) {
            if (next_parent) aster_node_release(next_parent);
            *handled = true;
            return true;
        }
        p = next_parent;
        if (next_parent) aster_node_release(next_parent);
    }
    return false;
}

/* ── Lifecycle ───────────────────────────────────────────────────────────── */

int script_slot_init(AsterScript *s)
{
    Aster *a = s->owner;
    AsterSlotRuntime *rt = aster_allocate(a, sizeof(*rt));
    if (!rt) return -1;
    memset(rt, 0, sizeof(*rt));
    rt->script = s;
    rt->action_handler = JS_UNDEFINED;
    s->slot = rt;

    JSContext *ctx = s->context;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue root = JS_GetPropertyStr(ctx, global, "aster");
    int err = 0;
    if (JS_IsUndefined(root)) {
        root = JS_NewObject(ctx);
        if (JS_IsException(root)) err = -1;
        else err = JS_DefinePropertyValueStr(ctx, global, "aster", JS_DupValue(ctx, root), JS_PROP_ENUMERABLE);
    }
    JSValue api = err < 0 ? JS_EXCEPTION : JS_NewObject(ctx);
    if (!JS_IsException(api)) {
        static const JSCFunctionListEntry funcs[] = {
            JS_PROP_INT32_DEF("ABI_VERSION", (int32_t)ASTER_SLOT_ABI_VERSION, JS_PROP_ENUMERABLE),
            JS_CFUNC_DEF("defineBlueprint", 1, js_slot_define_blueprint),
            JS_CFUNC_DEF("mountRoot", 1, js_slot_mount_root),
            JS_CFUNC_DEF("instantiate", 3, js_slot_instantiate),
            JS_CFUNC_DEF("destroyInstance", 2, js_slot_destroy_instance),
            JS_CFUNC_DEF("commit", 4, js_slot_commit),
            JS_CFUNC_DEF("listSync", 6, js_slot_list_sync),
            JS_CFUNC_DEF("branchSwitch", 5, js_slot_branch_switch),
            JS_CFUNC_DEF("setAction", 4, js_slot_set_action),
            JS_CFUNC_DEF("setActionHandler", 1, js_slot_set_action_handler),
            JS_CFUNC_DEF("readRectCached", 2, js_slot_read_rect_cached),
            JS_CFUNC_DEF("getNode", 1, js_slot_get_node)
        };
        err = JS_SetPropertyFunctionList(ctx, api, funcs, sizeof(funcs) / sizeof(funcs[0]));
        if (err >= 0) err = JS_PreventExtensions(ctx, api);
        if (err >= 0) err = JS_DefinePropertyValueStr(ctx, root, "slot", api, JS_PROP_ENUMERABLE);
        else JS_FreeValue(ctx, api);
    } else {
        err = -1;
    }
    JS_FreeValue(ctx, root);
    JS_FreeValue(ctx, global);
    return err < 0 ? -1 : 0;
}

void script_slot_destroy(AsterScript *s)
{
    AsterSlotRuntime *rt = s ? s->slot : NULL;
    if (!rt) return;
    Aster *a = s->owner;
    if (s->context) JS_FreeValue(s->context, rt->action_handler);
    rt->action_handler = JS_UNDEFINED;

    for (uint32_t i = 0; i < rt->list_count; ++i) {
        for (uint32_t j = 0; j < rt->lists[i].count; ++j)
            if (rt->lists[i].items[j].root) aster_node_release(rt->lists[i].items[j].root);
        for (uint32_t j = 0; j < rt->lists[i].pool_count; ++j)
            if (rt->lists[i].pool[j].root) aster_node_release(rt->lists[i].pool[j].root);
        aster_free(a, rt->lists[i].items);
        aster_free(a, rt->lists[i].pool);
    }
    aster_free(a, rt->lists);

    for (uint32_t i = 0; i < rt->branch_count; ++i) {
        if (rt->branches[i].active_root) {
            bool in_cached = false;
            for (uint32_t j = 0; j < rt->branches[i].cached_count; ++j)
                if (rt->branches[i].cached[j].root == rt->branches[i].active_root) { in_cached = true; break; }
            if (!in_cached) aster_node_release(rt->branches[i].active_root);
        }
        for (uint32_t j = 0; j < rt->branches[i].cached_count; ++j)
            if (rt->branches[i].cached[j].root) aster_node_release(rt->branches[i].cached[j].root);
        aster_free(a, rt->branches[i].cached);
    }
    aster_free(a, rt->branches);

    for (uint32_t i = 1; i <= rt->slot_count; ++i) {
        if (rt->slots[i].node) {
            if (rt->slots[i].node->slot_id == i) rt->slots[i].node->slot_id = 0;
            aster_node_release(rt->slots[i].node);
            rt->slots[i].node = NULL;
        }
    }
    aster_free(a, rt->slots);

    for (uint32_t i = 0; i < rt->bp_count; ++i) {
        aster_free(a, rt->bps[i].str_offs);
        aster_free(a, rt->bps[i].str_lens);
        aster_free(a, rt->bps[i].str_blob);
        aster_free(a, rt->bps[i].nodes);
        aster_free(a, rt->bps[i].attrs);
        aster_free(a, rt->bps[i].slot_map);
        aster_free(a, rt->bps[i].free_bases);
    }
    aster_free(a, rt->bps);

    aster_free(a, rt->scratch_old_pos);
    aster_free(a, rt->scratch_tails);
    aster_free(a, rt->scratch_prev);
    aster_free(a, rt->scratch_in_lis);
    aster_free(a, rt->scratch_used_old);
    aster_free(a, rt->scratch_next_items);
    aster_free(a, rt->scratch_ht);
    aster_free(a, rt->inst_nodes);

    aster_free(a, rt);
    s->slot = NULL;
}
