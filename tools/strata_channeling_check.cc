//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
// \file Strata/tools/strata_channeling_check.cc
// \brief Checks the channeling model against the amorphous target.
//
// Far enough from the axis a crystal has to stop an ion like the same
// material without a crystal.  The runs here take a few seconds; the
// Geant4 datasets have to be configured.

#include "analysis/HistoManager.hh"
#include "channeling/ChannelingModel.hh"
#include "channeling/CrystalAxis.hh"
#include "geometry/DetectorConstruction.hh"
#include "physics/PhysicsList.hh"
#include "run/ActionInitialization.hh"
#include "run/RandomSetup.hh"
#include "run/RunAction.hh"
#include "run/StrataResults.hh"

#include "G4RunManagerFactory.hh"
#include "G4SystemOfUnits.hh"
#include "G4UImanager.hh"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

int gChecks = 0;
int gFailures = 0;

void Check(bool ok, const std::string& what, const std::string& values = "") {
    ++gChecks;
    if (!ok) ++gFailures;
    std::printf("%-58s %-6s %s\n", what.c_str(), ok ? "ok" : "FAILED", values.c_str());
}

std::string Values(const char* format, double a, double b) {
    char text[80];
    std::snprintf(text, sizeof text, format, a, b);
    return text;
}

// Straggled() keeps the mean and the variance, also when the spread is several times the mean
void CheckStraggling(double aMean, double aSigma) {
    const int n = 400000;
    double sum = 0., sum2 = 0., low = 1.;
    for (int i = 0; i < n; ++i) {
        const double x = ChannelingModel::Straggled(aMean, aSigma*aSigma);
        sum += x;
        sum2 += x*x;
        low = std::min(low, x);
    }
    const double mean = sum/n;
    const double sigma = std::sqrt(sum2/n - mean*mean);
    char what[80];
    std::snprintf(what, sizeof what, "straggling keeps mean %g and sigma %g", aMean, aSigma);
    Check(std::abs(mean - aMean) < 5.*aSigma/std::sqrt(double(n)) && std::abs(sigma/aSigma - 1.) < 0.03
              && low >= 0., what, Values("(%.4g, %.4g)", mean, sigma));
}

// Energy deposited per event with the crystal turned aTilt from the beam, away from its planes
double Deposited(const std::string& aTilt, int aIons = 6000) {
    G4UImanager* ui = G4UImanager::GetUIpointer();
    ui->ApplyCommand("/strata/geometry/crystalOrientation 0 " + aTilt + " 22 deg");
    ui->ApplyCommand("/run/beamOn " + std::to_string(aIons));
    StrataRunStats stats;
    std::vector<StrataVoxelResult> voxels;
    return StrataResultStore::Instance().Get(stats, voxels) ? stats.edep : 0.;
}

// Damage per ion with a fraction aFraction of the atoms displaced
struct Damage { double niel = 0., dpa = 0.; };
Damage Damaged(const std::string& aTilt, const std::string& aFraction) {
    G4UImanager::GetUIpointer()->ApplyCommand("/strata/geometry/crystalDefect 0 0 " + aFraction + " nm");
    // Most of the damage comes from a few violent collisions
    Deposited(aTilt, 40000);
    StrataRunStats stats;
    std::vector<StrataVoxelResult> voxels;
    Damage d;
    if (!StrataResultStore::Instance().Get(stats, voxels)) return d;
    d.niel = stats.niel;
    const auto* h = G4AnalysisManager::Instance()->GetH1(kStrataH1DpaNrt, false);
    if (h != nullptr) d.dpa = h->sum_all_bin_heights();
    return d;
}

}  // namespace

int main() {
    // The same seeds and so the same answers every time
    RandomSetup::Instance()->SetSeeds(12345, 67890);
    RandomSetup::Instance()->Apply();

    auto* runManager = G4RunManagerFactory::CreateRunManager(G4RunManagerType::SerialOnly);
    auto* detector = new DetectorConstruction();
    runManager->SetUserInitialization(detector);
    runManager->SetUserInitialization(new PhysicsList());
    runManager->SetUserInitialization(new ActionInitialization(detector));
    RunAction::SetWriteHistograms(false);

    G4UImanager* ui = G4UImanager::GetUIpointer();
    for (const char* command : {"/run/verbose 0", "/strata/geometry/setSizeYZ 100 um",
             "/strata/geometry/layerNumber 1", "/strata/geometry/layerThickness 0 500 nm",
             "/strata/geometry/layerMaterial 0 G4_Si", "/strata/geometry/crystal 0 Si 0 0 1",
             "/strata/physics/addPhysics standardNR", "/run/initialize"})
        ui->ApplyCommand(command);

    CheckStraggling(1., 0.2);
    CheckStraggling(1., 1.);
    CheckStraggling(1., 4.);

    // The model takes the ion at the surface, so a step limit makes no difference
    ui->ApplyCommand("/gun/particle alpha");
    ui->ApplyCommand("/gun/energy 2 MeV");
    const double free = Deposited("0");
    ui->ApplyCommand("/strata/stepMax 5 nm");
    const double limited = Deposited("0");
    Check(std::abs(free/limited - 1.) < 0.03, "2 MeV alpha, aligned: the same without a step limit",
          Values("(%.4g keV against %.4g keV)", free/keV, limited/keV));

    // The first tilt is just inside the five Lindhard angles where the model takes the ion;
    // at 20 degrees Geant4 transports it as in the amorphous target
    const struct { const char* beam; const char* tilt; } kCases[] = {{"proton", "1.7"}, {"alpha", "2.4"}};
    for (const auto& c : kCases) {
        ui->ApplyCommand(std::string("/gun/particle ") + c.beam);
        ui->ApplyCommand("/gun/energy 2 MeV");
        const std::string name = std::string("2 MeV ") + c.beam;
        const double amorphous = Deposited("20");
        const double crystal = Deposited(c.tilt);
        Check(std::abs(crystal/amorphous - 1.) < 0.05,
              name + ", " + c.tilt + " deg off axis: amorphous energy loss",
              Values("(%.4g keV against %.4g keV)", crystal/keV, amorphous/keV));
        const double aligned = Deposited("0");
        Check(aligned < 0.9*amorphous, name + ", aligned: less than amorphous",
              Values("(%.4g keV against %.4g keV)", aligned/keV, amorphous/keV));
    }

    // The atoms knocked in channeled steps count as damage: with all the atoms of the
    // crystal displaced there is as much as in the amorphous target, and aligned with the
    // perfect crystal much less
    ui->ApplyCommand("/gun/particle alpha");
    ui->ApplyCommand("/gun/energy 2 MeV");
    ui->ApplyCommand("/strata/damage/setEd G4_Si 15 eV");
    ui->ApplyCommand("/strata/damage/enable true");
    ui->ApplyCommand("/analysis/h1/set 4 100 0 500 nm");
    const Damage random = Damaged("20", "0");
    const Damage perfect = Damaged("0", "0");
    const Damage displaced = Damaged("0", "1");
    Check(displaced.dpa > 0.8*random.dpa && displaced.dpa < 1.6*random.dpa && displaced.niel > 0.5*random.niel,
          "2 MeV alpha, all atoms displaced: as much damage as amorphous",
          Values("(%.3g dpa cm2 against %.3g dpa cm2)", displaced.dpa, random.dpa));
    Check(perfect.dpa > 0. && perfect.dpa < 0.3*random.dpa, "2 MeV alpha, aligned: less damage than amorphous",
          Values("(%.3g dpa cm2 against %.3g dpa cm2)", perfect.dpa, random.dpa));

    // The vibrations follow the temperature, also between runs
    const double cold = ChannelingModel::Axis(detector, 0, 2)->GetSmallestAmplitude();
    ui->ApplyCommand("/strata/geometry/setTemperature 900 kelvin");
    const double hot = ChannelingModel::Axis(detector, 0, 2)->GetSmallestAmplitude();
    Check(hot > 1.5*cold, "the thermal vibrations grow when the target is heated",
          Values("(%.3g pm to %.3g pm)", 1e3*cold/nm, 1e3*hot/nm));

    std::printf("\n%d checks, %d failures\n", gChecks, gFailures);
    std::printf("%s\n", gFailures == 0 ? "PASSED" : "FAILED");
    delete runManager;
    return gFailures == 0 ? 0 : 1;
}
