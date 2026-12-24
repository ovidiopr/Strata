//==============================================================================
/// \file Strata/src/SRIMIonisationModel.cc
/// \brief Implementation of the SRIMIonParametrisedLossModel class
//==============================================================================

#include "physics/srim/SRIMIonisationModel.hh"

//==============================================================================

void SRIMIonParametrisedLossModel::Initialise(const G4ParticleDefinition* particle,
                                              const G4DataVector& cuts) {
    // The base class adds ICRU73 on its first call, so ours goes in front after it
    if (!fTableAdded) {
        StrataIonParametrisedLossModel::Initialise(particle, cuts);
        AddDEDXTable("SRIM", new SRIMIonDEDXTable());
        fTableAdded = true;
    }
    StrataIonParametrisedLossModel::Initialise(particle, cuts);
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
        SRIMStoppingData::Instance().RecordIon(particle, material);
    }
    StrataIonParametrisedLossModel::CorrectionsAlongStep(material, particle, kinEnergy,
                                                         cutEnergy, length, eloss);
}

//==============================================================================
