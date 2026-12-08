#ifndef SourceLabOutput_h
#define SourceLabOutput_h 1

#include "globals.hh"

#include <filesystem>

namespace SourceLab
{
/// @brief Manages output file and directory structure for SourceLab simulations.
///
/// ## Responsibilities
/// - **Directory Management**: Creates timestamped output directories
/// - **Path Construction**: Builds consistent file paths for all output
/// - **Thread Safety**: Coordinates output from master and worker threads
/// - **Metadata**: Generates timestamped directory structure
/// - **File Naming**: Produces unique, sortable filenames
///
/// ## Directory Structure
/// Output is organized by run timestamp:
/// ```
/// output/
///   YYYY-MM-DDTHHMMSSZ/      # ISO 8601 timestamp (UTC)
///     run_<id>.root          # Main physics data (ROOT tree)
///     runinfo_<id>.json      # Metadata (beam, geometry, physics)
///     stats_<id>.csv         # Statistical summary
///     region_<id>.csv        # Per-region scores
/// ```
///
/// Each simulation creates one timestamped directory containing all output
/// for that run set. Within the directory, individual ROOT files are
/// generated per simulation run with incrementing IDs.
///
/// ## Key Concepts
/// - **Timestamp Subdirectory**: ISO 8601 format, UTC timezone (Z suffix)
/// - **Master vs Worker**: Master thread writes main file, workers write temporary
/// - **Thread Safety**: RunFile() manages concurrent access
/// - **Sortable Filenames**: Timestamp sorting gives chronological order
/// - **Run ID**: Incremented for each simulation within a session
///
/// ## Usage
/// ```cpp
/// // Initialize output system at run start
/// SourceLab::Output::Initialize(sourceDir);
///
/// // Get output filename (master only)
/// G4String filename = SourceLab::Output::RunFile(true, 0, "run_0");
/// // Returns: output/2026-12-08T103000Z/run_0.root
///
/// // Get temporary filename (worker threads)
/// G4String tempfile = SourceLab::Output::RunFile(false, 0, "run_0_worker_1");
/// // Returns: output/2026-12-08T103000Z/.run_0_worker_1.root
/// ```
///
/// ## Output Metadata
/// Each run generates:
/// - **ROOT file** (`run_<id>.root`): Physics data and scoring results
/// - **JSON metadata** (`runinfo_<id>.json`): Beam parameters, geometry, physics
/// - **CSV statistics** (`stats_<id>.csv`): Summary statistics per region
///
/// The JSON metadata includes:
/// - Timestamp (run start time)
/// - Beam/source name and type
/// - Geometry configuration (phantom size, regions)
/// - Physics model (EM model, decay enabled)
/// - Event count
/// - CPU time and memory usage
/// - User-defined tags (experiment name, depth, etc.)
///
/// ## File Naming Convention
/// - **Main file**: `run_<id>.root` (master thread)
/// - **Temporary**: `.run_<id>_worker_<n>.root` (hidden, removed after merge)
/// - **Metadata**: `runinfo_<id>.json` (created at run end)
/// - **Statistics**: `stats_<id>.csv` (computed statistics)
///
/// @see SourceLabRunAction for output configuration
namespace Output
{

/// @brief Initialize output system and create timestamped directory.
///
/// Creates a timestamped subdirectory under `output/` using ISO 8601 format.
/// All subsequent output files are written to this directory.
/// Must be called once at the start of a simulation session.
///
/// @param sourceDirectory Root directory for output (typically project root).
void Initialize(const std::filesystem::path& sourceDirectory);

/// @brief Get output file path for this run.
///
/// Generates the appropriate output filename based on master/worker thread.
/// For the master thread, returns the main output file path.
/// For worker threads, returns a temporary file path that will be merged.
///
/// ## Thread Separation
/// - **Master thread** (isMaster=true): Returns `run_<id>.root`
/// - **Worker threads** (isMaster=false): Returns `.run_<id>_worker_<n>.root` (hidden file)
///
/// Worker temporary files are merged into the main file at run end and deleted.
///
/// @param isMaster True for master thread, false for worker thread.
/// @param runId Run identifier (typically 0 for single run, incremented for batch).
/// @param fileName Base filename without extension.
/// @return Full file path including output directory and extension.
///
/// @example
/// // Master thread
/// Output::RunFile(true, 0, "run_0") → "output/2026-12-08T103000Z/run_0.root"
///
/// /// Worker thread 1
/// Output::RunFile(false, 0, "run_0") → "output/2026-12-08T103000Z/.run_0_worker_1.root"
G4String RunFile(G4bool isMaster, G4int runId, const G4String& fileName);

}  // namespace Output
}  // namespace SourceLab

#endif
