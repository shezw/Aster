# Aster | Companion release gates and multi-config bundle aggregation | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Evaluate visual effects (40), controlled apps (6), performance, and full release bundle."""

from __future__ import annotations

from collections import defaultdict
from pathlib import Path
import re
from typing import Any

from .schema import (
    ALLOWED_DATA_ORIGINS,
    COMPANION_THRESHOLDS,
    CROSS_CONFIG_UNIQUE_METADATA_KINDS,
    EXIT_GATE_FAILED,
    EXIT_INSUFFICIENT_EVIDENCE,
    EXIT_INTEGRITY_VIOLATION,
    EXIT_RELEASE_PASS,
    EXIT_SYNTHETIC_ALL_GATES_MET,
    FORBIDDEN_CONFIG_NAMES,
    PLAN_STRATIFIED_THRESHOLDS,
    REPORT_THRESHOLDS,
    REQUIRED_CONFIGS,
    SCHEMA_VERSION,
    SHARED_CONTAINER_ARTIFACT_KINDS,
    FrozenManifest,
    InvalidInputError,
    is_nonempty_str,
    is_strict_bool,
    is_strict_int,
    is_strict_number,
)
from .site_eval import evaluate_config_sites

_EFFECT_KEY_RE = re.compile(r"^(\d{2})(?:-(\d+))?$")


def _issue(code: str, message: str, **fields: Any) -> dict[str, Any]:
    out: dict[str, Any] = {"code": code, "message": message}
    for k, v in fields.items():
        if v is not None:
            out[k] = v
    return out


def evaluate_visual_effects(
    effects_data: Any,
    calibration_data: Any = None,
    *,
    required_configs: tuple[str, ...] = REQUIRED_CONFIGS,
) -> dict[str, Any]:
    """Verify the 40 visual-effect scenarios and 4 fault-injection calibrations."""
    total_required = COMPANION_THRESHOLDS["visual_effects_total"]
    calib_required = COMPANION_THRESHOLDS["visual_effects_calibration_cases"]

    # Calibration check (4 fault injections detected & recovered).
    calib_issues: list[dict[str, Any]] = []
    calib_integrity: list[dict[str, Any]] = []
    if calibration_data is None:
        calib_status = "unverified"
        calib_passed_count = 0
        calib_first_unmet = {"reason": "missing_calibration_evidence"}
    else:
        if not isinstance(calibration_data, dict):
            raise InvalidInputError("invalid_calibration", "Visual effects calibration must be a JSON object")
        calib_passed_count = 0
        calib_first_unmet = None
        for key in calib_required:
            row = calibration_data.get(key)
            if row is None:
                calib_issues.append({"case": key, "status": "unverified", "reason": "missing_calibration_case"})
                if calib_first_unmet is None:
                    calib_first_unmet = {"case": key, "reason": "missing_calibration_case"}
                continue
            if not isinstance(row, dict):
                raise InvalidInputError("invalid_calibration_row", f"Calibration case '{key}' must be an object")
            det = row.get("detected")
            rec = row.get("recovered")
            if not is_strict_bool(det) or not is_strict_bool(rec):
                raise InvalidInputError(
                    "invalid_calibration_bool",
                    f"Calibration case '{key}' detected/recovered must be booleans",
                )
            if det and rec:
                calib_passed_count += 1
            else:
                reason = "fault_not_detected" if not det else "recovery_failed"
                calib_issues.append({"case": key, "status": "failed", "reason": reason})
                if calib_first_unmet is None:
                    calib_first_unmet = {"case": key, "reason": reason}
        if any(i["status"] == "failed" for i in calib_issues):
            calib_status = "failed"
        elif calib_issues:
            calib_status = "unverified"
        else:
            calib_status = "passed"

    if effects_data is None:
        return {
            "status": "failed" if calib_status == "failed" else "unverified",
            "passed": False,
            "required": total_required,
            "denominator": total_required,
            "reason": "missing_visual_effects_evidence",
            "calibration": {
                "status": calib_status,
                "passed": calib_status == "passed",
                "passed_count": calib_passed_count,
                "required": len(calib_required),
                "first_unmet": calib_first_unmet,
                "issues": calib_issues,
            },
            "per_config": {},
            "integrity_issues": calib_integrity,
            "first_unmet": {"scope": "visual_effects", "reason": "missing_visual_effects_evidence"},
        }

    if not isinstance(effects_data, dict):
        raise InvalidInputError("invalid_effects_data", "Visual effects results must be a JSON object")

    # Map case number 1..40 -> (key, entry), detecting duplicates or unexpected keys.
    cases_by_num: dict[int, tuple[str, dict[str, Any]]] = {}
    integrity_issues: list[dict[str, Any]] = list(calib_integrity)
    for key, val in effects_data.items():
        if not isinstance(val, dict):
            raise InvalidInputError("invalid_effects_entry", f"Visual effects entry '{key}' must be a JSON object")
        m = _EFFECT_KEY_RE.match(key)
        if not m:
            integrity_issues.append(
                _issue("unknown_effect_case", f"Visual effects contains unrecognized case key '{key}'", case=key)
            )
            continue
        num = int(m.group(1))
        if not (1 <= num <= total_required):
            integrity_issues.append(
                _issue("unknown_effect_case", f"Visual effects case number out of range 1..40: '{key}'", case=key)
            )
            continue
        if num in cases_by_num:
            integrity_issues.append(
                _issue(
                    "duplicate_effect_case",
                    f"Visual effects contains duplicate case number {num:02d}: '{cases_by_num[num][0]}' and '{key}'",
                    case=key,
                )
            )
            continue
        cases_by_num[num] = (key, val)

    per_config: dict[str, dict[str, Any]] = {}
    first_unmet = None
    any_failed = False
    any_unverified = False

    for cfg in required_configs:
        aligned = 0
        different = 0
        ref_split = 0
        incomplete = 0
        missing_cases: list[str] = []
        cfg_first_unmet = None

        for num in range(1, total_required + 1):
            if num not in cases_by_num:
                missing_cases.append(f"{num:02d}")
                if cfg_first_unmet is None:
                    cfg_first_unmet = {"case": f"{num:02d}", "reason": "missing_effect_case"}
                continue
            key, entry = cases_by_num[num]
            cfg_row = entry.get(cfg)
            if cfg_row is None:
                missing_cases.append(key)
                if cfg_first_unmet is None:
                    cfg_first_unmet = {"case": key, "slug": entry.get("slug"), "reason": "missing_config_result"}
                continue
            if not isinstance(cfg_row, dict):
                raise InvalidInputError(
                    "invalid_effect_config_row",
                    f"Visual effects '{key}.{cfg}' must be a JSON object",
                )
            state = cfg_row.get("state")
            if state == "aligned":
                aligned += 1
            elif state == "different":
                different += 1
                if cfg_first_unmet is None:
                    cfg_first_unmet = {
                        "case": key,
                        "slug": entry.get("slug"),
                        "state": state,
                        "issues": cfg_row.get("issues", []),
                    }
            elif state == "reference-split":
                ref_split += 1
                if cfg_first_unmet is None:
                    cfg_first_unmet = {
                        "case": key,
                        "slug": entry.get("slug"),
                        "state": state,
                        "issues": cfg_row.get("issues", []),
                    }
            elif state == "incomplete":
                incomplete += 1
                if cfg_first_unmet is None:
                    cfg_first_unmet = {
                        "case": key,
                        "slug": entry.get("slug"),
                        "state": state,
                        "issues": cfg_row.get("issues", []),
                    }
            else:
                raise InvalidInputError(
                    "invalid_effect_state",
                    f"Visual effects '{key}.{cfg}' has unrecognized state {state!r}",
                )

        if different > 0 or ref_split > 0 or incomplete > 0:
            cfg_status = "failed"
            any_failed = True
        elif missing_cases:
            cfg_status = "unverified"
            any_unverified = True
        else:
            cfg_status = "passed"

        per_config[cfg] = {
            "status": cfg_status,
            "passed": cfg_status == "passed",
            "aligned": aligned,
            "required": total_required,
            "denominator": total_required,
            "different": different,
            "reference_split": ref_split,
            "incomplete": incomplete,
            "missing_cases": missing_cases,
            "first_unmet": cfg_first_unmet,
        }
        if cfg_status != "passed" and first_unmet is None:
            first_unmet = {"config": cfg, "status": cfg_status, "detail": cfg_first_unmet}

    if first_unmet is None and calib_status != "passed":
        first_unmet = {"scope": "calibration", "status": calib_status, "detail": calib_first_unmet}

    if integrity_issues:
        overall_status = "integrity_violation"
    elif any_failed or calib_status == "failed":
        overall_status = "failed"
    elif any_unverified or calib_status == "unverified":
        overall_status = "unverified"
    else:
        overall_status = "passed"

    return {
        "status": overall_status,
        "passed": overall_status == "passed",
        "required": total_required,
        "denominator": total_required,
        "calibration": {
            "status": calib_status,
            "passed": calib_status == "passed",
            "passed_count": calib_passed_count,
            "required": len(calib_required),
            "first_unmet": calib_first_unmet,
            "issues": calib_issues,
        },
        "per_config": per_config,
        "integrity_issues": integrity_issues,
        "first_unmet": first_unmet,
    }


def evaluate_controlled_apps(
    apps_data: Any,
    *,
    required_configs: tuple[str, ...] = REQUIRED_CONFIGS,
) -> dict[str, Any]:
    """Verify the 6 controlled apps (directory + .astp tasks, 22 visual states, dir==astp parity)."""
    required_apps = COMPANION_THRESHOLDS["controlled_apps_required"]
    required_formats = COMPANION_THRESHOLDS["controlled_apps_formats"]
    required_visual_states = COMPANION_THRESHOLDS["controlled_apps_visual_states_per_config"]
    min_repeats = COMPANION_THRESHOLDS["controlled_apps_min_repeats"]

    if apps_data is None:
        return {
            "status": "unverified",
            "passed": False,
            "reason": "missing_controlled_apps_evidence",
            "required_apps": list(required_apps),
            "per_config": {},
            "integrity_issues": [],
            "first_unmet": {"scope": "controlled_apps", "reason": "missing_controlled_apps_evidence"},
        }

    if not isinstance(apps_data, dict):
        raise InvalidInputError("invalid_controlled_apps", "Controlled apps results must be a JSON object")
    runs_raw = apps_data.get("runs")
    if not isinstance(runs_raw, list):
        raise InvalidInputError("invalid_controlled_apps_runs", "Controlled apps 'runs' must be a JSON array")

    integrity_issues: list[dict[str, Any]] = []
    runs_by_key: dict[tuple[str, str, str], dict[str, Any]] = {}
    crashes = 0
    hangs = 0

    for idx, row in enumerate(runs_raw):
        if not isinstance(row, dict):
            raise InvalidInputError("invalid_controlled_app_row", f"Controlled apps runs[{idx}] must be a JSON object")
        eng = row.get("engine") if "engine" in row else row.get("config")
        app = row.get("app")
        fmt = row.get("format")
        if not is_nonempty_str(eng) or not is_nonempty_str(app) or not is_nonempty_str(fmt):
            raise InvalidInputError(
                "missing_controlled_app_key",
                f"Controlled apps runs[{idx}] requires non-empty engine/app/format",
            )
        key = (eng.strip(), app.strip(), fmt.strip())
        if key[0].lower() in FORBIDDEN_CONFIG_NAMES:
            integrity_issues.append(
                _issue("cross_config_union_forbidden", f"Controlled apps run uses forbidden union config '{key[0]}'", config=key[0])
            )
            continue
        if key[1] not in required_apps:
            integrity_issues.append(
                _issue("unknown_controlled_app", f"Unknown controlled app '{key[1]}'", app=key[1])
            )
            continue
        if key[2] not in required_formats:
            integrity_issues.append(
                _issue("unknown_controlled_app_format", f"Unknown controlled app format '{key[2]}'", format=key[2])
            )
            continue
        if key in runs_by_key:
            integrity_issues.append(
                _issue("duplicate_controlled_app_run", f"Duplicate controlled app run for {key}", key=list(key))
            )
            continue

        task_ok = row.get("task")
        passed_flag = row.get("passed")
        samples = row.get("samples")
        matched = row.get("matched")
        vis_pass = row.get("visual_passed_states")
        vis_tot = row.get("total_states")
        if not is_strict_bool(task_ok):
            raise InvalidInputError("invalid_controlled_app_task", f"Controlled apps {key} 'task' must be boolean")
        if passed_flag is not None and not is_strict_bool(passed_flag):
            raise InvalidInputError("invalid_controlled_app_passed", f"Controlled apps {key} 'passed' must be boolean")
        if samples is not None and (not is_strict_int(samples) or samples < 0):
            raise InvalidInputError("invalid_controlled_app_samples", f"Controlled apps {key} 'samples' must be non-negative int")
        if matched is not None and (not is_strict_int(matched) or matched < 0):
            raise InvalidInputError("invalid_controlled_app_matched", f"Controlled apps {key} 'matched' must be non-negative int")
        if samples is not None and matched is not None and matched > samples:
            integrity_issues.append(
                _issue("contradictory_flags", f"Controlled apps {key} matched={matched} exceeds samples={samples}")
            )
        if passed_flag is True and task_ok is False:
            integrity_issues.append(
                _issue("contradictory_flags", f"Controlled apps {key} passed=true contradicts task=false")
            )
        if vis_pass is not None or vis_tot is not None:
            if not is_strict_int(vis_pass) or not is_strict_int(vis_tot) or vis_pass < 0 or vis_tot <= 0:
                raise InvalidInputError(
                    "invalid_controlled_app_visual_states",
                    f"Controlled apps {key} visual_passed_states/total_states invalid",
                )
            if vis_pass > vis_tot:
                integrity_issues.append(
                    _issue(
                        "contradictory_flags",
                        f"Controlled apps {key} visual_passed_states={vis_pass} exceeds total_states={vis_tot}",
                    )
                )
        if row.get("crash") is True:
            crashes += 1
            if task_ok is True or passed_flag is True:
                integrity_issues.append(
                    _issue("contradictory_flags", f"Controlled apps {key} crash=true contradicts pass")
                )
        if row.get("hang") is True:
            hangs += 1
            if task_ok is True or passed_flag is True:
                integrity_issues.append(
                    _issue("contradictory_flags", f"Controlled apps {key} hang=true contradicts pass")
                )
        runs_by_key[key] = row

    # Reference engines parity check.
    ref_passed = apps_data.get("reference_tasks_passed")
    ref_status = "unverified"
    ref_unmet = None
    if ref_passed is not None:
        if not isinstance(ref_passed, dict):
            raise InvalidInputError("invalid_reference_tasks", "reference_tasks_passed must be a JSON object")
        missing_refs = []
        for ref_eng in ("blink", "webkit"):
            lst = ref_passed.get(ref_eng)
            if not isinstance(lst, list):
                missing_refs.append(f"{ref_eng}:missing")
            else:
                missing_app_names = [a for a in required_apps if a not in lst]
                if missing_app_names:
                    missing_refs.append(f"{ref_eng}:missing_{','.join(missing_app_names)}")
        if missing_refs:
            ref_status = "failed"
            ref_unmet = {"reason": "; ".join(missing_refs)}
        else:
            ref_status = "passed"

    # Directory vs .astp package pixel parity check.
    expected_pairs = required_visual_states * len(required_configs)
    pairs_val = apps_data.get("valid_package_directory_pairs")
    if pairs_val is None:
        parity_status = "unverified"
    else:
        if not is_strict_int(pairs_val) or pairs_val < 0:
            raise InvalidInputError("invalid_pairs", "valid_package_directory_pairs must be non-negative int")
        parity_status = "passed" if pairs_val == expected_pairs else "failed"

    per_config: dict[str, dict[str, Any]] = {}
    first_unmet = None
    any_failed = False
    any_unverified = False

    for cfg in required_configs:
        task_passed_runs = 0
        expected_runs = len(required_apps) * len(required_formats)
        missing_runs: list[str] = []
        failed_tasks: list[str] = []
        visual_by_fmt: dict[str, dict[str, int]] = {
            fmt: {"passed": 0, "total": 0, "unverified_runs": 0} for fmt in required_formats
        }
        cfg_first_unmet = None

        for app in required_apps:
            for fmt in required_formats:
                row = runs_by_key.get((cfg, app, fmt))
                if row is None:
                    missing_runs.append(f"{app}/{fmt}")
                    if cfg_first_unmet is None:
                        cfg_first_unmet = {"app": app, "format": fmt, "reason": "missing_run"}
                    continue
                samples = row.get("samples")
                matched = row.get("matched")
                run_task_ok = bool(row["task"]) and (
                    samples is None or (samples >= min_repeats and matched == samples)
                )
                if run_task_ok:
                    task_passed_runs += 1
                else:
                    failed_tasks.append(f"{app}/{fmt}")
                    if cfg_first_unmet is None:
                        cfg_first_unmet = {
                            "app": app,
                            "format": fmt,
                            "reason": "task_or_sample_repeat_failed",
                            "task": row["task"],
                            "samples": samples,
                            "matched": matched,
                        }
                vis_pass = row.get("visual_passed_states")
                vis_tot = row.get("total_states")
                if vis_pass is None or vis_tot is None:
                    visual_by_fmt[fmt]["unverified_runs"] += 1
                    if cfg_first_unmet is None:
                        cfg_first_unmet = {"app": app, "format": fmt, "reason": "missing_visual_state_counts"}
                else:
                    visual_by_fmt[fmt]["passed"] += vis_pass
                    visual_by_fmt[fmt]["total"] += vis_tot
                    if vis_pass < vis_tot and cfg_first_unmet is None:
                        cfg_first_unmet = {
                            "app": app,
                            "format": fmt,
                            "reason": f"visual_states_{vis_pass}_of_{vis_tot}",
                            "visual_passed_states": vis_pass,
                            "total_states": vis_tot,
                        }

        vis_failed = any(
            v["passed"] < v["total"] or (v["unverified_runs"] == 0 and v["total"] != required_visual_states and len(missing_runs) == 0)
            for v in visual_by_fmt.values()
        )
        vis_unverified = any(v["unverified_runs"] > 0 for v in visual_by_fmt.values()) or bool(missing_runs)

        if failed_tasks or vis_failed:
            cfg_status = "failed"
            any_failed = True
        elif missing_runs or vis_unverified:
            cfg_status = "unverified"
            any_unverified = True
        else:
            cfg_status = "passed"

        per_config[cfg] = {
            "status": cfg_status,
            "passed": cfg_status == "passed",
            "task_runs_passed": task_passed_runs,
            "task_runs_required": expected_runs,
            "missing_runs": missing_runs,
            "failed_tasks": failed_tasks,
            "visual_states_by_format": visual_by_fmt,
            "visual_states_required": required_visual_states,
            "first_unmet": cfg_first_unmet,
        }
        if cfg_status != "passed" and first_unmet is None:
            first_unmet = {"config": cfg, "status": cfg_status, "detail": cfg_first_unmet}

    if first_unmet is None and ref_status != "passed":
        first_unmet = {"scope": "reference_engines", "status": ref_status, "detail": ref_unmet}
    if first_unmet is None and parity_status != "passed":
        first_unmet = {
            "scope": "package_directory_parity",
            "status": parity_status,
            "actual": pairs_val,
            "expected": expected_pairs,
        }

    if integrity_issues:
        overall_status = "integrity_violation"
    elif any_failed or ref_status == "failed" or parity_status == "failed" or crashes > 0 or hangs > 0:
        overall_status = "failed"
    elif any_unverified or ref_status == "unverified" or parity_status == "unverified":
        overall_status = "unverified"
    else:
        overall_status = "passed"

    return {
        "status": overall_status,
        "passed": overall_status == "passed",
        "required_apps": list(required_apps),
        "crashes": crashes,
        "hangs": hangs,
        "reference_tasks_status": ref_status,
        "package_directory_parity_status": parity_status,
        "per_config": per_config,
        "integrity_issues": integrity_issues,
        "first_unmet": first_unmet,
    }


def evaluate_performance(
    perf_data: Any = None,
    *,
    controlled_apps_data: Any = None,
    startup_benches: list[Any] | None = None,
    required_configs: tuple[str, ...] = REQUIRED_CONFIGS,
) -> dict[str, Any]:
    """Verify feedback P95 <= 100 ms, continuous motion P95 <= 33.3 ms, and cold/warm 20->200 startup."""
    feedback_limit = COMPANION_THRESHOLDS["perf_feedback_p95_max_ms"]
    motion_limit = COMPANION_THRESHOLDS["perf_motion_frame_interval_p95_max_ms"]
    min_repeats = COMPANION_THRESHOLDS["controlled_apps_min_repeats"]
    required_apps = COMPANION_THRESHOLDS["controlled_apps_required"]
    required_formats = COMPANION_THRESHOLDS["controlled_apps_formats"]
    startup_cases = COMPANION_THRESHOLDS["perf_startup_cases"]

    if perf_data is not None and not isinstance(perf_data, dict):
        raise InvalidInputError("invalid_performance_data", "Performance data must be a JSON object")

    integrity_issues: list[dict[str, Any]] = []

    # 1. Interactive input-to-first-visible-feedback P95 <= 100 ms.
    fb_per_config: dict[str, dict[str, Any]] = {}
    fb_first_unmet = None
    fb_source = None

    if isinstance(perf_data, dict) and perf_data.get("interactive_feedback") is not None:
        fb_source = "performance.interactive_feedback"
        fb_raw = perf_data["interactive_feedback"]
        if not isinstance(fb_raw, dict):
            raise InvalidInputError("invalid_interactive_feedback", "interactive_feedback must be a JSON object")
        for cfg in required_configs:
            row = fb_raw.get(cfg)
            if row is None:
                fb_per_config[cfg] = {"status": "unverified", "passed": False, "reason": "missing_config_feedback"}
                if fb_first_unmet is None:
                    fb_first_unmet = {"config": cfg, "reason": "missing_config_feedback"}
                continue
            if not isinstance(row, dict):
                raise InvalidInputError("invalid_feedback_row", f"interactive_feedback['{cfg}'] must be an object")
            p95 = row.get("p95_ms")
            reps = row.get("repeats")
            if not is_strict_number(p95) or p95 < 0:
                raise InvalidInputError("invalid_feedback_p95", f"interactive_feedback['{cfg}'].p95_ms invalid")
            if not is_strict_int(reps) or reps < 1:
                raise InvalidInputError("invalid_feedback_repeats", f"interactive_feedback['{cfg}'].repeats invalid")
            ok = p95 <= feedback_limit and reps >= min_repeats
            reason = None
            if p95 > feedback_limit:
                reason = f"feedback_p95_{p95}_exceeds_{feedback_limit}ms"
            elif reps < min_repeats:
                reason = f"repeats_{reps}_below_{min_repeats}"
            fb_per_config[cfg] = {
                "status": "passed" if ok else "failed",
                "passed": ok,
                "p95_ms": p95,
                "limit_ms": feedback_limit,
                "repeats": reps,
                "reason": reason,
            }
            if not ok and fb_first_unmet is None:
                fb_first_unmet = {"config": cfg, "reason": reason, "p95_ms": p95, "repeats": reps}
    elif isinstance(controlled_apps_data, dict) and isinstance(controlled_apps_data.get("runs"), list):
        fb_source = "controlled_apps.runs"
        grouped: dict[str, list[dict[str, Any]]] = defaultdict(list)
        for row in controlled_apps_data["runs"]:
            if isinstance(row, dict) and is_nonempty_str(row.get("engine")):
                grouped[row["engine"].strip()].append(row)
        expected_runs = len(required_apps) * len(required_formats)
        for cfg in required_configs:
            rows = grouped.get(cfg, [])
            if len(rows) < expected_runs:
                fb_per_config[cfg] = {
                    "status": "unverified",
                    "passed": False,
                    "runs_found": len(rows),
                    "runs_required": expected_runs,
                    "reason": "incomplete_controlled_app_feedback_runs",
                }
                if fb_first_unmet is None:
                    fb_first_unmet = {"config": cfg, "reason": "incomplete_controlled_app_feedback_runs"}
                continue
            max_p95 = 0.0
            min_samples = None
            worst_run = None
            cfg_fail = None
            cfg_unverified = None
            for r in rows:
                fb_obj = r.get("feedback_ms")
                if not isinstance(fb_obj, dict) or fb_obj.get("p95") is None:
                    cfg_unverified = f"missing_feedback_p95:{r.get('app')}/{r.get('format')}"
                    break
                if not is_strict_number(fb_obj.get("p95")) or float(fb_obj["p95"]) < 0:
                    raise InvalidInputError("invalid_feedback_p95", f"Controlled apps {cfg} feedback_ms.p95 invalid")
                p95 = float(fb_obj["p95"])
                samples = r.get("samples")
                if samples is None:
                    cfg_unverified = f"missing_samples:{r.get('app')}/{r.get('format')}"
                    break
                if not is_strict_int(samples) or samples < 0:
                    raise InvalidInputError("invalid_feedback_samples", f"Controlled apps {cfg} samples invalid")
                if p95 >= max_p95:
                    max_p95 = p95
                    worst_run = f"{r.get('app')}/{r.get('format')}"
                if min_samples is None or samples < min_samples:
                    min_samples = samples
                if p95 > feedback_limit:
                    cfg_fail = f"feedback_p95_{p95}_exceeds_{feedback_limit}ms:{r.get('app')}/{r.get('format')}"
                    break
                if samples < min_repeats:
                    cfg_fail = f"repeats_{samples}_below_{min_repeats}:{r.get('app')}/{r.get('format')}"
                    break
            if cfg_fail is not None:
                c_status = "failed"
                c_reason = cfg_fail
            elif cfg_unverified is not None:
                c_status = "unverified"
                c_reason = cfg_unverified
            else:
                c_status = "passed"
                c_reason = None
            fb_per_config[cfg] = {
                "status": c_status,
                "passed": c_status == "passed",
                "max_p95_ms": max_p95,
                "worst_run": worst_run,
                "min_repeats": min_samples,
                "limit_ms": feedback_limit,
                "reason": c_reason,
            }
            if c_status != "passed" and fb_first_unmet is None:
                fb_first_unmet = {"config": cfg, "reason": c_reason, "max_p95_ms": max_p95}

    if not fb_per_config:
        fb_status = "unverified"
        fb_first_unmet = {"reason": "missing_interactive_feedback_evidence"}
    elif any(v["status"] == "failed" for v in fb_per_config.values()):
        fb_status = "failed"
    elif any(v["status"] == "unverified" for v in fb_per_config.values()):
        fb_status = "unverified"
    else:
        fb_status = "passed"

    # 2. Continuous scroll & animation visible-content-change frame interval P95 <= 33.3 ms.
    motion_per_config: dict[str, dict[str, Any]] = {}
    motion_first_unmet = None
    motion_raw = perf_data.get("continuous_motion") if isinstance(perf_data, dict) else None
    if motion_raw is None:
        motion_status = "unverified"
        motion_first_unmet = {"reason": "missing_continuous_motion_frame_interval_evidence"}
    else:
        if not isinstance(motion_raw, dict):
            raise InvalidInputError("invalid_continuous_motion", "continuous_motion must be a JSON object")
        for cfg in required_configs:
            row = motion_raw.get(cfg)
            if row is None:
                motion_per_config[cfg] = {
                    "status": "unverified",
                    "passed": False,
                    "reason": "missing_config_motion_evidence",
                }
                if motion_first_unmet is None:
                    motion_first_unmet = {"config": cfg, "reason": "missing_config_motion_evidence"}
                continue
            if not isinstance(row, dict):
                raise InvalidInputError("invalid_motion_row", f"continuous_motion['{cfg}'] must be a JSON object")
            p95 = row.get("frame_interval_p95_ms")
            max_stall = row.get("max_stall_ms")
            no_change = row.get("expected_motion_no_change_intervals")
            reps = row.get("repeats")
            if not is_strict_number(p95) or p95 < 0:
                raise InvalidInputError("invalid_motion_p95", f"continuous_motion['{cfg}'].frame_interval_p95_ms invalid")
            if not is_strict_number(max_stall) or max_stall < 0:
                raise InvalidInputError("invalid_motion_stall", f"continuous_motion['{cfg}'].max_stall_ms invalid")
            if not is_strict_int(no_change) or no_change < 0:
                raise InvalidInputError(
                    "invalid_motion_no_change",
                    f"continuous_motion['{cfg}'].expected_motion_no_change_intervals must be non-negative int",
                )
            if not is_strict_int(reps) or reps < 1:
                raise InvalidInputError("invalid_motion_repeats", f"continuous_motion['{cfg}'].repeats invalid")
            reason = None
            if p95 > motion_limit:
                reason = f"motion_frame_interval_p95_{p95}_exceeds_{motion_limit}ms"
            elif reps < min_repeats:
                reason = f"motion_repeats_{reps}_below_{min_repeats}"
            ok = reason is None
            motion_per_config[cfg] = {
                "status": "passed" if ok else "failed",
                "passed": ok,
                "frame_interval_p95_ms": p95,
                "limit_ms": motion_limit,
                "max_stall_ms": max_stall,
                "expected_motion_no_change_intervals": no_change,
                "repeats": reps,
                "reason": reason,
            }
            if not ok and motion_first_unmet is None:
                motion_first_unmet = {"config": cfg, "reason": reason, "frame_interval_p95_ms": p95}

        if any(v["status"] == "failed" for v in motion_per_config.values()):
            motion_status = "failed"
        elif any(v["status"] == "unverified" for v in motion_per_config.values()):
            motion_status = "unverified"
        else:
            motion_status = "passed"

    # 3. Cold/warm startup & 20->200 row scaling cross-engine comparison (Aster x4 + Blink + WebKit).
    startup_entries: dict[str, dict[str, Any]] = {}
    if isinstance(perf_data, dict) and perf_data.get("startup_scaling") is not None:
        raw_ss = perf_data["startup_scaling"]
        if not isinstance(raw_ss, dict):
            raise InvalidInputError("invalid_startup_scaling", "startup_scaling must be a JSON object")
        for k, v in raw_ss.items():
            if not isinstance(v, dict):
                raise InvalidInputError("invalid_startup_entry", f"startup_scaling['{k}'] must be a JSON object")
            startup_entries[k] = v
    if startup_benches:
        for idx, bench in enumerate(startup_benches):
            if not isinstance(bench, dict):
                raise InvalidInputError("invalid_startup_bench", f"startup_benches[{idx}] must be a JSON object")
            eng = bench.get("engine")
            backend = bench.get("backend")
            plat = bench.get("platform")
            delay = bench.get("delay_ms")
            if delay not in (0, None):
                continue
            if eng == "aster":
                key_plat = "mac" if plat in ("darwin", "macos", "mac") else "linux" if plat == "linux" else str(plat)
                key = f"{key_plat}-{backend}"
            elif eng in ("blink", "webkit"):
                key = eng
            else:
                raise InvalidInputError("invalid_startup_engine", f"Unknown startup bench engine {eng!r}")
            startup_entries[key] = bench

    expected_startup_keys = tuple(required_configs) + ("blink", "webkit")
    startup_checked: dict[str, dict[str, Any]] = {}
    startup_first_unmet = None
    if not startup_entries:
        startup_status = "unverified"
        startup_first_unmet = {"reason": "missing_startup_scaling_benchmark_evidence"}
    else:
        for key in expected_startup_keys:
            row = startup_entries.get(key)
            if row is None:
                startup_checked[key] = {"status": "unverified", "passed": False, "reason": "missing_engine_startup_bench"}
                if startup_first_unmet is None:
                    startup_first_unmet = {"target": key, "reason": "missing_engine_startup_bench"}
                continue
            cases = row.get("cases")
            if not isinstance(cases, dict):
                raise InvalidInputError("invalid_startup_cases", f"Startup bench '{key}' missing 'cases' object")
            missing_c = [c for c in startup_cases if c not in cases]
            if missing_c:
                startup_checked[key] = {
                    "status": "unverified",
                    "passed": False,
                    "missing_cases": missing_c,
                    "reason": f"missing_cases:{','.join(missing_c)}",
                }
                if startup_first_unmet is None:
                    startup_first_unmet = {"target": key, "reason": f"missing_cases:{','.join(missing_c)}"}
                continue
            bad_metric = None
            for cname in startup_cases:
                cobj = cases[cname]
                if not isinstance(cobj, dict):
                    raise InvalidInputError("invalid_startup_case", f"Startup bench '{key}'.cases['{cname}'] must be object")
                for mfield in ("wall_p50_ms", "cpu_p50_ms", "rss_p50_mib"):
                    mval = cobj.get(mfield)
                    if not is_strict_number(mval) or mval < 0:
                        bad_metric = f"{cname}.{mfield}"
                        break
                if bad_metric:
                    break
            if bad_metric:
                startup_checked[key] = {
                    "status": "failed",
                    "passed": False,
                    "reason": f"invalid_or_missing_metric:{bad_metric}",
                }
                if startup_first_unmet is None:
                    startup_first_unmet = {"target": key, "reason": f"invalid_or_missing_metric:{bad_metric}"}
            else:
                startup_checked[key] = {
                    "status": "passed",
                    "passed": True,
                    "scaling_200_vs_20": row.get("scaling_200_vs_20"),
                }

        if any(v["status"] == "failed" for v in startup_checked.values()):
            startup_status = "failed"
        elif any(v["status"] == "unverified" for v in startup_checked.values()):
            startup_status = "unverified"
        else:
            startup_status = "passed"

    sub_statuses = [fb_status, motion_status, startup_status]
    if any(s == "failed" for s in sub_statuses):
        overall_status = "failed"
    elif any(s == "unverified" for s in sub_statuses):
        overall_status = "unverified"
    else:
        overall_status = "passed"

    first_unmet = None
    if fb_status != "passed":
        first_unmet = {"sub_gate": "interactive_feedback_p95_100ms", "status": fb_status, "detail": fb_first_unmet}
    elif motion_status != "passed":
        first_unmet = {"sub_gate": "continuous_motion_p95_33_3ms", "status": motion_status, "detail": motion_first_unmet}
    elif startup_status != "passed":
        first_unmet = {"sub_gate": "startup_scaling_20_to_200", "status": startup_status, "detail": startup_first_unmet}

    return {
        "status": overall_status,
        "passed": overall_status == "passed",
        "sub_gates": {
            "interactive_feedback_p95_100ms": {
                "status": fb_status,
                "passed": fb_status == "passed",
                "limit_ms": feedback_limit,
                "min_repeats": min_repeats,
                "source": fb_source,
                "per_config": fb_per_config,
                "first_unmet": fb_first_unmet,
            },
            "continuous_motion_p95_33_3ms": {
                "status": motion_status,
                "passed": motion_status == "passed",
                "limit_ms": motion_limit,
                "min_repeats": min_repeats,
                "per_config": motion_per_config,
                "first_unmet": motion_first_unmet,
            },
            "startup_scaling_20_to_200": {
                "status": startup_status,
                "passed": startup_status == "passed",
                "targets": startup_checked,
                "first_unmet": startup_first_unmet,
            },
        },
        "integrity_issues": integrity_issues,
        "first_unmet": first_unmet,
    }


def _build_remediation_queue(config_reports: dict[str, dict[str, Any]]) -> list[dict[str, Any]]:
    """Group unmet sites across configs to drive the next engineering repair phase."""
    buckets: dict[tuple[str, str], dict[str, Any]] = {}
    for cfg_id, rep in config_reports.items():
        for site in rep["sites"]:
            if site["verified"]["full_usable"]:
                continue
            reason = site["verified"]["first_unmet_reason"] or "unmet_unknown"
            key = (reason, site["category"])
            b = buckets.get(key)
            if b is None:
                b = {
                    "reason": reason,
                    "category": site["category"],
                    "group": site["group"],
                    "site_config_occurrences": 0,
                    "unique_sites": [],
                    "configs": [],
                    "first_example": {
                        "config": cfg_id,
                        "site": site["site"],
                        "name": site["name"],
                        "blind": site["blind"],
                        "first_unmet_state": site["verified"]["first_unmet_state"],
                    },
                }
                buckets[key] = b
            b["site_config_occurrences"] += 1
            if site["site"] not in b["unique_sites"]:
                b["unique_sites"].append(site["site"])
            if cfg_id not in b["configs"]:
                b["configs"].append(cfg_id)

    ranked = sorted(
        buckets.values(),
        key=lambda item: (-len(item["unique_sites"]), -item["site_config_occurrences"], item["reason"], item["category"]),
    )
    for item in ranked:
        item["unique_site_count"] = len(item["unique_sites"])
    return ranked


def evaluate_release_bundle(
    bundle: dict[str, Any],
    manifest: FrozenManifest,
) -> dict[str, Any]:
    """Evaluate a complete Round 3 release-gate bundle and emit a traceable verdict."""
    if not isinstance(bundle, dict):
        raise InvalidInputError("invalid_bundle", "Release bundle must be a JSON object")

    bundle_origin = bundle.get("data_origin")
    if bundle_origin is not None and bundle_origin not in ALLOWED_DATA_ORIGINS:
        raise InvalidInputError(
            "invalid_data_origin",
            f"Bundle data_origin must be 'measured' or 'synthetic' (got {bundle_origin!r})",
        )

    configs_raw = bundle.get("configs")
    if configs_raw is None:
        configs_list: list[dict[str, Any]] = []
    elif isinstance(configs_raw, list):
        configs_list = configs_raw
    elif isinstance(configs_raw, dict):
        configs_list = []
        for cid, cfg_obj in configs_raw.items():
            if not isinstance(cfg_obj, dict):
                raise InvalidInputError("invalid_config_entry", f"Bundle configs['{cid}'] must be a JSON object")
            merged = dict(cfg_obj)
            merged.setdefault("config", cid)
            configs_list.append(merged)
    else:
        raise InvalidInputError("invalid_configs", "Bundle 'configs' must be a list or object")

    top_integrity: list[dict[str, Any]] = []
    config_reports: dict[str, dict[str, Any]] = {}
    seen_origins: set[str] = set()
    if bundle_origin is not None:
        seen_origins.add(bundle_origin)

    bundle_artifact_root: Path | None = None
    raw_bundle_root = bundle.get("_artifact_root")
    if raw_bundle_root is None:
        raw_bundle_root = bundle.get("artifact_root")
    if raw_bundle_root is not None:
        if isinstance(raw_bundle_root, Path):
            bundle_artifact_root = raw_bundle_root
        elif is_nonempty_str(raw_bundle_root):
            bundle_artifact_root = Path(raw_bundle_root.strip())
        else:
            raise InvalidInputError("invalid_artifact_root", "Bundle artifact_root must be a local directory path")

    # Canonical frozen manifest authenticity check (prevents swapping/editing a manifest copy).
    if not manifest.matches_canonical_frozen:
        top_integrity.append(
            _issue(
                "frozen_manifest_tampered",
                "Supplied dev/blind manifests do not match the canonical frozen manifests in this repository: "
                + "; ".join(manifest.canonical_mismatch_reasons),
                reasons=list(manifest.canonical_mismatch_reasons),
            )
        )

    for idx, cfg_in in enumerate(configs_list):
        if not isinstance(cfg_in, dict):
            raise InvalidInputError("invalid_config_item", f"Bundle configs[{idx}] must be a JSON object")
        cfg_copy = dict(cfg_in)
        if bundle_origin is not None and cfg_copy.get("data_origin") is None:
            cfg_copy["data_origin"] = bundle_origin
        if bundle_artifact_root is not None and cfg_copy.get("_artifact_root") is None and cfg_copy.get("artifact_root") is None:
            cfg_copy["_artifact_root"] = bundle_artifact_root
        rep = evaluate_config_sites(cfg_copy, manifest)
        cid = rep["config"]
        if cid in config_reports:
            top_integrity.append(
                _issue("duplicate_config", f"Duplicate configuration entry for '{cid}'", config=cid)
            )
            continue
        config_reports[cid] = rep
        if rep["data_origin"] in ALLOWED_DATA_ORIGINS:
            seen_origins.add(rep["data_origin"])
        elif rep["data_origin"] == "mixed":
            top_integrity.append(
                _issue("mixed_data_origin", f"Config '{cid}' mixes measured and synthetic data", config=cid)
            )

    if len(seen_origins) > 1:
        top_integrity.append(
            _issue(
                "mixed_data_origin",
                f"Release bundle mixes measured and synthetic data origins: {sorted(seen_origins)}",
                data_origins=sorted(seen_origins),
            )
        )
        resolved_origin = "mixed"
    elif len(seen_origins) == 1:
        resolved_origin = next(iter(seen_origins))
    else:
        resolved_origin = "unspecified"

    missing_required_configs = [c for c in REQUIRED_CONFIGS if c not in config_reports]

    # Cross-config build (runtime_git) consistency check.
    cfg_gits_map: dict[str, set[str]] = {}
    all_config_gits: set[str] = set()
    configs_missing_git: list[str] = []
    for cid, rep in config_reports.items():
        gset = set(rep["provenance"]["runtime_gits"])
        if rep["provenance"].get("config_runtime_git"):
            gset.add(rep["provenance"]["config_runtime_git"])
        cfg_gits_map[cid] = gset
        if not gset:
            configs_missing_git.append(cid)
        all_config_gits.update(gset)

    build_consistency_issues: list[dict[str, Any]] = []
    if len(all_config_gits) > 1:
        err = _issue(
            "cross_config_build_mismatch",
            f"Desktop configurations do not share a single runtime_git build: {sorted(all_config_gits)}",
            runtime_gits_by_config={c: sorted(g) for c, g in cfg_gits_map.items()},
        )
        top_integrity.append(err)
        build_consistency_issues.append(err)

    # Check companion runtime_git consistency if companion declares a build hash.
    companion_gits: dict[str, str] = {}
    apps_raw = bundle.get("controlled_apps")
    if isinstance(apps_raw, dict) and isinstance(apps_raw.get("environment"), dict):
        ag = apps_raw["environment"].get("runtime_git")
        if is_nonempty_str(ag):
            companion_gits["controlled_apps"] = ag.strip()
    perf_raw = bundle.get("performance")
    if isinstance(perf_raw, dict) and is_nonempty_str(perf_raw.get("runtime_git")):
        companion_gits["performance"] = perf_raw["runtime_git"].strip()
    if is_nonempty_str(bundle.get("visual_effects_runtime_git")):
        companion_gits["visual_effects"] = str(bundle["visual_effects_runtime_git"]).strip()

    if len(all_config_gits) == 1:
        cfg_git_ref = next(iter(all_config_gits))
        for comp_name, comp_git in companion_gits.items():
            if not _git_refs_compatible(cfg_git_ref, comp_git):
                err = _issue(
                    "companion_build_mismatch",
                    f"Companion '{comp_name}' runtime_git '{comp_git}' disagrees with desktop configs runtime_git '{cfg_git_ref}'",
                    companion=comp_name,
                    expected=cfg_git_ref,
                    actual=comp_git,
                )
                top_integrity.append(err)
                build_consistency_issues.append(err)

    if build_consistency_issues:
        build_consistency_status = "integrity_violation"
    elif missing_required_configs or configs_missing_git or not all_config_gits:
        build_consistency_status = "unverified"
    else:
        build_consistency_status = "passed"

    # Cross-config artifact scoping & reuse checks (and strip bulky inventory from final JSON).
    all_artifact_records: list[dict[str, Any]] = []
    for cid, rep in config_reports.items():
        inv = rep.pop("artifact_inventory", [])
        if isinstance(inv, list):
            all_artifact_records.extend(inv)

    cross_art_issues = _check_cross_config_artifact_reuse(all_artifact_records)
    top_integrity.extend(cross_art_issues)

    # Aggregate artifact verification metrics across all configs.
    art_total = sum(rep["artifact_verification"]["total_references"] for rep in config_reports.values())
    art_disk_verified = sum(rep["artifact_verification"]["disk_verified_count"] for rep in config_reports.values())
    art_missing_files = sum(rep["artifact_verification"]["missing_files_count"] for rep in config_reports.values())
    art_in_memory = sum(rep["artifact_verification"]["in_memory_unverified_count"] for rep in config_reports.values())
    art_unverified_synth = sum(rep["artifact_verification"]["unverified_synthetic_count"] for rep in config_reports.values())
    art_integrity_errs = sum(rep["artifact_verification"]["integrity_error_count"] for rep in config_reports.values())
    art_reuse_errs = (
        sum(rep["artifact_verification"]["reuse_violation_count"] for rep in config_reports.values())
        + len(cross_art_issues)
    )
    art_shared_valid = sum(rep["artifact_verification"]["shared_container_valid_count"] for rep in config_reports.values())

    if art_integrity_errs > 0 or art_reuse_errs > 0:
        art_gate_status = "integrity_violation"
    elif resolved_origin == "measured":
        all_cfgs_art_ok = (
            bool(config_reports)
            and not missing_required_configs
            and all(rep["artifact_verification"]["status"] == "passed" for rep in config_reports.values())
        )
        art_gate_status = (
            "passed"
            if (all_cfgs_art_ok and art_total > 0 and art_missing_files == 0 and art_in_memory == 0)
            else "unverified"
        )
    elif resolved_origin == "synthetic":
        art_gate_status = (
            "passed"
            if (not missing_required_configs and art_total > 0 and art_disk_verified == art_total)
            else "unverified_synthetic"
        )
    else:
        art_gate_status = "unverified"

    # Manifest authenticity gate status.
    missing_corpus_sha_cfgs = [
        cid for cid, rep in config_reports.items() if rep["provenance"].get("missing_corpus_sha_docs")
    ]
    if not manifest.matches_canonical_frozen:
        manifest_auth_status = "integrity_violation"
    elif resolved_origin == "measured" and missing_corpus_sha_cfgs:
        manifest_auth_status = "unverified"
    else:
        manifest_auth_status = "passed"

    # Companion gates (evaluated against all 4 required desktop configs; missing => unverified).
    effects_gate = evaluate_visual_effects(
        bundle.get("visual_effects"),
        bundle.get("visual_effects_calibration"),
        required_configs=REQUIRED_CONFIGS,
    )
    apps_gate = evaluate_controlled_apps(
        bundle.get("controlled_apps"),
        required_configs=REQUIRED_CONFIGS,
    )
    perf_gate = evaluate_performance(
        bundle.get("performance"),
        controlled_apps_data=bundle.get("controlled_apps"),
        startup_benches=bundle.get("startup_benches"),
        required_configs=REQUIRED_CONFIGS,
    )

    # Aggregate integrity issues across configs and companion gates.
    all_integrity_issues: list[dict[str, Any]] = list(top_integrity)
    for cid, rep in config_reports.items():
        for iss in rep["integrity"]["issues"]:
            tagged = dict(iss)
            tagged.setdefault("config", cid)
            all_integrity_issues.append(tagged)
    for gate_name, gate_obj in (
        ("visual_effects", effects_gate),
        ("controlled_apps", apps_gate),
        ("performance", perf_gate),
    ):
        for iss in gate_obj.get("integrity_issues", []):
            tagged = dict(iss)
            tagged.setdefault("gate", gate_name)
            all_integrity_issues.append(tagged)

    # Aggregate per-gate summary across the 4 required desktop configs.
    total_crashes = sum(rep["stability_gate"]["crashes"] for rep in config_reports.values()) + apps_gate.get("crashes", 0)
    total_hangs = sum(rep["stability_gate"]["hangs"] for rep in config_reports.values()) + apps_gate.get("hangs", 0)
    if total_crashes > 0 or total_hangs > 0:
        overall_stability_status = "failed"
    elif missing_required_configs or any(
        rep["stability_gate"]["status"] != "passed" for rep in config_reports.values()
    ):
        overall_stability_status = "unverified"
    else:
        overall_stability_status = "passed"

    report_gate_all = _aggregate_config_gate_status(config_reports, "report_gate", missing_required_configs, bool(all_integrity_issues))
    plan_gate_all = _aggregate_config_gate_status(config_reports, "plan_stratified_gate", missing_required_configs, bool(all_integrity_issues))
    blind_disc_all = _aggregate_blind_discipline_status(config_reports, missing_required_configs)

    gate_matrix = {
        "integrity_gate": {
            "status": "passed" if not all_integrity_issues else "integrity_violation",
            "passed": not all_integrity_issues,
            "issue_count": len(all_integrity_issues),
        },
        "manifest_authenticity_gate": {
            "status": manifest_auth_status,
            "passed": manifest_auth_status == "passed",
            "matches_canonical_frozen": manifest.matches_canonical_frozen,
            "missing_corpus_sha_configs": missing_corpus_sha_cfgs,
        },
        "build_consistency_gate": {
            "status": build_consistency_status,
            "passed": build_consistency_status == "passed",
            "runtime_gits": sorted(all_config_gits),
            "configs_missing_runtime_git": configs_missing_git,
            "companion_runtime_gits": companion_gits,
        },
        "artifact_verification_gate": {
            "status": art_gate_status,
            "passed": art_gate_status == "passed",
            "total_references": art_total,
            "disk_verified_count": art_disk_verified,
            "missing_files_count": art_missing_files,
            "in_memory_unverified_count": art_in_memory,
            "unverified_synthetic_count": art_unverified_synth,
            "integrity_error_count": art_integrity_errs,
            "reuse_violation_count": art_reuse_errs,
            "shared_container_valid_count": art_shared_valid,
        },
        "blind_discipline_gate": {
            "status": blind_disc_all,
            "passed": blind_disc_all == "passed",
        },
        "stability_gate": {
            "status": overall_stability_status,
            "passed": overall_stability_status == "passed",
            "total_crashes": total_crashes,
            "total_hangs": total_hangs,
        },
        "report_overall_and_blind_gate": {
            "source": REPORT_THRESHOLDS["source"],
            "status": report_gate_all,
            "passed": report_gate_all == "passed",
            "per_config": {
                c: (config_reports[c]["report_gate"]["status"] if c in config_reports else "unverified")
                for c in REQUIRED_CONFIGS
            },
        },
        "plan_stratified_gate": {
            "source": PLAN_STRATIFIED_THRESHOLDS["source"],
            "status": plan_gate_all,
            "passed": plan_gate_all == "passed",
            "per_config": {
                c: (config_reports[c]["plan_stratified_gate"]["status"] if c in config_reports else "unverified")
                for c in REQUIRED_CONFIGS
            },
        },
        "visual_effects_40_gate": {
            "status": effects_gate["status"],
            "passed": effects_gate["passed"],
        },
        "controlled_apps_6_gate": {
            "status": apps_gate["status"],
            "passed": apps_gate["passed"],
        },
        "performance_gate": {
            "status": perf_gate["status"],
            "passed": perf_gate["passed"],
        },
    }

    # Determine final verdict & discriminative exit code (strict precedence).
    has_hard_failure = (
        overall_stability_status == "failed"
        or report_gate_all == "failed"
        or plan_gate_all == "failed"
        or effects_gate["status"] == "failed"
        or apps_gate["status"] == "failed"
        or perf_gate["status"] == "failed"
    )
    has_unverified = (
        bool(missing_required_configs)
        or resolved_origin == "unspecified"
        or manifest_auth_status == "unverified"
        or build_consistency_status == "unverified"
        or art_gate_status == "unverified"
        or overall_stability_status == "unverified"
        or blind_disc_all == "unverified"
        or report_gate_all in ("insufficient_evidence", "unverified")
        or plan_gate_all in ("insufficient_evidence", "unverified")
        or effects_gate["status"] == "unverified"
        or apps_gate["status"] == "unverified"
        or perf_gate["status"] == "unverified"
    )

    if all_integrity_issues or blind_disc_all == "violated":
        verdict = "INTEGRITY_VIOLATION"
        exit_code = EXIT_INTEGRITY_VIOLATION
        real_release_eligible = False
    elif has_hard_failure:
        verdict = "GATE_FAILED"
        exit_code = EXIT_GATE_FAILED
        real_release_eligible = False
    elif has_unverified:
        verdict = "INSUFFICIENT_EVIDENCE"
        exit_code = EXIT_INSUFFICIENT_EVIDENCE
        real_release_eligible = False
    elif resolved_origin == "synthetic":
        verdict = "SYNTHETIC_ALL_GATES_MET"
        exit_code = EXIT_SYNTHETIC_ALL_GATES_MET
        real_release_eligible = False
    else:
        verdict = "RELEASE_PASS"
        exit_code = EXIT_RELEASE_PASS
        real_release_eligible = True

    first_unmet_overall = _locate_first_unmet_overall(
        all_integrity_issues,
        missing_required_configs,
        config_reports,
        effects_gate,
        apps_gate,
        perf_gate,
        resolved_origin,
        manifest_auth_status=manifest_auth_status,
        build_consistency_status=build_consistency_status,
        art_gate_status=art_gate_status,
    )

    return {
        "schema_version": SCHEMA_VERSION,
        "data_origin": resolved_origin,
        "is_synthetic": resolved_origin == "synthetic",
        "real_release_eligible": real_release_eligible,
        "verdict": verdict,
        "exit_code": exit_code,
        "evaluation_scope": {
            "offline_verified": [
                "canonical_frozen_manifest_authenticity",
                "local_artifact_existence_confinement_non_empty_and_sha256",
                "artifact_scoping_and_anti_reuse_across_sites_states_and_configs",
                "single_run_and_cross_config_runtime_git_consistency",
                "dual_profile_numerical_thresholds_with_frozen_denominators",
                "companion_gate_thresholds_and_anti_gaming_invariants",
            ],
            "not_judged_offline": [
                "perceptual_visual_quality_inside_opaque_image_pixels",
                "live_upstream_website_content_parity_at_capture_time",
                "out_of_band_human_compliance_with_blind_discipline_declarations",
                "mcu_or_rtos_target_runtime_readiness",
            ],
        },
        "frozen_manifest": {
            "dev_file": manifest.dev_label,
            "blind_file": manifest.blind_label,
            "dev_count": len(manifest.dev_sites),
            "blind_count": len(manifest.blind_sites),
            "total_count": len(manifest.all_sites),
            "dev_sha256": manifest.dev_sha256,
            "blind_sha256": manifest.blind_sha256,
            "combined_sha256": manifest.combined_sha256,
            "matches_canonical_frozen": manifest.matches_canonical_frozen,
            "canonical_mismatch_reasons": list(manifest.canonical_mismatch_reasons),
        },
        "thresholds": {
            "report_overall_and_blind": dict(REPORT_THRESHOLDS),
            "plan_stratified": dict(PLAN_STRATIFIED_THRESHOLDS),
            "companions": {
                k: (list(v) if isinstance(v, tuple) else v)
                for k, v in COMPANION_THRESHOLDS.items()
            },
        },
        "required_configs": list(REQUIRED_CONFIGS),
        "present_configs": list(config_reports.keys()),
        "missing_required_configs": missing_required_configs,
        "gate_matrix": gate_matrix,
        "first_unmet": first_unmet_overall,
        "integrity_issues": all_integrity_issues,
        "configs": config_reports,
        "companions": {
            "visual_effects": effects_gate,
            "controlled_apps": apps_gate,
            "performance": perf_gate,
        },
        "remediation_queue": _build_remediation_queue(config_reports),
    }


def _aggregate_config_gate_status(
    config_reports: dict[str, dict[str, Any]],
    gate_key: str,
    missing_required_configs: list[str],
    has_integrity: bool,
) -> str:
    if has_integrity:
        return "integrity_violation"
    statuses = [rep[gate_key]["status"] for rep in config_reports.values()]
    if any(s == "failed" for s in statuses):
        return "failed"
    if missing_required_configs or not statuses or any(s in ("insufficient_evidence", "unverified") for s in statuses):
        return "insufficient_evidence"
    return "passed"


def _aggregate_blind_discipline_status(
    config_reports: dict[str, dict[str, Any]],
    missing_required_configs: list[str],
) -> str:
    statuses = [rep["blind_discipline"]["status"] for rep in config_reports.values()]
    if any(s == "violated" for s in statuses):
        return "violated"
    if missing_required_configs or not statuses or any(s != "passed" for s in statuses):
        return "unverified"
    return "passed"


def _git_refs_compatible(a: str, b: str) -> bool:
    la, lb = a.strip().lower(), b.strip().lower()
    if la == lb:
        return True
    hex_chars = frozenset("0123456789abcdef")
    if len(la) >= 7 and len(lb) >= 7 and set(la) <= hex_chars and set(lb) <= hex_chars:
        return la.startswith(lb) or lb.startswith(la)
    return False


def _check_cross_config_artifact_reuse(records: list[dict[str, Any]]) -> list[dict[str, Any]]:
    """Detect cross-config path reuse, cross-site sha256 reuse, and wholesale artifact cloning."""
    issues: list[dict[str, Any]] = []
    if not records:
        return issues

    # 1. Cross-config path reuse: two configs must never share the same artifact file path.
    by_path: dict[str, list[dict[str, Any]]] = defaultdict(list)
    by_sha_sites: dict[str, set[str]] = defaultdict(set)
    by_meta_sha_cfgs: dict[str, set[str]] = defaultdict(set)
    non_container_by_cfg: dict[str, dict[tuple[str, str], str]] = defaultdict(dict)

    for r in records:
        pkey = r["resolved_path"] or r["path"]
        by_path[pkey].append(r)
        by_sha_sites[r["sha256"]].add(r["site"])
        if r["kind"] in CROSS_CONFIG_UNIQUE_METADATA_KINDS:
            by_meta_sha_cfgs[r["sha256"]].add(r["config"])
        if r["kind"] not in SHARED_CONTAINER_ARTIFACT_KINDS:
            non_container_by_cfg[r["config"]][(r["site"], r["scope"])] = r["sha256"]

    for pkey, grp in by_path.items():
        cfgs = sorted({r["config"] for r in grp})
        if len(cfgs) > 1:
            issues.append(
                _issue(
                    "artifact_cross_config_path_reuse",
                    f"Artifact file '{grp[0]['path']}' is reused across multiple desktop configs ({', '.join(cfgs)})",
                    path=grp[0]["path"],
                    configs=cfgs,
                )
            )
            if len(issues) >= 25:
                return issues

    # 2. Cross-site sha256 reuse across configs.
    for sha_val, sites in by_sha_sites.items():
        if len(sites) > 1:
            # Only add cross-config record if not already identical single-config issue; check config span.
            cfgs = sorted({r["config"] for r in records if r["sha256"] == sha_val})
            if len(cfgs) > 1:
                issues.append(
                    _issue(
                        "artifact_cross_site_reuse",
                        f"Artifact sha256 '{sha_val[:12]}...' is reused across unrelated sites ({', '.join(sorted(sites)[:5])}) and configs ({', '.join(cfgs)})",
                        sha256=sha_val,
                        sites=sorted(sites)[:10],
                        configs=cfgs,
                    )
                )
                if len(issues) >= 25:
                    return issues

    # 3. Cross-config metadata/trace sha256 reuse (logs/traces/diffs carry config provenance).
    for sha_val, cfgs in by_meta_sha_cfgs.items():
        if len(cfgs) > 1:
            issues.append(
                _issue(
                    "artifact_cross_config_metadata_reuse",
                    f"Trace/metadata artifact sha256 '{sha_val[:12]}...' is duplicated across configs ({', '.join(sorted(cfgs))})",
                    sha256=sha_val,
                    configs=sorted(cfgs),
                )
            )
            if len(issues) >= 25:
                return issues

    # 4. Wholesale screenshot cloning across two configs (>=10 sites, 100% identical hashes).
    cfg_names = sorted(non_container_by_cfg)
    for idx_a in range(len(cfg_names)):
        for idx_b in range(idx_a + 1, len(cfg_names)):
            ca, cb = cfg_names[idx_a], cfg_names[idx_b]
            ma, mb = non_container_by_cfg[ca], non_container_by_cfg[cb]
            shared_keys = set(ma) & set(mb)
            shared_sites = {site for site, _ in shared_keys}
            if len(shared_sites) >= 10 and all(ma[k] == mb[k] for k in shared_keys):
                issues.append(
                    _issue(
                        "artifact_cross_config_wholesale_clone",
                        f"Configs '{ca}' and '{cb}' have 100% identical snapshot hashes across all {len(shared_sites)} shared sites",
                        configs=[ca, cb],
                        shared_site_count=len(shared_sites),
                    )
                )

    return issues


def _locate_first_unmet_overall(
    integrity_issues: list[dict[str, Any]],
    missing_configs: list[str],
    config_reports: dict[str, dict[str, Any]],
    effects_gate: dict[str, Any],
    apps_gate: dict[str, Any],
    perf_gate: dict[str, Any],
    data_origin: str,
    *,
    manifest_auth_status: str = "passed",
    build_consistency_status: str = "passed",
    art_gate_status: str = "passed",
) -> dict[str, Any] | None:
    if integrity_issues:
        return {"scope": "integrity", "issue": integrity_issues[0]}
    if manifest_auth_status != "passed":
        return {"scope": "manifest_authenticity", "status": manifest_auth_status}
    if build_consistency_status != "passed":
        return {"scope": "build_consistency", "status": build_consistency_status}
    if art_gate_status == "unverified":
        return {"scope": "artifact_verification", "status": art_gate_status}
    for cfg in REQUIRED_CONFIGS:
        if cfg in config_reports and config_reports[cfg]["first_unmet"] is not None:
            return {"scope": "config", "config": cfg, "detail": config_reports[cfg]["first_unmet"]}
    for cfg, rep in config_reports.items():
        if cfg not in REQUIRED_CONFIGS and rep["first_unmet"] is not None:
            return {"scope": "config", "config": cfg, "detail": rep["first_unmet"]}
    if missing_configs:
        return {"scope": "missing_required_configs", "missing": missing_configs}
    if not effects_gate["passed"]:
        return {"scope": "visual_effects", "status": effects_gate["status"], "detail": effects_gate["first_unmet"]}
    if not apps_gate["passed"]:
        return {"scope": "controlled_apps", "status": apps_gate["status"], "detail": apps_gate["first_unmet"]}
    if not perf_gate["passed"]:
        return {"scope": "performance", "status": perf_gate["status"], "detail": perf_gate["first_unmet"]}
    if data_origin != "measured":
        return {"scope": "data_origin", "data_origin": data_origin, "reason": "real_measured_data_required_for_release_pass"}
    return None
