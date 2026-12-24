//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
// \file Strata/include/RBSDetector.hh
// \brief Rutherford backscattering spectrometry by forced detection.
//
// Backscattering into a real detector is far too rare to simulate by
// waiting for it.  The Rutherford cross-section into a solid angle of a
// few millisteradian is of order 1e-3 barn/sr, which is about 1e-6 of an
// incident ion per detector, so a spectrum worth looking at would need
// 1e12 histories.  Every RBS code therefore uses forced detection: at
// each step of the projectile the yield that *would* reach the detector
// is added analytically,
//
//     dY = N  dx  (dsigma/dOmega)(E, theta)  dOmega
//
// and recorded at the energy that yield would arrive with.  The
// statistics then come from sampling the depth, which the ordinary
// transport already does well, and 1e5 histories give a clean spectrum.
//
// What the projectile does between steps (straggling, multiple
// scattering, the slowing down that shapes the spectrum) is Geant4's,
// not ours.  Only the rare large-angle scatter is replaced by its
// expectation value.
// Uses the true scattering angle, per-isotope masses and an analytic, straggled exit path.

#ifndef RBSDetector_h
#define RBSDetector_h 1

#include "globals.hh"
#include "G4ThreeVector.hh"
#include "rbs/RBSCrossSection.hh"

#include <mutex>
#include <vector>

class DetectorConstruction;
class G4Element;
class G4Material;
class G4ParticleDefinition;
class G4Step;
class RBSMessenger;

//==============================================================================

class RBSDetector {
public:
    explicit RBSDetector(DetectorConstruction* detector);
    ~RBSDetector();

    // Adds what this step contributes to the spectrum
    void AccumulateStep(const G4Step* step);

    // Run bookkeeping: master resets and reports, workers hand in their step statistics
    void BeginOfRun();
    void BeginOfRunWorker();
    void EndOfRunWorker();
    void EndOfRunMaster();

    // One partial spectrum: the part of h1[80] from one element of one layer
    struct Partial {
        G4int layer = 0;
        G4int z = 0;
        G4String element;
    };
    G4int GetPartialCount() const;
    G4bool GetPartial(G4int aIndex, Partial& aOut) const;

    // Publishes this thread's partial spectra to the live store
    void PublishPartials(G4int aSlot, long aEvents) const;

    // False when h1[80] was not defined: there is no spectrum then
    static G4bool HasSpectrum();

    // Writes energy, total and every partial spectrum as text columns
    G4bool WritePartials(const G4String& aPath) const;

    // Non-Rutherford cross-sections from R33 files, replacing any for the same pair
    G4bool LoadCrossSection(const G4String& aPath, const G4String& aTarget, G4String& aError);
    void ClearCrossSections() { fTables.clear(); }
    void ListCrossSections() const;

    // Cross-section over unscreened Rutherford: a table's ratio, else the screening factor
    G4double CrossSectionFactor(G4int aZ1, G4int aA1, G4double aM1, G4int aZ2, G4int aA2,
                                G4double aM2, G4double aEnergy, G4double aTheta) const;

    // IBM: detector in the plane of beam and normal; Cornell: perpendicular to it
    enum Geometry { kIBM, kCornell };

    // The detector, as /strata/rbs/ sets it
    void SetEnabled(G4bool v)        { fEnabled = v; }
    void SetAngle(G4double v)        { fAngle = v; fGeometryStale = true; }
    void SetSolidAngle(G4double v)   { fSolidAngle = v; }
    void SetResolution(G4double v)   { fResolution = v; }
    void SetTilt(G4double v)         { fTilt = v; fTiltSet = true; fGeometryStale = true; }

    // The beam angle, pushed here by the gun.  Tilting the beam and tilting
    // the sample are the same geometry seen from the two ends, and the exit
    // path has to be corrected for it either way -- the inbound path does
    // not, because forced detection measures it along the track Geant4
    // really followed.  So an untouched detector follows the beam, and
    // /strata/rbs/tilt stays as an override for anyone who wants the two
    // set apart.  Whichever is used, the correction is applied once
    void SetBeamAngle(G4double v)    { fBeamAngle = v; fGeometryStale = true; }
    // Back to following the beam after SetTilt()
    void SetFollowBeam(G4bool v)     { fTiltSet = !v; fGeometryStale = true; }
    G4double EffectiveTilt() const   { return fTiltSet ? fTilt : fBeamAngle; }
    void SetScreening(G4bool v)      { fScreening = v; }
    void SetGeometry(Geometry v)     { fGeometry = v; fGeometryStale = true; }
    // FWHM = resolution + slope*E
    void SetResolutionSlope(G4double v) { fResolutionSlope = v; }
    void SetStraggling(G4bool v)     { fStraggling = v; }
    void SetIsotopes(G4bool v)       { fIsotopes = v; }
    // An empty material or a zero thickness means no dead layer
    G4bool SetDeadLayer(const G4String& material, G4double thickness);

    G4bool    IsEnabled() const    { return fEnabled; }
    G4double  GetAngle() const     { return fAngle; }
    G4double  GetSolidAngle() const{ return fSolidAngle; }
    G4double  GetResolution() const{ return fResolution; }
    G4double  GetTilt() const      { return fTilt; }
    G4bool    GetScreening() const { return fScreening; }
    Geometry  GetGeometry() const  { return fGeometry; }
    G4double  GetResolutionSlope() const { return fResolutionSlope; }
    G4bool    GetStraggling() const { return fStraggling; }
    G4bool    GetIsotopes() const  { return fIsotopes; }

    // The physics, exposed so it can be tested on its own

    // The kinematic factor
    static G4double KinematicFactor(G4double aM1, G4double aM2, G4double aTheta);

    // The Rutherford differential cross-section in the laboratory frame
    static G4double RutherfordCrossSection(G4double aZ1, G4double aM1,
                                           G4double aZ2, G4double aM2,
                                           G4double aE, G4double aTheta);

    // The centre-of-mass scattering angle for a laboratory angle
    static G4double CmAngle(G4double aM1, G4double aM2, G4double aTheta);

    // Andersen's correction for the screening of the nuclear charge by
    // the electrons, as a factor on the Rutherford cross-section
    static G4double AndersenScreening(G4double aZ1, G4double aM1,
                                      G4double aZ2, G4double aM2,
                                      G4double aE, G4double aTheta);

    // Bohr straggling variance over aPath through aElectrons electrons per volume
    static G4double BohrVariance(G4double aZ1, G4double aElectrons, G4double aPath);

    // Unit vector to the detector for a beam along (cos a, sin a, 0) and normal -x
    static G4ThreeVector DetectorDirection(G4double aBeamAngle, G4double aTheta,
                                           Geometry aGeometry);

private:
    // Exit loss and its variance from aDepth to the detector; false if the ion stops
    G4bool ExitPath(G4double aDepth, G4double aEnergy,
                    const G4ParticleDefinition* aProjectile,
                    G4double& aLoss, G4double& aVariance) const;

    // Carries energy and variance over a straight path through one material; 0 if the ion stops
    void Traverse(const G4Material* aMaterial, G4double aPath, G4int aSteps,
                  G4double aZ1, const G4ParticleDefinition* aProjectile,
                  G4double& aEnergy, G4double& aVariance) const;

    // Works out the exit direction and path-length factor from the
    // scattering angle and the sample tilt
    void UpdateGeometry();

    DetectorConstruction* fDetector;
    RBSMessenger*         fMessenger;

    G4bool    fEnabled    = false;
    G4double  fAngle;              // scattering angle, 0 to 180 degrees
    G4double  fSolidAngle;         // of the detector
    G4double  fResolution;         // FWHM of the detector, in energy
    G4double  fTilt;               // of the sample, beam to surface normal
    G4bool    fTiltSet = false;    // whether /strata/rbs/tilt is in use
    G4double  fBeamAngle = 0.;     // what the gun is set to
    G4bool    fScreening  = true;  // apply Andersen's correction
    Geometry  fGeometry   = kIBM;
    G4double  fResolutionSlope = 0.;
    G4bool    fStraggling = true;  // carry Bohr straggling along the exit path
    G4bool    fIsotopes   = true;  // each isotope at its own mass
    const G4Material* fDeadMaterial = nullptr;
    G4double  fDeadThickness = 0.;

    // Set by UpdateGeometry
    G4bool    fGeometryStale = true;
    G4ThreeVector fDetectorDir;    // unit vector towards the detector
    G4double  fPathFactor;         // exit path per unit of depth
    G4bool    fBackscatter;        // the detector is on the entrance side

    // Index of the partial spectrum of an element in a layer, created on first use
    G4int PartialIndex(G4int aLayer, const G4Element* aElement);

    // Layer holding position aX, or -1 outside the target
    G4int LayerAt(G4double aX) const;

    // Loaded cross-section tables
    std::vector<RBSCrossSection> fTables;

    // Partial spectra of this run, in order of first registration
    std::vector<Partial> fPartials;
    mutable std::mutex fPartialMutex;

    // Step-width statistics summed over the workers of a run
    std::mutex fStatsMutex;
    long      fStepsSeen = 0;
    long      fStepsWide = 0;
    long      fTabled = 0;
    long      fAboveTable = 0;
    G4double  fStepLengthSum = 0.;
    G4double  fWidthSum = 0.;
};

#endif
