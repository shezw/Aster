<!-- Aster | Khronos-Modeled WebGL 1.0 & 2.0 Core Conformance Matrix | 2026-12-31
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->

# 01 — Khronos-Modeled WebGL 1.0 & 2.0 Core Conformance Matrix

Standalone `800x600` WebGL 1.0 & 2.0 conformance suite modeled on Khronos `sdk/tests/conformance/` and `conformance2/`, executing **95 granular assertions** across **10 conformance categories** and rendering a live 10-tile visual diagnostic grid:

1. **`context-attributes-and-mutex`** — WebGL 1.0 / `experimental-webgl` / WebGL 2.0 identity, WebIDL prototypes, cross-context mutex (`2d` / `webgl` / `webgl2`), `alpha`, `depth`, `stencil`, `premultipliedAlpha`, `preserveDrawingBuffer`.
2. **`buffers-vao-instancing-oob`** — Buffer target exclusivity, `copyBufferSubData`, `getBufferSubData`, VAO isolation, `uint8`/`uint16`/`uint32` indexing, `mat4` instanced vertex attributes, and out-of-bounds index `INVALID_OPERATION` guard.
3. **`glsl3-language-and-builtins`** — `#version 300 es` macros, compile-time `const` folding, `floatBitsToUint`/`uintBitsToFloat`, `packUnorm2x16`/`unpackUnorm2x16`, `texelFetch`, `dFdx`/`dFdy` screen derivatives, struct/array uniforms, and aligned `std140` UBOs.
4. **`textures-2d-3d-array-cube-srgb`** — `texStorage2D`/`3D` immutability, `TEXTURE_3D`, `TEXTURE_2D_ARRAY`, `TEXTURE_CUBE_MAP`, `SRGB8_ALPHA8` hardware linearization, `RGBA16F` float filtering, and `WebGLSampler` filter overrides.
5. **`pixel-store-and-pbo`** — `UNPACK_FLIP_Y_WEBGL`, `UNPACK_PREMULTIPLY_ALPHA_WEBGL`, `UNPACK_*` & `PACK_*` sub-rectangles, `PIXEL_UNPACK_BUFFER` & `PIXEL_PACK_BUFFER` byte-offset transfers and view-conflict guards.
6. **`fbo-mrt-msaa-blit`** — Multi-target `drawBuffers`, `clearBufferfv`/`iv`/`uiv` (`RGBA8`, `RGBA32I`, `RGBA32UI`), 4x MSAA `renderbufferStorageMultisample` + `blitFramebuffer` resolve, and FBO feedback-loop detection.
7. **`transform-feedback-and-queries`** — `INTERLEAVED_ATTRIBS`, `RASTERIZER_DISCARD`, `pauseTransformFeedback`/`resumeTransformFeedback`, `TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN`, `ANY_SAMPLES_PASSED` occlusion queries, and `fenceSync`/`clientWaitSync`.
8. **`depth-shadow-stencil-blend`** — `DEPTH_COMPONENT32F` + `sampler2DShadow` hardware depth comparison, scissored stencil masking, `GL_MIN`/`GL_MAX`, and separate RGB/Alpha blending.
9. **`dom-media-and-export`** — `ImageData`, 2D `<canvas>`, 3D WebGL `<canvas>`, and `createImageBitmap` uploads to `texImage2D`, plus `toDataURL('image/png')` and `toDataURL('image/jpeg')` stream verification.
10. **`extensions-and-context-loss`** — Extension catalog object caching identity, `WEBGL_debug_renderer_info`, `WEBGL_debug_shaders`, and `WEBGL_lose_context` (`webglcontextlost` / `webglcontextrestored`) live recovery.
