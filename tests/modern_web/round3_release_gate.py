#!/usr/bin/env python3
# Aster | Round 3 100-site offline release-gate CLI | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Offline, deterministic release-gate verifier for Aster Round 3 (80 dev + 20 blind) outputs.

Reads frozen Round 3 manifests, existing round3_entry/round3_tasks outputs, verifiable
per-site/per-state evidence JSON (evidence/v1), and companion gate artifacts (40 visual effects,
6 controlled apps, performance benchmarks) without executing input content or accessing any network.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys
from typing import Any

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

from release_gate import (  # noqa: E402
    BUNDLE_SCHEMA_VERSION,
    CANONICAL_BLIND_MANIFEST,
    CANONICAL_DEV_MANIFEST,
    EXIT_INVALID_INPUT,
    SCHEMA_VERSION,
    InvalidInputError,
    evaluate_release_bundle,
    load_frozen_manifests,
    load_json_strict,
    render_summary_text,
)
from release_gate.schema import _URL_SCHEME_RE, validate_relative_artifact_path  # noqa: E402

DEFAULT_DEV_MANIFEST = HERE / "round3_dev_sites.json"
DEFAULT_BLIND_MANIFEST = HERE / "round3_blind_sites.json"

_FILE_OR_INLINE_CONFIG_KEYS = (
    "dev_tasks",
    "blind_tasks",
    "tasks",
    "dev_tasks_summary",
    "blind_tasks_summary",
    "tasks_summary",
    "dev_entries",
    "blind_entries",
    "entries",
    "dev_entries_summary",
    "blind_entries_summary",
    "entries_summary",
    "dev_evidence",
    "blind_evidence",
    "evidence",
)


_EVIDENCE_CONFIG_KEYS = ("dev_evidence", "blind_evidence", "evidence")


def _resolve_confined_subpath(raw_rel: Any, base_dir: Path, *, label: str) -> Path:
    """Resolve a JSON-declared relative path strictly within base_dir (no URL/absolute/'..')."""
    if not isinstance(raw_rel, str) or not raw_rel.strip():
        raise InvalidInputError("invalid_relative_path", f"{label} must be a non-empty relative path string")
    if raw_rel.strip() in (".", "./"):
        return base_dir.resolve()
    ok, norm_or_err = validate_relative_artifact_path(raw_rel)
    if not ok:
        raise InvalidInputError(
            "unsafe_relative_path",
            f"{label} must stay within {base_dir.name} ({norm_or_err})",
            detail={"path": raw_rel, "reason": norm_or_err},
        )
    base_res = base_dir.resolve()
    target = (base_res / Path(norm_or_err)).resolve()
    try:
        inside = target.is_relative_to(base_res)
    except AttributeError:
        inside = str(target).startswith(str(base_res) + "/") or target == base_res
    if not inside:
        raise InvalidInputError(
            "unsafe_relative_path",
            f"{label} escapes base directory '{base_dir.name}'",
            detail={"path": raw_rel},
        )
    return target


def _attach_evidence_artifact_root(
    doc: Any,
    *,
    default_root: Path,
    base_dir: Path,
    cli_artifact_root: Path | None,
    protected_paths: set[Path],
) -> Any:
    """Attach local artifact_root to an evidence/v1 dict and register its artifact paths as read-protected."""
    if not isinstance(doc, dict):
        return doc
    enriched = dict(doc)
    if cli_artifact_root is not None:
        eff_root = cli_artifact_root.resolve()
    elif "artifact_root" in doc and doc["artifact_root"] is not None:
        eff_root = _resolve_confined_subpath(doc["artifact_root"], base_dir, label="evidence.artifact_root")
    else:
        eff_root = default_root.resolve()
    enriched["_artifact_root"] = eff_root
    _collect_evidence_artifact_paths(enriched, eff_root, protected_paths)
    return enriched


def _collect_evidence_artifact_paths(doc: dict[str, Any], art_root: Path, protected_paths: set[Path]) -> None:
    """Register every referenced local artifact path inside doc as read-only protected against overwrite."""
    sites = doc.get("sites")
    if not isinstance(sites, list):
        return
    root_res = art_root.resolve()
    for site in sites:
        if not isinstance(site, dict):
            continue
        containers: list[Any] = []
        for pkey in ("content", "visual"):
            pobj = site.get(pkey)
            if isinstance(pobj, dict):
                containers.append(pobj.get("artifacts"))
        rstates = site.get("required_states")
        if isinstance(rstates, list):
            for st in rstates:
                if isinstance(st, dict):
                    containers.append(st.get("artifacts"))
        for arts in containers:
            if not isinstance(arts, list):
                continue
            for art in arts:
                if not isinstance(art, dict):
                    continue
                ref = art.get("path") if "path" in art else art.get("ref")
                ok, norm = validate_relative_artifact_path(ref)
                if not ok:
                    continue
                candidate = (root_res / Path(norm)).resolve()
                try:
                    inside = candidate.is_relative_to(root_res)
                except AttributeError:
                    inside = str(candidate).startswith(str(root_res) + "/") or candidate == root_res
                if inside:
                    protected_paths.add(candidate)


def _resolve_maybe_file(
    value: Any,
    base_dir: Path,
    *,
    protected_paths: set[Path],
    is_evidence: bool = False,
    bundle_artifact_root: Path | None = None,
    cli_artifact_root: Path | None = None,
) -> Any:
    """Resolve a JSON file path relative to base_dir, or pass through inline JSON objects/arrays."""
    if value is None:
        return None
    if isinstance(value, str):
        if _URL_SCHEME_RE.match(value.strip()):
            raise InvalidInputError(
                "unsafe_bundle_url",
                f"Bundle file reference must be a local file path, not a URL ({value!r})",
            )
        p = Path(value)
        if not p.is_absolute():
            p = base_dir / p
        p_res = p.resolve()
        protected_paths.add(p_res)
        loaded = load_json_strict(p_res)
        if is_evidence:
            doc_base = p_res.parent
            default_root = bundle_artifact_root if bundle_artifact_root is not None else doc_base
            return _attach_evidence_artifact_root(
                loaded,
                default_root=default_root,
                base_dir=doc_base,
                cli_artifact_root=cli_artifact_root,
                protected_paths=protected_paths,
            )
        return loaded
    if isinstance(value, list) and value and all(isinstance(item, str) for item in value):
        resolved: list[Any] = []
        for item in value:
            if _URL_SCHEME_RE.match(item.strip()):
                raise InvalidInputError(
                    "unsafe_bundle_url",
                    f"Bundle file reference must be a local file path, not a URL ({item!r})",
                )
            p = Path(item)
            if not p.is_absolute():
                p = base_dir / p
            p_res = p.resolve()
            protected_paths.add(p_res)
            loaded = load_json_strict(p_res)
            if is_evidence:
                doc_base = p_res.parent
                default_root = bundle_artifact_root if bundle_artifact_root is not None else doc_base
                loaded = _attach_evidence_artifact_root(
                    loaded,
                    default_root=default_root,
                    base_dir=doc_base,
                    cli_artifact_root=cli_artifact_root,
                    protected_paths=protected_paths,
                )
            resolved.append(loaded)
        return resolved
    if is_evidence:
        default_root = bundle_artifact_root if bundle_artifact_root is not None else base_dir
        if isinstance(value, list):
            return [
                _attach_evidence_artifact_root(
                    item,
                    default_root=default_root,
                    base_dir=base_dir,
                    cli_artifact_root=cli_artifact_root,
                    protected_paths=protected_paths,
                )
                for item in value
            ]
        return _attach_evidence_artifact_root(
            value,
            default_root=default_root,
            base_dir=base_dir,
            cli_artifact_root=cli_artifact_root,
            protected_paths=protected_paths,
        )
    return value


def _load_bundle_file(
    bundle_path: Path,
    *,
    cli_artifact_root: Path | None,
    protected_paths: set[Path],
) -> dict[str, Any]:
    bundle_res = bundle_path.resolve()
    protected_paths.add(bundle_res)
    raw = load_json_strict(bundle_res)
    if not isinstance(raw, dict):
        raise InvalidInputError("invalid_bundle_root", "Bundle file root must be a JSON object", path=str(bundle_path))
    sv = raw.get("schema_version")
    if sv is not None and sv != BUNDLE_SCHEMA_VERSION:
        raise InvalidInputError(
            "invalid_bundle_schema",
            f"Bundle schema_version must be '{BUNDLE_SCHEMA_VERSION}' (got {sv!r})",
            path=str(bundle_path),
        )
    base_dir = bundle_res.parent
    bundle_art_root: Path | None = None
    if cli_artifact_root is not None:
        bundle_art_root = cli_artifact_root.resolve()
    elif "artifact_root" in raw and raw["artifact_root"] is not None:
        bundle_art_root = _resolve_confined_subpath(raw["artifact_root"], base_dir, label="bundle.artifact_root")

    resolved: dict[str, Any] = dict(raw)
    if bundle_art_root is not None:
        resolved["_artifact_root"] = bundle_art_root

    configs_raw = raw.get("configs")
    if isinstance(configs_raw, list):
        resolved_cfgs: list[Any] = []
        for item in configs_raw:
            if not isinstance(item, dict):
                resolved_cfgs.append(item)
                continue
            cfg_copy = dict(item)
            cfg_art_root = bundle_art_root
            if cli_artifact_root is None and "artifact_root" in cfg_copy and cfg_copy["artifact_root"] is not None:
                cfg_art_root = _resolve_confined_subpath(cfg_copy["artifact_root"], base_dir, label="config.artifact_root")
            if cfg_art_root is not None:
                cfg_copy["_artifact_root"] = cfg_art_root
            for key in _FILE_OR_INLINE_CONFIG_KEYS:
                if key in cfg_copy:
                    cfg_copy[key] = _resolve_maybe_file(
                        cfg_copy[key],
                        base_dir,
                        protected_paths=protected_paths,
                        is_evidence=key in _EVIDENCE_CONFIG_KEYS,
                        bundle_artifact_root=cfg_art_root,
                        cli_artifact_root=cli_artifact_root,
                    )
            resolved_cfgs.append(cfg_copy)
        resolved["configs"] = resolved_cfgs
    elif isinstance(configs_raw, dict):
        resolved_map: dict[str, Any] = {}
        for cid, item in configs_raw.items():
            if not isinstance(item, dict):
                resolved_map[cid] = item
                continue
            cfg_copy = dict(item)
            cfg_art_root = bundle_art_root
            if cli_artifact_root is None and "artifact_root" in cfg_copy and cfg_copy["artifact_root"] is not None:
                cfg_art_root = _resolve_confined_subpath(cfg_copy["artifact_root"], base_dir, label=f"configs.{cid}.artifact_root")
            if cfg_art_root is not None:
                cfg_copy["_artifact_root"] = cfg_art_root
            for key in _FILE_OR_INLINE_CONFIG_KEYS:
                if key in cfg_copy:
                    cfg_copy[key] = _resolve_maybe_file(
                        cfg_copy[key],
                        base_dir,
                        protected_paths=protected_paths,
                        is_evidence=key in _EVIDENCE_CONFIG_KEYS,
                        bundle_artifact_root=cfg_art_root,
                        cli_artifact_root=cli_artifact_root,
                    )
            resolved_map[cid] = cfg_copy
        resolved["configs"] = resolved_map

    for comp_key in ("visual_effects", "visual_effects_calibration", "controlled_apps", "performance", "startup_benches"):
        if comp_key in raw:
            resolved[comp_key] = _resolve_maybe_file(raw[comp_key], base_dir, protected_paths=protected_paths)

    return resolved


def _collect_initial_protected_paths(args: argparse.Namespace) -> set[Path]:
    """Collect all CLI-supplied input paths and canonical repo manifests before reading or writing."""
    protected: set[Path] = {
        CANONICAL_DEV_MANIFEST.resolve(),
        CANONICAL_BLIND_MANIFEST.resolve(),
    }
    single_file_attrs = (
        "dev_manifest",
        "blind_manifest",
        "bundle",
        "dev_tasks",
        "blind_tasks",
        "tasks",
        "dev_tasks_summary",
        "blind_tasks_summary",
        "tasks_summary",
        "dev_entries",
        "blind_entries",
        "entries",
        "dev_entries_summary",
        "blind_entries_summary",
        "entries_summary",
        "dev_evidence",
        "blind_evidence",
        "effects",
        "effects_calibration",
        "controlled_apps",
        "performance",
    )
    for attr in single_file_attrs:
        p = getattr(args, attr, None)
        if isinstance(p, Path):
            protected.add(p.resolve())
    for list_attr in ("evidence", "startup_bench"):
        items = getattr(args, list_attr, None)
        if items:
            for p in items:
                if isinstance(p, Path):
                    protected.add(p.resolve())
    return protected


def _is_safe_output_path(target: Path | None, other: Path | None, protected_paths: set[Path]) -> bool:
    if target is None:
        return False
    t_res = target.resolve()
    if other is not None and t_res == other.resolve():
        return False
    if target.exists() and target.is_dir():
        return False
    if t_res in protected_paths:
        return False
    return True


def _validate_output_paths(args: argparse.Namespace, protected_paths: set[Path]) -> None:
    """Reject colliding outputs, directory outputs, or outputs targeting any input/evidence/artifact file."""
    j_out: Path | None = args.json_out
    s_out: Path | None = args.summary_out
    if j_out is not None and s_out is not None and j_out.resolve() == s_out.resolve():
        raise InvalidInputError(
            "output_path_collision",
            f"--json-out and --summary-out must not resolve to the same path ({j_out.name})",
            path=str(j_out),
        )
    for flag_name, out_p in (("--json-out", j_out), ("--summary-out", s_out)):
        if out_p is None:
            continue
        if out_p.exists() and out_p.is_dir():
            raise InvalidInputError(
                "output_path_is_directory",
                f"{flag_name} points to an existing directory ({out_p.name})",
                path=str(out_p),
            )
        if out_p.resolve() in protected_paths:
            raise InvalidInputError(
                "output_overwrites_input",
                f"{flag_name} refuses to overwrite read-only input/manifest/artifact file ({out_p.name})",
                path=str(out_p),
            )


def _build_bundle_from_args(args: argparse.Namespace, protected_paths: set[Path]) -> dict[str, Any]:
    cli_art_root: Path | None = None
    if args.artifact_root is not None:
        if not args.artifact_root.exists() or not args.artifact_root.is_dir():
            raise InvalidInputError(
                "invalid_artifact_root",
                f"--artifact-root must be an existing directory ({args.artifact_root.name})",
                path=str(args.artifact_root),
            )
        cli_art_root = args.artifact_root.resolve()

    if args.bundle is not None:
        bundle = _load_bundle_file(args.bundle, cli_artifact_root=cli_art_root, protected_paths=protected_paths)
    else:
        bundle = {"configs": []}
        if cli_art_root is not None:
            bundle["_artifact_root"] = cli_art_root

    if args.data_origin is not None:
        existing_origin = bundle.get("data_origin")
        if existing_origin is not None and existing_origin != args.data_origin:
            raise InvalidInputError(
                "conflicting_data_origin_flag",
                f"--data-origin '{args.data_origin}' conflicts with bundle data_origin '{existing_origin}'",
            )
        bundle["data_origin"] = args.data_origin

    has_direct_cfg_inputs = any(
        getattr(args, attr) is not None
        for attr in (
            "dev_tasks",
            "blind_tasks",
            "tasks",
            "dev_tasks_summary",
            "blind_tasks_summary",
            "tasks_summary",
            "dev_entries",
            "blind_entries",
            "entries",
            "dev_entries_summary",
            "blind_entries_summary",
            "entries_summary",
            "dev_evidence",
            "blind_evidence",
        )
    ) or bool(args.evidence)

    if args.config is not None or has_direct_cfg_inputs:
        if args.config is None:
            raise InvalidInputError(
                "missing_config_flag",
                "Direct site input flags require --config <config-id> (e.g. --config mac-cairo)",
            )
        cfg_obj: dict[str, Any] = {"config": args.config}
        if args.data_origin is not None:
            cfg_obj["data_origin"] = args.data_origin
        if cli_art_root is not None:
            cfg_obj["_artifact_root"] = cli_art_root
        for key in (
            "dev_tasks",
            "blind_tasks",
            "tasks",
            "dev_tasks_summary",
            "blind_tasks_summary",
            "tasks_summary",
            "dev_entries",
            "blind_entries",
            "entries",
            "dev_entries_summary",
            "blind_entries_summary",
            "entries_summary",
        ):
            val = getattr(args, key)
            if val is not None:
                protected_paths.add(val.resolve())
                cfg_obj[key] = load_json_strict(val)
        for ev_key in ("dev_evidence", "blind_evidence"):
            val = getattr(args, ev_key)
            if val is not None:
                val_res = val.resolve()
                protected_paths.add(val_res)
                loaded = load_json_strict(val_res)
                cfg_obj[ev_key] = _attach_evidence_artifact_root(
                    loaded,
                    default_root=val_res.parent,
                    base_dir=val_res.parent,
                    cli_artifact_root=cli_art_root,
                    protected_paths=protected_paths,
                )
        if args.evidence:
            ev_list = []
            for p in args.evidence:
                p_res = p.resolve()
                protected_paths.add(p_res)
                loaded = load_json_strict(p_res)
                ev_list.append(
                    _attach_evidence_artifact_root(
                        loaded,
                        default_root=p_res.parent,
                        base_dir=p_res.parent,
                        cli_artifact_root=cli_art_root,
                        protected_paths=protected_paths,
                    )
                )
            cfg_obj["evidence"] = ev_list

        if isinstance(bundle.get("configs"), dict):
            bundle["configs"][args.config] = cfg_obj
        else:
            bundle.setdefault("configs", []).append(cfg_obj)

    if args.effects is not None:
        protected_paths.add(args.effects.resolve())
        bundle["visual_effects"] = load_json_strict(args.effects)
    if args.effects_calibration is not None:
        protected_paths.add(args.effects_calibration.resolve())
        bundle["visual_effects_calibration"] = load_json_strict(args.effects_calibration)
    if args.controlled_apps is not None:
        protected_paths.add(args.controlled_apps.resolve())
        bundle["controlled_apps"] = load_json_strict(args.controlled_apps)
    if args.performance is not None:
        protected_paths.add(args.performance.resolve())
        bundle["performance"] = load_json_strict(args.performance)
    if args.startup_bench:
        benches = list(bundle.get("startup_benches") or [])
        for p in args.startup_bench:
            protected_paths.add(p.resolve())
            benches.append(load_json_strict(p))
        bundle["startup_benches"] = benches

    return bundle


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        prog="round3_release_gate.py",
        description=__doc__,
    )
    p.add_argument(
        "--dev-manifest",
        type=Path,
        default=DEFAULT_DEV_MANIFEST,
        help="Path to frozen 80-site dev manifest (default: round3_dev_sites.json)",
    )
    p.add_argument(
        "--blind-manifest",
        type=Path,
        default=DEFAULT_BLIND_MANIFEST,
        help="Path to frozen 20-site blind manifest (default: round3_blind_sites.json)",
    )
    p.add_argument(
        "--bundle",
        type=Path,
        help="Path to a release-gate bundle JSON referencing per-config and companion artifacts",
    )
    p.add_argument(
        "--artifact-root",
        type=Path,
        help="Local base directory containing referenced evidence artifacts (overrides per-file directory)",
    )
    p.add_argument(
        "--data-origin",
        choices=("measured", "synthetic"),
        help="Explicitly declare whether inputs are real measured runs or synthetic test fixtures",
    )
    p.add_argument("--config", help="Desktop config id for direct flags (e.g. mac-cairo, linux-thorvg)")
    p.add_argument("--dev-tasks", type=Path, help="Legacy round3_tasks.py dev tasks.json")
    p.add_argument("--blind-tasks", type=Path, help="Legacy round3_tasks.py blind tasks.json")
    p.add_argument("--tasks", type=Path, help="Legacy round3_tasks.py combined tasks.json")
    p.add_argument("--dev-tasks-summary", type=Path, help="Legacy round3_tasks.py dev summary.json")
    p.add_argument("--blind-tasks-summary", type=Path, help="Legacy round3_tasks.py blind summary.json")
    p.add_argument("--tasks-summary", type=Path, help="Legacy round3_tasks.py combined summary.json")
    p.add_argument("--dev-entries", type=Path, help="Legacy round3_entry.py dev entries.json")
    p.add_argument("--blind-entries", type=Path, help="Legacy round3_entry.py blind entries.json")
    p.add_argument("--entries", type=Path, help="Legacy round3_entry.py combined entries.json")
    p.add_argument("--dev-entries-summary", type=Path, help="Legacy round3_entry.py dev summary.json")
    p.add_argument("--blind-entries-summary", type=Path, help="Legacy round3_entry.py blind summary.json")
    p.add_argument("--entries-summary", type=Path, help="Legacy round3_entry.py combined summary.json")
    p.add_argument("--dev-evidence", type=Path, help="Verifiable dev evidence JSON (evidence/v1)")
    p.add_argument("--blind-evidence", type=Path, help="Verifiable blind evidence JSON (evidence/v1)")
    p.add_argument("--evidence", type=Path, action="append", help="Verifiable evidence JSON (repeatable)")
    p.add_argument("--effects", type=Path, help="40 visual-effects results JSON (e.g. results-800.json)")
    p.add_argument("--effects-calibration", type=Path, help="4 fault-injection calibration JSON (e.g. calibration.json)")
    p.add_argument("--controlled-apps", type=Path, help="6 controlled apps results JSON (e.g. results.json)")
    p.add_argument("--performance", type=Path, help="Structured performance gate JSON")
    p.add_argument("--startup-bench", type=Path, action="append", help="startup_bench.py JSON output (repeatable)")
    p.add_argument("--json-out", type=Path, help="Write full machine-readable JSON report to this path")
    p.add_argument("--summary-out", type=Path, help="Write human-readable Markdown summary to this path")
    p.add_argument("--max-sites-per-config", type=int, default=12, help="Max unmet sites printed per config in summary")
    p.add_argument("--quiet", action="store_true", help="Do not print human-readable summary to stdout")
    return p


def _write_error_report(path: Path, text: str) -> None:
    # A failed bundle load can leave later input references undiscovered.
    # Never replace an existing file while reporting that failure.
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("x", encoding="utf-8") as stream:
            stream.write(text)
    except OSError as error:
        print(f"Skipped error report {path}: {error}", file=sys.stderr)


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    try:
        args = parser.parse_args(argv)
    except SystemExit as exc:
        code = exc.code if isinstance(exc.code, int) else EXIT_INVALID_INPUT
        return 0 if code == 0 else EXIT_INVALID_INPUT

    if args.max_sites_per_config < 0:
        print("INVALID_INPUT [invalid_max_sites]: --max-sites-per-config must be >= 0", file=sys.stderr)
        return EXIT_INVALID_INPUT

    protected_paths = _collect_initial_protected_paths(args)
    try:
        # Stage 1 read-write guard before touching any input or output file.
        _validate_output_paths(args, protected_paths)
        manifest = load_frozen_manifests(args.dev_manifest, args.blind_manifest)
        bundle = _build_bundle_from_args(args, protected_paths)
        # Stage 2 read-write guard after expanding all bundle-referenced JSONs and artifact files.
        _validate_output_paths(args, protected_paths)
        report = evaluate_release_bundle(bundle, manifest)
    except InvalidInputError as exc:
        error_payload = {
            "schema_version": SCHEMA_VERSION,
            "verdict": "INVALID_INPUT",
            "exit_code": EXIT_INVALID_INPUT,
            "real_release_eligible": False,
            "error": {
                "code": exc.code,
                "message": exc.message,
                "path": exc.path,
                "detail": exc.detail,
            },
        }
        if _is_safe_output_path(args.json_out, args.summary_out, protected_paths):
            _write_error_report(args.json_out, json.dumps(error_payload, indent=2, ensure_ascii=False) + "\n")
        if _is_safe_output_path(args.summary_out, args.json_out, protected_paths):
            _write_error_report(
                args.summary_out,
                f"# Aster Round 3 Offline Release-Gate Error\n\n- Verdict: **INVALID_INPUT** (exit_code={EXIT_INVALID_INPUT})\n"
                f"- Code: `{exc.code}`\n- Message: {exc.message}\n",
            )
        print(f"INVALID_INPUT [{exc.code}]: {exc.message}", file=sys.stderr)
        return EXIT_INVALID_INPUT

    summary_text = render_summary_text(report, max_sites_per_config=args.max_sites_per_config)
    if _is_safe_output_path(args.json_out, args.summary_out, protected_paths):
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    if _is_safe_output_path(args.summary_out, args.json_out, protected_paths):
        args.summary_out.parent.mkdir(parents=True, exist_ok=True)
        args.summary_out.write_text(summary_text + "\n", encoding="utf-8")
    if not args.quiet:
        print(summary_text)
    return int(report["exit_code"])


if __name__ == "__main__":
    raise SystemExit(main())
