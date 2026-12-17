#include "SourceLabFluence.hh"

#include "G4AnalysisManager.hh"
#include "G4Exception.hh"
#include "G4HCofThisEvent.hh"
#include "G4Step.hh"
#include "G4SystemOfUnits.hh"
#include "G4Threading.hh"
#include "G4VSolid.hh"

#include <algorithm>
#include <cmath>
#include <limits>

namespace SourceLab
{
const std::array<G4double, kFluenceEnergyBins + 1>& FluenceEnergyEdges()
{
  static const auto edges = [] {
    std::array<G4double, kFluenceEnergyBins + 1> result{};
    const auto minimum = 0.1 * keV;
    const auto maximum = 2. * MeV;
    for (std::size_t i = 0; i <= kFluenceEnergyBins; ++i) {
      result[i] = minimum * std::pow(maximum / minimum,
                                     static_cast<G4double>(i) / kFluenceEnergyBins);
    }
    result.front() = minimum;
    result.back() = maximum;
    return result;
  }();
  return edges;
}

std::size_t FluenceEnergyBin(G4double energy)
{
  const auto& edges = FluenceEnergyEdges();
  return static_cast<std::size_t>(std::upper_bound(edges.begin(), edges.end(), energy) - edges.begin());
}

SourceLabFluenceScorer::SourceLabFluenceScorer(const G4String& name)
: G4VPrimitiveScorer(name)
{}

void SourceLabFluenceScorer::Initialize(G4HCofThisEvent* hce)
{
  fHits = new G4THitsMap<G4double>(detector->GetName(), GetName());
  if (fCollectionId < 0) fCollectionId = GetCollectionID(0);
  hce->AddHitsCollection(fCollectionId, fHits);
}

void SourceLabFluenceScorer::clear()
{
  fHits->clear();
}

G4bool SourceLabFluenceScorer::ProcessHits(G4Step* step, G4TouchableHistory*)
{
  const auto length = step->GetStepLength();
  if (length == 0.) return false;
  const auto energy = step->GetPreStepPoint()->GetKineticEnergy();
  const auto weight = step->GetPreStepPoint()->GetWeight();
  const auto region = GetIndex(step);
  auto* solid = ComputeCurrentSolid(step);
  if (!solid || region < 0 || static_cast<std::size_t>(region) >= kWaterRegionCount
      || !std::isfinite(length) || length < 0. || !std::isfinite(energy) || energy < 0.
      || !std::isfinite(weight) || weight < 0. || solid->GetCubicVolume() <= 0.) {
    G4Exception("SourceLabFluenceScorer::ProcessHits", "SourceLabFluence001",
                FatalException, "Invalid fluence scoring step or geometry.");
    return false;
  }
  auto value = length * weight / solid->GetCubicVolume();
  const auto index = region * static_cast<G4int>(kFluenceBins)
                   + static_cast<G4int>(FluenceEnergyBin(energy));
  fHits->add(index, value);
  return true;
}

void SourceLabFluenceStatistics::AddValue(std::size_t index, G4double value)
{
  if (value == 0.) return;
  auto& stats = fMoments[index];
  ++stats.count;
  const auto delta = value - stats.mean;
  stats.mean += delta / stats.count;
  stats.m2 += delta * (value - stats.mean);
}

void SourceLabFluenceStatistics::Add(const G4THitsMap<G4double>& photons,
                                     const G4THitsMap<G4double>& electrons)
{
  ++fEvents;
  const std::array<const G4THitsMap<G4double>*, kFluenceParticles> maps{&photons, &electrons};
  for (std::size_t particle = 0; particle < maps.size(); ++particle) {
    std::array<G4double, kWaterRegionCount> totals{};
    for (const auto& hit : *maps[particle]->GetMap()) {
      if (hit.first < 0 || static_cast<std::size_t>(hit.first) >= kWaterRegionCount * kFluenceBins
          || !hit.second || !std::isfinite(*hit.second) || *hit.second < 0.) {
        G4Exception("SourceLabFluenceStatistics::Add", "SourceLabFluence002",
                    FatalException, "Invalid fluence hit.");
        return;
      }
      const auto region = static_cast<std::size_t>(hit.first) / kFluenceBins;
      const auto bin = static_cast<std::size_t>(hit.first) % kFluenceBins;
      const auto index = (particle * kWaterRegionCount + region) * kFluenceScoresPerRegion;
      AddValue(index + bin, *hit.second);
      totals[region] += *hit.second;
    }
    for (std::size_t region = 0; region < kWaterRegionCount; ++region) {
      const auto index = (particle * kWaterRegionCount + region) * kFluenceScoresPerRegion;
      AddValue(index + kFluenceBins, totals[region]);
    }
  }
}

void SourceLabFluenceStatistics::Merge(const G4VAccumulable& other)
{
  const auto& rhs = static_cast<const SourceLabFluenceStatistics&>(other);
  fEvents += rhs.fEvents;
  for (std::size_t i = 0; i < fMoments.size(); ++i) {
    auto& left = fMoments[i];
    const auto& right = rhs.fMoments[i];
    if (right.count == 0) continue;
    if (left.count == 0) {
      left = right;
      continue;
    }
    const auto total = static_cast<G4double>(left.count) + right.count;
    const auto delta = right.mean - left.mean;
    left.m2 += right.m2 + delta * delta * left.count * right.count / total;
    left.mean += delta * right.count / total;
    left.count += right.count;
  }
}

void SourceLabFluenceStatistics::Reset()
{
  fEvents = 0;
  fMoments = {};
}

std::array<G4double, 2> SourceLabFluenceStatistics::MomentsFor(
  std::size_t particle, std::size_t region, std::size_t bin) const
{
  const auto& stats = fMoments.at((particle * kWaterRegionCount + region) * kFluenceScoresPerRegion + bin);
  if (!fEvents) return {std::numeric_limits<G4double>::quiet_NaN(), 0.};
  const auto mean = stats.mean * stats.count / fEvents;
  const auto m2 = stats.m2 + stats.mean * stats.mean * stats.count
                             * (fEvents - stats.count) / fEvents;
  return {mean, m2};
}

G4int SourceLabFluenceStatistics::CreateNtuple()
{
  auto* a = G4AnalysisManager::Instance();
  const auto id = a->CreateNtuple("fluence_statistics", "Per-event binned cell fluence statistics");
  a->CreateNtupleIColumn("ThreadId");
  a->CreateNtupleIColumn("Region");
  a->CreateNtupleSColumn("Particle");
  a->CreateNtupleIColumn("Bin");
  a->CreateNtupleDColumn("LowerEnergyKeV");
  a->CreateNtupleDColumn("UpperEnergyKeV");
  a->CreateNtupleIColumn("Events");
  a->CreateNtupleDColumn("Mean");
  a->CreateNtupleDColumn("M2");
  a->FinishNtuple(id);
  return id;
}

void SourceLabFluenceStatistics::WriteRows(G4int id) const
{
  auto* a = G4AnalysisManager::Instance();
  const auto& edges = FluenceEnergyEdges();
  const std::array<const char*, kFluenceParticles> names{"gamma", "e-"};
  for (std::size_t particle = 0; particle < kFluenceParticles; ++particle) {
    for (std::size_t region = 0; region < kWaterRegionCount; ++region) {
      for (std::size_t bin = 0; bin < kFluenceScoresPerRegion; ++bin) {
        const auto [mean, m2] = MomentsFor(particle, region, bin);
        const auto lower = bin == 0 || bin == kFluenceBins ? 0. : edges[bin - 1] / keV;
        const auto upper = bin >= kFluenceEnergyBins + 1 ? -1. : edges[bin] / keV;
        a->FillNtupleIColumn(id, 0, G4Threading::G4GetThreadId());
        a->FillNtupleIColumn(id, 1, static_cast<G4int>(region));
        a->FillNtupleSColumn(id, 2, names[particle]);
        a->FillNtupleIColumn(id, 3, bin == kFluenceBins ? -1 : static_cast<G4int>(bin));
        a->FillNtupleDColumn(id, 4, lower);
        a->FillNtupleDColumn(id, 5, upper);
        a->FillNtupleIColumn(id, 6, fEvents);
        a->FillNtupleDColumn(id, 7, mean);
        a->FillNtupleDColumn(id, 8, m2);
        a->AddNtupleRow(id);
      }
    }
  }
}
}
