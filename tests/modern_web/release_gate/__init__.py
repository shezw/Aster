# Aster | Round 3 100-site offline release-gate verifier package | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Offline release-gate verification for Aster Round 3 100-site validation."""

from .companions import (
    evaluate_controlled_apps,
    evaluate_performance,
    evaluate_release_bundle,
    evaluate_visual_effects,
)
from .report import render_summary_text
from .schema import (
    BUNDLE_SCHEMA_VERSION,
    CANONICAL_BLIND_MANIFEST,
    CANONICAL_DEV_MANIFEST,
    COMPANION_THRESHOLDS,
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
    PLAN_STRATIFIED_THRESHOLDS,
    REPORT_THRESHOLDS,
    REQUIRED_CONFIGS,
    SCHEMA_VERSION,
    FrozenManifest,
    InvalidInputError,
    SiteSpec,
    load_frozen_manifests,
    load_json_strict,
)
from .site_eval import evaluate_config_sites

__all__ = [
    "BUNDLE_SCHEMA_VERSION",
    "CANONICAL_BLIND_MANIFEST",
    "CANONICAL_DEV_MANIFEST",
    "COMPANION_THRESHOLDS",
    "CONFIG_SPECS",
    "EVIDENCE_SCHEMA_VERSION",
    "EXIT_GATE_FAILED",
    "EXIT_INSUFFICIENT_EVIDENCE",
    "EXIT_INTEGRITY_VIOLATION",
    "EXIT_INVALID_INPUT",
    "EXIT_RELEASE_PASS",
    "EXIT_SYNTHETIC_ALL_GATES_MET",
    "EXPECTED_GENERAL_CATEGORIES",
    "EXPECTED_SPECIALIZED_CATEGORIES",
    "PLAN_STRATIFIED_THRESHOLDS",
    "REPORT_THRESHOLDS",
    "REQUIRED_CONFIGS",
    "SCHEMA_VERSION",
    "FrozenManifest",
    "InvalidInputError",
    "SiteSpec",
    "evaluate_config_sites",
    "evaluate_controlled_apps",
    "evaluate_performance",
    "evaluate_release_bundle",
    "evaluate_visual_effects",
    "load_frozen_manifests",
    "load_json_strict",
    "render_summary_text",
]
