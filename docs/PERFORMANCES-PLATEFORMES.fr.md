# Performances et rendu, plateforme par plateforme

Relevé du 27 décembre 2026. Les chiffres sont des observations des outils, repris des audits et de
`m0boy/docs/PERFORMANCES.fr.md` : jeux, durées et harnais diffèrent, **les lignes ne se comparent pas entre elles**.
« — » veut dire non mesuré.

## Coût par trame et par instruction d'origine

M/trame : millions d'instructions hôte par trame émulée, tout compris (processeur, image, son).

| Plateforme | Instructions hôte par instruction d'origine (code traduit) | M/trame sur un jeu | Poste dominant connu |
|---|---:|---:|---|
| Game Boy | 9,1 | 0,42 | conversion d'image de l'hôte (57 % sur banc) |
| Game Boy Color (Zelda DX) | — | — (31,0 G sur 402 reprises, trames non consignées) | rendu |
| NES | 9,1 | 1,7 | conversion de l'hôte et PPU |
| Master System, Game Gear | 11 | — (0,46 sur banc) | VDP (81 % sur banc) |
| MSX (Aleste) | — | 1,85 | — |
| PC Engine | — | — | — |
| Vectrex (Gravitrex) | — | 0,89 | rémanence |
| Mega Drive (Sonic 3) | 23 | 2,8 | son (64 % sur banc), puis 68000 |
| Neo Geo (Metal Slug) | 16,7 (68000, dans la région) | 2,8 | — |
| Neo Geo Pocket | — (refonte en cours) | 3,8 | — |
| SNES | environ 50 (89 avant le 27/12) | 6,4 (avant le 27/12) | SPC700 et DSP (environ 60 % sur banc) |
| WonderSwan (Rockman & Forte) | 41 (calcul sans attente) | 5,5 | affichage (environ 90 %) |
| Saturn | — | — | SH-2 environ 62 %, vidéo 13 %, périphériques 5 % (sous `watch`) |
| GBA, GP32, DOS, Cortex-M0+ | — | — | — |

Ce qui manque : une ventilation **par poste** (processeur, vidéo, son, périphériques, synchronisation, conversion de
l'hôte) faite de la même façon partout, sur un jeu réel et hors boucle d'attente.

## Mesures homogènes par poste

Même procédure partout : couverture par deepeel (campagne de 300 s au plus, 2 ouvriers, sans film ajouté à la main),
recompilation par `m0recomp`, harnais sans fenêtre du projet généré, **1800 trames sans entrée** (démarrage, titre,
démonstration), `-O3` avec LTO, sans PGO. Ce sont des observations des outils sur un x86 chargé, pas des mesures de
matériel. Versions : deepeel f860c3fe (0.614.7), m0boy 50fdb84b.

Postes : *processeur* = code recompilé et interpréteur du processeur invité ; *vidéo* = puce graphique émulée ;
*son* ; *périph.* = accès bus, minuteries, DMA, interruptions, synchronisation ; *hôte* = ce que le harnais fait de
l'image (réception et empreinte) — **ce n'est pas** la conversion d'une fenêtre SDL, non mesurée (la fenêtre PC avec
pilote factice est dominée par le lancement de SDL) ; *libc* = bibliothèques partagées, surtout copies mémoire.
Les parts sont échantillonnées (un échantillon toutes les 100 003 instructions) : sous 1 %, la valeur n'est
qu'indicative.

Le rapport « hôte / invitée » est le poste *processeur* du binaire recompilé divisé par le nombre d'instructions
qu'exécute `--interp` **hors des boucles d'attente que le recompilateur saute**. Une attente sautée n'est pas un gain
de traduction et n'entre pas dans le calcul.

| Plateforme (jeu) | G | M/trame | Processeur | Vidéo | Son | Périph. | Hôte | libc | Hôte / invitée | Empreinte = `--interp` |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| Game Boy (mire 144p) | 0,97 | 0,54 | 1,5 % | 59,8 % | — | 1,1 % | 35,0 % | 2,5 % | 11 | image oui ; WRAM : seuls des octets sous SP diffèrent |
| Game Boy Color (RPG, 2 Mio) | 1,26 | 0,70 | 4,8 % | 46,5 % | — | 13,2 % | 31,2 % | 4,1 % | 11 | **non** |
<!-- LIGNES -->

### Game Boy

```sh
m0recomp jeu.gb --target pc --coverage cov/gb/game.cov -o gen/gb      # 10 098 instructions, 8 attentes, 1 délai
cmake -G Ninja -S gen/gb/host -B gen/gb/b -DCMAKE_C_FLAGS=-g && ninja -j1 -C gen/gb/b game_host game_profile
gen/gb/b/game_host --frames 1800 [--interp]                            # run_hash, state_hash, interp_instrs
gen/gb/b/game_profile --frames 1800 --interp --coverage gb.hits        # compte par adresse
```

`--interp` : 1,09 G (processeur 0,127 G). Instructions invitées : 1 530 977, dont 148 722 dans les attentes, soit
1 382 255 utiles (768 par trame : le programme dort presque toujours en `HALT`). Le binaire recompilé interprète
encore 43 995 instructions. Interprété, le processeur coûte environ 83 instructions hôte par instruction comptée.
Le harnais ne synthétise pas le son (« — »).

### Game Boy Color

```sh
m0recomp jeu.gbc --cgb --target pc --coverage cov/gbc/game.cov -o gen/gbc   # 49 926 instructions, 21 attentes, 2 délais
cmake -G Ninja -S gen/gbc/host -B gen/gbc/b -DCMAKE_C_FLAGS=-g && ninja -j1 -C gen/gbc/b game_host game_profile
gen/gbc/b/game_host --frames 1800 [--interp]
gen/gbc/b/game_host --frames 1800 --hash-every 1 [--interp]                # image et état trame par trame
```

La couverture de 300 s ne voit que 1,8 % de code de la ROM ; le binaire interprète 222 310 instructions.
`--interp` : 1,80 G (processeur 0,505 G). Instructions invitées : 5 272 819, dont 7 781 en attente (le jeu attend
surtout en `HALT`), soit 5 265 038 utiles.

### Commandes communes

```sh
export TMPDIR=$PWD/tmp SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy; unset DISPLAY WAYLAND_DISPLAY
# deepeel 0.614.7 ne compile pas avec m0boy 50fdb84b (voir « Défauts ») : m0boy d'avant ad6955d1 pour deepeel seul
mkdir -p m0boy-cov && git -C m0boy archive ad6955d1~1 | tar -x -C m0boy-cov
cmake -G Ninja -S memscan -B build/memscan -DM0BOY_DIR=$PWD/m0boy-cov -DDP_LTO=OFF -DBUILD_TESTS=OFF
ninja -j1 -C build/memscan deepeel
cmake -G Ninja -S m0boy -B build/m0boy -DM0BOY_LTO=OFF && ninja -j1 -C build/m0boy m0recomp
# couverture (la ROM est copiée hors des dépôts)
taskset -c 0-1 timeout -k 30 -s INT 300 build/memscan/deepeel jeu.ext --no-build --no-dasm --out cov/ext
# mesure (BIN = harnais du projet généré, construit avec -DCMAKE_C_FLAGS=-g)
perf stat -e instructions:u BIN --frames 1800 [--interp]
perf record -q -e instructions:u -c 100003 -o perf.data BIN --frames 1800 [--interp]
python3 -I postes.py perf.data 1800 NOM_DU_BINAIRE -v
```

`postes.py` :

```python
#!/usr/bin/env python3
# postes.py perf.data FRAMES BINARY_NAME : host instructions per subsystem, from `perf record -e instructions:u`.
import re, subprocess, sys
data, frames, binary = sys.argv[1], int(sys.argv[2]), sys.argv[3]
out = subprocess.run(["perf", "report", "-i", data, "--stdio", "--no-children", "--no-inline", "-F", "period,dso,srcfile,sym",
                      "--sort", "dso,srcfile,sym", "-t", ";"], capture_output=True, text=True).stdout
RULES = [  # first match wins; on "source_file symbol"
    ("harnais", r"(_host\.c|gba_boot\.c|_hash\.h|m0_host_util\.h)|run_hash|m0_hash"),
    ("vidéo", r"ppu|tms9918|gg_vdp|gg_render|sg_render|gg_display|vdc\.c|ngp_gfx|display|m0_scale|m0_pal16|render|raster"),
    ("son", r"apu|audio|psg|dsp|snes_smp|ngp_z80|gg_psg|sound|mixer"),
    ("processeur", r"game_gen|game\d*\.c|^ ?game|r\d+_[0-9a-f]{4}|_cpu|huc6280|z80|_gen\.h|armv4t|aot|cpu_|interp|_chain"),
    ("périphériques et synchro", r"gbl_core|sg1000\.c|gg\.c|pce\.c|ngp\.c|ngp_bios|snes\.c|snes\.h|gba_|m0_idle|sega_mapper|snes_sa1|timer|dma"),
]
total, post, top, libc = 0, {}, [], 0
for line in out.splitlines():
    f = [x.strip() for x in line.split(";")]
    if len(f) < 4 or not f[0].isdigit():
        continue
    n, dso, src, sym = int(f[0]), f[1], f[2], f[3].split("] ", 1)[-1]
    total += n
    if dso != binary:
        name = "bibliothèques (libc…)"
    else:
        name = next((k for k, r in RULES if re.search(r, src + " " + sym)), "autre")
    post[name] = post.get(name, 0) + n
    top.append((n, dso, src, sym, name))
print(f"total {total/1e9:.3f} G, {total/frames/1e6:.3f} M/trame")
for k, v in sorted(post.items(), key=lambda kv: -kv[1]):
    print(f"  {k:28s} {v/1e9:7.3f} G {v/frames/1e6:7.3f} M/trame {100*v/total:5.1f} %")
if "-v" in sys.argv:
    for n, dso, src, sym, k in sorted(top, reverse=True)[:40]:
        print(f"    {100*n/total:5.1f} {k[:10]:10s} {dso[:14]:14s} {src} {sym}")
```

`spins.py`, qui retire du compte de `--interp` les boucles d'attente sautées (projets Game Boy) :

```python
#!/usr/bin/env python3
# spins.py game_gen.c hits : interpreted instructions outside the wait loops the recompiler fast-forwards.
import re, sys
loops, bank, label, sync = [], 0, None, None
for line in open(sys.argv[1]):
    m = re.match(r"(?:static )?void r(\d+)_[0-9a-f]{4}\(", line)
    if m: bank = int(m.group(1), 16 if False else 10)
    m = re.match(r"L_([0-9a-f]{4}):", line)
    if m: label = int(m.group(1), 16)
    m = re.search(r"SYNC\(0x([0-9a-f]{4})\)", line)
    if m: sync = int(m.group(1), 16)
    if "gbl_spin(" in line and label is not None:
        loops.append((bank, min(sync, label), max(sync, label) + 1))
total = waits = 0
for line in open(sys.argv[2]):
    if line[0] == "#": continue
    b, a, f, n = line.split()
    b, a, n = int(b, 16), int(a, 16), int(n, 16)
    total += n
    if any(lb == b and s <= a <= e for lb, s, e in loops): waits += n
print(f"loops {len(loops)} interpreted {total} waiting {waits} useful {total - waits}")
```

### Défauts relevés

- deepeel (f860c3fe) ne compile pas avec m0boy depuis ad6955d1 : `ws_state_hash` est déclaré à la fois par
  `targets/wonderswan/runtime/ws.h` et, en `static`, par `src/mach/ws_machine.c`.
- **Game Boy Color : l’image diffère de `--interp`** à partir de la trame 1369 (200 trames différentes sur 1800),
  `run_hash` b9e823173a145288 contre e93b147c27d82298 ; même résultat avec `--meta-precise`. Cause non cherchée.
- Game Boy : les empreintes WRAM et d’état diffèrent de `--interp`, aussi avec `--meta-precise`, où un seul octet
  diffère (C3D2, sous le pointeur de pile C3E2 : reste de pile). L’image est identique.

## Partie graphique en Vulkan : estimation

Estimation d'après la nature du matériel, non essayée hors Saturn (et WonderSwan/GB : non). Elle vaut pour les
cibles PC ; les cibles embarquées (AKA, META) n'ont pas Vulkan.

| Plateformes | Faisabilité | Ce que le GPU ferait | Points durs |
|---|---|---|---|
| Vectrex | entière | tracer les vecteurs et la rémanence | aucun notable |
| Game Boy, GBC, NES, SG-1000, Master System, Game Gear, MSX, PC Engine, WonderSwan, Neo Geo Pocket | entière | composer tuiles et sprites à partir de la VRAM et des registres relevés à chaque ligne | changements en cours de ligne ; collisions et « sprite 0 » lues par le processeur, à calculer à part ; limites de sprites par ligne à reproduire |
| Mega Drive, SNES, Neo Geo | entière, plus de travail | idem, plus priorités, ombres et lumières, mode 7, mathématique des couleurs, zoom | effets par ligne ou par colonne nombreux |
| GBA | entière pour les modes à tuiles | tuiles, plans affines, mélanges | modes bitmap : le processeur dessine, le GPU ne fait que présenter |
| Saturn | en grande partie faite | VDP1 et VDP2 | relecture du tampon VDP1 par le processeur |
| GP32, DOS, Cortex-M0+, PICO-8 | présentation seule | conversion de palette, mise à l'échelle, filtres | pas de puce graphique : l'image est dessinée par le programme, son coût reste sur le processeur |

Autrement dit : toutes peuvent **présenter** en Vulkan ; toutes celles qui ont une puce graphique peuvent aussi y
**rendre**, avec une infrastructure commune (état par ligne et copie de VRAM envoyés à des shaders). Le gain est
fort là où l'affichage domine (WonderSwan, Master System), faible là où le son domine (SNES, Mega Drive).
