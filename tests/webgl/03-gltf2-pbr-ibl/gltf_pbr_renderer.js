/* Aster | Spec-Compliant glTF 2.0 Parser & Khronos Split-Sum IBL WebGL2 Renderer | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */

const TYPE_COMPS = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4, MAT4: 16 };

export function mat4Identity() {
  const m = new Float32Array(16);
  m[0] = 1; m[5] = 1; m[10] = 1; m[15] = 1;
  return m;
}

export function mat4Mul(a, b) {
  const o = new Float32Array(16);
  for (let c = 0; c < 4; ++c) {
    for (let r = 0; r < 4; ++r) {
      o[c * 4 + r] =
        a[r] * b[c * 4] +
        a[4 + r] * b[c * 4 + 1] +
        a[8 + r] * b[c * 4 + 2] +
        a[12 + r] * b[c * 4 + 3];
    }
  }
  return o;
}

export function mat4FromTrs(t, q, s) {
  const [qx, qy, qz, qw] = q;
  const x2 = qx + qx, y2 = qy + qy, z2 = qz + qz;
  const xx = qx * x2, xy = qx * y2, xz = qx * z2;
  const yy = qy * y2, yz = qy * z2, zz = qz * z2;
  const wx = qw * x2, wy = qw * y2, wz = qw * z2;
  const [sx, sy, sz] = s;
  return new Float32Array([
    (1 - (yy + zz)) * sx, (xy + wz) * sx, (xz - wy) * sx, 0,
    (xy - wz) * sy, (1 - (xx + zz)) * sy, (yz + wx) * sy, 0,
    (xz + wy) * sz, (yz - wx) * sz, (1 - (xx + yy)) * sz, 0,
    t[0], t[1], t[2], 1
  ]);
}

export function mat4Perspective(fovRad, aspect, near, far) {
  const f = 1.0 / Math.tan(fovRad * 0.5);
  const nf = 1.0 / (near - far);
  return new Float32Array([
    f / aspect, 0, 0, 0,
    0, f, 0, 0,
    0, 0, (far + near) * nf, -1,
    0, 0, 2 * far * near * nf, 0
  ]);
}

export function mat4LookAt(eye, target, up) {
  let zx = eye[0] - target[0], zy = eye[1] - target[1], zz = eye[2] - target[2];
  const zl = Math.hypot(zx, zy, zz) || 1;
  zx /= zl; zy /= zl; zz /= zl;
  let xx = up[1] * zz - up[2] * zy, xy = up[2] * zx - up[0] * zz, xz = up[0] * zy - up[1] * zx;
  const xl = Math.hypot(xx, xy, xz) || 1;
  xx /= xl; xy /= xl; xz /= xl;
  const yx = zy * xz - zz * xy, yy = zz * xx - zx * xz, yz = zx * xy - zy * xx;
  return new Float32Array([
    xx, yx, zx, 0,
    xy, yy, zy, 0,
    xz, yz, zz, 0,
    -(xx * eye[0] + xy * eye[1] + xz * eye[2]),
    -(yx * eye[0] + yy * eye[1] + yz * eye[2]),
    -(zx * eye[0] + zy * eye[1] + zz * eye[2]),
    1
  ]);
}

function linkShader(gl, vsSrc, fsSrc) {
  const vs = gl.createShader(gl.VERTEX_SHADER);
  gl.shaderSource(vs, vsSrc);
  gl.compileShader(vs);
  if (!gl.getShaderParameter(vs, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(vs));
  const fs = gl.createShader(gl.FRAGMENT_SHADER);
  gl.shaderSource(fs, fsSrc);
  gl.compileShader(fs);
  if (!gl.getShaderParameter(fs, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(fs));
  const p = gl.createProgram();
  gl.attachShader(p, vs);
  gl.attachShader(p, fs);
  gl.linkProgram(p);
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
  gl.deleteShader(vs);
  gl.deleteShader(fs);
  return p;
}

/* 1. GPU Precompute: 128x128 Split-Sum Environment BRDF Integration LUT (Hammersley GGX) */
export function precomputeBrdfLutGpu(gl, size = 128) {
  gl.getExtension('EXT_color_buffer_float');
  gl.getExtension('EXT_color_buffer_half_float');
  gl.getExtension('OES_texture_float_linear');

  const lutTex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, lutTex);
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA16F, size, size);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);

  const fbo = gl.createFramebuffer();
  gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, lutTex, 0);
  let isFloatLut = gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;
  if (!isFloatLut) {
    gl.deleteTexture(lutTex);
    const fbTex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, fbTex);
    gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA8, size, size);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, fbTex, 0);
    return bakeIntoBoundFbo(gl, fbo, fbTex, size, false);
  }
  return bakeIntoBoundFbo(gl, fbo, lutTex, size, true);
}

function bakeIntoBoundFbo(gl, fbo, tex, size, isFloat) {
  const prog = linkShader(
    gl,
    '#version 300 es\nlayout(location=0) in vec2 aP;out vec2 vUv;void main(){vUv=aP*0.5+0.5;gl_Position=vec4(aP,0,1);}',
    [
      '#version 300 es',
      'precision highp float;',
      'precision highp int;',
      'in vec2 vUv;',
      'out vec4 fragColor;',
      'const float PI = 3.14159265359;',
      'float radicalInverseVdC(uint bits) {',
      '  bits = (bits << 16u) | (bits >> 16u);',
      '  bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);',
      '  bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);',
      '  bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);',
      '  bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);',
      '  return float(bits) * 2.3283064365386963e-10;',
      '}',
      'vec2 hammersley(uint i, uint N) {',
      '  return vec2(float(i) / float(N), radicalInverseVdC(i));',
      '}',
      'vec3 importanceSampleGGX(vec2 xi, float roughness) {',
      '  float a = roughness * roughness;',
      '  float phi = 2.0 * PI * xi.x;',
      '  float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (a * a - 1.0) * xi.y));',
      '  float sinTheta = sqrt(max(0.0, 1.0 - cosTheta * cosTheta));',
      '  return vec3(cos(phi) * sinTheta, sin(phi) * sinTheta, cosTheta);',
      '}',
      'float geomSchlickGGX(float NdotV, float roughness) {',
      '  float k = (roughness * roughness) * 0.5;',
      '  return NdotV / (NdotV * (1.0 - k) + k + 1e-5);',
      '}',
      'void main() {',
      '  float NdotV = clamp(vUv.x, 0.02, 1.0);',
      '  float roughness = clamp(vUv.y, 0.04, 1.0);',
      '  vec3 V = vec3(sqrt(1.0 - NdotV * NdotV), 0.0, NdotV);',
      '  float A = 0.0;',
      '  float B = 0.0;',
      '  const uint SAMPLE_COUNT = 64u;',
      '  for (uint i = 0u; i < SAMPLE_COUNT; ++i) {',
      '    vec2 xi = hammersley(i, SAMPLE_COUNT);',
      '    vec3 H = importanceSampleGGX(xi, roughness);',
      '    vec3 L = normalize(2.0 * dot(V, H) * H - V);',
      '    float NdotL = max(L.z, 0.0);',
      '    float NdotH = max(H.z, 0.0);',
      '    float VdotH = max(dot(V, H), 0.0);',
      '    if (NdotL > 0.0) {',
      '      float G = geomSchlickGGX(NdotV, roughness) * geomSchlickGGX(NdotL, roughness);',
      '      float GVis = (G * VdotH) / max(NdotH * NdotV, 1e-4);',
      '      float Fc = pow(1.0 - VdotH, 5.0);',
      '      A += (1.0 - Fc) * GVis;',
      '      B += Fc * GVis;',
      '    }',
      '  }',
      '  fragColor = vec4(clamp(A / float(SAMPLE_COUNT), 0.0, 1.0), clamp(B / float(SAMPLE_COUNT), 0.0, 1.0), 0.0, 1.0);',
      '}'
    ].join('\n')
  );

  const vao = gl.createVertexArray();
  gl.bindVertexArray(vao);
  const vbo = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);

  gl.viewport(0, 0, size, size);
  gl.useProgram(prog);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);

  /* Read back grazing vs normal-incidence BRDF samples to verify quasi-Monte-Carlo LUT */
  let grazing = [0, 0];
  let normalInc = [0, 0];
  if (isFloat) {
    const fpx = new Float32Array(4);
    gl.readPixels(8, 16, 1, 1, gl.RGBA, gl.FLOAT, fpx);
    grazing = [fpx[0], fpx[1]];
    gl.readPixels(118, 16, 1, 1, gl.RGBA, gl.FLOAT, fpx);
    normalInc = [fpx[0], fpx[1]];
  } else {
    const upx = new Uint8Array(4);
    gl.readPixels(8, 16, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, upx);
    grazing = [upx[0] / 255, upx[1] / 255];
    gl.readPixels(118, 16, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, upx);
    normalInc = [upx[0] / 255, upx[1] / 255];
  }

  gl.bindVertexArray(null);
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  gl.deleteFramebuffer(fbo);
  return { texture: tex, size, isFloat, grazing, normalInc };
}

/* 2. Mipmapped HDR-style Sky-Ground + Studio Softbox Environment TEXTURE_CUBE_MAP */
export function createPrefilteredEnvCubemap(gl, baseSize = 32) {
  const maxMip = Math.floor(Math.log2(baseSize));
  const cube = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_CUBE_MAP, cube);
  gl.texStorage2D(gl.TEXTURE_CUBE_MAP, maxMip + 1, gl.RGBA8, baseSize, baseSize);

  for (let mip = 0; mip <= maxMip; ++mip) {
    const dim = Math.max(1, baseSize >> mip);
    const rough = mip / maxMip;
    const sharp = Math.max(1.2, 26.0 * (1.0 - rough * 0.88));
    const hDecay = 8.0 - 5.0 * rough;
    const pixels = new Uint8Array(dim * dim * 4);
    for (let face = 0; face < 6; ++face) {
      let off = 0;
      for (let y = 0; y < dim; ++y) {
        const v = ((y + 0.5) / dim) * 2.0 - 1.0;
        for (let x = 0; x < dim; ++x) {
          const u = ((x + 0.5) / dim) * 2.0 - 1.0;
          let rx = 0, ry = 0, rz = 0;
          if (face === 0) { rx = 1; ry = -v; rz = -u; }
          else if (face === 1) { rx = -1; ry = -v; rz = u; }
          else if (face === 2) { rx = u; ry = 1; rz = v; }
          else if (face === 3) { rx = u; ry = -1; rz = -v; }
          else if (face === 4) { rx = u; ry = -v; rz = 1; }
          else { rx = -u; ry = -v; rz = -1; }
          const invL = 1.0 / (Math.hypot(rx, ry, rz) || 1.0);
          const dx = rx * invL, dy = ry * invL, dz = rz * invL;

          const skyWeight = dy > 0.0 ? dy : 0.0;
          const gndWeight = dy < 0.0 ? -dy : 0.0;
          const horizon = Math.exp(-dy * dy * hDecay);
          const dKey = dx * 0.45 + dy * 0.72 + dz * 0.52;
          const dRim = -dx * 0.55 + dy * 0.65 + dz * 0.52;
          const sbKey = dKey > 0.0 ? Math.pow(dKey, sharp) : 0.0;
          const sbRim = dRim > 0.0 ? Math.pow(dRim, sharp * 0.75) : 0.0;

          const r = 0.05 + 0.24 * skyWeight + 0.07 * gndWeight + 0.24 * horizon + 0.95 * sbKey + 0.35 * sbRim;
          const g = 0.08 + 0.44 * skyWeight + 0.08 * gndWeight + 0.34 * horizon + 0.90 * sbKey + 0.65 * sbRim;
          const b = 0.14 + 0.78 * skyWeight + 0.10 * gndWeight + 0.48 * horizon + 0.82 * sbKey + 0.95 * sbRim;
          pixels[off++] = r >= 1.0 ? 255 : Math.round(r * 255);
          pixels[off++] = g >= 1.0 ? 255 : Math.round(g * 255);
          pixels[off++] = b >= 1.0 ? 255 : Math.round(b * 255);
          pixels[off++] = 255;
        }
      }
      gl.texSubImage2D(gl.TEXTURE_CUBE_MAP_POSITIVE_X + face, mip, 0, 0, dim, dim, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
    }
  }

  gl.texParameteri(gl.TEXTURE_CUBE_MAP, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
  gl.texParameteri(gl.TEXTURE_CUBE_MAP, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_CUBE_MAP, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_CUBE_MAP, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  return { texture: cube, maxMip };
}

const B64_DEC = (() => {
  const lut = new Int8Array(128).fill(-1);
  const alpha = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';
  for (let i = 0; i < alpha.length; ++i) lut[alpha.charCodeAt(i)] = i;
  return lut;
})();

function decodeBase64DataUri(uri) {
  const ascii = new TextEncoder().encode(uri);
  let start = 0;
  for (let i = 0; i < ascii.length; ++i) {
    if (ascii[i] === 44) { start = i + 1; break; }
  }
  let end = ascii.length;
  while (end > start && (ascii[end - 1] === 61 || ascii[end - 1] <= 32)) {
    end -= 1;
  }
  const outLen = Math.floor(((end - start) * 3) / 4);
  const u8 = new Uint8Array(outLen);
  let oi = 0;
  let acc = 0;
  let bits = 0;
  for (let i = start; i < end; ++i) {
    const code = ascii[i];
    const v = code < 128 ? B64_DEC[code] : -1;
    if (v < 0) continue;
    acc = (acc << 6) | v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      if (oi < outLen) u8[oi++] = (acc >> bits) & 0xFF;
    }
  }
  return u8;
}

/* 3. Spec-Compliant glTF 2.0 Loader + Split-Sum PBR Renderer */
export async function createGltf2PbrRenderer(gl, gltfJson, ibl) {
  if (!gltfJson || !gltfJson.asset || gltfJson.asset.version !== '2.0') {
    throw new Error('Invalid glTF 2.0 asset header');
  }

  /* Decode base64 binary buffers without intermediate atob() string allocation */
  const rawBuffers = (gltfJson.buffers || []).map((buf) => decodeBase64DataUri(buf.uri).buffer);

  /* Decode embedded images (bufferView + mimeType or data: URI) via createImageBitmap(Blob) */
  const decodedBitmaps = [];
  for (const imgDef of (gltfJson.images || [])) {
    let bytes;
    let mime = imgDef.mimeType || 'image/png';
    if (typeof imgDef.bufferView === 'number') {
      const bv = gltfJson.bufferViews[imgDef.bufferView];
      bytes = new Uint8Array(rawBuffers[bv.buffer], bv.byteOffset || 0, bv.byteLength);
    } else if (imgDef.uri) {
      bytes = decodeBase64DataUri(imgDef.uri);
    }
    const bmp = await createImageBitmap(new Blob([bytes], { type: mime }));
    decodedBitmaps.push(bmp);
  }

  /* Upload glTF textures + sampler parameters */
  const glTextures = (gltfJson.textures || []).map((tDef) => {
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    const bmp = decodedBitmaps[tDef.source];
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, bmp);
    gl.generateMipmap(gl.TEXTURE_2D);
    const smp = (gltfJson.samplers && typeof tDef.sampler === 'number') ? gltfJson.samplers[tDef.sampler] : {};
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, smp.magFilter || gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, smp.minFilter || gl.LINEAR_MIPMAP_LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, smp.wrapS || gl.REPEAT);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, smp.wrapT || gl.REPEAT);
    return tex;
  });
  for (const bmp of decodedBitmaps) bmp.close();

  /* Fallback 1x1 white & flat-normal textures */
  function make1x1(rgba) {
    const t = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, t);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array(rgba));
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    return t;
  }
  const whiteTex = make1x1([255, 255, 255, 255]);
  const flatNormalTex = make1x1([128, 128, 255, 255]);

  /* Upload glTF mesh primitives to WebGL2 VAOs */
  const gpuMeshes = (gltfJson.meshes || []).map((meshDef) =>
    meshDef.primitives.map((prim) => {
      const vao = gl.createVertexArray();
      gl.bindVertexArray(vao);

      function bindAttr(semantic, loc) {
        const accIdx = prim.attributes[semantic];
        if (accIdx === undefined) return;
        const acc = gltfJson.accessors[accIdx];
        const bv = gltfJson.bufferViews[acc.bufferView];
        const slice = new Uint8Array(rawBuffers[bv.buffer], bv.byteOffset || 0, bv.byteLength);
        const vbo = gl.createBuffer();
        gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
        gl.bufferData(gl.ARRAY_BUFFER, slice, gl.STATIC_DRAW);
        gl.enableVertexAttribArray(loc);
        gl.vertexAttribPointer(loc, TYPE_COMPS[acc.type], acc.componentType, Boolean(acc.normalized), bv.byteStride || 0, acc.byteOffset || 0);
      }

      bindAttr('POSITION', 0);
      bindAttr('NORMAL', 1);
      bindAttr('TEXCOORD_0', 2);
      bindAttr('TANGENT', 3);

      const idxAcc = gltfJson.accessors[prim.indices];
      const idxBv = gltfJson.bufferViews[idxAcc.bufferView];
      const ibo = gl.createBuffer();
      gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo);
      gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint8Array(rawBuffers[idxBv.buffer], idxBv.byteOffset || 0, idxBv.byteLength), gl.STATIC_DRAW);
      gl.bindVertexArray(null);

      return {
        vao,
        count: idxAcc.count,
        indexType: idxAcc.componentType,
        indexOffset: idxAcc.byteOffset || 0,
        mode: prim.mode !== undefined ? prim.mode : gl.TRIANGLES,
        material: gltfJson.materials[prim.material !== undefined ? prim.material : 0]
      };
    })
  );

  const prog = linkShader(
    gl,
    [
      '#version 300 es',
      'layout(location=0) in vec3 aPos;',
      'layout(location=1) in vec3 aNormal;',
      'layout(location=2) in vec2 aUv;',
      'layout(location=3) in vec4 aTangent;',
      'uniform mat4 uModel;',
      'uniform mat4 uViewProj;',
      'out vec3 vWorldPos;',
      'out vec3 vNormal;',
      'out vec3 vTangent;',
      'out float vTanSign;',
      'out vec2 vUv;',
      'void main() {',
      '  vec4 wp = uModel * vec4(aPos, 1.0);',
      '  vWorldPos = wp.xyz;',
      '  mat3 nMat = mat3(uModel);',
      '  vNormal = normalize(nMat * aNormal);',
      '  vTangent = normalize(nMat * aTangent.xyz);',
      '  vTanSign = aTangent.w;',
      '  vUv = aUv;',
      '  gl_Position = uViewProj * wp;',
      '}'
    ].join('\n'),
    [
      '#version 300 es',
      'precision highp float;',
      'in vec3 vWorldPos;',
      'in vec3 vNormal;',
      'in vec3 vTangent;',
      'in float vTanSign;',
      'in vec2 vUv;',
      'uniform vec3 uCamPos;',
      'uniform vec4 uBaseColorFactor;',
      'uniform vec2 uMetalRoughFactor;',
      'uniform vec3 uEmissiveFactor;',
      'uniform int uAlphaMode;', /* 0 OPAQUE, 1 MASK, 2 BLEND */
      'uniform float uAlphaCutoff;',
      'uniform float uNormalScale;',
      'uniform float uMaxMip;',
      'uniform sampler2D uBaseColorTex;',
      'uniform sampler2D uMetalRoughTex;',
      'uniform sampler2D uNormalTex;',
      'uniform sampler2D uBrdfLut;',
      'uniform samplerCube uEnvCube;',
      'out vec4 fragColor;',
      'const float PI = 3.14159265359;',
      'void main() {',
      '  vec4 texCol = texture(uBaseColorTex, vUv);',
      '  vec3 albedo = pow(texCol.rgb, vec3(2.2)) * pow(uBaseColorFactor.rgb, vec3(2.2));',
      '  float alpha = texCol.a * uBaseColorFactor.a;',
      '  if (uAlphaMode == 1 && alpha < uAlphaCutoff) discard;',
      '  vec4 mrSample = texture(uMetalRoughTex, vUv);',
      '  float roughness = clamp(mrSample.g * uMetalRoughFactor.y, 0.045, 1.0);',
      '  float metallic = clamp(mrSample.b * uMetalRoughFactor.x, 0.0, 1.0);',
      '  vec3 N = normalize(vNormal);',
      '  if (!gl_FrontFacing) N = -N;',
      '  vec3 T = normalize(vTangent - N * dot(N, vTangent));',
      '  vec3 B = cross(N, T) * vTanSign;',
      '  vec3 nSample = texture(uNormalTex, vUv).xyz * 2.0 - 1.0;',
      '  nSample.xy *= uNormalScale;',
      '  N = normalize(mat3(T, B, N) * nSample);',
      '  vec3 V = normalize(uCamPos - vWorldPos);',
      '  float NdotV = max(dot(N, V), 0.001);',
      '  vec3 R = reflect(-V, N);',
      '  vec3 F0 = mix(vec3(0.04), albedo, metallic);',
      '  /* Direct Cook-Torrance GGX Key Light */',
      '  vec3 L = normalize(vec3(0.55, 0.72, 0.62));',
      '  vec3 H = normalize(V + L);',
      '  float NdotL = max(dot(N, L), 0.0);',
      '  float NdotH = max(dot(N, H), 0.0);',
      '  float VdotH = max(dot(V, H), 0.0);',
      '  float a2 = roughness * roughness * roughness * roughness;',
      '  float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;',
      '  float D = a2 / max(PI * denom * denom, 1e-5);',
      '  float k = ((roughness + 1.0) * (roughness + 1.0)) * 0.125;',
      '  float G = (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k));',
      '  vec3 F = F0 + (1.0 - F0) * pow(1.0 - VdotH, 5.0);',
      '  vec3 specDir = (D * G * F) / max(4.0 * NdotV * NdotL, 1e-4);',
      '  vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);',
      '  vec3 direct = (kD * albedo / PI + specDir) * vec3(2.4, 2.3, 2.15) * NdotL;',
      '  /* Khronos Split-Sum Specular & Diffuse IBL */',
      '  vec3 F_ibl = F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(1.0 - NdotV, 5.0);',
      '  vec3 prefiltered = pow(textureLod(uEnvCube, R, roughness * uMaxMip).rgb, vec3(2.2)) * 1.45;',
      '  vec2 brdf = texture(uBrdfLut, vec2(NdotV, roughness)).rg;',
      '  vec3 specIBL = prefiltered * (F_ibl * brdf.x + brdf.y);',
      '  vec3 irradiance = pow(textureLod(uEnvCube, N, uMaxMip).rgb, vec3(2.2));',
      '  vec3 diffIBL = irradiance * albedo * (1.0 - metallic) * (1.0 - F_ibl);',
      '  vec3 hdr = direct + specIBL + diffIBL + uEmissiveFactor;',
      '  /* ACES Filmic Tone Mapping + Gamma 2.2 */',
      '  vec3 mapped = (hdr * (2.51 * hdr + 0.03)) / (hdr * (2.43 * hdr + 0.59) + 0.14);',
      '  vec3 srgb = pow(clamp(mapped, 0.0, 1.0), vec3(1.0 / 2.2));',
      '  fragColor = vec4(srgb, uAlphaMode == 2 ? alpha : 1.0);',
      '}'
    ].join('\n')
  );

  const locs = {
    uModel: gl.getUniformLocation(prog, 'uModel'),
    uViewProj: gl.getUniformLocation(prog, 'uViewProj'),
    uCamPos: gl.getUniformLocation(prog, 'uCamPos'),
    uBaseColorFactor: gl.getUniformLocation(prog, 'uBaseColorFactor'),
    uMetalRoughFactor: gl.getUniformLocation(prog, 'uMetalRoughFactor'),
    uEmissiveFactor: gl.getUniformLocation(prog, 'uEmissiveFactor'),
    uAlphaMode: gl.getUniformLocation(prog, 'uAlphaMode'),
    uAlphaCutoff: gl.getUniformLocation(prog, 'uAlphaCutoff'),
    uNormalScale: gl.getUniformLocation(prog, 'uNormalScale'),
    uMaxMip: gl.getUniformLocation(prog, 'uMaxMip'),
    uBaseColorTex: gl.getUniformLocation(prog, 'uBaseColorTex'),
    uMetalRoughTex: gl.getUniformLocation(prog, 'uMetalRoughTex'),
    uNormalTex: gl.getUniformLocation(prog, 'uNormalTex'),
    uBrdfLut: gl.getUniformLocation(prog, 'uBrdfLut'),
    uEnvCube: gl.getUniformLocation(prog, 'uEnvCube')
  };

  function renderScene(viewProj, camPos, rootExtraMat) {
    const drawItems = [];
    const sceneDef = gltfJson.scenes[gltfJson.scene || 0];

    function traverseNode(nodeIdx, parentMat) {
      const node = gltfJson.nodes[nodeIdx];
      let localMat;
      if (node.matrix) {
        localMat = new Float32Array(node.matrix);
      } else {
        localMat = mat4FromTrs(
          node.translation || [0, 0, 0],
          node.rotation || [0, 0, 0, 1],
          node.scale || [1, 1, 1]
        );
      }
      const worldMat = mat4Mul(parentMat, localMat);
      if (typeof node.mesh === 'number') {
        for (const prim of gpuMeshes[node.mesh]) {
          const dx = worldMat[12] - camPos[0];
          const dy = worldMat[13] - camPos[1];
          const dz = worldMat[14] - camPos[2];
          drawItems.push({ prim, worldMat, distSq: dx * dx + dy * dy + dz * dz });
        }
      }
      for (const childIdx of (node.children || [])) {
        traverseNode(childIdx, worldMat);
      }
    }

    const rootBase = rootExtraMat || mat4Identity();
    for (const rootIdx of sceneDef.nodes) traverseNode(rootIdx, rootBase);

    const opaqueAndMask = drawItems.filter((d) => d.prim.material.alphaMode !== 'BLEND');
    const blended = drawItems
      .filter((d) => d.prim.material.alphaMode === 'BLEND')
      .sort((a, b) => b.distSq - a.distSq);

    gl.useProgram(prog);
    gl.uniformMatrix4fv(locs.uViewProj, false, viewProj);
    gl.uniform3fv(locs.uCamPos, camPos);
    gl.uniform1f(locs.uMaxMip, ibl.maxMip);

    gl.activeTexture(gl.TEXTURE3);
    gl.bindTexture(gl.TEXTURE_2D, ibl.brdfLut);
    gl.uniform1i(locs.uBrdfLut, 3);

    gl.activeTexture(gl.TEXTURE4);
    gl.bindTexture(gl.TEXTURE_CUBE_MAP, ibl.envCube);
    gl.uniform1i(locs.uEnvCube, 4);

    function drawOne(item) {
      const { prim, worldMat } = item;
      const mat = prim.material;
      const pbr = mat.pbrMetallicRoughness || {};
      gl.uniformMatrix4fv(locs.uModel, false, worldMat);
      gl.uniform4fv(locs.uBaseColorFactor, pbr.baseColorFactor || [1, 1, 1, 1]);
      gl.uniform2f(
        locs.uMetalRoughFactor,
        pbr.metallicFactor !== undefined ? pbr.metallicFactor : 1.0,
        pbr.roughnessFactor !== undefined ? pbr.roughnessFactor : 1.0
      );
      gl.uniform3fv(locs.uEmissiveFactor, mat.emissiveFactor || [0, 0, 0]);
      const modeInt = mat.alphaMode === 'MASK' ? 1 : (mat.alphaMode === 'BLEND' ? 2 : 0);
      gl.uniform1i(locs.uAlphaMode, modeInt);
      gl.uniform1f(locs.uAlphaCutoff, mat.alphaCutoff !== undefined ? mat.alphaCutoff : 0.5);
      gl.uniform1f(locs.uNormalScale, (mat.normalTexture && mat.normalTexture.scale) || 0.0);

      if (mat.doubleSided) gl.disable(gl.CULL_FACE);
      else { gl.enable(gl.CULL_FACE); gl.cullFace(gl.BACK); }

      gl.activeTexture(gl.TEXTURE0);
      gl.bindTexture(gl.TEXTURE_2D, pbr.baseColorTexture ? glTextures[pbr.baseColorTexture.index] : whiteTex);
      gl.uniform1i(locs.uBaseColorTex, 0);

      gl.activeTexture(gl.TEXTURE1);
      gl.bindTexture(gl.TEXTURE_2D, pbr.metallicRoughnessTexture ? glTextures[pbr.metallicRoughnessTexture.index] : whiteTex);
      gl.uniform1i(locs.uMetalRoughTex, 1);

      gl.activeTexture(gl.TEXTURE2);
      gl.bindTexture(gl.TEXTURE_2D, mat.normalTexture ? glTextures[mat.normalTexture.index] : flatNormalTex);
      gl.uniform1i(locs.uNormalTex, 2);

      gl.bindVertexArray(prim.vao);
      gl.drawElements(prim.mode, prim.count, prim.indexType, prim.indexOffset);
    }

    gl.enable(gl.DEPTH_TEST);
    gl.depthFunc(gl.LEQUAL);
    gl.depthMask(true);
    gl.disable(gl.BLEND);
    for (const item of opaqueAndMask) drawOne(item);

    gl.enable(gl.BLEND);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    gl.depthMask(false);
    for (const item of blended) drawOne(item);
    gl.depthMask(true);
    gl.disable(gl.BLEND);
    gl.bindVertexArray(null);

    return drawItems.length;
  }

  return {
    nodeCount: gltfJson.nodes.length,
    meshCount: gltfJson.meshes.length,
    materialCount: gltfJson.materials.length,
    textureCount: glTextures.length,
    renderScene
  };
}
