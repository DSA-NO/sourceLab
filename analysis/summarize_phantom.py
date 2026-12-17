#!/usr/bin/env python3
import argparse
import math
import sys
from datetime import datetime, timezone
from pathlib import Path

import uproot

# CLHEP uses millimetres and nanoseconds, so gray = metre**2 / second**2.
GRAY_IN_GEANT4_UNITS = 1e-12


def pooled_statistics(rows):
    count = 0
    mean = 0.0
    m2 = 0.0
    for n, worker_mean, worker_m2 in rows:
        if n < 0:
            raise ValueError("A worker has a negative event count")
        if n == 0:
            continue
        if not math.isfinite(worker_mean) or not math.isfinite(worker_m2) or worker_m2 < 0:
            raise ValueError("A worker has invalid score statistics")
        total = count + n
        delta = worker_mean - mean
        m2 += worker_m2 + delta * delta * count * n / total
        mean += delta * n / total
        count = total
    if count == 0:
        return 0, None, None, None
    stddev = math.sqrt(m2 / (count - 1)) if count > 1 else None
    stderr = stddev / math.sqrt(count) if stddev is not None else None
    return count, mean, stddev, stderr


def summarize_scores(input_path, quantities):
    with uproot.open(input_path) as root_file:
        info_tree = root_file["runinfo"]
        fields = (
            "Tag", "Source", "Geometry", "Region", "DepthCm", "EMModel",
            "RadioactiveDecay", "Geant4Version", "RandomEngine",
        )
        info = info_tree.arrays([*fields, "Events", "ThreadId"], library="np")
        if len(info["ThreadId"]) == 0:
            raise ValueError("runinfo has no worker rows")
        metadata = {}
        for field in fields:
            values = info[field]
            if any(value != values[0] for value in values):
                raise ValueError(f"runinfo {field} differs between workers")
            metadata[field] = values[0]
        if "PhantomMaterial" in info_tree:
            materials = info_tree["PhantomMaterial"].array(library="np")
            if any(value != materials[0] for value in materials):
                raise ValueError("runinfo PhantomMaterial differs between workers")
            if materials[0] not in ("G4_WATER", "G4_TISSUE_SOFT_ICRP"):
                raise ValueError(f"Unknown phantom material: {materials[0]}")
            metadata["PhantomMaterial"] = materials[0]
        else:
            metadata["PhantomMaterial"] = "not recorded (legacy water output)"
        if "RandomState" not in info_tree:
            metadata["RandomStateStatus"] = "not recorded in this file"
        elif all(info_tree["RandomState"].array(library="np")):
            metadata["RandomStateStatus"] = "stored per stream in the ROOT runinfo tree"
        else:
            metadata["RandomStateStatus"] = "incomplete in the ROOT runinfo tree"
        if not math.isfinite(float(metadata["DepthCm"])):
            raise ValueError("runinfo has an invalid depth")

        worker_events = {}
        for thread, events in zip(info["ThreadId"], info["Events"]):
            thread, events = int(thread), int(events)
            if thread in worker_events or events < 0:
                raise ValueError("runinfo has duplicate workers or negative event counts")
            worker_events[thread] = events

        geometry_rows = root_file["water_region_run"].arrays(
            ["ThreadId", "Region", "InnerRadiusMm", "OuterRadiusMm", "MassG"],
            library="np",
        )
        geometry = {}
        geometry_workers = {}
        for thread, region, inner, outer, mass in zip(
            geometry_rows["ThreadId"], geometry_rows["Region"],
            geometry_rows["InnerRadiusMm"], geometry_rows["OuterRadiusMm"],
            geometry_rows["MassG"],
        ):
            thread, region = int(thread), int(region)
            dimensions = (float(inner), float(outer), float(mass))
            if thread not in worker_events or region < 0:
                raise ValueError("water_region_run has an unknown worker or region")
            if not all(math.isfinite(value) for value in dimensions) or not (
                0 <= inner < outer and mass > 0
            ):
                raise ValueError(f"Water region {region} has invalid geometry")
            workers = geometry_workers.setdefault(region, set())
            if thread in workers:
                raise ValueError(f"Water region {region} has duplicate geometry rows")
            workers.add(thread)
            if region in geometry and any(
                not math.isclose(a, b, rel_tol=1e-12, abs_tol=0.0)
                for a, b in zip(geometry[region], dimensions)
            ):
                raise ValueError(f"Water region {region} geometry differs between workers")
            geometry[region] = dimensions
        if set(geometry) not in (set(range(5)), set(range(6))):
            raise ValueError("water_region_run must contain five current or six legacy regions")
        if any(workers != set(worker_events) for workers in geometry_workers.values()):
            raise ValueError("water_region_run is missing worker or region geometry")

        stats_rows = root_file["score_statistics"].arrays(
            ["ThreadId", "Region", "Quantity", "Events", "Mean", "M2"],
            library="np",
        )
        stats = {quantity: {} for quantity in quantities}
        for thread, region, quantity, events, mean, m2 in zip(
            stats_rows["ThreadId"], stats_rows["Region"], stats_rows["Quantity"],
            stats_rows["Events"], stats_rows["Mean"], stats_rows["M2"],
        ):
            if quantity not in stats:
                continue
            thread, region, events = int(thread), int(region), int(events)
            if thread not in worker_events or region not in {-1, *geometry}:
                raise ValueError(f"{quantity} statistics have an unknown worker or region")
            if events != worker_events[thread]:
                raise ValueError(f"{quantity} event count differs for worker {thread}, region {region}")
            workers = stats[quantity].setdefault(region, {})
            if thread in workers:
                raise ValueError(f"Duplicate {quantity} statistics for worker {thread}, region {region}")
            workers[thread] = (events, float(mean), float(m2))
        pooled = {}
        for quantity, regions in stats.items():
            if set(regions) != {-1, *geometry} or any(
                set(workers) != set(worker_events) for workers in regions.values()
            ):
                raise ValueError(f"score_statistics is missing worker or region {quantity} rows")
            pooled[quantity] = {
                region: pooled_statistics(workers.values())
                for region, workers in regions.items()
            }

    return metadata, worker_events, geometry, pooled


def summarize(input_path):
    metadata, worker_events, geometry, pooled = summarize_scores(input_path, ("Dose",))
    return metadata, worker_events, geometry, pooled["Dose"]


def summarize_fluence(input_path, worker_events, geometry):
    with uproot.open(input_path) as root_file:
        rows = root_file["fluence_statistics"].arrays(
            ["ThreadId", "Region", "Particle", "Bin", "LowerEnergyKeV",
             "UpperEnergyKeV", "Events", "Mean", "M2"], library="np"
        )
    grouped = {}
    edges = {}
    for thread, region, particle, bin_id, lower, upper, events, mean, m2 in zip(
        rows["ThreadId"], rows["Region"], rows["Particle"], rows["Bin"],
        rows["LowerEnergyKeV"], rows["UpperEnergyKeV"], rows["Events"],
        rows["Mean"], rows["M2"],
    ):
        thread, region, bin_id, events = int(thread), int(region), int(bin_id), int(events)
        lower, upper = float(lower), float(upper)
        if (thread not in worker_events or region not in geometry
                or particle not in ("gamma", "e-") or bin_id not in range(-1, 82)):
            raise ValueError("Fluence statistics have an unknown worker, region, particle, or bin")
        if events != worker_events[thread]:
            raise ValueError(f"Fluence event count differs for worker {thread}, region {region}")
        if not math.isfinite(lower) or not math.isfinite(upper):
            raise ValueError(f"Fluence bin {bin_id} has invalid energy bounds")
        bounds = (lower, upper)
        if bin_id in edges and bounds != edges[bin_id]:
            raise ValueError(f"Fluence bin {bin_id} bounds differ between rows")
        edges[bin_id] = bounds
        workers = grouped.setdefault((particle, region, bin_id), {})
        if thread in workers:
            raise ValueError("Duplicate fluence statistics for worker, region, particle, and bin")
        workers[thread] = (events, float(mean), float(m2))
    expected = {(particle, region, bin_id) for particle in ("gamma", "e-")
                for region in geometry for bin_id in range(-1, 82)}
    if set(grouped) != expected or any(set(workers) != set(worker_events) for workers in grouped.values()):
        raise ValueError("fluence_statistics is missing worker, region, particle, or bin rows")
    if (edges[-1] != (0., -1.) or edges[0][0] != 0. or edges[81][1] != -1.
            or any(edges[i][0] >= edges[i][1] for i in range(81))
            or any(edges[i][1] != edges[i + 1][0] for i in range(81))):
        raise ValueError("Fluence energy bins are not contiguous or have invalid bounds")
    return {
        key: (edges[key[2]], pooled_statistics(workers.values()))
        for key, workers in grouped.items()
    }


def format_report(input_path, metadata, worker_events, geometry, pooled, additional_scores=None):
    material = metadata["PhantomMaterial"]
    medium = "ICRP soft tissue" if material == "G4_TISSUE_SOFT_ICRP" else "water"
    region_label = "ICRP soft tissue" if material == "G4_TISSUE_SOFT_ICRP" else "Water"
    lines = [
        f"sourceLab {medium} dose report",
        f"Generated (UTC): {datetime.now(timezone.utc).isoformat(timespec='seconds')}",
        f"ROOT file: {input_path.resolve()}",
        "",
        "Run metadata",
        f"  Tag: {metadata['Tag']}",
        f"  Source: {metadata['Source']}",
        f"  Geometry: {metadata['Geometry']}",
        f"  Phantom material: {material}",
        f"  Output region label: {metadata['Region']}",
        f"  Depth: {float(metadata['DepthCm']):g} cm",
        f"  EM model: {metadata['EMModel']}",
        f"  Radioactive decay: {metadata['RadioactiveDecay']}",
        f"  Geant4: {metadata['Geant4Version']}",
        f"  Random engine: {metadata['RandomEngine']}",
        f"  Events: {sum(worker_events.values())}",
        f"  Scoring streams: {len(worker_events)}",
        "  Events per stream (thread ID: events): "
        + ", ".join(f"{thread}: {worker_events[thread]}" for thread in sorted(worker_events)),
        f"  Random states: {metadata['RandomStateStatus']}",
    ]

    scores = [("Dose", "Gy", pooled, 1 / GRAY_IN_GEANT4_UNITS)]
    scores.extend((label, unit, regions, 1) for label, unit, regions in additional_scores or ())
    for label, unit, regions, scale in scores:
        lines.extend(["", f"{label} statistics (pooled across scoring streams; zero-score events included)"])
        for region in [-1, *sorted(geometry)]:
            count, mean, stddev, stderr = regions[region]
            if region == -1:
                lines.append(f"\nWhole {medium} phantom")
            else:
                inner, outer, mass = geometry[region]
                lines.append(f"\n{region_label} region {region}: {inner:g}-{outer:g} mm; mass {mass:g} g")
            lines.append(f"  Events: {count}")
            if mean is None:
                lines.append(f"  {label} statistics: undefined (no events)")
                continue
            lines.append(f"  Total {label.lower()}: {mean * scale * count:.6e} {unit}")
            lines.append(f"  Mean {label.lower()} per event: {mean * scale:.6e} {unit}")
            if stddev is None or stderr is None:
                lines.append("  Standard deviation and standard error: undefined (fewer than two events)")
                continue
            lines.append(f"  Sample standard deviation: {stddev * scale:.6e} {unit}")
            lines.append(f"  Standard error of mean: {stderr * scale:.6e} {unit}")
            if mean != 0:
                lines.append(f"  Relative standard error: {100 * stderr / abs(mean):.3f}%")
            else:
                lines.append("  Relative standard error: undefined (zero mean)")

    lines.extend([
        "",
        "Uncertainties are statistical only; they do not include systematic uncertainty.",
        "Worker random states provide provenance, not guaranteed exact MT replay.",
    ])
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description="Summarize sourceLab phantom dose from a ROOT file.")
    parser.add_argument("input", type=Path, help="sourceLab ROOT output file")
    parser.add_argument(
        "--output", type=Path, help="report path (default: <ROOT filename>-report.txt)"
    )
    args = parser.parse_args()
    report_path = args.output or args.input.with_name(f"{args.input.stem}-report.txt")
    try:
        report = format_report(args.input, *summarize(args.input))
        with report_path.open("x", encoding="utf-8") as file:
            file.write(report)
    except (OSError, KeyError, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1
    print(report, end="")
    print(f"\nReport written to: {report_path.resolve()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
