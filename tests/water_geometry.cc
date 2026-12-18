#include "SourceLabDetectorConstruction.hh"

#include "G4LogicalVolume.hh"
#include "G4Material.hh"
#include "G4Navigator.hh"
#include "G4PhysicalConstants.hh"
#include "G4PhysicalVolumeStore.hh"
#include "G4SystemOfUnits.hh"
#include "G4ThreeVector.hh"
#include "G4Tubs.hh"
#include "G4UImanager.hh"
#include "G4VPhysicalVolume.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>

namespace
{
void Check(bool condition)
{
  if (!condition) throw std::runtime_error("water geometry regression");
}

bool Close(G4double a, G4double b)
{
  return std::abs(a - b) <= 1.e-9 * std::max(std::abs(a), std::abs(b));
}
}

int main(int argc, char** argv)
{
  SourceLab::SourceLabDetectorConstruction detector;
  auto config = detector.GetConfig();
  Check(Close(config.phantomHeight, 1. * cm));
  const bool tissue = argc > 1 && std::string(argv[1]) == "tissue";
  auto* ui = G4UImanager::GetUIpointer();
  Check(ui->ApplyCommand("/sourceLab/geometry/phantomMaterial invalid") != 0);
  Check(detector.GetConfig().phantomMaterial == "G4_WATER");
  struct DimensionCase
  {
    const char* lower;
    const char* upper;
    const char* below;
    const char* above;
    G4double SourceLab::DetectorConfig::* field;
    G4double min;
    G4double max;
  };
  const std::array<DimensionCase, 4> cases{{
    {"/sourceLab/geometry/worldSize 100 mm", "/sourceLab/geometry/worldSize 1 m",
     "/sourceLab/geometry/worldSize 99 mm", "/sourceLab/geometry/worldSize 101 cm",
     &SourceLab::DetectorConfig::worldSize, 10. * cm, 1. * m},
    {"/sourceLab/geometry/phantomHeight 5 mm", "/sourceLab/geometry/phantomHeight 0.1 m",
     "/sourceLab/geometry/phantomHeight 4.9 mm", "/sourceLab/geometry/phantomHeight 101 mm",
     &SourceLab::DetectorConfig::phantomHeight, 0.5 * cm, 10. * cm},
    {"/sourceLab/geometry/sourceRadius 0.1 cm", "/sourceLab/geometry/sourceRadius 1 cm",
     "/sourceLab/geometry/sourceRadius 0.9 mm", "/sourceLab/geometry/sourceRadius 1.01 cm",
     &SourceLab::DetectorConfig::sourceRadius, 1. * mm, 10. * mm},
    {"/sourceLab/geometry/sourceShellThickness 0.01 cm", "/sourceLab/geometry/sourceShellThickness 2 cm",
     "/sourceLab/geometry/sourceShellThickness 0.09 mm", "/sourceLab/geometry/sourceShellThickness 2.01 cm",
     &SourceLab::DetectorConfig::sourceShellThickness, 0.1 * mm, 20. * mm}
  }};
  for (const auto& test : cases) {
    Check(ui->ApplyCommand(test.lower) == 0);
    Check(Close(detector.GetConfig().*(test.field), test.min));
    Check(ui->ApplyCommand(test.upper) == 0);
    Check(Close(detector.GetConfig().*(test.field), test.max));
    Check(ui->ApplyCommand(test.below) != 0);
    Check(ui->ApplyCommand(test.above) != 0);
    Check(Close(detector.GetConfig().*(test.field), test.max));
  }
  detector.SetConfig(config);
  if (tissue) {
    Check(ui->ApplyCommand("/sourceLab/geometry/phantomMaterial G4_TISSUE_SOFT_ICRP") == 0);
    config = detector.GetConfig();
  }
  if (argc > 1 && std::string(argv[1]) == "custom") {
    config.sourceRadius = 3. * mm;
    config.sourceShellThickness = 1.25 * mm;
    detector.SetConfig(config);
  }
  if (argc > 1 && std::string(argv[1]) == "short") {
    config.phantomHeight = 0.5 * cm;
    detector.SetConfig(config);
  }
  if (argc > 1 && std::string(argv[1]) == "extreme") {
    config.worldSize = 1. * m;
    config.phantomHeight = 10. * cm;
    config.sourceRadius = 10. * mm;
    config.sourceShellThickness = 20. * mm;
    detector.SetConfig(config);
  }
  auto* world = detector.Construct();
  for (const auto* name : {"Source", "SourceShell"}) {
    const auto* volume = G4PhysicalVolumeStore::GetInstance()->GetVolume(name);
    Check(volume != nullptr);
    const auto* solid = dynamic_cast<const G4Tubs*>(volume->GetLogicalVolume()->GetSolid());
    Check(solid && Close(2. * solid->GetZHalfLength(), config.phantomHeight));
  }
  const auto wall = config.sourceRadius + config.sourceShellThickness;
  const std::array<G4double, 6> boundaries{
    wall, wall + 0.07 * mm, wall + 9.965 * mm,
    wall + 10.035 * mm, wall + 29.965 * mm, wall + 30.035 * mm
  };
  const auto& regions = detector.GetWaterRegions();
  Check(regions.size() == 5);
  G4double totalMass = 0.;
  for (std::size_t i = 0; i < regions.size(); ++i) {
    const auto* volume = G4PhysicalVolumeStore::GetInstance()->GetVolume("Phantom" + std::to_string(i));
    Check(volume && volume->GetCopyNo() == static_cast<G4int>(i));
    const auto* solid = dynamic_cast<const G4Tubs*>(volume->GetLogicalVolume()->GetSolid());
    const auto* material = volume->GetLogicalVolume()->GetMaterial();
    Check(solid && material->GetName() == (tissue ? "G4_TISSUE_SOFT_ICRP" : "G4_WATER"));
    Check(Close(material->GetDensity(), (tissue ? 1.03 : 1.0) * g / cm3));
    Check(Close(regions[i].innerRadius, boundaries[i]) && Close(regions[i].outerRadius, boundaries[i + 1]));
    Check(Close(solid->GetInnerRadius(), boundaries[i]) && Close(solid->GetOuterRadius(), boundaries[i + 1]));
    Check(Close(2. * solid->GetZHalfLength(), config.phantomHeight));
    totalMass += regions[i].mass;
  }
  const auto expectedMass = pi * (boundaries.back() * boundaries.back() - wall * wall)
                            * config.phantomHeight * ((tissue ? 1.03 : 1.0) * g / cm3);
  Check(Close(totalMass, expectedMass));

  G4Navigator navigator;
  navigator.SetWorldVolume(world);
  auto* inside = navigator.LocateGlobalPointAndSetup(G4ThreeVector(boundaries.back() - 0.01 * mm, 0., 0.));
  Check(inside && inside->GetName() == "Phantom4");
  auto* outside = navigator.LocateGlobalPointAndSetup(G4ThreeVector(boundaries.back() + 0.01 * mm, 0., 0.));
  Check(outside && outside->GetName() == "World");
}
