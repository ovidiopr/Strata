/// \file Strata/include/physics/IonEnergyLoss.hh
/// \brief Geant4 11.4 models for the energy loss of heavy ions, corrected.

#ifndef IonEnergyLoss_h
#define IonEnergyLoss_h 1

#include "G4AtimaEnergyLossModel.hh"
#include "G4BetheBlochModel.hh"
#include "G4BraggModel.hh"
#include "G4IonParametrisedLossModel.hh"
#include "G4IonStoppingData.hh"
#include "G4LindhardSorensenIonModel.hh"

#include <algorithm>
#include <vector>

// Makes every delta electron whose energy it takes from the ion
template <class Bragg>
class StrataDeltaElectrons : public Bragg {
public:
    using Bragg::Bragg;

    void SampleSecondaries(std::vector<G4DynamicParticle*>* secondaries, const G4MaterialCutsCouple* couple,
                           const G4DynamicParticle* ion, G4double cut, G4double maxEnergy) override {
        // Geant4 scales its lowest electron energy with the mass of the ion, but only here
        this->MaxSecondaryKinEnergy(ion);
        const G4double rate = this->massRate;
        this->massRate = std::min(rate, 1.);
        Bragg::SampleSecondaries(secondaries, couple, ion, cut, maxEnergy);
        this->massRate = rate;
    }
};

// The tables are built for a proton, whatever ion the model saw last
template <class Model>
class StrataProtonTables : public Model {
public:
    using Model::Model;

    void Initialise(const G4ParticleDefinition* particle, const G4DataVector& cuts) override {
        Model::Initialise(particle, cuts);
        this->SetChargeSquareRatio(1.);
    }
};

using StrataBraggModel = StrataProtonTables<StrataDeltaElectrons<G4BraggModel>>;
using StrataBetheBlochModel = StrataProtonTables<G4BetheBlochModel>;

// Tables of ICRU 73 and 90; an element without one is interpolated between its neighbours
class StrataIonStoppingData : public G4IonStoppingData {
public:
    StrataIonStoppingData();

    using G4IonStoppingData::BuildPhysicsVector;
    G4bool BuildPhysicsVector(G4int ionZ, G4int elementZ) override;
};

// Has data for every target, where Geant4 took the helium tables for the proton's
class StrataIonParametrisedLossModel : public G4IonParametrisedLossModel {
public:
    using G4IonParametrisedLossModel::G4IonParametrisedLossModel;

    void Initialise(const G4ParticleDefinition* particle, const G4DataVector& cuts) override;
    G4double ComputeDEDXPerVolume(const G4Material* material, const G4ParticleDefinition* particle,
                                  G4double energy, G4double cut) override;
    void CorrectionsAlongStep(const G4Material* material, const G4ParticleDefinition* particle,
                              const G4double energy, const G4double cut, const G4double& length,
                              G4double& loss) override;

private:
    G4double StepLoss(const G4Material* material, const G4ParticleDefinition* particle,
                      G4double energy, G4double cut, G4double length);

    // Owned by Geant4's loss table manager, as every model
    G4VEmModel* fBragg = nullptr;
    G4VEmModel* fBetheBloch = nullptr;
};

// Its tables do not depend on how many materials share an element
class StrataLindhardSorensenIonModel : public G4LindhardSorensenIonModel {
public:
    using G4LindhardSorensenIonModel::G4LindhardSorensenIonModel;

    void Initialise(const G4ParticleDefinition* particle, const G4DataVector& cuts) override;
    G4double GetChargeSquareRatio(const G4ParticleDefinition* particle, const G4Material* material,
                                  G4double energy) override;
    void CorrectionsAlongStep(const G4Material* material, const G4ParticleDefinition* particle,
                              const G4double energy, const G4double cut, const G4double& length,
                              G4double& loss) override;

private:
    G4double fChargeSquare = 1.;
};

// Gives the stopping power in Geant4's units, less what the delta electrons take
class StrataAtimaEnergyLossModel : public G4AtimaEnergyLossModel {
public:
    using G4AtimaEnergyLossModel::G4AtimaEnergyLossModel;

    G4double ComputeDEDXPerVolume(const G4Material* material, const G4ParticleDefinition* particle,
                                  G4double energy, G4double cut) override;
    void CorrectionsAlongStep(const G4Material* material, const G4ParticleDefinition* particle,
                              const G4double energy, const G4double cut, const G4double& length,
                              G4double& loss) override;
};

// Puts the corrected models in place of those of a Geant4 list
void StrataCorrectIonModels();

// Heavy ions keep the charge state of the beam
void StrataUseIonGasModels();

// Electronic stopping power as the tracking takes it, without the electrons above the cut
G4double StrataElectronicDEDX(G4double energy, const G4ParticleDefinition* particle, const G4Material* material,
                              G4double cut = DBL_MAX, G4double charge = 0.);
// The same with the cut of the run
G4double StrataRestrictedDEDX(G4double energy, const G4ParticleDefinition* particle, const G4Material* material,
                              G4double charge = 0.);
// Electronic and nuclear
G4double StrataTotalDEDX(G4double energy, const G4ParticleDefinition* particle, const G4Material* material,
                         G4double charge = 0.);

#endif
