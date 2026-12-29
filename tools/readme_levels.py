#!/usr/bin/env python3
"""Level tables of the README pairs: coverage in deepeel, recompilation and its cost in m0boy.

One grid, edited here, rewrites the block between the "levels" markers of README.md / README.fr.md in this
repository (coverage only) and in m0boy (--m0boy DIR, default ../m0boy; recompilation only). A mark is 1 (done,
with a test or a documented replay), 0.5 (partial), 0 (missing) or None (does not apply: left out of the
percentage). Change a mark only with its evidence: a CTest, a journal entry, the capability matrix
(m0recomp --list-systems), docs/COMPATIBILITE-MATRICE.fr.md. --check also compares the native costs with
tests/bench_reference.json."""
import argparse
import json
import pathlib
import sys

N = None
H = .5
# coverage: machine explored / map reread by the recompiler with no miss (cov_loop_*) / native scout in campaigns
#           (profile .scout) / TAS films open (profile .movie_platforms) / same result as the recording emulator
# recompilation: native code checked against a reference / port mode tested / cost watched by CTest (bench_*) /
#                Vulkan renderer / handheld project generated
# cost: host instructions per guest instruction (native, interpreted), tests/bench_platforms.py on 2026-12-29, and
#       the entry of tests/bench_reference.json
PLATFORMS = [
    # name                           coverage           recompilation      cost
    ("Game Boy",                     (1, 1, 1, 1, H),   (1, 1, 1, 1, 1),   (12.91, 86.82, "gb")),
    ("Game Boy Color",               (1, 1, 1, 1, H),   (1, H, 1, 1, 0),   (53.19, 158.15, "gbc")),
    ("NES",                          (1, 1, 1, 1, H),   (1, 1, 1, 1, 1),   (8.57, 64.20, "nes")),
    ("SNES",                         (1, 1, 0, 1, 1),   (1, 1, 1, 1, 0),   (59.43, 831.67, "snes")),
    ("SG-1000",                      (1, 1, 0, 1, 0),   (1, 1, 1, 1, 1),   (13.46, 79.56, "sg1000")),
    ("Master System",                (1, 1, 1, 1, 0),   (1, 1, 1, 1, 1),   (16.25, 86.47, "sms")),
    ("Game Gear",                    (1, 1, 1, 1, 0),   (1, 1, 1, 1, 1),   (16.25, 87.36, "gg")),
    ("MSX1",                         (1, 1, 0, 1, 0),   (1, 1, 1, 1, 1),   (17.64, 81.45, "msx")),
    ("PC Engine",                    (1, 1, 0, 1, H),   (1, 1, 1, 1, 1),   (21.25, 55.47, "pce")),
    ("PC Engine CD",                 (1, 1, 0, 1, 0),   (1, 0, 1, 1, 0),   (14.52, 58.75, "pcecd")),
    ("Mega Drive (68000)",           (1, 1, 1, 1, H),   (1, 1, 1, 1, 1),   (29.52, 275.32, "md")),
    ("Neo Geo MVS (68000)",          (1, 1, 1, 1, 1),   (1, 1, 1, 1, 0),   (21.50, 493.45, "neogeo68k")),
    ("Neo Geo Pocket",               (1, 1, 1, 1, 0),   (1, 1, 1, 1, 0),   (26.20, 293.77, "ngp")),
    ("WonderSwan",                   (1, 1, 1, 1, H),   (1, 1, 1, 1, 0),   (47.30, 283.31, "ws")),
    ("Vectrex",                      (1, 1, 0, N, N),   (1, 0, 1, 0, 1),   (18.22, 143.35, "vectrex")),
    ("Saturn (SH-2)",                (1, H, 1, 1, H),   (1, 1, H, 1, 0),   (103.83, 351.69, None)),
    ("Game Boy Advance",             (1, H, H, 1, 1),   (1, H, 0, 1, 0),   None),
    ("GP32",                         (1, H, 0, N, N),   (1, H, 0, 0, H),   None),
    ("DOS",                          (1, 1, 0, N, N),   (1, 0, 1, 0, 0),   (19.29, 337.13, "dos")),
    ("META firmware (Cortex-M0+)",   (1, 1, 0, N, N),   (1, 0, 1, 0, 1),   (12.44, 218.89, "meta")),
    ("Pokitto firmware (Cortex-M0+)", (1, 1, 0, N, N),  (1, 0, 1, 0, 0),   (19.42, 252.29, "pokitto")),
    ("PICO-8 (Lua)",                 (N, N, N, N, N),   (H, N, 1, 0, 1),   (30.92, None, "pico8")),
]
TEXT = {
    "en": {
        "platform": "Source platform", "cov": "Coverage", "rec": "Recompilation", "all": "All platforms",
        "cov_cols": ["Explored", "Map reused with no miss", "Native scout", "TAS films", "Matches the source"],
        "rec_cols": ["Checked native code", "Port mode", "Watched cost", "Vulkan", "Handheld project"],
        "note": "These percentages are a **maturity grid**, not the share of a game's code that is found or "
                "compiled: that total is unknown and differs from game to game. Each criterion weighs the same. "
                "● done, with a test or a documented replay · ◐ partial · ○ missing · — does not apply (left out).",
        "cov_criteria": '**Explored**: the machine runs in deepeel and is explored by forks. **Map reused**: a CTest (`cov_loop_*`) explores a\ngenerated fixture, recompiles it with that map and checks that nothing is left to interpret (◐: shown on a game\nonly, or by hand). **Native scout**: the campaign recompiles the game and lets it explore (◐: on TAS films only).\n**TAS films**: deepeel opens the films of the console. **Matches the source**: a film gives the same screens or\nmemory as the emulator that recorded it (● to the end, ◐ over a part).',
        "rec_criteria": '**Checked native code**: compared with the interpreter or a reference machine. **Port mode**: the game as a C program\nrather than an emulated machine (◐: partial). **Watched cost**: a CTest (`bench_*`) fails when the cost rises.\n**Handheld project**: the recompiler writes a project for a handheld; that does not say that every game fits, or that\nit was tried on the console.',
        "cost_cols": ['Native', 'Interpreted', 'Gain'],
        "cost_title": 'Host instructions per source instruction',
        "cost_note": 'x86-64 instructions executed for one instruction of the original processor, measured on 29 December 2026 on small\ngenerated loops, not on games (Saturn: 28 December, no CTest). Lower is better. The harnesses do not all include the\nsame share of the machine: compare the two columns of a row rather than two rows. — not measured.',
        "see_cov": 'What the map is compiled into, and at what cost: [recompilation levels in m0boy](https://github.com/r043v/m0boy#readme).',
        "see_rec": 'How much of a game can be found: [coverage levels in deepeel](https://github.com/r043v/deepeel#readme).',
    },
    "fr": {
        "platform": "Plateforme source", "cov": "Couverture", "rec": "Recompilation", "all": "Ensemble",
        "cov_cols": ["Exploré", "Carte relue", "Éclaireur natif", "Films TAS", "Fidèle à la source"],
        "rec_cols": ["Natif vérifié", "Mode portage", "Coût surveillé", "Vulkan", "Projet portable"],
        "note": "Ces pourcentages sont une **grille de maturité**, et non la part du code d'un jeu qui est "
                "découverte ou compilée : ce total est inconnu et change d'un jeu à l'autre. Chaque critère pèse "
                "autant. ● fait, avec un test ou un rejeu documenté · ◐ partiel · ○ absent · — sans objet "
                "(hors calcul).",
        "cov_criteria": "**Exploré** : la machine tourne dans deepeel et s'explore par fourches. **Carte relue** : un CTest (`cov_loop_*`)\nexplore une fixture générée, la recompile avec cette carte et vérifie qu'il ne reste rien à interpréter (◐ : montré\nsur un jeu seulement, ou à la main). **Éclaireur natif** : la campagne recompile le jeu et le fait explorer (◐ : sur\nles films TAS seulement). **Films TAS** : deepeel ouvre les films de la console. **Fidèle à la source** : un film donne\nles mêmes écrans ou la même mémoire que l'émulateur qui l'a enregistré (● jusqu'au bout, ◐ sur une partie).",
        "rec_criteria": "**Natif vérifié** : comparé à l'interpréteur ou à une machine de référence. **Mode portage** : le jeu comme programme C\nplutôt que machine émulée (◐ : partiel). **Coût surveillé** : un CTest (`bench_*`) échoue si le coût monte.\n**Projet portable** : le recompilateur écrit un projet pour une console portable ; cela ne dit pas que tout jeu y\ntient, ni qu'il a été essayé sur la console.",
        "cost_cols": ['Natif', 'Interprété', 'Gain'],
        "cost_title": "Instructions hôte par instruction d'origine",
        "cost_note": "Instructions x86-64 exécutées pour une instruction du processeur d'origine, mesurées le 29 décembre 2026 sur de\npetites boucles générées, et non sur des jeux (Saturn : le 28 décembre, sans CTest). Moins vaut mieux. Les harnais\nn'embarquent pas tous la même part de la machine : comparer les deux colonnes d'une ligne plutôt que deux lignes.\n— non mesuré.",
        "see_cov": 'En quoi la carte est compilée, et à quel coût : [niveaux de recompilation dans m0boy](https://github.com/r043v/m0boy/blob/main/README.fr.md).',
        "see_rec": "Ce qu'on sait découvrir d'un jeu : [niveaux de couverture dans deepeel](https://github.com/r043v/deepeel/blob/master/README.fr.md).",
    },
}
MARK = {1: "●", .5: "◐", 0: "○", N: "—"}
BEGIN, END = "<!-- levels:begin (tools/readme_levels.py in deepeel) -->", "<!-- levels:end -->"


def percent(marks):
    used = [m for m in marks if m is not None]
    return None if not used else round(100 * sum(used) / len(used))


def fmt(value):
    return "—" if value is None else f"{value} %"


def number(value, lang):
    if value is None:
        return "—"
    text = f"{value:.1f}" if value < 100 else f"{value:.0f}"
    return text.replace(".", ",") if lang == "fr" else text


def detail(t, key, column, index):
    cols = t[column]
    values = [percent(p[index]) for p in PLATFORMS if percent(p[index]) is not None]
    out = [f"| {t['platform']} | " + " | ".join(cols) + f" | {t[key]} |", "|---|" + ":---:|" * len(cols) + "---:|"]
    out += [f"| {p[0]} | " + " | ".join(MARK[m] for m in p[index]) + f" | {fmt(percent(p[index]))} |"
            for p in PLATFORMS]
    out.append(f"| **{t['all']}** |" + " |" * len(cols) + f" **{round(sum(values) / len(values))} %** |")
    return out


def block(lang, kind):
    t = TEXT[lang]
    out = [BEGIN, "", t["note"], ""]
    if kind == "coverage":
        out += detail(t, "cov", "cov_cols", 1) + ["", t["cov_criteria"], "", t["see_cov"], "", END]
        return "\n".join(out)
    out += detail(t, "rec", "rec_cols", 2) + ["", t["rec_criteria"], "", f"### {t['cost_title']}", "", t["cost_note"], ""]
    out += [f"| {t['platform']} | " + " | ".join(t["cost_cols"]) + " |", "|---|---:|---:|---:|"]
    for name, _, _, cost in PLATFORMS:
        native, interpreted = cost[:2] if cost else (None, None)
        gain = "× " + number(interpreted / native, lang) if interpreted else "—"
        out.append(f"| {name} | {number(native, lang)} | {number(interpreted, lang)} | {gain} |")
    out += ["", t["see_rec"], "", END]
    return "\n".join(out)


def check_costs(root):
    reference = json.loads((root / "tests/bench_reference.json").read_text())
    for name, _, _, cost in PLATFORMS:
        if cost and cost[2] and abs(cost[0] / reference[cost[2]]["native"] - 1) > 0.05:
            sys.exit(f"{name}: cost {cost[0]} differs from bench_reference.json ({reference[cost[2]]['native']})")


def main():
    root = pathlib.Path(__file__).resolve().parents[1]
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--m0boy", type=pathlib.Path, default=root.parent / "m0boy")
    ap.add_argument("--check", action="store_true", help="exit 1 if a README is out of date")
    args = ap.parse_args()
    check_costs(root)
    stale = []
    for repo, kind in ((root, "coverage"), (args.m0boy, "recompilation")):
        for name, lang in (("README.md", "en"), ("README.fr.md", "fr")):
            path = repo / name
            text = path.read_text()
            if BEGIN not in text or END not in text:
                sys.exit(f"{path}: levels markers missing")
            new = text[:text.index(BEGIN)] + block(lang, kind) + text[text.index(END) + len(END):]
            if new != text:
                stale.append(str(path))
                if not args.check:
                    path.write_text(new)
    print("\n".join(stale) or "up to date")
    if args.check and stale:
        sys.exit(1)


if __name__ == "__main__":
    main()
