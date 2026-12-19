/* Aster | ESP32-S3, Xtensa LX7 windowed ABI | 2026-12-14 */
#include <xtensa/config/core-isa.h>
#if !XCHAL_HAVE_WINDOWED || !XCHAL_HAVE_LOOPS || !XCHAL_HAVE_MUL32 || !defined(__XTENSA_WINDOWED_ABI__)
#error "Xtensa ARGB32 rows require the windowed ABI, hardware loops and MULL"
#endif

/* Keep two 8-bit channels per multiply. RB and AG each have a 16-bit
 * lane per component. Merge the high bytes without a second literal. */
.macro merge out, rb, ag
    srli    \rb, \rb, 8
    xor     \out, \rb, \ag
    and     \out, \out, a8
    xor     \out, \out, \ag
.endm

/* out = round(pixel * alpha / 255). For each lane t = p*a + 128,
 * (t + (t >> 8)) >> 8 is exact. a8 = lane mask, a9 = rounding bias.
 * Scratch a13..a15. Both multiplies are independent. */
.macro scale out, pixel, alpha
    srli    a14, \pixel, 8
    and     a13, \pixel, a8
    and     a14, a14, a8
    mull    a13, a13, \alpha
    mull    a14, a14, \alpha
    add     a13, a13, a9
    add     a14, a14, a9
    srli    a15, a13, 8
    and     a15, a15, a8
    add     a13, a13, a15
    srli    a15, a14, 8
    and     a15, a15, a8
    add     a14, a14, a15
    merge   \out, a13, a14
.endm

/* Pixman bilinear weights sum to 256, truncate before applying OVER. */
.macro interpolate
    and     a13, a10, a8
    and     a14, a12, a8
    mull    a13, a13, a7
    mull    a14, a14, a6
    srli    a10, a10, 8
    srli    a12, a12, 8
    and     a10, a10, a8
    and     a12, a12, a8
    mull    a10, a10, a7
    mull    a12, a12, a6
    add     a13, a13, a14
    add     a14, a10, a12
    merge   a10, a13, a14
.endm

/* a2 = dst, a3 = src or solid, a4 = width, a5 = adjacent or A8, a6 = weight.
 * No speculative reads beyond the row. A transparent sample skips PSRAM
 * entirely, an opaque one skips the destination read. */
.macro row name, kind
    .section .text.\name,"ax",@progbits
    .align 4
    .global \name
    .type \name, @function
\name:
    entry   a1, 32
    movi    a8, 0x00ff00ff
    movi    a9, 0x00800080
.ifc \kind,mix
    movi    a7, 256
    sub     a7, a7, a6
.endif
.ifc \kind,solid
    mov     a10, a3
    movi    a12, 255
    extui   a11, a3, 24, 8
    sub     a11, a12, a11
.endif
    loopnez a4, 4f
.ifc \kind,copy
    l32i    a10, a3, 0
    addi    a3, a3, 4
.endif
.ifc \kind,mix
    l32i    a10, a3, 0
    l32i    a12, a5, 0
    addi    a3, a3, 4
    addi    a5, a5, 4
    or      a13, a10, a12
    beqz    a13, 3f
    interpolate
.endif
.ifc \kind,mask
    l8ui    a11, a5, 0
    addi    a5, a5, 1
    beqz    a11, 3f
    movi    a12, 255
    mov     a10, a3
    beq     a11, a12, 1f
    scale   a10, a3, a11
1:
.endif
.ifnc \kind,solid
    beqz    a10, 3f
    movi    a12, 255
    extui   a11, a10, 24, 8
    sub     a11, a12, a11
    beqz    a11, 2f
.endif
    l32i    a12, a2, 0
    scale   a12, a12, a11
.ifc \kind,solid
    add     a12, a10, a12
    s32i    a12, a2, 0
.else
    add     a10, a10, a12
2:
    s32i    a10, a2, 0
.endif
3:
    addi    a2, a2, 4
4:
    retw
    .size \name, .-\name
.endm

row aster_xtensa_over, copy
row aster_xtensa_mix_over, mix
row aster_xtensa_solid_over, solid
row aster_xtensa_a8_over, mask
