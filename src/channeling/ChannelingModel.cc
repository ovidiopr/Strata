//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/src/ChannelingModel.cc
/// \brief Light ions near a crystal axis, followed in the continuum potential
/// of the atomic strings (Lindhard): transverse motion in the field, electronic
/// stopping and scattering at the local electron density, nuclear scattering at
/// the local nuclear density. Further from the axis Geant4 takes over again.

#include "channeling/ChannelingModel.hh"

#include "analysis/DamageCalculator.hh"
#include "channeling/CrystalAxis.hh"
#include "channeling/CrystalStructure.hh"
#include "geometry/DetectorConstruction.hh"
#include "physics/StepMax.hh"

#include "G4AutoLock.hh"
#include "G4EmCalculator.hh"
#include "G4Event.hh"
#include "G4EventManager.hh"
#include "G4FastStep.hh"
#include "G4FastTrack.hh"
#include "G4GeometryTolerance.hh"
#include "G4Material.hh"
#include "G4NistManager.hh"
#include "G4ParticleDefinition.hh"
#include "G4PhysicalConstants.hh"
#include "G4Poisson.hh"
#include "G4ProcessTable.hh"
#include "G4SystemOfUnits.hh"
#include "G4Track.hh"
#include "Randomize.hh"

#include <cmath>
#include <tuple>

//==============================================================================
namespace {

/// Ions slower than this per nucleon are left to Geant4: the continuum picture fails
constexpr G4double kMinEnergyPerNucleon = 50.*keV;
/// A point closer than this to a face of the layer is left to Geant4, which crosses it
constexpr G4double kGap = 1e-3*nm;
/// Less room than this ahead, and Geant4 takes the ion to the face
constexpr G4double kMinRoom = 1e-2*nm;
/// Longest segment of track handed back to Geant4 at once
constexpr G4double kMaxSegment = 10.*nm;
/// Longest sub-step, and the fraction of the thermal amplitude crossed in one
constexpr G4double kMaxSubstep = 1.*nm;
constexpr G4double kAmplitudeFraction = 0.5;
/// Large-angle nuclear collisions are sampled above this fraction of Lindhard's angle
constexpr G4double kHardFraction = 0.1;
/// Knock-on atoms slower than this are not counted, as in the nuclear collisions of the
/// screened process, which are not sampled below it (its physics cutoff)
constexpr G4double kMinRecoil = 10.*eV;
/// Below this the ion has stopped
constexpr G4double kStopEnergy = 1.*keV;

/// Stopping table range
constexpr G4double kTableEmin = 1.*keV;
constexpr G4double kTableEmax = 10.*GeV;
constexpr G4int kTablePerDecade = 50;

/// Shared continuum models: (layer, Z1, temperature) -> model
G4Mutex gAxisMutex = G4MUTEX_INITIALIZER;
std::map<std::tuple<const void*, G4int, G4int, G4double>, std::shared_ptr<const CrystalAxis>> gAxes;

/// Two unit vectors perpendicular to aDir
void Perpendiculars(const G4ThreeVector& aDir, G4ThreeVector& aU1, G4ThreeVector& aU2) {
    aU1 = aDir.orthogonal().unit();
    aU2 = aDir.cross(aU1).unit();
}

/// Elastic kinematic factor in the laboratory, 0 if the angle cannot be reached
G4double Kinematic(G4double aM1, G4double aM2, G4double aTheta) {
    const G4double s = std::sin(aTheta), c = std::cos(aTheta);
    const G4double root = aM2*aM2 - aM1*aM1*s*s;
    if (root < 0.) return 0.;
    const G4double k = (std::sqrt(root) + aM1*c)/(aM1 + aM2);
    return k*k;
}

} // namespace

//==============================================================================

ChannelingStepInfo& CurrentChannelingStep() {
    static G4ThreadLocal ChannelingStepInfo* info = nullptr;
    if (info == nullptr) info = new ChannelingStepInfo();
    return *info;
}

G4double ChannelingStepInfo::Weight(const G4Track* aTrack, G4int aStep, G4int aZ) const {
    if (aTrack != track || aStep != step) return 1.;
    for (const auto& w : weight)
        if (w.first == aZ) return w.second;
    return 1.;
}

//==============================================================================

ChannelingModel::ChannelingModel(const G4String& aName, G4Region* aRegion,
                                 const DetectorConstruction* aDetector, G4int aLayer)
    : G4VFastSimulationModel(aName, aRegion), fDetector(aDetector), fLayer(aLayer) {}

G4bool ChannelingModel::IsApplicable(const G4ParticleDefinition& aParticle) {
    const G4String& name = aParticle.GetParticleName();
    return name == "proton" || name == "deuteron" || name == "triton" || name == "He3" || name == "alpha";
}

std::shared_ptr<const CrystalAxis> ChannelingModel::Axis(const DetectorConstruction* aDetector,
                                                         G4int aLayer, G4int aZ1) {
    G4AutoLock lock(&gAxisMutex);
    // The thermal vibrations follow the temperature, which can change between runs
    const G4double temperature = aDetector->GetTemperature();
    const auto key = std::make_tuple(static_cast<const void*>(aDetector), aLayer, aZ1, temperature);
    auto it = gAxes.find(key);
    if (it != gAxes.end()) return it->second;
    const LayerCrystal& lc = aDetector->GetLayerCrystal(aLayer);
    const CrystalStructure* crystal = CrystalStructure::Find(lc.name);
    std::shared_ptr<const CrystalAxis> axis;
    if (crystal != nullptr) {
        axis = std::make_shared<const CrystalAxis>(*crystal, lc.axis[0], lc.axis[1], lc.axis[2],
                                                   temperature, aZ1);
        if (!axis->IsValid()) {
            G4cout << "Channeling: layer " << aLayer << " " << lc.name << ": " << axis->GetError() << G4endl;
            axis.reset();
        }
    }
    gAxes[key] = axis;
    return axis;
}

//==============================================================================

void ChannelingModel::Frame(G4ThreeVector& aAxis, G4ThreeVector& aE1, G4ThreeVector& aE2) const {
    // Untilted: axis along +x, first transverse vector +y; the tilt turns the axis towards (0, cos, sin) of the azimuth
    const LayerCrystal& lc = fDetector->GetLayerCrystal(fLayer);
    aAxis = G4ThreeVector(1., 0., 0.);
    aE1 = G4ThreeVector(0., 1., 0.);
    aE2 = G4ThreeVector(0., 0., 1.);
    if (lc.tilt != 0.) {
        const G4ThreeVector about(0., -std::sin(lc.azimuth), std::cos(lc.azimuth));
        aAxis.rotate(lc.tilt, about);
        aE1.rotate(lc.tilt, about);
        aE2.rotate(lc.tilt, about);
    }
}

void ChannelingModel::Transverse(const G4ThreeVector& aPosition, const G4ThreeVector& aE1,
                                 const G4ThreeVector& aE2, G4double aOffsetX, G4double aOffsetY,
                                 G4double& aX, G4double& aY) const {
    aX = aPosition.dot(aE1) + aOffsetX;
    aY = aPosition.dot(aE2) + aOffsetY;
}

void ChannelingModel::Offset(const G4Track* aTrack, const CrystalAxis& aAxis, G4double& aX, G4double& aY) {
    const G4Event* event = G4EventManager::GetEventManager()->GetConstCurrentEvent();
    const G4int eventId = event ? event->GetEventID() : -1;
    if (eventId != fOffsetEvent) {
        fOffsets.clear();
        fOffsetEvent = eventId;
    }
    auto it = fOffsets.find(aTrack->GetTrackID());
    if (it == fOffsets.end()) {
        G4double x, y;
        aAxis.CellPoint(G4UniformRand(), G4UniformRand(), x, y);
        it = fOffsets.emplace(aTrack->GetTrackID(), std::make_pair(x, y)).first;
    }
    aX = it->second.first;
    aY = it->second.second;
}

G4bool ChannelingModel::Inside(const G4ThreeVector& aPosition, G4double aMargin) const {
    const G4double half = 0.5*fDetector->GetMultiLayerSizeYZ();
    return aPosition.x() > fDetector->GetLayerXmin(fLayer) + aMargin
        && aPosition.x() < fDetector->GetLayerXmax(fLayer) - aMargin
        && std::abs(aPosition.y()) < half - aMargin && std::abs(aPosition.z()) < half - aMargin;
}

G4double ChannelingModel::DistanceToFaces(const G4ThreeVector& aPosition, const G4ThreeVector& aDir) const {
    const G4double half = 0.5*fDetector->GetMultiLayerSizeYZ();
    const G4double lo[3] = {fDetector->GetLayerXmin(fLayer), -half, -half};
    const G4double hi[3] = {fDetector->GetLayerXmax(fLayer), half, half};
    G4double best = DBL_MAX;
    for (G4int i = 0; i < 3; ++i) {
        if (aDir[i] > 0.) best = std::min(best, (hi[i] - aPosition[i])/aDir[i]);
        else if (aDir[i] < 0.) best = std::min(best, (lo[i] - aPosition[i])/aDir[i]);
    }
    return best;
}

G4double ChannelingModel::ElectronicDEDX(G4double aEnergy, const G4ParticleDefinition* aParticle,
                                         const G4Material* aMaterial) {
    static G4ThreadLocal G4EmCalculator* calculator = nullptr;
    if (calculator == nullptr) calculator = new G4EmCalculator();
    Table* table = nullptr;
    for (Table& t : fTables)
        if (t.particle == aParticle && t.material == aMaterial) { table = &t; break; }
    if (table == nullptr) {
        Table t{aParticle, aMaterial, {}};
        const G4int n = G4int(std::lround(kTablePerDecade*std::log10(kTableEmax/kTableEmin))) + 1;
        t.dedx.resize(n);
        for (G4int i = 0; i < n; ++i)
            t.dedx[i] = calculator->ComputeElectronicDEDX(kTableEmin*std::pow(10., G4double(i)/kTablePerDecade),
                                                          aParticle, aMaterial);
        fTables.push_back(std::move(t));
        table = &fTables.back();
    }
    if (aEnergy <= kTableEmin) return table->dedx.front()*std::sqrt(aEnergy/kTableEmin);
    const G4double u = kTablePerDecade*std::log10(aEnergy/kTableEmin);
    const G4int i = std::min(G4int(u), G4int(table->dedx.size()) - 2);
    const G4double f = u - i;
    return table->dedx[i] + f*(table->dedx[i + 1] - table->dedx[i]);
}

G4double ChannelingModel::Straggled(G4double aMean, G4double aVariance) {
    if (aMean <= 0. || aVariance <= 0.) return std::max(0., aMean);
    return G4RandGamma::shoot(aMean*aMean/aVariance, aMean/aVariance);
}

G4double ChannelingModel::SegmentLength(const G4Track* aTrack) const {
    G4double length = kMaxSegment;
    auto* process = G4ProcessTable::GetProcessTable()->FindProcess("UserMaxStep", aTrack->GetDefinition());
    if (auto* stepMax = dynamic_cast<StepMax*>(process))
        if (stepMax->GetMaxStep() > 0.) length = std::min(length, stepMax->GetMaxStep());
    return length;
}

//==============================================================================

G4bool ChannelingModel::Applies(const G4Track* aTrack, const CrystalAxis& aAxis,
                                const G4ThreeVector& aAxisDir) const {
    const G4double energy = aTrack->GetKineticEnergy();
    const G4int nucleons = std::max(1, aTrack->GetDefinition()->GetBaryonNumber());
    if (energy < kMinEnergyPerNucleon*nucleons) return false;
    // An ion on the face it has just crossed is taken at once: Geant4 would first give
    // it a step of its own, as long as the layer when no step limit is set
    if (!Inside(aTrack->GetPosition(), -G4GeometryTolerance::GetInstance()->GetSurfaceTolerance())) return false;
    if (DistanceToFaces(aTrack->GetPosition(), aTrack->GetMomentumDirection()) - kGap < kMinRoom) return false;
    const G4double cosPsi = std::min(1., std::abs(aTrack->GetMomentumDirection().dot(aAxisDir)));
    return std::acos(cosPsi) < kPsiFactor*aAxis.LindhardAngle(energy);
}

G4bool ChannelingModel::ModelTrigger(const G4FastTrack& aFastTrack) {
    const G4Track* track = aFastTrack.GetPrimaryTrack();
    const G4double z1 = track->GetDefinition()->GetPDGCharge()/eplus;
    if (z1 <= 0.) return false;
    const auto axis = Axis(fDetector, fLayer, G4int(std::lround(z1)));
    if (!axis) return false;
    G4ThreeVector n, e1, e2;
    Frame(n, e1, e2);
    return Applies(track, *axis, n);
}

//==============================================================================

void ChannelingModel::DoIt(const G4FastTrack& aFastTrack, G4FastStep& aFastStep) {
    const G4Track* track = aFastTrack.GetPrimaryTrack();
    const G4ParticleDefinition* particle = track->GetDefinition();
    const G4Material* material = track->GetMaterial();
    const G4int z1 = G4int(std::lround(particle->GetPDGCharge()/eplus));
    const auto axisPtr = Axis(fDetector, fLayer, z1);
    const CrystalAxis& axis = *axisPtr;
    const G4double mass = particle->GetPDGMass();
    const G4int nucleons = std::max(1, particle->GetBaryonNumber());

    G4ThreeVector n, e1, e2;
    Frame(n, e1, e2);
    G4double offX, offY;
    Offset(track, axis, offX, offY);

    // What each element of the crystal needs: atoms per volume, Z, mass and screening
    const std::vector<G4int>& zs = axis.GetElementZ();
    const std::size_t nEl = zs.size();
    std::vector<G4double> density(nEl), mass2(nEl), screening(nEl), rhoN(nEl), weight(nEl, 0.);
    for (std::size_t e = 0; e < nEl; ++e) {
        density[e] = axis.GetElementDensity(G4int(e));
        mass2[e] = G4NistManager::Instance()->GetAtomicMassAmu(zs[e])*amu_c2;
        screening[e] = CrystalAxis::ScreeningLength(z1, zs[e]);
    }
    const G4double electrons = material->GetElectronDensity();
    const G4double uMin = axis.GetSmallestAmplitude();
    // Displaced atoms: a random fraction f of the crystal at each depth
    const G4bool defects = !fDetector->GetLayerCrystal(fLayer).defects.empty();
    const G4double front = fDetector->GetLayerXmin(fLayer);

    G4ThreeVector pos = track->GetPosition();
    G4ThreeVector dir = track->GetMomentumDirection();
    G4double energy = track->GetKineticEnergy();
    G4double time = track->GetGlobalTime();
    const G4double target = SegmentLength(track);
    G4double travelled = 0., deposit = 0., niel = 0.;

    while (travelled < target && energy > kStopEnergy) {
        const G4double psi1 = axis.LindhardAngle(energy);
        const G4double psi = std::acos(std::min(1., std::abs(dir.dot(n))));
        if (travelled > 0. && (psi > kPsiFactor*psi1 || energy < kMinEnergyPerNucleon*nucleons)) break;

        // The sub-step ends at least kGap inside the layer; Geant4 crosses the face
        const G4double room = DistanceToFaces(pos, dir) - kGap;
        if (room < kMinRoom) break;
        const G4double ds = std::min({target - travelled, kMaxSubstep, kAmplitudeFraction*uMin/std::max(psi, psi1),
                                      room});

        const G4double etot = energy + mass;
        const G4double pv = energy*(energy + 2.*mass)/etot;
        const G4double velocity = c_light*std::sqrt(energy*(energy + 2.*mass))/etot;

        // Drift half, kick with the transverse force at the midpoint, drift half
        pos += 0.5*ds*dir;
        G4double x, y, fx, fy;
        Transverse(pos, e1, e2, offX, offY, x, y);
        const G4double displaced = defects ? fDetector->DefectFraction(fLayer, pos.x() - front) : 0.;
        const G4double ordered = 1. - displaced;
        axis.Force(x, y, fx, fy);
        dir = (dir + ordered*(fx*e1 + fy*e2)*(ds/pv)).unit();

        // Electronic stopping: half everywhere, half with the local electron density
        const G4double rhoE = ordered*axis.ElectronDensity(x, y) + displaced;
        const G4double local = kUniformStopping + (1. - kUniformStopping)*rhoE;
        const G4double sE = ElectronicDEDX(energy, particle, material)*local;
        const G4double bohr = 4.*pi*z1*z1*elm_coupling*elm_coupling*electrons*rhoE*ds;
        const G4double loss = std::min(Straggled(sE*ds, bohr), energy);

        // Small-angle scattering: electrons (m/2M) dE/E per direction (Lindhard), nuclei below the hard angle
        G4double variance = 0.5*electron_mass_c2*sE*ds/(mass*std::max(energy, kStopEnergy));
        axis.NuclearDensities(x, y, rhoN.data());
        for (G4double& r : rhoN) r = ordered*r + displaced;
        const G4double thetaCut = kHardFraction*psi1;
        const G4double pc = std::sqrt(energy*(energy + 2.*mass));
        G4ThreeVector u1, u2;
        for (std::size_t e = 0; e < nEl; ++e) {
            weight[e] += rhoN[e]*ds;
            const G4double rate = density[e]*rhoN[e]*ds;
            if (rate <= 0.) continue;
            const G4double kR = 2.*z1*zs[e]*elm_coupling/pv;
            // Moliere's screening angle, classical regime included
            const G4double chi0 = hbarc/(pc*screening[e]);
            const G4double alphaP = fine_structure_const*z1*zs[e]*etot/pc;
            const G4double chi2 = chi0*chi0*(1.13 + 3.76*alphaP*alphaP);
            const G4double cut2 = thetaCut*thetaCut;
            variance += 0.5*rate*pi*kR*kR*(std::log1p(cut2/chi2) - cut2/(cut2 + chi2));
            const G4long hard = G4Poisson(rate*pi*kR*kR/(cut2 + chi2));
            for (G4long h = 0; h < hard; ++h) {
                const G4double xi = std::max(G4UniformRand(), 1e-12);
                const G4double theta = std::min(pi, std::sqrt((cut2 + chi2)/xi - chi2));
                const G4double k = Kinematic(mass, mass2[e], theta);
                if (k <= 0.) continue;
                const G4double phi = twopi*G4UniformRand();
                Perpendiculars(dir, u1, u2);
                dir = (std::cos(theta)*dir + std::sin(theta)*(std::cos(phi)*u1 + std::sin(phi)*u2)).unit();
                // The atom is not tracked: its energy stays here, and the part
                // that does not go to electrons is damage
                const G4double recoil = (1. - k)*energy;
                const G4double a2 = mass2[e]/amu_c2;
                deposit += recoil;
                if (recoil >= kMinRecoil) {
                    niel += recoil*fPartition.PartitionNIEL(zs[e], a2, material, recoil);
                    if (track->GetTrackID() == 1) fDetector->GetDamage()->AccumulateRecoil(zs[e], a2, pos, recoil);
                }
                energy *= k;
            }
        }
        if (variance > 0.) {
            Perpendiculars(dir, u1, u2);
            const G4double sigma = std::sqrt(variance);
            dir = (dir + G4RandGauss::shoot(0., sigma)*u1 + G4RandGauss::shoot(0., sigma)*u2).unit();
        }

        energy -= std::min(loss, energy);
        deposit += loss;
        const G4double rest = std::max(0., std::min(0.5*ds, DistanceToFaces(pos, dir) - kGap));
        pos += rest*dir;
        travelled += 0.5*ds + rest;
        time += (0.5*ds + rest)/velocity;
    }

    // What the backscattering detector weighs this step's collisions by
    ChannelingStepInfo& info = CurrentChannelingStep();
    info.track = track;
    info.step = track->GetCurrentStepNumber();
    info.weight.clear();
    for (std::size_t e = 0; e < nEl; ++e)
        info.weight.emplace_back(zs[e], travelled > 0. ? weight[e]/travelled : 1.);

    aFastStep.ProposeNonIonizingEnergyDeposit(niel);
    aFastStep.ProposePrimaryTrackFinalPosition(pos, false);
    aFastStep.ProposePrimaryTrackFinalMomentumDirection(dir, false);
    aFastStep.ProposePrimaryTrackPathLength(travelled);
    aFastStep.ProposePrimaryTrackFinalTime(time);
    if (energy <= kStopEnergy) {
        aFastStep.ProposeTotalEnergyDeposited(deposit + energy);
        aFastStep.ProposePrimaryTrackFinalKineticEnergy(0.);
        aFastStep.KillPrimaryTrack();
    } else {
        aFastStep.ProposeTotalEnergyDeposited(deposit);
        aFastStep.ProposePrimaryTrackFinalKineticEnergy(energy);
    }
}
