#ifndef SourceLabScoreStatistics_h
#define SourceLabScoreStatistics_h 1

#include "G4VAccumulable.hh"

#include <array>

namespace SourceLab
{
/// @brief Computes statistics (mean, variance, standard deviation) using Welford's algorithm.
///
/// ## Responsibilities
/// - **Online Statistics**: Tracks mean and variance incrementally (Welford's algorithm)
/// - **Numerical Stability**: Avoids catastrophic cancellation in variance computation
/// - **Thread Safety**: Compatible with Geant4's multithreading via G4Accumulable
/// - **Multi-Quantity Tracking**: Tracks statistics for 3 quantities simultaneously
///   (dose, energy deposit, track length)
/// - **Result Reporting**: Outputs statistics to ROOT ntuples and console
///
/// ## Key Concepts
/// Welford's online algorithm maintains running statistics without storing all data:
/// - **Count**: Number of samples accumulated
/// - **Mean**: Running mean of samples (cumulative mean)
/// - **M2**: Second moment (used to compute variance)
/// - **Variance**: Computed on-demand as M2 / (count - 1)
/// - **Std Dev**: sqrt(variance)
///
/// This approach is numerically stable and efficient for large datasets.
///
/// ## Quantities Tracked
/// Each score statistic tracks three physical quantities:
/// 0. **Dose** (Gy)
/// 1. **Energy Deposit** (MeV)
/// 2. **Track Length** (mm)
///
/// ## Usage Examples
/// ```cpp
/// SourceLabScoreStatistics stats;
/// 
/// // Event-by-event accumulation
/// for (int event = 0; event < nevents; ++event) {
///   double dose = GetDose();
///   double edep = GetEnergyDeposit();
///   double track = GetTrackLength();
///   stats.Add(dose, edep, track);
/// }
///
/// // Query statistics
/// G4int count = stats.Count();
/// G4double meanDose = stats.Mean(0);
/// G4double doseSigma = stats.StdDev(0);
/// ```
///
/// ## Thread Safety
/// This class extends G4VAccumulable, enabling safe use in multithreading:
/// - Each thread maintains a local instance
/// - Merge() combines thread results at run end
/// - Reset() clears statistics for next run
///
/// ## Output
/// - **ROOT Ntuple**: WriteRows() outputs one row per region
/// - **Console**: Print() displays formatted statistics
/// - **Metadata**: Statistics included in run metadata (runinfo)
///
/// @see G4VAccumulable for multithreading interface
/// @see SourceLabRunAction for run-level statistics management
class SourceLabScoreStatistics : public G4VAccumulable
{
  public:
    /// @brief Add sample to running statistics.
    ///
    /// Updates Welford's algorithm accumulators with new sample values.
    /// Called once per event with that event's scores.
    ///
    /// @param dose Dose sample (Gy).
    /// @param edep Energy deposit sample (MeV).
    /// @param track Track length sample (mm).
    void Add(G4double dose, G4double edep, G4double track);

    /// @brief Merge statistics from another accumulator.
    ///
    /// Combines thread-local statistics at run end (multithreading).
    /// Uses parallel Welford's algorithm to merge results correctly.
    ///
    /// @param other Another SourceLabScoreStatistics to merge.
    void Merge(const G4VAccumulable& other) override;

    /// @brief Reset statistics to empty state.
    ///
    /// Clears count and moments for next run.
    void Reset() override;

    /// @brief Get number of samples accumulated.
    /// @return Sample count.
    G4int Count() const;

    /// @brief Get mean of quantity i.
    ///
    /// @param i Quantity index (0=dose, 1=edep, 2=track).
    /// @return Mean value.
    G4double Mean(std::size_t i) const;

    /// @brief Get second moment M2 of quantity i (for variance computation).
    ///
    /// M2 is used to compute variance as M2 / (count - 1).
    ///
    /// @param i Quantity index (0=dose, 1=edep, 2=track).
    /// @return Second moment value.
    G4double M2(std::size_t i) const;

    /// @brief Get standard deviation of quantity i.
    ///
    /// @param i Quantity index (0=dose, 1=edep, 2=track).
    /// @return Standard deviation (sigma).
    G4double StdDev(std::size_t i) const;

    /// @brief Create ROOT ntuple structure for statistics output.
    ///
    /// Defines columns in the ROOT ntuple for storing statistics.
    /// Must be called once during run initialization.
    ///
    /// @return Ntuple ID for use in WriteRows().
    static G4int CreateNtuple();

    /// @brief Write one statistics row to ROOT ntuple.
    ///
    /// Outputs one row containing computed statistics for a region.
    /// Called at run end for each region/accumulator.
    ///
    /// @param id ROOT ntuple ID (from CreateNtuple()).
    /// @param region Region index (0-4 for water regions).
    void WriteRows(G4int id, G4int region) const;

    /// @brief Print statistics to console.
    ///
    /// Formatted output showing count, mean, and std dev for each quantity.
    ///
    /// @param region Region name for console output header.
    void Print(const G4String& region) const;

  private:
    /// Number of samples accumulated (count).
    G4int fCount = 0;

    /// Running mean of each quantity [0=dose, 1=edep, 2=track].
    std::array<G4double, 3> fMean{};

    /// Second moment M2 for each quantity (for variance computation).
    std::array<G4double, 3> fM2{};
};
}  // namespace SourceLab

#endif
