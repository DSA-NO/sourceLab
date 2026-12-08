# SourceLab Class Architecture

## Overview

SourceLab is a Geant4 application for simulating a radioactive source capsule and energy deposition in cylindrical phantom consisting either of water or of soft tissue. The classes in this directory implement the Geant4 user action interface and manage geometry, particle generation, event processing, and output.

## Class Responsibilities

### Core Geometry & Configuration

#### `SourceLabDetectorConstruction`
**Purpose**: Builds and manages detector geometry.

**Responsibilities**:
- Creates world volume (air), phantom (water cylinder), and source shell
- Partitions phantom into 5 concentric water regions for scoring
- Sets up sensitive detectors on scoring volumes
- Manages geometry parameters via messenger commands
- Provides access to water region properties (radius, mass)
- Checks for geometry overlaps

**Key Properties**:
- **World**: 30 cm (default) cubic air volume
- **Phantom**: 5 cm (default) height cylindrical water volume
- **Source**: Central radiation source with configurable shell dimensions
- **Phantom Regions**: 5 unequal-mass concentric annuli, all used for scoring. See [REFERENCE.md](REFERENCE.md#source-and-phantom-geometry) for their dimensions.

**Configuration Methods**:
- `SetWorldSize()`, `SetPhantomHeight()`, `SetSourceRadius()`, `SetSourceShellThickness()`
- `SetPhantomMaterial()` for NIST material selection
- Interactive commands via `/sourceLab/geometry/*`

---

#### `SourceLabDetectorMessenger`
**Purpose**: Provides interactive UI commands for detector configuration.

**Responsibilities**:
- Creates and manages Geant4 UI commands
- Parses user input from macros and interactive UI
- Validates parameter ranges
- Restricts geometry changes to before initialization
- Maintains synchronization between UI and detector state

**Available Commands**:
```
/sourceLab/geometry/worldSize <value> <unit>
/sourceLab/geometry/phantomHeight <value> <unit>
/sourceLab/geometry/sourceRadius <value> <unit>
/sourceLab/geometry/sourceShellThickness <value> <unit>
/sourceLab/geometry/phantomMaterial <material>
/sourceLab/update
/sourceLab/print
```

---

### Action Classes & Event Processing

#### `SourceLabActionInitialization`
**Purpose**: Sets up all user action classes for the simulation.

**Responsibilities**:
- Instantiates primary generator, event, run, and stepping actions
- Initializes the master GPS position from the detector configuration
- Configures electromagnetic physics model (option4, Livermore, Penelope)
- Optionally enables radioactive decay simulation
- Manages separate action setup for master thread and worker threads (multithreading)

**Physics Models**:
- **option4**: General Purpose (default, good for most applications)
- **Livermore**: Low-energy, high-precision EM
- **Penelope**: Low-energy, good for thin materials

---

#### `SourceLabPrimaryGeneratorAction`
**Purpose**: Generates primary particles (radiation source).

**Responsibilities**:
- Creates and owns the Geant4 General Particle Source (GPS)
- Generates primary particles at start of each event
- Uses a geometry-matched GPS cylinder; run actions validate its position
- Delegates particle, energy, and angular configuration to GPS

**Configuration**: Via macro commands (`/gps/*`) in source-*.mac files:
```
# Example particle configuration
/gps/particle gamma
/gps/ang/type iso
/gps/ene/type Mono
/gps/ene/mono 1.17 MeV
```
See [REFERENCE.md](REFERENCE.md#source-and-phantom-geometry) for geometry limits and GPS position requirements.

---

#### `SourceLabEventAction`
**Purpose**: Processes individual events and collects per-event scoring.

**Responsibilities**:
- Retrieves hits from scoring volumes after each event
- Integrates dose, energy deposit, and track length per event
- Passes event totals to run action for accumulation
- Resets for the next event
- Manages collection IDs for efficient hit access

**Event Loop Integration**:
- `BeginOfEventAction()`: Initialize per-event accumulators
- `EndOfEventAction()`: Retrieve hits and pass to run action

**Accessors**:
- `GetEventDose()`, `GetEventEnergyDeposit()`, `GetEventTrackLength()`

---

#### `SourceLabRunAction`
**Purpose**: Manages run-level simulation state, scoring, and output.

**Responsibilities**:
- Initializes scoring structures and output files at run start
- Receives event-level scores from EventAction
- Computes per-region statistics using Welford's online algorithm
- Writes results to ROOT files at run end
- Generates metadata including beam parameters, geometry, physics configuration
- Manages thread-safe score accumulation

**Output Files** (in `output/YYYY-MM-DDTHHMMSSZ/`):
- `run_<id>.root` - Physics data and scoring results
- `runinfo_<id>.json` - Metadata (beam, geometry, physics)
- `stats_<id>.csv` - Statistical summary

**Configuration Commands**:
```
/sourceLab/run/setOutputTag <tag>
/sourceLab/run/setOutputSource <source>
/sourceLab/run/setOutputDepth <depth_cm>
```

**Thread Safety**: 
- Uses `G4Accumulable` for thread-safe merging
- Master thread aggregates results from worker threads
- Welford's algorithm used for numerically stable variance computation

---

### Utility Classes

#### `SourceLabScoreStatistics`
**Purpose**: Computes statistics using Welford's online algorithm.

**Responsibilities**:
- Tracks running mean and variance for 3 quantities per region
- Implements numerically stable Welford's algorithm
- Provides thread-safe merging via G4Accumulable interface
- Outputs statistics to ROOT ntuples and console

**Quantities Tracked**:
- Dose (Gy)
- Energy Deposit (MeV)
- Track Length (mm)

**Key Methods**:
- `Add()` - Add sample to running statistics
- `Merge()` - Combine thread-local statistics
- `Mean()`, `StdDev()` - Query statistics
- `WriteRows()` - Output to ROOT ntuple
- `Print()` - Console output

---

#### `SourceLabMacroRuntime`
**Purpose**: Resolves macro execution paths and working directories.

**Responsibilities**:
- Processes command-line macro arguments (-b, -v)
- Resolves macro file paths (absolute vs relative)
- Applies working directory for nested macro execution
- Ensures nested `/control/execute` commands find included files

**Key Functions**:
- `ResolveRuntimeMacroConfig()` - Parse arguments and resolve paths
- `ApplyWorkingDirectory()` - Set up macro search paths

---

#### `SourceLabOutput`
**Purpose**: Manages output file and directory structure.

**Responsibilities**:
- Creates timestamped output directories (ISO 8601 format)
- Generates unique filenames for each run
- Coordinates output between master and worker threads
- Provides thread-safe file path generation

**Directory Structure**:
```
output/
  YYYY-MM-DDTHHMMSSZ/      # Timestamped directory
    run_<id>.root          # Main data
    runinfo_<id>.json      # Metadata
    stats_<id>.csv         # Statistics
```

**Thread Separation**:
- Master: `run_<id>.root`
- Workers: `.run_<id>_worker_<n>.root` (temporary, merged and deleted)

---

## Class Relationships

```
SourceLabActionInitialization
├── Instantiates SourceLabPrimaryGeneratorAction
├── Instantiates SourceLabEventAction
│   └── References SourceLabRunAction
├── Instantiates SourceLabRunAction
│   └── References SourceLabDetectorConstruction
└── Passes SourceLabDetectorConstruction to all actions

SourceLabDetectorConstruction
├── Creates SourceLabDetectorMessenger
├── Defines geometry and scoring volumes
└── Provides access to water region properties

SourceLabRunAction
├── Receives event scores from SourceLabEventAction
├── Accumulates with SourceLabScoreStatistics
├── Writes output via SourceLabOutput
└── Provides query methods for scores and statistics

SourceLabMacroRuntime
└── Used by main application for path resolution

SourceLabOutput
└── Used by SourceLabRunAction for file management
```

---

## Workflow Overview

### Initialization Phase
1. `SourceLabActionInitialization` is created with detector and physics config
2. `BuildForMaster()` and `Build()` create all action instances
3. `SourceLabDetectorConstruction` builds geometry and creates messenger
4. `SourceLabRunAction` initializes output and scoring structures

### Run Phase
1. `SourceLabRunAction::BeginOfRunAction()` - Initialize per-run state
2. For each event:
   - `SourceLabPrimaryGeneratorAction::GeneratePrimaries()` - Create primaries
   - Geant4 tracks particles through geometry
   - `SourceLabEventAction::BeginOfEventAction()` - Prepare for event
   - Hits accumulated in sensitive detectors
   - `SourceLabEventAction::EndOfEventAction()` - Collect hits and pass to run action
   - `SourceLabRunAction::AddEventScoring()` - Accumulate in statistics
3. `SourceLabRunAction::EndOfRunAction()` - Write output files and statistics

### Output Phase
1. Statistics are computed from accumulated data
2. ROOT files and metadata are written to timestamped directory
3. Run summary is printed to console

---

## Configuration Examples

### Example 1: Basic Setup (Macro)
```
# macros/run-simple.mac
/sourceLab/detector/setWorldSize 25 cm
/sourceLab/detector/setPhantomHeight 8 cm
/gps/particle gamma
/gps/ene/type Mono
/gps/ene/mono 1.17 MeV
/run/initialize
/run/beamOn 10000
```

### Example 2: Programmatic Setup (C++)
```cpp
auto detector = new SourceLabDetectorConstruction();
auto actions = new SourceLabActionInitialization(detector, "option4", false);
runManager->SetUserInitialization(detector);
runManager->SetUserInitialization(actions);
runManager->Initialize();
```

---

## Threading Considerations

SourceLab supports Geant4's multithreading mode:

- **SourceLabActionInitialization**: Instantiates separate action objects for each thread
- **SourceLabEventAction**: One instance per thread, independent scoring
- **SourceLabRunAction**: 
  - Master coordinates and aggregates
  - Workers accumulate using `G4Accumulable`
  - `Merge()` combines results at run end
- **SourceLabScoreStatistics**: Uses Welford's algorithm for safe merging
- **SourceLabDetectorConstruction**: Shared geometry (read-only after initialization)

---

## See Also

- [SourceLab README](README.md) - Project overview and usage
- [Geant4 Documentation](https://geant4.web.cern.ch/support/user_documentation) - Geant4 framework
- [General Particle Source (GPS)](https://geant4-userdoc.web.cern.ch/UsersGuides/ForApplicationDeveloper/html/Appendix/particleGun.html) - GPS documentation
