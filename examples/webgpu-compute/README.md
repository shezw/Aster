<!-- Aster | WebGPU GPGPU Compute & 4x MSAA 3D Render Suite | 2026-12-31
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->

# WebGPU Compute & 3D Crystal Suite

Dual GPGPU Compute + 4x MSAA 3D Render application verifying Aster's WebGPU 1.0 implementation over `xuper3d` and `XJS`:

1. **Part A1 — Tiled 64x64 Float32 Matrix Multiplication (`@compute @workgroup_size(8, 8)`)**: Uses `var<workgroup>` shared memory tiles and `workgroupBarrier()` synchronization across `storage` buffers, read back via `copyBufferToBuffer` + `GPUBuffer.mapAsync(GPUMapMode.READ)` and verified against exact IEEE-754 Float32 CPU reference (`maxAbsErr < 1e-4`).
2. **Part A2 — 256-Particle Gravitational N-Body Step (`@compute @workgroup_size(8, 8)`)**: Computes softened all-pairs Newtonian gravity in shared memory tiles, verifying Float32 accuracy against CPU reference and mechanical energy conservation (`KE + PE`).
3. **Part B — 4x MSAA Depth-Tested 3D Crystal Render (`GPUCanvasContext`)**: Renders a faceted 3D bipyramid crystal + crown ring with `depth32float` depth testing, 4x MSAA resolve, UBO camera matrices, procedural 64x64 RGBA8 texture, and linear sampler into an HTML dashboard card.

## Running

```sh
./build-web3d/runtime/aster_view_demo \
  --meditation \
  --app examples/webgpu-compute \
  --backend roman \
  --viewport 800x600 \
  --budget-mib unlimited \
  --system-fonts \
  --run-ms 1200 \
  --dump /tmp/webgpu-roman.argb
```

## Verification Contract (`window.__WEBGPU_GATE__`)

Logs `JSON.stringify(window.__WEBGPU_GATE__)` reporting `{ ok, adapter, computeMaxErr, particleEnergyOk, renderedPixelOk }`.
