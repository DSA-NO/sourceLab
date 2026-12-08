#ifndef SourceLabActionInitialization_h
#define SourceLabActionInitialization_h 1

#include "G4VUserActionInitialization.hh"

#include "globals.hh"

#include <memory>

class G4GeneralParticleSource;

namespace SourceLab
{
class SourceLabDetectorConstruction;

/// @brief Initializes all user action classes for the SourceLab simulation.
///
/// ## Responsibilities
/// - Instantiates primary generator, event, run, and stepping actions
/// - Configures electromagnetic physics model (option4, Livermore, Penelope)
/// - Optionally enables radioactive decay simulation
/// - Manages action setup for both master and worker threads (multithreading)
///
/// ## Key Concepts
/// The action initialization is responsible for creating all user-defined
/// action classes that handle particle generation, event processing, and
/// run-level scoring. It is called early in simulation initialization and
/// must set up all actions before the run manager begins.
///
/// ## Physics Models
/// The EM model selection affects particle interactions:
/// - **option4**: General Purpose (default, good for most applications)
/// - **Livermore**: Low-energy, high-precision EM
/// - **Penelope**: Low-energy, good for thin materials
///
/// ## Usage
/// ```cpp
/// auto detector = new SourceLabDetectorConstruction();
/// auto actions = new SourceLabActionInitialization(detector, "option4", false);
/// runManager->SetUserInitialization(actions);
/// ```
///
/// @see SourceLabPrimaryGeneratorAction for particle source definition
/// @see SourceLabEventAction for event-level scoring
/// @see SourceLabRunAction for run-level analysis
class SourceLabActionInitialization : public G4VUserActionInitialization
{
  public:
    /// @brief Initialize action classes with physics configuration.
    /// @param detectorConstruction Detector geometry (passed to actions).
    /// @param emModel Electromagnetic physics model ("option4", "Livermore", "Penelope").
    /// @param enableRadioactiveDecay Enable radioactive decay simulation.
    explicit SourceLabActionInitialization(SourceLabDetectorConstruction* detectorConstruction = nullptr,
      const G4String& emModel = "option4",
      G4bool enableRadioactiveDecay = false);
    
    /// @brief Default destructor.
    ~SourceLabActionInitialization() override;

    /// @brief Set up actions for the master thread (multithreading).
    ///
    /// Called by the run manager in multithreading mode to initialize
    /// actions that aggregate results from worker threads.
    void BuildForMaster() const override;

    /// @brief Set up actions for simulation threads.
    ///
    /// Called by the run manager to initialize actions for the main thread
    /// (sequential mode) or each worker thread (multithreading mode).
    void Build() const override;

  private:
    /// Detector geometry passed to actions for configuration access.
    SourceLabDetectorConstruction* fDetectorConstruction = nullptr;

    /// Electromagnetic physics model selection.
    G4String fEmModel;

    /// Enable radioactive decay physics.
    G4bool fEnableRadioactiveDecay = false;

    mutable std::unique_ptr<G4GeneralParticleSource> fMasterSource;
};

}  // namespace SourceLab

#endif
