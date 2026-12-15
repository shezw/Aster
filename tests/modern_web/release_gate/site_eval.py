# Aster | Per-config site evaluation, anti-gaming checks, and dual thresholds | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Evaluate frozen 100-site Round 3 evidence per desktop configuration."""

from __future__ import annotations

from collections import Counter, defaultdict
from pathlib import Path
from typing import Any

from .schema import (
    ALLOWED_DATA_ORIGINS,
    ALLOWED_PILLAR_STATUSES,
    ALLOWED_STATE_STATUSES,
    CAPTCHA_PATTERN,
    CONFIG_SPECS,
    EVIDENCE_SCHEMA_VERSION,
    EXPECTED_GENERAL_CATEGORIES,
    EXPECTED_SPECIALIZED_CATEGORIES,
    FORBIDDEN_CONFIG_NAMES,
    HEURISTIC_ONLY_EVIDENCE_KINDS,
    PLAN_STRATIFIED_THRESHOLDS,
    REPORT_THRESHOLDS,
    SHARED_CONTAINER_ARTIFACT_KINDS,
    FrozenManifest,
    InvalidInputError,
    SiteSpec,
    extract_artifact_locator,
    is_nonempty_str,
    is_strict_bool,
    is_strict_int,
    normalize_backend,
    normalize_platform,
    validate_artifact_ref,
    validate_relative_artifact_path,
    verify_artifact_on_disk,
)


def _issue(code: str, message: str, **fields: Any) -> dict[str, Any]:
    item: dict[str, Any] = {"code": code, "message": message}
    for key, value in fields.items():
        if value is not None:
            item[key] = value
    return item


def _check_identity_fields(
    record: dict[str, Any],
    spec: SiteSpec,
    *,
    source: str,
    config_id: str,
    expected_platform: str | None,
    expected_backend: str | None,
) -> list[dict[str, Any]]:
    issues: list[dict[str, Any]] = []
    sid = spec.site_id

    for field, expected in (
        ("group", spec.group),
        ("category", spec.category),
        ("url", spec.url),
    ):
        if field in record and record[field] is not None:
            if not isinstance(record[field], str) or record[field].strip() != expected:
                issues.append(
                    _issue(
                        "manifest_field_mismatch",
                        f"{source}: site '{sid}' field '{field}' does not match frozen manifest",
                        site=sid,
                        source=source,
                        field=field,
                        expected=expected,
                        actual=record[field],
                    )
                )

    if "blind" in record and record["blind"] is not None:
        if not is_strict_bool(record["blind"]) or record["blind"] is not spec.blind:
            issues.append(
                _issue(
                    "manifest_field_mismatch",
                    f"{source}: site '{sid}' blind flag does not match frozen manifest",
                    site=sid,
                    source=source,
                    field="blind",
                    expected=spec.blind,
                    actual=record["blind"],
                )
            )

    for task_field in ("task", "task_desc"):
        if task_field in record and record[task_field] is not None:
            if not isinstance(record[task_field], str) or record[task_field].strip() != spec.task:
                issues.append(
                    _issue(
                        "manifest_field_mismatch",
                        f"{source}: site '{sid}' field '{task_field}' does not match frozen manifest task",
                        site=sid,
                        source=source,
                        field=task_field,
                        expected=spec.task,
                        actual=record[task_field],
                    )
                )

    for cfg_field in ("config", "config_id"):
        if cfg_field in record and record[cfg_field] is not None:
            if not isinstance(record[cfg_field], str) or record[cfg_field].strip() != config_id:
                issues.append(
                    _issue(
                        "cross_config_mix",
                        f"{source}: site '{sid}' tagged for '{record[cfg_field]}' inside config '{config_id}'",
                        site=sid,
                        source=source,
                        expected=config_id,
                        actual=record[cfg_field],
                    )
                )

    if "platform" in record and record["platform"] is not None and expected_platform is not None:
        norm_p = normalize_platform(record["platform"])
        if norm_p != expected_platform:
            issues.append(
                _issue(
                    "cross_config_mix",
                    f"{source}: site '{sid}' platform '{record['platform']}' mismatches config '{config_id}' ({expected_platform})",
                    site=sid,
                    source=source,
                    expected=expected_platform,
                    actual=record["platform"],
                )
            )

    if "backend" in record and record["backend"] is not None and expected_backend is not None:
        norm_b = normalize_backend(record["backend"])
        if norm_b != expected_backend:
            issues.append(
                _issue(
                    "cross_config_mix",
                    f"{source}: site '{sid}' backend '{record['backend']}' mismatches config '{config_id}' ({expected_backend})",
                    site=sid,
                    source=source,
                    expected=expected_backend,
                    actual=record["backend"],
                )
            )

    if "engine" in record and record["engine"] is not None:
        if not isinstance(record["engine"], str) or record["engine"].strip().lower() not in ("aster", config_id):
            issues.append(
                _issue(
                    "cross_engine_mix",
                    f"{source}: site '{sid}' engine '{record['engine']}' is not Aster for config '{config_id}'",
                    site=sid,
                    source=source,
                    actual=record["engine"],
                )
            )

    return issues


def _check_splicing_flags(record: dict[str, Any], *, sid: str, source: str) -> list[dict[str, Any]]:
    issues: list[dict[str, Any]] = []
    if record.get("spliced") is True:
        issues.append(
            _issue(
                "run_splicing",
                f"{source}: site '{sid}' explicitly marked as spliced across runs",
                site=sid,
                source=source,
            )
        )
    if record.get("retry_replaced") is True:
        issues.append(
            _issue(
                "run_splicing",
                f"{source}: site '{sid}' marked as retry-replaced (cherry-picking forbidden)",
                site=sid,
                source=source,
            )
        )
    merged = record.get("merged_from_runs")
    if isinstance(merged, list) and len(merged) > 1:
        issues.append(
            _issue(
                "run_splicing",
                f"{source}: site '{sid}' merged from multiple runs: {merged}",
                site=sid,
                source=source,
            )
        )
    attempt = record.get("attempt")
    if attempt is not None:
        if not is_strict_int(attempt) or attempt < 1:
            raise InvalidInputError(
                "invalid_attempt",
                f"{source}: site '{sid}' field 'attempt' must be a positive integer",
            )
        if attempt > 1:
            issues.append(
                _issue(
                    "run_splicing",
                    f"{source}: site '{sid}' has attempt={attempt} (>1); repeated-run replacement is forbidden",
                    site=sid,
                    source=source,
                    attempt=attempt,
                )
            )
    return issues


def _ingest_legacy_records(
    records_batches: list[tuple[str, str | None, Any]],
    manifest: FrozenManifest,
    *,
    kind: str,
    config_id: str,
    expected_platform: str | None,
    expected_backend: str | None,
) -> tuple[dict[str, dict[str, Any]], list[dict[str, Any]], dict[str, list[dict[str, Any]]]]:
    """Ingest legacy round3_tasks.py or round3_entry.py record arrays without losing fidelity."""
    by_site: dict[str, dict[str, Any]] = {}
    integrity_issues: list[dict[str, Any]] = []
    per_site_issues: dict[str, list[dict[str, Any]]] = {}
    corpus_run_ids: dict[str, set[str]] = {"dev": set(), "blind": set()}
    seen_runtime_gits: set[str] = set()

    for label, expected_corpus, raw in records_batches:
        if raw is None:
            continue
        if not isinstance(raw, list):
            raise InvalidInputError(
                "invalid_record_list",
                f"{kind} input '{label}' must be a JSON array",
                path=label,
            )
        for idx, rec in enumerate(raw):
            if not isinstance(rec, dict):
                raise InvalidInputError(
                    "invalid_record_item",
                    f"{kind} input '{label}'[{idx}] must be a JSON object",
                    path=label,
                )
            sid_raw = rec.get("site") if "site" in rec else rec.get("id")
            if not is_nonempty_str(sid_raw):
                raise InvalidInputError(
                    "missing_site_id",
                    f"{kind} input '{label}'[{idx}] missing non-empty 'site'/'id' string",
                    path=label,
                )
            sid = sid_raw.strip()
            if sid not in manifest.by_id:
                integrity_issues.append(
                    _issue(
                        "unknown_site_id",
                        f"{kind} ({label}): unknown/impostor site id '{sid}' not in frozen manifest",
                        site=sid,
                        source=label,
                    )
                )
                continue
            spec = manifest.by_id[sid]
            site_errs = per_site_issues.setdefault(sid, [])

            if expected_corpus == "dev" and spec.blind:
                err = _issue(
                    "corpus_stratum_mismatch",
                    f"{kind} ({label}): blind site '{sid}' placed inside dev corpus input",
                    site=sid,
                    source=label,
                )
                integrity_issues.append(err)
                site_errs.append(err)
            elif expected_corpus == "blind" and not spec.blind:
                err = _issue(
                    "corpus_stratum_mismatch",
                    f"{kind} ({label}): dev site '{sid}' placed inside blind corpus input",
                    site=sid,
                    source=label,
                )
                integrity_issues.append(err)
                site_errs.append(err)

            if sid in by_site:
                err = _issue(
                    "duplicate_site_id",
                    f"{kind} ({label}): duplicate record for site '{sid}'",
                    site=sid,
                    source=label,
                )
                integrity_issues.append(err)
                site_errs.append(err)
                continue

            id_errs = _check_identity_fields(
                rec,
                spec,
                source=f"{kind}:{label}",
                config_id=config_id,
                expected_platform=expected_platform,
                expected_backend=expected_backend,
            )
            splice_errs = _check_splicing_flags(rec, sid=sid, source=f"{kind}:{label}")
            for err in id_errs + splice_errs:
                integrity_issues.append(err)
                site_errs.append(err)

            if "run_id" in rec and rec["run_id"] is not None:
                if not is_nonempty_str(rec["run_id"]):
                    raise InvalidInputError("invalid_run_id", f"{kind} ({label}): site '{sid}' has invalid run_id")
                corpus_key = "blind" if spec.blind else "dev"
                corpus_run_ids[corpus_key].add(rec["run_id"].strip())

            if "runtime_git" in rec and rec["runtime_git"] is not None:
                if not is_nonempty_str(rec["runtime_git"]):
                    raise InvalidInputError("invalid_runtime_git", f"{kind} ({label}): site '{sid}' has invalid runtime_git")
                seen_runtime_gits.add(rec["runtime_git"].strip())

            if kind == "round3_tasks":
                contra = _validate_legacy_task_contradictions(rec, sid, label)
                for err in contra:
                    integrity_issues.append(err)
                    site_errs.append(err)
            elif kind == "round3_entry":
                contra = _validate_legacy_entry_contradictions(rec, sid, label)
                for err in contra:
                    integrity_issues.append(err)
                    site_errs.append(err)

            by_site[sid] = rec

    for corpus_key, rids in corpus_run_ids.items():
        if len(rids) > 1:
            integrity_issues.append(
                _issue(
                    "run_splicing",
                    f"{kind}: multiple distinct run_ids found in {corpus_key} corpus: {sorted(rids)}",
                    corpus=corpus_key,
                    run_ids=sorted(rids),
                )
            )
    if len(seen_runtime_gits) > 1:
        integrity_issues.append(
            _issue(
                "build_mismatch_within_config",
                f"{kind}: records mix multiple runtime_git builds: {sorted(seen_runtime_gits)}",
                runtime_gits=sorted(seen_runtime_gits),
            )
        )

    return by_site, integrity_issues, per_site_issues


def _validate_legacy_task_contradictions(rec: dict[str, Any], sid: str, label: str) -> list[dict[str, Any]]:
    issues: list[dict[str, Any]] = []
    for bfield in ("content_pass", "visual_pass", "task_pass", "all_pass", "external_blocked", "crash"):
        if bfield in rec and rec[bfield] is not None and not is_strict_bool(rec[bfield]):
            raise InvalidInputError(
                "invalid_bool_field",
                f"round3_tasks ({label}): site '{sid}' field '{bfield}' must be boolean",
                path=label,
            )

    c_pass = bool(rec.get("content_pass", False))
    v_pass = bool(rec.get("visual_pass", False))
    t_pass = bool(rec.get("task_pass", False))
    a_pass = bool(rec.get("all_pass", False))
    ext_blocked = bool(rec.get("external_blocked", False))
    crash = bool(rec.get("crash", False))
    hang = rec.get("hang") is True
    timeout = bool(rec.get("timeout", False))
    status = rec.get("status")
    exit_code = rec.get("exit_code")
    ext_reason = rec.get("external_reason")
    title = rec.get("title", "") if isinstance(rec.get("title"), str) else ""
    fe = rec.get("first_exception", "") if isinstance(rec.get("first_exception"), str) else ""
    any_pass = c_pass or v_pass or t_pass or a_pass

    if "all_pass" in rec and a_pass != (c_pass and v_pass and t_pass):
        issues.append(
            _issue(
                "contradictory_flags",
                f"round3_tasks ({label}): site '{sid}' all_pass={a_pass} contradicts content={c_pass}, visual={v_pass}, task={t_pass}",
                site=sid,
                source=label,
            )
        )
    if t_pass and (not c_pass or not v_pass):
        issues.append(
            _issue(
                "contradictory_flags",
                f"round3_tasks ({label}): site '{sid}' task_pass=true while content_pass={c_pass} or visual_pass={v_pass}",
                site=sid,
                source=label,
            )
        )
    if any_pass and (crash or hang or ext_blocked or timeout):
        issues.append(
            _issue(
                "contradictory_flags",
                f"round3_tasks ({label}): site '{sid}' claims pass while crash={crash}, hang={hang}, external_blocked={ext_blocked}, timeout={timeout}",
                site=sid,
                source=label,
            )
        )
    if any_pass and status is not None and status != "ok":
        issues.append(
            _issue(
                "contradictory_flags",
                f"round3_tasks ({label}): site '{sid}' claims pass while status='{status}'",
                site=sid,
                source=label,
            )
        )
    if not crash and exit_code is not None:
        if not is_strict_int(exit_code):
            raise InvalidInputError("invalid_exit_code", f"round3_tasks ({label}): site '{sid}' exit_code must be integer")
        if exit_code not in (0, 1) and status is None and not timeout:
            issues.append(
                _issue(
                    "contradictory_flags",
                    f"round3_tasks ({label}): site '{sid}' crash=false contradicts exit_code={exit_code} with status=None",
                    site=sid,
                    source=label,
                )
            )
        if exit_code < 0:
            issues.append(
                _issue(
                    "contradictory_flags",
                    f"round3_tasks ({label}): site '{sid}' crash=false contradicts negative signal exit_code={exit_code}",
                    site=sid,
                    source=label,
                )
            )
    if not ext_blocked and is_nonempty_str(ext_reason):
        issues.append(
            _issue(
                "contradictory_flags",
                f"round3_tasks ({label}): site '{sid}' external_blocked=false contradicts external_reason='{ext_reason}'",
                site=sid,
                source=label,
            )
        )
    if not ext_blocked and any_pass and (CAPTCHA_PATTERN.search(title) or CAPTCHA_PATTERN.search(fe)):
        issues.append(
            _issue(
                "contradictory_flags",
                f"round3_tasks ({label}): site '{sid}' claims pass while title/exception matches CAPTCHA/challenge pattern",
                site=sid,
                source=label,
            )
        )
    if v_pass:
        for cp in ("entry", "acted", "returned"):
            if rec.get(f"{cp}_uniform") is not None:
                issues.append(
                    _issue(
                        "contradictory_flags",
                        f"round3_tasks ({label}): site '{sid}' visual_pass=true while {cp}_uniform is solid ({rec.get(f'{cp}_uniform')})",
                        site=sid,
                        source=label,
                    )
                )
                break
    if c_pass and "nodes" in rec:
        nodes = rec["nodes"]
        if not is_strict_int(nodes) or nodes < 0:
            raise InvalidInputError("invalid_nodes", f"round3_tasks ({label}): site '{sid}' nodes must be non-negative int")
        if nodes == 0:
            issues.append(
                _issue(
                    "contradictory_flags",
                    f"round3_tasks ({label}): site '{sid}' content_pass=true while nodes=0",
                    site=sid,
                    source=label,
                )
            )
    return issues


def _validate_legacy_entry_contradictions(rec: dict[str, Any], sid: str, label: str) -> list[dict[str, Any]]:
    issues: list[dict[str, Any]] = []
    cls = rec.get("classification")
    status = rec.get("status")
    has_frame = rec.get("has_frame")
    uniform = rec.get("uniform_rgb")
    if cls == "rendered":
        if status is not None and status != "ok":
            issues.append(
                _issue(
                    "contradictory_flags",
                    f"round3_entry ({label}): site '{sid}' classification='rendered' contradicts status='{status}'",
                    site=sid,
                    source=label,
                )
            )
        if has_frame is False or uniform is not None:
            issues.append(
                _issue(
                    "contradictory_flags",
                    f"round3_entry ({label}): site '{sid}' classification='rendered' contradicts has_frame={has_frame}, uniform_rgb={uniform}",
                    site=sid,
                    source=label,
                )
            )
    return issues


def _cross_check_legacy_summary(
    summary: Any,
    records: list[dict[str, Any]],
    *,
    kind: str,
    label: str,
) -> list[dict[str, Any]]:
    if summary is None:
        return []
    if not isinstance(summary, dict):
        raise InvalidInputError("invalid_summary", f"{kind} summary '{label}' must be a JSON object", path=label)
    issues: list[dict[str, Any]] = []
    if kind == "round3_tasks":
        expected = {
            "total": len(records),
            "content_pass": sum(1 for r in records if r.get("content_pass") is True),
            "visual_pass": sum(1 for r in records if r.get("visual_pass") is True),
            "task_pass": sum(1 for r in records if r.get("task_pass") is True),
            "all_pass": sum(1 for r in records if r.get("all_pass") is True),
            "external_blocked": sum(1 for r in records if r.get("external_blocked") is True),
        }
        for key, exp_val in expected.items():
            if key in summary:
                actual = summary[key]
                if not is_strict_int(actual):
                    raise InvalidInputError("invalid_summary_int", f"Summary '{label}' field '{key}' must be integer")
                if actual != exp_val:
                    issues.append(
                        _issue(
                            "summary_mismatch",
                            f"round3_tasks summary '{label}' {key}={actual} disagrees with recomputed records ({exp_val})",
                            source=label,
                            field=key,
                            expected=exp_val,
                            actual=actual,
                        )
                    )
        if "crashes" in summary:
            if not isinstance(summary["crashes"], list):
                raise InvalidInputError("invalid_summary_crashes", f"Summary '{label}' crashes must be a list")
            actual_crashes = sorted(str(x) for x in summary["crashes"])
            exp_crashes = sorted(str(r.get("site", r.get("id", ""))) for r in records if r.get("crash") is True)
            if actual_crashes != exp_crashes:
                issues.append(
                    _issue(
                        "summary_mismatch",
                        f"round3_tasks summary '{label}' crashes={actual_crashes} disagrees with records ({exp_crashes})",
                        source=label,
                        field="crashes",
                        expected=exp_crashes,
                        actual=actual_crashes,
                    )
                )
    elif kind == "round3_entry":
        if "total" in summary:
            if not is_strict_int(summary["total"]):
                raise InvalidInputError("invalid_summary_int", f"Entry summary '{label}' total must be integer")
            if summary["total"] != len(records):
                issues.append(
                    _issue(
                        "summary_mismatch",
                        f"round3_entry summary '{label}' total={summary['total']} disagrees with records ({len(records)})",
                        source=label,
                        field="total",
                        expected=len(records),
                        actual=summary["total"],
                    )
                )
    return issues


def _ingest_evidence_documents(
    docs: list[tuple[str, Any]],
    manifest: FrozenManifest,
    *,
    config_id: str,
    expected_platform: str | None,
    expected_backend: str | None,
    default_artifact_root: Path | None = None,
) -> tuple[
    dict[str, dict[str, Any]],
    list[dict[str, Any]],
    dict[str, list[dict[str, Any]]],
    dict[str, Any],
]:
    """Ingest structured evidence/v1 documents for one configuration."""
    by_site: dict[str, dict[str, Any]] = {}
    integrity_issues: list[dict[str, Any]] = []
    per_site_issues: dict[str, list[dict[str, Any]]] = {}

    corpus_run_ids: dict[str, set[str]] = {"dev": set(), "blind": set()}
    runtime_gits: set[str] = set()
    data_origins: set[str] = set()
    blind_disciplines: list[dict[str, Any]] = []
    missing_corpus_sha_docs: list[str] = []

    for label, doc in docs:
        if doc is None:
            continue
        if not isinstance(doc, dict):
            raise InvalidInputError("invalid_evidence_doc", f"Evidence document '{label}' must be a JSON object", path=label)

        sv = doc.get("schema_version")
        if sv != EVIDENCE_SCHEMA_VERSION:
            raise InvalidInputError(
                "invalid_evidence_schema",
                f"Evidence '{label}' schema_version must be '{EVIDENCE_SCHEMA_VERSION}' (got {sv!r})",
                path=label,
            )

        doc_cfg = doc.get("config") if "config" in doc else doc.get("config_id")
        if not is_nonempty_str(doc_cfg):
            raise InvalidInputError("missing_evidence_config", f"Evidence '{label}' missing non-empty 'config'", path=label)
        if doc_cfg.strip() != config_id:
            integrity_issues.append(
                _issue(
                    "cross_config_mix",
                    f"Evidence '{label}' is for config '{doc_cfg}' inside config '{config_id}'",
                    source=label,
                    expected=config_id,
                    actual=doc_cfg,
                )
            )
        if doc_cfg.strip().lower() in FORBIDDEN_CONFIG_NAMES or doc.get("is_union") is True:
            integrity_issues.append(
                _issue(
                    "cross_config_union_forbidden",
                    f"Evidence '{label}' attempts to use forbidden cross-config union '{doc_cfg}'",
                    source=label,
                )
            )

        if expected_platform is not None and "platform" in doc and doc["platform"] is not None:
            if normalize_platform(doc["platform"]) != expected_platform:
                integrity_issues.append(
                    _issue(
                        "cross_config_mix",
                        f"Evidence '{label}' platform '{doc['platform']}' mismatches '{expected_platform}'",
                        source=label,
                    )
                )
        if expected_backend is not None and "backend" in doc and doc["backend"] is not None:
            if normalize_backend(doc["backend"]) != expected_backend:
                integrity_issues.append(
                    _issue(
                        "cross_config_mix",
                        f"Evidence '{label}' backend '{doc['backend']}' mismatches '{expected_backend}'",
                        source=label,
                    )
                )

        corpus = doc.get("corpus")
        if corpus not in ("dev", "blind", "all"):
            raise InvalidInputError(
                "invalid_evidence_corpus",
                f"Evidence '{label}' corpus must be 'dev', 'blind', or 'all' (got {corpus!r})",
                path=label,
            )

        doc_run_id = doc.get("run_id")
        if not is_nonempty_str(doc_run_id):
            raise InvalidInputError("missing_run_id", f"Evidence '{label}' missing non-empty 'run_id'", path=label)
        doc_run_id = doc_run_id.strip()

        doc_git = doc.get("runtime_git")
        if not is_nonempty_str(doc_git):
            raise InvalidInputError("missing_runtime_git", f"Evidence '{label}' missing non-empty 'runtime_git'", path=label)
        doc_git = doc_git.strip()
        runtime_gits.add(doc_git)

        doc_origin = doc.get("data_origin")
        if doc_origin not in ALLOWED_DATA_ORIGINS:
            raise InvalidInputError(
                "invalid_data_origin",
                f"Evidence '{label}' data_origin must be 'measured' or 'synthetic' (got {doc_origin!r})",
                path=label,
            )
        data_origins.add(doc_origin)

        if doc.get("spliced") is True:
            integrity_issues.append(
                _issue("run_splicing", f"Evidence '{label}' explicitly marked spliced=true", source=label)
            )

        # Resolve per-document local artifact_root (strictly local directory; never URL or traversal).
        doc_artifact_root: Path | None = None
        if "_artifact_root" in doc and doc["_artifact_root"] is not None:
            raw_root = doc["_artifact_root"]
            doc_artifact_root = raw_root if isinstance(raw_root, Path) else Path(str(raw_root))
        elif default_artifact_root is not None:
            doc_artifact_root = default_artifact_root

        # Frozen corpus hash check (mandatory for measured runs).
        if "corpus_sha256" in doc and doc["corpus_sha256"] is not None:
            expected_sha = (
                manifest.dev_sha256
                if corpus == "dev"
                else manifest.blind_sha256
                if corpus == "blind"
                else manifest.combined_sha256
            )
            if not isinstance(doc["corpus_sha256"], str) or doc["corpus_sha256"].strip().lower() != expected_sha.lower():
                integrity_issues.append(
                    _issue(
                        "corpus_sha256_mismatch",
                        f"Evidence '{label}' corpus_sha256 does not match frozen {corpus} manifest",
                        source=label,
                        expected=expected_sha,
                        actual=doc["corpus_sha256"],
                    )
                )
        elif doc_origin == "measured":
            missing_corpus_sha_docs.append(label)

        if "blind_discipline" in doc and doc["blind_discipline"] is not None:
            if not isinstance(doc["blind_discipline"], dict):
                raise InvalidInputError("invalid_blind_discipline", f"Evidence '{label}' blind_discipline must be an object")
            blind_disciplines.append(doc["blind_discipline"])

        sites_raw = doc.get("sites")
        if not isinstance(sites_raw, list):
            raise InvalidInputError("invalid_evidence_sites", f"Evidence '{label}' 'sites' must be a JSON array", path=label)

        for idx, rec in enumerate(sites_raw):
            if not isinstance(rec, dict):
                raise InvalidInputError(
                    "invalid_evidence_site_item",
                    f"Evidence '{label}' sites[{idx}] must be a JSON object",
                    path=label,
                )
            sid_raw = rec.get("site") if "site" in rec else rec.get("id")
            if not is_nonempty_str(sid_raw):
                raise InvalidInputError(
                    "missing_site_id",
                    f"Evidence '{label}' sites[{idx}] missing non-empty 'site'/'id'",
                    path=label,
                )
            sid = sid_raw.strip()
            if sid not in manifest.by_id:
                integrity_issues.append(
                    _issue(
                        "unknown_site_id",
                        f"Evidence ({label}): unknown/impostor site id '{sid}' not in frozen manifest",
                        site=sid,
                        source=label,
                    )
                )
                continue
            spec = manifest.by_id[sid]
            site_errs = per_site_issues.setdefault(sid, [])

            if corpus == "dev" and spec.blind:
                err = _issue(
                    "corpus_stratum_mismatch",
                    f"Evidence ({label}): blind site '{sid}' placed inside dev evidence document",
                    site=sid,
                    source=label,
                )
                integrity_issues.append(err)
                site_errs.append(err)
            elif corpus == "blind" and not spec.blind:
                err = _issue(
                    "corpus_stratum_mismatch",
                    f"Evidence ({label}): dev site '{sid}' placed inside blind evidence document",
                    site=sid,
                    source=label,
                )
                integrity_issues.append(err)
                site_errs.append(err)

            if sid in by_site:
                err = _issue(
                    "duplicate_site_id",
                    f"Evidence ({label}): duplicate evidence record for site '{sid}'",
                    site=sid,
                    source=label,
                )
                integrity_issues.append(err)
                site_errs.append(err)
                continue

            # Run ID and build consistency checks (anti-splicing).
            rec_run_id = rec.get("run_id")
            if rec_run_id is not None:
                if not is_nonempty_str(rec_run_id):
                    raise InvalidInputError("invalid_run_id", f"Evidence ({label}): site '{sid}' has invalid run_id")
                rec_run_id = rec_run_id.strip()
                if rec_run_id != doc_run_id:
                    err = _issue(
                        "run_splicing",
                        f"Evidence ({label}): site '{sid}' run_id '{rec_run_id}' differs from document run_id '{doc_run_id}'",
                        site=sid,
                        source=label,
                        expected=doc_run_id,
                        actual=rec_run_id,
                    )
                    integrity_issues.append(err)
                    site_errs.append(err)
            else:
                rec_run_id = doc_run_id
            corpus_run_ids["blind" if spec.blind else "dev"].add(rec_run_id)

            rec_git = rec.get("runtime_git")
            if rec_git is not None:
                if not is_nonempty_str(rec_git):
                    raise InvalidInputError("invalid_runtime_git", f"Evidence ({label}): site '{sid}' has invalid runtime_git")
                rec_git = rec_git.strip()
                if rec_git != doc_git:
                    err = _issue(
                        "run_splicing",
                        f"Evidence ({label}): site '{sid}' runtime_git '{rec_git}' differs from document runtime_git '{doc_git}'",
                        site=sid,
                        source=label,
                        expected=doc_git,
                        actual=rec_git,
                    )
                    integrity_issues.append(err)
                    site_errs.append(err)

            id_errs = _check_identity_fields(
                rec,
                spec,
                source=f"evidence:{label}",
                config_id=config_id,
                expected_platform=expected_platform,
                expected_backend=expected_backend,
            )
            splice_errs = _check_splicing_flags(rec, sid=sid, source=f"evidence:{label}")
            for err in id_errs + splice_errs:
                integrity_issues.append(err)
                site_errs.append(err)

            # Blind site contamination check.
            if spec.blind and (
                rec.get("targeted_tuning") is True
                or rec.get("blind_contaminated") is True
                or rec.get("used_for_dev_fixing") is True
            ):
                err = _issue(
                    "blind_discipline_violated",
                    f"Evidence ({label}): blind site '{sid}' was targeted/tuned or contaminated",
                    site=sid,
                    source=label,
                )
                integrity_issues.append(err)
                site_errs.append(err)

            enriched = dict(rec)
            enriched["_doc_run_id"] = doc_run_id
            enriched["_doc_runtime_git"] = doc_git
            enriched["_doc_label"] = label
            enriched["_doc_data_origin"] = doc_origin
            enriched["_artifact_root"] = doc_artifact_root
            by_site[sid] = enriched

    for corpus_key, rids in corpus_run_ids.items():
        if len(rids) > 1:
            integrity_issues.append(
                _issue(
                    "run_splicing",
                    f"Evidence: multiple distinct run_ids in {corpus_key} corpus: {sorted(rids)}",
                    corpus=corpus_key,
                    run_ids=sorted(rids),
                )
            )
    if len(runtime_gits) > 1:
        integrity_issues.append(
            _issue(
                "build_mismatch_within_config",
                f"Evidence: config '{config_id}' mixes multiple runtime_git builds: {sorted(runtime_gits)}",
                runtime_gits=sorted(runtime_gits),
            )
        )
    if len(data_origins) > 1:
        integrity_issues.append(
            _issue(
                "mixed_data_origin",
                f"Evidence: config '{config_id}' mixes measured and synthetic data origins: {sorted(data_origins)}",
                data_origins=sorted(data_origins),
            )
        )

    meta = {
        "runtime_gits": sorted(runtime_gits),
        "data_origins": sorted(data_origins),
        "dev_run_ids": sorted(corpus_run_ids["dev"]),
        "blind_run_ids": sorted(corpus_run_ids["blind"]),
        "blind_disciplines": blind_disciplines,
        "missing_corpus_sha_docs": missing_corpus_sha_docs,
    }
    return by_site, integrity_issues, per_site_issues, meta


_PATH_ESCAPE_ERRORS = frozenset(
    {
        "artifact_path_nul_byte",
        "artifact_path_url_forbidden",
        "artifact_path_absolute_forbidden",
        "artifact_path_traversal_forbidden",
    }
)


def _evaluate_artifacts(
    artifacts: Any,
    *,
    artifact_root: Path | None,
    data_origin: str,
    config_id: str,
    sid: str,
    label: str,
    scope: str,
    state_index: int | None = None,
) -> tuple[bool, str | None, int, list[dict[str, Any]], list[dict[str, Any]], str | None]:
    """Validate artifact refs syntactically, check local path confinement, and verify disk sha256."""
    if not isinstance(artifacts, list) or len(artifacts) == 0:
        return False, "missing_verifiable_artifacts", 0, [], [], None

    art_integrity: list[dict[str, Any]] = []
    art_records: list[dict[str, Any]] = []
    missing_reason: str | None = None

    for idx, art in enumerate(artifacts):
        ok, err = validate_artifact_ref(art)
        if not ok:
            if err in _PATH_ESCAPE_ERRORS:
                art_integrity.append(
                    _issue(
                        "artifact_path_outside_root",
                        f"Evidence ({label}): site '{sid}' {scope} artifact[{idx}] uses unsafe/external path ({err})",
                        site=sid,
                        source=label,
                        scope=scope,
                        reason=err,
                    )
                )
                return False, f"artifact[{idx}]:{err}", len(artifacts), art_integrity, art_records, None
            return False, f"artifact[{idx}]:{err}", len(artifacts), art_integrity, art_records, None

        ref = art.get("path") if "path" in art else art.get("ref")
        _, norm_path = validate_relative_artifact_path(ref)
        norm_kind = art["kind"].strip().lower()
        declared_sha = art["sha256"].strip().lower()
        locator = extract_artifact_locator(art)

        resolved_path_str: str | None = None
        if artifact_root is not None:
            v = verify_artifact_on_disk(art, artifact_root)
            if v["resolved_path"] is not None:
                resolved_path_str = str(v["resolved_path"])
            if v["status"] == "integrity_violation":
                art_integrity.append(
                    _issue(
                        v["code"],
                        f"Evidence ({label}): site '{sid}' {scope} artifact[{idx}] failed disk verification ({v['reason']})",
                        site=sid,
                        source=label,
                        scope=scope,
                        path=norm_path,
                        expected_sha256=v.get("expected_sha256"),
                        actual_sha256=v.get("actual_sha256"),
                    )
                )
                disk_status = v["code"]
            elif v["status"] == "missing":
                if data_origin == "measured":
                    disk_status = "missing_file"
                    if missing_reason is None:
                        missing_reason = f"artifact_missing_file:{norm_path}"
                else:
                    disk_status = "unverified_synthetic"
            else:
                disk_status = "verified"
        else:
            disk_status = "unverified_in_memory" if data_origin == "measured" else "unverified_synthetic"

        art_records.append(
            {
                "config": config_id,
                "site": sid,
                "scope": scope,
                "state_index": state_index,
                "kind": norm_kind,
                "path": norm_path,
                "resolved_path": resolved_path_str,
                "sha256": declared_sha,
                "locator": locator,
                "disk_status": disk_status,
            }
        )

    if art_integrity:
        return False, art_integrity[0]["code"], len(artifacts), art_integrity, art_records, missing_reason
    if missing_reason is not None:
        return False, missing_reason, len(artifacts), art_integrity, art_records, missing_reason
    return True, None, len(artifacts), art_integrity, art_records, None


def _evaluate_content_pillar(
    ev: dict[str, Any],
    *,
    sid: str,
    label: str,
    config_id: str,
    artifact_root: Path | None,
    data_origin: str,
    cannot_pass_reason: str | None,
) -> tuple[str, str | None, list[dict[str, Any]], list[str], list[dict[str, Any]]]:
    integrity: list[dict[str, Any]] = []
    missing: list[str] = []
    art_records: list[dict[str, Any]] = []
    content = ev.get("content")
    if content is None:
        missing.append("content: missing structured content block verification evidence")
        return "insufficient_evidence", "missing_content_evidence", integrity, missing, art_records
    if not isinstance(content, dict):
        raise InvalidInputError("invalid_content_object", f"Evidence ({label}): site '{sid}' content must be an object")

    status = content.get("status")
    if status not in ALLOWED_PILLAR_STATUSES:
        raise InvalidInputError(
            "invalid_pillar_status",
            f"Evidence ({label}): site '{sid}' content.status invalid: {status!r}",
        )

    if status == "passed":
        if cannot_pass_reason is not None:
            integrity.append(
                _issue(
                    "contradictory_flags",
                    f"Evidence ({label}): site '{sid}' content.status='passed' contradicts {cannot_pass_reason}",
                    site=sid,
                    source=label,
                )
            )
            return "contradictory", f"contradicts_{cannot_pass_reason}", integrity, missing, art_records

        ev_kind = content.get("evidence_kind")
        if not is_nonempty_str(ev_kind) or ev_kind.strip().lower() in HEURISTIC_ONLY_EVIDENCE_KINDS:
            integrity.append(
                _issue(
                    "pseudo_success",
                    f"Evidence ({label}): site '{sid}' content marked passed with disallowed/missing evidence_kind={ev_kind!r}",
                    site=sid,
                    source=label,
                    pillar="content",
                )
            )
            missing.append("content: requires non-heuristic block-level evidence_kind")
            return "insufficient_evidence", "pseudo_success_content_evidence_kind", integrity, missing, art_records

        exp_blocks = content.get("expected_blocks")
        obs_blocks = content.get("observed_blocks")
        if not is_strict_int(exp_blocks) or exp_blocks < 1 or not is_strict_int(obs_blocks) or obs_blocks < 0:
            integrity.append(
                _issue(
                    "pseudo_success",
                    f"Evidence ({label}): site '{sid}' content marked passed without valid expected_blocks/observed_blocks counts",
                    site=sid,
                    source=label,
                    pillar="content",
                )
            )
            missing.append("content: requires positive integer expected_blocks and observed_blocks")
            return "insufficient_evidence", "pseudo_success_content_blocks", integrity, missing, art_records

        missing_blocks = content.get("missing_blocks", [])
        if not isinstance(missing_blocks, list):
            raise InvalidInputError("invalid_missing_blocks", f"Evidence ({label}): site '{sid}' content.missing_blocks must be a list")
        if obs_blocks < exp_blocks or len(missing_blocks) > 0:
            integrity.append(
                _issue(
                    "contradictory_flags",
                    f"Evidence ({label}): site '{sid}' content.status='passed' contradicts observed_blocks={obs_blocks}/{exp_blocks}, missing_blocks={len(missing_blocks)}",
                    site=sid,
                    source=label,
                    pillar="content",
                )
            )
            return "contradictory", "content_blocks_incomplete", integrity, missing, art_records

        if not is_nonempty_str(content.get("observation")):
            integrity.append(
                _issue(
                    "pseudo_success",
                    f"Evidence ({label}): site '{sid}' content marked passed without non-empty observation",
                    site=sid,
                    source=label,
                    pillar="content",
                )
            )
            missing.append("content: requires non-empty observation describing verified content blocks")
            return "insufficient_evidence", "pseudo_success_content_observation", integrity, missing, art_records

        art_ok, art_err, _, art_int, art_recs, miss_reason = _evaluate_artifacts(
            content.get("artifacts"),
            artifact_root=artifact_root,
            data_origin=data_origin,
            config_id=config_id,
            sid=sid,
            label=label,
            scope="content",
        )
        art_records.extend(art_recs)
        if not art_ok:
            if art_int:
                integrity.extend(art_int)
                return "contradictory", art_err, integrity, missing, art_records
            if miss_reason is not None:
                missing.append(f"content: local artifact missing on disk ({miss_reason})")
                return "insufficient_evidence", miss_reason, integrity, missing, art_records
            integrity.append(
                _issue(
                    "pseudo_success",
                    f"Evidence ({label}): site '{sid}' content marked passed without valid artifacts ({art_err})",
                    site=sid,
                    source=label,
                    pillar="content",
                )
            )
            missing.append(f"content: requires valid artifact refs with sha256 ({art_err})")
            return "insufficient_evidence", f"pseudo_success_content_{art_err}", integrity, missing, art_records

        return "passed", None, integrity, missing, art_records

    reason = content.get("reason") if is_nonempty_str(content.get("reason")) else f"content_{status}"
    if status == "insufficient_evidence":
        missing.append(f"content: {reason}")
    return status, reason, integrity, missing, art_records


def _evaluate_visual_pillar(
    ev: dict[str, Any],
    *,
    sid: str,
    label: str,
    config_id: str,
    artifact_root: Path | None,
    data_origin: str,
    cannot_pass_reason: str | None,
) -> tuple[str, str | None, list[dict[str, Any]], list[str], list[dict[str, Any]]]:
    integrity: list[dict[str, Any]] = []
    missing: list[str] = []
    art_records: list[dict[str, Any]] = []
    visual = ev.get("visual")
    if visual is None:
        missing.append("visual: missing structured dual-reference visual verification evidence")
        return "insufficient_evidence", "missing_visual_evidence", integrity, missing, art_records
    if not isinstance(visual, dict):
        raise InvalidInputError("invalid_visual_object", f"Evidence ({label}): site '{sid}' visual must be an object")

    status = visual.get("status")
    if status not in ALLOWED_PILLAR_STATUSES:
        raise InvalidInputError(
            "invalid_pillar_status",
            f"Evidence ({label}): site '{sid}' visual.status invalid: {status!r}",
        )

    if status == "passed":
        if cannot_pass_reason is not None:
            integrity.append(
                _issue(
                    "contradictory_flags",
                    f"Evidence ({label}): site '{sid}' visual.status='passed' contradicts {cannot_pass_reason}",
                    site=sid,
                    source=label,
                )
            )
            return "contradictory", f"contradicts_{cannot_pass_reason}", integrity, missing, art_records

        if visual.get("uniform_frame") is True or visual.get("has_frame") is False:
            integrity.append(
                _issue(
                    "contradictory_flags",
                    f"Evidence ({label}): site '{sid}' visual.status='passed' contradicts uniform_frame/has_frame",
                    site=sid,
                    source=label,
                    pillar="visual",
                )
            )
            return "contradictory", "visual_uniform_or_no_frame", integrity, missing, art_records

        ev_kind = visual.get("evidence_kind")
        if not is_nonempty_str(ev_kind) or ev_kind.strip().lower() in HEURISTIC_ONLY_EVIDENCE_KINDS:
            integrity.append(
                _issue(
                    "pseudo_success",
                    f"Evidence ({label}): site '{sid}' visual marked passed with disallowed/missing evidence_kind={ev_kind!r}",
                    site=sid,
                    source=label,
                    pillar="visual",
                )
            )
            missing.append("visual: requires non-heuristic dual-reference visual evidence_kind")
            return "insufficient_evidence", "pseudo_success_visual_evidence_kind", integrity, missing, art_records

        refs = visual.get("references")
        norm_refs = {r.strip().lower() for r in refs if is_nonempty_str(r)} if isinstance(refs, list) else set()
        if not {"blink", "webkit"}.issubset(norm_refs):
            integrity.append(
                _issue(
                    "pseudo_success",
                    f"Evidence ({label}): site '{sid}' visual marked passed without both Blink and WebKit references (got {sorted(norm_refs)})",
                    site=sid,
                    source=label,
                    pillar="visual",
                )
            )
            missing.append("visual: requires both 'blink' and 'webkit' reference comparison evidence")
            return "insufficient_evidence", "pseudo_success_visual_missing_references", integrity, missing, art_records

        if not is_nonempty_str(visual.get("observation")):
            integrity.append(
                _issue(
                    "pseudo_success",
                    f"Evidence ({label}): site '{sid}' visual marked passed without non-empty observation",
                    site=sid,
                    source=label,
                    pillar="visual",
                )
            )
            missing.append("visual: requires non-empty observation of key-region visual checks")
            return "insufficient_evidence", "pseudo_success_visual_observation", integrity, missing, art_records

        art_ok, art_err, _, art_int, art_recs, miss_reason = _evaluate_artifacts(
            visual.get("artifacts"),
            artifact_root=artifact_root,
            data_origin=data_origin,
            config_id=config_id,
            sid=sid,
            label=label,
            scope="visual",
        )
        art_records.extend(art_recs)
        if not art_ok:
            if art_int:
                integrity.extend(art_int)
                return "contradictory", art_err, integrity, missing, art_records
            if miss_reason is not None:
                missing.append(f"visual: local artifact missing on disk ({miss_reason})")
                return "insufficient_evidence", miss_reason, integrity, missing, art_records
            integrity.append(
                _issue(
                    "pseudo_success",
                    f"Evidence ({label}): site '{sid}' visual marked passed without valid artifacts ({art_err})",
                    site=sid,
                    source=label,
                    pillar="visual",
                )
            )
            missing.append(f"visual: requires valid screenshot/diff artifact refs with sha256 ({art_err})")
            return "insufficient_evidence", f"pseudo_success_visual_{art_err}", integrity, missing, art_records

        return "passed", None, integrity, missing, art_records

    reason = visual.get("reason") if is_nonempty_str(visual.get("reason")) else f"visual_{status}"
    if status == "insufficient_evidence":
        missing.append(f"visual: {reason}")
    return status, reason, integrity, missing, art_records


def _evaluate_required_states(
    ev: dict[str, Any],
    spec: SiteSpec,
    *,
    label: str,
    config_id: str,
    artifact_root: Path | None,
    data_origin: str,
    cannot_pass_reason: str | None,
) -> tuple[str, str | None, list[dict[str, Any]], list[dict[str, Any]], list[str], list[dict[str, Any]]]:
    """Evaluate every frozen required_state in order, checking artifacts and progression causality."""
    sid = spec.site_id
    integrity: list[dict[str, Any]] = []
    missing: list[str] = []
    art_records: list[dict[str, Any]] = []
    raw_states = ev.get("required_states")

    if raw_states is None:
        state_rows = [
            {
                "index": i,
                "state": st,
                "status": "insufficient_evidence",
                "reason": "missing_required_states_evidence",
                "action": None,
                "observation": None,
                "artifact_count": 0,
            }
            for i, st in enumerate(spec.required_states)
        ]
        missing.append(
            f"required_states: missing verifiable per-state evidence for all {len(spec.required_states)} frozen states"
        )
        return "insufficient_evidence", "missing_required_states_evidence", state_rows, integrity, missing, art_records

    if not isinstance(raw_states, list):
        raise InvalidInputError(
            "invalid_required_states",
            f"Evidence ({label}): site '{sid}' required_states must be a JSON array",
        )

    if len(raw_states) > len(spec.required_states):
        integrity.append(
            _issue(
                "required_states_mismatch",
                f"Evidence ({label}): site '{sid}' provides {len(raw_states)} states, exceeding frozen {len(spec.required_states)}",
                site=sid,
                source=label,
            )
        )

    state_rows: list[dict[str, Any]] = []
    seen_names: set[str] = set()
    earlier_unmet_index: int | None = None
    has_contradiction = False

    for i, expected_state in enumerate(spec.required_states):
        if i >= len(raw_states):
            state_rows.append(
                {
                    "index": i,
                    "state": expected_state,
                    "status": "insufficient_evidence",
                    "reason": "missing_state_evidence",
                    "action": None,
                    "observation": None,
                    "artifact_count": 0,
                }
            )
            missing.append(f"required_states[{i}] ('{expected_state}'): missing state evidence")
            if earlier_unmet_index is None:
                earlier_unmet_index = i
            continue

        entry = raw_states[i]
        if not isinstance(entry, dict):
            raise InvalidInputError(
                "invalid_state_entry",
                f"Evidence ({label}): site '{sid}' required_states[{i}] must be a JSON object",
            )
        actual_name = entry.get("state")
        if not is_nonempty_str(actual_name) or actual_name.strip() != expected_state:
            integrity.append(
                _issue(
                    "required_states_mismatch",
                    f"Evidence ({label}): site '{sid}' required_states[{i}] expected '{expected_state}', got {actual_name!r}",
                    site=sid,
                    source=label,
                    state_index=i,
                    expected=expected_state,
                    actual=actual_name,
                )
            )
            has_contradiction = True
            state_rows.append(
                {
                    "index": i,
                    "state": expected_state,
                    "status": "contradictory",
                    "reason": "required_state_name_or_order_mismatch",
                    "action": None,
                    "observation": None,
                    "artifact_count": 0,
                }
            )
            if earlier_unmet_index is None:
                earlier_unmet_index = i
            continue

        norm_name = actual_name.strip()
        if norm_name in seen_names:
            integrity.append(
                _issue(
                    "required_states_mismatch",
                    f"Evidence ({label}): site '{sid}' duplicate state '{norm_name}'",
                    site=sid,
                    source=label,
                )
            )
            has_contradiction = True
        seen_names.add(norm_name)

        st_status = entry.get("status")
        if st_status not in ALLOWED_STATE_STATUSES:
            raise InvalidInputError(
                "invalid_state_status",
                f"Evidence ({label}): site '{sid}' required_states[{i}] invalid status {st_status!r}",
            )

        action = entry.get("action") if is_nonempty_str(entry.get("action")) else None
        observation = entry.get("observation") if is_nonempty_str(entry.get("observation")) else None

        if st_status == "passed":
            art_ok, art_err, art_count, art_int, art_recs, miss_reason = _evaluate_artifacts(
                entry.get("artifacts"),
                artifact_root=artifact_root,
                data_origin=data_origin,
                config_id=config_id,
                sid=sid,
                label=label,
                scope=f"state:{i}",
                state_index=i,
            )
            art_records.extend(art_recs)

            if cannot_pass_reason is not None:
                integrity.append(
                    _issue(
                        "contradictory_flags",
                        f"Evidence ({label}): site '{sid}' required_states[{i}] passed contradicts {cannot_pass_reason}",
                        site=sid,
                        source=label,
                        state_index=i,
                    )
                )
                has_contradiction = True
                state_rows.append(
                    {
                        "index": i,
                        "state": expected_state,
                        "status": "contradictory",
                        "reason": f"contradicts_{cannot_pass_reason}",
                        "action": action,
                        "observation": observation,
                        "artifact_count": art_count,
                    }
                )
                if earlier_unmet_index is None:
                    earlier_unmet_index = i
                continue

            if earlier_unmet_index is not None:
                # Only treat as contradictory_state_progression if earlier state was an actual
                # declared failure/block/missing-state (not merely a disk-missing artifact on a passed state).
                earlier_row = state_rows[earlier_unmet_index]
                if earlier_row["reason"] and str(earlier_row["reason"]).startswith("artifact_missing_file:"):
                    if art_int:
                        integrity.extend(art_int)
                        has_contradiction = True
                        state_rows.append(
                            {
                                "index": i,
                                "state": expected_state,
                                "status": "contradictory",
                                "reason": art_err,
                                "action": action,
                                "observation": observation,
                                "artifact_count": art_count,
                            }
                        )
                    elif miss_reason is not None:
                        missing.append(f"required_states[{i}] ('{expected_state}'): {miss_reason}")
                        state_rows.append(
                            {
                                "index": i,
                                "state": expected_state,
                                "status": "insufficient_evidence",
                                "reason": miss_reason,
                                "action": action,
                                "observation": observation,
                                "artifact_count": art_count,
                            }
                        )
                    else:
                        state_rows.append(
                            {
                                "index": i,
                                "state": expected_state,
                                "status": "insufficient_evidence",
                                "reason": f"earlier_state_{earlier_unmet_index}_missing_disk_artifact",
                                "action": action,
                                "observation": observation,
                                "artifact_count": art_count,
                            }
                        )
                    continue
                integrity.append(
                    _issue(
                        "contradictory_state_progression",
                        f"Evidence ({label}): site '{sid}' required_states[{i}] claims 'passed' after earlier unmet state[{earlier_unmet_index}]",
                        site=sid,
                        source=label,
                        state_index=i,
                        earlier_unmet_index=earlier_unmet_index,
                    )
                )
                has_contradiction = True
                state_rows.append(
                    {
                        "index": i,
                        "state": expected_state,
                        "status": "contradictory",
                        "reason": f"passed_after_unmet_state_{earlier_unmet_index}",
                        "action": action,
                        "observation": observation,
                        "artifact_count": art_count,
                    }
                )
                continue

            ev_kind = entry.get("evidence_kind")
            if not is_nonempty_str(ev_kind) or ev_kind.strip().lower() in HEURISTIC_ONLY_EVIDENCE_KINDS:
                integrity.append(
                    _issue(
                        "pseudo_success",
                        f"Evidence ({label}): site '{sid}' required_states[{i}] passed with disallowed/missing evidence_kind={ev_kind!r}",
                        site=sid,
                        source=label,
                        state_index=i,
                    )
                )
                missing.append(f"required_states[{i}] ('{expected_state}'): non-heuristic evidence_kind required")
                state_rows.append(
                    {
                        "index": i,
                        "state": expected_state,
                        "status": "insufficient_evidence",
                        "reason": "pseudo_success_state_evidence_kind",
                        "action": action,
                        "observation": observation,
                        "artifact_count": art_count,
                    }
                )
                if earlier_unmet_index is None:
                    earlier_unmet_index = i
                continue

            if art_int:
                integrity.extend(art_int)
                has_contradiction = True
                state_rows.append(
                    {
                        "index": i,
                        "state": expected_state,
                        "status": "contradictory",
                        "reason": art_err,
                        "action": action,
                        "observation": observation,
                        "artifact_count": art_count,
                    }
                )
                if earlier_unmet_index is None:
                    earlier_unmet_index = i
                continue

            if miss_reason is not None and action is not None and observation is not None:
                missing.append(f"required_states[{i}] ('{expected_state}'): {miss_reason}")
                state_rows.append(
                    {
                        "index": i,
                        "state": expected_state,
                        "status": "insufficient_evidence",
                        "reason": miss_reason,
                        "action": action,
                        "observation": observation,
                        "artifact_count": art_count,
                    }
                )
                if earlier_unmet_index is None:
                    earlier_unmet_index = i
                continue

            if action is None or observation is None or not art_ok:
                problems: list[str] = []
                if action is None:
                    problems.append("missing_action")
                if observation is None:
                    problems.append("missing_observation")
                if not art_ok:
                    problems.append(art_err or "invalid_artifacts")
                reason_code = "pseudo_success_" + "_".join(problems)
                integrity.append(
                    _issue(
                        "pseudo_success",
                        f"Evidence ({label}): site '{sid}' required_states[{i}] passed without complete verifiable evidence ({', '.join(problems)})",
                        site=sid,
                        source=label,
                        state_index=i,
                    )
                )
                missing.append(f"required_states[{i}] ('{expected_state}'): {', '.join(problems)}")
                state_rows.append(
                    {
                        "index": i,
                        "state": expected_state,
                        "status": "insufficient_evidence",
                        "reason": reason_code,
                        "action": action,
                        "observation": observation,
                        "artifact_count": art_count,
                    }
                )
                if earlier_unmet_index is None:
                    earlier_unmet_index = i
                continue

            state_rows.append(
                {
                    "index": i,
                    "state": expected_state,
                    "status": "passed",
                    "reason": None,
                    "action": action,
                    "observation": observation,
                    "artifact_count": art_count,
                }
            )
        else:
            raw_arts = entry.get("artifacts")
            art_count = len(raw_arts) if isinstance(raw_arts, list) else 0
            st_reason = entry.get("reason") if is_nonempty_str(entry.get("reason")) else f"state_{st_status}"
            if st_status == "insufficient_evidence":
                missing.append(f"required_states[{i}] ('{expected_state}'): {st_reason}")
            state_rows.append(
                {
                    "index": i,
                    "state": expected_state,
                    "status": st_status,
                    "reason": st_reason,
                    "action": action,
                    "observation": observation,
                    "artifact_count": art_count,
                }
            )
            if earlier_unmet_index is None:
                earlier_unmet_index = i

    # Determine overall task status from evaluated states + entry continuity.
    from_entry = ev.get("from_entry")
    if from_entry is not None and not is_strict_bool(from_entry):
        raise InvalidInputError("invalid_from_entry", f"Evidence ({label}): site '{sid}' from_entry must be boolean")

    if has_contradiction or len(raw_states) > len(spec.required_states):
        return "contradictory", "required_states_integrity_conflict", state_rows, integrity, missing, art_records

    all_states_passed = all(s["status"] == "passed" for s in state_rows)
    if all_states_passed:
        if from_entry is False:
            return "failed", "direct_url_jump_not_from_entry", state_rows, integrity, missing, art_records
        if from_entry is None:
            missing.append("task: missing explicit from_entry=true confirmation")
            return "insufficient_evidence", "missing_from_entry_confirmation", state_rows, integrity, missing, art_records
        return "passed", None, state_rows, integrity, missing, art_records

    first_unmet = next(s for s in state_rows if s["status"] != "passed")
    st_status = first_unmet["status"]
    if st_status == "blocked":
        return "blocked", f"state_{first_unmet['index']}_{first_unmet['reason']}", state_rows, integrity, missing, art_records
    if st_status in ("failed", "not_reached"):
        return "failed", f"state_{first_unmet['index']}_{first_unmet['reason']}", state_rows, integrity, missing, art_records
    return "insufficient_evidence", f"state_{first_unmet['index']}_{first_unmet['reason']}", state_rows, integrity, missing, art_records


def _evaluate_blind_discipline(
    config_bd: Any,
    doc_bds: list[dict[str, Any]],
    *,
    has_blind_contamination: bool,
) -> dict[str, Any]:
    """Validate blind test discipline metadata cleanly without silently passing unverified runs."""
    all_bds: list[dict[str, Any]] = []
    if config_bd is not None:
        if not isinstance(config_bd, dict):
            raise InvalidInputError("invalid_blind_discipline", "Config blind_discipline must be a JSON object")
        all_bds.append(config_bd)
    all_bds.extend(doc_bds)

    issues: list[dict[str, Any]] = []
    if has_blind_contamination:
        issues.append(
            _issue("blind_discipline_violated", "One or more blind sites were marked as targeted/tuned/contaminated")
        )

    if not all_bds:
        return {
            "status": "violated" if has_blind_contamination else "unverified",
            "passed": False,
            "reason": "blind_site_contaminated" if has_blind_contamination else "missing_blind_discipline_declaration",
            "issues": issues,
        }

    required_true_keys = ("clean_session", "no_targeted_tuning", "first_run_unmodified")
    missing_keys: list[str] = []
    for bd in all_bds:
        if bd.get("contaminated") is True:
            issues.append(_issue("blind_discipline_violated", "blind_discipline.contaminated is true"))
        if "manifest_frozen_before_run" in bd:
            val = bd["manifest_frozen_before_run"]
            if not is_strict_bool(val):
                raise InvalidInputError("invalid_blind_discipline_bool", "manifest_frozen_before_run must be boolean")
            if val is False:
                issues.append(_issue("blind_discipline_violated", "blind_discipline.manifest_frozen_before_run is false"))
        for key in required_true_keys:
            if key not in bd or bd[key] is None:
                missing_keys.append(key)
            else:
                if not is_strict_bool(bd[key]):
                    raise InvalidInputError("invalid_blind_discipline_bool", f"blind_discipline.{key} must be boolean")
                if bd[key] is False:
                    issues.append(_issue("blind_discipline_violated", f"blind_discipline.{key} is false"))

    if issues:
        return {
            "status": "violated",
            "passed": False,
            "reason": issues[0]["message"],
            "issues": issues,
        }
    if missing_keys:
        uniq = sorted(set(missing_keys))
        return {
            "status": "unverified",
            "passed": False,
            "reason": f"missing_blind_discipline_fields:{','.join(uniq)}",
            "issues": [],
        }
    return {
        "status": "passed",
        "passed": True,
        "reason": None,
        "issues": [],
    }


def _build_legacy_telemetry(
    entry_rec: dict[str, Any] | None,
    task_rec: dict[str, Any] | None,
) -> dict[str, Any]:
    out: dict[str, Any] = {
        "meaning": "legacy_smoke_telemetry_only_not_release_proof",
        "has_entry_record": entry_rec is not None,
        "has_round3_tasks_record": task_rec is not None,
    }
    if entry_rec is not None:
        cls = entry_rec.get("classification")
        if cls is None:
            status = entry_rec.get("status")
            if entry_rec.get("exit_code", 0) not in (0, 1) and status is None:
                cls = "driver-timeout" if "timeout" in str(entry_rec.get("error", "")).lower() else "crash-or-signal"
            elif status == "timed out":
                cls = "network-timeout"
            elif status != "ok":
                cls = f"host-{status or 'error'}"
            elif not entry_rec.get("has_frame"):
                cls = "no-frame"
            elif entry_rec.get("uniform_rgb") is not None:
                cls = "uniform-frame"
            else:
                cls = "rendered"
        out["entry"] = {
            "classification": cls,
            "rendered": cls == "rendered",
            "zero_exceptions": cls == "rendered" and entry_rec.get("exceptions", 0) == 0,
            "exceptions": entry_rec.get("exceptions"),
            "status": entry_rec.get("status"),
            "uniform_rgb": entry_rec.get("uniform_rgb"),
        }
    if task_rec is not None:
        out["round3_tasks_heuristic"] = {
            "status": task_rec.get("status"),
            "content_pass": bool(task_rec.get("content_pass", False)),
            "visual_pass": bool(task_rec.get("visual_pass", False)),
            "task_pass": bool(task_rec.get("task_pass", False)),
            "all_pass": bool(task_rec.get("all_pass", False)),
            "external_blocked": bool(task_rec.get("external_blocked", False)),
            "external_reason": task_rec.get("external_reason"),
            "crash": bool(task_rec.get("crash", False)),
            "diff_entry_acted": task_rec.get("diff_entry_acted"),
            "diff_acted_returned": task_rec.get("diff_acted_returned"),
            "box_dy": task_rec.get("box_dy"),
            "frames": task_rec.get("frames"),
            "exceptions": task_rec.get("exceptions"),
        }
    return out


def _summarize_bucket(rows: list[dict[str, Any]], *, frozen_total: int) -> dict[str, Any]:
    content_verified = sum(1 for r in rows if r["verified"]["content_status"] == "passed")
    visual_verified = sum(1 for r in rows if r["verified"]["visual_status"] == "passed")
    task_verified = sum(1 for r in rows if r["verified"]["task_status"] == "passed")
    full_usable = sum(1 for r in rows if r["verified"]["full_usable"])
    external_blocked = sum(1 for r in rows if r["verified"]["external_blocked"])
    crashes = sum(1 for r in rows if r["verified"]["crash"])
    hangs = sum(1 for r in rows if r["verified"]["hang"] is True)
    hangs_unverified = sum(1 for r in rows if r["verified"]["hang"] is None)
    insufficient_evidence = sum(
        1
        for r in rows
        if not r["verified"]["full_usable"]
        and not r["verified"]["crash"]
        and r["verified"]["hang"] is not True
        and not r["verified"]["external_blocked"]
        and (
            r["verified"]["content_status"] == "insufficient_evidence"
            or r["verified"]["visual_status"] == "insufficient_evidence"
            or r["verified"]["task_status"] == "insufficient_evidence"
        )
    )
    verified_failures = sum(
        1
        for r in rows
        if r["verified"]["crash"]
        or r["verified"]["hang"] is True
        or r["verified"]["content_status"] == "failed"
        or r["verified"]["visual_status"] == "failed"
        or r["verified"]["task_status"] == "failed"
    )
    missing_records = sum(
        1
        for r in rows
        if not r["verified"]["has_structured_evidence"]
        and not r["legacy_telemetry"]["has_round3_tasks_record"]
        and not r["legacy_telemetry"]["has_entry_record"]
    )
    permanently_unpassable = sum(
        1
        for r in rows
        if r["verified"]["external_blocked"]
        or r["verified"]["crash"]
        or r["verified"]["hang"] is True
        or r["verified"]["content_status"] in ("failed", "contradictory")
        or r["verified"]["visual_status"] in ("failed", "contradictory")
        or r["verified"]["task_status"] in ("failed", "contradictory")
        or bool(r["verified"]["integrity_issues"])
    )
    # Informational non-external-blocked denominator (NEVER used for release gate pass).
    measurable = frozen_total - external_blocked
    # Legacy heuristic counts preserved separately.
    legacy_tasks_all = sum(
        1
        for r in rows
        if r["legacy_telemetry"].get("round3_tasks_heuristic", {}).get("all_pass") is True
    )
    legacy_tasks_content = sum(
        1
        for r in rows
        if r["legacy_telemetry"].get("round3_tasks_heuristic", {}).get("content_pass") is True
    )
    legacy_tasks_visual = sum(
        1
        for r in rows
        if r["legacy_telemetry"].get("round3_tasks_heuristic", {}).get("visual_pass") is True
    )
    legacy_tasks_task = sum(
        1
        for r in rows
        if r["legacy_telemetry"].get("round3_tasks_heuristic", {}).get("task_pass") is True
    )
    legacy_entry_rendered = sum(
        1 for r in rows if r["legacy_telemetry"].get("entry", {}).get("rendered") is True
    )

    first_unmet_site = next((r for r in rows if not r["verified"]["full_usable"]), None)
    first_unmet = None
    if first_unmet_site is not None:
        first_unmet = {
            "site": first_unmet_site["site"],
            "name": first_unmet_site["name"],
            "group": first_unmet_site["group"],
            "category": first_unmet_site["category"],
            "blind": first_unmet_site["blind"],
            "reason": first_unmet_site["verified"]["first_unmet_reason"],
            "first_unmet_state": first_unmet_site["verified"]["first_unmet_state"],
        }

    return {
        "frozen_denominator": frozen_total,
        "verified": {
            "content_passed": content_verified,
            "visual_passed": visual_verified,
            "task_passed": task_verified,
            "full_usable": full_usable,
            "verified_failures": verified_failures,
            "external_blocked": external_blocked,
            "insufficient_evidence": insufficient_evidence,
            "missing_records": missing_records,
            "crashes": crashes,
            "hangs": hangs,
            "hangs_unverified": hangs_unverified,
            "max_possible_if_unverified_pass": max(0, frozen_total - permanently_unpassable),
        },
        "informational_non_external_blocked": {
            "informational_only": True,
            "measurable_denominator": measurable,
            "full_usable_rate": round(full_usable / measurable, 4) if measurable > 0 else 0.0,
        },
        "legacy_telemetry": {
            "entry_rendered": legacy_entry_rendered,
            "round3_tasks_content_heuristic": legacy_tasks_content,
            "round3_tasks_visual_heuristic": legacy_tasks_visual,
            "round3_tasks_task_heuristic": legacy_tasks_task,
            "round3_tasks_all_heuristic": legacy_tasks_all,
        },
        "first_unmet": first_unmet,
    }


def _check_threshold(actual: int, required: int, denominator: int, max_possible: int) -> dict[str, Any]:
    if actual >= required:
        status = "passed"
    elif max_possible < required:
        status = "failed"
    else:
        status = "insufficient_evidence"
    return {
        "actual": actual,
        "required": required,
        "denominator": denominator,
        "deficit": max(0, required - actual),
        "max_possible_if_unverified_pass": max_possible,
        "passed": status == "passed",
        "status": status,
    }


def evaluate_config_sites(
    config_input: dict[str, Any],
    manifest: FrozenManifest,
) -> dict[str, Any]:
    """Evaluate all 100 frozen sites for a single desktop configuration."""
    if not isinstance(config_input, dict):
        raise InvalidInputError("invalid_config_input", "Configuration input must be a JSON object")

    config_id_raw = config_input.get("config") if "config" in config_input else config_input.get("config_id")
    if not is_nonempty_str(config_id_raw):
        raise InvalidInputError("missing_config_id", "Configuration input missing non-empty 'config'/'config_id'")
    config_id = config_id_raw.strip()

    integrity_issues: list[dict[str, Any]] = []
    if config_id.lower() in FORBIDDEN_CONFIG_NAMES or config_input.get("is_union") is True:
        integrity_issues.append(
            _issue(
                "cross_config_union_forbidden",
                f"Cross-config union '{config_id}' cannot be used as a desktop configuration",
                config=config_id,
            )
        )
        expected_platform, expected_backend = None, None
    elif config_id not in CONFIG_SPECS:
        integrity_issues.append(
            _issue(
                "unknown_config",
                f"Unknown desktop configuration '{config_id}' (expected one of {list(CONFIG_SPECS)})",
                config=config_id,
            )
        )
        expected_platform, expected_backend = None, None
    else:
        expected_platform, expected_backend = CONFIG_SPECS[config_id]

    if expected_platform is not None and config_input.get("platform") is not None:
        if normalize_platform(config_input["platform"]) != expected_platform:
            integrity_issues.append(
                _issue(
                    "cross_config_mix",
                    f"Config '{config_id}' platform '{config_input['platform']}' mismatches '{expected_platform}'",
                    config=config_id,
                )
            )
    if expected_backend is not None and config_input.get("backend") is not None:
        if normalize_backend(config_input["backend"]) != expected_backend:
            integrity_issues.append(
                _issue(
                    "cross_config_mix",
                    f"Config '{config_id}' backend '{config_input['backend']}' mismatches '{expected_backend}'",
                    config=config_id,
                )
            )

    cfg_origin = config_input.get("data_origin")
    if cfg_origin is not None and cfg_origin not in ALLOWED_DATA_ORIGINS:
        raise InvalidInputError(
            "invalid_data_origin",
            f"Config '{config_id}' data_origin must be 'measured' or 'synthetic' (got {cfg_origin!r})",
        )

    # Ingest legacy round3_tasks inputs.
    task_batches: list[tuple[str, str | None, Any]] = []
    for key, corpus in (("dev_tasks", "dev"), ("blind_tasks", "blind"), ("tasks", None)):
        if key in config_input and config_input[key] is not None:
            task_batches.append((key, corpus, config_input[key]))
    tasks_by_site, task_issues, task_site_issues = _ingest_legacy_records(
        task_batches,
        manifest,
        kind="round3_tasks",
        config_id=config_id,
        expected_platform=expected_platform,
        expected_backend=expected_backend,
    )
    integrity_issues.extend(task_issues)

    # Cross-check optional legacy task summaries.
    for sum_key, rec_key in (
        ("dev_tasks_summary", "dev_tasks"),
        ("blind_tasks_summary", "blind_tasks"),
        ("tasks_summary", "tasks"),
    ):
        if config_input.get(sum_key) is not None and isinstance(config_input.get(rec_key), list):
            integrity_issues.extend(
                _cross_check_legacy_summary(
                    config_input[sum_key],
                    config_input[rec_key],
                    kind="round3_tasks",
                    label=sum_key,
                )
            )

    # Ingest legacy round3_entry inputs.
    entry_batches: list[tuple[str, str | None, Any]] = []
    for key, corpus in (("dev_entries", "dev"), ("blind_entries", "blind"), ("entries", None)):
        if key in config_input and config_input[key] is not None:
            entry_batches.append((key, corpus, config_input[key]))
    entries_by_site, entry_issues, entry_site_issues = _ingest_legacy_records(
        entry_batches,
        manifest,
        kind="round3_entry",
        config_id=config_id,
        expected_platform=expected_platform,
        expected_backend=expected_backend,
    )
    integrity_issues.extend(entry_issues)

    for sum_key, rec_key in (
        ("dev_entries_summary", "dev_entries"),
        ("blind_entries_summary", "blind_entries"),
        ("entries_summary", "entries"),
    ):
        if config_input.get(sum_key) is not None and isinstance(config_input.get(rec_key), list):
            integrity_issues.extend(
                _cross_check_legacy_summary(
                    config_input[sum_key],
                    config_input[rec_key],
                    kind="round3_entry",
                    label=sum_key,
                )
            )

    # Ingest structured verifiable evidence documents.
    ev_docs: list[tuple[str, Any]] = []
    for key in ("dev_evidence", "blind_evidence", "evidence"):
        val = config_input.get(key)
        if val is None:
            continue
        if isinstance(val, list):
            for i, item in enumerate(val):
                ev_docs.append((f"{key}[{i}]", item))
        else:
            ev_docs.append((key, val))

    # Resolve optional local artifact_root for this config (attached by CLI or programmatic tests).
    cfg_artifact_root: Path | None = None
    raw_cfg_root = config_input.get("_artifact_root")
    if raw_cfg_root is None:
        raw_cfg_root = config_input.get("artifact_root")
    if raw_cfg_root is not None:
        if isinstance(raw_cfg_root, Path):
            cfg_artifact_root = raw_cfg_root
        elif is_nonempty_str(raw_cfg_root):
            cfg_artifact_root = Path(raw_cfg_root.strip())
        else:
            raise InvalidInputError("invalid_artifact_root", f"Config '{config_id}' artifact_root must be a path")

    ev_by_site, ev_issues, ev_site_issues, ev_meta = _ingest_evidence_documents(
        ev_docs,
        manifest,
        config_id=config_id,
        expected_platform=expected_platform,
        expected_backend=expected_backend,
        default_artifact_root=cfg_artifact_root,
    )
    integrity_issues.extend(ev_issues)

    cfg_git = config_input.get("runtime_git")
    if cfg_git is not None:
        if not is_nonempty_str(cfg_git):
            raise InvalidInputError("invalid_runtime_git", f"Config '{config_id}' runtime_git must be non-empty string")
        all_gits = set(ev_meta["runtime_gits"]) | {cfg_git.strip()}
        if len(all_gits) > 1:
            integrity_issues.append(
                _issue(
                    "build_mismatch_within_config",
                    f"Config '{config_id}' runtime_git '{cfg_git}' disagrees with evidence builds: {sorted(all_gits)}",
                    config=config_id,
                    runtime_gits=sorted(all_gits),
                )
            )

    # Resolve config data_origin and check consistency.
    origins_seen = set(ev_meta["data_origins"])
    if cfg_origin is not None:
        origins_seen.add(cfg_origin)
    if len(origins_seen) > 1:
        integrity_issues.append(
            _issue(
                "mixed_data_origin",
                f"Config '{config_id}' mixes data_origins: {sorted(origins_seen)}",
                config=config_id,
            )
        )
        resolved_origin = "mixed"
    elif len(origins_seen) == 1:
        resolved_origin = next(iter(origins_seen))
    else:
        resolved_origin = "unspecified"

    # Evaluate every site in frozen manifest order.
    site_results: list[dict[str, Any]] = []
    config_artifact_records: list[dict[str, Any]] = []
    has_blind_contamination = any(
        i["code"] == "blind_discipline_violated" for i in integrity_issues
    )

    for spec in manifest.all_sites:
        sid = spec.site_id
        entry_rec = entries_by_site.get(sid)
        task_rec = tasks_by_site.get(sid)
        ev_rec = ev_by_site.get(sid)

        site_integrity: list[dict[str, Any]] = []
        site_integrity.extend(entry_site_issues.get(sid, []))
        site_integrity.extend(task_site_issues.get(sid, []))
        site_integrity.extend(ev_site_issues.get(sid, []))

        legacy_tel = _build_legacy_telemetry(entry_rec, task_rec)
        missing_items: list[str] = []

        if ev_rec is not None:
            ev_label = ev_rec.get("_doc_label", "evidence")
            for bfield in ("crash", "hang", "external_blocked"):
                if bfield in ev_rec and ev_rec[bfield] is not None and not is_strict_bool(ev_rec[bfield]):
                    raise InvalidInputError(
                        "invalid_bool_field",
                        f"Evidence ({ev_label}): site '{sid}' field '{bfield}' must be boolean",
                    )

            crash = bool(ev_rec.get("crash", False))
            hang: bool | None = ev_rec["hang"] if "hang" in ev_rec and ev_rec["hang"] is not None else None
            ext_blocked = bool(ev_rec.get("external_blocked", False))
            ext_reason = ev_rec.get("external_reason") if is_nonempty_str(ev_rec.get("external_reason")) else None
            ev_status = ev_rec.get("status")
            ev_exit = ev_rec.get("exit_code")
            ev_title = ev_rec.get("title", "") if isinstance(ev_rec.get("title"), str) else ""
            ev_fe = ev_rec.get("first_exception", "") if isinstance(ev_rec.get("first_exception"), str) else ""

            if ev_exit is not None and not is_strict_int(ev_exit):
                raise InvalidInputError("invalid_exit_code", f"Evidence ({ev_label}): site '{sid}' exit_code must be integer")

            if not crash and ev_exit is not None and ev_exit < 0:
                err = _issue(
                    "contradictory_flags",
                    f"Evidence ({ev_label}): site '{sid}' crash=false contradicts negative signal exit_code={ev_exit}",
                    site=sid,
                    source=ev_label,
                )
                integrity_issues.append(err)
                site_integrity.append(err)
                crash = True

            if ev_exit is not None and ev_exit != 0 and ev_status == "ok":
                err = _issue(
                    "contradictory_flags",
                    f"Evidence ({ev_label}): site '{sid}' status='ok' contradicts non-zero exit_code={ev_exit}",
                    site=sid,
                    source=ev_label,
                )
                integrity_issues.append(err)
                site_integrity.append(err)

            if not ext_blocked and ext_reason is not None:
                err = _issue(
                    "contradictory_flags",
                    f"Evidence ({ev_label}): site '{sid}' external_blocked=false contradicts external_reason='{ext_reason}'",
                    site=sid,
                    source=ev_label,
                )
                integrity_issues.append(err)
                site_integrity.append(err)

            if not ext_blocked and (CAPTCHA_PATTERN.search(ev_title) or CAPTCHA_PATTERN.search(ev_fe)):
                err = _issue(
                    "contradictory_flags",
                    f"Evidence ({ev_label}): site '{sid}' title/exception matches CAPTCHA while external_blocked=false",
                    site=sid,
                    source=ev_label,
                )
                integrity_issues.append(err)
                site_integrity.append(err)

            # Cross-check against legacy task record if both exist and share same run_id (or legacy crashed).
            if task_rec is not None:
                same_run = (
                    task_rec.get("run_id") is None
                    or task_rec.get("run_id") == ev_rec.get("_doc_run_id")
                )
                if same_run and task_rec.get("crash") is True and not crash:
                    err = _issue(
                        "contradictory_flags",
                        f"Site '{sid}': legacy round3_tasks reports crash=true while evidence reports crash=false",
                        site=sid,
                    )
                    integrity_issues.append(err)
                    site_integrity.append(err)
                    crash = True
                if same_run and task_rec.get("entry_uniform") is not None:
                    vis_obj = ev_rec.get("visual")
                    if isinstance(vis_obj, dict) and vis_obj.get("status") == "passed":
                        err = _issue(
                            "contradictory_flags",
                            f"Site '{sid}': legacy round3_tasks reports solid entry_uniform while evidence claims visual passed",
                            site=sid,
                        )
                        integrity_issues.append(err)
                        site_integrity.append(err)

            cannot_pass_reason: str | None = None
            if crash:
                cannot_pass_reason = "crash"
            elif hang is True:
                cannot_pass_reason = "hang"
            elif ext_blocked:
                cannot_pass_reason = "external_blocked"
            elif ev_status is not None and ev_status != "ok":
                cannot_pass_reason = f"status_{ev_status}"
            elif ev_exit is not None and ev_exit != 0:
                cannot_pass_reason = f"exit_code_{ev_exit}"

            ev_root: Path | None = ev_rec.get("_artifact_root")
            ev_origin = str(ev_rec.get("_doc_data_origin") or resolved_origin)
            content_status, content_reason, c_int, c_miss, c_arts = _evaluate_content_pillar(
                ev_rec,
                sid=sid,
                label=ev_label,
                config_id=config_id,
                artifact_root=ev_root,
                data_origin=ev_origin,
                cannot_pass_reason=cannot_pass_reason,
            )
            visual_status, visual_reason, v_int, v_miss, v_arts = _evaluate_visual_pillar(
                ev_rec,
                sid=sid,
                label=ev_label,
                config_id=config_id,
                artifact_root=ev_root,
                data_origin=ev_origin,
                cannot_pass_reason=cannot_pass_reason,
            )
            task_status, task_reason, state_rows, t_int, t_miss, t_arts = _evaluate_required_states(
                ev_rec,
                spec,
                label=ev_label,
                config_id=config_id,
                artifact_root=ev_root,
                data_origin=ev_origin,
                cannot_pass_reason=cannot_pass_reason,
            )
            site_arts = c_arts + v_arts + t_arts
            config_artifact_records.extend(site_arts)
            if any(a["disk_status"] == "unverified_in_memory" for a in site_arts):
                missing_items.append("artifacts: in-memory references cannot be verified on disk for measured release sign-off")
            for err in c_int + v_int + t_int:
                integrity_issues.append(err)
                site_integrity.append(err)
            missing_items.extend(c_miss + v_miss + t_miss)

            # Check optional redundant boolean flags on evidence record for contradictions.
            derived_map = {
                "content_pass": content_status == "passed",
                "visual_pass": visual_status == "passed",
                "task_pass": task_status == "passed",
                "all_pass": (
                    content_status == "passed"
                    and visual_status == "passed"
                    and task_status == "passed"
                    and cannot_pass_reason is None
                ),
            }
            for flag_name, derived_val in derived_map.items():
                if flag_name in ev_rec and ev_rec[flag_name] is not None:
                    if not is_strict_bool(ev_rec[flag_name]):
                        raise InvalidInputError(
                            "invalid_bool_field",
                            f"Evidence ({ev_label}): site '{sid}' {flag_name} must be boolean",
                        )
                    if ev_rec[flag_name] is True and not derived_val:
                        err = _issue(
                            "contradictory_flags",
                            f"Evidence ({ev_label}): site '{sid}' declares {flag_name}=true contradicting verified state/pillar evidence",
                            site=sid,
                            source=ev_label,
                            field=flag_name,
                        )
                        integrity_issues.append(err)
                        site_integrity.append(err)

            if hang is None:
                missing_items.append("stability: explicit hang=false/true observation missing for site")

            full_usable = (
                content_status == "passed"
                and visual_status == "passed"
                and task_status == "passed"
                and not crash
                and hang is not True
                and not ext_blocked
                and len(site_integrity) == 0
            )
        else:
            # Legacy telemetry only or completely missing record.
            crash = bool(
                (task_rec is not None and task_rec.get("crash") is True)
                or (
                    entry_rec is not None
                    and legacy_tel.get("entry", {}).get("classification") == "crash-or-signal"
                )
            )
            hang = None
            ext_blocked = bool(
                (task_rec is not None and task_rec.get("external_blocked") is True)
                or (
                    entry_rec is not None
                    and legacy_tel.get("entry", {}).get("classification") in ("network-timeout", "driver-timeout")
                )
            )
            ext_reason = None
            if task_rec is not None and is_nonempty_str(task_rec.get("external_reason")):
                ext_reason = task_rec["external_reason"].strip()
            elif entry_rec is not None and legacy_tel.get("entry", {}).get("classification") in (
                "network-timeout",
                "driver-timeout",
            ):
                ext_reason = legacy_tel["entry"]["classification"]

            if task_rec is None and entry_rec is None:
                base_status = "insufficient_evidence"
                base_reason = "missing_site_record"
                missing_items.append("site: no test output or verifiable evidence provided")
            elif crash:
                base_status = "failed"
                base_reason = "crash"
                missing_items.append("site: crashed; requires fix and full verifiable evidence rerun")
            elif ext_blocked:
                base_status = "blocked"
                base_reason = f"external_blocked:{ext_reason or 'unknown'}"
                missing_items.append(
                    f"site: externally blocked ({ext_reason or 'unknown'}); retained in frozen denominator"
                )
            else:
                # Legacy round3_tasks / round3_entry ran without crash/block, but heuristic checks
                # (entry non-uniform, scroll, repaint, frame diff) cannot prove required_states or dual-ref visual.
                base_status = "insufficient_evidence"
                base_reason = "legacy_heuristic_only_insufficient_for_release_gate"
                missing_items.extend(
                    [
                        "content: legacy round3_tasks nodes/title check cannot prove frozen content blocks",
                        "visual: legacy non-uniform 3-checkpoint check cannot prove Blink/WebKit visual alignment",
                        "required_states: legacy scroll/repaint/diff telemetry cannot prove site-specific main task or required_states",
                        "stability: explicit hang=false/true observation missing",
                    ]
                )

            content_status = base_status
            content_reason = base_reason
            visual_status = base_status
            visual_reason = base_reason
            task_status = base_status
            task_reason = base_reason
            state_rows = [
                {
                    "index": i,
                    "state": st,
                    "status": "blocked" if ext_blocked else ("failed" if crash else "insufficient_evidence"),
                    "reason": base_reason,
                    "action": None,
                    "observation": None,
                    "artifact_count": 0,
                }
                for i, st in enumerate(spec.required_states)
            ]
            full_usable = False

        # Compute state progression drill-down (last_passed -> first_unmet -> remaining).
        last_passed_state = None
        first_unmet_state = None
        remaining_states: list[dict[str, Any]] = []
        for srow in state_rows:
            if first_unmet_state is None:
                if srow["status"] == "passed":
                    last_passed_state = {"index": srow["index"], "state": srow["state"]}
                else:
                    first_unmet_state = {
                        "index": srow["index"],
                        "state": srow["state"],
                        "status": srow["status"],
                        "reason": srow["reason"],
                    }
            else:
                remaining_states.append(
                    {"index": srow["index"], "state": srow["state"], "status": srow["status"]}
                )

        # Compute deterministic single top-level first_unmet_reason for this site.
        first_unmet_reason: str | None = None
        if not full_usable:
            if site_integrity:
                first_unmet_reason = f"integrity:{site_integrity[0]['code']}"
            elif crash:
                first_unmet_reason = "crash"
            elif hang is True:
                first_unmet_reason = "hang"
            elif ext_blocked:
                first_unmet_reason = f"external_blocked:{ext_reason or 'unknown'}"
            elif ev_rec is None and task_rec is None and entry_rec is None:
                first_unmet_reason = "missing_site_record"
            elif ev_rec is None:
                first_unmet_reason = "legacy_heuristic_only_insufficient_for_release_gate"
            elif task_status != "passed":
                first_unmet_reason = f"task:{task_reason}"
            elif content_status != "passed":
                first_unmet_reason = f"content:{content_reason}"
            elif visual_status != "passed":
                first_unmet_reason = f"visual:{visual_reason}"
            else:
                first_unmet_reason = "unmet_unknown"

        site_results.append(
            {
                "site": sid,
                "name": spec.name,
                "group": spec.group,
                "category": spec.category,
                "region": spec.region,
                "blind": spec.blind,
                "url": spec.url,
                "task": spec.task,
                "legacy_telemetry": legacy_tel,
                "verified": {
                    "has_structured_evidence": ev_rec is not None,
                    "crash": crash,
                    "hang": hang,
                    "external_blocked": ext_blocked,
                    "external_reason": ext_reason,
                    "content_status": content_status,
                    "content_reason": content_reason,
                    "visual_status": visual_status,
                    "visual_reason": visual_reason,
                    "task_status": task_status,
                    "task_reason": task_reason,
                    "full_usable": full_usable,
                    "required_states": state_rows,
                    "last_passed_state": last_passed_state,
                    "first_unmet_state": first_unmet_state,
                    "remaining_states": remaining_states,
                    "first_unmet_reason": first_unmet_reason,
                    "missing_evidence": missing_items,
                    "integrity_issues": site_integrity,
                },
            }
        )

    # Check within-config artifact scoping/reuse (cross-site, duplicate state snapshots, unscoped containers).
    reuse_issues, shared_container_valid = _check_config_artifact_reuse(
        config_artifact_records,
        site_results,
        config_id=config_id,
    )
    integrity_issues.extend(reuse_issues)

    # Summarize artifact disk verification status for this config.
    art_summary = _summarize_config_artifacts(
        config_artifact_records,
        data_origin=resolved_origin,
        reuse_issue_count=len(reuse_issues),
        shared_container_valid=shared_container_valid,
    )

    # Evaluate blind discipline for this config.
    blind_disc = _evaluate_blind_discipline(
        config_input.get("blind_discipline"),
        ev_meta["blind_disciplines"],
        has_blind_contamination=has_blind_contamination,
    )
    if blind_disc["status"] == "violated":
        for bd_err in blind_disc["issues"]:
            if bd_err not in integrity_issues:
                integrity_issues.append(bd_err)

    # Stratification summaries (all with frozen full denominators).
    dev_rows = [r for r in site_results if not r["blind"]]
    blind_rows = [r for r in site_results if r["blind"]]
    general_rows = [r for r in site_results if r["group"] == "general"]
    specialized_rows = [r for r in site_results if r["group"] == "specialized"]
    general_blind_rows = [r for r in blind_rows if r["group"] == "general"]
    specialized_blind_rows = [r for r in blind_rows if r["group"] == "specialized"]

    strata = {
        "overall": _summarize_bucket(site_results, frozen_total=100),
        "dev": _summarize_bucket(dev_rows, frozen_total=80),
        "blind": _summarize_bucket(blind_rows, frozen_total=20),
        "general": _summarize_bucket(general_rows, frozen_total=80),
        "specialized": _summarize_bucket(specialized_rows, frozen_total=20),
        "general_blind": _summarize_bucket(general_blind_rows, frozen_total=16),
        "specialized_blind": _summarize_bucket(specialized_blind_rows, frozen_total=4),
    }

    categories: dict[str, dict[str, Any]] = {}
    for cat in EXPECTED_GENERAL_CATEGORIES:
        cat_rows = [r for r in site_results if r["category"] == cat]
        cat_summary = _summarize_bucket(cat_rows, frozen_total=10)
        cat_summary["group"] = "general"
        cat_summary["plan_category_check"] = _check_threshold(
            cat_summary["verified"]["full_usable"],
            PLAN_STRATIFIED_THRESHOLDS["general_category_full_usable_min"],
            PLAN_STRATIFIED_THRESHOLDS["general_category_denominator"],
            cat_summary["verified"]["max_possible_if_unverified_pass"],
        )
        categories[cat] = cat_summary

    for cat in EXPECTED_SPECIALIZED_CATEGORIES:
        cat_rows = [r for r in site_results if r["category"] == cat]
        cat_summary = _summarize_bucket(cat_rows, frozen_total=5)
        cat_summary["group"] = "specialized"
        cat_summary["plan_category_check"] = None
        categories[cat] = cat_summary

    # Profile A: REPORT.md overall 90/100 + blind 18/20.
    overall_v = strata["overall"]["verified"]
    blind_v = strata["blind"]["verified"]
    report_overall_check = _check_threshold(
        overall_v["full_usable"],
        REPORT_THRESHOLDS["overall_full_usable_min"],
        REPORT_THRESHOLDS["overall_denominator"],
        overall_v["max_possible_if_unverified_pass"],
    )
    report_blind_check = _check_threshold(
        blind_v["full_usable"],
        REPORT_THRESHOLDS["blind_full_usable_min"],
        REPORT_THRESHOLDS["blind_denominator"],
        blind_v["max_possible_if_unverified_pass"],
    )
    if blind_disc["status"] != "passed":
        report_blind_check["blind_discipline_status"] = blind_disc["status"]
        report_blind_check["passed"] = False
        if blind_disc["status"] == "violated":
            report_blind_check["status"] = "failed"
        elif report_blind_check["status"] == "passed":
            report_blind_check["status"] = "insufficient_evidence"
    else:
        report_blind_check["blind_discipline_status"] = "passed"

    report_gate_checks = {
        "overall_90_of_100": report_overall_check,
        "blind_18_of_20": report_blind_check,
    }
    report_gate_status = _combine_check_statuses(
        [c["status"] for c in report_gate_checks.values()],
        has_integrity_violation=bool(integrity_issues),
    )
    report_gate = {
        "source": REPORT_THRESHOLDS["source"],
        "status": report_gate_status,
        "passed": report_gate_status == "passed",
        "checks": report_gate_checks,
        "first_unmet": _first_unmet_check(report_gate_checks),
    }

    # Profile B: modern-web-validation-plan.md stratified recommendations.
    gen_v = strata["general"]["verified"]
    gen_blind_v = strata["general_blind"]["verified"]
    gen_content_unpassable = sum(
        1
        for r in general_rows
        if r["verified"]["external_blocked"]
        or r["verified"]["crash"]
        or r["verified"]["hang"] is True
        or r["verified"]["content_status"] in ("failed", "contradictory")
        or bool(r["verified"]["integrity_issues"])
    )
    gen_content_max = max(0, 80 - gen_content_unpassable)
    plan_checks: dict[str, dict[str, Any]] = {
        "general_content_76_of_80": _check_threshold(
            gen_v["content_passed"],
            PLAN_STRATIFIED_THRESHOLDS["general_content_min"],
            PLAN_STRATIFIED_THRESHOLDS["general_denominator"],
            gen_content_max,
        ),
        "general_full_usable_72_of_80": _check_threshold(
            gen_v["full_usable"],
            PLAN_STRATIFIED_THRESHOLDS["general_full_usable_min"],
            PLAN_STRATIFIED_THRESHOLDS["general_denominator"],
            gen_v["max_possible_if_unverified_pass"],
        ),
        "general_blind_14_of_16": _check_threshold(
            gen_blind_v["full_usable"],
            PLAN_STRATIFIED_THRESHOLDS["general_blind_full_usable_min"],
            PLAN_STRATIFIED_THRESHOLDS["general_blind_denominator"],
            gen_blind_v["max_possible_if_unverified_pass"],
        ),
    }
    if blind_disc["status"] != "passed":
        plan_checks["general_blind_14_of_16"]["blind_discipline_status"] = blind_disc["status"]
        plan_checks["general_blind_14_of_16"]["passed"] = False
        if blind_disc["status"] == "violated":
            plan_checks["general_blind_14_of_16"]["status"] = "failed"
        elif plan_checks["general_blind_14_of_16"]["status"] == "passed":
            plan_checks["general_blind_14_of_16"]["status"] = "insufficient_evidence"
    else:
        plan_checks["general_blind_14_of_16"]["blind_discipline_status"] = "passed"

    cat_checks = {cat: categories[cat]["plan_category_check"] for cat in EXPECTED_GENERAL_CATEGORIES}
    all_plan_statuses = [c["status"] for c in plan_checks.values()] + [
        c["status"] for c in cat_checks.values() if c is not None
    ]
    plan_gate_status = _combine_check_statuses(
        all_plan_statuses,
        has_integrity_violation=bool(integrity_issues),
    )
    first_unmet_plan = _first_unmet_check(plan_checks)
    if first_unmet_plan is None:
        for cat in EXPECTED_GENERAL_CATEGORIES:
            cc = cat_checks[cat]
            if cc is not None and not cc["passed"]:
                first_unmet_plan = {
                    "check": f"category:{cat}:8_of_10",
                    "status": cc["status"],
                    "actual": cc["actual"],
                    "required": cc["required"],
                    "denominator": cc["denominator"],
                    "first_unmet_site": categories[cat]["first_unmet"],
                }
                break

    plan_stratified_gate = {
        "source": PLAN_STRATIFIED_THRESHOLDS["source"],
        "status": plan_gate_status,
        "passed": plan_gate_status == "passed",
        "checks": plan_checks,
        "general_category_checks": cat_checks,
        "specialized_disclosure": {
            "frozen_denominator": 20,
            "full_usable": strata["specialized"]["verified"]["full_usable"],
            "external_blocked": strata["specialized"]["verified"]["external_blocked"],
            "verified_failures": strata["specialized"]["verified"]["verified_failures"],
            "insufficient_evidence": strata["specialized"]["verified"]["insufficient_evidence"],
            "categories": {
                cat: {
                    "full_usable": categories[cat]["verified"]["full_usable"],
                    "denominator": 5,
                    "first_unmet": categories[cat]["first_unmet"],
                }
                for cat in EXPECTED_SPECIALIZED_CATEGORIES
            },
        },
        "first_unmet": first_unmet_plan,
    }

    # Stability gate (0 crashes + 0 hangs, with explicit hang verification status).
    crash_sites = [r["site"] for r in site_results if r["verified"]["crash"]]
    hang_sites = [r["site"] for r in site_results if r["verified"]["hang"] is True]
    hang_unverified_sites = [r["site"] for r in site_results if r["verified"]["hang"] is None]
    if crash_sites or hang_sites:
        stability_status = "failed"
    elif hang_unverified_sites or overall_v["missing_records"] > 0:
        stability_status = "unverified"
    else:
        stability_status = "passed"
    stability_gate = {
        "status": stability_status,
        "passed": stability_status == "passed",
        "crashes": len(crash_sites),
        "crash_sites": crash_sites,
        "hangs": len(hang_sites),
        "hang_sites": hang_sites,
        "hangs_unverified_count": len(hang_unverified_sites),
        "hangs_verified": len(hang_unverified_sites) == 0 and overall_v["missing_records"] == 0,
    }

    # Reason breakdown for next-stage remediation handoff.
    reason_counter = Counter(
        r["verified"]["first_unmet_reason"]
        for r in site_results
        if not r["verified"]["full_usable"] and r["verified"]["first_unmet_reason"] is not None
    )

    first_unmet_config = None
    if integrity_issues:
        first_unmet_config = {
            "scope": "integrity",
            "code": integrity_issues[0]["code"],
            "message": integrity_issues[0]["message"],
        }
    elif not stability_gate["passed"]:
        first_unmet_config = {
            "scope": "stability",
            "status": stability_gate["status"],
            "crashes": stability_gate["crashes"],
            "hangs": stability_gate["hangs"],
            "hangs_unverified_count": stability_gate["hangs_unverified_count"],
        }
    elif not blind_disc["passed"]:
        first_unmet_config = {
            "scope": "blind_discipline",
            "status": blind_disc["status"],
            "reason": blind_disc["reason"],
        }
    elif not report_gate["passed"]:
        first_unmet_config = {
            "scope": "report_gate",
            "detail": report_gate["first_unmet"],
        }
    elif not plan_stratified_gate["passed"]:
        first_unmet_config = {
            "scope": "plan_stratified_gate",
            "detail": plan_stratified_gate["first_unmet"],
        }
    elif art_summary["status"] == "unverified":
        first_unmet_config = {
            "scope": "artifact_verification",
            "status": art_summary["status"],
            "missing_files_count": art_summary["missing_files_count"],
            "in_memory_unverified_count": art_summary["in_memory_unverified_count"],
        }

    return {
        "config": config_id,
        "platform": expected_platform,
        "backend": expected_backend,
        "data_origin": resolved_origin,
        "provenance": {
            "runtime_gits": ev_meta["runtime_gits"],
            "config_runtime_git": cfg_git.strip() if is_nonempty_str(cfg_git) else None,
            "dev_run_ids": ev_meta["dev_run_ids"],
            "blind_run_ids": ev_meta["blind_run_ids"],
            "missing_corpus_sha_docs": ev_meta["missing_corpus_sha_docs"],
        },
        "artifact_verification": art_summary,
        "artifact_inventory": config_artifact_records,
        "integrity": {
            "passed": len(integrity_issues) == 0,
            "issue_count": len(integrity_issues),
            "issues": integrity_issues,
        },
        "blind_discipline": blind_disc,
        "stability_gate": stability_gate,
        "report_gate": report_gate,
        "plan_stratified_gate": plan_stratified_gate,
        "strata": strata,
        "categories": categories,
        "unmet_reason_counts": dict(reason_counter.most_common()),
        "first_unmet": first_unmet_config,
        "sites": site_results,
    }


def _combine_check_statuses(statuses: list[str], *, has_integrity_violation: bool) -> str:
    if has_integrity_violation:
        return "integrity_violation"
    if any(s == "failed" for s in statuses):
        return "failed"
    if any(s in ("insufficient_evidence", "unverified") for s in statuses):
        return "insufficient_evidence"
    return "passed"


def _first_unmet_check(checks: dict[str, dict[str, Any]]) -> dict[str, Any] | None:
    for name, chk in checks.items():
        if not chk.get("passed"):
            return {
                "check": name,
                "status": chk.get("status"),
                "actual": chk.get("actual"),
                "required": chk.get("required"),
                "denominator": chk.get("denominator"),
                "deficit": chk.get("deficit"),
            }
    return None


def _check_config_artifact_reuse(
    records: list[dict[str, Any]],
    site_results: list[dict[str, Any]],
    *,
    config_id: str,
) -> tuple[list[dict[str, Any]], int]:
    """Detect abusive artifact reuse within a single config while allowing scoped shared containers."""
    issues: list[dict[str, Any]] = []
    sites_by_id = {s["site"]: s for s in site_results}
    shared_container_valid = 0

    def _record_site_issue(affected_sites: list[str], err: dict[str, Any]) -> None:
        issues.append(err)
        for sid in affected_sites:
            s_obj = sites_by_id.get(sid)
            if s_obj is None:
                continue
            s_obj["verified"]["integrity_issues"].append(err)
            s_obj["verified"]["full_usable"] = False
            if s_obj["verified"]["first_unmet_reason"] is None:
                s_obj["verified"]["first_unmet_reason"] = f"integrity:{err['code']}"

    # 1. Cross-site reuse: distinct sites must never share the same artifact path or sha256.
    by_path: dict[str, list[dict[str, Any]]] = defaultdict(list)
    by_sha: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for rec in records:
        path_key = rec["resolved_path"] or rec["path"]
        by_path[path_key].append(rec)
        by_sha[rec["sha256"]].append(rec)

    flagged_cross_site_pairs: set[tuple[str, str]] = set()
    for path_key, group in by_path.items():
        distinct_sites = sorted({r["site"] for r in group})
        if len(distinct_sites) > 1:
            pair_key = ("path", path_key)
            if pair_key not in flagged_cross_site_pairs:
                flagged_cross_site_pairs.add(pair_key)
                _record_site_issue(
                    distinct_sites,
                    _issue(
                        "artifact_cross_site_reuse",
                        f"Config '{config_id}': artifact path '{group[0]['path']}' is reused across {len(distinct_sites)} distinct sites ({', '.join(distinct_sites[:5])})",
                        config=config_id,
                        path=group[0]["path"],
                        sites=distinct_sites[:10],
                    ),
                )

    for sha_val, group in by_sha.items():
        distinct_sites = sorted({r["site"] for r in group})
        if len(distinct_sites) > 1:
            # Avoid duplicate spam if the exact same group was already flagged on identical path.
            distinct_paths = {r["resolved_path"] or r["path"] for r in group}
            if len(distinct_paths) == 1 and ("path", next(iter(distinct_paths))) in flagged_cross_site_pairs:
                continue
            _record_site_issue(
                distinct_sites,
                _issue(
                    "artifact_cross_site_reuse",
                    f"Config '{config_id}': artifact sha256 '{sha_val[:12]}...' is duplicated across {len(distinct_sites)} distinct sites ({', '.join(distinct_sites[:5])})",
                    config=config_id,
                    sha256=sha_val,
                    sites=distinct_sites[:10],
                ),
            )

    # 2. Within-site multi-state & pillar reuse checks.
    by_site: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for rec in records:
        by_site[rec["site"]].append(rec)

    for sid, s_recs in by_site.items():
        state_recs = [r for r in s_recs if r["state_index"] is not None]

        # Group state artifacts by path and by sha256 to catch duplicate snapshots vs valid shared containers.
        st_by_key: dict[tuple[str, str], list[dict[str, Any]]] = defaultdict(list)
        for r in state_recs:
            st_by_key[("path", r["resolved_path"] or r["path"])].append(r)
            st_by_key[("sha256", r["sha256"])].append(r)

        checked_state_groups: set[tuple[str, ...]] = set()
        for (dim, key_val), grp in st_by_key.items():
            distinct_states = sorted({r["state_index"] for r in grp})
            if len(distinct_states) <= 1:
                continue
            sig = tuple(sorted({f"{r['state_index']}:{r['path']}:{r['sha256']}" for r in grp}))
            if sig in checked_state_groups:
                continue
            checked_state_groups.add(sig)

            all_container = all(r["kind"] in SHARED_CONTAINER_ARTIFACT_KINDS for r in grp)
            if not all_container:
                _record_site_issue(
                    [sid],
                    _issue(
                        "artifact_duplicate_state_snapshot",
                        f"Config '{config_id}' site '{sid}': non-container snapshot ({dim}='{key_val[:32]}') reused across distinct required_states {distinct_states}",
                        config=config_id,
                        site=sid,
                        states=distinct_states,
                    ),
                )
            else:
                # Shared container (e.g. host_log, box_trace, replay_recording) is allowed across
                # states of the same site ONLY if every state provides a distinct non-empty locator.
                locators_per_state: dict[int, set[str]] = defaultdict(set)
                missing_loc_states: list[int] = []
                for r in grp:
                    st_idx = int(r["state_index"])
                    if r["locator"] is None:
                        missing_loc_states.append(st_idx)
                    else:
                        locators_per_state[st_idx].add(r["locator"])
                all_locs = [loc for locs in locators_per_state.values() for loc in locs]
                if missing_loc_states or len(set(all_locs)) < len(distinct_states):
                    _record_site_issue(
                        [sid],
                        _issue(
                            "artifact_unscoped_multi_state_reuse",
                            f"Config '{config_id}' site '{sid}': shared container artifact '{grp[0]['path']}' reused across states {distinct_states} without distinct per-state locator/checkpoint",
                            config=config_id,
                            site=sid,
                            path=grp[0]["path"],
                            states=distinct_states,
                        ),
                    )
                else:
                    shared_container_valid += 1

        # Non-container visual snapshot cannot reuse the exact same sha256 as content or state snapshots.
        vis_non_container_shas = {
            r["sha256"]
            for r in s_recs
            if r["scope"] == "visual" and r["kind"] not in SHARED_CONTAINER_ARTIFACT_KINDS
        }
        other_non_container_shas = {
            r["sha256"]
            for r in s_recs
            if r["scope"] != "visual" and r["kind"] not in SHARED_CONTAINER_ARTIFACT_KINDS
        }
        overlap_shas = vis_non_container_shas & other_non_container_shas
        if overlap_shas:
            sample_sha = sorted(overlap_shas)[0]
            _record_site_issue(
                [sid],
                _issue(
                    "artifact_duplicate_pillar_snapshot",
                    f"Config '{config_id}' site '{sid}': visual snapshot sha256 '{sample_sha[:12]}...' duplicates content/state snapshot",
                    config=config_id,
                    site=sid,
                    sha256=sample_sha,
                ),
            )

    return issues, shared_container_valid


def _summarize_config_artifacts(
    records: list[dict[str, Any]],
    *,
    data_origin: str,
    reuse_issue_count: int,
    shared_container_valid: int,
) -> dict[str, Any]:
    total = len(records)
    disk_verified = sum(1 for r in records if r["disk_status"] == "verified")
    missing_files = sum(1 for r in records if r["disk_status"] == "missing_file")
    in_memory = sum(1 for r in records if r["disk_status"] == "unverified_in_memory")
    unverified_synth = sum(1 for r in records if r["disk_status"] == "unverified_synthetic")
    integrity_errors = sum(
        1
        for r in records
        if r["disk_status"]
        in ("artifact_sha256_mismatch", "artifact_empty_file", "artifact_path_outside_root", "artifact_unreadable")
    )
    if integrity_errors > 0 or reuse_issue_count > 0:
        status = "integrity_violation"
    elif data_origin == "measured":
        status = "passed" if (total > 0 and missing_files == 0 and in_memory == 0) else "unverified"
    elif data_origin == "synthetic":
        status = "passed" if (total > 0 and disk_verified == total) else "unverified_synthetic"
    else:
        status = "unverified"
    return {
        "status": status,
        "passed": status == "passed",
        "total_references": total,
        "disk_verified_count": disk_verified,
        "missing_files_count": missing_files,
        "in_memory_unverified_count": in_memory,
        "unverified_synthetic_count": unverified_synth,
        "integrity_error_count": integrity_errors,
        "reuse_violation_count": reuse_issue_count,
        "shared_container_valid_count": shared_container_valid,
    }
