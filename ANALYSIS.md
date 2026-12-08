# Data Analysis Guide

After running a simulation with sourceLab, the output is a ROOT file with run metadata, event-level scores, and worker statistics. This guide shows how to inspect and analyze the results.

## Output Location and Naming

Each run creates output in a timestamped directory. For example:

```
output/2026-01-01T120000Z/sourceLab-cs137-water-annulus.root
```

The full path is printed at run end as `Output path:`. The filename is composed as:
- `sourceLab-` (prefix)
- `<tag>` (set via `/sourceLab/output/tag` in the macro)
- `.root` (extension)

Output is organized by UTC timestamp to prevent overwrites even when running concurrently or repeatedly.

## Quick Summary Report

Generate a text report with run metadata and dose statistics:

```bash
./scripts/run-micromamba.sh exec python analysis/summarize_phantom.py output/2026-01-01T120000Z/sourceLab-cs137-water-annulus.root
```

This produces both console output and a file `sourceLab-cs137-water-annulus-report.txt` with:
- Run metadata (source, geometry, material, physics model, etc.)
- Total phantom dose (mean, std dev, standard error)
- Per-region doses and statistics
- Event count and worker information

**Options:**
- `--output /path/to/report.txt` - Save report to a custom location
- Reports are not overwritten by default; use `--force` to replace

The script handles:
- Both water and tissue phantoms
- Single-threaded and multi-threaded runs
- Large files efficiently (reads only metadata and statistics trees)
- Current five-region and older six-region geometries

## Direct Data Access with Python and Uproot

For custom analysis, access the data directly using Python and Uproot (included in the lab environment).

### Inspect Available Trees and Metadata

```bash
./scripts/run-micromamba.sh exec python - output/2026-01-01T120000Z/sourceLab-cs137-water-annulus.root <<'PY'
import sys
import uproot

with uproot.open(sys.argv[1]) as root_file:
    print("Available trees:", root_file.keys(cycle=False))
    print("Runinfo metadata:", root_file["runinfo"].keys())
    info = root_file["runinfo"].arrays(["Tag", "Source", "Geometry", "EMModel", "Events"], library="np")
    print("Tag:", info["Tag"][0])
    print("Source:", info["Source"][0])
    print("Events:", info["Events"][0])
PY
```

### Read Per-Event Scores

The `phantom` ntuple contains one row per event with cumulative phantom scores:

```bash
./scripts/run-micromamba.sh exec python - output/2026-01-01T120000Z/sourceLab-cs137-water-annulus.root <<'PY'
import sys
import uproot

with uproot.open(sys.argv[1]) as root_file:
    scores = root_file["phantom"]
    print("Events:", scores.num_entries)
    # Read first 10 doses (Geant4 internal units: 1e-12 Gy)
    doses = scores["Dose"].array(entry_stop=10, library="np")
    print("First 10 doses (Geant4 units):", doses)
    # Convert to Gy
    doses_gy = doses * 1e-12
    print("First 10 doses (Gy):", doses_gy)
PY
```

### Inspect Per-Region Scores

The `water_regions` ntuple has one row per region per event:

```bash
./scripts/run-micromamba.sh exec python - output/2026-01-01T120000Z/sourceLab-cs137-water-annulus.root <<'PY'
import sys
import uproot

with uproot.open(sys.argv[1]) as root_file:
    regions = root_file["water_regions"]
    # Get all data for the first event
    arrays = regions.arrays(["EventId", "Region", "Dose", "Edep"], library="np")
    first_event_mask = arrays["EventId"] == 0
    print("Region scores for event 0:")
    print("  Region:", arrays["Region"][first_event_mask])
    print("  Dose (Geant4 units):", arrays["Dose"][first_event_mask])
PY
```

### Access Run-Level Statistics

The `water_region_run` ntuple has one row per region per worker (or per region in sequential mode):

```bash
./scripts/run-micromamba.sh exec python - output/2026-01-01T120000Z/sourceLab-cs137-water-annulus.root <<'PY'
import sys
import uproot

with uproot.open(sys.argv[1]) as root_file:
    run_data = root_file["water_region_run"]
    arrays = run_data.arrays(["Region", "MassG", "Dose"], library="np")
    for region in range(5):
        mask = arrays["Region"] == region
        mass = arrays["MassG"][mask][0]
        dose = arrays["Dose"][mask]
        print(f"Region {region}: mass={mass} g, dose={dose} Geant4 units")
PY
```

## Understanding the Schema

### runinfo (Run Metadata)

Standard metadata for all runs, one row per worker (or one row in sequential mode):

| Field | Type | Description |
|-------|------|-------------|
| `Tag` | string | User-provided scenario tag (from `/sourceLab/output/tag`) |
| `Source` | string | Particle source identifier (e.g., `cs137`) |
| `Geometry` | string | Geometry label (e.g., `water-annulus`, `tissue-annulus`) |
| `Region` | string | Scoring region (e.g., `phantom`) |
| `DepthCm` | double | Depth metadata in cm |
| `EMModel` | string | EM physics model used (`option4`, `livermore`, `penelope`) |
| `RadioactiveDecay` | string | Decay physics status (`on` or `off`) |
| `Events` | int | Number of events processed by this worker |
| `ThreadId` | int | Worker thread ID (0 in sequential mode) |
| `Geant4Version` | string | Geant4 version string |
| `RandomEngine` | string | Random number engine name |
| `RandomState` | string | Serialized RNG state at run start |
| `PhantomMaterial` | string | Material name (e.g., `G4_WATER`, `G4_TISSUE_SOFT_ICRP`) |

### phantom (Per-Event Scores)

Whole-phantom cumulative energy and dose:

| Field | Type | Description |
|-------|------|-------------|
| `Edep` | double | Total energy deposit in phantom (Geant4 units) |
| `TrackL` | double | Total charged track length (Geant4 units) |
| `Dose` | double | Total dose in phantom (Geant4 units) |

### water_regions (Per-Region Per-Event Scores)

Region-by-region breakdown, one row per region per event:

| Field | Type | Description |
|-------|------|-------------|
| `EventId` | int | Event number |
| `ThreadId` | int | Worker thread ID |
| `Region` | int | Region copy number (0–4) |
| `Edep` | double | Energy deposit (Geant4 units) |
| `TrackL` | double | Charged track length (Geant4 units) |
| `Dose` | double | Dose (Geant4 units) |

### water_region_run (Per-Region Run-Level Scores)

Summary per region, one row per region per worker:

| Field | Type | Description |
|-------|------|-------------|
| `ThreadId` | int | Worker thread ID (0 in sequential mode) |
| `Region` | int | Region copy number (0–4) |
| `InnerRadiusMm` | double | Region inner radius in mm |
| `OuterRadiusMm` | double | Region outer radius in mm |
| `MassG` | double | Region mass in g |
| `Edep` | double | Total energy deposit (Geant4 units) |
| `TrackL` | double | Total charged track length (Geant4 units) |
| `Dose` | double | Total dose (Geant4 units) |

### score_statistics (Worker Statistics)

Statistical summary of whole-phantom scores, one row per worker:

| Field | Type | Description |
|-------|------|-------------|
| `ThreadId` | int | Worker thread ID |
| `Count` | long | Number of non-zero events |
| `Mean` | double | Mean dose |
| `M2` | double | Sum of squared deviations (for std dev calculation) |

## Unit Conversions

Geant4 uses internal SI units:
- Energy: MeV
- Length: mm
- Time: ns
- Dose (gray): mm²/ns² = 1e-12 Gy

**Common conversions:**

```python
GRAY_IN_GEANT4_UNITS = 1e-12

# Dose
dose_gy = dose_geant4 * GRAY_IN_GEANT4_UNITS

# Energy
energy_mev = energy_geant4

# Track length
length_mm = track_length_geant4
```

## Multi-Threaded Run Statistics

For multi-threaded runs (`-t` flag), each worker writes its own row to `runinfo` and `water_region_run`. The `summarize_phantom.py` script automatically combines statistics correctly:

- Event counts are summed across workers
- Dose means are weighted by event count
- Variance (M2) is combined using Welford's algorithm
- Per-region masses and radii are repeated (not summed)

To combine statistics manually:

```python
import math

# From each worker: (count, mean, m2)
workers = [(100, 5.0e-12, 2.5e-24), (100, 4.8e-12, 2.3e-24)]

count = sum(n for n, _, _ in workers)
mean = sum(n*m for n, m, _ in workers) / count
m2 = sum(m2 for _, _, m2 in workers)

# Add cross-worker variance
for n, m, _ in workers:
    delta = m - mean
    m2 += n * delta * delta

variance = m2 / (count - 1)
stddev = math.sqrt(variance)
stderr = stddev / math.sqrt(count)

print(f"Combined: {count} events, mean={mean:.3e} ± {stderr:.3e} Gy")
```

## Example: Dose vs. Region

Extract doses by region from a run:

```bash
./scripts/run-micromamba.sh exec python - output/2026-01-01T120000Z/sourceLab-cs137-water-annulus.root <<'PY'
import sys
import numpy as np
import uproot

with uproot.open(sys.argv[1]) as root_file:
    # Get run info
    info = root_file["runinfo"].arrays(["Events"], library="np")
    total_events = info["Events"].sum()
    
    # Get per-region run-level data
    run_data = root_file["water_region_run"].arrays(["Region", "Dose", "MassG"], library="np")
    
    regions = np.unique(run_data["Region"])
    for region in regions:
        mask = run_data["Region"] == region
        dose = run_data["Dose"][mask].sum()
        mass = run_data["MassG"][mask][0]  # Same for all workers
        dose_gy = dose * 1e-12
        dose_per_event = dose_gy / total_events
        print(f"Region {region}: {dose_gy:.3e} Gy total, {dose_per_event:.3e} Gy/event, mass={mass} g")
PY
```

## Visualizing Results

For quick visualization, convert to CSV:

```bash
./scripts/run-micromamba.sh exec python - output/2026-01-01T120000Z/sourceLab-cs137-water-annulus.root <<'PY'
import sys
import csv
import uproot

with uproot.open(sys.argv[1]) as root_file:
    scores = root_file["phantom"]
    with open("doses.csv", "w") as f:
        writer = csv.writer(f)
        writer.writerow(["EventId", "Dose_Gy"])
        for i, dose in enumerate(scores["Dose"].array(library="np")):
            writer.writerow([i, dose * 1e-12])
    print("Wrote doses.csv")
PY
```

Then use your preferred tool (Python matplotlib, R, etc.) to analyze the CSV.

## Troubleshooting

**"No such tree" error:** The file may not have been fully written. Check the console output for `Output path:` and ensure the run completed successfully.

**"Workers have invalid statistics":** This indicates a scoring error. Check the console output for warnings or exceptions during the run.

**Large file memory issues:** Use `entry_start` and `entry_stop` in Uproot to read in chunks:

```python
# Read 1000 events at a time
for start in range(0, num_entries, 1000):
    stop = min(start + 1000, num_entries)
    doses = scores["Dose"].array(entry_start=start, entry_stop=stop, library="np")
    # process batch
```
