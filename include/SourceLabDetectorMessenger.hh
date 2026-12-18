#ifndef SourceLabDetectorMessenger_h
#define SourceLabDetectorMessenger_h 1

#include "G4UImessenger.hh"

class G4UIcmdWithADoubleAndUnit;
class G4UIcmdWithAString;
class G4UIcmdWithABool;
class G4UIcommand;

namespace SourceLab
{
class SourceLabDetectorConstruction;

/// @brief Provides interactive UI commands for detector geometry configuration.
///
/// ## Responsibilities
/// - **Command Processing**: Handles Geant4 macro commands from UI or macros
/// - **Parameter Parsing**: Converts user input to detector configuration
/// - **Validation**: Checks parameter validity (positive values, ranges, etc.)
/// - **State Synchronization**: Keeps UI command state in sync with detector state
/// - **Triggering Updates**: Signals detector to rebuild geometry when needed
///
/// ## Available Commands
/// Commands follow the convention `/sourceLab/detector/<command>`:
/// - `setWorldSize <value> <unit>` - Set world volume size
/// - `setPhantomHeight <value> <unit>` - Set phantom cylinder height
/// - `setSourceRadius <value> <unit>` - Set source outer radius
/// - `setSourceShellThickness <value> <unit>` - Set source shell thickness
/// - `setPhantomMaterial <material>` - Set phantom material (NIST name)
/// - `update` - Trigger geometry update
/// - `print` - Print current configuration
///
/// ## Usage in Macros
/// ```
/// # In Geant4 macro file
/// /sourceLab/detector/setWorldSize 25 cm
/// /sourceLab/detector/setPhantomHeight 8 cm
/// /sourceLab/detector/setSourceRadius 2.5 mm
/// /sourceLab/detector/update
/// /run/initialize
/// ```
///
/// ## Thread Safety
/// This class is designed for single-threaded initialization. Commands are
/// processed before the run manager starts.
///
/// ## Implementation Pattern
/// This messenger implements the standard Geant4 messenger pattern:
/// 1. Create UI commands in constructor
/// 2. Handle new values in SetNewValue()
/// 3. Report current values in GetCurrentValue()
/// 4. Delegate to detector for actual geometry changes
///
/// @see SourceLabDetectorConstruction for the detector being configured
class SourceLabDetectorMessenger : public G4UImessenger
{
  public:
    /// @brief Create messenger and register UI commands.
    /// @param detector The detector object to configure.
    explicit SourceLabDetectorMessenger(SourceLabDetectorConstruction* detector);
    
    /// @brief Clean up UI commands.
    ~SourceLabDetectorMessenger() override;

    /// @brief Process UI command with new value.
    /// @param command The UI command object.
    /// @param newValue The new value as a string (from macro or UI).
    void SetNewValue(G4UIcommand* command, G4String newValue) override;

    /// @brief Get current value of a UI command.
    /// @param command The UI command object.
    /// @return Current value as a string for display in UI.
    G4String GetCurrentValue(G4UIcommand* command) override;

  private:
    /// Detector geometry object being configured.
    SourceLabDetectorConstruction* fDetector = nullptr;

    // Geometry parameter commands
    G4UIcmdWithADoubleAndUnit* fSetWorldSizeCmd = nullptr;           ///< World volume size command.
    G4UIcmdWithADoubleAndUnit* fSetPhantomHeightCmd = nullptr;       ///< Phantom height command.
    G4UIcmdWithADoubleAndUnit* fSetSourceRadiusCmd = nullptr;        ///< Source radius command.
    G4UIcmdWithADoubleAndUnit* fSetSourceShellThicknessCmd = nullptr; ///< Source shell thickness command.
    G4UIcmdWithAString* fSetPhantomMaterialCmd = nullptr;            ///< Phantom material command.
    G4UIcmdWithABool* fElectronStepsCmd = nullptr;

    G4UIcommand* fUpdateCmd = nullptr;  ///< Update geometry command.
    G4UIcommand* fPrintCmd = nullptr;   ///< Print configuration command.
};

}  // namespace SourceLab

#endif
