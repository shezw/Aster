#!/usr/bin/env python3
# Aster | Automated offline tests for Round 3 100-site release-gate verifier | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Synthetic and repo-artifact offline unit tests for round3_release_gate.py."""

from __future__ import annotations

import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from typing import Any

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

from release_gate import (  # noqa: E402
    BUNDLE_SCHEMA_VERSION,
    CONFIG_SPECS,
    EVIDENCE_SCHEMA_VERSION,
    EXIT_GATE_FAILED,
    EXIT_INSUFFICIENT_EVIDENCE,
    EXIT_INTEGRITY_VIOLATION,
    EXIT_INVALID_INPUT,
    EXIT_RELEASE_PASS,
    EXIT_SYNTHETIC_ALL_GATES_MET,
    EXPECTED_GENERAL_CATEGORIES,
    EXPECTED_SPECIALIZED_CATEGORIES,
    REQUIRED_CONFIGS,
    FrozenManifest,
    InvalidInputError,
    SiteSpec,
    evaluate_controlled_apps,
    evaluate_performance,
    evaluate_release_bundle,
    evaluate_visual_effects,
    load_frozen_manifests,
    load_json_strict,
    render_summary_text,
)
import round3_release_gate as cli  # noqa: E402

DEV_MANIFEST = HERE / "round3_dev_sites.json"
BLIND_MANIFEST = HERE / "round3_blind_sites.json"
REAL_EFFECTS_800 = ROOT / "docs/reports/modern-web-effects/results-800.json"
REAL_EFFECTS_CALIB = ROOT / "docs/reports/modern-web-effects/calibration.json"
REAL_CONTROLLED_APPS = ROOT / "docs/reports/modern-web-controlled-apps/results.json"


def _sha(tag: str) -> str:
    return hashlib.sha256(tag.encode("utf-8")).hexdigest()


def _artifact(kind: str, path: str, tag: str) -> dict[str, str]:
    return {"kind": kind, "path": path, "sha256": _sha(tag)}


def _make_site_evidence(
    spec: SiteSpec,
    config_id: str,
    *,
    run_id: str,
    runtime_git: str = "ea14d6b",
    mode: str = "pass",
    fail_state_index: int = 1,
    external_reason: str = "timeout",
    hang: bool | None = False,
    from_entry: bool | None = True,
) -> dict[str, Any]:
    """Build a synthetic structured evidence/v1 record for one frozen site."""
    plat, backend = CONFIG_SPECS[config_id]
    sid = spec.site_id

    if mode == "pass":
        states = [
            {
                "state": st,
                "status": "passed",
                "evidence_kind": "verified_state",
                "action": f"Host input step {i} for {sid}",
                "observation": f"Verified visible state '{st}' on {config_id}",
                "artifacts": [_artifact("screenshot", f"{config_id}/{sid}/state{i}.png", f"{config_id}:{sid}:s{i}")],
            }
            for i, st in enumerate(spec.required_states)
        ]
        content = {
            "status": "passed",
            "evidence_kind": "verified_blocks",
            "expected_blocks": len(spec.required_states),
            "observed_blocks": len(spec.required_states),
            "missing_blocks": [],
            "observation": f"All {len(spec.required_states)} frozen content blocks readable",
            "artifacts": [_artifact("box_trace", f"{config_id}/{sid}/content.json", f"{config_id}:{sid}:content")],
        }
        visual = {
            "status": "passed",
            "evidence_kind": "reference_region_compare",
            "references": ["blink", "webkit"],
            "observation": "Key regions aligned against Blink and WebKit",
            "artifacts": [_artifact("diff_image", f"{config_id}/{sid}/visual_diff.png", f"{config_id}:{sid}:vis")],
        }
        return {
            "site": sid,
            "group": spec.group,
            "category": spec.category,
            "blind": spec.blind,
            "url": spec.url,
            "task": spec.task,
            "run_id": run_id,
            "runtime_git": runtime_git,
            "config": config_id,
            "platform": plat,
            "backend": backend,
            "host": "meditation",
            "status": "ok",
            "exit_code": 0,
            "crash": False,
            "hang": hang,
            "external_blocked": False,
            "external_reason": None,
            "from_entry": from_entry,
            "attempt": 1,
            "spliced": False,
            "targeted_tuning": False,
            "content": content,
            "visual": visual,
            "required_states": states,
        }

    if mode == "content_only_visual_fail":
        rec = _make_site_evidence(spec, config_id, run_id=run_id, runtime_git=runtime_git, mode="pass", hang=hang)
        rec["visual"] = {
            "status": "failed",
            "reason": "sidebar_reflow_overlap",
            "observation": "Sidebar pushed below article body compared to Blink/WebKit",
        }
        return rec

    if mode == "state_fail":
        states = []
        for i, st in enumerate(spec.required_states):
            if i < fail_state_index:
                states.append(
                    {
                        "state": st,
                        "status": "passed",
                        "evidence_kind": "verified_state",
                        "action": f"Host input step {i} for {sid}",
                        "observation": f"Observed '{st}'",
                        "artifacts": [_artifact("screenshot", f"{config_id}/{sid}/s{i}.png", f"{config_id}:{sid}:s{i}")],
                    }
                )
            elif i == fail_state_index:
                states.append(
                    {
                        "state": st,
                        "status": "failed",
                        "reason": "target_element_not_clickable",
                        "action": f"Click target for '{st}'",
                        "observation": "Hit target remained on previous layer",
                    }
                )
            else:
                states.append(
                    {
                        "state": st,
                        "status": "not_reached",
                        "reason": f"blocked_by_state_{fail_state_index}",
                    }
                )
        rec = _make_site_evidence(spec, config_id, run_id=run_id, runtime_git=runtime_git, mode="pass", hang=hang)
        rec["required_states"] = states
        return rec

    if mode == "all_fail":
        rec = _make_site_evidence(
            spec,
            config_id,
            run_id=run_id,
            runtime_git=runtime_git,
            mode="state_fail",
            fail_state_index=0,
            hang=hang,
        )
        rec["content"] = {"status": "failed", "reason": "main_body_missing"}
        rec["visual"] = {"status": "failed", "reason": "blank_white_frame"}
        return rec

    if mode == "external_blocked":
        states = [
            {"state": st, "status": "blocked", "reason": f"external_{external_reason}"}
            for st in spec.required_states
        ]
        return {
            "site": sid,
            "group": spec.group,
            "category": spec.category,
            "blind": spec.blind,
            "url": spec.url,
            "task": spec.task,
            "run_id": run_id,
            "runtime_git": runtime_git,
            "config": config_id,
            "platform": plat,
            "backend": backend,
            "host": "meditation",
            "status": "timed out" if external_reason == "timeout" else "ok",
            "exit_code": 1 if external_reason == "timeout" else 0,
            "crash": False,
            "hang": hang,
            "external_blocked": True,
            "external_reason": external_reason,
            "from_entry": True,
            "attempt": 1,
            "content": {"status": "blocked", "reason": f"external_{external_reason}"},
            "visual": {"status": "blocked", "reason": f"external_{external_reason}"},
            "required_states": states,
        }

    raise ValueError(f"Unknown helper mode: {mode}")


def _make_config_evidence(
    manifest: FrozenManifest,
    config_id: str,
    *,
    data_origin: str = "synthetic",
    runtime_git: str = "ea14d6b",
    site_modes: dict[str, str] | None = None,
    hang: bool | None = False,
    include_blind_discipline: bool = True,
) -> dict[str, Any]:
    plat, backend = CONFIG_SPECS[config_id]
    modes = site_modes or {}
    dev_run_id = f"run-{config_id}-dev-01"
    blind_run_id = f"run-{config_id}-blind-01"

    dev_sites = [
        _make_site_evidence(s, config_id, run_id=dev_run_id, runtime_git=runtime_git, mode=modes.get(s.site_id, "pass"), hang=hang)
        for s in manifest.dev_sites
    ]
    blind_sites = [
        _make_site_evidence(s, config_id, run_id=blind_run_id, runtime_git=runtime_git, mode=modes.get(s.site_id, "pass"), hang=hang)
        for s in manifest.blind_sites
    ]

    dev_doc: dict[str, Any] = {
        "schema_version": EVIDENCE_SCHEMA_VERSION,
        "config": config_id,
        "platform": plat,
        "backend": backend,
        "corpus": "dev",
        "corpus_sha256": manifest.dev_sha256,
        "run_id": dev_run_id,
        "runtime_git": runtime_git,
        "data_origin": data_origin,
        "sites": dev_sites,
    }
    blind_doc: dict[str, Any] = {
        "schema_version": EVIDENCE_SCHEMA_VERSION,
        "config": config_id,
        "platform": plat,
        "backend": backend,
        "corpus": "blind",
        "corpus_sha256": manifest.blind_sha256,
        "run_id": blind_run_id,
        "runtime_git": runtime_git,
        "data_origin": data_origin,
        "sites": blind_sites,
    }
    if include_blind_discipline:
        blind_doc["blind_discipline"] = {
            "clean_session": True,
            "no_targeted_tuning": True,
            "first_run_unmodified": True,
            "manifest_frozen_before_run": True,
        }
    return {
        "config": config_id,
        "platform": plat,
        "backend": backend,
        "data_origin": data_origin,
        "runtime_git": runtime_git,
        "dev_evidence": dev_doc,
        "blind_evidence": blind_doc,
    }


def _make_passing_effects(*, aligned_count: int = 40) -> dict[str, Any]:
    out: dict[str, Any] = {}
    for num in range(1, 41):
        key = f"{num:02d}-800"
        row: dict[str, Any] = {"slug": f"case-{num:02d}"}
        state = "aligned" if num <= aligned_count else "different"
        for cfg in REQUIRED_CONFIGS:
            row[cfg] = {
                "state": state,
                "issues": [] if state == "aligned" else ["pixels/initial"],
                "reference_split": False,
            }
        out[key] = row
    return out


def _make_passing_calibration(*, fail_case: str | None = None) -> dict[str, Any]:
    out: dict[str, Any] = {}
    for key in ("03-800", "12-800", "27-800", "31-800"):
        out[key] = {"detected": key != fail_case, "recovered": True}
    return out


def _make_passing_controlled_apps(
    *,
    form_visual_passed: int = 4,
    feedback_p95: float = 18.5,
    repeats: int = 50,
    runtime_git: str = "ea14d6b",
) -> dict[str, Any]:
    state_totals = {"form": 4, "react": 4, "vue": 5, "hydrate": 3, "async": 3, "live": 3}
    runs = []
    for cfg in REQUIRED_CONFIGS:
        for app, tot in state_totals.items():
            vis_pass = form_visual_passed if app == "form" else tot
            for fmt in ("directory", "astp"):
                runs.append(
                    {
                        "engine": cfg,
                        "app": app,
                        "format": fmt,
                        "task": True,
                        "passed": True,
                        "samples": repeats,
                        "matched": repeats,
                        "feedback_ms": {"p50": feedback_p95 * 0.7, "p95": feedback_p95, "max": feedback_p95 * 1.1},
                        "visual_passed_states": vis_pass,
                        "total_states": tot,
                        "crash": False,
                        "hang": False,
                    }
                )
    return {
        "environment": {"runtime_git": runtime_git},
        "reference_tasks_passed": {
            "blink": list(state_totals),
            "webkit": list(state_totals),
        },
        "valid_package_directory_pairs": 88,
        "runs": runs,
    }


def _make_passing_performance(
    *,
    feedback_p95: float = 25.0,
    motion_p95: float = 16.7,
    include_motion: bool = True,
    include_startup: bool = True,
    runtime_git: str = "ea14d6b",
) -> dict[str, Any]:
    perf: dict[str, Any] = {
        "runtime_git": runtime_git,
        "interactive_feedback": {
            cfg: {"p95_ms": feedback_p95, "repeats": 50} for cfg in REQUIRED_CONFIGS
        },
    }
    if include_motion:
        perf["continuous_motion"] = {
            cfg: {
                "frame_interval_p95_ms": motion_p95,
                "max_stall_ms": 22.0,
                "expected_motion_no_change_intervals": 0,
                "repeats": 50,
            }
            for cfg in REQUIRED_CONFIGS
        }
    if include_startup:
        cases = {
            "cold-20": {"wall_p50_ms": 25.0, "cpu_p50_ms": 14.0, "rss_p50_mib": 22.5},
            "warm-20": {"wall_p50_ms": 16.9, "cpu_p50_ms": 14.0, "rss_p50_mib": 22.5},
            "cold-200": {"wall_p50_ms": 29.2, "cpu_p50_ms": 18.0, "rss_p50_mib": 26.7},
            "warm-200": {"wall_p50_ms": 21.8, "cpu_p50_ms": 18.0, "rss_p50_mib": 26.7},
        }
        perf["startup_scaling"] = {
            target: {"cases": cases, "scaling_200_vs_20": {"cold_wall_ratio": 1.17, "warm_wall_ratio": 1.29}}
            for target in (*REQUIRED_CONFIGS, "blink", "webkit")
        }
    return perf


def _make_full_bundle(
    manifest: FrozenManifest,
    *,
    data_origin: str = "synthetic",
    site_modes: dict[str, str] | None = None,
    configs: tuple[str, ...] = REQUIRED_CONFIGS,
    hang: bool | None = False,
    include_blind_discipline: bool = True,
    effects_aligned: int = 40,
    calib_fail: str | None = None,
    form_visual_passed: int = 4,
    feedback_p95: float = 25.0,
    motion_p95: float = 16.7,
    include_motion: bool = True,
    include_startup: bool = True,
) -> dict[str, Any]:
    return {
        "schema_version": BUNDLE_SCHEMA_VERSION,
        "data_origin": data_origin,
        "configs": [
            _make_config_evidence(
                manifest,
                cfg,
                data_origin=data_origin,
                site_modes=site_modes,
                hang=hang,
                include_blind_discipline=include_blind_discipline,
            )
            for cfg in configs
        ],
        "visual_effects": _make_passing_effects(aligned_count=effects_aligned),
        "visual_effects_calibration": _make_passing_calibration(fail_case=calib_fail),
        "controlled_apps": _make_passing_controlled_apps(
            form_visual_passed=form_visual_passed,
            feedback_p95=feedback_p95,
        ),
        "performance": _make_passing_performance(
            feedback_p95=feedback_p95,
            motion_p95=motion_p95,
            include_motion=include_motion,
            include_startup=include_startup,
        ),
    }


def _materialize_measured_bundle(
    manifest: FrozenManifest,
    root_dir: Path,
    *,
    runtime_git: str = "ea14d6b",
    shared_container_states: bool = False,
    write_files: bool = True,
    corrupt_hashes: bool = False,
    include_corpus_sha: bool = True,
    config_runtime_gits: dict[str, str] | None = None,
) -> tuple[Path, Path, Path, Path]:
    """Create a real disk-backed measured bundle (separate evidence JSONs + real local artifacts)."""
    art_root = root_dir / "artifacts"
    ev_dir = root_dir / "evidence"
    art_root.mkdir(parents=True, exist_ok=True)
    ev_dir.mkdir(parents=True, exist_ok=True)
    git_overrides = config_runtime_gits or {}

    sample_artifact_path: Path | None = None
    sample_evidence_path: Path | None = None

    def _emit_file(rel_path: str, payload: bytes) -> str:
        nonlocal sample_artifact_path
        full = art_root / rel_path
        if write_files:
            full.parent.mkdir(parents=True, exist_ok=True)
            actual_bytes = (payload + b"-corrupted") if corrupt_hashes else payload
            full.write_bytes(actual_bytes)
        if sample_artifact_path is None:
            sample_artifact_path = full
        return hashlib.sha256(payload).hexdigest()

    configs_entries = []
    for cfg in REQUIRED_CONFIGS:
        plat, backend = CONFIG_SPECS[cfg]
        cfg_git = git_overrides.get(cfg, runtime_git)
        dev_run = f"run-{cfg}-dev-01"
        blind_run = f"run-{cfg}-blind-01"

        def _build_site_list(sites: tuple[SiteSpec, ...], run_id: str) -> list[dict[str, Any]]:
            out_sites = []
            for s in sites:
                sid = s.site_id
                c_rel = f"{cfg}/{sid}/content.json"
                c_sha = _emit_file(c_rel, f"content:{cfg}:{sid}:{cfg_git}".encode("utf-8"))
                v_rel = f"{cfg}/{sid}/visual_diff.png"
                v_sha = _emit_file(v_rel, f"visual:{cfg}:{sid}:{cfg_git}".encode("utf-8"))

                if shared_container_states:
                    log_rel = f"{cfg}/{sid}/host.log"
                    log_sha = _emit_file(log_rel, f"hostlog:{cfg}:{sid}:{cfg_git}".encode("utf-8"))
                    states = [
                        {
                            "state": st,
                            "status": "passed",
                            "evidence_kind": "verified_state",
                            "action": f"Host input step {i} for {sid}",
                            "observation": f"Verified '{st}' in checkpoint state-{i}",
                            "artifacts": [
                                {
                                    "kind": "host_log",
                                    "path": log_rel,
                                    "sha256": log_sha,
                                    "checkpoint": f"state-{i}",
                                }
                            ],
                        }
                        for i, st in enumerate(s.required_states)
                    ]
                else:
                    states = []
                    for i, st in enumerate(s.required_states):
                        s_rel = f"{cfg}/{sid}/state{i}.png"
                        s_sha = _emit_file(s_rel, f"state:{cfg}:{sid}:{i}:{cfg_git}".encode("utf-8"))
                        states.append(
                            {
                                "state": st,
                                "status": "passed",
                                "evidence_kind": "verified_state",
                                "action": f"Host input step {i} for {sid}",
                                "observation": f"Verified '{st}' on {cfg}",
                                "artifacts": [{"kind": "screenshot", "path": s_rel, "sha256": s_sha}],
                            }
                        )

                out_sites.append(
                    {
                        "site": sid,
                        "group": s.group,
                        "category": s.category,
                        "blind": s.blind,
                        "url": s.url,
                        "task": s.task,
                        "run_id": run_id,
                        "runtime_git": cfg_git,
                        "config": cfg,
                        "platform": plat,
                        "backend": backend,
                        "host": "meditation",
                        "status": "ok",
                        "exit_code": 0,
                        "crash": False,
                        "hang": False,
                        "external_blocked": False,
                        "external_reason": None,
                        "from_entry": True,
                        "attempt": 1,
                        "spliced": False,
                        "targeted_tuning": False,
                        "content": {
                            "status": "passed",
                            "evidence_kind": "verified_blocks",
                            "expected_blocks": len(s.required_states),
                            "observed_blocks": len(s.required_states),
                            "missing_blocks": [],
                            "observation": f"All {len(s.required_states)} content blocks verified",
                            "artifacts": [{"kind": "box_trace", "path": c_rel, "sha256": c_sha}],
                        },
                        "visual": {
                            "status": "passed",
                            "evidence_kind": "reference_region_compare",
                            "references": ["blink", "webkit"],
                            "observation": "Key regions aligned against Blink and WebKit",
                            "artifacts": [{"kind": "diff_image", "path": v_rel, "sha256": v_sha}],
                        },
                        "required_states": states,
                    }
                )
            return out_sites

        dev_doc: dict[str, Any] = {
            "schema_version": EVIDENCE_SCHEMA_VERSION,
            "config": cfg,
            "platform": plat,
            "backend": backend,
            "corpus": "dev",
            "run_id": dev_run,
            "runtime_git": cfg_git,
            "data_origin": "measured",
            "sites": _build_site_list(manifest.dev_sites, dev_run),
        }
        blind_doc: dict[str, Any] = {
            "schema_version": EVIDENCE_SCHEMA_VERSION,
            "config": cfg,
            "platform": plat,
            "backend": backend,
            "corpus": "blind",
            "run_id": blind_run,
            "runtime_git": cfg_git,
            "data_origin": "measured",
            "blind_discipline": {
                "clean_session": True,
                "no_targeted_tuning": True,
                "first_run_unmodified": True,
                "manifest_frozen_before_run": True,
            },
            "sites": _build_site_list(manifest.blind_sites, blind_run),
        }
        if include_corpus_sha:
            dev_doc["corpus_sha256"] = manifest.dev_sha256
            blind_doc["corpus_sha256"] = manifest.blind_sha256

        dev_ev_path = ev_dir / f"{cfg}_dev_evidence.json"
        blind_ev_path = ev_dir / f"{cfg}_blind_evidence.json"
        dev_ev_path.write_text(json.dumps(dev_doc, ensure_ascii=False), encoding="utf-8")
        blind_ev_path.write_text(json.dumps(blind_doc, ensure_ascii=False), encoding="utf-8")
        if sample_evidence_path is None:
            sample_evidence_path = dev_ev_path

        configs_entries.append(
            {
                "config": cfg,
                "platform": plat,
                "backend": backend,
                "runtime_git": cfg_git,
                "dev_evidence": f"evidence/{dev_ev_path.name}",
                "blind_evidence": f"evidence/{blind_ev_path.name}",
            }
        )

    bundle_obj = {
        "schema_version": BUNDLE_SCHEMA_VERSION,
        "data_origin": "measured",
        "artifact_root": "artifacts",
        "configs": configs_entries,
        "visual_effects": _make_passing_effects(aligned_count=40),
        "visual_effects_calibration": _make_passing_calibration(),
        "controlled_apps": _make_passing_controlled_apps(runtime_git=runtime_git),
        "performance": _make_passing_performance(runtime_git=runtime_git),
    }
    bundle_path = root_dir / "bundle.json"
    bundle_path.write_text(json.dumps(bundle_obj, ensure_ascii=False), encoding="utf-8")
    assert sample_artifact_path is not None and sample_evidence_path is not None
    return bundle_path, art_root, sample_artifact_path, sample_evidence_path


def _make_legacy_round3_tasks(
    sites: tuple[SiteSpec, ...],
    *,
    blocked_ids: set[str] | None = None,
    crash_ids: set[str] | None = None,
) -> list[dict[str, Any]]:
    blocked = blocked_ids or set()
    crashed = crash_ids or set()
    rows = []
    for s in sites:
        is_blk = s.site_id in blocked
        is_cr = s.site_id in crashed
        ok = not is_blk and not is_cr
        rows.append(
            {
                "site": s.site_id,
                "url": s.url,
                "group": s.group,
                "category": s.category,
                "blind": s.blind,
                "task_desc": s.task,
                "status": "ok" if ok else ("timed out" if is_blk else None),
                "exit_code": 0 if ok else (1 if is_blk else -11),
                "nodes": 300 if ok else 0,
                "title": s.name if ok else "",
                "frames": 32 if ok else 0,
                "exceptions": 0,
                "checkpoints": ["entry", "acted", "returned"] if ok else [],
                "box_counts": {"entry": 12, "acted": 12, "returned": 12} if ok else {},
                "entry_uniform": None if ok else [255, 255, 255],
                "acted_uniform": None if ok else [255, 255, 255],
                "returned_uniform": None if ok else [255, 255, 255],
                "entry_colors": 120 if ok else 1,
                "acted_colors": 120 if ok else 1,
                "returned_colors": 120 if ok else 1,
                "diff_entry_acted": 0.14 if ok else 0.0,
                "diff_acted_returned": 0.14 if ok else 0.0,
                "box_dy": -360.0 if ok else 0.0,
                "crash": is_cr,
                "external_blocked": is_blk,
                "external_reason": "timeout" if is_blk else None,
                "content_pass": ok,
                "visual_pass": ok,
                "task_pass": ok,
                "all_pass": ok,
            }
        )
    return rows


class TestRound3ReleaseGate(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.manifest = load_frozen_manifests(DEV_MANIFEST, BLIND_MANIFEST)

    def test_01_frozen_repo_manifests_integrity(self) -> None:
        self.assertEqual(len(self.manifest.dev_sites), 80)
        self.assertEqual(len(self.manifest.blind_sites), 20)
        self.assertEqual(len(self.manifest.all_sites), 100)
        self.assertEqual(len(self.manifest.by_id), 100)
        gen_cats = {s.category for s in self.manifest.all_sites if s.group == "general"}
        spec_cats = {s.category for s in self.manifest.all_sites if s.group == "specialized"}
        self.assertEqual(gen_cats, set(EXPECTED_GENERAL_CATEGORIES))
        self.assertEqual(spec_cats, set(EXPECTED_SPECIALIZED_CATEGORIES))
        for s in self.manifest.all_sites:
            self.assertGreaterEqual(len(s.required_states), 3)

    def test_02_real_repo_companion_artifacts_honest_evaluation(self) -> None:
        eff_raw = load_json_strict(REAL_EFFECTS_800)
        cal_raw = load_json_strict(REAL_EFFECTS_CALIB)
        apps_raw = load_json_strict(REAL_CONTROLLED_APPS)

        eff = evaluate_visual_effects(eff_raw, cal_raw)
        self.assertEqual(eff["status"], "failed")
        self.assertFalse(eff["passed"])
        self.assertEqual(eff["calibration"]["status"], "passed")
        self.assertEqual(eff["calibration"]["passed_count"], 4)
        for cfg in REQUIRED_CONFIGS:
            self.assertEqual(eff["per_config"][cfg]["aligned"], 16)
            self.assertEqual(eff["per_config"][cfg]["denominator"], 40)

        apps = evaluate_controlled_apps(apps_raw)
        self.assertEqual(apps["status"], "failed")
        self.assertEqual(apps["reference_tasks_status"], "passed")
        self.assertEqual(apps["package_directory_parity_status"], "passed")
        for cfg in REQUIRED_CONFIGS:
            self.assertEqual(apps["per_config"][cfg]["task_runs_passed"], 12)
            self.assertEqual(apps["per_config"][cfg]["visual_states_by_format"]["directory"]["passed"], 18)
            self.assertEqual(apps["per_config"][cfg]["visual_states_by_format"]["astp"]["passed"], 18)

        perf = evaluate_performance(None, controlled_apps_data=apps_raw)
        self.assertEqual(perf["status"], "unverified")
        self.assertEqual(perf["sub_gates"]["interactive_feedback_p95_100ms"]["status"], "passed")
        self.assertEqual(perf["sub_gates"]["continuous_motion_p95_33_3ms"]["status"], "unverified")
        self.assertEqual(perf["sub_gates"]["startup_scaling_20_to_200"]["status"], "unverified")

    def test_03_synthetic_all_pass_cannot_claim_real_release_signoff(self) -> None:
        bundle = _make_full_bundle(self.manifest, data_origin="synthetic")
        report = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report["verdict"], "SYNTHETIC_ALL_GATES_MET")
        self.assertEqual(report["exit_code"], EXIT_SYNTHETIC_ALL_GATES_MET)
        self.assertTrue(report["is_synthetic"])
        self.assertFalse(report["real_release_eligible"])
        # Disk artifacts were not materialized for synthetic fixture -> honestly marked unverified_synthetic.
        self.assertEqual(report["gate_matrix"]["artifact_verification_gate"]["status"], "unverified_synthetic")
        for gate_name, gobj in report["gate_matrix"].items():
            if gate_name == "artifact_verification_gate":
                continue
            self.assertTrue(gobj["passed"], f"Expected {gate_name} to pass numerically")
        summary = render_summary_text(report)
        self.assertIn("SYNTHETIC FIXTURE", summary)
        self.assertIn("real_release_eligible=False", summary)

    def test_04_in_memory_measured_without_disk_artifacts_is_unverified(self) -> None:
        # Pure in-memory measured dicts without local disk artifact verification MUST NOT return RELEASE_PASS!
        bundle = _make_full_bundle(self.manifest, data_origin="measured")
        report = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report["verdict"], "INSUFFICIENT_EVIDENCE")
        self.assertEqual(report["exit_code"], EXIT_INSUFFICIENT_EVIDENCE)
        self.assertFalse(report["is_synthetic"])
        self.assertFalse(report["real_release_eligible"])
        av = report["gate_matrix"]["artifact_verification_gate"]
        self.assertEqual(av["status"], "unverified")
        self.assertGreater(av["in_memory_unverified_count"], 0)
        self.assertEqual(av["disk_verified_count"], 0)

    def test_05_exact_boundary_90_100_18_20_76_80_72_80_8_10_14_16_passes(self) -> None:
        # Construct exact boundary:
        # - Fail 8 general sites (1 per general category, including 2 general blind -> 14/16 general blind, 72/80 general full)
        #   - 4 of those 8 pass content only (content_only_visual_fail), 4 fail content too -> 76/80 general content!
        # - Fail 2 specialized dev sites -> 18/20 specialized, 4/4 specialized blind -> 18/20 blind total!
        # - Overall full usable = 72 + 18 = 90/100!
        # - Every general category has 9/10 (>= 8/10)!
        site_modes: dict[str, str] = {}
        gen_cats = list(EXPECTED_GENERAL_CATEGORIES)
        # Pick 2 general blind sites from first 2 categories (1 each) and 6 general dev sites from categories 2..7 (1 each).
        for idx, cat in enumerate(gen_cats):
            if idx < 2:
                target = next(s for s in self.manifest.blind_sites if s.category == cat)
            else:
                target = next(s for s in self.manifest.dev_sites if s.category == cat)
            site_modes[target.site_id] = "content_only_visual_fail" if idx < 4 else "all_fail"

        spec_devs = [s for s in self.manifest.dev_sites if s.group == "specialized"][:2]
        for s in spec_devs:
            site_modes[s.site_id] = "all_fail"

        bundle = _make_full_bundle(self.manifest, data_origin="synthetic", site_modes=site_modes)
        report = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report["exit_code"], EXIT_SYNTHETIC_ALL_GATES_MET)
        mc = report["configs"]["mac-cairo"]
        self.assertEqual(mc["strata"]["overall"]["verified"]["full_usable"], 90)
        self.assertEqual(mc["strata"]["blind"]["verified"]["full_usable"], 18)
        self.assertEqual(mc["strata"]["general"]["verified"]["content_passed"], 76)
        self.assertEqual(mc["strata"]["general"]["verified"]["full_usable"], 72)
        self.assertEqual(mc["strata"]["general_blind"]["verified"]["full_usable"], 14)
        self.assertTrue(mc["report_gate"]["passed"])
        self.assertTrue(mc["plan_stratified_gate"]["passed"])

    def test_06_profile_a_fails_89_of_100_while_profile_b_passes(self) -> None:
        # 72/80 general + 17/20 specialized = 89/100 overall (FAIL Profile A),
        # while 18/20 blind (14/16 general blind + 4/4 specialized blind), 76/80 content, 9/10 each category PASS Profile B!
        site_modes: dict[str, str] = {}
        for idx, cat in enumerate(EXPECTED_GENERAL_CATEGORIES):
            target = (
                next(s for s in self.manifest.blind_sites if s.category == cat)
                if idx < 2
                else next(s for s in self.manifest.dev_sites if s.category == cat)
            )
            site_modes[target.site_id] = "content_only_visual_fail" if idx < 4 else "all_fail"
        for s in [s for s in self.manifest.dev_sites if s.group == "specialized"][:3]:
            site_modes[s.site_id] = "all_fail"

        bundle = _make_full_bundle(self.manifest, data_origin="synthetic", site_modes=site_modes)
        report = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report["exit_code"], EXIT_GATE_FAILED)
        mc = report["configs"]["mac-cairo"]
        self.assertFalse(mc["report_gate"]["passed"])
        self.assertFalse(mc["report_gate"]["checks"]["overall_90_of_100"]["passed"])
        self.assertEqual(mc["report_gate"]["checks"]["overall_90_of_100"]["actual"], 89)
        self.assertTrue(mc["plan_stratified_gate"]["passed"])

    def test_07_profile_a_fails_17_of_20_blind_while_profile_b_passes(self) -> None:
        # Fail 2 general blind (14/16 -> PASS Profile B) + 1 specialized blind -> 17/20 blind (FAIL Profile A),
        # while overall = 97/100.
        site_modes: dict[str, str] = {}
        gen_blinds = [s for s in self.manifest.blind_sites if s.group == "general"][:2]
        spec_blind = next(s for s in self.manifest.blind_sites if s.group == "specialized")
        for s in gen_blinds + [spec_blind]:
            site_modes[s.site_id] = "all_fail"

        bundle = _make_full_bundle(self.manifest, data_origin="synthetic", site_modes=site_modes)
        report = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report["exit_code"], EXIT_GATE_FAILED)
        mc = report["configs"]["mac-cairo"]
        self.assertTrue(mc["report_gate"]["checks"]["overall_90_of_100"]["passed"])
        self.assertFalse(mc["report_gate"]["checks"]["blind_18_of_20"]["passed"])
        self.assertEqual(mc["report_gate"]["checks"]["blind_18_of_20"]["actual"], 17)
        self.assertTrue(mc["plan_stratified_gate"]["passed"])

    def test_08_profile_b_fails_category_7_of_10_while_profile_a_passes(self) -> None:
        # Fail 3 dev sites in one general category ('社区') -> 7/10 in '社区' (FAIL Profile B),
        # while overall = 97/100 and blind = 20/20 (PASS Profile A)!
        comm_devs = [s for s in self.manifest.dev_sites if s.category == "社区"][:3]
        site_modes = {s.site_id: "state_fail" for s in comm_devs}

        bundle = _make_full_bundle(self.manifest, data_origin="synthetic", site_modes=site_modes)
        report = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report["exit_code"], EXIT_GATE_FAILED)
        mc = report["configs"]["mac-cairo"]
        self.assertTrue(mc["report_gate"]["passed"])
        self.assertFalse(mc["plan_stratified_gate"]["passed"])
        self.assertFalse(mc["plan_stratified_gate"]["general_category_checks"]["社区"]["passed"])
        self.assertEqual(mc["plan_stratified_gate"]["general_category_checks"]["社区"]["actual"], 7)
        self.assertEqual(mc["plan_stratified_gate"]["first_unmet"]["check"], "category:社区:8_of_10")

    def test_09_profile_b_fails_general_content_75_of_80_while_profile_a_passes(self) -> None:
        # Fail 5 general dev sites (1 each across 5 categories) with all_fail -> 75/80 general content (<76),
        # 75/80 general full (>=72), 95/100 overall (>=90), 20/20 blind (>=18).
        site_modes = {}
        for cat in EXPECTED_GENERAL_CATEGORIES[:5]:
            target = next(s for s in self.manifest.dev_sites if s.category == cat)
            site_modes[target.site_id] = "all_fail"

        bundle = _make_full_bundle(self.manifest, data_origin="synthetic", site_modes=site_modes)
        report = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report["exit_code"], EXIT_GATE_FAILED)
        mc = report["configs"]["mac-cairo"]
        self.assertTrue(mc["report_gate"]["passed"])
        self.assertFalse(mc["plan_stratified_gate"]["passed"])
        self.assertFalse(mc["plan_stratified_gate"]["checks"]["general_content_76_of_80"]["passed"])
        self.assertEqual(mc["plan_stratified_gate"]["checks"]["general_content_76_of_80"]["actual"], 75)

    def test_10_legacy_round3_tasks_100_percent_smoke_does_not_pass_release_gate(self) -> None:
        dev_tasks = _make_legacy_round3_tasks(self.manifest.dev_sites)
        blind_tasks = _make_legacy_round3_tasks(self.manifest.blind_sites)
        bundle = {
            "schema_version": BUNDLE_SCHEMA_VERSION,
            "data_origin": "synthetic",
            "configs": [
                {
                    "config": cfg,
                    "dev_tasks": dev_tasks,
                    "blind_tasks": blind_tasks,
                }
                for cfg in REQUIRED_CONFIGS
            ],
        }
        report = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report["verdict"], "INSUFFICIENT_EVIDENCE")
        self.assertEqual(report["exit_code"], EXIT_INSUFFICIENT_EVIDENCE)
        self.assertFalse(report["real_release_eligible"])
        mc = report["configs"]["mac-cairo"]
        # Preserved legacy heuristic counts remain 100/100.
        self.assertEqual(mc["strata"]["overall"]["legacy_telemetry"]["round3_tasks_all_heuristic"], 100)
        # Verified release counts are strictly 0/100.
        self.assertEqual(mc["strata"]["overall"]["verified"]["full_usable"], 0)
        self.assertEqual(mc["strata"]["overall"]["verified"]["insufficient_evidence"], 100)
        first_site = mc["sites"][0]
        self.assertEqual(first_site["verified"]["first_unmet_reason"], "legacy_heuristic_only_insufficient_for_release_gate")
        self.assertTrue(all(st["status"] == "insufficient_evidence" for st in first_site["verified"]["required_states"]))

    def test_11_external_blocked_never_dropped_from_frozen_denominator(self) -> None:
        # 12 dev sites externally blocked -> 88/100 frozen (<90), even though 88/88 non-blocked = 100%!
        blocked_targets = list(self.manifest.dev_sites[:12])
        site_modes = {s.site_id: "external_blocked" for s in blocked_targets}
        bundle = _make_full_bundle(self.manifest, data_origin="synthetic", site_modes=site_modes)
        report = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report["exit_code"], EXIT_GATE_FAILED)
        ov = report["configs"]["mac-cairo"]["strata"]["overall"]
        self.assertEqual(ov["frozen_denominator"], 100)
        self.assertEqual(ov["verified"]["external_blocked"], 12)
        self.assertEqual(ov["verified"]["full_usable"], 88)
        self.assertEqual(ov["informational_non_external_blocked"]["measurable_denominator"], 88)
        self.assertEqual(ov["informational_non_external_blocked"]["full_usable_rate"], 1.0)
        self.assertFalse(report["configs"]["mac-cairo"]["report_gate"]["passed"])

    def test_12_pseudo_success_heuristic_or_missing_artifacts_rejected(self) -> None:
        bundle = _make_full_bundle(self.manifest, data_origin="synthetic")
        # Tamper with baidu state 0 to claim passed using heuristic 'scroll_only'.
        baidu = bundle["configs"][0]["dev_evidence"]["sites"][0]
        baidu["required_states"][0]["evidence_kind"] = "scroll_only"
        report = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report["verdict"], "INTEGRITY_VIOLATION")
        self.assertEqual(report["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "pseudo_success" for i in report["integrity_issues"]))

        # Also test visual missing webkit reference.
        bundle2 = _make_full_bundle(self.manifest, data_origin="synthetic")
        bundle2["configs"][0]["dev_evidence"]["sites"][0]["visual"]["references"] = ["blink"]
        report2 = evaluate_release_bundle(bundle2, self.manifest)
        self.assertEqual(report2["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "pseudo_success" for i in report2["integrity_issues"]))

    def test_13_blind_discipline_missing_vs_violated(self) -> None:
        # Missing blind discipline -> INSUFFICIENT_EVIDENCE (exit 3).
        bundle_missing = _make_full_bundle(self.manifest, data_origin="synthetic", include_blind_discipline=False)
        rep_missing = evaluate_release_bundle(bundle_missing, self.manifest)
        self.assertEqual(rep_missing["verdict"], "INSUFFICIENT_EVIDENCE")
        self.assertEqual(rep_missing["exit_code"], EXIT_INSUFFICIENT_EVIDENCE)
        self.assertEqual(rep_missing["gate_matrix"]["blind_discipline_gate"]["status"], "unverified")

        # Targeted tuning on a blind site -> INTEGRITY_VIOLATION (exit 4).
        bundle_tainted = _make_full_bundle(self.manifest, data_origin="synthetic")
        bundle_tainted["configs"][0]["blind_evidence"]["sites"][0]["targeted_tuning"] = True
        rep_tainted = evaluate_release_bundle(bundle_tainted, self.manifest)
        self.assertEqual(rep_tainted["verdict"], "INTEGRITY_VIOLATION")
        self.assertEqual(rep_tainted["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertEqual(rep_tainted["gate_matrix"]["blind_discipline_gate"]["status"], "violated")

    def test_14_duplicate_unknown_impostor_and_missing_site_ids(self) -> None:
        # Duplicate site ID.
        b_dup = _make_full_bundle(self.manifest, data_origin="synthetic")
        b_dup["configs"][0]["dev_evidence"]["sites"].append(dict(b_dup["configs"][0]["dev_evidence"]["sites"][0]))
        r_dup = evaluate_release_bundle(b_dup, self.manifest)
        self.assertEqual(r_dup["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "duplicate_site_id" for i in r_dup["integrity_issues"]))

        # Unknown/impostor site ID.
        b_unk = _make_full_bundle(self.manifest, data_origin="synthetic")
        fake = dict(b_unk["configs"][0]["dev_evidence"]["sites"][0])
        fake["site"] = "impostor_site"
        b_unk["configs"][0]["dev_evidence"]["sites"].append(fake)
        r_unk = evaluate_release_bundle(b_unk, self.manifest)
        self.assertEqual(r_unk["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "unknown_site_id" for i in r_unk["integrity_issues"]))

        # Manifest field mismatch (category spoofed).
        b_spoof = _make_full_bundle(self.manifest, data_origin="synthetic")
        b_spoof["configs"][0]["dev_evidence"]["sites"][0]["category"] = "资讯"
        r_spoof = evaluate_release_bundle(b_spoof, self.manifest)
        self.assertEqual(r_spoof["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "manifest_field_mismatch" for i in r_spoof["integrity_issues"]))

        # Missing site (drop 1 blind site -> 99/100 records, missing record cannot be ignored).
        b_miss = _make_full_bundle(self.manifest, data_origin="synthetic")
        b_miss["configs"][0]["blind_evidence"]["sites"].pop()
        r_miss = evaluate_release_bundle(b_miss, self.manifest)
        self.assertEqual(r_miss["exit_code"], EXIT_INSUFFICIENT_EVIDENCE)
        self.assertEqual(r_miss["configs"]["mac-cairo"]["strata"]["overall"]["verified"]["missing_records"], 1)

    def test_15_cross_config_mix_union_and_run_splicing_rejected(self) -> None:
        # Cross-config record inside mac-cairo.
        b_mix = _make_full_bundle(self.manifest, data_origin="synthetic")
        b_mix["configs"][0]["dev_evidence"]["sites"][0]["backend"] = "thorvg"
        r_mix = evaluate_release_bundle(b_mix, self.manifest)
        self.assertEqual(r_mix["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "cross_config_mix" for i in r_mix["integrity_issues"]))

        # Forbidden four-config union.
        b_union = _make_full_bundle(self.manifest, data_origin="synthetic")
        b_union["configs"][0]["config"] = "four-config-union"
        r_union = evaluate_release_bundle(b_union, self.manifest)
        self.assertEqual(r_union["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "cross_config_union_forbidden" for i in r_union["integrity_issues"]))

        # Repeated-run splicing (different run_id on one site).
        b_spl = _make_full_bundle(self.manifest, data_origin="synthetic")
        b_spl["configs"][0]["dev_evidence"]["sites"][5]["run_id"] = "run-mac-cairo-dev-retry-02"
        r_spl = evaluate_release_bundle(b_spl, self.manifest)
        self.assertEqual(r_spl["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "run_splicing" for i in r_spl["integrity_issues"]))

        # Build mismatch between dev and blind within one config.
        b_git = _make_full_bundle(self.manifest, data_origin="synthetic")
        b_git["configs"][0]["blind_evidence"]["runtime_git"] = "deadbeef"
        for s in b_git["configs"][0]["blind_evidence"]["sites"]:
            s["runtime_git"] = "deadbeef"
        r_git = evaluate_release_bundle(b_git, self.manifest)
        self.assertEqual(r_git["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "build_mismatch_within_config" for i in r_git["integrity_issues"]))

    def test_16_contradictory_flags_and_summary_mismatch_rejected(self) -> None:
        # State 0 failed while State 1 passed (broken causality).
        b_prog = _make_full_bundle(self.manifest, data_origin="synthetic")
        st0 = b_prog["configs"][0]["dev_evidence"]["sites"][0]["required_states"][0]
        st0["status"] = "failed"
        st0["reason"] = "input_unfocusable"
        r_prog = evaluate_release_bundle(b_prog, self.manifest)
        self.assertEqual(r_prog["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "contradictory_state_progression" for i in r_prog["integrity_issues"]))

        # External blocked + passed content/state.
        b_ext = _make_full_bundle(self.manifest, data_origin="synthetic")
        b_ext["configs"][0]["dev_evidence"]["sites"][0]["external_blocked"] = True
        b_ext["configs"][0]["dev_evidence"]["sites"][0]["external_reason"] = "captcha-or-challenge"
        r_ext = evaluate_release_bundle(b_ext, self.manifest)
        self.assertEqual(r_ext["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "contradictory_flags" for i in r_ext["integrity_issues"]))

        # Legacy tasks_summary mismatch.
        dev_tasks = _make_legacy_round3_tasks(self.manifest.dev_sites, blocked_ids={"baidu", "bing"})
        bad_summary = {"total": 80, "content_pass": 80, "visual_pass": 80, "task_pass": 80, "all_pass": 80, "external_blocked": 0, "crashes": []}
        b_sum = {
            "data_origin": "synthetic",
            "configs": [{"config": "mac-cairo", "dev_tasks": dev_tasks, "dev_tasks_summary": bad_summary}],
        }
        r_sum = evaluate_release_bundle(b_sum, self.manifest)
        self.assertEqual(r_sum["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "summary_mismatch" for i in r_sum["integrity_issues"]))

    def test_17_companion_and_stability_gaps_explicitly_fail_or_unverified(self) -> None:
        # Missing hang evidence -> stability_gate unverified -> exit 3.
        b_hang = _make_full_bundle(self.manifest, data_origin="synthetic", hang=None)
        r_hang = evaluate_release_bundle(b_hang, self.manifest)
        self.assertEqual(r_hang["exit_code"], EXIT_INSUFFICIENT_EVIDENCE)
        self.assertEqual(r_hang["gate_matrix"]["stability_gate"]["status"], "unverified")

        # Missing continuous motion P95 -> performance unverified -> exit 3.
        b_mot = _make_full_bundle(self.manifest, data_origin="synthetic", include_motion=False)
        r_mot = evaluate_release_bundle(b_mot, self.manifest)
        self.assertEqual(r_mot["exit_code"], EXIT_INSUFFICIENT_EVIDENCE)
        self.assertEqual(r_mot["companions"]["performance"]["sub_gates"]["continuous_motion_p95_33_3ms"]["status"], "unverified")

        # Motion P95 33.31 ms -> performance failed -> exit 2.
        b_mot_fail = _make_full_bundle(self.manifest, data_origin="synthetic", motion_p95=33.31)
        r_mot_fail = evaluate_release_bundle(b_mot_fail, self.manifest)
        self.assertEqual(r_mot_fail["exit_code"], EXIT_GATE_FAILED)

        # Feedback P95 100.01 ms -> performance failed -> exit 2.
        b_fb_fail = _make_full_bundle(self.manifest, data_origin="synthetic", feedback_p95=100.01)
        r_fb_fail = evaluate_release_bundle(b_fb_fail, self.manifest)
        self.assertEqual(r_fb_fail["exit_code"], EXIT_GATE_FAILED)

        # Visual effects 39/40 -> failed -> exit 2.
        b_eff_fail = _make_full_bundle(self.manifest, data_origin="synthetic", effects_aligned=39)
        r_eff_fail = evaluate_release_bundle(b_eff_fail, self.manifest)
        self.assertEqual(r_eff_fail["exit_code"], EXIT_GATE_FAILED)

        # Controlled apps 21/22 visual -> failed -> exit 2.
        b_app_fail = _make_full_bundle(self.manifest, data_origin="synthetic", form_visual_passed=3)
        r_app_fail = evaluate_release_bundle(b_app_fail, self.manifest)
        self.assertEqual(r_app_fail["exit_code"], EXIT_GATE_FAILED)

        # Only 1 of 4 configs supplied -> missing_required_configs -> exit 3.
        b_one = _make_full_bundle(self.manifest, data_origin="synthetic", configs=("mac-cairo",))
        r_one = evaluate_release_bundle(b_one, self.manifest)
        self.assertEqual(r_one["exit_code"], EXIT_INSUFFICIENT_EVIDENCE)
        self.assertEqual(r_one["missing_required_configs"], ["mac-thorvg", "linux-cairo", "linux-thorvg"])

    def test_18_malformed_json_nan_and_duplicate_keys_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            p_nan = tmp / "nan.json"
            p_nan.write_text('{"x": NaN}\n', encoding="utf-8")
            with self.assertRaises(InvalidInputError) as cm_nan:
                load_json_strict(p_nan)
            self.assertEqual(cm_nan.exception.code, "malformed_json_constant")

            p_dup = tmp / "dup.json"
            p_dup.write_text('{"site": "baidu", "crash": true, "crash": false}\n', encoding="utf-8")
            with self.assertRaises(InvalidInputError) as cm_dup:
                load_json_strict(p_dup)
            self.assertEqual(cm_dup.exception.code, "duplicate_json_key")

            p_bad = tmp / "bad.json"
            p_bad.write_text("{broken json", encoding="utf-8")
            rc = cli.main(["--bundle", str(p_bad), "--quiet"])
            self.assertEqual(rc, EXIT_INVALID_INPUT)

    def test_19_first_unmet_drilldown_and_cli_bundle_outputs(self) -> None:
        # Inject one specific state failure in linux-cairo -> xinhua state[2].
        bundle = _make_full_bundle(self.manifest, data_origin="synthetic")
        linux_cfg = next(c for c in bundle["configs"] if c["config"] == "linux-cairo")
        xinhua_spec = self.manifest.by_id["xinhua"]
        xinhua_idx = next(i for i, s in enumerate(linux_cfg["dev_evidence"]["sites"]) if s["site"] == "xinhua")
        linux_cfg["dev_evidence"]["sites"][xinhua_idx] = _make_site_evidence(
            xinhua_spec,
            "linux-cairo",
            run_id="run-linux-cairo-dev-01",
            mode="state_fail",
            fail_state_index=2,
        )

        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            bundle_path = tmp / "bundle.json"
            json_out = tmp / "report.json"
            md_out = tmp / "summary.md"
            bundle_path.write_text(json.dumps(bundle, ensure_ascii=False), encoding="utf-8")

            # Verify CLI refuses to override synthetic bundle with --data-origin measured.
            rc_conflict = cli.main(["--bundle", str(bundle_path), "--data-origin", "measured", "--quiet"])
            self.assertEqual(rc_conflict, EXIT_INVALID_INPUT)

            rc = cli.main(
                [
                    "--bundle",
                    str(bundle_path),
                    "--json-out",
                    str(json_out),
                    "--summary-out",
                    str(md_out),
                    "--quiet",
                ]
            )
            # Only 1 site failed (99/100 overall, 9/10 资讯), so all gates still pass numerically -> exit 6 (synthetic)!
            self.assertEqual(rc, EXIT_SYNTHETIC_ALL_GATES_MET)
            parsed = json.loads(json_out.read_text(encoding="utf-8"))
            lc = parsed["configs"]["linux-cairo"]
            news_cat = lc["categories"]["资讯"]
            self.assertEqual(news_cat["first_unmet"]["site"], "xinhua")
            self.assertEqual(news_cat["first_unmet"]["first_unmet_state"]["index"], 2)
            self.assertEqual(news_cat["first_unmet"]["first_unmet_state"]["state"], "文章标题及首段")
            xinhua_res = next(s for s in lc["sites"] if s["site"] == "xinhua")
            self.assertEqual(xinhua_res["verified"]["last_passed_state"]["index"], 1)
            self.assertEqual(xinhua_res["verified"]["remaining_states"][0]["index"], 3)
            self.assertEqual(parsed["remediation_queue"][0]["unique_sites"], ["xinhua"])
            self.assertTrue(md_out.is_file())
            self.assertIn("xinhua", md_out.read_text(encoding="utf-8"))

    def test_20_direct_url_jump_from_entry_false_cannot_pass_task(self) -> None:
        bundle = _make_full_bundle(self.manifest, data_origin="synthetic")
        # Mark 3 sites in '文档知识' as from_entry=False (direct jump only, not from frozen entry).
        docs_ids = {s.site_id for s in self.manifest.dev_sites if s.category == "文档知识"}
        changed = 0
        for rec in bundle["configs"][0]["dev_evidence"]["sites"]:
            if rec["site"] in docs_ids and changed < 3:
                rec["from_entry"] = False
                changed += 1
        report = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report["exit_code"], EXIT_GATE_FAILED)
        mc = report["configs"]["mac-cairo"]
        self.assertEqual(mc["plan_stratified_gate"]["general_category_checks"]["文档知识"]["actual"], 7)
        self.assertEqual(
            mc["categories"]["文档知识"]["first_unmet"]["reason"],
            "task:direct_url_jump_not_from_entry",
        )

        # Claiming task_pass=True while from_entry=False is a contradictory_flags violation.
        bundle["configs"][0]["dev_evidence"]["sites"][0]["from_entry"] = False
        bundle["configs"][0]["dev_evidence"]["sites"][0]["task_pass"] = True
        report2 = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(report2["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "contradictory_flags" for i in report2["integrity_issues"]))

    def test_21_direct_cli_flags_with_real_repo_companions(self) -> None:
        dev_tasks = _make_legacy_round3_tasks(
            self.manifest.dev_sites,
            blocked_ids={s.site_id for s in self.manifest.dev_sites[:12]},
        )
        blind_tasks = _make_legacy_round3_tasks(self.manifest.blind_sites)
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            dev_p = tmp / "dev_tasks.json"
            blind_p = tmp / "blind_tasks.json"
            out_json = tmp / "direct.json"
            dev_p.write_text(json.dumps(dev_tasks, ensure_ascii=False), encoding="utf-8")
            blind_p.write_text(json.dumps(blind_tasks, ensure_ascii=False), encoding="utf-8")
            rc = cli.main(
                [
                    "--data-origin",
                    "synthetic",
                    "--config",
                    "mac-cairo",
                    "--dev-tasks",
                    str(dev_p),
                    "--blind-tasks",
                    str(blind_p),
                    "--effects",
                    str(REAL_EFFECTS_800),
                    "--effects-calibration",
                    str(REAL_EFFECTS_CALIB),
                    "--controlled-apps",
                    str(REAL_CONTROLLED_APPS),
                    "--json-out",
                    str(out_json),
                    "--quiet",
                ]
            )
            self.assertEqual(rc, EXIT_GATE_FAILED)
            parsed = json.loads(out_json.read_text(encoding="utf-8"))
            self.assertEqual(parsed["configs"]["mac-cairo"]["strata"]["overall"]["verified"]["external_blocked"], 12)
            self.assertEqual(parsed["configs"]["mac-cairo"]["strata"]["overall"]["verified"]["full_usable"], 0)
            self.assertEqual(parsed["companions"]["visual_effects"]["status"], "failed")
            self.assertEqual(parsed["companions"]["controlled_apps"]["status"], "failed")
            self.assertEqual(parsed["companions"]["performance"]["status"], "unverified")

    def test_22_startup_bench_ingestion_and_mixed_data_origin_rejected(self) -> None:
        cases = {
            "cold-20": {"wall_p50_ms": 24.9, "cpu_p50_ms": 14.4, "rss_p50_mib": 22.5},
            "warm-20": {"wall_p50_ms": 16.9, "cpu_p50_ms": 14.4, "rss_p50_mib": 22.5},
            "cold-200": {"wall_p50_ms": 29.2, "cpu_p50_ms": 19.0, "rss_p50_mib": 26.7},
            "warm-200": {"wall_p50_ms": 21.8, "cpu_p50_ms": 19.0, "rss_p50_mib": 26.7},
        }
        benches = [
            {"engine": "aster", "platform": "darwin", "backend": "cairo", "delay_ms": 0, "cases": cases},
            {"engine": "aster", "platform": "darwin", "backend": "thorvg", "delay_ms": 0, "cases": cases},
            {"engine": "aster", "platform": "linux", "backend": "cairo", "delay_ms": 0, "cases": cases},
            {"engine": "aster", "platform": "linux", "backend": "thorvg", "delay_ms": 0, "cases": cases},
            {"engine": "blink", "platform": "darwin", "backend": "blink", "delay_ms": 0, "cases": cases},
            {"engine": "webkit", "platform": "darwin", "backend": "webkit", "delay_ms": 0, "cases": cases},
        ]
        perf = evaluate_performance(
            _make_passing_performance(include_startup=False),
            startup_benches=benches,
        )
        self.assertEqual(perf["status"], "passed")
        self.assertEqual(perf["sub_gates"]["startup_scaling_20_to_200"]["status"], "passed")

        # Mixing measured and synthetic across configs triggers mixed_data_origin -> exit 4.
        bundle = _make_full_bundle(self.manifest, data_origin="measured")
        bundle.pop("data_origin")
        bundle["configs"][1]["data_origin"] = "synthetic"
        bundle["configs"][1]["dev_evidence"]["data_origin"] = "synthetic"
        bundle["configs"][1]["blind_evidence"]["data_origin"] = "synthetic"
        rep = evaluate_release_bundle(bundle, self.manifest)
        self.assertEqual(rep["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "mixed_data_origin" for i in rep["integrity_issues"]))

    def test_23_measured_cli_positive_with_real_disk_artifacts_passes(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            bundle_path, _, _, _ = _materialize_measured_bundle(self.manifest, root)
            json_out = root / "out" / "report.json"
            md_out = root / "out" / "summary.md"
            rc = cli.main(
                [
                    "--bundle",
                    str(bundle_path),
                    "--json-out",
                    str(json_out),
                    "--summary-out",
                    str(md_out),
                    "--quiet",
                ]
            )
            self.assertEqual(rc, EXIT_RELEASE_PASS)
            parsed = json.loads(json_out.read_text(encoding="utf-8"))
            self.assertEqual(parsed["verdict"], "RELEASE_PASS")
            self.assertTrue(parsed["real_release_eligible"])
            self.assertIsNone(parsed["first_unmet"])
            av = parsed["gate_matrix"]["artifact_verification_gate"]
            self.assertEqual(av["status"], "passed")
            self.assertGreater(av["total_references"], 2000)
            self.assertEqual(av["disk_verified_count"], av["total_references"])
            self.assertEqual(av["missing_files_count"], 0)
            self.assertTrue(parsed["gate_matrix"]["manifest_authenticity_gate"]["passed"])
            self.assertTrue(parsed["gate_matrix"]["build_consistency_gate"]["passed"])
            self.assertIn("Offline Verification Scope & Non-Claims", md_out.read_text(encoding="utf-8"))

    def test_24_measured_cli_positive_with_scoped_shared_container_artifacts(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            bundle_path, _, _, _ = _materialize_measured_bundle(
                self.manifest, root, shared_container_states=True
            )
            json_out = root / "out" / "report.json"
            rc = cli.main(["--bundle", str(bundle_path), "--json-out", str(json_out), "--quiet"])
            self.assertEqual(rc, EXIT_RELEASE_PASS)
            parsed = json.loads(json_out.read_text(encoding="utf-8"))
            self.assertTrue(parsed["real_release_eligible"])
            av = parsed["gate_matrix"]["artifact_verification_gate"]
            self.assertEqual(av["status"], "passed")
            self.assertEqual(av["shared_container_valid_count"], 400)

    def test_25_measured_cli_missing_disk_artifacts_rejected_as_insufficient(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            bundle_path, _, _, _ = _materialize_measured_bundle(self.manifest, root, write_files=False)
            json_out = root / "out" / "report.json"
            rc = cli.main(["--bundle", str(bundle_path), "--json-out", str(json_out), "--quiet"])
            self.assertEqual(rc, EXIT_INSUFFICIENT_EVIDENCE)
            parsed = json.loads(json_out.read_text(encoding="utf-8"))
            self.assertEqual(parsed["verdict"], "INSUFFICIENT_EVIDENCE")
            self.assertFalse(parsed["real_release_eligible"])
            av = parsed["gate_matrix"]["artifact_verification_gate"]
            self.assertEqual(av["status"], "unverified")
            self.assertGreater(av["missing_files_count"], 2000)
            self.assertEqual(av["disk_verified_count"], 0)
            self.assertEqual(parsed["configs"]["mac-cairo"]["strata"]["overall"]["verified"]["full_usable"], 0)

    def test_26_measured_cli_mismatched_artifact_sha256_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            bundle_path, _, _, _ = _materialize_measured_bundle(self.manifest, root, corrupt_hashes=True)
            json_out = root / "out" / "report.json"
            rc = cli.main(["--bundle", str(bundle_path), "--json-out", str(json_out), "--quiet"])
            self.assertEqual(rc, EXIT_INTEGRITY_VIOLATION)
            parsed = json.loads(json_out.read_text(encoding="utf-8"))
            self.assertFalse(parsed["real_release_eligible"])
            self.assertTrue(any(i["code"] == "artifact_sha256_mismatch" for i in parsed["integrity_issues"]))

    def test_27_empty_artifact_file_and_path_escape_or_url_rejected(self) -> None:
        # 0-byte empty file on disk.
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            bundle_path, _, sample_art, _ = _materialize_measured_bundle(self.manifest, root)
            sample_art.write_bytes(b"")
            rc_empty = cli.main(["--bundle", str(bundle_path), "--quiet"])
            self.assertEqual(rc_empty, EXIT_INTEGRITY_VIOLATION)

        # Traversal '..' path and external URL rejected even in synthetic mode.
        b_trav = _make_full_bundle(self.manifest, data_origin="synthetic")
        b_trav["configs"][0]["dev_evidence"]["sites"][0]["content"]["artifacts"][0]["path"] = "../outside.json"
        r_trav = evaluate_release_bundle(b_trav, self.manifest)
        self.assertEqual(r_trav["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "artifact_path_outside_root" for i in r_trav["integrity_issues"]))

        b_url = _make_full_bundle(self.manifest, data_origin="synthetic")
        b_url["configs"][0]["dev_evidence"]["sites"][0]["visual"]["artifacts"][0]["path"] = "https://example.com/diff.png"
        r_url = evaluate_release_bundle(b_url, self.manifest)
        self.assertEqual(r_url["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "artifact_path_outside_root" for i in r_url["integrity_issues"]))

    def test_28_single_file_reused_for_all_records_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            art_dir = root / "artifacts"
            art_dir.mkdir(parents=True, exist_ok=True)
            shared_file = art_dir / "one_file.png"
            shared_bytes = b"single-file-for-everything"
            shared_file.write_bytes(shared_bytes)
            shared_sha = hashlib.sha256(shared_bytes).hexdigest()

            bundle = _make_full_bundle(self.manifest, data_origin="measured")
            bundle["artifact_root"] = "artifacts"
            for cfg_obj in bundle["configs"]:
                for ev_key in ("dev_evidence", "blind_evidence"):
                    for s in cfg_obj[ev_key]["sites"]:
                        s["content"]["artifacts"] = [{"kind": "box_trace", "path": "one_file.png", "sha256": shared_sha}]
                        s["visual"]["artifacts"] = [{"kind": "diff_image", "path": "one_file.png", "sha256": shared_sha}]
                        for st in s["required_states"]:
                            st["artifacts"] = [{"kind": "screenshot", "path": "one_file.png", "sha256": shared_sha}]

            bundle_path = root / "bundle.json"
            bundle_path.write_text(json.dumps(bundle, ensure_ascii=False), encoding="utf-8")
            json_out = root / "out.json"
            rc = cli.main(["--bundle", str(bundle_path), "--json-out", str(json_out), "--quiet"])
            self.assertEqual(rc, EXIT_INTEGRITY_VIOLATION)
            parsed = json.loads(json_out.read_text(encoding="utf-8"))
            self.assertFalse(parsed["real_release_eligible"])
            codes = {i["code"] for i in parsed["integrity_issues"]}
            self.assertTrue(
                bool(codes & {"artifact_cross_site_reuse", "artifact_cross_config_path_reuse", "artifact_duplicate_state_snapshot"})
            )

    def test_29_unscoped_multi_state_container_and_duplicate_state_snapshot_rejected(self) -> None:
        # Shared host_log across states WITHOUT distinct checkpoint/locator -> rejected.
        b_unscoped = _make_full_bundle(self.manifest, data_origin="synthetic")
        baidu = b_unscoped["configs"][0]["dev_evidence"]["sites"][0]
        shared_art = {"kind": "host_log", "path": "mac-cairo/baidu/host.log", "sha256": _sha("mac-cairo:baidu:sharedlog")}
        for st in baidu["required_states"]:
            st["artifacts"] = [dict(shared_art)]
        r_unscoped = evaluate_release_bundle(b_unscoped, self.manifest)
        self.assertEqual(r_unscoped["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "artifact_unscoped_multi_state_reuse" for i in r_unscoped["integrity_issues"]))

        # Same screenshot reused across state 0 and state 1 -> rejected.
        b_dup_st = _make_full_bundle(self.manifest, data_origin="synthetic")
        baidu2 = b_dup_st["configs"][0]["dev_evidence"]["sites"][0]
        baidu2["required_states"][1]["artifacts"] = [dict(baidu2["required_states"][0]["artifacts"][0])]
        r_dup_st = evaluate_release_bundle(b_dup_st, self.manifest)
        self.assertEqual(r_dup_st["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "artifact_duplicate_state_snapshot" for i in r_dup_st["integrity_issues"]))

        # Cross-config metadata/trace sha256 duplication -> rejected.
        b_meta = _make_full_bundle(self.manifest, data_origin="synthetic")
        src_sha = b_meta["configs"][0]["dev_evidence"]["sites"][0]["content"]["artifacts"][0]["sha256"]
        b_meta["configs"][1]["dev_evidence"]["sites"][0]["content"]["artifacts"][0]["sha256"] = src_sha
        r_meta = evaluate_release_bundle(b_meta, self.manifest)
        self.assertEqual(r_meta["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "artifact_cross_config_metadata_reuse" for i in r_meta["integrity_issues"]))

    def test_30_cross_config_and_companion_runtime_git_mismatch_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            bundle_path, _, _, _ = _materialize_measured_bundle(
                self.manifest,
                root,
                config_runtime_gits={"linux-thorvg": "deadbeef"},
            )
            json_out = root / "out.json"
            rc = cli.main(["--bundle", str(bundle_path), "--json-out", str(json_out), "--quiet"])
            self.assertEqual(rc, EXIT_INTEGRITY_VIOLATION)
            parsed = json.loads(json_out.read_text(encoding="utf-8"))
            self.assertFalse(parsed["real_release_eligible"])
            self.assertTrue(any(i["code"] == "cross_config_build_mismatch" for i in parsed["integrity_issues"]))

        # Companion controlled_apps runtime_git mismatch.
        b_comp = _make_full_bundle(self.manifest, data_origin="synthetic")
        b_comp["controlled_apps"]["environment"]["runtime_git"] = "9999999"
        r_comp = evaluate_release_bundle(b_comp, self.manifest)
        self.assertEqual(r_comp["exit_code"], EXIT_INTEGRITY_VIOLATION)
        self.assertTrue(any(i["code"] == "companion_build_mismatch" for i in r_comp["integrity_issues"]))

    def test_31_tampered_frozen_manifest_copy_with_resynced_sha_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            dev_copy = root / "round3_dev_sites_copy.json"
            blind_copy = root / "round3_blind_sites_copy.json"
            dev_data = json.loads(DEV_MANIFEST.read_text(encoding="utf-8"))
            dev_data[0]["task"] = "Tampered trivial task"
            dev_copy.write_text(json.dumps(dev_data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
            blind_copy.write_bytes(BLIND_MANIFEST.read_bytes())

            tampered_manifest = load_frozen_manifests(dev_copy, blind_copy)
            self.assertFalse(tampered_manifest.matches_canonical_frozen)

            bundle_path, _, _, _ = _materialize_measured_bundle(tampered_manifest, root)
            json_out = root / "out.json"
            rc = cli.main(
                [
                    "--dev-manifest",
                    str(dev_copy),
                    "--blind-manifest",
                    str(blind_copy),
                    "--bundle",
                    str(bundle_path),
                    "--json-out",
                    str(json_out),
                    "--quiet",
                ]
            )
            self.assertEqual(rc, EXIT_INTEGRITY_VIOLATION)
            parsed = json.loads(json_out.read_text(encoding="utf-8"))
            self.assertFalse(parsed["real_release_eligible"])
            self.assertTrue(any(i["code"] == "frozen_manifest_tampered" for i in parsed["integrity_issues"]))

    def test_32_output_path_collision_json_and_summary_rejected(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            bundle = _make_full_bundle(self.manifest, data_origin="synthetic")
            bundle_path = root / "bundle.json"
            bundle_path.write_text(json.dumps(bundle, ensure_ascii=False), encoding="utf-8")
            same_out = root / "shared_output.out"

            rc = cli.main(
                [
                    "--bundle",
                    str(bundle_path),
                    "--json-out",
                    str(same_out),
                    "--summary-out",
                    str(same_out),
                    "--quiet",
                ]
            )
            self.assertEqual(rc, EXIT_INVALID_INPUT)
            self.assertFalse(same_out.exists())

    def test_33_output_overwriting_input_evidence_or_artifact_refused(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            bundle_path, _, sample_art, sample_ev = _materialize_measured_bundle(self.manifest, root)
            orig_bundle = bundle_path.read_bytes()
            orig_ev = sample_ev.read_bytes()
            orig_art = sample_art.read_bytes()

            # 1. --json-out pointing to bundle.json
            rc1 = cli.main(["--bundle", str(bundle_path), "--json-out", str(bundle_path), "--quiet"])
            self.assertEqual(rc1, EXIT_INVALID_INPUT)
            self.assertEqual(bundle_path.read_bytes(), orig_bundle)

            # 2. --summary-out pointing to bundle-referenced dev_evidence.json
            rc2 = cli.main(["--bundle", str(bundle_path), "--summary-out", str(sample_ev), "--quiet"])
            self.assertEqual(rc2, EXIT_INVALID_INPUT)
            self.assertEqual(sample_ev.read_bytes(), orig_ev)

            # 3. --json-out pointing to evidence-referenced artifact file
            rc3 = cli.main(["--bundle", str(bundle_path), "--json-out", str(sample_art), "--quiet"])
            self.assertEqual(rc3, EXIT_INVALID_INPUT)
            self.assertEqual(sample_art.read_bytes(), orig_art)

            # 4. Malformed bundle must ALSO NOT be overwritten by error report!
            broken_p = root / "broken.json"
            broken_bytes = b"{invalid json"
            broken_p.write_bytes(broken_bytes)
            rc4 = cli.main(["--bundle", str(broken_p), "--json-out", str(broken_p), "--quiet"])
            self.assertEqual(rc4, EXIT_INVALID_INPUT)
            self.assertEqual(broken_p.read_bytes(), broken_bytes)

    def test_34_measured_missing_corpus_sha256_is_unverified(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            bundle_path, _, _, _ = _materialize_measured_bundle(
                self.manifest, root, include_corpus_sha=False
            )
            json_out = root / "out.json"
            rc = cli.main(["--bundle", str(bundle_path), "--json-out", str(json_out), "--quiet"])
            self.assertEqual(rc, EXIT_INSUFFICIENT_EVIDENCE)
            parsed = json.loads(json_out.read_text(encoding="utf-8"))
            self.assertFalse(parsed["real_release_eligible"])
            self.assertEqual(parsed["gate_matrix"]["manifest_authenticity_gate"]["status"], "unverified")

    def test_35_incomplete_bundle_cannot_overwrite_later_evidence(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            bundle = root / "bundle.json"
            later = root / "blind.json"
            original = b'{"fixture":"keep this evidence"}'
            later.write_bytes(original)
            bundle.write_text(json.dumps({"data_origin": "measured", "configs": [{
                "config": "mac-cairo", "dev_evidence": "missing.json", "blind_evidence": later.name,
            }]}), encoding="utf-8")
            for flag, other in (("--json-out", "--summary-out"), ("--summary-out", "--json-out")):
                fresh = root / (other + ".report")
                rc = cli.main(["--bundle", str(bundle), flag, str(later), other, str(fresh), "--quiet"])
                self.assertEqual(rc, EXIT_INVALID_INPUT)
                self.assertEqual(later.read_bytes(), original)
                self.assertIn("missing_file", fresh.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
