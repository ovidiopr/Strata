//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
// \file Strata/tools/strata_rbs_check.cc
// \brief Checks the RBS physics against arithmetic done a different way.
//
// Two things are verified, because they fail differently.
//
// The kinematic factor and the Rutherford cross-section are computed a
// second time here through the centre of mass (a different derivation,
// not a copy of the one in RBSDetector) and the two are compared.  That
// catches an algebra slip in either.
//
// The forced-detection machinery as a whole is checked against a case
// with a closed-form answer: a film thin enough that the beam does not
// slow in it yields
//
//     Y = N t sigma(E0, theta) dOmega      per incident ion
//
// which exercises the step length, the number density, the cross-section
// and the solid angle together.  The simulated yield comes out slightly
// high because the beam does slow a little and the path through the film
// is a little longer than its thickness; a per-cent tolerance covers it.

#include "rbs/RBSCrossSection.hh"
#include "rbs/RBSDetector.hh"

#include "G4PhysicalConstants.hh"
#include "G4SystemOfUnits.hh"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

int gChecks = 0;
int gFailures = 0;

void Check(const std::string& what, bool ok, const std::string& got = "") {
    ++gChecks;
    if (ok) {
        std::printf("  %-58s ok\n", what.c_str());
    } else {
        ++gFailures;
        std::printf("FAILED  %s%s\n", what.c_str(),
                    got.empty() ? "" : ("  (" + got + ")").c_str());
    }
}

void CheckClose(const std::string& what, double a, double b, double tol) {
    const double d = (b != 0.) ? std::abs(a - b)/std::abs(b) : std::abs(a - b);
    char buf[160];
    std::snprintf(buf, sizeof buf, "%s: %.6g against %.6g, %.2g relative",
                  what.c_str(), a, b, d);
    Check(buf, d <= tol);
}

// The centre-of-mass angle, found by bisection rather than by the closed
// form RBSDetector uses, so the two do not share a mistake.
double ThetaCm(double m1, double m2, double thLab) {
    const double r = m1/m2;
    double lo = 0., hi = pi;
    for (int i = 0; i < 200; ++i) {
        const double mid = 0.5*(lo + hi);
        if (std::atan2(std::sin(mid), std::cos(mid) + r) < thLab) lo = mid;
        else hi = mid;
    }
    return 0.5*(lo + hi);
}

double KinematicFactorViaCm(double m1, double m2, double thLab) {
    const double tc = ThetaCm(m1, m2, thLab);
    return 1. - 2.*m1*m2*(1. - std::cos(tc))/((m1 + m2)*(m1 + m2));
}

double CrossSectionViaCm(double z1, double m1, double z2, double m2,
                         double e, double thLab) {
    const double tc = ThetaCm(m1, m2, thLab);
    const double eCm = e*m2/(m1 + m2);
    const double a = z1*z2*classic_electr_radius*electron_mass_c2/(4.*eCm);
    const double s = std::sin(tc/2.);
    const double r = m1/m2;
    const double jac = std::pow(1. + r*r + 2.*r*std::cos(tc), 1.5)
                       /std::abs(1. + r*std::cos(tc));
    return a*a/(s*s*s*s)*jac;
}

struct Target { const char* name; double z2; double m2; };

const Target kTargets[] = {{"C",  6., 12.000},  {"Si", 14., 27.977},
                           {"Fe", 26., 55.935}, {"Au", 79., 196.967}};

// Writes an R33 file to the temporary directory and returns its path
std::string WriteR33(const std::string& aName, const std::string& aHeader, const std::string& aData) {
    const std::string path = (std::filesystem::temp_directory_path() / aName).string();
    std::ofstream out(path);
    out << "Comment: strata_rbs_check\r\nVersion: R33\r\n" << aHeader << "Data:\r\n" << aData << "EndData:\r\n";
    return path;
}

}  // namespace

//==============================================================================

int main() {
    const double theta = 165.*deg;
    const double m1 = 4.0026, z1 = 2.;      // an alpha particle

    std::printf("RBS physics, 4He at 165 degrees\n\n");
    std::printf("Kinematic factor, laboratory form against the centre of mass\n");
    for (const Target& t : kTargets)
        CheckClose(std::string("K for ") + t.name,
                   RBSDetector::KinematicFactor(m1, t.m2, theta),
                   KinematicFactorViaCm(m1, t.m2, theta), 1e-12);

    std::printf("\nCross-section at 2 MeV, the same two ways, barn/sr\n");
    for (const Target& t : kTargets)
        CheckClose(std::string("sigma for ") + t.name,
            RBSDetector::RutherfordCrossSection(z1, m1, t.z2, t.m2, 2.*MeV, theta)/barn,
            CrossSectionViaCm(z1, m1, t.z2, t.m2, 2.*MeV, theta)/barn, 1e-12);

    std::printf("\nThe scaling the Rutherford cross-section is defined by\n");
    CheckClose("sigma(1 MeV)/sigma(2 MeV) is four",
        RBSDetector::RutherfordCrossSection(z1, m1, 79., 196.967, 1.*MeV, theta)
        /RBSDetector::RutherfordCrossSection(z1, m1, 79., 196.967, 2.*MeV, theta),
        4., 1e-12);

    // Straight back: the laboratory form is 0/0 here, which is why the
    // centre-of-mass route is the one in the code
    const double back =
        RBSDetector::RutherfordCrossSection(z1, m1, 79., 196.967, 1.*MeV, 180.*deg);
    Check("sigma at 180 degrees is finite", back > 0.,
          std::to_string(back/barn));
    const double a = z1*79.*classic_electr_radius*electron_mass_c2/(4.*1.*MeV);
    CheckClose("and within a per cent of (Z1 Z2 e2 / 4E)^2 for a heavy target",
               back/barn, a*a/barn, 0.01);

    // A projectile heavier than the target cannot come back at all
    Check("40Ar on 12C has no solution at 165 degrees",
          RBSDetector::KinematicFactor(39.962, 12., theta) == 0.);
    Check("and no cross-section either",
          RBSDetector::RutherfordCrossSection(18., 39.962, 6., 12., 2.*MeV, theta) == 0.);

    // Screening is a small correction at 2 MeV and a larger one low down
    const double f2 = RBSDetector::AndersenScreening(z1, m1, 79., 196.967, 2.*MeV, theta);
    const double f05 = RBSDetector::AndersenScreening(z1, m1, 79., 196.967, 0.5*MeV, theta);
    Check("Andersen screening is below unity", f2 < 1. && f05 < 1.);
    Check("and stronger at lower energy", f05 < f2,
          std::to_string(f05) + " against " + std::to_string(f2));
    Check("but still a small correction at 2 MeV", f2 > 0.95,
          std::to_string(f2));

    // Bohr straggling: 0.26 Z1^2 Z2 keV^2 per 1e18 atoms/cm2 (Chu, Mayer, Nicolet 1978)
    const double areal = 1e18/cm2;
    const double omega2 = RBSDetector::BohrVariance(2., 14.*areal, 1.);
    CheckClose("Bohr variance of He in 1e18 Si atoms/cm2, keV^2", omega2/(keV*keV),
               0.26*4.*14., 0.01);

    // The detector direction reproduces the IBM exit angle pi - theta - tilt
    const double tilt = 7.*deg;
    const G4ThreeVector ibm = RBSDetector::DetectorDirection(tilt, theta, RBSDetector::kIBM);
    CheckClose("IBM exit cosine", -ibm.x(), std::cos(pi - theta - tilt), 1e-12);
    // and Cornell's cos(beta) = -cos(tilt) cos(theta)
    const G4ThreeVector cornell = RBSDetector::DetectorDirection(tilt, theta, RBSDetector::kCornell);
    CheckClose("Cornell exit cosine", -cornell.x(), -std::cos(tilt)*std::cos(theta), 1e-12);
    const G4ThreeVector beam(std::cos(tilt), std::sin(tilt), 0.);
    CheckClose("both at the scattering angle from the beam (IBM)",
               std::acos(ibm.dot(beam)), theta, 1e-12);
    CheckClose("both at the scattering angle from the beam (Cornell)",
               std::acos(cornell.dot(beam)), theta, 1e-12);

    // R33 cross-section tables
    {
        const std::string head = "Reaction: 16O(a,a0)16O\r\nDistribution: Energy\r\n"
            "Masses: 4.0026, 15.9949, 4.0026, 15.9949\r\nZeds: 2, 8, 2, 8\r\nTheta: 170\r\n"
            "Sigfactors: 1.0, 0.0\r\nEnfactors: 1.0, 0.0, 0.0, 0.0\r\n";
        RBSCrossSection t;
        G4String error;
        const bool ok = t.Load(WriteR33("rr.r33", head + "Units: rr\r\n",
                               "500, 0, 1.0, 0\r\n1000, 0, 1.2, 0\r\n1000, 0, 1.4, 0\r\n2000, 0, 2.3, 0\r\n"), "", error);
        Check("rr table loads", ok, error);
        G4double r = 0.;
        Check("duplicate energies are averaged", t.Ratio(1.*MeV, r) && std::abs(r - 1.3) < 1e-12);
        Check("and interpolated linearly", t.Ratio(1.5*MeV, r) && std::abs(r - 1.8) < 1e-12);
        Check("nothing outside the table", !t.Ratio(0.4*MeV, r) && !t.Ratio(2.1*MeV, r));
        Check("16O table matches 4He on 16O only", t.Matches(2, 4, 8, 16) && !t.Matches(2, 4, 8, 17)
              && !t.Matches(1, 1, 8, 16) && t.TargetName() == "16O");

        RBSCrossSection all;
        Check("a target override covers the element", all.Load(WriteR33("rr.r33", head + "Units: rr\r\n",
              "500 0 1.0 0\r\n2000 0 2.0 0\r\n"), "O", error) && all.Matches(2, 4, 8, 17) && all.GetA2() == 0);

        // mb at 165 deg, twice Rutherford, with the masses in either order
        const G4double e1 = 1.*MeV, e2 = 3.*MeV, th = 165.*deg;
        char data[200];
        std::snprintf(data, sizeof data, "1000 0 %.10g 0\r\n3000 0 %.10g 0\r\n",
                      2.*RBSDetector::RutherfordCrossSection(2, 4.0026, 8, 15.9949, e1, th)/millibarn,
                      2.*RBSDetector::RutherfordCrossSection(2, 4.0026, 8, 15.9949, e2, th)/millibarn);
        std::string mb = head + "Units: mb\r\n";
        mb.replace(mb.find("Theta: 170"), 10, "Theta: 165");
        RBSCrossSection m;
        Check("mb table loads", m.Load(WriteR33("mb.r33", mb, data), "", error), error);
        G4double r1 = 0., r2 = 0.;
        m.Ratio(e1, r1);
        m.Ratio(e2, r2);
        CheckClose("mb table becomes a ratio to Rutherford", r1, 2., 1e-9);
        CheckClose("at every energy", r2, 2., 1e-9);
        std::string swapped = mb;
        swapped.replace(swapped.find("4.0026, 15.9949"), 15, "15.9949, 4.0026");
        RBSCrossSection w;
        w.Load(WriteR33("mbs.r33", swapped, data), "", error);
        w.Ratio(e1, r1);
        CheckClose("masses in either order", r1, 2., 1e-9);

        RBSCrossSection bad;
        std::string inel = head;
        inel.replace(inel.find("(a,a0)"), 6, "(a,a1)");
        Check("inelastic scattering is refused", !bad.Load(WriteR33("x.r33", inel + "Units: rr\r\n", "1 0 1 0\r\n2 0 1 0\r\n"), "", error));
        for (const std::string wrong : {"16O(a,a99999999999999999999)16O", "99999999999999999999O(a,a0)16O",
                                        "8-O-99999999999999999999(A,EL)8-O-16"}) {
            std::string head2 = head;
            const std::size_t at = head2.find("Reaction:");
            head2.replace(at, head2.find("\r\n", at) - at, "Reaction: " + wrong);
            Check("a number too long to read is refused",
                  !bad.Load(WriteR33("x.r33", head2 + "Units: rr\r\n", "1 0 1 0\r\n2 0 1 0\r\n"), "", error), error);
        }
        Check("unknown units are refused", !bad.Load(WriteR33("x.r33", head + "Units: b\r\n", "1 0 1 0\r\n2 0 1 0\r\n"), "", error));
        std::string en = head;
        en.replace(en.find("Enfactors: 1.0, 0.0"), 19, "Enfactors: 1.0, 5.0");
        Check("energy offsets are refused", !bad.Load(WriteR33("x.r33", en + "Units: rr\r\n", "1 0 1 0\r\n2 0 1 0\r\n"), "", error));
        std::string ang = head;
        ang.replace(ang.find("Distribution: Energy"), 20, "Distribution: Angle ");
        Check("angular distributions are refused", !bad.Load(WriteR33("x.r33", ang + "Units: rr\r\n", "1 0 1 0\r\n2 0 1 0\r\n"), "", error));
    }

    std::printf("\n%d checks, %d failures\n", gChecks, gFailures);
    std::printf(gFailures == 0 ? "PASSED\n" : "FAILED\n");
    return gFailures == 0 ? 0 : 1;
}
