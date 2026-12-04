//==============================================================================
/// \file Strata/include/StrataPaths.hh
/// \brief Folders installed with Strata, such as the IBANDL tables.
///
/// A folder <name> is the one set with StrataSetSharedFolder, or is looked
/// for, in order, in the environment variable STRATA_<NAME>, then beside the program (Windows, build tree), in
/// ../Resources (macOS bundle), ../share/strata (CMake install) and
/// ../../share/strata (/usr/lib/strata in the Debian package), from both the
/// running program and the library holding this code.
//==============================================================================

#ifndef StrataPaths_h
#define StrataPaths_h 1

#include "globals.hh"

/// The folder, or an empty string when it is not installed
G4String StrataSharedFolder(const G4String& aName);

/// Uses \a aFolder for \a aName before anything else; empty goes back to the search
void StrataSetSharedFolder(const G4String& aName, const G4String& aFolder);

/// "ibandl:<file>" becomes the file in the IBANDL folder; other paths are kept
G4bool StrataResolveDataPath(const G4String& aPath, G4String& aResolved, G4String& aError);

#endif
