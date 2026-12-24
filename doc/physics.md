# Physics models in Strata

A short guide to choosing physics. It names what each option contains and
where it does and does not apply; the references and the Geant4 Physics List
Guide [1] give the details.

Physics is chosen with `/strata/physics/addPhysics <name>` before
`/run/initialize`: one electromagnetic (EM) list, plus any hadronic
components. Production cuts (`/run/setCut`) and the `/process/em/` commands
of Geant4 refine any list.

## Strata's EM lists

| List | Contents | Use for | Not for |
| --- | --- | --- | --- |
| `standardNR` | Standard EM; explicit screened nuclear collisions with recoils [2]; ICRU 49/73 electronic stopping [3,4] | Ion implantation, ranges, recoils, NIEL and dpa | Ions slower than 100 eV/nucleon (they are stopped) |
| `srim` | `standardNR` with ZBL screening [5] and electronic stopping from SRIM tables you load | Comparisons with SRIM/TRIM ([srim-comparison.md](srim-comparison.md)) | Results meant to be independent of SRIM's stopping |
| `local` | Standard EM with Urban multiple scattering [6], ICRU 73 ion stopping and continuous nuclear stopping | General work with electrons, photons and light ions | Recoils or displacement damage |
| `standardATIMA` | Standard EM with ATIMA energy loss for ions [7] | Swift heavy ions (MeV/nucleon to GeV/nucleon) | Low-energy ions |
| `standard5D` | Standard EM with 5D Bethe–Heitler pair conversion [8] | Pair-conversion kinematics, γ polarisation | Anything else, where it only costs time |

### Nuclear stopping in `standardNR` and `srim`

The screened nuclear recoil process [2] samples individual collisions with a
screened Coulomb potential (ZBL universal screening [5]) and creates the
recoiling atoms, which are then transported themselves. This is the
binary-collision picture of TRIM, inside Geant4. Points to keep in mind:

* Collisions transferring less than 10 eV are not sampled (but see the next
  point), and recoils below 100 eV are not created: their energy is
  deposited on the spot.
* Between 1 and 100 MeV/nucleon, p, d, t, He3 and alpha also get WentzelVI
  multiple scattering [6] for the small momentum transfers; above 100
  MeV/nucleon all ions use Urban multiple scattering and no explicit recoils.
* Geant4 stops charged hadrons and ions below `lowestMuHadEnergy` (1 keV by
  default). For keV ions set `/process/em/lowestMuHadEnergy 100 eV`.
* NIEL is split with the Lindhard–Robinson partition [9] of the most
  abundant element of the material, an approximation for compounds.
* The material is amorphous, except in the crystal layers described below.

## Geant4 EM lists

| List | Contents | Use for |
| --- | --- | --- |
| `standard_opt0` | Geant4 default EM | High-energy work, speed |
| `standard_opt1`, `standard_opt2` | Faster, less precise variants | Large high-energy simulations |
| `standard_opt3` | Urban multiple scattering for all charged particles, finer steps | Medical and space applications |
| `standard_opt4` | Most accurate standard and low-energy models combined | Precision for e±, γ and light ions |
| `standardSS` | Single Coulomb scattering instead of multiple scattering | Reference angular distributions (slow) |
| `standardWVI`, `standardGS` | Default with WentzelVI or Goudsmit–Saunderson for e± | Electron transport studies |
| `livermore`, `penelope`, `lowenergy` | Low-energy photon and electron models with atomic shell structure | X-rays, fluorescence, PIXE, photon attenuation |
| `dna`, `dna_opt2`, `dna_opt4`, `dna_opt6` | Geant4-DNA track structure [10] | Nanometre-scale tracks in liquid water (G4_WATER) only |
| `ionGasModels` | `standard_opt0`, but ions from Li on keep the charge state given to `/gun/ion` | Ions crossing a thin gas |

None of these includes the screened nuclear recoil process, so the damage
histograms stay empty. `standard_opt0`, `standard_opt1`, `standard_opt2`,
`standardGS`, `lowenergy` and `ionGasModels` have no nuclear stopping at all.
`standard_opt3`, `standard_opt4`, `livermore` and `penelope` take it from the
ion along the step, without recoils.

**Slow heavy ions.** With those last four, an ion that stops within one step
can deposit more energy than it has, because the electronic and the nuclear
losses of the step are taken separately: 10 keV F in water deposits 10.4 keV. The energy balance of the run summary shows it.
A step limit well under the range avoids it (`/strata/stepMax`; 5 nm in that
case, for a range of 20 nm), and so does `standardNR`.

## Energy loss of heavy ions

From lithium on, the electronic energy loss below about 2 MeV/nucleon is that
of:

* **tables** (ICRU 73 [4], as distributed with Geant4) in `standardNR`,
  `srim` without a table of its own, `local`, `standard_opt3`,
  `standard_opt4`, `standardSS`, `livermore`, `penelope`, `lowenergy` and the
  lists built on `standard_opt4`. The tables go from Li to Hg; ions beyond Hg
  follow the square of their mean charge. Compounds without a table are added
  by Bragg's rule. Elements without one (F, Na, Mg, Cl, K, Ca, Sc, V, Cr, Mn,
  Co, Y, Nb, Ru, Rh, Pd, I, Cs, Ba, La, Re, Ir, Hg, Bi and others) are
  interpolated between their neighbours, stopping power per electron against
  atomic number. Tried on the elements that do have a table, this is off by
  5 % on average at 1 MeV/nucleon and 10 % at 0.025 MeV/nucleon, and by up to
  40 % (gold: 80 %) in the worst case at low energy.
* **the proton's stopping power** times the square of the effective charge in
  `standard_opt0` to `standard_opt2`, `standardGS`, `standard5D` and
  `standardATIMA`. It is within
  10 % of the tables for C and 25 to 45 % above them for 25 MeV Br.
* **ATIMA** [7] in `standardWVI`.

For slow ions heavier than Ne prefer a list with the tables.

Geant4 11.4 has several errors here that Strata corrects in all its lists; see
`IonEnergyLoss` in [developers.md](developers.md). Results of the same list in
another Geant4 application can therefore differ. The step of the ions is
limited to 10 % of their range down to 10 nm, where Geant4 stops at 1 µm;
`/process/eLoss/StepFunctionIons` after the list changes it.

## Hadronic physics

| Name | Contents | Use for |
| --- | --- | --- |
| `hadron_therapy` | `standard_opt4`, QGSP_BIC, binary ion cascade, elastic, stopping, radioactive decay, neutron cut | Proton and ion beams with nuclear reactions |
| `hadron_therapy_hp` | As above, with high-precision (HP) neutron models below 20 MeV | The same, when neutron transport matters |
| `neutron_hp` | `standard_opt4`, HP neutrons with thermal scattering [11], stopping, radioactive decay; no neutron cut | Shielding, moderators, activation |

Components can be added one by one (`rad_decay`, `elastic`, `elastic_hp`,
`elastic_hpt`, `qgsp_bic`, `qgsp_bic_hp`, `binary`, `binary_ion`,
`binary_cascade`, `gamma_nuc`, `extra_physics`, `stopping`,
`neutron_tracking`); see [commands.md](commands.md). HP models need the
G4NDL dataset.

## Displacement damage

With `standardNR` or `srim`, every recoil above the displacement threshold
Ed is scored as:

* **NRT-dpa** [12], from the damage energy of the Lindhard–Robinson
  partition [9]. This is what SRIM calls Kinchin–Pease mode; compare with
  SRIM's quick calculation, not with its full-cascade vacancy count [13].
* **arc-dpa** [14], which corrects NRT for athermal recombination. Its
  constants b and c are built in for Fe, Cu, Ni, Pd, Pt and W; other
  materials need `/strata/damage/setArc`.

Both are binary-collision estimates of primary damage, not of the defects
that survive.

## Channeling

In a crystal layer (`/strata/geometry/crystal`), a light ion within five
Lindhard angles ψ1 [15] of the axis, and faster than 50 keV per nucleon, is
taken over by Strata's channeling model. Further from the axis, or slower, it
goes back to the amorphous physics of the list in use. The ion is taken at the
surface of the layer, with or without a step limit.

* **Crystal.** The cell, the atomic sites and their thermal vibrations are
  built in: Debye model for Si, Ge, diamond and W (Debye temperatures 543,
  290, 1860 and 310 K, the values usual in channeling work; measurements on
  Si suggest 490–510 K), and the measured anisotropic displacement tensors
  for quartz [19].
* **Continuum potential.** The atoms are projected on the plane transverse to
  the axis. The potential of the strings is the Fourier sum of Molière atoms
  [16] with Lindhard's screening length, smeared by the thermal vibrations;
  the field and the electron density come from the same sum, and the nuclear
  density of each element is a sum of Gaussians. Against the Geant4
  G4CHANNELING data (Doyle–Turner atoms), the well depths for the ⟨100⟩,
  ⟨110⟩ and ⟨111⟩ axes of Si, Ge and diamond and ⟨111⟩ of W agree within 10 %.
* **Transport.** The transverse motion is integrated in the field. The
  electronic stopping is half that of the random crystal and half scaled by
  the local electron density (Lindhard's equipartition [15]), with Bohr
  straggling at the local density, drawn from a gamma distribution so that
  the mean loss is kept over sub-steps of a nanometre. Electrons deflect the ion by (m/2M)·ΔE/E per
  direction; nuclei scatter it at the local nuclear density, small angles as
  a Gaussian and larger ones as single screened-Rutherford collisions [16].
* **Backscattering.** Each element's yield in a channeled step is weighted by
  its mean nuclear density along the step, relative to random.
* **Displaced atoms.** A damaged crystal has a fraction f of its atoms
  displaced at random at each depth. The nuclear density becomes
  (1 − f)·crystal + f·random, for backscattering and for nuclear scattering,
  the electron density likewise, and the transverse force is scaled by 1 − f.

Checked against Barrett's calculations [17] and against measurement: for
2 MeV He along Si⟨100⟩ the minimum yield is 3 % and the half-width of the dip
0.40° (Barrett: 0.43°); for 3.035 MeV He along quartz [0001] the aligned to
random ratio agrees with measured spectra within 0.01 down to about 1.2 µm,
and grows faster than measured below that. For quartz irradiated with
25 MeV Br (1 to 6 × 10^11 cm^-2), a uniform displaced fraction taken from each
spectrum's surface yield reproduces the measured aligned to random ratio at
depth within 0.08.

Two crystal layers in contact are two crystals, not in register: an ion that
goes from one to the other enters it at a new random place among its strings.
Part of the channeled beam is lost there, even between layers of the same
crystal and orientation. Cutting 1000 nm of aligned Si into two layers raises
the RBS yield of 2 MeV He by about 50 %, so a crystal should be one layer.

Limits: axial channeling only (planar channeling is not modelled); light
ions; the potential of neutral Molière atoms; and the atoms knocked in
channeled steps are not tracked: their energy stays where they are hit, and
from 10 eV, as in `standardNR`, they count for the NIEL and for h1[4] to
h1[6], whatever the physics list. For 2 MeV He in 500 nm of Si, aligned but
with all atoms displaced, this gives 10 % more dpa and 23 % more NIEL than
the amorphous layer in `standardNR`. See Gemmell [18] for a review of channeling.

## References

1. Geant4 Collaboration, *Physics List Guide*,
   https://geant4.web.cern.ch/documentation/ ; S. Agostinelli et al.,
   Nucl. Instrum. Methods A 506 (2003) 250,
   https://doi.org/10.1016/S0168-9002(03)01368-8 ; J. Allison et al.,
   Nucl. Instrum. Methods A 835 (2016) 186,
   https://doi.org/10.1016/j.nima.2016.06.125
2. M. H. Mendenhall, R. A. Weller, Nucl. Instrum. Methods B 227 (2005) 420,
   https://doi.org/10.1016/j.nimb.2004.08.014
3. ICRU Report 49, *Stopping Powers and Ranges for Protons and Alpha
   Particles* (1993), https://doi.org/10.1093/jicru/os25.2.Report49
4. ICRU Report 73, *Stopping of Ions Heavier than Helium*, J. ICRU 5 (1)
   (2005), https://doi.org/10.1093/jicru/ndi001
5. J. F. Ziegler, M. D. Ziegler, J. P. Biersack, Nucl. Instrum. Methods B 268
   (2010) 1818, https://doi.org/10.1016/j.nimb.2010.02.091
6. V. N. Ivanchenko, O. Kadri, M. Maire, L. Urban, J. Phys. Conf. Ser. 219
   (2010) 032045, https://doi.org/10.1088/1742-6596/219/3/032045
7. ATIMA, GSI, https://web-docs.gsi.de/~weick/atima/ ; J. Lindhard,
   A. H. Sørensen, Phys. Rev. A 53 (1996) 2443,
   https://doi.org/10.1103/PhysRevA.53.2443
8. D. Bernard, Nucl. Instrum. Methods A 899 (2018) 85,
   https://doi.org/10.1016/j.nima.2018.05.021 ; I. Semeniouk, D. Bernard,
   Nucl. Instrum. Methods A 936 (2019) 290,
   https://doi.org/10.1016/j.nima.2018.09.154
9. J. Lindhard, V. Nielsen, M. Scharff, P. V. Thomsen, Mat. Fys. Medd. Dan.
   Vid. Selsk. 33 (10) (1963), https://www.osti.gov/biblio/4701226 ;
   M. T. Robinson, in *Radiation-Induced Voids in Metals*, Albany (1972) 397
   (neither has a DOI). Strata uses the form given by I. Jun, IEEE Trans.
   Nucl. Sci. 48 (2001) 162, https://doi.org/10.1109/23.907581
10. S. Incerti et al., Med. Phys. 45 (2018) e722,
    https://doi.org/10.1002/mp.13048
11. L. Thulliez, C. Jouanne, E. Dumonteil, Nucl. Instrum. Methods A 1027
    (2022) 166187, https://doi.org/10.1016/j.nima.2021.166187
12. M. J. Norgett, M. T. Robinson, I. M. Torrens, Nucl. Eng. Des. 33 (1975)
    50, https://doi.org/10.1016/0029-5493(75)90035-7
13. R. E. Stoller et al., Nucl. Instrum. Methods B 310 (2013) 75,
    https://doi.org/10.1016/j.nimb.2013.05.008
14. K. Nordlund et al., Nat. Commun. 9 (2018) 1084,
    https://doi.org/10.1038/s41467-018-03415-5
15. J. Lindhard, Mat. Fys. Medd. Dan. Vid. Selsk. 34 (14) (1965),
    https://www.osti.gov/biblio/4546261 (no DOI)
16. G. Molière, Z. Naturforsch. A 2 (1947) 133,
    https://doi.org/10.1515/zna-1947-0302
17. J. H. Barrett, Phys. Rev. B 3 (1971) 1527,
    https://doi.org/10.1103/PhysRevB.3.1527
18. D. S. Gemmell, Rev. Mod. Phys. 46 (1974) 129,
    https://doi.org/10.1103/RevModPhys.46.129
19. L. Levien, C. T. Prewitt, D. J. Weidner, Am. Mineral. 65 (1980) 920
    (no DOI), https://rruff.geo.arizona.edu/AMS/minerals/Quartz
