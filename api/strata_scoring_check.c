/*
 * ********************************************************************
 * * Strata: a Geant4 application for ion irradiation of layered       *
 * * targets.                                                          *
 * ********************************************************************
 *
 * \file Strata/api/strata_scoring_check.c
 * \brief The numbers of the run summary against what they have to be.
 *
 * Track lengths and steps, the averages over the layers, and the depth of
 * origin of the secondaries.  Each target needs an engine of its own.
 *
 * STRATA_ENGINE names the engine; STRATA_DATA names the Geant4 datasets.
 */

#include "strata_api.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int gChecks = 0;
static int gFailures = 0;

static void check(int ok, const char* what, double value, double expected) {
    ++gChecks;
    if (!ok) ++gFailures;
    printf("%-58s %-6s (%.5g, expected %.5g)\n", what, ok ? "ok" : "FAILED", value, expected);
}

static int near(double a, double b, double tolerance) {
    return fabs(a - b) <= tolerance*fabs(b);
}

static void apply(StrataSession* s, const char* command) {
    if (strata_apply(s, command) != STRATA_OK) {
        printf("%s\n", strata_last_error(s));
        ++gFailures;
    }
}

/* One more command before the initialisation, or none */
static const char* gExtra = NULL;

/* Layers are "thickness unit material" */
static StrataSession* Open(const char* size, int n, const char* const* thickness, const char* const* material) {
    char line[160];
    int i;
    StrataSession* s = strata_create(2);
    if (s == NULL) {
        printf("no engine: %s\n", strata_last_error(NULL));
        exit(1);
    }
    snprintf(line, sizeof line, "/strata/geometry/setSizeYZ %s", size);
    apply(s, line);
    snprintf(line, sizeof line, "/strata/geometry/layerNumber %d", n);
    apply(s, line);
    for (i = 0; i < n; i++) {
        snprintf(line, sizeof line, "/strata/geometry/layerThickness %d %s", i, thickness[i]);
        apply(s, line);
        snprintf(line, sizeof line, "/strata/geometry/layerMaterial %d %s", i, material[i]);
        apply(s, line);
    }
    apply(s, "/strata/geometry/setWorldMat G4_AIR");
    apply(s, "/strata/physics/addPhysics standard_opt4");
    if (gExtra != NULL) apply(s, gExtra);
    if (strata_initialize(s) != STRATA_OK) {
        printf("%s\n", strata_last_error(s));
        exit(1);
    }
    return s;
}

static StrataRunStatsC Beam(StrataSession* s, const char* particle, const char* energy, long events) {
    char line[160];
    StrataRunStatsC stats;
    memset(&stats, 0, sizeof stats);
    snprintf(line, sizeof line, "/gun/particle %s", particle);
    apply(s, line);
    snprintf(line, sizeof line, "/gun/energy %s", energy);
    apply(s, line);
    if (strata_beam_on(s, events) != STRATA_OK || strata_wait(s, -1) != STRATA_OK
        || strata_get_stats(s, &stats) != STRATA_OK) {
        printf("%s\n", strata_last_error(s));
        ++gFailures;
    }
    return stats;
}

static double Sum(StrataSession* s, int id) {
    double x[100], y[100], sum = 0.;
    int i, n = strata_get_h1_data(s, id, x, y, NULL, 100);
    for (i = 0; i < n; i++) sum += y[i];
    return sum;
}

int main(void) {
    const char* const mm[] = {"1 mm"};
    const char* const water[] = {"G4_WATER"};
    const char* const one[] = {"1 um"};
    const char* const four[] = {"0.1 um", "0.2 um", "0.3 um", "0.4 um"};
    const char* const mixed[] = {"0.1 um", "0.9 um"};
    const char* const silicon[] = {"G4_Si", "G4_Si", "G4_Si", "G4_Si"};
    const char* const gold[] = {"G4_Au"};
    const char* const copper[] = {"G4_Cu"};
    const char* const goldOnSilicon[] = {"G4_Au", "G4_Si"};
    const char* const setup[] = {
        "/analysis/h1/set 11 100 0 1 MeV", "/analysis/h1/set 15 100 0 1 um", "/analysis/h1/set 16 100 0 1 um",
        "/analysis/h1/set 124 100 0 1 um", "/analysis/h1/set 125 100 0 1 um"};
    const char* thick[] = {"70 nm", "500 nm", "1300 nm", "2000 nm"};
    char line[160];
    const char* data = getenv("STRATA_DATA");
    StrataSession* s;
    StrataRunStatsC a, b, g;
    double all, out, mix;
    size_t i;

    if (data != NULL && *data != '\0') strata_set_data_dir(data);

    /* Under 1 % of the photons interact in 1 mm of water, but all of them cross it */
    s = Open("10 cm", 1, mm, water);
    a = Beam(s, "gamma", "1 MeV", 20000);
    check(near(a.trakLenNeutral, 1., 0.03), "photon track length in 1 mm of water (mm)", a.trakLenNeutral, 1.);
    check(a.meanPrimarySteps >= 1., "at least one step per photon", a.meanPrimarySteps, 1.);
    strata_destroy(s);

    s = Open("1 mm", 1, one, silicon);
    apply(s, "/strata/stack/killSecondaries 2");
    for (i = 0; i < sizeof(setup)/sizeof(setup[0]); i++) apply(s, setup[i]);
    a = Beam(s, "proton", "2 MeV", 2000);
    check(near(a.trakLenCharged, 1e-3, 0.01), "proton track length in 1 um of Si, without the world (mm)",
          a.trakLenCharged, 1e-3);
    check(near(a.meanPrimarySteps, a.stepsCharged, 1e-9), "its steps are those of the primary",
          a.meanPrimarySteps, a.stepsCharged);
    /* But for the odd one from the air around the target */
    all = Sum(s, 15);
    check(all > 0. && near(all, Sum(s, 11), 3e-3), "every secondary has a depth of origin", all, Sum(s, 11));
    check(near(Sum(s, 124), a.electronPerEvent, 3e-3), "and every electron", Sum(s, 124), a.electronPerEvent);

    apply(s, "/strata/stack/killSecondaries 0");
    b = Beam(s, "proton", "2 MeV", 2000);
    all = Sum(s, 124);
    out = Sum(s, 125);
    check(out > 0. && out < all, "fewer electrons leave the target than are created", out, all);
    check(near(all, Sum(s, 15), 0.01) && near(out, Sum(s, 16), 0.01), "nearly all charged ones are electrons",
          all, Sum(s, 15));

    /* More steps than the square of an int can take */
    apply(s, "/strata/stack/killSecondaries 2");
    apply(s, "/strata/stepMax 0.02 nm");
    b = Beam(s, "proton", "2 MeV", 40);
    check(b.stepsCharged > 46341. && b.stepsChargedRms > 0., "many steps still have an error",
          b.stepsCharged, 5e4);
    strata_destroy(s);

    /* Particles with the velocity of a proton of 5 MeV, also in the summary */
    s = Open("1 mm", 1, one, silicon);
    b = Beam(s, "proton", "5 MeV", 2000);
    g = Beam(s, "deuteron", "10 MeV", 2000);
    check(near(g.dedxFull, b.dedxFull, 0.01), "dE/dx of 10 MeV deuterons and 5 MeV protons in Si (MeV/mm)",
          g.dedxFull, b.dedxFull);
    g = Beam(s, "triton", "15 MeV", 2000);
    check(near(g.dedxFull, b.dedxFull, 0.01), "and of 15 MeV tritons", g.dedxFull, b.dedxFull);
    strata_destroy(s);

    /* What stops in a field stays there, and a field against the beam lets it in */
    thick[0] = "20 um";
    s = Open("1 mm", 1, thick, silicon);
    apply(s, "/strata/EField/setValue 10 0 0 megavolt/m");
    b = Beam(s, "proton", "1 MeV", 100);
    check(b.transmitPrimary == 0. && b.meanPrimarySteps < 200., "1 MeV protons stop in 20 um of Si in a field (%)",
          b.transmitPrimary, 0.);
    b = Beam(s, "e-", "20 keV", 200);
    check(b.edep > 0.013, "20 keV electrons enter against it (MeV)", b.edep, 0.0155);
    strata_destroy(s);

    /* Cutting a target into layers does not change it */
    s = Open("1 mm", 4, four, silicon);
    b = Beam(s, "proton", "2 MeV", 200);
    strata_destroy(s);
    check(near(b.dedxFull, a.dedxFull, 1e-6), "dE/dx of four layers of Si and of one (MeV/mm)", b.dedxFull, a.dedxFull);
    check(near(b.stopPowerFull, a.stopPowerFull, 1e-6), "their stopping power", b.stopPowerFull, a.stopPowerFull);
    check(near(b.meanDensity, a.meanDensity, 1e-6), "their density", b.meanDensity, a.meanDensity);
    check(near(b.mscHighland, a.mscHighland, 1e-6), "their Highland angle", b.mscHighland, a.mscHighland);

    /* Each layer weighs as much as its thickness */
    s = Open("1 mm", 1, one, gold);
    g = Beam(s, "proton", "2 MeV", 200);
    strata_destroy(s);
    s = Open("1 mm", 2, mixed, goldOnSilicon);
    b = Beam(s, "proton", "2 MeV", 200);
    strata_destroy(s);
    mix = 0.1*g.dedxFull + 0.9*a.dedxFull;
    check(near(b.dedxFull, mix, 1e-6), "dE/dx of 0.1 um of Au on 0.9 um of Si (MeV/mm)", b.dedxFull, mix);
    mix = 0.1*g.meanDensity + 0.9*a.meanDensity;
    check(near(b.meanDensity, mix, 1e-6), "its density", b.meanDensity, mix);
    check(b.mscHighland > a.mscHighland && b.mscHighland < g.mscHighland, "its Highland angle lies between",
          b.mscHighland, a.mscHighland);

    /* The depth profile holds all the energy, up to both faces. Rounding
       at the faces depends on the thickness */
    thick[0] = "70 nm";
    for (i = 0; i < sizeof(thick)/sizeof(thick[0]); i++) {
        s = Open("1 mm", 1, &thick[i], silicon);
        snprintf(line, sizeof line, "/analysis/h1/set 1 100 0 %s", thick[i]);
        apply(s, line);
        snprintf(line, sizeof line, "/analysis/h1/set 2 100 0 %s", thick[i]);
        apply(s, line);
        b = Beam(s, "alpha", "2 MeV", 1000);
        all = (Sum(s, 1) + Sum(s, 2))*atof(thick[i])/100.;
        snprintf(line, sizeof line, "energy in the depth profile of %s of Si (MeV)", thick[i]);
        check(near(all, b.edep, 2e-3), line, all, b.edep);
        strata_destroy(s);
    }

    /* Fluorescence only when it is asked for */
    for (i = 0; i < 2; i++) {
        gExtra = (i == 0) ? NULL : "/process/em/fluo true";
        s = Open("1 mm", 1, one, copper);
        apply(s, "/analysis/h1/set 61 100 0 20 keV");
        Beam(s, "gamma", "20 keV", 20000);
        all = Sum(s, 61);
        if (i == 0) check(all == 0., "no fluorescence by default", all, 0.);
        else check(near(all, 0.011, 0.3), "Cu lines per 20 keV photon with it", all, 0.011);
        strata_destroy(s);
    }

    /* Secondaries that stay where they are born are in the profile too */
    s = Open("1 mm", 1, one, silicon);
    apply(s, "/analysis/h1/set 1 100 0 1 um");
    apply(s, "/analysis/h1/set 2 100 0 1 um");
    apply(s, "/strata/stack/killSecondaries 1");
    b = Beam(s, "proton", "2 MeV", 1000);
    all = (Sum(s, 1) + Sum(s, 2))/100.;
    check(near(all, b.edep, 2e-3), "energy in the depth profile with recorded secondaries (MeV)", all, b.edep);
    strata_destroy(s);

    /* The area of a spectrum per energy does not depend on its axis */
    for (i = 0; i < 2; i++) {
        double x[100], y[100], sum = 0.;
        int k, n;
        s = Open("1 mm", 1, one, silicon);
        apply(s, i == 0 ? "/analysis/h1/set 10 100 0.1 100 keV" : "/analysis/h1/set 10 100 0.1 100 keV log10");
        b = Beam(s, "proton", "2 MeV", 1000);
        n = strata_get_h1_data(s, 10, x, y, NULL, 100);
        for (k = 0; k < n; k++)
            sum += y[k]*(i == 0 ? 0.999 : pow(10., x[k] + 0.015) - pow(10., x[k] - 0.015));
        check(near(sum, 1., 1e-3), i == 0 ? "area of dN/dE, linear axis" : "area of dN/dE, logarithmic axis", sum, 1.);
        strata_destroy(s);
    }

    /* The channeling model hands the ion back many times: its range counts once */
    gExtra = "/strata/geometry/crystal 0 Si 1 0 0";
    thick[0] = "10 um";
    s = Open("1 mm", 1, thick, silicon);
    gExtra = NULL;
    apply(s, "/strata/geometry/crystalOrientation 0 7 11 deg");
    b = Beam(s, "alpha", "2 MeV", 100);
    check(near(b.projRange, 7.6e-3, 0.15), "range of 2 MeV alphas in a tilted crystal of Si (mm)", b.projRange, 7.6e-3);
    strata_destroy(s);

    /* A macro called by another one can initialise the engine */
    s = strata_create(2);
    if (s != NULL) {
        FILE* f = fopen("strata_nested_check.mac", "w");
        if (f != NULL) {
            fprintf(f, "/run/initialize\n");
            fclose(f);
        }
        strata_execute_macro(s, "strata_nested_check.mac");
        remove("strata_nested_check.mac");
        check(strata_state(s) == STRATA_STATE_INITIALISED, "ready after a macro with /run/initialize",
              strata_state(s), STRATA_STATE_INITIALISED);
        strata_destroy(s);
    }

    printf("\n%d checks, %d failures\n", gChecks, gFailures);
    printf("%s\n", gFailures == 0 ? "PASSED" : "FAILED");
    return gFailures == 0 ? 0 : 1;
}
