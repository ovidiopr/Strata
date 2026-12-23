# The Strata window

**StrataGUI** sets up and runs a simulation in two ways: with panels, one
tab per part of the set-up, or with an editor for Geant4 macros. **Macro
editor** on the toolbar switches to the editor, and the same button, then
called **Panels**, goes back.

Geant4 runs in a separate process, the *engine*, so the window stays
responsive while it works.

---

## A session

1. **Start engine**.
2. **Geometry**: the world, the layers and, optionally, test volumes for the
   dose. **Apply geometry**.
3. **Beam/Physics**: the physics list and its optional components, and,
   if needed, fields and displacement damage. **RBS**: the backscattering
   detector. **Apply physics**.
4. **Initialize** builds the geometry and the physics tables from what the
   pages show. Pressing the Apply buttons first is optional. The window
   stays usable meanwhile and the Log tab shows Geant4's progress; **New
   session** stops an initialisation that takes too long.
5. **Beam/Physics**: particle, energy, angle and beam size. **Apply beam**.
   For a heavy ion choose `ion` and fill Z, A and charge (-1 for a bare
   nucleus).
6. **Histograms**: pick a spectrum, set bins, range and unit, and press
   **Activate / update**. All histograms are off until switched on here.
7. Set the number of events and press **Beam on**. What has changed on the
   pages since it was last sent goes to the engine first: materials,
   orientation of the crystals, beam, fields, cuts, step limit, treatment of
   secondaries and seeds. The Apply buttons are not needed. A value that
   cannot be read stops the run with a message. **Abort** stops the run
   at the end of the current event; the results are those of the events
   that ran.
8. **Results** shows the summary at the end of the run; the Histograms tab
   draws the spectra while they fill.

The leftmost panel of the status bar says which stage the session is in
and what comes next:

| | |
| --- | --- |
| `Backend not loaded` | the Strata library was not found |
| `Engine stopped` | everything can be set; next, Start engine |
| `Engine started` | geometry and physics still open; next, Initialize |
| `Kernel built` | geometry and physics fixed; set the beam, then Beam on |
| `Running` | only Abort is available |
| `Stopping after the current event` | an abort is in progress |

If the engine stops by itself, for instance on a fatal Geant4 error, the
window says so and goes back to `Engine stopped` with all the pages as they
were.

### What can still be changed after Initialize

Geant4 fixes part of the set-up when the kernel is built, and the window
disables what can no longer be changed.

| | after Initialize |
| --- | --- |
| Beam particle, energy, size | only after Initialize |
| Layer and world materials | yes |
| Defining new materials | yes |
| Spectra: bins, range, unit, on/off | yes |
| Displacement damage and its constants | yes |
| Output folder and file name | yes |
| Fields | only after Initialize |
| Production cuts, displacement damage, RBS detector | yes |
| Step limit, treatment of secondaries | only after Initialize |
| Random seeds | yes |
| Layer count, thicknesses, transverse size | needs a new session |
| Test volumes | needs a new session |
| Physics list | needs a new session |
| Random generator | needs a new session |

**New session** closes the engine and keeps everything on the pages; the
next **Start engine** opens a new one. **New configuration**, **Open...**
and **Import settings from macro...** start a new session too.

---

## The pages

### Geometry

**Layers** lists the layers in the order the beam meets them. Thickness and
density are a value and a unit in one cell (`20 um`, `2.32 g/cm3`). An empty
density means the material's own.

The material cell has a button that opens the material catalogue, grouped
as Geant4 groups it (elements, NIST compounds, HEP and nuclear, space,
bio-chemical), plus the materials defined in this session, with a search
box. Picking one shows its elements, their shares of the mass and of the
atoms, the density and the number of atoms per cubic centimetre.

The **Crystal** cell is empty for an amorphous layer. Its button opens a
dialog that makes the layer a single crystal (Si, Ge, C, W or quartz), with
the channeling axis [u v w], its tilt from the layer normal and the azimuth
of that tilt, and the profile of displaced atoms: points of depth and
fraction, typed in or loaded from a two-column file. The cell then shows a
summary such as `Si [1 0 0], tilt 2 deg, damaged`. The crystal and its axis
are fixed when the kernel is initialised; the tilt and the displaced atoms
can be changed afterwards, between runs. The commands are listed in
[commands.md](commands.md).

**Test volumes for the dose** are boxes inside the target in which the dose
is scored. Each one is given its three sides and the position of its centre
in the frame of the target (the beam enters at -X/2), and has to lie inside
a single layer, whose material it takes. The deposited energy, its fraction
of the beam energy and the dose in gray appear on the Results tab.

### Beam/Physics

* **Primary generator**: particle, energy, beam size and angle of
  incidence, and Z, A and charge for an ion.
* The physics list, and **Optional components**.
* **Magnetic field** and **Electric field**.
* **Displacement damage**: **Count displacements** switches on histograms 4
  to 6. The table has one row per material in the layers, with the
  displacement threshold energy Ed, in any energy unit (eV when none is
  typed), and the two arc-dpa constants.
  The rows for materials Strata knows come filled in; edit a cell to change
  it, and give Ed for the others. Leave b and c empty for no arc-dpa
  correction.
See [commands.md](commands.md) for what each setting means.

### Materials

**Define a material**: a name and a density, the composition by mass
fraction or by number of atoms, one constituent per row, and **Create
material**. The name cell opens the periodic table for an element and the
catalogue for a material. The running total shows whether the mass
fractions add up. A new material appears at once wherever a material can be
chosen.

A row of kind **isotope** takes one isotope of an element, written as the
symbol and the mass number (`U235`); its name cell opens the periodic table
and then asks for the mass number. Enriched uranium, for example, is `U235`
0.05 and `U238` 0.95. Geant4 takes isotopes by mass fraction only.

Materials defined this way are shown in green in **Materials currently
defined**. Double-click one to edit its recipe and press **Create material**
again to replace it; a running engine keeps the material it already built
until the next session. Double-clicking any other material in the list shows
its composition as Geant4 holds it, elements by mass fraction and the
density, without changing it. Give it a new name to make a material of your
own from it.

### Histograms

The list shows every spectrum, or only the active ones. The chart is
redrawn several times a second during a run. **Export CSV** writes the
spectrum shown, and **Export all** writes every active one, asking for each
file in turn. The suggested name is `<name>_h1_<id>.csv`, where `<name>` is
the output name, or the configuration's name when the output name is empty
or still `strata`. The macro editor's **Histograms** tab does the same, with
the macro's `/analysis/setFileName` and the macro's name.

**Keep copy** keeps the spectrum shown as the last run left it, under a name
you give, and the chart draws it over the same spectrum of the next runs;
**Clear copies** removes the copies of that spectrum. They are
`/strata/analysis/h1/keep` and `clearKept` (see *Histograms* in
[commands.md](commands.md)). **Export CSV** adds the copies as columns when
they have the same bins as the last run.

A spectrum that is switched on can still be drawn flat: either the quantity
is zero for the physics chosen, or every value fell outside the range and
went to the underflow and overflow bins. The status line says which. See
*Histograms* in [commands.md](commands.md) for what each spectrum needs.

### RBS

The left side sets up the detector; the right side shows the spectrum.

* **Record a backscattering spectrum** switches on histogram 80.
* **Detector**: the scattering angle, IBM or Cornell geometry, sample tilt
  (the angle of the beam, unless **Tilt follows the beam** is cleared),
  solid angle, resolution (FWHM, plus a slope in energy), the dead layer in
  front of the detector (material and thickness; zero for none), Andersen
  screening, straggling on the way out, and isotopes scattering at their
  own masses rather than at the element's mean mass.
* **Non-Rutherford cross-sections (R33)**: one file per row, with the
  target element or isotope (empty for the file's own). **Add...** takes
  several files at once. **Suggest from IBANDL...** lists the IBANDL tables
  installed with Strata for the beam particle and the elements of the
  layers (it needs a running engine), with the angle, the energy range and
  the source of each. For each isotope it ticks the table closest to the
  detector angle, within 2°, that covers the beam energy; a table for the
  natural element only when no isotope has one. The ticked tables replace
  earlier IBANDL rows for the same target and are kept as
  `ibandl:<folder>/<file>`.
* **Comparison with a measured spectrum**: **Measured spectrum...** reads a text file
  of counts per channel, as one column or as a channel column followed by
  data columns (blanks, tabs, commas or semicolons; a first line of words
  names the columns), and **Column** picks one. The calibration
  E = offset + gain × channel gives the lower edge of each channel. The
  collected charge and the beam charge state give the number of incident
  ions. **Fit from channel** and **Fit to channel** set the window for the
  reduced χ², with the counts as their own variance, and for **Fit the
  charge**, the least-squares charge over the same window.

The chart shows the simulation per incident ion against energy, or, with a
measurement and the **Channel** axis, both in counts per channel. The list
beside it shows or hides the total and each partial spectrum (one per layer
and element). The chart follows a running simulation and is
redrawn at the end of the run; **Refresh** reads it again. **Keep copy**
and **Clear copies** keep the spectrum of the last run, to draw it with the
next ones, as on the Histograms tab; with the **Channel** axis each copy is
rebinned onto the channels like the simulation.

The detector settings go to the engine with the physics. The comparison is
kept only in the configuration file, not in macros.

### Options

* **Random numbers**: by default every run gets new seeds. Clearing **New
  seeds for every run** fixes them. **Take the seeds of the last run** puts
  the seeds of the last run in the boxes, so the next run repeats it. A run
  repeats exactly on one thread; on several the last digits can change.
* **Output**: the folder and file name for results, and the track output
  files (every step of every track, as text; about 10 kB per event, so for a
  few events only). With the track files on, the run uses one thread.
* **Atomic de-excitation**: fluorescence, Auger electrons, Auger cascade and
  PIXE.
* **Production cuts** and **Tracking** (maximum step length). Without a cut
  the 1 nm of Strata's physics lists is used.
* Four boxes for extra Geant4 commands, sent at fixed points of the set-up:
  at the start (before the materials and the geometry, once per engine, so
  it can create materials the layers use), before initialisation, after
  initialisation and just before the run. They color and complete commands
  like the macro editor, while an engine is running. A set-up saved before
  this box existed runs its after-the-geometry commands here.

### Results and Log

**Results** shows the summary of the last run and the test volumes.

**Log** shows what Geant4 prints. Its command box takes anything that can go
in a macro, and **Run macro...** sends a macro file to the engine as it is.
What is set there stays in force until the page that shows it changes.

---

## Files

| | |
| --- | --- |
| **Open...** | a configuration (`.scf`) for the panels, or a macro (`.mac`) for the editor |
| **Save configuration** | the panels as a configuration file (`.scf`) |
| **Export settings as macro...** | the panels as a Geant4 macro |
| **Import settings from macro...** | a Geant4 macro into the panels |

A configuration holds the threads, geometry, materials, beam, physics,
active spectra, seeds and output settings. An exported macro is a complete
set-up that also runs with the batch program:

```sh
Strata strata-setup.mac
```

Commands in an imported macro that have no place in the panels are listed
in the Log tab. A macro that names no physics list runs with
`standard_opt0`, and is imported with it.

Closing the window offers to save the configuration and the macro, if they
have changed, whichever of the two is on the screen.

Opening or saving a file makes its folder the working folder, so results
are written next to it. When the open file is changed by another program,
Strata offers to read it again on returning to the window.

The panels and the macro editor each remember the last folder they used,
also from one session to the next. An import starts in the other one's
folder: **Import settings from macro...** where the editor keeps its macros,
and the editor's **Import configuration as macro...** where the panels keep
their configurations.

The **Edit** menu (Undo, Redo, Cut, Copy, Paste, Select all) and the
Cut/Copy/Paste buttons act on the field, text or table that has the focus.

---

## The macro editor

The editor has its own **Macro**, **Histograms**, **Results** and **Log**
tabs.

* **Run** starts a new engine, with the threads on the toolbar, in the
  macro's folder, and sends the macro one command at a time. A command
  Geant4 refuses stops the macro: its line is marked in red and the reason
  is written to the Log tab. `/run/beamOn` runs like Beam on, with its line
  marked in yellow and the spectra drawn as they fill. **Abort** stops the
  run and the rest of the macro.
* **Step** (F8) sends one command at a time; the next one is marked in
  green. **Run to cursor** (F4) sends everything above the cursor's line.
  While the macro is stopped the text cannot be changed.
* **Import configuration as macro...** opens a configuration (`.scf`) as a
  new macro, written as Export settings as macro writes it. **Export macro
  as configuration...** saves the macro as a configuration; lines that have
  no place in the panels go to the command boxes on the Options tab.

The editor colors comments, numbers, strings, `{aliases}` and commands, and
marks in red a command Geant4 does not have. Typing `/` lists the commands
and directories one level down; letters filter the list, another `/` goes
down a level, and Return takes the selected entry. **Ctrl+Space** lists what
can be typed at the cursor. A space after a command or parameter offers the
choices of the next parameter: units, particles, materials, `true`/`false`.
The strip under the text describes the command on the cursor's line and its
parameters.

---

## Geant4 menu

* **Geant4 viewer...** shows the current set-up in Geant4's own viewer, with
  a few events drawn. In the editor it runs the macro without its
  `/run/beamOn`, then the number of events asked for.
* **Preview geometry** shows the geometry alone, without a run.
* **Terminal...** opens a terminal with Strata and Geant4 ready to use, in the
  output folder.
* **Geant4 datasets...** lists the Geant4 data files, says which are
  missing, and downloads them, by default to
  `~/Library/Application Support/Strata/data` (macOS),
  `~/.local/share/strata/data` (Linux) or `%LOCALAPPDATA%\Strata\data`
  (Windows). No administrator rights are needed. An interrupted download
  resumes where it stopped, and a dataset appears in its folder only when it
  is complete.

---

## Preferences

**Options** on the toolbar:

| | |
| --- | --- |
| Output Directory | where results are written |
| Geant4 Directory | the Geant4 installation |
| Geant4 Datasets | the folder with the Geant4 data files; empty for the one in the Geant4 installation |
| IBANDL Tables | the folder with the IBANDL cross-section tables (the one holding `index.tsv`); empty for the ones installed with Strata |
| Strata Library | the folder with the Strata library |
| Strata Executable | the batch program, used by the viewer and the terminal |
| Terminal Command (Unix) | the terminal to open, with `%s` for the script, e.g. `alacritty -e %s` |

A change of datasets folder while an engine is open takes effect in a new
session.

## Updates

**Help > Check for updates...** asks GitHub for the latest Strata release and
offers to open its download page; **Skip this version** stops the reminder
until a newer one appears. With **Check for updates at startup** ticked (the
default), Strata checks once a day when it starts and only speaks up when there
is a new version. The settings are kept in the `[Updates]` section of
`strata.ini`. The check needs `curl`, which Windows 10, macOS and the Linux
package already provide.
