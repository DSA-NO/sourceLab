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
Set `LAB_OUTPUT_DIR` to change the parent directory; a relative path is resolved from the application's startup directory. If the build's source directory no longer exists, the default is `output/` in the startup directory. Generated results are Git-ignored and are not automatically deleted.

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

## Electron step-length diagnostic

The optional diagnostic records the actual Geant4 electron step lengths in
each phantom annulus without changing the stepping or physics. It is off by
default; enable it before `/run/initialize` with
`/sourceLab/diagnostic/electronSteps true`. A 100,000-event water example with
the 0.003 mm production cut is provided:

```bash
./scripts/run-micromamba.sh exec cmake --build build --parallel 4
./scripts/run-micromamba.sh exec ./build/sourceLab -t 4 \
  -b macros/run-cs137-water-electron-steps.mac
./scripts/run-micromamba.sh exec python analysis/summarize_electron_steps.py \
  /path/to/sourceLab-output.root
```

Use the printed `Output path:` as the ROOT file. The report pools worker
histograms and shows the number of steps, mean, approximate median/90th/99th
percentile bin intervals, maximum, and fractions at or above 5, 10, 35, and
70 µm. Percentiles describe steps, not independent source histories; steps
within a history are correlated. A 100,000-event run is a pilot, not a
precision study.

The `electron_steps` tree contains per-worker, per-annulus histograms of
unweighted `G4Step::GetStepLength()` values, including underflow and overflow.
Only electron steps dispatched to the phantom sensitive detector are counted;
zero-length steps without energy deposit are not dispatched. The pre-step
volume identifies the annulus. Each row has `ThreadId`, `Region`, `Bin`,
`LowerMm`, `UpperMm`, `Count`, `TotalLengthMm`, and `MaxLengthMm`; an upper
edge of -1 indicates overflow. Each bin is lower-inclusive and upper-exclusive.
Counts are stored as exact integers in double-precision columns, with a fatal
error if a per-worker bin count exceeds the exactly representable range. The
tree is empty when disabled. Old ROOT files cannot supply these statistics.
Reported step lengths are the Geant4 step lengths, not dynamically proposed
limits or necessarily straight-line displacements.

## Production-cut and EM-model study

Run the 10-million-event water and tissue macros across the three EM models and
four production range cuts:

```bash
./scripts/run-micromamba.sh build
./scripts/run-micromamba.sh exec python analysis/run_cut_study.py --threads 16
```

The default matrix is 24 sequential runs at 1 cm height: both materials, `option4`,
`livermore`, and `penelope`, and cuts of `0.1`, `0.03`, `0.01`, and `0.003` mm.
The application must be built first. For a quick end-to-end check, reduce the
event count:

```bash
./scripts/run-micromamba.sh exec python analysis/run_cut_study.py \
  --models option4 --materials water --cuts 0.01 --events 100 --threads 1
```

For an optional height sweep, use for example:

```bash
./scripts/run-micromamba.sh exec python analysis/run_cut_study.py \
  --heights-cm 0.5 1 5 --repeats 3 --threads 16
```

Height applies equally to the source cylinder, wall and phantom. With the
other defaults and three repeats this is 216 runs. The runner substitutes the
height in the standard geometry setup before initialization. All heights must
be unique and in the inclusive range 0.5–10 cm. A 5 cm run reproduces the
NORDOS task height; the default changed from 5 cm to 1 cm.

Each study gets a new directory under `output/` (or use `--output-dir`).
It contains per-run ROOT files, text reports with pooled dose statistics, and
logs for each run. `summary.csv` contains whole-phantom and per-annulus dose,
energy deposit, and charged-particle track length for every configuration:
mean per event, sample standard deviation, standard error, relative standard
error, and total for each quantity. The units are Gy, MeV, and mm, respectively.
Both CSV files include `HeightCm`, and each run tag and manifest entry includes
the height. Annulus masses in `summary.csv` allow dose and deposited energy to
be compared together. Scores are per event, not exposure-scaled: comparing at
fixed total activity uses the same decay count for every height, whereas fixed
activity per source mass requires height-dependent decay counts.
The existing dose columns retain their names; the new columns use `Edep` and
`TrackLength` in their names. Per-run reports provide the same statistics.
For each annulus, `summary.csv` and the per-run reports also provide integrated
photon and electron fluence in cm^-2. `fluence.csv` contains the corresponding
energy-binned and integrated statistics, with one row per run, particle,
annulus, and bin; values are bin-integrated fluence, not per-unit-energy spectra.
For a steady source, multiply `MeanFluencePerEventPerCm2` by the number of
source decays during the exposure to estimate the exposure fluence, assuming
each event represents one source decay. Divide a finite bin's fluence by its
width in keV to obtain fluence per keV. The simulated-event total is not an
exposure-scaled value.

`summary.md` provides whole-phantom comparison tables and embedded SVG plots
of each quantity's mean per event versus production cut for every scoring
annulus. Each height, material and quantity has its own figure, each annulus has its
own vertical scale, and symbols distinguish EM models. Error bars show one
statistical standard error when available; uncertainties do not include
systematic effects. Track length combines charged-particle species and is not
electron or photon fluence.

The report also contains photon and electron energy spectra for each material
and EM model, separately for each height, with one panel per annulus. Each finite bin is plotted as mean
fluence per event divided by its width in keV (cm^-2 keV^-1 per event).
Cuts use different colors; independent repeats are drawn separately with
line styles cycling after six repeats, not pooled. Both axes are logarithmic,
each annulus has its own vertical scale, and zero bins are omitted. Underflow
and overflow are excluded from the plots but remain in `fluence.csv`, together with statistical
uncertainties, which are not drawn on the spectra. Bin energies are pre-step
kinetic energies; check step-size and production-cut convergence when
interpreting the spectra.

`study.json` records the run matrix and output
paths. Runs stop on the first failure, leaving completed results, partial
summaries, and a manifest with the failing job. Previously generated summaries
are not modified automatically; older ROOT files without fluence scores cannot
be used to reconstruct photon and electron fluence.

Use `--dry-run` to inspect the job matrix without starting simulations. The
`--models`, `--materials`, and `--cuts` options can select a subset; `--events`
overrides the macro event count for pilot runs. `--repeats N` runs each selected
configuration N times (default: 1), multiplying the number of simulations.
For example:

```bash
./scripts/run-micromamba.sh exec python analysis/run_cut_study.py \
  --models option4 --materials water --cuts 0.01 --events 100 \
  --threads 2 --repeats 3 --base-seed 12345
```

Each configuration and repeat gets a deterministic, distinct seed pair derived
from the base seed (default: `12345`), material, EM model, cut, height, event count,
and repeat number. The same inputs reproduce the same pairs even when running
a subset or changing job order; change `--base-seed` for a new study. Seed
pairs differ from earlier versions, which did not include height in the seed.
Duplicate pairs within a study are rejected. Different seed pairs are intended to provide
separate pseudorandom streams, not a mathematical guarantee of non-overlap or
statistical independence.
The runner sets `/random/setSeeds` before initialization. Seeds and repeat
numbers appear in `study.json`, per-run reports, and `summary.csv`; the ROOT
`runinfo` tree itself does not contain these seed values. Repeats remain
separate in summaries and plots rather than being pooled; points can overlap.
Reproducibility also depends on the application, Geant4/CLHEP version, random
engine, and run configuration.

The cut is applied through
`/run/setCut` before initialization, and each generated macro has a unique tag
containing its material, EM model, event count, cut, and repeat number.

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
| `ThreadId` | int | Geant4 scoring thread ID |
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
| `ThreadId` | int | Geant4 scoring thread ID |
| `Region` | int | Region copy number (0–4) |
| `InnerRadiusMm` | double | Region inner radius in mm |
| `OuterRadiusMm` | double | Region outer radius in mm |
| `MassG` | double | Region mass in g |
| `Edep` | double | Total energy deposit (Geant4 units) |
| `TrackL` | double | Total charged track length (Geant4 units) |
| `Dose` | double | Total dose (Geant4 units) |

### score_statistics (Worker Statistics)

Statistical summary for the whole phantom and each region, with one row per quantity per worker (or per run in sequential mode):

| Field | Type | Description |
|-------|------|-------------|
| `ThreadId` | int | Scoring thread ID |
| `Region` | int | -1 for the whole phantom, 0–4 for annuli |
| `Quantity` | string | `Dose`, `Edep`, or charged `TrackL` |
| `Events` | int | Number of events, including zero scores |
| `Mean` | double | Mean score |
| `M2` | double | Sum of squared deviations from the mean |
| `StdDev` | double | Sample standard deviation |
| `StdErr` | double | Standard error of the mean |

### fluence_statistics (Worker Fluence Statistics)

Each worker writes per-event moments for each annulus and for photons (`gamma`)
and electrons (`e-`). The quantity is volume-averaged track length, including
particles produced within the annulus and track weights. Its `Mean` is in
Geant4 internal mm^-2 and `M2` is in mm^-4. Multiply the mean and standard
error by 100 for cm^-2 (and M2 by 10,000 for cm^-4).

| Field | Description |
|-------|-------------|
| `ThreadId`, `Region`, `Particle` | Worker, annulus 0-4, and particle |
| `Bin` | -1 = integrated total; 0 = underflow; 1-80 = energy bins; 81 = overflow |
| `LowerEnergyKeV`, `UpperEnergyKeV` | Energy bounds; upper -1 indicates no upper bound |
| `Events` | Event count, including zero scores |
| `Mean`, `M2` | Mean and sum of squared deviations of per-event fluence |

Bins 1-80 are logarithmic from 0.1 keV to 2000 keV, lower-inclusive and
upper-exclusive; energies below and at/above the range go into underflow and
overflow, respectively. All steps are assigned using their pre-step kinetic
energy. Electron energy can change within a step, so check spectral sensitivity
to step size as well as production cuts. The integrated row is accumulated per
event, so its standard error accounts for correlations between bins; do not
derive it by adding bin standard errors in quadrature. ROOT files do not store
per-event fluence spectra.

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

## Statistical interpretation

Each `score_statistics` row describes one quantity (`Dose`, `Edep`, or charged `TrackL`) per worker, or the whole run in sequential mode. `Region` is -1 for the whole phantom and 0–4 for the five annuli; columns are `ThreadId`, `Region`, `Quantity`, `Events`, `Mean`, `M2`, `StdDev`, and `StdErr`. Every event is included, including zero scores. `M2` is the sum of squared deviations from the mean; `StdDev = sqrt(M2/(Events-1))` is the sample standard deviation and `StdErr = StdDev/sqrt(Events)` estimates the uncertainty of the per-event mean for independent events. For fewer than two events, `StdDev` and `StdErr` are NaN. Scores use Geant4 internal units; `M2` uses their squares.

For MT output, do not average worker standard deviations or errors. For each region and quantity, combine worker counts, means, and M2 using `N = sum(n_i)`, `mean = sum(n_i*mean_i)/N`, and `M2 = sum(M2_i + n_i*(mean_i-mean)^2)`, ignoring empty workers. Then calculate the run-level standard deviation and standard error as above. The console also prints the combined statistics. Whole-phantom event scores are summed before computing statistics, preserving correlations between regions. These are statistical uncertainties only, not systematic uncertainties or validation of the physics model. `RandomState` records Geant4's serialized engine state at the beginning of each sequential run or MT worker run, providing random-state provenance. It is not a per-event seed log, so it does not by itself guarantee exact replay of a multithreaded run. Run configuration, Geant4/CLHEP versions, thread count, and event scheduling can also affect reproducibility.

## See Also

- [README.md](README.md) - Project overview and getting started guide
