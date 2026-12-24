Changes
=======

## 1.3.1 (2026-12-24)

* **Channeling: the electronic energy loss was too high.** Straggling was
  added to each sub-step as a Gaussian cut at zero, which raised the mean
  loss: near 5 Lindhard angles off the axis, 2 MeV protons lost almost four
  times the amorphous value in Si and 2 MeV He 1.5 times. The loss is now
  drawn from a gamma distribution with the right mean and variance. Aligned
  and near-axis RBS/C spectra change; `strata_channeling_check` tests it.
* **No field until one is set.** Every run had an electric field of value
  zero switched on, so Geant4 propagated all charged tracks through a field.
  That took more steps and time, and changed the NIEL of the lists that use
  Geant4's own nuclear stopping (1 MeV protons in 20 µm of SiO2: 29 % too
  high with `standard_opt4`, 43 % with `standard_opt3`; `standardNR` was not
  affected). `/strata/BField/setValue` also works without
  `/strata/BField/update` now.
* **Crystal temperature between runs.** Changing the target temperature
  after a run kept the thermal vibrations of the first run in the channeling
  model. They follow the temperature now.
* **Voxels as thick as their layer.** Rounding often put them in layer 0,
  with its material and next to no dose. They go in their own layer now, and
  a voxel that is not inside any single layer is reported and not built,
  where it used to be put in layer 0.
* **dpa in layers with their own density or temperature** was zero: the
  displacement constants were looked up under the name of the variant.
* **SRIM tables for heavy ions** were ignored in the same layers, without a
  word. They are used now, scaled by the density (light ions already did),
  and each run ends with the list of the loaded tables and whether they
  were used.
* **RBS with a tilted beam from the window.** The window always sent a sample
  tilt, zero by default, so the exit path was that of a beam at normal
  incidence; an exported macro followed the beam and gave another spectrum.
  The tilt follows the beam unless **Tilt follows the beam** is cleared on the
  RBS tab. `/strata/rbs/followBeam` does it in a macro, and
  `/strata/gun/setDefault` also resets the angle the detector uses.
  Configurations saved with a tilt of zero follow the beam now.
* **Units in macros and configurations.** Importing a macro read the beam
  size, the beam angle and the RBS angles without their units, so 3 nm became
  3 mm, and a unit left out was not always the one Geant4 takes. Units the
  window does not offer are converted: `megavolt/m` was shown as kV/m, a field
  a thousand times too weak. The beam size in 15 example configurations is
  nanometres now, as in their macros.
* **PIXE and Auger electrons in exported macros.** Their switches came after
  `/run/initialize`, where they do nothing, so an exported macro and the
  viewer ran without them.
* **Cuts for one particle** were lost on saving when no other tracking option
  was on. Their boxes no longer depend on **Production cut**.
* **Paths with blanks** work in `/strata/physics/srim/loadTable`, and
  importing a macro keeps them in the names of the output and track files.
* **Channeling starts at the surface.** Geant4 took the first step in a
  crystal as in an amorphous layer: 5 nm with `/strata/stepMax 5 nm`, more
  than 100 nm without a limit. Aligned spectra had a surface peak of that
  thickness, and without a limit the aligned yield and energy loss were far
  too high (minimum yield of Si<100> 40 % against 3 %).
* **Beam on sends what has changed.** In the window, a new beam, material,
  crystal orientation or field was used only after its Apply button, and new
  seeds not until the next session. Production cuts were not sent after
  Initialize, a step limit or kill-secondaries choice could not be taken
  back, and a beam size or field could not be set to zero without a new
  session. All of it goes to the engine with Beam on now; the Apply buttons
  still work, and a value that cannot be read stops the run. A command typed
  by hand stays in force until its page changes.
* `/strata/stepMax 0 nm` removes the step limit.
* **Abort works from the start.** An abort asked for just after Beam on was
  forgotten, and the whole run went ahead.
* **An error inside the engine is reported.** An exception left the engine
  busy for good, and the window waiting. An R33 file with a very long number
  did that; it is refused now.
* **The window survives its engine.** On macOS and Linux the window closed
  with it when the engine died. It says what happened now, keeps the pages and
  can start another engine.
* **Relative paths in the first session** are looked up in the front end's
  current directory, as in later ones, and not where it was started.
* `/strata/geometry/setField` crashed before `/run/initialize` and did nothing
  after it. It works in both places.
* **Values that name nothing are errors.** An unknown physics list, world
  or layer material, material in `/strata/damage/`, voxel, or a refused
  `/strata/material/` command stops a macro with the reason. They were
  reported as done, and an unknown layer material ended the program. The `_hp`
  lists without their data are refused too. The window shows a plain message.
* `/strata/geometry/voxelNumber` refuses more voxels than were built once
  the geometry is. They were not there and had a dose of NaN.
* **Your own macro comes first.** `Strata name.mac` ran the installed example
  of that name even with a `name.mac` in the current directory.
* **Track lengths and steps** in the summary count every step in the target.
  Steps that deposit no energy were left out, so photons and neutrons showed
  a small fraction of their path (0.4 mm for 1 MeV photons in 1 cm of water),
  and steps in the gas around the target were counted.
* **Depth of origin of the secondaries.** Histograms 15 and 124 and 126
  ("all") count every charged secondary of the projectile; those that stopped
  were missing, so they equalled 16, 125 and 127. All six measure depth from
  the entrance face, like 1 and 2, and not from the centre of the target. They
  also work with `/strata/stack/killSecondaries`.
* **Summary of a multilayer.** The dE/dx, stopping power and density from
  the tables are averaged over the thickness; they were added layer by layer
  (1 µm of Si written as four layers gave four times its dE/dx). The Highland
  angle adds the radiation lengths of all layers instead of using the first
  one's.
* **Long runs.** The error of the number of steps was wrong above 46340 steps
  per event, and the counts of steps and secondaries could overflow. The share
  of a voxel is 0, not NaN, when nothing is deposited.
* **A mistyped unit does not end the program.** Commands with a default
  unit, such as `/gun/energy 2 MeVV`, stopped Geant4 with a fatal error, and
  the engine of the window with it. They are refused like any other mistake.
* **Refused commands say why**, not only with a Geant4 code, and neither they
  nor a file that cannot be read or written open the window's crash dialog.
* **Command line.** `Strata --help` works. `Strata` ends with status 1 when a
  macro is missing or stops at a command, and does not go on to the next one;
  it always ended with 0. Unknown options and a wrong `-n` are reported.
* **`neutron_tracking`** (Geant4's cut on neutrons after 10 µs) was never added
  with `qgsp_bic`, `qgsp_bic_hp`, `hadron_therapy` or `hadron_therapy_hp`, and
  added first it kept `qgsp_bic` out. They work together now.
* **Fluorescence is off by default**, as documented, and so is the rest of
  the atomic de-excitation. Most physics lists turned fluorescence on, but
  not `standard_opt0`, and the window turned it off, so a run could differ
  from its exported macro. Macros that need it have to ask for it with
  `/process/em/fluo true`, as `acosta.mac` does now. What is asked for before
  `/strata/physics/addPhysics` is kept too.
* **Track files.** With several threads, the files joined at the end of a run
  were any named like `<name>_t<number>.txt`, so a file of the user with such
  a name was added to the tracks and deleted. Only the files written by the
  run are joined now. The last line of a track file says how many events were
  run (`# events N`), and `strataSpecies.py` uses it for the yields per
  event: it counted the events that left a track, and gave too much for
  short files or rare particles. `--events N` is for the files of before.
* **Damage in channeled ions.** The atoms knocked in channeled steps were
  left out of the NIEL, h1[4], h1[5] and h1[6], so an aligned crystal seemed
  not to be damaged. They count now, from 10 eV, as in `standardNR`.
* **Particles that leave through the sides** of the target are in the
  leakage and in the energy balance, which was short of them, and the summary
  has their energy and the share of the primaries that leave that way.
* **The `dna` lists run.** `dna`, `dna_opt2`, `dna_opt4` and `dna_opt6`
  stopped at `/run/initialize`.
* **Importing a macro without a physics list** gives `standard_opt0`, the one
  it runs with; it gave `standardNR`. The example macros without a list
  (`bichsel`, `gottsch`, `shen1`, `shen2`, `tavora`, `vincour`) name it, and
  their configurations use it too.
* **Closing the window** asks about both the configuration and the macro when
  they have unsaved changes; only the one on the screen was asked for.
* **Geant4 datasets** are unpacked apart and moved to their folder when they
  are complete. One interrupted halfway was taken for installed. A folder
  left like that by an earlier version has to be downloaded again.
* The temporary folders of the Geant4 viewer (`strata-viewer-...`) are deleted
  after a week; they were never deleted.
* The Debian package installs GTK 2, which the window needs.
* **Windows installer.** It replaces nothing while Strata is running: it says
  which file is in use and waits for Strata to be closed. Before, it skipped
  the files in use without a word and left the new version mixed with the old
  one. The uninstaller asks too.
* **Output folder on Windows.** Strata started from its links wrote to its own
  program folder, where a user cannot write. It is now the documents folder.
* **Electric field saved by the window.** Ex and Ey were written in V/m with
  the unit of Ez, so 5 kV/m became 5000 kV/m in the saved configuration and
  in the exported macro; runs from the window were right. Check the
  configurations with a field in kV/m or MV/m that were saved by an earlier
  version.
* **Auger electrons without the cascade.** Geant4 has one switch for both, and
  the window sent the cascade last, so Auger alone did nothing.
* **Projected range.** The primaries that leave the target were counted, at
  the edge of the world: 2 MeV He through 500 nm of Si had a range of 550 nm.
  Only the ones that stop in the target count now, also in h1[3], and the
  summary says how many they are.
* **Datasets in a linked folder.** Downloading a dataset again removes the
  link, not the files it leads to.
* Primaries and cascades can go to one track file, with the same name for
  both. Lines were lost.
* `/run/initialize` with a layer that is not defined says which one, and no
  longer ends the program. The same for a quoted name with a blank in a
  command that takes a unit.
* `Strata -n` is kept when the macro sets another number of threads, as the
  exported ones do.
* **Depth profile of energy.** h1[1] and h1[2] lost the steps that touch a
  face of the target when rounding put their end just outside it, which
  depends on the thickness: 2 MeV He through 2 µm of Si was short of 5.7 %
  with `standard_opt0`, and through 5 µm of nothing. The run summary was
  right. They hold all the energy deposited in the target now, and only that:
  a step in a gas around it is no longer counted.
* **`Strata -g` stays open** when `/run/initialize` finds a layer that is not
  defined: it says which one, and the target can be completed.
* RBS without h1[80] says that the spectrum is not defined, instead of
  `Could not write <name>_rbs.txt`.
* `strata_crystal` and `strata_dedx` refuse arguments that are not what they
  expect. They stopped with an exception, gave `nan`, or used the defaults.
* `tion.mac` has a step limit of 5 nm. With 0.1 µm the 10 keV ions deposited
  12.4 keV, a limit of Geant4 now described in `doc/physics.md`.
* The documentation says that two crystal layers in contact are not in
  register, and which physics lists have nuclear stopping.
* **Energy loss and range of heavy ions, with every list.** Several errors of
  Geant4 11.4 for ions from Li on are corrected in Strata now. **Runs with
  ions other than p, d, t and alpha below about 2 MeV/nucleon (with
  `standardWVI` and `standardATIMA`, at any energy) should be repeated.** For
  He3 only the second point below matters. `doc/physics.md` says what each list
  uses now, and `strata_ions_check` compares them all. What was wrong:
  * `standard_opt3`, `standard_opt4`, `standardSS`, `livermore`, `penelope`,
    `lowenergy` and the hadronic lists: losses 100 to 1000 times too high in
    materials that share an element with another one Strata defines, such as
    Si, SiO2, Cu or Au.
  * `standardNR`, `srim` without a table and `local`, also for He3: losses
    several times too high in targets with an element that has no ICRU 73 table
    (F, Na, Mg, Cl, Cr, Mn, Co and others; so also steel), because the helium
    data were taken for the proton's. These elements are interpolated between
    their neighbours now.
  * The same three lists: too little loss in thin layers. 1.2 MeV C left
    30 keV in 50 nm of Si, not 51; `local` was worse. For ions from K on, the
    loss was that of iron, scaled, and not from the ion's own table: 25 MeV Br
    lost 15 % too much in SiO2.
  * `standardWVI` and `standardATIMA`: ranges ten times too short, or ions
    that lost all their energy at once.
  * `standard_opt0`, `standardGS`, `standard5D` and `standardATIMA`: the energy
    of the delta electrons was taken from the ion and lost (17 % for 12 MeV C
    with the default cut).
  * `standard_opt0`, `standard_opt4` and others: after a change of cut or
    material in the same session, the next run multiplied the loss by the
    square of the ion's charge, and the ions stopped at the surface.
  * All but `standardNR` and `srim`: ranges too short, up to half, because the
    last micrometre was made in one step.
  * The lines *From formulas* of the run summary, RBS and channeling took wrong
    stopping powers for ions above 2 MeV/nucleon.
* **`ionGasModels` does what it says.** It ran as `standard_opt0`, except that
  alphas lost four times too little. Ions from Li on keep the charge state of
  the beam; helium is as in the other lists.
* **`/strata/stack/killSecondaries 1`** added the energy of the secondaries to
  the total only. The depth profiles, the voxels and the NIEL have it too.
* **Energy spectra with a logarithmic axis** (dN/dE) were divided by the width
  of the bins in decades, not in energy. Their label is right now.
* **Range in crystal layers.** The projected range counted every stop of the
  channeling model as the end of the ion: 3.7 µm for 2 MeV alphas in aligned
  Si, not 8.7, and percentages over 100.
* **Macros called from a macro.** When `/run/initialize` was in a macro called
  with `/control/execute`, the window went on as if the engine was not ready.
* **Importing a macro** joins lines that end in `\` or `_`, and of an electric
  and a magnetic field keeps the last one, as the engine does.
* **Deuterons and tritons above 2 MeV/nucleon**: RBS and the lines *From
  formulas* took a stopping power up to 1.7 times too high. A buried layer
  came out too deep: the peak of Au under 20 µm of Si was 0.17 MeV too low with
  10 MeV deuterons.
* **Particles that stop in an electric field** stay where they stop. The field
  moved them on, step by step, to the far face, where they counted as
  transmitted, or the run did not end.
* **Beams in a field** start just inside the world. Slow electrons in a field
  against them were lost before the target.
* **Slow heavy ions that stop in one step** deposited up to 20 % more energy
  than they had with `standard_opt3`, `standard_opt4`, `livermore`,
  `penelope`, `local` and `standardWVI`.

## 1.3.0 (2026-12-17)

### Histograms by particle

* The exit spectra now come in six groups, each with energy, energy
  fluence, space angle and projected angle (plus position and radius for
  transmitted charged particles):

  | Group | Transmitted | Reflected |
  |---|---|---|
  | charged (anything with a charge) | 20-25 | 40-43 |
  | photon | 30-33 | 50-53 |
  | neutron | 34-37 | 54-57 |
  | neutral (anything without a charge) | 90-93 | 94-97 |
  | e-/e+ | 100-105 | 106-109 |
  | ion (proton and heavier nuclei) | 110-115 | 116-119 |

  A particle is counted in every group it belongs to.
* Secondaries at creation are split the same way: e-/e+ (120, 121) and ions
  (122, 123), and the x vertex of each (124 to 127).
* **Changed meaning:** 30 to 33 and 50 to 53, which counted every neutral
  particle except neutrons, now count photons only; 24 and 25 now count
  charged particles only, as their titles always said.
* The example macros and configurations use the new groups where they
  meant electrons or ions (for example the backscattered electrons of
  `hunger.mac` are now h1[106]), and the configurations run on 4 threads.

### Keeping histograms across runs

* `/strata/analysis/h1/keep <id> [label]` keeps a copy of a histogram as
  the last run left it, and `/strata/analysis/h1/clearKept [id]` removes
  copies. The Histograms and RBS tabs draw the copies over the same
  histogram of later runs, with **Keep copy** and **Clear copies** buttons,
  and **Export CSV** adds them as columns. Each copy is also written as
  `<file>_h1_<id>_<label>.txt`. Copies last for the session.
* `rbsc_quartz.mac` and `rbsc_damage.mac` keep their aligned, random and
  damaged spectra this way.

### Code

* The C++ sources are in one folder per module (`run`, `geometry`,
  `materials`, `physics`, `source`, `analysis`, `rbs`, `channeling`,
  `external`), the same under `src/` and `include/`.

## 1.2.0 (2026-12)

Needs Geant4 11.4.3.

### Rutherford backscattering

* The spectrum uses the true scattering angle of each step, straggling on the
  way out, the isotopes of each element at their own mass, and a detector
  dead layer.
* Partial spectra for each layer and element, written beside the total.
* Non-Rutherford cross-sections from R33 files (IBANDL and SigmaCalc),
  including EXFOR notation such as `8-O-16(A,EL)8-O-16`. A table is used as a
  ratio to Rutherford at the true angle of each scattering, and Rutherford
  with screening applies outside its energy range. New commands:
  `/strata/rbs/crossSection/load`, `list`, `clear` and `ibandl`.
* The 1460 elastic-scattering tables of the IBANDL release of 2024-09-25
  (IAEA, CC BY 4.0) are installed with Strata. A macro names one as
  `ibandl:o6a/o6aa0x.r33`, so it works on any machine.
* An **RBS** tab of its own: detector, geometry, resolution and straggling;
  the cross-section tables, with **Suggest from IBANDL...**, which ticks the
  best table for each isotope of the sample; and the comparison with a
  measured spectrum, with an energy calibration and a fit of the charge.
  The spectrum is refreshed live during the run.
* **Preferences → IBANDL Tables**, the environment variable `STRATA_IBANDL`
  or `/strata/rbs/crossSection/ibandl` point to tables kept elsewhere.
* Checked against two SIMNRA fits of Ag and Au implanted in silica: the
  implant peaks agree within 1 %.

### Channeling (RBS/C)

* A layer can be a single crystal: Si, Ge, diamond (`C`), W or alpha-quartz,
  along any axis [u v w], with a tilt and azimuth that can change between
  runs. Strata computes the continuum potential, the field, the electron
  density and the nuclear density of each element of the axis from the
  crystal structure, with thermal vibrations at the target temperature.
* Light ions (p, d, t, 3He, alpha) within five Lindhard angles of the axis
  are followed through the crystal potential. Their stopping and scattering
  depend on where they are in the channel, which gives dechanneling, and the
  backscattering yield of each element is weighted by how close the ion
  passes to its atomic rows.
* Damaged crystals: a profile of displaced atoms against depth, typed in,
  read from a file, or computed from the damage of a previous run with
  `/strata/geometry/crystalDefectFromDamage`.
* In the window: a **Crystal** column on the Geometry tab, whose dialog sets
  the crystal, axis, orientation and displaced atoms. Crystals are saved in
  `.scf` files and macros.
* New tool `strata_crystal`, which prints an axis's atomic strings, well depth
  and Lindhard angle, and compares the model with Geant4's G4CHANNELING data.
* Checked against Si<100> with 2 MeV He (minimum yield 3 %, half-width 0.40
  degrees against Barrett's 0.43), and against aligned and random spectra of
  virgin and Br-irradiated quartz along [0001].

### Other changes

* `srim` physics list: stopping tables loaded for ions heavier than helium now
  reach the transport; `strata_dedx` accepts ion names.
* The window checks for new versions.
* Isotopes and a material viewer; a start box for commands sent before the
  set-up, with completion; remembered folders; configurations imported and
  exported from the macro editor.
* The layer grid edits thickness and density with unit boxes.
* New example macros: `rbs_quartz.mac`, `rbsc_quartz.mac` and
  `rbsc_damage.mac`.

### Fixes

* A tilted beam with a random spot (`/strata/gun/angle` with
  `/strata/gun/rndBeam`) started some primaries outside the world and
  crashed the run.
* RBS: ions too slow to leave the sample were counted with almost no energy
  loss, which gave a large false yield below 100 keV.
* RBS: the R33 reader accepted a (d,p) table as deuteron elastic scattering.
* Elements stored as `G4_Si` by earlier versions are read as `Si`.

### Limitations

* Only axial channeling; planar channeling is not modelled.
* Heavy ions are never channeled, and no damage is counted along channeled
  steps.
* Dechanneling deep in quartz is too strong: beyond about 1.2 um the aligned
  yield comes out higher than measured.
* Only the five built-in crystals; no user-defined crystals yet.
