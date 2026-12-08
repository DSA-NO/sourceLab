/// @file SourceLabMacroRuntime.hh
/// @brief Utilities for resolving macro execution paths and working directories.
///
/// SourceLab macros may be run from different working directories. This module
/// provides path resolution and normalization to ensure macros find included
/// files regardless of execution context.

#ifndef SourceLabMacroRuntime_h
#define SourceLabMacroRuntime_h 1

#include "globals.hh"

namespace SourceLab
{
/// @brief Runtime configuration for macro execution.
///
/// Encapsulates paths and arguments needed to properly execute macros
/// in the context of their working directory.
namespace MacroRuntime
{

/// @brief Configuration for macro path resolution.
struct RuntimeMacroConfig
{
  G4String batchMacroArg;      ///< Batch macro filename argument (from -b).
  G4String visMacroArg;        ///< Visualization macro filename argument (from -v).
  G4String workingDirectory;   ///< Resolved working directory for macro execution.
};

/// @brief Resolve runtime macro configuration from command-line arguments.
///
/// Processes command-line arguments to extract macro filenames and
/// determines the appropriate working directory for macro execution.
///
/// ## Argument Processing
/// - `-b <macro>`: Sets batch macro filename
/// - `-v <macro>`: Sets visualization macro filename
/// - Other arguments: Processed by calling application
///
/// ## Working Directory Resolution
/// 1. Checks if macro argument is absolute path
/// 2. If relative, searches standard macro locations (./macros/, ../macros/)
/// 3. Falls back to current working directory
///
/// @param argv Command-line arguments array.
/// @param macro Macro filename to resolve.
/// @param visMacro Visualization macro filename to resolve.
/// @return RuntimeMacroConfig with resolved paths and working directory.
RuntimeMacroConfig ResolveRuntimeMacroConfig(char** argv,
                                             const G4String& macro,
                                             const G4String& visMacro);

/// @brief Apply resolved working directory to macro execution context.
///
/// Updates the macro path and execution context to use the resolved
/// working directory. Ensures nested macro executions (e.g., `/control/execute source.mac`)
/// can find included files correctly.
///
/// ## Path Setup
/// 1. Saves current working directory
/// 2. Changes to resolved working directory
/// 3. Configures Geant4 macro path search
///
/// @param config Runtime configuration with resolved paths.
/// @param warning Output string for any path-related warnings.
/// @return true if working directory was successfully applied, false on error.
G4bool ApplyWorkingDirectory(const RuntimeMacroConfig& config, G4String& warning);

}  // namespace MacroRuntime
}  // namespace SourceLab

#endif