/* Aster | Stylesheet rule candidates in cascade order | 2026-11-27
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_CSS_RULE_CANDIDATES_H
#define ASTER_CSS_RULE_CANDIDATES_H
#include "sheet.h"
#include "pseudo.h"
enum { CSS_NODE_KEYS_MAX = 64 };
typedef struct {
    uint32_t hashes[CSS_NODE_KEYS_MAX];
    uint8_t count;
    bool overflow;
} CssNodeKeys;
/* Collect exact 32-bit lowercase selector keys (tag, id, classes, attributes)
 * for one DOM element in a single attribute pass. */
void css_node_keys_collect(const AsterNode *node, CssNodeKeys *out);
/* Return candidate rule indices for one sheet in ascending cascade order using
 * exact rightmost-key hash buckets. Returns false when the caller should fall
 * back to block-by-block css_rule_candidates(). */
bool css_rule_map_collect(CssSheet *sheet, const CssNodeKeys *keys, CssPseudo pseudo,
                          uint16_t *out, size_t capacity, size_t *out_count);
/* Return candidate bits for one aligned block, intersected with the caller's
 * pseudo-element filter. Source order and selector specificity stay intact. */
uint64_t css_rule_candidates(CssSheet *,size_t first,uint64_t features,uint64_t subset);
#endif
