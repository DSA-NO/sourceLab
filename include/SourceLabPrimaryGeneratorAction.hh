#ifndef SourceLabPrimaryGeneratorAction_h
#define SourceLabPrimaryGeneratorAction_h 1

#include "G4VUserPrimaryGeneratorAction.hh"

class G4Event;
class G4GeneralParticleSource;

namespace SourceLab
{
/// @brief Generates primary particles (source) for SourceLab simulations.
///
/// ## Responsibilities
/// - **Particle Source**: Creates primary particles and defines their properties
/// - **Flexible Configuration**: Uses Geant4 General Particle Source (GPS) for flexibility
/// - **Spectrum Definition**: Supports mono-energetic and spectrum definitions via macros
/// - **Source Position**: Defines position, direction, and energy of primaries
///
/// ## Key Concepts
/// The primary generator creates the initial particles that start the simulation.
/// This class uses Geant4's General Particle Source (GPS), which provides:
/// - **Particle Type**: Any particle (photons, electrons, etc.)
/// - **Energy Distribution**: Mono-energetic or spectral (from files)
/// - **Spatial Distribution**: Point source, volume, surface
/// - **Angular Distribution**: Isotropic, directional, etc.
///
/// For SourceLab, typical use cases:
/// - **Photon Source**: Gamma rays from Co-60 or other isotopes
/// - **Electron Source**: Beta particles from radioactive decay
/// - **Spectrum**: Energy distribution from file or analytical function
///
/// ## Configuration via Macros
/// GPS is configured entirely through Geant4 macros. Example:
/// ```
/// # In macro file (e.g., source-co60.mac)
/// /gps/particle gamma
/// /gps/pos/type Point
/// /gps/pos/centre 0 0 0 mm
/// /gps/ang/type iso
/// /gps/ene/type Mono
/// /gps/ene/mono 1.17 MeV
/// ```
///
/// SourceLab macro convention: `source-*.mac` files define complete source setups
/// including particle type, spectrum, position, and direction.
///
/// ## Thread Safety
/// This class is instantiated once per thread in multithreading mode.
/// GPS internally manages thread-safe random number generation.
///
/// ## Usage
/// ```cpp
/// auto primaryGen = new SourceLabPrimaryGeneratorAction();
/// runManager->SetUserAction(primaryGen);
/// // GPS configuration from macro:
/// UI->ApplyCommand("/control/execute source-co60.mac");
/// ```
///
/// ## Why GPS?
/// GPS provides:
/// ✅ Flexible energy spectra (mono, power law, Gaussian, file-based)
/// ✅ Complex spatial distributions (point, volume, surface)
/// ✅ Angular distributions (isotropic, Gaussian, directional)
/// ✅ Time-dependent source variations
/// ✅ Macro-based configuration (no code recompilation needed)
///
/// @see G4GeneralParticleSource for detailed GPS documentation
class SourceLabPrimaryGeneratorAction : public G4VUserPrimaryGeneratorAction
{
  public:
    /// @brief Initialize primary generator with GPS.
    ///
    /// Creates a Geant4 General Particle Source (GPS) for flexible
    /// source definition via macro commands.
    SourceLabPrimaryGeneratorAction();
    
    /// @brief Clean up GPS instance.
    ~SourceLabPrimaryGeneratorAction() override;

    /// @brief Generate primary particles for an event.
    ///
    /// Called by Geant4 at the start of each event. Delegates to GPS
    /// to generate primary particle(s) according to configured distribution.
    ///
    /// @param event Pointer to Geant4 event object where primaries are added.
    void GeneratePrimaries(G4Event* event) override;

  private:
    /// General Particle Source for flexible source definition.
    ///
    /// GPS is configured via Geant4 UI commands/macros:
    /// - `/gps/particle` - Particle type
    /// - `/gps/pos/*` - Position distribution
    /// - `/gps/ang/*` - Angular distribution
    /// - `/gps/ene/*` - Energy distribution
    ///
    /// See Geant4 GPS documentation for complete command list.
    G4GeneralParticleSource* fParticleSource = nullptr;
};

}  // namespace SourceLab

#endif
