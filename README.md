# sourceLab

[![CI (main)](https://github.com/DSA-NO/sourceLab/actions/workflows/ci.yml/badge.svg?branch=main&event=push)](https://github.com/DSA-NO/sourceLab/actions/workflows/ci.yml?query=branch%3Amain+event%3Apush)

This project is a Geant4 application focused on simulating radioactive and source-driven particle emission using a GPS-based primary generator setup.

## Start Here (new users)

Use this as the default onboarding path. It simulates a clean shell, clones from GitHub, installs micromamba if needed, and runs the app.

```bash
env -i HOME="$HOME" USER="$USER" TERM="${TERM:-xterm-256color}" LANG="${LANG:-C.UTF-8}" PATH="/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin" bash --noprofile --norc

git clone https://github.com/DSA-NO/sourceLab.git
cd sourceLab
./scripts/install-micromamba.sh
export PATH="$HOME/.local/bin:$PATH"
./scripts/run-micromamba.sh build
./scripts/run-micromamba.sh run
```

This catches onboarding issues such as missing shell init, stale local Geant4 settings, or path-dependent macro/runtime assumptions.

## Quick start (already cloned)

If you already have the repository checked out, use this shorter path:

```bash
cd sourceLab
./scripts/install-micromamba.sh
export PATH="$HOME/.local/bin:$PATH"
./scripts/run-micromamba.sh build
./scripts/run-micromamba.sh run
```

On Linux x86-64, this creates `geant4-sourceLab` from `environment-linux-64.lock` or checks that an existing environment matches it, then builds and runs the app in batch mode. Other platforms use `environment.yml` without lock verification.

### Locked environment maintenance

`environment.yml` declares the dependencies; `environment-linux-64.lock` records the exact conda packages used locally and in Linux CI. The run script stops if the manifest or installed conda packages do not match the lock. Check without building with `./scripts/run-micromamba.sh check`.

To replace a mismatched environment, first save anything you need from it. These commands remove the entire named environment, including packages you added:

```bash
micromamba env remove -n geant4-sourceLab
./scripts/run-micromamba.sh setup
```

After intentionally changing `environment.yml`, regenerate the lock on Linux x86-64 using a fresh temporary solve. Review and commit both files:

```bash
tmp="$(mktemp -d)"
micromamba create -y -p "$tmp/env" -f environment.yml
{
  printf '# Generated from environment.yml for linux-64.\n'
  printf '# environment.yml sha256: %s\n' "$(sha256sum environment.yml | awk '{print $1}')"
  printf '@EXPLICIT\n'
  micromamba list -p "$tmp/env" --explicit --md5 | grep '^https\?://'
} > "$tmp/environment-linux-64.lock"
mv "$tmp/environment-linux-64.lock" environment-linux-64.lock
micromamba env remove -y -p "$tmp/env"
rmdir "$tmp"
```

Run these commands in a shell with `set -e` and `set -o pipefail` so a failed solve or export does not replace the lock. Lock verification checks conda package records, not changes made by pip or manual edits inside an environment.

Builds, runs and `exec` commands use `scripts/run-isolated.sh` to clear inherited compiler, library, Geant4 dataset, ROOT, CMake and Python paths before activating the lab environment. Operating-system libraries are still required. An interactive shell or a direct `micromamba run` can reintroduce settings from the user's shell.

If you want an interactive shell inside the environment:

```bash
./scripts/run-micromamba.sh shell
```

You can also pass a macro directly:

```bash
./scripts/run-micromamba.sh run -b run.mac
```

There are also simple smoke-test macro examples:

```bash
./scripts/run-micromamba.sh run -b run-simple.mac
./scripts/run-micromamba.sh run -v vis-simple.mac
```

For explicit source and geometry control, use the fully-named macros:

```bash
./scripts/run-micromamba.sh run -b run-cs137-water-annulus.mac
./scripts/run-micromamba.sh run -b run-cs137-tissue-annulus.mac
```

Each `run-<source>-<geometry>.mac` name explicitly specifies both the particle source and detector geometry. `run-simple.mac` is an alias for the default: `run-cs137-water-annulus.mac`.

For higher-statistics runs or demonstrations:

```bash
./scripts/run-micromamba.sh run -t 16 -b run-cs137-statistics-water-annulus.mac
./scripts/run-micromamba.sh run -r on -b run-cs137-decay-water-annulus.mac
```

The first runs 10 million Cs-137 events across 16 threads and writes `sourceLab-cs137-statistics-10m.root` in a timestamped output folder. The second runs 200 events with radioactive decay physics enabled (use `-r on`) to demonstrate Cs-137 → Ba-137m decay chains. Adjust `/run/beamOn` in each macro to change event counts. Ten million events is a starting point for the statistics macro; check the reported standard errors for the quantity and regions you care about. Large runs produce correspondingly larger ROOT files.

The default batch and visual macros configure Cs-137 ions at rest, sampled uniformly throughout the Cs-137 cylinder:

- `macros/source-cs137.mac`: Cs-137 identity and energy
- `macros/position-cs137-cylinder.mac`: cylinder position distribution
- `macros/source.mac`: compatibility alias for `source-cs137.mac`

For an interactive visualization session (use `/run/beamOn 5` to generate events):

```bash
./scripts/run-micromamba.sh run -v init_vis.mac
```

Use `-p option4|livermore|penelope` to select the EM sub-model. For example:

```bash
./scripts/run-micromamba.sh run -p livermore -b run-cs137-water-annulus.mac
```

Radioactive decay physics is enabled by default. Use `-r on|off` to enable or disable it; with `-r off`, Cs-137 ions will not undergo radioactive decay. For example:

```bash
./scripts/run-micromamba.sh run -r off -b run-cs137-water-annulus.mac
```

## Macro naming conventions

sourceLab macros follow a consistent naming convention to distinguish their role and execution context:

- **`run-<source>-<geometry>.mac`** (batch entry points): Direct simulation runs executable via `./scripts/run-micromamba.sh run -b run-<source>-<geometry>.mac`. **Every run macro explicitly names both the source and geometry**, making simulation intent clear at a glance. Each macro sets output metadata, configures the detector, calls `/run/initialize`, loads source/position presets, and executes `/run/beamOn`. Examples: `run-simple.mac` (alias), `run-cs137-water-annulus.mac`, `run-cs137-tissue-annulus.mac`, `run-cs137-statistics-water-annulus.mac`, `run-cs137-decay-water-annulus.mac`.

- **`vis-*.mac`** (visualization entry points): Interactive visualization runs executable via `./scripts/run-micromamba.sh run -v vis-*.mac`. These macros are identical to `run-*.mac` equivalents but include `/vis/open OGL` and reduced event counts for responsiveness. Examples: `vis-simple.mac`, `vis.mac`.

- **`setup-<geometry>-geometry.mac`** (geometry setup macros): Reusable geometry configuration layers that set detector parameters and call `/run/initialize`, but do NOT specify or execute sources. Callers must provide source composition via `source-*.mac` and `position-*.mac`. These macros are not meant for direct user execution. Example: `setup-annulus-geometry.mac` is executed by all `run-cs137-*-annulus.mac` macros, allowing different sources to reuse the same geometry setup.

- **`source-*.mac`** (source presets): Particle identity, energy, and spectrum definitions. These macros never call `/run/initialize` or `/run/beamOn`; they are composed into run macros. Examples: `source-cs137.mac`.

- **`position-*.mac`** (position presets): Spatial distribution and direction definitions for a source. These macros never call `/run/initialize` or `/run/beamOn`; they are composed into run macros. Examples: `position-cs137-cylinder.mac`.

- **`init_vis.mac`**: Minimal visualization setup for interactive exploration.

**Key principle**: The name of a `run-*.mac` macro fully specifies what is being simulated (source and geometry), making it clear to users what will happen and enabling future expansion to other source/geometry combinations without geometry duplication.

## Source and phantom geometry

The default geometry is a 30 cm cubic `G4_AIR` world (density 0.00120479 g/cm3) containing three concentric, centered regions: a 5 cm tall metallic Cs-137 cylinder (radius 2.375 mm, density 1.873 g/cm3), an open-ended `G4_STAINLESS-STEEL` cylindrical wall (density 8 g/cm3, 0.8 mm radial thickness), and a `G4_WATER` annular phantom (density 1 g/cm3, outer radius 33.210 mm, height 5 cm). The Cs-137 material uses a single Cs-137 isotope. All three regions have the same height.

The dimensions and phantom material can be set before `/run/initialize` through `/sourceLab/geometry/*`:

```tcl
/sourceLab/geometry/worldSize 30 cm
/sourceLab/geometry/phantomHeight 5 cm
/sourceLab/geometry/sourceRadius 2.375 mm
/sourceLab/geometry/sourceShellThickness 0.8 mm
/sourceLab/geometry/phantomMaterial G4_WATER
```

The material choices are `G4_WATER` (the default, 1 g/cm3) and `G4_TISSUE_SOFT_ICRP` (1.03 g/cm3). The command applies to all five annuli and is available only before initialization; use separate runs for water and tissue. `run-cs137-water-annulus.mac` and `run-cs137-tissue-annulus.mac` provide the standard combinations. The `/sourceLab/output/geometry` value is a user-provided label, not a material selector; update that label when adapting an existing run macro.

Dose, energy deposit, and charged track length are scored in five contiguous phantom annuli. Regions 0, 2, and 4 are 0.07 mm thick: region 0 starts immediately outside the steel, and regions 2 and 4 are centered 10 mm and 30 mm outside the steel, respectively. Regions 1 and 3 fill the gaps. All have the phantom height. Region 4 ends at the phantom's outer radius and borders the air world. The radius is derived from the source radius and wall thickness; `/sourceLab/geometry/phantomRadius` has been removed. Initialization rejects a phantom that does not fit inside the world.

The source, shell, and phantom annuli are separate sibling volumes in the air world. Each primitive dose scorer uses its annulus's mass for the selected material. The existing `phantom` event ntuple and `run` summary contain whole-phantom scores, with dose calculated as total phantom energy deposit divided by total phantom mass. At run end, the mass-weighted sum of the five region doses and the accumulated whole-phantom dose are checked against total phantom energy divided by total mass (relative tolerance `1e-10`, with exact agreement for zero); a mismatch is fatal. Both calculations use the same region hits, so this checks scoring normalization and aggregation rather than independently validating the geometry or physics.

The `water_regions` ntuple contains five rows per event, with `EventId`, `ThreadId`, `Region` (copy numbers 0–4), `Dose`, `Edep`, and `TrackL`. The `water_region_run` ntuple has five rows per run in sequential mode or per worker in MT mode, with `ThreadId`, `Region`, `InnerRadiusMm`, `OuterRadiusMm`, `MassG`, `Dose`, `Edep`, and `TrackL`. These legacy tree names are retained for both materials. Dose, energy, and track-length columns use Geant4 internal units, as in the existing ntuples. Sum each region's run scores across workers; region masses and radii are repeated, not additive. `/sourceLab/output/depth` remains metadata and defaults to `0 cm`.

The default runs and `run-cs137-decay-water-annulus.mac` sample Cs-137 ions uniformly throughout the inner source cylinder. The GPS radius and half-height in `position-cs137-cylinder.mac` match the default geometry dimensions. If the source radius or phantom height is changed, update the GPS radius or half-height to match.

## Output metadata and file naming

sourceLab exposes output metadata commands under `/sourceLab/output/`.

Set metadata in a macro before `/run/beamOn`:

```tcl
/sourceLab/output/tag cs137-cylinder
/sourceLab/output/source cs137
/sourceLab/output/geometry water-annulus
/sourceLab/output/region phantom
/sourceLab/output/depth 0 cm
```

Allowed source labels are: `unspecified`, `cs137`.
Legacy alias `cs-137` is accepted and canonicalized.

Output file naming:

- default tag (unset): `sourceLab-default.root`
- custom tag: `sourceLab-<tag>.root`

Each run writes its ROOT file under `output/<UTC-timestamp>/` in the sourceLab project directory. A numeric suffix is added if the timestamp already exists, so repeated or concurrent runs do not overwrite each other. The full output path is printed as `Output path:`. Set `LAB_OUTPUT_DIR` to use a different parent directory; a relative path is resolved from the directory where the application starts, before it switches to the macro directory. If the build's source directory no longer exists, the default is `output/` in the startup directory. The `output/` folder is included in the repository, but generated results are Git-ignored and are not automatically deleted.

### Read output with Uproot

NumPy and Uproot are in the lab environment; full ROOT is not required. The paths below are illustrative: replace them with the reported `Output path:` from your run.

Generate a text report with run metadata and pooled dose statistics for the whole phantom and each region:

```bash
./scripts/run-micromamba.sh exec python analysis/summarize_phantom.py output/2026-01-01T120000Z/sourceLab-run-simple.root
```

The `exec` mode creates or verifies the environment like `run`, then executes the given command without rebuilding the application. By default, the report is saved beside the ROOT file as `<filename>-report.txt` and printed to the terminal. Use `--output /path/to/report.txt` to choose another location. Existing reports are not overwritten. `summarize_phantom.py` supports both phantom materials; `summarize_water.py` remains a compatibility entry point. The report reads the small metadata and statistics trees, not the per-event trees, so it can also handle large runs. It combines worker counts, means and M2 correctly, includes zero-score events, and reports total dose, per-event mean, sample standard deviation and standard error in Gy. Uncertainties are statistical only. It supports the current five-region geometry and the older six-region geometry. Files without `score_statistics` cannot be summarized; files without random-state or material metadata are marked accordingly.

For direct access to the data, this smaller example inspects the phantom tree:

```bash
./scripts/run-micromamba.sh exec python - output/2026-01-01T120000Z/sourceLab-run-simple.root <<'PY'
import sys
import uproot

with uproot.open(sys.argv[1]) as root_file:
    scores = root_file["phantom"]
    print("Trees:", root_file.keys(cycle=False))
    print("Events:", scores.num_entries)
    print("First doses (Geant4 internal units):", scores["Dose"].array(entry_stop=5, library="np"))
    print("Events per run/worker:", root_file["runinfo"]["Events"].array(library="np"))
PY
```

The example reads only five doses, not a whole large output file. CI runs CTest and verifies a small generated ROOT file with Uproot.

Allowed `tag` characters are letters, digits, `-`, and `_`.

The `runinfo` ntuple uses the standardized schema:

- `Tag`
- `Source`
- `Geometry`
- `Region`
- `DepthCm`
- `EMModel`
- `RadioactiveDecay`
- `Events`
- `ThreadId`
- `Geant4Version` (version used to build the application)
- `RandomEngine` (engine used by the scoring thread)
- `RandomState` (Geant4 serialized engine state at the beginning of that run or worker run)
- `PhantomMaterial` (the selected Geant4 material name; absent in legacy water files)

Policy: `runinfo` stores one row per run in sequential mode, and one row per worker in MT mode. Use `ThreadId` to identify worker provenance.

Each `score_statistics` row describes one quantity (`Dose`, `Edep`, or charged `TrackL`) per worker, or the whole run in sequential mode. `Region` is -1 for the whole phantom and 0–4 for the five annuli; columns are `ThreadId`, `Region`, `Quantity`, `Events`, `Mean`, `M2`, `StdDev`, and `StdErr`. Every event is included, including zero scores. `M2` is the sum of squared deviations from the mean; `StdDev = sqrt(M2/(Events-1))` is the sample standard deviation and `StdErr = StdDev/sqrt(Events)` estimates the uncertainty of the per-event mean for independent events. For fewer than two events, `StdDev` and `StdErr` are NaN. Scores use Geant4 internal units; `M2` uses their squares.

For MT output, do not average worker standard deviations or errors. For each region and quantity, combine worker counts, means, and M2 using `N = sum(n_i)`, `mean = sum(n_i*mean_i)/N`, and `M2 = sum(M2_i + n_i*(mean_i-mean)^2)`, ignoring empty workers. Then calculate the run-level standard deviation and standard error as above. The console also prints the combined statistics. Whole-phantom event scores are summed before computing statistics, preserving correlations between regions. These are statistical uncertainties only, not systematic uncertainties or validation of the physics model. `RandomState` records Geant4's serialized engine state at the beginning of each sequential run or MT worker run, providing random-state provenance. It is not a per-event seed log, so it does not by itself guarantee exact replay of a multithreaded run. Run configuration, Geant4/CLHEP versions, thread count, and event scheduling can also affect reproducibility.

At end-of-run, each worker writes its data for merging, and the master finalizes the output. A concise "Run complete" summary line is printed with events, output file, and key metadata.

When radioactive decay is enabled (`-r on`), sourceLab globally applies a long-decay-time threshold (`/process/had/rdm/thresholdForVeryLongDecayTime 1e+60 year`) at run start so long-lived ions (for example Cs-137) can decay within simulated events.

## Harmonized macro lifecycle and ownership

The three labs follow a shared macro lifecycle even though each one emphasizes a slightly different startup style.

1. Physical geometry setup comes first. Raw detector dimensions, materials, shell thickness, cut values, and axis/orientation are detector-owned state and belong in a dedicated detector messenger / construction layer.
2. Scenario and placement setup comes next. depth, position, or preset commands are orchestration-level steps: they determine how the detector sits in context and keep output metadata consistent with the active run.
3. Source setup follows. Source preset macros define only the particle identity and emission spectrum; they do not initialize the run or fire beamOn.
4. Field setup follows. Field macros define beam size, direction, SSD, and the geometry of the irradiation pattern.
5. Initialization happens once a complete scenario is assembled. `/run/initialize` freezes the geometry and source/field configuration for the run.
6. Visualization, scoring, and execution happen after initialization. Viewer commands, scorers, and `/run/beamOn` are run only after the detector and source state have been established.

This gives us the best of both patterns: doseLab keeps its modular scenario-first structure, while the newer labs remain simpler and easier to inspect in visual mode. The key rule is that raw geometry remains detector-owned, scenario/output metadata remains orchestration-owned, and source/field/scoring/vis remain native Geant4 subsystems.

## Cross-lab macro contract

The three labs follow one shared macro structure contract so geometry differences do not fragment workflow conventions.

CLI contract (all labs):

- `-b <macro>` batch mode
- `-v <macro>` visual mode
- `-t <N>` threads (MT builds)
- `-p option4|livermore|penelope` EM model selection
- `-r on|off` radioactive decay physics toggle

Namespace contract:

- geometry commands stay under a lab prefix, for example `/sourceLab/geometry/*`
- output metadata commands stay under `/.../output/*`
- scenario/preset commands (when present) stay under `/.../scenario/*`

Source composition contract:

- run macros compose source via `/control/execute source-<preset>.mac`
- source preset macros set source identity and spectrum only
- source preset macros must not call `/run/initialize` or `/run/beamOn`
- optional compatibility alias macro is `source.mac`

Available source presets:

- `source-cs137.mac` (Cs-137 decays via Ba-137m)
- `source.mac` (alias for `source-cs137.mac`)

Standard run macros demonstrating source-geometry combinations:

- `run-cs137-water-annulus.mac` (Cs-137, water phantom, 100 events)
- `run-cs137-tissue-annulus.mac` (Cs-137, tissue phantom, 100 events)
- `run-cs137-statistics-water-annulus.mac` (Cs-137, water phantom, 10M events for high statistics)
- `run-cs137-decay-water-annulus.mac` (Cs-137 with decay, water phantom, 200 events demo)
- `run-simple.mac` (alias for `run-cs137-water-annulus.mac`, the default)

Run with examples:

```bash
./scripts/run-micromamba.sh run -b run-cs137-water-annulus.mac
./scripts/run-micromamba.sh run -b run-cs137-tissue-annulus.mac
./scripts/run-micromamba.sh run -t 16 -b run-cs137-statistics-water-annulus.mac
./scripts/run-micromamba.sh run -r on -b run-cs137-decay-water-annulus.mac
```

Nested macro path robustness:

- add `/control/macroPath .:macros:../macros` before nested `/control/execute` in composed run macros
- this keeps behavior consistent for repo-root and build-directory invocation styles

## SourceLab slab contract (pre-implementation)

This section defines the slab preset and override semantics before slab geometry code is added. The goal is deterministic behavior and stable cross-lab conventions.

Planned command namespace:

- `/sourceLab/scenario/type <preset>`
- `/sourceLab/scenario/reset`
- `/sourceLab/slabs/material <nistName>`
- `/sourceLab/slabs/thickness <value> <unit>`
- `/sourceLab/slabs/gap <value> <unit>`
- `/sourceLab/slabs/offset <value> <unit>`
- `/sourceLab/slabs/mode fixed|approach`
- `/sourceLab/slabs/step <value> <unit>`
- `/sourceLab/slabs/minGap <value> <unit>`
- `/sourceLab/slabs/print`

Planned presets:

- `open`: slabs far from source, no enclosure
- `approach`: symmetric closing motion toward source
- `enclosed`: source enclosed by slab faces
- `custom`: no preset defaults, explicit values only

Override and precedence rules:

1. Applying `/sourceLab/scenario/type <preset>` sets all preset-owned slab parameters.
2. Explicit `/sourceLab/slabs/*` commands then override individual parameters.
3. Re-applying `/sourceLab/scenario/type <preset>` re-applies preset defaults and overwrites prior slab overrides.
4. Last command wins before `/run/initialize`.
5. Geometry is frozen after `/run/initialize` for the active run.

State contract:

| Command group | Allowed states | Notes |
| --- | --- | --- |
| `/sourceLab/scenario/*` | `PreInit`, `Idle` | Preset selection and reset only. |
| `/sourceLab/slabs/*` | `PreInit`, `Idle` | Parameter overrides and inspection. |
| `/run/initialize` | Geant4 standard | Freezes effective slab configuration for run. |
| `/run/beamOn` | Geant4 standard | No geometry mutation during beamOn. |

Run metadata contract (runinfo):

- `Scenario`: selected preset name (`open`, `approach`, `enclosed`, `custom`)
- `SlabMaterial`
- `SlabThicknessMm`
- `SlabGapMm`
- `SlabOffsetMm`
- `SlabMode`
- `SlabStepMm`
- `SlabMinGapMm`

These are in addition to the sourceLab runinfo fields (`Tag`, `Source`, `Geometry`, `Region`, `DepthCm`, `EMModel`, `RadioactiveDecay`, `Events`, `ThreadId`, `Geant4Version`, `RandomEngine`, `RandomState`).

## AI Usage

AI-assisted development is used in this project.
All commits are reviewed by humans.

## Acknowledgements

- This repository is released under the MIT License. See LICENSE.
- This project uses Geant4 and follows the Geant4 license terms: http://cern.ch/geant4/license
- Parts of this code and documentation workflow were developed with assistance from GitHub Copilot in VS Code.
