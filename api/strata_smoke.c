/*============================================================================
 * Strata/api/strata_smoke.c
 *
 * Exercises the C ABI the same way the Pascal binding does: create a
 * session, configure the target through UI commands, run a beam
 * asynchronously while draining the log and watching the progress counter,
 * then read the statistics and a histogram back.
 *
 * Deliberately written in plain C with no Geant4 headers in sight: if this
 * compiles and runs, the boundary is clean.
 *==========================================================================*/

#include "strata_api.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#  include <windows.h>
#  define sleep_ms(ms) Sleep(ms)
#else
#  include <unistd.h>
#  define sleep_ms(ms) usleep((ms) * 1000)
#endif

static int failures = 0;

static void check(int condition, const char* what) {
    printf("%-55s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) failures++;
}

static void drain_log(StrataSession* s, int echo) {
    char line[4096];
    int isError = 0;
    while (strata_log_pop(s, line, (int)sizeof(line), &isError)) {
        if (echo) printf("  %s%s\n", isError ? "[err] " : "", line);
    }
}

int main(int argc, char** argv) {
    const long nEvents = (argc > 1) ? atol(argv[1]) : 200;
    const int  nThreads = (argc > 2) ? atoi(argv[2]) : 2;

    printf("strata %s, built against %s\n",
           strata_version(), strata_geant4_version());

    StrataSession* s = strata_create(nThreads);
    check(s != NULL, "strata_create");
    if (s == NULL) return 1;

    check(strata_create(1) == NULL, "second strata_create refused");

    /* --- configure ----------------------------------------------------- */
    check(strata_apply(s, "/control/verbose 0") == STRATA_OK, "/control/verbose");
    check(strata_apply(s, "/run/verbose 0") == STRATA_OK, "/run/verbose");
    check(strata_apply(s, "/strata/geometry/setSizeYZ 10 cm") == STRATA_OK,
          "/strata/geometry/setSizeYZ");
    check(strata_apply(s, "/strata/geometry/layerNumber 2") == STRATA_OK,
          "/strata/geometry/layerNumber");
    check(strata_apply(s, "/strata/geometry/layerThickness 0 2 cm") == STRATA_OK,
          "/strata/geometry/layerThickness 0");
    check(strata_apply(s, "/strata/geometry/layerMaterial 0 G4_WATER") == STRATA_OK,
          "/strata/geometry/layerMaterial 0");
    check(strata_apply(s, "/strata/geometry/layerThickness 1 1 cm") == STRATA_OK,
          "/strata/geometry/layerThickness 1");
    check(strata_apply(s, "/strata/geometry/layerMaterial 1 G4_Al") == STRATA_OK,
          "/strata/geometry/layerMaterial 1");
    check(strata_apply(s, "/strata/physics/addPhysics local") == STRATA_OK,
          "/strata/physics/addPhysics local");

    /* a command that does not exist must be reported, not swallowed */
    check(strata_apply(s, "/strata/not/a/command 1") == STRATA_ERR_COMMAND,
          "unknown command rejected");
    printf("  last error: %s\n", strata_last_error(s));

    /* neither must a value that names nothing: a macro would go on without it */
    {
        const char* wrong[] = {
            "/strata/physics/addPhysics nosuchlist",
            "/strata/geometry/setWorldMat NoSuchMaterial",
            "/strata/geometry/layerMaterial 1 NoSuchMaterial",
            "/strata/geometry/voxelDefinition 5 1 1 1 mm",
            "/strata/geometry/voxelPosition 5 0 0 0 mm",
            "/strata/damage/setEd NoSuchMaterial 40 eV",
            "/strata/damage/setArc NoSuchMaterial -0.5 0.3",
            "/strata/material/addElement Si 1",
            "/strata/material/build",
            "/strata/damage/setEd G4_Si 40 eVV",
            "/run/setCut 1 umm",
            "/strata/rbs/angle 170 degg",
            "/strata/material/print NoSuchMaterial"};
        for (size_t i = 0; i < sizeof(wrong)/sizeof(wrong[0]); ++i)
            check(strata_apply(s, wrong[i]) == STRATA_ERR_COMMAND, wrong[i]);
        check(strstr(strata_last_error(s), "NoSuchMaterial' is not defined") != NULL,
              "the last error says why");
    }

    /* running before initialising is a state error, not a crash */
    check(strata_beam_on(s, 10) == STRATA_ERR_STATE, "beam_on before initialize");

    /* a layer that was never defined is told by name, and can be defined afterwards */
    check(strata_apply(s, "/strata/geometry/layerNumber 3") == STRATA_OK, "one layer more than defined");
    check(strata_initialize(s) != STRATA_OK && strstr(strata_last_error(s), "layer 2") != NULL,
          "initialize names the missing layer");
    check(strata_apply(s, "/strata/geometry/layerNumber 2") == STRATA_OK, "back to the two that are");

    /* a started command reports its result once it is done */
    check(strata_apply_start(s, "/strata/not/a/command 1") == STRATA_OK, "apply_start");
    check(strata_command_wait(s, -1) == STRATA_OK, "command_wait");
    check(strata_command_status(s) == STRATA_ERR_COMMAND, "started unknown command rejected");

    /* initialisation in the background: the engine refuses work meanwhile */
    check(strata_initialize_start(s) == STRATA_OK, "strata_initialize_start");
    if (strata_busy(s) == 1) {
        check(strata_apply(s, "/run/verbose 0") == STRATA_ERR_STATE, "apply refused while busy");
        check(strata_beam_on(s, 10) == STRATA_ERR_STATE, "beam_on refused while busy");
        check(strata_initialize_start(s) == STRATA_ERR_STATE, "second start refused while busy");
    }
    check(strata_command_wait(s, -1) == STRATA_OK, "initialisation finished");
    check(strata_busy(s) == 0, "not busy afterwards");
    check(strata_command_status(s) == STRATA_OK, "initialisation succeeded");
    check(strata_state(s) == STRATA_STATE_INITIALISED, "state == INITIALISED");

    check(strata_apply(s, "/strata/geometry/voxelNumber 2") == STRATA_ERR_COMMAND,
          "no new voxels once the geometry is built");

    /* --- introspection -------------------------------------------------- */
    check(strata_layer_count(s) == 2, "strata_layer_count == 2");
    for (int i = 0; i < strata_layer_count(s); ++i) {
        StrataLayerInfoC layer;
        memset(&layer, 0, sizeof(layer));
        if (strata_get_layer(s, i, &layer) == STRATA_OK) {
            printf("  layer %d: %-12s %8.3f mm  rho=%8.4f  x=[%8.3f,%8.3f] mm\n",
                   i, layer.material, layer.thickness,
                   layer.density, layer.xMin, layer.xMax);
        }
    }
    check(strata_get_layer(s, 99, NULL) == STRATA_ERR_RANGE,
          "strata_get_layer out of range");

    const int nMat = strata_material_count(s);
    check(nMat > 100, "NIST material catalogue populated");
    check(strata_physics_count() > 20, "physics list catalogue populated");
    check(strata_particle_count(s) > 0, "particle table populated");

    {
        /* The command tree: asked for its size first, then read whole */
        const int need = strata_get_command_tree(s, NULL, 0);
        check(need > 1000, "command tree reports its size");
        if (need > 1000) {
            char* tree = (char*)malloc((size_t)need);
            const int again = tree ? strata_get_command_tree(s, tree, need) : 0;
            check(again == need && strlen(tree) == (size_t)(need - 1),
                  "command tree read whole");
            check(tree && strstr(tree, "\nC\t/run/beamOn\t") != NULL,
                  "command tree holds /run/beamOn");
            free(tree);
        }
    }

    /* --- beam ------------------------------------------------------------ */
    check(strata_apply(s, "/gun/particle proton") == STRATA_OK, "/gun/particle");
    check(strata_apply(s, "/gun/energy 100 MeV") == STRATA_OK, "/gun/energy");
    check(strata_apply(s, "/analysis/h1/set 1 100 0 30 mm") == STRATA_OK,
          "/analysis/h1/set 1");

    drain_log(s, 0);

    check(strata_beam_on(s, nEvents) == STRATA_OK, "strata_beam_on");
    check(strata_state(s) == STRATA_STATE_RUNNING ||
          strata_state(s) == STRATA_STATE_INITIALISED, "state during run");

    int polls = 0;
    while (strata_state(s) == STRATA_STATE_RUNNING ||
           strata_state(s) == STRATA_STATE_ABORTING) {
        drain_log(s, 0);
        if ((polls++ % 10) == 0) {
            printf("  progress %5.1f %%  (%ld / %ld events)\n",
                   100.0 * strata_progress(s),
                   strata_events_done(s), strata_events_requested(s));
        }
        sleep_ms(50);
    }
    check(strata_wait(s, 5000) == STRATA_OK, "strata_wait after completion");
    check(strata_run_status(s) == STRATA_OK, "strata_run_status");
    drain_log(s, 0);

    check(strata_events_done(s) == nEvents, "all events accounted for");

    /* --- results --------------------------------------------------------- */
    StrataRunStatsC stats;
    memset(&stats, 0, sizeof(stats));
    check(strata_get_stats(s, &stats) == STRATA_OK, "strata_get_stats");
    check(stats.valid == 1, "stats.valid");
    check(stats.events == nEvents, "stats.events matches request");
    check(strcmp(stats.particle, "proton") == 0, "stats.particle == proton");

    printf("\n  particle            : %s at %.3f MeV\n", stats.particle, stats.beamEnergy);
    printf("  events              : %ld\n", stats.events);
    printf("  projected range     : %.4f +- %.4f mm\n",
           stats.projRange, stats.projRangeRms);
    printf("  energy deposited    : %.4f +- %.4f MeV\n", stats.edep, stats.edepRms);
    printf("  NIEL                : %.6f MeV\n", stats.niel);
    printf("  energy balance      : %.4f MeV\n", stats.energyBalance);
    printf("  track length (q!=0) : %.4f mm\n", stats.trakLenCharged);
    printf("  secondaries / event : %.3f e-, %.3f gamma\n",
           stats.electronPerEvent, stats.gammaPerEvent);
    printf("  Highland theta0     : %.4f mrad\n", stats.mscHighland * 1000.0);

    check(stats.edep > 0.0, "edep > 0");
    /* these protons go through; only the ones that stopped would have a range */
    check(stats.transmitPrimary > 99.99 ? stats.projRange == 0.0
                                        : stats.projRange > 0.0 && stats.projRange < 30.0,
          "projected range only of the primaries that stay");

    /* --- abort ------------------------------------------------------------ */
    /* before Geant4 has begun the run, and twice; the next run is not touched */
    check(strata_beam_on(s, 200000000) == STRATA_OK, "a long run starts");
    check(strata_abort(s) == STRATA_OK, "abort at once");
    check(strata_abort(s) == STRATA_OK || strata_state(s) == STRATA_STATE_INITIALISED,
          "a second abort is not an error");
    if (strata_wait(s, 60000) != STRATA_OK) {
        check(0, "the run stops");
        strata_exit_process(1);
    }
    check(strata_events_done(s) < 200000000, "the run stops");
    check(strata_beam_on(s, nEvents) == STRATA_OK && strata_wait(s, -1) == STRATA_OK
          && strata_events_done(s) == nEvents, "the next one is complete");

    /* --- histogram ------------------------------------------------------- */
    StrataH1InfoC info;
    memset(&info, 0, sizeof(info));
    check(strata_get_h1_info(s, 1, &info) == STRATA_OK, "strata_get_h1_info(1)");
    printf("\n  h1[1] '%s' active=%d nbins=%d range=[%g,%g]\n",
           info.title, info.active, info.nbins, info.xMin, info.xMax);
    check(info.active == 1, "h1[1] active");
    check(info.nbins == 100, "h1[1] has 100 bins");

    double* centres = (double*)malloc(sizeof(double) * (size_t)info.nbins);
    double* heights = (double*)malloc(sizeof(double) * (size_t)info.nbins);
    const int n = strata_get_h1_data(s, 1, centres, heights, NULL, info.nbins);
    check(n == info.nbins, "strata_get_h1_data returned every bin");

    double integral = 0.0, peak = 0.0, peakAt = 0.0;
    for (int i = 0; i < n; ++i) {
        integral += heights[i];
        if (heights[i] > peak) { peak = heights[i]; peakAt = centres[i]; }
    }
    printf("  h1[1] integral=%.4g, peak=%.4g at x=%.3f mm\n",
           integral, peak, peakAt);
    check(integral > 0.0, "h1[1] has content");
    free(centres);
    free(heights);

    /* --- RBS partial spectra ----------------------------------------------- */
    {
        const char* rbs[] = {
            "/strata/geometry/layerMaterial 0 G4_SILICON_DIOXIDE",
            "/gun/particle alpha", "/gun/energy 2 MeV", "/strata/stepMax 5 nm",
            "/strata/rbs/enable true", "/strata/rbs/angle 165 deg",
            "/analysis/h1/set 80 200 0 2 MeV"};
        int ok = 1;
        for (size_t i = 0; i < sizeof(rbs)/sizeof(rbs[0]); ++i)
            if (strata_apply(s, rbs[i]) != STRATA_OK) {
                printf("  %s: %s\n", rbs[i], strata_last_error(s));
                ok = 0;
            }
        check(ok, "RBS set-up commands");
        check(strata_beam_on(s, 200) == STRATA_OK && strata_wait(s, -1) == STRATA_OK,
              "RBS run");

        /* SiO2 gives Si and O in layer 0; the Al behind it is out of reach */
        const int np = strata_rbs_partial_count(s);
        check(np == 3, "three RBS partial spectra");
        StrataRBSPartialC p[3];
        memset(p, 0, sizeof(p));
        for (int k = 0; k < np && k < 3; ++k) strata_get_rbs_partial_info(s, k, &p[k]);
        check(p[0].layer == 0 && p[0].z == 14 && strcmp(p[0].element, "Si") == 0,
              "partial 0 is layer 0 Si");
        check(p[1].layer == 0 && p[1].z == 8 && strcmp(p[1].element, "O") == 0,
              "partial 1 is layer 0 O");
        check(p[2].layer == 1 && p[2].z == 13 && strcmp(p[2].element, "Al") == 0,
              "partial 2 is layer 1 Al");
        check(strata_get_rbs_partial_info(s, np, &p[0]) == STRATA_ERR_RANGE,
              "partial index out of range rejected");

        double c[200], total[200], part[200], sum[200] = {0}, area[3] = {0};
        const int nt = strata_get_h1_data(s, 80, c, total, NULL, 200);
        check(nt == 200, "h1[80] has every bin");
        int same = nt == 200;
        for (int k = 0; k < np && k < 3 && same; ++k) {
            same = strata_get_rbs_partial(s, k, c, part, NULL, 200, NULL) == 200;
            for (int i = 0; i < 200 && same; ++i) {
                sum[i] += part[i];
                area[k] += part[i];
            }
        }
        double worst = 0.0, top = 0.0;
        for (int i = 0; i < 200; ++i) if (total[i] > top) top = total[i];
        for (int i = 0; i < 200 && same; ++i) {
            double d = (sum[i] - total[i])/(top > 0.0 ? top : 1.0);
            if (d < 0.0) d = -d;
            if (d > worst) worst = d;
        }
        printf("  RBS partials: Si %.4g, O %.4g, Al %.4g; |sum - h1[80]|/max = %.2g\n",
               area[0], area[1], area[2], worst);
        check(same && area[0] > 0.0 && area[1] > 0.0 && area[2] == 0.0,
              "Si and O have content, Al none");
        check(same && worst < 1e-9, "partials add up to h1[80]");
    }

    /* --- teardown -------------------------------------------------------- */
    printf("\n  log lines dropped   : %ld\n", strata_log_dropped(s));
    strata_destroy(s);
    printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "PASSED",
           failures, failures == 1 ? "" : "s");

    /* See the comment on strata_exit_process() in strata_api.h: returning
     * normally would run Geant4's static destructors on the wrong thread. */
    strata_exit_process(failures ? 1 : 0);
    return failures ? 1 : 0;
}
