# Performances : interprété, précis, portage

Relevé du 30 décembre 2026, en cours de remplissage. Ce sont des observations des outils sur un PC x86-64, pas des
mesures de matériel.

- **Interprété** : interpréteur du projet généré (`--interp`), la référence.
- **Précis** : code recompilé, cycles comptés (mode par défaut).
- **Portage** : `--port`, portage natif sans comptage de cycles (voir
  [RECOMPILATION-PORTAGE](RECOMPILATION-PORTAGE.fr.md)).
- **x86/instr** : instructions x86 (`perf stat -e instructions:u`) par instruction du programme d'origine.
- « — » : non mesuré.

Détail par poste et ancienne campagne : [PERFORMANCES-PLATEFORMES](PERFORMANCES-PLATEFORMES.fr.md).

## Plateformes

| Plateforme | CPU émulé | Option de portage |
|---|---|---|
| Game Boy, Game Boy Color | SM83 | `--gb-port` |
| SG-1000, Master System, Game Gear, MSX | Z80 | `--sg1000-port`, `--sms-port`, `--gg-port`, `--msx-port` |
| NES | 6502 (2A03) | `--nes-port` |
| PC Engine | HuC6280 | `--pce-port` |
| SNES | 65C816 (+ SPC700) | `--snes-port` |
| Mega Drive | 68000 (+ Z80) | `--md-port` |
| Neo Geo | 68000 (+ Z80) | `--neogeo-port` |
| Neo Geo Pocket | TLCS-900 (+ Z80) | `--ngp-port` |
| WonderSwan | V30MZ | `--ws-port` |
| Game Boy Advance | ARM7TDMI | `--gba-port` |
| GP32 | ARM920T | `--gp32-port` |
| Saturn | SH-2 (+ 68000) | port natif à part, voir `docs/platform/saturn/` |
| Vectrex | 6809 | — |
| DOS | x86 16/32 bits | — |
| Cortex-M0+ (META, Pokitto) | ARMv6-M | — |
| PICO-8 | Lua | — |

## Processeurs : bancs synthétiques

Petites boucles de test (`tests/bench_platforms.py`), sans jeu, coût du processeur et de son ordonnancement.
x86/instr, moins = mieux.

| CPU (machine du banc) | Interprété | Précis | Portage | Interprété / précis |
|---|---:|---:|---:|---:|
| SM83 (Game Boy) | 88,4 | 12,9 | — | 6,8 |
| SM83 (Game Boy Color, code en WRAM) | 159,7 | 58,7 | — | 2,7 |
| Z80 (SG-1000) | 79,6 | 27,5 | — | 2,9 |
| Z80 (Master System) | 86,5 | 29,8 | — | 2,9 |
| Z80 (Game Gear) | 87,4 | 29,6 | — | 3,0 |
| Z80 (MSX) | 85,6 | 32,6 | — | 2,6 |
| Z80 (Neo Geo, son) | 116,7 | 21,2 | — | 5,5 |
| 6502 (NES) | 61,8 | 8,4 | — | 7,4 |
| HuC6280 (PC Engine) | 55,5 | 21,3 | — | 2,6 |
| HuC6280 (PC Engine CD) | 58,7 | 14,5 | — | 4,0 |
| 65C816 (SNES) | 834,6 | 66,1 | — | 12,6 |
| 68000 (Mega Drive) | 285,8 | 30,2 | 29,2 | 9,5 |
| 68000 (Neo Geo) | 496,9 | 21,5 | 22,8 | 23,1 |
| TLCS-900 (Neo Geo Pocket) | 292,8 | 26,2 | — | 11,2 |
| V30MZ (WonderSwan) | 283,3 | 47,3 | 26,4 | 6,0 |
| 6809 (Vectrex) | 143,4 | 18,2 | — | 7,9 |
| ARM7TDMI (GBA) | 393,0 | 32,2 | — | 12,2 |
| ARM920T (GP32) | 453,1 | 33,3 | — | 13,6 |
| SH-2 (Saturn) | 353,4 | 103,9 | — | 3,4 |
| ARMv6-M (META) | 218,4 | 12,4 | — | 17,6 |
| ARMv6-M (Pokitto) | 273,2 | 19,2 | — | 14,2 |
| x86 (DOS, programme COM) | 232,2 | — | — | — |

Le SH-2 a un portage (port natif Saturn) que ce banc ne mesure pas. Relevé existant sur NiGHTS
([audit](platform/saturn/AUDIT-OPTIMISATION-NIGHTS.fr.md), 23 décembre, sans LTO ni PGO, une seule série) :

| NiGHTS | Fidèle | Portage |
|---|---:|---:|
| 1500 trames HLE, cycles hôte | 47,9 G | 9,9 G |
| 1500 trames BIOS, cycles hôte | 42,3 G | 9,9 G |
| Émulation par trame, HLE | 14,1 ms | 3,6 ms |

Instructions x86 par instruction SH-2 traduite, en portage HLE : environ 6,4 dans le code généré, environ 30 avec le
runtime SH-2 (majorant).

Depuis le 30 décembre, le mode précis des Z80 synchronise avant chaque instruction et calcule tous les drapeaux :
il coûte environ deux fois plus que le code recompilé mesuré auparavant (13 à 17 x86/instr). Les références de
`tests/bench_reference.json` de SG-1000, Master System, Game Gear et MSX suivent ce mode depuis cette date. Celle de la
Game Boy Color (53,19) n'est pas changée : l'écart de 10 % avec la mesure n'est pas expliqué.

## Jeux

1800 trames sans entrée (démarrage, titre, démonstration), harnais sans fenêtre, sans Vulkan.

### Sans rendu vidéo (`--no-render`)

Circuits vidéo et son compris, sans le dessin de l'image. Le nombre d'instructions d'origine est celui du passage
interprété ; le portage saute les attentes, son chiffre est donc un coût par instruction du jeu d'origine.

| Plateforme (jeu) | Instr. d'origine | Interprété x86/instr | Précis x86/instr | Portage x86/instr | Interprété M/trame | Précis M/trame | Portage M/trame |
|---|---:|---:|---:|---:|---:|---:|---:|
| MSX (Gradius 2) | 8,10 M | 102,8 | 15,8 | 8,7 | 0,462 | 0,071 | 0,039 |
| Master System (Action Fighter) | 11,18 M | 93,7 | 15,1 | 9,1 | 0,582 | 0,094 | 0,057 |
| Game Gear (Aerial Assault) | 10,54 M | 95,6 | 17,7 | 12,8 | 0,560 | 0,104 | 0,075 |
| NES (Super Mario Bros) | — | — | — | — | 0,756 | 0,124 | 0,036 |

### Avec rendu logiciel

M/trame : millions d'instructions x86 par trame. Le rendu, commun aux trois modes, domine (environ 90 % sur MSX,
86 % sur Master System) : ces colonnes mesurent surtout l'image. Gain : interprété / portage.

| Plateforme (jeu) | Interprété | Précis | Portage | Gain | Remarque |
|---|---:|---:|---:|---:|---|
| Game Boy (Zelda) | 0,98 | 0,51 | 0,48 | 2,0 | |
| Game Boy Color (Crystal) | 1,29 | 0,88 | 0,90 | 1,4 | portage un peu plus cher, phase décalée |
| SG-1000 (Bomb Jack) | 1,86 | 1,53 | 1,53 | 1,2 | phase différente |
| Master System (Action Fighter) | 1,19 | 0,71 | 0,71 | 1,7 | phase différente |
| Game Gear (Aerial Assault) | 0,77 | 0,32 | 0,29 | 2,7 | |
| MSX (Gradius 2) | 1,94 | 1,56 | 1,53 | 1,3 | images identiques |
| NES (Super Mario Bros) | 2,40 | 1,77 | 1,71 | 1,4 | portage légèrement différent |
| PC Engine (Bonk III) | 3,33 | 1,36 | 1,34 | 2,5 | images visuellement identiques |
| SNES (Illusion of Gaia) | 20,27 | 9,35 | 8,22 | 2,5 | mêmes images, son différent |
| Mega Drive (Castle of Illusion) | 4,59 | 2,92 | 2,92 | 1,6 | Z80 son traduit ; identiques à l'interprété |
| Neo Geo (Top Hunter, vrai BIOS) | 13,42 | 11,16 | 11,17 | 1,2 | partiel : Z80 interprété dans ce relevé (−23 % une fois traduit, [journal](platform/neogeo/JOURNAL.fr.md)), 68000 natif à 64 % |
| Neo Geo Pocket (Metal Slug 2nd Mission) | 3,62 | 3,74 | 3,73 | 1,0 | peu parlant : le TLCS-900H pèse peu (voir ci-dessous) |
| WonderSwan (Rockman & Forte) | 3,62 | 2,04 | 1,82 | 2,0 | même hash |
| Game Boy Advance (Super Mario World) | 28,02 | 5,22 | 5,00 | 5,6 | portage : phase décalée |
| GP32 (Pinball Dreams) | 338,4 | 10,7 | 10,2 | 33,2 | port : mêmes écrans que le précis, à 1 541 pixels près à la trame 1800 |
| Vectrex (3-D Mine Storm) | 0,66 | 0,38 | — | — | pas de portage ; build rapide : 0,37 |

Neo Geo Pocket, seconde ROM (Samurai Shodown, 1 800 trames) : 7,70 G instructions hôte en précis, 7,69 G en
interprété, 7,53 G en portage, soit environ 270 par instruction d’origine : aucun gain non plus. Au profil du portage,
le temps va au saut d’attente (16 %), au rattrapage du Z80 (13 %), aux timers et à la vidéo ; l’exécution du
TLCS-900H (interpréteur et régions) reste vers 10 %. Recompiler le processeur ne peut donc pas y gagner beaucoup.

DOS (banc, sans LTO) : 362,6 x86 par instruction invitée en interprété, 25,8 en natif. PICO-8, Saturn et
Cortex-M0+ : pas de mesure par jeu dans ce relevé.

Jeu joué : GBA Minish Cap, film TASVideos, 36 000 trames, x86 par instruction d'origine, avec / sans rendu :
précis 172 / 102, portage 129 / 62 ([journal GBA](platform/gba/JOURNAL.fr.md#film-port-30-decembre)).

Les jeux sans entrée restent surtout sur leurs écrans titre et leurs démonstrations.

## Sur matériel : Gamebuino META (Game Boy)

Mesure du 2026-12-30 sur la console (SAMD21 surcadencé : 70 MHz), Super Mario Land, sans entrée, vitesse libre
(aucune limite de trames, les images inchangées ne sont pas redessinées), trames 3 350 à 6 900 environ, compteurs
lus par USB (`tools/meta-usb.py read`). Même tranche de trames pour les deux binaires.

| Version | Trames émulées/s | Images dessinées/s | Flash |
|---|---:|---:|---:|
| Interprété | 101 | 58 | 122 Ko |
| Recompilé (mode rapide par défaut, 3 815 instructions en 42 régions) | 157 | 91 | 182 Ko |

Les deux tiennent les 60 Hz sur cette tranche (soit ×1,7 et ×2,6 le temps réel). Le recompilé va 1,56 fois plus
vite que l'interprété. Sur PC, ce mode rapide ne donne pas la même WRAM que l'interprété (cycles non comptés) ;
`--meta-precise` la donne à l'identique, mais n'a pas été mesuré sur la console.

Cette mesure a d'abord révélé que les firmwares Game Boy monochromes redémarraient sans fin sur la META (le
démarrage simulé dépassait le chien de garde) ; corrigé dans m0boy (`META: feed the watchdog during the simulated
boot`).

