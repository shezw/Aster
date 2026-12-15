# Aster | Deterministic human-readable summary renderer for Round 3 release gate | 2026-12-16
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Render machine-evaluated Round 3 release-gate JSON into a traceable Markdown/text summary."""

from __future__ import annotations

from typing import Any

from .schema import EXPECTED_GENERAL_CATEGORIES, EXPECTED_SPECIALIZED_CATEGORIES, REQUIRED_CONFIGS


def _fmt_status(status: str) -> str:
    return {
        "passed": "PASS",
        "failed": "FAIL",
        "unverified": "UNVERIFIED",
        "unverified_synthetic": "UNVERIFIED_SYNTHETIC",
        "insufficient_evidence": "INSUFFICIENT_EVIDENCE",
        "integrity_violation": "INTEGRITY_VIOLATION",
        "violated": "VIOLATED",
    }.get(status, status.upper())


def _origin_banner(data_origin: str) -> str:
    if data_origin == "synthetic":
        return "[SYNTHETIC FIXTURE — NOT REAL MEASURED EVIDENCE; NOT ELIGIBLE FOR RELEASE SIGN-OFF]"
    if data_origin == "measured":
        return "[MEASURED EVIDENCE]"
    if data_origin == "mixed":
        return "[MIXED MEASURED + SYNTHETIC DATA — INTEGRITY VIOLATION]"
    return "[UNSPECIFIED DATA ORIGIN — NOT ELIGIBLE FOR RELEASE SIGN-OFF]"


def render_summary_text(report: dict[str, Any], *, max_sites_per_config: int = 12) -> str:
    """Render a deterministic, concise, traceable human-readable release-gate summary."""
    lines: list[str] = []
    lines.append("# Aster Round 3 100-Site Offline Release-Gate Verification")
    lines.append("")
    lines.append(_origin_banner(report["data_origin"]))
    lines.append(
        f"- Verdict: **{report['verdict']}** (exit_code={report['exit_code']}, "
        f"real_release_eligible={report['real_release_eligible']})"
    )
    fm = report["frozen_manifest"]
    lines.append(
        f"- Frozen Manifest: {fm['dev_file']} ({fm['dev_count']}) + {fm['blind_file']} ({fm['blind_count']}) "
        f"= {fm['total_count']} sites | combined_sha256={fm['combined_sha256'][:16]}..."
    )
    lines.append(
        f"- Required Configs ({len(report['required_configs'])}): {', '.join(report['required_configs'])} | "
        f"Present: {', '.join(report['present_configs']) or 'none'} | "
        f"Missing: {', '.join(report['missing_required_configs']) or 'none'}"
    )
    if report["first_unmet"] is not None:
        lines.append(f"- First Unmet Overall: `{report['first_unmet']}`")
    lines.append("")

    # Independent Gate Matrix
    lines.append("## 1. Independent Release Gate Matrix (Never Conflated)")
    lines.append("")
    lines.append("| Gate | Status | Notes |")
    lines.append("| --- | --- | --- |")
    gm = report["gate_matrix"]
    lines.append(
        f"| Integrity & Anti-Gaming | {_fmt_status(gm['integrity_gate']['status'])} | "
        f"issues={gm['integrity_gate']['issue_count']} |"
    )
    ma = gm["manifest_authenticity_gate"]
    lines.append(
        f"| Canonical Frozen Manifest Authenticity | {_fmt_status(ma['status'])} | "
        f"matches_canonical={ma['matches_canonical_frozen']}, "
        f"missing_corpus_sha={len(ma['missing_corpus_sha_configs'])} |"
    )
    bc = gm["build_consistency_gate"]
    lines.append(
        f"| Cross-Config Build Consistency | {_fmt_status(bc['status'])} | "
        f"runtime_gits={bc['runtime_gits'] or ['missing']} |"
    )
    av = gm["artifact_verification_gate"]
    lines.append(
        f"| Local Artifact Disk & SHA-256 Verification | {_fmt_status(av['status'])} | "
        f"verified={av['disk_verified_count']}/{av['total_references']}, "
        f"missing={av['missing_files_count']}, in_memory={av['in_memory_unverified_count']}, "
        f"errors={av['integrity_error_count']}, reuse_violations={av['reuse_violation_count']} |"
    )
    lines.append(
        f"| Blind Test Discipline | {_fmt_status(gm['blind_discipline_gate']['status'])} | "
        f"clean session, no targeted tuning, first unmodified run |"
    )
    lines.append(
        f"| Stability (0 Crash / 0 Hang) | {_fmt_status(gm['stability_gate']['status'])} | "
        f"crashes={gm['stability_gate']['total_crashes']}, hangs={gm['stability_gate']['total_hangs']} |"
    )
    lines.append(
        f"| Profile A: REPORT.md (90/100 & 18/20 Blind) | {_fmt_status(gm['report_overall_and_blind_gate']['status'])} | "
        f"{', '.join(f'{c}={_fmt_status(s)}' for c, s in gm['report_overall_and_blind_gate']['per_config'].items())} |"
    )
    lines.append(
        f"| Profile B: Validation Plan Stratified (76/80, 72/80, 8/10x8, 14/16) | "
        f"{_fmt_status(gm['plan_stratified_gate']['status'])} | "
        f"{', '.join(f'{c}={_fmt_status(s)}' for c, s in gm['plan_stratified_gate']['per_config'].items())} |"
    )
    lines.append(
        f"| Visual Effects (40/40 + 4/4 Calibration) | {_fmt_status(gm['visual_effects_40_gate']['status'])} | "
        f"companion mandatory gate |"
    )
    lines.append(
        f"| Controlled Apps (6/6 Tasks + 22/22 Visual + dir==astp) | {_fmt_status(gm['controlled_apps_6_gate']['status'])} | "
        f"companion mandatory gate |"
    )
    lines.append(
        f"| Performance (<=100ms P95, <=33.3ms Motion P95, 20->200 Startup) | "
        f"{_fmt_status(gm['performance_gate']['status'])} | companion mandatory gate |"
    )
    lines.append("")

    # Integrity Issues
    if report["integrity_issues"]:
        lines.append("## 2. Integrity Violations (Fail-Closed)")
        lines.append("")
        for iss in report["integrity_issues"][:25]:
            cfg_tag = f"[{iss['config']}] " if "config" in iss else ""
            lines.append(f"- {cfg_tag}`{iss['code']}`: {iss['message']}")
        if len(report["integrity_issues"]) > 25:
            lines.append(f"- ... ({len(report['integrity_issues']) - 25} more integrity issues in JSON output)")
        lines.append("")

    # Per-Config Breakdown: Profile A vs Profile B vs Legacy Telemetry
    lines.append("## 3. Per-Configuration Breakdown (Verified Evidence vs Legacy Telemetry)")
    lines.append("")
    if not report["configs"]:
        lines.append("- No configuration data supplied.")
        lines.append("")
    else:
        ordered_cfgs = [c for c in REQUIRED_CONFIGS if c in report["configs"]] + [
            c for c in report["configs"] if c not in REQUIRED_CONFIGS
        ]
        for cid in ordered_cfgs:
            cre = report["configs"][cid]
            ov = cre["strata"]["overall"]
            bl = cre["strata"]["blind"]
            gn = cre["strata"]["general"]
            gb = cre["strata"]["general_blind"]
            sp = cre["strata"]["specialized"]
            lines.append(
                f"### Config: `{cid}` (origin={cre['data_origin']}, "
                f"report_gate={_fmt_status(cre['report_gate']['status'])}, "
                f"plan_gate={_fmt_status(cre['plan_stratified_gate']['status'])}, "
                f"stability={_fmt_status(cre['stability_gate']['status'])}, "
                f"blind_discipline={_fmt_status(cre['blind_discipline']['status'])})"
            )
            lines.append("")
            lines.append(
                "- **Profile A (REPORT.md)**: "
                f"Overall Full-Usable = {ov['verified']['full_usable']}/100 "
                f"(req >=90, {_fmt_status(cre['report_gate']['checks']['overall_90_of_100']['status'])}); "
                f"Blind Full-Usable = {bl['verified']['full_usable']}/20 "
                f"(req >=18, {_fmt_status(cre['report_gate']['checks']['blind_18_of_20']['status'])})"
            )
            lines.append(
                "- **Profile B (Validation Plan Stratified)**: "
                f"General Content = {gn['verified']['content_passed']}/80 "
                f"(req >=76, {_fmt_status(cre['plan_stratified_gate']['checks']['general_content_76_of_80']['status'])}); "
                f"General Full-Usable = {gn['verified']['full_usable']}/80 "
                f"(req >=72, {_fmt_status(cre['plan_stratified_gate']['checks']['general_full_usable_72_of_80']['status'])}); "
                f"General Blind = {gb['verified']['full_usable']}/16 "
                f"(req >=14, {_fmt_status(cre['plan_stratified_gate']['checks']['general_blind_14_of_16']['status'])}); "
                f"Specialized Disclosure = {sp['verified']['full_usable']}/20"
            )
            lines.append(
                "- **Verified Pillar Counts (Frozen /100)**: "
                f"content={ov['verified']['content_passed']}/100, "
                f"visual={ov['verified']['visual_passed']}/100, "
                f"task={ov['verified']['task_passed']}/100, "
                f"full_usable={ov['verified']['full_usable']}/100 | "
                f"verified_failures={ov['verified']['verified_failures']}, "
                f"external_blocked={ov['verified']['external_blocked']}, "
                f"insufficient_evidence={ov['verified']['insufficient_evidence']}, "
                f"missing_records={ov['verified']['missing_records']}, "
                f"crashes={ov['verified']['crashes']}, "
                f"hangs={ov['verified']['hangs']} (hang_unverified={ov['verified']['hangs_unverified']})"
            )
            lines.append(
                "- **Informational Only (Non-External-Blocked Subset, Never Used For Gate)**: "
                f"{ov['verified']['full_usable']}/{ov['informational_non_external_blocked']['measurable_denominator']} "
                f"({ov['informational_non_external_blocked']['full_usable_rate'] * 100:.1f}%)"
            )
            lines.append(
                "- **Preserved Legacy Telemetry (Smoke Responsiveness Only — NOT Release Proof)**: "
                f"entry_rendered={ov['legacy_telemetry']['entry_rendered']}/100, "
                f"round3_tasks(content={ov['legacy_telemetry']['round3_tasks_content_heuristic']}, "
                f"visual={ov['legacy_telemetry']['round3_tasks_visual_heuristic']}, "
                f"task={ov['legacy_telemetry']['round3_tasks_task_heuristic']}, "
                f"all={ov['legacy_telemetry']['round3_tasks_all_heuristic']})"
            )
            avc = cre["artifact_verification"]
            lines.append(
                f"- **Artifacts (`{cid}`)**: {_fmt_status(avc['status'])} | "
                f"disk_verified={avc['disk_verified_count']}/{avc['total_references']}, "
                f"missing={avc['missing_files_count']}, in_memory={avc['in_memory_unverified_count']}, "
                f"shared_containers_ok={avc['shared_container_valid_count']}"
            )
            if cre["first_unmet"] is not None:
                lines.append(f"- **First Unmet in `{cid}`**: `{cre['first_unmet']}`")
            lines.append("")
            lines.append("| Group | Category | Verified Full | Plan Gate (>=8/10) | Content | Visual | Task | ExtBlocked | InsuffEv | Legacy All | First Unmet Site |")
            lines.append("| --- | --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |")
            for cat in EXPECTED_GENERAL_CATEGORIES + EXPECTED_SPECIALIZED_CATEGORIES:
                cobj = cre["categories"][cat]
                cv = cobj["verified"]
                cl = cobj["legacy_telemetry"]
                pchk = cobj["plan_category_check"]
                pchk_txt = _fmt_status(pchk["status"]) if pchk is not None else "DISCLOSED"
                fu = cobj["first_unmet"]
                fu_txt = f"{fu['site']} ({fu['reason']})" if fu is not None else "-"
                lines.append(
                    f"| {cobj['group']} | {cat} | {cv['full_usable']}/{cobj['frozen_denominator']} | "
                    f"{pchk_txt} | {cv['content_passed']} | {cv['visual_passed']} | {cv['task_passed']} | "
                    f"{cv['external_blocked']} | {cv['insufficient_evidence']} | "
                    f"{cl['round3_tasks_all_heuristic']} | {fu_txt} |"
                )
            lines.append("")

            unmet_sites = [s for s in cre["sites"] if not s["verified"]["full_usable"]]
            if unmet_sites:
                lines.append(
                    f"First Unmet Sites in `{cid}` (showing {min(len(unmet_sites), max_sites_per_config)} of {len(unmet_sites)}):"
                )
                for s in unmet_sites[:max_sites_per_config]:
                    v = s["verified"]
                    st_info = ""
                    if v["first_unmet_state"] is not None:
                        fus = v["first_unmet_state"]
                        st_info = f" | state[{fus['index']}]='{fus['state']}' ({fus['status']}: {fus['reason']})"
                    lines.append(
                        f"- `{s['site']}` ({s['category']}, {'blind' if s['blind'] else 'dev'}): "
                        f"reason=`{v['first_unmet_reason']}`{st_info}"
                    )
                lines.append("")

    # Companion Gates Summary
    lines.append("## 4. Companion Mandatory Gates")
    lines.append("")
    eff = report["companions"]["visual_effects"]
    lines.append(
        f"- **Visual Effects (40/40 + 4/4 Calibration)**: {_fmt_status(eff['status'])} | "
        f"calibration={_fmt_status(eff['calibration']['status'])} "
        f"({eff['calibration']['passed_count']}/{eff['calibration']['required']})"
    )
    if eff["per_config"]:
        parts = [
            f"{c}={v['aligned']}/{v['denominator']} ({_fmt_status(v['status'])})"
            for c, v in eff["per_config"].items()
        ]
        lines.append(f"  - Per-config: {', '.join(parts)}")
    if eff["first_unmet"] is not None:
        lines.append(f"  - First unmet: `{eff['first_unmet']}`")

    apps = report["companions"]["controlled_apps"]
    lines.append(
        f"- **Controlled Apps (6 Apps x 2 Formats + 22 Visual States)**: {_fmt_status(apps['status'])}"
    )
    if apps["per_config"]:
        parts = [
            f"{c}=tasks:{v['task_runs_passed']}/{v['task_runs_required']}, "
            f"dir_vis:{v['visual_states_by_format']['directory']['passed']}/{v['visual_states_required']}, "
            f"astp_vis:{v['visual_states_by_format']['astp']['passed']}/{v['visual_states_required']} "
            f"({_fmt_status(v['status'])})"
            for c, v in apps["per_config"].items()
        ]
        lines.append(f"  - Per-config: {'; '.join(parts)}")
    if apps["first_unmet"] is not None:
        lines.append(f"  - First unmet: `{apps['first_unmet']}`")

    perf = report["companions"]["performance"]
    sg = perf["sub_gates"]
    lines.append(
        f"- **Performance**: {_fmt_status(perf['status'])} | "
        f"feedback_p95<=100ms={_fmt_status(sg['interactive_feedback_p95_100ms']['status'])}, "
        f"motion_interval_p95<=33.3ms={_fmt_status(sg['continuous_motion_p95_33_3ms']['status'])}, "
        f"startup_20_to_200={_fmt_status(sg['startup_scaling_20_to_200']['status'])}"
    )
    if perf["first_unmet"] is not None:
        lines.append(f"  - First unmet: `{perf['first_unmet']}`")
    lines.append("")

    # Next-Stage Remediation Queue
    if report["remediation_queue"]:
        lines.append("## 5. Next-Stage Remediation Queue (Top Blockers)")
        lines.append("")
        for item in report["remediation_queue"][:10]:
            ex = item["first_example"]
            lines.append(
                f"- `{item['reason']}` in `{item['category']}` ({item['group']}): "
                f"{item['unique_site_count']} site(s) across {', '.join(item['configs'])} "
                f"| first: `{ex['config']}/{ex['site']}`"
            )
        lines.append("")

    # Scope & Limitations Disclosure
    scope = report.get("evaluation_scope")
    if isinstance(scope, dict):
        lines.append("## 6. Offline Verification Scope & Non-Claims")
        lines.append("")
        lines.append(
            "- **Verified offline**: " + ", ".join(scope.get("offline_verified", []))
        )
        lines.append(
            "- **Not judged by offline tool**: " + ", ".join(scope.get("not_judged_offline", []))
        )
        lines.append("")

    return "\n".join(lines)
