# IBANDL elastic-scattering tables

These are the elastic-scattering cross-section tables of IBANDL, the Ion Beam
Analysis Nuclear Data Library of the IAEA Nuclear Data Section, that Strata's
R33 reader accepts. The RBS tab of the window suggests them for a beam, a
detector angle and a sample, and a macro loads one as

```
/strata/rbs/crossSection/load ibandl:o6a/o6aa0x.r33
```

## Licence

```
"IBANDL - Ion Beam Analysis Nuclear Data Library"
 IAEA-NDS, 2005-2023, version 2023-10-20

Copyright: (c) 2005-2023, International Atomic Energy Agency (IAEA)
License:   Creative Commons — Attribution 4.0 International (CC BY 4.0)
           https://creativecommons.org/licenses/by/4.0/
```

Source: IAEA Nuclear Data Section, IBANDL, release `IBANDL-DATA-20240925.zip`,
https://www-nds.iaea.org/exfor/ibandl.htm

Changes: only the tables listed in `index.tsv` are included, each unchanged,
in its original folder and under its original name. `index.tsv` was added;
it lists, for each table, the projectile and target (Z and A, A = 0 for the
natural element), the angle, the energy range, the number of points, the
units and the source.

## Citing

Each table names in its `Source` line the work it comes from; cite that
work when you use the table. For the library:

D. Abriola, N. Barradas, I. Bogdanović-Radović, M. Chiari, A. Gurbich,
C. Jeynes et al., Nucl. Instrum. Methods B 269 (2011) 2972,
https://doi.org/10.1016/j.nimb.2011.04.056

## Selection

`tools/ibandl_subset.py` makes this folder from the release zip. A table is
kept when it describes elastic scattering of the projectile, ground state to
ground state (`(a,a)`, `(a,a0)`, `(p,p0)`, or EXFOR's `(A,EL)`), as an energy
distribution in mb/sr or as a ratio to Rutherford, at a valid angle, with at
least two points.
