#include "SourceLabActionInitialization.hh"

#include "SourceLabDetectorConstruction.hh"
#include "SourceLabPrimaryGeneratorAction.hh"
#include "SourceLabRunAction.hh"
#include "SourceLabEventAction.hh"

#include "G4GeneralParticleSource.hh"
#include "G4Threading.hh"

namespace SourceLab
{

SourceLabActionInitialization::SourceLabActionInitialization(
  SourceLabDetectorConstruction* detectorConstruction,
  const G4String& emModel,
  G4bool enableRadioactiveDecay)
: fDetectorConstruction(detectorConstruction)
, fEmModel(emModel)
, fEnableRadioactiveDecay(enableRadioactiveDecay)
{
}

SourceLabActionInitialization::~SourceLabActionInitialization() = default;

void SourceLabActionInitialization::BuildForMaster() const
{
  fMasterSource = std::make_unique<G4GeneralParticleSource>();
  ConfigureSourceGeometry(fDetectorConstruction->GetConfig());
  SetUserAction(new SourceLabRunAction(fDetectorConstruction, fEmModel, fEnableRadioactiveDecay));
}

void SourceLabActionInitialization::Build() const
{
  auto* generator = new SourceLabPrimaryGeneratorAction();
  if (!G4Threading::IsMultithreadedApplication()) {
    ConfigureSourceGeometry(fDetectorConstruction->GetConfig());
  }
  SetUserAction(generator);
  auto* runAction = new SourceLabRunAction(fDetectorConstruction, fEmModel, fEnableRadioactiveDecay);
  SetUserAction(runAction);
  SetUserAction(new SourceLabEventAction(runAction));
}

}  // namespace SourceLab
