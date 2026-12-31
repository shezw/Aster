/* Aster | Complete 3D Support Public Header (xuper3d / WebGL 1&2 / WebGPU / CSS 3D) | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_WEB3D_H
#define ASTER_WEB3D_H

#include "aster.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ASTER_3D_CAP_WEBGL1 = 1u << 0,
    ASTER_3D_CAP_WEBGL2 = 1u << 1,
    ASTER_3D_CAP_WEBGPU = 1u << 2,
    ASTER_3D_CAP_CSS3D  = 1u << 3
} Aster3DCapsFlags;

/* Returns bitmask of compiled 3D capabilities (0 when ENABLE_3D=OFF). */
uint32_t aster_3d_compiled_caps(void);

/* Returns true if a hardware 3D device (Metal / Vulkan / GLES3 / GL Core) is available at runtime. */
bool aster_3d_hardware_available(Aster *instance);

#ifdef __cplusplus
}
#endif

#endif /* ASTER_WEB3D_H */
