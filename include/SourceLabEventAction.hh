#ifndef SourceLabEventAction_h
#define SourceLabEventAction_h 1

#include "G4SystemOfUnits.hh"
#include "G4UserEventAction.hh"
#include "globals.hh"

namespace SourceLab
{
class SourceLabRunAction;

/// @brief Processes individual events and collects per-event scoring data.
///
/// ## Responsibilities
/// - **Scoring Collection**: Retrieves dose, energy deposit, and track length data
/// - **Event Processing**: Processes detector hits at the end of each event
/// - **Data Aggregation**: Accumulates scored quantities from sensitive detectors
/// - **Run Integration**: Passes event scores to run action for accumulation
/// - **State Management**: Tracks per-event scoring state
///
/// ## Key Concepts
/// Each event in the simulation represents one or more primary particles and
/// all secondary particles produced. The SourceLabEventAction:
/// 1. Collects hits from scoring volumes after each event
/// 2. Integrates scored quantities (dose, edep, track length)
/// 3. Passes event totals to the run action for cumulative statistics
/// 4. Resets for the next event
///
/// ## Scoring Volumes
/// Three types of scoring are collected:
/// - **Dose**: Physical dose (Gy) based on energy deposition
/// - **Energy Deposit (edep)**: Total energy deposited in region (MeV)
/// - **Track Length**: Total distance traveled by particles (mm)
///
/// Each is collected from the phantom's sensitive detector.
///
/// ## Thread Safety
/// This class is instantiated per thread in multithreading mode.
/// Each thread has its own EventAction instance.
///
/// ## Usage
/// ```cpp
/// auto runAction = new SourceLabRunAction(detector);
/// auto eventAction = new SourceLabEventAction(runAction);
/// // Events are processed automatically by Geant4
/// G4double eventDose = eventAction->GetEventDose();
/// ```
///
/// ## Event Loop Integration
/// BeginOfEventAction() is called at event start:
/// - Initializes per-event accumulators
/// - Gets collection IDs for scoring volumes
///
/// EndOfEventAction() is called at event end:
/// - Retrieves hits from sensitive detectors
/// - Computes totals and passes to run action
/// - Resets for next event
///
/// @see SourceLabRunAction for run-level accumulation
class SourceLabEventAction : public G4UserEventAction
{
  public:
    /// @brief Initialize event action with optional run action reference.
    /// @param runAction Run action for accumulating event scores (optional).
    explicit SourceLabEventAction(SourceLabRunAction* runAction = nullptr);
    
    /// @brief Default destructor.
    ~SourceLabEventAction() override = default;

    /// @brief Process beginning of event.
    ///
    /// Called by Geant4 at the start of each event. Initializes per-event
    /// accumulators and retrieves collection IDs from sensitive detectors.
    ///
    /// @param event Pointer to the Geant4 event object (unused in this implementation).
    void BeginOfEventAction(const G4Event*) override;

    /// @brief Process end of event and accumulate scores.
    ///
    /// Called by Geant4 at the end of each event. Retrieves hits from scoring
    /// volumes, integrates quantities, and passes to run action.
    ///
    /// @param event Pointer to the Geant4 event object containing hits.
    void EndOfEventAction(const G4Event*) override;

    /// @brief Reset event accumulators.
    ///
    /// Clears all per-event quantities. Called internally by EndOfEventAction().
    void ResetEvent();

    /// @brief Get total dose for this event.
    /// @return Dose in Gy.
    G4double GetEventDose() const;

    /// @brief Get total energy deposit for this event.
    /// @return Energy deposit in MeV.
    G4double GetEventEnergyDeposit() const;

    /// @brief Get total track length for this event.
    /// @return Track length in mm.
    G4double GetEventTrackLength() const;

  private:
    /// Run action for aggregating event scores.
    SourceLabRunAction* fRunAction = nullptr;

    /// Collection ID for phantom dose (cached for efficiency).
    G4int fPhantomDoseCollectionID = -1;

    /// Collection ID for phantom energy deposit (cached for efficiency).
    G4int fPhantomEdepCollectionID = -1;

    /// Collection ID for phantom track length (cached for efficiency).
    G4int fPhantomTrackLengthCollectionID = -1;
    G4int fPhotonFluenceCollectionID = -1;
    G4int fElectronFluenceCollectionID = -1;

    /// Total dose accumulated in this event (Gy).
    G4double fEventDose = 0.0;

    /// Total energy deposit accumulated in this event (MeV).
    G4double fEventEnergyDeposit = 0.0;

    /// Total track length accumulated in this event (mm).
    G4double fEventTrackLength = 0.0;
};

}  // namespace SourceLab

#endif
