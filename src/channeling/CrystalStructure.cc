//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/src/CrystalStructure.cc
/// \brief A crystal for channeling: cell, atomic sites and their thermal
/// vibrations.

#include "channeling/CrystalStructure.hh"

#include "G4NistManager.hh"
#include "G4PhysicalConstants.hh"
#include "G4SystemOfUnits.hh"

#include <cctype>
#include <cmath>
#include <map>
#include <memory>
#include <sstream>

//==============================================================================
namespace {

/// Wraps a cell fraction into [0, 1)
G4double Wrap(G4double aValue) {
    G4double v = aValue - std::floor(aValue);
    if (v >= 1. - 1e-12) v = 0.;
    return v;
}

/// The crystals Strata knows by name
std::map<G4String, std::unique_ptr<CrystalStructure>> MakeBuiltins() {
    std::map<G4String, std::unique_ptr<CrystalStructure>> all;
    G4String error;
    const std::vector<G4ThreeVector> fcc = {{0., 0.5, 0.5}, {0.5, 0., 0.5}, {0.5, 0.5, 0.}};

    // Diamond-structure crystals, with the Debye temperatures usual in channeling work
    struct Diamond { const char* name; G4int z; G4double a; G4double debye; };
    for (const Diamond& d : {Diamond{"Si", 14, 5.4307, 543.}, Diamond{"Ge", 32, 5.6575, 290.},
                             Diamond{"C", 6, 3.5668, 1860.}}) {
        auto c = std::make_unique<CrystalStructure>(d.name, d.a*angstrom, d.a*angstrom, d.a*angstrom,
                                                     90.*deg, 90.*deg, 90.*deg);
        for (const auto& t : fcc) c->AddCentring(t);
        c->SetDebye(d.debye*kelvin);
        c->AddAtom(d.z, {0., 0., 0.});
        c->AddAtom(d.z, {0.25, 0.25, 0.25});
        all[d.name] = std::move(c);
    }

    // Body-centred cubic tungsten
    auto w = std::make_unique<CrystalStructure>("W", 3.1652*angstrom, 3.1652*angstrom, 3.1652*angstrom,
                                                90.*deg, 90.*deg, 90.*deg);
    w->AddCentring({0.5, 0.5, 0.5});
    w->SetDebye(310.*kelvin);
    w->AddAtom(74, {0., 0., 0.});
    all["W"] = std::move(w);

    // Alpha quartz, P3221 with Si on the two-fold axis at z = 0: Levien, Prewitt and Weidner, Am. Mineral. 65 (1980) 920
    auto q = std::make_unique<CrystalStructure>("quartz", 4.916*angstrom, 4.916*angstrom, 5.4054*angstrom,
                                                90.*deg, 90.*deg, 120.*deg);
    for (const char* op : {"x,y,z", "-y,x-y,z+2/3", "-x+y,-x,z+1/3", "x-y,-y,-z", "-x,-x+y,-z+1/3",
                           "y,x,-z+2/3"})
        q->AddOperation(op, error);
    q->SetDebye(470.*kelvin, 298.*kelvin);
    q->AddAtom(14, {0.4697, 0., 0.}, {0.0080, 0.0061, 0.0045, 0.00305, -0.00015, -0.0003});
    q->AddAtom(8, {0.4135, 0.2669, 0.1191}, {0.0190, 0.0144, 0.0083, 0.0106, -0.0025, -0.0035});
    all["quartz"] = std::move(q);
    return all;
}

const std::map<G4String, std::unique_ptr<CrystalStructure>>& Builtins() {
    static const auto all = MakeBuiltins();
    return all;
}

} // namespace

//==============================================================================

const CrystalStructure* CrystalStructure::Find(const G4String& aName) {
    const auto& all = Builtins();
    const auto it = all.find(aName);
    return it == all.end() ? nullptr : it->second.get();
}

std::vector<G4String> CrystalStructure::BuiltinNames() {
    std::vector<G4String> names;
    for (const auto& c : Builtins()) names.push_back(c.first);
    return names;
}

//==============================================================================

CrystalStructure::CrystalStructure(const G4String& aName, G4double aA, G4double aB, G4double aC,
                                   G4double aAlpha, G4double aBeta, G4double aGamma)
    : fName(aName) {
    // a along x, b in the xy plane
    fVector[0] = G4ThreeVector(aA, 0., 0.);
    fVector[1] = G4ThreeVector(aB*std::cos(aGamma), aB*std::sin(aGamma), 0.);
    const G4double cx = std::cos(aBeta);
    const G4double cy = (std::cos(aAlpha) - std::cos(aBeta)*std::cos(aGamma))/std::sin(aGamma);
    fVector[2] = aC*G4ThreeVector(cx, cy, std::sqrt(std::max(0., 1. - cx*cx - cy*cy)));
}

G4bool CrystalStructure::AddOperation(const G4String& aOperation, G4String& aError) {
    Operation op{};
    std::stringstream in(aOperation);
    std::string part;
    G4int row = 0;
    while (std::getline(in, part, ',')) {
        if (row > 2) break;
        G4double sign = 1.;
        std::size_t i = 0;
        while (i < part.size()) {
            const char c = part[i];
            if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }
            if (c == '+') { sign = 1.; ++i; continue; }
            if (c == '-') { sign = -1.; ++i; continue; }
            const char l = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (l == 'x' || l == 'y' || l == 'z') {
                op.w[row][l - 'x'] += sign;
                sign = 1.;
                ++i;
                continue;
            }
            // A number, possibly a fraction such as 2/3
            std::size_t used = 0;
            G4double value = 0.;
            try { value = std::stod(part.substr(i), &used); }
            catch (...) { aError = "cannot read the operation " + aOperation; return false; }
            i += used;
            if (i < part.size() && part[i] == '/') {
                std::size_t usedDen = 0;
                G4double den = 0.;
                try { den = std::stod(part.substr(i + 1), &usedDen); }
                catch (...) { aError = "cannot read the operation " + aOperation; return false; }
                if (den == 0.) { aError = "division by zero in " + aOperation; return false; }
                value /= den;
                i += 1 + usedDen;
            }
            op.t[row] += sign*value;
            sign = 1.;
        }
        ++row;
    }
    if (row != 3) { aError = "an operation needs three components: " + aOperation; return false; }
    fOperations.push_back(op);
    return true;
}

void CrystalStructure::AddCentring(const G4ThreeVector& aTranslation) {
    fCentrings.push_back(aTranslation);
}

void CrystalStructure::SetDebye(G4double aDebyeTemperature, G4double aReferenceTemperature) {
    fDebye = aDebyeTemperature;
    fReference = aReferenceTemperature;
}

void CrystalStructure::AddAtom(G4int aZ, const G4ThreeVector& aFraction) {
    AddSites(aZ, aFraction, nullptr, -1.);
}

void CrystalStructure::AddAtom(G4int aZ, const G4ThreeVector& aFraction,
                               const std::array<G4double, 6>& aBeta) {
    AddSites(aZ, aFraction, &aBeta, -1.);
}

void CrystalStructure::AddAtom(G4int aZ, const G4ThreeVector& aFraction, G4double aMeanSquare) {
    AddSites(aZ, aFraction, nullptr, aMeanSquare);
}

void CrystalStructure::AddSites(G4int aZ, const G4ThreeVector& aFraction,
                                const std::array<G4double, 6>* aBeta, G4double aMeanSquare) {
    const G4Element* element = G4NistManager::Instance()->FindOrBuildElement(aZ);
    const G4double molarMass = element ? element->GetA() : 0.;

    std::vector<Operation> ops = fOperations;
    if (ops.empty()) {
        Operation identity{};
        for (G4int i = 0; i < 3; ++i) identity.w[i][i] = 1.;
        ops.push_back(identity);
    }
    std::vector<G4ThreeVector> centrings = {G4ThreeVector()};
    centrings.insert(centrings.end(), fCentrings.begin(), fCentrings.end());

    for (const Operation& op : ops) {
        G4ThreeVector f;
        for (G4int i = 0; i < 3; ++i)
            f[i] = op.w[i][0]*aFraction.x() + op.w[i][1]*aFraction.y() + op.w[i][2]*aFraction.z() + op.t[i];

        // The tensor of this site: beta' = W beta W^T, then U = A beta' A^T / (2 pi^2)
        std::array<G4double, 9> u{};
        G4bool debye = true;
        if (aBeta != nullptr) {
            const auto& b = *aBeta;
            const G4double beta[3][3] = {{b[0], b[3], b[4]}, {b[3], b[1], b[5]}, {b[4], b[5], b[2]}};
            G4double rotated[3][3] = {};
            for (G4int i = 0; i < 3; ++i)
                for (G4int j = 0; j < 3; ++j)
                    for (G4int k = 0; k < 3; ++k)
                        for (G4int l = 0; l < 3; ++l)
                            rotated[i][j] += op.w[i][k]*beta[k][l]*op.w[j][l];
            for (G4int i = 0; i < 3; ++i)
                for (G4int j = 0; j < 3; ++j) {
                    G4double s = 0.;
                    for (G4int k = 0; k < 3; ++k)
                        for (G4int l = 0; l < 3; ++l)
                            s += fVector[k][i]*rotated[k][l]*fVector[l][j];
                    u[3*i + j] = s/(2.*pi*pi);
                }
            debye = false;
        } else if (aMeanSquare >= 0.) {
            u[0] = u[4] = u[8] = aMeanSquare;
            debye = false;
        }

        for (const G4ThreeVector& c : centrings) {
            const G4ThreeVector g(Wrap(f.x() + c.x()), Wrap(f.y() + c.y()), Wrap(f.z() + c.z()));
            // Skip a site already made by another operation
            G4bool seen = false;
            for (const CrystalSite& s : fSites) {
                G4ThreeVector d = g - s.fraction;
                for (G4int i = 0; i < 3; ++i) d[i] -= std::round(d[i]);
                if (s.z == aZ && Cartesian(d).mag() < 1e-3*angstrom) { seen = true; break; }
            }
            if (seen) continue;
            CrystalSite site;
            site.z = aZ;
            site.molarMass = molarMass;
            site.fraction = g;
            site.meanSquare = u;
            site.debye = debye;
            fSites.push_back(site);
        }
    }
}

//==============================================================================

G4double CrystalStructure::GetVolume() const {
    return std::abs(fVector[0].dot(fVector[1].cross(fVector[2])));
}

G4ThreeVector CrystalStructure::Cartesian(const G4ThreeVector& aFraction) const {
    return aFraction.x()*fVector[0] + aFraction.y()*fVector[1] + aFraction.z()*fVector[2];
}

G4double CrystalStructure::AtomDensity() const {
    return fSites.size()/GetVolume();
}

G4double CrystalStructure::DebyeFactor(G4double aTemperature) const {
    // phi(x)/x + 1/4, with phi(x) = (1/x) Integral_0^x t/(e^t - 1) dt
    const G4double x = fDebye/std::max(aTemperature, 1e-3*kelvin);
    const G4int n = 400;
    G4double sum = 0.;
    for (G4int i = 0; i <= n; ++i) {
        const G4double t = x*i/n;
        const G4double f = (t < 1e-8) ? 1. : t/std::expm1(t);
        sum += f*((i == 0 || i == n) ? 1. : (i % 2 ? 4. : 2.));
    }
    const G4double integral = sum*x/(3.*n);
    return integral/(x*x) + 0.25;
}

G4double CrystalStructure::TransverseMeanSquare(const CrystalSite& aSite, const G4ThreeVector& aAxis,
                                                G4double aTemperature) const {
    if (aSite.debye) {
        // Debye model: <u^2> = 3 hbar^2/(M k theta) (phi(x)/x + 1/4)
        if (fDebye <= 0.) return 0.;
        const G4double mass = aSite.molarMass/(g/mole)*amu_c2;
        return 3.*hbarc*hbarc/(mass*k_Boltzmann*fDebye)*DebyeFactor(aTemperature);
    }
    const G4ThreeVector n = aAxis.unit();
    const auto& u = aSite.meanSquare;
    G4double along = 0.;
    for (G4int i = 0; i < 3; ++i)
        for (G4int j = 0; j < 3; ++j) along += n[i]*u[3*i + j]*n[j];
    G4double ms = 0.5*(u[0] + u[4] + u[8] - along);
    if (fDebye > 0.) ms *= DebyeFactor(aTemperature)/DebyeFactor(fReference);
    return ms;
}

G4double CrystalStructure::ShortestDistance() const {
    G4double best = DBL_MAX;
    for (std::size_t i = 0; i < fSites.size(); ++i)
        for (std::size_t j = i; j < fSites.size(); ++j)
            for (G4int a = -1; a <= 1; ++a)
                for (G4int b = -1; b <= 1; ++b)
                    for (G4int c = -1; c <= 1; ++c) {
                        if (i == j && a == 0 && b == 0 && c == 0) continue;
                        const G4ThreeVector d = fSites[j].fraction - fSites[i].fraction + G4ThreeVector(a, b, c);
                        best = std::min(best, Cartesian(d).mag());
                    }
    return best;
}
