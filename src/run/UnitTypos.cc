//==============================================================================
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file UnitTypos.cc
/// \brief A mistyped unit refuses its command instead of ending the program
//==============================================================================

#include "run/UnitTypos.hh"

#include "G4StateManager.hh"
#include "G4Threading.hh"
#include "G4ios.hh"

#include <cstring>

//==============================================================================

UnitTypos::UnitTypos(G4VExceptionHandler* next) : G4VExceptionHandler(), fNext(next) {}

//==============================================================================

void UnitTypos::Install() {
    // Read before the base class registers the new one in its place
    G4VExceptionHandler* present = G4StateManager::GetStateManager()->GetExceptionHandler();
    if (dynamic_cast<UnitTypos*>(present) == nullptr) new UnitTypos(present);
}

//==============================================================================

G4bool UnitTypos::Notify(const char* origin, const char* code, G4ExceptionSeverity severity,
                         const char* description) {
    // GetValueOf() goes on with a value of zero
    if (std::strcmp(code, "InvalidUnit") == 0
        && (std::strcmp(origin, "G4UnitDefinition::GetCategory()") == 0
            || std::strcmp(origin, "G4UnitDefinition::GetValueOf()") == 0)) {
        if (G4Threading::IsMasterThread()) G4cerr << description << G4endl;
        return false;
    }
    return fNext == nullptr || fNext->Notify(origin, code, severity, description);
}

//==============================================================================
