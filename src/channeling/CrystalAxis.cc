//
// ********************************************************************
// * Strata: a Geant4 application for ion irradiation of layered       *
// * targets.                                                          *
// ********************************************************************
//
/// \file Strata/src/CrystalAxis.cc
/// \brief Continuum model of a crystal axis: the atomic strings projected on
/// the transverse plane, their thermally averaged potential and field (Moliere
/// atoms), the electron density and the nuclear density of each element.

#include "channeling/CrystalAxis.hh"

#include "channeling/CrystalStructure.hh"

#include "G4PhysicalConstants.hh"
#include "G4SystemOfUnits.hh"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>

//==============================================================================
namespace {

using Complex = std::complex<G4double>;

/// Moliere's approximation to the Thomas-Fermi screening function
constexpr G4double kAlpha[3] = {0.1, 0.55, 0.35};
constexpr G4double kBeta[3] = {6.0, 1.2, 0.3};

/// In-place radix-2 FFT of length n (a power of two), with exp(sign*2*pi*i*j*k/n)
void Fft(Complex* aData, G4int aN, G4int aStride, G4double aSign) {
    for (G4int i = 1, j = 0; i < aN; ++i) {
        G4int bit = aN >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(aData[i*aStride], aData[j*aStride]);
    }
    for (G4int len = 2; len <= aN; len <<= 1) {
        const G4double angle = aSign*2.*pi/len;
        const Complex step(std::cos(angle), std::sin(angle));
        for (G4int i = 0; i < aN; i += len) {
            Complex w(1., 0.);
            for (G4int j = 0; j < len/2; ++j) {
                const Complex a = aData[(i + j)*aStride];
                const Complex b = aData[(i + j + len/2)*aStride]*w;
                aData[(i + j)*aStride] = a + b;
                aData[(i + j + len/2)*aStride] = a - b;
                w *= step;
            }
        }
    }
}

/// Inverse transform of an n x n grid of Fourier coefficients, in place
void Fft2(std::vector<Complex>& aGrid, G4int aN) {
    for (G4int r = 0; r < aN; ++r) Fft(&aGrid[r*aN], aN, 1, 1.);
    for (G4int c = 0; c < aN; ++c) Fft(&aGrid[c], aN, aN, 1.);
}


/// Screening length of the atom alone (Thomas-Fermi)
G4double AtomScreening(G4int aZ2) {
    return 0.8853*Bohr_radius/std::cbrt(G4double(aZ2));
}

} // namespace

//==============================================================================

CrystalAxis::CrystalAxis(const CrystalStructure& aCrystal, G4int aU, G4int aV, G4int aW,
                         G4double aTemperature, G4int aZ1, G4int aGrid)
    : fZ1(aZ1), fN(aGrid) {
    if (fN < 16 || (fN & (fN - 1)) != 0) { fError = "the grid must be a power of two, at least 16"; return; }
    if (aU == 0 && aV == 0 && aW == 0) { fError = "the axis [0 0 0] has no direction"; return; }
    if (!FindCell(aCrystal, aU, aV, aW)) return;

    // Atomic strings: each site projected on the transverse plane
    for (const CrystalSite& site : aCrystal.GetSites()) {
        const G4ThreeVector r = aCrystal.Cartesian(site.fraction);
        G4double f1, f2;
        Fractions(r.dot(fE1), r.dot(fE2), f1, f2);
        auto it = std::find(fElementZ.begin(), fElementZ.end(), site.z);
        if (it == fElementZ.end()) {
            fElementZ.push_back(site.z);
            fElementCount.push_back(0);
            it = fElementZ.end() - 1;
        }
        const G4int e = G4int(it - fElementZ.begin());
        ++fElementCount[e];
        String s;
        s.element = e;
        s.x = f1*fP[0][0] + f2*fP[1][0];
        s.y = f1*fP[0][1] + f2*fP[1][1];
        s.meanSquare = aCrystal.TransverseMeanSquare(site, fAxis, aTemperature);
        if (s.meanSquare <= 0.) { fError = "a site of " + aCrystal.GetName() + " has no thermal vibration"; return; }
        fStrings.push_back(s);
    }
    fSmallestAmplitude = DBL_MAX;
    for (const String& s : fStrings) fSmallestAmplitude = std::min(fSmallestAmplitude, std::sqrt(s.meanSquare));

    // Lindhard's angle uses the string with the largest Z2 per length
    for (std::size_t i = 0; i < fStrings.size(); ++i) {
        G4double zSum = 0.;
        for (const String& t : fStrings) {
            G4double dx = t.x - fStrings[i].x, dy = t.y - fStrings[i].y, f1, f2;
            Fractions(dx, dy, f1, f2);
            f1 -= std::round(f1);
            f2 -= std::round(f2);
            if (std::hypot(f1*fP[0][0] + f2*fP[1][0], f1*fP[0][1] + f2*fP[1][1]) < 1e-3*angstrom)
                zSum += fElementZ[t.element];
        }
        fLindhardFactor = std::max(fLindhardFactor, 2.*fZ1*zSum*elm_coupling/fPeriod);
    }

    ComputeGrids();
    fValid = true;
}

//==============================================================================

G4bool CrystalAxis::FindCell(const CrystalStructure& aCrystal, G4int aU, G4int aV, G4int aW) {
    G4int g = std::gcd(std::gcd(std::abs(aU), std::abs(aV)), std::abs(aW));
    const G4ThreeVector axis = (aU/g)*aCrystal.GetVector(0) + (aV/g)*aCrystal.GetVector(1)
                             + (aW/g)*aCrystal.GetVector(2);
    fPeriod = axis.mag();
    fAxis = axis.unit();

    // The projected lattice: its two shortest independent vectors form a basis
    std::vector<G4ThreeVector> projections;
    const G4int range = 6;
    for (G4int i = -range; i <= range; ++i)
        for (G4int j = -range; j <= range; ++j)
            for (G4int k = -range; k <= range; ++k) {
                const G4ThreeVector t = i*aCrystal.GetVector(0) + j*aCrystal.GetVector(1) + k*aCrystal.GetVector(2);
                const G4ThreeVector q = t - t.dot(fAxis)*fAxis;
                if (q.mag() > 1e-6*angstrom) projections.push_back(q);
            }
    if (projections.empty()) { fError = "no transverse lattice"; return false; }
    G4ThreeVector p1 = *std::min_element(projections.begin(), projections.end(),
                                         [](const G4ThreeVector& a, const G4ThreeVector& b) { return a.mag2() < b.mag2(); });
    G4ThreeVector p2;
    G4double best = DBL_MAX;
    for (const G4ThreeVector& q : projections)
        if (p1.cross(q).mag() > 1e-6*p1.mag()*q.mag() && q.mag2() < best) { best = q.mag2(); p2 = q; }
    if (best == DBL_MAX) { fError = "the transverse lattice is one-dimensional"; return false; }
    p2 -= std::round(p1.dot(p2)/p1.mag2())*p1;

    fArea = p1.cross(p2).mag();
    if (std::abs(fArea*fPeriod/aCrystal.GetVolume() - 1.) > 1e-6) {
        fError = "the axis has too long a period for the cell search";
        return false;
    }
    fE1 = p1.unit();
    fE2 = fAxis.cross(fE1);
    if (p2.dot(fE2) < 0.) p2 = -p2;
    fP[0][0] = p1.mag();      fP[0][1] = 0.;
    fP[1][0] = p2.dot(fE1);   fP[1][1] = p2.dot(fE2);
    const G4double det = fP[0][0]*fP[1][1] - fP[1][0]*fP[0][1];
    // Rows of the inverse of the matrix with columns p1, p2
    fInverse[0][0] = fP[1][1]/det;  fInverse[0][1] = -fP[1][0]/det;
    fInverse[1][0] = -fP[0][1]/det; fInverse[1][1] = fP[0][0]/det;
    return true;
}

void CrystalAxis::GetCell(G4double& aP1x, G4double& aP1y, G4double& aP2x, G4double& aP2y) const {
    aP1x = fP[0][0]; aP1y = fP[0][1];
    aP2x = fP[1][0]; aP2y = fP[1][1];
}

void CrystalAxis::Fractions(G4double aX, G4double aY, G4double& aF1, G4double& aF2) const {
    aF1 = fInverse[0][0]*aX + fInverse[0][1]*aY;
    aF2 = fInverse[1][0]*aX + fInverse[1][1]*aY;
    aF1 -= std::floor(aF1);
    aF2 -= std::floor(aF2);
    if (aF1 >= 1. - 1e-12) aF1 = 0.;
    if (aF2 >= 1. - 1e-12) aF2 = 0.;
}

//==============================================================================

void CrystalAxis::ComputeGrids() {
    const G4int n = fN;
    const G4double volume = fArea*fPeriod;
    // Reciprocal vectors b_i with b_i . p_j = 2 pi delta_ij
    const G4double b[2][2] = {{2.*pi*fInverse[0][0], 2.*pi*fInverse[0][1]},
                              {2.*pi*fInverse[1][0], 2.*pi*fInverse[1][1]}};

    std::vector<Complex> u(n*n), fx(n*n), fy(n*n), rho(n*n);
    G4double zTotal = 0.;
    for (const String& s : fStrings) zTotal += fElementZ[s.element];

    for (G4int ih = 0; ih < n; ++ih) {
        const G4int h = (ih < n/2) ? ih : ih - n;
        for (G4int ik = 0; ik < n; ++ik) {
            const G4int k = (ik < n/2) ? ik : ik - n;
            if (h == 0 && k == 0) continue;
            const G4double gx = h*b[0][0] + k*b[1][0];
            const G4double gy = h*b[0][1] + k*b[1][1];
            const G4double g2 = gx*gx + gy*gy;
            Complex uSum(0., 0.), rhoSum(0., 0.);
            for (const String& s : fStrings) {
                const G4int z2 = fElementZ[s.element];
                const G4double damping = std::exp(-0.5*g2*s.meanSquare);
                if (damping < 1e-30) continue;
                const Complex phase = std::polar(1., -(gx*s.x + gy*s.y));
                const G4double aPair = ScreeningLength(fZ1, z2);
                const G4double aAtom = AtomScreening(z2);
                G4double v = 0., f = 0.;
                for (G4int i = 0; i < 3; ++i) {
                    const G4double kp = kBeta[i]/aPair;
                    const G4double ka = kBeta[i]/aAtom;
                    v += kAlpha[i]/(g2 + kp*kp);
                    f += kAlpha[i]*ka*ka/(g2 + ka*ka);
                }
                uSum += 4.*pi*fZ1*z2*elm_coupling*v*damping*phase;
                rhoSum += z2*f*damping*phase;
            }
            const G4int idx = ih*n + ik;
            u[idx] = uSum/volume;
            fx[idx] = Complex(0., -gx)*u[idx];
            fy[idx] = Complex(0., -gy)*u[idx];
            rho[idx] = rhoSum/zTotal;     // relative to the mean density
        }
    }
    rho[0] = Complex(1., 0.);
    Fft2(u, n);
    Fft2(fx, n);
    Fft2(fy, n);
    Fft2(rho, n);

    fU.resize(n*n);
    fFx.resize(n*n);
    fFy.resize(n*n);
    fRhoE.resize(n*n);
    G4double uMin = DBL_MAX, uMax = -DBL_MAX;
    for (G4int i = 0; i < n*n; ++i) {
        fU[i] = u[i].real();
        fFx[i] = fx[i].real();
        fFy[i] = fy[i].real();
        fRhoE[i] = std::max(0., rho[i].real());
        uMin = std::min(uMin, fU[i]);
        uMax = std::max(uMax, fU[i]);
    }
    for (G4double& v : fU) v -= uMin;
    fMaxPotential = uMax - uMin;
}

//==============================================================================

G4double CrystalAxis::Interpolate(const std::vector<G4double>& aGrid, G4double aX, G4double aY) const {
    G4double f1, f2;
    Fractions(aX, aY, f1, f2);
    const G4double s = f1*fN, t = f2*fN;
    G4int i = G4int(s), j = G4int(t);
    const G4double ds = s - i, dt = t - j;
    i %= fN;
    j %= fN;
    const G4int i1 = (i + 1) % fN, j1 = (j + 1) % fN;
    return (1. - ds)*((1. - dt)*aGrid[i*fN + j] + dt*aGrid[i*fN + j1])
         + ds*((1. - dt)*aGrid[i1*fN + j] + dt*aGrid[i1*fN + j1]);
}

G4double CrystalAxis::Potential(G4double aX, G4double aY) const {
    return Interpolate(fU, aX, aY);
}

void CrystalAxis::Force(G4double aX, G4double aY, G4double& aFx, G4double& aFy) const {
    aFx = Interpolate(fFx, aX, aY);
    aFy = Interpolate(fFy, aX, aY);
}

G4double CrystalAxis::ElectronDensity(G4double aX, G4double aY) const {
    return Interpolate(fRhoE, aX, aY);
}

G4double CrystalAxis::NuclearDensity(G4double aX, G4double aY, G4int aElement) const {
    if (aElement < 0 || aElement >= G4int(fElementZ.size())) return 0.;
    G4double f1, f2;
    Fractions(aX, aY, f1, f2);
    const G4double x = f1*fP[0][0] + f2*fP[1][0];
    const G4double y = f1*fP[0][1] + f2*fP[1][1];
    G4double sum = 0.;
    for (const String& s : fStrings) {
        if (s.element != aElement) continue;
        const G4double norm = 1./(2.*pi*s.meanSquare);
        const G4double reach = 49.*s.meanSquare;      // seven standard deviations
        for (G4int i = -1; i <= 1; ++i)
            for (G4int j = -1; j <= 1; ++j) {
                const G4double dx = x - s.x - i*fP[0][0] - j*fP[1][0];
                const G4double dy = y - s.y - i*fP[0][1] - j*fP[1][1];
                const G4double d2 = dx*dx + dy*dy;
                if (d2 < reach) sum += norm*std::exp(-0.5*d2/s.meanSquare);
            }
    }
    return sum*fArea/fElementCount[aElement];
}

void CrystalAxis::NuclearDensities(G4double aX, G4double aY, G4double* aOut) const {
    const std::size_t n = fElementZ.size();
    for (std::size_t e = 0; e < n; ++e) aOut[e] = 0.;
    G4double f1, f2;
    Fractions(aX, aY, f1, f2);
    const G4double x = f1*fP[0][0] + f2*fP[1][0];
    const G4double y = f1*fP[0][1] + f2*fP[1][1];
    for (const String& s : fStrings) {
        const G4double norm = 1./(2.*pi*s.meanSquare);
        const G4double reach = 49.*s.meanSquare;
        for (G4int i = -1; i <= 1; ++i)
            for (G4int j = -1; j <= 1; ++j) {
                const G4double dx = x - s.x - i*fP[0][0] - j*fP[1][0];
                const G4double dy = y - s.y - i*fP[0][1] - j*fP[1][1];
                const G4double d2 = dx*dx + dy*dy;
                if (d2 < reach) aOut[s.element] += norm*std::exp(-0.5*d2/s.meanSquare);
            }
    }
    for (std::size_t e = 0; e < n; ++e) aOut[e] *= fArea/fElementCount[e];
}

void CrystalAxis::CellPoint(G4double aF1, G4double aF2, G4double& aX, G4double& aY) const {
    aX = aF1*fP[0][0] + aF2*fP[1][0];
    aY = aF1*fP[0][1] + aF2*fP[1][1];
}

G4double CrystalAxis::ScreeningLength(G4int aZ1, G4int aZ2) {
    return 0.8853*Bohr_radius/std::sqrt(std::pow(aZ1, 2./3.) + std::pow(aZ2, 2./3.));
}

G4double CrystalAxis::LindhardAngle(G4double aEnergy) const {
    return (aEnergy > 0.) ? std::sqrt(fLindhardFactor/aEnergy) : 0.;
}
