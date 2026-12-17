//==============================================================================
/// \file Strata/src/SRIMIonisationModel.cc
/// \brief Implementation of the SRIMIonParametrisedLossModel class
//==============================================================================

#include "physics/srim/SRIMIonisationModel.hh"

#include "G4EmCorrections.hh"
#include "G4LossTableManager.hh"
#include "G4VEmFluctuationModel.hh"

#include <algorithm>

//==============================================================================

void SRIMIonParametrisedLossModel::Initialise(const G4ParticleDefinition* particle,
                                              const G4DataVector& cuts) {
    // The base class adds ICRU73 on its first call, so ours goes in front after it
    if (!fTableAdded) {
        G4IonParametrisedLossModel::Initialise(particle, cuts);
        AddDEDXTable("SRIM", new SRIMIonDEDXTable());
        fTableAdded = true;
    }
    G4IonParametrisedLossModel::Initialise(particle, cuts);
    fLastParticle = nullptr;
    fLastMaterial = nullptr;
}

//==============================================================================

void SRIMIonParametrisedLossModel::CorrectionsAlongStep(const G4Material* material,
                                                        const G4ParticleDefinition* particle,
                                                        const G4double kinEnergy,
                                                        const G4double cutEnergy,
                                                        const G4double& length,
                                                        G4double& eloss) {
    if (particle != fLastParticle || material != fLastMaterial) {
        fLastParticle = particle;
        fLastMaterial = material;
        G4int massNumber = 0;
        fLastServed = SRIMStoppingData::Instance().FindIon(particle->GetAtomicNumber(),
                          material->GetName(), massNumber) != nullptr;
        SRIMStoppingData::Instance().RecordIon(particle, material);
    }
    if (!fLastServed) {
        G4IonParametrisedLossModel::CorrectionsAlongStep(material, particle,
            kinEnergy, cutEnergy, length, eloss);
        return;
    }

    // The table already holds the charge state, so no effective-charge rescaling
    eloss = StepLoss(material, particle, kinEnergy, cutEnergy, length);
    const G4double e = std::max(kinEnergy - 0.5*eloss, 0.5*kinEnergy);
    const G4double q2 = G4LossTableManager::Instance()->EmCorrections()
                            ->EffectiveChargeSquareRatio(particle, material, e);
    GetModelOfFluctuations()->SetParticleAndCharge(particle, q2);
}

//==============================================================================

G4double SRIMIonParametrisedLossModel::StepLoss(const G4Material* material,
                                                const G4ParticleDefinition* particle,
                                                G4double kinEnergy, G4double cutEnergy,
                                                G4double length) {
    // Midpoint integration of dE/dx along the step, at most 5% of E per sub-step
    const G4double floor = 10.*CLHEP::eV;
    G4double energy = kinEnergy;
    G4double left = length;
    while (left > 0. && energy > floor) {
        const G4double s0 = ComputeDEDXPerVolume(material, particle, energy, cutEnergy);
        if (s0 <= 0.) break;
        const G4double dl = std::min(left, 0.05*energy/s0);
        const G4double mid = energy - 0.5*s0*dl;
        if (mid <= 0.) { energy = 0.; break; }
        const G4double s1 = ComputeDEDXPerVolume(material, particle, mid, cutEnergy);
        energy -= s1*dl;
        left -= dl;
    }
    if (energy <= floor) return kinEnergy;
    return kinEnergy - energy;
}

//==============================================================================
