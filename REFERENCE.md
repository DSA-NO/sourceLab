# sourceLab Reference

Advanced environment, macro, and application details. For setup and first runs, see [README.md](README.md).

## Locked environment maintenance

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

## Macro naming conventions

sourceLab macros follow a consistent naming convention to distinguish their role and execution context:

- **`run-<source>-<geometry>.mac`** (batch entry points): Direct simulation runs executable via `./scripts/run-micromamba.sh run -b run-<source>-<geometry>.mac`. The explicit names identify the source and geometry. Each macro sets output metadata, configures the detector, calls `/run/initialize`, loads source/position presets, and executes `/run/beamOn`. Examples: `run-cs137-water-annulus.mac` and `run-cs137-tissue-annulus.mac`. `run-simple.mac` is a separate simple water example.

  All batch run macros and visualization entry points that initialize geometry set a baseline 0.1 mm production range cut with `/run/setCut` before initialization. This applies the same default cut to gamma, electron, positron, and proton production; it is not a tracking step limit or a per-annulus cut. `vis.mac` only configures an already-open viewer and does not set physics. Change the cut value when running production-cut sensitivity studies.

- **Visualization macros**: Use `vis-simple.mac` or a `vis-cs137-*-annulus.mac` entry point for an interactive run. `vis.mac` configures an already-open viewer and is composed by these entry points.

- **`setup-source-geometry.mac`** (geometry setup): Sets the default detector dimensions, initializes the detector, and selects isotropic source directions. SourceLab synchronizes the GPS position with the detector geometry. This setup macro is composed by the run and visualization entry points.

- **`source-*.mac`** (source presets): Particle identity, energy, and spectrum definitions. These macros never call `/run/initialize` or `/run/beamOn`; they are composed into run macros. Examples: `source-cs137.mac`.

- **`init_vis.mac`**: Minimal visualization setup for interactive exploration.

Explicit source and geometry names make the intended simulation clear; `run-simple.mac` remains a short entry point.

## Source and phantom geometry

The default geometry is a 30 cm cubic `G4_AIR` world (density 0.00120479 g/cm3) containing three concentric, centered regions: a 1 cm tall metallic Cs-137 cylinder (radius 2.375 mm, density 1.873 g/cm3), an open-ended `G4_STAINLESS-STEEL` cylindrical wall (density 8 g/cm3, 0.8 mm radial thickness), and a `G4_WATER` annular phantom (density 1 g/cm3, outer radius 33.210 mm, height 1 cm). The Cs-137 material uses a single Cs-137 isotope. All three regions have the same height. The former 5 cm height must now be selected explicitly; it is the height specified by the NORDOS task.

The dimensions and phantom material can be set before `/run/initialize` through `/sourceLab/geometry/*`:

```tcl
/sourceLab/geometry/worldSize 30 cm
/sourceLab/geometry/phantomHeight 1 cm
/sourceLab/geometry/sourceRadius 2.375 mm
/sourceLab/geometry/sourceShellThickness 0.8 mm
/sourceLab/geometry/phantomMaterial G4_WATER
```

The allowed ranges are inclusive:

| Parameter | Range |
|---|---|
| `worldSize` (cube side) | 10 cm–1 m |
| `phantomHeight` | 0.5–10 cm |
| `sourceRadius` | 1–10 mm |
| `sourceShellThickness` | 0.1–20 mm |

These commands and `/sourceLab/update` are available only in `PreInit`; use a separate invocation to change geometry after initialization. The standard setup macro sets the defaults shown above, so edit or replace it when making a custom run rather than placing overrides before it. Each value must be in range, and the complete phantom must also fit in the world: its diameter is `2 * (sourceRadius + sourceShellThickness + 30.035 mm)`, and its height is `phantomHeight`. Initialization rejects incompatible combinations.

The material choices are `G4_WATER` (the default, 1 g/cm3) and `G4_TISSUE_SOFT_ICRP` (1.03 g/cm3). The command applies to all five annuli and is available only before initialization; use separate runs for water and tissue. `run-cs137-water-annulus.mac` and `run-cs137-tissue-annulus.mac` provide the standard combinations. The `/sourceLab/output/geometry` value is a user-provided label, not a material selector; update that label when adapting an existing run macro.

Dose, energy deposit, charged track length, and energy-binned photon and electron fluence are scored in five contiguous phantom annuli. Their boundaries, measured outward from the shell's outer surface, are 0, 0.07, 9.965, 10.035, 29.965 and 30.035 mm. These offsets stay fixed as the source radius or shell thickness changes. All annuli have the phantom height. Region 4 ends at the phantom's outer radius and borders the air world. The radius is derived from the source radius and wall thickness; `/sourceLab/geometry/phantomRadius` has been removed.

The source, shell, and phantom annuli are separate sibling volumes in the air world. Each primitive dose scorer uses its annulus's mass for the selected material. The existing `phantom` event ntuple and `run` summary contain whole-phantom scores, with dose calculated as total phantom energy deposit divided by total phantom mass. At run end, the mass-weighted sum of the five region doses and the accumulated whole-phantom dose are checked against total phantom energy divided by total mass (relative tolerance `1e-10`, with exact agreement for zero); a mismatch is fatal. Both calculations use the same region hits, so this checks scoring normalization and aggregation rather than independently validating the geometry or physics.

The legacy `water_regions` and `water_region_run` tree names are retained for both materials; see [ANALYSIS.md](ANALYSIS.md) for their schemas. `/sourceLab/output/depth` remains metadata and defaults to `0 cm`.

The fluence scorer accumulates particle-weighted step length divided by annulus
volume, separately for photons and electrons. It bins steps by pre-step kinetic
energy into 80 logarithmic bins from 0.1 keV to 2 MeV, plus underflow and
overflow. The total includes both. Electron spectra can depend on step size
and production cuts; convergence should be tested. The `fluence_statistics`
ROOT tree holds per-event statistical moments for each annulus and energy bin;
see [ANALYSIS.md](ANALYSIS.md) for units and interpretation.

For an optional passive diagnostic, `/sourceLab/diagnostic/electronSteps true`
before initialization records electron step-length histograms in the phantom.
It does not impose a step limit or change transport. See [ANALYSIS.md](ANALYSIS.md)
for the example macro, ROOT schema, and report.

The default runs sample Cs-137 ions uniformly throughout the inner source cylinder. SourceLab configures the GPS position as a centered, unconfined cylinder and synchronizes its radius and half-height with the geometry. Particle identity, energy, and direction remain configurable with GPS commands. At the start of every run, all GPS sources must match the source cylinder; conflicting `/gps/pos/*` settings are rejected, not silently replaced. Additional GPS sources must also be configured to match.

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

Allowed `tag` characters are letters, digits, `-`, and `_`. See [ANALYSIS.md](ANALYSIS.md) for output locations and data schemas.

When radioactive decay is enabled (`-r on`), sourceLab applies a long-decay-time threshold (`/process/had/rdm/thresholdForVeryLongDecayTime 1e+60 year`) at run start so long-lived ions can decay within simulated events.

## Harmonized macro lifecycle and ownership

The three labs follow a shared macro lifecycle even though each one emphasizes a slightly different startup style.

1. Physical geometry setup comes first. Raw detector dimensions, materials, shell thickness, cut values, and axis/orientation are detector-owned state and belong in a dedicated detector messenger / construction layer.
2. Scenario and placement setup comes next. depth, position, or preset commands are orchestration-level steps: they determine how the detector sits in context and keep output metadata consistent with the active run.
3. Source setup follows. Source preset macros define only the particle identity and emission spectrum; they do not initialize the run or fire beamOn.
4. Field setup follows. Field macros define beam size, direction, SSD, and the geometry of the irradiation pattern.
5. Initialize the configured detector with `/run/initialize`. Source and field presets may be applied afterward, as in the example run macros.
6. Configure any visualization and source/field settings before `/run/beamOn`.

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
- `run-cs137-water-annulus-1e7-events.mac` (water, 10 million events)
- `run-cs137-tissue-annulus-1e7-events.mac` (tissue, 10 million events)
- `run-simple.mac` (a simple water-phantom run)

Run with examples:

```bash
./scripts/run-micromamba.sh run -b run-cs137-water-annulus.mac
./scripts/run-micromamba.sh run -b run-cs137-tissue-annulus.mac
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
