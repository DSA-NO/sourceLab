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
  G4double worldSize = 30.0 * cm;              ///< Size of cubic world volume.
  G4double phantomHeight = 5.0 * cm;           ///< Height of cylindrical water phantom.
  G4double sourceRadius = 2.375 * mm;          ///< Outer radius of radiation source.
  G4double sourceShellThickness = 0.8 * mm;    ///< Thickness of source shell material.
  G4String phantomMaterial = "G4_WATER";       ///< Material name for phantom (from NIST).
};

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
/// - **Region masses**: Vary significantly (0.24 g to 194 g) due to different radial widths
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
/// /sourceLab/detector/setWorldSize 25 cm
/// /sourceLab/detector/setPhantomHeight 8 cm
/// /sourceLab/detector/setSourceRadius 2.5 mm
/// ```
///
/// ## Detector Properties
/// - **Phantom Material**: Water (G4_WATER), 1.0 g/cm³
/// - **Source Material**: Lead (default), or other high-Z material
/// - **World Material**: Air (G4_AIR)
/// - **Region Structure**: 5 concentric annuli with radii:
///   - Regions 1 & 3: main scoring regions (~50 and ~190 g each)
///   - Regions 0, 2, & 4: thin boundary layers (~0.2–0.9 g each)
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
    /// - 5 cm height cylindrical water phantom
    /// - Source shell at center (2.375 mm outer radius, 0.8 mm thickness)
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
    /// @note Geometry must be rebuilt after configuration changes.
    void SetConfig(const DetectorConfig& config);
    
    /// @brief Get current detector configuration.
    /// @return Copy of current DetectorConfig struct.
    DetectorConfig GetConfig() const;

    /// @brief Set world volume size.
    /// @param worldSize Half-size of cubic world volume (must be > 0).
    void SetWorldSize(G4double worldSize);

    /// @brief Set phantom height.
    /// @param height Height of cylindrical phantom (must be > 0).
    void SetPhantomHeight(G4double height);

    /// @brief Set source shell outer radius.
    /// @param radius Outer radius of source shell (must be > 0).
    void SetSourceRadius(G4double radius);

    /// @brief Set source shell thickness.
    /// @param thickness Shell thickness (must be < source radius).
    void SetSourceShellThickness(G4double thickness);

    /// @brief Set phantom material.
    /// @param material NIST material name (e.g., "G4_WATER", "G4_TISSUE_SOFT_ICRP").
    void SetPhantomMaterial(const G4String& material);

    /// @brief Get world volume half-size.
    /// @return Half-size in meters.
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
