//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/src/RBSCrossSection.cc
/// \brief Non-Rutherford elastic cross-section read from an R33 file.

#include "rbs/RBSCrossSection.hh"

#include "rbs/RBSDetector.hh"

#include "G4Element.hh"
#include "G4NistManager.hh"
#include "G4SystemOfUnits.hh"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <utility>

//==============================================================================
namespace {

/// Copy without surrounding blanks
std::string Clean(const std::string& aText) {
    std::size_t a = aText.find_first_not_of(" \t\r\n");
    std::size_t b = aText.find_last_not_of(" \t\r\n");
    std::string s = (a == std::string::npos) ? "" : aText.substr(a, b - a + 1);
    return s;
}

std::string Lower(std::string aText) {
    for (char& c : aText) c = char(std::tolower(static_cast<unsigned char>(c)));
    return aText;
}

/// Digits as a number; far too many of them are just a large one
G4int ToInt(const std::string& aDigits) {
    return aDigits.size() > 9 ? 999999999 : std::atoi(aDigits.c_str());
}

/// Numbers in a list separated by commas or blanks
std::vector<G4double> Numbers(const std::string& aText) {
    std::string s = aText;
    std::replace(s.begin(), s.end(), ',', ' ');
    std::istringstream in(s);
    std::vector<G4double> out;
    G4double v;
    while (in >> v) out.push_back(v);
    return out;
}

/// Z and A of a nuclide such as "16O", "O", "natO", "4He", "a", "p" or "d"; A = 0 when natural
G4bool Nuclide(std::string aText, G4int& aZ, G4int& aA) {
    aText = Clean(aText);
    const std::string low = Lower(aText);
    if (low == "a" || low == "alpha") { aZ = 2; aA = 4; return true; }
    if (low == "p") { aZ = 1; aA = 1; return true; }
    if (low == "d") { aZ = 1; aA = 2; return true; }
    if (low == "t") { aZ = 1; aA = 3; return true; }
    if (low == "he3") { aZ = 2; aA = 3; return true; }
    // EXFOR form Z-SYM-A, with A = 0 for the natural element
    const std::size_t d1 = aText.find('-'), d2 = aText.find('-', d1 + 1);
    if (d1 != std::string::npos && d2 != std::string::npos && d1 > 0
        && std::isdigit(static_cast<unsigned char>(aText[0]))) {
        const std::string tail = aText.substr(d2 + 1);
        std::size_t n = 0;
        while (n < tail.size() && std::isdigit(static_cast<unsigned char>(tail[n]))) ++n;
        if (n == 0) return false;
        aText = (ToInt(tail.substr(0, n)) > 0 ? tail.substr(0, n) : std::string())
                + aText.substr(d1 + 1, d2 - d1 - 1);
    }
    if (low.rfind("nat", 0) == 0) aText = aText.substr(3);
    std::size_t i = 0;
    while (i < aText.size() && std::isdigit(static_cast<unsigned char>(aText[i]))) ++i;
    aA = (i > 0) ? ToInt(aText.substr(0, i)) : 0;
    if (aA > 300) return false;
    std::string symbol = aText.substr(i);
    while (!symbol.empty() && !std::isalpha(static_cast<unsigned char>(symbol.back()))) symbol.pop_back();
    if (symbol.empty()) return false;
    symbol[0] = char(std::toupper(static_cast<unsigned char>(symbol[0])));
    for (std::size_t k = 1; k < symbol.size(); ++k)
        symbol[k] = char(std::tolower(static_cast<unsigned char>(symbol[k])));
    aZ = G4NistManager::Instance()->GetZ(symbol);
    return aZ > 0;
}

/// Mass in u: the listed mass nearest to A, else A itself, else the element's mean mass
G4double MassOf(G4int aZ, G4int aA, const std::vector<G4double>& aMasses) {
    G4double best = 0.;
    for (std::size_t i = 0; i < aMasses.size() && i < 2; ++i)
        if (aA > 0 && std::abs(aMasses[i] - aA) < 0.5) best = aMasses[i];
    if (best > 0.) return best;
    if (aA > 0) return G4double(aA);
    return G4NistManager::Instance()->GetAtomicMassAmu(aZ);
}

}  // namespace

//==============================================================================

G4bool RBSCrossSection::Load(const G4String& aPath, const G4String& aTarget,
                             G4String& aError) {
    std::ifstream in(aPath);
    if (!in) {
        aError = "cannot open " + aPath;
        return false;
    }

    std::string reaction, units = "mb", distribution = "energy";
    std::vector<G4double> masses, zeds, sigfactors{1., 0.}, enfactors{1., 0., 0., 0.};
    G4double theta = -1.;
    std::vector<std::pair<G4double, G4double>> points;
    G4bool inData = false;
    std::string line;
    while (std::getline(in, line)) {
        const std::string text = Clean(line);
        if (inData) {
            const std::string low = Lower(text);
            if (low.rfind("enddata", 0) == 0 || low.rfind("end data", 0) == 0
                || low.rfind("end_data", 0) == 0) break;
            const std::vector<G4double> v = Numbers(text);
            if (v.size() >= 3) points.emplace_back(v[0], v[2]);
            continue;
        }
        const std::size_t colon = text.find(':');
        if (colon == std::string::npos) continue;
        const std::string key = Lower(Clean(text.substr(0, colon)));
        const std::string value = Clean(text.substr(colon + 1));
        if (key == "reaction") reaction = value;
        else if (key == "masses") masses = Numbers(value);
        else if (key == "zeds") zeds = Numbers(value);
        else if (key == "theta") theta = Numbers(value).empty() ? -1. : Numbers(value)[0];
        else if (key == "units") units = Lower(value);
        else if (key == "distribution") distribution = Lower(value);
        else if (key == "sigfactors" || key == "sigma factors") sigfactors = Numbers(value);
        else if (key == "enfactors" || key == "energy factors") enfactors = Numbers(value);
        else if (key == "data") {
            inData = true;
            const std::vector<G4double> v = Numbers(value);
            if (v.size() >= 3) points.emplace_back(v[0], v[2]);
        }
    }

    // Only what Strata can use: an energy distribution of elastic scattering
    if (distribution != "energy") {
        aError = "only 'Distribution: Energy' is supported, not '" + distribution + "'";
        return false;
    }
    if (units != "mb" && units != "rr") {
        aError = "units must be 'mb' or 'rr', not '" + units + "'";
        return false;
    }
    if (theta <= 0. || theta >= 180.) {
        aError = "no valid Theta";
        return false;
    }
    for (std::size_t i = 1; i < enfactors.size(); ++i)
        if (enfactors[i] != 0.) {
            aError = "Enfactors other than (factor, 0, 0, 0) are not supported";
            return false;
        }
    if (points.size() < 2) {
        aError = "fewer than two data points";
        return false;
    }

    // Projectile and target from the reaction, e.g. 16O(a,a0)16O
    const std::size_t open = reaction.find('('), comma = reaction.find(',');
    G4int z1 = 0, a1 = 0, z2 = 0, a2 = 0;
    if (open == std::string::npos || comma == std::string::npos || comma < open
        || !Nuclide(reaction.substr(open + 1, comma - open - 1), z1, a1)
        || !Nuclide(reaction.substr(0, open), z2, a2)) {
        aError = "cannot read the reaction '" + reaction + "'";
        return false;
    }
    if (!aTarget.empty() && !Nuclide(aTarget, z2, a2)) {
        aError = "unknown target '" + aTarget + "'";
        return false;
    }
    if (zeds.size() >= 2 && (G4int(zeds[0]) != z1 || G4int(zeds[1]) != z2)
        && aTarget.empty()) {
        aError = "Zeds do not match the reaction '" + reaction + "'";
        return false;
    }
    // Elastic only: the outgoing particle is the projectile, left in level 0 (a, a0, 4He)
    const std::size_t close = reaction.find(')');
    std::string out = (close == std::string::npos) ? "" : Clean(reaction.substr(comma + 1, close - comma - 1));
    std::string level;
    const std::size_t last = out.find_last_not_of("0123456789");
    if (last != std::string::npos && last + 1 < out.size()
        && std::isalpha(static_cast<unsigned char>(out[last]))) {
        level = out.substr(last + 1);
        out.erase(last + 1);
    }
    G4int z3 = 0, a3 = 0;
    // EXFOR writes elastic scattering as EL
    if (Lower(out) == "el") { z3 = z1; a3 = a1; }
    else if (out.empty() || !Nuclide(out, z3, a3)) z3 = -1;
    // Same charge is not enough: (d,p) keeps Z = 1
    if (z3 != z1 || (a1 > 0 && a3 > 0 && a3 != a1)
        || (!level.empty() && ToInt(level) != 0)) {
        aError = "'" + reaction + "' is not elastic scattering of the projectile";
        return false;
    }

    // Ratio to Rutherford at the file's own angle, sorted, duplicates averaged
    const G4double m1 = MassOf(z1, a1, masses);
    const G4double m2 = MassOf(z2, a2, {masses.size() > 1 ? masses[1] : 0., masses.empty() ? 0. : masses[0]});
    const G4double angle = theta*deg;
    const G4double sigScale = sigfactors.empty() ? 1. : sigfactors[0];
    const G4double enScale = enfactors.empty() ? 1. : enfactors[0];
    std::vector<std::pair<G4double, G4double>> ratio;
    for (const auto& p : points) {
        const G4double e = p.first*enScale*keV;
        G4double r = p.second*sigScale;
        if (units == "mb") {
            const G4double rutherford = RBSDetector::RutherfordCrossSection(z1, m1, z2, m2, e, angle);
            if (rutherford <= 0.) continue;
            r *= millibarn/rutherford;
        }
        if (e > 0. && r >= 0.) ratio.emplace_back(e, r);
    }
    std::sort(ratio.begin(), ratio.end());
    fEnergy.clear();
    fRatio.clear();
    for (std::size_t i = 0; i < ratio.size();) {
        std::size_t j = i;
        G4double sum = 0.;
        while (j < ratio.size() && ratio[j].first == ratio[i].first) sum += ratio[j++].second;
        fEnergy.push_back(ratio[i].first);
        fRatio.push_back(sum/G4double(j - i));
        i = j;
    }
    if (fEnergy.size() < 2) {
        aError = "fewer than two usable data points";
        return false;
    }

    fPath = aPath;
    fReaction = reaction;
    fZ1 = z1;
    fA1 = a1;
    fZ2 = z2;
    fA2 = a2;
    fTheta = angle;
    return true;
}

//==============================================================================

G4bool RBSCrossSection::Ratio(G4double aEnergy, G4double& aRatio) const {
    if (fEnergy.empty() || aEnergy < fEnergy.front() || aEnergy > fEnergy.back()) return false;
    const auto it = std::upper_bound(fEnergy.begin(), fEnergy.end(), aEnergy);
    const std::size_t i = std::min<std::size_t>(std::size_t(it - fEnergy.begin()), fEnergy.size() - 1);
    const std::size_t j = (i == 0) ? 0 : i - 1;
    const G4double de = fEnergy[i] - fEnergy[j];
    const G4double f = (de > 0.) ? (aEnergy - fEnergy[j])/de : 0.;
    aRatio = fRatio[j] + f*(fRatio[i] - fRatio[j]);
    return true;
}

G4bool RBSCrossSection::Matches(G4int aZ1, G4int aA1, G4int aZ2, G4int aA2) const {
    return aZ1 == fZ1 && aA1 == fA1 && aZ2 == fZ2 && (fA2 == 0 || aA2 == fA2);
}

G4String RBSCrossSection::TargetName() const {
    const G4Element* el = G4NistManager::Instance()->FindOrBuildElement(fZ2);
    const std::string symbol = (el != nullptr) ? std::string(el->GetSymbol()) : std::to_string(fZ2);
    return (fA2 > 0) ? G4String(std::to_string(fA2) + symbol) : G4String(symbol);
}
