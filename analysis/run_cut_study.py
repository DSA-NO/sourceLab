#!/usr/bin/env python3
"""Run and summarize a Cs-137 production-cut and EM-model study."""

import argparse
import csv
import hashlib
import json
import math
import os
import re
import subprocess
import sys
import tempfile
from dataclasses import asdict, dataclass
from datetime import datetime, timezone
from itertools import product
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parents[1]
BUILD_DIR = PROJECT_ROOT / "build"
APP = BUILD_DIR / "sourceLab"
DEFAULT_MODELS = ("option4", "livermore", "penelope")
DEFAULT_CUTS_MM = (0.1, 0.03, 0.01, 0.003)
DEFAULT_HEIGHTS_CM = (1.0,)
DEFAULT_BASE_SEED = 12345
MAX_SEED = 2_147_483_646
MATERIALS = {
    "water": {
        "geant4": "G4_WATER",
        "macro": "run-cs137-water-annulus-1e7-events.mac",
    },
    "tissue": {
        "geant4": "G4_TISSUE_SOFT_ICRP",
        "macro": "run-cs137-tissue-annulus-1e7-events.mac",
    },
}
OUTPUT_PATH_RE = re.compile(r"^Output path:\s*(.+?)\s*$", re.MULTILINE)
SCORES = {
    "dose": {
        "quantity": "Dose", "label": "dose", "unit": "Gy",
        "mean": "MeanDosePerEventGy", "stddev": "SampleStdDevGy",
        "stderr": "StdErrGy", "relative": "RelativeStdErrPct", "total": "TotalDoseGy",
    },
    "edep": {
        "quantity": "Edep", "label": "energy deposit", "unit": "MeV",
        "mean": "MeanEdepPerEventMeV", "stddev": "SampleStdDevEdepMeV",
        "stderr": "StdErrEdepMeV", "relative": "RelativeStdErrEdepPct",
        "total": "TotalEdepMeV",
    },
    "track-length": {
        "quantity": "TrackL", "label": "charged track length", "unit": "mm",
        "mean": "MeanTrackLengthPerEventMm", "stddev": "SampleStdDevTrackLengthMm",
        "stderr": "StdErrTrackLengthMm", "relative": "RelativeStdErrTrackLengthPct",
        "total": "TotalTrackLengthMm",
    },
    "photon-fluence": {
        "quantity": "gamma", "label": "photon fluence", "unit": "cm^-2",
        "mean": "MeanPhotonFluencePerEventPerCm2", "stddev": "SampleStdDevPhotonFluencePerCm2",
        "stderr": "StdErrPhotonFluencePerCm2", "relative": "RelativeStdErrPhotonFluencePct",
        "total": "TotalPhotonFluencePerCm2", "binned": True,
    },
    "electron-fluence": {
        "quantity": "e-", "label": "electron fluence", "unit": "cm^-2",
        "mean": "MeanElectronFluencePerEventPerCm2", "stddev": "SampleStdDevElectronFluencePerCm2",
        "stderr": "StdErrElectronFluencePerCm2", "relative": "RelativeStdErrElectronFluencePct",
        "total": "TotalElectronFluencePerCm2", "binned": True,
    },
}


@dataclass(frozen=True)
class StudyJob:
    material: str
    model: str
    cut_mm: float
    height_cm: float
    events: int
    tag: str
    macro: Path
    repeat: int
    seed1: int
    seed2: int


def positive_int(value):
    parsed = int(value)
    if parsed <= 0:
        raise argparse.ArgumentTypeError("must be a positive integer")
    return parsed


def positive_float(value):
    parsed = float(value)
    if not math.isfinite(parsed) or parsed <= 0:
        raise argparse.ArgumentTypeError("must be a finite positive number")
    return parsed


def cut_label(cut_mm):
    return format(cut_mm, ".12g").replace(".", "p").replace("-", "m")


def render_macro(content, *, cut_mm, height_cm, tag, seed1, seed2, events=None):
    if re.search(r"(?m)^\s*/random/setSeeds(?:\s|$)", content):
        raise ValueError("Run macro must not override the study's random seeds.")
    cut_command = re.compile(r"(?m)^/run/setCut[ \t]+\S+[ \t]+\S+[ \t]*$")
    tag_command = re.compile(r"(?m)^/sourceLab/output/tag[ \t]+\S+[ \t]*$")
    content, cut_count = cut_command.subn(
        f"/run/setCut {format(cut_mm, '.12g')} mm", content
    )
    content, tag_count = tag_command.subn(f"/sourceLab/output/tag {tag}", content)
    if cut_count != 1 or tag_count != 1:
        raise ValueError("Run macro must contain exactly one production cut and output tag.")

    if events is not None:
        beam_command = re.compile(r"(?m)^/run/beamOn[ \t]+\d+[ \t]*$")
        content, beam_count = beam_command.subn(f"/run/beamOn {events}", content)
        if beam_count != 1:
            raise ValueError("Run macro must contain exactly one /run/beamOn command.")

    cut_position = content.index("/run/setCut ")
    initialize_position = content.index("/control/execute setup-source-geometry.mac")
    if cut_position > initialize_position:
        raise ValueError("Production cut must be set before geometry initialization.")
    setup = (PROJECT_ROOT / "macros" / "setup-source-geometry.mac").read_text(encoding="utf-8")
    height_command = re.compile(r"(?m)^/sourceLab/geometry/phantomHeight[ \t]+\S+[ \t]+\S+[ \t]*$")
    setup, height_count = height_command.subn(
        f"/sourceLab/geometry/phantomHeight {height_cm} cm", setup
    )
    setup_command = re.compile(r"(?m)^/control/execute[ \t]+setup-source-geometry\.mac[ \t]*$")
    content, setup_count = setup_command.subn(lambda _: setup.rstrip(), content)
    if height_count != 1 or setup_count != 1:
        raise ValueError("Expected exactly one geometry setup and one phantom height command.")
    return f"/random/setSeeds {seed1} {seed2}\n" + content


def macro_events(content):
    matches = re.findall(r"(?m)^/run/beamOn[ \t]+(\d+)[ \t]*$", content)
    if len(matches) != 1:
        raise ValueError("Run macro must contain exactly one /run/beamOn command.")
    return int(matches[0])


def job_seeds(base_seed, material, model, cut_mm, height_cm, events, repeat):
    identity = (f"{base_seed}:{material}:{model}:{float(cut_mm).hex()}:"
                f"{float(height_cm).hex()}:{events}:{repeat}")
    digest = hashlib.sha256(identity.encode("ascii")).digest()
    return (
        int.from_bytes(digest[:8], "big") % MAX_SEED + 1,
        int.from_bytes(digest[8:16], "big") % MAX_SEED + 1,
    )


def make_plan(models, cuts_mm, materials, events_override=None, repeats=1,
              base_seed=DEFAULT_BASE_SEED, heights_cm=DEFAULT_HEIGHTS_CM):
    jobs = []
    seen_seeds = set()
    seen_tags = set()
    for material in materials:
        template_path = PROJECT_ROOT / "macros" / MATERIALS[material]["macro"]
        template = template_path.read_text(encoding="utf-8")
        events = events_override if events_override is not None else macro_events(template)
        for model, cut_mm, height_cm, repeat in product(
            models, cuts_mm, heights_cm, range(1, repeats + 1)
        ):
            tag = (
                f"cut-study-{material}-{model}-n{events}"
                f"-cut-{cut_label(cut_mm)}mm-height-{cut_label(height_cm)}cm-rep{repeat}"
            )
            seed1, seed2 = job_seeds(base_seed, material, model, cut_mm, height_cm, events, repeat)
            if (seed1, seed2) in seen_seeds:
                raise ValueError(f"Duplicate random seed pair for {tag}; change --base-seed.")
            if tag in seen_tags:
                raise ValueError(f"Duplicate run tag {tag}; check the selected cuts and heights.")
            seen_seeds.add((seed1, seed2))
            seen_tags.add(tag)
            render_macro(template, cut_mm=cut_mm, height_cm=height_cm, tag=tag, events=events,
                         seed1=seed1, seed2=seed2)
            jobs.append(
                StudyJob(
                    material=material,
                    model=model,
                    cut_mm=cut_mm,
                    height_cm=height_cm,
                    events=events,
                    tag=tag,
                    macro=template_path,
                    repeat=repeat,
                    seed1=seed1,
                    seed2=seed2,
                )
            )
    return jobs


def default_output_dir():
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    base = PROJECT_ROOT / "output" / f"cut-study-{stamp}"
    candidate = base
    suffix = 1
    while candidate.exists():
        candidate = base.with_name(f"{base.name}-{suffix}")
        suffix += 1
    return candidate


def resolve_output_dir(path):
    if path is None:
        return default_output_dir()
    return (path if path.is_absolute() else PROJECT_ROOT / path).resolve()


def write_manifest(path, manifest):
    path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")


def run_job(job, output_root, log_path, threads=None, events_override=None):
    template = job.macro.read_text(encoding="utf-8")
    macro_content = render_macro(
        template,
        cut_mm=job.cut_mm,
        height_cm=job.height_cm,
        tag=job.tag,
        seed1=job.seed1,
        seed2=job.seed2,
        events=events_override,
    )
    environment = os.environ.copy()
    environment["LAB_OUTPUT_DIR"] = str(output_root.resolve())
    command = [str(APP), "-p", job.model]
    if threads is not None:
        command.extend(["-t", str(threads)])

    with tempfile.NamedTemporaryFile(
        mode="w",
        encoding="utf-8",
        suffix=".mac",
        prefix=".cut-study-",
        dir=BUILD_DIR,
        delete=False,
    ) as macro_file:
        macro_file.write(macro_content)
        macro_path = Path(macro_file.name)

    try:
        command.extend(["-b", str(macro_path)])
        completed = subprocess.run(
            command,
            cwd=PROJECT_ROOT,
            env=environment,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            encoding="utf-8",
            errors="replace",
            check=False,
        )
        log_path.write_text(completed.stdout, encoding="utf-8")
    finally:
        macro_path.unlink(missing_ok=True)

    if completed.returncode != 0:
        raise RuntimeError(
            f"{job.tag} exited with status {completed.returncode}; see {log_path}"
        )
    output_paths = OUTPUT_PATH_RE.findall(completed.stdout)
    if len(output_paths) != 1:
        raise RuntimeError(
            f"{job.tag} did not report exactly one ROOT output path; see {log_path}"
        )
    root_path = Path(output_paths[0])
    if not root_path.is_file():
        raise RuntimeError(f"{job.tag} ROOT output does not exist: {root_path}")
    return root_path


def analyze_job(job, root_path, report_path):
    from summarize_phantom import (
        GRAY_IN_GEANT4_UNITS,
        format_report,
        summarize_fluence,
        summarize_scores,
    )

    metadata, worker_events, geometry, pooled = summarize_scores(
        root_path, tuple(score["quantity"] for score in SCORES.values() if not score.get("binned"))
    )
    fluence = summarize_fluence(root_path, worker_events, geometry)
    if metadata["PhantomMaterial"] != MATERIALS[job.material]["geant4"]:
        raise ValueError(f"{job.tag} output has unexpected phantom material.")
    if metadata["EMModel"] != job.model:
        raise ValueError(f"{job.tag} output has unexpected EM model.")
    if sum(worker_events.values()) != job.events:
        raise ValueError(f"{job.tag} output has an unexpected event count.")
    report = (
        "Cut-study parameters\n"
        f"  Material: {metadata['PhantomMaterial']}\n"
        f"  EM model: {job.model}\n"
        f"  Production range cut: {job.cut_mm:g} mm\n"
        f"  Source, wall and phantom height: {job.height_cm:g} cm\n"
        f"  Repeat: {job.repeat}\n"
        f"  Random seeds: {job.seed1} {job.seed2}\n\n"
        + format_report(
            root_path, metadata, worker_events, geometry, pooled["Dose"],
            additional_scores=(
                ("Energy deposit", "MeV", pooled["Edep"]),
                ("Charged track length", "mm", pooled["TrackL"]),
            ),
        )
    )
    rows = []
    for region in [-1, *sorted(geometry)]:
        count = pooled["Dose"][region][0]
        inner, outer, mass = geometry.get(region, ("", "", ""))
        row = {
            "Tag": job.tag,
            "Material": metadata["PhantomMaterial"],
            "EMModel": job.model,
            "ProductionCutMm": job.cut_mm,
            "HeightCm": job.height_cm,
            "Repeat": job.repeat,
            "Seed1": job.seed1,
            "Seed2": job.seed2,
            "Region": "whole" if region == -1 else region,
            "InnerRadiusMm": inner,
            "OuterRadiusMm": outer,
            "MassG": mass,
            "Events": count,
            "RootFile": str(root_path.resolve()),
            "ReportFile": str(report_path.resolve()),
        }
        for score in SCORES.values():
            if score.get("binned") and region == -1:
                for field in ("mean", "stddev", "stderr", "relative", "total"):
                    row[score[field]] = None
                continue
            if score.get("binned"):
                _, stats = fluence[(score["quantity"], region, -1)]
                scale = 100
            else:
                stats = pooled[score["quantity"]][region]
                scale = 1 / GRAY_IN_GEANT4_UNITS if score["quantity"] == "Dose" else 1
            score_count, mean, stddev, stderr = stats
            if score_count != count:
                raise ValueError(f"{job.tag} score event counts differ for region {region}.")
            row[score["mean"]] = mean * scale if mean is not None else None
            row[score["stddev"]] = stddev * scale if stddev is not None else None
            row[score["stderr"]] = stderr * scale if stderr is not None else None
            row[score["relative"]] = (
                100 * stderr / abs(mean)
                if mean not in (None, 0) and stderr is not None else None
            )
            row[score["total"]] = mean * scale * count if mean is not None else None
        rows.append(row)
    spectrum_rows = []
    for (particle, region, bin_id), (bounds, stats) in sorted(fluence.items()):
        count, mean, stddev, stderr = stats
        spectrum_rows.append({
            "Tag": job.tag, "Material": metadata["PhantomMaterial"], "EMModel": job.model,
            "ProductionCutMm": job.cut_mm, "HeightCm": job.height_cm, "Repeat": job.repeat, "Seed1": job.seed1,
            "Seed2": job.seed2, "Region": region, "Particle": particle, "Bin": bin_id,
            "LowerEnergyKeV": bounds[0], "UpperEnergyKeV": None if bounds[1] < 0 else bounds[1],
            "Events": count, "MeanFluencePerEventPerCm2": mean * 100 if mean is not None else None,
            "SampleStdDevPerCm2": stddev * 100 if stddev is not None else None,
            "StdErrPerCm2": stderr * 100 if stderr is not None else None,
            "RelativeStdErrPct": (
                100 * stderr / abs(mean) if mean not in (None, 0) and stderr is not None else None
            ),
            "TotalFluencePerCm2": mean * 100 * count if mean is not None else None,
        })
    report += "\nIntegrated fluence by region (cm^-2 per event; one statistical standard error)\n"
    for row in rows:
        if row["Region"] == "whole":
            continue
        report += (
            f"  Region {row['Region']}: photon "
            f"{format_optional(row['MeanPhotonFluencePerEventPerCm2'], '.6e')} +/- "
            f"{format_optional(row['StdErrPhotonFluencePerCm2'], '.6e')}; electron "
            f"{format_optional(row['MeanElectronFluencePerEventPerCm2'], '.6e')} +/- "
            f"{format_optional(row['StdErrElectronFluencePerCm2'], '.6e')}\n"
        )
    with report_path.open("x", encoding="utf-8") as report_file:
        report_file.write(report)
    return rows, spectrum_rows


CSV_FIELDS = (
    "Tag",
    "Material",
    "EMModel",
    "ProductionCutMm",
    "HeightCm",
    "Repeat",
    "Seed1",
    "Seed2",
    "Region",
    "InnerRadiusMm",
    "OuterRadiusMm",
    "MassG",
    "Events",
    "MeanDosePerEventGy",
    "SampleStdDevGy",
    "StdErrGy",
    "RelativeStdErrPct",
    "TotalDoseGy",
    "RootFile",
    "ReportFile",
    "MeanEdepPerEventMeV",
    "SampleStdDevEdepMeV",
    "StdErrEdepMeV",
    "RelativeStdErrEdepPct",
    "TotalEdepMeV",
    "MeanTrackLengthPerEventMm",
    "SampleStdDevTrackLengthMm",
    "StdErrTrackLengthMm",
    "RelativeStdErrTrackLengthPct",
    "TotalTrackLengthMm",
    "MeanPhotonFluencePerEventPerCm2",
    "SampleStdDevPhotonFluencePerCm2",
    "StdErrPhotonFluencePerCm2",
    "RelativeStdErrPhotonFluencePct",
    "TotalPhotonFluencePerCm2",
    "MeanElectronFluencePerEventPerCm2",
    "SampleStdDevElectronFluencePerCm2",
    "StdErrElectronFluencePerCm2",
    "RelativeStdErrElectronFluencePct",
    "TotalElectronFluencePerCm2",
)

FLUENCE_CSV_FIELDS = (
    "Tag", "Material", "EMModel", "ProductionCutMm", "HeightCm", "Repeat", "Seed1", "Seed2",
    "Region", "Particle", "Bin", "LowerEnergyKeV", "UpperEnergyKeV", "Events",
    "MeanFluencePerEventPerCm2", "SampleStdDevPerCm2", "StdErrPerCm2",
    "RelativeStdErrPct", "TotalFluencePerCm2",
)


def write_summary_csv(path, rows, fields=CSV_FIELDS):
    with path.open("x", newline="", encoding="utf-8") as csv_file:
        writer = csv.DictWriter(csv_file, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)


def format_optional(value, format_spec):
    return "n/a" if value is None else format(value, format_spec)


def write_summary_markdown(path, jobs, rows, output_dir, plots=(), spectrum_plots=()):
    whole_phantom_rows = [row for row in rows if row["Region"] == "whole"]
    lines = [
        "# Cs-137 production-cut study",
        "",
        f"- Generated (UTC): {datetime.now(timezone.utc).isoformat(timespec='seconds')}",
        f"- Completed runs: {len(whole_phantom_rows)}",
        f"- Events per run: {jobs[0].events if jobs else 0}",
        "- Individual region-level statistics: `summary.csv`",
        "- Energy-binned fluence statistics: `fluence.csv`",
        "- Per-run reports: `reports/`",
        "",
    ]
    for score in SCORES.values():
        if score.get("binned"):
            continue
        label, unit = score["label"], score["unit"]
        lines.extend([
            f"## Whole-phantom {label}",
            "",
            f"| Material | EM model | Cut (mm) | Height (cm) | Repeat | Mean whole-phantom {label}/event ({unit}) | Std. error ({unit}) | Relative error (%) | Report |",
            "|---|---|---:|---:|---:|---:|---:|---:|---|",
        ])
        for row in whole_phantom_rows:
            mean = row.get(score["mean"])
            stderr = row.get(score["stderr"])
            relative = row.get(score["relative"])
            report_path = Path(row["ReportFile"]).relative_to(output_dir)
            lines.append(
                f"| {row['Material']} | {row['EMModel']} | {row['ProductionCutMm']:g} "
                f"| {row['HeightCm']:g} | {row['Repeat']} "
                f"| {format_optional(mean, '.6e')} | {format_optional(stderr, '.6e')} "
                f"| {format_optional(relative, '.3f')} "
                f"| [{row['Tag']}]({report_path.as_posix()}) |"
            )
        lines.append("")
    if plots:
        for key, score in SCORES.items():
            score_plots = [(material, height, path) for quantity, material, height, path in plots if quantity == key]
            if not score_plots:
                continue
            label = score["label"]
            lines.extend([
                f"## {label.capitalize()} by scoring region",
                "",
                f"Points show mean {label} per event; error bars show +/- one statistical "
                "standard error when available. Each region has its own vertical scale. "
                "Repeats are plotted separately and can overlap.",
            ])
            for material, height, plot_path in score_plots:
                relative_path = plot_path.relative_to(output_dir).as_posix()
                alt = "doses" if key == "dose" else label
                lines.extend(["", f"### {material} - {height:g} cm", "", f"![{material} region {alt}]({relative_path})"])
            lines.append("")
    if spectrum_plots:
        lines.extend([
            "## Energy-binned fluence spectra",
            "",
            "Bin heights show mean fluence per event divided by bin width in keV. "
            "Each panel has its own vertical scale; cuts and independent repeats are "
            "shown separately (repeat line styles cycle after six). "
            "Zero bins are omitted on the logarithmic axes, and "
            "underflow and overflow are excluded. Statistical uncertainties are in `fluence.csv`.",
        ])
        for material, model, particle, height, plot_path in spectrum_plots:
            relative_path = plot_path.relative_to(output_dir).as_posix()
            lines.extend([
                "", f"### {material} - {model} - {particle} - {height:g} cm", "",
                f"![{material} {model} {particle} fluence spectrum]({relative_path})",
            ])
        lines.append("")
    lines.extend([
        "Energy deposit is in MeV; track length is for charged particles only, in mm.",
        "Track length is not particle-specific fluence. Errors are statistical only.",
        "Fluence scores are volume-averaged per event; energy bins use pre-step kinetic energy.",
    ])
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def write_region_plots(csv_path, rows, output_dir):
    plots = []
    for key, score in SCORES.items():
        for material, config in MATERIALS.items():
            for height in sorted({row["HeightCm"] for row in rows}):
                if not any(row["Material"] == config["geant4"] and row["HeightCm"] == height
                           and row["Region"] != "whole" and row.get(score["mean"]) is not None
                           for row in rows):
                    continue
                plot_path = output_dir / f"{key}-regions-{material}-height-{cut_label(height)}cm.svg"
                result = subprocess.run(
                    ["Rscript", str(PROJECT_ROOT / "analysis" / "plot_cut_study.R"),
                     str(csv_path), config["geant4"], str(plot_path), key, str(height)],
                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False,
                )
                if result.returncode:
                    raise RuntimeError(f"Failed to plot {material} region {score['label']}:\n{result.stdout}")
                if not plot_path.is_file():
                    raise RuntimeError(f"Plotting {material} {score['label']} did not produce {plot_path}")
                plots.append((key, material, height, plot_path))
    return plots


def write_spectrum_plots(csv_path, rows, output_dir):
    plots = []
    for material, config in MATERIALS.items():
        for model in DEFAULT_MODELS:
            for key, particle in (("photon", "gamma"), ("electron", "e-")):
                for height in sorted({row["HeightCm"] for row in rows}):
                    if not any(row["Material"] == config["geant4"] and row["EMModel"] == model
                               and row["Particle"] == particle and row["HeightCm"] == height for row in rows):
                        continue
                    plot_path = output_dir / f"fluence-spectrum-{material}-{model}-{key}-height-{cut_label(height)}cm.svg"
                    result = subprocess.run(
                        ["Rscript", str(PROJECT_ROOT / "analysis" / "plot_fluence_spectrum.R"),
                         str(csv_path), config["geant4"], model, particle, str(plot_path), str(height)],
                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, check=False,
                    )
                    if result.returncode:
                        raise RuntimeError(f"Failed to plot {material} {model} {key} spectrum:\n{result.stdout}")
                    if not plot_path.is_file():
                        raise RuntimeError(f"Plotting {material} {model} {key} spectrum did not produce {plot_path}")
                    plots.append((material, model, key, height, plot_path))
    return plots


def parse_arguments(argv=None):
    parser = argparse.ArgumentParser(
        description="Run Cs-137 water/tissue jobs across EM models and production cuts."
    )
    parser.add_argument(
        "--models",
        nargs="+",
        choices=DEFAULT_MODELS,
        default=list(DEFAULT_MODELS),
        help="EM models to compare (default: all three).",
    )
    parser.add_argument(
        "--cuts",
        nargs="+",
        type=positive_float,
        default=list(DEFAULT_CUTS_MM),
        metavar="MM",
        help="Production range cuts in mm (default: 0.1 0.03 0.01 0.003).",
    )
    parser.add_argument(
        "--materials",
        nargs="+",
        choices=tuple(MATERIALS),
        default=list(MATERIALS),
        help="Phantom materials to run (default: water and tissue).",
    )
    parser.add_argument(
        "--heights-cm", nargs="+", type=positive_float, default=list(DEFAULT_HEIGHTS_CM),
        metavar="CM", help="Shared source, wall and phantom heights in cm (default: 1).",
    )
    parser.add_argument("--threads", type=positive_int, help="Geant4 worker threads per run.")
    parser.add_argument(
        "--repeats", type=positive_int, default=1,
        help="Number of separately seeded runs per configuration (default: 1).",
    )
    parser.add_argument(
        "--base-seed", type=positive_int, default=DEFAULT_BASE_SEED,
        help=f"Base for deterministic run seeds (default: {DEFAULT_BASE_SEED}).",
    )
    parser.add_argument(
        "--events",
        type=positive_int,
        help="Override the macros' 10-million event count, useful for smoke tests.",
    )
    parser.add_argument(
        "--output-dir",
        type=Path,
        help="New output directory (default: output/cut-study-<UTC timestamp>).",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Print the job matrix without starting simulations.",
    )
    args = parser.parse_args(argv)
    if len(set(args.cuts)) != len(args.cuts):
        parser.error("--cuts values must be unique")
    if len(set(args.models)) != len(args.models):
        parser.error("--models values must be unique")
    if len(set(args.materials)) != len(args.materials):
        parser.error("--materials values must be unique")
    if len(set(args.heights_cm)) != len(args.heights_cm):
        parser.error("--heights-cm values must be unique")
    if any(not 0.5 <= height <= 10 for height in args.heights_cm):
        parser.error("--heights-cm values must be between 0.5 and 10 cm")
    return args


def main(argv=None):
    args = parse_arguments(argv)
    jobs = make_plan(args.models, args.cuts, args.materials, args.events,
                     repeats=args.repeats, base_seed=args.base_seed, heights_cm=args.heights_cm)
    output_dir = resolve_output_dir(args.output_dir)
    if args.dry_run:
        print(f"Would run {len(jobs)} jobs into {output_dir}")
        for job in jobs:
            print(
                f"{job.material:6} {job.model:9} cut={job.cut_mm:g} mm height={job.height_cm:g} cm "
                f"events={job.events} repeat={job.repeat} seeds={job.seed1},{job.seed2} "
                f"tag={job.tag}"
            )
        return 0

    if not os.environ.get("CONDA_PREFIX"):
        raise RuntimeError(
            "Run this script inside the sourceLab environment, for example: "
            "./scripts/run-micromamba.sh exec python analysis/run_cut_study.py"
        )
    if not APP.is_file():
        raise RuntimeError(
            f"Missing executable {APP}; build sourceLab first with "
            "./scripts/run-micromamba.sh build"
        )
    if output_dir.exists():
        raise ValueError(f"Output directory already exists; choose a new path: {output_dir}")

    output_dir.mkdir(parents=True)
    root_output = output_dir / "root"
    reports_dir = output_dir / "reports"
    logs_dir = output_dir / "logs"
    root_output.mkdir()
    reports_dir.mkdir()
    logs_dir.mkdir()

    manifest = {
        "status": "running",
        "generated_at_utc": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "output_directory": str(output_dir.resolve()),
        "cuts_mm": args.cuts,
        "heights_cm": args.heights_cm,
        "models": args.models,
        "materials": args.materials,
        "threads": args.threads,
        "events_override": args.events,
        "base_seed": args.base_seed,
        "repeats": args.repeats,
        "runs": [
            {
                **asdict(job),
                "macro": job.macro.name,
                "status": "pending",
            }
            for job in jobs
        ],
    }
    manifest_path = output_dir / "study.json"
    write_manifest(manifest_path, manifest)

    all_rows = []
    all_fluence_rows = []
    failure_message = None
    for index, (job, run_record) in enumerate(zip(jobs, manifest["runs"]), start=1):
        report_path = reports_dir / f"{job.tag}-report.txt"
        log_path = logs_dir / f"{job.tag}.log"
        run_record.update({
            "status": "running",
            "started_at_utc": datetime.now(timezone.utc).isoformat(timespec="seconds"),
            "report": str(report_path.resolve()),
            "log": str(log_path.resolve()),
        })
        write_manifest(manifest_path, manifest)
        try:
            root_path = run_job(
                job,
                root_output,
                log_path,
                threads=args.threads,
                events_override=args.events,
            )
            run_record["root"] = str(root_path.resolve())
            rows, fluence_rows = analyze_job(job, root_path, report_path)
            all_rows.extend(rows)
            all_fluence_rows.extend(fluence_rows)
        except (KeyError, OSError, RuntimeError, ValueError) as error:
            run_record.update({
                "status": "failed",
                "error": str(error),
                "finished_at_utc": datetime.now(timezone.utc).isoformat(timespec="seconds"),
            })
            failure_message = str(error)
            write_manifest(manifest_path, manifest)
            break

        run_record.update({
            "status": "completed",
            "finished_at_utc": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        })
        write_manifest(manifest_path, manifest)
        print(f"[{index}/{len(jobs)}] Completed {job.tag}")

    csv_path = output_dir / "summary.csv"
    fluence_csv_path = output_dir / "fluence.csv"
    markdown_path = output_dir / "summary.md"
    write_summary_csv(csv_path, all_rows)
    write_summary_csv(fluence_csv_path, all_fluence_rows, FLUENCE_CSV_FIELDS)
    try:
        plots = write_region_plots(csv_path, all_rows, output_dir)
        spectrum_plots = write_spectrum_plots(fluence_csv_path, all_fluence_rows, output_dir)
    except (OSError, RuntimeError) as error:
        write_summary_markdown(markdown_path, jobs, all_rows, output_dir)
        manifest["status"] = "failed"
        plot_failure = f"Plot generation failed: {error}"
        manifest["failure"] = (
            f"{failure_message}; {plot_failure}" if failure_message else plot_failure
        )
        manifest["summary_csv"] = str(csv_path.resolve())
        manifest["fluence_csv"] = str(fluence_csv_path.resolve())
        manifest["summary_markdown"] = str(markdown_path.resolve())
        write_manifest(manifest_path, manifest)
        raise RuntimeError(manifest["failure"]) from error
    write_summary_markdown(markdown_path, jobs, all_rows, output_dir, plots, spectrum_plots)
    manifest["status"] = "failed" if failure_message else "completed"
    if failure_message:
        manifest["failure"] = failure_message
    manifest["summary_csv"] = str(csv_path.resolve())
    manifest["fluence_csv"] = str(fluence_csv_path.resolve())
    manifest["summary_markdown"] = str(markdown_path.resolve())
    write_manifest(manifest_path, manifest)
    print(f"Study summary: {markdown_path}")
    print(f"Region statistics: {csv_path}")
    print(f"Study manifest: {manifest_path}")
    if failure_message:
        print(f"ERROR: study stopped on first failed job: {failure_message}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        raise SystemExit(1) from error
