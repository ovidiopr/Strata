# Strata commands

Everything Strata does can be set with Geant4 macro commands. The panels of
the window send the same commands, so a set-up can be prepared either way.

A command that cannot be carried out (an unknown material or physics list, a
layer that does not exist) is refused with the reason, and the macro stops
there. `Strata name.mac` runs the file in the current directory; if there is
none, the one in its `macros` folder or among the installed examples.

`Strata --help` lists the options. The exit status is 0 when every macro ran
to its end, 1 when one was not found or stopped at a command (the ones after
it are not run), and 2 when the arguments are wrong.

Write numbers with a decimal point. Geant4 reads `2,5 MeV` as 2 MeV without a
message.

---

## Geometry

The target is a stack of layers, each of one material, normal to the beam
(the x axis), placed in a *world*.

| Command | Sets |
| --- | --- |
| `/strata/geometry/setWorldMat <material>` | the material of the world |
| `/strata/geometry/setTemperature <T> <unit>` | the target temperature |
| `/strata/geometry/setSizeYZ <size> <unit>` | the transverse size of the stack |
| `/strata/geometry/layerNumber <n>` | the number of layers |
| `/strata/geometry/layerThickness <i> <t> <unit>` | the thickness of layer i (from 0) |
| `/strata/geometry/layerMaterial <i> <material> [<density> <unit>]` | the material of layer i, optionally at another density |
| `/strata/geometry/setField <Bz> <unit>` | a uniform magnetic field along z, the same as `/strata/BField/setValue 0 0 <Bz> <unit>`, also before `/run/initialize` |
| `/strata/geometry/crystal <i> <crystal> [<u> <v> <w>]` | layer i is a single crystal, channeling along [u v w] (default [0 0 1]) |
| `/strata/geometry/crystalOrientation <i> <tilt> [<azimuth>] [<unit>]` | tilt of that axis from the layer normal, and its direction |
| `/strata/geometry/crystalDefect <i> <depth> <fraction> [<unit>]` | a point of the profile of displaced atoms of crystal layer i |
| `/strata/geometry/crystalDefectFile <i> <file>` | that profile from a file |
| `/strata/geometry/crystalDefectFromDamage <i> <fluence> [<survival>]` | that profile from the last run's damage |
| `/strata/geometry/crystalDefectClear <i>` | no displaced atoms in layer i |

The default is one layer of silica (amorphous SiO2), 20 um thick. The number
of layers is set before their thicknesses and materials. Layer count,
thicknesses and transverse size cannot be changed after `/run/initialize`;
materials can.

Fields in any direction, electric or magnetic, and the stepper used to
integrate them:

```
/strata/BField/setValue 0 0 1 tesla
/strata/EField/setValue 5 0 0 megavolt/m
/strata/BField/setStepperType 4
/strata/BField/setMinStep 0.01 mm
```

There is one field at a time: of an electric and a magnetic one, the last one
given is used.

### Crystal layers

A layer can be a single crystal. Light ions (p, d, t, 3He, alpha) that move
within five Lindhard angles of its axis are then followed in the crystal's
continuum potential, and the backscattering detector weighs each element by
how close to its atomic rows they pass (see [physics.md](physics.md#channeling)).

```
/strata/geometry/layerMaterial 0 G4_SILICON_DIOXIDE 2.65 g/cm3
/strata/geometry/crystal 0 quartz 0 0 1
/strata/geometry/crystalOrientation 0 0 0 deg
```

* Built-in crystals: `Si`, `Ge`, `C` (diamond), `W` and `quartz` (alpha);
  `none` makes the layer amorphous again. The axis is given in the indices of
  the crystal's cell vectors; for quartz [0 0 1] is the c axis, [0001].
* Make a crystal one layer. Two crystal layers in contact are not in register,
  and the beam loses part of its channeling between them, even if they are the
  same crystal (see [physics.md](physics.md#channeling)).
* The layer keeps its material, which gives the stopping power and the RBS
  composition; give it the crystal's composition and density.
* Untilted, the axis is the layer normal. The tilt turns it away from the beam
  direction, towards the azimuth measured from the axis' first transverse
  cell vector (printed by `strata_crystal`). A random spectrum is one taken
  well off the axis, for example 5 degrees; an angular scan is a series of
  runs at small tilts. The orientation can be changed between runs.
* The thermal vibrations follow the target temperature
  (`/strata/geometry/setTemperature`).
* `crystal` is set before `/run/initialize`; the layer becomes a region of its
  own then.

A damaged crystal has a fraction of its atoms displaced at random, given as
a profile against depth from the layer's front: linear between the points and
constant beyond them, so a single point makes it uniform. Displaced atoms
backscatter like a random target and dechannel the ions, which is what an
aligned spectrum of an irradiated sample shows.

```
/strata/geometry/crystalDefect 0 0 0.3 nm           # 30 % displaced at every depth
/strata/geometry/crystalDefectFile 0 damage.txt     # depth (nm) and fraction per line
/strata/geometry/crystalDefectClear 0
```

The profile can also come from a damage run in the same session: run the
irradiation with `/strata/damage/enable true` and h1[4] covering the layer,
then

```
/strata/geometry/crystalDefectFromDamage 0 2e14 0.3   # fluence (ions/cm2), surviving fraction
```

turns the NRT dpa of that run into 1 − exp(−survival × fluence × dpa). The
surviving fraction accounts for the displacements that recombine. For swift
heavy ions, whose damage is electronic (tracks), give the profile as a table
instead. The defect commands can be used between runs.

The tool `strata_crystal <crystal> <u> <v> <w> [Z1] [energy MeV] [T K]` prints
the projected cell, the atomic strings, the depth of the potential well and
Lindhard's angle for an axis, and `--g4 <file>` compares the model with a
G4CHANNELING data file. It is installed beside `strata_dedx`.

### Test volumes

Boxes inside the target in which the dose is scored (*voxels*). Each one
lies inside a single layer, which gives it its material; the position is
that of its centre, in the frame of the target. It may fill the layer
exactly. One that is not inside any single layer is not built: a warning says
so and its dose is zero. Their number comes first, and all of it goes before
`/run/initialize`; after it, the number can only go down.

```
/strata/geometry/voxelNumber 2
/strata/geometry/voxelDefinition 0 1 1 1 mm      # sides
/strata/geometry/voxelPosition   0 -5 0 0 mm     # centre
```

The deposited energy and the dose in gray are printed at the end of each run
and shown on the Results tab.

---

## Materials

A layer or the world can be any material Geant4 knows: the NIST catalogue
(`G4_WATER`, `G4_SILICON_DIOXIDE`, ...) and Strata's own (`Silica`, `Quartz`,
`NaI`, `Vacuum`, `StripperGas`, ...). Others are built from a density and a
list of constituents:

```
/strata/material/create            <name> <density> <unit>
/strata/material/addMaterial       <material> <massFraction>
/strata/material/addElement        <symbol> <massFraction>
/strata/material/addElementByAtoms <symbol> <atoms>
/strata/material/addIsotope        <symbol> <A> <massFraction>
/strata/material/build
```

`/strata/material/cancel` abandons a definition, `/strata/material/list`
lists everything defined and `/strata/material/print <name>` shows one.

Constituents are given either as mass fractions, which add up to 1, or as
numbers of atoms, as in a chemical formula, but not both in one material.
Elements are at natural isotopic abundance; `addIsotope` adds a single
isotope instead, by mass fraction, with its mass from Geant4's tables.

```
# a glass, by weight
/strata/material/create Borosilicate 2.23 g/cm3
/strata/material/addMaterial G4_SILICON_DIOXIDE 0.81
/strata/material/addMaterial G4_BORON_OXIDE 0.13
/strata/material/addMaterial G4_SODIUM_MONOXIDE 0.04
/strata/material/addMaterial G4_ALUMINUM_OXIDE 0.02
/strata/material/build

# a compound, from its formula
/strata/material/create SiliconNitride 3.17 g/cm3
/strata/material/addElementByAtoms Si 3
/strata/material/addElementByAtoms N 4
/strata/material/build

# boron enriched to 20 % (by mass) in 10B
/strata/material/create EnrichedBoron 2.35 g/cm3
/strata/material/addIsotope B 10 0.2
/strata/material/addIsotope B 11 0.8
/strata/material/build
```

A definition that cannot be built (a name already taken, fractions that do
not add up, ...) is refused with the reason and stays open to be corrected.
`macros/materials.mac` is a worked example.

---

## Physics lists

```
/strata/physics/addPhysics <list>
```

Strata's own lists:

* **local**: standard EM physics with Strata's choice of options.
* **standardSS**: standard EM physics with single Coulomb scattering instead
  of multiple scattering.
* **standardNR**: standard EM physics with the screened nuclear recoil process
  of M. H. Mendenhall and R. A. Weller ([NIMB 227 (2005) 420](https://dx.doi.org/10.1016/j.nimb.2004.08.014))
  for ions below 100 MeV/nucleon, and Urban multiple scattering above.
  Between 1 and 100 MeV/nucleon, p, d, t, He3 and alpha also get WentzelVI
  multiple scattering for the small momentum transfers the recoil process
  leaves out. This is the list for nuclear stopping, recoils and displacement
  damage.
* **srim**: standardNR with the ZBL screening function, and electronic
  stopping from tables you supply. See [srim-comparison.md](srim-comparison.md).

Geant4's lists: **standard_opt0** to **standard_opt4**, **standardATIMA**,
**ionGasModels**, **standardWVI**, **standardGS**, **standard5D**,
**livermore**, **penelope**, **lowenergy**, **dna**, **dna_opt2**,
**dna_opt4** and **dna_opt6**.

For hadron therapy: **hadron_therapy** and **hadron_therapy_hp**. For
neutrons: **neutron_hp**, which brings everything a neutron needs
(`standard_opt4`, `elastic_hpt`, `qgsp_bic_hp`, `stopping` and `rad_decay`).

Optional components, added with the same command: **rad_decay**,
**binary_cascade**, **extra_physics**, **elastic**, **elastic_hp**,
**elastic_hpt** (scattering off bound nuclei), **DElastic**, **HElastic**,
**binary**, **binary_ion**, **gamma_nuc**, **stopping**, **qgsp_bic**,
**qgsp_bic_hp** and **neutron_tracking**.

The lists and components ending in `_hp` or `_hpt` need the G4NDL data file
(1.1 GB, not preselected by the Geant4 installers). Without it the command
is refused.

With **ionGasModels**, ions from Li on keep the charge state given to
`/gun/ion`; the other lists take the effective charge.

Production cuts and step limits:

```
/run/setCut 1 um
/run/setCutForAGivenParticle gamma 0.5 um
/strata/stepMax 10 nm                 # 0 nm removes the limit
/strata/stack/killSecondaries 1       # 0 track, 1 kill and record, 2 kill
```

With 1, the energy of each secondary is scored where it is born: in the total,
the depth profiles and the voxels.

Atomic de-excitation (Auger electrons, fluorescence, PIXE) is off by
default, with every physics list. Auger electrons and PIXE bring fluorescence
with them. `auger` and `augerCascade` are one switch in Geant4: the last of
the two decides. It is switched on **before** `/run/initialize`:

```
/process/em/fluo true
/process/em/auger true
/process/em/augerCascade true
/process/em/pixe true
/process/em/deexcitationIgnoreCut true
```

---

## Beam

The beam is a single particle per event that hits the centre of the
entrance face, set with Geant4's gun commands:

```
/gun/particle proton
/gun/energy 1 MeV
/gun/particle ion
/gun/ion 6 12            # Z A
```

The default is a 1 MeV proton. Strata adds:

```
/strata/gun/angle 7.5 deg     # tilt from the normal, in the x-y plane, -90 to 90
/strata/gun/rndBeam 1 mm      # beam size: side of a square spot, uniform
/strata/gun/charge -1         # charge state in units of e, or auto
/strata/gun/setDefault        # back to the default beam
```

A tilted beam still arrives at the centre of the entrance face.

`/strata/gun/charge` is needed for a negative ion, since `/gun/ion` does not
take a negative charge. The beam keeps its charge state in vacuum (any
material below 1e-9 g/cm3, such as `Vacuum`); in matter it takes the
equilibrium effective charge, and keeps the charge it left with when it is
back in vacuum. Protons and other light particles take their nominal charge
in matter, so an H- beam leaves a foil as H+.

---

## Random numbers

```
/strata/random/engine ranecu      # ranecu mixmax mtwist ranlux64 ranluxpp james
/strata/random/randomize true     # new seeds for every run (default)
/strata/random/seeds 12345 67890  # fixed seeds, for a repeatable run
/strata/random/print              # what is in use
```

Each run prints the seeds it used as the command that repeats it. The
engine is chosen before `/run/initialize`; the seeds at any time.

A run with fixed seeds repeats exactly on one thread. On several threads
the events are the same but the sums are added in a different order, so the
last digits can change; use one thread for a bit-for-bit comparison.

---

## Histograms

All histograms are off by default. One is switched on by giving it bins and
a range:

```
/analysis/h1/set <id> <bins> <min> <max> <unit> [log10]
```

| id | |
| --- | --- |
| 1 | Ionizing energy deposited along the track of the projectile (Se) |
| 2 | Non-ionizing energy deposited along the track of the projectile (Sn) |
| 3 | Projectile range |
| 4 | Displacements per atom per unit fluence (NRT) |
| 5 | Displacements per atom per unit fluence (arc-dpa) |
| 6 | Energy of primary knock-on atoms |
| 10 | Energy deposited in the target |
| 11, 13 | Energy of charged secondaries at creation (linear, log10) |
| 12, 14 | Energy of photon secondaries at creation (linear, log10) |
| 15 | Depth where the charged secondaries of the projectile are created (all) |
| 16 | The same for those that leave the target (not absorbed) |
| 17, 18 | Energy of neutron secondaries at creation (linear, log10) |
| 20 to 25 | Charged particles transmitted: energy, dE/dOmega, dN/dOmega, projected angle, projected position, radius |
| 30 to 33 | Photons transmitted: energy, dE/dOmega, dN/dOmega, projected angle |
| 34 to 37 | Neutrons transmitted: energy, dE/dOmega, dN/dOmega, projected angle |
| 40 to 43 | Charged particles reflected: energy, dE/dOmega, dN/dOmega, projected angle |
| 50 to 53 | Photons reflected: energy, dE/dOmega, dN/dOmega, projected angle |
| 54 to 57 | Neutrons reflected: energy, dE/dOmega, dN/dOmega, projected angle |
| 60 to 63 | Auger electrons and fluorescence gammas at creation (linear, log) |
| 64 to 67 | PIXE Auger electrons and gammas at creation (linear, log) |
| 68 to 71 | Geant4-DNA Auger electrons and gammas at creation (linear, log) |
| 80 | Rutherford backscattering spectrum |
| 90 to 93 | Neutral particles transmitted (photons, neutrons and the rest): energy, dE/dOmega, dN/dOmega, projected angle |
| 94 to 97 | Neutral particles reflected: energy, dE/dOmega, dN/dOmega, projected angle |
| 100 to 105 | Electrons and positrons transmitted: energy, dE/dOmega, dN/dOmega, projected angle, projected position, radius |
| 106 to 109 | Electrons and positrons reflected: energy, dE/dOmega, dN/dOmega, projected angle |
| 110 to 115 | Ions (protons and heavier nuclei) transmitted: energy, dE/dOmega, dN/dOmega, projected angle, projected position, radius |
| 116 to 119 | Ions reflected: energy, dE/dOmega, dN/dOmega, projected angle |
| 120, 121 | Energy of e-/e+ secondaries at creation (linear, log10) |
| 122, 123 | Energy of ion secondaries at creation (linear, log10) |
| 124, 125 | Depth of origin of the e-/e+ among them (all, not absorbed) |
| 126, 127 | Depth of origin of the ions among them (all, not absorbed) |

A particle is counted in every group it belongs to: an electron leaving
the target is in "charged" (20 to 25) and in "e-/e+" (100 to 105), a photon
in "neutral" (90 to 93) and in "photon" (30 to 33). Charged particles that
are neither, such as muons and pions, appear only in "charged". Before
1.3.0, 30 to 33 and 50 to 53 counted every neutral particle except
neutrons, and 24 and 25 counted every transmitted particle.

15, 16 and 124 to 127 measure depth from the entrance face, as 1 and 2 do,
and leave out what the secondaries create in turn. Up to 1.3.0 they measured
from the centre of the target, and "all" left out the secondaries that
stopped.

dN/dOmega and dE/dOmega are per steradian, whatever the unit of the angle
axis.

**Keeping a histogram across runs.** Each run starts its histograms from
zero. To compare runs of one session (aligned and random RBS, a crystal
before and after an irradiation), keep a copy after each:

```
/strata/analysis/h1/keep <id> [label]   # a copy of h1[id] as the last run left it
/strata/analysis/h1/clearKept [id]      # remove the copies of h1[id], or all of them
```

The label is one word or in quotes; without one the copy is named after the
run (`run 2`). A copy with the same id and label replaces the old one. Each
copy is also written beside the analysis output as
`<file>_h1_<id>_<label>.txt` (x, height, error). The window draws the
copies over the same histogram of later runs. Copies last until they are
cleared or the engine stops, and are not saved in configurations.

**When a histogram stays empty or flat.** Each histogram collects only what
the run produces:

* 2 is non-zero only with `standardNR` or `srim`, the lists that produce
  nuclear recoils; 4 to 6 need them too.
* 60 to 63 need atomic de-excitation, 64 to 67 PIXE, and 68 to 71 a `dna`
  list.
* 20 to 25 need particles leaving through the far face, 40 to 43 particles
  coming back out; a beam that stops in the target fills neither.
* Values outside the range go to the underflow and overflow bins, which are
  not drawn.

---

## Displacement damage

Histograms 4, 5 and 6 need `standardNR` or `srim` and are switched on with:

```
/strata/damage/enable true
/strata/damage/setEd G4_Si 15 eV          # displacement threshold energy
/strata/damage/setArc G4_Si -0.5 0.3      # arc-dpa constants b and c
/strata/damage/print                      # what is in use
```

Every recoil the projectile makes is a primary knock-on atom. Its damage
energy is the Lindhard partition of its kinetic energy, and the
displacements it produces are counted as NRT (h1[4]) and with the athermal
recombination correction of Nordlund et al. (h1[5]), at the depth where the
recoil started. h1[6] is the spectrum of knock-on atoms above Ed per
incident ion.

h1[4] and h1[5] are dpa per unit fluence: multiplied by a fluence in
ions/cm2, they give the dpa at each depth. For the target as a whole,
average the curve over depth rather than integrating it.

Ed, b and c are built in for G4_Fe, G4_Cu, G4_Ni, G4_Pd, G4_Pt and G4_W
(Table 1 of Nordlund et al., *Nature Communications* **9** (2018) 1084). Any
other material needs `setEd`, and `setArc` for the correction; without
`setArc`, h1[5] equals h1[4]. A layer with its own density or temperature uses
the constants of its material.

NRT on a Lindhard partition is what SRIM calls Kinchin-Pease mode.

---

## Rutherford backscattering

Histogram 80 is a backscattering spectrum: counts per incident ion against
the energy an ion reaches the detector with. It is computed by forced
detection: at every step of the projectile, the probability of scattering
into the detector from each element of the material is added at the energy
the ion would reach the detector with. A few thousand ions give a smooth
spectrum.

```
/strata/rbs/enable true          # off by default
/strata/rbs/angle 165 deg        # scattering angle
/strata/rbs/solidAngle 1 msr     # solid angle of the detector
/strata/rbs/resolution 15 keV    # detector resolution, FWHM
/strata/rbs/resolutionSlope 0    # FWHM = resolution + slope*E
/strata/rbs/tilt 0 deg           # target tilt; the beam angle if not set
/strata/rbs/followBeam true      # back to the beam angle after setting a tilt
/strata/rbs/geometry IBM         # IBM or Cornell
/strata/rbs/deadLayer G4_Si 50 nm   # detector window; thickness 0 removes it
/strata/rbs/screening true       # Andersen screening correction
/strata/rbs/straggling true      # Bohr straggling on the way out
/strata/rbs/isotopes true        # each isotope at its own mass
```

**Geometry.** In IBM geometry the beam, the detector and the surface normal
lie in one plane, and the exit angle is 180° - angle - tilt. In Cornell
geometry the detector is turned out of that plane, and the exit angle
follows from cos(exit) = -cos(tilt) cos(angle). A detector in front of the
sample sees ions leaving by the face the beam came in by; one behind it
(forward angles, transmission) sees them leaving by the back face.

**What each step adds.** The scattering angle is the angle between the
direction the projectile is actually travelling in and the detector, so
multiple scattering and beam divergence enter the kinematic factor and the
cross-section. Steps already pointing within half the detector angle of the
detector are not scored: such a projectile has been turned most of the way
by a hard collision, and scoring it again would give a few steps weights a
million times the nominal one.

The cross-section is Rutherford's, with Andersen's screening correction,
unless a table replaces it (below).
With isotopes on, each isotope scatters at its own mass and abundance, so a
thin Cu film shows separate 63Cu and 65Cu edges; with them off, an element
scatters at its mean mass.

**Energy at the detector.** The energy after scattering is followed back
out through every layer between the scattering point and the exit face,
with at least two sub-steps per layer and twenty over the whole path, each
losing at most a fifth of the energy, and then through the dead layer, which
is crossed head on. An ion that falls below 1 keV on the way out has stopped
and is not counted. The stopping power is
Geant4's total for the projectile (the sum of its continuous energy-loss
processes; with standardNR the nuclear collisions are discrete and not part
of it), read from a table each thread fills once per run.

**Broadening.** The detected energy is drawn from a Gaussian whose variance
is the Bohr straggling accumulated on the way out plus the detector's own
(FWHM/2.355)^2. Straggling picked up early on the way out is scaled by the
square of the ratio of stopping powers as the ion slows down (Tschalär).
Straggling on the way in comes from the tracking itself.

**Step size.** Each step is scored once, at its midpoint, so a step that
spans a large range of detected energies blurs edges and thin layers. At the
end of a run Strata reports (warning Strata_RBS_0001) when at least 10% of
the steps spread over more than half the detector FWHM, and suggests a
`/strata/stepMax` that would avoid it. For 2 MeV He in Si and 15 keV
resolution, 10 nm is enough.

**Non-Rutherford cross-sections.** Tables in the R33 format of IBANDL and
SigmaCalc replace Rutherford for the projectile and target they describe:

```
/strata/rbs/crossSection/load o6aa0x.r33       # target from the file, e.g. 16O
/strata/rbs/crossSection/load "my tables/O.r33" O   # every isotope of O
/strata/rbs/crossSection/load ibandl:o6a/o6aa0x.r33  # a table installed with Strata
/strata/rbs/crossSection/list
/strata/rbs/crossSection/clear
```

Strata installs the elastic-scattering tables of IBANDL (CC BY 4.0, see
[data/ibandl/README.md](../data/ibandl/README.md)); `ibandl:<folder>/<file>`
names one of them, so a macro works wherever Strata is installed. They are
in `/usr/share/strata/ibandl` on Linux, `StrataGUI.app/Contents/Resources/ibandl`
on macOS and the `ibandl` folder of the installation on Windows; the
environment variable `STRATA_IBANDL`, or the command below, points
elsewhere. `index.tsv` there lists what each table covers, and
`/strata/rbs/crossSection/list` says which folder is in use.

```
/strata/rbs/crossSection/ibandl "/my data/ibandl"   # this folder for ibandl: names
/strata/rbs/crossSection/ibandl                     # back to the installed tables
```

Only elastic scattering of the projectile is accepted (`(a,a)`, `(a,a0)`,
`(4He,4He)`, or EXFOR's `8-O-16(A,EL)8-O-16`, where `14-SI-0` is natural
silicon), as an energy distribution in `mb` (mb/sr) or `rr` (ratio to
Rutherford). The table is used as a ratio to Rutherford at the true
scattering angle of each step, without the screening correction, and
Rutherford with screening applies outside its energy range. A table for an
angle more than 2° away from the detector's is used all the same, with a
warning (Strata_RBS_0002), and so is a run in which more than 1% of the
scatterings it covers come above its top energy (Strata_RBS_0003). Loading a
table for a projectile and target already covered replaces the old one.

**Partial spectra.** Every element of every layer has its own spectrum, the
part of h1[80] it scatters, filled with the same energies and weights, so
the partial spectra add up to h1[80]. A batch run that writes histograms
also writes them to `<name>_rbs.txt`, beside the histogram file: energy,
total and one column per partial spectrum, headed `L<layer>:<element>`.
Without h1[80] there is no spectrum, and a warning says so (Strata_RBS_0004).
A front end reads them, during the run and after it, with
`strata_rbs_partial_count`, `strata_get_rbs_partial_info` and
`strata_get_rbs_partial`. Steps in the world volume around the target are
not scored.

The spectrum below about 100 keV comes from slow ions at the end of their
range, where the screened Rutherford cross-section is outside its validity;
it is noisy and should not be used.

---

## Output

```
/analysis/setFileName name       # histogram file (default strata)
/analysis/h1/setAscii <id>       # also write histogram id as text
/strata/files/writeHistograms true|false
```

The batch program writes the histograms; the window keeps them in memory
and exports them on request.

Every step of every track can be written as text, the primaries and the
secondary cascades to separate files:

```
/strata/files/savePrimaries true
/strata/files/saveCascades true
/strata/files/setPrimariesName primaries.txt
/strata/files/setCascadesName cascades.txt
```

Each line is one step: event, step, track, parent, particle, time, position,
momentum, kinetic energy and process. The last line, `# events N`, is the
number of events of the run. The files are large (about 10 kB per
event), so they are for looking at a few events. With the same name for
both, primaries and cascades go to one file.

`strataSpecies.py` summarises them: which species are present, with what
energy and angle, optionally only those past a plane:

```sh
python strataSpecies.py stripper_primaries.txt stripper_recoils.txt --past 50
```

Its yields are per event of the run. Files of earlier versions do not hold
the number of events; give it with `--events N`.

`plotHisto.py` plots histogram files.

The projected range of the summary and h1[3] are the depth where the
primaries stop; the ones that leave the target do not count.

The number of threads is `-n N` in the command line, or else
`/run/numberOfThreads` in the macro, or else up to four.

---

## Visualisation

`Strata` started without a macro, or with `-g`, opens the Geant4 viewer and
runs `macros/vis.mac`. Tracks are drawn at the end of each event. `-v` makes
the visualisation available in batch, to write a picture with a file
driver (`/vis/open VRML2FILE`, `HepRepFile`, `RayTracer`):

```sh
Strata -v -n 1 setup.mac vis-to-file.mac
```
