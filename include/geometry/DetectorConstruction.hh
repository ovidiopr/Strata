//
// ********************************************************************
// * License and Disclaimer                                           *
// *                                                                  *
// * The  Geant4 software  is  copyright of the Copyright Holders  of *
// * the Geant4 Collaboration.  It is provided  under  the terms  and *
// * conditions of the Geant4 Software License,  included in the file *
// * LICENSE and available at  http://cern.ch/geant4/license .  These *
// * include a list of copyright holders.                             *
// *                                                                  *
// * Neither the authors of this software system, nor their employing *
// * institutes,nor the agencies providing financial support for this *
// * work  make  any representation or  warranty, express or implied, *
// * regarding  this  software system or assume any liability for its *
// * use.  Please see the license in the file  LICENSE  and URL above *
// * for the full disclaimer and the limitation of liability.         *
// *                                                                  *
// * This  code  implementation is the result of  the  scientific and *
// * technical work of the GEANT4 collaboration.                      *
// * By using,  copying,  modifying or  distributing the software (or *
// * any work based  on the software)  you  agree  to acknowledge its *
// * use  in  resulting  scientific  publications,  and indicate your *
// * acceptance of all terms of the Geant4 Software license.          *
// ********************************************************************
//
/// \file Strata/include/DetectorConstruction.hh
/// \brief Definition of the DetectorConstruction class
//
//
//==============================================================================
//==============================================================================

#ifndef DetectorConstruction_h
#define DetectorConstruction_h 1

#include "G4VUserDetectorConstruction.hh"
#include "globals.hh"
#include "G4Cache.hh"
#include "G4ThreeVector.hh"
#include "G4Colour.hh"

#include <stdexcept>
#include <utility>
#include <vector>

class G4LogicalVolume;
class G4Material;
class DetectorMessenger;
class RBSDetector;
class DamageCalculator;
class BFieldSetup;
class EFieldSetup;

const G4int nMaxLayer = 100;
const G4int nMaxVoxel = 20;

// A layer that is a single crystal: its structure, the channeling axis and how it is turned
struct LayerCrystal {
    G4String name;                 // built-in crystal, empty for amorphous
    G4int axis[3] = {0, 0, 1};     // [u v w] in the cell vectors
    G4double tilt = 0.;            // angle between the axis and the layer normal (+x)
    G4double azimuth = 0.;         // direction of the tilt, from the axis' first transverse vector
    std::vector<std::pair<G4double, G4double>> defects;   // (depth in the layer, fraction of displaced atoms)
};

//==============================================================================

/// The target cannot be built as it is described; what() says why, for the user
struct TargetNotReady : public std::runtime_error {
    using std::runtime_error::runtime_error;
};

class DetectorConstruction : public G4VUserDetectorConstruction
{
public:

    DetectorConstruction();
    virtual ~DetectorConstruction();

    G4bool LayerContainsVoxel(G4int, G4int) const;
    // The layer that contains the whole voxel, -1 if none does
    G4int GetMotherIndex(G4int) const;
    G4LogicalVolume* GetMotherLayer(G4int);

    // Materials carry their temperature, so this rebuilds the layers
    void SetTemperature(G4double aDouble);
    void SetSizeYZ(G4double);
    G4bool SetWorldMaterial(const G4String&);       // false when there is no such material
    void SetMagField(G4double);

    void SetLayerNumber(G4int);
    void SetLayerThickness(G4int, G4double);
    G4bool SetLayerMaterial(G4int, const G4String&, G4double);

    // Makes layer n a crystal (empty name: amorphous again); false if the crystal is unknown
    G4bool SetLayerCrystal(G4int n, const G4String& name, G4int u, G4int v, G4int w);
    void SetLayerCrystalOrientation(G4int n, G4double tilt, G4double azimuth);
    const LayerCrystal& GetLayerCrystal(G4int n) const { return fLayerCrystal[n]; }
    G4bool HasCrystals() const;
    // Fraction of the crystal's atoms displaced at random, at a depth from the layer's front
    G4double DefectFraction(G4int n, G4double depth) const;
    void AddLayerDefect(G4int n, G4double depth, G4double fraction);
    void ClearLayerDefects(G4int n);
    // Two columns, depth in nm and fraction; false and aError on a problem
    G4bool LoadLayerDefects(G4int n, const G4String& file, G4String& aError);
    // 1 - exp(-survival * fluence * dpa) from the last run's NRT profile (h1[4])
    G4bool LayerDefectsFromDamage(G4int n, G4double fluence, G4double survival, G4String& aError);

    /// False when out of range or, once the geometry is built, more than it has
    G4bool SetVoxelNumber(G4int);
    G4int GetVoxelsBuilt() const { return fVoxelsBuilt; }
    void SetVoxelSize(G4int, const G4ThreeVector&);
    void SetVoxelPosition(G4int, const G4ThreeVector&);

    /// Throws TargetNotReady, before anything is built, when a layer is missing
    virtual G4VPhysicalVolume* Construct();
    virtual void ConstructSDandField();

    G4double GetTemperature() const { return fTemperature; }
    inline G4double GetWorldSizeX() const { return fWorldSizeX; };
    inline G4double GetWorldSizeYZ() const { return fWorldSizeYZ; };
    G4double GetMultiLayerSizeX() const;
    inline G4double GetMultiLayerSizeYZ() const { return fMultiLayerSizeYZ; };

    inline G4int GetLayerNumber() const {return fLayerNumber;}

    inline G4int GetVoxelNumber() const {return fVoxelNumber;};

    inline const G4Material* GetWorldMaterial() const { return fWorldMaterial; };

    G4double GetLayerThickness(G4int n) const;
    G4double GetLayerXpos(G4int n) const;
    G4double GetLayerDensity(G4int n) const;
    G4Material* GetLayerMaterial(G4int n);
    // The name the layer was given, not that of a density or temperature variant
    const G4String& GetLayerMaterialName(G4int n) const { return fLayerMaterialName[n]; }

    // The material a density or temperature variant was made from: "G4_Si" for
    // "G4_Si_strata_600K", any other name as it is.  What the user gives by
    // material name (stopping tables, displacement energies) holds for them all
    static G4String BaseMaterialName(const G4String& name);

    /// The backscattering detector, which is one object for the whole
    /// application: it carries the /strata/rbs/ settings, and the worker
    /// threads only read them
    inline RBSDetector* GetRBS() const { return fRBS; };
    inline DamageCalculator* GetDamage() const { return fDamage; };

    G4double GetVoxelMass(G4int n) const;
    const G4LogicalVolume* GetLogicalVoxel(G4int n) const;

    inline G4double GetLayerXmin(G4int n) const;
    inline G4double GetLayerXmax(G4int n) const { return GetLayerXmin(n) + fLayerThickness[n]; };
    inline G4double GetLayersYZmin() const { return -fMultiLayerSizeYZ/2; };
    inline G4double GetLayersYZmax() const { return fMultiLayerSizeYZ/2; };

    inline G4double GetVoxelXmin(G4int n) const { return fVoxelPosition[n].x() - fVoxelSize[n].x()/2; };
    inline G4double GetVoxelXmax(G4int n) const { return fVoxelPosition[n].x() + fVoxelSize[n].x()/2; };
    inline G4double GetVoxelYmin(G4int n) const { return fVoxelPosition[n].y() - fVoxelSize[n].y()/2; };
    inline G4double GetVoxelYmax(G4int n) const { return fVoxelPosition[n].y() + fVoxelSize[n].y()/2; };
    inline G4double GetVoxelZmin(G4int n) const { return fVoxelPosition[n].z() - fVoxelSize[n].z()/2; };
    inline G4double GetVoxelZmax(G4int n) const { return fVoxelPosition[n].z() + fVoxelSize[n].z()/2; };

    void PrintParameters() const;

private:

    void DefineMaterials();

    G4double fTemperature;
    G4double fWorldSizeX;
    G4double fWorldSizeYZ;
    G4double fMultiLayerSizeYZ;

    G4Material* fWorldMaterial{};

    G4double fMagFieldZ;            // /strata/geometry/setField
    G4LogicalVolume* fLWorld;

    G4int fLayerNumber{};
    G4double fLayerThickness[nMaxLayer]{};
    G4double fLayerDensity[nMaxLayer]{};
    G4Material* fLayerMaterial[nMaxLayer]{};
    // Kept so that a change of temperature can rebuild them
    G4String fLayerMaterialName[nMaxLayer];

    // A material at this density and temperature, built from the named one
    // if either differs from what the named one already has
    G4Material* ResolveMaterial(const G4String& name, G4double density);
    RBSDetector* fRBS = nullptr;
    DamageCalculator* fDamage = nullptr;
    G4LogicalVolume* fLLayers[nMaxLayer]{};
    LayerCrystal fLayerCrystal[nMaxLayer];
    class G4Region* fCrystalRegion[nMaxLayer]{};

    G4int fVoxelNumber;
    G4int fVoxelsBuilt = -1;       // none yet
    G4ThreeVector fVoxelSize[nMaxVoxel];
    G4double fVoxelMass[nMaxVoxel]{};
    G4ThreeVector fVoxelPosition[nMaxVoxel];
    G4LogicalVolume* fLVoxel[nMaxVoxel]{};

    DetectorMessenger* fDetectorMessenger;
    class MaterialMessenger* fMaterialMessenger;

    G4Cache<BFieldSetup*> fBFieldSetup;
    G4Cache<EFieldSetup*> fEFieldSetup;
};

//==============================================================================

inline G4double DetectorConstruction::GetLayerXmin(G4int n) const {
    G4double lXmin = -GetMultiLayerSizeX()/2;
    for (G4int i = 0; i < n; i++)
        lXmin += fLayerThickness[i];
    return lXmin;
}

//==============================================================================

#endif

