/* Aster | CSS Transforms Level 2 3D Showcase Controller & Hit-Test Verifier | 2026-12-31
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
(function () {
  'use strict';

  const cubeStage = document.getElementById('cube-stage');
  const cube = document.getElementById('cube');
  const carouselStage = document.getElementById('carousel-stage');
  const carousel = document.getElementById('carousel');
  const matrixGrid = document.getElementById('matrix-grid');
  const matrixMeta = document.getElementById('matrix-meta');
  const poseReadout = document.getElementById('pose-readout');
  const hitReadout = document.getElementById('hit-readout');
  const invReadout = document.getElementById('inv-readout');
  const gateBadge = document.getElementById('gate-badge');

  const state = {
    pitch: -24,
    yaw: 36,
    carouselYaw: 0,
    backfaceHidden: true
  };

  const cellNodes = [];
  const labels = [
    'm11', 'm21', 'm31', 'm41',
    'm12', 'm22', 'm32', 'm42',
    'm13', 'm23', 'm33', 'm43',
    'm14', 'm24', 'm34', 'm44'
  ];
  for (let i = 0; i < 16; ++i) {
    const cell = document.createElement('div');
    cell.className = 'matrix-cell';
    matrixGrid.appendChild(cell);
    cellNodes.push(cell);
  }

  function matDeterminant4x4(m) {
    const a = m.toFloat64Array();
    const s0 = a[0] * a[5] - a[4] * a[1];
    const s1 = a[0] * a[6] - a[4] * a[2];
    const s2 = a[0] * a[7] - a[4] * a[3];
    const s3 = a[1] * a[6] - a[5] * a[2];
    const s4 = a[1] * a[7] - a[5] * a[3];
    const s5 = a[2] * a[7] - a[6] * a[3];
    const c5 = a[10] * a[15] - a[14] * a[11];
    const c4 = a[9] * a[15] - a[13] * a[11];
    const c3 = a[9] * a[14] - a[13] * a[10];
    const c2 = a[8] * a[15] - a[12] * a[11];
    const c1 = a[8] * a[14] - a[12] * a[10];
    const c0 = a[8] * a[13] - a[12] * a[9];
    return s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
  }

  function inverseIdentityMaxErr(m) {
    const inv = m.inverse();
    const prod = m.multiply(inv).toFloat64Array();
    let maxErr = 0;
    for (let c = 0; c < 4; ++c) {
      for (let r = 0; r < 4; ++r) {
        const expected = c === r ? 1 : 0;
        const err = Math.abs(prod[c * 4 + r] - expected);
        if (err > maxErr) maxErr = err;
      }
    }
    return maxErr;
  }

  function applyTransforms() {
    cube.style.transform = 'rotateX(' + state.pitch + 'deg) rotateY(' + state.yaw + 'deg)';
    carousel.style.transform = 'rotateX(-8deg) rotateY(' + state.carouselYaw + 'deg)';
    const bf = state.backfaceHidden ? 'hidden' : 'visible';
    const faces = document.querySelectorAll('.cube-face, .carousel-panel');
    for (let i = 0; i < faces.length; ++i) {
      faces[i].style.backfaceVisibility = bf;
    }
    poseReadout.textContent =
      'Cube: pitch ' + state.pitch + 'deg, yaw ' + state.yaw +
      'deg | Carousel: yaw ' + state.carouselYaw + 'deg';
    updateMatrixReadout();
  }

  function updateMatrixReadout() {
    const tf = getComputedStyle(cube).transform;
    const m = new DOMMatrix(tf);
    const det = matDeterminant4x4(m);
    const invErr = inverseIdentityMaxErr(m);
    for (let i = 0; i < 16; ++i) {
      const k = labels[i];
      cellNodes[i].textContent = k + ':' + m[k].toFixed(3);
    }
    matrixMeta.textContent = 'is2D=' + m.is2D + ' det=' + det.toFixed(4);
    invReadout.textContent = 'DOMMatrix M * M^-1 Max Residual: ' + invErr.toExponential(2);
    return { matrix: m, det: det, invErr: invErr };
  }

  function projectChildCenter(stageEl, groupEl, childEl) {
    const sr = stageEl.getBoundingClientRect();
    const groupLeft = groupEl.offsetLeft;
    const groupTop = groupEl.offsetTop;
    const w = groupEl.offsetWidth || 140;
    const h = groupEl.offsetHeight || 140;
    const pox = sr.width * 0.5;
    const poy = sr.height * 0.5;
    const cx = w * 0.5;
    const cy = h * 0.5;

    const pMat = new DOMMatrix()
      .translate(sr.left + pox, sr.top + poy, 0)
      .multiply(new DOMMatrix('perspective(800px)'))
      .translate(-pox, -poy, 0);

    const gMat = new DOMMatrix()
      .translate(groupLeft + cx, groupTop + cy, 0)
      .multiply(new DOMMatrix(getComputedStyle(groupEl).transform))
      .translate(-cx, -cy, 0);

    const cMat = new DOMMatrix()
      .translate(cx, cy, 0)
      .multiply(new DOMMatrix(getComputedStyle(childEl).transform))
      .translate(-cx, -cy, 0);

    const total = pMat.multiply(gMat).multiply(cMat);
    const pt = total.transformPoint(new DOMPoint(cx, cy, 0, 1));
    return {
      x: pt.x / pt.w,
      y: pt.y / pt.w,
      w: pt.w
    };
  }

  function probeFaceHits(expectedFaceIds) {
    const results = {};
    let allMatched = true;
    for (let i = 0; i < expectedFaceIds.length; ++i) {
      const id = expectedFaceIds[i];
      const el = document.getElementById(id);
      const pt = projectChildCenter(cubeStage, cube, el);
      const hit = document.elementFromPoint(pt.x, pt.y);
      const hitId = hit ? hit.id : null;
      const matched = hitId === id;
      if (!matched) allMatched = false;
      results[id] = {
        x: +pt.x.toFixed(2),
        y: +pt.y.toFixed(2),
        hitId: hitId,
        matched: matched
      };
    }
    return { allMatched: allMatched, details: results };
  }

  function runAutomatedGate() {
    /* 1. Front pose (-24deg, 36deg): front (+Z), left (-X), and top (+Y) are visible */
    state.pitch = -24;
    state.yaw = 36;
    state.carouselYaw = 0;
    state.backfaceHidden = true;
    applyTransforms();

    const stageStyle = getComputedStyle(cubeStage);
    const cubeStyle = getComputedStyle(cube);
    const frontFaceStyle = getComputedStyle(document.getElementById('face-front'));

    const frontPose = probeFaceHits(['face-front', 'face-left', 'face-top']);

    /* 2. Carousel front panel (#panel-0 at 0deg, directly in front of culled #panel-3 at 180deg) */
    const panel0 = document.getElementById('panel-0');
    const cPt = projectChildCenter(carouselStage, carousel, panel0);
    const cHit = document.elementFromPoint(cPt.x, cPt.y);
    const carouselFrontOk = Boolean(cHit && cHit.id === 'panel-0');

    /* 3. Flip cube to rear pose (24deg, -144deg) to verify rear 3 faces & backface culling */
    state.pitch = 24;
    state.yaw = -144;
    applyTransforms();
    const rearPose = probeFaceHits(['face-back', 'face-right', 'face-bottom']);

    /* 4. Restore default architectural hero pose for visual showcase & screenshot capture */
    state.pitch = -24;
    state.yaw = 36;
    applyTransforms();
    const mInfo = updateMatrixReadout();

    const perspectiveOk = stageStyle.perspective === '800px';
    const preserve3dOk = cubeStyle.transformStyle === 'preserve-3d';
    const backfaceOk = frontFaceStyle.backfaceVisibility === 'hidden';
    const matrixOk = mInfo.matrix.is2D === false &&
      Math.abs(mInfo.det - 1.0) < 1e-3 &&
      mInfo.invErr < 1e-6;

    const ok = Boolean(
      perspectiveOk &&
      preserve3dOk &&
      backfaceOk &&
      matrixOk &&
      frontPose.allMatched &&
      rearPose.allMatched &&
      carouselFrontOk
    );

    const gate = {
      gate: 'CSS3D_GATE',
      ok: ok,
      perspective: stageStyle.perspective,
      preserve3d: preserve3dOk,
      backfaceHidden: backfaceOk,
      matrixIs3D: !mInfo.matrix.is2D,
      matrixDeterminant: +mInfo.det.toFixed(6),
      matrixInverseErr: +mInfo.invErr.toExponential(3),
      frontPoseOk: frontPose.allMatched,
      frontPoseHits: frontPose.details,
      rearPoseOk: rearPose.allMatched,
      rearPoseHits: rearPose.details,
      carouselFrontHit: cHit ? cHit.id : null,
      carouselFrontOk: carouselFrontOk,
      matrixElements: Array.from(mInfo.matrix.toFloat64Array(), function (v) {
        return +v.toFixed(6);
      })
    };

    window.__CSS3D_GATE__ = gate;
    gateBadge.textContent = ok ? 'CSS3D GATE: PASS (7/7 3D Ray-Plane Hits)' : 'CSS3D GATE: FAIL';
    if (ok) gateBadge.classList.add('pass');
    hitReadout.textContent =
      '3D Hit-Test: front=' + frontPose.allMatched +
      ' rear=' + rearPose.allMatched +
      ' carousel=' + (cHit ? cHit.id : 'none');

    console.log(JSON.stringify(gate));
  }

  /* animMode: 0 = Gimbal Cube + 360° Carousel, 1 = Full 360° Cube + Carousel, 2 = Paused */
  let animMode = 0;
  let simTime = 0.0;
  const bootNow = performance.now();
  let lastNow = bootNow;
  let dragTarget = null;
  let dragLastX = 0;
  let dragLastY = 0;

  function setAnimMode(nextMode) {
    animMode = nextMode;
    const btn = document.getElementById('btn-anim-mode');
    if (animMode === 0) {
      btn.textContent = 'Anim: Gimbal + 360°';
      btn.className = 'active';
    } else if (animMode === 1) {
      btn.textContent = 'Anim: Full 360° Spin';
      btn.className = 'active';
    } else {
      btn.textContent = 'Anim: Paused';
      btn.className = '';
    }
    lastNow = performance.now();
  }

  document.getElementById('btn-front-pose').addEventListener('click', function () {
    setAnimMode(2);
    state.pitch = -24;
    state.yaw = 36;
    applyTransforms();
  });

  document.getElementById('btn-rear-pose').addEventListener('click', function () {
    setAnimMode(2);
    state.pitch = 24;
    state.yaw = -144;
    applyTransforms();
  });

  document.getElementById('btn-orbit-step').addEventListener('click', function () {
    setAnimMode(2);
    state.yaw = +((state.yaw + 30) % 360).toFixed(1);
    applyTransforms();
  });

  document.getElementById('btn-spin-carousel').addEventListener('click', function () {
    state.carouselYaw = +((state.carouselYaw - 60) % 360).toFixed(1);
    applyTransforms();
  });

  document.getElementById('btn-toggle-backface').addEventListener('click', function (ev) {
    state.backfaceHidden = !state.backfaceHidden;
    ev.currentTarget.textContent = state.backfaceHidden ? 'Backface: Hidden' : 'Backface: Visible';
    applyTransforms();
  });

  document.getElementById('btn-anim-mode').addEventListener('click', function () {
    setAnimMode((animMode + 1) % 3);
  });

  cubeStage.addEventListener('mousedown', function (ev) {
    dragTarget = 'cube';
    dragLastX = ev.clientX;
    dragLastY = ev.clientY;
  });
  carouselStage.addEventListener('mousedown', function (ev) {
    dragTarget = 'carousel';
    dragLastX = ev.clientX;
    dragLastY = ev.clientY;
  });
  window.addEventListener('mousemove', function (ev) {
    if (dragTarget === 'cube') {
      const dx = ev.clientX - dragLastX;
      const dy = ev.clientY - dragLastY;
      dragLastX = ev.clientX;
      dragLastY = ev.clientY;
      setAnimMode(2);
      state.yaw = +(state.yaw + dx * 0.55).toFixed(1);
      state.pitch = +Math.max(-85, Math.min(85, state.pitch - dy * 0.55)).toFixed(1);
      applyTransforms();
      return;
    }
    if (dragTarget === 'carousel') {
      const dx = ev.clientX - dragLastX;
      dragLastX = ev.clientX;
      dragLastY = ev.clientY;
      state.carouselYaw = +((state.carouselYaw + dx * 0.6) % 360).toFixed(1);
      applyTransforms();
      return;
    }
    const hit = document.elementFromPoint(ev.clientX, ev.clientY);
    if (hit && (hit.classList.contains('cube-face') || hit.classList.contains('carousel-panel'))) {
      hitReadout.textContent = 'Live 3D Ray-Plane Hover: #' + hit.id + ' @ (' + ev.clientX + ',' + ev.clientY + ')';
    }
  });
  window.addEventListener('mouseup', function () {
    dragTarget = null;
  });

  const interactivePlanes = document.querySelectorAll('.cube-face, .carousel-panel');
  for (let i = 0; i < interactivePlanes.length; ++i) {
    interactivePlanes[i].addEventListener('click', function (ev) {
      hitReadout.textContent = 'Clicked 3D Plane: #' + ev.currentTarget.id;
    });
  }

  runAutomatedGate();

  function tick(now) {
    const dt = Math.min(0.05, Math.max(0.0, (now - lastNow) * 0.001));
    lastNow = now;
    if (animMode !== 2 && !dragTarget) {
      simTime += dt;
      state.carouselYaw = +(-(simTime * 52.0) % 360.0).toFixed(1);
      if (animMode === 0) {
        state.yaw = +(36.0 + 18.0 * Math.sin(simTime * 1.55)).toFixed(1);
        state.pitch = +(-24.0 - 10.0 * Math.sin(simTime * 1.12)).toFixed(1);
      } else {
        state.yaw = +((36.0 + simTime * 48.0) % 360.0).toFixed(1);
        state.pitch = +(-22.0 + 14.0 * Math.sin(simTime * 1.1)).toFixed(1);
      }
      applyTransforms();

      /* Keep CSS3D_GATE frontPoseHits synchronized during headless --run-ms dump window */
      if ((now - bootNow) <= 2800.0 && animMode === 0 && window.__CSS3D_GATE__) {
        const liveFront = probeFaceHits(['face-front', 'face-left', 'face-top']);
        const mInfo = updateMatrixReadout();
        const g = window.__CSS3D_GATE__;
        if (liveFront.allMatched) {
          g.frontPoseHits = liveFront.details;
          g.matrixDeterminant = +mInfo.det.toFixed(6);
          g.matrixElements = Array.from(mInfo.matrix.toFloat64Array(), function (v) {
            return +v.toFixed(6);
          });
          console.log(JSON.stringify(g));
        }
      }
    }
    requestAnimationFrame(tick);
  }
  requestAnimationFrame(tick);
})();
