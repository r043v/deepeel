# Synchronisation SNES / Star Ocean (Snes9x 1.43 improvement7)

Contexte de reprise pour le travail de synchronisation SNES de deepeel/m0boy.
Ce document consigne l'état observé, les correctifs déjà appliqués et les
points ouverts ; il ne remplace pas `docs/SNES9X-143.fr.md`, qui décrit le
profil de compatibilité Snes9x.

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
