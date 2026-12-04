/* Aster | PBT CSSB Typed-Static Compiler & Cascade Benchmark | 2026-11-29
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "pbt_bundle.h"
#include "aster/aster.h"
#include "posix.h"
#include "sheet.h"
#include "sheet_cache.h"
#include "cascade.h"
#include "computed.h"
#include "computed_value.h"
#include "computed_store.h"
#include "selector_internal.h"
#include "invalidation.h"
#include "capabilities.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}

typedef struct {
    uint8_t *data;
    size_t len, cap;
} ByteBuf;

static bool bb_reserve(ByteBuf *b, size_t need)
{
    if (b->len + need <= b->cap) return true;
    size_t ncap = b->cap ? b->cap * 2 : 1024;
    while (ncap < b->len + need) ncap *= 2;
    uint8_t *p = realloc(b->data, ncap);
    if (!p) return false;
    b->data = p;
    b->cap = ncap;
    return true;
}

static bool bb_append(ByteBuf *b, const void *src, size_t n)
{
    if (!bb_reserve(b, n)) return false;
    if (n) memcpy(b->data + b->len, src, n);
    b->len += n;
    return true;
}

static uint32_t bb_add_str(ByteBuf *pool, const char *s, size_t n)
{
    uint32_t off = (uint32_t)pool->len;
    bb_append(pool, s, n);
    uint8_t z = 0;
    bb_append(pool, &z, 1);
    return off;
}

static uint64_t cssb_schema_hash(void)
{
    uint64_t h = UINT64_C(0x5042544353533101);
    h = (h ^ (uint64_t)CSS_CORE_PROPERTY_COUNT) * UINT64_C(1099511628211);
    h = (h ^ (uint64_t)CSS_LONGHAND_COUNT) * UINT64_C(1099511628211);
    h = (h ^ (uint64_t)CSS_PROPERTY_COUNT) * UINT64_C(1099511628211);
    return h;
}

static bool extract_html_styles(const uint8_t *src, size_t len, ByteBuf *out)
{
    const char *p = (const char *)src;
    const char *end = p + len;
    bool found = false;
    while (p < end) {
        const char *open = strstr(p, "<style");
        if (!open || open >= end) break;
        const char *gt = memchr(open, '>', (size_t)(end - open));
        if (!gt) break;
        const char *body = gt + 1;
        const char *close = strstr(body, "</style>");
        if (!close || close > end) break;
        bb_append(out, body, (size_t)(close - body));
        found = true;
        break;
    }
    return found;
}

static bool range_has_var_or_env(const CssSyntax *s, CssRange r)
{
    for (uint32_t i = r.begin; i < r.end; ++i) {
        CssTokenKind k = s->tokens[i].kind;
        if (k == CSS_FUNCTION) {
            AsterStringView fn = css_text(s, s->tokens[i].text);
            if ((fn.length == 3 && !strncasecmp(fn.data, "var", 3)) ||
                (fn.length == 3 && !strncasecmp(fn.data, "env", 3)))
                return true;
        }
    }
    return false;
}

static uint32_t pack_rgba(const float c[4])
{
    uint32_t r = (uint32_t)lroundf(fminf(fmaxf(c[0], 0.f), 1.f) * 255.f);
    uint32_t g = (uint32_t)lroundf(fminf(fmaxf(c[1], 0.f), 1.f) * 255.f);
    uint32_t b = (uint32_t)lroundf(fminf(fmaxf(c[2], 0.f), 1.f) * 255.f);
    uint32_t a = (uint32_t)lroundf(fminf(fmaxf(c[3], 0.f), 1.f) * 255.f);
    return (a << 24) | (b << 16) | (g << 8) | r;
}

static void unpack_rgba(uint32_t packed, float out[4])
{
    out[0] = (float)(packed & 0xffu) / 255.f;
    out[1] = (float)((packed >> 8) & 0xffu) / 255.f;
    out[2] = (float)((packed >> 16) & 0xffu) / 255.f;
    out[3] = (float)((packed >> 24) & 0xffu) / 255.f;
}

static bool try_encode_static(const CssComputedValue *v1, const CssComputedValue *v2,
                              const CssComputedValue *init_v,
                              CssProperty prop, bool important, PbtCssStaticDecl *out)
{
    if (prop >= CSS_CORE_PROPERTY_COUNT) return false;
    if (v1->kind != v2->kind) return false;
    PbtCssStaticDecl d = { .property = (uint16_t)prop, .flags = important ? 1u : 0u };
    /* Shorthand resets (e.g. background:#111 resetting 7 default background-* longhands)
     * evaluate to the property's exact initial value in both environments. */
    if (init_v && css_computed_value_equal(v1, init_v) && css_computed_value_equal(v2, init_v)) {
        d.val_kind = PBT_CSS_VAL_SPECIAL;
        d.v.u32[0] = 0; /* initial */
        *out = d;
        return true;
    }
    switch (v1->kind) {
    case CSS_COMPUTED_KEYWORD:
        if (v1->keyword != v2->keyword || v1->modifier != v2->modifier) return false;
        d.val_kind = PBT_CSS_VAL_KEYWORD;
        d.v.u32[0] = v1->keyword;
        d.v.u32[1] = v1->modifier;
        *out = d;
        return true;
    case CSS_COMPUTED_NUMBER:
        if (v1->data.number != v2->data.number) return false;
        d.val_kind = PBT_CSS_VAL_NUMBER;
        d.v.f32[0] = (float)v1->data.number;
        *out = d;
        return true;
    case CSS_COMPUTED_PERCENT:
        if (v1->data.number != v2->data.number) return false;
        d.val_kind = PBT_CSS_VAL_PERCENT;
        d.v.f32[0] = (float)v1->data.number;
        *out = d;
        return true;
    case CSS_COMPUTED_COLOR: {
        if (v1->keyword != v2->keyword) return false;
        if (memcmp(v1->data.color, v2->data.color, sizeof(v1->data.color)) != 0) return false;
        if (v1->keyword != 0) return false; /* Keep modern color spaces on full path */
        d.val_kind = PBT_CSS_VAL_COLOR;
        d.v.u32[0] = pack_rgba(v1->data.color);
        *out = d;
        return true;
    }
    case CSS_COMPUTED_PAIR:
        if (!v1->data.pair || !v2->data.pair) return false;
        if (v1->data.pair->x.kind != CSS_COMPUTED_NUMBER || v1->data.pair->y.kind != CSS_COMPUTED_NUMBER)
            return false;
        if (v2->data.pair->x.kind != CSS_COMPUTED_NUMBER || v2->data.pair->y.kind != CSS_COMPUTED_NUMBER)
            return false;
        if (v1->data.pair->x.data.number != v2->data.pair->x.data.number ||
            v1->data.pair->y.data.number != v2->data.pair->y.data.number)
            return false;
        d.val_kind = PBT_CSS_VAL_PAIR_PX;
        d.v.f32[0] = (float)v1->data.pair->x.data.number;
        d.v.f32[1] = (float)v1->data.pair->y.data.number;
        *out = d;
        return true;
    default:
        return false;
    }
}

static const char *dynamic_reason(const CssSyntax *s, const CssAssignment *a, const CssComputedValue *v)
{
    if (a->property == CSS_CUSTOM_PROPERTY) return "custom-prop";
    if (a->pending || range_has_var_or_env(s, a->value)) return "var/env";
    if (a->property >= CSS_CORE_PROPERTY_COUNT) return "sparse/motion";
    if (!v) return "wide/unset";
    switch (v->kind) {
    case CSS_COMPUTED_BACKGROUND: return "background-img/grad";
    case CSS_COMPUTED_SHADOW:     return "shadow";
    case CSS_COMPUTED_TRANSFORM:  return "transform";
    case CSS_COMPUTED_TEXT:       return "font/text";
    case CSS_COMPUTED_GRID_TRACKS:
    case CSS_COMPUTED_GRID_AREAS: return "grid";
    case CSS_COMPUTED_EXPRESSION: return "calc";
    case CSS_COMPUTED_CURRENT_COLOR: return "currentColor";
    case CSS_COMPUTED_PAIR:       return "pair-non-px";
    case CSS_COMPUTED_FILTER:     return "filter";
    default:                      return "env-dependent";
    }
}

static void apply_static_decl(CssComputedValue *dst, const PbtCssStaticDecl *d)
{
    CssComputedValue *slot = &dst[d->property];
    switch (d->val_kind) {
    case PBT_CSS_VAL_KEYWORD:
        slot->kind = CSS_COMPUTED_KEYWORD;
        slot->keyword = (uint16_t)d->v.u32[0];
        slot->modifier = (uint16_t)d->v.u32[1];
        break;
    case PBT_CSS_VAL_NUMBER:
    case PBT_CSS_VAL_PX:
        slot->kind = CSS_COMPUTED_NUMBER;
        slot->keyword = slot->modifier = 0;
        slot->data.number = d->v.f32[0];
        break;
    case PBT_CSS_VAL_PERCENT:
        slot->kind = CSS_COMPUTED_PERCENT;
        slot->keyword = slot->modifier = 0;
        slot->data.number = d->v.f32[0];
        break;
    case PBT_CSS_VAL_COLOR:
        slot->kind = CSS_COMPUTED_COLOR;
        slot->keyword = slot->modifier = 0;
        unpack_rgba(d->v.u32[0], slot->data.color);
        break;
    case PBT_CSS_VAL_SPECIAL:
        break;
    default:
        break;
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <input.css|index.html> [out.cssb]\n", argv[0]);
        return 1;
    }
    const char *in_path = argv[1];
    const char *out_path = argc >= 3 ? argv[2] : NULL;

    size_t raw_size = 0;
    uint8_t *raw = pbt_read_file(in_path, &raw_size);
    if (!raw) { fprintf(stderr, "cannot read %s\n", in_path); return 1; }

    ByteBuf css_buf = {0};
    bool from_html = extract_html_styles(raw, raw_size, &css_buf);
    const char *css_src = from_html ? (const char *)css_buf.data : (const char *)raw;
    size_t css_len = from_html ? css_buf.len : raw_size;

    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = 64u * 1024u * 1024u;
    Aster *a = NULL;
    if (aster_create(&cfg, &a) != ASTER_OK) { fprintf(stderr, "aster_create failed\n"); return 1; }

    uint64_t t0 = now_ns();
    CssSheet *sheet = NULL;
    AsterStatus st = css_sheet_parse(a, css_src, css_len, &sheet);
    uint64_t parse_ns = now_ns() - t0;
    if (st != ASTER_OK) { fprintf(stderr, "css_sheet_parse failed (%d)\n", st); return 1; }

    CssComputeEnvironment env1 = { .width = 1000, .height = 500, .initial_font_size = 16, .root_font_size = 16, .root_line_height = 20, .device_pixel_ratio = 1 };
    CssComputeEnvironment env2 = { .width = 1440, .height = 900, .initial_font_size = 24, .root_font_size = 24, .root_line_height = 30, .device_pixel_ratio = 2 };
    CssComputed *init1 = NULL, *init2 = NULL;
    CssCascade *cas = NULL;
    css_computed_create(a, NULL, NULL, NULL, &env1, &init1);
    css_computed_create(a, NULL, NULL, NULL, &env2, &init2);
    css_cascade_create(a, &cas);
    css_cascade_require_supported(cas);

    ByteBuf sec_strings = {0}, sec_rules = {0}, sec_static = {0}, sec_dynamic = {0};
    uint32_t style_rules = 0, expanded_total = 0, static_total = 0, dynamic_total = 0;
    uint32_t dyn_var = 0, dyn_bg = 0, dyn_shadow = 0, dyn_transform = 0, dyn_font = 0, dyn_sparse = 0, dyn_env = 0, dyn_other = 0;
    uint32_t verify_checked = 0, verify_mismatch = 0;

    uint64_t tc0 = now_ns();
    for (size_t ri = 0; ri < sheet->rule_count; ++ri) {
        const CssRule *r = &sheet->rules[ri];
        if (r->kind != CSS_STYLE_RULE) continue;
        ++style_rules;

        PbtCssRuleRec rec = {0};
        if (r->prelude.end > r->prelude.begin) {
            uint32_t s0 = sheet->syntax.tokens[r->prelude.begin].start;
            uint32_t s1 = sheet->syntax.tokens[r->prelude.end - 1].end;
            rec.sel_len = s1 > s0 ? s1 - s0 : 0;
            rec.sel_off = bb_add_str(&sec_strings, html_string(&sheet->syntax.input) + s0, rec.sel_len);
        }
        rec.static_begin = static_total;
        rec.dynamic_begin = dynamic_total;

        for (uint32_t di = 0; di < r->declaration_count; ++di) {
            const CssDeclaration *decl = &sheet->declarations[r->first_declaration + di];
            AsterStringView dname = css_text(&sheet->syntax, decl->name);
            CssProperty prop = css_property_find(dname);
            if (prop == CSS_UNKNOWN_PROPERTY) continue;

            CssExpansion exp = {0};
            if (prop == CSS_CUSTOM_PROPERTY) {
                exp.entries[0] = (CssAssignment){ .property = CSS_CUSTOM_PROPERTY, .source = CSS_CUSTOM_PROPERTY, .value = decl->value };
                exp.count = 1;
            } else {
                if (!css_expand(prop, &sheet->syntax, decl->value, &exp)) continue;
                if (!css_expansion_supported(&sheet->syntax, &exp)) continue;
            }

            for (size_t ei = 0; ei < exp.count; ++ei) {
                const CssAssignment *as = &exp.entries[ei];
                ++expanded_total;
                bool encoded = false;
                const char *reason = "other";

                if (as->property < CSS_CORE_PROPERTY_COUNT && !as->pending &&
                    !range_has_var_or_env(&sheet->syntax, as->value)) {
                    css_cascade_reset(cas);
                    if (css_cascade_offer(cas, CSS_ORIGIN_AUTHOR, &sheet->syntax, as, dname, decl->important, 1, false) == ASTER_OK) {
                        CssCascadeResult *res = NULL;
                        if (css_cascade_resolve(cas, NULL, &res) == ASTER_OK) {
                            CssComputed *c1 = NULL, *c2 = NULL;
                            if (css_computed_create(a, res, init1, init1, &env1, &c1) == ASTER_OK &&
                                css_computed_create(a, res, init2, init2, &env2, &c2) == ASTER_OK) {
                                PbtCssStaticDecl sd;
                                if (try_encode_static(&c1->values[as->property], &c2->values[as->property],
                                                      &init1->values[as->property],
                                                      as->property, decl->important, &sd)) {
                                    bb_append(&sec_static, &sd, sizeof(sd));
                                    ++static_total;
                                    ++rec.static_count;
                                    encoded = true;

                                    /* Verify bit/tolerance-exact roundtrip for scalar properties. */
                                    if (sd.val_kind != PBT_CSS_VAL_PAIR_PX) {
                                        CssComputedValue scratch[CSS_CORE_PROPERTY_COUNT];
                                        memcpy(scratch, init1->values, sizeof(scratch));
                                        apply_static_decl(scratch, &sd);
                                        ++verify_checked;
                                        if (sd.val_kind == PBT_CSS_VAL_COLOR) {
                                            for (int ch = 0; ch < 4; ++ch) {
                                                if (fabsf(scratch[as->property].data.color[ch] - c1->values[as->property].data.color[ch]) > 0.005f) {
                                                    ++verify_mismatch; break;
                                                }
                                            }
                                        } else if (sd.val_kind == PBT_CSS_VAL_NUMBER || sd.val_kind == PBT_CSS_VAL_PERCENT) {
                                            if (fabs(scratch[as->property].data.number - c1->values[as->property].data.number) > 1e-4)
                                                ++verify_mismatch;
                                        } else if (!css_computed_value_equal(&scratch[as->property], &c1->values[as->property])) {
                                            ++verify_mismatch;
                                        }
                                    }
                                } else {
                                    reason = dynamic_reason(&sheet->syntax, as, &c1->values[as->property]);
                                }
                            }
                            css_computed_destroy(c1);
                            css_computed_destroy(c2);
                            css_cascade_result_destroy(res);
                        }
                    }
                } else {
                    reason = dynamic_reason(&sheet->syntax, as, NULL);
                }

                if (!encoded) {
                    if (!strcmp(reason, "var/env")) ++dyn_var;
                    else if (!strcmp(reason, "background-img/grad")) ++dyn_bg;
                    else if (!strcmp(reason, "shadow")) ++dyn_shadow;
                    else if (!strcmp(reason, "transform")) ++dyn_transform;
                    else if (!strcmp(reason, "font/text")) ++dyn_font;
                    else if (!strcmp(reason, "sparse/motion")) ++dyn_sparse;
                    else if (!strcmp(reason, "env-dependent")) ++dyn_env;
                    else ++dyn_other;

                    uint32_t v0 = 0, v1 = 0;
                    if (as->value.end > as->value.begin) {
                        v0 = sheet->syntax.tokens[as->value.begin].start;
                        v1 = sheet->syntax.tokens[as->value.end - 1].end;
                    }
                    PbtCssDynamicDecl dd = {
                        .property = (uint16_t)as->property,
                        .flags = (uint8_t)((decl->important ? 1u : 0u) | (as->property == CSS_CUSTOM_PROPERTY ? 2u : 0u)),
                        .name_off = as->property == CSS_CUSTOM_PROPERTY ? bb_add_str(&sec_strings, dname.data, dname.length) : 0,
                        .name_len = as->property == CSS_CUSTOM_PROPERTY ? (uint32_t)dname.length : 0,
                        .val_off = bb_add_str(&sec_strings, html_string(&sheet->syntax.input) + v0, v1 > v0 ? v1 - v0 : 0),
                        .val_len = v1 > v0 ? v1 - v0 : 0
                    };
                    bb_append(&sec_dynamic, &dd, sizeof(dd));
                    ++dynamic_total;
                    ++rec.dynamic_count;
                }
            }
        }
        bb_append(&sec_rules, &rec, sizeof(rec));
    }
    uint64_t compile_ns = now_ns() - tc0;

    /* Assemble CSSB container */
    PbtSectionEntry secs[4];
    uint32_t off = (uint32_t)(sizeof(PbtCssbHeader) + sizeof(secs));
    secs[0] = (PbtSectionEntry){ PBT_SEC_CSS_STRINGS, PBT_ARCH_NONE, 0, off, (uint32_t)sec_strings.len, 0, 0 };
    off += (uint32_t)sec_strings.len;
    secs[1] = (PbtSectionEntry){ PBT_SEC_CSS_RULES, PBT_ARCH_NONE, 0, off, (uint32_t)sec_rules.len, style_rules, 0 };
    off += (uint32_t)sec_rules.len;
    secs[2] = (PbtSectionEntry){ PBT_SEC_CSS_DECL_STATIC, PBT_ARCH_NONE, 0, off, (uint32_t)sec_static.len, static_total, 0 };
    off += (uint32_t)sec_static.len;
    secs[3] = (PbtSectionEntry){ PBT_SEC_CSS_DECL_DYNAMIC, PBT_ARCH_NONE, 0, off, (uint32_t)sec_dynamic.len, dynamic_total, 0 };
    off += (uint32_t)sec_dynamic.len;

    PbtCssbHeader hdr = {
        .magic = PBT_MAGIC_CSSB,
        .version = PBT_FORMAT_VER,
        .section_count = 4,
        .total_size = off,
        .schema_hash = cssb_schema_hash(),
        .rule_count = style_rules,
        .static_decl_count = static_total,
        .dynamic_decl_count = dynamic_total
    };
    pbt_sha256(css_src, css_len, hdr.source_sha256);

    ByteBuf cssb = {0};
    bb_append(&cssb, &hdr, sizeof(hdr));
    bb_append(&cssb, secs, sizeof(secs));
    bb_append(&cssb, sec_strings.data, sec_strings.len);
    bb_append(&cssb, sec_rules.data, sec_rules.len);
    bb_append(&cssb, sec_static.data, sec_static.len);
    bb_append(&cssb, sec_dynamic.data, sec_dynamic.len);

    bool valid = pbt_validate_cssb(cssb.data, cssb.len, cssb_schema_hash());

    /* Also produce the kernel-loadable full-hydration CSSB image (compact tokens + selectors + pre-classified static cache). */
    unsigned char *kcssb = NULL;
    size_t kcssb_len = 0;
    uint32_t kstatic = 0, kdyn = 0;
    uint64_t tk0 = now_ns();
    AsterStatus kst = css_pbt_serialize_cssb(a, css_src, css_len, sheet, &kcssb, &kcssb_len, &kstatic, &kdyn);
    uint64_t kser_ns = now_ns() - tk0;
    bool kvalid = (kst == ASTER_OK) && pbt_validate_cssb(kcssb, kcssb_len, css_pbt_schema_hash());
    if (out_path && kvalid) pbt_write_file(out_path, kcssb, kcssb_len);

    /* Measure kernel CSSB hydration time and bit-exact differential QA vs freshly parsed sheet. */
    uint64_t th0 = now_ns();
    CssSheetCache *kcache = NULL;
    CssSheet *hydrated = NULL;
    unsigned char *kcopy = kvalid ? aster_allocate(a, kcssb_len) : NULL;
    if (kcopy) memcpy(kcopy, kcssb, kcssb_len);
    bool hydrate_ok = kcopy && css_sheet_cache_create(a, kcopy, kcssb_len, &kcache) == ASTER_OK &&
                      css_sheet_cache_lookup(kcache, a, css_src, css_len, &hydrated) == ASTER_OK;
    uint64_t hydrate_ns = now_ns() - th0;
    uint32_t kqa_checked = 0, kqa_mismatch = 0;
    if (hydrate_ok) {
        for (size_t ri = 0; ri < sheet->rule_count; ++ri) {
            if (sheet->rules[ri].kind != CSS_STYLE_RULE) continue;
            CssCascadeResult *r1 = NULL, *r2 = NULL;
            CssComputed *c1 = NULL, *c2 = NULL;
            css_cascade_reset(cas);
            css_cascade_apply_rule(cas, CSS_ORIGIN_AUTHOR, sheet, &sheet->rules[ri], 1);
            if (css_cascade_resolve(cas, NULL, &r1) == ASTER_OK)
                css_computed_create(a, r1, init1, init1, &env1, &c1);
            css_cascade_reset(cas);
            css_cascade_apply_rule(cas, CSS_ORIGIN_AUTHOR, hydrated, &hydrated->rules[ri], 1);
            if (css_cascade_resolve(cas, NULL, &r2) == ASTER_OK)
                css_computed_create(a, r2, init1, init1, &env1, &c2);
            if (c1 && c2) {
                for (unsigned p = 0; p < CSS_CORE_PROPERTY_COUNT; ++p) {
                    ++kqa_checked;
                    if (!css_computed_value_equal(&c1->values[p], &c2->values[p])) {
                        HtmlBuffer s1 = {0}, s2 = {0};
                        css_value_serialize(c1, (CssProperty)p, &c1->values[p], &s1);
                        css_value_serialize(c2, (CssProperty)p, &c2->values[p], &s2);
                        bool same = (s1.length == s2.length && (!s1.length || memcmp(html_string(&s1), html_string(&s2), s1.length) == 0));
                        html_buffer_free(a, &s1);
                        html_buffer_free(a, &s2);
                        if (!same) {
                            ++kqa_mismatch;
                            if (kqa_mismatch <= 10)
                                fprintf(stderr, "  MISMATCH rule=%zu prop=%u (%s)\n", ri, p, css_property_name((CssProperty)p));
                        }
                    }
                }
            }
            css_computed_destroy(c1); css_computed_destroy(c2);
            css_cascade_result_destroy(r1); css_cascade_result_destroy(r2);
        }
    }
    css_sheet_destroy(hydrated);
    css_sheet_cache_destroy(kcache);
    aster_free(a, kcssb);

    /* Micro-benchmark: apply all rules 200x (Kernel Typed-Static Cascade vs CSSB Static-Only Apply) */
    const unsigned iters = 200;
    uint64_t t_std0 = now_ns();
    for (unsigned it = 0; it < iters; ++it) {
        for (size_t ri = 0; ri < sheet->rule_count; ++ri) {
            const CssRule *r = &sheet->rules[ri];
            if (r->kind != CSS_STYLE_RULE) continue;
            css_cascade_reset(cas);
            css_cascade_apply_rule(cas, CSS_ORIGIN_AUTHOR, sheet, r, 1);
            CssCascadeResult *res = NULL;
            if (css_cascade_resolve(cas, NULL, &res) == ASTER_OK) {
                CssComputed *c = NULL;
                css_computed_create(a, res, init1, init1, &env1, &c);
                css_computed_destroy(c);
                css_cascade_result_destroy(res);
            }
        }
    }
    uint64_t std_apply_ns = now_ns() - t_std0;

    const PbtCssRuleRec *rtable = (const PbtCssRuleRec *)(cssb.data + secs[1].offset);
    const PbtCssStaticDecl *stable = (const PbtCssStaticDecl *)(cssb.data + secs[2].offset);
    CssComputedValue fast_vals[CSS_CORE_PROPERTY_COUNT];
    volatile uint32_t sink = 0;
    uint64_t t_pbt0 = now_ns();
    for (unsigned it = 0; it < iters; ++it) {
        for (uint32_t ri = 0; ri < style_rules; ++ri) {
            memcpy(fast_vals, init1->values, sizeof(fast_vals));
            const PbtCssRuleRec *rr = &rtable[ri];
            for (uint16_t k = 0; k < rr->static_count; ++k)
                apply_static_decl(fast_vals, &stable[rr->static_begin + k]);
            sink += (uint32_t)fast_vals[CSS_DISPLAY].keyword;
        }
    }
    uint64_t pbt_apply_ns = now_ns() - t_pbt0;

    printf("=== PBT CSSB Benchmark (%s, arch=%s) ===\n", in_path, pbt_arch_name(pbt_host_arch()));
    printf("Source CSS      : %zu B (parse %.2f ms)\n", css_len, parse_ns / 1e6);
    printf("Kernel CSSB     : %zu B (vs 364KB .astc; valid=%s, serialize=%.2f ms, hydrate=%.2f ms %s)\n",
           kcssb_len, kvalid ? "OK" : "FAIL", kser_ns / 1e6, hydrate_ns / 1e6, hydrate_ok ? "OK" : "FAIL");
    printf("Kernel Static   : %u static / %u dynamic (%.1f%% static) | Hydrated QA: %u props checked, %u mismatches\n",
           kstatic, kdyn, (kstatic + kdyn) ? 100.0 * kstatic / (kstatic + kdyn) : 0.0, kqa_checked, kqa_mismatch);
    printf("Flat-IR CSSB    : %zu B (%.2fx source; valid=%s, compile=%.2f ms)\n",
           cssb.len, (double)cssb.len / (double)(css_len ? css_len : 1), valid ? "OK" : "FAIL", compile_ns / 1e6);
    printf("  Sections      : strings=%zu B, rules=%zu B (%u), static=%zu B (%u), dynamic=%zu B (%u)\n",
           sec_strings.len, sec_rules.len, style_rules, sec_static.len, static_total, sec_dynamic.len, dynamic_total);
    printf("Coverage        : %u / %u expanded longhands typed-static (%.1f%%)\n",
           static_total, expanded_total, expanded_total ? 100.0 * static_total / expanded_total : 0.0);
    printf("Dynamic reasons : sparse/motion=%u, font/text=%u, bg/grad=%u, var/env=%u, transform=%u, shadow=%u, env=%u, other=%u\n",
           dyn_sparse, dyn_font, dyn_bg, dyn_var, dyn_transform, dyn_shadow, dyn_env, dyn_other);
    printf("Differential QA : %u checked, %u mismatches\n", verify_checked, verify_mismatch);
    printf("Apply %ux rules : kernel-static-cascade=%.2f ms vs flat-static=%.2f ms (sink=%u)\n",
           iters, std_apply_ns / 1e6, pbt_apply_ns / 1e6, (unsigned)sink);

    css_cascade_destroy(cas);
    css_computed_destroy(init1);
    css_computed_destroy(init2);
    css_sheet_destroy(sheet);
    aster_destroy(a);
    free(cssb.data); free(sec_strings.data); free(sec_rules.data); free(sec_static.data); free(sec_dynamic.data);
    free(css_buf.data); free(raw);
    return (valid && kvalid && hydrate_ok && verify_mismatch == 0 && kqa_mismatch == 0) ? 0 : 1;
}
