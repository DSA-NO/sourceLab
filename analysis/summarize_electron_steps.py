#!/usr/bin/env python3
"""Summarize optional electron step-length diagnostics from a sourceLab ROOT file."""

import argparse
import math
import sys
from pathlib import Path

import uproot

THRESHOLDS_MM = (0.005, 0.01, 0.035, 0.07)
FIELDS = ("ThreadId", "Region", "Bin", "LowerMm", "UpperMm", "Count",
          "TotalLengthMm", "MaxLengthMm")


def summarize(path):
    with uproot.open(path) as root:
        if "electron_steps" not in root or root["electron_steps"].num_entries == 0:
            raise ValueError("No electron step statistics; enable the diagnostic before initialization.")
        data = root["electron_steps"].arrays(FIELDS, library="np")
        workers = set(int(value) for value in root["runinfo"]["ThreadId"].array(library="np"))

    groups = {}
    for row in zip(*(data[field] for field in FIELDS)):
        thread, region, bin_id = map(int, row[:3])
        lower, upper, count, total, maximum = map(float, row[3:])
        if (thread not in workers or region not in range(5) or bin_id < 0
                or not all(math.isfinite(value) for value in (lower, upper, count, total, maximum))
                or lower < 0 or (upper != -1 and upper <= lower)
                or count < 0 or not count.is_integer() or total < 0 or maximum < 0
                or (count == 0 and (total != 0 or maximum != 0))
                or (count > 0 and (maximum < lower or (upper != -1 and maximum >= upper)))):
            raise ValueError("Invalid electron step histogram row.")
        bins = groups.setdefault((thread, region), {})
        if bin_id in bins:
            raise ValueError("Duplicate electron step histogram row.")
        bins[bin_id] = (lower, upper, int(count), total, maximum)

    if not workers or set(groups) != {(worker, region) for worker in workers for region in range(5)}:
        raise ValueError("Missing electron step histogram worker or region.")
    reference = None
    pooled = {region: [] for region in range(5)}
    for (thread, region), bins in groups.items():
        ids = sorted(bins)
        if ids != list(range(len(ids))):
            raise ValueError("Missing electron step histogram bin.")
        edges = [(bins[i][0], bins[i][1]) for i in ids]
        if (not edges or edges[0][0] != 0 or edges[-1][1] != -1
                or any(edges[i][1] != edges[i + 1][0] for i in range(len(edges) - 1))
                or not all(any(math.isclose(low, threshold, rel_tol=1e-12, abs_tol=0.)
                               for low, _ in edges) for threshold in THRESHOLDS_MM)):
            raise ValueError("Invalid electron step histogram boundaries.")
        if reference is None:
            reference = edges
        elif reference != edges:
            raise ValueError("Inconsistent electron step histogram boundaries.")
        if not pooled[region]:
            pooled[region] = [[low, high, 0, 0., 0.] for low, high in edges]
        for i in ids:
            pooled[region][i][2] += bins[i][2]
            pooled[region][i][3] += bins[i][3]
            pooled[region][i][4] = max(pooled[region][i][4], bins[i][4])
    return pooled


def percentile_bin(bins, fraction):
    count = sum(row[2] for row in bins)
    if not count:
        return "n/a"
    target = math.ceil(count * fraction)
    seen = 0
    for lower, upper, n, _, _ in bins:
        seen += n
        if seen >= target:
            upper_text = "inf" if upper < 0 else f"{upper * 1000:.3g}"
            return f"[{lower * 1000:.3g}, {upper_text})"
    raise ValueError("Invalid electron step histogram count.")


def format_report(pooled):
    lines = [
        "Electron step lengths in phantom annuli (unweighted, micrometres)",
        "Percentiles are histogram-bin intervals; steps are not independent histories.",
        "Region  Steps  Mean  Median bin  P90 bin  P99 bin  Max  >=5um  >=10um  >=35um  >=70um",
    ]
    for region, bins in sorted(pooled.items()):
        count = sum(row[2] for row in bins)
        if not count:
            lines.append(f"{region}  0  n/a  n/a  n/a  n/a  n/a  n/a  n/a  n/a  n/a")
            continue
        mean = sum(row[3] for row in bins) / count * 1000
        maximum = max(row[4] for row in bins) * 1000
        percentages = [
            100 * sum(row[2] for row in bins if row[0] >= threshold or
                      math.isclose(row[0], threshold, rel_tol=1e-12, abs_tol=0.)) / count
            for threshold in THRESHOLDS_MM
        ]
        lines.append(
            f"{region}  {count}  {mean:.4g}  {percentile_bin(bins, 0.5)}  "
            f"{percentile_bin(bins, 0.9)}  {percentile_bin(bins, 0.99)}  {maximum:.4g}  "
            + "  ".join(f"{value:.2f}%" for value in percentages)
        )
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root_file", type=Path)
    args = parser.parse_args()
    try:
        print(format_report(summarize(args.root_file)))
    except (OSError, KeyError, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
