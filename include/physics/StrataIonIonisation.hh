//==============================================================================
/// \file Strata/include/StrataIonIonisation.hh
/// \brief Ion ionisation with the step limited by the range of the ion
/// itself, integrated from the stopping power of its model, instead of the
/// scaled GenericIon range.
//==============================================================================

#ifndef StrataIonIonisation_h
#define StrataIonIonisation_h 1

#include "G4ionIonisation.hh"

#include <map>
#include <utility>

class G4MaterialCutsCouple;
class G4PhysicsLogVector;

//==============================================================================

class StrataIonIonisation : public G4ionIonisation {
public:
    StrataIonIonisation(G4double dRoverRange, G4double finalRange);
    ~StrataIonIonisation() override;

    G4double AlongStepGetPhysicalInteractionLength(const G4Track& track,
                                                   G4double previousStepSize,
                                                   G4double currentMinimumStep,
                                                   G4double& currentSafety,
                                                   G4GPILSelection* selection) override;

private:
    G4double IonRange(const G4ParticleDefinition* particle,
                      const G4MaterialCutsCouple* couple, G4double kinEnergy);

    G4double fDRoverRange;
    G4double fFinalRange;
    std::map<std::pair<const G4ParticleDefinition*, std::size_t>,
             G4PhysicsLogVector*> fRanges;
};

//==============================================================================
#endif
