#ifndef SourceLabRunAction_h
#define SourceLabRunAction_h 1

#include "G4Accumulable.hh"
#include "G4GenericMessenger.hh"
#include "G4UserRunAction.hh"
#include "globals.hh"

#include "SourceLabDetectorConstruction.hh"
#include "SourceLabScoreStatistics.hh"
#include "SourceLabFluence.hh"

#include <array>
#include <memory>

namespace SourceLab
{
/// Array of scores (dose, energy deposit, track length) for water regions.
using WaterScores = std::array<G4double, kWaterRegionCount>;

/// @brief Manages run-level simulation state, scoring, and output.
///
/// ## Responsibilities
/// - **Run Lifecycle**: Sets up and tears down simulation runs
/// - **Scoring Accumulation**: Collects and aggregates event-level scores
/// - **Statistics**: Computes mean, variance, and standard deviation per region
/// - **Output Management**: Generates ROOT files and metadata
/// - **Physics Configuration**: Configures EM model and decay physics
/// - **UI Integration**: Provides messenger commands for output configuration
///
/// ## Key Concepts
/// A "run" in Geant4 is a series of events (typically 1000s or 1000000s).
/// The RunAction:
/// 1. Initializes scoring structures at run start
/// 2. Receives event scores from EventAction
/// 3. Computes per-region statistics using Welford's algorithm
/// 4. Writes results to ROOT files at run end
/// 5. Generates metadata including beam energy, date, etc.
///
/// ## Scoring Structure
/// Scores are organized by water region (5 regions):
/// - Each region collects: dose, energy deposit, track length
/// - Welford's online algorithm tracks mean and variance
/// - Statistics computed at run end
///
/// ## Output Files
/// Generated in output directory structure:
/// ```
/// output/
///   YYYY-MM-DDTHHMMSSZ/
///     run_<id>.root      # Main physics data (ROOT tree)
///     runinfo_<id>.json  # Metadata (beam, geometry, physics)
///     stats_<id>.csv     # Statistical summary
/// ```
///
/// Output is tagged with:
/// - **Tag**: User-defined identifier (default: "default")
/// - **Source**: Beam/source name (default: "unspecified")
/// - **Geometry**: Geometry description (default: "water-annulus")
/// - **Region**: Scoring region (default: "phantom")
/// - **Depth**: Analysis depth in cm (default: 0)
///
/// ## Thread Safety
/// This class handles multithreading:
/// - **BeginOfRunAction()**: Called once per run (synchronous)
/// - **EndOfRunAction()**: Called once per run (after all threads complete)
/// - **AddEventScoring()**: Called from each thread's EventAction
/// - **Accumulation**: Uses G4Accumulable for thread-safe merging
///
/// ## Usage Examples
/// ```cpp
/// // Programmatic setup
/// auto detector = new SourceLabDetectorConstruction();
/// auto runAction = new SourceLabRunAction(detector, "option4", false);
/// runManager->SetUserAction(runAction);
///
/// // Interactive configuration (macro)
/// /sourceLab/run/setOutputTag myexp
/// /sourceLab/run/setOutputSource Co60
/// /sourceLab/run/setOutputDepth 2.5
/// /run/beamOn 10000
/// ```
///
/// ## Output Metadata
/// Each run generates:
/// - **ROOT file**: Events, hits, and statistics in ROOT tree format
/// - **JSON metadata**: Beam parameters, geometry, physics model, timestamp
/// - **Statistics**: Per-region mean dose, standard deviation, counts
///
/// @see SourceLabEventAction for event-level scoring
/// @see SourceLabScoreStatistics for Welford variance accumulation
class SourceLabRunAction : public G4UserRunAction
{
  public:
    /// @brief Initialize run action with detector and physics configuration.
    /// @param detectorConstruction Detector geometry (passed to actions).
    /// @param emModel Electromagnetic physics model ("option4", "Livermore", "Penelope").
    /// @param enableRadioactiveDecay Enable radioactive decay physics.
    explicit SourceLabRunAction(SourceLabDetectorConstruction* detectorConstruction = nullptr,
      const G4String& emModel = "option4",
      G4bool enableRadioactiveDecay = false);
    
    /// @brief Default destructor.
    ~SourceLabRunAction() override = default;

    /// @brief Set up run: initialize scoring structures and open output files.
    ///
    /// Called by Geant4 at the start of each run. Initializes:
    /// - Per-region score accumulators
    /// - Welford's algorithm statistics
    /// - Output files and metadata
    /// - Messenger commands
    ///
    /// @param run Pointer to Geant4 run object.
    void BeginOfRunAction(const G4Run*) override;

    /// @brief Finish run: compute statistics and write output.
    ///
    /// Called by Geant4 at the end of each run. Performs:
    /// - Final statistics computation
    /// - ROOT file closing
    /// - Metadata generation
    /// - Console output of results
    ///
    /// @param run Pointer to Geant4 run object (contains event count, timing).
    void EndOfRunAction(const G4Run*) override;

    /// @brief Add event-level scores to run accumulation.
    ///
    /// Called from EventAction for each event in the run.
    /// Accumulates scores using Welford's online variance algorithm.
    ///
    /// @param doses Dose per water region (MeV).
    /// @param energyDeposits Energy deposit per region (MeV).
    /// @param trackLengths Track length per region (mm).
    void AddEventScoring(const WaterScores& doses, const WaterScores& energyDeposits,
                         const WaterScores& trackLengths);
    void AddEventFluence(const G4THitsMap<G4double>& photons, const G4THitsMap<G4double>& electrons);

    /// @brief Get total dose for entire run.
    /// @return Accumulated dose in Gy.
    G4double GetRunDose() const;

    /// @brief Get total energy deposit for entire run.
    /// @return Accumulated energy deposit in MeV.
    G4double GetRunEnergyDeposit() const;

    /// @brief Get total track length for entire run.
    /// @return Accumulated track length in mm.
    G4double GetRunTrackLength() const;

    /// @brief Get ROOT ntuple ID for phantom scores.
    /// @return Ntuple ID for access from outside.
    G4int GetPhantomNtupleId() const;

    /// @brief Get ROOT ntuple ID for water region scores.
    /// @return Ntuple ID for access from outside.
    G4int GetWaterRegionNtupleId() const;

    /// @brief Get water region geometric properties.
    /// @return Array of 5 WaterRegion structs with radius and mass.
    const std::array<WaterRegion, kWaterRegionCount>& GetWaterRegions() const;

  private:
    /// @brief Configure UI messenger commands for output settings.
    void ConfigureCommands();

    /// @brief Set output tag identifier.
    /// @param tag User-defined tag for this run (e.g., "baseline", "myexp").
    void SetOutputTag(const G4String& tag);

    /// @brief Set output source name.
    /// @param source Source/beam identifier (e.g., "Co60", "Cs137").
    void SetOutputSource(const G4String& source);

    /// @brief Set output analysis depth.
    /// @param depth Depth in cm for metadata annotation.
    void SetOutputDepth(G4double depth);

    /// @brief Generate output ROOT filename from configuration.
    /// @return Filename string (without path).
    G4String BuildOutputFileName() const;

    /// @brief Sanitize string for use in filenames.
    /// @param value Input string with possible special characters.
    /// @return Sanitized string safe for use in filenames.
    static G4String SanitizeForFileName(const G4String& value);

    /// Detector geometry for region access.
    SourceLabDetectorConstruction* fDetectorConstruction = nullptr;

    /// Electromagnetic physics model selection.
    G4String fEmModel;

    /// Enable radioactive decay physics.
    G4bool fEnableRadioactiveDecay = false;

    /// Accumulated dose for entire run (thread-safe).
    G4Accumulable<G4double> fRunDose = 0.0;

    /// Accumulated energy deposit for entire run (thread-safe).
    G4Accumulable<G4double> fRunEnergyDeposit = 0.0;

    /// Accumulated track length for entire run (thread-safe).
    G4Accumulable<G4double> fRunTrackLength = 0.0;

    /// Per-region dose accumulators (5 regions, thread-safe).
    std::array<G4Accumulable<G4double>, kWaterRegionCount> fRegionDoses{};

    /// Per-region energy deposit accumulators (5 regions, thread-safe).
    std::array<G4Accumulable<G4double>, kWaterRegionCount> fRegionEnergyDeposits{};

    /// Per-region track length accumulators (5 regions, thread-safe).
    std::array<G4Accumulable<G4double>, kWaterRegionCount> fRegionTrackLengths{};

    /// Overall run statistics (Welford's algorithm).
    SourceLabScoreStatistics fScoreStatistics;
    SourceLabFluenceStatistics fFluenceStatistics;
    G4int fFluenceStatisticsNtupleId = -1;
    G4int fElectronStepsNtupleId = -1;

    /// Per-region statistics (Welford's algorithm for each of 5 regions).
    std::array<SourceLabScoreStatistics, kWaterRegionCount> fRegionStatistics{};

    /// ROOT ntuple ID for statistics collection.
    G4int fStatisticsNtupleId = -1;

    /// ROOT ntuple ID for phantom scores.
    G4int fPhantomNtupleId = -1;

    /// ROOT ntuple ID for run-level summary.
    G4int fRunNtupleId = -1;

    /// ROOT ntuple ID for run metadata.
    G4int fRunInfoNtupleId = -1;

    /// ROOT ntuple ID for water region scores.
    G4int fWaterRegionNtupleId = -1;

    /// ROOT ntuple ID for water region run summary.
    G4int fWaterRegionRunNtupleId = -1;

    /// UI messenger for output configuration commands.
    std::unique_ptr<G4GenericMessenger> fMessenger;

    /// Output tag identifier (default: "default").
    G4String fOutputTag = "default";

    /// Output directory path.
    G4String fOutputPath;

    /// Output source name (default: "unspecified").
    G4String fOutputSource = "unspecified";

    /// Output geometry description (default: "water-annulus").
    G4String fOutputGeometry = "water-annulus";

    /// Output region name (default: "phantom").
    G4String fOutputRegion = "phantom";

    /// Output analysis depth in cm (default: 0).
    G4double fOutputDepthCm = 0.;
};

}  // namespace SourceLab

#endif
