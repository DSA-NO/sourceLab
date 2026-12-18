#include "SourceLabFluence.hh"
#include "SourceLabElectronSteps.hh"

#include "G4Box.hh"
#include "G4Electron.hh"
#include "G4Event.hh"
#include "G4Gamma.hh"
#include "G4HCofThisEvent.hh"
#include "G4LogicalVolume.hh"
#include "G4MultiFunctionalDetector.hh"
#include "G4NistManager.hh"
#include "G4PSCellFlux.hh"
#include "G4ParticleGun.hh"
#include "G4PVPlacement.hh"
#include "G4RunManager.hh"
#include "G4SDManager.hh"
#include "G4SDParticleFilter.hh"
#include "G4SystemOfUnits.hh"
#include "G4UserEventAction.hh"
#include "G4VUserDetectorConstruction.hh"
#include "G4VUserPhysicsList.hh"
#include "G4VUserPrimaryGeneratorAction.hh"

#include <cmath>
#include <stdexcept>

namespace {
void Check(bool condition)
{
  if (!condition) throw std::runtime_error("fluence scorer regression");
}

class Detector : public G4VUserDetectorConstruction
{
  G4VPhysicalVolume* Construct() override
  {
    auto* material = G4NistManager::Instance()->FindOrBuildMaterial("G4_Galactic");
    auto* world = new G4LogicalVolume(new G4Box("World", 50 * mm, 50 * mm, 50 * mm), material, "World");
    auto* cell = new G4LogicalVolume(new G4Box("Cell", 5 * mm, 5 * mm, 5 * mm), material, "Cell");
    auto* placement = new G4PVPlacement(nullptr, {}, world, "World", nullptr, false, 0);
    new G4PVPlacement(nullptr, {}, cell, "Cell", world, false, 0);
    return placement;
  }

  void ConstructSDandField() override
  {
    auto* detector = new G4MultiFunctionalDetector("Test");
    G4SDManager::GetSDMpointer()->AddNewDetector(detector);
    for (const auto& particle : {G4String("gamma"), G4String("e-")}) {
      auto* binned = new SourceLab::SourceLabFluenceScorer(particle + "Binned");
      binned->SetFilter(new G4SDParticleFilter(particle + "BinFilter", particle));
      detector->RegisterPrimitive(binned);
      auto* reference = new G4PSCellFlux(particle + "Reference");
      reference->SetFilter(new G4SDParticleFilter(particle + "RefFilter", particle));
      detector->RegisterPrimitive(reference);
    }
    auto* steps = new SourceLab::SourceLabElectronSteps("ElectronSteps");
    steps->SetFilter(new G4SDParticleFilter("StepFilter", "e-"));
    detector->RegisterPrimitive(steps);
    SetSensitiveDetector("Cell", detector);
  }
};

class Physics : public G4VUserPhysicsList
{
  void ConstructParticle() override
  {
    G4Gamma::GammaDefinition();
    G4Electron::ElectronDefinition();
  }
  void ConstructProcess() override { AddTransportation(); }
  void SetCuts() override {}
};

class Generator : public G4VUserPrimaryGeneratorAction
{
  G4ParticleGun gun{1};
  void GeneratePrimaries(G4Event* event) override
  {
    const G4double energies[]{0.05 * keV, 0.1 * keV, 2. * MeV};
    if (event->GetEventID() % 2) gun.SetParticleDefinition(G4Electron::ElectronDefinition());
    else gun.SetParticleDefinition(G4Gamma::GammaDefinition());
    gun.SetParticleEnergy(energies[event->GetEventID() / 2]);
    gun.SetParticlePosition({-10 * mm, 0, 0});
    gun.SetParticleMomentumDirection({1, 0, 0});
    gun.GeneratePrimaryVertex(event);
  }
};

class EventCheck : public G4UserEventAction
{
  void EndOfEventAction(const G4Event* event) override
  {
    auto* hce = event->GetHCofThisEvent();
    auto* manager = G4SDManager::GetSDMpointer();
    const G4String particles[]{"gamma", "e-"};
    const G4int bins[]{0, 1, 81};
    for (int i = 0; i < 2; ++i) {
      const auto* binned = dynamic_cast<G4THitsMap<G4double>*>(
        hce->GetHC(manager->GetCollectionID("Test/" + particles[i] + "Binned")));
      const auto* reference = dynamic_cast<G4THitsMap<G4double>*>(
        hce->GetHC(manager->GetCollectionID("Test/" + particles[i] + "Reference")));
      Check(binned && reference);
      if (i != event->GetEventID() % 2) {
        Check(binned->GetMap()->empty() && reference->GetMap()->empty());
        continue;
      }
      Check(binned->GetMap()->size() == 1 && reference->GetMap()->size() == 1);
      const auto bin = binned->GetMap()->find(bins[event->GetEventID() / 2]);
      const auto ref = reference->GetMap()->find(0);
      Check(bin != binned->GetMap()->end() && ref != reference->GetMap()->end());
      Check(std::abs(*bin->second - *ref->second) < 1.e-12 / mm2);
      Check(std::abs(*bin->second - 0.01 / mm2) < 1.e-12 / mm2);
    }
    auto* detector = dynamic_cast<G4MultiFunctionalDetector*>(manager->FindSensitiveDetector("Test"));
    Check(detector);
    auto* steps = dynamic_cast<SourceLab::SourceLabElectronSteps*>(detector->GetPrimitive(4));
    Check(steps);
    const auto expected = static_cast<std::uint64_t>((event->GetEventID() + 1) / 2);
    Check(steps->Count(0) == expected);
    Check(std::abs(steps->TotalLength(0) - expected * 10. * mm) < 1.e-12 * mm);
  }
};
}

int main()
{
  G4RunManager run;
  run.SetUserInitialization(new Detector);
  run.SetUserInitialization(new Physics);
  run.SetUserAction(new Generator);
  run.SetUserAction(new EventCheck);
  run.Initialize();
  run.BeamOn(6);
  auto* detector = dynamic_cast<G4MultiFunctionalDetector*>(
    G4SDManager::GetSDMpointer()->FindSensitiveDetector("Test"));
  auto* steps = dynamic_cast<SourceLab::SourceLabElectronSteps*>(detector->GetPrimitive(4));
  steps->ResetRun();
  Check(steps->Count(0) == 0 && steps->TotalLength(0) == 0.);
}
