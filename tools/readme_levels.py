#!/usr/bin/env python3
"""Coverage and recompilation level tables of both README pairs.

One grid, edited here, rewrites the block between the "levels" markers of README.md / README.fr.md in this
repository and in m0boy (--m0boy DIR, default ../m0boy). A mark is 1 (done, with a test or a documented
replay), 0.5 (partial), 0 (missing) or None (does not apply: left out of the percentage). Change a mark only
with its evidence: a CTest, a journal entry, the capability matrix (m0recomp --list-systems)."""
import argparse
import pathlib
import sys

N = None
# coverage: machine explored / map reread by the recompiler with no miss / native scout in campaigns / TAS films open /
#           reference film in sync
# recompilation: native code checked against a reference / port mode tested / cost watched by CTest /
#                Vulkan renderer / handheld target
PLATFORMS = [
    # name                      coverage              recompilation
    ("Game Boy", (1, 1, 1, 1, .5), (1, 1, 1, 1, 1)),
    ("Game Boy Color", (1, 1, 1, 1, 1), (1, .5, 1, 1, 0)),
    ("NES", (1, 1, 1, 1, .5), (1, 1, 1, 1, 1)),
    ("SNES", (1, 1, 0, 1, .5), (1, 1, 1, 1, 0)),
    ("SG-1000", (1, 1, 0, 1, 0), (1, 1, 1, 1, 1)),
    ("Master System", (1, 1, 1, 1, 0), (1, 1, 1, 1, 1)),
    ("Game Gear", (1, 1, 1, 1, 0), (1, 1, 1, 1, 1)),
    ("MSX1", (1, 1, 0, 1, 0), (1, 1, 1, 1, 1)),
    ("PC Engine", (1, 1, 0, 1, .5), (1, 1, 1, 1, 1)),
    ("PC Engine CD", (1, 1, 0, 1, 0), (1, 0, 1, 1, 0)),
    ("Mega Drive", (1, 1, 1, 1, .5), (1, 1, 1, 1, 1)),
    ("Neo Geo MVS", (1, 1, 1, 1, 1), (1, 1, 1, 1, 0)),
    ("Neo Geo Pocket", (1, 1, 1, 1, 0), (1, 1, 1, 1, 0)),
    ("WonderSwan", (1, 1, 1, 1, .5), (1, 1, 1, 1, 0)),
    ("Vectrex", (1, 1, 0, N, N), (1, 0, 1, 0, 1)),
    ("Saturn", (1, 0, 1, 1, 1), (1, 1, .5, 1, 0)),
    ("Game Boy Advance", (1, 0, 1, 1, 1), (1, .5, .5, 1, 0)),
    ("GP32", (1, .5, 0, N, N), (1, .5, .5, 0, .5)),
    ("DOS", (1, 1, 0, N, N), (1, 0, 1, 0, 0)),
    ("META firmware (Cortex-M0+)", (1, 1, 0, N, N), (1, 0, 1, 0, 1)),
    ("Pokitto firmware (Cortex-M0+)", (1, 1, 0, N, N), (1, 0, 1, 0, 0)),
    ("PICO-8 (Lua)", (N, N, N, N, N), (.5, N, 1, 0, 1)),
]
TEXT = {
    "en": {
        "platform": "Source platform", "cov": "Coverage", "rec": "Recompilation", "all": "All platforms",
        "cov_cols": ["Explored", "Map reused with no miss", "Native scout", "TAS films", "Film in sync"],
        "rec_cols": ["Checked native code", "Port mode", "Watched cost", "Vulkan", "Handheld"],
        "note": "These percentages are a **maturity grid**, not the share of a game's code that is found or "
                "compiled: that total is unknown and differs from game to game. Each criterion weighs the same. "
                "● done, with a test or a documented replay · ◐ partial · ○ missing · — does not apply (left out).",
        "criteria": """**Coverage** (deepeel): the machine runs and is explored by forks; the recompiler reads the exported map and no instruction is left to
interpret on the test fixtures; campaigns recompile the game and let it explore; TAS films of the platform
open; a reference film replays in sync (● to the end, ◐ over part of it).

**Recompilation** (m0boy): native code compared with the interpreter or a reference machine; a tested port
mode (the game as a C program rather than an emulated machine); host instructions per guest instruction
watched by CTest; a Vulkan renderer; a handheld target besides the PC.""",
    },
    "fr": {
        "platform": "Plateforme source", "cov": "Couverture", "rec": "Recompilation", "all": "Ensemble",
        "cov_cols": ["Exploré", "Carte relue sans manque", "Éclaireur natif", "Films TAS", "Film synchrone"],
        "rec_cols": ["Natif vérifié", "Mode portage", "Coût surveillé", "Vulkan", "Console portable"],
        "note": "Ces pourcentages sont une **grille de maturité**, et non la part du code d'un jeu qui est "
                "découverte ou compilée : ce total est inconnu et change d'un jeu à l'autre. Chaque critère pèse "
                "autant. ● fait, avec un test ou un rejeu documenté · ◐ partiel · ○ absent · — sans objet "
                "(hors calcul).",
        "criteria": """**Couverture** (deepeel) : la machine tourne et s'explore par fourches ; le recompilateur relit la carte exportée et ne laisse aucune
instruction à interpréter sur les fixtures ; les campagnes recompilent le jeu et le font explorer ; les films TAS
de la plateforme s'ouvrent ; un film de référence se rejoue en synchro (● jusqu'au bout, ◐ sur une partie).

**Recompilation** (m0boy) : code natif comparé à l'interpréteur ou à une machine de référence ; mode portage
testé (le jeu comme programme C plutôt que machine émulée) ; instructions hôte par instruction invitée
surveillées par CTest ; rendu Vulkan ; console portable en plus du PC.""",
    },
}
MARK = {1: "●", .5: "◐", 0: "○", N: "—"}
BEGIN, END = "<!-- levels:begin (tools/readme_levels.py in deepeel) -->", "<!-- levels:end -->"


def percent(marks):
    used = [m for m in marks if m is not None]
    return None if not used else round(100 * sum(used) / len(used))


def fmt(value):
    return "—" if value is None else f"{value} %"


def block(lang):
    t = TEXT[lang]
    out = [BEGIN, "", t["note"], ""]
    mean = [round(sum(v) / len(v)) for v in
            ([percent(p[i]) for p in PLATFORMS if percent(p[i]) is not None] for i in (1, 2))]
    out += [f"| {t['platform']} | {t['cov']} | {t['rec']} |", "|---|---:|---:|"]
    out += [f"| {name} | {fmt(percent(cov))} | {fmt(percent(rec))} |" for name, cov, rec in PLATFORMS]
    out += [f"| **{t['all']}** | **{mean[0]} %** | **{mean[1]} %** |", ""]
    for key, column, index in (("cov", "cov_cols", 1), ("rec", "rec_cols", 2)):
        cols = t[column]
        out += [f"### {t[key]}", "", f"| {t['platform']} | " + " | ".join(cols) + " | % |",
                "|---|" + ":---:|" * len(cols) + "---:|"]
        out += [f"| {p[0]} | " + " | ".join(MARK[m] for m in p[index]) + f" | {fmt(percent(p[index]))} |"
                for p in PLATFORMS]
        out.append("")
    out += [t["criteria"], "", END]
    return "\n".join(out)


def main():
    root = pathlib.Path(__file__).resolve().parents[1]
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--m0boy", type=pathlib.Path, default=root.parent / "m0boy")
    ap.add_argument("--check", action="store_true", help="exit 1 if a README is out of date")
    args = ap.parse_args()
    stale = []
    for repo in (root, args.m0boy):
        for name, lang in (("README.md", "en"), ("README.fr.md", "fr")):
            path = repo / name
            text = path.read_text()
            if BEGIN not in text or END not in text:
                sys.exit(f"{path}: levels markers missing")
            new = text[:text.index(BEGIN)] + block(lang) + text[text.index(END) + len(END):]
            if new != text:
                stale.append(str(path))
                if not args.check:
                    path.write_text(new)
    print("\n".join(stale) or "up to date")
    if args.check and stale:
        sys.exit(1)


if __name__ == "__main__":
    main()
