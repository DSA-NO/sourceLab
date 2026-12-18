#include "SourceLabElectronSteps.hh"

#include "G4AnalysisManager.hh"
#include "G4Exception.hh"
#include "G4Step.hh"
#include "G4SystemOfUnits.hh"
#include "G4Threading.hh"

#include <algorithm>
#include <cmath>
#include <limits>

namespace SourceLab
{
const std::vector<G4double>& ElectronStepEdges()
{
  static const auto edges = [] {
    std::vector<G4double> result;
    for (int i = 0; i <= 120; ++i) {
      result.push_back(1.e-6 * mm * std::pow(1.e9, i / 120.));
    }
    for (auto threshold : {5., 10., 35., 70.}) result.push_back(threshold * um);
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
  }();
  return edges;
}

SourceLabElectronSteps::SourceLabElectronSteps(const G4String& name)
: G4VPrimitiveScorer(name)
{
  ResetRun();
}

void SourceLabElectronSteps::ResetRun()
{
  for (auto& bins : fBins) bins.assign(ElectronStepEdges().size() + 1, {});
}

G4bool SourceLabElectronSteps::ProcessHits(G4Step* step, G4TouchableHistory*)
{
  const auto length = step->GetStepLength();
  const auto region = GetIndex(step);
  if (!std::isfinite(length) || length < 0. || region < 0
      || static_cast<std::size_t>(region) >= fBins.size()) {
    G4Exception("SourceLabElectronSteps::ProcessHits", "SourceLabSteps001",
                FatalException, "Invalid electron step length or phantom region.");
    return false;
  }
  const auto& edges = ElectronStepEdges();
  const auto index = std::upper_bound(edges.begin(), edges.end(), length) - edges.begin();
  auto& bin = fBins[region][index];
  ++bin.count;
  bin.total += length;
  bin.maximum = std::max(bin.maximum, length);
  return true;
}

std::uint64_t SourceLabElectronSteps::Count(std::size_t region) const
{
  std::uint64_t count = 0;
  for (const auto& bin : fBins.at(region)) count += bin.count;
  return count;
}

G4double SourceLabElectronSteps::TotalLength(std::size_t region) const
{
  G4double total = 0.;
  for (const auto& bin : fBins.at(region)) total += bin.total;
  return total;
}

G4int SourceLabElectronSteps::CreateNtuple()
{
  auto* a = G4AnalysisManager::Instance();
  const auto id = a->CreateNtuple("electron_steps", "Unweighted electron step-length histogram");
  a->CreateNtupleIColumn("ThreadId");
  a->CreateNtupleIColumn("Region");
  a->CreateNtupleIColumn("Bin");
  a->CreateNtupleDColumn("LowerMm");
  a->CreateNtupleDColumn("UpperMm");
  a->CreateNtupleDColumn("Count");
  a->CreateNtupleDColumn("TotalLengthMm");
  a->CreateNtupleDColumn("MaxLengthMm");
  a->FinishNtuple(id);
  return id;
}

void SourceLabElectronSteps::WriteRows(G4int id) const
{
  auto* a = G4AnalysisManager::Instance();
  const auto& edges = ElectronStepEdges();
  for (std::size_t region = 0; region < fBins.size(); ++region) {
    for (std::size_t i = 0; i < fBins[region].size(); ++i) {
      const auto& bin = fBins[region][i];
      if (bin.count > (std::uint64_t{1} << std::numeric_limits<G4double>::digits)) {
        G4Exception("SourceLabElectronSteps::WriteRows", "SourceLabSteps002",
                    FatalException, "Electron step count exceeds exact ROOT double precision.");
        return;
      }
      a->FillNtupleIColumn(id, 0, G4Threading::G4GetThreadId());
      a->FillNtupleIColumn(id, 1, static_cast<G4int>(region));
      a->FillNtupleIColumn(id, 2, static_cast<G4int>(i));
      a->FillNtupleDColumn(id, 3, i == 0 ? 0. : edges[i - 1] / mm);
      a->FillNtupleDColumn(id, 4, i == edges.size() ? -1. : edges[i] / mm);
      a->FillNtupleDColumn(id, 5, static_cast<G4double>(bin.count));
      a->FillNtupleDColumn(id, 6, bin.total / mm);
      a->FillNtupleDColumn(id, 7, bin.maximum / mm);
      a->AddNtupleRow(id);
    }
  }
}
}
