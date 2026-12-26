# NES : exploration et couverture

Le support NES mutualise le runtime NES de m0boy (`targets/nes/runtime` :
cœur 6502, PPU événementiel, APU, cartouches iNES de 12 boards — mappers
0, 1, 2, 3, 4, 5, 7, 11, 66, 71, 94 et 180). Deepeel ne
porte plus sa propre machine NES : le même cœur joue les jeux recompilés
dans m0boy et explore les ROMs ici, comme pour la Game Boy (`gbl_*`) et la
Mega Drive (`md_full`).

## La machine

- **Cœur** : l'interpréteur 6502 de m0boy (6502.c), cycle-juste par
  instruction, NMI sur front, IRQ par niveau, OAM DMA ($4014, 513 cycles de
  stall). Les opcodes illégaux y tournent en NOP de longueur honnête.
- **Crochets d'observation** (`nes_trace.h`, `-DNES_TRACE`) : `step` (avant
  chaque instruction), `rd`/`wr` (accès données, fetch et pile exclus),
  `interrupt` (début d'une séquence NMI/IRQ/BRK), et `stop` — l'observateur
  fige le cœur à la frontière d'instruction suivante, cycles réellement
  consommés uniquement. Sans `-DNES_TRACE`, tout plie à rien (comme
  `MD_TRACE` du 68k). Avant chaque `step`, le cœur synchronise pc/s/cycles
  depuis ses registres locaux : un snapshot pris dans un crochet est exact.
- **Frame résumable** : `nes_frame()` court les 262 lignes,
  `nes_frame_rest()` reprend la frame courante (`machine.line` = prochaine
  ligne non exécutée). L'explorateur peut donc figer la machine au milieu
  d'une frame et reprendre.
- **Passerelle** (`src/mach/nesmach.c`) : iNES — 12 boards acceptées
  (NROM 0, MMC1 1, UxROM 2, CNROM 3, MMC3 4, MMC5 5 mode PRG 3, Color
  Dreams 7, GxROM 66, Camerica/UN1ROM 71/94, Crazy Climber 180) ; les
  autres cartouches sont refusées avec un message. Hooks, budgets,
  snapshots complets (`nes_state_io`, ~12,6 Kio, légaux au milieu d'une
  frame), hash d'état exact (horloges volatiles exclues) pour la dédup.
- **Espace de noms** : les globales du runtime (`machine`, `nes_*`,
  `apu_*`, `ppu_*`) sont préfixées `dp_nesrt_` par objcopy (technique
  MSX/Sega) — le runtime Game Gear exporte aussi un `machine`.
- Des gardes CMake épinglent les points de crochets du runtime : si m0boy
  change le corps de la boucle ou de la frame, la construction échoue avec
  un message au lieu de dériver silencieusement.

## L'exploration

Le noyau commun explore la NES : deux côtés de chaque conditionnel, fourche sans NMI quand le front est armé, budgets
par chemin, par site et au total, chaque saturation comptée. Les cellules sont les index compacts
`banque * $4000 + (addr & $3FFF)` ; la fenêtre fixe `$C000-$FFFF` est la dernière banque physique. L'exécution hors ROM
est comptée dans `exec_outside`.

L'IRQ de scanline du MMC3 est modélisée par approximation du compteur A12 et voyage dans les instantanés (test
`nes_mmc3`). L'IRQ de trame de l'APU n'est pas modélisée.

## Graines musicales

`--music-index [FICHIER]` (défaut `output/music_index/music_index.bin`, hors dépôt) cherche la ROM par CRC32 dans
l'index des rips. Un rip NSF vérifié octet à octet contre le dump (`src/core/rip_verify.c`) amorce le noyau avec ses
points d'entrée `init` et `play` ; la NES résout la banque par `rom_index`. Un bloc qu'aucune fenêtre ne montre est refusé et compté.

## TAS

`--tas FICHIER` (répétable, 8 max) rejoue un film tool-assisté depuis la
mise sous tension avant de vider les fourches ; l'état final de chaque film
devient une graine de fourche. Formats :

- `.fm2` (FCEUX) : colonnes `R L D U S T B A` (S = Start, T = Select) ;
  l'ordre a été validé sur le TAS DuckTales (aglar/meshuggah 2441) ;
- `.bk2` (BizHawk, zip) : `Input Log.txt` piloté par son `LogKey`.

Le rejeu est **best-effort** : un film enregistré sur une autre version de
la ROM (ou une autre région — les TAS NES DuckTales sont NTSC/USA, la ROM
du dépôt d'essai est Europe/PAL) désynchronise à la première divergence ;
l'exploration par fourches prend le relais. `deepeel tasfetch
ROM.nes DIR --system NES [--game "DuckTales"]` télécharge les films.

## Usage

```
deepeel nes explore ROM.nes [--mapper auto|nrom|uxrom] [--entry bank:addr]...
    [--seed-banks] [--music-index [FILE]] [options du noyau]
```

Les options du noyau sont communes à toutes les consoles (`--tas`, `--jobs`, `--max-total`, `--max-steps`,
`--fork-cap`, `--unbounded`, `--play`, `--play-sessions`, `--watch`, `--text`, `--summary`, `--map`, `--cov`,
`--rtcode`, `--evidence`, `--romdata`, `--state-dir`, `--resume`…). Une option retirée arrête la commande.
Les opcodes illégaux tournent en NOP de longueur correcte dans le cœur : une cartouche qui s'appuie sur leur effet
dériverait.

## DuckTales (observations de l'outil, pas des mesures de matériel)

Sur `DuckTales (Europe).nes` (UNROM, PRG 128 Kio, CHR RAM) :

- film TAS seul (2441, any %, 25 526 frames) : **21,5 %** du PRG touché ;
- TAS + sessions aléatoires + fourches (1238 chemins) : **23,5 %**.

Le plafond vient du désync du TAS à mi-jeu (ROM Europe PAL contre films
USA NTSC) : le premier niveau est bien couvert, les banques des niveaux
suivants ne sont atteintes que par fourches. Avec une ROM USA NTSC, le
rejeu complet du film devrait couvrir l'essentiel du jeu — à confirmer
quand une ROM NTSC est disponible hors dépôt.

Recompilation : [RECOMPILATION.fr.md](RECOMPILATION.fr.md).

## Surfaces matérielles (norme §3)

| Surface | État | Exigé |
|---|---|---|
| 6502, PPU événementiel, APU, OAM DMA, NMI/IRQ | ✅ | — |
| Mappers | ✅ NROM/UxROM natifs (runtime), MMC1, CNROM, MMC3, AxROM, MMC5 (sous-ensemble), 66, 94 pontés par fenêtres composées (`nesmach.c`) | ✅ 0.342.0 IRQ scanline MMC3 modélisée (compteur par ligne visible, loquet `$C000/$C001`, porte `$E000/$E001`) et **fourchée** par le noyau (`irq_alt`, test `nes_mmc3`) ; l'IRQ de trame APU reste non levée par le runtime |
| CHR-ROM | **non suivie** (seul le PRG est indexé) | Index ROM étendu au CHR, **Type** tiles par les fetchs PPU |
| DMC DMA | ✅ (J9) : `$4012/$4013` suivis, lectures DMC typées **samples** (`test_dmc`) | **Copie** + **Type** samples |
| `$4016/$4017` | ✅ sondes manette (strobe-site : boutons uniques, accords, catalogue `--pad-full`) ; les lectures ≥ 9 renvoient 1 (signature NESdev, m0boy) | — |
| `$2002` (vblank, sprite 0) | ✅ sonde de valeur 0.251.16 (§3.9) : première lecture LDA/BIT abs d'un site fourche par octet de statut plausible, garde NMI de principe, opt-out `--no-event-probes` | — |
| Opcodes illégaux | NOP | à émuler ou comptés |

## Provenance de l'astuce RTS (0.319.0)

Cellule S3/S4 NES : `lda tbl+1,x / pha / lda tbl,x / pha / rts` (table de mots « cible − 1 », idiome 6502 courant).
Le cœur 6502 de m0boy pousse dans sa RAM sans passer par le hook d'écriture ; l'explorateur suit donc `PHA` lui-même
(la cellule PRG qui a nourri A, effacée par `JSR`/`BRK`). Au `RTS`, deux cellules de pile consécutives dans la PRG
nomment une table ; ses voisins (≤ 64 mots de chaque côté, valeur + 1) sont semés comme racines (compteur
`prov_sites`, ajout `prov_rts_sites`). Fixture `fix_nes_rts.nes`, test `nes_provenance_rts` (1 table, 2 racines).
Tables séparées (0.319.1) : `lda tblH,x / pha / lda tblL,x / pha / rts` donne deux cellules de pile non adjacentes
en PRG ; leur écart (2 à 512 octets, signé) est conservé dans l'ancre et les voisins sont lus en paires
(octet bas à `a`, octet haut à `a + écart`). Fixture `fix_nes_rtssplit.nes`, test `nes_provenance_rts_split`
(1 table, 2 racines). Reste ◐ pour S4 NES : tables hors PRG de la banque fenêtre et décalages > 512.

**G2 NES : mesure sur ROM réelle.** DuckTales (UxROM) avec `--bank-dispatch --max-total 4000` : 0 table de dispatch, 0 semis
(ses sauts passent par des tables lues en RAM ou des `rts` empilés, non par des mots de la banque fixe). Les cartes
MMC1/MMC3/Camerica ajoutées en 0.324.0–0.325.0 n'ont pas de ROM réelle dans la machine : elles ne sont validées que par
fixture. Observation de l'outil.
