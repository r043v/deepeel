# Synchronisation SNES / Star Ocean (Snes9x 1.43 improvement7)

Contexte de reprise pour le travail de synchronisation SNES de deepeel/m0boy.
Ce document consigne l'état observé, les correctifs déjà appliqués et les
points ouverts ; il ne remplace pas [SNES9X-143.fr.md](SNES9X-143.fr.md), qui
décrit le profil de compatibilité Snes9x, ni [DESYNC.fr.md](DESYNC.fr.md) pour
les commandes et pilotes SNES.

## Film et environnement

- ROM : `/home/m/dev/m0boy/roms/snes/Star Ocean (Japan).sfc`
  (MD5 `d686ba6df942084216393ada009126dc`).
- Film TAS : `/home/m/dev/m0boy/roms/snes/fuzi2-starocean.smv`
  (TASVideos publication `493M`, 407 606 trames, Snes9x 1.43 improvement7).
- Workspace disque Windows : `/run/media/m/Windows/deepeel-data/snes-starocean-watch/`.
  Utiliser ce disque pour workspace, traces, sorties et temp ; `/home` est
  presque plein et `/tmp` est un tmpfs.
- Le harnais de référence est `tools/snes9x_ref` (`build_snes9x_ref.sh`)
  compilé en i386 avec les hooks de trace. Il charge le pack S-DD1
  pré-décompressé à côté de la ROM (ou `DEEPEEL_SDD1_PACK_DIR`), pas
  `Settings.SDD1Pack = TRUE` sur Star Ocean.

## Domaines DSY4 du harnais de référence

Oui : `snes9x-capture` écrit un flux DRP1 que `desync ingest` convertit en
DSY4 avec les domaines comparés par défaut de m0boy :

- `wram` (128 Kio)
- `vram` (64 Kio)
- `aram` (64 Kio)
- `oam` (544 octets)
- `cgram` (512 octets, big-endian dans le DRP1)
- `scpu_regs` (16 octets, ordre de `snes_dump_dsy`)
- plus `sram` si présente, `vcounter` et `billed`.

`m0boy` déclare en plus `smp_regs`, `ppu_regs`, `dsp_regs`, `dma_regs`,
`apu_in`/`apu_out` (`ports`), `sa1_*` ; le harnais Snes9x ne les émet pas.
Les comparaisons `desync run` portent par défaut sur
`wram, vram, aram, oam, cgram, scpu_regs`. Pour examiner un domaine m0boy
supplémentaire, passer `--domain NAME` (mais le harnais ne fournit pas les
domaines internes Snes9x correspondants).

Attention : `desync run` peut signaler en premier une différence ARAM de pile
(`aram +0x1f8..0x1ff`) laissée par un IRQ/port APU, classée « sustained »
alors que ce résidu n'est pas une désynchronisation de jeu. Pour trouver la
vraie divergence mémoire, comparer les DSY4 en ignorant ces octets ou en
inspectant `wram/vram/oam/scpu_regs` séparément (voir `read_dsy.py` plus bas).

## Correctifs de compatibilité Snes9x en place (m0boy)

- 65C816 `JMP (abs)` (`$6C`) et `JMP [abs]` (`$DC`) : pointeur lu dans le
  banc 0 (repli de page `$xxFF` pour `(abs)`), tandis que `JMP (abs,X)`
  (`$7C`) lit dans le banc programme. Test `cpu_indirect_bank_test`.
- Cycles lents d'IPL SPC700 : `FFEF=5`, `FFF1=4`, `FFF3=5`. Test
  `spc_ipl_compat_cycles_test`.
- Écritures spéciales APU Snes9x : `$F1` efface `A-RAM[$F4..$F7]` ;
  `$F3`, `$F4..$F7`, `$FD..$FF` ne modifient pas l'A-RAM ; l'écho DSP
  n'écrit pas dans l'A-RAM ; port writes/read wake-ups suivent
  `SPC700_SHUTDOWN`.
- `$4210/$4211/$4212` gardent l'open bus ; bit HBlank de `$4211/$4212`
  évalué avec l'horloge de fin d'instruction (`s9x_rest_clock`).
- IRQ Snes9x : `irq_pending`/`irq_count` (délai `IRQCycleCount`).
  Correctif actuel : `irq_count = waiting ? 0 : (scanline == 0 ? 2 : 3)`.
  Le profil Snes9x arme l'IRQ au match V/H ; au wrap de trame
  (`V_Counter == 0`), une itération `SCAN_KEYS` consomme un compteur, d'où
  2 sur la ligne 0 et 3 ailleurs pour reproduire `S9xSetIRQ`
  (`IRQCycleCount = 3`). Sans cela, Star Ocean (trame 15 833, ligne 258)
  prenait l'IRQ une instruction trop tôt.
- NMI : `$4200` bit 7 activé en cours de vblank ne déclenche le NMI que
  dans la fenêtre Snes9x `V_Counter >= 225 && <= 239` (profil Snes9x,
  `ppu.cpp` `S9xSetCPU` 0x4200), avec `nmi_delay = 3` (Snes9x
  `NMICycleCount = NMITriggerPoint = 4`, soit trois instructions exécutées
  avant la prise du NMI). Le NMI armé au passage de ligne 224 utilise aussi
  `nmi_delay = 3`. Ce délai corrige la trame 49 493 : le NMI était pris une
  instruction trop tôt (Star Ocean réactive le NMI par `$4200` en pleine
  ligne 225).
- NMI non pris : Snes9x efface `NMI_FLAG` à `V_Counter ==
  FIRST_VISIBLE_LINE` (ligne 1) dans `S9xDoHBlankProcessing`, même si le
  CPU ne l'a pas consommé pendant le vblank. m0boy gardait `nmi_pending` ;
  un NMI armé pendant un vblank où le CPU attendait une IRQ ressortait plus
  tard dans la frame visible (trame 37 054). m0boy efface
  `nmi_pending`/`nmi_delay` à la ligne 1.
- DMA général en mode bulk Snes9x : charge `SLOW_ONE_CYCLE * (count + 1)`
  sur le CPU sans rattraper immédiatement l'APU ; les HBlank en retard sont
  traités avant le rattrapage APU à la frontière d'instruction suivante.
  Le harnais de référence actuel (comportement Snes9x 1.43 improvement7
  sans le bloc `SPC700_C` de `dma.cpp`) n'exécute effectivement pas
  `APU_EXECUTE()` dans `S9xDoDMA` : `APU.Cycles` reste en arrière et les
  `hblank_end` en retard le décrémentent (ou le remettent à 0 si
  `APUExecuting` est faux), puis `MainAsmLoop` rattrape l'APU une fois les
  HBlank écoulés. Ne pas ajouter de rattrapage APU immédiat dans le DMA :
  cela décale la phase dès les premiers transferts.
- Frontière de trame : capture avant le tick WIP différé (`wip_pending`,
  `wip_pending_vc`) ; le tick WIP est exécuté au prochain appel, avant la
  reprise CPU ligne 224.
- Mode 7 profil Snes9x : pas de troncature `& ~63` des produits (Snes9x
  garde la somme 32 bits), sinon l'intro de Star Ocean (trame 9 245) décale
  les bords.

## Journal des divergences observées

- Trame 51 : différence transitoire `aram +0x1fd` (`0a` / `02`), résidu
  de pile SPC. Non bloquante pour le jeu, encore signalée par `desync run`.
- Trame 15 833/15 834 : divergence soutenue `wram +0x1d0` (`87` / `00`),
  causée par un IRQ pris une instruction trop tôt (V-timer ligne 258).
  Corrigée par le comptage IRQ ci-dessus ; vérifié sur 15 800–15 852 :
  seul reste le transitoire `aram +0x1fd` à la trame 15 827.
- Trame 49 493 : NMI pris une instruction trop tôt après activation de
  `$4200` en ligne 225 ; corrigé par `nmi_delay = 3` sur le chemin `$4200`.
  Vérifié sur 49 488–49 510 : plus de grosse divergence WRAM, seulement des
  résidus de pile transitoires.
- Trame 49 306 (ligne 218) → 49 307 : divergence de phase APU/timers WIP
  après un DMA multi-lignes. Un transfert A→B de 2 048 octets au `$420B`
  (S-DD1/VRAM) facture `8 * (2048 + 1) = 16 392` clocks maître, soit
  environ 12 lignes, et traverse le début de vblank (ligne 225).
  - Côté Snes9x, `S9xDoDMA` traite tous les HBlank en retard (lignes
    218→230) avant de revenir à `MainAsmLoop` : les 12 `hblank_end`
    décrémentent `APU.Cycles` et font 12 ticks WIP (T0/T1 sur V_Counter
    impair, T2 +4 par ligne), puis l'APU rattrape son retard à la ligne
    230 (`APU.Cycles ≈ -16 320`, timer_stage `5/1/0`,
    timer_output `1/1/0` avec la cible T2 = 1).
  - Côté m0boy, la branche NMI de `LINE_START` sur la ligne 225
    (`slice_end = cpu_start + 1 + (frames & 7)`, `frame_phase = NMI_DELAY`)
    écrasait le rendez-vous de la ligne alors que `CPU.Cycles` était déjà
    5 lignes en avance. m0boy exécutait ainsi le rattrapage APU dès la
    ligne 225 après seulement 7 ticks WIP (`timer_stage 3/124/0`,
    `timer_output 1/0/12`), puis les 5 ticks WIP restants arrivaient après
    le rattrapage : phase APU et timers désynchronisés, ce qui provoque à
    la trame 53 122 la lecture `$2140` `0xC1` chez Snes9x contre `0x41`
    chez m0boy, la boucle supplémentaire, puis la divergence mémoire à la
    trame 53 128 et l'écart d'écran du watch à la trame 53 223.
  - Correctif : ne prendre le raccourci `NMI_DELAY` de la ligne vblank que
    si `CPU.Cycles` n'a pas dépassé le HBlankStart de la ligne courante
    (`CPU.Cycles + dma_stolen <= hblank_clock(start, end)`). Sinon le
    scheduler laisse `VISIBLE_START`/`VISIBLE`/`HBLANK` écouler les HBlank
    en retard ; le NMI reste pendant (`nmi_pending`/`nmi_delay` armés au
    `hblank_end` de la ligne 224) et est pris à la reprise CPU ligne 230,
    comme dans Snes9x.
  - Vérifié : phase APU nulle sur 49 298–49 330 (mêmes séquences SPC,
    mêmes `timer_stage/output`, 4 678–5 629 instructions par trame des
    deux côtés), `test_snes_runtime` vert, et `desync run
    --sample-every 1 --from-frame 53050 --frames 53230` : match complet
    (181 trames, domains par défaut).
- Trame 37 054 : différence transitoire `wram +0x1e4` (`0x35` / `0x01`),
  puis divergence d'écran au watch à la trame 37 166. Cause : à la ligne
  54, m0boy avait `nmi_pending = 1` et `irq = 1`, et prenait le NMI au lieu
  de l'IRQ ; Snes9x n'avait plus `NMI_FLAG` (effacé ligne 1 après un vblank
  où le NMI n'avait pas été pris). Corrigé par l'effacement
  `nmi_pending`/`nmi_delay` à la ligne 1. Vérifié sur 37 045–37 075 :
  seule reste la différence transitoire `wram +0x1e4` à la trame 37 054
  (1 octet, non soutenu).
- Trame 132 870 : **faux positif du watch**, pas une divergence m0boy.
  `desync run --sample-every 1` sur 132 500–132 900 : match complet
  (401 trames). Le harnais Snes9x écrivait l'image au `S9xMovieFrameHook`
  (V_Counter = 224), avant `RenderLine(223)` et avant `S9xEndScreenRefresh`
  (`FLUSH_REDRAW` au V_Counter = 225). Comme le jeu commence un scroll
  HDMA de 2 px/trame et des écritures color math par ligne, le buffer
  Snes9x à cet instant était mixte : lignes 0–39 déjà re-rendues avec la
  frame suivante (les écritures de registres déclenchent `FLUSH_REDRAW`),
  lignes 40–222 encore la frame précédente ; d'où 6,47 % de différence
  concentrée sur le haut de l'image et la ligne 223. Correctif dans
  `tools/snes9x_ref/harness.cpp` : l'image PPM et le flux DSC1 sont écrits
  dans `S9xDeinitUpdate`, après le flush complet de la frame. Vérifié :
  l'image de référence reconstruite pour 132 869/132 870 correspond à la
  frame candidate (0 pixel >16 sur les lignes 0–222, reste 177 px sur la
  seule ligne 223, 0,31 %, sous le seuil watch de 5 %). Le binaire
  `bin/snes9x-capture` du workspace a été remplacé ; l'ancien est conservé
  sous `bin/snes9x-capture-real`.
- Trame 180 771 : divergence d'écran réelle (5,53 %) sur le dialogue avec
  dégradé HDMA `CGADSUB=0x73` (add half, couleur fixe puisque `CGWSEL=0`),
  sans divergence mémoire. Les pixels fautifs sont les pixels de backdrop
  (couche 5) : m0boy appliquait la demi-couleur fixe
  (`COLDATA` / 2), Snes9x applique la couleur fixe entière. Dans Snes9x
  (`gfx.cpp`, passe backdrop de `S9xUpdateScreen`), quand la couche
  principale est le backdrop et l'opérande la couleur fixe, `back_fixed =
  COLOR_ADD/SUB(back, FixedColour)` ignore le bit half (`$2131` bit 6) ;
  en mode sous-écran (`$2130` bit 1), le backdrop du sous-écran (profondeur
  1) est aussi traité comme couleur fixe sans half. m0boy ne désactivait
  le half que dans ce second cas (`from_sub && sub_layer == 5`). Corrigé
  dans `snes_ppu.c` : le half est aussi ignoré pour le backdrop principal
  quand `from_sub == 0` ; ajout d'un test dans `window_math_test`
  (`$2131 = 0x60` backdrop + half = couleur fixe entière). Vérifié par
  rejeu snapshot f180768→180771 : 0 pixel >16 vs référence (avant :
  3 173 px, 5,53 %). `test_snes_runtime` vert.
- Validation finale : watch visible Snes9x 1.43 improvement7 / m0boy avec le
  harnais de capture corrigé et `snes_ppu.c` corrigé, du début à la fin du
  film. Sortie `deepeel: TAS movie played to its end (407606 frames)`, aucune
  divergence d'écran (aucun `FLIGHT-DUMP`, seuil 5 %). Les lignes
  `frame pairing ... shifted by 0/1` sont des recalages de comparaison
  d'images, pas des divergences. Journal : `logs/watch5.log` du workspace.

## Outils et commandes utiles

Watch comparatif (fenêtre visible) dans le workspace Windows :

```sh
BASE=/run/media/m/Windows/deepeel-data/snes-starocean-watch
cd "$BASE"
env TMPDIR="$BASE/tmp" DEEPEEL_TASDB="$BASE/roms/tasdb" \
    DEEPEEL_SDD1_PACK_DIR="$BASE/roms" DISPLAY=:0 \
    "$BASE/bin/deepeel" desync watch \
      --platform snes --rom "$BASE/roms/Star Ocean (Japan).sfc" \
      --movie "$BASE/roms/fuzi2-starocean.smv" \
      --reference "$BASE/bin/snes9x-capture" --allow-unpinned-reference \
      --flight-dir "$BASE/flight" --fps 2000 --out "$BASE/out/watch"
```

Run mémoire ciblé (attention : `--screen-every 1` écrit un `.scr` énorme
depuis la trame 0 ; le laisser à 0 sauf courte fenêtre et disque vérifié) :

```sh
"$BASE/bin/deepeel" desync run --platform snes \
  --rom "$BASE/roms/Star Ocean (Japan).sfc" \
  --movie "$BASE/roms/fuzi2-starocean.smv" \
  --reference "$BASE/bin/snes9x-capture" --allow-unpinned-reference \
  --batch --sample-every 1 --from-frame 49350 --frames 49510 \
  --screen-every 0 --out "$BASE/out/run49400"
```

Trace de timing :

```sh
"$BASE/bin/deepeel" desync run ... --from-frame 53115 --frames 53132 \
  --screen-every 0 --timing-trace --out "$BASE/out/runT53128b"
```

Lecture d'un DSY4 (domaines par trame) sans passer par le harnais complet :
le parseur temporaire `/tmp/opencode/read_dsy.py` (zstandard + deltas de
pages) permet d'extraire `wram/vram/aram/oam/cgram/scpu_regs` à une trame
donnée. Penser à vider les traces temporaires sur le disque Windows.

Rejeu rapide d'un candidat depuis un snapshot de vol, sans rebooter le film :
`deepeel snes explore ROM --tas FILM --from-state SNAP --replay-only --jobs 1
--no-event-probes --no-closure --max-total 100000000 --save-frames N
--save-dir DIR` avec `DEEPEEL_DSY_SNES_BOUNDARY=snes9x-compatibility` (sinon la
frontière de trame et donc les entrées/screen sont décalées). Le snapshot
`f<N>` correspond à la frame `N` et `DIR/fN.ppm` au rendu m0boy de cette
frame ; seulement quelques trames à rejouer depuis un snapshot proche.

Repère d'alignement des traces : dans une trace m0boy, la trame `F` contient
les lignes matérielles 224..261 puis 0..223 ; côté Snes9x la trame `F`
contient 0..261. Pour comparer le même instant matériel :
`gf = fr if ln < 224 else fr - 1` côté m0boy, `gf = fr` côté source.


## Archive — Illusion of Gaia (extrait de docs/DESYNC.fr.md)

Ces sections sont l'historique détaillé des profils Snes9x/lsnes et des
divergences d'Illusion of Gaia (859M, 360M, SmashManiac). L'état consolidé du
profil Snes9x est dans [SNES9X-143.fr.md](SNES9X-143.fr.md) ; les commandes
et pilotes sont dans [DESYNC.fr.md](DESYNC.fr.md).

## Profil snes9x 1.43 (859M)

Le rejeu côte à côte avec la référence snes9x 1.43 (film 859M) révèle deux
écarts de timing au démarrage d'Illusion of Gaia, désormais corrigés :

- **Horloge du SPC700 « JG »** : snes9x 1.43 table l'horloge SPC sur 13
  cycles maître par cycle SPC au lieu des 21 par défaut pour les ROM dont
  l'identifiant étendu est `JG` — Illusion of Gaia et Gaia Gensouki
  (« APU timing hacks », `memmap.cpp`). Le test se fait sur le titre de la
  cartouche dans les emplacements d'en-tête usuels, car le `ROMId` de ce
  dump vit à `$FFB2` et non à `$7FC0`. Le runtime de m0boy règle alors
  `spc_clock_hz` à 2 147 7272/13 ≈ 1 652 097 Hz.
- **DMA générale en bloc** : snes9x 1.43 transfère un canal complet de DMA
  générale à l'écriture de `$420B` et ne charge le temps bus qu'une seule
  fois sur l'horloge S-CPU (`dma.cpp`, `S9xDoDMA`). L'option `mdma_bulk`
  du profil réplique ce comportement ; le mode par défaut reste le pacing
  octet par octet contre les fins de tranche.
- **Persistance `$F4`-`$F7` en ARAM** : les écritures du S-CPU à
  `$2140`-`$2143` sont réfléchies dans l'A-RAM dans tous les cas
  (`ppu.cpp`, `S9xSetPPU`). Les écritures des ports par le SPC700, elles,
  suivent le profil : snes9x les route vers `APU.OutPorts` seulement
  (l'A-RAM garde son octet de reset, `apumem.h`), tandis que le cœur
  bsnes de lsnes les garde en RAM — le profil `lsnes-v085` conserve donc
  le miroir, le profil snes9x ne l'applique pas. Une expérience intermédiaire qui prêtait des cycles SPC
  au S-CPU entre les deux écritures d'une paire a été abandonnée : elle
  corrompt le flux de l'upload IPL.

Avec `DEEPEEL_DSY_SNES_BOUNDARY=snes9x-compatibility`, la comparaison
trame par trame des 60 premières trames de 859M donne : WRAM, VRAM, CGRAM
et OAM concordent sur toutes les trames ; les flux de ports de l'upload
IPL sont identiques octet par octet. Il reste l'octet bas du PC S-CPU
(`0x30` contre `0x2f`) au repère de la ligne 224 — un écart de frontière
d'instruction — et quelques octets internes du SPC700 en ARAM
(`$01`, `$43`, `$51`, `$F2`/`$F3`, `$FD`/`$FE`), qui grandissent quand la
musique démarre vers la trame 58.

`deepeel desync A.dsy B.dsy` (ou `hashdiff`) compare deux captures DSY4 et liste
chaque trame divergente avec le décompte et le premier décalage par
domaine. Les sorties de référence sont dans `output/desync-859m-62/`.

## La dérive du menu 859M : le modèle de charge du 65816

La comparaison bornée à 1 800 trames (le menu après l'intro) diverge à
partir de la trame 3 : le churn WRAM ($3E-$7B, $1E8-$205, 300 à 600
octets par trame), puis la VRAM du menu à la trame 77 (tilemap `$A04E`)
et la CGRAM/OAM à la trame 82. Les séquences de ports restent identiques
octet pour octet ; ce sont les attentes entre deux écritures qui dérivent,
dès la trame 1 (l'outil `dsydiff.py` liste chaque trame, et
`DEEPEEL_SNES_APU_TRACE` trace les deux côtés de l'échange APU).

Cause localisée : **le modèle de charge des instructions du 65816**. Le
cœur ASM i386 de snes9x 1.43 charge chaque opcode de son `MemSpeed`
d'lecture (+`MemSpeedx2` pour les formes absolues, `MemorySpeed[bloc]`
par octet lu, lecture I/O gratuite) — environ 52 ticks maître pour la
boucle d'attente de l'upload (`LDA [dp],Y / INY / XCE / CMP $2140 /
BNE`, banque `$82:91B7`), soit 8,7 cycles CPU. L'interpréteur de m0boy
applique la matrice WDC complète (6+2+2+4+3 = 17 cycles, ~26 avec les
frais d'accès) — la même boucle coûte trois fois plus cher. La boucle
de polling s'exécute donc moins souvent côté m0boy et l'écart
s'accumule jusqu'à faire dévier le tilemap du menu.

Deux pièces du même complexe `CPU_SHUTDOWN`/`SPC700_SHUTDOWN` de
snes9x 1.43 sont répliquées sous le profil snes9x
(`machine.s9x_idle_skip`, réglé par `s9x_poweron` dans
`src/mach/snes_machine.c`) et nécessaires à la suite :

- **La détection d'inactivité** : une lecture RAM marque le PC de
  l'opcode (`cpu_wait_addr`), une lecture de port ou de compteur
  `$FD`-`$FF` du SPC700 marque son PC sur deux emplacements
  (`smp_wait_addr1/2`) ; les douze INC/DEC nourrissent le compteur de
  rotation, chaque front d'événement ligne nourrit celui du 65816, la
  lecture d'un port `$2140`-`$2143` réarme le SPC (`ppu.cpp`,
  `SPC700_SHUTDOWN`) ; une branche prise vers l'adresse marquée
  consomme le compteur et, à zéro, saute les deux horloges à la fin de
  la tranche (`cpuops.cpp` `CPUShutdown`, `spc700.cpp` `APUShutdown`,
  les six branchements conditionnels SPC armés, BVC/BVS nus).
- **L'opcode SPC `$DA`** coûte 4 cycles (table `S9xAPUCycleLengths`),
  pas 5.

Le mode de charge « snes9x 1.43 » du 65816 est maintenant implémenté
dans l'interpréteur quand `s9x_idle_skip` est actif : `s9x_memory_speed`
rejoue la table `MemorySpeed` de `memmap.cpp` (`ResetSpeedMap`/
`FixROMSpeed`, les régions fixes à 1 cycle, la ROM rapide du $420D) et
facture chaque octet lu ou écrit par le bus ; les tables `s9x_ms`/
`s9x_c6` portent la charge d'adressage de chaque opcode en unités
`MemSpeed` et cycles entiers — **régénérées mécaniquement depuis le cœur
ASM i386** (`cpuops.S` + `asmaddr.h` + `asmops.h`, en honnêtisant les
`#if 0`/`#ifdef` du build de capture) : la première extraction, prise
dans `cpuops.cpp`, avait raté les `ONE_CYCLE` embarqués dans les macros
(décalages, incréments, transferts, empilements) et quelques immédiats
(ADC/SBC #, SEP/REP, indirects dp). Le
fetch ajoute une unité `MemSpeed`, les immédiats A/X une de plus quand
le drapeau M/X dit deux octets, les branches prises leur cycle à l'endroit
de la prise, WAI/STP gardent le fetch seul (le chemin `Shutdown` saute
l'horloge), BRK/COP natifs leurs `TWO_CYCLES`, et un feu de `CPUShutdown`
jette le coût de l'opcode comme le `Cycles = NextEvent` de snes9x. La
mesure confirme la boucle d'attente de l'upload à 52 ticks maîtres par
tour, la cadence de polling du logo identique à la référence ; la dérive
restante est au tour près dans la phase CPU↔SPC de l'upload du démarrage
(un polling de plus par octet que la référence, la séquence
d'événements R/W/S ne diverge qu'au 33ᵉ événement : les trois premiers
octets du protocole sont identiques, le quatrième écho arrive un tour
de polling trop tard). Avec les tables régénérées, le churn cumulé des
1 800 trames passe de 4,98 à 3,60 Mo d'octets divergents (les trames 4,
6, 9 et 10 se rapprochent nettement) ; la séquence d'événements du
protocole reste identique jusqu'au 33ᵉ événement. Le résidu de trame 1
est l'octet bas du PC S-CPU au repère de la ligne 224 (`0x30` contre
`0x2f`) : une frontière d'instruction — l'ancre voit le PC de l'opcode
en cours côté référence, le suivant côté m0boy — et non une dérive de
charge ; c'est le prochain chantier.

Les coûts du handler IPL ($FFC0 de la ROM Nintendo, modélisé à la main
dans `smp_ipl_step`) sont calibrés sur le décodage réel des octets
`APUROM` (`globals.cpp`) avec la table `S9xAPUCycleLengths` : `BRA
$FFEF` (4), `MOV $00,Y` (4), `MOV Y,$F4` (3), `MOV $F4,A` (4) — les
valeurs codées en dur antérieures (5, 5, 5) faisaient arriver l'écho
huit cycles trop tard. L'octroi des instructions SPC est passé au tick
près (`smp_run_ticks` sans batch de 16) : l'écho-à-écho suit la
référence au cycle près (25 cycles, 325 ticks maîtres).

Deux répliques supplémentaires du côté SPC ont été explorées puis
**retirées** : le gel du S-SMP après un feu d'APUShutdown
(`IAPU.APUExecuting = FALSE`, réarmé par un accès $2140-$2143 — les
sémantiques ASM sont décodées dans `i386/spc700.S` `ApuOp10` et
voisins : au feu avec CPU en exécution, snes9x fait **seulement**
`APUExecuting = 0`, le saut d'horloge vers `NextEvent` n'arrive que si
le S-CPU est en WAI, et le compteur est borné à 1 au-dessus de
`> 1`) dégradait le premier octet (cinq polls au lieu de six), et le
réordonnancement écriture-port-puis-rafale accélérait l'écho.

## Trame ~3000 (30 nov) : synchronisation après le changement de scène

Quatre points, tous circonscrits au profil de compatibilité `snes9x`
(le cœur matériel garde ses timings officiels) :

- **Timers SPC700 WIP** (correction de l'analyse précédente) : l'octet
  SyncFlags de `halamantariel2-illugaia.smv` vaut `0x1e` et porte bien
  `MOVIE_SYNC_WIP1TIMING` (`0x02`), confirmé empiriquement côté référence
  (`UseWIPAPUTiming = 1` à chaque trame). Le cœur restaure donc en profil
  `snes9x` le bloc WIP de `i386/cpuexec.S .hblank_end` (T2 += 4/ligne,
  T0/T1 sur `V_Counter` impair post-incrément, compteurs 4 bits dans
  `smp.ram[0xFD..0xFF]` remis à zéro à la lecture et sur front montant
  de `$F1`), tandis que le report du dispatch NMI (`NMITriggerPoint = 4`
  et ré-ancrage sur `$4210`) reste en place.

- **Alignement d'une trame des entrées `.smv`** (`src/platform/snes/movie.c`,
  `src/deepeel.c`) : un fichier `.smv` contient `frames + 1` échantillons ;
  l'échantillon 0 est l'état initial chargé à l'ouverture avant la trame 1,
  et l'échantillon `f` (`f >= 1`) est verrouillé par `S9xMovieUpdate()` à
  la ligne 224 de la trame `f`, juste avant le VBlank (ligne 225). Sauter
  l'échantillon 0 décalait chaque bouton d'une trame en avance dès que la
  frontière est à la ligne 224 (`snes9x-compatibility`). Conserver
  l'échantillon 0 en `masks[0]` et appliquer par défaut la frontière 224
  aux films Snes9x aligne `$0656` sur chaque trame.

- **Absence de DRAM refresh dans snes9x 1.43** (`m0boy/targets/snes/runtime/snes.c`) :
  le matériel réel prélève 40 cycles maîtres par ligne pour le
  rafraîchissement DRAM, que snes9x 1.43 n'émule pas (toute la ligne
  `H_Max = 1368` va au S-CPU). Ces ~2,9 % faisaient perdre une trame
  complète pendant la décompression 65816 du changement de scène
  (f2833–f2852). Le DRAM refresh reste actif en mode matériel et est
  désactivé uniquement sous le profil `snes9x`.

- **Saut `CPUShutdown` en mode pas-à-pas** (`m0boy/targets/snes/runtime/snes.c`) :
  en mode `single_step` (utilisé par `deepeel`), `snes_run` recevait
  `until = cpu.cycles + 1` au lieu de `slice_end`. Au déclenchement de
  `snes_cpu_shutdown` (notamment la boucle `83:c6f6: PLY; BEQ $c6f6` à
  f2891), l'horloge CPU n'avançait que d'un cycle au lieu de sauter à
  `NextEvent` (`slice_end`). Compléter `cpu.cycles = slice_end` sur
  `machine.smp_idle` aligne la durée de cette boucle sur la référence
  (63 lignes).

Observations sur *Illusion of Gaia (USA)* / 859M après ces correctifs
(capture différentielle DSY2 contre le binaire `snes9x-capture` de
référence) : le changement de scène ~f2900–f3000 passe avec 3 octets
de différence en WRAM (au lieu de 25 674) et 0 octet de différence en
VRAM/OAM/CGRAM ; la synchronisation tient jusqu'à la trame 10 000
(2 à 16 octets de différence en WRAM aux jalons, 0 en VRAM/OAM/CGRAM,
écart WRAM maximal observé 583 octets sur f5000–f10000).

Les sondes différentielles utilisées pour dater tout cela sont
opt-in par variables d'environnement (`DEEPEEL_SNES_LINE_TRACE`,
`DEEPEEL_SNES_CPU_TRACE`, `DEEPEEL_SNES_WATCH_ADDR`,
`DEEPEEL_SNES_WIP_TRACE` côté cœur ; `DEEPEEL_REF_LINE_TRACE`,
`DEEPEEL_SNES_WIP_TRACE` côté harnais de référence) ; le suivi est
dans `output/watch/PLAN-CERTITUDES.fr.md`.

## Trame ~21k (1er déc) : upload SPC700, boucle `.apuloop` et DMA B→A

Le décrochage observé vers f21735–f22304 provenait d'un transfert audio
SPC700 (f21735–f21767) qui tournait ~10 % trop vite dans `m0boy` et
finissait 3 trames en avance (f21764 vs f21767), décalant ensuite la
transition de scène à f22304. L'analyse fine de cette boucle et du
passage sensible f5904–f5910 (fenêtre NMI désactivé de ~250 cycles) a
mis au jour plusieurs écarts exacts par rapport à Snes9x 1.43, tous
isolés dans le profil `snes9x` (sauf le `+2` de branchement SPC700 pris,
corrigé aussi côté matériel) :

- **Branchements SPC700 pris (`+2` cycles) et coût exact** (`snes_smp.c`) :
  `smp_run_ticks()` ignorait la valeur de retour de `smp_step()` (qui porte
  le `+2` de branchement pris, `IAPU.TwoCycles` dans `spc700.cpp`) et
  mutait `bill_acc` avant exécution à chaque tick d'attente.
- **Sémantique exacte de `.apuloop` et `APUShutdown()`** (`snes_smp.c`,
  `snes_cpu.c`, `snes.c`) : `APU_EXECUTE` tourne en tête d'instruction
  65816 dès que `credit >= 0` (`APU.Cycles <= CPU.Cycles`), sans revérifier
  `APUExecuting` avant la fin du rattrapage (`i386/cpuexec.S:98–127`) ;
  lorsque le 65816 n'est pas en `WAI`, `APUShutdown()` ne fait plus sauter
  `cpu.cycles` à `slice_end` ; en état gelé, le crédit accumule sur la
  scanline et est remis à `0` à `.hblank_end` juste avant les timers WIP
  (`sync_coprocessors(end)` avant `snes_smp_wip_line()`) ; `CBNE` (`$2E`,
  `$DE`) arme `APUShutdown()`.
- **Facturation 65816 Snes9x 1.43** (`snes_cpu.c`, `snes.c`) : ajout des
  immédiats 16 bits manquants `ADC #imm` (`$69`) et `SBC #imm` (`$E9`),
  `TRB` (`$14`/`$1C`, `+6`), `MVP`/`MVN` (`$44`/`$54`), SRAM `$6000–$7FFF`
  à `8` cycles, `S9xOpcode_NMI`/`IRQ` à `8` cycles/accès, parité `jp`
  dans `CPUShutdown` (`asmops.h:893`), et `HBlankStart = (256*1368)/340`.
- **DMA bulk multi-trames, DMA B→A gratuit et HDMA indirect** (`snes.c`,
  `snes_ppu.c`) : report du dépassement `cpu.cycles > frame_end` au
  changement de trame `FRAME_START` (corrigeant le clear WRAM de boot
  `$82:9F2C` de 253 scanlines et calant la sortie IPL à la scanline exacte
  `idx=1503, vc=193` ainsi que les timers WIP), suppression du prefetch
  matériel en `mdma_bulk`, DMA B→A gratuit en cycles (`dma.cpp:755–854`,
  qui évite 96 scanlines de retard à f21), et rechargement HDMA indirect à
  32 cycles (`dma.cpp:987`).

Résultat vérifié en DSY2 sur *Illusion of Gaia (USA)* / 859M :
- **f5904–f5910** : 0 octet de diff WRAM/VRAM/OAM/CGRAM à f5904, f5905,
  f5908, f5909 et f5910 (y compris le passage exact de la fenêtre NMI
  désactivé de f5910), timers WIP `$FD`/`$FE` identiques à l'unité près.
- **f18000–f22500** (4 501 trames consécutives) : **`max_vram = 0`,
  `max_oam = 0`, `max_cgram = 0`** sur toute la plage, `wram = 0` à
  f18000..f21735 et f21841..f22500 (`max_wram = 72` octets transitoires de
  pile pendant l'upload f21750, `a_noecho = 1` = uniquement `$00F3` DSP).

## Reprise des TAS d’Illusion of Gaia

Les exécutables vérifiés par le lanceur sont
`output/desync-references/lsnes-rr2-beta23/lsnes-bsnes.exe` et
`output/desync-references/bizhawk-2.5.2/EmuHawk.exe`. Le premier est livré
avec `sources.tar`. Le dépôt local de BizHawk contient le tag `2.5.2`
et les sources de Libsnes.

Dans bsnes, `SMP::port_read` et `SMP::port_write` exposent la sortie
du SPC700 en A-RAM, tandis que `CPU::port_write` écrit dans le verrou
d’entrée séparé. m0boy appliquait le miroir Snes9x également aux écritures
du S-CPU du profil natif. Le miroir reste désormais propre à Snes9x.
Avec le profil lsnes v085, les captures d’A-RAM concordent aux trames
1 à 6. Il reste `$F4` à la trame 7 (`2a` côté lsnes, `2b` côté m0boy).
Avant le correctif, `$F5` et `$F7` divergeaient dès la trame 4.
Les écarts WRAM d’un octet aux trames 2 et 3 restent à isoler.

BizHawk 6212M, profil Libsnes v087 aléatoire et capture à la ligne 225,
présente dès la trame 1 un écart de 23 octets WRAM à partir de `$7E:89B2`.
L’A-RAM, la VRAM, l’OAM et la CGRAM concordent sur cette première capture.
Les trois premières trames présentent chacune des octets déjà mis à
zéro côté m0boy dans la zone progressivement effacée par la ROM.
Les captures initiales sont dans `output/gaia-next-sync/`.

Les pilotes lsnes et BizHawk acceptent `--timing-trace` et écrivent le
même TSV que m0boy. Les numéros de trame suivent la frontière du
film, y compris pour les instructions exécutées entre cette frontière
et la ligne zéro. lsnes fournit le compteur horizontal du S-CPU
en ticks et les instructions du S-SMP. Pour ces dernières, la
position est celle du S-CPU au moment du callback. BizHawk expose les
instructions du S-CPU et sa position horizontale en points. Le pilote
convertit les points en ticks par multiplication par quatre. Cette
valeur est arrondie et ne tient pas compte des deux points longs en
fin de ligne. Ces pilotes ne fournissent ni opcode brut, ni crédit
SPC700, ni état des ports dans cette trace.

Le premier opcode de 4540M part après 186 ticks dans lsnes. Celui de
6212M part à environ 186 ticks dans le binaire BizHawk. Le chemin
`snes/cpu/cpu.cpp` de Libsnes v087 ajoute explicitement ce délai.
On le reprend dans les deux profils bsnes. La trace confirme que
m0boy facturait aussi les 40 ticks de rafraîchissement WRAM dès le
début de ligne. Le cœur natif place désormais ce coût vers H=536,
avec la granularité actuelle du planificateur. Cette pause est
documentée par les [mesures d’Anomie](https://wiki.superfamicom.org/timing).
Le profil Snes9x 1.43 garde sa propre horloge.

Le nouveau relevé 6212M concorde sur les cinq mémoires aux trames 1
et 2. Deux octets d’effacement WRAM divergent à la trame 3, puis les
premières différences hors effacement apparaissent en A-RAM à la
trame 7. Pour 4540M, il reste un octet WRAM aux trames 2 et 3 et deux
octets WRAM à la trame 8. Les 240 premiers octets d’A-RAM concordent
sur les huit trames contrôlées. Les deux traces montrent encore un
écart de quelques ticks à la sortie du premier long DMA.

Après correction de l’horloge vidéo native de m0boy, les sept
premières captures de 4540M concordent sur WRAM, VRAM, OAM, CGRAM et
les 240 premiers octets d’A-RAM. Le balayage conserve sa fraction
de tick et la ligne NTSC courte alterne avec le champ. La correction
écarte les différences d’effacement des trames 2 et 3.

Libsnes v087 fixe aussi son oscillateur audio à 24 607 104 Hz dans
`snes/config/config.cpp`. Le profil BizHawk utilise donc la même
fréquence SPC700 que le profil lsnes, soit 1 025 296 Hz. Avec ce
réglage, les 240 premiers octets d’A-RAM de 6212M concordent sur les
douze trames contrôlées. Il reste un octet WRAM d’effacement à la
trame 2 et un écart WRAM à partir de la trame 9.

`desync run --timing-trace --timing-watch 0xADRESSE` ajoute les accès
aux adresses demandées dans le TSV. L’option peut être répétée.
Le pilote lsnes utilise l’espace BUS du S-CPU. BizHawk fournit
l’instant des accès, mais son API Lua de cette version ne transmet
pas leur valeur. m0boy fournit les adresses de bus de la WRAM et
les adresses courtes des registres MMIO. Pour examiner les accès,
utiliser `desync timing --unit read --unit write --address 0xADRESSE --events`.

La différence de 4540M à la trame 8 apparaît entre la lecture de
`$82:8D92` et le stockage en WRAM de `$82:8D96`. m0boy a déjà
atteint le stockage à la ligne 241. Les traces montrent deux tours
supplémentaires de la boucle de réponse audio `$82:91F9–91FC`
côté lsnes, soit 104 ticks, avant ce stockage. Le décalage se
retrouve également dans la trace de 6212M.

Le cœur natif exécute désormais les 64 octets de l’IPL avec le
SPC700. Pour `MOVW dp,YA`, le relevé matériel de Kris Bleakley
(table 6d) confirme cinq cycles, dont une lecture avant les deux
écritures. Le chemin `op_stw_dp` de Libsnes v087 réalise la même
séquence. Le profil Snes9x 1.43 conserve ses timings historiques.
Sur 4540M, la dernière lecture de la boucle audio passe à H=376
contre H=374 dans lsnes, et la capture de la trame 8 concorde sur
les cinq zones mémoire contrôlées. L’écart WRAM suivant apparaît
à la trame 9. Pour 6212M, l’octet d’effacement à la trame 2 et
les écarts WRAM à partir de la trame 9 subsistent.

`desync timing --cost-summary --min-change 2` classe par adresse
les écarts de coût récurrents. Le rapport compare les intervalles
entre événements consécutifs appariés sur la même ligne, puis
affiche l’écart médian et le nombre d’observations. Sur 4540M,
il fait ressortir un surcoût de six ticks pour chaque décalage
de l’accumulateur dans la boucle à `$82:832E–8334`, et un manque
de six ticks pour les `INC` mémoire en 16 bits. Le tableau 4-1
de la [fiche WDC](https://www.mouser.com/datasheet/2/436/w65c816s-1062580.pdf#page=24)
et les séquences du CPU de Libsnes v087 confirment les deux coûts.

Après correction des deux familles d’instructions, 4540M concorde
sur les mémoires contrôlées jusqu’à la trame 11. À la trame 12,
l’écriture de `$76` à cheval sur la limite de capture explique
l’octet différent. Les instructions appariées des lignes 200 à
241 ont généralement le même temps sur les deux cœurs, à deux
ticks près. Dans les 2 000 premières trames échantillonnées tous
les 20 pas, VRAM, OAM et CGRAM concordent aux 101 points. Des
écarts ponctuels subsistent en WRAM et dans les 240 octets d’A-RAM
comparés. Sur 6212M, la première différence durable en WRAM a
disparu de l’échantillon des 60 premières trames. Les différences
ponctuelles en WRAM et en A-RAM restent à expliquer.

Pour lire une capture DSY2 pendant sa production, passer
`--in-progress` à `desync timeline`. La comparaison s’arrête au
dernier enregistrement complet disponible à l’ouverture du fichier.
Une comparaison finale sans cette option exige un fichier complet.

À la trame 161 de 4540M, la première différence récurrente en
pile provient d’une lecture de RDNMI à `$82:804D`. L’instruction
commence à H=1342 sur la ligne 224 dans lsnes et l’accumulateur
contient `$82` au branchement suivant, à H=8 sur la ligne 225.
m0boy commence l’instruction à H=1352 et la lecture est effectuée
dans la tranche de la ligne 224. L’accumulateur reste à `$02` et
la pile conserve un N différent au passage du NMI. Cette trace
isole une lecture MMIO à cheval sur le VBlank. La modélisation
des accès à l’intérieur d’une instruction reste à corriger.

m0boy échantillonne désormais `$4210` au cycle de lecture pour
`LDA` absolu et absolu long. À la trame 161, la lecture donne
`$82` comme dans lsnes et les trois écarts de pile associés
disparaissent. Le test du cœur couvre une lecture de chaque côté
de la transition de VBlank et vérifie l’acquittement. Les autres
modes d’adressage utilisent encore le chemin générique du bus.

La capture lsnes désactive la cadence temps réel avec
`set-speed turbo`. Les 60 premières trames de 4540M donnent un
DSY2 identique octet pour octet avec et sans cette commande.

`desync run --timing-trace --timing-watch-only --timing-watch 0xADRESSE`
capture les accès au bus sans tracer toutes les instructions. Le
mode est disponible pour lsnes, BizHawk et m0boy. Un TSV contenant
uniquement son en-tête indique qu’aucun accès observé n’a eu lieu
dans la fenêtre demandée.

Après le changement de RDNMI, la zone `$0A50–$0AB5` de 4540M
concorde aux 51 relevés de la trame 12 751 à la trame 13 001.
Avant ce changement, `$0A50` et `$0AB4` différaient à 13 001.
À 14 251, les trois mémoires vidéo concordent avec ce changement
alors que la capture précédente divergeait sur chacune. Huit
octets WRAM diffèrent encore à ce point, dont `$32BC` et `$32FE`.
Sur 6212M, la première comparaison longue avant ce changement
localise la divergence vidéo entre les trames 25 001 et 27 501.

## Bits d’open bus de `$4210–$4212` et verrou NMI (profils bsnes)

Dans bsnes (`cpu/mmio/mmio.cpp`), `$4210` renvoie les bits 6–4 du MDR,
`$4211` les bits 6–0 et `$4212` les bits 5–1. m0boy renvoyait zéro. À la
trame 86 de 4540M, un `LDA $4212` sur 16 bits lisait `$ffc0` côté m0boy et
`$ffc2` côté lsnes, car l’octet précédent sur le bus était l’opérande `$42`.
Les trois registres reprennent maintenant le MDR hors profil Snes9x, qui
garde sa lecture historique.

Le verrou NMI des profils bsnes ne dépend plus de `frames & 7` : bsnes
arme `nmi_transition` un seul pas d’interrogation après le front. Le profil
Snes9x garde son ancienne phase. Sur les 1 000 premières trames de 4540M,
les trames dont la WRAM diffère passent de 583 à 572. Sur les 600 premières
de 6212M, elles passent de 182 à 162. Les autres domaines sont inchangés.

Limites relevées sur ces captures. L’écart suivant de 4540M vient de la
pause de rafraîchissement DRAM, que lsnes place dans l’instruction qui
franchit `530 + 8 - dma_counter` (H exact, vérifié après chaque cycle de
bus). m0boy la place après l’instruction qui franchit 536 sur la grille de
six horloges, d’où une instruction d’écart selon la ligne. Faire varier ce
seuil de 530 à 538 ne change aucune des mesures : il faut modéliser les
cycles de bus à l’intérieur de l’instruction, ce que le planificateur par
instruction ne fait pas. Les captures complètes restent donc divergentes
(4540M : VRAM à 14 251, 6212M : entre 25 001 et 27 501) ; la synchronisation
à 100 % de ces deux films n’est pas atteinte.

## Yoshi's Island — film TASVideos 2751M (22 décembre 2026)

Le film `masterjunv3-yoshisisland-glitched.lsmv` (TASVideos **2751M**, jeu
213, 4 660 trames, `lsnes rr2-β21`, « game end glitch ») utilise la ROM USA
V1.0 (`Super Mario World 2 - Yoshi's Island (USA).sfc`, 2 097 152 octets, MD5
`CB472164C5A71CCD3739963390EC6A50`, SHA-1
`C807F2856F44FB84326FAC5B462340DCDD0471F8`, conservée hors dépôt dans
`/home/m/dev/m0boy/roms/snes/`). Elle est reconnue par l'API TASVideos comme
le jeu 213, version 1795 ; le manifeste LSMV la désigne par son indice
`Super Mario World 2 - Yoshi's Island (U) (M3) (V1.0) [!]` (SHA-256
`9b4957466798bbdb5b43a450bbb60b2591ae81d95b891430f62d53ca62e8bc7b`).

Le rejeu `deepeel desync run --compat lsnes-v085 --frames 4660` compare la
WRAM, la VRAM, l'A-RAM, l'OAM, la CGRAM et les registres du S-CPU à la
référence native bsnes v085. Sur les 4 660 trames, l'état de jeu reste aligné
et aucun écart mémoire ne persiste au-delà de la frontière de capture :

- **VRAM** : 14 trames divergentes, toutes sur un seul octet et une seule
  trame (`$D782`, `$9783`, `$D783`, `$EC85`, `$811B`, `$5FA3`, `$5FA6`). La
  trame suivante est identique. Les suites comme `$9783`/`$D783` (trames
  362–498) montrent la valeur du pas d'animation suivant, écrite par le
  transfert VRAM en cours au moment où la capture coupe la ligne 241.
- **A-RAM** : 20 trames divergentes, toutes sur une seule trame (23 adresses
  au total, `$F2`/`$F3`, page `$01xx` et tampons SPC). Les captures plein
  cadre `smp_regs` + `dsp_regs` + `aram` aux trames 79, 764 et 1 612 montrent
  un PC SPC voisin et un registre DSP en cours d'écriture (`$F2`, `$39`), puis
  une égalité stricte dès la trame suivante ; c'est la phase d'exécution du
  S-SMP/DSP au point de capture, pas une divergence d'état.
- **WRAM** : 312 trames divergentes. Les octets `$01EA` (262 trames) et
  `$01E9` (4 trames) appartiennent à la pile : la trace des écritures montre
  que ce sont les octets poussés par l'entrée NMI (`PC` bas et registre `P`).
  m0boy prend le NMI une instruction plus tôt que bsnes dans la boucle
  d'attente `$7E:DE32` (`TYA` avant `CLC` au lieu d'après) ; le gestionnaire
  réexécute de toute façon `CLC` avant de continuer, et ces octets de pile ne
  sont que des résidus écrasés plus tard. `$36` (45 trames) est le demi-octet
  haut d'un magasin 16 bits `STA $35` qui tombe sur la fin de la ligne 240 ;
  sur les trames où la ligne 240 est courte (1 360 horloges), bsnes suspend
  l'instruction au tick de la ligne 241 alors que m0boy s'arrête à une
  frontière d'instruction : la valeur est celle de la trame précédente dans
  la référence et de la trame courante dans m0boy, puis les deux concordent à
  la trame suivante (trace `--timing-trace` des trames 3 408–3 416). Les
  cinq autres octets WRAM divergent sur une seule trame (trames 2, 70, 502,
  3 331, 4 659).
- **OAM, CGRAM** : aucune divergence. **`scpu_regs`** : uniquement l'état du
  S-CPU au point de capture (octet bas du PC, parfois `P`, `A`, `X`, `S` ou
  `DBR`), cohérent avec un arrêt au milieu d'une instruction ou sur
  l'instruction voisine.

Ces observations sont celles de l'outil, pas des mesures de matériel.

**Après la réécriture du S-DSP** (23 décembre 2026, mêmes 4 660 trames) : WRAM,
VRAM, OAM, CGRAM et registres S-CPU, S-SMP et S-DSP identiques à l'ancienne
version à chaque trame. L'A-RAM en diffère sur trois trames isolées (727,
2 164, 2 173 ; 10 octets du tampon d'écho). Face à bsnes, 22 trames d'A-RAM
divergent au lieu de 20 (1 601 et 1 916 en plus), chacune sur une seule trame.
Cause probable, non prouvée : l'écho est maintenant annulé avec le reste du
DSP quand une instruction du S-SMP est rejouée à la frontière de capture.

Les écarts réels corrigés pour atteindre ce résultat :

- le modèle DSP suivait le SPC_DSP de blargg phase par phase (32 phases par
  échantillon). Il a été **réécrit le 23 décembre 2026** d'après fullsnes,
  avec le même découpage du temps ;
- le S-SMP rejoue une instruction après un yield de port ($F4-$F7) : l'état
  DSP est maintenant restauré avant ce rejeu, et les ticks DSP des cycles
  déjà rejoués ne sont plus doublement comptés (c'était la cause du décalage
  d'écho et des sorties de voix dès la trame 710) ;
- les verrous internes de bus du PPU (`ppu1_mdr`, `ppu2_mdr`) sont modélisés
  pour `$2138-$213D`, `$213E` et `$213F` (lectures `$213C/$213D` de Yoshi) ;
- le cycle interne de `LDA (dp),Y` (`$B1`) précède la lecture effective et,
  pour le code exécuté depuis l'open bus à la fin du film, les compteurs de
  cycles 65C816 de `ADC`/`SBC` en mode décimal et des modes indirects
  relatifs à la pile (`(d,S),Y`) suivent bsnes v085 (pas de cycle décimal
  supplémentaire, pas de pénalité de franchissement de page ajoutée en plus
  des `op_io` fixes) ;
- le recompacteur 65C816 et `snes_gen.h` appliquent les mêmes formules, ce que
  vérifie `snes_recompilation_total`.

La ROM Europe disponible localement n'est toujours pas celle du film ; les
mesures Europe existantes (introduction, premier niveau, comparaison visuelle
à Snes9x) restent dans [MATERIEL.fr.md](MATERIEL.fr.md).

## Profil BizHawk 2.5.2 Libsnes

L'outil de désynchronisation propose un profil SNES BizHawk 2.5.2
Libsnes avec RAM initiale aléatoire et repère VBlank à la ligne 225.
Voir [le rejeu SNES](../../DESYNC.fr.md#pilote-externe-et-rejeu-snes).
