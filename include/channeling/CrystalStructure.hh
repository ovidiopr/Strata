//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/include/CrystalStructure.hh
/// \brief A crystal for channeling: cell, atomic sites and their thermal
/// vibrations.

#ifndef CrystalStructure_h
#define CrystalStructure_h 1

#include "globals.hh"
#include "G4SystemOfUnits.hh"
#include "G4ThreeVector.hh"

#include <array>
#include <vector>

//==============================================================================

// One atom of the unit cell
struct CrystalSite {
    G4int z = 0;
    G4double molarMass = 0.;                  // Geant4 units (g/mole)
    G4ThreeVector fraction;                   // in cell fractions, within [0, 1)
    std::array<G4double, 9> meanSquare{};     // displacement tensor, Cartesian, at the reference temperature
    G4bool debye = true;                      // tensor from the Debye model rather than measured
};

//==============================================================================

class CrystalStructure {
public:
    // A built-in crystal (Si, Ge, C, W, quartz), or null
    static const CrystalStructure* Find(const G4String& aName);
    static std::vector<G4String> BuiltinNames();

    // Cell edges (length) and angles
    CrystalStructure(const G4String& aName, G4double aA, G4double aB, G4double aC,
                     G4double aAlpha, G4double aBeta, G4double aGamma);

    // Symmetry operations as written in the International Tables ("-y,x-y,z+2/3")
    G4bool AddOperation(const G4String& aOperation, G4String& aError);
    // Lattice centring translation in cell fractions
    void AddCentring(const G4ThreeVector& aTranslation);
    // Debye temperature, and the temperature the measured tensors belong to
    void SetDebye(G4double aDebyeTemperature, G4double aReferenceTemperature = 293.*kelvin);

    // Adds the sites the operations and centrings make from one atom, vibrating as the Debye model says
    void AddAtom(G4int aZ, const G4ThreeVector& aFraction);
    // Same, with the measured anisotropic factors beta11..beta23 of the atom
    void AddAtom(G4int aZ, const G4ThreeVector& aFraction, const std::array<G4double, 6>& aBeta);
    // Same, with a measured isotropic mean-square displacement
    void AddAtom(G4int aZ, const G4ThreeVector& aFraction, G4double aMeanSquare);

    const G4String& GetName() const { return fName; }
    const G4ThreeVector& GetVector(G4int i) const { return fVector[i]; }
    G4double GetVolume() const;
    G4double GetDebyeTemperature() const { return fDebye; }
    const std::vector<CrystalSite>& GetSites() const { return fSites; }
    G4ThreeVector Cartesian(const G4ThreeVector& aFraction) const;

    // Mean-square displacement of a site along one direction transverse to aAxis, at aTemperature
    G4double TransverseMeanSquare(const CrystalSite& aSite, const G4ThreeVector& aAxis,
                                  G4double aTemperature) const;

    // Shortest distance between two sites; a sanity check of the structure
    G4double ShortestDistance() const;
    // Atoms per volume
    G4double AtomDensity() const;

private:
    struct Operation {
        G4double w[3][3];
        G4ThreeVector t;
    };
    void AddSites(G4int aZ, const G4ThreeVector& aFraction, const std::array<G4double, 6>* aBeta,
                  G4double aMeanSquare);
    // Debye function factor phi(x)/x + 1/4 at aTemperature
    G4double DebyeFactor(G4double aTemperature) const;

    G4String fName;
    G4ThreeVector fVector[3];
    std::vector<Operation> fOperations;
    std::vector<G4ThreeVector> fCentrings;
    std::vector<CrystalSite> fSites;
    G4double fDebye = 0.;
    G4double fReference = 293.*kelvin;
};

#endif
