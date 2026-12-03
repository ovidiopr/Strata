//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/include/RBSCrossSection.hh
/// \brief Non-Rutherford elastic cross-section read from an R33 file.

#ifndef RBSCrossSection_h
#define RBSCrossSection_h 1

#include "globals.hh"

#include <vector>

//==============================================================================

class RBSCrossSection {
public:
    // Reads an R33 file; aTarget ("O", "16O") overrides the file's target
    G4bool Load(const G4String& aPath, const G4String& aTarget, G4String& aError);

    // Ratio to Rutherford at a lab energy; false outside the table
    G4bool Ratio(G4double aEnergy, G4double& aRatio) const;

    // Whether the table describes this projectile on this target isotope
    G4bool Matches(G4int aZ1, G4int aA1, G4int aZ2, G4int aA2) const;

    G4int GetZ1() const { return fZ1; }
    G4int GetA1() const { return fA1; }
    G4int GetZ2() const { return fZ2; }
    G4int GetA2() const { return fA2; }    // 0 for every isotope of the element
    G4double GetTheta() const { return fTheta; }
    G4double GetEmin() const { return fEnergy.empty() ? 0. : fEnergy.front(); }
    G4double GetEmax() const { return fEnergy.empty() ? 0. : fEnergy.back(); }
    const G4String& GetPath() const { return fPath; }
    const G4String& GetReaction() const { return fReaction; }
    G4String TargetName() const;

private:
    G4String fPath;
    G4String fReaction;
    G4int fZ1 = 0, fA1 = 0;      // projectile
    G4int fZ2 = 0, fA2 = 0;      // target, A2 = 0 for the natural element
    G4double fTheta = 0.;
    std::vector<G4double> fEnergy;
    std::vector<G4double> fRatio;
};

#endif
