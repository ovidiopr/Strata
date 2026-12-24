//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/tools/strata_crystal.cc
/// \brief Prints the continuum model of a crystal axis, writes its maps, and
/// compares it with a G4CHANNELING data file.
///
///   strata_crystal <crystal> <u> <v> <w> [Z1] [energy MeV] [temperature K]
///                  [--map file.csv] [--g4 file.dat]

#include "ToolArguments.hh"

#include "channeling/CrystalAxis.hh"
#include "channeling/CrystalStructure.hh"

#include "G4ChannelingFastSimCrystalData.hh"
#include "G4Material.hh"
#include "G4NistManager.hh"
#include "G4PhysicalConstants.hh"
#include "G4SystemOfUnits.hh"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

//==============================================================================
namespace {

/// Exposes the well depth the Geant4 class reads from its file
class G4Data : public G4ChannelingFastSimCrystalData {
public:
    G4double Vmax() const { return fVmax; }
};

/// The first numbers of a G4CHANNELING file: density, amplitude, cell x, cell y
G4bool ReadHeader(const std::string& aPath, std::vector<G4double>& aValues) {
    std::ifstream in(aPath);
    std::string line;
    while (aValues.size() < 8 && std::getline(in, line)) {
        std::istringstream s(line);
        G4double v;
        if (s >> v) aValues.push_back(v);
    }
    return aValues.size() == 8;
}

/// Quantiles of a sample
G4double Quantile(std::vector<G4double> aValues, G4double aQ) {
    std::sort(aValues.begin(), aValues.end());
    return aValues[std::size_t(aQ*(aValues.size() - 1))];
}

int Usage() {
    std::printf("usage: strata_crystal <crystal> <u> <v> <w> [Z1] [energy MeV] [temperature K] "
                "[--map file.csv] [--g4 file.dat]\ncrystals:");
    for (const G4String& n : CrystalStructure::BuiltinNames()) std::printf(" %s", n.c_str());
    std::printf("\n");
    return 2;
}

} // namespace

//==============================================================================

int main(int argc, char** argv) {
    std::vector<std::string> args;
    std::string mapFile, g4File;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--map" && i + 1 < argc) mapFile = argv[++i];
        else if (a == "--g4" && i + 1 < argc) g4File = argv[++i];
        else if (a.compare(0, 2, "--") == 0) return Usage();
        else args.push_back(a);
    }
    if (args.size() < 4 || args.size() > 7) return Usage();
    const CrystalStructure* crystal = CrystalStructure::Find(args[0]);
    if (crystal == nullptr) { std::printf("unknown crystal %s\n", args[0].c_str()); return 1; }
    G4int u = 0, v = 0, w = 0, z1 = 2;
    G4double energyMeV = 2., kelvins = 293.;
    if (!ReadNumber(args[1], u) || !ReadNumber(args[2], v) || !ReadNumber(args[3], w)) {
        std::printf("error: the axis has to be three whole numbers\n");
        return 2;
    }
    if (args.size() > 4 && (!ReadNumber(args[4], z1) || z1 < 1 || z1 > 118)) {
        std::printf("error: Z1 has to be an atomic number, not %s\n", args[4].c_str());
        return 2;
    }
    if (args.size() > 5 && (!ReadNumber(args[5], energyMeV) || energyMeV <= 0.)) {
        std::printf("error: the energy has to be more than 0 MeV, not %s\n", args[5].c_str());
        return 2;
    }
    if (args.size() > 6 && (!ReadNumber(args[6], kelvins) || kelvins < 0.)) {
        std::printf("error: the temperature has to be 0 K or more, not %s\n", args[6].c_str());
        return 2;
    }
    const G4double energy = energyMeV*MeV;
    const G4double temperature = kelvins*kelvin;

    std::printf("%s: %zu sites, shortest distance %.4f A, %.4g atoms/cm3\n", crystal->GetName().c_str(),
                crystal->GetSites().size(), crystal->ShortestDistance()/angstrom,
                crystal->AtomDensity()*cm3);
    // Neighbours of each site within 1.2 times the shortest distance
    const auto& sites = crystal->GetSites();
    const G4double reach = 1.2*crystal->ShortestDistance();
    for (std::size_t i = 0; i < sites.size(); ++i) {
        G4int count = 0;
        for (std::size_t j = 0; j < sites.size(); ++j)
            for (G4int a = -1; a <= 1; ++a)
                for (G4int b = -1; b <= 1; ++b)
                    for (G4int c = -1; c <= 1; ++c) {
                        const G4ThreeVector d = sites[j].fraction - sites[i].fraction + G4ThreeVector(a, b, c);
                        const G4double r = crystal->Cartesian(d).mag();
                        if (r > 1e-6*angstrom && r < reach) ++count;
                    }
        std::printf("  site Z=%d at (%.4f, %.4f, %.4f): %d neighbours within %.3f A\n", sites[i].z,
                    sites[i].fraction.x(), sites[i].fraction.y(), sites[i].fraction.z(), count, reach/angstrom);
    }
    const CrystalAxis axis(*crystal, u, v, w, temperature, z1);
    if (!axis.IsValid()) { std::printf("error: %s\n", axis.GetError().c_str()); return 1; }

    G4double p1x, p1y, p2x, p2y;
    axis.GetCell(p1x, p1y, p2x, p2y);
    std::printf("axis [%d %d %d]: period %.4f A, cell (%.4f, %.4f) (%.4f, %.4f) A, area %.4f A2\n", u, v, w,
                axis.GetPeriod()/angstrom, p1x/angstrom, p1y/angstrom, p2x/angstrom, p2y/angstrom,
                axis.GetCellArea()/(angstrom*angstrom));
    for (const CrystalAxis::String& s : axis.GetStrings())
        std::printf("  string Z=%d at (%.4f, %.4f) A, u1 %.4f A\n", axis.GetElementZ()[s.element],
                    s.x/angstrom, s.y/angstrom, std::sqrt(s.meanSquare)/angstrom);
    const G4double psi1 = axis.LindhardAngle(energy);
    std::printf("Z1=%d at %.3f MeV, %.0f K: well depth %.2f eV, psi1 %.3f mrad (%.3f deg), "
                "sqrt(Umax/E) %.3f mrad\n", z1, energy/MeV, temperature/kelvin,
                axis.GetMaxPotential()/eV, psi1/mrad, psi1/deg,
                std::sqrt(axis.GetMaxPotential()/energy)/mrad);

    // Samples over the cell
    const G4int n = 200;
    std::vector<G4double> force, rhoE;
    std::vector<std::vector<G4double>> rhoN(axis.GetElementZ().size());
    FILE* map = mapFile.empty() ? nullptr : std::fopen(mapFile.c_str(), "w");
    if (map == nullptr && !mapFile.empty()) {
        std::printf("cannot write %s\n", mapFile.c_str());
        return 1;
    }
    if (map) {
        std::fprintf(map, "x_A,y_A,U_eV,Fx_eV_per_A,Fy_eV_per_A,rho_e");
        for (G4int z : axis.GetElementZ()) std::fprintf(map, ",rho_n_Z%d", z);
        std::fprintf(map, "\n");
    }
    for (G4int i = 0; i < n; ++i)
        for (G4int j = 0; j < n; ++j) {
            const G4double f1 = (i + 0.5)/n, f2 = (j + 0.5)/n;
            const G4double x = f1*p1x + f2*p2x, y = f1*p1y + f2*p2y;
            G4double fx, fy;
            axis.Force(x, y, fx, fy);
            force.push_back(std::hypot(fx, fy));
            rhoE.push_back(axis.ElectronDensity(x, y));
            for (std::size_t e = 0; e < rhoN.size(); ++e) rhoN[e].push_back(axis.NuclearDensity(x, y, G4int(e)));
            if (map) {
                std::fprintf(map, "%.5f,%.5f,%.5g,%.5g,%.5g,%.5g", x/angstrom, y/angstrom, axis.Potential(x, y)/eV,
                             fx/(eV/angstrom), fy/(eV/angstrom), rhoE.back());
                for (const auto& r : rhoN) std::fprintf(map, ",%.5g", r.back());
                std::fprintf(map, "\n");
            }
        }
    if (map) std::fclose(map);
    G4double meanN0 = 0.;
    for (G4double r : rhoN[0]) meanN0 += r;
    meanN0 /= rhoN[0].size();
    std::printf("|F| quantiles 50/90/99%%: %.3f %.3f %.3f eV/A; rho_e min %.3f median %.3f; "
                "rho_n(Z=%d) mean %.4f max %.1f\n", Quantile(force, 0.5)/(eV/angstrom),
                Quantile(force, 0.9)/(eV/angstrom), Quantile(force, 0.99)/(eV/angstrom),
                *std::min_element(rhoE.begin(), rhoE.end()), Quantile(rhoE, 0.5), axis.GetElementZ()[0],
                meanN0, *std::max_element(rhoN[0].begin(), rhoN[0].end()));

    if (!g4File.empty()) {
        std::vector<G4double> head;
        if (!ReadHeader(g4File, head)) { std::printf("cannot read %s\n", g4File.c_str()); return 1; }
        const G4double dx = head[2]*cm, dy = head[3]*cm;
        G4Data data;
        data.SetVerbosity(0);
        const std::string base = g4File.substr(g4File.find_last_of('/') + 1);
        const std::string folder = g4File.substr(0, g4File.find_last_of('/') + 1);
        const std::string kind = base.find("_axes_") != std::string::npos ? "<" : "(";
        const std::string index = base.substr(base.size() - 7, 3);
        const std::string lattice = kind + index + (kind == "<" ? ">" : ")");
        // Geant4 makes the file name from the material name less its first three letters
        const std::string symbol = base.substr(0, base.find('_'));
        const G4Material* mat = (symbol == "Diamond")
            ? new G4Material("G4_Diamond", 3.515*g/cm3, G4NistManager::Instance()->FindOrBuildMaterial("G4_C"))
            : G4NistManager::Instance()->FindOrBuildMaterial("G4_" + symbol);
        if (mat == nullptr) { std::printf("no material for %s\n", symbol.c_str()); return 1; }
        data.SetMaterialProperties(mat, lattice, folder);
        // Unit charge at the given energy, so the field comes back as force on that charge
        const G4double mass = proton_mass_c2;
        data.SetParticleProperties(energy + mass, mass, 1., "proton");
        const G4double etot = energy + mass;
        const G4double pv = (etot*etot - mass*mass)/etot;
        std::vector<G4double> g4Force, g4Rho;
        G4double g4RhoMean = 0.;
        for (G4int i = 0; i < n; ++i)
            for (G4int j = 0; j < n; ++j) {
                const G4double x = (i + 0.5)/n*dx, y = (j + 0.5)/n*dy;
                const G4double ex = -data.Ex(x, y)*pv, ey = -data.Ey(x, y)*pv;
                g4Force.push_back(z1*std::hypot(ex, ey));
                g4Rho.push_back(data.ElectronDensity(x, y));
                g4RhoMean += g4Rho.back();
            }
        g4RhoMean /= g4Rho.size();
        G4double g4N0 = 0.;
        for (G4int i = 0; i < n; ++i)
            for (G4int j = 0; j < n; ++j)
                g4N0 = std::max(g4N0, data.NuclearDensity((i + 0.5)/n*dx, (j + 0.5)/n*dy, 0));
        std::printf("G4CHANNELING %s: cell %.4f x %.4f A, u1 %.4f A, well depth (unit charge) %.2f eV\n",
                    base.c_str(), dx/angstrom, dy/angstrom, head[1]*cm/angstrom, data.Vmax()/eV);
        std::printf("G4CHANNELING |F| quantiles 50/90/99%%: %.3f %.3f %.3f eV/A; rho_e min %.3f median %.3f; "
                    "rho_n max %.1f\n", Quantile(g4Force, 0.5)/(eV/angstrom), Quantile(g4Force, 0.9)/(eV/angstrom),
                    Quantile(g4Force, 0.99)/(eV/angstrom),
                    *std::min_element(g4Rho.begin(), g4Rho.end())/g4RhoMean, Quantile(g4Rho, 0.5)/g4RhoMean, g4N0);
    }
    return 0;
}
