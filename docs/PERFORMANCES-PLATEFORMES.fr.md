# Performances et rendu, plateforme par plateforme

Relevé du 27 décembre 2026. Les chiffres sont des observations des outils, repris des audits et de
`m0boy/docs/PERFORMANCES.fr.md` : jeux, durées et harnais diffèrent, **les lignes ne se comparent pas entre elles**.
« — » veut dire non mesuré.

## Coût par trame et par instruction d'origine

M/trame : millions d'instructions hôte par trame émulée, tout compris (processeur, image, son).

| Plateforme | Instructions hôte par instruction d'origine (code traduit) | M/trame sur un jeu | Poste dominant connu |
|---|---:|---:|---|
| Game Boy | 9,1 | 0,42 | conversion d'image de l'hôte (57 % sur banc) |
| Game Boy Color (RPG, 2 Mio) | 1,29 | 0,71 | 5,5 % | 43,4 % | 1,8 % | 14,3 % | 30,6 % | 4,1 % | 13 | **non** |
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

Mesures synthétiques du 27 décembre 2026, refaites avec le code courant le 28 décembre pour le Z80 son du Neo Geo et DOS (hors jeu, hors boucle d'attente,
`perf stat -e instructions:u`, fixtures et commande décrites dans
[CONVENTIONS-PLATEFORMES](CONVENTIONS-PLATEFORMES.fr.md)) : Game Boy 12,91 / 87,46 ; SG-1000 13,45 / 78,45 ;
Master System 16,24 / 82,13 ; Game Gear 16,24 / 85,46 ; MSX 17,25 / 80,12 ; NES 8,52 / 61,11 ; PC Engine
21,31 / 55,44 (PC Engine CD 14,50 / 58,75, harnais CPU seul, boucle en RAM CD) ; Mega Drive 30,21 / 273,63 ; SNES CPU-only 60,0 / 831,68 (28 décembre, avant 80,16 / 1006,04) ; Vectrex 18,00 / 143,38 ; Neo Geo
Z80 21,19 / 104,84 ; Neo Geo Pocket 26,35 / 301,44 ; WonderSwan 47,32 / 271,02 (portage `--ws-port` 26,44) ; DOS 19,29 / 337,13
(`bench_dos_com`, COM interprété sans recompilation, 228,15) ;
Cortex-M0+ META 12,11 / 229,33 ; Pokitto 19,00 / 206,00 (18,67 / 200,67 avec le LTO par défaut du script ;
avant le 28 décembre, 107,22 / 198,78 avec LTO, voir `docs/platform/m0plus/RECOMPILATION.fr.md`) ; Saturn 103,83 / 351,69 (code traduit /
interpréteur du même projet). Ces valeurs natives sont alignées sur `tests/bench_reference.json`. GP32 et GBA ne sont pas mesurés sur fixture synthétique dans ce tableau ; les
anciens chiffres de jeu ne sont pas repris. Ce sont des observations d'outil, pas des mesures matérielles, et elles ne se comparent pas aux
lignes de jeux ci-dessus.

La ventilation par poste faite de la même façon partout est dans la section suivante ; elle remplace, pour les
plateformes mesurées, les chiffres ci-dessus (d'autres jeux et d'autres durées).

## Mesures homogènes par poste

Même procédure partout : couverture par deepeel (campagne de 300 s au plus, 2 ouvriers, sans film ajouté à la main),
recompilation par `m0recomp`, harnais sans fenêtre du projet généré, **1800 trames sans entrée** (démarrage, titre,
démonstration), `-O3` avec LTO (sauf Game Boy Advance, dont le projet ne l'active pas), sans PGO. Ce sont des observations des outils sur un x86 chargé, pas des mesures de
matériel. Versions : deepeel f860c3fe (0.614.7), m0boy 50fdb84b.
Les plateformes que m0boy recompile et pour lesquelles aucun jeu n'était disponible (NES, Game Gear, MSX, PICO-8,
Vectrex, WonderSwan, Saturn, GP32, Neo Geo, Cortex-M0+) ne sont pas mesurées (« — »).

Postes : *processeur* = code recompilé et interpréteur du processeur invité ; *vidéo* = puce graphique émulée ;
*son* ; *périph.* = accès bus, minuteries, DMA, interruptions, synchronisation ; *hôte* = ce que le harnais fait de
l'image (réception et empreinte) — **ce n'est pas** la conversion d'une fenêtre SDL, non mesurée (la fenêtre PC avec
pilote factice est dominée par le lancement de SDL) ; *libc* = bibliothèques partagées, surtout copies mémoire.
Les parts sont échantillonnées (un échantillon toutes les 500 009 instructions, 5 exécutions) : sous 1 %, la
valeur n'est qu'indicative.

Le rapport « hôte / invitée » est le poste *processeur* du binaire recompilé divisé par le nombre d'instructions
qu'exécute `--interp` **hors des boucles d'attente que le recompilateur saute**. Une attente sautée n'est pas un gain
de traduction et n'entre pas dans le calcul.

| Plateforme (jeu) | G | M/trame | Processeur | Vidéo | Son | Périph. | Hôte | libc | Hôte / invitée | Empreinte = `--interp` |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| Game Boy (mire 144p) | 0,99 | 0,55 | 1,8 % | 59,5 % | 0,3 % | 1,1 % | 34,6 % | 2,7 % | 13 | image oui ; WRAM : seuls des octets sous SP diffèrent |
| Game Boy Color (RPG, 2 Mio) | 1,29 | 0,71 | 5,5 % | 43,4 % | 1,8 % | 14,3 % | 30,6 % | 4,1 % | 13 | **non** |
| SG-1000 (football) | 1,96 | 1,09 | 1,3 % | 96,0 % | 2,1 % | 0,2 % | 0,1 % | 0,3 % | 14 | oui (`run_hash`) |
| Master System (1 Mio) | 2,36 | 1,31 | 9,5 % | 87,2 % | 1,9 % | 0,5 % | 0,6 % | 0,1 % | 18 | **non** (oui avec `--meta-precise`) |
| PC Engine | — | — | — | — | — | — | — | — | — | fichier non démarrable (voir défauts) |
| Neo Geo Pocket Color (tir, 4 Mio) | 5,63 | 3,13 | 9,0 % | 38,4 % | 22,3 % | 26,5 % | 0,0 % | 3,5 % | 121 | oui (`run_hash`, contre un binaire sans code traduit) |
| Game Boy Advance (petit homebrew, 61 Kio) | 6,00 | 3,33 | 0,6 % | 73,9 % | 0,6 % | 8,0 % | 16,7 % | 0,1 % | 29 | oui (état, images, son) |
| Super NES (action, 1 Mio) | 17,52 | 9,73 | 5,0 % | 41,3 % | 41,9 % | 6,7 % | 0,3 % | 4,5 % | environ 31 (indicatif) | **non** |
| Mega Drive | — | — | — | — | — | — | — | — | — | pas de jeu (voir défauts) |

### Game Boy

```sh
m0recomp jeu.gb --target pc --coverage cov/gb/game.cov -o gen/gb      # 10 098 instructions, 8 attentes, 1 délai
cmake -G Ninja -S gen/gb/host -B gen/gb/b -DCMAKE_C_FLAGS=-g && ninja -j1 -C gen/gb/b game_host game_profile
meas.sh gb gen/gb/b/game_host --wav /dev/null                          # run_hash, state_hash, interp_instrs
gen/gb/b/game_profile --frames 1800 --interp --coverage gb.hits        # compte par adresse
```

`--interp` : 1,10 G (processeur 0,129 G). Instructions invitées : 1 530 977, dont 148 722 dans les attentes, soit
1 382 255 utiles (768 par trame : le programme dort presque toujours en `HALT`). Le binaire recompilé interprète
encore 43 995 instructions. Interprété, le processeur coûte environ 84 instructions hôte par instruction comptée.

### Game Boy Color

```sh
m0recomp jeu.gbc --cgb --target pc --coverage cov/gbc/game.cov -o gen/gbc   # 49 926 instructions, 21 attentes, 2 délais
cmake -G Ninja -S gen/gbc/host -B gen/gbc/b -DCMAKE_C_FLAGS=-g && ninja -j1 -C gen/gbc/b game_host game_profile
meas.sh gbc gen/gbc/b/game_host --wav /dev/null
gen/gbc/b/game_host --frames 1800 --hash-every 1 [--interp]                # image et état trame par trame
```

La couverture de 300 s ne voit que 1,8 % de code de la ROM ; le binaire interprète 222 310 instructions.
`--interp` : 1,83 G (processeur 0,498 G). Instructions invitées : 5 272 819, dont 7 781 en attente (le jeu attend
surtout en `HALT`), soit 5 265 038 utiles.

### SG-1000

La couverture de deepeel doit d'abord être convertie au format de m0boy, ce que fait le pilote `m0boy` :

```sh
m0boy jeu.sg pc --deepeel-dir cov/sg --out drv/sg --no-deepeel --jobs 1   # 19 645 instructions (9 843 jouées)
cp -r drv/sg/project gen/sg
sed -i 's/machine.ref_row = ref_row;/machine.ref_row = 0; (void)ref_row;/' gen/sg/host/sg_host.c   # voir ci-dessous
cmake -G Ninja -S gen/sg/host -B gen/sg/b -DCMAKE_C_FLAGS=-g && ninja -j1 -C gen/sg/b
meas.sh sg gen/sg/b/game_host --wav /dev/null
```

Le harnais dessine chaque ligne deux fois (rendu de la cible et rendu de référence pour le contrôle). La copie
mesurée retire le second ; `out_mismatch` et `run_hash` n'y couvrent plus l'image. Le harnais non modifié donne
`run_hash` 32664b70 en natif et avec `--interp`, la copie ffa6f1fc dans les deux modes. `--interp` : 2,09 G
(processeur 0,141 G, soit 80 par instruction). Instructions invitées : 1 753 152 ; aucune attente n'est sautée
(les boucles chaudes sont des copies et une temporisation par registre, réellement exécutées). Le binaire recompilé
en interprète 2 248.

### Master System

```sh
m0boy jeu.sms pc --deepeel-dir cov/sms --out drv/sms --no-deepeel --jobs 1   # 261 822 instructions (65 998 jouées)
cmake -G Ninja -S drv/sms/project/host -B gen/sms/b -DCMAKE_C_FLAGS=-g && ninja -j1 -C gen/sms/b
meas.sh sms gen/sms/b/game_host --wav /dev/null
```

`--interp` : 3,24 G (processeur 1,04 G, soit 82 par instruction). Instructions invitées : 12 636 105, dont environ
4,2 millions dans une boucle d'attente sur un octet de RAM (`LD A,(HL) / OR A / JR Z` en 0x0BE9). Elle n'est **pas**
sautée : le binaire recompilé l'exécute aussi, elle reste donc dans le rapport. Le binaire recompilé interprète
612 805 instructions.

### Neo Geo Pocket

```sh
m0recomp jeu.ngc --system ngp --target desktop --coverage cov/ngc/game.cov -o gen/ngp   # 36 553 instructions
# `--interp` du harnais est ignoré : la référence est une copie construite sans NGP_NATIVE
cp -r gen/ngp gen/ngpi && sed -i 's/NGP_EMBEDDED NGP_NATIVE)/NGP_EMBEDDED)/' gen/ngpi/host/CMakeLists.txt
cmake -G Ninja -S gen/ngp/host -B gen/ngp/b -DCMAKE_C_FLAGS=-g && ninja -j1 -C gen/ngp/b     # de même ngpi
SOUND_CPU=z80 python3 -I postes.py ...     # ici le Z80 ne fait que le son
```

Le harnais affiche `executed`=22 794 049, qui compte aussi les tours d’attente sautés. Ils ont été comptés dans une
copie de `ngp.c` (un compteur `skipped_laps` incrémenté dans la boucle finale d’`idle_loop`) : 18 585 736, soit
**4 208 313 instructions réellement exécutées** (82 % du compte affiché est de l’attente). Sans code traduit :
5,74 G, processeur 0,553 G (131 instructions hôte par instruction). La traduction ne gagne donc presque rien sur ce
jeu (121 contre 131). Couverture : 300 s, 1,4 % de code vu dans la ROM.

### Game Boy Advance

```sh
m0recomp jeu.gba --system gba --target desktop --coverage cov/gba/game.code -o gen/gba   # 65 ARM, 3 118 Thumb
m0recomp jeu.gba --system gba --target desktop -o gen/gbai                                # référence interprétée
cmake -G Ninja -S gen/gba -B gen/gba/b -DCMAKE_C_FLAGS=-g -DM0_GBA_WINDOW=OFF && ninja -j1 -C gen/gba/b   # de même gbai
gen/gba/b/m0_gba jeu.gba --frames 1800                                                    # steps, state, images, sound
```

C’est `game.code` (et non `game.cov`) qu’attend le générateur. Ce projet se construit sans LTO. Le harnais calcule à
chaque trame l’empreinte de l’image et du son (poste « hôte »). 1 284 522 instructions invitées, toutes recompilées
(0 interprétée), 714 par trame : le programme dort presque tout le temps, ces chiffres sont surtout ceux de
l’affichage. Interprété : 6,13 G, processeur 0,161 G (125 instructions hôte par instruction, contre 29).

### Super NES

```sh
m0recomp jeu.smc --system snes --target desktop --coverage cov/smc/game.cov --coverage cov/smc/game.ctx.cov -o gen/snes   # 47 533 instructions
cmake -G Ninja -S gen/snes/host -B gen/snes/b -DCMAKE_C_FLAGS=-g && ninja -j1 -C gen/snes/b
meas.sh snes gen/snes/b/game_host --wav /dev/null
gen/snes/b/game_host --frames 1800 --interp --coverage snes.hits          # instructions par adresse
```

`--interp` : 44,93 G (processeur 18,28 G). Instructions invitées (somme des compteurs de `--coverage`) : 27 852 708,
boucles d’attente exécutées comprises ; la boucle « saut sur soi-même », seule sautée, l’est dans les deux modes.
Le rapport (0,877 G pour ces instructions) est **indicatif** : les deux exécutions ne sont pas identiques. Le coût
par instruction de l’interpréteur (environ 650) inclut le suivi du temps au cycle près.

### Commandes communes

```sh
export TMPDIR=$PWD/tmp SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy; unset DISPLAY WAYLAND_DISPLAY
# deepeel 0.614.7 ne compile pas avec m0boy 50fdb84b (voir « Défauts ») : m0boy d'avant ad6955d1 pour deepeel seul
mkdir -p m0boy-cov && git -C m0boy archive ad6955d1~1 | tar -x -C m0boy-cov
cmake -G Ninja -S memscan -B build/memscan -DM0BOY_DIR=$PWD/m0boy-cov -DDP_LTO=OFF -DBUILD_TESTS=OFF
ninja -j1 -C build/memscan deepeel
cmake -G Ninja -S m0boy -B build/m0boy -DM0BOY_LTO=OFF && ninja -j1 -C build/m0boy m0recomp m0boy
# couverture (la ROM est copiée hors des dépôts)
taskset -c 0-1 timeout -k 30 -s INT 300 build/memscan/deepeel jeu.ext --no-build --no-dasm --out cov/ext
# mesure (BIN = harnais du projet généré, construit avec -DCMAKE_C_FLAGS=-g)
meas.sh ETIQUETTE BIN --wav /dev/null
```

`meas.sh` donne le total par `perf stat` et les parts par `perf record` sur 5 exécutions (un échantillonnage trop
serré est bridé par le noyau et perd des instructions : ne pas prendre le total dans `perf record`) :

```bash
#!/bin/bash
# meas.sh TAG BINARY [args...] : hashes, exact total (perf stat) and shares (perf record over 5 runs), native then --interp
export SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy; unset DISPLAY WAYLAND_DISPLAY
T="$(dirname "$0")"; tag=$1; bin=$2; shift 2
for m in "" --interp; do
  echo "== $tag $m"
  $bin "$@" --frames 1800 $m 2>/dev/null | grep -E 'hash|instr|compiled|executed|steps'
  total=$(perf stat -x, -e instructions:u $bin "$@" --frames 1800 $m 2>&1 >/dev/null | grep instructions | cut -d, -f1)
  perf record -q -e instructions:u -c 500009 -o $tag$m.data sh -c 'for i in 1 2 3 4 5; do "$@" >/dev/null 2>&1; done' sh $bin "$@" --frames 1800 $m 2>/dev/null
  python3 -I $T/postes.py $tag$m.data 1800 $(basename $bin) $total -v | head -${LINES_SHOWN:-9}
done
```

`postes.py` :

```python
#!/usr/bin/env python3
# postes.py perf.data FRAMES BINARY_NAME TOTAL [-v] : host instructions per subsystem. The shares come from the samples
# of `perf record`, the total (of one run) from `perf stat`: sampling throttles and may lose instructions.
import os, re, subprocess, sys
data, frames, binary, stat = sys.argv[1], int(sys.argv[2]), sys.argv[3], int(sys.argv[4])
out = subprocess.run(["perf", "report", "-i", data, "--stdio", "--no-children", "--no-inline", "-F", "period,dso,srcfile,sym",
                      "--sort", "dso,srcfile,sym", "-t", ";"], capture_output=True, text=True).stdout
RULES = [  # first match wins; on "source_file symbol"
    ("harnais", r"(_host\.c|gba_boot\.c|_hash\.h|m0_host_util\.h)|run_hash|m0_hash"),
    ("son", r"apu|audio|psg|dsp|snes_smp|ngp_z80|gg_psg|sound|mixer"),
    ("vidéo", r"ppu|tms9918|gg_vdp|gg_render|sg_render|gg_display|vdc\.c|ngp_gfx|display|m0_scale|m0_pal16|render|raster|draw_line"),
    ("processeur", r"_gen\.c|game_gen|game\d*\.c|^ ?game|r\d*_[0-9a-f]+|_cpu|huc6280|z80|_gen\.h|armv4t|aot|cpu_|interp|_chain"),
    ("périphériques et synchro", r"gbl_core|sg1000\.c|gg\.c|pce\.c|ngp\.c|ngp_bios|snes\.c|snes\.h|gba_|m0_idle|sega_mapper|snes_sa1|timer|dma"),
]
if os.environ.get("SOUND_CPU"):  # e.g. z80 on the Neo Geo Pocket, where it only drives the sound
    RULES.insert(1, ("son", os.environ["SOUND_CPU"]))
total, post, top = 0, {}, []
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
samples, total_s = total, total
scale = stat / total_s
print(f"total {stat/1e9:.3f} G, {stat/frames/1e6:.3f} M/trame")
for k, v in sorted(post.items(), key=lambda kv: -kv[1]):
    print(f"  {k:28s} {v*scale/1e9:7.3f} G {v*scale/frames/1e6:7.3f} M/trame {100*v/total:5.1f} %")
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
- Mega Drive : `rom/game.md` n’est pas une cartouche mais un fichier texte Markdown ; aucune mesure.
- **Super NES : le binaire recompilé diverge de `--interp`** dès la trame 1 (`run_hash`), puis en cycles à la trame 60.
  À 1800 trames : `run_hash`, `image_hash` et `audio_hash` diffèrent tous. Avec `--meta-precise`, l’image et le son
  diffèrent aussi de `--interp` (image égale à celle du binaire par défaut).
- Game Boy Advance : `m0recomp --coverage game.cov` (export de deepeel) échoue avec « app/game.code: no base line ».
- Neo Geo Pocket : `ngp_host --interp` est accepté et sans effet ; le binaire continue d’exécuter le code traduit.
- PC Engine : le fichier de jeu disponible (12 Kio) est refusé par deepeel (`--core: not a PCE image`, campagne qui finit
  pourtant par « finished » et le code de sortie 0). Complété à 16 Kio, son vecteur de reset vaut 0xFFFF et rien ne
  s’exécute : pas de mesure possible avec ce fichier.
- **Master System : le binaire par défaut diverge de `--interp`** (`run_hash` 733ee54e contre 282c5b1e à 1800 trames,
  déjà différent à la trame 1 puis à la 300 ; égal à la 60). Avec `--meta-precise` les empreintes sont égales.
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

## WonderSwan, 28 décembre 2026

Mesures avant/après sur les projets générés (options par défaut, x86-64-v3), 1800 trames sans entrée, couverture
deepeel de 240 s sur 2 cœurs ; `perf stat -e instructions:u`. Détail et méthode :
`m0boy/docs/platform/ws/RECOMPILATION.fr.md`. Cette section remplace la ligne WonderSwan des tableaux plus haut.

- **Défaut corrigé** : le code traduit prenait `JBE`/`JA` avec « CF et ZF » ; les deux jeux essayés divergeaient de
  `--interp`. Les anciens chiffres de jeu WonderSwan mesuraient donc une exécution fausse.
- **Code traduit** : blocs au lieu d'une tête par instruction couverte, `RET` proches dans la région. `bench_ws`
  passe de 100,65 à 47,32 (26,44 pour le portage `--ws-port` après le changement de modèle de temps). **Aucun gain sur les deux jeux** (6,10 → 6,18 G et 4,35 → 4,35 G à correctif égal) : le
  processeur y pèse peu.
- **Rendu logiciel** : rangées de huit points. Rockman & Forte 6,18 → 3,85 G (-38 %), Ganso Jajamaru-kun
  4,35 → 2,39 G (-45 %), mêmes empreintes que `--interp`. Le logiciel reste le défaut face au compositeur Vulkan.

Non fait dans ce passage : les autres cœurs et rendus ; la décision Vulkan écrite de DOS, Cortex-M0+ et PICO-8 ; la
fenêtre commune de DOS et Cortex-M0+. Écart relevé et non traité : `wonderswan_end_to_end` échoue sur sa dernière
partie : le `state_hash` de la fenêtre PC `--interp` varie d'un lancement à l'autre du même binaire (trois valeurs
en trois lancements, même `run_hash`), aussi avec le rendu et le recompilateur d'avant ces changements. Cause non
cherchée.
