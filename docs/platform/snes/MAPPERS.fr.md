# SNES — cartouches, mappers et coprocesseurs

État de support dans **m0boy** (runtime SNES) et **deepeel** (pont, domaines
DSY4, couverture, rejeux). Ce document est la référence pour savoir ce qui est
réellement détecté, émulé, testé, et ce qui manque encore.

Sources : `m0boy/targets/snes/runtime/snes_header.h`, `snes.c`, `snes_ppu.c`,
`snes_dsp1.c`, `snes_fx.c`, `snes_sa1.c`, `snes_sdd1.c`, `snes_spc7110.c`,
`snes_obc1.c`, `snes_rtc.c`, `snes_cx4.c`, `snes_upd.c` (DSP-2/3/4,
ST010/ST011), `m0boy/tests/test_snes_runtime.c`,
`memscan/src/mach/snes_machine.c`, `memscan/tests/test_snes_machine.c`,
`memscan/src/platform/snes/movie.c`. Les nombres sur ROM réelle sont des
observations de l'outil, pas des mesures de matériel.

Rappel : sur SNES, « mapper » désigne à la fois le **brochage mémoire** de la
cartouche (LoROM, HiROM, ExHiROM) et les **puces de cartouche** (DSP-1,
SuperFX/GSU, SA-1, S-DD1, SPC7110, CX4, OBC1, SETA…). Le CPU de la console ne
voit jamais la ROM comme une mémoire linéaire : la cartouche décide quelle
banque répond à chaque adresse.

## Détection dans m0boy

L'en-tête est lu par `m0boy/targets/snes/runtime/snes_header.h` :

| champ | rôle |
|---|---|
| `$xxD5` (nibble bas) | mode de carte : `0/2/3` LoROM, `1` HiROM, `5` ExHiROM, `$A` HiROM SPC7110 ; bit 4 = FastROM |
| `$xxD6` | chipset : nibble haut = famille de puce, nibble bas = bits ROM/RAM/batterie |
| `$xxD8` | taille de SRAM : `0` aucune, `1..5` → 2, 4, 8, 16, 32 Kio |
| `$xxD9` | destination (NTSC/PAL) |

Selon le mode, l'en-tête est cherché à `$7FC0` (LoROM), `$FFC0` (HiROM) ou
`$40FFC0` (ExHiROM). `snes_header_map()` choisit `0` LoROM, `1` HiROM ou `2`
ExHiROM ; `snes_header_mode_at()` accepte les nibbles de mode `<= 3`, `5` ou
`0xA`. Le titre est lu au début du slot d'en-tête (`$7FC0`/`$FFC0`).

`src/mach/snes_machine.c` (`dp_machine_snes`) appelle ces helpers puis
`snes_init()` avec les drapeaux `map`, `sram_bytes`, `dsp1`, `sa1`, `fx`,
`sdd1`. `snes_init()` auto-détecte en plus les puces ci-dessous depuis
l'en-tête et le titre, sans changer la signature publique à huit arguments :
SPC7110 + RTC, OBC-1, S-RTC, CX4, ST010/ST011/ST018 et variantes DSP-2/DSP-3/DSP-4.
Un en-tête non reconnu n'attache aucune puce : la cartouche est lue comme une
ROM simple (LoROM ou HiROM).

## Brochages mémoire et SRAM

| support | état | détails / preuves | limites |
|---|---|---|---|
| **LoROM** | ✅ | fenêtres de 32 Kio ($8000–$FFFF) par banque ; miroirs des banques $40–$7D/$C0+ utilisés par Yoshi's Island | les adresses basses hors ROM/SRAM restent open bus |
| **HiROM** | ✅ | fenêtres de 64 Kio ; Illusion of Gaia (2 Mio) rejoué et comparé à Snes9x | pas de détection des brochages interleaved exotiques |
| **ExHiROM** | ◐ détecté et mappé | banques $C0–$FF au début du fichier, $00–$3F/$80–$BF à `$400000` | **aucune ROM réelle ExHiROM testée** dans la collection ; seulement le contrat de détection/fenêtres |
| **SRAM** | ✅ | 2 à 32 Kio selon `$xxD8` (champ 1..5), fenêtre LoROM $70–$7D/$F0–$FF ou HiROM $20–$3F/$A0–$BF à $6000–$7FFF, sauvegarde/chargement `.smv` | au-delà de 32 Kio non géré (l'en-tête standard s'arrête à 32 Kio) |
| **WRAM** | ✅ | 128 Kio (`$7E`/`$7F`), miroirs $0000–$1FFF | |
| **FastROM** | ✅ | `$420D` bit 0 et vitesse de banque $80–$FF dans le timing CPU | profils Snes9x modifient la facturation (voir [SNES9X-143.fr.md](SNES9X-143.fr.md)) |

Tests : `header_test` (tailles SRAM, détection des chipsets), `sdd1_test`
(fenêtres MMC et miroirs LoROM), `extra_mappers_test` (OBC1, S-RTC, SPC7110,
fenêtres NEC), `spc7110_stream_test`, `cx4_test`, `upd_test`, `sinks_test` pour les lectures ROM.
`test_snes_runtime` est la cible C principale.

## Coprocesseurs supportés

Tous les coprocesseurs ci-dessous sont **interprétés dans m0boy** ; aucun
n'est recompilé en C par le recompilateur 65C816 (seul le S-CPU l'est). Leur
état complet (`snes_t`) est inclus dans les instantanés natifs m0boy utilisés
par `deepeel` (`save`/`load` copient la machine, pointeurs hôtes exclus).

### DSP-1

- **Détection** : `snes_header_dsp_kind()` accepte `(chipset & $F0) == 0` et
  `(chipset & $0F) >= 3`, soit `$03–$0F`. Les titres *Dungeon Master*,
  *Top Gear 3000*/*TG3000* et *SD Gundam GX* séparent respectivement DSP-2,
  DSP-4 et DSP-3 ; un type `$03–$06` sans titre spécial reste DSP-1.
- **Implémentation** : `snes_dsp1.c`. Fenêtre de registres LoROM banques
  $30–$3F/$B0–$BF à partir de $8000, HiROM banques $00–$0F/$80–$8F à
  $6000–$7FFF ; octet pair = DR, octet impair = SR. Machine d'états
  DRC/DRS/RQM, commandes figées $1A/$2A/$3A, mode raster $0A, commandes
  mathématiques et projection avec les tables constantes de la puce.
- **Preuves** : `dsp1_test` (multiplication, triangle, rayon, détection $0F,
  projection, statut).
- **Limites** : **aucune ROM DSP-1 réelle n'a tourné** dans la collection
  locale.

### DSP-2, DSP-3 et DSP-4

- **Implémentation** : `snes_upd.c`, un seul cœur NEC uPD77C25 (partagé avec
  le uPD96050 des ST010/ST011) qui exécute le programme de la puce. État
  `machine.upd`, type de puce dans `machine.upd_attached`.
- **Firmware** : fourni par l'utilisateur, jamais dans le dépôt. L'hôte m0boy
  accepte `--firmware`, `$SNES_FIRMWARE`, `dsp2.rom`/`dsp3.rom`/`dsp4.rom`/
  `st010.rom`/`st011.rom` à côté de l'image, ou un dump qui le contient à la
  fin ; deepeel accepte `$SNES_FIRMWARE` et le dump complet. Sans firmware la
  puce ne lève jamais RQM et un message le signale.
- **Titres** : *Dungeon Master* → DSP-2, *SD Gundam GX* → DSP-3,
  *Top Gear 3000*/*TG3000* → DSP-4.
- **Preuves** : `upd_test` (petits programmes, firmware en fin de dump).
- **Limites** : ni ROM ni firmware réels disponibles localement ; aucun jeu
  n'a été exécuté avec ces puces.

### SuperFX / GSU

- **Détection** : `snes_header_fx()` accepte `(chipset & $F0) == $10` et
  `(chipset & $0F) >= 3`, soit `$13–$1F` (les cartouches `$15`, `$13`, etc.).
- **Implémentation** : `snes_fx.c`, interpréteur GSU : R0–R15, SFR (go,
  alt1/alt2, IRQ), pipeline, cache d'instructions 512 octets indexé CBR,
  tampons ROM/RAM avec latences, cache de pixels (COLOR, PLOT, RPIX, SCBR/
  SCMR, dithering/transparence POR), RAM GSU 64 Kio (fenêtre CPU $70–$7F),
  fenêtre de registres $3000–$34FF (banques $00–$3F/$80–$BF), IRQ STOP,
  crédit d'horloge GSU.
- **Preuves** : `fx_test` (IWT/FROM/MULT/COLOR/PLOT/STOP/IRQ) ;
  *Yoshi's Island* (Europe, ROM locale hors dépôt) atteint son premier niveau
  (comparé à l'œil à snes9x jusqu'à 9 500 images, pas de comparaison
  cycle-exacte).
- **Accès deepeel** : lectures ROM du GSU comptées via `snes_sinks` (type
  `SNES_ROM_GSU`), registres $3000–$32FF déclarés dans `snes_regs` ; domaines
  DSY `fx` et `fx_ram`.

### SA-1

- **Détection** : `snes_header_sa1()` accepte `(chipset & $F0) == $30` et
  `(chipset & $0F) >= 2`, soit `$32–$3F` (types `$33/$34` usuels).
- **Implémentation** : `snes_sa1.c` + `snes_sa1_t` : seconde instance 65816
  interprétée (trois cycles S-CPU par cycle SA-1, vecteurs CRV/CNV/CIV via
  `vec_custom`), I-RAM 2 Kio ($3000–$37FF côté S-CPU aussi, protections
  SIWP/CIWP), BW-RAM 256 Kio (fenêtre 8 Kio $6000–$7FFF via $2224, banques
  linéaires $40–$4F), Super MMC ROM ($2220–$2223), bitmap 4/2 bits ($223F),
  dialogue $2200–$23FF, arithmétique $2250–$225B, DMA normal/char1/char2.
- **Preuves** : `sa1_test`, `sa1_dma_test`, `sa1_bitmap_test`,
  `sa1_conversion_test`, `sa1_coverage_test` dans `test_snes_runtime` ;
  observateurs `snes_sa1_sinks` / `--sa1-trace-out`.
- **Accès deepeel** : domaines DSY `sa1_iram`, `sa1_bwram`, `sa1_state`,
  `sa1_cpu_regs`, `sa1_cpu_state` (`src/mach/snes_machine.c`), lectures ROM
  SA-1 et instructions SA-1 transmises à la couverture, tests dédiés.
- **Limites** : DMA normal exécuté immédiatement à l'écriture du déclencheur
  (temps de transfert et contention du bus non modélisés) ; SA-1 non
  recompilé ; pas de jeu SA-1 complet comparé à une référence dans les
  documents locaux.

### S-DD1

- **Détection** : `snes_header_sdd1()` accepte `(chipset & $F0) == $40`, soit
  `$40–$4F`.
- **Implémentation** : `snes_sdd1.c` (algorithme Golomb/PEM, 32 contextes,
  MMC 4 bancs de 1 Mio pour $C0–$FF via $4804–$4807, redirection bit 7 de
  $4805/$4807 pour $20–$3F/$A0–$BF, canaux DMA $4800/$4801, état
  `snes_sdd1_t` dans `machine` donc dans les instantanés). Le recompilateur ne
  replie pas les constantes ROM d'une cartouche S-DD1 ; les lectures ROM
  ordinaires passent par le MMC.
- **Preuves** : `sdd1_test` (détection, mapping MMC, registres et reset) ;
  *Star Ocean (Japan)* (6 Mio/48 Mbit, pack S-DD1 pré-décompressé dans le
  harnais Snes9x) : watch visible du film `fuzi2-starocean.smv` jusqu'à la
  trame 407 606 sans divergence d'écran au seuil 5 %, runs `desync` ciblés
  mémoire, trame 180 771 à 0 pixel divergent après correctif color math.
- **Accès deepeel** : registres $4800–$4801 (DMA) et $4804–$4807 (MMC)
  déclarés dans `snes_regs` comme `coprocessor`/`mapper` ; lectures du DMA
  à source fixe observées via `snes_sinks.rom` ; domaine DSY `sdd1`.
- **Limites** : *Street Fighter Alpha 2* n'a pas été rejoué dans les
  vérifications consignées ; le harnais Snes9x de référence doit charger le
  pack pré-décompressé (`SDD1GFX.IDX/DAT`) car son chemin à la volée produit
  des tuiles corrompues (voir [SNES9X-143.fr.md](SNES9X-143.fr.md)).

### SPC7110 et Epson RTC-4513

- **Détection** : HiROM, chipset `$F0–$FF`, nibble bas de `$xxD5` = `$A` ;
  le type bas `9` ajoute la RTC. `snes_header_spc7110()` /
  `snes_header_spc7110_rtc()`.
- **Implémentation** : `snes_spc7110.c` : fenêtres de registres `$4800–$4842`
  (et banques `$50`/`$58`), DCU/décompresseur arithmétique (modèles de
  contexte, bitplanes, pixels), port de données `$4810–$481A`, ALU
  `$4820–$482F` (multiplication/division), MMC `$4830–$4834` avec banques
  programme/données et miroir `bus_mirror`, RAM sauvegardée `$6000–$7FFF`
  protégée par le bit 7 de `$4830`, et RTC Epson RTC-4513 à
  `$4840–$4842` (`machine.epsonrtc`, tickée par `sync_coprocessors`).
- **Preuves** : `extra_mappers_test` (ALU, port de données, RAM protégée,
  RTC absente/présente), `snes_machine_dsy4` (domaines `spc7110`,
  `spc7110_ram`, `epsonrtc`). **Aucune ROM SPC7110 locale** : pas de
  validation sur un jeu réel.
- **Accès deepeel** : `snes_spc7110_rom_index()` fournit l'index physique des
  lectures programme/données pour la couverture ROM (`snes_sinks.rom`) ;
  les registres sont observés via `snes_sinks.io`, la RAM via
  `snes_sinks.cart`.

### OBC-1

- **Détection** : LoROM, chipset `$2x` avec nibble bas `>= 3` (type `$25`
  usuel), `snes_header_obc1()`.
- **Implémentation** : `snes_obc1.c` : seconde vue de la SRAM de 8 Kio de
  la cartouche, fenêtre `$6000–$7FFF`, registres
  `$7FF0–$7FF7` (base pointer `$7FF5`, adresse/rotation `$7FF6`, données
  sprite `$7FF0–$7FF4`).
- **Preuves** : `extra_mappers_test` (RAM, base pointer, nibble) ;
  `snes_machine_dsy4` (domaine `obc1`). Aucune ROM OBC-1 réelle locale.

### Cx4 (HG51BS169)

- **Détection** : LoROM, chipset `$Fx` hors SPC7110/ST010/ST018, titre
  `MEGAMAN X` ou `ROCKMAN X`, `snes_header_cx4()`.
- **Implémentation** : `snes_cx4.c`, le processeur 24 bits lui-même : il exécute
  le programme lu dans la ROM de la cartouche. RAM de 3 Kio et registres dans
  la fenêtre `$6000–$7FFF`. Table de constantes calculée par
  `tools/snes_cx4_rom.py`. Durée réelle des instructions inconnue.
- **Preuves** : `cx4_test` (petits programmes),
  `snes_machine_dsy4` (domaine `cx4`). Aucune ROM Cx4 réelle locale.

### S-RTC (Sharp)

- **Détection** : HiROM, chipset `$5x` avec nibble bas `>= 3`,
  `snes_header_srtc()`.
- **Implémentation** : `snes_rtc.c` : registres `$2800–$2801` des banques
  `$00–$3F/$80–$BF`, commandes et chiffres décimaux de l'horloge, qui avance sur
  l'horloge de la machine depuis une date fixe (rejeu identique).
- **Preuves** : `extra_mappers_test` (écriture/lecture des 12 nibbles),
  `snes_machine_dsy4` (domaine `srtc`). Aucune ROM S-RTC réelle locale.

### SETA ST010 / ST011 / ST018

- **Détection** : LoROM, chipset `$Fx` avec type bas `6` pour ST010/ST011
  (`$xxD7 = $09` choisit ST011), autre type bas (hors `$5/$6/$9`) pour
  ST018 ; `snes_header_st010()`, `snes_header_st011()`,
  `snes_header_st018()`.
- **Implémentation** : `snes_upd.c`, cœur uPD96050 exécutant le firmware fourni
  par l'utilisateur, RAM de travail de 4 Kio en `$680000` et miroirs ; ST018 est **seulement détecté** (drapeau `st018_attached`, aucune
  émulation ARM/ST018).
- **Preuves** : `upd_test` (petits programmes), `snes_machine_dsy4` (domaines
  `upd` et `upd_ram`). Aucune ROM
  SETA réelle locale ; ST018 n'a pas de domaine dédié (drapeau dans
  `mapper_state` seulement).

## Coprocesseurs et cartouches non supportés

| puce / format | famille d'en-tête / signature | ce qui manque |
|---|---|---|
| **SETA ST018** | LoROM type `$Fx` hors ST010/ST011 | processeur ARM/ST018 et mémoire dédiée |
| **BS-X / Satellaview** | signature BS-X ou type `$E5` LoROM | BIOS/mémoire de cartouche et packs de diffusion ; cartouche non-ROM standard |
| **Sufami Turbo** | format spécial (BIOS + deux cartouches) | adaptateur double cartouche et BIOS |
| **brochages exotiques** | interleave *Tales of Phantasia*, X-Band, etc. | mappings SRAM/ROM particuliers non modélisés |

## Ce que deepeel expose pour les cartes

- **Détection** : `dp_machine_snes()` dans `src/mach/snes_machine.c` lit
  l'en-tête et passe les drapeaux à `snes_init()`, qui complète par
  l'auto-détection des puces.
- **Instantanés** : `save`/`load` copient `snes_t` (WRAM, VRAM, APU, PPU,
  SRAM, DSP-1, SuperFX + `fx_ram`, SA-1, S-DD1, SPC7110 + RTC, OBC-1, CX4,
  DSP-2/3/4, ST010/ST011, S-RTC) ; les pointeurs hôtes vers la ROM/WRAM sont
  exclus puis restaurés.
- **Domaines DSY4** : les domaines de référence `wram`, `vram`, `aram`,
  `oam`, `cgram`, `scpu_regs`, `smp_regs`, `ppu_regs`, `dsp_regs`,
  `dma_regs`, `apu_in`, `apu_out`, `sram` (si présente), `vcounter`,
  `billed` ; l'état runtime complet `scpu_state`, `smp_state`, `dsp_state`
  (dont le ring audio), `ppu_state`, `dma_state`, `io_state` (dont `pal` et
  `rtc_at`) et `mapper_state` (tous les drapeaux attachés, `sram_bytes`,
  `sram_dirty`) ; les domaines par puce attachée `dsp1`, `fx`, `fx_ram`,
  `sa1_iram`, `sa1_bwram`, `sa1_state`, `sa1_cpu_regs`, `sa1_cpu_state`,
  `sdd1`, `spc7110`, `spc7110_ram`, `epsonrtc`, `cx4`, `obc1`, `upd`,
  `upd_ram`, `srtc`. Le test `snes_machine_dsy4` vérifie la
  déclaration pour chaque famille.
- **Registres typés** (`snes_regs` dans `src/mach/snes_machine.c`) : I/O
  standard, SA-1 (`$2200–$230F`), SuperFX (`$3000–$32FF`), S-DD1
  (`$4800–$4801`, `$4804–$4807`), SPC7110/RTC (`$4800–$4842`), S-RTC
  (`$2800–$2801`), CX4 (`$7F40–$7F5F`), OBC1 (`$7FF0–$7FF7`).
- **Observateurs/couverture** : `snes_sinks` observe ROM, cartouche (SRAM,
  `fx_ram`, RAM OBC1/CX4/ST, registres et fenêtres des nouvelles puces), DMA/
  HDMA ; `snes_sa1_sinks` observe instructions et transferts SA-1 ;
  `SNES_ROM_GSU`/`SNES_ROM_SA1` distinguent les lectures des coprocesseurs.
  Les fourches de couverture ne portent que sur le S-CPU.
- **Harnais Snes9x** : `tools/snes9x_ref/harness.cpp` choisit le pack S-DD1
  et capture l'écran après le flush de trame ; voir [SNES9X-143.fr.md](SNES9X-143.fr.md).

## Travail restant (priorités)

1. **Validation sur ROMs réelles** : aucune ROM locale pour SPC7110/RTC,
   CX4, OBC1, S-RTC, DSP-2/3/4, ST010/ST011, ni firmware NEC ; les tests sont synthétiques. Une
   comparaison avec la référence (Snes9x/bsnes/lsnes) reste à faire puce par
   puce avant de conclure.
2. **ST018** : processeur ARM à implémenter, ou à déclarer durablement non
   émulé.
3. **BS-X / Sufami Turbo** : formats de cartouche particuliers, à décider
   comme extensions distinctes plutôt que simples chipsets.
4. **SA-1, SPC700 et GSU** : ils restent interprétés ; seul le S-CPU 65C816
   est recompilé en C.
