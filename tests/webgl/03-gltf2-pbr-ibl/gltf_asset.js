/* Aster | Spec-Compliant Khronos glTF 2.0 Sci-Fi Core Assembly Asset Builder | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */

const B64_ALPHABET = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';

function bytesToBase64(bytes) {
  const len = bytes.length;
  const full = len - (len % 3);
  const out = new Array(Math.ceil(len / 3) * 4);
  let oi = 0;
  for (let i = 0; i < full; i += 3) {
    const n = (bytes[i] << 16) | (bytes[i + 1] << 8) | bytes[i + 2];
    out[oi++] = B64_ALPHABET[(n >> 18) & 63];
    out[oi++] = B64_ALPHABET[(n >> 12) & 63];
    out[oi++] = B64_ALPHABET[(n >> 6) & 63];
    out[oi++] = B64_ALPHABET[n & 63];
  }
  const rem = len - full;
  if (rem === 1) {
    const n = bytes[full] << 16;
    out[oi++] = B64_ALPHABET[(n >> 18) & 63];
    out[oi++] = B64_ALPHABET[(n >> 12) & 63];
    out[oi++] = '=';
    out[oi++] = '=';
  } else if (rem === 2) {
    const n = (bytes[full] << 16) | (bytes[full + 1] << 8);
    out[oi++] = B64_ALPHABET[(n >> 18) & 63];
    out[oi++] = B64_ALPHABET[(n >> 12) & 63];
    out[oi++] = B64_ALPHABET[(n >> 6) & 63];
    out[oi++] = '=';
  }
  return out.join('');
}

const CRC32_TABLE = (() => {
  const tbl = new Uint32Array(256);
  for (let n = 0; n < 256; ++n) {
    let c = n;
    for (let k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
    tbl[n] = c >>> 0;
  }
  return tbl;
})();

function crc32Range(buf, start, end) {
  let c = 0xFFFFFFFF;
  for (let i = start; i < end; ++i) c = CRC32_TABLE[(c ^ buf[i]) & 0xFF] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}

function writeU32BE(buf, off, val) {
  buf[off] = (val >>> 24) & 0xFF;
  buf[off + 1] = (val >>> 16) & 0xFF;
  buf[off + 2] = (val >>> 8) & 0xFF;
  buf[off + 3] = val & 0xFF;
}

/* Fast zero-GC RFC-2083 RGBA8 PNG encoder for glTF 2.0 image/png bufferViews */
function encodeRgbaPngBytes(width, height, rgba) {
  const stride = width * 4;
  const rawLen = height * (1 + stride);
  /* Single uncompressed DEFLATE block requires rawLen <= 65535 (e.g. 64x64 RGBA = 16448 <= 65535) */
  const zLen = 2 + 5 + rawLen + 4;
  const total = 8 + (12 + 13) + (12 + zLen) + 12;
  const out = new Uint8Array(total);
  out.set([0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A], 0);

  let p = 8;
  /* IHDR */
  writeU32BE(out, p, 13);
  out.set([0x49, 0x48, 0x44, 0x52], p + 4);
  writeU32BE(out, p + 8, width);
  writeU32BE(out, p + 12, height);
  out[p + 16] = 8; /* bit depth */
  out[p + 17] = 6; /* RGBA */
  out[p + 18] = 0;
  out[p + 19] = 0;
  out[p + 20] = 0;
  writeU32BE(out, p + 21, crc32Range(out, p + 4, p + 21));
  p += 25;

  /* IDAT */
  writeU32BE(out, p, zLen);
  out.set([0x49, 0x44, 0x41, 0x54], p + 4);
  const zp = p + 8;
  out[zp] = 0x78;
  out[zp + 1] = 0x01;
  out[zp + 2] = 0x01; /* BFINAL=1, BTYPE=00 */
  out[zp + 3] = rawLen & 0xFF;
  out[zp + 4] = (rawLen >>> 8) & 0xFF;
  const nlen = (~rawLen) & 0xFFFF;
  out[zp + 5] = nlen & 0xFF;
  out[zp + 6] = (nlen >>> 8) & 0xFF;

  let s1 = 1;
  let s2 = 0;
  let dst = zp + 7;
  for (let y = 0; y < height; ++y) {
    out[dst++] = 0; /* filter = None */
    s2 = (s2 + s1) % 65521;
    const rowOff = y * stride;
    for (let x = 0; x < stride; ++x) {
      const b = rgba[rowOff + x];
      out[dst++] = b;
      s1 = (s1 + b) % 65521;
      s2 = (s2 + s1) % 65521;
    }
  }
  const adler = ((s2 << 16) | s1) >>> 0;
  writeU32BE(out, dst, adler);
  dst += 4;
  writeU32BE(out, dst, crc32Range(out, p + 4, dst));
  p = dst + 4;

  /* IEND */
  writeU32BE(out, p, 0);
  out.set([0x49, 0x45, 0x4E, 0x44], p + 4);
  writeU32BE(out, p + 8, crc32Range(out, p + 4, p + 8));
  return out;
}

function buildLatticeAlbedoMaskPng() {
  const W = 64;
  const H = 64;
  const rgba = new Uint8Array(W * H * 4);
  const holes = [
    [32, 32, 9.8],  /* Front center window (u=0.50, v=0.50) revealing EmissiveInnerCore */
    [21.5, 32, 5.6],/* Front-left lateral cutout (u=0.336, v=0.50) */
    [42.5, 32, 5.6],/* Front-right lateral cutout (u=0.664, v=0.50) */
    [13.5, 32, 8.8],/* Rear-left aligned exit window so camera lateral ray exits to dark space */
    [50.5, 32, 8.8],/* Rear-right aligned exit window */
    [32, 52, 4.2]
  ];

  for (let y = 0; y < H; ++y) {
    for (let x = 0; x < W; ++x) {
      const idx = (y * W + x) * 4;
      let masked = false;
      for (let h = 0; h < holes.length; ++h) {
        const dx = (x + 0.5) - holes[h][0];
        const dy = (y + 0.5) - holes[h][1];
        if (dx * dx + dy * dy < holes[h][2] * holes[h][2]) {
          masked = true;
          break;
        }
      }
      if (masked) {
        rgba[idx] = 0;
        rgba[idx + 1] = 0;
        rgba[idx + 2] = 0;
        rgba[idx + 3] = 0; /* alpha = 0 < alphaCutoff 0.5 -> discard */
      } else {
        const groove = (y % 8 === 0) ? 0.68 : 1.0;
        const sheen = 0.88 + 0.12 * Math.sin((x + y) * 0.2);
        rgba[idx] = Math.round(244 * groove * sheen);
        rgba[idx + 1] = Math.round(196 * groove * sheen);
        rgba[idx + 2] = Math.round(108 * groove * sheen);
        rgba[idx + 3] = 255;
      }
    }
  }
  return encodeRgbaPngBytes(W, H, rgba);
}

function buildMetallicRoughnessPng() {
  const S = 32;
  const rgba = new Uint8Array(S * S * 4);
  for (let y = 0; y < S; ++y) {
    for (let x = 0; x < S; ++x) {
      const band = ((x >> 2) + (y >> 2)) & 1;
      const idx = (y * S + x) * 4;
      rgba[idx] = 255;              /* Occlusion = 1.0 */
      rgba[idx + 1] = band ? 52 : 34; /* Roughness G */
      rgba[idx + 2] = 248;          /* Metalness B */
      rgba[idx + 3] = 255;
    }
  }
  return encodeRgbaPngBytes(S, S, rgba);
}

function buildNormalMapPng() {
  const S = 32;
  const rgba = new Uint8Array(S * S * 4);
  for (let y = 0; y < S; ++y) {
    for (let x = 0; x < S; ++x) {
      const gx = Math.sin((x / S) * Math.PI * 8.0) * 0.26;
      const gy = Math.cos((y / S) * Math.PI * 8.0) * 0.26;
      const gz = Math.sqrt(Math.max(0.2, 1.0 - gx * gx - gy * gy));
      const inv = 1.0 / Math.hypot(gx, gy, gz);
      const idx = (y * S + x) * 4;
      rgba[idx] = Math.round(((gx * inv) * 0.5 + 0.5) * 255);
      rgba[idx + 1] = Math.round(((gy * inv) * 0.5 + 0.5) * 255);
      rgba[idx + 2] = Math.round(((gz * inv) * 0.5 + 0.5) * 255);
      rgba[idx + 3] = 255;
    }
  }
  return encodeRgbaPngBytes(S, S, rgba);
}

/* Parameterized UV sphere where (u=0.5, v=0.5) faces directly along +Z toward camera */
function createUvSpherePrimitive(radius, segU, segV, arcMinU = 0.0, arcMaxU = 1.0) {
  const vertCount = (segU + 1) * (segV + 1);
  const positions = new Float32Array(vertCount * 3);
  const normals = new Float32Array(vertCount * 3);
  const uvs = new Float32Array(vertCount * 2);
  const tangents = new Float32Array(vertCount * 4);

  let vi = 0;
  for (let iv = 0; iv <= segV; ++iv) {
    const v = iv / segV;
    const phi = (0.5 - v) * Math.PI;
    const cp = Math.cos(phi);
    const sp = Math.sin(phi);
    for (let iu = 0; iu <= segU; ++iu) {
      const tU = iu / segU;
      const u = arcMinU + tU * (arcMaxU - arcMinU);
      const theta = (u - 0.5) * Math.PI * 2.0;
      const st = Math.sin(theta);
      const ct = Math.cos(theta);

      const nx = cp * st;
      const ny = sp;
      const nz = cp * ct;

      positions[vi * 3] = nx * radius;
      positions[vi * 3 + 1] = ny * radius;
      positions[vi * 3 + 2] = nz * radius;

      normals[vi * 3] = nx;
      normals[vi * 3 + 1] = ny;
      normals[vi * 3 + 2] = nz;

      uvs[vi * 2] = tU;
      uvs[vi * 2 + 1] = v;

      tangents[vi * 4] = ct;
      tangents[vi * 4 + 1] = 0.0;
      tangents[vi * 4 + 2] = -st;
      tangents[vi * 4 + 3] = 1.0;
      vi += 1;
    }
  }

  const indices = new Uint16Array(segU * segV * 6);
  let ii = 0;
  for (let iv = 0; iv < segV; ++iv) {
    for (let iu = 0; iu < segU; ++iu) {
      const tl = iv * (segU + 1) + iu;
      const tr = tl + 1;
      const bl = tl + (segU + 1);
      const br = bl + 1;
      indices[ii++] = tl;
      indices[ii++] = bl;
      indices[ii++] = tr;
      indices[ii++] = tr;
      indices[ii++] = bl;
      indices[ii++] = br;
    }
  }

  return { positions, normals, uvs, tangents, indices };
}

function createCylinderPrimitive(rTop, rBot, height, sides) {
  const positions = [];
  const normals = [];
  const uvs = [];
  const tangents = [];
  const indices = [];

  const halfH = height * 0.5;
  for (let yIdx = 0; yIdx <= 1; ++yIdx) {
    const y = yIdx === 0 ? halfH : -halfH;
    const r = yIdx === 0 ? rTop : rBot;
    for (let i = 0; i <= sides; ++i) {
      const u = i / sides;
      const ang = u * Math.PI * 2.0;
      const sa = Math.sin(ang);
      const ca = Math.cos(ang);
      positions.push(sa * r, y, ca * r);
      const slope = (rBot - rTop) / height;
      const nl = Math.hypot(1.0, slope);
      normals.push(sa / nl, slope / nl, ca / nl);
      uvs.push(u, yIdx);
      tangents.push(ca, 0.0, -sa, 1.0);
    }
  }
  for (let i = 0; i < sides; ++i) {
    const tl = i;
    const tr = i + 1;
    const bl = i + (sides + 1);
    const br = bl + 1;
    indices.push(tl, bl, tr, tr, bl, br);
  }

  const topCenter = positions.length / 3;
  positions.push(0, halfH, 0);
  normals.push(0, 1, 0);
  uvs.push(0.5, 0.5);
  tangents.push(1, 0, 0, 1);
  for (let i = 0; i <= sides; ++i) {
    const ang = (i / sides) * Math.PI * 2.0;
    const sa = Math.sin(ang);
    const ca = Math.cos(ang);
    positions.push(sa * rTop, halfH, ca * rTop);
    normals.push(0, 1, 0);
    uvs.push(0.5 + 0.5 * sa, 0.5 + 0.5 * ca);
    tangents.push(1, 0, 0, 1);
  }
  for (let i = 0; i < sides; ++i) {
    indices.push(topCenter, topCenter + 1 + i, topCenter + 2 + i);
  }

  return {
    positions: new Float32Array(positions),
    normals: new Float32Array(normals),
    uvs: new Float32Array(uvs),
    tangents: new Float32Array(tangents),
    indices: new Uint16Array(indices)
  };
}

function computeMinMaxVec3(f32) {
  const min = [Infinity, Infinity, Infinity];
  const max = [-Infinity, -Infinity, -Infinity];
  for (let i = 0; i < f32.length; i += 3) {
    for (let c = 0; c < 3; ++c) {
      if (f32[i + c] < min[c]) min[c] = +f32[i + c].toFixed(6);
      if (f32[i + c] > max[c]) max[c] = +f32[i + c].toFixed(6);
    }
  }
  return { min, max };
}

export function buildSciFiCoreGltf2Asset() {
  const chunks = [];
  let totalBytes = 0;
  const bufferViews = [];
  const accessors = [];

  function appendBytes(uint8, target) {
    const pad = (4 - (totalBytes % 4)) % 4;
    if (pad > 0) {
      chunks.push(new Uint8Array(pad));
      totalBytes += pad;
    }
    const bvIdx = bufferViews.length;
    const bv = {
      buffer: 0,
      byteOffset: totalBytes,
      byteLength: uint8.byteLength
    };
    if (target) bv.target = target;
    bufferViews.push(bv);
    chunks.push(uint8);
    totalBytes += uint8.byteLength;
    return bvIdx;
  }

  function addGeometryMesh(name, geom, materialIdx) {
    const posBv = appendBytes(new Uint8Array(geom.positions.buffer), 34962);
    const nrmBv = appendBytes(new Uint8Array(geom.normals.buffer), 34962);
    const uvBv = appendBytes(new Uint8Array(geom.uvs.buffer), 34962);
    const tanBv = appendBytes(new Uint8Array(geom.tangents.buffer), 34962);
    const idxBv = appendBytes(new Uint8Array(geom.indices.buffer), 34963);

    const bounds = computeMinMaxVec3(geom.positions);
    const vCount = geom.positions.length / 3;

    const posAcc = accessors.length;
    accessors.push({ bufferView: posBv, byteOffset: 0, componentType: 5126, count: vCount, type: 'VEC3', min: bounds.min, max: bounds.max });
    const nrmAcc = accessors.length;
    accessors.push({ bufferView: nrmBv, byteOffset: 0, componentType: 5126, count: vCount, type: 'VEC3' });
    const uvAcc = accessors.length;
    accessors.push({ bufferView: uvBv, byteOffset: 0, componentType: 5126, count: vCount, type: 'VEC2' });
    const tanAcc = accessors.length;
    accessors.push({ bufferView: tanBv, byteOffset: 0, componentType: 5126, count: vCount, type: 'VEC4' });
    const idxAcc = accessors.length;
    accessors.push({ bufferView: idxBv, byteOffset: 0, componentType: 5123, count: geom.indices.length, type: 'SCALAR' });

    return {
      name: name,
      primitives: [{
        attributes: {
          POSITION: posAcc,
          NORMAL: nrmAcc,
          TEXCOORD_0: uvAcc,
          TANGENT: tanAcc
        },
        indices: idxAcc,
        material: materialIdx,
        mode: 4
      }]
    };
  }

  const imgLatticeBv = appendBytes(buildLatticeAlbedoMaskPng(), 0);
  const imgMrBv = appendBytes(buildMetallicRoughnessPng(), 0);
  const imgNormalBv = appendBytes(buildNormalMapPng(), 0);

  const meshes = [
    addGeometryMesh('ObsidianPedestalMesh', createCylinderPrimitive(1.05, 1.32, 0.36, 20), 0),
    addGeometryMesh('GoldTrimCollarMesh', createCylinderPrimitive(0.86, 0.94, 0.14, 16), 1),
    addGeometryMesh('EmissiveInnerCoreMesh', createUvSpherePrimitive(0.54, 18, 12), 2),
    addGeometryMesh('OuterLatticeCageMesh', createUvSpherePrimitive(1.12, 24, 16), 3),
    addGeometryMesh('ChromeReflectorProbeMesh', createUvSpherePrimitive(0.50, 20, 14), 1),
    addGeometryMesh('TranslucentEnergyShieldMesh', createUvSpherePrimitive(0.58, 16, 12, 0.22, 0.78), 4)
  ];

  const merged = new Uint8Array(totalBytes);
  let cursor = 0;
  for (const chunk of chunks) {
    merged.set(chunk, cursor);
    cursor += chunk.byteLength;
  }

  return {
    asset: {
      version: '2.0',
      generator: 'Aster WebGL2 glTF 2.0 Split-Sum IBL Validation Suite'
    },
    scene: 0,
    scenes: [{
      name: 'SciFiCoreValidationScene',
      nodes: [0]
    }],
    nodes: [
      {
        name: 'SciFiCoreAssemblyRoot',
        translation: [0.0, 0.0, 0.0],
        children: [1, 3, 4, 5, 6]
      },
      {
        name: 'ObsidianPedestalNode',
        mesh: 0,
        translation: [0.0, -1.06, 0.0],
        scale: [1.10, 1.0, 1.10],
        children: [2]
      },
      {
        name: 'GoldCollarChildNode',
        mesh: 1,
        translation: [0.0, 0.22, 0.0],
        rotation: [0.0, 0.3826834, 0.0, 0.9238795]
      },
      {
        name: 'EmissiveInnerCoreNode',
        mesh: 2,
        translation: [0.0, 0.16, 0.0]
      },
      {
        name: 'OuterLatticeCageNode',
        mesh: 3,
        translation: [0.0, 0.16, 0.0]
      },
      {
        name: 'ChromeIblProbeNode',
        mesh: 4,
        matrix: [
          1, 0, 0, 0,
          0, 1, 0, 0,
          0, 0, 1, 0,
          -1.48, 0.18, 0.32, 1
        ]
      },
      {
        name: 'EnergyShieldBlendNode',
        mesh: 5,
        translation: [1.46, 0.18, 0.35],
        rotation: [0.0, -0.18, 0.0, 0.9836666]
      }
    ],
    meshes: meshes,
    materials: [
      {
        name: 'GlossyObsidianDielectric',
        pbrMetallicRoughness: {
          baseColorFactor: [0.10, 0.14, 0.22, 1.0],
          metallicFactor: 0.05,
          roughnessFactor: 0.16
        },
        normalTexture: { index: 2, scale: 0.45 },
        alphaMode: 'OPAQUE'
      },
      {
        name: 'MirrorChromeIBL',
        pbrMetallicRoughness: {
          baseColorFactor: [0.95, 0.97, 1.00, 1.0],
          metallicFactor: 1.0,
          roughnessFactor: 0.06
        },
        alphaMode: 'OPAQUE'
      },
      {
        name: 'PlasmaEmissiveCore',
        pbrMetallicRoughness: {
          baseColorFactor: [1.0, 0.65, 0.18, 1.0],
          metallicFactor: 0.0,
          roughnessFactor: 0.35
        },
        emissiveFactor: [2.4, 1.35, 0.32],
        alphaMode: 'OPAQUE'
      },
      {
        name: 'OrnateGoldLatticeMask',
        pbrMetallicRoughness: {
          baseColorFactor: [1.0, 0.96, 0.86, 1.0],
          baseColorTexture: { index: 0 },
          metallicRoughnessTexture: { index: 1 },
          metallicFactor: 1.0,
          roughnessFactor: 0.85
        },
        normalTexture: { index: 2, scale: 0.65 },
        alphaMode: 'MASK',
        alphaCutoff: 0.5,
        doubleSided: true
      },
      {
        name: 'CyanEnergyShieldBlend',
        pbrMetallicRoughness: {
          baseColorFactor: [0.14, 0.82, 1.00, 0.44],
          metallicFactor: 0.12,
          roughnessFactor: 0.10
        },
        emissiveFactor: [0.06, 0.44, 0.68],
        alphaMode: 'BLEND',
        doubleSided: true
      }
    ],
    textures: [
      { sampler: 0, source: 0 },
      { sampler: 1, source: 1 },
      { sampler: 1, source: 2 }
    ],
    images: [
      { name: 'lattice_albedo_mask', bufferView: imgLatticeBv, mimeType: 'image/png' },
      { name: 'metallic_roughness', bufferView: imgMrBv, mimeType: 'image/png' },
      { name: 'panel_normal', bufferView: imgNormalBv, mimeType: 'image/png' }
    ],
    samplers: [
      { magFilter: 9729, minFilter: 9729, wrapS: 33071, wrapT: 33071 },
      { magFilter: 9729, minFilter: 9987, wrapS: 10497, wrapT: 10497 }
    ],
    accessors: accessors,
    bufferViews: bufferViews,
    buffers: [{
      byteLength: merged.byteLength,
      uri: ['data:application/octet-stream;base64,', bytesToBase64(merged)].join('')
    }]
  };
}
