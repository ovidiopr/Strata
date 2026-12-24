/// \file Strata/src/physics/IonEnergyLoss.cc
/// \brief Implementation of the corrected models for heavy ions.

#include "physics/IonEnergyLoss.hh"

#include "G4AutoLock.hh"
#include "G4BetheBlochIonGasModel.hh"
#include "G4BraggIonGasModel.hh"
#include "G4EmCalculator.hh"
#include "G4EmConfigurator.hh"
#include "G4EmCorrections.hh"
#include "G4EmParameters.hh"
#include "G4EmStandUtil.hh"
#include "G4GenericIon.hh"
#include "G4LossTableManager.hh"
#include "G4Material.hh"
#include "G4MaterialCutsCouple.hh"
#include "G4NistManager.hh"
#include "G4PhysicalConstants.hh"
#include "G4PhysicsFreeVector.hh"
#include "G4ProcessManager.hh"
#include "G4ProductionCutsTable.hh"
#include "G4SystemOfUnits.hh"
#include "G4VEnergyLossProcess.hh"
#include "G4VIonDEDXScalingAlgorithm.hh"
#include "G4ionIonisation.hh"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <typeinfo>
#include <utility>
#include <vector>

//==============================================================================
namespace {

const G4int kFirstIon = 3;
const G4int kLastIon = 80;
// Per proton mass: above it the models use formulas
const G4double kTableLimit = 2.*MeV;

std::atomic<G4bool> gGasModels{false};

G4EmCorrections* Corrections() {
    return G4LossTableManager::Instance()->EmCorrections();
}

// Mean energy per length that goes to delta electrons above the cut
G4double DeltaRate(const G4Material* material, G4double mass, G4double energy, G4double cut, G4double q2) {
    const G4double tau = energy/mass;
    const G4double ratio = electron_mass_c2/mass;
    const G4double tmax = 2.*electron_mass_c2*tau*(tau + 2.)/(1. + 2.*(tau + 1.)*ratio + ratio*ratio);
    if (cut >= tmax) return 0.;
    const G4double x = cut/tmax;
    const G4double beta2 = tau*(tau + 2.)/((tau + 1.)*(tau + 1.));
    return twopi_mc2_rcl2*q2*material->GetElectronDensity()*(-std::log(x)/beta2 - 1. + x);
}

// The tables end at mercury: ions beyond it follow the square of their charge
G4double BeyondTables(G4int ionZ, G4double energyPerNucleon) {
    if (ionZ <= kLastIon) return 1.;
    const G4double tau = energyPerNucleon/amu_c2;
    const G4double v = std::sqrt(tau*(tau + 2.))/(tau + 1.)/fine_structure_const;
    const auto charge = [v](G4double z) { return z*(1. - std::exp(-v/std::pow(z, 2./3.))); };
    const G4double ratio = charge(ionZ)/charge(kLastIon);
    return ratio*ratio;
}

class IonScaling : public G4VIonDEDXScalingAlgorithm {
public:
    G4double ScalingFactorDEDX(const G4ParticleDefinition* particle, const G4Material*, G4double energy) override {
        return BeyondTables(particle->GetAtomicNumber(), energy/std::max(1, particle->GetBaryonNumber()));
    }
    G4int AtomicNumberBaseIon(G4int ionZ, const G4Material*) override { return std::min(ionZ, kLastIon); }
};

// Stopping power of each ion and material, shared by all threads
G4Mutex gTablesMutex = G4MUTEX_INITIALIZER;
std::map<std::pair<const G4Material*, G4int>, G4PhysicsFreeVector*> gTables;

// Bragg's rule, or the table of the compound where there is one
G4PhysicsFreeVector* BuildTable(StrataIonStoppingData& data, const G4Material* material, G4int ionZ) {
    const G4Material* base = material->GetBaseMaterial();
    const G4String& name = (base != nullptr ? base : material)->GetName();
    std::vector<std::pair<G4PhysicsVector*, G4double>> parts;
    if (data.BuildPhysicsVector(ionZ, name)) {
        parts.emplace_back(data.GetPhysicsVector(ionZ, name), 1.);
    } else {
        for (std::size_t i = 0; i < material->GetNumberOfElements(); ++i) {
            const G4int z = material->GetElement(G4int(i))->GetZasInt();
            if (!data.BuildPhysicsVector(ionZ, z)) return nullptr;
            parts.emplace_back(data.GetPhysicsVector(ionZ, z), material->GetFractionVector()[i]);
        }
    }
    std::vector<G4double> energy, dedx;
    for (std::size_t k = 0; k < parts.front().first->GetVectorLength(); ++k) {
        const G4double e = parts.front().first->Energy(k);
        G4double sum = 0.;
        for (const auto& part : parts) sum += part.second*part.first->Value(e);
        energy.push_back(e);
        dedx.push_back(sum*material->GetDensity());
    }
    auto* table = new G4PhysicsFreeVector(energy, dedx, true);
    table->FillSecondDerivatives();
    return table;
}

void BuildTables() {
    G4AutoLock lock(&gTablesMutex);
    StrataIonStoppingData data;
    const auto* couples = G4ProductionCutsTable::GetProductionCutsTable();
    for (std::size_t i = 0; i < couples->GetTableSize(); ++i) {
        const G4Material* material = couples->GetMaterialCutsCouple(G4int(i))->GetMaterial();
        for (G4int z = kFirstIon; z <= kLastIon; ++z) {
            const auto key = std::make_pair(material, z);
            if (gTables.count(key) == 0) gTables[key] = BuildTable(data, material, z);
        }
    }
}

// Zero where there is no table; energy is per nucleon
G4double TableDEDX(const G4Material* material, G4int ionZ, G4double energy) {
    const auto it = gTables.find(std::make_pair(material, std::min(ionZ, kLastIon)));
    if (it == gTables.end() || it->second == nullptr) return 0.;
    const G4double low = it->second->Energy(0);
    const G4double dedx = (energy < low) ? it->second->Value(low)*std::sqrt(energy/low) : it->second->Value(energy);
    return dedx*BeyondTables(ionZ, energy);
}

// Takes the place of the model of the list between two energies, in this thread
void UseModel(const G4ionIonisation* ionisation, G4VEmModel* model, G4double low, G4double high) {
    G4VEmFluctuationModel* fluctuations = ionisation->FluctModel();
    if (fluctuations == nullptr) fluctuations = G4EmStandUtil::ModelOfFluctuations(true);
    // Some models start above zero on their own
    model->SetLowEnergyLimit(low);
    G4LossTableManager::Instance()->EmConfigurator()->SetExtraEmModel(
        "GenericIon", ionisation->GetProcessName(), model, "", low, high, fluctuations);
}

G4ionIonisation* IonIonisation(const G4ParticleDefinition* particle = G4GenericIon::GenericIon()) {
    const G4ProcessManager* manager = particle->GetProcessManager();
    if (manager == nullptr) return nullptr;
    const G4ProcessVector* processes = manager->GetProcessList();
    for (std::size_t i = 0; i < processes->size(); ++i)
        if (auto* p = dynamic_cast<G4ionIonisation*>((*processes)[G4int(i)])) return p;
    return nullptr;
}

}  // namespace

//==============================================================================

StrataIonStoppingData::StrataIonStoppingData()
    : G4IonStoppingData("ion_stopping_data/icru", G4EmParameters::Instance()->UseICRU90Data()) {}

G4bool StrataIonStoppingData::BuildPhysicsVector(G4int ionZ, G4int elementZ) {
    if (G4IonStoppingData::BuildPhysicsVector(ionZ, elementZ)) return true;
    if (ionZ < kFirstIon || ionZ > kLastIon) return false;

    // Hydrogen and helium are gases of their own kind, not neighbours of lithium
    G4int lo = 0, hi = 0;
    for (G4int z = std::min(elementZ - 1, 92); z > 2 && lo == 0; --z)
        if (G4IonStoppingData::BuildPhysicsVector(ionZ, z)) lo = z;
    for (G4int z = elementZ + 1; z <= 92 && hi == 0; ++z)
        if (G4IonStoppingData::BuildPhysicsVector(ionZ, z)) hi = z;
    if (lo == 0 && hi == 0) return false;
    if (lo == 0) lo = hi;
    if (hi == 0) hi = lo;

    // The stopping power per electron changes smoothly with the element
    auto* nist = G4NistManager::Instance();
    const G4PhysicsVector* a = GetPhysicsVector(ionZ, lo);
    const G4PhysicsVector* b = GetPhysicsVector(ionZ, hi);
    const G4double toA = nist->GetAtomicMassAmu(lo)/lo;
    const G4double toB = nist->GetAtomicMassAmu(hi)/hi;
    const G4double back = elementZ/nist->GetAtomicMassAmu(elementZ);
    const G4double f = (hi > lo) ? G4double(elementZ - lo)/(hi - lo) : 0.;
    std::vector<G4double> energy, dedx;
    for (std::size_t k = 0; k < a->GetVectorLength(); ++k) {
        const G4double e = a->Energy(k);
        energy.push_back(e);
        dedx.push_back(back*((1. - f)*toA*a->Value(e) + f*toB*b->Value(e)));
    }
    auto* table = new G4PhysicsFreeVector(energy, dedx, true);
    table->FillSecondDerivatives();
    return AddPhysicsVector(table, ionZ, elementZ);
}

//==============================================================================

void StrataIonParametrisedLossModel::Initialise(const G4ParticleDefinition* particle, const G4DataVector& cuts) {
    if (fBragg == nullptr) {
        fBragg = new G4BraggModel();
        fBetheBloch = new G4BetheBlochModel();
        // Geant4 scales the table of iron even for the ions that have their own
        G4IonParametrisedLossModel::Initialise(particle, cuts);
        RemoveDEDXTable("ICRU73");
        AddDEDXTable("Strata", new StrataIonStoppingData(), new IonScaling());
    }
    fBragg->Initialise(particle, cuts);
    fBetheBloch->Initialise(particle, cuts);
    G4IonParametrisedLossModel::Initialise(particle, cuts);
}

G4double StrataIonParametrisedLossModel::ComputeDEDXPerVolume(const G4Material* material,
                                                              const G4ParticleDefinition* particle,
                                                              G4double energy, G4double cut) {
    const G4ParticleDefinition* generic = G4GenericIon::GenericIon();
    if (particle != generic && particle->GetAtomicNumber() >= kFirstIon)
        return G4IonParametrisedLossModel::ComputeDEDXPerVolume(material, particle, energy, cut);

    // GenericIon stands for a proton, and helium isotopes have no table
    const G4double scaled = energy*generic->GetPDGMass()/particle->GetPDGMass();
    const G4double q2 = (particle == generic) ? 1. : Corrections()->EffectiveChargeSquareRatio(particle, material, energy);
    if (scaled < kTableLimit) return q2*fBragg->ComputeDEDXPerVolume(material, generic, scaled, cut);
    const G4double low = fBragg->ComputeDEDXPerVolume(material, generic, kTableLimit, cut);
    const G4double high = fBetheBloch->ComputeDEDXPerVolume(material, generic, kTableLimit, cut);
    const G4double join = (high > 0.) ? 1. + (low/high - 1.)*kTableLimit/scaled : 1.;
    return q2*join*fBetheBloch->ComputeDEDXPerVolume(material, generic, scaled, cut);
}

// Geant4 took the loss from two range tables that are not the inverse of each other
void StrataIonParametrisedLossModel::CorrectionsAlongStep(const G4Material* material,
                                                          const G4ParticleDefinition* particle,
                                                          const G4double energy, const G4double cut,
                                                          const G4double& length, G4double& loss) {
    // The tables already hold the charge state
    loss = StepLoss(material, particle, energy, cut, length);
    const G4double e = std::max(energy - 0.5*loss, 0.5*energy);
    GetModelOfFluctuations()->SetParticleAndCharge(particle,
        Corrections()->EffectiveChargeSquareRatio(particle, material, e));
}

G4double StrataIonParametrisedLossModel::StepLoss(const G4Material* material, const G4ParticleDefinition* particle,
                                                  G4double kinEnergy, G4double cut, G4double length) {
    // Midpoint integration of dE/dx, at most 5% of the energy in each part
    const G4double floor = 10.*eV;
    G4double energy = kinEnergy;
    G4double left = length;
    while (left > 0. && energy > floor) {
        const G4double s0 = ComputeDEDXPerVolume(material, particle, energy, cut);
        if (s0 <= 0.) break;
        const G4double dl = std::min(left, 0.05*energy/s0);
        const G4double s1 = ComputeDEDXPerVolume(material, particle, energy - 0.5*s0*dl, cut);
        energy -= s1*dl;
        left -= dl;
    }
    return (energy <= floor) ? kinEnergy : kinEnergy - energy;
}

//==============================================================================

void StrataLindhardSorensenIonModel::Initialise(const G4ParticleDefinition* particle, const G4DataVector& cuts) {
    G4LindhardSorensenIonModel::Initialise(particle, cuts);
    // The tables are built for a proton, whatever ion the model saw last
    G4LindhardSorensenIonModel::GetChargeSquareRatio(G4GenericIon::GenericIon(),
        (*G4Material::GetMaterialTable())[0], 1.*GeV);
    BuildTables();
}

G4double StrataLindhardSorensenIonModel::GetChargeSquareRatio(const G4ParticleDefinition* particle,
                                                              const G4Material* material, G4double energy) {
    fChargeSquare = G4LindhardSorensenIonModel::GetChargeSquareRatio(particle, material, energy);
    return fChargeSquare;
}

void StrataLindhardSorensenIonModel::CorrectionsAlongStep(const G4Material* material,
                                                          const G4ParticleDefinition* particle,
                                                          const G4double energy, const G4double cut,
                                                          const G4double& length, G4double& loss) {
    if (loss >= energy) return;
    const G4int z = particle->GetAtomicNumber();
    const G4double e = std::max(energy - 0.5*loss, 0.5*energy);
    const G4double scaled = e*proton_mass_c2/particle->GetPDGMass();
    if (scaled > kTableLimit || z < kFirstIon) {
        G4LindhardSorensenIonModel::CorrectionsAlongStep(material, particle, energy, cut, length, loss);
        return;
    }
    const G4double q2 = Corrections()->EffectiveChargeSquareRatio(particle, material, e);
    const G4double dedx = TableDEDX(material, z, scaled) - DeltaRate(material, particle->GetPDGMass(), e, cut, q2);
    loss = std::min(energy, (dedx > 0.) ? dedx*length : loss*q2/fChargeSquare);
}

//==============================================================================

G4double StrataAtimaEnergyLossModel::ComputeDEDXPerVolume(const G4Material* material,
                                                          const G4ParticleDefinition* particle,
                                                          G4double energy, G4double cut) {
    const G4double total = G4AtimaEnergyLossModel::ComputeDEDXPerVolume(material, particle, energy, cut)*MeV/cm;
    const G4double q2 = (particle == G4GenericIon::GenericIon())
                      ? 1. : Corrections()->EffectiveChargeSquareRatio(particle, material, energy);
    return std::max(0., total - DeltaRate(material, particle->GetPDGMass(), energy, cut, q2));
}

void StrataAtimaEnergyLossModel::CorrectionsAlongStep(const G4Material* material,
                                                      const G4ParticleDefinition* particle,
                                                      const G4double energy, const G4double cut,
                                                      const G4double& length, G4double& loss) {
    if (loss >= energy) return;
    const G4double e = std::max(energy - 0.5*loss, 0.5*energy);
    loss = std::min(energy, length*ComputeDEDXPerVolume(material, particle, e, cut));
}

//==============================================================================

void StrataCorrectIonModels() {
    gGasModels = false;
    G4ionIonisation* ionisation = IonIonisation();
    if (ionisation == nullptr) return;
    const G4double limit = kTableLimit*G4GenericIon::GenericIon()->GetPDGMass()/proton_mass_c2;
    const G4double high = G4EmParameters::Instance()->MaxKinEnergy();
    if (ionisation->EmModel(0) == nullptr) {
        UseModel(ionisation, new StrataBraggModel(), 0., limit);
        UseModel(ionisation, new StrataBetheBlochModel(), limit, high);
        return;
    }
    const G4VEmModel& model = *ionisation->EmModel(0);
    const std::type_info& type = typeid(model);
    if (type == typeid(G4LindhardSorensenIonModel))
        UseModel(ionisation, new StrataLindhardSorensenIonModel(), 0., high);
    else if (type == typeid(G4IonParametrisedLossModel))
        UseModel(ionisation, new StrataIonParametrisedLossModel(), 0., high);
    else if (type == typeid(G4AtimaEnergyLossModel))
        UseModel(ionisation, new StrataAtimaEnergyLossModel(), 0., high);
}

void StrataUseIonGasModels() {
    gGasModels = true;
    G4ionIonisation* ionisation = IonIonisation();
    if (ionisation == nullptr) return;
    const G4double limit = kTableLimit*G4GenericIon::GenericIon()->GetPDGMass()/proton_mass_c2;
    UseModel(ionisation, new StrataDeltaElectrons<G4BraggIonGasModel>(), 0., limit);
    UseModel(ionisation, new G4BetheBlochIonGasModel(), limit, G4EmParameters::Instance()->MaxKinEnergy());
}

//==============================================================================

G4double StrataElectronicDEDX(G4double energy, const G4ParticleDefinition* particle, const G4Material* material,
                              G4double cut, G4double charge) {
    static G4ThreadLocal G4EmCalculator* calculator = nullptr;
    if (calculator == nullptr) calculator = new G4EmCalculator();

    G4ionIonisation* process = (particle->GetParticleName() == "alpha") ? nullptr : IonIonisation(particle);
    const G4MaterialCutsCouple* couple = (process == nullptr) ? nullptr : calculator->FindCouple(material);
    if (couple == nullptr || process->DEDXTable() == nullptr) {
        // Deuterons, tritons and others take the value of the proton of the same velocity
        const G4VEnergyLossProcess* loss = G4LossTableManager::Instance()->GetEnergyLossProcess(particle);
        const G4ParticleDefinition* base = (process == nullptr && loss != nullptr) ? loss->BaseParticle() : nullptr;
        if (base == nullptr) return calculator->ComputeElectronicDEDX(energy, particle, material, cut);
        const G4double q = particle->GetPDGCharge()/base->GetPDGCharge();
        return q*q*calculator->ComputeElectronicDEDX(energy*base->GetPDGMass()/particle->GetPDGMass(),
                                                     base, material, cut);
    }

    const G4double mass = particle->GetPDGMass();
    const G4double ratio = G4GenericIon::GenericIon()->GetPDGMass()/mass;
    std::size_t index = couple->GetIndex();
    G4VEmModel* model = process->SelectModelForMaterial(energy*ratio, index);
    model->SetupForMaterial(particle, material, energy);
    G4double q2 = model->GetChargeSquareRatio(particle, material, energy);
    if (gGasModels && charge > 0.) q2 = charge*charge;

    // The first call takes the material, the second the charge
    process->SetDynamicMassCharge(ratio, q2);
    process->GetDEDX(energy, couple);
    process->SetDynamicMassCharge(ratio, q2);
    const G4double length = 1.e-3*nm;
    G4double loss = length*process->GetDEDX(energy, couple);
    const G4double runCut = (*G4ProductionCutsTable::GetProductionCutsTable()
                                 ->GetEnergyCutsVector(idxG4ElectronCut))[couple->GetIndex()];
    model->SetCurrentCouple(couple);
    model->CorrectionsAlongStep(material, particle, energy, runCut, length, loss);
    return std::max(0., loss/length + DeltaRate(material, mass, energy, runCut, q2)
                                    - DeltaRate(material, mass, energy, cut, q2));
}

G4double StrataRestrictedDEDX(G4double energy, const G4ParticleDefinition* particle, const G4Material* material,
                              G4double charge) {
    G4EmCalculator calculator;
    const G4MaterialCutsCouple* couple = calculator.FindCouple(material);
    if (couple == nullptr || particle->GetParticleType() != "nucleus")
        return calculator.GetDEDX(energy, particle, material);
    const G4double cut = (*G4ProductionCutsTable::GetProductionCutsTable()
                              ->GetEnergyCutsVector(idxG4ElectronCut))[couple->GetIndex()];
    return StrataElectronicDEDX(energy, particle, material, cut, charge);
}

G4double StrataTotalDEDX(G4double energy, const G4ParticleDefinition* particle, const G4Material* material,
                         G4double charge) {
    static G4ThreadLocal G4EmCalculator* calculator = nullptr;
    if (calculator == nullptr) calculator = new G4EmCalculator();
    return StrataElectronicDEDX(energy, particle, material, DBL_MAX, charge)
         + calculator->ComputeNuclearDEDX(energy, particle, material);
}
