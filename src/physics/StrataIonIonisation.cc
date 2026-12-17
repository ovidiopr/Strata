//==============================================================================
/// \file Strata/src/StrataIonIonisation.cc
/// \brief Implementation of the StrataIonIonisation class
//==============================================================================

#include "physics/StrataIonIonisation.hh"

#include "G4MaterialCutsCouple.hh"
#include "G4PhysicsLogVector.hh"
#include "G4ProductionCuts.hh"
#include "G4ProductionCutsTable.hh"
#include "G4SystemOfUnits.hh"
#include "G4Track.hh"
#include "G4VEmModel.hh"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace {
// Range grid per nucleon, 20 points per decade, 10 sub-steps per bin
const G4double kEminPerNucleon = 1.*eV;
const G4double kEmaxPerNucleon = 1.*GeV;
const std::size_t kBins = 180;
const G4int kSubSteps = 10;
}

//==============================================================================

StrataIonIonisation::StrataIonIonisation(G4double dRoverRange, G4double finalRange)
    : G4ionIonisation(), fDRoverRange(dRoverRange), fFinalRange(finalRange) {}

//==============================================================================

StrataIonIonisation::~StrataIonIonisation() {
    for (auto& entry : fRanges) delete entry.second;
}

//==============================================================================

G4double StrataIonIonisation::AlongStepGetPhysicalInteractionLength(
        const G4Track& track, G4double previousStepSize, G4double currentMinimumStep,
        G4double& currentSafety, G4GPILSelection* selection) {
    const G4double x = G4ionIonisation::AlongStepGetPhysicalInteractionLength(
        track, previousStepSize, currentMinimumStep, currentSafety, selection);
    if (x == DBL_MAX) return x;

    const G4double range = IonRange(track.GetParticleDefinition(),
                                    track.GetMaterialCutsCouple(),
                                    track.GetKineticEnergy());
    if (range <= 0.) return x;
    const G4double limit = (range > fFinalRange)
        ? range*fDRoverRange + fFinalRange*(1. - fDRoverRange)*(2. - fFinalRange/range)
        : range;

    // Stay below the GenericIon limit, where the base class ends the track
    return std::min(limit, 0.99*x);
}

//==============================================================================

G4double StrataIonIonisation::IonRange(const G4ParticleDefinition* particle,
                                       const G4MaterialCutsCouple* couple,
                                       G4double kinEnergy) {
    G4VEmModel* model = EmModel(0);
    if (model == nullptr || couple == nullptr) return 0.;

    const auto key = std::make_pair(particle, couple->GetIndex());
    G4PhysicsLogVector* vec = nullptr;
    auto it = fRanges.find(key);
    if (it != fRanges.end()) {
        vec = it->second;
    } else {
        const G4double nucleons = std::max(1, particle->GetBaryonNumber());
        const G4double emin = kEminPerNucleon*nucleons;
        const G4double emax = kEmaxPerNucleon*nucleons;
        const G4Material* material = couple->GetMaterial();
        const G4double cut = (*G4ProductionCutsTable::GetProductionCutsTable()
            ->GetEnergyCutsVector(idxG4ElectronCut))[couple->GetIndex()];

        vec = new G4PhysicsLogVector(emin, emax, kBins, false);
        // dE/dx ~ sqrt(E) below the first point
        const G4double s0 = model->ComputeDEDXPerVolume(material, particle, emin, cut);
        G4double range = (s0 > 0.) ? 2.*emin/s0 : 0.;
        vec->PutValue(0, range);
        for (std::size_t i = 1; i <= kBins; ++i) {
            const G4double e0 = vec->Energy(i - 1);
            const G4double e1 = vec->Energy(i);
            const G4double r = std::pow(e1/e0, 1./kSubSteps);
            G4double lo = e0;
            for (G4int j = 0; j < kSubSteps; ++j) {
                const G4double hi = lo*r;
                const G4double s = model->ComputeDEDXPerVolume(material, particle,
                                                               std::sqrt(lo*hi), cut);
                if (s > 0.) range += (hi - lo)/s;
                lo = hi;
            }
            vec->PutValue(i, range);
        }
        fRanges[key] = vec;
    }

    const G4double emin = vec->Energy(0);
    if (kinEnergy < emin) return vec->Value(emin)*std::sqrt(kinEnergy/emin);
    return vec->Value(kinEnergy);
}

//==============================================================================
