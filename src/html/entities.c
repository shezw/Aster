/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "html_internal.h"
#include "html_entities.inc"
const HtmlEntity *html_entity_prefix(const uint32_t *input, size_t count, size_t *matched, bool *partial)
{
    size_t lo=0, hi=sizeof(entities)/sizeof(entities[0]);
    const HtmlEntity *best=NULL; *matched=0; *partial=false;
    for (size_t i=0;i<count && lo<hi;++i) {
        size_t left=lo,right=hi;
        while (left<right) { size_t mid=left+(right-left)/2;
            if ((unsigned char)entities[mid].name[i]<input[i]) left=mid+1; else right=mid; }
        lo=left; right=hi;
        while (left<right) { size_t mid=left+(right-left)/2;
            if ((unsigned char)entities[mid].name[i]<=input[i]) left=mid+1; else right=mid; }
        hi=left;
        if (lo==hi) return best;
        if (!entities[lo].name[i+1]) { best=&entities[lo]; *matched=i+1; ++lo; }
    }
    *partial=lo<hi;
    return best;
}
