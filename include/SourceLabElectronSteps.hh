#ifndef SourceLabElectronSteps_h
#define SourceLabElectronSteps_h 1

#include "SourceLabDetectorConstruction.hh"
#include "G4VPrimitiveScorer.hh"

#include <array>
#include <cstdint>
#include <vector>

namespace SourceLab
{
const std::vector<G4double>& ElectronStepEdges();

class SourceLabElectronSteps : public G4VPrimitiveScorer
{
  public:
    explicit SourceLabElectronSteps(const G4String& name);
    void ResetRun();
    static G4int CreateNtuple();
    void WriteRows(G4int ntupleId) const;
    std::uint64_t Count(std::size_t region) const;
    G4double TotalLength(std::size_t region) const;

  protected:
    G4bool ProcessHits(G4Step*, G4TouchableHistory*) override;

  private:
    struct Bin {
      std::uint64_t count = 0;
      G4double total = 0.;
      G4double maximum = 0.;
    };
    std::array<std::vector<Bin>, kWaterRegionCount> fBins;
};
}

#endif
