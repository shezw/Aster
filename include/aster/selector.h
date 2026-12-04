/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SELECTOR_H
#define ASTER_SELECTOR_H
#include "document.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct AsterSelector AsterSelector;
enum {
    ASTER_STATE_HOVER=1, ASTER_STATE_ACTIVE=2, ASTER_STATE_FOCUS=4,
    ASTER_STATE_FOCUS_VISIBLE=8, ASTER_STATE_FOCUS_WITHIN=16,
    ASTER_STATE_INDETERMINATE=32
};
typedef struct {
    AsterNode *scope;
    uint32_t (*state)(void *context,const AsterNode *);
    void *context;
} AsterSelectorContext;
/* Syntax is a strict selector list. Invalid selectors fail atomically.
 * :is()/:where() contain forgiving lists; :not() does not. */
AsterStatus aster_selector_compile(Aster *,const char *,size_t,AsterSelector **out);
void aster_selector_destroy(AsterSelector *);
/* The checked form reports resource failures while evaluating live controls.
 * The boolean convenience form returns false if evaluation cannot finish. */
AsterStatus aster_selector_test(const AsterSelector *,const AsterNode *,const AsterSelectorContext *,bool *matched);
bool aster_selector_matches(const AsterSelector *,const AsterNode *,const AsterSelectorContext *);
/* Specificity of the most specific matching list member; 16 bits each for
 * ID/class/type counts, saturated independently. Zero is also valid. */
bool aster_selector_specificity(const AsterSelector *,const AsterNode *,const AsterSelectorContext *,uint64_t *);
#ifdef __cplusplus
}
#endif
#endif
