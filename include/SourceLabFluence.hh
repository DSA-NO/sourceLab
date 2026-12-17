#ifndef SourceLabFluence_h
#define SourceLabFluence_h 1

#include "SourceLabDetectorConstruction.hh"
#include "G4THitsMap.hh"
#include "G4VAccumulable.hh"
#include "G4VPrimitiveScorer.hh"

#include <array>

namespace SourceLab
{
constexpr std::size_t kFluenceEnergyBins = 80;
constexpr std::size_t kFluenceBins = kFluenceEnergyBins + 2;
constexpr std::size_t kFluenceScoresPerRegion = kFluenceBins + 1;
constexpr std::size_t kFluenceParticles = 2;

const std::array<G4double, kFluenceEnergyBins + 1>& FluenceEnergyEdges();
std::size_t FluenceEnergyBin(G4double energy);

class SourceLabFluenceScorer : public G4VPrimitiveScorer
{
  public:
    explicit SourceLabFluenceScorer(const G4String& name);
    void Initialize(G4HCofThisEvent*) override;
    void clear() override;

  protected:
    G4bool ProcessHits(G4Step*, G4TouchableHistory*) override;

  private:
    G4int fCollectionId = -1;
    G4THitsMap<G4double>* fHits = nullptr;
};

class SourceLabFluenceStatistics : public G4VAccumulable
{
  public:
    void Add(const G4THitsMap<G4double>& photons, const G4THitsMap<G4double>& electrons);
    void Merge(const G4VAccumulable& other) override;
    void Reset() override;
    std::array<G4double, 2> MomentsFor(std::size_t particle, std::size_t region,
                                       std::size_t bin) const;
    static G4int CreateNtuple();
    void WriteRows(G4int id) const;

  private:
    struct Moments {
      G4int count = 0;
      G4double mean = 0.;
      G4double m2 = 0.;
    };
    void AddValue(std::size_t index, G4double value);
    G4int fEvents = 0;
    std::array<Moments, kFluenceParticles * kWaterRegionCount * kFluenceScoresPerRegion> fMoments{};
};
}

#endif
