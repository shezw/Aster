/* Aster | Kernel SLOT ABI v1 (Framework-Agnostic Staticization Primitives) | 2026-12-03
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_SLOT_ABI_H
#define ASTER_SLOT_ABI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ASTER_SLOT_ABI_VERSION 1u
#define ASTER_SLOT_ASTB_MAGIC0 'A'
#define ASTER_SLOT_ASTB_MAGIC1 'S'
#define ASTER_SLOT_ASTB_MAGIC2 'T'
#define ASTER_SLOT_ASTB_MAGIC3 'B'

/* Blueprint (.astb) node kinds */
typedef enum AsterSlotNodeKind {
    ASTER_SLOT_NODE_HTML    = 0,
    ASTER_SLOT_NODE_SVG     = 1,
    ASTER_SLOT_NODE_TEXT    = 2,
    ASTER_SLOT_NODE_COMMENT = 3
} AsterSlotNodeKind;

/* Action event bitmask for zero-wrapper Host->JS direct dispatch */
typedef enum AsterSlotActionMask {
    ASTER_SLOT_ACT_CLICK        = 1u << 0,
    ASTER_SLOT_ACT_POINTER_DOWN = 1u << 1,
    ASTER_SLOT_ACT_POINTER_MOVE = 1u << 2,
    ASTER_SLOT_ACT_POINTER_UP   = 1u << 3,
    ASTER_SLOT_ACT_INPUT        = 1u << 4,
    ASTER_SLOT_ACT_CHANGE       = 1u << 5,
    ASTER_SLOT_ACT_KEY_DOWN     = 1u << 6
} AsterSlotActionMask;

/* Batch commit command opcodes (each command = 4 x uint32_t: [hdr, slotId, a, b])
 * hdr = opcode | (sub << 8) | (aux << 16) */
typedef enum AsterSlotOpcode {
    ASTER_SLOT_OP_NOP           = 0,
    /* a = strIdx; mutates text node (or single text child) in place */
    ASTER_SLOT_OP_SET_TEXT      = 1,
    /* a = (int32_t) integer formatted in C into stack buffer */
    ASTER_SLOT_OP_SET_TEXT_I32  = 2,
    /* a = template strIdx (with %d / %.1f placeholders), b = f32 offset, sub = argCount (1..4) */
    ASTER_SLOT_OP_SET_TEXT_FMT  = 3,
    /* a = class strIdx (short-circuited when unchanged) */
    ASTER_SLOT_OP_SET_CLASS     = 4,
    /* a = token strIdx, b = 0 remove / 1 add */
    ASTER_SLOT_OP_TOGGLE_CLASS  = 5,
    /* a = attr name strIdx, b = val strIdx (0xFFFFFFFF removes attr) */
    ASTER_SLOT_OP_SET_ATTR      = 6,
    /* a = AsterSlotStyleProp, b = f32 offset (sub = unit/flags) */
    ASTER_SLOT_OP_SET_STYLE_F32 = 7,
    /* a = var name strIdx ("--p"), b = f32 offset, sub = AsterSlotUnit */
    ASTER_SLOT_OP_SET_STYLE_VAR = 8,
    /* a = AsterSlotSvgAttr (or 0xFF with aux=attrNameStrIdx), b = f32 offset */
    ASTER_SLOT_OP_SET_SVG_F32   = 9,
    /* a = val strIdx; updates <input>/<textarea> value via dom_edit_set */
    ASTER_SLOT_OP_SET_CTRL_VAL  = 10,
    /* a = 0 hide (add is-hidden) / 1 show (remove is-hidden) */
    ASTER_SLOT_OP_SET_VISIBLE   = 11,
    /* a = style prop name strIdx, b = style value strIdx (generic fallback) */
    ASTER_SLOT_OP_SET_STYLE_STR = 12
} AsterSlotOpcode;

typedef enum AsterSlotStyleProp {
    ASTER_SLOT_STYLE_OPACITY        = 0, /* 1 float */
    ASTER_SLOT_STYLE_WIDTH_PX       = 1, /* 1 float */
    ASTER_SLOT_STYLE_HEIGHT_PX      = 2, /* 1 float */
    ASTER_SLOT_STYLE_LEFT_PX        = 3, /* 1 float */
    ASTER_SLOT_STYLE_TOP_PX         = 4, /* 1 float */
    ASTER_SLOT_STYLE_TRANSLATE_X    = 5, /* 1 float (px) */
    ASTER_SLOT_STYLE_TRANSLATE_Y    = 6, /* 1 float (px) */
    ASTER_SLOT_STYLE_ROTATE_DEG     = 7, /* 1 float (deg) */
    ASTER_SLOT_STYLE_TX_ROTATE      = 8, /* 2 floats: translateX(f0 px) rotate(f1 deg) */
    ASTER_SLOT_STYLE_TX_TY          = 9, /* 2 floats: translate3d(f0 px, f1 px, 0) */
    ASTER_SLOT_STYLE_SCALE          = 10 /* 1 float */
} AsterSlotStyleProp;

typedef enum AsterSlotUnit {
    ASTER_SLOT_UNIT_NONE = 0,
    ASTER_SLOT_UNIT_PX   = 1,
    ASTER_SLOT_UNIT_PCT  = 2,
    ASTER_SLOT_UNIT_DEG  = 3
} AsterSlotUnit;

typedef enum AsterSlotSvgAttr {
    ASTER_SLOT_SVG_STROKE_DASHOFFSET = 0, /* 1 float */
    ASTER_SLOT_SVG_ROTATE_3          = 1, /* 3 floats: rotate(f0 f1 f2) */
    ASTER_SLOT_SVG_CX                = 2, /* 1 float */
    ASTER_SLOT_SVG_CY                = 3, /* 1 float */
    ASTER_SLOT_SVG_R                 = 4, /* 1 float */
    ASTER_SLOT_SVG_X                 = 5, /* 1 float */
    ASTER_SLOT_SVG_Y                 = 6, /* 1 float */
    ASTER_SLOT_SVG_WIDTH             = 7, /* 1 float */
    ASTER_SLOT_SVG_HEIGHT            = 8  /* 1 float */
} AsterSlotSvgAttr;

typedef enum AsterSlotBranchMode {
    ASTER_SLOT_BRANCH_DISPOSE = 0,
    ASTER_SLOT_BRANCH_KEEP    = 1
} AsterSlotBranchMode;

#ifdef __cplusplus
}
#endif

#endif /* ASTER_SLOT_ABI_H */
