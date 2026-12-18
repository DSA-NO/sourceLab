#ifndef SourceLabDetectorConstruction_h
#define SourceLabDetectorConstruction_h 1

#include "G4SystemOfUnits.hh"
#include "G4VUserDetectorConstruction.hh"
#include "globals.hh"

#include <array>

class G4VPhysicalVolume;

namespace SourceLab
{
class SourceLabDetectorMessenger;

/// Number of concentric water regions for scoring.
constexpr std::size_t kWaterRegionCount = 5;

/// @brief Geometric and mass properties of a water region.
///
/// Water regions are concentric cylinders centered on the radiation source.
/// Each region represents an annular volume for dose and energy scoring.
struct WaterRegion
{
  G4double innerRadius = 0.;   ///< Inner radius of annular region (mm).
  G4double outerRadius = 0.;   ///< Outer radius of annular region (mm).
  G4double mass = 0.;          ///< Mass of water in region (g).
};

/// @brief Detector geometry configuration parameters.
///
/// These parameters define the size and material of the detector components.
/// Modify before passing to SetConfig() to customize geometry.
struct DetectorConfig
{
  G4double worldSize = 30.0 * cm;              ///< Cube side length, 10 cm to 1 m.
  G4double phantomHeight = 1.0 * cm;           ///< Cylinder height, 0.5 to 10 cm.
  G4double sourceRadius = 2.375 * mm;          ///< Source cylinder radius, 1 to 10 mm.
  G4double sourceShellThickness = 0.8 * mm;    ///< Radial shell thickness, 0.1 to 20 mm.
  G4String phantomMaterial = "G4_WATER";       ///< Material name for phantom (from NIST).
  G4bool recordElectronSteps = false;           ///< Enable passive step-length diagnostics.
};

/// Initialize the GPS position to the centered source cylinder.
void ConfigureSourceGeometry(const DetectorConfig& config);

/// @brief Constructs and manages the detector geometry for SourceLab simulations.
///
/// ## Responsibilities
/// - **Geometry Definition**: Creates world volume and water phantom cylinder
/// - **Source Geometry**: Defines radiation source shell with configurable dimensions
/// - **Water Regions**: Partitions phantom into 5 concentric regions for scoring
/// - **Sensitive Detectors**: Installs scoring volumes on phantom regions
/// - **Configuration**: Manages detector parameters via messenger commands
/// - **Validation**: Checks for geometry overlaps (optional)
/// - **Accessors**: Provides runtime access to detector properties
///
/// ## Key Concepts
/// The detector follows a cylindrical geometry:
/// 1. **World**: Large air volume containing all geometry
/// 2. **Phantom**: Cylindrical water volume (default material)
/// 3. **Source**: Radiation source at center (shell geometry)
/// 4. **Water Regions**: 5 concentric annular scoring volumes
///
/// The phantom is partitioned into 5 annular regions with varying widths:
/// 3 thin boundary layers (0.07 mm) and 2 thick scoring regions (9.9 and 19.9 mm).
/// Each region is instrumented with a sensitive detector that scores dose, energy
/// deposit, and track length.
///
/// ## Geometry Coordinates
/// - **Origin**: At center of cylindrical phantom
/// - **Z-axis**: Along phantom cylinder axis
/// - **Radial**: Concentric cylinders centered on Z-axis
/// - **Region masses**: Vary with radius, width, height, and phantom material
///
/// ## Usage Examples
/// ```cpp
/// // Programmatic configuration
/// auto detector = new SourceLabDetectorConstruction();
/// DetectorConfig config;
/// config.phantomHeight = 10.0 * cm;
/// detector->SetConfig(config);
/// 
/// // Interactive configuration (in Geant4 macro)
/// /sourceLab/geometry/worldSize 25 cm
/// /sourceLab/geometry/phantomHeight 8 cm
/// /sourceLab/geometry/sourceRadius 2.5 mm
/// ```
///
/// ## Detector Properties
/// - **Phantom Material**: Water (G4_WATER), 1.0 g/cm³
/// - **Source Material**: Cs-137 metal
/// - **World Material**: Air (G4_AIR)
/// - **Region Structure**: 5 scoring annuli; regions 0, 2, and 4 are thin
///
/// ## Thread Safety
/// This class is designed for single-threaded initialization. Geometry must
/// be fully constructed before multi-threaded run manager starts.
///
/// @see SourceLabDetectorMessenger for available UI commands
/// @see DetectorConfig for detailed parameter descriptions
/// @see WaterRegion for water region properties
class SourceLabDetectorConstruction : public G4VUserDetectorConstruction
{
  public:
    /// @brief Initialize detector with default configuration.
    ///
    /// Creates a detector messenger for interactive configuration.
    /// Default configuration includes:
    /// - 30 cm × 30 cm × 30 cm world volume
    /// - 1 cm height cylindrical water phantom
    /// - Source cylinder radius 2.375 mm, with 0.8 mm shell thickness
    /// - 5 concentric water regions for scoring
    SourceLabDetectorConstruction();
    
    /// @brief Clean up allocated resources and messenger.
    ~SourceLabDetectorConstruction() override;

    /// @brief Build the detector geometry.
    ///
    /// Constructs the complete hierarchy of logical and physical volumes:
    /// world volume, phantom cylinder, and scoring regions.
    /// Called automatically by Geant4 during initialization.
    ///
    /// @return Pointer to the world physical volume (the top-level volume).
    G4VPhysicalVolume* Construct() override;

    /// @brief Create sensitive detectors and electromagnetic field.
    ///
    /// Installs scoring detectors on each water region. Scores dose,
    /// energy deposit, and track length.
    /// Called automatically after Construct().
    void ConstructSDandField() override;

    /// @brief Set detector configuration from a configuration struct.
    /// @param config DetectorConfig with all geometric parameters.
    /// @note Configure before initialization; the phantom must fit inside the world.
    void SetConfig(const DetectorConfig& config);
    
    /// @brief Get current detector configuration.
    /// @return Copy of current DetectorConfig struct.
    DetectorConfig GetConfig() const;

    /// @brief Set world volume size.
    /// @param worldSize Side length of cubic world volume (10 cm to 1 m, inclusive).
    void SetWorldSize(G4double worldSize);

    /// @brief Set phantom height.
    /// @param height Height of cylindrical phantom (0.5 to 10 cm, inclusive).
    void SetPhantomHeight(G4double height);

    /// @brief Set source cylinder radius.
    /// @param radius Source radius (1 to 10 mm, inclusive).
    void SetSourceRadius(G4double radius);

    /// @brief Set source shell thickness.
    /// @param thickness Radial shell thickness (0.1 to 20 mm, inclusive).
    void SetSourceShellThickness(G4double thickness);

    /// @brief Set phantom material.
    /// @param material NIST material name (e.g., "G4_WATER", "G4_TISSUE_SOFT_ICRP").
    void SetPhantomMaterial(const G4String& material);
    void SetRecordElectronSteps(G4bool enabled);

    /// @brief Get world volume side length.
    /// @return Side length in Geant4 internal units.
    G4double GetWorldSize() const;

    /// @brief Get water region properties.
    /// @return Array of 5 WaterRegion structs with radius and mass properties.
    const std::array<WaterRegion, kWaterRegionCount>& GetWaterRegions() const;

    /// @brief Print current configuration to console.
    void PrintConfig() const;

  private:
    /// @brief Define materials (water, air, lead).
    void DefineMaterials();

    /// @brief Define and place volumes in hierarchy.
    /// @return Pointer to world physical volume.
    G4VPhysicalVolume* DefineVolumes();

    /// Messenger for interactive configuration via Geant4 UI.
    SourceLabDetectorMessenger* fMessenger = nullptr;

    /// Enable overlap checking during geometry construction.
    G4bool fCheckOverlaps = true;

    /// Current detector configuration parameters.
    DetectorConfig fConfig;

    /// Properties of each water region (5 total).
    std::array<WaterRegion, kWaterRegionCount> fWaterRegions{};
};

}  // namespace SourceLab

#endif
