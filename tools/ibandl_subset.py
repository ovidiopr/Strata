#!/usr/bin/env python3
"""Copies the elastic-scattering tables of IBANDL into data/ibandl.

Usage: ibandl_subset.py <IBANDL zip> <output folder>

The zip is a release of the IBANDL archive of the IAEA Nuclear Data Section
(e.g. IBANDL-DATA-20240925.zip), with the tables in <folder>/<file>.r33.
A table is kept when Strata's R33 reader accepts it: elastic scattering of
the projectile, an energy distribution in mb or rr, a valid angle and at
least two points.  index.tsv lists what each table covers.
"""
import os
import re
import sys
import zipfile

SYMBOLS = ("H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar K Ca Sc Ti V Cr Mn Fe Co Ni Cu Zn Ga Ge As Se Br Kr "
           "Rb Sr Y Zr Nb Mo Tc Ru Rh Pd Ag Cd In Sn Sb Te I Xe Cs Ba La Ce Pr Nd Pm Sm Eu Gd Tb Dy Ho Er Tm Yb "
           "Lu Hf Ta W Re Os Ir Pt Au Hg Tl Pb Bi Po At Rn Fr Ra Ac Th Pa U").split()


def nuclide(text):
    t = text.strip()
    low = t.lower()
    special = {"a": (2, 4), "alpha": (2, 4), "p": (1, 1), "d": (1, 2), "t": (1, 3), "he3": (2, 3)}
    if low in special:
        return special[low]
    m = re.match(r"^\d+-([A-Za-z]+)-(\d+)", t)
    if m:
        t = (m.group(2) if int(m.group(2)) > 0 else "") + m.group(1)
    if t.lower().startswith("nat"):
        t = t[3:]
    m = re.match(r"^(\d*)([A-Za-z]+)", t)
    if not m:
        return None
    sym = m.group(2).capitalize()
    if sym not in SYMBOLS:
        return None
    return SYMBOLS.index(sym) + 1, int(m.group(1)) if m.group(1) else 0


def numbers(text):
    return [float(x) for x in re.findall(r"[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?", text)]


def table(text):
    head, points, in_data = {}, [], False
    for line in text.replace("\r", "").split("\n"):
        s = line.strip()
        if in_data:
            if s.lower().replace(" ", "").replace("_", "").startswith("enddata"):
                break
            v = numbers(s)
            if len(v) >= 3:
                points.append((v[0], v[2]))
            continue
        if ":" not in s:
            continue
        key, value = s.split(":", 1)
        key = key.strip().lower()
        if key == "data":
            in_data = True
            continue
        head.setdefault(key, value.strip())
    if head.get("distribution", "energy").lower() != "energy":
        return None
    units = head.get("units", "mb").lower()
    if units not in ("mb", "rr"):
        return None
    theta = numbers(head.get("theta", ""))
    if not theta or not 0 < theta[0] < 180:
        return None
    enf = numbers(head.get("enfactors", head.get("energy factors", ""))) or [1.0]
    if any(x != 0 for x in enf[1:]):
        return None
    rx = head.get("reaction", "")
    m = re.match(r"^([^(]*)\(([^,]*),([^)]*)\)", rx)
    if not m:
        return None
    target, proj = nuclide(m.group(1)), nuclide(m.group(2))
    if not target or not proj:
        return None
    zeds = numbers(head.get("zeds", ""))
    if len(zeds) >= 2 and (int(zeds[0]) != proj[0] or int(zeds[1]) != target[0]):
        return None
    out = m.group(3).strip()
    level = re.search(r"(?<=[A-Za-z])(\d+)$", out)
    if level:
        out = out[:level.start()]
    if out.lower() == "el":
        product = proj
    else:
        product = nuclide(out)
    if not product or product[0] != proj[0] or (proj[1] and product[1] and product[1] != proj[1]):
        return None
    if level and int(level.group(1)) != 0:
        return None
    energies = sorted({e * enf[0] for e, r in points if e * enf[0] > 0 and r >= 0})
    if len(energies) < 2:
        return None
    source = re.sub(r"\s+", " ", head.get("source", "")).strip()
    return proj, target, theta[0], energies[0], energies[-1], len(energies), units, source


def main():
    zip_path, out = sys.argv[1], sys.argv[2]
    rows = []
    with zipfile.ZipFile(zip_path) as z:
        for name in sorted(z.namelist()):
            parts = name.split("/")
            if len(parts) < 2 or not name.lower().endswith(".r33"):
                continue
            raw = z.read(name)
            t = table(raw.decode("latin-1"))
            if t is None:
                continue
            rel = "/".join(parts[-2:])
            dest = os.path.join(out, rel)
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            with open(dest, "wb") as f:
                f.write(raw)
            (z1, a1), (z2, a2), theta, emin, emax, n, units, source = t
            rows.append("\t".join([rel, str(z1), str(a1), str(z2), str(a2), "%g" % theta,
                                   "%g" % emin, "%g" % emax, str(n), units, source.replace("\t", " ")]))
    with open(os.path.join(out, "index.tsv"), "w", encoding="utf-8") as f:
        f.write("# file\tz1\ta1\tz2\ta2\ttheta_deg\temin_keV\temax_keV\tpoints\tunits\tsource\n")
        f.write("\n".join(rows) + "\n")
    print("%d tables" % len(rows))


if __name__ == "__main__":
    main()
