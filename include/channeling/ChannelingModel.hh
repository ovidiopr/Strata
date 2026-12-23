//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/include/ChannelingModel.hh
/// \brief Light ions near a crystal axis, followed in the continuum potential
/// of the atomic strings (Lindhard): transverse motion in the field, electronic
/// stopping and scattering at the local electron density, nuclear scattering at
/// the local nuclear density. Further from the axis Geant4 takes over again.

#ifndef ChannelingModel_h
#define ChannelingModel_h 1

#include "external/G4LindhardPartition.hh"

#include "G4VFastSimulationModel.hh"

#include <map>
#include <memory>
#include <utility>
#include <vector>

class CrystalAxis;
class DetectorConstruction;
class G4Material;
class G4ParticleDefinition;
class G4Region;
class G4Track;

//==============================================================================

// What the last channeled step of a track saw, for the backscattering detector
struct ChannelingStepInfo {
    const G4Track* track = nullptr;
    G4int step = -1;
    std::vector<std::pair<G4int, G4double>> weight;   // Z, mean nuclear density relative to random

    // The weight of element aZ in this step of aTrack; 1 when the step was not channeled
    G4double Weight(const G4Track* aTrack, G4int aStep, G4int aZ) const;
};

// The thread's record of the last channeled step
ChannelingStepInfo& CurrentChannelingStep();

//==============================================================================

class ChannelingModel : public G4VFastSimulationModel {
public:
    ChannelingModel(const G4String& aName, G4Region* aRegion, const DetectorConstruction* aDetector,
                    G4int aLayer);

    G4bool IsApplicable(const G4ParticleDefinition& aParticle) override;
    G4bool ModelTrigger(const G4FastTrack& aTrack) override;
    void DoIt(const G4FastTrack& aTrack, G4FastStep& aStep) override;

    // The continuum model of a crystal layer for a projectile charge, shared by the threads
    static std::shared_ptr<const CrystalAxis> Axis(const DetectorConstruction* aDetector, G4int aLayer,
                                                   G4int aZ1);

    // Energy loss with straggling, of the mean and variance given.  Over a sub-step the
    // spread is as large as the loss, so a Gaussian cut at zero would raise the mean.  A
    // gamma distribution keeps both, is never negative, and adds up over sub-steps to the
    // same distribution whatever their length
    static G4double Straggled(G4double aMean, G4double aVariance);

    // Beyond this many Lindhard angles from the axis an ion is left to Geant4
    static constexpr G4double kPsiFactor = 5.;
    // Fraction of the electronic stopping that does not depend on where the ion is (Lindhard)
    static constexpr G4double kUniformStopping = 0.5;

private:
    // Axis and transverse vectors of the crystal in the world
    void Frame(G4ThreeVector& aAxis, G4ThreeVector& aE1, G4ThreeVector& aE2) const;
    // Transverse position of the track in the crystal, with its random offset in the cell
    void Transverse(const G4ThreeVector& aPosition, const G4ThreeVector& aE1, const G4ThreeVector& aE2,
                    G4double aOffsetX, G4double aOffsetY, G4double& aX, G4double& aY) const;
    // Random place in the cell where this track entered the crystal
    void Offset(const G4Track* aTrack, const CrystalAxis& aAxis, G4double& aX, G4double& aY);
    // Whether a point is inside the layer, at least aMargin from its faces
    G4bool Inside(const G4ThreeVector& aPosition, G4double aMargin) const;
    // Distance along aDir to the nearest face of the layer
    G4double DistanceToFaces(const G4ThreeVector& aPosition, const G4ThreeVector& aDir) const;
    // Electronic stopping power of the random crystal
    G4double ElectronicDEDX(G4double aEnergy, const G4ParticleDefinition* aParticle,
                            const G4Material* aMaterial);
    // Common test of ModelTrigger and DoIt
    G4bool Applies(const G4Track* aTrack, const CrystalAxis& aAxis, const G4ThreeVector& aAxisDir) const;
    // Longest step allowed through the layer: the user's step limit, at most a few nm
    G4double SegmentLength(const G4Track* aTrack) const;

    const DetectorConstruction* fDetector;
    G4int fLayer;
    G4LindhardRobinsonPartition fPartition;

    // Electronic stopping tables of this thread
    struct Table {
        const G4ParticleDefinition* particle;
        const G4Material* material;
        std::vector<G4double> dedx;
    };
    std::vector<Table> fTables;

    // Offsets of the tracks of the current event
    G4int fOffsetEvent = -1;
    std::map<G4int, std::pair<G4double, G4double>> fOffsets;
};

#endif
