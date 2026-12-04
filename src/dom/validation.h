/* Aster | Native HTML constraint validation | 2026-11-26
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_DOM_VALIDATION_H
#define ASTER_DOM_VALIDATION_H
#include "dom_internal.h"

typedef struct {
    AsterNode node;
    struct DomCustomError *error; /* Only form-associated HTML elements have this slot. */
} DomFormControl;

typedef struct {
    DomFormControl control;
    uint8_t *pattern;
} DomInputControl;

void dom_pattern_clear(AsterNode *);
AsterStatus dom_pattern_flags(AsterNode *, bool multiple_email, unsigned *flags);

enum {
    DOM_MISSING=1, DOM_CUSTOM_ERROR=2, DOM_TYPE_MISMATCH=4, DOM_UNDERFLOW=8,
    DOM_OVERFLOW=16, DOM_STEP_MISMATCH=32, DOM_PATTERN_MISMATCH=64, DOM_BAD_INPUT=128, DOM_ALL_CONSTRAINTS=255
};
typedef enum { DOM_VALIDITY_NONE, DOM_VALIDITY_VALID, DOM_VALIDITY_INVALID } DomValidity;
/* Borrowed for one synchronous selector traversal. Separate form/fieldset
 * entries keep ancestor rules cheap while each descendant is inspected. */
typedef struct DomValidityMemo {
    AsterNode *nodes[3];
    DomValidity states[3];
    uint64_t revision;
} DomValidityMemo;
AsterStatus dom_selector_validity(AsterNode *,DomValidityMemo *,DomValidity *);
AsterStatus dom_selector_range(AsterNode *,int *);
bool dom_form_control_name(const char *);
bool dom_control_will_validate(AsterNode *);
AsterStatus dom_control_set_error(AsterNode *, AsterStringView);
AsterStatus dom_control_flags(AsterNode *, unsigned mask, unsigned *flags);
AsterStatus dom_validation_message(AsterNode *, AsterStringView *);
AsterStatus dom_check_validity(AsterNode *, bool report, bool checkpoints, bool *valid);
bool dom_in_datalist(AsterNode *);
#endif
