/*
 * ********************************************************************
 * * Strata: a Geant4 application for ion irradiation of layered       *
 * * targets.                                                          *
 * ********************************************************************
 *
 * \file Strata/api/strata_ions_check.c
 * \brief The energy loss and range of heavy ions with every physics list.
 *
 * The references are the tables of Geant4 (ICRU 73), added by Bragg's rule.
 *
 * STRATA_ENGINE names the engine; STRATA_DATA names the Geant4 datasets.
 */

#include "strata_api.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char* name;
    double carbon;     /* tolerances */
    double bromine;    /* wide for the lists that scale the proton */
} List;

typedef struct {
    const char* material;
    int z, a;
    const char* energy;
    double loss;       /* keV in the first 500 nm */
    double range;      /* um, projected */
} Case;

static int gChecks = 0;
static int gFailures = 0;

static void check(int ok, const char* what, double value, double expected) {
    ++gChecks;
    if (!ok) ++gFailures;
    printf("%-66s %-6s (%.5g, expected %.5g)\n", what, ok ? "ok" : "FAILED", value, expected);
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

/* Two layers, the thinner in front and inside a voxel of its own */
static StrataSession* Open(const char* list, const char* material, const char* front, const char* back) {
    char line[160];
    StrataSession* s = strata_create(2);
    if (s == NULL) {
        printf("no engine: %s\n", strata_last_error(NULL));
        exit(1);
    }
    apply(s, "/strata/geometry/setSizeYZ 10 mm");
    apply(s, "/strata/geometry/layerNumber 2");
    snprintf(line, sizeof line, "/strata/geometry/layerThickness 0 %s", front);
    apply(s, line);
    snprintf(line, sizeof line, "/strata/geometry/layerThickness 1 %s", back);
    apply(s, line);
    snprintf(line, sizeof line, "/strata/geometry/layerMaterial 0 %s", material);
    apply(s, line);
    snprintf(line, sizeof line, "/strata/geometry/layerMaterial 1 %s", material);
    apply(s, line);
    snprintf(line, sizeof line, "/strata/physics/addPhysics %s", list);
    apply(s, line);
    if (strata_initialize(s) != STRATA_OK) {
        printf("%s\n", strata_last_error(s));
        exit(1);
    }
    apply(s, "/analysis/h1/set 1 100 0 0.5 um");
    apply(s, "/analysis/h1/set 2 100 0 0.5 um");
    apply(s, "/strata/random/seeds 1 2");
    return s;
}

static StrataRunStatsC Shoot(StrataSession* s, int z, int a, int q, const char* energy, long events) {
    char line[160];
    StrataRunStatsC stats;
    memset(&stats, 0, sizeof stats);
    apply(s, "/gun/particle ion");
    snprintf(line, sizeof line, "/gun/ion %d %d %d", z, a, q);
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

/* keV in the first 500 nm, from the depth profiles */
static double Front(StrataSession* s) {
    double x[100], y[100], sum = 0.;
    int id, i, n;
    for (id = 1; id <= 2; id++) {
        n = strata_get_h1_data(s, id, x, y, NULL, 100);
        for (i = 0; i < n; i++) sum += y[i];
    }
    return 1e3*sum*0.5/100.;
}

int main(void) {
    const List lists[] = {
        {"standard_opt0", 0.15, 0.5}, {"standard_opt3", 0.10, 0.15}, {"standard_opt4", 0.10, 0.15},
        {"standardSS", 0.10, 0.20}, {"standardWVI", 0.20, 0.35}, {"standardGS", 0.15, 0.5},
        {"standard5D", 0.15, 0.5}, {"standardATIMA", 0.15, 0.5}, {"livermore", 0.10, 0.15},
        {"penelope", 0.10, 0.15}, {"lowenergy", 0.10, 0.20}, {"local", 0.10, 0.15},
        {"standardNR", 0.10, 0.15}, {"srim", 0.10, 0.15}};
    const Case cases[] = {
        {"G4_Si", 6, 12, "12 MeV", 544., 10.95}, {"G4_Si", 35, 79, "25 MeV", 2780., 7.4},
        {"G4_STAINLESS-STEEL", 6, 12, "12 MeV", 1392., 4.40}, {"G4_STAINLESS-STEEL", 35, 79, "25 MeV", 6080., 3.35}};
    char what[160];
    const char* data = getenv("STRATA_DATA");
    StrataSession* s;
    StrataRunStatsC a;
    double e, full, bare;
    size_t i, j;

    if (data != NULL && *data != '\0') strata_set_data_dir(data);

    for (i = 0; i < sizeof(lists)/sizeof(lists[0]); i++) {
        for (j = 0; j < sizeof(cases)/sizeof(cases[0]); j++) {
            const Case* c = &cases[j];
            const double tolerance = (c->z == 6) ? lists[i].carbon : lists[i].bromine;
            if (j%2 == 0) s = Open(lists[i].name, c->material, "500 nm", "50 um");
            a = Shoot(s, c->z, c->a, c->z, c->energy, 100);
            e = Front(s);
            snprintf(what, sizeof what, "%s: %s Z = %d in %s, keV in 500 nm", lists[i].name, c->energy, c->z, c->material);
            check(near(e, c->loss, tolerance), what, e, c->loss);
            snprintf(what, sizeof what, "%s: its range (um)", lists[i].name);
            check(near(1e3*a.projRange, c->range, tolerance), what, 1e3*a.projRange, c->range);
            if (j%2 == 1) strata_destroy(s);
        }
    }

    /* In a thin layer the loss is dE/dx times the thickness, with every list that has the tables */
    for (i = 0; i < sizeof(lists)/sizeof(lists[0]); i++) {
        if (lists[i].bromine > 0.3) continue;
        s = Open(lists[i].name, "G4_Si", "20 nm", "20 nm");
        a = Shoot(s, 6, 12, 6, "1.2 MeV", 400);
        snprintf(what, sizeof what, "%s: 1.2 MeV C in 40 nm of Si (keV)", lists[i].name);
        check(near(1e3*a.edep, 1e3*a.dedxFull*40e-6, 0.05), what, 1e3*a.edep, 1e3*a.dedxFull*40e-6);
        /* The tables end at mercury */
        a = Shoot(s, 80, 202, 80, "40 MeV", 200);
        full = a.edep;
        a = Shoot(s, 81, 205, 81, "40.6 MeV", 200);
        snprintf(what, sizeof what, "%s: thallium loses as much as mercury (keV)", lists[i].name);
        check(near(a.edep, full, 0.05), what, 1e3*a.edep, 1e3*full);
        strata_destroy(s);
    }

    /* What the electrons take is never lost, and new tables are as good as the first ones */
    for (i = 0; i < sizeof(lists)/sizeof(lists[0]); i++) {
        s = Open(lists[i].name, "G4_Si", "0.5 um", "0.5 um");
        apply(s, "/run/setCut 1 mm");
        full = Shoot(s, 6, 12, 6, "12 MeV", 200).edep;
        apply(s, "/run/setCut 1 nm");
        a = Shoot(s, 6, 12, 6, "12 MeV", 200);
        snprintf(what, sizeof what, "%s: 12 MeV C in 1 um of Si, with and without electrons", lists[i].name);
        check(near(a.edep, full, 0.03) && a.electronPerEvent > 50., what, 1e3*a.edep, 1e3*full);
        snprintf(what, sizeof what, "%s: dE/dx from formulas times the thickness (keV)", lists[i].name);
        check(near(1e3*a.edep, a.dedxFull, 0.05), what, 1e3*a.edep, a.dedxFull);
        /* Above 2 MeV per nucleon the models change */
        a = Shoot(s, 6, 12, 6, "30 MeV", 200);
        snprintf(what, sizeof what, "%s: the same at 30 MeV", lists[i].name);
        check(near(1e3*a.edep, a.dedxFull, 0.07), what, 1e3*a.edep, a.dedxFull);
        strata_destroy(s);
    }

    /* An ion that stops in one step leaves its energy, and no more */
    for (i = 0; i < sizeof(lists)/sizeof(lists[0]); i++) {
        s = Open(lists[i].name, "G4_Si", "0.5 um", "0.5 um");
        a = Shoot(s, 18, 40, 18, "5 keV", 200);
        snprintf(what, sizeof what, "%s: energy balance of 5 keV Ar (keV)", lists[i].name);
        check(near(1e3*a.energyBalance, 5., 1e-3), what, 1e3*a.energyBalance, 5.);
        strata_destroy(s);
    }

    /* Chromium has no table: between those of titanium and iron */
    s = Open("standardNR", "G4_Cr", "20 nm", "20 nm");
    a = Shoot(s, 6, 12, 6, "12 MeV", 200);
    check(near(a.edep*1e3/40., 2.4, 0.15), "12 MeV C in Cr, without a table (keV/nm)", a.edep*1e3/40., 2.4);
    /* 3He uses the same tables */
    a = Shoot(s, 2, 3, 2, "2 MeV", 500);
    check(near(a.edep*1e3/40., 0.52, 0.06), "2 MeV 3He in Cr (keV/nm)", a.edep*1e3/40., 0.52);
    strata_destroy(s);

    /* The charge state of the beam, in a gas */
    s = Open("ionGasModels", "G4_N", "0.5 mm", "0.5 mm");
    bare = Shoot(s, 6, 12, 6, "12 MeV", 200).edep;
    e = Shoot(s, 6, 12, 1, "12 MeV", 200).edep;
    check(e > 0. && bare > 20.*e, "ionGasModels: bare C against C+ in 1 mm of N2", bare/e, 36.);
    strata_destroy(s);

    printf("\n%d checks, %d failures\n", gChecks, gFailures);
    printf("%s\n", gFailures == 0 ? "PASSED" : "FAILED");
    return gFailures == 0 ? 0 : 1;
}
