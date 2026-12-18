#include "SourceLabDetectorMessenger.hh"

#include "SourceLabDetectorConstruction.hh"

#include "G4UIcmdWithADoubleAndUnit.hh"
#include "G4UIcmdWithABool.hh"
#include "G4UIcmdWithAString.hh"
#include "G4UIdirectory.hh"

namespace SourceLab
{
SourceLabDetectorMessenger::SourceLabDetectorMessenger(SourceLabDetectorConstruction* detector)
: fDetector(detector)
{
  auto* geomDir = new G4UIdirectory("/sourceLab/geometry/");
  geomDir->SetGuidance("Generic geometry controls");

  auto* rootDir = new G4UIdirectory("/sourceLab/");
  rootDir->SetGuidance("sourceLab controls");
  auto* diagnosticDir = new G4UIdirectory("/sourceLab/diagnostic/");
  diagnosticDir->SetGuidance("Optional simulation diagnostics");

  fElectronStepsCmd = new G4UIcmdWithABool("/sourceLab/diagnostic/electronSteps", this);
  fElectronStepsCmd->SetGuidance("Record electron step-length statistics in phantom annuli.");
  fElectronStepsCmd->SetParameterName("enabled", false);
  fElectronStepsCmd->AvailableForStates(G4State_PreInit);

  fSetWorldSizeCmd = new G4UIcmdWithADoubleAndUnit("/sourceLab/geometry/worldSize", this);
  fSetWorldSizeCmd->SetGuidance("Set the cubic world side length");
  fSetWorldSizeCmd->SetParameterName("size", false);
  fSetWorldSizeCmd->SetDefaultUnit("cm");
  fSetWorldSizeCmd->SetRange("size >= 10 && size <= 100");
  fSetWorldSizeCmd->AvailableForStates(G4State_PreInit);

  fSetPhantomHeightCmd = new G4UIcmdWithADoubleAndUnit("/sourceLab/geometry/phantomHeight", this);
  fSetPhantomHeightCmd->SetGuidance("Set the phantom height");
  fSetPhantomHeightCmd->SetParameterName("height", false);
  fSetPhantomHeightCmd->SetDefaultUnit("cm");
  fSetPhantomHeightCmd->SetRange("height >= 0.5 && height <= 10");
  fSetPhantomHeightCmd->AvailableForStates(G4State_PreInit);

  fSetSourceRadiusCmd = new G4UIcmdWithADoubleAndUnit("/sourceLab/geometry/sourceRadius", this);
  fSetSourceRadiusCmd->SetGuidance("Set the Cs-137 source radius");
  fSetSourceRadiusCmd->SetParameterName("radius", false);
  fSetSourceRadiusCmd->SetDefaultUnit("mm");
  fSetSourceRadiusCmd->SetRange("radius >= 1 && radius <= 10");
  fSetSourceRadiusCmd->AvailableForStates(G4State_PreInit);

  fSetSourceShellThicknessCmd =
    new G4UIcmdWithADoubleAndUnit("/sourceLab/geometry/sourceShellThickness", this);
  fSetSourceShellThicknessCmd->SetGuidance("Set the radial stainless-steel source shell thickness");
  fSetSourceShellThicknessCmd->SetParameterName("thickness", false);
  fSetSourceShellThicknessCmd->SetDefaultUnit("mm");
  fSetSourceShellThicknessCmd->SetRange("thickness >= 0.1 && thickness <= 20");
  fSetSourceShellThicknessCmd->AvailableForStates(G4State_PreInit);

  fSetPhantomMaterialCmd = new G4UIcmdWithAString("/sourceLab/geometry/phantomMaterial", this);
  fSetPhantomMaterialCmd->SetGuidance("Select the phantom material before initialization.");
  fSetPhantomMaterialCmd->SetParameterName("material", false);
  fSetPhantomMaterialCmd->SetCandidates("G4_WATER G4_TISSUE_SOFT_ICRP");
  fSetPhantomMaterialCmd->AvailableForStates(G4State_PreInit);

  fUpdateCmd = new G4UIcommand("/sourceLab/update", this);
  fUpdateCmd->SetGuidance("Update geometry values. Apply this before /run/initialize.");
  fUpdateCmd->AvailableForStates(G4State_PreInit);

  fPrintCmd = new G4UIcommand("/sourceLab/print", this);
  fPrintCmd->SetGuidance("Print the current generic detector configuration.");
}

SourceLabDetectorMessenger::~SourceLabDetectorMessenger()
{
  delete fSetWorldSizeCmd;
  delete fSetPhantomHeightCmd;
  delete fSetSourceRadiusCmd;
  delete fSetSourceShellThicknessCmd;
  delete fSetPhantomMaterialCmd;
  delete fElectronStepsCmd;
  delete fUpdateCmd;
  delete fPrintCmd;
}

void SourceLabDetectorMessenger::SetNewValue(G4UIcommand* command, G4String newValue)
{
  if (command == fElectronStepsCmd) {
    fDetector->SetRecordElectronSteps(fElectronStepsCmd->GetNewBoolValue(newValue));
  }
  else if (command == fSetWorldSizeCmd) {
    fDetector->SetWorldSize(fSetWorldSizeCmd->GetNewDoubleValue(newValue));
  }
  else if (command == fSetPhantomHeightCmd) {
    fDetector->SetPhantomHeight(fSetPhantomHeightCmd->GetNewDoubleValue(newValue));
  }
  else if (command == fSetSourceRadiusCmd) {
    fDetector->SetSourceRadius(fSetSourceRadiusCmd->GetNewDoubleValue(newValue));
  }
  else if (command == fSetSourceShellThicknessCmd) {
    fDetector->SetSourceShellThickness(fSetSourceShellThicknessCmd->GetNewDoubleValue(newValue));
  }
  else if (command == fSetPhantomMaterialCmd) {
    fDetector->SetPhantomMaterial(newValue);
  }
  else if (command == fUpdateCmd) {
    G4cout << "sourceLab configuration updated; apply before /run/initialize." << G4endl;
  }
  else if (command == fPrintCmd || command->GetCommandPath() == "/sourceLab/print") {
    fDetector->PrintConfig();
  }
}

G4String SourceLabDetectorMessenger::GetCurrentValue(G4UIcommand* command)
{
  if (command == fSetWorldSizeCmd) {
    return G4UIcommand::ConvertToString(fDetector->GetWorldSize(), "cm");
  }
  const auto config = fDetector->GetConfig();
  if (command == fElectronStepsCmd) {
    return G4UIcommand::ConvertToString(config.recordElectronSteps);
  }
  if (command == fSetPhantomHeightCmd) {
    return G4UIcommand::ConvertToString(config.phantomHeight, "cm");
  }
  if (command == fSetSourceRadiusCmd) {
    return G4UIcommand::ConvertToString(config.sourceRadius, "mm");
  }
  if (command == fSetSourceShellThicknessCmd) {
    return G4UIcommand::ConvertToString(config.sourceShellThickness, "mm");
  }
  if (command == fSetPhantomMaterialCmd) {
    return config.phantomMaterial;
  }
  return "";
}

}  // namespace SourceLab
