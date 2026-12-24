//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/src/RBSDetector.cc
/// \brief Rutherford backscattering spectrometry by forced detection.

#include "rbs/RBSDetector.hh"

#include "channeling/ChannelingModel.hh"

#include "geometry/DetectorConstruction.hh"
#include "analysis/HistoManager.hh"
#include "rbs/RBSMessenger.hh"
#include "run/StrataPaths.hh"
#include "run/StrataResults.hh"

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
#include "G4VTouchable.hh"
#include "G4UnitsTable.hh"
#include "Randomize.hh"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

//==============================================================================
namespace {

/// e^2/(4 pi eps0) in Geant4 units
const G4double kCoulomb = classic_electr_radius*electron_mass_c2;

/// Exit-path sub-steps: this many overall, at least kMinLayerSteps per layer
constexpr G4int kExitSteps = 20;
constexpr G4int kMinLayerSteps = 2;

/// An exit sub-step loses at most this fraction of the energy
constexpr G4double kMaxLossFraction = 0.2;

/// Below this energy the ion counts as stopped on its way out
constexpr G4double kStopEnergy = 1.*keV;

/// A step spreading over more than this fraction of the FWHM is too long
constexpr G4double kWideStep = 0.5;

/// Steps closer to the detector than this fraction of its angle are not scored
constexpr G4double kMinAngleFraction = 0.5;

/// What one worker's steps saw during the current run
struct StepStats {
    long n = 0;
    long wide = 0;
    long tabled = 0;       // scatterings a table covered
    long aboveTable = 0;   // scatterings above a table's top energy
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

/// One thread's sums for one partial spectrum
struct PartialBins {
    std::vector<G4double> w, w2;
    G4double entries = 0.;
};
G4ThreadLocal std::vector<PartialBins>* tPartials = nullptr;
G4ThreadLocal std::map<std::pair<G4int, G4int>, G4int>* tPartialIndex = nullptr;

/// How h1[80] maps an energy onto its axis: fcn(E/unit)
struct Binning {
    G4bool ready = false;
    G4double unit = 1.;
    G4int fcn = 0;   // 0 none, 1 log10, 2 log, 3 exp
};
G4ThreadLocal Binning* tBinning = nullptr;

/// Bin of h1[80] an energy falls in on this thread, or -1 outside the axis
G4int RBSBin(G4double aEnergy) {
    auto* am = G4AnalysisManager::Instance();
    auto* h = am->GetH1(kStrataH1RBS, false);
    if (h == nullptr) return -1;
    if (tBinning == nullptr) tBinning = new Binning();
    Binning& b = *tBinning;
    if (!b.ready) {
        b.unit = am->GetH1Unit(kStrataH1RBS);
        if (b.unit <= 0.) b.unit = 1.;
        const G4String title = am->GetH1XAxisTitle(kStrataH1RBS);
        b.fcn = (title.find("log10(") != std::string::npos) ? 1
              : (title.find("log(") != std::string::npos) ? 2
              : (title.find("exp(") != std::string::npos) ? 3 : 0;
        b.ready = true;
    }
    G4double x = aEnergy/b.unit;
    if (b.fcn == 1 || b.fcn == 2) {
        if (x <= 0.) return -1;
        x = (b.fcn == 1) ? std::log10(x) : std::log(x);
    } else if (b.fcn == 3) {
        x = std::exp(x);
    }
    auto index = h->axis().bins();
    if (!h->axis().coord_to_absolute_index(x, index)) return -1;
    if (index == 0 || index > h->axis().bins()) return -1;
    return G4int(index) - 1;
}

/// Adds one weighted entry to a partial spectrum of this thread
void AddToPartial(G4int aIndex, G4int aBin, G4double aWeight) {
    auto* h = G4AnalysisManager::Instance()->GetH1(kStrataH1RBS, false);
    if (h == nullptr || aIndex < 0 || aBin < 0) return;
    if (tPartials == nullptr) tPartials = new std::vector<PartialBins>();
    if (G4int(tPartials->size()) <= aIndex) tPartials->resize(aIndex + 1);
    PartialBins& p = (*tPartials)[aIndex];
    const std::size_t bins = h->axis().bins();
    if (p.w.size() != bins) {
        p.w.assign(bins, 0.);
        p.w2.assign(bins, 0.);
    }
    p.w[aBin] += aWeight;
    p.w2[aBin] += aWeight*aWeight;
    p.entries += 1.;
}

/// The RBS detector the live hook publishes for
std::atomic<const RBSDetector*> gRBS{nullptr};

void PublishHook(int aSlot, long aEvents) {
    if (const RBSDetector* rbs = gRBS.load()) rbs->PublishPartials(aSlot, aEvents);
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
    gRBS.store(this);
    StrataSetLiveHook(&PublishHook);
}

//==============================================================================

RBSDetector::~RBSDetector() {
    const RBSDetector* self = this;
    gRBS.compare_exchange_strong(self, nullptr);
    delete fMessenger;
}

//==============================================================================

void RBSDetector::BeginOfRun() {
    UpdateGeometry();
    for (const RBSCrossSection& t : fTables) {
        if (!fEnabled || std::abs(t.GetTheta() - fAngle) <= 2.*deg) continue;
        G4ExceptionDescription ed;
        ed << "The cross-section table for " << t.GetReaction() << " is for "
           << t.GetTheta()/deg << " deg and the detector is at " << fAngle/deg
           << " deg; its ratio to Rutherford is used at the detector angle.";
        G4Exception("RBSDetector::BeginOfRun", "Strata_RBS_0002", JustWarning, ed);
    }
    {
        // Every element of every layer has a partial spectrum, in layer order
        std::lock_guard<std::mutex> lock(fPartialMutex);
        fPartials.clear();
        for (G4int n = 0; fEnabled && n < fDetector->GetLayerNumber(); ++n) {
            const G4Material* mat = fDetector->GetLayerMaterial(n);
            if (mat == nullptr) continue;
            for (const G4Element* el : *mat->GetElementVector())
                fPartials.push_back({n, G4int(el->GetZ()), el->GetSymbol()});
        }
    }
    std::lock_guard<std::mutex> lock(fStatsMutex);
    fStepsSeen = 0;
    fStepsWide = 0;
    fTabled = 0;
    fAboveTable = 0;
    fStepLengthSum = 0.;
    fWidthSum = 0.;
}

void RBSDetector::BeginOfRunWorker() {
    Stats() = StepStats();
    ClearStoppingTables();
    if (tPartials != nullptr) tPartials->clear();
    if (tPartialIndex != nullptr) tPartialIndex->clear();
    if (tBinning != nullptr) tBinning->ready = false;
}

void RBSDetector::EndOfRunWorker() {
    const StepStats& s = Stats();
    std::lock_guard<std::mutex> lock(fStatsMutex);
    fStepsSeen += s.n;
    fStepsWide += s.wide;
    fTabled += s.tabled;
    fAboveTable += s.aboveTable;
    fStepLengthSum += s.dx;
    fWidthSum += s.width;
}

// Warns when steps are too long for the detector resolution
void RBSDetector::EndOfRunMaster() {
    if (fEnabled && fTabled > 0 && fAboveTable > 0.01*fTabled) {
        G4ExceptionDescription ed;
        ed << G4int(100.*fAboveTable/fTabled + 0.5) << "% of the scatterings a cross-section "
           << "table applies to came above its top energy; Rutherford was used for them.";
        G4Exception("RBSDetector::EndOfRunMaster", "Strata_RBS_0003", JustWarning, ed);
    }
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

G4bool RBSDetector::LoadCrossSection(const G4String& aPath, const G4String& aTarget,
                                     G4String& aError) {
    RBSCrossSection table;
    G4String path;
    if (!StrataResolveDataPath(aPath, path, aError)) return false;
    if (!table.Load(path, aTarget, aError)) return false;
    for (RBSCrossSection& t : fTables)
        if (t.GetZ1() == table.GetZ1() && t.GetA1() == table.GetA1()
            && t.GetZ2() == table.GetZ2() && t.GetA2() == table.GetA2()) {
            t = table;
            return true;
        }
    fTables.push_back(table);
    return true;
}

void RBSDetector::ListCrossSections() const {
    const G4String ibandl = StrataSharedFolder("ibandl");
    G4cout << "RBS: IBANDL tables " << (ibandl.empty() ? G4String("not found") : "in " + ibandl) << G4endl;
    if (fTables.empty()) G4cout << "RBS: no cross-section tables; Rutherford everywhere" << G4endl;
    for (const RBSCrossSection& t : fTables)
        G4cout << "RBS: " << t.GetReaction() << " on " << t.TargetName() << ", "
               << t.GetEmin()/keV << "-" << t.GetEmax()/keV << " keV at "
               << t.GetTheta()/deg << " deg, from " << t.GetPath() << G4endl;
}

G4double RBSDetector::CrossSectionFactor(G4int aZ1, G4int aA1, G4double aM1, G4int aZ2,
                                         G4int aA2, G4double aM2, G4double aEnergy,
                                         G4double aTheta) const {
    for (const RBSCrossSection& t : fTables) {
        if (!t.Matches(aZ1, aA1, aZ2, aA2)) continue;
        StepStats& st = Stats();
        ++st.tabled;
        G4double ratio = 1.;
        if (t.Ratio(aEnergy, ratio)) return ratio;
        if (aEnergy > t.GetEmax()) ++st.aboveTable;
        break;
    }
    return fScreening ? AndersenScreening(aZ1, aM1, aZ2, aM2, aEnergy, aTheta) : 1.;
}

//==============================================================================

G4int RBSDetector::PartialIndex(G4int aLayer, const G4Element* aElement) {
    if (tPartialIndex == nullptr) tPartialIndex = new std::map<std::pair<G4int, G4int>, G4int>();
    const auto key = std::make_pair(aLayer, G4int(aElement->GetZ()));
    const auto found = tPartialIndex->find(key);
    if (found != tPartialIndex->end()) return found->second;

    std::lock_guard<std::mutex> lock(fPartialMutex);
    G4int index = -1;
    for (std::size_t i = 0; i < fPartials.size(); ++i)
        if (fPartials[i].layer == key.first && fPartials[i].z == key.second) index = G4int(i);
    if (index < 0) {
        // An element only a voxel brings in
        fPartials.push_back({aLayer, key.second, aElement->GetSymbol()});
        index = G4int(fPartials.size()) - 1;
    }
    (*tPartialIndex)[key] = index;
    return index;
}

G4int RBSDetector::LayerAt(G4double aX) const {
    for (G4int n = 0; n < fDetector->GetLayerNumber(); ++n)
        if (aX >= fDetector->GetLayerXmin(n) && aX < fDetector->GetLayerXmax(n)) return n;
    return -1;
}

G4int RBSDetector::GetPartialCount() const {
    std::lock_guard<std::mutex> lock(fPartialMutex);
    return G4int(fPartials.size());
}

G4bool RBSDetector::GetPartial(G4int aIndex, Partial& aOut) const {
    std::lock_guard<std::mutex> lock(fPartialMutex);
    if (aIndex < 0 || aIndex >= G4int(fPartials.size())) return false;
    aOut = fPartials[aIndex];
    return true;
}

void RBSDetector::PublishPartials(G4int aSlot, long aEvents) const {
    if (!fEnabled) return;
    auto* am = G4AnalysisManager::Instance();
    auto* h = am->GetH1(kStrataH1RBS, false);
    if (h == nullptr) return;

    const std::size_t bins = h->axis().bins();
    StrataLiveH1 copy;
    copy.centres.resize(bins);
    for (std::size_t i = 0; i < bins; ++i) copy.centres[i] = h->axis().bin_center(G4int(i));
    copy.width = am->GetH1Width(kStrataH1RBS);
    copy.events = aEvents;
    copy.norm = static_cast<int>(StrataH1NormOf(kStrataH1RBS));

    // Every partial is published, empty or not, so all of them can be read
    const G4int n = GetPartialCount();
    for (G4int k = 0; k < n; ++k) {
        copy.heights.assign(bins, 0.);
        copy.errors.assign(bins, 0.);
        copy.entries = 0.;
        if (tPartials != nullptr && k < G4int(tPartials->size())) {
            const PartialBins& p = (*tPartials)[k];
            for (std::size_t i = 0; i < p.w.size() && i < bins; ++i) {
                copy.heights[i] = p.w[i];
                copy.errors[i] = std::sqrt(p.w2[i]);
            }
            copy.entries = p.entries;
        }
        StrataResultStore::Instance().PublishH1(aSlot, kStrataRBSPartialBase + k, copy);
    }
}

G4bool RBSDetector::HasSpectrum() {
    return G4AnalysisManager::Instance()->GetH1(kStrataH1RBS, false) != nullptr;
}

G4bool RBSDetector::WritePartials(const G4String& aPath) const {
    auto* am = G4AnalysisManager::Instance();
    auto* h = am->GetH1(kStrataH1RBS, false);
    const G4int n = GetPartialCount();
    if (!fEnabled || h == nullptr || n == 0) return false;

    const G4int bins = G4int(h->axis().bins());
    std::vector<std::vector<G4double>> columns(n, std::vector<G4double>(bins, 0.));
    std::vector<G4double> centres(bins), total(bins, 0.);
    for (G4int k = 0; k < n; ++k) {
        StrataResultStore::Instance().ReadH1(kStrataRBSPartialBase + k, centres.data(),
                                             columns[k].data(), nullptr, bins, nullptr);
        for (G4int i = 0; i < bins; ++i) total[i] += columns[k][i];
    }

    std::ofstream out(aPath, std::ios::out);
    if (!out) return false;
    const G4bool logX = StrataH1IsLogX(kStrataH1RBS);
    out << "# RBS spectrum by layer and element, " << StrataH1YLabel(kStrataH1RBS) << "\n";
    out << "# energy[" << StrataH1XUnitSymbol(kStrataH1RBS) << "] total";
    for (G4int k = 0; k < n; ++k) {
        Partial p;
        if (GetPartial(k, p)) out << " L" << p.layer << ":" << p.element;
    }
    out << "\n";
    out.precision(10);
    for (G4int i = 0; i < bins; ++i) {
        const G4double x = h->axis().bin_center(i);
        out << (logX ? std::pow(10., x) : x) << " " << total[i];
        for (G4int k = 0; k < n; ++k) out << " " << columns[k][i];
        out << "\n";
    }
    return bool(out);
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

    const G4double nominal = aPath/std::max(kMinLayerSteps, aSteps);
    const G4double electrons = aMaterial->GetTotNbOfElectPerVolume();
    G4double s0 = TotalDEDX(aEnergy, aProjectile, aMaterial);
    G4double left = aPath;
    while (left > 0.) {
        if (aEnergy < kStopEnergy) { aEnergy = 0.; return; }
        // Shorter sub-steps where the ion slows down fast, so none overshoots its range
        G4double ds = std::min(nominal, left);
        if (s0 > 0.) ds = std::min(ds, kMaxLossFraction*aEnergy/s0);
        // Midpoint rule on the stopping power
        const G4double sMid = TotalDEDX(aEnergy - 0.5*s0*ds, aProjectile, aMaterial);
        const G4double e = aEnergy - sMid*ds;
        if (e < kStopEnergy) { aEnergy = 0.; return; }
        const G4double s1 = TotalDEDX(e, aProjectile, aMaterial);
        if (fStraggling) {
            // A spread carried into slower stopping widens with it (Tschalar)
            if (s0 > 0.) aVariance *= (s1/s0)*(s1/s0);
            aVariance += BohrVariance(aZ1, electrons, ds);
        }
        aEnergy = e;
        s0 = s1;
        left -= ds;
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
    const G4int iz1 = G4int(std::lround(z1));
    const G4int a1 = proj->GetBaryonNumber();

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
    // The world around and beside the target scatters nothing
    if (pre->GetTouchableHandle()->GetHistoryDepth() == 0) return;
    const G4int layer = LayerAt(0.5*(pre->GetPosition().x() + post->GetPosition().x()));
    if (layer < 0) return;
    const G4ElementVector* elements = mat->GetElementVector();
    const G4double* nAtoms = mat->GetVecNbOfAtomsPerVolume();
    G4double widest = 0.;

    for (std::size_t j = 0; j < mat->GetNumberOfElements(); ++j) {
        const G4Element* el = (*elements)[j];
        const G4double z2 = el->GetZ();
        const G4int iz2 = G4int(std::lround(z2));
        const G4int part = PartialIndex(layer, el);
        // In a crystal, collisions happen as often as the nuclear density where the ion went
        const G4double channeled = CurrentChannelingStep().Weight(track, track->GetCurrentStepNumber(), iz2);
        if (channeled < 1e-9) continue;

        // The targets this element stands for: its isotopes, or one mean mass
        std::vector<G4double> mass, density, factor;
        const std::size_t nIso = el->GetNumberOfIsotopes();
        const G4double* abundance = el->GetRelativeAbundanceVector();
        if (fIsotopes && nIso > 0) {
            for (std::size_t i = 0; i < nIso; ++i) {
                if (abundance[i] <= 0.) continue;
                const G4Isotope* iso = el->GetIsotope(i);
                mass.push_back(iso->GetA()/(g/mole));
                density.push_back(nAtoms[j]*abundance[i]);
                factor.push_back(CrossSectionFactor(iz1, a1, m1, iz2, iso->GetN(), mass.back(), e, theta));
            }
        } else {
            mass.push_back(el->GetA()/(g/mole));
            density.push_back(nAtoms[j]);
            // Mean mass: the isotopes' factors, weighted by abundance
            G4double f = 0.;
            for (std::size_t i = 0; i < nIso; ++i)
                f += abundance[i]*CrossSectionFactor(iz1, a1, m1, iz2, el->GetIsotope(i)->GetN(),
                                                     el->GetIsotope(i)->GetA()/(g/mole), e, theta);
            if (nIso == 0) f = CrossSectionFactor(iz1, a1, m1, iz2, 0, mass.back(), e, theta);
            factor.push_back(f);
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
            const G4double sigma = RutherfordCrossSection(z1, m1, z2, mass[i], e, theta)*factor[i];
            if (sigma <= 0.) continue;

            // What reaches the detector, per incident ion
            const G4double yield = channeled*density[i]*dx*sigma*fSolidAngle;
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
            AddToPartial(part, RBSBin(eDetected), yield);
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
