//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/include/CrystalAxis.hh
/// \brief Continuum model of a crystal axis: the atomic strings projected on
/// the transverse plane, their thermally averaged potential and field (Moliere
/// atoms), the electron density and the nuclear density of each element.

#ifndef CrystalAxis_h
#define CrystalAxis_h 1

#include "globals.hh"
#include "G4ThreeVector.hh"

#include <vector>

class CrystalStructure;

//==============================================================================

class CrystalAxis {
public:
    // One string of atoms along the axis
    struct String {
        G4int element;          // index into GetElementZ()
        G4double x, y;          // transverse position
        G4double meanSquare;    // transverse mean-square displacement, per direction
    };

    // Axis [u v w] in the cell vectors, at aTemperature, for a projectile of charge aZ1
    CrystalAxis(const CrystalStructure& aCrystal, G4int aU, G4int aV, G4int aW,
                G4double aTemperature, G4int aZ1, G4int aGrid = 256);

    G4bool IsValid() const { return fValid; }
    const G4String& GetError() const { return fError; }

    // Unit vector of the axis and two transverse unit vectors, in the cell frame
    const G4ThreeVector& GetDirection() const { return fAxis; }
    const G4ThreeVector& GetE1() const { return fE1; }
    const G4ThreeVector& GetE2() const { return fE2; }
    G4double GetPeriod() const { return fPeriod; }
    G4double GetCellArea() const { return fArea; }
    // Transverse cell vectors in (e1, e2) coordinates
    void GetCell(G4double& aP1x, G4double& aP1y, G4double& aP2x, G4double& aP2y) const;
    const std::vector<String>& GetStrings() const { return fStrings; }
    const std::vector<G4int>& GetElementZ() const { return fElementZ; }
    G4int GetZ1() const { return fZ1; }

    // Potential energy of the projectile, zero at the minimum
    G4double Potential(G4double aX, G4double aY) const;
    // Transverse force -grad U (energy per length)
    void Force(G4double aX, G4double aY, G4double& aFx, G4double& aFy) const;
    // Electron density relative to the crystal mean
    G4double ElectronDensity(G4double aX, G4double aY) const;
    // Nuclear density of one element relative to its mean
    G4double NuclearDensity(G4double aX, G4double aY, G4int aElement) const;

    // Nuclear density of every element relative to its mean, into aOut[GetElementZ().size()]
    void NuclearDensities(G4double aX, G4double aY, G4double* aOut) const;
    // Atoms of one element per volume
    G4double GetElementDensity(G4int aElement) const { return fElementCount[aElement]/(fArea*fPeriod); }
    // A point of the transverse cell from cell fractions
    void CellPoint(G4double aF1, G4double aF2, G4double& aX, G4double& aY) const;
    // Lindhard's screening length of a projectile-atom pair
    static G4double ScreeningLength(G4int aZ1, G4int aZ2);

    G4double GetMaxPotential() const { return fMaxPotential; }
    // Lindhard's critical angle sqrt(2 Z1 Z2 e^2/(E d)) of the densest string, at kinetic energy aEnergy
    G4double LindhardAngle(G4double aEnergy) const;
    // Smallest transverse thermal amplitude (rms, per direction)
    G4double GetSmallestAmplitude() const { return fSmallestAmplitude; }

private:
    // Position to cell fractions, wrapped into [0, 1)
    void Fractions(G4double aX, G4double aY, G4double& aF1, G4double& aF2) const;
    G4double Interpolate(const std::vector<G4double>& aGrid, G4double aX, G4double aY) const;
    G4bool FindCell(const CrystalStructure& aCrystal, G4int aU, G4int aV, G4int aW);
    void ComputeGrids();

    G4bool fValid = false;
    G4String fError;
    G4int fZ1;
    G4int fN;
    G4ThreeVector fAxis, fE1, fE2;
    G4double fPeriod = 0.;
    G4double fArea = 0.;
    G4double fP[2][2] = {};       // cell vectors in (e1, e2)
    G4double fInverse[2][2] = {}; // (x, y) to fractions
    std::vector<String> fStrings;
    std::vector<G4int> fElementZ;
    std::vector<G4int> fElementCount;   // strings per cell
    std::vector<G4double> fU, fFx, fFy, fRhoE;
    G4double fMaxPotential = 0.;
    G4double fSmallestAmplitude = 0.;
    G4double fLindhardFactor = 0.;     // 2 Z1 Z2 e^2/d of the densest string
};

#endif
