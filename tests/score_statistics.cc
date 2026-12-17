#include "SourceLabScoreStatistics.hh"
#include "SourceLabFluence.hh"
#include "G4SystemOfUnits.hh"

#include <cmath>
#include <stdexcept>

namespace {
void Check(bool condition)
{
  if (!condition) throw std::runtime_error("score statistics regression");
}
bool Close(double a, double b) { return std::abs(a - b) < 1.e-12; }
}

int main()
{
  SourceLab::SourceLabScoreStatistics left, right, empty;
  Check(std::isnan(left.StdDev(0)));
  left.Add(0., 0., 0.);
  Check(std::isnan(left.StdDev(0)));
  left.Add(1., 2., 4.);
  right.Add(3., 6., 12.);
  left.Merge(empty);
  empty.Merge(right);
  left.Merge(empty);
  Check(left.Count() == 3);
  Check(Close(left.Mean(0), 4. / 3.));
  Check(Close(left.M2(0), 14. / 3.));
  Check(Close(left.StdDev(0), std::sqrt(7. / 3.)));
  Check(Close(left.Mean(1), 8. / 3.));
  Check(Close(left.M2(2), 16. * 14. / 3.));
  left.Reset();
  Check(left.Count() == 0 && std::isnan(left.StdDev(0)));

  const auto& edges = SourceLab::FluenceEnergyEdges();
  Check(SourceLab::FluenceEnergyBin(0.) == 0);
  Check(SourceLab::FluenceEnergyBin(0.1 * keV) == 1);
  Check(SourceLab::FluenceEnergyBin(edges[1]) == 2);
  Check(SourceLab::FluenceEnergyBin(2. * MeV) == 81);

  G4THitsMap<G4double> photons("test", "photons"), electrons("test", "electrons");
  SourceLab::SourceLabFluenceStatistics first, second;
  first.Add(photons, electrons);
  G4double photon = 2., electron = 4., otherBin = 3.;
  photons.add(1, photon);
  electrons.add(1, electron);
  electrons.add(2, otherBin);
  first.Add(photons, electrons);
  photons.clear();
  electrons.clear();
  photon = 4.;
  photons.add(1, photon);
  second.Add(photons, electrons);
  first.Merge(second);
  const auto photonBin = first.MomentsFor(0, 0, 1);
  const auto electronTotal = first.MomentsFor(1, 0, SourceLab::kFluenceBins);
  Check(Close(photonBin[0], 2.));
  Check(Close(photonBin[1], 8.));
  Check(Close(electronTotal[0], 7. / 3.));
  Check(Close(electronTotal[1], 98. / 3.));
  first.Reset();
  Check(std::isnan(first.MomentsFor(0, 0, 1)[0]));
}
