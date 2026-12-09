//==============================================================================
/// \file Strata/include/SRIMIonDEDXTable.hh
/// \brief Loaded stopping tables for ions (Z >= 3), in the form that
/// G4IonParametrisedLossModel takes through AddDEDXTable.
//==============================================================================

#ifndef SRIMIonDEDXTable_h
#define SRIMIonDEDXTable_h 1

#include "G4VIonDEDXTable.hh"

#include <map>
#include <utility>

class G4PhysicsFreeVector;

//==============================================================================

class SRIMIonDEDXTable : public G4VIonDEDXTable {
public:
    SRIMIonDEDXTable() = default;
    ~SRIMIonDEDXTable() override;

    G4bool BuildPhysicsVector(G4int ionZ, G4int materialZ) override;
    G4bool BuildPhysicsVector(G4int ionZ, const G4String& materialName) override;
    G4bool IsApplicable(G4int ionZ, G4int materialZ) override;
    G4bool IsApplicable(G4int ionZ, const G4String& materialName) override;
    G4PhysicsVector* GetPhysicsVector(G4int ionZ, G4int materialZ) override;
    G4PhysicsVector* GetPhysicsVector(G4int ionZ, const G4String& materialName) override;

private:
    using Key = std::pair<G4int, G4String>;
    std::map<Key, G4PhysicsFreeVector*> fVectors;
};

//==============================================================================
#endif
