//==============================================================================
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file UnitTypos.hh
/// \brief A mistyped unit refuses its command instead of ending the program
//==============================================================================

#ifndef STRATA_UNITTYPOS_HH
#define STRATA_UNITTYPOS_HH

#include "G4VExceptionHandler.hh"

//==============================================================================
/// Geant4 looks up the unit of a command that has a default one before it
/// checks it, and an unknown unit is a fatal exception there.  This lets that
/// one through: the command is then refused like any other with a wrong
/// parameter.  Everything else goes to the handler that was there.
///
/// Each thread has its own handler, which comes with its run manager, and
/// Geant4 passes a refused command on to the workers all the same, so every
/// thread needs one.
//==============================================================================

class UnitTypos : public G4VExceptionHandler {
public:
    /// In the calling thread, once; it stays for the life of the thread.
    static void Install();

    G4bool Notify(const char* origin, const char* code, G4ExceptionSeverity severity,
                  const char* description) override;

private:
    explicit UnitTypos(G4VExceptionHandler* next);

    G4VExceptionHandler* fNext;
};

#endif
