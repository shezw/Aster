# Aster | Round 3 offline release-gate schemas, constants, and manifest checks | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Immutable thresholds, strict JSON parsing, and frozen manifest validation."""

from __future__ import annotations

from collections.abc import Mapping
from dataclasses import dataclass
import hashlib
import json
import math
from pathlib import Path
import re
from types import MappingProxyType
from typing import Any


SCHEMA_VERSION = "aster.round3.release_gate.report/v1"
EVIDENCE_SCHEMA_VERSION = "aster.round3.release_gate.evidence/v1"
BUNDLE_SCHEMA_VERSION = "aster.round3.release_gate.bundle/v1"

# Discriminative process exit codes (do not overload PASS with synthetic or incomplete runs).
EXIT_RELEASE_PASS = 0
EXIT_GATE_FAILED = 2
EXIT_INSUFFICIENT_EVIDENCE = 3
EXIT_INTEGRITY_VIOLATION = 4
EXIT_INVALID_INPUT = 5
EXIT_SYNTHETIC_ALL_GATES_MET = 6

REQUIRED_CONFIGS: tuple[str, ...] = (
    "mac-cairo",
    "mac-thorvg",
    "linux-cairo",
    "linux-thorvg",
)

CONFIG_SPECS = MappingProxyType(
    {
        "mac-cairo": ("macos", "cairo"),
        "mac-thorvg": ("macos", "thorvg"),
        "linux-cairo": ("linux", "cairo"),
        "linux-thorvg": ("linux", "thorvg"),
    }
)

FORBIDDEN_CONFIG_NAMES: frozenset[str] = frozenset(
    {
        "union",
        "all",
        "all-configs",
        "all_configs",
        "combined",
        "merged",
        "four-config-union",
        "four_config_union",
        "四配置并集",
    }
)

VALID_BACKENDS: frozenset[str] = frozenset({"cairo", "thorvg"})
PLATFORM_ALIASES = MappingProxyType(
    {
        "macos": "macos",
        "mac": "macos",
        "darwin": "macos",
        "linux": "linux",
    }
)

# Frozen Round 3 sample invariants (80 dev + 20 blind = 100 sites).
EXPECTED_DEV_COUNT = 80
EXPECTED_BLIND_COUNT = 20
EXPECTED_TOTAL_COUNT = 100
EXPECTED_GENERAL_COUNT = 80
EXPECTED_SPECIALIZED_COUNT = 20
EXPECTED_GENERAL_DEV_PER_CAT = 8
EXPECTED_GENERAL_BLIND_PER_CAT = 2
EXPECTED_GENERAL_TOTAL_PER_CAT = 10
EXPECTED_SPECIALIZED_DEV_PER_CAT = 4
EXPECTED_SPECIALIZED_BLIND_PER_CAT = 1
EXPECTED_SPECIALIZED_TOTAL_PER_CAT = 5
MIN_REQUIRED_STATES_PER_SITE = 3

EXPECTED_GENERAL_CATEGORIES: tuple[str, ...] = (
    "搜索与门户",
    "资讯",
    "文档知识",
    "博客与内容发布",
    "商品目录",
    "表单服务",
    "社区",
    "交互工具",
)

EXPECTED_SPECIALIZED_CATEGORIES: tuple[str, ...] = (
    "音视频",
    "地图",
    "3D",
    "Wasm 应用",
)

# Threshold Profile A: docs/reports/modern-web-round3/REPORT.md
# and docs/architecture/modern-web-validation-plan.md (line 250).
# Immutable by design: CLI cannot weaken or override release gates.
REPORT_THRESHOLDS = MappingProxyType(
    {
        "source": "docs/reports/modern-web-round3/REPORT.md",
        "overall_full_usable_min": 90,
        "overall_denominator": 100,
        "blind_full_usable_min": 18,
        "blind_denominator": 20,
    }
)

# Threshold Profile B: docs/architecture/modern-web-validation-plan.md (line 245).
PLAN_STRATIFIED_THRESHOLDS = MappingProxyType(
    {
        "source": "docs/architecture/modern-web-validation-plan.md",
        "general_content_min": 76,
        "general_full_usable_min": 72,
        "general_denominator": 80,
        "general_category_full_usable_min": 8,
        "general_category_denominator": 10,
        "general_blind_full_usable_min": 14,
        "general_blind_denominator": 16,
    }
)

# Companion mandatory release gates: docs/architecture/modern-web-validation-plan.md (lines 245-246).
COMPANION_THRESHOLDS = MappingProxyType(
    {
        "source": "docs/architecture/modern-web-validation-plan.md",
        "max_crashes": 0,
        "max_hangs": 0,
        "visual_effects_total": 40,
        "visual_effects_aligned_min": 40,
        "visual_effects_calibration_cases": ("03-800", "12-800", "27-800", "31-800"),
        "controlled_apps_required": ("form", "react", "vue", "hydrate", "async", "live"),
        "controlled_apps_formats": ("directory", "astp"),
        "controlled_apps_visual_states_per_config": 22,
        "controlled_apps_min_repeats": 50,
        "perf_feedback_p95_max_ms": 100.0,
        "perf_motion_frame_interval_p95_max_ms": 33.3,
        "perf_startup_engines": ("aster", "blink", "webkit"),
        "perf_startup_cases": ("cold-20", "warm-20", "cold-200", "warm-200"),
    }
)

HEURISTIC_ONLY_EVIDENCE_KINDS: frozenset[str] = frozenset(
    {
        "heuristic_only",
        "round3_tasks_heuristic",
        "round3_entry_heuristic",
        "entry_only",
        "non_uniform_only",
        "scroll_only",
        "repaint_only",
        "frame_diff_only",
        "single_screen_heuristic",
        "telemetry_only",
        "unverified",
        "none",
    }
)

ALLOWED_STATE_STATUSES: frozenset[str] = frozenset(
    {
        "passed",
        "failed",
        "blocked",
        "not_reached",
        "insufficient_evidence",
    }
)

ALLOWED_PILLAR_STATUSES: frozenset[str] = frozenset(
    {
        "passed",
        "failed",
        "blocked",
        "insufficient_evidence",
    }
)

ALLOWED_DATA_ORIGINS: frozenset[str] = frozenset({"measured", "synthetic"})

CAPTCHA_PATTERN = re.compile(
    r"安全验证|百度安全验证|Just a moment|Attention Required|"
    r"Cloudflare Turnstile|Verify you are human|Access Denied",
    re.I,
)

_SHA256_RE = re.compile(r"^[0-9a-fA-F]{64}$")
_URL_SCHEME_RE = re.compile(r"^[a-zA-Z][a-zA-Z0-9+.-]*:")
_WIN_DRIVE_RE = re.compile(r"^[a-zA-Z]:")
_SAFE_ARTIFACT_KINDS_FORBIDDEN = HEURISTIC_ONLY_EVIDENCE_KINDS | frozenset({"pseudo", "placeholder"})

# Canonical frozen manifests shipped in this repository (read-only authenticity anchor).
CANONICAL_DEV_MANIFEST: Path = Path(__file__).resolve().parents[1] / "round3_dev_sites.json"
CANONICAL_BLIND_MANIFEST: Path = Path(__file__).resolve().parents[1] / "round3_blind_sites.json"

# Container artifact kinds that may legitimately back multiple states of the SAME (config, site)
# when each reusing state provides a distinct locator/slice (e.g. checkpoint, line_range, frame_index).
SHARED_CONTAINER_ARTIFACT_KINDS: frozenset[str] = frozenset(
    {
        "host_log",
        "box_trace",
        "frame_trace",
        "navigation_trace",
        "replay_recording",
        "video_webp",
        "dom_snapshot",
        "capture_bundle",
    }
)

# Trace/metadata/comparison artifacts that carry config-specific provenance and must not share
# identical SHA-256 across different desktop configurations.
CROSS_CONFIG_UNIQUE_METADATA_KINDS: frozenset[str] = frozenset(
    {
        "host_log",
        "box_trace",
        "frame_trace",
        "navigation_trace",
        "replay_recording",
        "reference_compare",
        "dom_snapshot",
        "capture_bundle",
    }
)

ARTIFACT_LOCATOR_FIELDS: tuple[str, ...] = (
    "locator",
    "checkpoint",
    "frame_index",
    "line_range",
    "region",
    "anchor",
    "selector",
)


class InvalidInputError(ValueError):
    """Raised when input JSON, CLI arguments, or frozen manifests are structurally malformed."""

    def __init__(self, code: str, message: str, *, path: str | None = None, detail: Any = None) -> None:
        super().__init__(message)
        self.code = code
        self.message = message
        self.path = path
        self.detail = detail


@dataclass(frozen=True)
class SiteSpec:
    """Single frozen site entry from round3_dev_sites.json or round3_blind_sites.json."""

    site_id: str
    group: str
    category: str
    region: str
    blind: bool
    name: str
    url: str
    task: str
    required_states: tuple[str, ...]
    manifest_index: int

    def to_dict(self) -> dict[str, Any]:
        return {
            "id": self.site_id,
            "group": self.group,
            "category": self.category,
            "region": self.region,
            "blind": self.blind,
            "name": self.name,
            "url": self.url,
            "task": self.task,
            "required_states": list(self.required_states),
        }


@dataclass(frozen=True)
class FrozenManifest:
    """Validated frozen 100-site Round 3 manifest (80 dev + 20 blind)."""

    dev_sites: tuple[SiteSpec, ...]
    blind_sites: tuple[SiteSpec, ...]
    all_sites: tuple[SiteSpec, ...]
    by_id: Mapping[str, SiteSpec]
    dev_sha256: str
    blind_sha256: str
    combined_sha256: str
    dev_label: str
    blind_label: str
    matches_canonical_frozen: bool = True
    canonical_dev_sha256: str | None = None
    canonical_blind_sha256: str | None = None
    canonical_mismatch_reasons: tuple[str, ...] = ()


def is_strict_bool(value: Any) -> bool:
    return isinstance(value, bool)


def is_strict_int(value: Any) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def is_strict_number(value: Any) -> bool:
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def is_nonempty_str(value: Any) -> bool:
    return isinstance(value, str) and len(value.strip()) > 0


def is_valid_sha256(value: Any) -> bool:
    return isinstance(value, str) and bool(_SHA256_RE.fullmatch(value.strip()))


def normalize_platform(value: Any) -> str | None:
    if not isinstance(value, str):
        return None
    return PLATFORM_ALIASES.get(value.strip().lower())


def normalize_backend(value: Any) -> str | None:
    if not isinstance(value, str):
        return None
    v = value.strip().lower()
    return v if v in VALID_BACKENDS else None


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _reject_json_constant(token: str) -> Any:
    raise InvalidInputError(
        "malformed_json_constant",
        f"Non-standard JSON numeric constant '{token}' is forbidden",
    )


def _reject_duplicate_json_keys(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    obj: dict[str, Any] = {}
    for key, value in pairs:
        if key in obj:
            raise InvalidInputError(
                "duplicate_json_key",
                f"Duplicate JSON object key '{key}' is forbidden",
                detail={"key": key},
            )
        obj[key] = value
    return obj


def load_json_strict(path: Path) -> Any:
    """Load local UTF-8 JSON strictly: no NaN/Infinity, no duplicate keys, no code execution."""
    if not isinstance(path, Path):
        path = Path(path)
    if not path.exists():
        raise InvalidInputError("missing_file", f"Input file does not exist: {path.name}", path=str(path))
    if not path.is_file():
        raise InvalidInputError("not_a_file", f"Input path is not a regular file: {path.name}", path=str(path))
    try:
        raw_text = path.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as exc:
        raise InvalidInputError("unreadable_file", f"Failed to read UTF-8 file {path.name}: {exc}", path=str(path)) from exc
    try:
        return json.loads(
            raw_text,
            parse_constant=_reject_json_constant,
            object_pairs_hook=_reject_duplicate_json_keys,
        )
    except InvalidInputError as exc:
        if exc.path is None:
            exc.path = str(path)
        raise
    except json.JSONDecodeError as exc:
        raise InvalidInputError(
            "invalid_json",
            f"Malformed JSON in {path.name} at line {exc.lineno}, col {exc.colno}: {exc.msg}",
            path=str(path),
        ) from exc


def validate_relative_artifact_path(ref: Any) -> tuple[bool, str]:
    """Validate that an artifact path is a safe relative local path (no URL, absolute, or '..')."""
    if not is_nonempty_str(ref):
        return False, "artifact_missing_path_or_ref"
    raw = ref.strip()
    if "\x00" in raw:
        return False, "artifact_path_nul_byte"
    if _URL_SCHEME_RE.match(raw):
        return False, "artifact_path_url_forbidden"
    if _WIN_DRIVE_RE.match(raw) or raw.startswith("/") or raw.startswith("\\"):
        return False, "artifact_path_absolute_forbidden"
    parts = [p for p in re.split(r"[\\/]+", raw) if p != ""]
    if not parts:
        return False, "artifact_missing_path_or_ref"
    if any(p == ".." for p in parts):
        return False, "artifact_path_traversal_forbidden"
    norm = "/".join(p for p in parts if p != ".")
    if not norm:
        return False, "artifact_missing_path_or_ref"
    return True, norm


def extract_artifact_locator(artifact: dict[str, Any]) -> str | None:
    """Extract a canonical slice/checkpoint locator for shared container artifacts."""
    parts: list[str] = []
    for field in ARTIFACT_LOCATOR_FIELDS:
        if field not in artifact or artifact[field] is None:
            continue
        val = artifact[field]
        if is_nonempty_str(val):
            parts.append(f"{field}={val.strip()}")
        elif is_strict_int(val) and val >= 0:
            parts.append(f"{field}={val}")
        elif isinstance(val, list) and len(val) > 0 and all(
            is_strict_int(x) or is_nonempty_str(x) for x in val
        ):
            parts.append(f"{field}={','.join(str(x).strip() for x in val)}")
    return "|".join(parts) if parts else None


def validate_artifact_ref(artifact: Any) -> tuple[bool, str | None]:
    """Check that a single artifact reference is concrete, safe, traceable, and non-heuristic."""
    if not isinstance(artifact, dict):
        return False, "artifact_must_be_object"
    kind = artifact.get("kind")
    if not is_nonempty_str(kind):
        return False, "artifact_missing_kind"
    norm_kind = kind.strip().lower()
    if norm_kind in _SAFE_ARTIFACT_KINDS_FORBIDDEN:
        return False, f"artifact_disallowed_kind:{norm_kind}"
    ref = artifact.get("path") if "path" in artifact else artifact.get("ref")
    ok_path, path_or_err = validate_relative_artifact_path(ref)
    if not ok_path:
        return False, path_or_err
    digest = artifact.get("sha256")
    if not is_valid_sha256(digest):
        return False, "artifact_missing_valid_sha256"
    return True, None


def verify_artifact_on_disk(artifact: dict[str, Any], artifact_root: Path) -> dict[str, Any]:
    """Verify that a local artifact exists within artifact_root, is non-empty, and matches sha256."""
    ref = artifact.get("path") if "path" in artifact else artifact.get("ref")
    ok_path, norm_or_err = validate_relative_artifact_path(ref)
    if not ok_path:
        return {
            "status": "integrity_violation",
            "code": "artifact_path_outside_root",
            "reason": norm_or_err,
            "resolved_path": None,
        }
    root_resolved = artifact_root.resolve()
    target = (root_resolved / Path(norm_or_err)).resolve()
    try:
        inside = target.is_relative_to(root_resolved)
    except AttributeError:
        inside = str(target).startswith(str(root_resolved) + "/") or target == root_resolved
    if not inside or target == root_resolved:
        return {
            "status": "integrity_violation",
            "code": "artifact_path_outside_root",
            "reason": f"resolved_path_escapes_artifact_root:{norm_or_err}",
            "resolved_path": target,
        }
    if not target.exists() or not target.is_file():
        return {
            "status": "missing",
            "code": "artifact_missing_file",
            "reason": f"missing_file:{norm_or_err}",
            "resolved_path": target,
        }
    try:
        data = target.read_bytes()
    except OSError as exc:
        return {
            "status": "integrity_violation",
            "code": "artifact_unreadable",
            "reason": f"unreadable_file:{norm_or_err}:{exc}",
            "resolved_path": target,
        }
    if len(data) == 0:
        return {
            "status": "integrity_violation",
            "code": "artifact_empty_file",
            "reason": f"empty_file:{norm_or_err}",
            "resolved_path": target,
        }
    actual_sha = sha256_bytes(data)
    declared_sha = str(artifact.get("sha256", "")).strip().lower()
    if actual_sha.lower() != declared_sha:
        return {
            "status": "integrity_violation",
            "code": "artifact_sha256_mismatch",
            "reason": f"sha256_mismatch:{norm_or_err}",
            "resolved_path": target,
            "expected_sha256": declared_sha,
            "actual_sha256": actual_sha,
        }
    return {
        "status": "verified",
        "code": None,
        "reason": None,
        "resolved_path": target,
        "actual_sha256": actual_sha,
        "size_bytes": len(data),
    }


def _parse_manifest_entries(raw: Any, *, expected_blind: bool, expected_count: int, label: str) -> tuple[SiteSpec, ...]:
    if not isinstance(raw, list):
        raise InvalidInputError("invalid_manifest_type", f"Manifest {label} must be a JSON array", path=label)
    if len(raw) != expected_count:
        raise InvalidInputError(
            "invalid_manifest_count",
            f"Manifest {label} must contain exactly {expected_count} sites (got {len(raw)})",
            path=label,
        )
    specs: list[SiteSpec] = []
    seen_ids: set[str] = set()
    for idx, item in enumerate(raw):
        if not isinstance(item, dict):
            raise InvalidInputError("invalid_manifest_entry", f"Manifest {label}[{idx}] must be an object", path=label)
        for field in ("id", "group", "category", "region", "name", "url", "task"):
            if not is_nonempty_str(item.get(field)):
                raise InvalidInputError(
                    "invalid_manifest_field",
                    f"Manifest {label}[{idx}] missing non-empty string '{field}'",
                    path=label,
                )
        blind_val = item.get("blind")
        if not is_strict_bool(blind_val) or blind_val is not expected_blind:
            raise InvalidInputError(
                "invalid_manifest_blind_flag",
                f"Manifest {label}[{idx}] ('{item['id']}') must have blind={expected_blind}",
                path=label,
            )
        group_val = item["group"].strip()
        if group_val not in ("general", "specialized"):
            raise InvalidInputError(
                "invalid_manifest_group",
                f"Manifest {label}[{idx}] ('{item['id']}') has unknown group '{group_val}'",
                path=label,
            )
        states_raw = item.get("required_states")
        if not isinstance(states_raw, list) or len(states_raw) < MIN_REQUIRED_STATES_PER_SITE:
            raise InvalidInputError(
                "invalid_manifest_states",
                f"Manifest {label}[{idx}] ('{item['id']}') must list at least {MIN_REQUIRED_STATES_PER_SITE} required_states",
                path=label,
            )
        states_clean: list[str] = []
        seen_states: set[str] = set()
        for s_idx, st in enumerate(states_raw):
            if not is_nonempty_str(st):
                raise InvalidInputError(
                    "invalid_manifest_state_item",
                    f"Manifest {label}[{idx}] ('{item['id']}') required_states[{s_idx}] must be a non-empty string",
                    path=label,
                )
            st_norm = st.strip()
            if st_norm in seen_states:
                raise InvalidInputError(
                    "duplicate_manifest_state",
                    f"Manifest {label}[{idx}] ('{item['id']}') has duplicate required_state '{st_norm}'",
                    path=label,
                )
            seen_states.add(st_norm)
            states_clean.append(st_norm)

        site_id = item["id"].strip()
        if site_id in seen_ids:
            raise InvalidInputError(
                "duplicate_manifest_id",
                f"Duplicate site id '{site_id}' in manifest {label}",
                path=label,
            )
        seen_ids.add(site_id)
        specs.append(
            SiteSpec(
                site_id=site_id,
                group=group_val,
                category=item["category"].strip(),
                region=item["region"].strip(),
                blind=blind_val,
                name=item["name"].strip(),
                url=item["url"].strip(),
                task=item["task"].strip(),
                required_states=tuple(states_clean),
                manifest_index=idx,
            )
        )
    return tuple(specs)


def load_frozen_manifests(dev_path: Path, blind_path: Path) -> FrozenManifest:
    """Load and verify the frozen Round 3 dev (80) and blind (20) site manifests."""
    dev_raw = load_json_strict(dev_path)
    blind_raw = load_json_strict(blind_path)

    dev_bytes = dev_path.read_bytes()
    blind_bytes = blind_path.read_bytes()
    dev_sha = sha256_bytes(dev_bytes)
    blind_sha = sha256_bytes(blind_bytes)
    combined_sha = sha256_bytes((dev_sha + ":" + blind_sha).encode("ascii"))

    dev_sites = _parse_manifest_entries(
        dev_raw,
        expected_blind=False,
        expected_count=EXPECTED_DEV_COUNT,
        label=dev_path.name,
    )
    blind_sites = _parse_manifest_entries(
        blind_raw,
        expected_blind=True,
        expected_count=EXPECTED_BLIND_COUNT,
        label=blind_path.name,
    )

    overlap = {s.site_id for s in dev_sites} & {s.site_id for s in blind_sites}
    if overlap:
        raise InvalidInputError(
            "manifest_dev_blind_overlap",
            f"Dev and blind manifests share duplicate site IDs: {sorted(overlap)}",
        )

    # Verify exact stratified category composition.
    dev_gen_cats: dict[str, int] = {}
    dev_spec_cats: dict[str, int] = {}
    for s in dev_sites:
        if s.group == "general":
            dev_gen_cats[s.category] = dev_gen_cats.get(s.category, 0) + 1
        else:
            dev_spec_cats[s.category] = dev_spec_cats.get(s.category, 0) + 1

    blind_gen_cats: dict[str, int] = {}
    blind_spec_cats: dict[str, int] = {}
    for s in blind_sites:
        if s.group == "general":
            blind_gen_cats[s.category] = blind_gen_cats.get(s.category, 0) + 1
        else:
            blind_spec_cats[s.category] = blind_spec_cats.get(s.category, 0) + 1

    expected_gen_set = set(EXPECTED_GENERAL_CATEGORIES)
    expected_spec_set = set(EXPECTED_SPECIALIZED_CATEGORIES)
    if set(dev_gen_cats) != expected_gen_set or any(
        dev_gen_cats[c] != EXPECTED_GENERAL_DEV_PER_CAT for c in expected_gen_set
    ):
        raise InvalidInputError(
            "manifest_dev_general_stratification_error",
            f"Dev general categories must have {EXPECTED_GENERAL_DEV_PER_CAT} sites each: {dev_gen_cats}",
        )
    if set(dev_spec_cats) != expected_spec_set or any(
        dev_spec_cats[c] != EXPECTED_SPECIALIZED_DEV_PER_CAT for c in expected_spec_set
    ):
        raise InvalidInputError(
            "manifest_dev_specialized_stratification_error",
            f"Dev specialized categories must have {EXPECTED_SPECIALIZED_DEV_PER_CAT} sites each: {dev_spec_cats}",
        )
    if set(blind_gen_cats) != expected_gen_set or any(
        blind_gen_cats[c] != EXPECTED_GENERAL_BLIND_PER_CAT for c in expected_gen_set
    ):
        raise InvalidInputError(
            "manifest_blind_general_stratification_error",
            f"Blind general categories must have {EXPECTED_GENERAL_BLIND_PER_CAT} sites each: {blind_gen_cats}",
        )
    if set(blind_spec_cats) != expected_spec_set or any(
        blind_spec_cats[c] != EXPECTED_SPECIALIZED_BLIND_PER_CAT for c in expected_spec_set
    ):
        raise InvalidInputError(
            "manifest_blind_specialized_stratification_error",
            f"Blind specialized categories must have {EXPECTED_SPECIALIZED_BLIND_PER_CAT} sites each: {blind_spec_cats}",
        )

    all_sites = dev_sites + blind_sites
    by_id = MappingProxyType({s.site_id: s for s in all_sites})

    # Verify authenticity against the canonical frozen manifests shipped in this repository.
    matches_canonical = True
    canonical_dev_sha: str | None = None
    canonical_blind_sha: str | None = None
    mismatch_reasons: list[str] = []
    if not CANONICAL_DEV_MANIFEST.is_file() or not CANONICAL_BLIND_MANIFEST.is_file():
        matches_canonical = False
        mismatch_reasons.append("canonical_frozen_manifest_missing")
    else:
        canonical_dev_sha = sha256_bytes(CANONICAL_DEV_MANIFEST.read_bytes())
        canonical_blind_sha = sha256_bytes(CANONICAL_BLIND_MANIFEST.read_bytes())
        if dev_sha != canonical_dev_sha:
            matches_canonical = False
            mismatch_reasons.append(
                f"dev_manifest_differs_from_canonical_frozen(got={dev_sha[:12]},expected={canonical_dev_sha[:12]})"
            )
            _append_manifest_diff_reasons(
                dev_sites,
                _parse_manifest_entries(
                    load_json_strict(CANONICAL_DEV_MANIFEST),
                    expected_blind=False,
                    expected_count=EXPECTED_DEV_COUNT,
                    label=CANONICAL_DEV_MANIFEST.name,
                ),
                prefix="dev",
                out=mismatch_reasons,
            )
        if blind_sha != canonical_blind_sha:
            matches_canonical = False
            mismatch_reasons.append(
                f"blind_manifest_differs_from_canonical_frozen(got={blind_sha[:12]},expected={canonical_blind_sha[:12]})"
            )
            _append_manifest_diff_reasons(
                blind_sites,
                _parse_manifest_entries(
                    load_json_strict(CANONICAL_BLIND_MANIFEST),
                    expected_blind=True,
                    expected_count=EXPECTED_BLIND_COUNT,
                    label=CANONICAL_BLIND_MANIFEST.name,
                ),
                prefix="blind",
                out=mismatch_reasons,
            )

    return FrozenManifest(
        dev_sites=dev_sites,
        blind_sites=blind_sites,
        all_sites=all_sites,
        by_id=by_id,
        dev_sha256=dev_sha,
        blind_sha256=blind_sha,
        combined_sha256=combined_sha,
        dev_label=dev_path.name,
        blind_label=blind_path.name,
        matches_canonical_frozen=matches_canonical,
        canonical_dev_sha256=canonical_dev_sha,
        canonical_blind_sha256=canonical_blind_sha,
        canonical_mismatch_reasons=tuple(mismatch_reasons),
    )


def _append_manifest_diff_reasons(
    supplied: tuple[SiteSpec, ...],
    canonical: tuple[SiteSpec, ...],
    *,
    prefix: str,
    out: list[str],
) -> None:
    sup_map = {s.site_id: s for s in supplied}
    can_map = {s.site_id: s for s in canonical}
    added = sorted(set(sup_map) - set(can_map))
    removed = sorted(set(can_map) - set(sup_map))
    if added:
        out.append(f"{prefix}_manifest_added_ids:{','.join(added[:5])}")
    if removed:
        out.append(f"{prefix}_manifest_removed_ids:{','.join(removed[:5])}")
    changed = 0
    for sid in sorted(set(sup_map) & set(can_map)):
        if sup_map[sid].to_dict() != can_map[sid].to_dict():
            if changed < 5:
                out.append(f"{prefix}_manifest_modified_site:{sid}")
            changed += 1
