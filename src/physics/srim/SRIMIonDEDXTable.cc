//==============================================================================
/// \file Strata/src/SRIMIonDEDXTable.cc
/// \brief Implementation of the SRIMIonDEDXTable class
//==============================================================================

#include "physics/srim/SRIMIonDEDXTable.hh"

#include "physics/srim/SRIMStoppingData.hh"

#include "G4Log.hh"
#include "G4Material.hh"
#include "G4PhysicsFreeVector.hh"

#include <cmath>
#include <vector>

//==============================================================================

SRIMIonDEDXTable::~SRIMIonDEDXTable() {
    for (auto& entry : fVectors) delete entry.second;
}

//==============================================================================

// Only named materials: tables are loaded per material name
G4bool SRIMIonDEDXTable::BuildPhysicsVector(G4int, G4int) { return false; }
G4bool SRIMIonDEDXTable::IsApplicable(G4int, G4int) { return false; }
G4PhysicsVector* SRIMIonDEDXTable::GetPhysicsVector(G4int, G4int) { return nullptr; }

//==============================================================================

G4bool SRIMIonDEDXTable::IsApplicable(G4int ionZ, const G4String& materialName) {
    G4int massNumber = 0;
    return SRIMStoppingData::Instance().FindIon(ionZ, materialName, massNumber) != nullptr
        && G4Material::GetMaterial(materialName, false) != nullptr;
}

//==============================================================================

G4bool SRIMIonDEDXTable::BuildPhysicsVector(G4int ionZ, const G4String& materialName) {
    const Key key(ionZ, materialName);
    if (fVectors.count(key) != 0) return true;

    G4int massNumber = 0;
    const SRIMStoppingTable* table =
        SRIMStoppingData::Instance().FindIon(ionZ, materialName, massNumber);
    const G4Material* material = G4Material::GetMaterial(materialName, false);
    if (table == nullptr || material == nullptr || massNumber <= 0) return false;

    // Energy per nucleon vs mass stopping power, 100 points per decade
    const G4double density = material->GetDensity()
                             /SRIMStoppingData::DensityFactor(*table, material);
    const G4double lmin = G4Log(table->Emin());
    const G4double lmax = G4Log(table->Emax());
    const G4int n = std::max(2, G4int(std::ceil(100.*(lmax - lmin)/G4Log(10.))) + 1);
    std::vector<G4double> energy(n), dedx(n);
    for (G4int i = 0; i < n; ++i) {
        const G4double e = (i == n - 1) ? table->Emax()
                                        : std::exp(lmin + (lmax - lmin)*i/(n - 1));
        energy[i] = e/massNumber;
        dedx[i] = table->ElectronicDEDX(e)/density;
    }
    fVectors[key] = new G4PhysicsFreeVector(energy, dedx);
    return true;
}

//==============================================================================

G4PhysicsVector* SRIMIonDEDXTable::GetPhysicsVector(G4int ionZ, const G4String& materialName) {
    auto it = fVectors.find(Key(ionZ, materialName));
    return (it != fVectors.end()) ? it->second : nullptr;
}

//==============================================================================
