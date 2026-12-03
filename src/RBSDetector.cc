//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/src/RBSDetector.cc
/// \brief Rutherford backscattering spectrometry by forced detection.

#include "RBSDetector.hh"

#include "DetectorConstruction.hh"
#include "HistoManager.hh"
#include "RBSMessenger.hh"

#include "G4AnalysisManager.hh"
#include "G4EmCalculator.hh"
#include "G4Element.hh"
#include "G4Isotope.hh"
#include "G4Material.hh"
#include "G4NistManager.hh"
#include "G4ParticleDefinition.hh"
#include "G4PhysicalConstants.hh"
#include "G4Step.hh"
#include "G4SystemOfUnits.hh"
#include "G4Track.hh"
#include "G4UnitsTable.hh"
#include "Randomize.hh"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <vector>

//==============================================================================
namespace {

/// e^2/(4 pi eps0) in Geant4 units
const G4double kCoulomb = classic_electr_radius*electron_mass_c2;

/// Exit-path sub-steps: this many overall, at least kMinLayerSteps per layer
constexpr G4int kExitSteps = 20;
constexpr G4int kMinLayerSteps = 2;

/// A step spreading over more than this fraction of the FWHM is too long
constexpr G4double kWideStep = 0.5;

/// Steps closer to the detector than this fraction of its angle are not scored
constexpr G4double kMinAngleFraction = 0.5;

/// What one worker's steps saw during the current run
struct StepStats {
    long n = 0;
    long wide = 0;
    G4double dx = 0.;
    G4double width = 0.;
};
G4ThreadLocal StepStats* tStats = nullptr;

/// G4BestUnit pads short unit symbols to a fixed width; text wants them bare
G4String Trimmed(const G4BestUnit& aValue) {
    std::ostringstream os;
    os << aValue;
    std::string text = os.str();
    while (!text.empty() && text.back() == ' ') text.pop_back();
    return text;
}

StepStats& Stats() {
    if (tStats == nullptr) tStats = new StepStats();
    return *tStats;
}

/// Total stopping power of one material and projectile on a log grid
constexpr G4double kTableEmin = 1.*keV;
constexpr G4double kTableEmax = 10.*GeV;
constexpr G4int kTablePerDecade = 50;

struct StoppingTable {
    const G4Material* material = nullptr;
    const G4ParticleDefinition* projectile = nullptr;
    std::vector<G4double> dedx;
};
G4ThreadLocal std::vector<StoppingTable>* tTables = nullptr;
G4ThreadLocal G4EmCalculator* tCalc = nullptr;

G4EmCalculator& Calculator() {
    if (tCalc == nullptr) tCalc = new G4EmCalculator();
    return *tCalc;
}

/// Drops this thread's tables, as physics or materials may have changed
void ClearStoppingTables() {
    if (tTables != nullptr) tTables->clear();
}

const StoppingTable& Table(const G4ParticleDefinition* aProjectile, const G4Material* aMaterial) {
    if (tTables == nullptr) tTables = new std::vector<StoppingTable>();
    for (const StoppingTable& t : *tTables)
        if (t.material == aMaterial && t.projectile == aProjectile) return t;
    StoppingTable t;
    t.material = aMaterial;
    t.projectile = aProjectile;
    const G4int n = G4int(std::lround(kTablePerDecade*std::log10(kTableEmax/kTableEmin))) + 1;
    t.dedx.resize(n);
    for (G4int i = 0; i < n; ++i) {
        const G4double e = kTableEmin*std::pow(10., G4double(i)/kTablePerDecade);
        t.dedx[i] = Calculator().ComputeTotalDEDX(e, aProjectile, aMaterial);
    }
    tTables->push_back(std::move(t));
    return tTables->back();
}

/// Total stopping power, tabulated inside the table range
G4double TotalDEDX(G4double aEnergy, const G4ParticleDefinition* aProjectile,
                   const G4Material* aMaterial) {
    if (aEnergy < kTableEmin || aEnergy >= kTableEmax)
        return Calculator().ComputeTotalDEDX(aEnergy, aProjectile, aMaterial);
    const StoppingTable& t = Table(aProjectile, aMaterial);
    const G4double u = kTablePerDecade*std::log10(aEnergy/kTableEmin);
    const std::size_t i = std::min(std::size_t(u), t.dedx.size() - 2);
    const G4double f = u - G4double(i);
    const G4double s0 = t.dedx[i], s1 = t.dedx[i + 1];
    if (s0 > 0. && s1 > 0.) return s0*std::pow(s1/s0, f);
    return s0 + f*(s1 - s0);
}

}  // namespace

//==============================================================================

RBSDetector::RBSDetector(DetectorConstruction* detector)
        : fDetector(detector),
          fAngle(165.*deg),
          fSolidAngle(1e-3*steradian),   // 1 msr, a common detector
          fResolution(15.*keV),
          fTilt(0.) {
    fMessenger = new RBSMessenger(this);
    UpdateGeometry();
}

//==============================================================================

RBSDetector::~RBSDetector() {
    delete fMessenger;
}

//==============================================================================

void RBSDetector::BeginOfRun() {
    UpdateGeometry();
    std::lock_guard<std::mutex> lock(fStatsMutex);
    fStepsSeen = 0;
    fStepsWide = 0;
    fStepLengthSum = 0.;
    fWidthSum = 0.;
}

void RBSDetector::BeginOfRunWorker() {
    Stats() = StepStats();
    ClearStoppingTables();
}

void RBSDetector::EndOfRunWorker() {
    const StepStats& s = Stats();
    std::lock_guard<std::mutex> lock(fStatsMutex);
    fStepsSeen += s.n;
    fStepsWide += s.wide;
    fStepLengthSum += s.dx;
    fWidthSum += s.width;
}

// Warns when steps are too long for the detector resolution
void RBSDetector::EndOfRunMaster() {
    if (!fEnabled || fStepsSeen == 0) return;
    const G4double wideFraction = G4double(fStepsWide)/G4double(fStepsSeen);
    if (wideFraction < 0.1) return;
    const G4double meanDx = fStepLengthSum/fStepsSeen;
    const G4double meanWidth = fWidthSum/fStepsSeen;
    const G4double fwhm = (fResolution > 0.) ? fResolution : 1.*keV;
    const G4double advised = (meanWidth > 0.) ? meanDx*kWideStep*fwhm/meanWidth : meanDx;
    G4ExceptionDescription ed;
    ed << G4int(100.*wideFraction + 0.5) << "% of the steps that fed the RBS spectrum "
       << "spread over more than half the detector resolution (mean step "
       << Trimmed(G4BestUnit(meanDx, "Length")) << ", mean spread "
       << Trimmed(G4BestUnit(meanWidth, "Energy")) << ").  Each step is scored at its "
       << "midpoint, so edges and thin layers are blurred by up to that spread; "
       << "/strata/stepMax " << Trimmed(G4BestUnit(advised, "Length"))
       << " or less keeps the blur below half the resolution.";
    G4Exception("RBSDetector::EndOfRunMaster", "Strata_RBS_0001", JustWarning, ed);
}

//==============================================================================

G4double RBSDetector::KinematicFactor(G4double aM1, G4double aM2,
                                      G4double aTheta) {
    // K = [ (sqrt(M2^2 - M1^2 sin^2 t) + M1 cos t) / (M1 + M2) ]^2
    const G4double s = aM1*std::sin(aTheta);
    const G4double under = aM2*aM2 - s*s;
    // A projectile heavier than the target cannot come back: beyond
    // asin(M2/M1) there is no solution at all
    if (under < 0.) return 0.;
    const G4double k = (std::sqrt(under) + aM1*std::cos(aTheta))/(aM1 + aM2);
    return (k > 0.) ? k*k : 0.;
}

//==============================================================================

G4double RBSDetector::CmAngle(G4double aM1, G4double aM2, G4double aTheta) {
    const G4double r = aM1/aM2;
    const G4double s = r*std::sin(aTheta);
    if (s > 1. || s < -1.) return -1.;
    // A projectile heavier than the target scatters only into a forward
    // cone, so there is no solution behind 90 degrees
    if (std::cos(aTheta) < 0. && r >= 1.) return -1.;
    return aTheta + std::asin(s);
}

G4double RBSDetector::RutherfordCrossSection(G4double aZ1, G4double aM1,
                                             G4double aZ2, G4double aM2,
                                             G4double aE, G4double aTheta) {
    if (aE <= 0.) return 0.;

    // Through the centre of mass rather than through the closed laboratory form
    const G4double thetaCm = CmAngle(aM1, aM2, aTheta);
    if (thetaCm < 0.) return 0.;

    const G4double half = std::sin(0.5*thetaCm);
    if (half <= 0.) return 0.;

    const G4double eCm = aE*aM2/(aM1 + aM2);
    const G4double a = aZ1*aZ2*kCoulomb/(4.*eCm);
    const G4double sigmaCm = a*a/(half*half*half*half);

    // dOmega_cm / dOmega_lab
    const G4double r = aM1/aM2;
    const G4double c = std::cos(thetaCm);
    const G4double den = std::abs(1. + r*c);
    if (den < 1e-12) return 0.;
    const G4double jacobian = std::pow(1. + r*r + 2.*r*c, 1.5)/den;

    return sigmaCm*jacobian;
}

//==============================================================================

G4double RBSDetector::AndersenScreening(G4double aZ1, G4double aM1,
                                        G4double aZ2, G4double aM2,
                                        G4double aE, G4double aTheta) {
    if (aE <= 0.) return 1.;

    // Andersen et al., Phys. Rev. A 21 (1980) 1891.  V1 is an increment to
    // the centre-of-mass energy standing for the screened potential.
    const G4double V1 = 0.04873*keV*aZ1*aZ2
                        *std::sqrt(std::pow(aZ1, 2./3.) + std::pow(aZ2, 2./3.));
    const G4double eCm = aE*aM2/(aM1 + aM2);
    if (eCm <= 0.) return 1.;

    const G4double thetaCm = CmAngle(aM1, aM2, aTheta);
    if (thetaCm < 0.) return 1.;

    const G4double half = std::sin(thetaCm/2.);
    if (std::abs(half) < 1e-12) return 1.;

    const G4double num = 1. + 0.5*V1/eCm;
    const G4double d   = V1/(2.*eCm*half);
    const G4double den = 1. + V1/eCm + d*d;
    return num*num/(den*den);
}

//==============================================================================

G4double RBSDetector::BohrVariance(G4double aZ1, G4double aElectrons, G4double aPath) {
    // Omega_B^2 = 4 pi Z1^2 e^4 n_e x, e^2 standing for e^2/(4 pi eps0)
    return 4.*pi*aZ1*aZ1*kCoulomb*kCoulomb*aElectrons*aPath;
}

G4ThreeVector RBSDetector::DetectorDirection(G4double aBeamAngle, G4double aTheta,
                                             Geometry aGeometry) {
    if (aGeometry == kCornell) {
        // Turned out of the plane of beam and normal
        const G4ThreeVector beam(std::cos(aBeamAngle), std::sin(aBeamAngle), 0.);
        return (beam*std::cos(aTheta) + G4ThreeVector(0., 0., 1.)*std::sin(aTheta)).unit();
    }
    // Turned within the plane of beam and normal
    return G4ThreeVector(std::cos(aBeamAngle + aTheta), std::sin(aBeamAngle + aTheta), 0.);
}

void RBSDetector::UpdateGeometry() {
    fDetectorDir = DetectorDirection(EffectiveTilt(), fAngle, fGeometry);
    // Towards -x the particle leaves by the face the beam came in by
    fBackscatter = (fDetectorDir.x() < 0.);
    const G4double cosExit = std::abs(fDetectorDir.x());
    fPathFactor = (cosExit > 1e-6) ? 1./cosExit : 0.;
    fGeometryStale = false;
}

G4bool RBSDetector::SetDeadLayer(const G4String& material, G4double thickness) {
    if (material.empty() || thickness <= 0.) {
        fDeadMaterial = nullptr;
        fDeadThickness = 0.;
        return true;
    }
    const G4Material* mat = G4NistManager::Instance()->FindOrBuildMaterial(material);
    if (mat == nullptr) return false;
    fDeadMaterial = mat;
    fDeadThickness = thickness;
    return true;
}

//==============================================================================

void RBSDetector::Traverse(const G4Material* aMaterial, G4double aPath, G4int aSteps,
                           G4double aZ1, const G4ParticleDefinition* aProjectile,
                           G4double& aEnergy, G4double& aVariance) const {
    if (aPath <= 0. || aEnergy <= 0.) return;

    const G4int n = std::max(kMinLayerSteps, aSteps);
    const G4double ds = aPath/n;
    const G4double electrons = aMaterial->GetTotNbOfElectPerVolume();
    G4double s0 = TotalDEDX(aEnergy, aProjectile, aMaterial);
    for (G4int i = 0; i < n; ++i) {
        // Midpoint rule on the stopping power
        const G4double sMid = TotalDEDX(std::max(aEnergy - 0.5*s0*ds, 0.), aProjectile, aMaterial);
        const G4double e = aEnergy - sMid*ds;
        if (e <= 0.) { aEnergy = 0.; return; }
        const G4double s1 = TotalDEDX(e, aProjectile, aMaterial);
        if (fStraggling) {
            // A spread carried into slower stopping widens with it (Tschalar)
            if (s0 > 0.) aVariance *= (s1/s0)*(s1/s0);
            aVariance += BohrVariance(aZ1, electrons, ds);
        }
        aEnergy = e;
        s0 = s1;
    }
}

G4bool RBSDetector::ExitPath(G4double aDepth, G4double aEnergy,
                             const G4ParticleDefinition* aProjectile,
                             G4double& aLoss, G4double& aVariance) const {
    aLoss = 0.;
    aVariance = 0.;
    if (fPathFactor <= 0. || aProjectile == nullptr) return false;
    const G4double z1 = aProjectile->GetPDGCharge()/eplus;
    const G4int nLayers = fDetector->GetLayerNumber();
    const G4double x0 = fDetector->GetLayerXmin(0) + aDepth;

    // The layers between the scattering point and the face the detector looks at
    const G4double front = fDetector->GetLayerXmin(0);
    const G4double back = fDetector->GetLayerXmax(nLayers - 1);
    const G4double total = (fBackscatter ? x0 - front : back - x0)*fPathFactor;
    G4double e = aEnergy;
    for (G4int k = 0; k < nLayers && e > 0.; ++k) {
        const G4int n = fBackscatter ? nLayers - 1 - k : k;
        const G4double lo = fDetector->GetLayerXmin(n);
        const G4double hi = fDetector->GetLayerXmax(n);
        G4double crossed = 0.;
        if (fBackscatter && lo < x0) crossed = std::min(hi, x0) - lo;
        if (!fBackscatter && hi > x0) crossed = hi - std::max(lo, x0);
        if (crossed <= 0.) continue;
        const G4double path = crossed*fPathFactor;
        const G4int steps = (total > 0.) ? G4int(std::ceil(kExitSteps*path/total)) : 1;
        Traverse(fDetector->GetLayerMaterial(n), path, steps, z1, aProjectile, e, aVariance);
    }
    // The detector's own window, crossed head on
    if (e > 0. && fDeadMaterial != nullptr)
        Traverse(fDeadMaterial, fDeadThickness, kMinLayerSteps, z1, aProjectile, e, aVariance);
    if (e <= 0.) return false;
    aLoss = aEnergy - e;
    return true;
}

//==============================================================================

void RBSDetector::AccumulateStep(const G4Step* step) {
    if (!fEnabled) return;
    if (fGeometryStale) UpdateGeometry();
    if (fPathFactor <= 0.) return;

    const G4Track* track = step->GetTrack();
    // Only the projectile: a recoil or a secondary is not what an RBS
    // detector is counting
    if (track->GetTrackID() != 1) return;

    const G4StepPoint* pre = step->GetPreStepPoint();
    const G4StepPoint* post = step->GetPostStepPoint();
    const G4Material* mat = pre->GetMaterial();
    if (mat == nullptr) return;
    const G4double dx = step->GetStepLength();
    if (dx <= 0.) return;

    // Mid-step energy and position: the step is short enough that the
    // average is a better estimate than either end
    const G4double ePre = pre->GetKineticEnergy();
    const G4double e = 0.5*(ePre + post->GetKineticEnergy());
    if (e <= 0.) return;

    const G4ParticleDefinition* proj = track->GetDefinition();
    const G4double z1 = proj->GetPDGCharge()/eplus;
    const G4double m1 = proj->GetPDGMass()/amu_c2;
    if (z1 <= 0.) return;

    const G4double xFront = fDetector->GetLayerXmin(0);
    const G4double depth = 0.5*(pre->GetPosition().x() + post->GetPosition().x()) - xFront;
    if (depth < 0.) return;

    // The angle between where the projectile is going and the detector
    const G4double cosTheta = std::max(-1., std::min(1., pre->GetMomentumDirection().dot(fDetectorDir)));
    const G4double theta = std::acos(cosTheta);
    if (theta <= 0. || theta < kMinAngleFraction*fAngle) return;

    // How wide in detected energy this step's contribution really is
    const G4double dEin = std::abs(ePre - post->GetKineticEnergy());
    const G4double dDepth = std::abs(post->GetPosition().x() - pre->GetPosition().x());
    const G4double exitSpread = TotalDEDX(e, proj, mat)*dDepth*fPathFactor;

    auto* analysisManager = G4AnalysisManager::Instance();
    const G4ElementVector* elements = mat->GetElementVector();
    const G4double* nAtoms = mat->GetVecNbOfAtomsPerVolume();
    G4double widest = 0.;

    for (std::size_t j = 0; j < mat->GetNumberOfElements(); ++j) {
        const G4Element* el = (*elements)[j];
        const G4double z2 = el->GetZ();

        // The targets this element stands for: its isotopes, or one mean mass
        std::vector<G4double> mass, density;
        const std::size_t nIso = el->GetNumberOfIsotopes();
        if (fIsotopes && nIso > 0) {
            const G4double* abundance = el->GetRelativeAbundanceVector();
            for (std::size_t i = 0; i < nIso; ++i) {
                if (abundance[i] <= 0.) continue;
                mass.push_back(el->GetIsotope(i)->GetA()/(g/mole));
                density.push_back(nAtoms[j]*abundance[i]);
            }
        } else {
            mass.push_back(el->GetA()/(g/mole));
            density.push_back(nAtoms[j]);
        }

        // Exit loss at the extreme kinematic factors, interpolated for the other isotopes
        G4double kLo = 1., kHi = 0.;
        for (G4double m2 : mass) {
            const G4double k = KinematicFactor(m1, m2, theta);
            if (k <= 0.) continue;
            kLo = std::min(kLo, k);
            kHi = std::max(kHi, k);
        }
        if (kHi <= 0.) continue;        // too light to send it back
        G4double lossLo, varLo, lossHi, varHi;
        if (!ExitPath(depth, kHi*e, proj, lossHi, varHi)) continue;
        if (kHi - kLo > 1e-9*kHi) {
            if (!ExitPath(depth, kLo*e, proj, lossLo, varLo)) { lossLo = lossHi; varLo = varHi; kLo = kHi; }
        } else {
            lossLo = lossHi; varLo = varHi; kLo = kHi;
        }

        for (std::size_t i = 0; i < mass.size(); ++i) {
            const G4double k = KinematicFactor(m1, mass[i], theta);
            if (k <= 0.) continue;
            G4double sigma = RutherfordCrossSection(z1, m1, z2, mass[i], e, theta);
            if (fScreening) sigma *= AndersenScreening(z1, m1, z2, mass[i], e, theta);
            if (sigma <= 0.) continue;

            // What reaches the detector, per incident ion
            const G4double yield = density[i]*dx*sigma*fSolidAngle;
            if (yield <= 0.) continue;

            // Detected energy: K times the energy at the step, less the exit loss
            const G4double f = (kHi > kLo) ? (k - kLo)/(kHi - kLo) : 1.;
            const G4double loss = lossLo + f*(lossHi - lossLo);
            const G4double var = varLo + f*(varHi - varLo);
            G4double eDetected = k*e - loss;
            if (eDetected <= 0.) continue;

            // Straggling on the way out and the detector's own resolution
            const G4double fwhm = fResolution + fResolutionSlope*eDetected;
            const G4double sigmaDet = (fwhm > 0.) ? fwhm/2.35482 : 0.;
            const G4double spread = std::sqrt(var + sigmaDet*sigmaDet);
            if (spread > 0.) eDetected += G4RandGauss::shoot(0., spread);
            if (eDetected <= 0.) continue;

            analysisManager->FillH1(kStrataH1RBS, eDetected, yield);
            widest = std::max(widest, k*dEin + exitSpread);
        }
    }

    if (widest > 0.) {
        StepStats& st = Stats();
        ++st.n;
        st.dx += dx;
        st.width += widest;
        const G4double fwhm = (fResolution > 0.) ? fResolution : 1.*keV;
        if (widest > kWideStep*fwhm) ++st.wide;
    }
}
