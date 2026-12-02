#!/usr/bin/env python3
"""Render output/compat/results.jsonl (+ docs/compat_manual.json for platforms without an automatic oracle) as the
per-platform emulator tables of docs/COMPATIBILITE-MATRICE.fr.md (green / orange / red)."""
import json, os, re, collections, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GREEN, ORANGE, RED = "🟢", "🟠", "🔴"

def inconclusive(r):
    # GB/GBC: a sustained divergence from frame 1-2 (thousands of bytes) is the shape of a start-state/BIOS/ABI mismatch of the harness, not of a measured desync
    m = re.match(r"diverged \(frame (\d+)", r["result"])
    return r["sys"] in ("GB", "GBC") and bool(m) and int(m.group(1)) <= 2 and "sustained" in r["result"]

def verdict(rs):
    if rs and all(inconclusive(r) for r in rs): return ORANGE
    rs = [r for r in rs if not inconclusive(r)] or rs
    ok = [r for r in rs if r["result"].startswith("match")]
    bad = [r for r in rs if r["result"].startswith("diverged")]
    if ok and not bad: return GREEN
    if bad and not ok:
        return RED if any("sustained" in r["result"] for r in bad) else ORANGE
    return ORANGE

def cell(r):
    t = r["result"]
    if t.startswith("match"): return "%s : S (%s)" % (r["id"], t[7:-1])
    if inconclusive(r): return "%s : non concluant (écart dès la trame 1, état de départ du harnais à confirmer)" % r["id"]
    if ", screen " in t: return "%s : écran %s" % (r["id"], t.split("screen ", 1)[1].rstrip(")"))
    m = re.search(r"frame (\d+).*?(\d+) byte\(s\) differ, (\w+)", t)
    if m: return "%s : diverge trame %s (%s o., %s)" % (r["id"], m.group(1), m.group(2), m.group(3))
    return "%s : %s" % (r["id"], t[:70])

def main():
    rows = [json.loads(l) for l in open(ROOT + "/output/compat/results.jsonl")]
    manual = json.load(open(ROOT + "/docs/compat_manual.json")) if os.path.exists(ROOT + "/docs/compat_manual.json") else []
    by = collections.defaultdict(lambda: collections.defaultdict(list))
    for r in rows: by[r["sys"]][r["emu"]].append(r)
    out = ["# Matrice de compatibilité : émulateurs d'enregistrement, par plateforme", "",
           "Généré par `tools/compat_table.py` d'après `tools/compat_matrix.py` (rejeu des films TASVideos locaux contre l'émulateur source). "
           "Observations de l'outil (RAM à zéro, profils `profiles/compat`), **pas** des mesures de matériel.", "",
           "- 🟢 **S** : synchro confirmée contre l'émulateur réel (deux films concordants, ou le seul film disponible).",
           "- 🟠 : partielle (divergence tardive ou transitoire, résultats mêlés) ou **non établie** (pas d'oracle sur ce poste, ROM absente, film trop court).",
           "- 🔴 : désynchro franche (divergence soutenue ou dès les premières trames).", "",
           "**Critère d'écran** (`src/core/screencmp.h`, `desync run`) : quand les deux cœurs fournissent leur écran (cœurs BizHawk), le verdict vient de la comparaison "
           "trame par trame, pas de la RAM : une trame est « écartée » si au moins 5 % de ses pixels diffèrent de plus de 16 par canal (`--screen-pct`, `--screen-tol`). "
           "Moins de 3 trames écartées d'affilée et écran final égal : 🟢 (un octet de RAM qui diffère ne suffit pas) ; série de 3 à 29 qui se résorbe : 🟠 ; 30 d'affilée ou écran encore écarté à la fin : 🔴. "
           "Seuils estimés par l'outil, à ajuster sur mesures.", "",
           "Un émulateur s'arrête après 2 synchros confirmées (au plus 3 essais). Les résultats « erreur » (autre version de ROM, format de film) ne comptent pas comme essai.", ""]
    for s in sorted(set(by) | {m["sys"] for m in manual}):
        out += ["## " + s, "", "| | Émulateur (révision) | Films rejoués | Détail |", "|---|---|---|---|"]
        items = []
        for e, rs in by.get(s, {}).items():
            real = [r for r in rs if not r["result"].startswith("error")]
            if real: items.append((e, verdict(real), real, "; ".join(cell(r) for r in real)))
            else: items.append((e, ORANGE, rs, "non testable : " + rs[0]["result"][7:90]))
        for m in manual:
            if m["sys"] == s: items.append((m["emu"], {"G": GREEN, "O": ORANGE, "R": RED}[m["c"]], [], m["note"]))
        for e, c, rs, d in sorted(items, key=lambda x: x[0]):
            out.append("| %s | %s | %s | %s |" % (c, e, ", ".join(r["id"] for r in rs) or "—", d))
        out.append("")
    open(ROOT + "/docs/COMPATIBILITE-MATRICE.fr.md", "w").write("\n".join(out))
main()
