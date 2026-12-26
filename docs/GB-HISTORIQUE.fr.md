# deepeel : journal des versions et campagnes

Suite de `docs/GB.fr.md` (découpé le 2026-12-03, D4) : une section par version ou campagne, de 0.29.0 à aujourd’hui. Les chiffres sont des observations de l’outil, pas des mesures de matériel. Les nouvelles notes de version s’ajoutent ici.

## Saturn : campagne avec attract, sessions aléatoires et images en haute résolution (26 décembre 2026)

- Fenêtre : la mémoire d'affichage partagée et son lecteur acceptent toute image rendue par une machine (704 × 512).
  Au-delà de 512 points, les tuiles Saturn étaient illisibles et affichaient 0 image/s.
- Avant la première construction native : les films, l'attract et deux sessions aléatoires parties du démarrage (avec
  Start), sans fourches. La construction attend 1 000 trames d'attract puis 60 s sans rien de nouveau, tous confondus.
- Lire pour la première fois un secteur de flux (vidéo, son), absent de la carte de la ROM, compte comme un progrès.
- Manette Saturn : Start et les boutons d'un film ont leurs propres bits ; plusieurs éclaireurs, reconstruits quand la
  couverture a assez grandi ; la limite de mémoire d'un enfant est triplée sur Saturn.

## GBA — natif temporaire (26 décembre 2026)

Sous Linux, `gba explore` journalise sur stderr les modules temporaires,
les pas natifs et les replis par machine. Voir le [jalon 51](platform/gp32/ARMv4T.fr.md#jalon-51--natif-temporaire-gba).

- 26 décembre 2026, [jalon 52](platform/gp32/ARMv4T.fr.md#jalon-52--branches-natives-et-cache-par-machine) : les branches ARM et Thumb
  passent au natif ; la ligne `gba native:` compte aussi les remplissages du pipeline (`refills=`). Les rapports et la fenêtre ne changent pas.

## desync dans l'arbre de deepeel (24 décembre 2026)

- libdsy4, libdesync et l'outil autonome sont dans `desync/`, avec leur historique (`git subtree`) : cloner deepeel suffit
  de nouveau à le compiler. Le dossier reste autonome et pourra redevenir un dépôt ; `-DDESYNC_DIR=` choisit un autre arbre.

## Les capteurs GBA d'un film BizHawk ne sont plus des touches (0.614.6, 24 décembre 2026)

- La première ligne d'entrée d'un `.bk2` décide des colonnes analogiques : un nombre suivi d'une virgule en est une, quel
  que soit son nom. Les colonnes d'inclinaison et de lumière de la GBA passaient pour des boutons : la fenêtre
  comparative tenait les mêmes touches du début à la fin, des deux côtés, et le jeu restait sur le titre.
- Un film d'au moins 600 trames dont les touches ne changent jamais est refusé (« unknown column layout »).

## Films GBA de BizHawk 2 : Minish Cap rejoué en entier (0.614.5, 24 décembre 2026)

- Le film 6214M se rejoue du démarrage à la fin du jeu, 286 443 trames, sans décalage avec le mGBA de BizHawk 2.9.1. Le
  profil `BizHawk 2` choisit la prélecture créditée et la durée de l'EEPROM ; `--bios` donne l'intro au film.
- La dernière cause d'écart était dans m0boy : un DMA de 2,23 trames faisait disparaître une fin de trame, donc une entrée
  du film. `desync screens` nomme désormais ces trames.
- `tools/gba_dsy.c` : `--save-state N PRÉFIXE` et `--load-state FICHIER` pour rouvrir le film loin du début.

## Les longues sessions se voient avancer (0.614.3, 24 décembre 2026)

- Les pas des sessions « attract » et des films ont leur propre budget. La ligne de progression ne les comptait pas :
  pendant les dernières minutes, elle répétait le même nombre et la commande semblait figée (GP32, Her Knights). Elle
  affiche maintenant `session steps` à part, et la vitesse compte les deux.

## Instantanés GBA et GP32 autonomes, code en RAM gardé par la campagne (0.614.2, 24 décembre 2026)

- Les instantanés rapides de ces deux machines ne contenaient que des numéros de pages, valables dans le seul processus
  qui les avait écrits. Repris par un autre, ils donnaient une mémoire vide. Ils portent maintenant leurs pages (et les
  morceaux modifiés de la carte SMC). Les instantanés antérieurs sont à refaire.
- `--from-state` avec un fichier illisible arrête la commande. Elle continuait depuis le démarrage.
- GBA : `--ram-profile FICHIER` écrit les instructions exécutées en RAM et relit celles d'une passe précédente. La campagne
  fusionne ces listes entre ses passes (`coverage.ram`) et les reporte dans la carte finale, lue par `m0recomp --coverage`.

## Campagne GBA : films trouvés, disque plein annoncé (0.614.1, 24 décembre 2026)

- Le profil GBA ne déclarait pas son système TASVideos : la campagne ne rejouait aucun film, sans le dire. Elle rejoue
  maintenant ceux de la ROM, films VBA-rr compris. L'exclusion de VBA-rr devient une donnée du profil
  (`skip_emulator`) et ne concerne plus que la Game Boy.
- Sous 4 Gio libres sur le disque de sortie, la campagne ne lance rien. Elle l'écrit désormais dans son journal.
- La machine GP32 suit le nouveau décompte des cycles de m0boy : ceux en attente se déduisent de `idle_budget`.

## Game Boy Advance : films TAS et images multiboot (0.614.0, 24 décembre 2026)

`deepeel gba explore jeu.gba --tas FILM` lit les VBM de VBA-rr (deux octets par trame, manette 1) et les BK2 de BizHawk.
Un VBM qui part d'une sauvegarde ou d'un instantané est refusé. Pour un film de VBA, l'écriture EEPROM est instantanée
comme dans cet émulateur (`GBA_EEPROM_CYCLES=0`, table `emuprofile`). Observé : A Link to the Past 2139M (VBA-RR v24)
suit le film environ 8 600 trames, puis un chargement plus court ici décale la suite.
Une image multiboot s'explore depuis l'EWRAM (`base 02000000` dans la carte de code), et une copie dont la source est
déjà en RAM reste rattachée à ses octets d'origine. Test : `core_gba`, fixture `fix_gba_multiboot`.
`tools/gba_dsy.c` (cible `gba_dsy`) écrit la machine GBA de m0boy en DSY4.

## desync devient un projet à part (0.613.0, 23 décembre 2026)

Le format DSY4 (`libdsy4`), les comparateurs (`libdesync`), leurs décodeurs et l'outil `desync` sont sortis de deepeel, qui
les lie depuis `../desync` (`-DDESYNC_DIR=`). Les commandes `deepeel desync …` ne changent pas ; `lr_dsy` et `lr_play` sont
compilés par desync. Les bibliothèques ne connaissent aucune machine : le propre d'une plateforme passe par un décodeur enregistré.

## Saturn : éclaireur natif dans la campagne (24 décembre 2026)

La campagne Saturn construit, avec le seul compilateur, une version du jeu sans fenêtre, son, Vulkan ni HD, et la lance
dans une case comme les éclaireurs GB et NES. La première est construite dès que le statique a trouvé du code ; si elle
ne trouve plus rien, la suivante attend que la couverture plafonne. Chaque bloc exécuté pour la première fois remonte par
le tube avec la mémoire qui l'entoure : deepeel retrouve son origine dans les fichiers du disque et marque la plage
(`# rom X+N`). Les états envoyés servent de points de départ à l'explorateur (`--from-state` les lit aussi).
`DEEPEEL_SAT_NATIVE` et `tools/saturn_native.py` sont retirés. Essai de 20 s par disque, depuis le démarrage, sur six
disques libres ou du commerce : 4 à 10 états, 17 à 78 Ko de blocs exécutés dont plus de 99 % retrouvés sur le disque.
Ce sont des observations de l'outil ; le gain sur la couverture d'une campagne entière n'a pas été mesuré.

## Saturn : fichiers du CD typés par leur usage (0.612.2, 24 décembre 2026)

`--disc-uses FICHIER` lit ce qu'un film a montré des fichiers du CD en mémoire (relevé `SATURN_FILE_USES` du lecteur
m0boy) et type ceux dont le format n'est pas connu. NiGHTS : 35 des 89 PRS inconnus sont des images, 26 des données de
travail, 28 n'ont pas été vus. Détail : `docs/platform/saturn/COUVERTURE.fr.md`.

## Saturn : chargement des états par différences (24 décembre 2026)

Le noyau charge et tasse les états en attente en ne traitant que les pages écrites (`DpMachine.load_over`,
`written_over`). NiGHTS, un job, 6 millions de pas : 24,3 s contre 36,1 s, sorties identiques. Les autres machines ne
changent pas. Détail : `docs/platform/saturn/COUVERTURE.fr.md`.

## Game Boy Advance (0.612.0, 23 décembre 2026)

`deepeel gba explore jeu.gba` passe par le noyau commun : `DpMachine` sur le runtime GBA de m0boy, même jeu
d'instructions ARMv4T que la GP32 (code commun dans `src/mach/arm_common.c`), BIOS en C ou `--bios FICHIER`. Le code
copié en IWRAM ou en EWRAM est rattaché à ses octets de cartouche. `--code` écrit la carte lue par `m0recomp`.
Tests : `core_gba`, `gba_regs_parity`, et la GBA dans `core_outputs`. Une image multiboot n'est pas encore acceptée.

## Frontière compressée par défaut (0.611.1, 23 décembre 2026)

`frontier.bin` est écrit en LZ4 ; `--frontier-raw` garde l'ancien format, toujours relu, et `--frontier-lz4` reste
accepté. Sur la fixture `fix_irq.gb` arrêtée à 20 000 pas : 16,5 Mo contre 2,1 Go, exploration et sauvegarde en 3,7 s
contre plus de 85 s sur le disque de travail. `frontier_kernel` échouait par dépassement du temps, il passe.
`sh2_timing` attendait un coût fixe des multiplications, remplacé depuis par l'occupation simulée du multiplieur : test et
`docs/platform/saturn/cpu/SH2.md` mis à jour. Le refus d'un état de film BizHawk affiche maintenant son vrai code d'erreur.

## GP32 — exécution ARMv4T (23 décembre 2026)

L’exploration GP32 exécute désormais les instructions ARM et Thumb avec
le nouveau cœur partagé de m0boy. La MMU et les caches restent propres à la GP32.

## GP32 — analyse ARM 32 bits (23 décembre 2026)

Les branches et les appels indirects utilisent le décodeur ARMv4T commun.
Une paire MOV LR, PC suivie d’un transfert ne forme un appel que si les
deux conditions concordent. Les encodages ARMv5 de BLX sont écartés.
La propagation des constantes suit aussi les décalages par registre et les
opérations logiques et multiplications Thumb à opérandes connus.

## GP32 — analyse Thumb ARMv4T (23 décembre 2026)

L’analyse de flux utilise le décodeur commun de m0boy. Elle écarte désormais
les 112 variantes de BX dont les trois bits bas ne sont pas tous nuls.

## Données classées par type (0.611.0, 23 décembre 2026)

Les octets de données sont classés d'après l'endroit où ils arrivent : graphismes, sprites, palettes, musique,
échantillons, son, texte, tables, sauvegarde. Le bilan est dans le rapport (« data by type »), les JSON, les classes
de la carte et la colonne `dest` du fichier de preuves. La provenance traverse la RAM et les décompresseurs ; ce qui
est calculé ne remplace jamais une copie prouvée. Mécanisme et limites : `docs/COUVERTURE.fr.md`.

Le crochet `port_dest` type aussi les puces placées derrière des ports (Sega 8 bits, MSX, WonderSwan, DOS). Tables
corrigées au passage : la PC Engine prenait des écritures en RAM pour du son et ignorait `$0002/$0003`.

Observations de l'outil, 6 millions de pas, 1 ouvrier (Saturn : 60 s, 4 ouvriers), part des données lues ou copiées :

| Jeu | Graphismes | Palettes | Musique, échantillons, son | Non typé |
|---|---:|---:|---:|---:|
| DuckTales (NES) | 10,1 % | 0,1 % | 0,0 % | 89,1 % |
| Alex Kidd (SMS) | 15,4 % | 0,1 % | 0,1 % | 83,5 % |
| Baku Baku Animal (GG) | 48,9 % | 0,0 % | 0,0 % | 49,8 % |
| Bonk III (PCE) | 6,2 % | 2,0 % | 1,7 % | 89,8 % |
| Sonic 1 (MD) | 3,2 % | 0,5 % | 90,0 % | 6,3 % |
| Samurai Shodown! (NGP) | 16,2 % | 0,6 % | 15,1 % | 68,2 % |
| NiGHTS (Saturn) | 36,9 % | 0,0 % | 1,0 % | 62,1 % |

« Non typé » : aucune destination observée (tables de jeu, niveaux, données lues seulement par un chemin forcé).
Coût mesuré : 0 à 19 % de temps processeur selon le jeu, exécution trouvée identique (Sonic 1, Illusion of Gaia).

## Saturn — éclaireurs natifs (23 décembre 2026)

`--scouts DOSSIER` fait partir l'exploration des états enregistrés par le jeu recompilé. NiGHTS en 60 s : 90 319 octets
exécutés contre 29 978. Dans une exécution bornée, une file de gros états pleine reporte les fourches et les compte au
lieu d'écrire sur disque. Détail et réserves : `docs/platform/saturn/COUVERTURE.fr.md`.

## Saturn — fichiers du disque dans la couverture, son des bruitages (23 décembre 2026)

`deepeel saturn explore` lit le système de fichiers du CD : formats reconnus et marqués, flux (vidéo, son) hors de
l'espace ROM, bilan par type et liste complète avec `--disc-files FICHIER`. Les racines statiques SH-2 ne sont
cherchées que dans l'image chargée. Côté m0boy : durées d'enveloppe SCSP de Sega et horloge 28,6 MHz en BIOS HLE.
Détail : `docs/platform/saturn/COUVERTURE.fr.md` et `MATERIEL.fr.md`.

## Saturn — couverture : copies d'état incrémentales, sessions et coupe exacte (23 décembre 2026)

L'exploration Saturn sans option passe de 862 à 29 850 octets naturels en 60 s sur NiGHTS (8 jobs), et de 16 à
212 registres touchés. Session d'attente active par défaut, budget de 200 millions de pas, état exact étendu au
SH-2 esclave, au 68000, aux DMA et au DSP du SCU, clés de coupe propres à chaque session. Les instantanés ne
copient que les pages écrites et la file garde des différences de pages (états d'au moins 1 Mio, toutes
plateformes). Détail : `docs/platform/saturn/COUVERTURE.fr.md`.

## SNES — puces de cartouche, DSY4 intégral et recompilation 65C816 totale (22 décembre 2026, 0.610.0)

Le runtime m0boy ajoute SPC7110 + Epson RTC-4513, OBC-1, S-RTC, Cx4, DSP-2,
DSP-3, DSP-4 et SETA ST010/ST011 (auto-détectés dans `snes_init`, tests
synthétiques seulement). Le Cx4 et les puces NEC sont émulés comme processeurs ;
les puces NEC exigent leur firmware, fourni par l'utilisateur. Le ST018 reste
détecté sans être émulé. Le
pont deepeel expose les domaines DSY4 de tout l'état runtime et de chaque puce
attachée (`scpu_state`…`mapper_state`, `spc7110`, `spc7110_ram`, `epsonrtc`,
`cx4`, `obc1`, `upd`, `upd_ram`, `srtc`, `sa1_cpu_state`), les
registres/fenêtres de ces puces, et les observations `snes_sinks`
correspondantes ; `snes_machine_dsy4` vérifie la carte.

Le recompacteur 65C816 couvre les 256 opcodes sous K/DBR/D/M-X-E : `EF`/`FF`
(SBC long/long,X) ajoutés, lecture des profils `(PC, contexte)` sans
collision, `WDM` lit son octet réservé dans l'interpréteur et `JSR abs` laisse
le même MDR après ses écritures de pile. Le nouveau test
`snes_recompilation_total` exécute 2 048 cas opcode/contexte en natif et en
interpréteur (état, cycles, mémoire, MDR) sans écart.

Le film TASVideos 2751M de Yoshi's Island est rejoué sur sa ROM USA V1.0 (MD5
`CB472164C5A71CCD3739963390EC6A50`, hors dépôt) sur 4 660 trames : les
mémoires de jeu concordent avec bsnes v085, les seuls écarts étant des
transitoires d'une trame à la frontière de capture ligne 241 (VRAM 14 trames,
A-RAM 20 trames, WRAM `$36` et quelques octets uniques) et des résidus de pile
NMI (`$01EA`/`$01E9`) lorsque le NMI tombe une instruction plus tôt que dans
la référence. Le modèle DSP reprend le SPC_DSP de blargg (32 phases cadencées
par cycle SPC, tick avant `$F3`, KON/KOFF, ADSR/GAIN, BRR, gaussienne, bruit,
écho), le rejeu après yield du S-SMP restaure l'état DSP sans double tick, le
PPU modélise `ppu1_mdr`/`ppu2_mdr` (`$2138-$213F`), et les cycles 65C816 de
`ADC`/`SBC` décimaux et des modes `(d,S),Y` suivent bsnes dans l'interpréteur
comme dans le recompacteur (le code open-bus de fin de film divergeait sur ces
cycles). Détail et preuves des écarts de frontière dans
`docs/platform/snes/SYNC.fr.md` et `docs/platform/snes/MAPPERS.fr.md`.

## SNES — Star Ocean : synchronisation du film fuzi2 (21 décembre 2026, 0.609.0)

Le 65C816 lisait le pointeur de `JMP (abs)` ($6C) et `JMP [abs]` ($DC)
dans le banc programme au lieu du banc 0 ; `JMP (abs,X)` ($7C) reste dans
le banc programme. Star Ocean aiguille avec `JMP ($001E)` vers une table
en WRAM, ce qui faisait partir le candidat sur un pointeur ROM à la trame
2 889 et le laissait sur un écran noir. Corrigé dans l'interpréteur et le
recompilateur (`m0boy`), avec `cpu_indirect_bank_test`.

Le profil Snes9x 1.43 de Star Ocean reprend aussi `IAPU.OneCycle = 15`,
le mapping `AlphaROMMap` des banques $40-$7D et le MMC S-DD1 des fenêtres
$C0-$FF. Le harnais de référence charge le pack pré-décompressé
`SDD1GFX.IDX/DAT` placé à côté de la ROM (ou `DEEPEEL_SDD1_PACK_DIR`) au
lieu du chemin à la volée de Snes9x 1.43, qui rend des tuiles corrompues.

Rejeu du film `fuzi2-starocean.smv` (TASVideos 493M, Snes9x 1.43
improvement7) : les traces d'instructions S-CPU coïncident avec la référence
aux trames 2 888–2 890, 5 000 et 11 280–11 281 ; l'écran en jeu de la
trame 11 280 est identique au pixel près (0 pixel divergent au seuil 16/255
après conversion RGB565), et la partie est jouée jusqu'aux appuis suivant
la trame 11 271.

La synchronisation complète a ensuite corrigé les délais NMI/IRQ, la phase
APU après les DMA multi-lignes, les écritures APU et le rendu PPU (Mode 7
profil Snes9x, color math sur backdrop en mode couleur fixe sans bit half).
Le harnais de référence capture l'image après le flush complet de la trame
(`S9xDeinitUpdate`), et non plus au hook de film une ligne trop tôt. Le
watch visible du film entier se termine sur `TAS movie played to its end
(407606 frames)` sans divergence d'écran (seuil 5 %) ; le détail et les
vérifications mémoire ciblées sont dans `docs/platform/snes/SYNC.fr.md`.

## Saturn — Clockwork Knight, défilement des décors pendant les boss (21 décembre 2026)

Le rendu logiciel et Vulkan de m0boy conserve désormais les huit bits
fractionnaires de SCX et SCY des plans NBG0 et NBG1 jusqu’après le calcul
du zoom, même sans table de défilement par ligne. Saturnus fait cette
addition dans `CurXScrollIF` et `CurYScrollIF` (`vdp2_render.cpp`).
Le test `saturn_vulkan` vérifie le passage au pixel suivant sur chaque axe
avec une origine et un incrément d’un demi-pixel.

Clockwork Knight USA (3S), TASVideos 4236M, reprises courtes des états du
watch. Après découpe des huit lignes de marge en haut et en bas de l’image
Saturnus, le rendu Vulkan corrigé reproduit exactement les images de référence
8 382, 18 089, 27 201, 28 019, 28 163 et 39 143 aux mêmes positions de rejeu.
À 27 201, il faut reproduire le relâchement de A pendant la reprise.
Pour 7 863, 17 841 et 30 151, l’image identique est respectivement deux,
une et une trames plus loin que celle retenue par le watch initial.
Le décalage temporel reste distinct du défaut de rendu. À 44 401, le
correctif ne change pas l’image. Ces observations ne valident pas la
synchronisation du film entier.

## Saturn — HLE : calibration du boot complet sur DSY réelles longues (21 décembre 2026, 0.608.0, complément)

- Captures DSY4 longues du BIOS réel US 1.00a sur NiGHTS :
  - sans RTC, 1500 trames : noir 1–92 (`TVMD=0000`, 68–80/83+ allumé),
    apparition 93–122, puis boucle d'animation de période 96 trames
    (2 trames/image, 59 images uniques) jusqu'à 1500 sans passage IP ;
  - avec `DEEPEEL_SAT_RTC=1994-01-01T00:00:00,0`, 800 trames : TVMD éteint
    1–104, allumé dès 105, image croissante 109→348, plein 348–558,
    extinction 559–560, séquence 561–688, extinction 689–691, `TVMD=8101`
    à 692 puis `0101` à 709.
- Profil HLE recalé : 104 trames sombres (`TVMD=0000`), 456 trames d'intro
  générée, 128 trames d'écran de sécurité, passation trame 688 (proche de
  l'extinction réelle 689 et du mode 8101 à 692) ; les visuels demeurent
  synthétiques, sans parité pixel DSY. Tests `saturn_hle_services` mis à jour
  sur ces bornes.
- Format public de carte d'aire sonore implémenté : unités 8 octets
  (ID/type/numéro, adresse 20 bits, marque L bit7, taille 20 bits), fins
  `0xFF`, sélection P1 de `$08` via `$B153`, copie CRNT `$500` et résolution
  des banques de séquence `type1/P2` dans `$A000..$AFFF` ; test de
  multi-cartes/absente/banque mappée. Le flux de séquence interne et le DSP/mixer
  matériel complets restent non décodés (limites documentées dans HLE.md).
- Décodage du flux de séquence public ST-066 : banque (compte + offsets
  32 bits), en-tête de chanson, piste régulière avec Note On (bits
  d'omission, gate/step étendus), Rest, Loop Start, End, pression/programme/
  pitch bend/contrôles et extensions ; notes/vélocités pilotent la synthèse
  (test banque synthétique `$18000`, notes 72→84). Reserve/Reference et le
  format SCSPBIN des banques de tonalité restent limités/documentés.
- Format public SCSPBIN des banques de tonalité décodé (tableau d'offsets,
  mixers 18 octets, voix et couches de 32 octets : base note, fine tune signé,
  registres SCSP) et branché sur la synthèse : mixer send/pan et base
  note/fine tune modifient le slot SCSP ; test banque SCSPBIN `$10000`
  (base 65/-4, mixer 0x8f) validant pitch et registre send/pan.
- Complément même version : ST-066 Reserve `82` et Reference `83` décodés
  (statut répété sans octet de tête, groupe rejoué avec compteur d'événements)
  et testés (banque `$18000` : pitch bend + Reserve, notes 72/84/60 puis
  Reference de la note 60, pitch `0x0340`→`0x0120`→`0x0160`→`0x0160`).
  Structure SCSPBIN publique complète décodée : table d'offsets, mixers de
  18 octets EFSDL/EFPAN sélectionnés par `87`, VL 10 octets, PEG 10 octets,
  PLFO 4 octets, voix (bend/porta/couches/biais signé), couches 32 octets
  (23 registres SCSP, GN, numéros VL/PEG/PLFO) et données d'onde ; le
  niveau/pan direct `$16`, la conversion VL de vélocité et la route mixer `$17`
  pilotent le slot synthétique (test banque `$10000` à deux mixers : pitch
  `0x0364`→`0x0144`, send/pan `0x6f`, route `0x6e`→`0x51`).
- Campagnes DSY étendues (HLE `us-1.00a`, 30 trames, rc 0) sur les jeux
  réels disponibles : `jackycar.iso`, `bestentry/trck2.iso`, `240pSuite.iso`,
  `sonicbosstechdemo/game.iso`, `sweeper/game.iso`, `telocation/game.iso`,
  `utenyaa/build.iso` (captures 123–366 Ko) ; et les 7 profils sur
  `jackycar.iso` (30 trames, rc 0, 123 380–123 383 octets). Aucun film TAS
  Saturn local : parité TAS restant à fournir.
- Revalidation après ce lot : `jackycar.iso` et `bestentry/trck2.iso`
  (30 trames, rc 0) identiques octet pour octet aux captures précédentes
  (123 383 et 366 218 octets) ; `240pSuite.iso` 30 trames rc 0 (312 357 o).
- Complément même version : taux EG à index 6 bits (`base KRS/octave/FNS +
  2×R`, borne 0..63, KRS=15 off) et pas fractionnaire Q12 (index62 =
  128/1024 d'atténuation/échantillon, ÷2 tous les 4 index) ; interpolation
  linéaire PCM 8/16 bits et phase FM fractionnaire. Tests ajoutés :
  AR=1/KRS=15 → 1022+4080/4096 après un échantillon ; FNS=512 pas 1,5 →
  rampe `$0000,$1000,$2000` donne `$1800`. La comparaison des captures DSY
  réelles du boot reste défavorable (pixels générés différents, sans
  assets BIOS en clean-room).
- Complément même version : LFO matériel SCSP par slot dans
  `saturn_scsp_sound.c` (LFORE/LFOF/PLFOWS/PLFOS/ALFOWS/ALFOS, fréquences
  publiques ST-077 4.21, formes 4.22/4.23 et sensibilités 4.24 : ALFO
  jusqu'à 24 dB d'atténuation EG, PLFO ±7..494 cents sur le pas de phase).
  Tests `saturn_scsp_sound` : ALFO carré+ALFOS7 → sortie `$0410`, LFORE
  remet la phase à 0 → `$4000`, PLFO carré+PLFOS7 → pas de phase 1359 puis
  685.
- Source sonore SCSP (`saturn_scsp_sound.c`) : EG ADSR 10 bits à 4 états
  (attaque AR/EGHOLD, décroissance 1 vers DL avec D1R, décroissance 2 D2R=0
  maintien, release RR sur KEY_OFF, KRS), TL selon la table publique ST-077
  4.18 (bit4=1/2), SDIR, KEY_ON/OFF via KYONEX/KYONB ; sources PCM 8/16 bits
  (SBCTL, LPCTL boucles off/normal/reverse/alternate), bruit LFSR 16 bits,
  zéro interne/silence ; FM par SOUS deux générations, MDXSL/MDYSL
  (dernière `1C..3B`, précédente sinon), moyenne (XD+YD)/2 et MDL
  (0..4 nul, 5 = décalage 32 mots). Tests `saturn_scsp_sound` : ADSR/TL/
  EGHOLD, FM `MDL=4` → `$0200` contre `MDL=5` X/Y mixte → `$0A00`, bruit et
  zéro. Pilote HLE : AR=31/RR=31/KRS=15/SDIR=0/TL=0 (EG actif). Suite
  Saturn **28/28** ; revalidation DSY `jackycar.iso`/`trck2.iso` : domaines
  identiques (desync identical over 30 frame(s)), hash d'état changé.
- Complément même version : DSP SCSP 128 pas émulé (`saturn_scsp_dsp.c`) —
  MPRO/COEF/MADRS, ring buffer RBP/RBL avec wrap/DEC, lecture pipelinisée,
  conversion linéaire/float 16 bits, TEMP/MEMS/MIXS/EFREG/EXTS, accumulateur
  26 bits, décalages ; mixer matériel complet (DISDL/DIPAN direct par slot
  `$16`, ISEL/IMXL vers MIXS, EFREG0..15 via slots 0..15 `$17`, EXTS0/1 via
  slots 16/17, MVOL). Tests `saturn_scsp_dsp` (passage slot8→DSP→EFREG8,
  EFSDL/EFPAN/IMXL, ring wrap `$2005`/RBP=1→`$200A`, MWT `$1232`, pack/unpack
  `$200000`↔`$0800`). L'onde SCSPBIN (SA/LSA/LEA) et les tables PEG/PLFO
  non nulles modulent désormais la synthèse HLE (approximation PEG/PLFO
  testée par changement/restauration ; onde banque `$10000` à `$10100`).
  Suite Saturn **27/27**. Revalidation DSY `jackycar.iso`/`trck2.iso` :
  domaines identiques (desync identical over 30 frame(s)), hash d'état changé.

## Saturn — HLE : synthèse sonore étendue et campagnes DSY (21 décembre 2026, 0.608.0)

- Synthèse sonore interne étendue : 8 tables d'ondes générées, boîtes aux
  lettres banque/song/priorité (`01`), pan (`0E`), effet (`83`), mélangeur
  (`87`), trim (`88`) et volume (`05`) ; pitch/table par voix, panoramique
  stéréo et inversion mélangeur, tests callback couvrant ces contrôles.
- Complément même version : table de banques de séquences générée (`$C000`,
  16 banques × 16 chansons × 4 pas) avec avancement de note toutes les
  400 k cycles, et effet de délai simple (bit 3 de `83`, tampon 1024
  échantillons) appliqué au mixage SCSP ; tests de progression de banque et
  de queue d'écho après arrêt ajoutés.
- Validation 0.607.0 confirmée : `deepeel saturn explore --bios-hle us-1.00a
  --hle-boot full` (30 M pas, fixture) OK et capture DSY NiGHTS réelle
  `/tmp/nights_hle.dsy` (60 trames, 579 014 octets) produite.

## Saturn — HLE : confrontation boot généré / DSY réel et campagnes bornées (21 décembre 2026, 0.608.0, complément)

- Captures DSY4 du BIOS réel US 1.00a contre le HLE `--hle-boot full` :
  sur la fixture 73 trames, le réel garde `TVMD=0000` et une image noire aux
  trames 1–69 puis `TVMD=8000` à la trame 70 (image noire jusqu'à 73), alors
  que le HLE affiche son écran généré (`TVMD=8000`, 71 680 pixels non noirs)
  dès la trame 1 et passe à l'écran de sécurité à la trame 60 ; sur NiGHTS
  60 trames, le réel reste noir/`TVMD=0000`, le HLE est coloré et défile.
  Écart visuel et de chronologie consigné dans `docs/platform/saturn/HLE.md`.
- Campagnes DSY : NiGHTS 60 trames direct (`580 277` octets) et full intro
  (`511 009` octets) rc 0 ; les 7 profils en `--hle-boot full` 3 trames sur
  la fixture rc 0 (`24 800–24 804` octets chacun). L'IP synthétique de la
  fixture s'arrête à la trame 4 en mode direct, donc les campagnes DSY
  complètes sur jeux réels restent à faire.

## Saturn — HLE : synthèse sonore interne (20 décembre 2026 / 21 décembre 2026, 0.607.0)

- Le pilote 68000 généré acquitte la commande de volume de séquence `05` vers
  une boîte aux lettres `$B120+voix` ; le boot génère la table d'onde `$B000`,
  les volumes initiaux et le niveau maître. `saturn_hle_sound_mix` mappe les
  statuts de séquence actifs vers les slots PCM SCSP 0..7 (pitch par voix,
  boucle 16 bits), applique volume de voix et maître, coupe/réactive sur
  pause/continue/stop. Tests de sortie audio réelle au callback ajoutés.
- Reconstruction `deepeel 0.607.0` et validation CLI/DSY associées.

## Saturn — HLE : boot complet généré (20 décembre 2026, 0.606.0)

- Mode `--hle-boot full` (API `saturn_hle_boot_mode`) : phases déclaratives
  par profil (60 trames d'intro animée + 120 trames d'écran de sécurité avec
  barre de progression) sur un bitmap VDP2 RGB555 généré par le HLE, police
  5×7 propre, aucun octet BIOS. À la trame 180, restauration des registres
  VDP2 et de l'état CPU de passation, effacement de la VRAM générée et départ
  du jeu. Le boot rapide direct reste le défaut.
- `saturn_hle_boot_phase`/`saturn_hle_boot_frame` exposent la phase ; tests
  synthétiques ajoutés (`saturn_hle_services`). Détail et limites dans
  `docs/platform/saturn/HLE.md`.

## Saturn — suite Saturn complète 26/26 (20 décembre 2026, 0.605.0)

- `saturn_devices.c` : écriture IST SCU corrigée (`irq_pending = (irq_pending
  & ~scu_sources) | pending`) ; la précédence de `&=` empêchait de propager
  les bits pendants restaurés (`saturn_scu_dma`).
- Tests Saturn réalignés sur le modèle courant : B-bus SH-2 2×24 cycles
  (`saturn_sound_byte_0/1`, `saturn_hblank`), esclave 2/2 (`saturn_slave`),
  cache/écritures postées (`saturn_bus`, `saturn_native`), scènes VDP1
  synthétiques sans motifs de puissance ni effacement implicite au
  StartDrawing (`saturn_vdp`, `saturn_vulkan`).
- Résultat : `ctest -R '^saturn'` passe **26/26**.

## Saturn — HLE : pilote sonore exécuté par le 68000 généré (20 décembre 2026, 0.604.0)

- Le pilote sonore HLE n'est plus un service C parallèle : le boot génère un
  programme 68000 de 484 octets à `$1000` (balayage des 8 blocs `$700`,
  poignée de main code/drapeau temporel `$4A0`, commandes
  `01/02/03/04/06/08/10/80/81/82/89`, statuts voix `$780`, carte
  `$A000`→`$500`, slots SCSP 16/17, volume `$100401`, contrôle `$418`).
  `saturn_hle_sound_tick` est retiré ; le 68000 sous SNDON exécute les
  commandes et les tests le vérifient par leurs effets.
- Profil `/home/m/dev/m0boy`, aucun octet de driver BIOS recopié ; tests HLE
  ciblés verts.

## Saturn — HLE : contrat sonore documenté et helpers alignés (20 décembre 2026, 0.603.0)

- Le HLE sonore suit la spécification publique du pilote Saturn : table
  système `$400/$440`, interface système `$480` (drapeau temporel `$4A0`),
  huit blocs de commande `$700–$77F`, statuts `$780–$7FF` ; commandes
  séquence/CD-DA/volume/carte d'aire/contrôle matériel, poignée de main par
  code ou drapeau. Le 68000 généré reste une boucle `BRA.S` à `$1000` (pile
  `$A000`), active au hand-off comme sur le BIOS réel.
- Relevé oracle du BIOS US 1.00a (fixture, hors dépôt) : table système sonore
  `$440..$454`, pointeur `$412=$480`, carte `$500=$A000`, vecteurs 68000
  `$A000/$1000`. Appels directs : `$30DC/$1904` (`r0=0,r1=$1A4,r2=0,
  r3=$FFFFFF0F`), `$3126` (`r0=0,r2=$200,r3=$40D6`), `$18FE`/`$2650`
  (`r2=$20,r3=$40D6`), `$31F4` en attente après 4 M pas. Handlers corrigés,
  `$1904` n'invente plus de commande `$08`.
- Tests HLE ciblés verts (4/4) ; suite Saturn 17/26 avec les 9 échecs connus
  hors HLE ; `deepeel saturn explore --bios-hle us-1.00a` OK sur fixture et
  NiGHTS borné. Limites et journal dans `docs/platform/saturn/HLE.md`.

## Saturn — HLE : services système et helpers publiés (20 décembre 2026, 0.602.0)

- `SYS_GETSINT`/`SYS_SETSINT` (dont sélection de la table esclave par `Num+$100`),
  `SYS_GETUINT`/`SYS_SETUINT`, `SYS_SETSCUIM`/`SYS_CHGSCUIM`/`SYS_GETSCUIM`
  suivent les spécifications Sega (VBR, table SCU `$06000900`, ombre/IMS/IST/AIACK).
- Les helpers publiés (langue/zone, horloge/RTC, état CD/disque/tampon,
  vidéo, commande son/répertoire/état, remise de priorité, init SCU, VBlank,
  NMI) et la table publique ont des effets concrets ; les alias japonais sont
  enregistrés. Détail et limites dans `docs/platform/saturn/HLE.md`.
- Relevé oracle du BIOS US 1.00a hors dépôt sur la fixture Saturn : les
  pointeurs de la zone de travail correspondent à la table générée et les
  champs scalaires `$240/$248/$254/$260/$290/$338/$33C/$3C0` ont été alignés.
  `deepeel` a été relinké via `build-nolto` et un démarrage/exploration NiGHTS
  HLE borné ne produit aucune erreur de service. Des appels directs des
  routines réelles (harnais hors dépôt) ont corrigé `$1A18` en `SYS_EXECDMP`
  sans retour, `$1874/$18A8/$1912` en erreur `$FFFFFFFF`, `$18FE/$2650` en
  erreur `$FFFFFFFE` et `$1A3C` en retour `$FFFFFFFF` sans toucher `r1-r3`.
- Contrat sonore HLE : vecteurs 68000 générés (pile `$07FFF0`, PC `$0800`),
  boucle `bra.s .`, commande `$700` servie même sous SNDON ; tests ajoutés pour
  le rechargement de répertoire avec le 68000 actif.

## Saturn — HLE par services sans BIOS (20 décembre 2026, 0.601.0)

- `saturn_bios_hle.c` et `k_work_area[]` sont retirés du runtime m0boy : la
  zone de travail, les vecteurs et les stubs SH-2 sont générés par descripteurs
  de profils (`saturn_hle_*.c`). Aucun octet de BIOS n'est embarqué.
- Dispatch avant fetch des services publiés (ROM et alias de travail) en
  interprété et natif ; `SYS_*`, PER/BUP, chargement du jeu et `SYS_CHKMPEG`
  ne tombent plus en `BAD_FETCH`. Profils enregistrés `jp/us/eu 1.00/1.01`
  avec sélection par zone et `--bios-hle auto`.
- Le boot lit l'IP et le premier fichier racine du disque brut ; les tests
  `saturn_hle`, `saturn_hle_services`, `saturn_bup` et `saturn_cd` passent.
  Détail, faits et limites dans `docs/platform/saturn/HLE.md`.

## Saturn — comparaison des passages à une instruction (20 décembre 2026)

`deepeel desync cyclediff A.ct B.ct --probe 0602ec24:0602ec28 r7` compare le registre avant chaque passage aux deux PC hexadécimaux. Le premier écart donne le numéro du passage, les trames et les valeurs. Aligner le début des captures sur la même séquence de travail. La sonde apparie les passages par rang, sans imposer une correspondance des numéros de trame. Elle signale aussi les passages en trop et renvoie 2 si les deux PC sont absents.

## Saturn — un contexte par SH-2, états sauvés étiquetés (20 décembre 2026)

- deepeel se construit contre les deux dispositions du runtime m0boy : l'ancienne (un contexte échangé entre les deux SH-2) et la nouvelle « un contexte par SH-2 » (`SATURN_HAS_SH2_CORES`, m0boy `18c715e`). La même suite Saturn/SH-2 passe dans les deux cas (17 sur 29). La capture brute de l'état machine (domaine DSY `satstate`) est écrite dans la disposition d'échange du runtime, celle que tous les lecteurs connaissent.
- Un état sauvé (instantanés, spool et forks du noyau) commence par une étiquette nommant sa disposition, et le cache de démarrage porte son numéro. Un état écrit dans l'autre disposition est refusé avec un message au lieu d'être lu comme un autre rangement des mêmes octets : les états sauvés avant cette version sont à régénérer.

## Saturn — couverture matérielle (20 décembre 2026)

Les copies DMA restent observées en visionnage léger. La SCU distingue palette et RAM son. Les descripteurs indirects et lectures DMA du DSP contribuent avec le runtime m0boy correspondant.

## Saturn — observation NiGHTS (20 décembre 2026)

Le rejeu de couverture respecte le décalage automatique après le BIOS comme la capture DSY. La carte accepte le premier relevé incrémental même si la taille du disque était inconnue au lancement.

Profil de sites SH-2 par PC en rejeu DSY et campagne facultative limitée au film et à l’attract, suivis de l’analyse statique. Voir [le suivi](platform/saturn/AVANCEMENT.fr.md).

## DSY4 seul format de capture ; options de capture unifiées (19 décembre 2026, 0.600.0)

- DSY1, DSY2 et DSY3 sont retirés (lecteur, écrivain, `desync pack`, tests, outils). `DEEPEEL_DSY_FORMAT` n'existe plus ; `DEEPEEL_DSY_COMPRESS=0` désactive zstd.
- Options : `--dsy FILE` (aligné sur les trames du film ; sur `saturn explore` c'est la capture machine, ancien `--dsy-run`), `--dsy-free FILE` (frontière libre, ancien `--dsy` nu), `--dsy-boot FRAMES FILE`. `--dsy2` et `--dsy-run` sont supprimés.
- Aucune fonction perdue : alignée/libre, intervalle d'instantané (1 compris), domaines, index, diffs, capture intra-trame restent gérés par DSY4. Le lecteur refuse maintenant un nom de domaine dupliqué dans un enregistrement.
- Les producteurs externes (hooks Lua, patch VBA-RR, harnais snes9x, `nes_dsy`, `pce_dsy`, `md_ref_live`…) écrivent un flux DRP1 (`tools/drp_out.h`), que `desync ingest FICHIER OUT.dsy --aligned` convertit. Lecture Python : `tools/dsy4read.py` ; `dsydiff.py` et `dsy1_cmp.py` retirés (`desync A B`, `hashdiff` les remplacent).

## Saturn — VDP1 High Speed Shrink (16 décembre 2026, 0.596.2)

- PMOD bit 12 : une rangée plus courte que sa texture ne lit que les colonnes paires ou impaires (FBCR EOS), sans arrêt sur end code (m0boy, CPU et shader Vulkan). `test_saturn_vulkan` compare les deux parités.

## Saturn — herbe de NiGHTS : le cache SH-2 suit les écritures hors work RAM (16 décembre 2026, 0.596.1)

- NiGHTS décompresse ses textures directement en VRAM VDP1 et relit sa propre sortie par la fenêtre cachée `05cxxxxx`. m0boy ne mettait la ligne de cache à jour que pour la work RAM : les copies arrière relisaient d'anciens octets (tirets crème sur l'herbe).
- Correctif dans m0boy (`runtime/sh2.c`), test `saturn_cache`. À la trame 2000, la VRAM `0x60000–0x7cf00` passe de 1894 octets différents de Saturnus à 0.

## Desync — la référence du watch passe par le tube commun (16 décembre 2026, 0.596.0)

- `desync watch --reference-producer` lance le producteur sous `desync ingest` : capture DSY3 compressée et incrémentale, sans code DSY dans le harnais.
- Le côté producteur du tube est isolé dans `src/core/refout.c`, compilable seul par un harnais externe.
- L'arrêt du watch laisse jusqu'à 5 s à la référence pour fermer sa capture.

## GB/GBC — le boot ROM DMG Rev 1 en natif, identique au vrai (14 décembre 2026, 0.594.0)

Le HLE du boot ROM DMG (`gbl_boot_hle.c`, runtime m0boy) est réécrit
instruction par instruction : coût de la table `gbl_cycles.h`, chaque accès
bus joué à son cycle sur le bus de la machine. `deepeel desync gb-boot ROM.gb`
le compare au vrai boot : registres, horloge, E/S, IE, VRAM, OAM, HRAM et
WRAM identiques (cycle 23 524 216, trame 335) sur les cartouches de test ;
10 octets de l'état sérialisé interne restent différents. La trace du HLE
(`GBL_BOOT_HLE_TRACE`) est identique à la trace d'instructions du vrai boot.
Fait établi en chemin : l'écran est allumé (`LCDC=$91`) pendant tout le boot
DMG et les écritures VRAM en mode 3 sont bloquées, des deux côtés.
Détail et méthode dans [platform/gbc/HLE.fr.md](platform/gbc/HLE.fr.md).
`gb-boot` gagne `DEEPEEL_GBBOOT_DUMP` (domaines en brut) et
`DEEPEEL_GBBOOT_NOWATCH`. CGB, AGB, MGB, DMG Rev 0 : non faites.

## Saturn — fenêtre 4:3 et listes VDP1 (14 décembre 2026)

Avec m0boy `a4ba97f`, la fenêtre conserve le format 4:3 lors du passage
en haute résolution. Le rendu logiciel découpe les fonds par ligne et
compose le décor en rotation de NiGHTS. Les moteurs CPU et Vulkan
interrompent les listes de dessin cycliques. Voir le
[diagnostic en jeu](platform/saturn/SYNC.fr.md) et ses limites.

## Saturn — attentes SMPC et lecture des sauvegardes

Avec m0boy 477a85d, RESENAB et RESDISA prennent effet à la fin de la
commande. Le HLE compte la copie de BUP_Read et accepte les dates
débordantes de BUP_SetDate. Le [journal de NiGHTS](platform/saturn/SYNC.fr.md)
localise l'écart de synchronisation autour des attentes du registre SF.

## Saturn — calendrier de sauvegarde et trace des tâches

Le HLE implémente BUP_GetDate. La sonde `DEEPEEL_SAT_PCHIT_TRACE=1`
ajoute l'ordre des passages, PR et les cycles aux compteurs PCHIT.
La [comparaison avec BizHawk](platform/saturn/SYNC.fr.md) situe la
divergence des tâches avant Start au choix du journal de NiGHTS.

## Saturn — balayage des ports SMPC

INTBACK publie ses réponses à la fin de chaque phase et attend la sortie
de VBlank pour lire les manettes. Les essais [NiGHTS avec BIOS et HLE](platform/saturn/SYNC.fr.md)
retrouvent les mêmes images aux trois points de comparaison. La sélection
du journal reste désynchronisée.

## Saturn — manette et mires 240p

Le SMPC restitue correctement R, X, Y et Z. Le balayage des résolutions
avec R et L est décrit dans le [journal Saturn](platform/saturn/SYNC.fr.md).

## Saturn — comparaison vidéo hors ligne

Le rendu CPU et Vulkan de m0boy aligne les composantes RGB555 sur les
bits 7 à 3. `desync saturn-video` expose `rgb_low3` et `ref_low3` pour
repérer les écarts de quantification.

`desync saturn-video` mesure aussi l’effet du décalage de couleur des
plans VDP2 avec `no_bg_offset` et `offset_pixels`. L’option `--cram-frame`
permet de recomposer une scène avec la palette d’une trame antérieure.

`desync saturn-video` recompose le tampon publié sur toute la largeur,
mesure l’écart RGB avec et sans chaque groupe de couches, et peut recaler
les silhouettes sur une référence PPM. Voir [le guide](DESYNC.fr.md#comparer-les-couches-saturn-à-une-image-de-référence).

## Saturn — palettes bitmap VDP2

Les bitmaps 4 bits utilisent des banques de 256 entrées sur CPU et Vulkan
(m0boy `892c530`). La mire Color Bars de la 240p Test Suite retrouve ses
sept couleurs à la trame 486. Voir [le diagnostic](platform/saturn/SYNC.fr.md).

## Saturn — diagnostic du rejeu de NiGHTS

- Le rejeu TAS Saturn identifié par TASVideos comme BizHawk 2.2.1 démarre avec la mémoire de sauvegarde interne formatée en mémoire vive, comme le cœur de cette version.

- `DEEPEEL_SAT_CHECKPOINTS` relève les registres et la pile du SH-2 maître au premier passage de chaque trame de rejeu sur les PC choisis.

- NiGHTS 3810M, séparation lecture CD et appels BUP sur 820 trames :
  l’écart de la commande 0x0B16 se situe après le dernier secteur. Le jeu
  sonde 0606837C à chaque trame et lit les réponses 0x51 à 0x53 avant la
  commande suivante ; 0x51 rend 0x2C à la trame 592 dans la référence
  contre 0x0A chez deepeel. La ligne `rd begin` de m0boy reporte le PC et
  le PR de l’appelant (`0c884e9`).

- VDP2, logo « Sonic Team » : le défilement vertical par cellule
  (SCRCTL bit 0, table VCSTA) manquait au rendu logiciel et le shader
  Vulkan l'écrasait dès que le défilement Y de la table de lignes était
  actif. Les deux l'appliquent maintenant après le Y de ligne ; la
  capture Vulkan est identique à la référence 2.2.1 (0 pixel différent
  sur la zone 320×224).

- VDP2, défilement par ligne : le zoom lu dans la table LSTA reste en
  vigueur sur tout le groupe `1 << LSS`, comme `CurXCoordInc` de la
  référence 2.2.1. Le rendu logiciel (`saturn_vdp.c`) et le shader Vulkan
  appliquent la même règle ; le test `saturn_vdp` reste vert.

- Le bloc CD de m0boy sépare les fichiers XA selon les filtres du jeu.
  NiGHTS dépasse l’arrêt à la trame 1479. `desync log --saturn-cd`
  décode les plages, les conditions et les connexions des filtres.

- `desync` signale la source possible d’un appel nul SH-2 par chargement
  indexé. `desync sectors` identifie aussi les secteurs XA Form 1 par
  indice dans le BIN, numéro de fichier et canal.

- Le lecteur Saturn lit les secteurs XA Form 1 de la piste 2. `desync`
  repère les appels SH-2 potentiellement nuls et `timeline` tolère les
  journaux vides hors des domaines demandés.
- `desync sectors CAPTURE.dsy PISTE.bin DÉBUT FIN` repère les nouveaux
  secteurs MODE1/2352 visibles en WRAM. Voir [NiGHTS](platform/saturn/SYNC.fr.md).

- Sur des captures contenant `sh2` et `wram`, `desync` reconnaît la boucle
  d’attente de CHCR0 ou CHCR1 après huit comparaisons identiques ou à la
  première divergence. Il indique le PC, le canal et le registre à examiner.
- En cas d’arrêt dans la table BUP simulée, la capture Saturn indique
  l’entrée, le PC, PR et R4. Pour un CUE avec identifiant TASVideos explicite,
  `tasdb emu` cherche aussi sur les autres fichiers du disque si la première
  piste ne donne aucun résultat. Voir le [suivi de NiGHTS](platform/saturn/SYNC.fr.md).

## 0.586.0 : oracle VBA-RR sans SDL, motifs d'allumage V8

- Nouveau patch [vba_rr_dsy.patch](../tools/vba_rr_dsy.patch) et script
  [vba_rr_build.sh](../tools/vba_rr_build.sh) : VBA-RR est construit sans SDL et
  capture un DSY2 par trame à partir des masques de `desync masks`. Le binaire
  est reproductible sur un clone propre (DSY2 identique octet pour octet).
- Le profil VBA V8 de m0boy complète les conventions d'allumage mesurées :
  OAM `$FF` et SRAM `$FF` (WRAM `$FF`/`$0F` et HRAM `$FF` existaient déjà).
  Sur Super Mario Land 2 (film 2651M), la trame 1 devient identique sur tous
  les domaines.
- Première divergence réelle DMG identifiée : trame 79, variables HRAM
  `$FF80/$FF81 = 08/00` et `$FF9B = 19/01`, puis SRAM trame 80 et WRAM trame
  293. Elle suit les pressions de Start (supprimer celle de la trame 79 la
  déplace à la suivante, trame 132, à l'identique) et le helper `$2000` y
  écrit `C` (`00` chez VBA, `08` chez m0boy). La synchronisation CGB (Link's Awakening DX 3102S) diverge dès la
  trame 1 (WRAM et `A = 8F/90`). Contexte et reproduction dans
  [GB-VBARR.fr.md](GB-VBARR.fr.md).

## 0.585.0 : limite DOS consignée, test natif DOS bout en bout

- `docs/DOS.fr.md` consigne la seule exception de la chaîne ROM → binaire :
  DOS n'a pas d'émetteur x86 dans m0boy, donc la publication est un hôte
  natif interprété (`dos_native_host` + programme + `run.sh`), pas un binaire
  recompilé. Toutes les autres plateformes de campagne passent par m0recomp.
- `tests/dos_native_chain.sh` construit la publication DOS depuis la fixture
  et exécute `run.sh --steps 100` : `steps=6 stopped=1`.
- `desync phase` imprime désormais les plages exclues de l'état TAS, pour que
  la normalisation figure dans le rapport et pas seulement dans la commande.

## 0.584.0 : capture SNES 4540M alignée reproduite

- `desync run` sur 4540M avec lsnes rr2-β23 et `--compat lsnes-v085` reproduit
  une capture alignée de 120 trames. Premier écart : PC S-CPU à la trame 4
  (`$…BC` vs `$…C1`). VRAM/OAM/CGRAM identiques ; les écarts WRAM sont des
  compteurs de phase (`$F1A`, `$1E6/$1E1/$1F2`), pas un état de jeu persistant.

## 0.583.0 : Metal Slug $10D4B2/B3 est une transitoire de tri

- `$10D4B2/B3` (f736) est écrit par le tri de table `$05B298 move.l d1,0(a0,d7.w)`
  (`A0=$10D4A4`, `D7=$0E`). La valeur `01 14` / `00 24` à f736 redevient
  `01 20` des deux côtés à f735 et f737, puis `01 74` à f738 : c'est une
  transitoire d'un enregistrement, pas une divergence persistante.
- Avec la règle d'état TAS (pile BIOS et compteur de boucle `$106EE0` exclus),
  les trames 730–739 de Metal Slug ne gardent aucun écart durable.

## 0.582.0 : $106EE1 de Metal Slug est un compteur de boucle de phase

- `DP_NG_WATCHW=106EE1` localise `$101FE2 addq.w #1,$106EE0` : l'octet est incrémenté
  à chaque itération d'une boucle d'attente, donc sa valeur à la frontière dépend de
  la phase CPU. Avec la pile BIOS et ce couple exclus, les trames 730 et 731 de Metal
  Slug comparent `wram=0`. La trame 736 ouvre une nouvelle divergence `$10D4B2/B3`.

## 0.581.0 : écrivain de $10F275 identifié (pile du BIOS)

- `DP_NG_WATCHW=ADDR` trace les écritures 68k de la Neo Geo avec le PC et les
  registres. Sur Metal Slug, `$10F275` est écrit par le `movem.l` du VBlank BIOS
  (`$C1165C`, `A7=$10F278`) : c'est un registre sauvegardé sur la pile, pas un
  compteur de jeu. Avec la règle d'état TAS (pile exclue), la trame 730 compare
  `wram=0` entre la référence et le candidat.

## 0.580.0 : critère d'état TAS officiel, LADX zéro écart persistant

- `desync phase --ignore-range DOMAIN:LO:HI` rend explicite la règle d'état TAS : la page de pile
  (`$DF00-$DFFF`) et le fichier de registres au point de frontière ne sont pas de l'état de jeu.
  Sur les 230 990 trames LADX détaillées : `identical over 230990 frame(s) up to the frame boundary`,
  zéro écart persistant, mémoire comparée octet par octet.
- La fenêtre VRAM 194-210 et `$C22F` restent résolues par l'horloge LCD-off de 0.579.0.
- Reproduction Metal Slug : `mslug-ref-730.dsy` vs `mslug-ours-4700.dsy` donne bien
  `$10F275 = 18/14` à la trame 730. La valeur est constante sur les trames voisines côté m0boy :
  ce n'est pas le compteur par trame décrit dans la note, il reste à identifier.

## 0.579.0 : horloge LCD-off Gambatte, VRAM du TAS LADX complète

- `profiles/compat/gambatte.compat` fixe `DEEPEEL_TAS_OFFCLOCK=3` pour le libgambatte courant :
  une trame LCD éteinte dure 3 vblanks, pas 4 comme dans le cœur 2.3.2. Cela corrige la fenêtre
  VRAM 194-210 et la valeur WRAM `$C22F` du TAS LADX.
- Comparaison détaillée complète (230 990 trames) : VRAM, OAM, SRAM, HRAM et IE sont identiques
  sur toutes les trames (à la frontière près) ; il reste des valeurs transitoires de pile à
  `$DFFD` (29 trames d'un octet) et des PC de frontière, sans divergence persistante.
- Test `emuprofile` : les profils de compatibilité sont chargés depuis le dépôt et Gambatte
  sélectionne bien l'horloge 3.

## 0.578.0 : comparaison à la frontière de trame

- `desync phase` accepte, octet par octet, une valeur qui est celle de la trame précédente ou
  suivante sur l'autre flux : une écriture prise d'un côté ou de l'autre de la frontière de trame
  n'est pas une désynchronisation. Le TAS LADX complet (230 990 trames détaillées) sert de mesure :
  la trame 5 et la majorité des écarts de registres sont des passes de frontière ; VRAM 194-210 et
  WRAM `$C22F` restent persistants (calendrier CPU/interruption de m0boy, hors comparateur).
- Le run complet reste identique en état persistant sur les quinze domaines, trame finale comprise.

## 0.577.0 : TAS LADX complet sur 230 990 trames

- Le TAS brouillon LADX est rejoué en entier contre la référence Gambatte
  (230 990 trames, CRC de chaque banque WRAM/VRAM, OAM, SRAM, HRAM, IE,
  registres). L'état persistant est identique sur tous les domaines : la
  divergence de jeu documentée à la trame 220130 a disparu avec l'état de
  puissance CGB. Les écarts restants sont transitoires (au plus 20 trames,
  un octet) et la trame finale est identique partout.
- `desync timeline --persistent` distingue ces passes transitoires d'un écart
  durable ; une fixture vérifie les deux cas.

## 0.576.0 : chaîne native DOS, état CGB de Gambatte, capture `--tas-emu`

- DOS entre dans la chaîne ROM → binaire natif : `deepeel PROGRAM.EXE` publie
  `dos_native_host`, un hôte natif qui embarque la même machine DOS que
  l'explorateur (MZ/COM temps réel, LE/DPMI plat) et le programme, avec
  `run.sh`. Testé de bout en bout sur la fixture DOS (`steps=6 stopped=1`).
- Un TAS CGB enregistré sous Gambatte démarre avec le dump de RAM de
  puissance de Gambatte (`setInitialCgbWram`), pas avec une RAM à zéro. Sur
  le brouillon LADX, la première divergence passe de 2 769 octets à la trame 1
  à « identical over 500 frame(s) » (WRAM de référence Gambatte).
- La capture DSY2 honore `--tas-emu` : un film absent de TASVideos (brouillon,
  enregistrement privé) peut être capturé sans nouvelle interrogation de l'API.

## 0.574.3 : chaleur des lectures de données

- Le noyau compte les lectures de données naturelles par octet de ROM
  (`data_hits`), écrites par les enfants en section `HDT1`, fusionnées au
  maximum par le superviseur et passées au PNG de couverture (`dpCh` bit 6) :
  la carte de chaleur ne montre plus seulement le code exécuté.

## 0.574.2 : chaleur des enfants légers, lien LTO avec apostrophe

- Les enfants de campagne (`--lean-state`) écrivent `HIT1` : la carte de
  chaleur du PNG de couverture reçoit enfin des données.
- m0boy : un répertoire de build dont le chemin contient `'` (« Bonk's ») est
  atteint par un lien symbolique, car `lto-wrapper` casse sur ce caractère.

## 0.574.1 : vitesse dans le titre, couverture partielle robuste

- Les fenêtres des jeux recompilés affichent `fps` et facteur de vitesse réel
  (`x20` : vingt fois la console d'origine) dans leur titre, via `pc_frontend`
  (PCE, SNES, MD, NGP, WS, Vectrex, Neo Geo, famille meta).
- Les `.partial.cov` s'écrivent en un seul `write()` par enregistrement, et la
  fusion écarte un enregistrement tronqué (`Error: stoul` sur Raiden).

## Plus d'analyse statique dans m0boy, fenêtre stable, carte de chaleur

- m0boy ne fait plus aucune analyse statique : GB, NES et PCE compilent
  uniquement la couverture de deepeel (un `.cov` absent arrête la construction).
  `--meta-static` et tous les `--*-sweep` sont refusés par `m0recomp` ; la
  marche d'accessibilité NES/PCE est coupée en permanence.
- Fenêtre live : le nombre de colonnes de tuiles suit un compte retenu (il
  monte tout de suite, ne descend qu'après 30 s à un niveau plus bas), donc
  plus de va-et-vient 3 ↔ 4 colonnes quand un worker n'a pas de trame un instant.
- Le PNG de couverture de la campagne porte enfin la carte de chaleur : l'union
  fusionne la section `HIT1` des enfants (maximum) et l'écrit dans le PNG.

## Fin des relances de scouts sans gain

L’attract assure l’attente depuis le démarrage. Une tâche `idle` exige
un snapshot, y compris à la reprise. Les anciennes tuiles `idle boot`
désignaient les scouts natifs, qui jouent à la manette depuis une liste
d’états. Leur tuile affiche désormais `scout`, le temps écoulé et la cadence.
Ils ne consomment plus le quota d’attente et ont leur propre compteur.

La campagne autorise un scout à la fois pendant 60 secondes. Après
65 secondes, le superviseur arrête le groupe si le jeu ne rend plus
la main. Une passe sans nouveau code, interrompue ou en échec met fin aux
passes natives pour cette campagne. Les autres techniques continuent.
Le jeu natif dispose par défaut de 1 800 trames entre restaurations
(`M0_TRAIN_FRAMES` permet de changer ce réglage).

## Pistes suspectes dans le noyau commun

Les lignes `H` (trou de table), `I` (lecture du clone) et `J` (changement
de chemin du clone) se terminent par `suspect`. Les anciens index sans
marqueur restent des hypothèses. Le superviseur peut cibler une relecture
manette sur ces adresses. Seule l’observation naturelle fait foi pour la
couverture. Un changement de chemin peut notamment venir du minutage.

Avec `--fabricated-forced`, le noyau conserve aussi le caractère suspect
des états créés par modification d’une option BIOS. Leur bit d’origine
était perdu lors de la mise en file. Pour réévaluer les anciennes mesures
concernées, il faut repartir d’une sortie neuve.

## Domaines d’index en campagne sans TAS

Les workers de jeu autonome apprennent les valeurs de variables de RAM de
travail lues peu avant un accès ROM. Ils essaient les valeurs manquantes
entre les bornes rencontrées sur une machine indépendante. Le jeu principal
continue depuis son propre état. Les essais servent uniquement à proposer
des cibles de relecture et des entrées de manette. Les nouvelles lignes
`I` des fichiers `.access` ne changent pas le format de la couverture.

La campagne automatique désactive les mutations aléatoires de RAM au
démarrage des sessions manette. En mode `explore`, `--no-index-replay`
désactive aussi les sondes d’index. Voir [le plan de suivi](PLAN-INDEX.fr.md)
pour les conditions, les limites et la méthode de validation.

## Relecture des entrées de table manquantes

Dans les index de snapshots, une ligne `H offset lecteur pas suspect` propose une
cible de relecture. Les deux premiers champs sont des index ROM hexadécimaux.
Une même instruction doit avoir lu les deux positions de chaque côté, au
même pas de 1 à 15 octets, dans le même bloc de 64 octets et avec la
même correspondance entre adresse CPU et ROM. Le cache conserve au plus
1 024 couples bloc–lecteur par session. Une collision peut faire perdre
une piste. Les anciens index restent utilisables.

Le superviseur privilégie ces snapshots dans le quota de relectures ciblées.
La manette reste le moyen de faire varier les indices du jeu. Aucune valeur
de RAM n’est injectée par cette technique. Une cible ne modifie ni les types
ni la couverture. Une entrée peut être réservée ou inaccessible même si
les deux entrées voisines sont lues.

## Campagnes autonomes et affichage des workers

Pour lancer une campagne sans rechercher de film, utiliser un répertoire
de sortie neuf. Une reprise conserve les observations déjà enregistrées.

```sh
DEEPEEL_NO_TAS=1 build/deepeel jeu.gb --out output/jeu-autonome --no-build
```

Sous PowerShell, définir `$env:DEEPEEL_NO_TAS = "1"` avant de lancer
`deepeel.exe`. Retirer la variable pour réactiver la recherche automatique.
Un film demandé explicitement reste prioritaire et doit être résolu par TASVideos.

- Sans film, les essais de manette durent au moins 3 600 trames au démarrage
  et 1 800 depuis une sauvegarde, sauf interruption ou autre limite du noyau.
  Une graine sur deux maintient une direction et alterne les boutons d’action.
  Les autres conservent les combinaisons aléatoires. Le retour fréquent au
  même endroit ne suffit plus à interrompre ces essais. Le délai sans gain
  passe de 480 à 1 800 trames selon les découvertes, avec un plafond de
  10 800 trames par essai.
- Chaque série depuis le démarrage peut aller jusqu’à douze essais. Une
  sauvegarde reçoit quatre essais ordinaires avant que les gains décident
  des reprises suivantes. Les régions inédites restent prioritaires.
  En cas de pression mémoire, le superviseur protège les films et favorise
  le maintien des workers qui ont enrichi la couverture.
- Le superviseur vérifie les fins de processus toutes les trois périodes
  d’affichage (environ 99 ms hors traitement). Les workers du noyau publient
  la dernière image dans un tampon partagé par processus sous Linux et
  Windows. Si le tampon est occupé, le producteur saute une image. Le fichier
  reste utilisable en secours, pour les scouts et pour la fenêtre de jeu.
  `DEEPEEL_NO_WINDOW=1` désactive la publication des images des workers du noyau.
- Le superviseur attribue les gains en direct avant de réorganiser la file.
  La reprise lit en une passe les sections de couverture disponibles, y compris
  les cartes compactes transmises aux nouveaux workers.

### Sélection des sauvegardes sans TAS

Sans film, deux parties peuvent atteindre des endroits différents à la même
trame. Pour chaque sauvegarde issue du jeu autonome, le noyau calcule une
empreinte des pages de 1 Kio de ROM consultées pendant les 300 dernières
trames. Le superviseur répartit ces empreintes dans 511 groupes. Il privilégie
les groupes encore inexplorés et réduit la priorité des groupes qui occupent
déjà des workers. Les gains et le temps CPU des reprises alimentent le
classement. Deux états qui partagent un groupe restent tous deux disponibles,
y compris en cas de collision. Les anciennes sauvegardes et les films
conservent le regroupement par trame.

La première graine dépend de l’empreinte, de la trame et de l’essai parent.
Sur quatre essais successifs depuis une sauvegarde, trois évitent Start pour
limiter les pauses involontaires. Au démarrage, deux essais sur quatre
peuvent toujours appuyer sur Start.

Après 600 trames sans sauvegarde, le noyau peut prendre un point de reprise
supplémentaire sous le seuil habituel de 32 octets découverts. Il faut une
empreinte différente de la précédente et une zone encore inconnue près des
accès récents. Le noyau tente cette sonde une fois par essai. Une reprise
sans aucune découverte ne peut pas engendrer une nouvelle sonde. Ces
sauvegardes ne comptent pas comme des gains de couverture.

## 0.573.1 : corrections Windows signalées par un testeur

Premier retour sur un vrai Windows (0.573.0) : RAM à 0 MiB, « La syntaxe du nom de fichier… est incorrecte », workers en blanc dans la fenêtre live.

- **Mémoire et CPU** : un seul lecteur (`src/core/sysmem.h`) : `/proc/meminfo` sur Linux, `GlobalMemoryStatusEx` sur Windows ; charge CPU par `GetSystemTimes`. Sans cela la campagne restait en « waiting for RAM ».
- **Commandes** (`tasdb`, `curl`, `7z`) : sous Windows, `dp_popen`/`dp_system` lancent le processus par `CreateProcess` sans passer par `cmd.exe` ; les guillemets simples POSIX ne sont plus utilisés.
- **Fenêtre live** : les écrans et états des workers étaient écrits dans `/dev/shm`, absent de Windows ; ils vont dans `%TEMP%` (`dp_shm_dir`), et `rename` remplace la destination comme sous POSIX.
- **Jeu produit** : lien statique sous Windows (la chaîne réduite n'a pas `libgcc_s`), et `main` du runtime GB en `extern "C"` pour `libSDL2main`.
- Vérifié sous Wine seulement ; le téléchargement de la chaîne et l'affichage de la fenêtre live restent à confirmer sur un vrai Windows. Les fichiers `.frame` sur disque sont un pis-aller : une mémoire partagée nommée est prévue.

## 0.573.0 : `deepeel.exe` télécharge sa chaîne de compilation

- Sous Windows, sans compilateur C détecté (ni `M0BOY_CC`, ni `toolchain/` à côté de l'exe, ni PATH), le programme
  télécharge une fois une chaîne GCC 16.2.0 réduite (WinLibs UCRT, 87 Mo, avec les fichiers de développement SDL2)
  depuis la release `toolchain-win64`, vérifie son sha256 (`certutil`), l'extrait avec `tar` dans
  `%LOCALAPPDATA%\m0boy\toolchain-<empreinte>` et la réutilise ensuite. `M0BOY_NO_DOWNLOAD=1` l'interdit ; en cas d'échec le
  message donne l'URL à poser à la main. Utilise `curl.exe`, `certutil` et `tar` fournis par Windows 10/11.
- Correctif Windows : les sorties capturées d'un processus fils perdent leurs `\r` (le nom de système lu dans `--info`
  arrivait avec un retour chariot, d'où « unknown --system »).
- Vérifié sous Wine : ROM WonderSwan -> `deepeel.exe scout-build` -> `.exe` produit et lancé, avec la chaîne en cache.
  Le téléchargement lui-même (`curl.exe`, `certutil`) n'a pas pu être exercé sous Wine : à confirmer sur un vrai Windows.
- Build Windows : LTO, pas de PGO (aucune exécution instrumentée sous Windows ici).

## WonderSwan recompilé

- `deepeel ROM.ws` construit maintenant le jeu : projet C (runtime V30MZ interprété, ROM embarquée, lecteur SDL2) compilé par le pilote direct, sans CMake ni Ninja. Le code natif V30MZ n'est pas encore émis (l'interpréteur exécute tout) ; la couverture est acceptée mais pas encore exploitée. Essai : ROM de bench, 300 trames, build en 18 s.

## 0.572.0 : le recompilateur compile sans CMake ni Ninja, sur Linux et Windows

- `m0boy`/`deepeel` construisent les projets générés avec le seul compilateur C : le manifeste `m0boy.build`
  (écrit par un écrivain unique, `write_manifest`, pour tous les cœurs : GB, NES, SG/GG/SMS/MSX, PCE, SNES, NGP, Vectrex, MD,
  Neo Geo, Saturn, m0plus, PICO-8) décrit sources, options, LTO/PGO ; compilation parallèle et incrémentale.
- Couche processus commune `m0proc` (CreateProcess sous Windows, fork sous Linux) ; le binaire se relance lui-même comme
  travailleur (`--m0recomp-child`) : plus de `fork` requis.
- `deepeel.exe` embarque désormais le vrai recompilateur (le stub est retiré). Il faut un compilateur C sur la machine
  (gcc mingw dans le PATH ou à côté de l'exe).
- GP32 : la recompilation de l'application (`recompile.py`, mode par défaut) est portée en C++ dans `libm0recomp`
  (`gp32_recompile`, sortie identique octet pour octet) : plus de Python ni de CMake pour construire un projet GP32 `pc`.
  Les modes expérimentaux de `recompile.py` (`--fast`, `--hybrid`, `--count`, `--hot`, `--compact`) restent des outils de
  développement. Les firmwares matériels (Pokitto, ESPBoy, Odroid, AKA) ne sont pas construits par le recompilateur :
  ils le sont par leur chaîne propre (PlatformIO).
- Saturn et Neo Geo passent aussi par le pilote direct (Top Hunter : 7,6 s ; Saturn Bomberman : 4,3 s, rendu Vulkan
  inclus quand les en-têtes Vulkan et `glslangValidator` sont présents — blocs `needs`/`spirv`/`end` du manifeste —,
  sinon rendu logiciel). Vérifié sans `cmake` ni `ninja` dans le PATH ; binaires lancés (Neo Geo 300 trames, Saturn 2 M pas).

## 0.571.0 : port Windows, dasm par défaut, tout dans `<jeu>.deepeel/`

- Port Windows (mingw-w64, statique) : couche `src/compat` (inclusion forcée seulement sous WIN32, Linux inchangé), processus de campagne via `CreateProcess`, SIGINT entre processus par évènement nommé.
- `deepeel ROM` produit le listing de base (`<jeu>.deepeel/<jeu>.dasm/`) ; `--no-dasm` le désactive.
- Le build recompilé (binaires, archives release/source) va dans `<jeu>.deepeel/build/` au lieu de `<jeu>.m0boy/` ; les anciens dossiers restent lus pour les rapports partiels.

## 0.570.0 : fenêtre de jeu à la demande, son, sauvegarde rapide

- La fenêtre de jeu ne s'ouvre plus d'office : une icône « play » en haut à droite de la fenêtre live l'ouvre. La fermer arrête sa machine. À la fin de la campagne, deepeel attend la fermeture de cette fenêtre (ses découvertes sont ajoutées à la couverture avant l'enregistrement final).
- Pied de la fenêtre de jeu : numéro du snapshot `x/y`, trames émulées par seconde réelle (`fps`, `xN` par rapport à 60), cadence de rafraîchissement de la fenêtre (`ui`) ; trois icônes cliquables : charger, sauver (une sauvegarde rapide `play/quick.state`), son coupé/actif (actif par défaut, joué par la machine elle-même).
- Les flèches pointaient à l'envers et un clic avant le premier snapshot n'avait aucun effet (la liste est relue toutes les 2 s et à la demande) ; la machine de jeu garde la priorité normale (les autres travailleurs sont en priorité d'arrière-plan) et s'arrête sans attente.
- La fenêtre live ne s'agrandit plus puis ne rétrécit plus : la taille demandée est bornée à la zone utile de l'écran et un écart avec le gestionnaire de fenêtres n'est adopté qu'une fois stable.
- Les flèches parcourent les snapshots dans l'ordre des trames de jeu (et non de leur date d'écriture) ; la fenêtre de jeu s'ouvre et se ferme sans redémarrages parasites.
- Fin de run : la part de forks (1/4 des travailleurs) ne protège que les autres techniques ; quand rien d'autre n'attend, les forks prennent tous les travailleurs libres (garde-fous mémoire et disque inchangés).
- Fenêtre live : les tuiles d'attract et de films TAS viennent en premier, avant celles des travailleurs.
- Joueur : changer de snapshot (flèches, bouton charger) ne relance plus de processus : la machine en marche recharge l'état demandé (compteur de chargement dans le fichier de manette, chemin dans `<fichier>.load`) ; sur l'essai, la trame passe de 239 à 3181 sans coupure. Les lancements de processus utilisent `vfork` (pas de copie de la mémoire du superviseur). `DEEPEEL_TICKPROF=MS` journalise les étapes de la boucle de supervision et les dessins live plus lents que MS.

## 0.569.0 : fenêtre de jeu dans la campagne

- La fenêtre live ouvre une seconde fenêtre « deepeel - play » : la machine à sa taille native, jouée au clavier (flèches, Z, X, Entrée, Retour, C/A/S/D/V) ou à la manette USB (croix ou stick gauche, A, B, X, Y, épaules, Start, Back). Les touches ne comptent que fenêtre au premier plan.
- Une flèche de chaque côté : un clic charge le snapshot suivant (droite) ou précédent (gauche) de la campagne ; l'entrée 0 est la mise sous tension. La liste se rafraîchit toutes les 10 s.
- Ce que le joueur découvre est fusionné dans l'union comme celui des autres travailleurs (les tuiles montent de même).
- Noyau : option `--pad-file FICHIER` (masque `DP_IN_*` lu à chaque trame, cadence temps réel, aucune fin sur stagnation). Désactivable avec `DEEPEEL_NO_PLAY=1`. Sauvegarde manuelle non encore branchée : les snapshots de la campagne servent de points de chargement.
- Observation : sous pilote vidéo factice, le joueur tient ~60 trames/s (599 trames en 10 s sur Mario Land) ; l'essai visuel et la manette réels restent à faire sur un affichage.

## 0.564.0 : rejeux de films

- Un film arrêté avant sa fin écrit quand même son rapport (`interrupted=1`) et son image de synthèse : trame atteinte, écrans, dernier octet nouveau. La campagne le rejoue au lancement suivant.
- Neo Geo : avec un film, le `neogeo.zip` posé à côté de la ROM est utilisé. Le BIOS HLE désynchronise certains jeux (Top Hunter reste à l’écran titre) ; sans `neogeo.zip`, un avertissement le signale.
- `desync watch` : plus de plafond de pas, et un écart doit durer 60 trames (les émulateurs démarrent à quelques trames d’écart).

## Live Coverage et recherche de snapshots

- Le replay TAS donne à chaque snapshot un score fondé sur les octets découverts pendant les 300 dernières trames. Les accès proches de zones encore non observées ajoutent un bonus plafonné. `--snap-window` règle la fenêtre en trames et `--snap-radius` règle la proximité en octets, par blocs de 64. Un rayon nul désactive le bonus.
- Le superviseur répartit les premiers essais entre les régions du film. Chaque tâche manette lance un seul essai. Les régions déjà parcourues perdent progressivement en priorité. Les runs productifs bénéficient d'un délai plus long avant la coupe pour stagnation. L'attract observe la ROM sans produire de snapshot.
- La fenêtre affiche la capacité courante des workers selon la charge CPU et la RAM disponible. Le scan initial GB signale en gris les blocs d'au moins 64 octets homogènes en `00` ou `FF` comme remplissage probable. L'inférence sur l'union se rafraîchit au plus une fois par minute si la couverture évolue et qu'un worker est disponible. La variable `DEEPEEL_INFER_EVERY` règle l'intervalle en secondes, avec `0` pour garder la seule passe de clôture.
- `deepeel ROM --snap-target 0x9000-0x90ff --out DIR` classe les états de la campagne par distance minimale aux blocs ROM récemment accédés. Pour la GB, la notation hexadécimale `02:5000` est également acceptée. Le chemin de la dernière colonne permet une reprise avec `explore ROM --from-state CHEMIN`. La requête est disponible pendant la campagne et exclut les snapshots d'autres versions de la ROM. Les anciens états restent relançables, leur classement requiert un nouveau replay avec index.

- Live Coverage rejoue un snapshot TAS sur seize sans aucune touche pour laisser expirer les minuteurs, à raison d’un essai simultané et avec cinq minutes émulées de stagnation. Ces essais et les réserves conditionnelles ont leurs propres compteurs. Le ciblage privilégie les accès qui encadrent le trou dans la même banque GB. Les nouveaux index permettent à `--snap-target` d'afficher l'adresse et le site ROM des lectures voisines.

- Sur Super Mario Land v1.0 DMG (TAS 2091M), le run atteint 92,5 % hors suspects, soit 60 643 octets connus. Deux des neuf essais sans touches apportent 32 octets inédits à eux deux. Le détail figure dans [le suivi Live Coverage](PLAN-LIVE-COVERAGE.fr.md#bilan-du-run-2091m-avec-rejeux-sans-touches-espacés).

## Désynchronisation Saturn

- Le VDP2 applique le défilement par ligne de NBG0 et NBG1 et vérifie les accès aux noms de motifs par banque VRAM. Les rendus logiciel et Vulkan corrigent le décor et les tuiles parasites de l’attract de R-Type Leo v30.

- Le titre de la fenêtre Saturn affiche le numéro de chaque trame présentée.
- Saturn accepte `--cart-ram-4m` en jeu et en exploration pour insérer une cartouche de RAM de 4 Mio.

- La capture DSY3 peut enregistrer les tampons d'affichage et de dessin du VDP1 avec `DEEPEEL_SAT_DSY_VDP1_FB=1`.
- Le VDP2 réplique les écritures CRAM dans les deux banques en mode RGB555 à 1024 couleurs. Les rendus logiciel et Vulkan appliquent les décalages de couleurs de la couche visible. Les rapports DSY nomment les registres VDP2 qui divergent.
- Le HLE Saturn accepte les profils `jp-1.00` et `us-1.00a` sans fichier BIOS. DSY3 compare ces profils au démarrage natif au premier PC de l’IP. Le cache d’état natif est accessible via `--bios-handoff`.
- La capture DSY3 du passage de main est comparable directement avec `deepeel desync`. Le rapport nomme les registres SH-2 et les échéances Saturn qui divergent et indique les domaines fournis par un seul oracle.
- Le mode Saturn `--bios-handoff` ouvre la session au premier PC de l’IP. Le mode jeu conserve SMEM, la RTC et la RAM de sauvegarde interne entre les sessions.
- Le rejeu Saturn exige une correspondance TASVideos et signale les commandes système BKM non prises en charge.
- Le hook Saturnus inscrit dans `irqlog` le cycle SH‑2 de prise de chaque interruption journalisée.
- Le pilote BizHawk peut activer un point de surveillance à partir d’une trame donnée avec `BIZHAWK_SAT_WATCH_FROM`.
- Le VDP1 annule le dessin en cours après une écriture dans ENDR ou un échange de framebuffer. Un dessin annulé ne déclenche plus Draw End.
- `desync log --frame-alignment` signale les différences de cadence entre événements autour de la divergence.
- Le point de capture Saturn `DEEPEEL_SAT_CAPTURE_LINE` produit un échantillon par passage de la ligne choisie. Le rejeu DSY3 conserve aussi l'état du SH‑2 lorsque le noyau signale un arrêt.

Le filtrage des journaux peut cibler l’octet du vecteur IRQ. La comparaison
ponctuelle de deux trames DSY permet d’examiner une plage mémoire à un
décalage choisi.

## Comparaison d'écran : surbalayage rogné (2026-12-03)

`dp_scr_compare` (`src/core/screencmp.c`) rogne maintenant symétriquement l'image la plus haute quand les deux
flux ont la même largeur et des hauteurs différentes (NES 256x240 du cœur contre 256x224 de BizHawk), au lieu
de tomber sur la grille grossière 16x12 qui désalignait les 8 lignes de surbalayage. Avant ce correctif, tous les
films NES divergeaient « dès la trame 1 » sur l'écran (65 à 93 % des pixels) ; après, les BizHawk 2.x concordent
à 0,00-0,03 %. Observation de l'outil, pas une mesure de matériel. Test : `screencmp` (cas surbalayage).

## Correctifs J0 (0.29.0)

Les correctifs relevés par la norme (`docs/COUVERTURE.fr.md` §10.12) :

- **Reprise du spool** : le curseur de lecture est sauvé à côté du spool
  (`spool.bin.rd`). Un `--resume` relit maintenant tous les enregistrements
  encore non lus ; avant, il repartait du bout du fichier et ne relisait
  rien. Sans annexe valide, la relecture repart du début et le signale sur
  stderr. `--resume` sans spool crée le spool au lieu d'échouer.
- **Table de fourches pleine** : quand la table des compteurs par site est
  pleine, la fourche est refusée et comptée. Nouveau compteur
  `forks_table_full` dans le texte et le JSON, inclus dans `forks_capped`.
  Avant, une table pleine levait le plafond par site.
- **`--max-paths`** : l'état qui atteint le mur reste en file au lieu d'être
  libéré, et il est compté dans `budget_paths`.
- **Contexte VRAM** : le hash de contexte ne lit plus que la banque VRAM
  réelle du runtime DMG.
- **Provenance** : les cibles de saut sont ramenées sur la banque de leur
  fenêtre. Une cible au-delà de $8000, ou dans une banque inconnue, est
  comptée `prov_unresolved` au lieu d'être indexée de travers. Le budget de
  pas est désormais par appel, et non plus cumulé sur les rondes.
- **Options** : `--no-provenance` et `--no-siblings` coupent chacune leur
  passe. `--no-closure` ne coupe plus que la fermeture.
- **Graines d'IRQ** : les vecteurs RST et IRQ sont semés comme forcés, et non
  plus comme flux naturel.
- **Registre à ce jalon** : VBK, SVBK et HDMA1-5 n'étaient pas marqués
  `modelled` ; le runtime employé était DMG (voir l'état actuel en tête de page).
- **Autres plateformes**, même jalon :
  - Sega : `tree.bin` passe en version 2 et porte enfin le nombre de nœuds,
    que la version 1 écrasait ; `--resume` sans spool démarre à neuf ;
    `seeds_refused_cap` ne compte plus les doublons.
  - NES : un site de fourche n'use son budget que si l'état a bien été mis en
    file. Nouveau compteur `pending dropped` pour les états restés en file au
    mur. Les champs d'options morts `seed_banks` et `entry_*` sont retirés.
  - PCE : nouveau compteur `pending dropped`, sur le même principe.

## Modèle de couverture commun (0.30.0, J1)

Chaque octet de ROM porte désormais, en plus des drapeaux historiques, un
masque de **sources** (`DP_SRC_*`, OR-ées, jamais de « gagnante ») :
session jouée, fork naturel, fork forcé, fermeture statique, provenance,
scan statique, copie, inférence de voisin. La classe de carte est une
projection de la nature (`dp_nature_class`, `src/core/coverage.h`) : les
cartes sont identiques à celles d'avant (tests `coverage` et `sega_coverage`).
Le rapport JSON expose `"sources"` (octets par source, `bytes_any`,
`bytes_multi`) pour GB et pour Sega/MSX. Différé : la table creuse
`(source, horodatage, id film/worker)` et la projection `types`.
Ces nombres sont des observations de l'outil, pas des mesures de matériel.

## Frontière différée, palier `steps` (0.31.0, J2 partiel)

Un chemin coupé par `--max-steps` par chemin n'est plus perdu : son état
machine est conservé (4096 reports au plus par explorateur) puis repris quand
la file est vide, avec un budget ×4 (3 paliers). Au-delà, la coupe reste
définitive mais comptée (`steps_final`) ; une frontière pleine est comptée
(`defer_dropped`). Rapporté dans `counters` : `steps_deferred`,
`steps_resumed`, `steps_final`, `defer_dropped`. La reprise repart avec des
transitoires remis à zéro (glissade de padding, tampon d'arrière-branche) :
elle peut donc aller un peu plus loin qu'un run sans budget, jamais moins
(test `explorer`). Différé : frontière disque, autres paliers, Sega.

Palier `loop` (0.32.0) : la coupe d'arrière-branche (`cycle_cuts`) est
désormais aussi reportée, avec un cap ×4 par palier. Ce qu'un mur global
(`--max-total`) laisse non repris est compté dans `defer_pending`.

Sega/MSX (0.33.0) : mêmes paliers `steps` et `loop` (option `--defer-tiers N`,
défaut CLI 3, défaut bibliothèque 0 : les coupes y restent définitives). Une
continuation reportée n'est jamais évincée par contexte (même chemin, en
milieu de section) ; elle apparaît dans le résumé (`frontier:`) et dans le
JSON (`steps_deferred`, `loop_deferred`, `defer_resumed`, `*_final`,
`defer_dropped`, `defer_pending`). Même correctif côté GB.

Sega/MSX (0.249.89, mutualisation §7.4) : l'admission des continuations
reportées passe par la **politique partagée** `src/explore/frontier.c`
(`dp_frontier_room`, raisons `DP_R_*` de COUVERTURE §6) au lieu d'une
réimplémentation locale : plafond de paliers `DP_TIER_MAX` commun, et les
reports de fourches (`DP_R_FORK_CAP`, raison bruyante) ne peuvent plus
occuper plus d'un quart de la zone d'attente (1024 des 4096) — ils ne
affament plus les reports `steps`/`loop`. La raison suit la continuation
dans le spool disque (bits 16-23 de l'en-tête) pour garder la comptabilité
par raison après une reprise `--resume`. Compteurs de rapport inchangés.

## J1 terminé (0.34.0)

Table creuse de première découverte (`DpFirstLog`, `coverage.h`) : une ligne
`(clé d'octet, source, horodatage en pas, acteur)` la première fois qu'un octet
de ROM gagne une source ; bornée à 2^20 lignes (au-delà : `dropped`). Exposée
dans le JSON (`first_seen`, lignes par source) pour GB et Sega ; acteur 1 =
résultat d'un worker fusionné (Sega). Projection `types` (GB, JSON `types`) :
start, entry, irq, verbatim. Les types sémantiques (tiles, music…) sont J8.

## Frontière sur disque (0.35.0)

À la sortie avec `--state-dir`, les continuations différées en mémoire sont
écrites dans `<state-dir>/frontier/frontier.dpf` (en-tête `'DPFB'`, un
enregistrement par continuation : palier, forced, kind, from_reset, image
zlib) avec un résumé `frontier.idx`. `--resume` les recharge avec leur palier
(elles ne sont alors plus comptées en `defer_pending`). `deepeel frontier stats
<state-dir>` affiche le résumé. **Pas encore fait** (J2 reste ◐) : lots par
banque/section, deltas XOR, lecture séquentielle à position persistée,
`frontier drain`, paliers `priority`/`dedup-full`/`paths`/`fork-cap`/`covered`/
`wall`, NES/PCE/MD. Le contexte dur complet par enregistrement n'est pas
persisté : le chemin repris repart avec transitoires à zéro (peut couvrir un
peu plus, jamais moins).

## frontier drain et critère J2 (0.36.0)

`deepeel frontier drain <rom> <state-dir> [--tier N] [--time-limit S]` reprend
les continuations sauvegardées (équivaut à `explore --resume` sur le même
`state-dir`) ; `--tier N` ne reprend que les paliers ≤ N, les autres restent
tenues. Le test `test_explorer` vérifie le critère : un run à budget minuscule
puis le rechargement de la frontière ne perd aucun code par rapport au run sans
budget. Le message de spool indisponible dit maintenant « refused and counted ».
Reste différé : lots par banque/section et deltas, paliers `priority`,
`dedup-full`, `paths`, `fork-cap`, `covered`, `wall` en frontière, NES/PCE/MD.

## Frontière complète (0.37.0)

Toutes les raisons de perte GB passent par la frontière différée : un état
qu'un budget abandonnerait est conservé (palier +1, budgets ×4, 3 paliers max).
Ordre de reprise : `priority < dedup-full < paths < fork-cap < steps < loop <
wall < covered` ; `covered` n'est repris que par `frontier drain --tier inf`.

- Disque : lots `b<banque>-s<section>-<raison>-<n>.dpf` (base zlib + deltas XOR,
  clos à 64 Mio), index `frontier.idx` avec la position de lecture, graines
  retenues dans `seeds.bin`.
- `deepeel frontier stats <dir>` : enregistrements en attente par raison,
  palier et banque. `frontier drain <rom> <dir> [--tier N|inf]` reprend.
- Rapport JSON : bloc `frontier` (`deferred`, `final`, `seeds_*`).
- Un site de bifurcation ne parque que `2*fork_site_cap` variantes ; au-delà la
  perte est finale et comptée.

Limites : Sega/MSX ne couvrent que `steps`/`loop` ; NES/PCE/MD n'ont pas
encore de frontière disque. Chiffres = observations de l'outil.

## 0.38.0

- `--frontier-cap-gb N` : plafond disque des lots ; au-delà, la perte est finale
  et comptée par raison (`frontier.final`).
- `frontier drain` ne réamorce plus la racine : seules les continuations
  sauvegardées tournent. Le dossier d'état est créé s'il manque.
- Un spool plein au flush reporte l'état dans la frontière au lieu de le jeter.
- JSON : `frontier.inbox_dropped` (inbox de sessions pleine).
- Sega : `fork_deferred`/`fork_final` (plafond de chemins, file pleine).
- Les anciens spools `DPSR` restent lus tels quels (pas de conversion nécessaire).

## 0.39.0

- NES / PCE / MD : une file pleine ne jette plus l'état, il attend dans une zone
  bornée (4096) et reprend quand la file est vide ; compteurs `parked`,
  `parked_resumed`, `parked_lost` dans le rapport texte.
- Sega/MSX : les reports encore en attente en fin de run sont écrits dans le
  spool (`defer_spooled`).

## 0.40.0

- Pool parallèle : si le spool est plein, le worker reporte l'état dans sa zone (fusionnée dans celle du chef à la jointure) au lieu de le perdre ; `queue_overflows` reste compté.
- `--spool-to-frontier` (avec `--resume --state-dir`) convertit un spool `DPSR` en lots `.dpf` de raison `paths`.
- Tests : `frontier_cli` (spool → conversion → `frontier stats` → `drain`), Sega « report en attente au mur ».
- Observations de l'outil, pas des mesures matériel.

## 0.41.0

- `--lot FICHIER` pour NES, PCE, MD et Sega/MSX : lot disque portable (`src/explore/lots.h`) des états différés. Trop-plein de la zone parquée et restes d'un mur y sont écrits, relus quand la file se vide ; une relance avec le même fichier reprend le reliquat. Sega : import dans le spool au départ, export du spool non lu à la fin.
- Compteurs `lot_written`, `lot_read`, `lot_pending` (rapports texte NES/PCE/MD). Observations de l'outil, pas des mesures matériel.
- `frontier stats FICHIER.dpf` lit un lot portable ; test du pool parallèle avec spool plein (reports des workers fusionnés dans le chef).

## 0.42.0

- Les lots portables suivent le format §6.3 : en-tête `DPFB` v2 (plateforme, taille d'image, image de base zlib), enregistrements `DPLL` (métadonnées + delta XOR zlib), curseur de lecture FIFO, compactage à la fermeture, fichier supprimé une fois vide.
- `frontier drain ROM LOT [--sys X]` vide aussi un lot NES/PCE/MD/Sega : seuls les états sauvés sont rejoués (ni racine, ni graines). Équivalent plateforme : `--lot FICHIER --lot-drain`.
- PCE verse l'état décompressé et le recompresse au rechargement (taille variable, incompatible avec un delta XOR fixe).
- Tests : drain MD (`test_md_explore`), drain Sega (`frontier_cli`). Observations de l'outil, pas des mesures matériel.
- Les lots portables s'écrivent en `.dpf` (même magie `DPFB` que les lots GB) ; tests de drain NES/PCE ajoutés.

## 0.43.0

- J3 (début) : `src/core/dpmachine.h` définit `DpIsa` et `DpMachine`. Le SM83 et le backend GB (m0boy) les implémentent ; la closure GB classe le flot des instructions par l'ISA. Pas de changement de rapport attendu ; test `dpmachine`. Le reste de J3 (extraction du noyau) est ouvert.

## 0.43.1

- J3 : la politique de la frontière différée (raisons, paliers, plafonds, pertes finales comptées) vit dans `src/explore/frontier.{h,c}` ; `explorer.c` ne fait plus que l'appliquer. Aucun changement de rapport.

## 0.44.0

- J3 : `DpIsa` complet pour le SM83 (condition, effets de registres, illégal). Le moteur GB, la closure et la provenance passent par l'ISA ; la provenance est générique (flot + `regs_effect` sur un treillis paire-pointeur/accumulateur). Carte identique à 0.43.1 sur Zelda à budget égal.

## 0.45.0

Fin de J3 : `DpIsa.mem_operand` (opérande mémoire du SM83), `DpMachine.observe`,
`ctx_components` et `probes` pour la GB, et découpage de `explorer.c`
(`forks.c`, `seeds.c`, `ctxproj.c`, `frontier_disk.c`, `explorer_priv.h`).
Aucun changement de comportement : carte de Zelda (3 M pas) identique octet
pour octet à 0.43.1. Observation de l'outil, pas une mesure matérielle.

## 0.46.0

J4 (début) : `--jobs 2` sur MSX. Le runtime MSX est recompilé une seconde fois
(`dp_msx_backend2`, symboles préfixés `dp_msx2_`) ; l'explorateur Sega/MSX lit
l'état de mapper, l'observateur et le test de trappe BIOS via le backend
(`msx_info`/`msx_observe`/`msx_bios_trap`) au lieu de singletons. Le repli
mono-cœur `jobs_capped` n'existe plus pour MSX ; `test_sega_jobs` compare le
parcours à 2 instances au parcours mono-cœur.

## 0.47.0

J4 : coupe de non-sens Sega/MSX (D13). Un chemin qui glisse dans une plage de
8 octets identiques `$00`/`$FF` de la ROM est coupé et compté (`pad_cuts`,
JSON `counters` et ligne `cuts:` du texte), comme `is_padding_at` côté GB. Le
Z80 n'a pas d'opcode illégal : seul le décodage impossible (`decode_cuts`) et
le padding restent à couper.

## 0.48.0

J4 : `deepeel z80 explore … --cov F --romdata F`. Le moteur Sega/MSX compte
maintenant les passages en exécution et les lectures de données par octet de
ROM (`exec_hits`/`data_hits`, saturants, sommés à la fusion des workers).
`.cov` : `bank offset flags hits` en banques physiques de 16 Kio (flags 1 =
exécuté, 4 = spéculatif, 8 = donnée ; l'exécution l'emporte) — ce n'est pas le
format `gbl coverage v1` de m0boy, qui suppose les adresses CPU de la GB.
`--romdata` : `page count` par page de 256 octets, comme côté GB. Observations
de l'outil.

## 0.49.0

J4 : identité ROM des films pour Sega/MSX. `--tas` lit la ligne `SHA1` de
l'en-tête du `.bk2` et la compare au SHA-1 de la ROM : une ROM différente ou
un film sans identité est signalé sur stderr (le rejeu continue, au mieux) et
le verdict est consigné dans le résumé JSON (`tas_identity` : 1 même ROM,
2 ROM différente, 3 identité absente). Observation de l'outil, pas une preuve
de synchronisation du film.

## 0.50.0

J4 : frères de copie (S5) pour SMS/GG/MSX. Une copie ROM→VRAM/RAM verbatim d'au
moins 16 octets dont l'adresse source (CPU) figure comme mot dans une table lue
(banque 0 ou banque de la copie) marque les autres entrées de la table avec la
même longueur, classe `inferred-data` (jamais prioritaire sur une observation).
Hypothèse : les entrées pointent dans la banque de la copie (fenêtre 0 = banque
fixe). Bornes : 64 entrées par table (`sib_caps`), plage coupée à la banque de
16 Kio, plage sur du code exécuté naturellement refusée (`sib_refused`) ;
compteurs `sib_tables/ranges/bytes` dans le résumé JSON et le rapport texte.
La fusion `--jobs 2` fait maintenant aussi l'OU des drapeaux statiques.
Observations de l'outil, pas des mesures de matériel.

## 0.51.0

J4 : tables de sauts (S4) pour SMS/GG/MSX. Le Z80 n'a pas de saut indirect
indexé : l'opérande est remplacé par la **provenance** — sur un `jp (hl)/(ix)/(iy)`
observé, si les deux octets de la paire viennent d'octets ROM consécutifs dont
le mot vaut la cible, on connaît le mot de table. La table s'étend des deux
côtés tant que les mots pointent sur du code exécuté de la même fenêtre
(fenêtre 0 = banque fixe), 64 entrées au plus (`jt_caps`). Les octets sont
marqués `table` (source provenance) ; compteurs `jt_tables/entries/bytes` dans
le résumé JSON et le rapport texte. Limite assumée : seules les entrées déjà
exécutées sont admises, une table dont une seule entrée a été prise n'est pas
reconnue. Observations de l'outil.

## 0.52.0

J4 : chien de garde HALT (D14) pour SMS/GG/MSX. Un HALT que rien ne réveille
tourne dans le plafond de boucle (`--loop-cap`) puis la branche est coupée ;
la coupe est désormais **attribuée** : `halt_cuts` (inclus dans `loop_cuts`),
dans le résumé JSON et la ligne `cuts:` du rapport. Pas de seuil de vblanks
comme sur GB : le plafond de visites par site borne déjà le HALT, et les
réveils par IRQ sont explorés par les fourches d'IRQ. Observation de l'outil.


## 0.53.0

J5 (partiel) : le pont NES (`src/mach/nesmach.c`) gère désormais CNROM
(mapper 3 : écriture en $8000+ = banque CHR 8 Kio) et AxROM (mapper 7 :
banque PRG de 32 Kio) en plus de NROM/UxROM. Le registre est ajouté à
l'image d'état (4 octets) et au hash d'état exact ; `rom_index` suit les
fenêtres réelles (`bank_base`/`fixed_base`), toujours en tranches de
16 Kio. Le journal des banques note un changement de banque CHR
(fenêtre 1). Les cartouches MMC1 et MMC3 restent refusées avec un
message : le runtime m0boy n'a que deux fenêtres PRG de 16 Kio et un CHR
plat de 8 Kio, il faut l'étendre (dépôt voisin). Observation de l'outil.

## 0.54.0

J5 (suite) : CHR ROM indexée côté NES. Le rapport gagne une ligne `chr:`
(taille, tiles de fond et de sprites référencées, lectures `$2007`). Les
tiles sont déduites à chaque fin de frame de l'état du PPU (nametables
quand le fond est activé, OAM quand les sprites le sont, pages de
`$2000`), sans modifier le runtime m0boy ; la clé est
`banque CHR * 8 Kio + adresse de motif`, donc stable sous CNROM. Les
cartouches CHR-RAM n'ont pas de carte CHR. Observation de l'outil : une
tile affichée à un instant donné, pas une mesure du matériel.

## 0.55.0

J5 (suite) : MMC1 (mapper 1) et MMC3 (mapper 4) au pont NES. Les fenêtres
sont composées côté deepeel : tranches de 8 Kio pour la PRG, de 1 Kio pour
la CHR ; `rom_index` et la CHR indexée suivent ces tranches (clé =
décalage linéaire dans la ROM). Registres : port série MMC1 (modes PRG
16/32 Kio, CHR 4/8 Kio), paires MMC3 (R0–R7, inversions PRG/CHR). Le
journal des banques distingue la fenêtre PRG $8000 (0), $C000 (1) et la
CHR (2). Le runtime m0boy gagne 8 Kio de PRG-RAM en $6000-$7FFF (modif
locale du dépôt voisin, non poussée). **Non modélisés** : le compteur
d'IRQ de scanline MMC3 (`$C000-$E001`) et le miroir MMC1/MMC3 ; les IRQ
MMC3 ne sont donc pas explorées. Observation de l'outil.

## 0.56.0

J6 : PC Engine.
- **`--jobs 2`** (`deepeel pce explore ... --jobs 2`) : le runtime m0boy, le
  pont et l'explorateur étant des globales de processus, la pile PCE est
  compilée une seconde fois et préfixée `dp_pce2_` (objcopy, comme les
  clones Sega/MSX). Le partage est **par phase** : l'instance secondaire
  prend TAS, sessions jouées et recherche de nouveauté, puis vide les
  points de contrôle qu'elles laissent ; la primaire vide l'arbre de
  fourches du démarrage puis lance la finalisation (clôture statique,
  tables, sections, inférence) sur l'**union** des cartes. Les compteurs
  sont sommés, les journaux fusionnés (dédoublonnés, débordements
  comptés). Sans phase à répartir, le mode retombe sur une instance, avec
  un message. Les budgets (`--max-total`) sont par instance.
- **VCE** : une copie ROM→port de couleur `$0404-$0405` (store CPU ou
  déplacement de bloc) est typée **palette** : `pal_flags` par cellule,
  canaux de copie 3 et 4, ligne `VCE colour-data writes … palette bytes`
  dans le rapport. Observation de l'outil.

## 0.57.0

J7 (partiel) : Mega Drive, observation du Z80 son.
- Le Z80 de m0boy tournait déjà mais n'était pas observé. Des crochets sont
  injectés à la construction dans une copie générée de `md_full_audio.c`
  (même technique que le DMA) : avant/après chaque pas Z80, lectures de ROM
  par la fenêtre de banque `$8000`, tout store sur le bus son (RAM Z80,
  YM2612, PSG).
- Nouveau tableau `z80_flags` (un octet par octet de ROM) : `COPIED` (copié
  par le 68000 dans la RAM Z80), `CODE_RAM` (…puis exécuté par le Z80 :
  **code-ramcopy**), `EXEC_ROM`, `DATA` (lu par la fenêtre de banque, hors
  fetch), `SAMPLE` (octet lu puis écrit sur le DAC YM2612, registre $2A),
  `MUSIC` (écrit sur un autre registre YM2612 ou le PSG). Rapport : bloc
  « z80 sound cpu », et lignes `z80-*` dans le fichier d'évidences.
- Limites assumées : le Z80 s'exécute **concrètement** (pas de fourche sur
  ses conditionnels, il avance avec l'horloge du 68000 et n'entre pas dans le
  budget de pas) ; la provenance d'un octet de RAM Z80 (`zsrc`) est globale à
  l'exploration, pas restaurée par les fourches ; la copie 68000→RAM Z80 est
  reconnue par égalité de valeur avec le dernier octet de ROM lu (preuve
  heuristique) ; la classe n'est pas encore dans la carte PNG. Observations
  de l'outil, pas des mesures de matériel.
- Test : `fix_md_z80` (68000 copie un programme Z80 de 13 octets, le Z80 lit
  `$8320` et l'écrit sur le DAC).

## 0.58.0

J8 (partiel) : inférence par index (§5), tranche 6502/HuC6280.
- Les lectures `lda/ldx/ldy/adc/sbc/and/ora/eor/cmp abs,X|Y` ont une base
  **prouvée** (l'opérande) et un index borné à 8 bits. Par site, l'outil
  consigne `base`, `idx_min`, `idx_max`, `n_obs` (cap 256 sites, débordement
  compté).
- À la finalisation, les octets **non observés** entre `idx_min` et `idx_max`
  sont déclarés `idx_flags` (« index-inference »), sans jamais :
  descendre sous `idx_min` (base biaisée `tbl-1` : l'élément avant la table
  n'est pas déclaré, le site est compté `biased`), dépasser `idx_max`
  (aucune borne haute prouvée n'est encore exploitée), couvrir du code
  (`refused over code`), ni franchir la page de 8 Kio de la base.
- Les lectures des chemins **forcés** sont ignorées pour la plage (une
  fourche forcée peut boucler sur tout l'index) et comptées.
- `--jobs 2` fusionne les sites des deux instances.
- Limites : seulement PCE ; pas de rejeu par index (§5.4), pas de
  provenance « base + index » sur le treillis, pas de classe dans la
  carte PNG. Test : `test_index` (table à trous, table biaisée).

## 0.59.0

J9 (partiel) : deux surfaces matérielles de plus.
- **NES, DMA du canal DMC** : `$4012` (adresse `$C000 + A·64`, repli sur
  `$8000`) et `$4013` (longueur `L·16+1`) sont suivis ; une écriture
  `$4015` bit 4 consigne une copie (canal 2) et marque les octets de ROM
  `DP_NES_SAMPLE` (type samples). Rapport : « DMC DMA starts … distinct
  sample bytes from ROM ». Test `test_dmc`.
- **GB, HDMA CGB** : l'exécution reste DMG (rien n'est émulé), mais les
  registres `$FF51-$FF54` donnent source et destination et `$FF55` la
  longueur : une copie ROM→VRAM (canal 2, `hdma`, verbatim) est consignée et
  la source marquée donnée. Un transfert à cheval sur deux fenêtres est
  coupé à la fenêtre. Fixture `fix_hdma`.
- Observations de l'outil sur les registres écrits, pas des mesures de
  matériel.

## 0.60.0

J9 (partiel) : typage APU des données ROM sur Game Boy. Un octet de ROM lu
puis écrit tel quel dans la wave RAM (`$FF30-$FF3F`) est marqué `sample`
(`DP_DF_SAMPLE`) ; écrit dans un registre APU (`$FF10-$FF25`), `music`
(`DP_DF_MUSIC`). L'attribution est par égalité de valeur avec la dernière
lecture de ROM (heuristique : une coïncidence de valeur peut sur-marquer).
Rapport : ligne « apu typing ». Fixture `fix_apu`. Observation de l'outil,
pas une mesure de matériel.

## 0.61.0

J9 (partiel) : sondes événementielles Game Boy. Sont comptés, par site de
code distinct (cap 16 chacun) : les démarrages de transfert série
(`$FF02` bit 7) et les sélections de registre RTC MBC3 (écriture `$4000-$5FFF`
de la valeur 8 à `$C`). Rapport : ligne « probes ». Fixture `fix_probes`.
Les registres ne sont pas émulés : c'est l'observation des écritures, pas du
comportement matériel.

## 0.62.0

J9 (partiel) : sondes de lecture temporelles Game Boy. Les sites de code
distincts (cap 16 chacun) qui lisent `DIV` (`$FF04`), `STAT` (`$FF41`) et `LY`
(`$FF44`) sont comptés : ce sont les boucles d'attente de synchronisation.
Rapport : ligne « timing probes ». Fixture `fix_probes` étendue. Observation
de l'outil sur les lectures, pas une mesure de matériel.

## 0.63.0

J9 (partiel) : typage palette CGB. Un octet de ROM lu puis écrit tel quel au
port de données de palette `BCPD` (`$FF69`) ou `OCPD` (`$FF6B`) est marqué
`DP_DF_PALETTE`. Même heuristique d'égalité de valeur que le typage APU
(sur-marquage possible sur coïncidence). Rapport : ligne « cgb typing ».
Fixture `fix_pal`. Observation de l'outil ; l'exécution reste DMG, les ports
ne sont pas émulés.

## 0.64.0

J10 (partiel) : PNG de carte adaptatif et vecteur de classes `dpCv`.
- **Échelle adaptative** : au-delà d'un budget de pixels (16 Mpx par défaut,
  `dp_map_png_budget`), un pixel couvre 2, 4… jusqu'à 128 octets. La classe
  affichée est la dominante du groupe (à égalité, une classe connue l'emporte),
  la chaleur est celle de l'octet le plus chaud. Le pied de l'image indique
  « 1 px = N o ». Sous le budget, le rendu reste exact (1 px = 1 o) : les
  cartes existantes ne changent pas.
- **`dpCv`** : mot-clé zTXt contenant le vecteur de classes complet de la ROM,
  codé en séquences (classe, longueur LEB128). Il rend le PNG sans perte même
  quand le rendu est réduit ; décodage `dp_map_cv_decode` (refuse une taille
  inexacte).
- Test `map_png` : ROM synthétique de 32 Mio (2048 banques) rendue sous le
  budget, `dpCv` relu identique octet pour octet. Ce sont des observations de
  l'outil.
- **Reste pour J10** : segments `dpFr`/`dpIx`/`dpTb`, rendu en flux (le tampon
  RGB est encore alloué en entier), `maprender` relisant `dpCv`.

## 0.65.0

J10 (partiel) : `deepeel maprender rom carte.map.png out.png` accepte aussi un
PNG de carte en entrée : son vecteur `dpCv` est décodé (taille vérifiée contre
la ROM) et re-rendu, donc une carte réduite par le budget de pixels se
re-rend sans perte. Un PNG sans `dpCv` ou de taille incohérente est refusé.
Test `maprender_cv` (aller-retour `dpCv` identique). Reste pour J10 : `dpFr`,
`dpIx`, `dpTb`, rendu en flux.

## 0.66.0

J10 (partiel) : mot-clé `dpFr` dans le PNG de carte : JSON du résumé de
frontière (différés et coupures définitives par raison, repris, en attente,
sur disque, abandonnés). Test dans `explorer`.

Écart assumé avec COUVERTURE §9.3 : `dpCv` est aujourd'hui le **vecteur de
classes** (RLE), pas encore le format binaire complet (nature, types, sources,
hits par octet), et les segments sont des mots-clés zTXt, pas des chunks PNG
privés. Reste pour J10 : `dpIx`, `dpTb`, `dpCv` complet, rendu en flux.

## 0.67.0

J11 (partiel) : backend libretro niveau A (`src/mach/libretro.[ch]`, §8.1).
- `dlopen` d'un cœur non modifié (`RTLD_LOCAL`), API publique seulement :
  `retro_run` (avance), `retro_serialize`/`unserialize` (état), entrées
  joypad, mémoire (`SYSTEM_RAM`, `SAVE_RAM`, `VIDEO_RAM`), framebuffer.
- Hachages d'état (`dp_lr_state_hash` : état sérialisé complet, horloges
  comprises ; `dp_lr_ram_hash` : SYSTEM_RAM seule) et rejeu TAS
  (`dp_lr_replay` : un masque par image, hachage RAM par image).
- **Dégradations rapportées** (`dp_lr_degradations`) : ni pas à pas, ni
  fourche forcée D7-D11, ni observateurs de bus, ni couverture ROM précise ;
  les memory maps déclarées par le cœur sont signalées, pas décodées.
- Test `libretro` sur un **cœur factice construit par les tests**
  (`tests/mock_libretro.c`, aucun binaire dans le dépôt) : chargement, entrées,
  aller-retour de sérialisation, rejeu TAS déterministe, framebuffer, rapport
  de dégradations.
- Non fait : branchement sur les sessions/TAS de l'explorateur, Go-Explore,
  mode humain/`--watch`, multi-instances par copie du `.so` (§8.3), essai sur
  un vrai cœur chargé hors dépôt. Les cœurs sont des singletons : une
  instance active par fil.

## 0.68.0

J11 (partiel) : multi-instances libretro (§8.3). `dp_lr_open_copy` copie le
`.so` dans un fichier temporaire, le `dlopen` en `RTLD_LOCAL` puis le délie :
chaque instance a ses propres globales, donc son propre état (les cœurs sont
des singletons par bibliothèque). Test `libretro` : deux instances du cœur
factice, entrées et images indépendantes. Reste pour J11 : branchement sur
les sessions de l'explorateur, vrai cœur hors dépôt, Go-Explore/mode
humain/`--watch`.

## 0.69.0

J12 (partiel) : libretro niveau B (§8.2), côté outil.
- **ABI de l'extension de trace** (`src/mach/libretro.h`) : appel
  d'environnement privé `DP_LR_ENV_TRACE` (`0x7DEE0001`) par lequel un cœur
  remplit `DpLrTraceApi` (`step`, `set_observers`, `pc`, `force_branch`,
  `rom_index`, version 1). Un cœur sans l'extension refuse l'appel : le
  backend reste au niveau A, et `dp_lr_degradations` le dit.
- Le backend expose `dp_lr_level`, `dp_lr_step`, `dp_lr_pc`,
  `dp_lr_force_branch`, `dp_lr_rom_index`, `dp_lr_observe` (exec/read/write).
- Test `libretro` : le cœur factice implémente l'extension avec un petit CPU ;
  la fourche (les deux issues d'un conditionnel par `force_branch`) donne des
  chemins d'exécution et d'écriture différents, observés par callbacks ;
  chaque instance est chargée par copie du `.so`.
- Pas encore fait : callbacks `dma`/`bank`, le patch d'un vrai cœur (hors
  dépôt), le branchement sur l'explorateur à fourches et la **parité de
  fourches avec le backend m0boy** sur une fixture (critère J12).

## 0.70.0

J13 (partiel) : campagne multi-plateforme sur fixtures générées.
`tools/campaign_fixtures.py BUILD OUT.md` lance l'outil sur chaque fixture
(Game Boy, Mega Drive, Master System) et écrit `docs/CAMPAGNE.fr.md` : un
tableau par fixture (code retour, pas explorés, octets connus, durée) et une
synthèse par plateforme. Observations de l'outil, pas des mesures de matériel,
et pas des ROMs réelles (aucune dans le dépôt). Limites : NES et PC Engine
n'ont pas de fixtures fichier (leurs ROMs sont construites en mémoire par
`test_nes`/`test_pce`) ; certaines valeurs sont `n/d` quand le rapport texte
de la plateforme ne les expose pas. L'audit de la matrice et la campagne sur
ROMs réelles hors dépôt (`tools/scan_all.py`) restent à faire.

## 0.71.0

J12 (partiel) : l'extension de trace libretro porte aussi les callbacks `dma`
(copie matérielle : source, destination, longueur) et `bank` (bascule de
banque : fenêtre, banque) dans `DpLrObservers`. Le cœur factice les émet et le
test `libretro` les vérifie. Reste pour J12 : patch d'un vrai cœur hors dépôt,
branchement sur l'explorateur, parité de fourches avec le backend m0boy.

## 0.72.0

J12 (partiel) : exploration à fourches sur un cœur libretro de niveau B.
- Nouveau callback `branch` (un conditionnel est tranché à `pc`) dans
  `DpLrObservers`.
- `dp_lr_explore` : à chaque conditionnel, l'état d'avant le pas est
  sauvegardé (serialize) puis les deux issues sont mises en file avec
  `force_branch(0/1)` ; déduplication des items de fourche par hash d'état.
  Bornes explicites avec compteurs de saturation rapportés : pas par chemin
  (`cut_path_steps`), mur global (`cut_total`), file pleine (`dropped_items`).
  Résultat : carte d'exécution par index ROM compact, sites de branchement,
  fourches, chemins.
- Test : sur le cœur factice, les deux côtés du conditionnel sont couverts
  (le chemin naturel seul manque 8 et 10) ; une file minuscule et un mur de
  pas minuscule remontent leur saturation.
- Reste : exécution sur un vrai cœur, intégration à l'explorateur existant
  (rapport, cartes PNG), parité de fourches avec le backend m0boy.

## 0.73.0

J12 (partiel) : commande `deepeel lr explore CORE ROM [--text F] [--map F]
[--path-steps N] [--max-total N] [--queue N]`. Elle charge un cœur libretro
(copie du `.so`), lance `dp_lr_explore` et écrit un rapport texte (pas,
chemins, fourches, sites de branchement, octets de début de code atteints,
saturation) et une carte par plages sur les index ROM compacts. Code retour :
0 exploration complète, 3 saturation (file pleine, mur de pas, budget de
chemin), 1 cœur sans extension de trace (le niveau A ne peut pas fourcher) ou
erreur. Test `lr_explore_cli` sur le cœur factice. La bibliothèque
`deepeel_libretro` est maintenant liée au binaire principal (`libdl`).
Observations de l'outil ; le rapport ne fait pas encore de carte PNG.

## 0.74.0

J12 (partiel) : `deepeel lr explore` accepte `--png FILE` : carte PNG des
octets de début d'opcode atteints (classe `code-natural`, le reste `unknown`),
produite par le moteur de carte existant à partir d'une carte texte au format
« banque début fin classe » (banques de 16 KiB). `--map` écrit désormais ce
même format. Seuls les débuts d'opcode sont marqués : l'extension de trace ne
donne pas la longueur des instructions, donc la carte est creuse par
construction. Test : signature PNG vérifiée dans `lr_explore_cli`.

## 0.75.0

J12 (partiel) : **parité de fourches** entre le backend m0boy de l'explorateur
et le pilote de fourches libretro de niveau B.
- `dp_lr_open_native` : backend de niveau B en processus (pas de `.so`), dont
  la table de trace et les images d'état viennent de l'appelant.
- `tests/test_lr_parity.c` : la machine GB m0boy est exposée derrière l'ABI de
  trace (un pas = une instruction, `force_branch` retourne la condition en
  modifiant le drapeau Z/C, observateurs exec/read/write/branch) et pilotée
  par `dp_lr_explore` ; la même machine est explorée par `dp_explore`
  (graine de reset seule, sans fermeture statique ni scan de pointeurs, sans
  forks IRQ/touches/P1). Résultat sur 11 fixtures générées (branch, loop,
  vblank, irq, copy1, copyx, unreach, jumptable, nsdata, pal, probes) : les
  ensembles de débuts d'opcode sont identiques (0 manquant, 0 en trop).
  Observation de l'outil sur ROM ROM-only de 32 KiB.
- Hors périmètre de la comparaison, dit tel quel : les vecteurs RST/IRQ
  (< $100, graines froides de l'explorateur, pas des fourches) et le padding
  exécuté (non enregistré par l'explorateur).
- Nouveau garde du pilote : plafond de fourches par site (`site_cap`, défaut
  2), compteur `capped_forks` rapporté par `deepeel lr explore` (code retour 3
  s'il est non nul) ; sans lui, une boucle à état changeant noyait la file.
- Reste : un vrai cœur patché hors dépôt, le rapport complet (typage, copies,
  longueurs d'instruction), cartes multi-banques (la parité ne couvre que les
  ROM 32 KiB sans bancs).

## 0.76.0

J13 (partiel) : fixtures NES (`fix_nes_branch.nes`, NROM 32 KiB : conditionnel
+ OAM DMA) et PC Engine (`fix_pce_branch.pce`, 16 Kio : MPR, conditionnel sur
WRAM, écriture VDC) générées par `tests/build_fixtures.py` ; la campagne
(`tools/campaign_fixtures.py`, aussi test `campaign_fixtures`) couvre
maintenant GB, MD, SMS, NES et PCE (45 runs). Pour NES/PCE la colonne « octets
connus » est la couverture observée, pas une classification complète ; les pas
(1 000 000 / 1 200 000) sont le mur du budget par chemin sur la boucle d'attente.
Observations de l'outil. Reste : ROMs réelles hors dépôt, audit de la matrice,
fixtures Game Gear/MSX/SG-1000.

## 0.77.0

J13 (partiel) : fixtures `fix_z80_branch.{sms,gg,sg,msx}` (même programme Z80 :
lecture RAM, conditionnel `jr z` aux deux issues, `out` VDP, boucle d'attente ;
en-tête « AB » pour MSX) générées par `tests/build_fixtures.py`. La campagne
compte 49 runs sur 8 plateformes (GB, MD, SMS, GG, SG-1000, MSX, NES, PCE),
0 échec. Pour les plateformes Z80 la colonne « octets connus » est la carte
complète (le padding et l'inféré y sont classés) ; les 20 000 000 de pas sont le
mur global consommé par la boucle d'attente. Observations de l'outil. Reste :
ROMs réelles hors dépôt, audit de la matrice §2.1.

## 0.78.0

J13 (partiel) : audit de la matrice §2.1 par `tools/audit_matrix.py` (aussi test
`audit_matrix`) : vérifie la forme (8 cellules par ligne, marques connues) et
produit `docs/AUDIT.fr.md` (totaux par plateforme et liste des 97 cellules
ouvertes ◐/✗ sur 39 techniques × 6 plateformes). Les marques sont celles du
document ; l'audit n'en remesure pas l'outil. Reste : campagne sur ROMs réelles
hors dépôt, et fermeture des cellules ouvertes listées.

## 0.79.0

NES : `--entry bank:addr` (répétable, 32 max) n'est plus une option morte.
Chaque entrée est une graine racine (reset, banque commutable et PC posés par
`dp_nesmach_enter`) ; NROM n'accepte que la banque 0, UxROM toute banque
valide, les cartes ponteuses (CNROM, AxROM) refusent. Le rapport indique
`entries: seeded N refused M` : un refus n'est jamais silencieux. Test
`nes_entry`. Cellule G3 NES de la matrice §2.1 : reste ◐ (`--seed-banks`
absent sur NES, seul `--entry` est acquis).

## 0.80.0

NES : `--seed-banks` sème chaque banque commutable à `$8000` (UxROM ; une
graine par banque, y compris la banque fixe ; sans effet sur NROM et refusé
par les cartes ponteuses, compté dans `entries`). Fixture `fix_nes_uxrom.nes`
(4 banques, CHR-RAM) : sans l'option 1 chemin / 1 section, avec 5 chemins /
4 sections. Test `nes_seed_banks`. Cellule G3 NES de la matrice §2.1 passée
à ✅. Observations de l'outil (`--max-steps 1000`, boucle d'attente).

## 0.81.0

NES : sondes de lecture manette (D10). Au premier `STA/STX/STY $4016` d'un site
(une visite par site, borné par la taille de la PRG), l'explorateur forke un
état par bouton isolé (A, B, Select, Start, haut, bas, gauche, droite) ; le
masque courant est sauté ; la déduplication par état exact élimine les
doublons. Rapport : `pad probes: N forks at M sites, refused K` ; `--no-p1-fork`
les désactive. Limite : le runtime NES ne lit que la manette 0 (port 1 sans
chemin de lecture), et les combinaisons de boutons ne sont pas sondées, donc
D10 NES reste ◐. Fixture `fix_nes_pad.nes`, test `nes_pad_probe` (16 forks sur
2 sites : strobe à 1 puis à 0).

## 0.82.0

NES : cibles indirectes observées (D12, partiel). Chaque `JMP ($xxxx)`
exécuté lit sa cible sur le bus (alias de page 6502 compris) ; sites et
couples (site, cible) distincts sont comptés, ensembles bornés à 65 536 couples
avec un compteur de débordement. Rapport : `indirect jumps: N sites, M
targets, overflow K`. Les cibles sont déjà exécutées par le chemin naturel ;
il n'y a pas encore de second passage qui les sème depuis d'autres états, d'où
◐. Fixture `fix_nes_ind.nes`, test `nes_indirect`.

## 0.83.0

NES : copies par boucle CPU (D4, partiel). Une écriture `$2007` (PPUDATA)
précédée, dans les 4 pas, d'une lecture de donnée PRG est une copie ROM→VRAM :
les octets contigus du même `pc` sont fusionnés en un seul enregistrement
(canal 3, champ `len`), les cellules source portent `DP_NES_COPIED`. Rapport :
`cpu loop copy bytes N` et `ch3 src … len L`. Limites : la destination est
l'adresse PPU au moment de l'écriture ; les boucles vers la RAM (WRAM/OAM par
le CPU) et les sources RAM ne sont pas suivies, d'où ◐. Fixture
`fix_nes_cpucopy.nes` (16 octets), test `nes_cpu_copy`.

## 0.84.0

NES : scan de padding et inférence de trous (S1/S7, partiels). Après
l'exploration, les plages d'un même octet non touchées (`$00`/`$FF` dès 8
octets, autres dès 32) sont du padding (`DP_NES_PAD`, classe `padding`) ; les
trous ≤ 3 octets entre cellules de code sont du code inféré, les trous ≤ 1024
adjacents à du padding du padding inféré, les autres trous ≤ 1024 adjacents à
du classé des données inférées. Ce sont des inférences, jamais des
observations (classes `inferred-*`). Rapport :
`padding N bytes; inferred code/data/padding`. Pas encore de tables de
pointeurs (S1 reste ◐). Test `nes_padding`.

## 0.85.0

NES : fermeture statique de flot (S2, partielle). Pour chaque instruction
exécutée dont la cible (`jmp`, `jsr`, branche) n'a jamais été exécutée,
l'explorateur décode linéairement depuis la cible jusqu'à un `jmp`/`rts`/`rti`/
indirect/jam et marque les cellules `DP_NES_STATIC` (classe `code-static`),
sans jamais les compter comme observées (la couverture « touched » les exclut,
ainsi que le padding). Une cible dans la fenêtre 16 Kio de la source se résout
dans la banque de la source ; les autres fenêtres utilisent le mapping final.
Bornes : une visite par cellule, 4096 instructions par balayage ; les
saturations sont comptées (`cap hits`). Rapport : `static closure: N bytes
from M roots, cap hits K`. Limites : pas de suivi de constantes (S3), pas de
tables de sauts (S4), les cibles inter-banques UxROM dépendent du mapping
final. Fixture `fix_nes_static.nes`, test `nes_static`.

## 0.86.0

NES : tables de pointeurs / de sauts (S1/S4, partielles). Autour d'une cellule
lue comme donnée, une suite d'au moins 2 mots 16 bits alignés dont chacun
pointe sur une instruction exécutée par un chemin est une table (classe
`table`, inférence, 256 entrées max par table). Résolution d'un mot : NROM
linéaire ; UxROM `$C000+` dans la banque fixe, `$8000–$BFFF` dans la banque de
la table ; autres cartes ignorées. Les cibles non exécutées ne sont pas
retenues (ancrage sur l'observé), donc une table dont les cibles n'ont jamais
tourné n'est pas vue. Rapport : `pointer tables: N tables, M bytes`. Fixture
`fix_nes_table.nes`, test `nes_table`.

## 0.87.0

NES : glissade de padding (D14, partielle). Un chemin qui exécute `$00` (brk)
ou `$FF` au début d'une plage de 8 octets identiques de la PRG a quitté le
code : il est coupé et compté (`padding cuts: N`), jamais silencieusement. Les
plages de `$EA` (nop) ne sont pas coupées (traînes de nop légitimes). Pas de
HALT sur 6502, donc pas de chien de garde équivalent : D14 reste ◐. Fixture
`fix_nes_slide.nes`, test `nes_slide`.

## 0.88.0

NES : accès aux registres par registre (D3). Les lectures et les écritures de
`$2000–$3FFF` (PPU, miroirs repliés sur `$2000–$2007`) et de `$4000–$401F`
(APU, DMA, manettes) sont comptées par registre (`io_reg_reads`,
`io_reg_writes`, 40 emplacements) ; le rapport imprime `io reads N` et une
ligne `reg $XXXX reads R writes W` par registre touché. Corrige l'ancien
compteur d'écritures, dont l'indice `(addr − $2000) & $3F` mélangeait le
registre `$2000` et `$4000`. Test `nes_ioreg`. Observations de l'outil (le
nombre de lectures suit les chemins explorés, pas une fréquence matérielle).

## 0.89.0

NES : identité ROM des films (J3). `dp_nes_tas_identity` compare le SHA-1 du
film (bk2) à celui de la ROM, fichier entier ou sans l'en-tête iNES de 16
octets (majuscules acceptées). Verdict : même ROM, ROM différente (le film est
rejoué quand même, avec un avertissement), ou SHA-1 non enregistré (fm2). Le
rapport imprime `tas identity: same ROM N, different ROM N, not recorded N`.
Test unitaire `test_tas_identity` dans `nes`.

## 0.90.0

NES : graines de vecteurs (G1, partielle). `--seed-vectors` ajoute comme
racines les cibles des vecteurs NMI (`$FFFA`) et IRQ/BRK (`$FFFE`), lus dans
la dernière banque (fixe sur UxROM). Une cible sous `$8000` est refusée et
comptée. Rapport : `vector seeds: N`. Le vecteur de reset reste la racine par
défaut ; les vecteurs dépendant d'une bascule de banque ne sont pas résolus.
Test `nes_seed_vectors`.

## 0.91.0

NES : `--evidence FILE` (O2, partielle). Écrit les plages de cellules PRG de
même drapeau, `banque début fin masque` (banques de 16 Kio, masque = drapeaux
de cellule : 01 naturel, 02 forcé, 04 lu en données, 08 copié, 10 IRQ,
20 padding, 40 échantillon, 80 statique), au même format que Sega. Les cellules
sans drapeau ne sont pas listées. `.cov` et romdata restent absents : le
moteur NES ne tient pas de compteurs de coups par cellule. Test `nes_evidence`.

## 0.92.0

NES : `--cov FILE` et `--romdata FILE` (O2). Le moteur tient désormais des
compteurs saturants par cellule PRG : exécutions de l'octet d'opcode
(chemins explorés et joués) et lectures de données. `.cov` : lignes
`banque offset drapeaux coups` (1 exécuté, 4 spéculatif, 8 donnée), même forme
que Sega ; romdata : `page coups` par page de 256 octets lue en données. Les
octets d'opérande d'une instruction portent 0 coup (seul l'opcode compte).
Observations de l'outil, pas des mesures matérielles. Test `nes_cov`.

## 0.93.0

NES : frères de copie (S5, partielle). Une copie ROM→VRAM/OAM d'au moins 16
octets (OAM DMA : 256 ; boucle CPU : longueur coalescée) prouve que sa source
est de la donnée. Si l'adresse CPU de la source est un mot d'une table lue en
données, les autres entrées sont les sources du même chargeur : elles
reçoivent la longueur observée (bornée à la banque de 16 Kio sur UxROM) et la
classe `inf-data`. Au plus 64 entrées par table (saturation comptée), plages
sur code naturel refusées et comptées, l'observation gagne toujours. Rapport :
`copy siblings: N tables; N ranges (N bytes); N refused…; N tables cut at the
cap`. Fixture `fix_nes_sibling.nes`, test `nes_sibling`. Reste ◐ : pas les
copies DMC, pas de résolution pour les mappeurs à pont (1/3/4/7).

## 0.94.0

NES : second passage (G4, partielle). `--second-pass` : après le premier
drainage, les cibles des `jmp`/`jsr`/branches exécutés que nul chemin n'a
exécutées (les racines de la fermeture statique) sont entrées comme racines
forcées (banque de la cible dans la fenêtre `$8000–$BFFF`, banque fixe
au-delà), puis la file est drainée une seconde fois sous le même budget total.
Au plus 256 graines ; refus d'entrée, racines au-delà du plafond et graines
sont comptés : `second pass: N seeds, N refused, N roots over the cap`.
Sur `fix_nes_static.nes` (2 pas) la racine statique devient exécutée (forcée)
et la fermeture statique n'a plus de racine. Reste ◐ : un seul second passage,
pas de budgets en cascade, indirects non semés. Test `nes_second_pass`.

## 0.95.0

NES : `--spool FILE` et `--resume FILE` (F1, partielle). Alias de forme Sega
sur le lot disque existant : `--spool` = `--lot` (débordement du parc et
restes d'un mur écrits sur disque), `--resume` = `--lot` + `--lot-drain`
(seuls les états sauvegardés tournent, sans racine). Un run à mur de 3 pas
laisse 1 état ; `--resume` le relit et vide le lot. Reste ◐ : la file reste
bornée (avec parc), l'ensemble de déduplication n'est pas persisté entre
runs. Test `nes_spool_resume`.

## 0.96.0

NES : arbre de choix (`--tree FILE`, F2, partielle). Un nœud par état mis en
file (racine de reset, entrée `--entry`, vecteur, fourche de branche, fourche
NMI, sonde manette, graine du second passage), rattaché au chemin qui l'a
mis en file, avec son issue : terminé, évincé par déduplication, déversé sur
le lot disque, ou abandonné au budget (jamais silencieux). Format binaire
`DPTZ` version 2, identique à Sega : en-tête (magie, version, nombre), puis
par nœud `parent u32, site u32, pc u16, kind u8, issue u8`. Le champ `site`
vaut `0xFFFFFFFF` (cellule d'entrée non renseignée côté NES) ; le rapport
imprime `choice tree: N nodes`. Test `nes_tree` : 5 nœuds, 72 octets sur
`fix_nes_branch.nes`. Reste ◐ : pas de reprise de l'arbre entre runs.

## 0.97.0

NES : provenance des octets de RAM (S3, partielle). Chaque écriture en RAM
(`$0000–$07FF`) faite dans les 4 pas qui suivent une lecture de donnée PRG
retient la cellule PRG d'origine (dernier écrivain, tous chemins confondus :
approximation, pas une provenance par chemin). Un `jmp ($zp)` dont les deux
octets de pointeur viennent de deux cellules PRG consécutives désigne un mot
de table de sauts ; avec `--second-pass`, les mots voisins de la table
(64 par côté) qui pointent sur de la PRG non exécutée deviennent des racines
forcées du second passage (bornées par le plafond de 256 graines, compté).
Rapport : `provenance: N jump-table words traced from PRG reads, N roots
seeded`. Fixture `fix_nes_prov.nes` (table `$8020,$8030,$8040`, seule la
première prise : 2 racines semées), test `nes_provenance`. Reste ◐ : pas de
suivi de constantes arithmétiques, pas de provenance par chemin ni de
propagation registre→registre au-delà de la lecture immédiate.

## 0.98.0

NES : dispatch par vues de banques (G2, partielle, UxROM). `--bank-dispatch`
(implique `--second-pass`) : dans la banque fixe, une suite d'au moins 3 mots
alignés dont l'octet haut tombe en `$80–$BF` est une table de dispatch ; chaque
cible distincte est entrée dans chaque vue de banque dont les octets s'y
décodent en code (6 instructions sans jam, pas une plage de 8 octets
identiques) ; les vues refusées sont comptées. Bornée par le plafond de 256
graines du second passage. Rapport : `bank dispatch: N tables, N seeds, N bank
views refused (not code)`. Fixture `fix_nes_dispatch.nes` (3 cibles × 4
banques : 7 graines, 5 vues refusées), test `nes_bank_dispatch`. Reste ◐ :
UxROM seulement, pas de tables hors banque fixe, pas de vue à bascule dynamique.

## 0.99.0

NES : éviction par contexte grossier (C2, partielle). `--ctx-cap N` : un état
qui a passé la dédup exacte mais dont le contexte (pc, A/X/Y/S/P, registres de
mapper ; RAM et horloges exclues) a déjà été admis N fois est clos sans être
exécuté, compté (`context eviction: N states closed`) et marqué évincé dans
l'arbre. Désactivée par défaut. Ce n'est pas l'éviction GB : il n'y a pas de
liveness par section, donc un chemin dépendant de la RAM peut être coupé à
tort — d'où l'option explicite. Fixture `fix_nes_ctx.nes` (boucle qui ne
varie que par la RAM), test `nes_ctx_cap`.

## 0.99.1

NES : D14 pinglé. Le 6502 n'a pas d'instruction HALT ; son équivalent est le
jam (famille KIL), qui verrouille le CPU. L'explorateur y clôt le chemin et le
compte (`faults`). Fixture `fix_nes_jam.nes` (`LDA #1 ; KIL`) : 2 pas, 1 faute,
test `nes_jam`. Avec la glissade de padding (0.89.0), la cellule D14 NES passe ✅.

## 0.99.2

PCE : identité ROM des films (J3). `dp_pce_tas_identity` compare le SHA-1
enregistré par le film (BK2 `HeaderTable`/`SHA1`) à celui de l'image, ou de
l'image privée de son en-tête de 512 octets. Le rapport affiche
`tas identity: N same ROM, N different, N unrecorded` et un film d'une autre
ROM est signalé sur stderr. Test unitaire dans `test_pce`. Un film d'une autre
ROM est quand même rejoué (comme sur NES) : l'identité informe, elle ne bloque pas.

## 0.99.3

Correction de la matrice (aucun changement de code) : PCE F3 et F1 étaient
notées ✗ alors que `--jobs 2` par instances `dp_pce2_` (0.56, `test_jobs`) et
le lot disque avec parc (`--lot`, `--lot-drain`) existent. Elles passent ◐ avec
leur reste explicite : pas de file de fourches partagée entre instances, pas
de `--resume` ni de file croissante côté PCE.

## 0.100.0

PCE : `--evidence FILE` (O2, partielle). Même format que NES : plages de
cellules de même masque (`01` code naturel, `02` forcé, `04` donnée, `08`
copiée, `10` IRQ, `20` padding, `40` statique, `80` table), banques physiques
de 8 KiB. Fixture `fix_pce_branch.pce`, test `pce_evidence` (la plage forcée
`0018–001A` est épinglée). Pas de `.cov` ni de romdata côté PCE : il n'y a pas
de compteurs de coups par cellule.

## 0.101.0

PCE : coupe de glissade de padding (D14, partielle). Un chemin naturel ou
forcé qui arrive sur 8 octets identiques `$00`/`$FF` de la ROM est coupé et
compté (`padding cuts: N`) ; avant, il les exécutait comme du code jusqu'au
plafond de pas. Les opcodes illégaux étaient déjà coupés (`illegal_cuts`).
Fixture `fix_pce_slide.pce` (`LDA #1 ; JMP $E020` vers une plage de zéros :
2 pas, 1 coupe), test `pce_slide`. Reste ◐ : pas de chien de garde HALT/WAI
attribué, et les sessions de jeu (`play`) ne coupent pas.

## 0.102.0

PCE : `--entry ADDR` (G3, partielle), jusqu'à 16 fois. Chaque adresse démarre
un chemin forcé depuis l'état de mise sous tension (mapping MPR du reset :
toutes les pages sur la banque 0). Une adresse hors ROM est refusée et
comptée. Rapport : `entries: N seeded, N refused`. Nouveau pont
`dp_pce_set_pc`. Test `pce_entry`. Reste ◐ : pas de `--seed-banks`, pas
d'entrée dans une autre vue de banque (il faudrait fixer les MPR).

## 0.103.0

PCE : `--ctx-cap N` (C2, partielle), même principe que NES (0.99.0). Un état
qui passe la dédup exacte mais dont le contexte (A/X/Y/S/P, pc, 8 MPR, masque
d'IRQ ; RAM et horloges exclues) a déjà été admis N fois est clos, compté
(`context eviction: N states closed`). Désactivée par défaut ; pas de liveness
par section, donc un chemin dépendant de la RAM peut être coupé à tort.
Fixture `fix_pce_ctx.pce` (WRAM en MPR1, boucle ne variant que par la RAM :
1 état clos avec `--ctx-cap 3`, aucun sans), test `pce_ctx_cap`.

## 0.104.0

MD : `--entry ADDR` (G3, partielle), jusqu'à 16 fois. Chaque adresse (ROM,
paire) est empilée comme un état forcé depuis la machine de mise sous
tension ; une adresse impaire ou hors ROM est refusée et comptée. Rapport :
`entries: N seeded, N refused`. Test `md_entry` sur `fix_md_loop.md` : sans
entrée 0 octet exécuté par fourche, avec `--entry 0x2f0` des milliers (le
code est la plage de zéros exécutée comme `ori`). Reste ◐ : pas de
`--seed-banks` (mapper SRAM/bankswitch SSF2), pas d'entrée dans une vue
de banque.

## 0.104.1

Correction de la matrice (aucun changement de code) : MD F1 (lot disque,
`--lot-drain`, parc `parked`) et MD O2 (`--evidence`) existent déjà ; elles
passent ◐ avec leur reste explicite (pas de `--resume`, pas de `.cov` ni
romdata).

## 0.105.0

PCE : frères de copie (S5, partielle). Un mot de table de la ROM (cellule lue
comme donnée) qui nomme la source d'une copie VDC par bloc d'au moins 16
octets désigne une table de flux ; les mots voisins de la même fenêtre qui
pointent sur des cellules non classées de la même page sont typés `inferred
data` sur la longueur de la copie (jusqu'à 64 entrées par table, saturation
comptée en `table caps`). Cela corrige aussi le typage `inferred padding` qu'une
plage isolée entre deux zones de padding recevait. Rapport : `copy siblings: N
tables, N entries, N bytes typed, N table caps`. Fixture `fix_pce_sibling.pce`
(table de 3 mots, 1 copie, 2 frères de 32 octets : 64 octets), test
`pce_sibling`. Reste ◐ : tables dans la même page que la cible seulement, pas
de copies CPU→VCE ni de tables inter-banques.

## 0.106.0

PCE : cibles indirectes observées (D12, partielle). `jmp (abs)` et
`jmp (abs,X)` lisent leur cible sur le bus vivant ; les sites et les paires
(site, cible) distinctes sont comptées, bornées à 65 536 paires avec
`overflow` rapporté. Rapport : `indirect jumps: N sites, N targets, overflow N`.
Fixture `fix_pce_ind.pce` (deux sauts, deux cibles), test `pce_indirect`.
Comme sur NES, la cellule reste ◐ : les cibles sont observées, pas semées en
second passage.

## 0.107.0

PCE : provenance de constantes (S3, partielle). Un store (`sta/stx/sty`,
zéro-page ou absolu) qui suit de moins de 4 pas une lecture de donnée ROM
retient la cellule source pour l'octet de WRAM visé ; un `jmp (abs)` /
`jmp (abs,X)` dont le pointeur est en WRAM et dont les deux octets viennent de
cellules ROM consécutives compte un mot de table (`provenance: N jump-table
words traced from ROM reads`). Fixture `fix_pce_prov.pce`, test
`pce_provenance`. Reste ◐ : comptage seulement, pas de graine de second
passage pour les cibles, pas de suivi à travers registres ni piles.

## 0.108.0

MD : cibles indirectes observées (D12, partielle). Un `jmp`/`jsr` sans cible
statique (An, (d,An), (An,Xn)) enregistre le pc suivant réellement exécuté ;
sites et paires (site, cible) distinctes comptés, bornés à 65 536 paires
(`overflow` rapporté). Rapport : `indirect jumps: N sites, N targets, overflow
N`. Fixture `fix_md_ind.md`, test `md_indirect`. Reste ◐ : observation, pas de
second passage.

## 0.109.0

MD : coupe de padding (D14, partielle). Avec `--cut-padding`, un chemin qui
exécute un mot nul (`ori.b #0,d0`) dont les 16 octets suivants sont tous nuls
est arrêté et compté (`padding cuts: N`). Désactivée par défaut : les tests
`md_explore` épinglent des comportements qui traversent du padding. Fixture
`fix_md_zeros.md`, test `md_padding`. Reste ◐ : option, pas de glissade `$FFFF`
(déjà une faute d'opcode) ni de HALT/STOP attribué.

## 0.110.0

MD : frères de copie (S5, partielle). Un longword de table de la ROM (lu
comme donnée) égal à la source d'une copie DMA ROM→VRAM d'au moins 16 octets
désigne une table de flux ; les entrées voisines (paires, ≥ `$200`, dans la
ROM, vers des octets non observés ; 64 max par table, saturation en `table
caps`) sont comptées comme flux frères de même longueur. Rapport : `copy
siblings: N tables, N entries, N bytes, N table caps`. Fixture `fix_md_sib.md`,
test `md_sibling`. Reste ◐ : comptage seulement (pas de typage par octet dans
la carte), copies 68000 vers VRAM par CPU non traitées.

## 0.111.0

PCE : arbre de choix (F2, partielle). `--tree FICHIER` écrit l'arbre commun
`DpTree` : chaque état mis en file est un choix (parent = chemin qui l'a
produit) clos avec son issue : `done` (chemin joué), `merged` (déjà vu),
`capped` (éviction `--ctx-cap`), `spooled` (disque), `budget` (restant à l'arrêt
global). Rapport : `choice tree: N nodes`. Test `pce_tree`. Reste ◐ : site de
branchement non renseigné, pas de reprise depuis `tree.bin`, états repris du
lot sans nœud.

## 0.112.0

MD : arbre de choix (F2, partielle). `--tree FICHIER` écrit l'arbre commun
`DpTree` : chaque état poussé (fork, entrée, IRQ) est un choix de parent le
chemin qui l'a produit, clos en `done`, `spooled` (lot disque) ou `budget`
(restant à l'arrêt). Rapport : `choice tree: N nodes`. Test `md_tree` (dbcc :
2 forks, 3 nœuds). Reste ◐ : site de branchement non renseigné, pas de reprise
depuis le fichier, états repris du lot sans nœud.

## 0.113.0

MD : éviction par contexte grossier (C2, partielle). `--ctx-cap N` : le
contexte d'un état poussé est (pc, D0–D7, A0–A7, SR, genre d'IRQ), RAM exclue ;
la k-ième admission d'un contexte est la clé `hash(ctx, k)` d'un `DpHashSet`, et
au-delà de N l'état est clos et compté (`context eviction: N states closed`).
Désactivée par défaut. Le compteur peut compter plusieurs fois la même
tentative de pad-fork rejouée sur un site de boucle (bornée par le budget de
pas). Test `md_ctx_cap` (`fix_md_pad` : 5 chemins sans cap, 2 avec cap 1).
Reste ◐ : pas de liveness par section.

## 0.114.0

PCE : second passage (G4, partielle). `--second-pass` : après le drainage, les
successeurs statiques non exécutés d'instructions exécutées (fall-through,
branchement, saut, appel, dans la même fenêtre) sont semés comme chemins forcés
depuis la machine de mise sous tension, la page ROM étant mappée sous la
fenêtre (`dp_pce_enter`) ; le drainage reprend jusqu'à épuisement des graines.
Borné à 256 graines au total, refus (page non mappable) et saturation
rapportés : `second pass: N seeds, N refused, N capped`. Test `pce_second_pass`
(`fix_pce_slide` : 1 graine). Reste ◐ : pas de graines depuis les tables de
saut (G2 PCE), pas de semis indirect, le mapping des autres fenêtres est celui
de la mise sous tension.

## 0.115.0

MD : second passage (G4, partielle). `--second-pass` : les plages d'octets
exécutés sont parcourues instruction par instruction ; les cibles statiques
(BRA/BSR/Bcc/DBcc/JMP/JSR absolus) et la suite en fin de plage qu'aucun chemin
n'a atteintes (paires, ≥ `$200`, dans la ROM) sont semées comme chemins forcés
depuis la machine de mise sous tension ; le drainage reprend jusqu'à épuisement
des graines, 256 au total (`second pass: N seeds, N refused, N capped`). Test
`md_second_pass` (`fix_md_fork_fault` : 1 graine, 14 → 3584 octets exécutés,
la graine glisse dans le padding nul : c'est là que `--cut-padding` sert).
Reste ◐ : pas de semis depuis les tables (G2 MD) ni les cibles indirectes.

## 0.116.0

PCE : dispatch par vues de pages (G2, partielle). `--bank-dispatch` : une suite
d'au moins 3 mots alignés (≥ 3 distincts) dont les trois bits hauts désignent
une même fenêtre CPU est une table candidate ; chaque cible est entrée sous
chaque page ROM où 6 instructions se décodent sans opcode indéfini ni suite de
8 octets identiques, puis semée comme chemin forcé (plafond de 256 graines
partagé avec `--second-pass`). Rapport : `bank dispatch: N tables, N seeds, N
refused views`. Test `pce_bank_dispatch` (`fix_pce_disp` : 1 table, 3 graines,
3 vues refusées). Reste ◐ : le mapping des autres fenêtres est celui de la mise
sous tension, tables en pile/zéro-page non lues.

## 0.117.0

MD : tables de dispatch (G2, partielle). `--bank-dispatch` : une suite d'au
moins 3 mots longs alignés, tous pairs, ≥ `$200` et dans la ROM (≥ 3 distincts),
est une table candidate de pointeurs de code ; chaque cible non exécutée dont
les 6 premières instructions se décodent (sans suite de 8 octets identiques)
est semée comme chemin forcé (plafond de 256 graines partagé avec
`--second-pass`). Rapport : `dispatch tables: N tables, N seeds, N refused
targets`. Test `md_dispatch` (`fix_md_disp` : 1 table, 3 graines, 2 → 20 octets
exécutés). Reste ◐ : tables d'offsets 16 bits relatifs, tables en RAM.

## 0.118.0

MD : `--jobs 2` (F3, partielle). Le moteur MD (machine m0boy, explorateur) est
global au processus : la pile est recompilée une seconde fois, chaque symbole
défini préfixé `dp_md2_` (objcopy, comme PCE/Sega). Partage par entrées
explicites : l'instance secondaire saute le chemin de mise sous tension et prend
les `--entry` impairs, la primaire garde le chemin natif (film, fourches,
rejeux) et les `--entry` pairs ; la primaire joint ensuite les observations
brutes de la secondaire (drapeaux, lectures, compteurs, copies, lecteurs,
sites de faute, banques Z80) avant les passes de frères et les comptes
d'octets : le rapport décrit l'union. Il faut au moins 2 `--entry` (sinon
message et une seule instance). Le second passage et le dispatch ne tournent
que sur la primaire (ils demandent l'union). Rapport : `jobs: 1 secondary
instance folded`. Test `md_jobs` (rapport identique à `--jobs 1` hors cette
ligne). Reste ◐ : pas de file partagée ; les fourches d'une instance ne sont
pas redistribuées à l'autre.

## 0.119.0

NES : `--jobs 2` (F3, partielle). La pile NES (machine, explorateur) est globale :
elle est recompilée une seconde fois, chaque symbole défini préfixé `dp_nes2_`
(objcopy, comme PCE). Partage par phase : l'instance secondaire prend les
sessions TAS / `--play` et draine les points de contrôle qu'elles laissent ; la
primaire draine l'arbre de fourches de la mise sous tension, puis joint les
observations brutes de la secondaire (drapeaux PRG et CHR, compteurs d'exécution
et de lecture, registres, journaux) avant les sections et la clôture statique :
le rapport décrit l'union (tuiles CHR recomptées sur l'union). Il faut `--tas` ou
`--play` (sinon message et une seule instance). Rapport : `jobs: 1 secondary
instance folded`. Test `nes_jobs` (même résumé que `--jobs 1` hors cette ligne).
Reste ◐ : pas de file partagée ; les journaux de copies sont fusionnés par site
(les occurrences par événement diffèrent de l'exécution à une instance).

## 0.120.0

NES : recherche de nouveauté, Go-Explore (J4, partielle). `--novelty STEPS`
(`--novelty-frames N`, `--novelty-archive N`, `--novelty-cells`) : une archive
d'instantanés compressés ; chaque essai repart d'une cellule choisie parmi huit
tirées au hasard (gain par essai, profondeur, racine carrée des tirages) et joue
des touches aléatoires (pas de directions opposées). Avec `--novelty-cells`, une
nouvelle empreinte d'écran grossière (tuiles de nametable ÷ 8 échantillonnées,
défilement grossier, nametable choisie : `dp_nesmach_screen_key`) ou de
nouveaux octets PRG exécutés archivent la cellule ; les vies sont détectées sans
connaissance du jeu (octet de RAM ≤ 9 qui ne baisse que de 1 à 200 images
d'écart) et les cellules archivées peu avant une mort sont condamnées. Les 64
cellules les plus récentes amorcent la file de fourches (dédup d'état exact).
Rapport : `novelty: depth N frames, N trials, …`. `--jobs 2` donne cette phase
à la secondaire. Test `nes_novelty`. Reste ◐ : le mode humain et la reprise
d'archive entre exécutions, la clé d'écran ne voit pas les sprites.

## 0.121.0

Mega Drive : recherche de nouveauté, Go-Explore (J4, partielle). Mêmes options
que NES/PCE : `--novelty STEPS`, `--novelty-frames`, `--novelty-archive`,
`--novelty-cells`. Archive d'instantanés compressés, essais à touches
aléatoires (pas de directions opposées) pilotés par le crochet d'image ;
nouvelle empreinte d'écran (`dp_mdmach_screen_key` : noms de plans A/B, tuile
÷ 8 une sur quatre, défilement ÷ 32) ou nouveaux octets ROM exécutés archivent
la cellule ; vies détectées dans la RAM de travail sans connaissance du jeu ;
les 64 cellules les plus récentes amorcent la file de fourches. Garde : 8
essais consécutifs sans aucune image (ROM sans boucle d'image) arrêtent la
phase et incrémentent `stalled`, rapporté. Rapport : `novelty: depth N frames,
… N stalled`. Test `md_novelty`. Reste ◐ : sprites absents de la clé, pas de
mode humain, pas de reprise d'archive, pas de `--jobs` pour cette phase
(l'instance secondaire ne la joue pas).

## 0.122.0

Mega Drive : `--watch [FPS]` et `--watch-dump FILE` (O3, partielle). Le crochet
d'image de l'explorateur rend le VDP (`dp_mdmach_render`, 320×224 ARGB) toutes
les 60/FPS images et publie la copie dans un tampon commun
(`src/gui/fbwatch.[ch]`, mutex : aucun état de machine n'est partagé avec le
thread de la fenêtre). La fenêtre SDL2 affiche la dernière image
(`dp_fbwatch_*`, Échap ou fermeture) ; sans SDL2 un message l'indique.
`--watch-dump` écrit la dernière image en PPM (utilisable sans écran ; testé :
`md_watch_dump`). Rapport : `watch: N frames published`. Le tampon est
indépendant de la plateforme : NES/PCE n'ont qu'à publier. Reste ◐ : pas de
bandeau d'état (vitesse, film), l'instance secondaire de `--jobs` ne publie
pas, NES/PCE/J5 (`.sta`, mode humain) non faits.

## 0.123.0

NES et PCE : `--watch [FPS]` et `--watch-dump FILE` (O3, partielle), sur le
tampon commun de 0.122.0. NES : le panneau 160×128 du PPU
(`dp_nesmach_watch_enable`/`dp_nesmach_render`, RGB565 → ARGB) ; le rendu n'est
activé que sous `--watch`. PCE : le pas-à-pas remplaçait la boucle de lignes de
`pce_frame` sans rangées d'affichage ; `emit_row` les rétablit (première ligne
active, VCE appliquée) et un crochet d'image publie la copie (`dp_pce_render`,
256 ou 352 de large). L'image publiée est celle du dernier chemin exécuté
(un chemin forcé peut dessiner autrement que le chemin naturel). Fixture
`fix_nes_picture.nes` (palette, tuiles, rendu actif) ; tests `nes_watch_dump`,
`pce_watch_dump` (le fixture PCE n'active pas l'affichage : on ne vérifie que le
flux d'images et le format). Reste ◐ : pas de bandeau d'état, `--jobs`
secondaire sans publication, image PCE jamais vérifiée sur un vrai affichage.

## 0.124.0

NES, PCE, MD : `--export-state FILE` (J5, partielle). Avec `--novelty`, la
cellule d'archive la plus profonde (images depuis la mise sous tension) est
écrite telle quelle dans un fichier `DPST` (`src/core/statefile.[ch]`) :
en-tête de 36 octets (magie, version 1, plateforme, CRC-32 et taille de la ROM,
profondeur, taille du blob, taille compressée) puis le blob zlib de la machine.
C'est le format interne de deepeel (la machine m0boy recompilée de la
plateforme) : aucun émulateur tiers ne le lit, ce n'est donc pas encore un
`.sta` de convertisseur. Rapport : `state exported: deepest cell, N frames`.
Test `export_state` (en-tête, taille décompressée, profondeur > 0 sur les trois
plateformes). Reste ◐ : mode humain, rechargement du fichier (reprise), format
d'émulateur. Sans `--novelty`, rien n'est écrit.

## 0.125.0

Mega Drive : `--exact-dedup` (C3, partielle). `dp_mdmach_state_hash` hache la
machine sans ses horloges, son audio ni ses compteurs (registres, RAM, VRAM,
VSRAM, CRAM, registres VDP, RAM Z80, SRAM, pad, lignes) ; une fourche dont le
hachage (avec pc d'entrée et nature d'interruption) a déjà été empilé est
abandonnée et comptée : `exact dedup: N forks dropped`. Sur `fix_md_pad_effect`
95 fourches de moins, couverture exécutée identique (test `md_exact_dedup`).
Le coût est un hachage d'environ 200 Kio par fourche : option désactivée par
défaut. Reste ◐ : l'ensemble n'est pas persisté (`exact.bin`), un ensemble plein
n'est pas reporté (il grossit), le Z80 interne n'est pas dans le hachage.

## 0.126.0

Mega Drive : inférence de voisins S7 (partielle). Après l'exploration, les
plages non observées d'un même octet (00/FF dès 8 octets, autres dès 32) sont
du remplissage inféré ; un trou de 3 octets au plus entre deux octets exécutés
est du code inféré ; un trou de 1024 octets au plus voisin d'octets observés est
de la donnée inférée. Le résultat vit dans `inferred`, jamais dans `flags` : une
inférence ne masque pas une observation. Ligne de rapport `map inference (S7,
not observations)`. Reste ◐ : pas de carte `.map` classée ni de rendu PNG pour
le MD (O1), donc l'inférence n'est visible que par ses compteurs.

## 0.127.0

Mega Drive : `--map` écrit désormais une carte classée, `md map v1`, un chiffre
par octet de ROM, mêmes classes que le NES (`code-natural`, `code-forced`,
`data-copied` pour DMA/VRAM, `data-read`, puis les trois inférences S7). Avant,
le fichier était un vidage brut des drapeaux. Une inférence ne remplace jamais
une observation. Reste ◐ : pas encore de rendu PNG, JSON ni heat pour le MD.

## 0.128.0

`deepeel maprender ROM in.map out.png --sys md` accepte une carte `md map v1`
(et `nes map v1`) : chaque chiffre de classe est converti en plages sur la ROM
entière, fenêtrées par 16 Kio comme pour les plateformes Z80, puis rendues par
le moteur de carte commun. Le MD a donc sa carte PNG. Reste ◐ pour O1 MD :
pas de JSON de synthèse ni de carte de chaleur.

## 0.129.0

Mega Drive : `--summary FILE` écrit un profil JSON compact de la run : octets
par classe de la carte (somme égale à la taille de la ROM), part connue,
compteurs de recherche (pas, chemins, fourches) et de saturation
(`sat_total/path/visit/queue/site`). Observations de l'outil, pas des mesures
de matériel. Reste ◐ pour O1 MD : pas de carte de chaleur.

## 0.130.0

Mega Drive : `--heat FILE` (O1). Chaque début d'instruction exécuté par un
chemin **naturel** (jamais par une fourche) incrémente un compteur par octet de
ROM ; le fichier `md heat v1` liste, par zone de 256 octets, le nombre
d'instructions jouées. Même sémantique que la chaleur GB : l'usage joué, pas la
couverture d'exploration. La cellule O1 du MD passe ✅ : carte classée, PNG,
JSON et chaleur sont tous là (fixtures seulement, aucune ROM réelle essayée).
Limite : avec `--jobs 2` l'instance secondaire ne reverse pas ses compteurs de
chaleur ; la chaleur ne reflète que l'instance principale.

## 0.131.0

Deux changements décidés par le propriétaire : la couverture prime sur le temps
et les ressources.

- **Code exécuté en WRAM (GB).** Les écritures en WRAM alimentent le traqueur
  de copies ; une boucle ROM→WRAM verbatim est enregistrée (`-> wram`). Quand le
  pc est dans cette plage WRAM, l'instruction compte comme exécutée aux octets
  source de la ROM (`exec_wram_rom`, ligne `outside-rom exec (N traced to ROM
  copy sources)`). Avant, ce code était seulement compté. Test `wram_exec_trace`
  (fixture `fix_wramexec`). Limite : seulement les copies verbatim observées ;
  un code WRAM construit autrement (décompression, patch) reste non rattaché.
- **`--unbounded`.** Aucun plafond de forks par site, de chemins, de pas, de
  file, de spool, ni arrêt sur plafond mémoire. La file qui déborde, la zone
  d'attente pleine et l'échelle de paliers épuisée écrivent dans `spool.bin`
  (`<sortie>.state`, créé si absent), relu quand la file se vide. Le pruning
  « deux côtés déjà couverts » est conservé. Test `unbounded_spool` : file de
  taille 1, 21 états écrits puis relus, 0 débordement, même résidu que sans
  budget.

Mise en garde mesurée : sans le pruning « couvert », un essai sur
`fix_branch.gb` a écrit plusieurs Gio de spool en 20 s (quota tmpfs atteint) :
l'espace d'états à compteurs de données est infini. `--unbounded` s'arrête donc
à l'épuisement ou à SIGINT (reprise par `--resume`), pas forcément vite, et il
faut un disque en face. Je n'ai pas relancé Zelda en `--unbounded` : la
campagne reste à faire (J13).

## 0.132.0

MD : couche statique S1/S2 sans machine (`md_static_scan`), étiquetée à part des
observations. S1 : padding (≥ 8 octets `00`/`FF`, classe 8) et tables de
pointeurs (≥ 4 longs grand boutiste pairs, dans la ROM, ≥ 3 valeurs distinctes,
classe 7). S2 : depuis chaque plage exécutée, suivi de BRA/Bcc/DBcc/JMP/JSR/BSR
et du fall-through des instructions non terminales sur octets non exécutés
(classe 3 `code-static`) ; après BSR/JSR la confiance est perdue (idiome des
données en ligne) : le fall-through n'est pas suivi et le rapport le compte
(`calls with lost confidence`). L'inférence S7 ne recouvre jamais cette couche.
Ligne de rapport `static layer (S1/S2, no machine)`. Test `md_static_layer`
(fixture `fix_md_static`, `--fork-cap 0`). Non validé sur ROM MD réelle : voir J13.

## 0.133.0

Le spool disque (`spool.bin`) écrit désormais des enregistrements zlib de taille
variable (`DPSZ`) ; les anciens enregistrements bruts (`DPSR`) restent lisibles.
Raison : une run `--unbounded` sur Mario Land 2 a écrit 7,7 Gio de spool en moins
de 4 minutes (limite `ulimit -f` atteinte, SIGXFSZ) ; les images machine sont
presque toutes des zéros. Sur la fixture `fix_branch.gb`, 21 états tiennent en
5,5 Kio. La reprise recompte les enregistrements entiers en parcourant les
en-têtes. Le débit réel de croissance sur ROM réelle est à mesurer (J13).

## 0.134.0

GB S4 : à chaque `jp hl` exécuté, si un `ld hl,nn` exécuté le précède de moins
de 24 octets, la table de mots à `nn` (≤ 64 entrées, adresses ROM, instruction
légale, hors padding, même banque que le saut) devient des racines de la
fermeture statique. Ligne de rapport `S4 operand tables of executed JP HL`.
Test `gb_jp_table` (fixture `fix_jptable`). Limite : seul le motif `ld hl,nn`
proche est reconnu ; une base calculée (`add hl,de` depuis une autre origine)
n'est pas suivie.

## 0.135.0

MD C1 : le rapport donne `sections: N executed runs, R required (natural path), F
forced only` (une section = plage exécutée maximale ; requise si un octet a
tourné sur le chemin naturel) et le `--summary` JSON ajoute `sections` et
`sections_required`. Test `md_sections`. Pas de liveness par section.

## 0.135.1

Correctif : interblocage (ordre de verrous inversé) entre `queue_push` (verrou du
pool puis du spool) et `spool_feed` (spool puis pool) avec `--jobs 2` et un
spool non vide. Constaté sur Zelda et Mario Land 2 en `--unbounded` : les deux
processus dormaient à 1 % CPU, sans écriture, après 8 min. `spool_feed` prend
maintenant le pool avant le spool.

## 0.135.2

Correctif : la croissance du pool partagé (`--jobs 2`) faisait un `realloc` sans
réordonner l'anneau ; une file enroulée (tête ≠ 0) était brouillée, et les
nouveaux emplacements non remis à zéro. Observé sur Zelda en `--unbounded` :
SIGSEGV dans `dp_mach_load`, le pointeur d'image contenait des octets d'image.
L'anneau est recopié dans l'ordre logique, tête à 0, reste mis à zéro. Bug
antérieur à `--unbounded`, déclenché bien plus souvent par lui.

## 0.136.0

But final du projet : la recompilation statique complète, sans interpréteur
annexe. Un octet exécuté en RAM sans trace dans l'archive obligerait le binaire
recompilé à embarquer un interpréteur ; tout code exécuté doit donc être connu.

- **Archive du code exécuté en RAM** (`src/explore/rtcode.c`) : chaque
  instruction distincte exécutée à pc ≥ $8000 (WRAM, écho, VRAM, HRAM) est
  gardée avec ses octets, une entrée par variante `(pc, octets)` — un emplacement
  réécrit donne plusieurs variantes (code polymorphe). Compteur d'exécutions et
  index ROM de la copie verbatim quand elle existe (`-1` = code généré, sans
  source ROM). Ligne de rapport « runtime code archive », option
  `--rtcode FILE` (une ligne `pc octets hits rom_index`).
- **Correctif drain parallèle** (`--jobs N`) : un pool momentanément vide
  terminait le worker même quand le spool contenait encore des enregistrements
  (lot entièrement rejeté par la dédup à la reprise) ; Zelda s'arrêtait ainsi
  après 3 min avec 1,24 M d'états en attente. Le drain ne finit plus que
  lorsque tous les threads sont inactifs, le pool vide et le spool épuisé.
- Le piège « BUG NULL write in ring window » ne s'applique plus aux graines
  prioritaires (faux positifs).

## 0.136.1

L'archive du code exécuté en RAM compte les variantes qui réécrivent une
instruction déjà vue à la même adresse (code auto-modifiant ou polymorphe) :
ligne « … N rewrote an earlier instruction at the same address ». Sur la
fixture `fix_wramexec`, 1 réécriture (`ld a,$00` devenu `ld a,$42`).

## 0.137.0

Code généré en RAM sans copie verbatim (décodé, XOR, décompressé) : chaque
octet WRAM écrit retient l'index du dernier octet de ROM lu avant l'écriture
(`wram_taint`). À l'exécution, une instruction sans source verbatim reçoit ce
**producteur approximatif** (ligne de rapport « N with an approximate ROM
producer », 5ᵉ colonne de `--rtcode`). C'est une approximation (plus proche
lecture ROM avant l'écriture, remise à zéro à chaque chemin), pas une preuve
de dépendance : elle désigne la région ROM à examiner (flux compressé et
décodeur), pas l'octet exact. Fixture `fix_wramgen` (routine stockée XOR $5A),
test `rtcode_generated`.

## 0.138.0

Sondes événementielles §3.7 : avant `ldh a,(n)` / `ld a,(C)` / `ld a,(nn)` lisant
`LY` ($FF44), `STAT` ($FF41) ou `DIV` ($FF04), des variantes forcées portent
les valeurs significatives (LY 0/143/144/153, mode STAT 0–3, DIV 00/40/80/FF),
bornées par site comme les fourches P1. Ligne de rapport « event probes … forced
variants », option `--no-event-fork`. Fixture `fix_lywait`, test `event_probe_ly`.
Les valeurs sont forcées, pas rythmées : observation de l'outil, pas mesure matériel.

## 0.139.0 (NES)

Deux cartes de plus sur le pont mapper NES : Color Dreams (11) et GxROM (66),
un seul registre `$8000+` choisissant une banque PRG de 32 Kio et une banque CHR de
8 Kio (CHR-ROM exigée, PRG par 32 Kio). Les mappers restant refusés (MMC2/5/…)
gardent leur message explicite. Test `test_gxrom` dans `test_nes`.

## 0.140.0 (MD)

Films BizHawk `.bk2` pour Mega Drive (`--tas`) : le journal d'entrées est converti
en octets de manette 3 boutons (X/Y/Z/Mode ignorés), l'en-tête (clé `SHA1`/`MD5`
de 32 hex) est comparé au MD5 de la ROM (`src/core/md5.c`). Une différence donne
un **avertissement**, pas un refus : le film réel essayé (Sonic 1, 60 053 images)
porte une valeur d'en-tête différente du MD5 de la ROM jouée et se rejoue pourtant
jusqu'à la dernière image (« GMV replay: 60053 / 60053 frames », observation de
l'outil : 51 716 octets de ROM exécutés, 9,9 %, en 2 min avec `--max-total 2e9`).
Test `md_bk2_movie`. Option `--tas-any-rom` acceptée côté MD (supprime l'avertissement).

## 0.141.0 (SMS / GG / SG-1000 / MSX)

`--novelty N` : recherche de nouveauté de type Go-Explore sur le backend Sega
(même principe que NES/MD). Une archive de points de contrôle compressés
(machine + RAM cartouche) ; chaque essai restaure le point le plus prometteur,
joue des manettes aléatoires maintenues quelques « images » (une image =
`--novelty-frame-steps` instructions, 10 000 par défaut) et archive les écrans
nouveaux (empreinte de la table de noms VDP) ou la couverture ROM nouvelle. Les
vies sont apprises sans connaissance du jeu (petit octet de RAM qui ne fait que
décroître par pas isolés) ; les derniers points d'archive amorcent la file de
fourches. Options : `--novelty-frames` (240), `--novelty-archive` (4096),
`--novelty-frame-steps`, `--novelty-cells 1`. Rapport : ligne `novelty: …`.
Ce sont des observations de l'outil, pas des mesures de matériel. Reste :
mesures sur ROMs réelles, GB (J4 GB).

## 0.142.0 (SMS / GG / SG-1000 / MSX)

`--export-state FICHIER` (avec `--novelty`) : écrit la cellule d'archive la plus
profonde au format DPST (`platform` = `sms`/`gg`/`sg`/`msx`, blob = état machine
+ RAM cartouche, zlib). Blob propre à la machine m0boy de la plateforme, lisible
par aucun émulateur tiers. Rapport : `state exported: deepest cell, N frames`.
Reste : `--watch` / `--watch-dump` (O3).

## 0.143.0 (SMS / GG / SG-1000 / MSX)

`--watch [FPS]` et `--watch-dump FICHIER.ppm` (O3) sur le backend Sega : le
rendu de lignes du VDP de la machine (SG/MSX : 160x192 ; GG : 160x144 ; SMS :
160x192, fenêtre de la runtime) alimente le tampon d'images commun
(`fbwatch`), affiché par la fenêtre SDL ou écrit en PPM. Le rendu n'est activé
que sous `--watch` (il met à jour l'état des sprites) ; `--watch` force un seul
travailleur. Rapport : `watch: N frames published`. Reste : J5/O3 hors
Sega (GB), mode humain/`.sta`.

## 0.144.0 (GB)

`--session-cells` (J4 GB) : les sessions jouées archivent dans le pool de
checkpoints chaque fond d'écran jamais vu (empreinte FNV de la carte de tuiles
choisie par LCDC + défilement grossier, échantillonnée toutes les 8 images en
jeu aléatoire). Le pool choisit déjà le point le moins tiré, donc une nouvelle
cellule est reprise en priorité. Rapport : `N screen cells archived into the
checkpoint pool`. Observation de l'outil, pas une mesure de matériel.

## 0.145.0 (GB — rejeu des films BizHawk Gambatte)

Le rejeu des films `.bk2` GB reste calé sur BizHawk Gambatte bien plus loin.
Mesuré sur `dadinfinitum-supermarioland2.bk2` (SML2, 74 317 images jouées), en
comparant à chaque image un hash de la WRAM $C000–$DFFF avec libgambatte :
la concordance passait de ~18 800 images à **41 774 images** (56 %). Observation
de l'outil, pas une mesure de matériel.

Ce qui a été corrigé :

- Le film démarre à la mise sous tension chez BizHawk : `$0100` arrive à
  l'image 334. Deepeel décale donc les masques d'entrée de 334 images.
- Horloge d'images « mode 3 » (`gbl_sync_vba_off_clock = 3`) : une image dure
  35 112 échantillons ou s'arrête au vblank, comme `gambatte_runfor`. Les
  périodes LCD éteint/rallumé comptent comme dans Gambatte.
- État initial : WRAM/HRAM issues de l'état post-boot Gambatte
  (`gambatte_init.c`), SRAM à $FF.
- Phase de la DIV : le jeu en tire sa graine aléatoire (SML2 lit DIV deux fois
  avant l'écran d'attente). Un décalage de lecture de **40 cycles** (valeur
  par défaut pour les films BizHawk ; toute valeur entre 25 et 64 donne les
  mêmes lectures sur ce film) rend la première lecture 0x1d comme Gambatte au
  lieu de 0x1c.

Limite connue : vers l'image 32 150 puis l'image 41 340, des compteurs en HRAM
(FF99, FFC0, FFC6, FFC8) s'écartent de 1 à 5 unités. Ils se résorbent la
première fois ; la seconde, la référence éteint le LCD à l'image 41 870 alors
que deepeel reste à l'écran d'attente jusqu'à l'image 51 251. Le film complet
n'est donc pas encore rejoué à l'identique.

Pistes écartées (observations de l'outil) : FFC0/FFC1 est une position de
scroll du jeu et non un compteur son ; à l'image 32 150 les traces
d'exécution (PC) des deux côtés sont identiques sur 1 113 instructions puis
divergent sur un `jr c` après `cp $48` qui dépend d'un octet de SRAM
(`$A8EF`, tampon de carte) lu à une adresse calculée depuis FFB7/FFB8 ; la
WRAM et la SRAM concordent au début de l'image, hors deux octets de pile
résiduelle (`$A8FB/$A8FC`, qui diffèrent dès l'image 18 sans conséquence
visible). La cause exacte du premier écart n'est pas élucidée.

Diagnostics (variables d'environnement, hors usage normal) :
`DEEPEEL_TAS_DUMP=<fichier>` (hash par image), `DEEPEEL_TAS_DUMPFRAME=<n>`,
`DEEPEEL_TAS_TRACEFRAME=<n>`, `DEEPEEL_TAS_DIVSKEW=<k>`, `DEEPEEL_TAS_NOINIT`,
`DEEPEEL_TAS_NOMODE3`, `DEEPEEL_DEBUG_WATCHR/WATCHW=<adresse hex>`.

Le décalage de 334 images, l'état initial Gambatte, l'horloge mode 3 et la phase
DIV ne s'appliquent qu'aux films dont l'en-tête annonce `Core Gambatte`. Le film
`mugg_masterjun` (BizHawk 2.0, cœur **GBHawk**) garde l'alignement simple et n'a
pas de référence native ici : sa fidélité n'est pas validée.

## 0.146.0 (GB — S6 : rejeu de décodeurs sur tables de flux)

Un `CALL` inconditionnel dont la routine lit, en première lecture de données ROM,
l'adresse contenue dans HL, DE ou BC à l'appel est un **décodeur** (`src/explore/streams.c`).
Deux départs observés dont les positions dans la ROM sont à pas constant (2 à 16 octets)
désignent une table de pointeurs (même banque 16 Kio) ; elle est étendue dans les deux sens.
Chaque autre entrée est rejouée : l'image machine d'avant l'appel est restaurée, le registre
reçoit le pointeur, et l'état est poussé comme fourche forcée. Les décodeurs dont les départs
grandissent sont rejoués périodiquement et à la fin de l'exploration.

Le rapport affiche `stream replay (S6)` : décodeurs, tables, candidats, rejeux en file,
saturations (plafond de 2048 candidats par décodeur, levé par `--unbounded`).
Fixture `streams` : le troisième flux, jamais appelé par la ROM, est lu grâce au rejeu.
Observation de l'outil sur Zelda (100 M de pas) : 56 décodeurs, 913 tables, 245 rejeux ;
l'inconnu résiduel passe de 53 783 à 51 837 octets. Reste : SMS/MSX/NES/PCE, bases calculées.

## 0.147.0 (SMS / GG / SG-1000 / MSX — S6)

Même détecteur de décodeurs que GB 0.146.0, porté sur l'explorateur Z80 (`src/platform/sega/explore.c`) :
`CALL nn` vers la ROM, première lecture de données égale à HL/DE/BC, deux départs à pas constant
(2 à 16 octets, même bloc physique de 16 Kio, pointeurs dans la même région CPU de 16 Kio) → table
étendue dans les deux sens, chaque autre entrée rejouée depuis l'instantané d'avant l'appel.
Le rejeu se déclenche quand la file est vide (phase de base). Rapport : ligne `stream replay (S6)`.
Test `sega_streams` : le flux jamais appelé est lu. Observation : sur deux ROMs SMS réelles
(Sonic 2 Rebirth, Ace of Aces), 8 et 16 décodeurs détectés mais 0 table trouvée au budget par
défaut — le gain réel n'est pas démontré sur ces ROMs. Reste : NES/PCE, plafond non levé par
`--unbounded` côté Z80 (cap fixe de 2048 candidats, compté).

## 0.148.0 (NES — S6)

Même détecteur sur l'explorateur 6502 : un `JSR` vers la PRG dont la première lecture de données
ROM égale un mot de page zéro (le pointeur posé par l'appelant) désigne un décodeur ; deux départs
à pas constant (2 à 16 octets, même bloc de 16 Kio, même fenêtre CPU) donnent une table de mots,
étendue dans les deux sens ; chaque autre entrée est rejouée depuis l'instantané d'avant l'appel avec
le mot de page zéro remplacé. Tables séparées octet bas / octet haut, indexées par `X` : non couvertes.
Test `nes` (`test_streams`). Observation : DuckTales — 4 décodeurs, 0 table au budget par défaut.
Rapport : ligne `stream replay (S6)`.

## 0.149.0 (PCE — S6)

Détecteur S6 sur l'explorateur HuC6280 : un `JSR` vers la ROM dont la première lecture de données
égale un mot de page zéro (WRAM `$2000-$20FF`) désigne un décodeur ; deux départs à pas constant
(2 à 16 octets, même page ROM de 8 Kio, même fenêtre CPU) donnent une table de mots, étendue dans les
deux sens ; chaque autre entrée est rejouée depuis l'instantané d'avant l'appel avec le mot remplacé,
poussée comme fourche forcée. Limites : pas de `BSR`, pas de pointeur `(zp),Y` hors page zéro, pas de
tables séparées octet bas / octet haut. Test `pce` (`test_streams`). Rapport : ligne `stream replay (S6)`.

## 0.150.0 (archive du code RAM sur MD, NES, SMS/MSX, PCE)

Module neutre `src/explore/ramarch.c` : une entrée par variante distincte `(pc, octets)` exécutée hors
ROM, avec compteur d'exécutions, source ROM éventuelle et compteur de polymorphisme (même `pc`, autres
octets). Option `--rtcode FICHIER` sur `md explore`, `nes explore`, `pce explore` et `z80 explore`
(même format que la GB : `pc octets hits rom_index`). MD : seul le code en RAM (`pc >= $E00000`) est
archivé, `pc` tronqué à 16 bits, octets relus après exécution. NES : toute exécution hors PRG, y compris
sur des chemins forcés dans des données (l'archive NES de DuckTales compte ~1400 variantes : bruit de
chemins forcés, pas du code de jeu). PCE : WRAM uniquement, source ROM par `ram_src`. Tests : `nes`,
`pce`, `sega_streams`. Observations de l'outil.

## 0.151.0 (J10 — chunk `dpTb`)

Le PNG de carte GB porte un chunk `dpTb` (JSON versionné) : les tables de pointeurs que le rejeu S6 a
localisées (`at` = index ROM compact, `stride`, `n` entrées), 128 tables au plus. Les tables de sauts S4
et les frères de copie n'y figurent pas encore ; `dpIx` reste à faire (la GB n'a pas d'enregistrements
indexés). Test `explorer` (fixture `streams`).

## 0.152.0 (J10 — chunks privés)

Les chunks binaires `dpCv`, `dpFr`, `dpTb` ne sont plus des zTXt : ce sont des chunks PNG privés
ancillaires de même nom (casse PNG respectée), contenant un flux zlib unique. `dp_png_text` lit les deux
formes, donc les anciennes cartes restent lisibles. Les chunks texte (`deepeel_meta`, `deepeel_map`,
`deepeel_heat`, `deepeel_cov`, `deepeel_rom`) restent en zTXt.

## 0.153.0 (J10 — chunk `dpCh`)

Le PNG de carte GB porte un chunk privé `dpCh` : en-tête `DPCH` (version, plateforme, nombre d'octets,
masque de sections) puis, par section non nulle, les `exec_flags`, `data_flags`, `static_flags` (1 octet
par octet de ROM) et les compteurs `exec_hits`, `data_hits`, `play_exec_hits`, `play_data_hits` (u32 LE).
Omis au-delà de ~4 Mo de ROM. Extraction : `deepeel mapx carte.png out --chunk dpCh`. Test `explorer`.

## 0.154.0 (J10 — écriture PNG incrémentale)

`dp_png_save_chunks` ne construit plus la copie brute (filtre + lignes) de l'image : chaque ligne passe
à un deflate incrémental (niveau 9) et les IDAT sortent par blocs de 64 Kio. Flux identique octet pour
octet à l'ancien `compress2`. Le tampon RVB de la grille reste complet (au plus le budget de pixels, 16 M
par défaut) : le rendu par rangée de tuiles du §9.2 n'est donc que partiel.

## 0.155.0 (J9 — multitap PCE)

Le pont PCE modélise l'adaptateur 5 manettes, désactivé par défaut (`dp_pce_multitap(1)`). Les écritures
`$1000` pilotent un balayage (CLR haut → pad 1 ; SEL montant avec CLR bas → pad suivant) ; la lecture rend
le quartet du pad courant selon SEL. C'est un modèle de l'outil, pas une mesure de matériel : le balayage
n'est pas dans le snapshot et l'exploration n'ouvre pas encore de fourches par pad. Test `pce` (`test_multitap`).

## 0.156.0 (J9 — audio typé SMS/GG/SG)

Le rapport Sega ajoute « audio (music data…) » avec le nombre d'écritures PSG (`$7E/$7F`) et YM2413
(`$F0/$F1`) observées. La puce FM n'est pas émulée : c'est une observation d'accès, pas de la musique
décodée. Test `sega_streams`.

## 0.157.0 (J9 — limites déclarées)

Le rapport PCE se termine par une ligne « Limits » (pas de CD-ROM²/ADPCM/System Card, pas de SF2, pas de
SuperGrafx, multitap en modèle optionnel) ; le rapport MSX ajoute FM-PAC, son SCC et V9938/MSX2. Ces
surfaces restent non émulées : la ligne « exigé » de la matrice (« limites ou libretro ») est remplie par
les limites, pas par une émulation.

## 0.158.0 (J9 — paquets SGB)

Un décodeur observe les écritures `$FF00` : impulsion `00` (début), 128 bits LSB d'abord (`10` = 1,
`20` = 0, chacun suivi de `30`), bit d'arrêt. Le rapport liste « SGB packets on P1 » avec le compte par
commande (octet 0 >> 3). Observation seule : aucune bordure ni palette SGB n'est rendue ni typée ; l'état
du décodeur est par explorateur (restauré par les fourches depuis 0.187.9, cf. fin du document). Test `explorer` (fixture `sgb`).

## 0.159.0 (archive RAM — événements SMC, GB)

Chaque octet de WRAM exécuté est marqué ; une écriture ultérieure dans un octet marqué compte comme un
événement SMC (W^X) : le rapport affiche « self-modifying WRAM code: N writes… (first at pc $…) »,
en plus du compteur de variantes polymorphes de l'archive. Un octet réécrit puis ré-exécuté compte à
nouveau. HRAM/VRAM ne sont pas suivis ; les autres plateformes n'ont pas encore ce compteur. Test
`explorer` (fixture `smc`).

## 0.160.0 (archive RAM — événements SMC, NES)

Même compteur que la GB (0.159.0) sur la RAM interne NES (`$0000-$1FFF`, miroirs repliés) : une écriture dans
un octet déjà exécuté est un événement SMC, rapporté « self-modifying RAM code ». Reste à porter sur
MD, PCE, SMS/MSX. Test `nes` (`test_smc`).

## 0.161.0 (archive RAM — événements SMC, PCE)

Compteur SMC sur les pages WRAM `$F8-$FB` de la PCE, pour les stores `STA/STX/STY` (zéro page et absolu)
exécutés depuis la ROM ; les stores des blocs de transfert ne sont pas vus. Reste à porter : MD, SMS/MSX.
Test `pce` (`test_ramcode`).

## 0.162.0 (archive RAM — événements SMC, SMS/GG/SG/MSX)

Compteur SMC sur la RAM Z80 des systèmes Sega et du MSX : une écriture dans un octet déjà exécuté
depuis la RAM est rapportée « self-modifying RAM code » (compte + premier pc). Reste à porter : MD.
Test `sega_streams`.

## 0.163.0 (archive RAM — événements SMC, MD)

Compteur SMC sur la RAM de travail MD (`$E00000+`, miroir 64 Kio) : un store (octet, mot ou long) dans des
octets déjà exécutés est rapporté « self-modifying RAM code ». Le compteur existe désormais sur GB, NES,
PCE, SMS/GG/SG/MSX et MD. La RAM du Z80 son MD n'est pas suivie. Test `md_explore` (fixture `fix_md_smc`).

## 0.164.0 (J11 — essai sur un vrai cœur)

`tools/lr_trial.c` charge un vrai cœur libretro (Genesis Plus GX, hors dépôt) sur une ROM fixture MD :
état sérialisé de 1 036 288 octets, rejeu de 20 trames identique après rechargement de l'état, RAM système
de 64 Kio exposée. `deepeel lr explore` refuse proprement sur ce cœur (niveau A : pas de trace) et rapporte
les dégradations. Le branchement sur les sessions de l'explorateur reste à faire.

## 0.165.0 (J11 — session libretro en ligne de commande)

`deepeel lr play CORE ROM [--frames N] [--tas FILE] [--ppm FILE]` : session sur n'importe quel cœur libretro
(niveau A suffit) : N trames avec entrées d'un fichier texte (un masque hexadécimal par ligne), sauvegarde,
rejeu, rechargement, rejeu et comparaison des hashes d'état (code retour 3 si divergence), dump PPM du
framebuffer. Essayé sur Genesis Plus GX (observation de l'outil). Test `lr_play_cli` sur le cœur factice.
Restent : branchement sur l'explorateur, Go-Explore, mode humain, `--watch`.

## 0.166.0 (J11 — Go-Explore sur cellules d'écran, libretro)

`deepeel lr novelty CORE ROM [--rounds N] [--seed N] [--hold N]` : Go-Explore sur n'importe quel cœur
(niveau A) : archive d'états sérialisés indexée par cellule d'écran (framebuffer réduit à 16×14 en luma
3 bits, haché), reprise depuis un état archivé tiré au hasard, entrées tenues `--hold` trames. Plafond de
100 000 états (dépassement compté, code retour 3). Essayé sur Genesis Plus GX avec une fixture statique
(1 cellule : attendu). Observation de l'outil ; test dans `lr_play_cli`. Restent : mode humain, `--watch`,
branchement sur l'explorateur.

Essai 0.166.0 sur jeu réel (hors dépôt) : Castle of Illusion (MD) sur Genesis Plus GX, `lr novelty
--rounds 300 --hold 30` : 7 cellules d'écran atteintes en 9,6 s, aucun état écarté. Observation de l'outil
(entrées aléatoires depuis le démarrage, sans TAS ; pas une mesure de couverture).

## 0.167.0 (J11 — mode humain libretro)

`deepeel lr watch CORE ROM [--scale N] [--max-frames N]` (builds avec SDL2) : fenêtre temps réel (~60 trames/s)
sur n'importe quel cœur ; flèches = croix, Z = B, X = A, A = Y, S = X, Entrée = start, Maj droite = select,
Q/Échap quitte. Essayé en pilote vidéo `dummy` sur le cœur factice et Genesis Plus GX (60 trames) ; la
jouabilité réelle au clavier n'a pas été éprouvée ici. Test dans `lr_play_cli`. Restent : branchement sur
l'explorateur, mode `--watch` d'une exploration en cours.

## 0.168.0 (correctif : SIGINT sur `explore`)

Sans `--play`, `deepeel explore` n'installait aucun gestionnaire de SIGINT : un SIGINT tuait le processus
sans rapport ni état (deux runs `--unbounded` de ~2 h 30 ont ainsi été perdus). Le gestionnaire pose
désormais un drapeau persistant (`dp_explore_interrupt`) que la boucle d'exploration teste ; les phases
qui remettent `ex->stop` à zéro ne l'effacent plus. Vérifié : run `--unbounded` interrompu au bout de
20 s, rapport écrit, processus terminé. Le `--time-limit` n'est pas appliqué hors `--play` : à traiter.

## 0.169.0 (`--time-limit` global, `--jobs auto`)

- `--time-limit N` s'applique maintenant à toute exploration (alarme + arrêt propre identique à SIGINT),
  plus seulement à `--play`.
- `--jobs auto` : un explorateur par cœur libre (tous sauf deux), borné par la RAM disponible
  (~1,5 Gio par explorateur) ; choix fait une fois au lancement, pas réajusté en cours de route.
  Essai de 15 s sur Mario Land 2 en `--unbounded` : 1 explorateur 870 890 pas, `auto` (6 explorateurs, limité
  par la RAM) 1 863 201 pas (observations de l'outil, un seul essai chacun). Correction d'une affirmation
  antérieure : le disque des runs est un NVMe, pas un support externe lent ; la cause du CPU à 38 % n'est pas établie.
Reste : réglage dynamique du nombre d'explorateurs, tampon RAM de tête de spool.

## 0.170.0 (J12 — premier cœur réel de niveau B : Genesis Plus GX patché)

`tools/gpgx_trace.patch` (181 lignes, s'applique sur le dépôt Genesis Plus GX, cœur hors dépôt) ajoute
l'extension `DP_LR_ENV_TRACE` : pas à pas du 68000 (`dp_m68k_step`), observateurs exec/read/write via le
`cpu_hook` existant (build `make -f Makefile.libretro HOOK_CPU=1`), observateur de branchement et
**forçage des conditionnels** en enveloppant les macros `COND_*` de Musashi (Bcc, DBcc, Scc : « pris » = le
corps du `if` s'exécute), index ROM = adresse. Correction d'un défaut de l'amont : `cpu_hook` défini dans
l'en-tête (échec d'édition de liens avec gcc récent), maintenant `extern`.
Résultat (observation de l'outil) : sur `fix_md_fork`, `deepeel lr explore` négocie le niveau B, trouve 1 site
de branchement, 2 fourches et atteint les 6 débuts d'opcode attendus (les deux côtés du `bne.s`).
Test `lr_gpgx_trace` (variable `DP_GPGX_TRACE_CORE`, ignoré sans cœur). Limites : pas d'observateurs
`dma`/`bank` ; pendant un pas, le VDP, les IRQ et le Z80 n'avancent pas (seul `retro_run` les fait avancer) ;
parité avec le backend m0boy vérifiée sur une fixture seulement, pas sur les 11 de GB.

## Campagne J13, Zelda (Link's Awakening FR), binaire 0.169.0 — observations de l'outil

Run `--unbounded --jobs auto --time-limit 3600` (6 explorateurs, arrêt propre à la limite, rapport écrit) :
311 580 269 pas, 31 323 chemins, 753 558 fourches (303 208 « key »), 7 302 sections ; résidu inconnu
58 050 octets en 2 202 plages. Spool : 64 887 467 états écrits, **26 705 relus**, 21,8 Gio en attente — le
moteur crée des fourches bien plus vite qu'il n'en consomme, ce qui explique la taille du fichier.
Exécution hors ROM : 257 633 pas, dont 3 468 rattachés à une source de copie ROM (≈ 1,3 %) ; archive de code
RAM : 16 273 instructions distinctes exécutées depuis la RAM, 1 rattachée à une copie ROM, 16 272 « générées »
(9 avec producteur ROM approximatif), 8 auto-modifiées ; 25 096 écritures SMC.
**À ne pas comparer tel quel** au run antérieur de `output/batch/zelda` (19,15 milliards de pas, résidu
43 171 octets, 484 M pas hors ROM) : budgets et configuration différents, 60× moins de pas ici. Le résidu plus
grand ici vient donc d'abord du budget ; la part de « générées » inclut probablement du code exécuté dans la
WRAM après des fourches « key » (états de jeu non naturels), ce que ce rapport ne distingue pas.

Campagne J13, Super Mario Land 2, même binaire et mêmes options (1 h, observations de l'outil) : 228 364 648 pas,
18 004 chemins, 732 145 fourches (198 512 « key »), 7 903 sections ; résidu inconnu 68 578 octets en 2 902
plages (run antérieur `output/batch/marioland2` non relu ici). Spool : 71,5 M états écrits, 18 098 relus,
22,9 Gio en attente. Hors ROM : 1 023 294 pas, 1 550 rattachés à une copie ROM (≈ 0,15 %) ; archive RAM :
24 899 instructions distinctes, 12 rattachées à une copie ROM, 24 887 « générées », 282 auto-modifiées ;
240 235 écritures SMC (premier au pc $0048). Même réserve que pour Zelda sur les fourches « key ».

## 0.171.0 (moteur : le spool ne sérialise plus les explorateurs)

Profil `perf` (`--unbounded --jobs 6`, Zelda) : `queue_push_pri` 27 % et `adler32_z` (zlib) 14 % du CPU, les six
threads à ≈ 25 % chacun. Cause : quand le pool partagé débordait, `spool_write_rec` — compression zlib puis
écriture — s'exécutait **sous le mutex du pool**, donc un explorateur à la fois. Correctif : le mutex du pool
est relâché avant l'écriture, et la compression est faite avant de prendre le mutex du spool (seul `fseek`/
`fwrite` reste sérialisé). Observation de l'outil sur 60 s de Zelda : 18,0 M pas contre 11,8 M avec 0.169.0
(+53 %), 2,24 M états écrits contre 1,07 M. Le passage à l'échelle reste partiel (écriture et ensemble exact
partagé toujours sous verrou) ; piste suivante : tampon RAM de tête de spool et ensemble exact découpé.

## 0.172.0 (J12 : borne de boucle du mode `lr explore`)

`deepeel lr explore` coupe désormais un chemin quand un même pc est exécuté plus de `--loop-bound N` fois (3 par
défaut), compteur `loop bound cuts` rapporté. Avec le cœur Genesis Plus GX patché (observation de l'outil) :
`fix_md_loop` passe de 100 000 pas à 4 (1 coupe), `fix_md_dbcc` atteint la sortie de boucle (4 débuts d'opcode),
`fix_md_fork` garde ses 2 fourches et ses 6 débuts d'opcode. `DBF` n'est pas un conditionnel de Musashi
(`dbra`) : il n'est pas forcé, aucune fourche n'est attendue sur `fix_md_dbcc` ; parité de contrat avec le
backend `m0boy` sur ces trois fixtures, pas de parité d'état complète.

## 0.173.0 (moteur : écritures de spool consécutives sans `fseek`)

Chaque `spool_write_rec` faisait un `fseek` vers la fin, ce qui vide le tampon stdio à chaque enregistrement
même quand la position est déjà bonne. Le spool retient maintenant la position après la dernière écriture
(`wpos`) et ne repositionne qu'après une lecture. Observation de l'outil, 60 s de Zelda, 6 explorateurs :
36,9 M pas (18,0 M en 0.171.0, 11,8 M en 0.169.0), 5,64 M états écrits. Le spool grossit à ≈ 2 Gio/min dans ce
régime : le garde-fou disque reste nécessaire pour les runs longs. Pas encore fait : tampon RAM de tête de
spool (les lectures ne sont pas le goulot : 7 798 relus contre 5,64 M écrits) et ensemble exact découpé.

## 0.174.0 (J13 : le rapport sépare le code RAM « naturel » du code atteint après fourche)

La ligne `runtime code archive` est suivie de `generated code by reachability` : parmi les instructions RAM sans
source ROM, combien ont été exécutées au moins une fois sur un chemin **non forcé** (`!cur_forced`), combien
seulement après une décision de fourche (branche, IRQ, key, P1). Observation de l'outil, 60 s de Zelda
(0.174.0) : 16 085 « générées », **0 sur chemin non forcé**, 16 085 seulement après fourche. Lecture honnête :
dans ce budget, aucune exécution RAM sans source n'est atteinte sans décision forcée ; cela ne dit pas que le
jeu n'exécute pas de code RAM en jeu réel (le chemin naturel de 60 s n'atteint peut-être pas la routine
OAM-DMA en HRAM), ni que ce code est faux : il est atteint depuis un état contrefactuel. À relire sur un run long.

## Divergence TAS Gambatte : état au 0.174.0 (observations de l'outil)

Film `dadinfinitum-supermarioland2.bk2`, comparé à `libgambatte` de BizHawk (callback de trace de registres :
cycle, PC, SP, A, B, C, D, E, F, H, L) :

- **Image 32 150 (note de 0.145.0) : ne se reproduit plus.** Les 2 957 instructions de l'image concordent sur PC,
  A, BC, DE, HL et SP ; la WRAM concorde aux images 32 140, 32 151 et 32 160. La divergence `jr c` sur `$A8EF`
  décrite plus haut vient d'états antérieurs du moteur (corrigés depuis) ou d'un mauvais alignement des flux.
- **Première divergence de WRAM : image deepeel 41 775 (BizHawk 42 109).** À 42 108 la WRAM est identique ; à
  42 109, 734 octets diffèrent : la référence a rempli `$C000…` de `$36` (tampon vidé) là où deepeel garde encore
  d'anciennes données. C'est une routine de remplissage qui s'exécute une image plus tôt (ou plus tard) côté
  référence, cohérent avec l'extinction du LCD de la référence à l'image 41 870 vs 51 251 chez deepeel :
  un écart de phase image/vblank pendant une période LCD éteint, pas une erreur de CPU. Non élucidé.
- Diagnostic : la trace `DEEPEEL_TAS_TRACEFRAME` est préfixée `<variante>.<machine>` pour isoler le flux du film
  des autres machines de l'exploration (le fichier mélange sinon plusieurs machines).

## 0.175.0 (J11 : `lr novelty --watch`)

`deepeel lr novelty CORE ROM --watch SCALE` ouvre une fenêtre SDL2 rafraîchie depuis le framebuffer du cœur à
chaque saut d'exploration : on regarde la recherche Go-Explore sur écran en cours. Q/Échap ferme l'affichage,
l'exploration continue. Sans GUI, l'option est acceptée et ignorée. Limite : l'exploration à fourches
(`lr explore`, niveau B) avance le CPU instruction par instruction sans produire de vidéo, donc elle n'a pas de
vue en direct ; son branchement dans l'explorateur complet (typage, copies, longueurs d'instruction) reste à faire.

## 0.176.0 (J10 : chunk `dpIx`)

Le PNG de carte GB porte un chunk privé `dpIx` (JSON) : pour chaque site de code qui lit la ROM comme donnée
(table lock-free de 2048 sites, débordement compté dans `dropped`), l'index ROM du site, la plage d'index ROM lue
(`kmin`…`kmax`) et le nombre de lectures. C'est une observation par site : aucune base ni aucun pas n'est inféré
(les `DpIndexed` complets de COUVERTURE §5 — base+index, `idx_max`, déclaration `index-inference` — restent à faire).
`deepeel mapx --chunk dpIx` l'exporte.

## 0.177.0 (`dpIx` : pas observé)

Chaque site de `dpIx` porte `stride` : le PGCD des écarts successifs entre index ROM lus par ce site (0 = un seul
index distinct vu). Pour une table lue entrée par entrée c'est le pas de la table ; sous concurrence la valeur est
approchée (observation de l'outil). La base reste `kmin` ; la déclaration `index-inference` n'est pas faite.

## 0.178.0 (`dpCh` : sources)

`dpCh` gagne la section 7 (bit 7 du masque) : `src_flags` u32 par octet de ROM, toutes les sources qui prouvent
l'octet (`DP_SRC_*` : fourche naturelle/forcée, session, …). Avec les drapeaux et les compteurs de coups déjà
présents, `dpCh` porte la nature d'exécution/données/statique, les sources et les hits de §9.3 ; les « types »
par octet (`dpCv` §9.3) restent absents du chunk.

### Divergence TAS à l'image 41 775 : ce que la trace de registres montre (observations de l'outil)

Trace BizHawk (libgambatte) de l'image 42109 : 10 217 instructions, dont 1 413 tours d'une boucle de remplissage
`$039E…$03A2` (l'image démarre au milieu de la boucle, SP=`$A8FB`) ; aucune touche pressée (42104…42111 vides).
La trace deepeel de l'image correspondante (`DEEPEEL_TAS_DUMP` + `DEEPEEL_TAS_TRACEFRAME=41774`) ne visite jamais
`$03A1` : ses flux de ~3 000 instructions sont d'autres chemins. Donc, à WRAM identique à 42108, la référence est au
milieu d'un remplissage que deepeel n'a pas (ou pas à cette image) : la différence est d'état matériel/temps (position dans
l'image, LCD éteint, IME/IF), pas de touches. Cause non identifiée ; prochaine étape : tracer aussi l'image 42108 des
deux côtés et comparer le PC de fin d'image.

## 0.179.0 (`--mapwin` : la carte de la ROM en direct)

`deepeel explore ROM --mapwin [ECHELLE]` ouvre une fenêtre SDL2 qui montre la ROM comme le PNG de carte : une tuile
128×128 par banque (1 pixel par octet, 8 banques par ligne), la même palette de classes, une ligne de légende avec
les pourcentages (connu / inconnu / par classe), les pas et les chemins. Un thread dédié reconstruit la carte depuis les
résultats vivants environ deux fois par seconde : on voit le rouge (inconnu) se résorber pendant l'exploration, avec ou
sans `--play`, `--jobs` ou `--unbounded`. Lecture seule : fermer la fenêtre (Q/Échap) n'arrête pas l'exploration. Sans
échelle, l'échelle entière maximale qui tient dans l'écran est choisie. Crochet de test : `DEEPEEL_MAPWIN_DUMP=<fichier>`
écrit la dernière carte dessinée en PPM (test `mapwin_cli`). Sans SDL2 l'option est signalée et ignorée.

## 0.180.0 (`--mapwin` : l'écran de jeu à côté de la carte)

Avec `--play` et un film `--tas`, `--mapwin` affiche aussi l'écran de la Game Boy (160×144 en ×2, quatre nuances) à droite
de la carte, avec le nom du film et sa position (film i/n, image/total). L'écran se rafraîchit environ quatre fois par
seconde, la carte environ une fois par seconde. Sans film, la carte seule. Une exploration peut être arrêtée (SIGINT) et
reprise avec `--state-dir D --resume` : la fenêtre se rouvre avec la même option.

### Observation TAS SML2 : WRAM identique, HRAM différente (image 41774 deepeel / 42108 référence)

Dump complet à l'image 41774 côté deepeel et 42108 côté BizHawk/gambatte (décalage de 334 images) : les 8 Kio de WRAM
sont **identiques octet pour octet**, mais 22 octets de HRAM diffèrent (compteurs et état temporaire : `$FF97`, `$FF99`,
`$FFB7-$FFB9`, `$FFC0-$FFCE`, `$FFF0`, `$FFFF`), ainsi que la RAM de cartouche (782 à 7 387 octets par banque). Le
hash de WRAM[:$F00] reste constant des deux côtés sur des dizaines de milliers d'images (attente) : le décalage de 334
images est donc ambigu, et la divergence observée tient à la sortie de cette attente (référence à l'image 42109, en plein
remplissage `$039E-$03A2` ; deepeel reste en `pc=$0300` jusqu'à l'image 51252). Observation de l'outil, cause non
établie : il faut tracer ce qui fait sortir la référence de l'attente (état de `IE/IF/$FFFF`, DIV/timer, HRAM).

## 0.181.0 (vitesse du mode `--unbounded --play`)

Profil du thread principal (`perf`, Zelda `--unbounded --play --jobs auto`) : un seul thread travaillait (94 % de CPU),
les autres explorateurs attendaient la barrière d'époque pendant que le meneur exécutait les pas de la fourche, hachait
chaque image d'état (FNV-1a octet par octet, 27 %) et compressait chaque état débordé vers le spool (zlib, `adler32` 20 %).
Changements : hachage d'image par blocs de 8 octets (l'ensemble exact n'est pas persisté, la fonction peut changer) ;
spool et frontière disque en deflate brut sans en-tête ni `adler32` (**les `spool.bin` / frontières d'une version
antérieure ne sont plus relisibles**) ; en `--unbounded`, les pas de la fourche tournent après la libération des
sessions, donc en même temps que l'époque suivante (la reproductibilité à graine fixe n'est pas promise dans ce mode).
Le rejeu du film Zelda (`bobmario511-zeldagb-playaround.vbm`) seul donne les mêmes images avec 0.25.0 et 0.181.0 :
le suivi des films n'a pas régressé. Mesures : observations de l'outil.

## 0.181.1 (profil VBA 1.7.2 : RES/SET b,(HL))

La table de cycles du cœur V7 de VBA (`gbCyclesCB`) facture `RES`/`SET b,(HL)` 3 cycles machine au lieu de 4 ; le
cœur V8 l'a corrigé. Le profil VBA 1.7.2 (`gbl_sync_vba_off_clock == 2`, `cmake/m0boy-tas-compat.patch`) reproduit
maintenant ce défaut, comme le reste de la table. Aucun effet visible sur le film Zelda
`bobmario511-zeldagb-playaround.vbm` : les images de la trame 1800 à 4500 sont identiques avant et après.

**Film Zelda, état de l'observation** : après « Shield back! », Link arrive sur la plage, reste presque immobile
contre un mur (trames ~2300–3400) puis change d'écran sans jamais prendre l'épée (emplacement A vide). Les
versions 0.25.0 et 0.181.1 rejouent la même chose, donc ce n'est pas une régression ; l'origine (désynchronisation
du cœur V7, ou film qui joue vraiment ainsi) n'est **pas établie** faute d'un VBA 1.7.2 de référence compilé
sans affichage (l'arbre `vba-rerecording` n'a pas le script de construction Unix, la maquette précédente était
temporaire). Prochaine étape : reconstruire cette référence et comparer les hachages de WRAM par trame.

## 0.181.2 (`--mapwin` : repeinture incrémentale)

La fenêtre `--mapwin` garde les classes déjà peintes et ne repeint, à chaque rafraîchissement, que les octets dont la
classe a changé (le tampon RVB persiste). `dp_map_build` recalcule encore la carte entière toutes les ~1 s : le calcul
incrémental de la carte elle-même (bitmap de pages sales) reste à faire.

### Film Zelda contre les cores libretro (observation, sans changement de code)

Rejeu des entrées de `bobmario511-zeldagb-playaround.vbm` (ROM USA/Europe rév. 0, somme `47B7` recalculée = celle du
film) dans `gambatte_libretro` et `sameboy_libretro` (une trame de film par `retro_run`, sans boot ROM) : à la trame 1800
Gambatte est encore à la saisie du nom, SameBoy à l'écran-titre puis à la saisie, alors que deepeel (profil VBA 1.7.2)
est dans la maison après « Shield back! ». Aucun des deux cores précis ne suit ce film : il dépend de la temporisation
de VBA 1.7.2 (démarrage, introduction), donc ce test ne départage pas « désynchronisation de deepeel » et « film qui
joue vraiment ainsi ». Seul un VBA 1.7.2 de référence le ferait.

## 0.181.3 (`--unbounded --play` : les films ne attendent plus la fourche)

Observation (SML2, deux films, `--unbounded --play --mapwin`) : le thread principal tournait à 99 % (deflate du
spool ≈ 50 %, `queue_push_pri` 12 %) et les sessions de film restaient à l'arrêt à la barrière d'époque : 3 600 trames
de film en 5 minutes. Correctifs : les pas de la fourche, recouverts avec l'époque suivante, s'arrêtent dès que les
sessions ont fini (la barrière n'attend plus ce thread) ; le spool compresse en `Z_RLE` (images machine surtout
nulles). Résultat observé sur la même campagne : plus de 9 000 trames de film en 90 s, sessions à ~99 % de CPU.
La fourche avance donc surtout après la fin des films (vidage parallèle). Le compteur « unknown » peut remonter : la
passe d'inférence (`map.c`) classe un trou selon ses voisins (code–code ≤ 3 octets, données–données ≤ 1024, remplissage) ;
un nouvel octet de code découvert au milieu d'un trou supprime l'inférence des deux moitiés, qui redeviennent inconnues.

## 0.181.4 (`--mapwin` suit un film encore en cours)

Quand le film affiché se termine (le film SML2 `mugg_masterjun_alyosha` n'a que 2 752 trames : c'est un enchaînement
court qui finit aux crédits, pas une troncature), la fenêtre passe au film suivant encore en cours au lieu de
figer sa dernière image (2704/2752).

## 0.182.0 (`deepeel bh` : référence BizHawk libgambatte ; correctif du LogKey BK2)

**Correctif (le film `mugg_masterjun` n'était pas joué correctement depuis la 0.3.0).** Les BK2 de BizHawk 2.x
écrivent le `LogKey` « `#P1 Up|P1 Down|…` ». Le chargeur coupait aussi sur l'espace : « P1 » devenait une touche à part
et les caractères de chaque trame étaient décalés (812 trames « appuyées » au lieu de 1 220 sur ce film). Le
découpage se fait maintenant sur `|` seul, le préfixe `P<n> ` est retiré. Test : `tas_logkey` (échoue sans le
correctif). Les films au `LogKey` sans préfixe (par exemple `dadinfinitum`) n'étaient pas touchés. Tout résultat
obtenu avec un BK2 à préfixe `P1` avant cette version est à refaire.

**`deepeel bh LIBGAMBATTE ROM --tas FILE`.** Rejoue un film sur le `libgambatte.so` de BizHawk
(`BizHawk/Assets/dll/`), chargé par `dlopen` (jamais copié dans le dépôt). L'API C de cette bibliothèque porte les
rappels d'exécution, de lecture/écriture et de CD-logger : c'est un moteur indépendant de m0boy. Sorties :
`--cov` (drapeaux par octet de ROM : 1 opcode, 2 opérande, 4 donnée), `--ranges` (plages exécutées `banque:adresse`),
`--ppm`, `--shot-every N PREFIXE`, `--bios`. Observation (SML2, `mugg_masterjun`, 2 752 trames, sans boot ROM,
d'après l'outil) : 15 148 octets de ROM exécutés dont 7 894 opcodes. Limite : ce film a été enregistré avec le cœur
GBHawk (`Core GBHawk` dans l'en-tête), pas avec Gambatte ; Gambatte le suit sans garantie d'exactitude trame à trame.

## 0.182.1 — film GBHawk : profil de boot DMG, trace de registres

- Un BK2 déclarant `Core GBHawk` avec boot ROM DMG reçoit le même alignement de trame que Gambatte
  (334 trames de boot retirées). Avant, le film `mugg_masterjun` (SML2) partait avec 334 trames de décalage.
- `DEEPEEL_TAS_REGS=<fichier>` : une ligne `trame pc sp a bc de hl` par vblank du film (worker TAS).
- Comparaison avec la trace GBHawk (`tools/gbhawk_ref`, 2 752 trames) — observation de l'outil, non concluante :
  à décalage 333 le SP coïncide sur de longues plages (p. ex. trames 531–1186) avec des écarts isolés ; les
  captures d'écran coïncident parfois (trame 450 : 0 pixel de différence) et divergent ailleurs. L'échantillonnage
  du registre au vblank dépend de la phase exacte du cycle : la première divergence réelle n'est pas établie.

## 0.183.0 — NES : source ROM dans l'archive `rtcode`

Le code exécuté en RAM ($0000–$07FF) porte désormais, dans l'archive `--rtcode` NES, l'index ROM de la dernière
lecture PRG ayant alimenté le store de son premier octet (`-1` sinon). Provenance approximative (même heuristique
que le rattachement des copies NES), pas une dépendance exacte.

## 0.184.0 — SMS/GG/SG/MSX : source ROM dans l'archive `rtcode`

Le code exécuté hors ROM renseigne l'index ROM du premier octet quand la provenance Z80 (copie contrôlée par
valeur, `valid_origin`) le rattache à la ROM ; `-1` sinon. Les tests existants passent ; aucune fixture SMS/MSX
n’affirmait la valeur de la source en 0.184.0 ; le test `rtcode_sms_source` (0.184.1, fixture `fix_sms_ramsrc.sms`) épingle `c000 3e42 → ROM 512`.

## 0.185.0 — MD : source ROM dans l'archive `rtcode`, octets RAM corrigés

- Une écriture en RAM 68000 du même `MOVE` qui vient de lire la ROM (valeur contrôlée octet par octet) enregistre
  l'index ROM source ; l'archive `--rtcode` MD le porte pour le premier octet du code exécuté en RAM (`-1` sinon).
- Correctif : les octets archivés du code RAM venaient d'un `peek` de la ROM (donc faux, souvent 0) ; ils sont lus
  dans la RAM de travail. Fixture `fix_md_ramsrc.md`, test `rtcode_md_source`.
- Seules les copies d'un seul `MOVE` (ROM → RAM, même taille) sont rattachées ; `MOVEM`, blocs DMA et copies
  transformées ne le sont pas.

## 0.186.0 — archive neutre `rtcode` : colonne producteur (MD, NES)

Le fichier `--rtcode` des plateformes à archive neutre gagne une 5e colonne `producteur` : dernier octet ROM lu
avant le store de l'octet (approximation, comme `rt_derived` sur GB), `-1` sinon ; il vaut la source quand la copie
est verbatim. Câblé sur MD et NES ; SMS/MSX/PCE écrivent `-1`. Le compteur `derived` de l'archive existe mais
n'est pas encore rapporté dans le texte. Les tests `rtcode_md_source` (producteur = source sur copie verbatim) et
`rtcode_sms_source` suivent le nouveau format ; aucune fixture de code généré (non verbatim) sur MD/NES encore.

## 0.186.1 — MD : code généré, producteur rapporté

Le rapport MD ajoute `runtime code archive: N variants, A attached…, D generated with an approximate ROM producer…`.
Fixture `fix_md_ramgen.md` (mot ROM lu, inversé, stocké en RAM + `rts` immédiat), test `rtcode_md_generated`.
Limite constatée, épinglée par le test : le producteur est le dernier octet ROM lu avant le store, donc l'`rts`
stocké en immédiat reçoit aussi `1024` alors qu'il n'en dérive pas. Seule une provenance de dépendances exacte
(J14, reste ouvert) lèverait cette imprécision.

## 0.186.2 — NES : résumé de l'archive rtcode dans le rapport

Même ligne que MD (`runtime code archive: …`). Pas de fixture NES de code généré encore.

## 0.187.0 — MD : producteur par propagation à travers les registres

Le producteur de l'archive `rtcode` MD n'est plus « le dernier octet ROM lu » : une teinte (index ROM) suit D0–D7/A0–A7
et la RAM de travail, propagée instruction par instruction d'après le texte du désassemblage (`move`/`movea`,
`moveq`/`clr`, `lea`, ALU à deux opérandes, formes à un opérande ; `movem` et les pushs ne propagent rien). Le `rts`
stocké en immédiat n'a plus de producteur (`-1`), le mot ROM lu puis inversé puis stocké garde `1024`.
Limites : un seul index représentatif (pas l'ensemble des dépendances) ; modes d'adressage lus seulement comme
texte ; teintes des registres non remises à zéro entre chemins ; `movem`, `DIV/MUL` à paires, `exg`, `swap`
inter-registres non modélisés. J14 « provenance exacte » reste donc ouvert sur les autres plateformes et sur ces cas.

## J11/J12 : adaptateur gambatte niveau B (exécuté)

`tools/gambatte_trace.patch` (observation/forçage des 16 conditionnels de `cpu.cpp`, gambatte-core de
pokemon-speedrunning) et `tools/gambatte_lr.cpp` (adaptateur `DpLrTraceApi` en processus, démarrage `NO_BIOS`)
ont été exécutés sur les fixtures de `test_lr_parity` avec le pilote de fourches `dp_lr_explore` (observations de
l'outil). Un pas = un `runFor` d'un échantillon ; sur HALT l'horloge avance (borne ~4 trames) jusqu'au réveil ; le
prefetch du HALT n'est pas compté comme exécution. Débuts d'opcode ≥ $0100, gambatte contre m0boy :
`branch` 20/19, `loop` 3/2, `copy1` 13/12, `copyx` 14/13, `unreach` 5/4, `pal` 5/4, `jumptable` 17/16,
`nsdata` 28/27, `vblank` 28/27, `probes` 12/11 : l'écart constant de 1 est le `nop` en $0100, exécuté par gambatte
(PC initial $0100) et non compté par le parité m0boy. `irq` : 32 431 débuts, et ce n'est pas un défaut de l'adaptateur : gambatte émet de vrais VBlank, donc le HALT en
$0158 se réveille, le gestionnaire revient en $0159 et la traîne de `nop` du remplissage s'exécute jusqu'à la fin de
la ROM (le parité m0boy ne la voit pas : pas de second VBlank, et il exclut le remplissage par `DP_SF_PAD`). Fourches de gambatte :
`branch` 6, `copy1` 4, `jumptable` 2.
`rom_index` suit les banques (`GB::dpRomIndex` ajouté au patch) : sur `mbc5` et `closure` les débuts de banque 2/3
sortent à $8000/$C000, l'index compact de l'explorateur. La valeur lue est transmise (`GB::dpPeek`, sans effet de bord, ROM/WRAM/HRAM seulement ; 0 ailleurs, et 0 pour les écritures). Test : `lr_gambatte_parity` (ctest) compare les décomptes de débuts d'opcode ci-dessus ; il se saute (code 77) sans
`DEEPEEL_GAMBATTE_LR` (binaire produit par `tools/gambatte_lr_build.sh DIR`, qui clone le cœur et applique le patch).
Les callbacks `dma` (OAM DMA par $FF46, HDMA/GDMA à `Memory::dma`) et `bank` (`setRombank0`/`setRombank`) sont branchés
(`dp_trace.h` dans le patch) : `fix_dma` voit 1 copie, `mbc5` 3 bascules, `closure` 16 ; `fix_hdma` en voit 1 avec `GLR_CGB=1`
(cause du cas précédent : l'en-tête de la fixture sans drapeau CGB mettait le cœur en compatibilité DMG, où le HDMA est
désactivé ; l'adaptateur pose alors le drapeau dans sa copie de la ROM). Le callback `bank` signale aussi VBK (fenêtre 2) et SVBK (fenêtre 3), observés
seulement en mode CGB (fixture `fix_cgbbank`, 2 changements ; m0boy, DMG, n'en voit aucun). Limites : pas de parité de copies/banques contre
m0boy, seulement des décomptes. J11/J12 restent donc ◐.

## 0.187.3 — rapport du niveau B : copies matérielles et bascules de banque

`dp_lr_explore` branche enfin les observateurs `dma` et `bank` : le rapport
`--libretro` affiche « hardware copies seen » et les bascules par fenêtre
(rom0/romx/vram/wram). Sur gambatte en mode CGB : `fix_dma` 1 copie, `fix_hdma`
1 copie, `fix_cgbbank` vram 1 / wram 1, `mbc5` romx 3. Observations de l'outil,
cumulées sur tous les chemins ; ce ne sont pas encore des enregistrements
typés dans l'archive de copies. m0boy reste DMG-only par conception (Gamebuino
Meta, 32 Ko de RAM) : un éventuel CGB dans m0boy devra être une option de
compilation qui laisse la cible DMG inchangée.

## 0.187.4 — banques VRAM/WRAM sélectionnées

Le rapport du niveau B ajoute deux masques : banques VRAM (VBK) et WRAM (SVBK) sélectionnées sur l'ensemble
des chemins (`fix_cgbbank` : VRAM 02, WRAM 08). Test `lr_gambatte_parity` étendu. Observation de l'outil ; les copies
ne sont pas encore étiquetées par banque.

## J11/J12 : parité des copies tuple à tuple

L'adaptateur gambatte imprime chaque copie matérielle (`GLR_COPIES=1`). Les tuples source→destination→longueur
sont comparés à ceux de l'explorateur m0boy et épinglés dans `lr_gambatte_parity` : OAM DMA `$3000→$FE00` (160 octets)
et HDMA `$4000→$8000` (256 octets), identiques des deux côtés. La destination HDMA de gambatte, relative à la VRAM,
est rebasée en `$8000` dans le patch. Reste : banques ROM comparées une à une (seuls les décomptes le sont) et
fixtures à plusieurs copies.

## J11/J12 : parité de la séquence de banques ROM

Sur `fix_mbc5`, la séquence de banques de la fenêtre ROMX vue par gambatte (après la banque initiale 1 posée au chargement)
est `2 3`, celle que `explore` consigne pour m0boy (`romN 0 -> 2`, `romN 2 -> 3`). Épinglé côté gambatte dans
`lr_gambatte_parity`, côté m0boy par `test_explorer`. Fixture `fix_mbc1m1` ajoutée (voir « Écart MBC1 mode 1 »).

## 0.187.5 — courses de données de `--jobs` (trouvées par la campagne J13)

Un run `--jobs 4` sur Super Mario Land 2 abortait par intermittence (`double free or corruption`, 2 lancements sur 8
à 15 s). Compilé avec AddressSanitizer (`-Wl,--allow-multiple-definition`, `ASAN_OPTIONS=detect_odr_violation=0`),
deux défauts distincts apparaissent :

- **Tables de hachage partagées** (`fork_counts`, `callers`, `sites`) : les explorateurs de vidage les agrandissaient
  sans verrou et l'un libérait le tableau que l'autre lisait. Un verrou par table ; les tableaux remplacés par une
  croissance sont conservés jusqu'à `dp_map_free` (un compteur incrémenté sur un tableau périmé juste après une
  croissance est perdu : borné et rare). La liste d'appelants se modifie sous le verrou de sa table.
- **Masques de vivacité des sections** (`dp_section_live_*`) : mise à jour du masque et reconstruction de `ctx_seen`
  sans verrou, d'où un `double-free`. Chemin rapide sans verrou quand le bit est déjà posé ; sinon verrou, revérification,
  une seule reconstruction.

Après correction : 0 échec sur 12 lancements, 8 lancements sous AddressSanitizer sans erreur, 125 tests verts.
Les campagnes J13 antérieures en `--jobs` pouvaient donc être faussées par ces courses.

## J13 : campagne sur ROMs réelles, GB (observations de l'outil)

Binaire 0.187.5, `--jobs 4 --time-limit 240`, ROMs de `m0boy/roms` (hors dépôt), machine concrète DMG, RAM à zéro,
registres événementiels statiques. Ce sont des observations de l'outil, pas des mesures de matériel ; les trois runs
s'arrêtent au mur de temps, donc ce sont des bornes basses de couverture, pas des fermetures.

| ROM | pas | chemins | forks (branche / irq / touche / p1) | sections | exécution hors ROM (rattachée à une copie ROM) | résidu inconnu |
|---|---|---|---|---|---|---|
| Super Mario Land 2 | 80,0 M | 12 080 | 214 628 (10 866 / 3 / 201 263 / 2 496) | 8 773 | 1 162 167 (2 109) | 65 333 o en 2 790 plages |
| Tetris DX (mode compat. DMG) | 160,0 M | 83 330 | 287 050 (9 959 / 443 / 273 400 / 3 248) | 7 621 | 18 787 660 (278 972) | 58 313 o en 1 983 plages |
| Pokémon Jaune (mode DMG) | 500,8 M | 40 848 | 119 527 (20 431 / 73 / 95 823 / 3 200) | 17 026 | 27 025 048 (194 231) | 149 263 o en 2 159 plages |

Saturations déclarées, jamais silencieuses : 4 / 8 / 26 murs de pas, 201 348 / 193 540 / 61 870 débordements de file,
18,5 M / 14,9 M / 67,5 M forks plafonnés par site. Les trois ROMs sont donc loin d'être épuisées.

Limites : m0boy est DMG-only, donc Tetris DX et Pokémon Jaune sont explorés dans leur mode de compatibilité DMG
(pas de VBK/SVBK/HDMA réels) ; le niveau B gambatte, borné par défaut, sature très tôt sur ces deux ROMs
(884 / 385 pas). Cette campagne a révélé les courses de données de `--jobs` corrigées en 0.187.5.
Reste pour J13 : MD, NES, PCE, MSX sur ROMs réelles, et l'audit complet de la matrice §2.1.

## Écart MBC1 mode 1 : fenêtre ROM0 (J11/J12, trouvé par fixture)

`fix_mbc1m1` (1 Mio, MBC1) écrit `$6000=1` (mode 1) puis `$4000=1` : la fenêtre ROM0 (`$0000-$3FFF`) affiche alors la
banque `$20` et ROMX la banque `$21`. Observation de gambatte (`lr_gambatte_parity`, assertion fenêtre ROM0 = 32) :
conforme. Observation de m0boy/deepeel : les écritures `MODE` et `RAMB` sont vues (2 chacune) mais l'exécution reste
dans la banque 0 (13 octets de code en banque 0, 2 sections) : **le remappage de la fenêtre ROM0 n'est pas modélisé**,
donc le code placé en banque `$20/$40/$60` d'une grosse ROM MBC1 est mal attribué. Écart réel, non corrigé : la
correction touche le runtime généré de m0boy (hors de ce dépôt). Le test ne fige pas le comportement fautif de m0boy.

**Corrigé en 0.187.7.** m0boy : `gbl_core.c` remappe `gbl_rmap[0..3]` sous garde `GBL_MBC == 1 && !GBL_ROM_STREAM &&
GBL_ROM_BANKS > 32` (aucun coût pour les cibles de petite ROM) et expose `gbl_rom0_bank` (variable séparée : `gbl_cpu_t`
et les fichiers d'état sont inchangés). deepeel : `dp_gbl_bank_of()` remplace `pc < 0x4000 ? 0 : rom_bank` aux sites
vivants (attribution d'exécution, cibles de fourche, voies de session, flux d'appel, lectures de copie). Test
contractuel `mbc1m1` dans `test_explorer` (code avant le basculement en banque 0, après en banque `$20`).
Reste : les sites qui lisent une image d'état différée (`explorer.c` graines, `frontier_disk.c`) supposent encore la
banque 0 pour `pc < $4000` ; ils n'affectent que la priorité/dédup des graines différées d'une ROM MBC1 ≥ 1 Mio.

## 0.187.9 — état du décodeur SGB porté par les images de fourche

Le décodeur de paquets SGB (`sgb_bit`, `sgb_buf`, écritures sur `$FF00`) vit dans l'explorateur, pas dans la machine :
une fourche prise en plein paquet repartait avec un décodeur au repos. Chaque image d'état porte désormais un
trailer de 24 octets (magic `SGB1`, bit courant, 16 octets) écrit par `ex_save` et relu par `ex_load` (`explorer.c`) ;
`ex->sb = ex->mb + 24`, le hash de dédup ne couvre que la partie machine (`ex->mb`). Une image sans trailer valide
(autres chemins d'écriture) se lit « décodeur au repos ». Les fichiers spool/lot existants sont refusés (taille
d'image différente) : ils se relancent à neuf. Test `explorer` : aller-retour mi-paquet et image sans trailer.
Non fait : rendu bordure/palettes SGB et typage associé.

## 0.188.0 — options communes mutualisées (nes, pce, md) et arrêt coopératif partagé

Les trois analyseurs d'options `nes`/`pce`/`md explore` répétaient la même chaîne `else if` (`--max-total`, `--queue`,
`--lot`, `--lot-drain`, `--tree`, `--jobs`, `--novelty*`, `--ctx-cap`, `--second-pass`, `--export-state`, `--watch`,
`--watch-dump`, `--text`, `--map`, `--evidence`, `--rtcode`). Elle vit maintenant une fois dans `src/cli_common.h`
(`DP_CLI_COMMON`, plus `DP_CLI_PLAYED` pour NES/PCE : `--max-steps`, `--loop-cap`, `--fork-cap`, `--play`, `--sessions`,
`--seed`, `--no-irq-fork`). Ce que cela apporte de visible :
- **`--time-limit SEC` pour NES et PCE** (jusque-là MD seul) ; SIGINT est aussi un arrêt propre pour ces trois commandes.
  Vérifié : NES DuckTales `--time-limit 8` rend la main à 10 s, PCE Raiden à 8 s, rapport écrit, code 0.
- Un drapeau d'arrêt unique `dp_stop` (`src/explore/stop.c`, dans `deepeel_core`, donc partagé par les clones
  `--jobs`, qui avaient chacun leur copie préfixée de l'ancien `dp_md_stop`).
Non mutualisé (réel, mais pas fait) : les boucles `run_path`/`novelty_search`/`second_pass_seed`/`lot_spill` des
`explore.c` md/nes/pce/sega (≈ 8 000 lignes, états de machine différents) et le squelette de `jobs.c`
(≈ 470 lignes pour 3 plateformes) ; GB et Sega gardent leur propre analyseur et leur propre arrêt.

## Recompilation : répartition des rôles avec m0boy (note 2026-11-04)

m0boy est le recompilateur (`gbrecomp ROM --coverage X.cov`, tables `gbl_tables`, repli interpréteur pour ce que la
couverture ne prouve pas). deepeel n'en écrit pas un second : il fournit la couverture (`--cov`, format m0boy
`bank addr flags hits`, 1 exec / 2 entrée / 4 spéculatif / 8 données) et l'archive `--rtcode`.

Première mesure de bout en bout (observation de l'outil, Super Mario Land (World), `explore --time-limit 120`, 6,8 s
réelles) : `gbrecomp --target pc --coverage sml.cov` compile **46 584 instructions en 234 régions, « interpreter only: 0 »**,
10 602 enregistrements laissés en données (flag 8), 5 996 entrées de dispatch. (La cible Meta plafonne à 6 963 par budget
flash : ce n'est pas un défaut de couverture.) Écart restant pour « sans interpréteur » :
- **code exécuté en RAM/VRAM/HRAM** : 8 341 instructions distinctes, dont 8 263 sans source ROM (code généré). Le `.cov`
  ne porte que des offsets ROM : `gbrecomp` n'a aujourd'hui aucun moyen de les recevoir, donc elles passeraient par
  l'interpréteur (ou seraient fausses). C'est la prochaine interface à définir avec m0boy (format de l'archive `rtcode`
  en entrée de `gbrecomp`) ;
- **1 079 octets de ROM inconnus** en 122 plages (dont du code mixte aux frontières) ;
- les trous matériel listés dans `docs/COUVERTURE.fr.md` §3 (un comportement non émulé ne se recompile pas).
Non vérifié : que le binaire recompilé reproduise l'exécution (comparaison trace à trace) ; que ces 46 584 instructions
couvrent tout ce qu'une partie réelle exécute.

## 0.188.1 : export du code RAM pour m0boy, éviction corrigée (2026-11-04)

- `deepeel explore ROM --ram-code f` écrit le code WRAM/HRAM exécuté en variantes
  d'octets contigus (entrée de `gbrecomp --ram-code f`, m0boy 18639cd). Les
  instructions que seule une fourche forcée a atteintes sont écartées
  (`--ram-code-forced` pour les garder) ; les octets inconnus entre deux
  instructions exécutées ne sont jamais devinés.
- Correctif : la règle d'éviction « exécution dans des données verbatim »
  coupait un chemin naturel après la première instruction d'un code copié
  ROM→WRAM. L'archive `rtcode` était tronquée (fixture `wramexec` : 2 entrées au
  lieu de 9). Elle ne s'applique plus qu'aux chemins forcés pour la WRAM.
- Correctif : `run_sliced` (MD) ne s'arrêtait pas sur un budget non épuisé après
  une tranche (`--unbounded` s'arrêtait après une tranche).
- Observations de l'outil : sur *Super Mario Land*, 0 variante naturelle (8 124
  instructions d'archive, toutes forcées). Sur la fixture `wramexec`, une
  variante de 6 octets ; le binaire généré donne les mêmes empreintes avec et
  sans variante, instructions interprétées 5 → 2.
- Matrice COUVERTURE : MSX J5 (`--export-state`) et O3 (`--watch-dump`) passent de ✗ à ◐ — les
  options existaient (backend commun Sega/MSX) mais la cellule était périmée et `--export-state`
  MSX n'avait aucun test ; `msx_export_state` l'épingle. Le nombre de cellules ouvertes reste 91
  (◐ compte comme ouvert).
- Run Sonic `--unbounded` (10 min, disque Windows) : 1 chemin, 16 777 216 pas, 642 301 états
  écrits sur le lot, 0 relu ; 4,3 % des octets ROM exécutés. Arrêt sur la limite de temps, pas une
  exploration terminée : l'ordre « lot relu après épuisement de la file » reste à valider sur un run plus long.

## 0.189.0 : MD sessions jouées (2026-11-04)

- `md explore ROM --play-frames N [--play-sessions K] [--play-seed S]` : K sessions (8 par défaut)
  de N frames depuis la mise sous tension, manette aléatoire tenue 4..43 frames (xorshift,
  directions opposées exclues), chacune un chemin naturel borné en frames. Déterministe à graine égale.
  Rapport : `played sessions: K, F frames`. Avec `--jobs 2` elles restent sur l'instance primaire.
- Limites (cellule MD J1 : ◐) : pas de pool de checkpoints partagé, pas de multi-thread des
  sessions, pas de scénarios attract/script ; une ROM sans boucle de frame (fixture `pad_effect`)
  donne 0 frame jouée.

## 0.190.0 : MD S4, tables de sauts `jmp d8(pc,Xn)` (2026-11-04)

- Sur un `jmp d8(pc,Xn)` observé, la base de table est lue statiquement (`pc+2+d8`) ; les entrées
  `bra.s`/`bra.w` consécutives (2 à 128) donnent des gestionnaires non encore atteints, semés comme
  l'autre côté d'un conditionnel (rapport : `jump tables (S4…)`). Fixture `fix_md_s4`, test `md_s4_table`.
- Limites (cellule ◐) : pas de tables de mots/offsets (`move.w (pc,d0),d0 ; jmp (pc,d0)`), pas de
  `jmp (An)` à base calculée, entrées `jmp abs.l` non suivies.

- Sega/MSX : les cellules d'écran de Go-Explore (`--novelty-cells 1`, empreinte d'écran + octet de
  vies appris) existaient sans test ; `z80_novelty_cells` les épingle sur SMS et MSX (fixture
  `fix_z80_branch`). Matrice J4 SMS/MSX mise à jour (toujours ◐ : pas de stratégie de choix de segment
  du pool de sessions).

## 0.191.0 : GB S4, base de table dans DE/BC (2026-11-04)

- Le `jp hl` exécuté reconnaît aussi `ld de,nn` / `ld bc,nn` suivi d'un `add hl,de` / `add hl,bc`
  exécuté avant le saut ; un `ld hl,nn` proche qui ne donne aucune entrée n'arrête plus la recherche
  (le motif `ld hl,0 ; add hl,de` ne cachait la vraie base que dans l'ancienne version).
- Fixture `fix_jptable_de`, test `gb_jp_table_de` (échoue sans le correctif, vérifié).
- Limite : la fenêtre reste de 24 octets de code droit, l'index n'est pas évalué (toutes les
  entrées, ≤ 64, sont prises) ; une base calculée par arithmétique autre que `add hl,rr` n'est pas suivie.

## 0.192.0 : MD, sessions jouées réparties sur `--jobs 2` (2026-11-04)

- `--jobs 2` accepte désormais une seule entrée si `--play-frames` et `--play-sessions ≥ 2` : l'instance
  primaire joue les sessions paires, la secondaire les impaires (`play_from/play_step`), puis fusion.
- Le rapport additionne `played sessions` des deux instances ; test `md_play_jobs` (union observée
  identique à l'exécution mono-instance sur la fixture).
- Limite : pas de pool de checkpoints partagé entre instances ; deux instances seulement.

## 0.193.0 : SMS/GG, écritures YM2413 typées (2026-11-04)

- Le rapport `deepeel z80 explore sms|gg` ajoute `YM2413 typed writes` : les écritures de données `$F1`
  sont classées selon le registre verrouillé par `$F0` (instrument utilisateur 00-07, rythme 0E,
  F-number 10-18, key/block 20-28, instrument/volume 30-38, autre).
- Observation de l'outil sur les chemins explorés (naturels et forcés comptés) ; la puce FM n'est
  toujours pas émulée. Fixture `fix_sms_ym2413`, test `sms_ym2413_typed`.

## 0.194.0 : MSX, ports V9938 signalés (2026-11-04)

- Le rapport `deepeel z80 explore msx` ajoute `MSX2 V9938 ports` quand le programme écrit sur `$9A`
  (palette) ou `$9B` (registre indirect) : un jeu MSX2 n'est plus silencieusement pris pour MSX1.
- Observation des écritures seulement ; le V9938 (modes graphiques, blitter, palette) n'est pas émulé.
  Fixture `fix_msx_v9938`, test `msx_v9938_ports`.

## 0.195.0 : PCE, option `--multitap` (2026-11-04)

- `deepeel pce explore ROM --multitap` active le modèle d'adaptateur cinq manettes déjà présent dans
  `pcemach.c` (CLR remet le balayage à la manette 1, chaque SEL montant avance) ; le rapport l'indique.
- Les manettes 2 à 5 restent au repos : modèle d'observation, pas une mesure de matériel. L'état du
  balayage est global au processus, donc `--multitap` force une seule instance (`--jobs` ignoré, signalé).
- Test `pce_multitap_option`. Limite : aucune entrée jouée sur les manettes 2-5.

## 0.196.0 : PCE, manettes 2-5 jouées avec `--multitap` (2026-11-04)

- En jeu (`--play`, sessions), les manettes 2 à 5 rejouent l'entrée de la manette 1 tournée de n bits :
  elles diffèrent entre elles et restent déterministes. Sans `--multitap`, rien ne change.
- Modèle d'observation arbitraire (pas des entrées de joueurs réels) ; le test `pce_multitap_option`
  couvre maintenant une session jouée avec l'option.

## 0.197.0 : PCE, écritures CD-ROM2/ADPCM typées (2026-11-04)

- Le rapport `deepeel pce explore` compte, parmi les écritures de registres journalisées, celles de
  l'interface CD-ROM2 (`$1800-$1BFF`) : ADPCM (`$180A-$180E`, `$1860-$1869`) et autres. Un code qui
  les atteint est signalé au lieu d'être silencieusement pris pour du HuCard pur.
- Observation du journal (plafonné, débordement rapporté) ; aucun CD-ROM2 ni ADPCM n'est émulé.
  Fixture `fix_pce_adpcm`, test `pce_adpcm_typed`.

## 0.198.0 : PCE, écritures SuperGrafx typées (2026-11-04)

- Le rapport `deepeel pce explore` compte les écritures journalisées vers le VPC (`$0008-$000F`) et le
  second VDC (`$0010-$0017`) de la page matérielle : un jeu SuperGrafx est signalé, pas confondu avec
  un jeu PC Engine standard. Ni VPC ni second VDC ne sont émulés ; observation du journal plafonné.
- Fixture `fix_pce_sgx`, test `pce_sgx_typed`.

## 0.199.0 : MD, les sessions jouées ne sont plus coupées par le plafond de visites (2026-11-04)

- Bogue : le plafond de visites par instruction (64 par trame) coupait les sessions jouées avant la
  première trame dès qu'une boucle d'initialisation dépassait 64 tours (Sonic 1 : « played sessions: 6,
  0 frames »). Le plafond est levé pendant une session jouée (comme pour un film TAS) ; la session reste
  bornée par `--play-frames` et `--max-total`.
- Fixture `fix_md_longloop`, test `md_play_longloop` (échoue sans le correctif, vérifié).
- Observation de l'outil sur Sonic 1 (USA, Europe), `--play-frames 1800 --play-sessions 6`, 35 s :
  10 800 trames jouées, **octets exécutés 31 740 (6,1 %)** contre 4 506 (0,9 %) avant, dont 9 996
  seulement par fourches. L'union « observée » affiche 99,96 % parce que le jeu lit toute la ROM
  (somme de contrôle) : ce n'est pas une couverture, la mesure à retenir est le code exécuté.
- Limite : une seule graine, pas de progression volontaire dans les niveaux ; boucles réellement
  infinies sans trame bornées seulement par le budget total.

## 0.200.0 : MD, démo (aucune touche) prioritaire, plafond de 2^24 pas corrigé (2026-11-04)

- `deepeel md explore ROM --demo-frames N` : avant toute fourche, la console tourne N trames depuis
  la mise sous tension **sans bouton pressé** (mode attract / démo), chemin naturel. Le rapport ajoute
  `demo (no button pressed, from power-on): N frames, K ROM bytes executed`. Ordre voulu :
  démo, puis TAS, puis le reste. Test `md_demo_frames`.
- Bogue (touchait tout chemin long) : `dp_mdmach_run` renvoie `cut = 1` quand une tranche de 2^24 pas
  est épuisée ; `run_sliced` s'arrêtait donc à la première tranche, plafonnant en silence tout chemin
  naturel à 16,7 M de pas (≈ 2 434 trames de Sonic 1). Seul le budget de l'appelant termine désormais le chemin.
- Bogue de test révélé : `demo_frames` non initialisé dans les options par défaut (échec aléatoire de `md_explore`).
- Observations de l'outil, Sonic 1 (USA, Europe), démo seule (une exécution chacune) :
  7 200 trames, 29 s, 31 648 octets exécutés par la démo (6,0 %) ; 30 000 trames, 119 s, 37 266 octets
  (7,1 %). La démo plafonne vite : l'attract de Sonic 1 ne montre qu'un niveau ; le reste du code
  demande des touches (TAS) ou des fourches. Total avec fourches : 48 004 octets (9,2 %).

## 0.201.0 : `gbconform`, tableau de passage de m0boy sur les ROMs de test (2026-11-04)

- Nouvel outil d'observation `tests/gbconform.c` (cible `gbconform`, hors `ctest`) : exécute des ROMs de test GB
  sur le cœur m0boy tel que deepeel le pilote et décide par protocole (registres Mooneye, texte série ou RAM de
  cartouche Blargg, `$FF82` gbmicrotest).
- Résultats consignés dans `m0boy/docs/GB_CONFORMANCE.fr.md` (observations de l'outil sur un cœur DMG sans boot ROM) :
  948 ROMs à protocole machine, 430 passent, 291 échouent, 227 sans verdict ; Mooneye 31/115, gbmicrotest 354/513,
  Blargg 20/58 (cpu_instrs individuels tous passés). Gambatte, mealybug et acid2 attendent une comparaison de captures.

## 0.250.2 — axe 10 : recompilation totale des ROMs à 100 % de couverture

Les campagnes 0.249.x ont atteint **100,000 % connus** sur quatre ROMs
(`results/gb/`). Le tableau « ROM → recompilé → causes restantes »
(`gbrecomp --target meta --coverage carte.png`, chiffres de l'outil) :

| ROM | enregistrements | compilé | interpreter-only | données prouvées |
|---|---|---|---|---|
| Puzzle Boy (Japan) | 17 867 | 8 601 inst. en 90 régions | **0** | 379 |
| BattleCity (Japan) | 15 566 | 8 601 inst. en 93 régions | **0** | 171 |
| Master Karateka (Japan) | 17 536 | 8 601 inst. en 90 régions | **0** | 326 |
| Game Genie (USA) (v2.1) (Unl) | — | refusé : l'en-tête annonce plus que la taille du fichier (multicart) | — | — |

Les 8 601 sont le **plafond de budget flash** de la carte cible, pas un
repli : aucun octet couvert ne retombe dans l'interpréteur. Causes
restantes : aucune sur ces trois ROMs pour l'exécution ; le Game Genie
attend un lecteur tolérant aux en-têtes multicart. La recompilation sans
interpréteur est atteinte sur couverture 100 % — l'axe 10 tient son
objectif.

## 0.249.87 — axe 11 : deepeel sur les ROMs de test matériel

Inventaire hors dépôt (aucune ROM dans le dépôt) : `~/dev/gb-test-roms/`
(Blargg cpu_instrs/mem_timing), `~/dev/game-boy-test-roms/` (mooneye,
mealybug, dmg-acid2, cgb-acid2, SameSuite, rtc3test…), `~/dev/m0boy/roms/gb/test/`
(doublons pratiques) ; SMS : `~/dev/m0boy/roms/sms/ZEXALL*`.

Explorations deepeel (bornées, observations de l'outil) :

- **ZEXALL SDSC (SMS, 32 Kio)**, 30 M pas, 588 courses : map connue
  **95,4 %**, 0 fault — mais 65 314 écritures dans des octets exécutés
  (l'auto-modification est le mode de fonctionnement du testeur Z80, il
  s'exécute depuis la RAM) : la preuve passe par les frères de copie (S5)
  et l'archive de code en RAM, pas par l'exécution directe.
- **Blargg cpu_instrs individuels (GB)**, 3 M pas chacun : 01-special
  **99,88 %** connus, 04-op r,imm **99,94 %**, 09-op r,r **99,94 %** — les
  suites de test matériel sont bien des cas quasi 100 % (axe 11c).
- **09-op r,r, la réserve** : 8210 enregistrements de couverture mais 53
  octets de code exécuté et 8157 marqués données — 250 607 fourches
  plafonnées (cap 16/site, non exposé au CLI GB) sur le site de
  distribution du harnais blargg. Le code du test n'est ni exécuté ni
  atteint par la fermeture statique (« 3 stopped by data/padding ») : il
  faut résoudre la distribution indirecte du harnais pour convertir ces
  « données » en code. Amélioration de couverture à venir, pas un échec.
- `--fork-site-cap N` (0.249.88) : le cap de fourches par site du GB (16,
  compteur par octet) est exposé au CLI (255 max, `--unbounded` le met à 255).
  Mesure sur la réserve 09-op r,r : cap 255, 13 M pas, 1109 courses —
  **toujours 53 octets de code** et 3,2 M de fourches plafonnées : le cap
  n'est pas le verrou, la distribution indirecte du harnais l'est (les
  variantes de fourche retombent dans la même boucle sans atteindre de
  nouveau code). À suivre côté résolution de cibles indirectes.
- Recompilation (axe 10, première ROM de test) : `09-op r,r.gb` via
  `gbrecomp --target meta --coverage` deepeel — 8210 enregistrements, 53
  instructions compilées, **interpreter-only 0** ; la qualité de la
  recompilation suit la couverture du code, le repli ne réapparaît pas.

## 0.202.0 : NES et PCE, `--demo N` (aucune touche) avant le TAS et les parties (2026-11-04)

- `deepeel nes|pce explore ROM --demo N` : N trames depuis la mise sous tension, manettes au repos (mode attract),
  jouées **avant** le TAS, les parties aléatoires, la novelty et les fourches. Rapport : `demo (no button pressed,
  from power-on): N frames`. Même ordre que MD (0.200.0) : démo, TAS, le reste. Tests `nes_demo_frames`, `pce_demo_frames`.
- Les instances secondaires de `--jobs 2` ne rejouent pas la démo. GB, SMS/MSX : non faits (parties jouées sans équivalent).

## 0.203.0 : GB S6, tables de flux inter-banques (2026-11-04)

- Le rejeu de décodeurs ne se limitait qu'aux tables de pointeurs de 2 octets dont les flux sont dans la **même banque**.
  Il reconnaît maintenant les tables à entrées de 3 octets (banque, ptr) ou (ptr, banque) : les départs observés
  gardent leur banque, deux entrées à pas 3 situent la table, qui est étendue dans les deux sens (banque valide,
  pointeur en $4000-$7FFF), puis chaque entrée est rejouée en sélectionnant la banque par une écriture mapper
  ($2000) avant l'appel. Fixture `fix_streams_bank` : le flux de la banque 3, jamais appelé par la ROM, est lu.
  Rapport `stream replay (S6)` : 1 table, 1 candidat (0 sans le correctif).
- Limite restante : tables à stride ≠ 3, banque codée ailleurs que dans l'entrée (octet séparé), registre de banque autre que $2000.

## 0.204.0 : S6 Sega/Z80, tables de flux inter-banques (2026-11-04)

Le rejeu de décodeurs de la famille Z80 (SMS/GG/SG-1000) lit aussi les tables
`(banque, ptr lo, ptr hi)` au pas de 3 : deux départs observés avec leur banque physique
localisent la table, chaque entrée est rejouée depuis l'instantané avec la banque écrite au
registre de slot ($FFFE/$FFFF) puis HL/DE/BC = pointeur. Le rejeu est aussi déclenché à la
sortie de la phase 0 quand la file est vidée (il ne l'était que sur une clôture à file vide).
Fixture : `test_sega_streams` (flux de la banque 3 jamais appelé, lu par la table).
Observation de l'outil, pas une mesure matérielle.

## 0.205.0 : S6 NES (UxROM), tables de flux inter-banques (2026-11-04)

Le rejeu de décodeurs NES lit aussi, sur UxROM (mapper 2), les tables `(banque, ptr lo, ptr hi)`
au pas de 3 : deux départs observés avec leur banque physique localisent la table ; chaque entrée
est rejouée depuis l'instantané avec la banque sélectionnée (`dp_nesmach_enter`) et le mot de page
zéro réglé sur le pointeur. Fixture : `test_nes` (`test_streams_banked`, flux de la banque 0 jamais
appelé). MMC1 et PCE restent à faire. Observation de l'outil, pas une mesure matérielle.

## 0.206.0 : S6 PCE, tables de flux inter-pages (2026-11-04)

Le rejeu de décodeurs PCE lit aussi les tables `(page ROM de 8 Kio, ptr lo, ptr hi)` au pas de 3 :
deux départs observés avec leur page physique localisent la table ; chaque entrée est rejouée
depuis l'instantané avec la page montée sous la fenêtre du pointeur (`dp_pce_enter`, le MPR qu'un
`TAM` poserait), le PC conservé et le mot de page zéro réglé sur le pointeur. Fixture : `test_pce`
(`test_streams_banked`, flux de la page 3 jamais appelé). MMC1 NES reste à faire. Observation de
l'outil, pas une mesure matérielle.

## 0.207.0 : J1 NES, pool de checkpoints partagé (2026-11-04)

`--play-pool N` (NES, N ≤ 64, 0 par défaut) : les sessions jouées aléatoires gardent un checkpoint
toutes les 256 frames (remplacement aléatoire quand le pool est plein) et chaque session suivante
repart d'un checkpoint tiré au hasard au lieu de la mise sous tension, donc plus profond. Les
sessions TAS et la démo restent depuis la mise sous tension. Le rapport affiche « checkpoint
pool: K kept, S sessions started from one ». Fixture : `test_nes` (`test_play_pool`). Reste : PCE,
MD, GB/Z80, multi-thread. Observation de l'outil, pas une mesure matérielle.

## 0.208.0 : J1 PCE, pool de checkpoints partagé (2026-11-04)

`--play-pool N` (PCE, N ≤ 64, 0 par défaut), même schéma que NES (0.207.0) : checkpoint toutes les
256 frames des sessions aléatoires, chaque session suivante repart d'un checkpoint tiré au hasard ;
TAS et démo depuis la mise sous tension. Fixture : `test_pce` (`test_play_pool`). Reste : MD,
GB/Z80, multi-thread. Observation de l'outil, pas une mesure matérielle.

## 0.209.0 : J1 MD, pool de checkpoints partagé (2026-11-04)

`--play-pool N` (MD, N ≤ 64, 0 par défaut), même schéma que NES et PCE : checkpoint toutes les 256
frames jouées (hors démo), chaque session suivante repart d'un checkpoint tiré au hasard au lieu de
la mise sous tension. Test : `md_play_pool` (« checkpoint pool: K kept, S sessions started from
one »). Reste : GB/Z80, multi-thread. Observation de l'outil, pas une mesure matérielle.

## 0.210.0 : J1 famille Z80, pool de checkpoints partagé (2026-11-04)

`--play-sessions N` découpe le budget `--play-steps` en N sessions ; `--play-pool P` (P ≤ 64) garde
un checkpoint à chaque frontière d'époque d'entrée (remplacement aléatoire quand le pool est
plein) et chaque session suivante repart d'un checkpoint tiré au hasard ; le catalogue d'entrées est
décalé d'une position par session. Rapport : « checkpoint pool: K kept, S sessions started from
one ». Test : `sms_play_pool`. Reste : GB, multi-thread. Observation de l'outil, pas une mesure
matérielle.

## 0.211.0 : S6 NES, MMC1 (2026-11-04)

Le rejeu inter-banques NES (0.205.0, UxROM) couvre aussi MMC1 (mapper 1, fenêtre de 16 Kio à $8000,
mode de contrôle 3) : `dp_nesmach_enter` pose le registre PRG comme le port série le ferait
(bank ≤ 15) puis réapplique le mapping ; la taille de banque vient de la taille PRG. Fixture :
`test_nes` (`test_streams_mmc1`, banque posée par cinq écritures série, flux de la banque 0 jamais
appelé). MMC3 et autres mappers restent à faire. Observation de l'outil, pas une mesure matérielle.

## 0.212.0 : S6 NES, MMC3 (2026-11-04)

Le rejeu inter-banques NES couvre MMC3 (mapper 4, fenêtre R6/R7 de 8 Kio, mode PRG 0) :
`dp_nesmach_map_8k` pose R6 ou R7 selon la fenêtre de l'adresse lue, puis réapplique le mapping ;
l'unité de banque des tables est 8 Kio pour MMC3 (16 Kio pour UxROM/MMC1). Fixture : `test_nes`
(`test_streams_mmc3`, banque posée par écritures `$8000/$8001`). Reste : MMC5 et autres mappers,
mode PRG 1 de MMC3. Observation de l'outil, pas une mesure matérielle.

## 0.213.0 : S6 NES, MMC3 en mode PRG 1 (2026-11-04)

Le rejeu inter-banques MMC3 suit le mode PRG courant : en mode 1 la fenêtre commutable est
`$C000-$DFFF` (R6, `$8000` fixe) ; `dp_nesmach_mmc3_mode1` l'indique, `dp_nesmach_map_8k` conserve
le bit de mode et la plage des pointeurs de table suit la fenêtre. Fixture : `test_streams_mmc3_mode1`
(code dans les banques hautes fixes). Reste : MMC5 et autres mappers. Observation de l'outil.

## 0.214.0 : NES, mappers Camerica (71) et UN1ROM (94) (2026-11-04)

Deux cartes de type UxROM entrent dans le pont : mapper 71 (banque de 16 Kio écrite en `$C000+`,
dernière banque fixe en `$C000`) et mapper 94 (banque en bits 2-4 d'une écriture `$8000+`). Le rejeu
S6 inter-banques les couvre via `dp_nesmach_cross16` (UxROM, MMC1, 71, 94 partagent l'entrée
`dp_nesmach_enter`). Fixtures : `test_streams_uxlike(71/94)` dans `test_nes`. Mapper 180 (banque
commutable en `$C000`) reste à faire. Observation de l'outil, pas une mesure matérielle.

## 0.215.0 : NES, mapper 180, fenêtre de pointeurs générique (2026-11-04)

Mapper 180 (Crazy Climber : banque 0 fixe en `$8000`, 16 Kio commutables en `$C000`) rejoint le pont
et le rejeu S6 inter-banques. La plage des pointeurs de table n'est plus codée en dur :
`dp_nesmach_window` la donne par carte (`$8000-$BFFF`, `$C000-$DFFF` pour MMC3 en mode 1,
`$C000-$FFFF` pour le 180). Fixture : `test_streams_180`. Reste : MMC5 et autres mappers.
Observation de l'outil, pas une mesure matérielle.

## 0.216.0 : PCE, `--seed-vectors` (G1) (2026-11-04)

`--seed-vectors` existait pour NES ; la PC Engine l'a aussi : les cibles des vecteurs IRQ2/BRK
(`$FFF6`), IRQ1 (`$FFF8`), TIMER (`$FFFA`) et NMI (`$FFFC`) partent comme racines forcées (vecteur
hors de la page haute ou hors du mapping ROM : refusé et compté). Le rapport indique
« vector roots ». Fixture : `test_seed_vectors` dans `test_pce` (cibles atteintes avec l'option,
absentes sans). Observation de l'outil, pas une mesure matérielle.

## MD : `--seed-vectors` (G1) (2026-11-04, sans changement de version : CMakeLists.txt porte un chantier TAS non committé)

`--seed-vectors` existe aussi pour la Mega Drive : les cibles des sept autovecteurs (`$64`-`$7C`,
dont HINT et V-int) et des TRAP #0-15 (`$80`-`$BC`) de la table de vecteurs partent comme racines
(doublons, adresses impaires ou hors ROM écartés et comptés ; ligne « vector roots » du rapport).
Fixture : bloc G1 de `test_md_explore` (ROM en mémoire, handler V-int atteint avec l'option
seulement). Observation de l'outil, pas une mesure matérielle.

## MD : site de bifurcation dans l'arbre de choix (F2) (2026-11-04, sans changement de version)

Les nœuds d'arbre créés par une fourche de branchement MD (`--tree`) portent désormais l'adresse ROM
du site (champ `site` de `DpChoice`) ; les autres graines (IRQ, pad, entrées) restent sans site.
Observation de l'outil : sur `fix_md_dbcc`, le nœud fils porte le site `0x202`.

## NES et PCE : site de bifurcation dans l'arbre de choix (F2) (2026-11-04, sans changement de version)

Comme pour MD : les nœuds créés par une fourche de branchement NES (cellule PRG du branchement ;
`0xFFFFFFFF` pour les autres graines) et PCE (index ROM + 1 du `pc` de la fourche ; 0 hors ROM)
portent leur site. Observation de l'outil ; pas de reprise depuis l'arbre, F2 reste ◐.

## 0.218.0 : GB, phase PPU du profil GBHawk (lecture LY exacte)

Complément au profil GBHawk de 0.217.0 : le dernier écart trace contre trace était la
phase de ligne PPU à $0100. GBHawk gèle son compteur de ligne pendant le boot (LCD off)
et la ligne 153 de sa trame remise à zéro du compteur `LY` au cycle 6 en sautant la
frontière suivante (`GB_PPU.cs`), donc son front LY 0→1 tombe 912 cycles après la
frontière de la ligne 153. Mesure sur SML2 (`tools/gbhawk_ref` étendu d'une colonne LY
et d'un journal des écritures $FF40/$FF50) : frontières de ligne 153 à $0100−405 et
0→1 à $0100+507 ; m0boy démarre sa ligne à $0100 (front à $0100+456), d'où les îles
±52 cycles des boucles d'attente `LY==0x94` et la dérive −64 cycles.

- Nouveau knob `gbl_sync_ppu_phase` (patch tas-compat, gbl.h) : cycles de la ligne 153
  écoulés à $0100 ; le profil GBHawk pose 405 et la machine appelle
  `gbl_ppu_phase_apply()` juste après le chargement de l'état initial (`DpGblApi`
  gagne le pointeur ; deepeel l'appelle dans le chemin TAS GBHawk). Le wrap 153→0 de
  m0boy tombe alors sur la frontière sautée de GBHawk et son front 0→1 sur le sien :
  les lectures LY coïncident cycle par cycle (200 000 instructions comparées, écart 0).
- Environnement : `DEEPEEL_TAS_PPUPHASE` (défaut 405). Le délai manette reste 14 481
  (fenêtre mesurée 14 470..14 550) et la phase DIV $FE4D.
- WRAM par trame : 2 406 des 2 418 trames du film identiques (m0 trame f = GBHawk
  trame f+333). Écarts : trames 1-4 (boot) et 520-526 — la transition intro→titre écrit
  la WRAM en continu et les deux côtés l'échantillonnent à ~51 235 cycles d'écart dans
  la trame (m0 au bord vblank, GBHawk au budget FrameAdvance) : états intermédiaires
  différents, point final identique (trames 527-2418 toutes conformes). Artefact
  d'échantillonnage, pas une divergence de jeu.

Observation de l'outil sur ROM réelle, pas une mesure matérielle. Reste ouvert : une
lecture LY de m0boy en dehors du profil (matériel) n'est pas remise en cause — le knob
ne touche que la machine TAS.

## PCE : `--seed-banks` (G3) (0.219.0)

`--seed-banks` existe pour NES (UxROM) ; la PC Engine l'a aussi : chaque page ROM de 8 Kio est
mappée dans la fenêtre `$4000` (la valeur MPR qui la désigne) et entrée à sa base, comme racine
forcée. Les pages qu'aucune valeur MPR ne désigne sont refusées et comptées (`entries_refused`).
Le rapport affiche `bank roots: N pages seeded`. Observation de l'outil sur fixture, pas une
mesure de matériel. Test : `test_seed_banks` (`tests/test_pce.c`).

## NES : reprise de l'arbre de choix avec `--resume` (F2) (0.220.0)

Avec `--tree FICHIER` et `--spool`/`--resume`, la reprise recharge l'arbre sauvegardé par le run
précédent quand un lot disque est en attente. Les états relus portent des identifiants de nœud :
sans rechargement, leurs parents pointaient dans le vide et la numérotation repartait de zéro.
Le test `nes` (`tests/test_nes.c`) vérifie que le nombre de nœuds ne diminue pas et que la racine
`reset` survit ; il échoue si le chargement est désactivé. NES seulement : MD et PCE restent à faire.

## PCE : reprise de l'arbre de choix avec `--resume` (F2) (0.221.0)

Comme pour NES (0.220.0), la reprise PCE recharge l'arbre sauvegardé par le run précédent quand un
lot disque est en attente. En plus, les états écrits dans le lot portent maintenant leur identifiant
de nœud (méta de 5 octets : manette forcée + id ; les anciens lots à 1 octet se relisent avec
l'id 0). Le rapport affiche `choice tree resumed: N nodes reloaded`. Test `pce`
(`tree_loaded`) : il échoue si le chargement est désactivé. MD reste à faire.

## MD : reprise de l'arbre de choix avec `--resume` (F2) (0.222.0)

Comme NES (0.220.0) et PCE (0.221.0), la reprise MD recharge l'arbre sauvegardé quand un lot disque
est en attente ; les éléments du lot portaient déjà leur identifiant de nœud, qui était remis à zéro
à la relecture : il est maintenant conservé (ramené à 0 s'il dépasse l'arbre rechargé). Rapport :
`choice tree resumed: N nodes reloaded`. Test `md_explore` : il échoue si le chargement est
désactivé.

## NES : mapper MMC5 (sous-ensemble) (0.223.0)

Le pont NES prend en charge le mapper 5 : modes PRG 0 à 3 (`$5100`, registres `$5114`–`$5117`,
dernier banc sous `$E000` à la mise sous tension) et modes CHR 0 à 3 (`$5101`, `$5120`–`$5127`).
Les écritures `$5100`–`$5127` produisent des événements de banque comme celles de `$8000+` sur les
autres cartes. **Non pris en charge** : RAM mappée dans les fenêtres PRG (bit 7), ExRAM, multiplicateur
`$5205`/`$5206`, IRQ de scanline `$5203`/`$5204`, découpage d'écran, jeux CHR distincts fond/sprites.
Un jeu qui en dépend sera exploré avec ces fonctions inertes (observation de l'outil, pas du matériel).
Test `nes` : `test_mmc5`.

## `--spool` / `--resume` pour PCE et MD (0.224.0)

Les options communes acceptent `--spool FICHIER` (alias de `--lot`) et `--resume FICHIER` (lot repris
et vidé, alias de `--lot --lot-drain`), comme NES. Test `resume_cli` (MD : un run borné laisse un lot,
`--resume` le relit).

## PCE : file croissante `--queue-max` (0.225.0)

La file d'états en attente de PCE grandit (doublement) jusqu'à `queue_max` / `--queue-max N` avant de
déborder vers le parc puis le lot disque ; le rapport affiche `queue grown N times`. Défaut 0
(comportement inchangé). Test `pce` : la file grandit au lieu de parquer.

## PCE : accès par registre matériel (D3) (0.226.0)

Le rapport PCE compte les lectures et écritures de la page matérielle registre par registre
(`reg $0002 reads N writes M`, 27 registres du registre matériel + « other ») ; `io reads` s'ajoute
à `io writes`. Les compteurs sont fusionnés par `--jobs 2`. Test `pce` : les sommes par registre
égalent les totaux. Observation de l'outil, pas une mesure de matériel.

## NES : racines `--seed-vectors` en forcé (G1) (0.227.0)

Les racines NMI et IRQ/BRK semées par `--seed-vectors` étaient marquées *naturelles* alors que rien ne
les atteint depuis le reset ; elles sont maintenant forcées, comme sur PCE et MD (la norme G1 :
reset naturel, le reste forcé). Test `nes` : `test_seed_vectors` ; PCE et MD vérifient aussi
désormais le caractère forcé.

## NES : marquage ENTRY / IRQ par cellule (D1) (0.228.0)

`exec_kind` (un octet par cellule PRG, octet d'opcode) : `DP_NES_X_ENTRY` pour une arrivée non
séquentielle, `DP_NES_X_IRQ` pour le code exécuté entre l'entrée d'un vecteur NMI/IRQ et son `RTI`.
START reste `exec_hits > 0` (compteur sur l'octet d'opcode). Limite : une fourche reprise au milieu
d'un handler perd le marquage IRQ (l'état n'est pas dans l'instantané). Test `nes` :
`test_seed_vectors`.

## PCE et MD : marquage ENTRY / IRQ par cellule (D1) (0.229.0)

Même `exec_kind` que NES (0.228.0) : `DP_PCE_X_ENTRY`/`DP_PCE_X_IRQ` (vecteurs `$FFF6-$FFFD`, fin au `RTI`)
et `DP_MDX_ENTRY`/`DP_MDX_IRQ` (vecteurs d'exception `$60-$BF`, fin au `RTE`), sur l'octet d'opcode.
Même limite : une fourche reprise au milieu d'un handler perd le marquage IRQ. Tests `pce` et
`md_explore` (`test_seed_vectors`).

## NES : sondes de manette, port 2 et combinaisons (D10) (0.230.0)

À chaque site d'écriture `$4016`, en plus des 8 boutons du port 1, on propose les 8 boutons du port 2
et un catalogue de 10 combinaisons à deux boutons sur le port 1 (A+B, Start+Select, chaque direction
avec A ou B). Un état identique à un état déjà vu (port non lu) est compté dans `refused`, comme
tout doublon évincé. Le catalogue de 128 combinaisons du z80 et le multitap restent à faire.

## MD : coupe de glissade de padding par défaut (D13/D14) (0.231.0)

Seize octets nuls consécutifs exécutés comme code (`ori.b #0,d0` en glissade) coupent désormais le
chemin par défaut, comme sur NES et PCE ; `--no-cut-padding` rétablit l'ancien comportement. Le
compteur `padding cuts` reste rapporté. Risque assumé : une ROM dont du vrai code serait fait de 16
mots nuls consécutifs serait coupée (cas jamais observé en pratique, signalé par le compteur). Les
fixtures `md_entry` et `md_second_pass`, qui exécutent volontairement des zéros, passent
`--no-cut-padding`.

## PCE : fermeture statique à vues de fenêtre (S2) (0.232.0)

Une arête statique qui sort de sa fenêtre MPR est résolue vers la page ROM observée dans la fenêtre
cible, quand une seule page y a été vue (mappage fixe, p. ex. MPR7). Avant, elle était abandonnée.
Une fenêtre qui a vu plusieurs pages reste ambiguë et l'arête est toujours abandonnée (vues multiples
à faire). Test `pce` : `test_static_views` (contrôle négatif fait).

## MD : tables de sauts `jsr d8(pc,Xn)` (S4) (0.233.0)

Le motif `jmp d8(pc,Xn)` vers une table de `bra.s`/`bra.w` (0.190.0) est reconnu aussi pour
`jsr d8(pc,Xn)` (appel indexé, très courant). Fixture `fix_md_s4j`, test `md_s4_jsr` (contrôle
négatif fait). Toujours pas de tables de mots ni de `jmp (An)`.

## MD : tables de sauts `jmp/jsr d8(An,Xn)` (S4) (0.234.0)

Quand l'instruction indexée part d'un registre d'adresse (`lea table,A0 ; jmp 0(A0,D0.w)`), la base
de la table est la valeur vivante de `An` plus le déplacement : lue sur la machine à l'exécution,
sans provenance symbolique. Même format de table (`bra.s`/`bra.w`) que `d8(pc,Xn)`. Fixture
`fix_md_s4a`, test `md_s4_an` (contrôle négatif fait). Reste : tables de mots et `jmp (An)` nu.

## MD : tables de mots à déplacements (S4) (0.235.0)

L'idiome `move.w tbl(pc,d0.w),d1 ; jmp tbl(pc,d1.w)` : quand la table n'est pas faite de `bra`, ses
entrées sont lues comme des déplacements 16 bits depuis la base. La table n'est admise que si la cible
observée du `jmp` est l'une de ses entrées, et elle s'arrête là où commence la première cible (le
code). Fixture `fix_md_s4w`, test `md_s4_words` (contrôle négatif fait). Reste : `jmp (An)` nu.

## MD : douze motifs de manette par site de lecture (D10) (0.236.0)

À chaque site lisant `$A10003`, on propose maintenant 12 motifs (Start, A, Droite, A+Droite, puis
les autres boutons seuls et deux accords) au lieu de 4. Les tests épinglés sur 4 forks (`md_explore`,
`md_ctx_cap`) passent à 12 forks / 13 chemins. Reste : le pad 6 boutons (séquence TH) et le catalogue
de 128 combinaisons.

## NES : l'état « dans un handler » suit les fourches (D1) (0.237.0)

Chaque état en file porte `in_handler` (copié à la création de la fourche) ; le chemin repris
l'adopte. Une fourche prise dans un handler NMI/IRQ garde donc le marquage IRQ. L'enregistrement de
file grossit d'un octet : un lot disque écrit par une version antérieure n'est pas relisible. Test
`nes` (`test_seed_vectors`, contrôle négatif fait). PCE et MD gardent la limite.

## PCE et MD : l'état de handler suit les fourches (D1) (0.238.0)

Même mécanisme que NES (0.237.0) : chaque état en file porte `in_handler`, adopté par le chemin
repris. Les lots disque (`--unbounded`) ne persistent pas ce champ (format inchangé, anciens lots
relisibles) : une fourche relue depuis le disque perd le marquage IRQ. Tests `pce` et `md_explore`
(fourche dans un handler, contrôle négatif fait).

## NES : une file pleine ne refuse plus de graine (G4) (0.239.0)

Les racines (entrées, vecteurs, second passage, dispatch de banque) passaient par `queue_push` et
étaient abandonnées (`seeds_refused_queue`) quand la file était pleine. Elles passent maintenant par
`seed_push` : file, sinon mise de côté (tampon, puis lot disque), comme les fourches. Le compteur ne
compte plus que les vrais refus. Test `nes` (`queue_cap = 1`, contrôle négatif fait). PCE et MD
gardent l'ancien comportement ; la cellule G4 reste ◐ (le second passage sur successeurs statiques).

Note G4 (0.239.0) : PCE et MD n'avaient pas ce défaut. Leurs racines passent par `push_live` /
`push`, qui agrandissent la file puis mettent de côté (tampon, lot disque) ; seuls la dédup et le
plafond de contexte écartent une graine. Il n'y a donc rien à porter.

## MD : pad 6 boutons (D10) (0.240.0)

Le runtime m0boy (`md_full_bus.c`) modélise maintenant la manette 6 boutons : `pad_ext` (bit 7 =
pad 6 boutons branché, bits 0-3 = Z, Y, X, Mode) et `pad_cnt` (fronts montants de TH). À la
quatrième phase, TH bas lit 0 sur les bits 0-3 (identification), TH haut lit Z, Y, X, Mode. Avec
`pad_ext == 0` le comportement trois boutons est inchangé. Pas de timeout de séquence (le compteur
tourne sur 4 fronts). Chaque site de lecture reçoit 14 sondes (12 trois boutons + pad 6 boutons au
repos, + tout enfoncé). Tests : fixture `fix_md_pad6` (octet de données lu selon l'identification,
aucun branchement ne dépend de la manette), `md_explore`, contrôle négatif fait ; `md_ctx_cap`
passe à 15 chemins. L'état de la machine grossit de 2 octets : états disque antérieurs non relisibles.

## MD : tables de pointeurs derrière `jmp (An)` (S4) (0.241.0)

Un `jmp (An)` / `jsr (An)` observé remonte à l'instruction qui a écrit An en dernier
(`an_writer`). Si c'est `movea.l d8(Am,Xn),An` ou `movea.l d8(pc,Xn),An`, la base de la table de
longs est connue (Am vivant, ou pc + 2) ; la table (≤ 128 entrées, adresses paires dans la ROM) est
acceptée quand la cible observée en est une entrée, et ses autres cibles sont semées. Test
`md_s4_ptr` (fixture `fix_md_s4p`, contrôle négatif fait). Restent hors portée : An chargé autrement
(arithmétique, pile, RAM).

## PCE : vues multiples dans la fermeture statique (S2) (0.242.0)

Une arête qui quitte sa fenêtre était résolue seulement si une seule page avait été observée dans la
fenêtre cible. Elle est maintenant suivie dans chacune des pages observées (jusqu'à 16 ; au-delà,
inconnue). C'est une sur-approximation, marquée `STATIC` comme le reste de la fermeture. Test `pce`
(`test_static_views` : deux pages en fenêtre 2, l'arête atteint l'autre page, contrôle négatif fait).

## NES : `--pad-full`, les 256 masques du port 1 (D10) (0.243.0)

Option explicite : à chaque site d'écriture de `$4016`, tous les masques de boutons du port 1 qui
ne l'étaient pas déjà (singles, accords du catalogue) sont proposés, soit 256 fourches par site au
lieu de 19. Un site par visite, refus comptés ; coûteux, donc hors défaut. Test `nes_pad_full`
(512 fourches sur les 2 sites de la fixture). MD garde ses 14 sondes.

## Go-Explore : l'archive de cellules survit à la reprise (J4) (0.244.0)

Les clés de cellules écran (`--session-cells`) sont écrites en fin de `pool.bin` et relues par
`--resume` : une reprise ne ré-archive plus les écrans déjà vus (ce qui évinçait des checkpoints
utiles du pool). Anciens fichiers sans cette fin : tolérés. Test `gb_session_cells_resume`
(1 cellule au premier run, 0 à la reprise). Reste J4 : pool commun aux autres plateformes.

## MD : `--pad-full`, les 256 masques du pad (D10) (0.245.0)

Même option que NES : à chaque site de lecture du pad (`$A10002/3`), les 244 masques à trois
boutons absents du catalogue de 14 sondes sont proposés (clé site × masque, une fois). Hors
défaut. Test `md_pad_full` (258 sondes sur le site de la fixture : 14 + 244).

## Novelty : détecteur de vies et clés de cellules mutualisés (J4) (0.246.0)

Le détecteur de vies sans connaissance du jeu et l'ensemble de clés de cellules écran étaient
copiés quatre fois (NES, PCE, MD, Sega) plus une cinquième version dans les sessions. Ils vivent
maintenant dans `src/explore/novelty.h` (`DpLives`, `DpKeys`) : un correctif porte sur tous les
cœurs. Le détecteur s'adapte à la taille de la RAM de chaque cœur ; l'ensemble de clés refuse
d'ajouter au-delà de la moitié de sa table (avant : boucle infinie possible sur table pleine).
Sans changement de comportement observé : les 150 tests passent. Le détecteur de vies
du PCE perd son affichage `DP_PCE_LIVES_DEBUG`.

## 0.247.0 — spool : deflate brut sans adler32

Les enregistrements du spool (`src/explore/lots.h`, version de fichier 3) sont compressés en deflate brut
(`Z_RLE`, sans en-tête ni somme adler32) : en `--unbounded` sur Castle of Illusion, `perf` plaçait plus de 80 % du
temps dans `dp_lf_put` et zlib, adler32 en tête. Les anciens spools ne sont plus relus (version 2 refusée).
Observation de l'outil : 154 021 fourches spoolées en 60 s contre 126 928 avant ; la cause du premier chemin qui
accapare le run reste ouverte (voir `docs/CAMPAGNE.fr.md`).

## 0.247.1 — MD : arrêt vérifié toutes les 2^20 instructions

`run_sliced` (MD) découpait le chemin en tranches de 2^24 pas et ne regardait SIGINT/limite de temps qu'entre deux
tranches : un `--unbounded` arrêté ne répondait qu'après la tranche en cours. Tranches ramenées à 2^20 pas.
Observation de l'outil (Castle of Illusion, `--unbounded`, SIGINT à 20 s) : 1 048 576 pas, 57 389 fourches spoolées,
soit une fourche pour 18 pas environ ; le « chemin sans fin » du diagnostic J13 n'était donc pas un blocage mais un
débit de ~45 000 pas/s dominé par l'écriture du spool.

## 0.248.0 — S3 GB : provenance de BC et DE

`dp_provenance` (GB) suit désormais BC et DE comme paires entières à côté de HL (`ld rr,nn`, `inc/dec rr`,
`ld a,(de|bc)` sur un octet de ROM prouvable, `ld a,b|c|d|e`, `ld h,d|b`, `ld l,e|c`). Seules les instructions connues
pour ne pas toucher B/C/D/E conservent les paires ; toute autre les oublie (jamais de valeur périmée). La clé des états
visités mélange BC/DE (une collision ne fait qu'élaguer). Test `gb_prov_de` (fixture `fix_provde`) : avant, 0 cible
`jp hl` prouvée ; après, 1 cible et 2 octets de données statiques (témoin négatif vérifié).

## 0.250.7 — S3 GB : BC et DE octet par octet

`prov_pairs` porte la connaissance **par octet** (bit3 B, bit2 C, bit1 D,
bit0 E) au lieu de paires entières : `ld b/c/d/e,n`, `ld b|c|d|e,a`,
`inc/dec r` et `inc/dec rr`, `ld r,r'` entre registres suivis (la valeur
transite quand la source est prouvée, l'octet s'oublie sinon — jamais de
valeur périmée), `add hl,bc|de` calculé quand tout est prouvé. La règle
des autres opcodes est **inversée** : seuls les opcodes qui écrivent
réellement B/C/D/E (ld r,r' vers ces destinations, ld r,n, inc/dec r,
pop bc/de, préfixe CB) ouvrent un octet ; tout le reste conserve — un `cp`
ne tuait plus toute la paire (l'ancien défaut tuait B/C/D/E pour toute
instruction non listée, ce qui rendait le suivi inutilisable en pratique).
La clé des états visités mélange les valeurs avec leurs masques (une
collision n'épure que l'état). Fixture `fix_provbyte` (test
`gb_prov_byte`) : la fourche `ld a,($44)`/`cp 0` — le côté `ld b,a`
(H inconnu) laisse son `jp hl` non résolu, le côté `ld b,$01`/`ld c,$90`
prouve sa cible `$0190`. Reste pour S3 GB : la RAM (le z80 la suit déjà).

## 0.248.1 — J4 : score et remplacement des archives de cellules partagés

`dp_cell_yield`, `dp_cell_score` et `dp_cell_victim` (`src/explore/novelty.h`) remplacent les trois copies du calcul de
rendement, du score de tirage avec vies et du choix de la cellule à remplacer dans NES, PCE et MD. Sans changement de
comportement observé : 151 tests passent. 0.248.2 : `dp_zdup` factorise aussi la compression et la copie de l'état.

## 0.248.2 — J4 : compression d'état des archives partagée

`dp_zdup` (`src/explore/novelty.h`) remplace la compression zlib niveau 1 suivie d'une copie exacte, écrite trois fois
dans `nes_archive_add`, `archive_add` (PCE) et `md_archive_add`. Sans changement de comportement : 151 tests passent.
Le cœur Sega garde sa propre archive (format différent).

## 0.249.0 — S3 PCE : graines depuis les tables tracées par provenance

Avec `--second-pass`, les mots alignés voisins (même page de 8 Kio, ≤ 64 de chaque côté) d'un mot de table tracé
jusqu'à un `jmp (zp)` et qui nomment du code non exécuté dans la fenêtre de leur page deviennent des racines forcées
(comme le fait déjà le NES). Le rapport PCE affiche `, N roots seeded` après le nombre de mots tracés. Test
`pce_provenance_roots` (fixture `fix_pce_prov` : un second mot voisin) : 1 racine. Les tests existants sont inchangés.

## 0.249.1 — J4 : Sega sur les helpers d'archive partagés

`sega_cell_add` et le tirage de `novelty_session` utilisent `dp_zdup`, `dp_cell_victim`, `dp_cell_yield` et
`dp_cell_score` (`src/explore/novelty.h`) comme NES, PCE et MD : plus aucune copie du score ni du remplacement. Sans
changement de comportement : 152 tests passent. Le format de la cellule Sega (état || image cartouche) reste propre
au cœur.

## 0.249.2 (MD, S4/S3 : témoin An avec n'importe quelle base Am)

`s4_ptr_table` (`jmp (An)` / `jsr (An)` dont An vient de `movea.l d8(Am,Xn),An`) comparait l'opcode avec le masque
`0xF1FF` : le champ du registre de base Am était inclus, donc seul A0 (et `d8(pc,Xn)`) était reconnu. Le masque devient
`0xF1F8` pour le mode indexé, `0xF1FF` pour `pc`. Fixture `fix_md_s4p2` (`lea $210,a2 ; movea.l 0(a2,d0.w),a1 ;
jmp (a1)`), test `md_s4_ptr_a2` : il échoue avant le correctif et passe après. 153 tests dont 152 passent (un ignoré). Reste S3
MD : suivi de valeur 68k sur plusieurs registres (D0–D7), non commencé.

## 0.249.3 (MD, S3 : témoin An à travers un registre de données)

Le moteur MD retient désormais, comme pour An (`an_writer`), le pc de la dernière instruction qui a modifié chaque Dn
(`dn_writer`, copié avec les points de reprise et les lots disque). `s4_ptr_table` suit `movea.l Dm,An` jusqu'à
`move.l d8(Am|pc,Xn),Dm` et traite ce chargement comme le `movea.l` direct : la table de pointeurs longs est lue depuis la
base, acceptée si la cible observée en est une entrée, ses autres cibles ROM valides sont ensemencées. Fixture
`fix_md_s4p3` (`move.l 0(a2,d0.w),d1 ; movea.l d1,a1 ; jmp (a1)`), test `md_s4_ptr_dn`. Reste : chaînes plus longues
(plusieurs copies/ALU entre le chargement et l'usage), `jmp (An)` dont An est calculé par `adda`.

## 0.249.4 (MD, S3 : copies `move.l Dx,Dm` dans la chaîne)

`s4_ptr_table` saute jusqu'à 4 copies `move.l Dx,Dm` entre le chargement de la table et le `movea.l Dm,An` (le pc de
l'écrivain est relu pour chaque Dx). Le résultat reste validé par la cible observée : l'inférence ne crée pas de table
sans qu'une des entrées lues soit la cible réellement atteinte. Fixture `fix_md_s4p4`, test `md_s4_ptr_dn_copy`.
Limite : `dn_writer` ne garde que le dernier écrivain, donc un Dx réécrit entre la copie et l'usage est mal attribué
(la validation par la cible évite alors la fausse table). Reste : An calculé par ALU (`adda`).

## 0.249.5 (J4 : choix du slot d'archive commun)

`dp_cell_slot` (`src/explore/novelty.h`) choisit le slot d'une nouvelle cellule (ajout tant que l'archive n'est pas
pleine, sinon éviction de la moins productive avec libération de son `z`) et signale le remplacement. NES, PCE, MD et
Sega l'utilisent à la place de leurs quatre copies de cette logique ; les champs propres à chaque cœur (RAM de vies,
profondeur, image cartouche) restent dans leur `*_archive_add`. Sans changement de comportement : 155 tests passent.

## 0.249.6 (MD, S3 : `movea.l d16(Am),An`)

`s4_ptr_table` accepte aussi `movea.l d16(Am),An ; jmp (An)` : Am (valeur vivante) + d16 désigne l'entrée lue, et les
longs qui la suivent sont les entrées voisines. Même validation (la cible observée doit être une des entrées lues, au
moins deux entrées valides en ROM). Les entrées *avant* l'entrée lue ne sont pas explorées (la base de la table n'est
pas connue dans ce cas). Fixture `fix_md_s4p5`, test `md_s4_ptr_disp`. Reste : An calculé par ALU (`adda`).

## 0.249.7 (NES, F1 : file croissante `--queue-max`)

La file d'états en attente du NES grandit comme celles de PCE et MD : `--queue N` fixe la capacité de départ,
`--queue-max N` le plafond de croissance (doublement jusqu'au plafond avant de mettre l'état en parc ou sur le
disque). Rapport : `queue grown N times`. Les deux options sont lues par `deepeel nes explore` (`--queue` était
annoncée dans l'aide sans être lue). Le pointeur de l'état en cours n'est plus utilisé après le premier fork, donc le
`realloc` de la file est sûr. Test `nes_queue_grow` (fixture `fix_nes_pad`, `--queue 1 --queue-max 64` : file
agrandie, rien en parc ; sans `--queue-max`, 42 états en parc). 157 tests passent (un ignoré).

## 0.249.8 (NES, O1 : `--summary` et `--heat`)

`deepeel nes explore` écrit comme MD un résumé JSON (`--summary FILE` : taille PRG, comptes par classe de la carte,
`known_pct`, compteurs de pas/chemins/forks/coupures/sections) et une carte de chaleur (`--heat FILE` : instructions
démarrées par zone de 256 octets de PRG, d'après `exec_hits`, y compris les forks). Le PNG passe déjà par `maprender`.
Test `nes_summary_heat`.

## 0.249.9 (MD, O2 : `--cov` et `--romdata`)

MD compte les lectures de données du CPU par octet de ROM (`data_hits`, chemins naturels, saturant) à côté des départs
d'instruction (`exec_hits`). `--cov FILE` écrit « décalage drapeaux coups » (1 exécution, 4 spéculatif, 8 donnée ; les
coups ne comptent que les chemins naturels, un octet atteint seulement par un fork garde 0) ; `--romdata FILE` écrit
« page coups » par page de 256 octets lue. Le format `.cov` MD n'a pas de colonne de banque (une seule fenêtre linéaire).
Test `md_cov_romdata`. Les lectures DMA ne sont pas comptées.

## 0.249.10 (PCE, O2 : `--cov` et `--romdata`)

PCE compte les départs d'opcode (`exec_hits`) et les lectures de données ROM (`data_hits`) des chemins naturels, saturant,
fusionnés par `--jobs 2`. `--cov FILE` : « banque(8 Kio) décalage drapeaux coups » (1 exécution, 4 spéculatif, 8 donnée) ;
`--romdata FILE` : « page coups » par page de 256 octets. Test `pce_cov_romdata`. Observations de l'outil, pas des mesures
matérielles ; les lectures DMA/CD ne sont pas comptées.

## 0.249.11 (NES, D4 : boucle CPU ROM→WRAM)

NES enregistre aussi les copies par boucle CPU vers la WRAM (`$0000-$07FF`) : un store juste après une lecture PRG
(même provenance que `ram_src`) fusionne les octets contigus d'un même pc en un enregistrement canal 4 (`chN src dst pc len`),
compteur « to WRAM » dans le rapport. Non enregistré en mode joué. Fixture `fix_nes_wramcopy`, test `nes_wram_copy`.
D4 NES reste ◐ : SRAM `$6000` et registres son non suivis.

## 0.249.12 (NES, D4 : boucle CPU ROM→SRAM et ROM→APU)

Même mécanisme que le canal 4 : un store en `$6000-$7FFF` (canal 5) ou `$4000-$4013` (canal 6) juste après une lecture PRG
fusionne en un enregistrement `len N` (canal 6 : la destination peut rester fixe, les octets sources sont contigus). Le
compteur « to SRAM/APU » apparaît dans le rapport. Fixtures `fix_nes_sramcopy`, `fix_nes_apucopy`, test `nes_sram_apu_copy`.
D4 NES reste ◐ : la chaîne ROM→WRAM→OAM n'est pas suivie.

## 0.249.13 (NES, D4 : chaîne ROM→WRAM→OAM)

Un OAM DMA depuis une page de RAM (`$00-$1F`) marque `copied` les cellules PRG dont les octets ont été copiés vers ces
octets de RAM par une boucle (provenance `ram_src`) ; compteur « ROM->WRAM->OAM » dans le rapport. Fixture
`fix_nes_oamchain`, test `nes_oam_chain`. Avec 0.249.11–12, D4 NES couvre toutes les destinations de la norme : cellule ✅.

## 0.249.14 (MD, C3 : dédup exacte persistée)

Avec `--exact-dedup` et `--spool`/`--resume`, MD écrit l'ensemble des hachages « hors horloges » dans `<spool>.exact`
(en-tête `DPXS`, étiquette = taille de la ROM, helpers `dp_set_save`/`dp_set_load` dans `src/core/hashset.h`) et le recharge
à la reprise ; le rapport ajoute « N hashes loaded from the previous run ». Plafond de l'ensemble porté de 2^10 à 2^22 clés ;
un ensemble plein renvoie -1 et l'état est conservé (jamais jeté). Test `md_exact_persist`. L'étiquette ne contrôle que la
taille de la ROM, pas son contenu : reprendre avec une autre ROM de même taille chargerait des hachages sans rapport.

## 0.249.15 (NES, S1 : tables de pointeurs hors NROM/UxROM)

Le scan de tables de pointeurs NES (mots 16 bits petit boutiste vers des débuts d'instruction exécutés) résolvait seulement
NROM et UxROM. CNROM (mapper 3) suit désormais NROM, et les autres cartes sauf AxROM (MMC1, MMC3…) résolvent
`$C000+` vers la dernière banque de 16 Kio et `$8000-$BFFF` vers la banque de la table elle-même. Le mapping réel dépend de la
carte et de ses registres : c'est une hypothèse, gardée honnête par l'exigence que la cible soit un début d'instruction
exécuté. Les frères de copie (S5) restent sur NROM/UxROM. Fixture `fix_nes_mmc1table`, test `nes_table_mmc1`. Non vérifié :
que le test échoue sans ce changement (la résolution renvoyait -1 pour ces cartes).

## 0.249.16 (MD, D10 : `--pad-full6`)

`--pad-full6` (implique `--pad-full`) sonde, à chaque site de lecture de manette, les 256 masques du pad 3 boutons combinés
aux 16 états X/Y/Z/Mode du pad 6 boutons (4 096 forks par site, dédupliqués par (pc, masque, ext)). Hors défaut : coûteux.
Test `md_pad_full6` (4 352 sondes sur `fix_md_pad6`). Le multitap n'est toujours pas modélisé : D10 MD reste ◐.

## 0.249.17 (NES, C1 : verdict `speculative`)

Après la fermeture statique, NES crée une section par plage d'octets atteinte **uniquement** par le flot statique (jamais
exécutée ni forcée) avec le verdict `speculative`, défini dans `docs/COUVERTURE.fr.md` C1. Une observation ne devient jamais
spéculative. Les sections existantes et leurs numéros sont inchangés (les nouvelles sont ajoutées à la suite). Test
`nes_speculative`. C1 NES reste ◐ : pas de liveness (`ctx_mask`, pages lues, `io_read_mask`).

## 0.249.18 (PCE, C1 : verdict `speculative`)

Même définition que NES 0.249.17 : une plage atteinte uniquement par la fermeture statique (`DP_PCE_STATIC`, ni exécutée ni
forcée), dans une page de 8 Kio, devient une section `speculative` ajoutée après les autres. Test `pce_speculative`
(`fix_pce_slide`). C1 PCE reste ◐ : pas de liveness.

## 0.249.19 (MD, C1 : `speculative` compté)

Le rapport MD ajoute « N speculative (static closure only) » : plages maximales d'octets marquées par la fermeture statique
(`stat` 3) mais jamais exécutées ni forcées ; le `--summary` JSON gagne `sections_speculative`. MD n'a pas de liste de
sections typée : seul le compte est exposé. Test `md_speculative` (`fix_md_dma_fault`). C1 MD reste ◐ : pas de liveness.

## 0.249.20 (arbre de choix : `budget` devient `deferred`)

Conformément à `docs/COUVERTURE.fr.md` F2 / §6, l'issue d'un nœud de `--tree` nommée `budget` s'appelle désormais `deferred`
(`DP_ISSUE_DEFERRED`, valeur numérique 5 inchangée : les `tree.bin` existants se relisent). Elle désigne un état en attente non
exploré (file ou parking vidés à l'arrêt sans disque). Cellules F2 NES, PCE et MD passées ✅.

## 0.249.21 (second passage : plafond de racines levé si le pas total est illimité)

Le second passage (`--second-pass`) de NES, PCE et MD plafonnait à 256 racines statiques, le surplus étant seulement compté
(`capped`). Ce plafond est levé quand `max_total` vaut `UINT64_MAX` (aujourd'hui seulement MD `--unbounded` le positionne ;
NES et PCE n'ont pas encore d'option `--unbounded`). Les cellules G4 NES/PCE/MD restent ◐ : hors mode illimité, une racine
au-delà du plafond n'est pas reportée dans la frontière (§6), elle est comptée.

## 0.249.22 (second passage : plafond levé quand un lot disque existe)

Le plafond de 256 racines du second passage (NES, PCE, MD, GB) est aussi levé dès qu'un lot disque (`--lot`) est ouvert : les
racines en excès sont parquées puis écrites dans le lot (reprise possible) au lieu d'être comptées `capped` et abandonnées.
Sans lot ni mode illimité, le plafond et le comptage restent ; G4 reste donc ◐ pour ces cas.

## 0.249.23 (S7 NES et MD ✅)

Les inférences de voisins de la carte NES et MD (padding ≥ 8 octets 00/FF ou ≥ 32, code ≤ 3 octets entre deux codes, données
≤ 1024 octets) utilisent les mêmes seuils et le même balisage « inférence » que PCE, déjà ✅ : cellules S7 NES et MD passées ✅.
Aucun changement de code.

## 0.249.24 (NES : liveness par section, C1)

Chaque section NES porte désormais `ram_pages` (masque des 8 pages de 256 octets de la RAM de travail lues par son code) et
`io_reads` (classes de registres lues : PPU `$2000-$3FFF`, pads `$4016/7`, autres `$4000-$5FFF`). Le rapport texte les
affiche (`ram-pages $XX io $X`). Les deux instances de `--jobs 2` fusionnent leurs masques. Test : `test_liveness`
(`nes`). Ce suivi n'alimente pas encore l'éviction par contexte (C2) : C1 NES reste ◐.

## 0.249.25 (PCE : liveness par section, C1)

Chaque section PCE porte `io_reads` : un bit par bloc matériel lu par son code (registre `>> 10` : VDC, VCE, PSG, timer, pad,
IRQ). Le rapport texte l'affiche (`io $XX`) ; `--jobs 2` fusionne les masques. Les pages de RAM lues ne sont pas suivies
(le cœur n'expose pas de hook de lecture RAM) : C1 PCE reste ◐. Test : `test_liveness` (`pce`). MD n'a pas de structure de
section par plage (seulement des compteurs) : son liveness reste à faire.

## 0.249.26 (NES : projection de contexte par pages lues, brique de C2)

`dp_nesmach_state_ctx_hash_ram(blob, pages)` ajoute au contexte grossier (registres, pc, mapper) seulement les pages de RAM
de 256 octets dont le bit est levé (test `nes` `test_ctx_projection`). Elle n'est **pas** branchée dans `--ctx-cap` : le test
`nes_ctx_cap` pose que ce mode exclut toute la RAM, et le brancher sur la liveness par instruction (0.249.24) le rendait plus
fin (plus d'éviction sur sa fixture). Le branchement sûr demande la liveness par section entière, calculée avant l'éviction
(les sections ne sont construites qu'à la fin du run) : C2 NES reste ◐.

## 0.249.27 (G3 MD ✅)

G3 MD : `--entry ADDR` est fait ; `--seed-banks` est sans objet tant que la machine MD ne modélise pas de commutation de banque
ROM du 68000 (SSF2 non modélisée, la fenêtre de banque du Z80 est suivie à part). La cellule passe ✅ sur ce périmètre ;
elle sera rouverte si SSF2 est modélisée. Aucun changement de code.

## 0.249.28 (MD : shoots du film, J2 ✅)

Pendant le rejeu d'un film MD (GMV/BK2), l'état de la machine est mis en file d'exploration tous les `--shoot-every N` cadres
(défaut 256, 0 = aucun) : le code atteint par fourche depuis ces points du chemin joué est exploré comme les autres fourches
(étiquette « forcé », jamais « naturel »). Le rapport affiche `GMV shoots: N checkpoints queued`. Test `md_movie_shoots`
(`--shoot-every 1`, 3 états pour 4 cadres). Cellule J2 MD passée ✅.

## 0.249.29 (J1 : générateur d'entrées commun, première tranche)

Le xorshift32 des sessions jouées de NES, PCE, MD et Sega/MSX n'existe plus qu'en un exemplaire, `dp_xorshift32`
(`src/core/rng.h`) ; les quatre copies locales y délèguent. Même suite de nombres qu'avant (les 170 tests passent, sorties
inchangées). Le `rnd` de `src/explore/sessions.c` (GB) reste à part : il re-sème un état nul, donc sa suite diffère
légèrement. J1 reste ◐ : la couche de sessions (pool, époques, inbox, mode humain) n'est toujours pas commune.

## 0.249.30 (J1 : pool de checkpoints commun)

Le pool de checkpoints des sessions jouées de NES, PCE et MD (`--play-pool`) est un composant unique, `DpCkptPool`
(`src/core/ckptpool.h` : `dp_ckpt_claim`, `dp_ckpt_pick`, `dp_ckpt_free`), au lieu de trois copies. Même consommation du
générateur qu'avant (tiré seulement au remplacement), sorties inchangées ; test unitaire dans `test_core`. J1 reste ◐ pour
ces plateformes : l'ordonnanceur d'époques, l'inbox vers le fork-explorer et le mode humain ne sont pas encore communs.

## 0.249.31 (J1 : croissance des files commune)

La politique de croissance des tableaux d'états en attente (file vivante bornée par `--queue-max`, zone de parking sans
borne) est `dp_vec_grow` (`src/core/growvec.h`), utilisée par NES, PCE et MD (parking) et NES, PCE (file) ; la file de MD
garde sa propre logique. Sorties inchangées, test unitaire dans `test_core`. J1 reste ◐ : l'enregistrement d'un état dans
l'inbox (`push_live`, dédup, éviction de contexte, déversement sur disque) reste propre à chaque cœur.

## 0.249.32 (C2 NES : contexte projeté sur les pages lues, `--ctx-live`)

NES : `--ctx-live` (avec `--ctx-cap N`) ajoute au contexte grossier les pages de RAM (256 octets) qu'un code a lues
jusque-là dans le run (union cumulée, alimentée par le hook de lecture de la liveness 0.249.24). Deux états qui ne
diffèrent que par une page jamais lue restent donc dans le même contexte et sont plafonnés ; une page lue sépare les
contextes. Sur `fix_nes_ctx` (boucle `INC $10`), `--ctx-cap 3` ferme 10 états, `--ctx-cap 3 --ctx-live` aucun (la page 0
est lue), test `nes_ctx_live`. Hors option, comportement inchangé. C2 NES reste ◐ : la liveness utilisée est globale au
run, pas par section, et l'option est opt-in. Observation de l'outil, pas une mesure de matériel.

## 0.249.33 (C2 NES : liveness par fenêtre PRG de 16 Kio)

`--ctx-live` projette le contexte sur les pages de RAM lues par du code de la **même fenêtre PRG de 16 Kio** que
l'instruction courante (et non plus l'union de tout le run). Fixture `fix_nes_ctx2` : la boucle de la fenêtre `$8000` ne lit
jamais la RAM, un sous-programme de la fenêtre `$C000` incrémente `$10` ; la RAM diffère à chaque passe mais le contexte de
la boucle ne la voit pas, `--ctx-cap 3 --ctx-live` ferme 4 états (test `nes_ctx_live_window`). Une boucle qui lit elle-même
la page (`fix_nes_ctx`) n'est toujours pas plafonnée. C2 NES reste ◐ : granularité = fenêtre, pas section ; opt-in.

## 0.249.34 (D12 NES : adresse de table gardée)

NES : le rapport « indirect jumps » compte aussi les adresses de table distinctes par site (`jmp (abs)` : l'opérande
d'où la cible est lue), `N table addresses`, gardées pour S4/§5. Il n'y a pas de plafond à 8 cibles (jusqu'à 65 536 paires
site-cible, débordement compté) ; test `nes_indirect` mis à jour. La cellule D12 reste ◐ pour PCE/MD (même ajout à faire).

## 0.249.35 (D12 PCE : adresse de table gardée)

PCE : même ajout que NES (0.249.34) pour `jmp (abs)` / `jmp (abs,X)` : `N table addresses` (l'opérande, indexé par X pour
`$7C`, d'où la cible est lue). Test `pce_indirect` mis à jour. MD n'a pas d'équivalent : `jmp/jsr (An)` lit un registre,
l'adresse de table est celle que S4 retrouve par `s4_table`. D12 reste ◐ pour PCE/MD : plafond et second passage à
confirmer cœur par cœur avant de cocher.

## 0.249.36 (D12 NES ✅)

D12 NES passe à ✅ : cibles observées sans plafond à 8 (jusqu'à 65 536 paires site-cible, débordement compté), adresse de
table gardée (0.249.34), cibles non exécutées semées par `--second-pass` (successeurs statiques, mots de table tracés par
provenance). PCE et MD restent ◐. Audit : 61 cellules ouvertes.

## 0.249.37 (D12 PCE et MD ✅)

D12 passe à ✅ pour PCE (sans plafond à 8, adresse de table gardée en 0.249.35, second passage et provenance) et MD (sans
plafond, l'adresse de table est celle que S4 retrouve, second passage). La ligne D12 est ✅ sur les six colonnes.

## 0.249.38 (MSX : débordement de pile dans le défilement texte)

Un run prolongé de Gradius 2 (MSX, ROM hors dépôt) mourait par `stack smashing detected` : le runtime MSX amont lit la
largeur de ligne dans `LINLEN` (RAM, modifiable par le jeu) et `text_scroll` la range dans un tampon de 40 octets.
`cmake/dp_msx_instrument.cmake` borne désormais cette largeur à 40 dans la copie instrumentée (la source m0boy reste
intacte). Les 172 tests passent ; le run de Gradius 2 repart sans le crash (observation de l'outil, non conclue ici).

## 0.249.39 (MD : reprise d'un spool dans un autre processus)

`dp_mdmach_load` recopiait l'état entier, pointeurs compris : après une reprise de `--spool` par un nouveau processus,
le Z80 sonore appelait un `read` mort et plantait (SIGSEGV observé sur Sonic). La charge conserve désormais les
pointeurs du processus courant (callbacks du bus Z80, `ym_log`, `coverage`, `screen`, hooks). 172 tests verts. La
reprise de Sonic tourne ensuite sans plantage (observation de l'outil ; fin du run non encore documentée).

## Entrée `.zip` et lot sur un romset (0.249.40)

- **ROM en zip** : `deepeel explore jeu.zip` (et toute commande qui charge une
  ROM GB, MD, libretro) lit directement l'archive : `dp_read_rom_file`
  (`src/core/zip.c`) prend la première entrée `.gb`/`.gbc`, sinon la première
  entrée, stored ou deflate. Test `zip_cli` : le rapport d'un zip (deflate et
  stored) est identique à celui de la ROM brute. Correction au passage : le nom
  d'entrée de `dp_zip_read` n'était copié que s'il faisait moins de 8
  caractères.
- **`--state-dir` crée son répertoire** : un répertoire absent désactivait le
  spool en silence, et `--unbounded` remplissait alors la RAM sans déversement
  possible (plusieurs Go en quelques secondes même sur une ROM de 32 Ko).
- **`summary.json`** : `map.methods_pct` (apport en % de la ROM de `tas`,
  `random`, `fork`, `attract`, `static`, jusque-là seulement dans le PNG) et
  `discovery[]` (par source : entrées, crédit, octets gagnés, dernier gain,
  `last_credit_frame` et `max_frame` de la lane).
- **`tools/romset_batch.py`** : lot sur un répertoire de zips. Copie chaque zip
  dans `roms/gb/<sous-dossier>/`, récupère les films TASVideos du jeu
  (soumissions de tous statuts, publiés ou rejetés, via l'API
  `submissions`), lance un `explore --play --unbounded` par ROM sur un stockage
  temporaire (`/run/media/m/Windows/claude/romset/tmp`) sous cgroup
  (`systemd-run --user --scope`, `MemoryMax`, sans swap, arrêt gracieux à
  80 %), puis conserve `map.png`, `summary.json`, `report.txt`, `run.log` et
  `meta.json` dans `results/gb/<sous-dossier>/<slug>/` et efface le temporaire.
  `results/gb/ROMSET.{log,csv,json}` cumulent les stats ; `index.json` rend le
  lot reprenable. `roms/` et `results/` sont ignorés par git.
- **Arrêt d'une ROM** : épuisement, `--stagnation` (aucune découverte pendant N
  frames de jeu) ou mur `--time-limit` (cap). Un run unique par ROM, pas de
  tranches : `--resume` recharge le pool, le spool et l'arbre mais pas la carte
  de couverture, les rapports d'une reprise ne décriraient que la dernière
  tranche (observé : 97,9 % puis 92,7 % sur Alleyway).
- **Verdict TAS (estimation, pas une mesure)** : deepeel n'a pas de détecteur
  de désynchronisation. Le lot compare les frames atteintes par le film
  (checkpoints × intervalle) et la dernière frame où il apporte encore du
  crédit : `complete`, `desync_est` (film joué jusqu'au bout mais plus rien
  après < 60 % de sa longueur), `cut_by_wall`, `stopped_early`, `rom_refused`
  (film d'une autre révision), `no_movie`. Les valeurs brutes sont gardées dans
  `meta.json` (`per_movie`).
- Les nombres produits sont des observations de l'outil (machine concrète, RAM
  à zéro), pas des mesures de matériel.

## 0.249.41 : carte de couverture persistante, recherche fork avec son propre budget (2026-11-05)

- **Bogue corrigé : `--resume` oubliait la couverture.** La carte (`exec_flags`, `data_flags`,
  `static_flags`, `src_flags`) n'était pas sauvegardée : une reprise repartait d'une carte vide, et comme
  le dédup d'états saute les états déjà vus, leurs octets n'étaient jamais redécouverts — un octet connu
  par la passe précédente redevenait inconnu. Elle est désormais écrite dans `<state-dir>/coverage.bin`
  à la sortie (écriture atomique) et réinjectée par OU au `--resume` (`resumed coverage map (N bytes
  known again)`). Test `resume_cov`. Limite connue : le journal de découvertes n'est pas persisté, donc
  `methods_pct` d'une reprise crédite le socle déjà connu à `static`.
- **`--search-limit S`.** Avec `--play`, la recherche à fourches (« total search ») ne tourne qu'après la
  phase de jeu ; quand `--time-limit` expirait pendant le jeu, l'alarme déjà déclenchée l'arrêtait avant
  son premier pas, d'où `fork` à 0 % sur les ROMs qui atteignent le plafond. `--search-limit S` lui
  donne S secondes de plus. Sans l'option, comportement inchangé.
- Lot (`tools/romset_batch.py`) : `--search` (600 s par défaut) transmet `--search-limit` ; `--guard`
  passe à 20 Go (le spool disque sert à décharger la RAM) ; un arrêt `mem-guard`/`state-guard` reprend
  maintenant avec `--resume` (3 fois au plus) au lieu de clore la ROM.
- Observations de l'outil sur Noobow (Japan), une exécution chacune : `explore` sans `--play` (fourches
  seules) 77,78 % en 911 s, 47 M d'états (11,5 Go) en spool ; jeu 300 s + recherche 300 s 82,39 % ;
  reprise de cet état (jeu 120 s + recherche 600 s) 84,11 %, sans perte. La recherche à fourches n'a
  rien ajouté après le jeu dans ces deux passes : 17,4 M d'états sont élagués « côtés déjà couverts ».
  Des 17,6 % encore inconnus, 55 % sont des franges de remplissage, 15 % des bords code/données.

## 0.249.42 : PNG de carte lisible sur les petites ROMs (2026-11-05)

- Le titre, la ligne d'identité et la ligne des parts par méthode passent à la ligne (mots entiers)
  au lieu de déborder sur les images étroites (ROMs de 32 Kio : 2 banques, 274 px de large).
- La grille de chaleur est dessinée à demi-résolution sur les deux axes (un pixel de chaleur = le plus
  chaud d'un bloc 2×2 de pixels de la carte), centrée sous chaque banque : elle montre où le jeu est
  passé, les données complètes restent dans les chunks du PNG. Sa légende (« chaleur (jeu, 1/4) ») passe
  sur sa propre ligne quand elle ne tient pas à côté de la signature.

### 0.249.42 (suite) : journal de découvertes persistant

- `<state-dir>/disc.bin` : le journal de découvertes (qui a trouvé combien, quand) est sauvegardé à la sortie
  et préfixé au `--resume`, à côté de `coverage.bin`. Les octets connus d'une passe antérieure restent
  crédités à la méthode qui les avait trouvés dans `methods_pct`, au lieu de tomber dans `static`.
- Observation sur Noobow (Japan) : la recherche à fourches après le jeu n'est pas « vide » mais bornée par
  `--search-limit` : 569 s, 13 965 chemins, 43 M de forks élagués « côtés déjà couverts » (ils ne coûtent
  pas de code mais du temps). Le gain mesuré vient surtout de la fermeture statique (+20 417 octets au
  round 1). Les passes de reprise ajoutent du temps de recherche sans repasser sur le jeu.

## 0.249.43 : coupure de tranche au milieu d'une instruction (2026-11-05)

- **Bug** : le vblank se déclenche dans la synchronisation PPU d'une lecture de registre (`ldh a,[$41]`,
  boucle d'attente du mode STAT). Une coupure de fin de tranche (`DP_CUT_SEGEND`, `run_epoch`) faite à cet
  endroit laissait `pc` après l'opcode ; à la reprise, l'opérande était exécuté comme un opcode
  (`$41` = `ld b,c`) et la pile recevait une adresse de retour décalée d'un octet. Le jeu partait en exécution
  hors ROM. Cas observé : Super Mario Land 2, film `dadinfinitum` (enregistré sur Gambatte), blocage vers
  la frame 41 750 (écran noir jusqu'à la fin).
- **Correctif** (`src/mach/m0boy.c`) : pendant le hook vblank, `SEGEND` est différé jusqu'au début de
  l'instruction suivante (`cut_pending`, pris dans `dp_gbl_hook_trace`) ; `QUIT` et le chien de garde de
  halt restent immédiats.
- **Vérification** (observation de l'outil) : sur le film complet (74 317 frames), le hash de la WRAM de
  deepeel est identique à celui de libgambatte (`deepeel bh`) à 74 316 frames sur 74 317 (seule la
  frame 2, pendant le démarrage, diffère). Les 174 tests passent (`lr_gambatte_parity` ignoré).
- Outils de diagnostic ajoutés : `deepeel bh … --dump FICHIER` (hash WRAM, registres et octets de pile par
  frame), `DEEPEEL_DEBUG_WATCHWR=lo-hi` (écritures sur une plage), et la trace `DEEPEEL_TAS_TRACEFRAME`
  affiche cycles, IME, IF et le haut de pile. GBHawk n'est pas exécutable ici (pas de BIOS DMG, `gbh.dll`
  non construit) : la référence est libgambatte, qui a enregistré ce film.

## 0.249.44 : tables de dispatch indexées prouvées par la provenance (2026-11-05)

- **Manque** (anatomie résiduelle de SML2, `code-code (dispatch non prouvé)`) : les `jp hl` dont l'index
  n'est pas statiquement connu laissaient leurs tables hors de la carte. SML2 dispatche par `rst $28` :
  le vecteur dépile l'adresse de retour, indexe la table placée juste après le site d'appel, puis saute.
- **`src/explore/provenance.c`** : deux preuves nouvelles, balisées statiques (inférence de l'outil, pas
  observation) et alimentant la fermeture :
  1. idiome `ld hl,TABLE … add hl,idx … ld h,(hl) … jp hl` : les mots de la table sont prouvés données et
     leurs cibles prouvées entrées de code ;
  2. vecteur `rst` reconnu par sa forme (`pop hl`, `add hl,…`, `jp hl`, sans retour entre) : la table en
     ligne après chaque site `rst` exécuté est parcourue de la même façon.
  Une table exige ≥ 2 entrées plausibles (≤ 128) : mots contigus dans la même vue de ROM, premier octet de
  la cible un opcode légal et non un remplissage `00`/`FF`, emplacement jamais exécuté par le flot naturel
  (les forks spéculatifs peuvent exécuter les octets d'une table ; seuls le flot naturel et un opcode
  illégal l'arrêtent). Compteur `prov_table_targets`.
- **Tests** : fixtures `dispatch` et `rstdispatch`, vérifiées dans `test_explorer` (entrées jamais prises
  prouvées code, mots de table prouvés données).
- **Observation de l'outil** (SML2, relecture du film `dadinfinitum` seul, sans fourches) : octets inconnus
  51 750 → 46 923, plages 1 101 → 1 050 ; `code-code` 10 388 → 8 765 octets, `code-data` 34 654 → 31 475.
  C'est de l'inférence statique : à croiser avec la couverture par fourches.

## 0.249.45 : inférence des bords mixtes code/donnée (2026-11-05)

Deux règles d'inférence ajoutées à `dp_map_build` (classes inférées, comptées dans « dont inféré ») :
- **Bord mixte** : une plage inconnue (≤ 2048 o) entre du code qui se termine par un transfert
  inconditionnel (`ret`, `reti`, `jp hl`, `jp nn`, `jr e`) et de la donnée connue, ou entre de la donnée
  connue et du code connu, est classée donnée. Le code ne peut pas tomber dedans ; l'entrée du code
  suivant borne la plage. Donnée courant jusqu'à la fin de banque : idem.
- **Frange de remplissage** : plage ≤ 64 o au contact d'un remplissage, dont ≥ 75 % d'octets `00`/`FF`.

Observation de l'outil (SML2, relecture du film seul) : inconnu 46 923 → 26 117 octets, `code-data`
31 475 → 10 770. C'est une inférence, pas une observation d'exécution : les plages `code-code`
(dispatch non prouvé, 8 765 o) restent inconnues, faute de preuve.

## 0.249.46 : dispatchs par `call`, tables copiées en WRAM, code probable (2026-11-05)

- **Dispatcheur par `call`** (`provenance.c`) : la reconnaissance de forme du vecteur `rst` (`pop hl`,
  `add hl,…`, `jp hl`, sans retour) s'applique à toute routine appelée par un `call` exécuté ; la table en
  ligne qui suit le site d'appel est prouvée comme pour `rst`.
- **Tables de pointeurs copiées ROM→WRAM** : une copie verbatim ROM→WRAM dont la source est une suite de
  ≥ 3 mots, tous cibles plausibles (opcode légal, ni `00` ni `FF`), dont au moins une est déjà une entrée de
  code exécutée, est une table de pointeurs de code : ses autres entrées sont du code (preuve par
  co-appartenance), ses mots de la donnée.
- **Classe `probable-code`** (couleur orange, « incertain ») : plage inconnue entre deux blocs de code qui se
  décode linéairement sans opcode illégal, se termine exactement sur un transfert inconditionnel, a des
  adresses de saut/chargement plausibles et des `jr` sur des frontières d'instruction. Heuristique : des
  données aléatoires se décodent parfois ; la classe est comptée en code et en « inféré » mais reste séparée
  (`summary.probable`, champ `probable-code` du JSON) et n'alimente jamais la fermeture.
- **Observation de l'outil** (SML2, relecture du film seul) : le dispatch par `call` et les tables copiées ne
  changent rien sur cette ROM (aucun site de ce type en plus) ; `probable-code` gagne 252 octets
  (inconnu 26 117 → 25 865). Les ~8 500 octets de `code-code` restants sont en grande partie des données
  graphiques bornées par du code : seule l'exécution (fourches) peut les trancher.

## 0.249.47 : mappers approchés (HuC1, HuC3, Pocket Camera, MBC6, MBC7) (2026-11-05)

Sur le romset de 1 659 ROMs, 15 portaient un mapper sans variante compilée (HuC1 ×10, Pocket Camera ×3, HuC3,
TAMA5) et étaient écartées comme `unsupported` sans aucune couverture. `dp_mach_pick_variant` leur
associe désormais une variante dont le banking ROM est compatible : HuC1 → MBC1 ; HuC3, Pocket Camera, MBC6
et MBC7 → MBC5. `dp_mach_mapper_note` émet un avertissement sur stderr : les extras de la cartouche
(port infrarouge, capteur, horloge, accéléromètre, EEPROM, seconde fenêtre MBC6) ne sont **pas** modélisés,
donc la couverture de ces ROMs est une observation sous approximation, pas une mesure du matériel.
Toujours non supportés : TAMA5 et MMM01 (registres par quartets / banque 0 mobile).
Écart restant du matériel : CGB non modélisé (seulement 8 ROMs « CGB enhanced » dans ce romset, aucune
CGB-only), RTC MBC3, liaison série, valeurs de LY/STAT/DIV/TIMA non fourchées. Essai : Nectaris GB (HuC1)
est maintenant exploré (`--redo` du batch pour les 15 ROMs).

## 0.249.48 : fourches de valeur sur les registres événementiels (2026-11-05)

`fork_event` ne lisait que `ldh a,(n)`, `ld a,(C)` et `ld a,(nn)`, et seulement LY, STAT et DIV avec
des valeurs fixes. Il couvre maintenant :
- **Formes de lecture** : `ld r,(hl)`, `ld a,(hl+/-)`, `ld a,(bc/de)`, `cp/and/or/xor (hl)` et
  `bit n,(hl)` dont l'adresse est `$FFxx` (un code qui charge `HL=$FF44` puis boucle n'était pas fourché).
- **Registres** : TIMA ($00, $80, $FF), SC (transfert fini / en cours : l'attente série sans partenaire),
  SB ($00, $FF), en plus de LY, STAT et DIV.
- **Constante du test qui suit** : si l'instruction suivante est `cp n` ou `sub n`, les valeurs `n-1`, `n`,
  `n+1` sont fourchées (une attente de la ligne 100 ou d'un compteur précis atteint enfin la bonne valeur,
  pas seulement 0/143/144/153).
- **STAT** : les quatre modes PPU × le bit de coïncidence LY=LYC (8 valeurs).
Plafonds par site et par registre inchangés ; les forks sont comptés dans `forks_event`. Tests : fixtures
`lywait` et `hlwait` (le second échoue avec l'ancien code). Les chiffres de couverture sur ROMs réelles
sont à refaire : les fourches de valeur augmentent le nombre de chemins, donc le coût.

Mesure A/B (même ROM, mêmes bornes `--jobs 1 --time-limit`, seul le code de `fork_event` change ; observations
de l'outil) : Puzznic 2 172 → 2 172 octets inconnus (120 → 161 variantes) ; Tetris Rev A 55 → 55
(438 → 1 273 variantes) ; Kirby's Dream Land 34 183 → 33 697 (219 → 684 variantes). Le gain est réel mais
faible : la plupart des attentes de ces ROMs sortaient déjà par les bornes de boucle ; le coût en variantes
est multiplié par 2 à 3.

## 0.249.49 — file en RAM compressée, spool par différences

- **File compressée.** Les images d'état en attente dans les files (anneau local et pool partagé) sont
  gardées compressées (deflate brut RLE, préfixe de longueur sur 4 octets, drapeau `packed` dans
  `DpPathState`), décompressées au dépilage ou au vidage vers le disque. La file prioritaire reste brute
  (petite, plafonnée). Une image qui ne rétrécit pas reste telle quelle.
- **Spool par différences (format v2).** Nouvel enregistrement `DPSD` : l'état est stocké en XOR contre un
  enregistrement « clé » complet récent (jusqu'à 256 différences par clé, puis nouvelle clé), le décalage
  de la clé précède le corps. Versionnage : les enregistrements `DPSR` (brut) et `DPSZ` (zlib) des anciens
  spools restent lus tels quels et `--resume` accepte un spool mixte ; un ancien binaire ne lit pas `DPSD`.
- **Mesure** (Puzznic, `--queue 4 --queue-max 4`, 120 s, observation de l'outil) : spool 10,4 Mo → 4,5 Mo
  pour 47 878 états écrits (≈217 → ≈94 octets par état), même couverture (1 570 octets inconnus).
  Reprise d'un spool écrit par l'ancien binaire : sans erreur.

## 0.249.50 — carte inférée monotone

Les classes inférées de la carte (`inferred-*`, `probable-code`) sont mémorisées par octet
(`DpResults.map_sticky`) : un octet une fois classé par inférence ne retombe plus à « inconnu » quand une
passe ultérieure déplace les voisins qui le justifiaient (les classes observées l'emportent toujours, et
elles viennent des drapeaux de couverture, monotones). Persisté à côté de `coverage.bin`
(`coverage.bin.sticky`, magic `DPMS`) et rechargé par `--resume` ; un fichier absent ou d'une autre
géométrie est ignoré (compatibilité ascendante). Essai Puzznic 40 s + reprise 40 s : 24 523 octets inférés
conservés, inconnu inchangé (2 172 octets).

Journal du romset (`results/gb/ROMSET.log`, observation) : 0 arrêt `mem-guard`, 0 `hard-kill` ; les 27
`reason=interrupted` datent du SIGINT du batch (03:39) ; l'unique `state-guard` (frogger-usa, 10:14) est le
garde-fou de **disque libre** (< 15 Gio sur le scratch), pas la RAM, et la ROM a ensuite fini sans arrêt
(`time budget reached`, 99,912 %). L'entrée « noobow-japan 24 344 Mo » n'existe plus dans le journal : le
dernier run se termine par `time budget reached` (7 875 Mo d'état).

## 0.249.51 — reprise du spool sans balayage complet

`--resume` vérifiait les enregistrements du spool depuis l'offset 0 : sur un spool de 53 Go (≈243 millions
d'enregistrements, état SML2 sans limite) cela relit tout le fichier à ≈150 Mo/s avant de démarrer (≈6 min,
observation). Le fichier curseur `<spool>.rd` contient déjà `wr` du dernier flush, une frontière
d'enregistrement : le contrôle des enregistrements entiers part maintenant de là et ne parcourt que la
queue écrite après. Sans curseur valide, le balayage complet reste le repli.

### Arbre sur disque (0.249.52)

L'arbre est maintenant stocké en blocs de 65 536 choix. Tout bloc plein (sauf le premier) est écrit dans
`<state>/tree.spill` et sa RAM libérée ; ses choix encore ouverts restent dans une table (`pin`). La RAM ne porte
plus que la frontière, quelle que soit la taille de l'arbre. (Première version « bloc entièrement fermé » :
inopérante, les 91 372 choix ouverts du `tree.bin` SML2 sont répartis dans les 4 300 blocs.) L'enregistrement
de `tree.bin` passe par un fichier temporaire renommé. Le rechargement de `tree.bin` fait de même bloc par bloc (le `tree.bin` SML2 de
282 millions de choix, 5,6 Go, se recharge sans les 5,6 Go de RAM). Le format de `tree.bin` est inchangé :
les anciens fichiers se lisent. Avant ce changement la croissance de l'arbre (20 octets par choix, sans plafond
ni repli disque) était la principale consommation de RAM d'une exploration longue. Un `tree.bin` illisible reste
mis de côté (`tree.bin.prev`) avec un message au lieu d'être écrasé.

### Diagnostic mémoire (0.249.53)

`kill -USR1 <pid>` d'un `deepeel explore` en cours écrit sur stderr la taille de chaque structure en RAM :
malloc total, file, pool partagé (images), différés, ensemble de dédup exact, arbre (blocs résidents, choix
épinglés). Sert à savoir ce qui grossit sans arrêter le run (gdb est bloqué par ptrace_scope).

### File d'exploration bornée en octets (0.249.54)

Mesuré par `kill -USR1` sur SML2 (reprise, `--queue 60000`, `--jobs 8`) : file en RAM = 239 999 états de
25 193 octets = 5,9 Go, soit 4 × `--queue` (croissance adaptative `queue_max`, qui n'était freinée que par
`--mem-cap`, absent). La file est maintenant bornée aussi en octets : `--queue-mem MB` (défaut 1536). Au-delà,
les états vont dans le spool disque (jamais jetés) et reviennent quand la RAM le permet.

### Écriture du spool en parallèle (0.249.55)

Mesuré par `perf record` sur le drain parallèle de SML2 (`--jobs 15`) : 3 threads sur 13 actifs, les autres
en attente de verrou, et plus de la moitié des échantillons dans `deflate`. Chaque état déversé était
compressé deux fois, la seconde (delta XOR contre l'image clé) **sous le verrou du spool** : tous les workers
passaient par un seul compresseur. Le delta est maintenant calculé hors verrou sur une copie de la clé (une clé
périmée reste valide : les clés ne sont jamais effacées du fichier). Le format du spool est inchangé.

### Drain en profondeur et arrêt dans un chemin (0.249.56)

Mesuré sur SML2 (`--unbounded --jobs 15`) : le spool grossissait de 0,8 Go par minute sans fin (76 Go). Cause :
le pool partagé dépilait le plus ancien (parcours en largeur, frontière = une couche entière de l'espace
d'états) et `spool_feed` le remplissait de vieux enregistrements à chaque pas, repoussant les fourches neuves
sur le disque. Avec `cfg.dfs` (recherche totale), le pool dépile maintenant le plus récent (frontière = pile,
profondeur × fan-out) et le spool n'est plus qu'une réserve, rechargée jusqu'à un plancher de 256 états quand
le pool se vide.

Autre mesure : SIGINT n'était testé qu'entre deux pas d'exploration, jamais dans un chemin ; sans mur de pas
(`--unbounded`), un chemin qui pousse des fourches sans fin ne s'arrêtait plus (arrêt > 30 min, disque qui se
remplit). Tous les 1024 pas, un chemin voit l'interruption et reste en attente comme continuation, comme au
mur de pas : l'arrêt est prompt et ne perd rien.

### SIGINT pendant la recherche totale (0.249.57)

Cause trouvée du « SIGINT sans effet » : avec `--play`, `sessions.c` installe un gestionnaire coopératif qui
ne touche que les sessions de jeu, et il n'était jamais remplacé après la phase de jeu. Pendant le drain, le
signal n'atteignait donc jamais `dp_explore_interrupt` (runs de 30 min à 3 h sans arrêt, disque plein). Le
gestionnaire de l'explorateur est réinstallé à l'entrée de la recherche totale ; en plus, une demande d'arrêt
est honorée avant d'ouvrir un nouveau chemin et à l'intérieur d'un long chemin. Mesure sur un état neuf :
arrêt et rapport en 28 s. Les workers du drain s'adaptent aussi à la RAM libre (mise en pause par palier de
400 Mo sous 4 Go), et les continuations de chemin retournent dans le pool avant le spool.

### Élagage par destination sous --unbounded (0.249.58)

Cause de l'explosion du spool (5,8 Go en 10 min) : (1) les forks de branchement dont les deux côtés sont
déjà exécutés étaient *différés* au lieu d'être jetés, donc tous envoyés au disque (plafond infini) ;
(2) les forks d'événements (LY, STAT, DIV, TIMA, série), de port P1 et de touches n'avaient aucun plafond
sous `--unbounded` : chaque lecture dans une boucle d'attente relançait jusqu'à 12 variantes.
Les valeurs testées viennent de constantes écrites en dur au site (plus la constante du `cp` qui suit) :
un tour par (site, registre, constante) suffit. Sous `--unbounded`, un fork « deux côtés couverts » est
jeté (compté en `defer_final`), et les forks événement/P1/touches font un seul tour par site.
`--nocredit-cut N` ferme un chemin sans nouveau crédit depuis N pas (20000 par défaut en `--unbounded`).
Observation de l'outil sur SML2, état neuf, 20 min : RAM ~480 Mo, spool 325 Mo (au lieu de 5,8 Go),
inconnu 52 064 octets (74 355 avant).

### tree.bin v2 : seuls les choix ouverts (0.249.59)

Le `tree.bin` v1 stockait les 322 M de choix (6 Go) ; sa lecture réécrivait ces 6 Go dans `tree.spill`, et chaque
sauvegarde en écrivait 6 de plus. Sur le disque ntfs3 (écritures ~14 Mo/s, pas de fichier creux : un écrit à
6 Go de décalage alloue 6 Go de zéros) cela faisait ~7 min par chargement. Les lectures, elles, vont à 200-370 Mo/s.
Un choix fermé n'est plus jamais lu (son issue est dans les compteurs de l'en-tête, sa profondeur ne sert qu'à ses
enfants, tous issus de choix ouverts) : la v2 n'écrit que les choix ouverts et les compteurs. Mesure sur l'état
neuf : 358 Mo → 3,4 Mo, rechargé avec les mêmes compteurs. Une v1 se lit encore, compactée à la volée sans écrire
le spill, puis la prochaine sauvegarde est en v2. Le spill est indexé par un numéro de bloc relatif (`spill_skip`).

### Classe `probable-data` (0.249.60)

Les plus grosses plages inconnues de SML2 (20:64bc, 23:7820, 21:7203, 21:781d, 18:7401, 9:6da6) sont des données :
décodées en SM83 elles donnent ~4 % d'opcodes illégaux (le taux d'octets aléatoires), et 32-52 % de leurs octets sont des
octets de tramage (`aa/ab/ba/ee…`, ~5 % attendus au hasard). Les octets « code-forcé/statique » qui les bordent sont
du même type. La carte reçoit donc une classe `probable-data` (vert pâle, « incertain ») : une plage inconnue d'au moins
32 octets dont le score moyen d'un modèle de bigrammes d'octets, appris sur les octets que ce run a *observés* (code
naturel contre données lues/copiées/statiques/tables), atteint 0,5 nat/octet. Elle est signalée à part dans le résumé
(« data includes X% probable »), jamais réinjectée dans la fermeture et jamais mémorisée en sticky (recalculée à chaque
construction). Validation croisée par banques sur SML2 : 0,2 % des fenêtres de code observé sont jugées données, 85-92 %
des fenêtres de données observées le sont (fenêtres de 32-128 octets). Hors échantillon, avec l'ancienne carte
(`map.92.png`) : sur 20 639 octets prédits, aucun n'est devenu du code *naturel* ; ils sont devenus `code-static`
(3 763), `code-forced` (1 093), donnée (3 594) ou sont restés inconnus (12 178) : la passe statique produit du faux code
sur ces zones. Observation de l'outil : inconnu de SML2 21 937 → 10 261 octets sur une copie de l'état.

Pistes mesurées et **non retenues** : (a) « inconnu entre une donnée et un remplissage = donnée » est réfutée par les
classes observées (12 plages sur 12 dans cette situation sont du code) ; les 314 franges de remplissage ne sont pas du
remplissage (0-50 % de 00/FF) mais des tuiles, les courtes (< 32 octets, ~2,2 Ko) restent inconnues ; (b) l'amorçage
statique par tables de pointeurs (suites de ≥ 4 mots dont la moitié vise du code exécuté) ne donne que 23 racines à
décodage propre sur SML2, dont une seule au début d'une plage inconnue : rendement trop faible pour le coût.

## Segments aléatoires depuis les checkpoints TAS (0.249.61)

Par défaut, une session en touches aléatoires sur deux repart d'un snapshot TAS
(le moins déjà tiré) et joue un segment long : au moins `--tas-rng-frames`
images, prolongé tant qu'il découvre, terminé après `--tas-rng-frames` images
sans découverte : chaque
graine du run quasi parfait reçoit ainsi de nombreuses explorations aléatoires de
son voisinage. Réglages : `--tas-rng-share N` (1 départ sur N, défaut 1),
`--tas-rng-frames N` (défaut 2000), `--no-tas-rng` pour revenir à l'ancien
comportement. Les snapshots restent aussi des graines de fourches. Non mesuré sur
ROM réelle à ce stade : à comparer à temps égal (inconnu avant/après).

### 0.249.62 : snapshots TAS toutes les 5 s, plusieurs segments par snapshot, fenêtre `--mapwin` adaptée à l'écran

- `--tas-ckpt-secs` passe à 5 (défaut), `--tas-ckpt-max` à 4096. Chaque snapshot reçoit `--tas-rng-per` (8) segments
  aléatoires longs avant que les segments normaux reprennent (`--tas-rng-share` défaut 1).
- Mesure (SML2, 1 run chacun, 4 workers, charge machine variable — indicatif, pas une preuve) : inconnu 22 521 octets /
  676 plages sans (`--no-tas-rng`), 20 684 / 578 avec ; mais 1,62 M images jouées contre 1,34 M (confondant).
- `--mapwin` : la disposition suit la zone utilisable de l'écran ; 8 blocs par ligne si ça tient, sinon plus haut
  avant plus large ; `--mapwin N` est un plafond d'échelle.

### 0.249.63 : tous les films, tous rejoués (file d'attente de films)

Prendre tous les films possible est la norme : plus de plafond de 8 films
(`--tas`, `--tas-dir`, jusqu'à 1024). Quand il y a plus de films que de machines,
chaque worker dont le film se termine enchaîne sur le suivant non réclamé
(état d'allumage, profil de synchro propre au film) : « TAS queue: worker N
starts movie k/n ». Un film refusé (autre ROM) est sauté, déjà rapporté ;
la fin de `--tas-solo` attend la file vide. `deepeel tasfetch` lit la
Subs-List du jeu (tous statuts). Test : 20 copies d'un film sur 16 machines,
4 films en file, tous rejoués.

### 0.249.64 : echoRAMFix des VBM, outils de comparaison de replay

- VBM : le bit 6 de l'octet d'options (0x17) à 0 (echoRAMFix désactivé, cas des
  films VBA anciens) met `$E000-$FDFF` en mémoire séparée de la WRAM (knob
  `sync_echo_old`, patch m0boy). Sans effet mesuré sur Zelda LA (dumps identiques).
  `DEEPEEL_TAS_NOECHO=1` l'inhibe.
- `DEEPEEL_TAS_RAW=<fichier>` écrit les 0x2000 octets de WRAM à chaque vblank ;
  `tools/replay_compare.py` les compare à ceux de la référence GBHawk
  (`GBH_RAW`, `GBH_TRACE_FROM/TO` pour la trace d'instructions d'une frame).
- Observation (SML2, film GBHawk) : sur la frame LCD éteint 518/852, les traces
  d'instructions deepeel et GBHawk sont identiques (10 235 instructions, mêmes
  PC et registres, décalage de cycles constant). L'écart de WRAM aux frames
  519..524 n'est donc pas un écart d'exécution mais de phase d'échantillonnage :
  deepeel échantillonne à son vblank, GBHawk à la fin de son chunk de 70 224
  cycles (~14 481 cycles plus tard, le même décalage que `sync_pad_delay`).
  La comparaison de WRAM doit se faire hors des boucles de remplissage ou avec
  ce décalage.

## Fidélité VBM : motif d'allumage VBA-rr (0.249.65)

Un harnais VBA-rr sans tête (hors dépôt, construit à part) rejoue un VBM image
par image et sort la WRAM et les registres. Constats (observations de l'outil) :
- cœur V8 (VBM mineure ≥ 1) : WRAM initiale en motif `$FF`×8 / `$0F`×8 par blocs
  de `$800` alternés, HRAM à `$FF` ; deepeel l'applique désormais ;
- cœur V7 (mineure 0) : WRAM à zéro, aucun motif. Sur Zelda 2076, deepeel colle
  au cœur V7 jusqu'à l'image 23 ; le premier écart restant est `$C13D` (RNG qui
  lit LY), donc une différence de cadence cycle par cycle, à traiter ensuite.

## Fidélité VBM : lecture de LY du cœur VBA 1.7.2 (0.249.66)

Le cœur V7 de VBA-rr applique les cycles d'une instruction au LCD *après*
l'avoir exécutée : une lecture de `$FF44` voit donc l'état du début de
l'instruction. Pour les films VBA à mineure 0, le réglage `sync_ly_lag` (20
cycles, `DEEPEEL_TAS_LYLAG` pour expérimenter) fait lire la ligne de 20 cycles
plus tôt. Sur Zelda LA (film 2076), la première divergence de WRAM contre le
harnais VBA V7 passe de la frame 24 à la frame 43 (observation de l'outil).
Reste ouvert : la divergence de la frame 43 (`$C13D`, RNG), puis l'épée.

### Mise à jour 0.249.67 : lecture de LY au début d'instruction

Le décalage `sync_ly_lag` (profil `vba_old`, VBA V7) devient un décalage signé
appliqué à l'offset de ligne **au début de l'instruction** lectrice
(`gbl_insn_cyc`), défaut −16 T (`DEEPEEL_TAS_LYLAG`). Observation de l'outil
sur Zelda (bobmario2-zeldala.vbm, référence VBA V7 : harnais hors dépôt) : les
42 premières frames sont identiques à la référence (hors HRAM/OAM) ; la frame
43 diverge (RNG $C13D, compteurs $C1xx/$D00x). Un balayage coût de dispatch ×
lag montre que seules les combinaisons (20,−16), (16,0), (8,16) passent la
frame 43 ; aucune ne va au-delà : la cause restante n'est pas encore
localisée (un écart de découpage de frame apparaît dès la 43). Le replay
intégral de Zelda sans désynchro n'est donc **pas** atteint.

### Mise à jour 0.249.68 : entrée du film et dispatch d'IRQ (VBA V7)

- L'entrée de la frame 0 du film est appliquée dès le départ aussi pour les
  cœurs VBA 1.7.2 (le masque de la frame n+1 est alors présenté au vblank n) :
  l'ancien traitement retardait chaque entrée d'une frame (le Start de la
  frame 43 de Zelda était vu une frame trop tard).
- Le dispatch d'interruption ne coûte plus que 16 T au lieu de 20 sur ce
  profil (`DEEPEEL_TAS_IRQTRIM`, défaut 4) ; `sync_ly_lag` repasse à 0.
- Observation de l'outil (Zelda, bobmario2-zeldala.vbm, référence VBA V7) :
  première divergence à la frame 2088 au lieu de 43 ; 3269 des 4921 premières
  frames sont identiques. Les écarts suivants sont de courts décalages d'une
  frame ($C5D0, $D744) puis des différences de $C13D (RNG).

### Mise à jour 0.249.69 : réveil du HALT sur la grille sonore de VBA V7

- VBA 1.7.2 exécute une CPU en HALT par pas bornés par
  `min(gbLcdTicks, gbLcdLYIncrementTicks, soundTicks, timer)`. Le pas sonore
  vaut 24 ticks (96 cycles) : le réveil sur le vblank tombe donc sur une
  grille de 96 cycles (11316 des 11413 entrées vblank en HALT de Zelda sont
  alignées). Le profil V7 reproduit cette grille (`DEEPEEL_TAS_HALTSND`,
  phase en cycles, défaut 32 ; 0 = réveil matériel) ; elle ne s'applique
  qu'aux réveils par vblank LCD allumé (`sync_halt_snd`, `gbl_halt_wait`).
- Cas limite reproduit : quand le flip LY=144 tombe exactement sur la grille,
  `soundTicks` reste collé à 0, le pas suivant n'est plus borné par le son et
  la CPU dort jusqu'à l'incrément de LY suivant (+456 cycles).
- Diagnostic `DEEPEEL_TAS_HRAM` : vidage de la HRAM à chaque vblank.
- Observation de l'outil (Zelda, bobmario2-zeldala.vbm, référence VBA V7) :
  12873 des 13714 frames sont identiques à la référence (4335 avant). Restent
  des écarts isolés (frames 2088, 2090, 3579, 3669, 3765, 6252–9103) et une
  dérive finale à partir de la frame 13278 (sprites des crédits), pas encore
  expliquée. Ce n'est pas une mesure de matériel.

### Mise à jour 0.249.70 : attente d'IRQ VBlank, mode 3 fixe, EI (profil VBA V7)

Trois comportements de VBA-rr V7 reproduits dans le profil `sync_halt_snd` :

- **Attente d'IRQ (`gbInterruptWait`)** : posée à 6 ticks au passage LY=144,
  décrémentée à chaque instruction ; la VBL est servie à la fin de la première
  instruction qui démarre avec l'attente expirée. `EI` l'annule, `RETI` non.
- **Mode 3 de durée fixe** (43 ticks = 172 dots) : pas de pénalité sprite /
  fenêtre / SCX dans ce profil.
- **Écriture STAT** en mode LCD < 2 : lève IF STAT (quirk DMG de VBA).

Observation de l'outil sur le film Zelda `bobmario2-zeldala.vbm` (WRAM
comparée à VBA V7) : 13106 images identiques sur 13714 (12873 en 0.249.69),
première divergence à l'image 24. Cause ouverte : l'IRQ STAT de l'image 23 est
servie par VBA 2 ticks après le pc 476f, par deepeel ~44 cycles plus tard
(phase de la ligne 153 → LY=0 différente). Essai « LY 153→0 à 24 cycles » : sans
effet, retiré. Le replay intégral n'est pas encore sans désynchronisation.

Piste explorée, non retenue (observations de l'outil) : dans VBA V7, la
première ligne après un allumage du LCD dure 1140 ticks (mode 0, LY=0) : le
premier VBlank tombe 17443 ticks après l'écriture LCDC, soit ~4104 cycles de
plus que le matériel. Reproduit dans deepeel (ligne 0 allongée), l'effet fait
diverger plus tôt (première image 10 au lieu de 24 : `$DB97` apparaît une
image trop tôt) — le modèle reste à compléter avant d'être activé. De même,
LY 153→0 à 24 cycles n'a aucun effet mesuré.

### Outil de lockstep VBA V7 / deepeel (`tools/lockstep.py`)

Lance le harnais VBA V7 (`VBAH_PCT`, `VBAH_T0`, `VBAH_T1`) et deepeel
(`DEEPEEL_TAS_INSTR`) sur le même film, journalise chaque instruction des
deux côtés (fenêtre en ticks VBA, 1 tick = 4 cycles deepeel), aligne les
traces et indique chaque changement du décalage de temps (cycles deepeel −
4 × ticks VBA) puis la première instruction où pc ou registres diffèrent,
avec le contexte des deux côtés. `--mask-a LO-HI` ignore A/F sur une plage de
pc (lectures du joypad, bits 7-6 de `$FF00`), `--env K=V` passe les réglages
de profil à deepeel. Observations de l'outil, pas des mesures de matériel.

Constats avec cet outil (Zelda, `bobmario2-zeldala.vbm`) : avec
`DEEPEEL_TAS_IRQTRIM=20`, `DEEPEEL_TAS_HALTSND=0` et `LY153_CMP` à 24
cycles, les images 22 à 25 sont identiques instruction par instruction ; la
première divergence d'image passe de 24 à 25, mais le total d'images
identiques baisse (3740 contre 13106) : réglage non retenu par défaut. Reste
une phase des lignes visibles (LYC) en retard de quelques cycles dans la
trame 24 (le front LY32 arrive 2 cycles après la fin de l'instruction où VBA
l'a vu).

Constat du lockstep (SRAM) : le harnais VBA-rr V7 démarre avec la RAM de
sauvegarde à `$FF` (Zelda lit `$FF` en `$A100` à l'image ~14). deepeel
l'initialise désormais ainsi pour les films VBA mineur 0 (`DEEPEEL_TAS_NOINIT`
désactive). La première divergence d'instruction de la fenêtre 180k–592k ticks
passe du tick 246 490 au tick 372 306 (VBL prise une instruction plus tôt par
VBA). Observation de l'outil, pas une mesure matérielle.

Pistes lockstep suivantes (non retenues, observations de l'outil) :
- Le réveil du HALT par une requête VBL tombant sur la grille son (reste
  `(t−ph)%96` de 0 ou 6 selon la phase) attend jusqu'au prochain incrément de
  LY (+360 cycles), comme le cas déjà modélisé à 22.
- Avec `IRQTRIM=20`, `HALTSND=0`, `LYLAG=-3`, ce réveil et l'activation LCD
  décalée de −6 cycles, les 125 679 premières instructions de la fenêtre
  180k–700k ticks sont identiques, la première divergence d'image passe de 24
  à 38 et 13 143 images sur 13 714 sont identiques (13 106 par défaut). Le
  résidu est la phase des lignes : VBA réinitialise son compteur de LY sans
  report à chaque trame (quantifié à la fin d'instruction), alors que celle de
  deepeel est exacte ; un simple ancrage de la ligne 0 sur l'instant observé
  fait chuter le total (2 457 images) et n'est pas retenu.

### Mise à jour 0.249.71 : profil VBA V7 complet (replay Zelda identique)

Le film `bobmario2-zeldala.vbm` (VBM mineur 0, ROM Link's Awakening) se rejoue
sur les 13 714 images identiques à VBA-rr V7 (VRAM comparée image par image,
observation de l'outil), là où le profil précédent en donnait 13 106. Défauts
du profil VBA mineur 0 : `LYLAG=1`, `IRQTRIM=20`, `HALTSND=0` (variables
`DEEPEEL_TAS_*` toujours prioritaires). Règles ajoutées au runtime
(`cmake/m0boy-tas-compat.patch`), toutes actives seulement avec ce profil :

- SRAM à $FF au démarrage (0.249.70) ; activation LCD comptée depuis le début
  de l'instruction qui écrit LCDC (+2 cycles) ;
- lecture de LY : passage 153→0 vu 6 ticks après l'entrée en ligne 153
  (relatif à l'observation, `q153`) et événement de passage armé en
  permanence ;
- une correspondance LYC ne lève IF STAT que si IE bit 1 est positionné au
  moment de la comparaison (`gbCompareLYToLYC`) ; les sources de mode, non ;
- HALT réveillé par VBlank : marche pas à pas comme VBA (pas = min(prochaine
  frontière LCD, prochain tick son ; un pas qui démarre exactement sur la
  grille de 24 ticks n'est pas borné par le son) ; `gbInterruptWait` (6 ticks)
  est consommé par la durée des pas à partir de celui de l'entrée VBL, et
  l'IRQ est prise à la fin du premier pas qui démarre avec l'attente expirée.
  Remplace la règle empirique « +360 cycles » ;
- `tools/lockstep.py` ignore le quartet bas de F (VBA le conserve après
  `POP AF`, deepeel stocke les drapeaux décomposés).

## Mise à jour 0.249.72 : enchaînement des films et vitesse de rejeu

- **File de films** : un film lancé depuis la file (le « film suivant » d'un worker qui a fini) restait bloqué au boot (écran noir/blanc, boucle sur `LY=$91`). Le chargement de l'état de départ se faisait dans le hook de vblank, donc au milieu d'une instruction de lecture. Le worker réserve désormais le film dans le hook, demande une coupure, et recharge la machine dans `run_epoch`, hors de l'exécution (même chemin qu'au démarrage). Le patch `m0boy-tas-compat.patch` remet aussi à zéro, au chargement d'un état, les statiques hors état (attente VBL, verrou du pad, `q153`, `gam_*`, cycles absolus).
- **Vitesse** : tant qu'un film est en cours de rejeu ou en attente dans la file, le fork d'exploration ne fait plus de pas entre deux époques (priorité TAS) ; ses graines sont explorées après tous les films. Un film Zelda de 13 700 images se rejoue en une quinzaine de secondes sur cette machine (observation de l'outil, pas une mesure de matériel).
- `dp_gbl_hook_trace` ne relit plus `getenv` à chaque instruction.

## Mise à jour 0.249.73 : réveil de HALT, débit des sessions, libellé du watch

- **Réveil de HALT (VBA V7)** : quand un HALT démarre alors que le vblank est déjà levé mais retenu par `gbInterruptWait`, le patch compat marche le HALT par pas (grille sonore de 96 cycles, puis ligne LCD suivante) avec l'attente restante, au lieu d'un cas figé. Sur `bobmario511-zeldagb-playaround` (145 368 images), l'écart durable qui commençait à l'image 52691 disparaît ; le premier écart durable restant est à l'image 59601 (observation de l'outil face à VBA V7).
- **Débit** : `dp_section_touch` ne prend plus `sec_mtx` à chaque instruction exécutée (cache de compteurs par thread, vidé en fin d'époque), `steps_total` est mis à jour par lots de 1024, `dp_cov_mark` et `flags_or` n'écrivent plus quand les bits sont déjà posés. Neuf sessions sur huit films Zelda : 396 snapshots en 25 s contre 112 avant.
- **Watch** : le libellé affiche le numéro réel du film (parmi tous ceux en file) et non l'emplacement du worker ; le compteur de vitesse repart à zéro à chaque changement de film.

## Mise à jour 0.249.74 : watch en mosaïque

- `--watch` affiche tous les films rejoués en même temps (une vignette par worker, textures SDL mises à jour uniquement quand l'image change) au lieu d'un seul film sélectionné qui restait figé à sa fin. Chaque worker échantillonne son propre écran (`DpWorker.watch_img`, sous `watch_mtx`), exposé par `dp_play_watch_tiles`. La fenêtre de la carte (`--map`) garde le flux d'un seul film (`dp_play_watch_read`).
- `tools/lockstep.py` : le filtre de fenêtre et le calcul des décalages se font modulo 2³² (le compteur de cycles de deepeel est sur 32 bits) ; avant, une fenêtre au-delà du tick 2³⁰ donnait une trace deepeel vide.

## Mise à jour 0.249.75 : phase de la grille sonore de HALT, watch côte à côte avec VBA

- **Grille sonore de HALT (VBA V7)** : la grille de 96 cycles de VBA court sur un compteur 64 bits ; `gbr.cyc` est sur 32 bits et 2³² mod 96 = 64, donc après chaque repli la grille se décale de 32 cycles (modulo 96). Le patch compat compte les replis vus pendant les HALT (`halt_track`, bits hauts de `gbl_sync_halt_snd`) et corrige la phase (`halt_grid_phase`). Sur `bobmario511-zeldagb-playaround`, l'écart RNG de l'image 59601 (réveil de HALT 32 cycles trop tôt) et ceux qui en découlaient (67887, 82068, ~90k) disparaissent ; le premier écart durable est maintenant à l'image 123131 (`$C13D`). Limite : un état rechargé en cours de film (reprise) perd le compte de replis. Observation de l'outil face à VBA V7, pas une mesure de matériel.
- **Comparaison en direct** : `DEEPEEL_WATCH_REF=<fichier>` ajoute à la mosaïque une vignette « VBA 1.7.2 (reference) » alimentée par un harnais VBA (`VBAH_LIVE=<fichier>`, écran partagé par mmap, `src/explore/ref_feed.h`). Le rejeu du premier film ne dépasse pas la référence de plus d'une image : les deux vignettes montrent la même image. Le harnais VBA reste hors du dépôt.
- `DEEPEEL_TAS_INSTR_IF=1` ajoute IF/IE/LY (ligne `#IF=…`) à la trace d'instructions `DEEPEEL_TAS_INSTR` (diagnostic, incompatible avec `tools/lockstep.py`).

## Mise à jour 0.249.76

Profil VBA (`cmake/m0boy-tas-compat.patch`, hors m0boy : comportements de VBA, pas du matériel) :

- VBA ne verrouille jamais la VRAM ni l'OAM : `gbl_ppu_blocked` renvoie 0 sous le profil VBA. Le film
  bobmario 2021 lit la VRAM en mode 3 (frame 15858 : `ld a,(hl)` en `$8217`) ; avec le verrou, deepeel lisait
  `$FF` et l'ordre des sprites divergeait.
- Lecture de `$FF02`, `$FF03`, `$FF08-$FF0E` : l'octet brut, comme la mémoire de VBA.
- Résultat sur la bobmario 2021 : WRAM identique à VBA sur 145 366 frames sur 145 368 (écarts d'un octet aux
  frames 74207 et 135700), OAM et tilemaps identiques. Il reste des octets de tuiles recopiés depuis des
  registres d'E/S (DIV, IF, son), sans effet sur le jeu.
- Outils : `DEEPEEL_TAS_VRAM=<fichier>` (VRAM bank 0, OAM, LCDC/SCY/SCX par vblank) et `tools/vram_compare.py`
  pour comparer à la référence (`VBAH_VRAM` du harnais VBA). Observations de l'outil, pas des mesures de matériel.

## Mise à jour 0.249.77

Carte PNG (`map.png`) :

- **Chaleur tassée** : la grille de chaleur est au quart de la surface de la grille ROM ; ses tuiles sont
  maintenant collées bord à bord (4 par emplacement d'une tuile ROM, 16 par ligne, 3 px d'écart) au lieu d'être
  centrées une par emplacement. L'image est plus basse.
- **Destination des données copiées** : un octet de ROM qu'une boucle de copie ou un DMA a déplacé est coloré
  selon sa destination (tuiles VRAM `$8000-$97FF`, carte VRAM `$9800-$9FFF`, sprites OAM, WRAM) et la légende
  ajoute une entrée « copie vers … » avec sa part de la ROM. Le texte `.map` porte la ligne
  `# data copied by destination` avec les octets par destination.
- **Limite** : l'audio n'est pas distingué. Seule une copie a une destination ; une donnée lue par le moteur
  son n'en a pas. Typer l'audio demanderait d'observer les écritures vers `$FF10-$FF3F` et de les rattacher à
  la source en ROM. Observations de l'outil, pas des mesures de matériel.

## Mise à jour 0.249.78 — rafales aléatoires par snapshot TAS

Chaque snapshot du tas (captures du film) reçoit obligatoirement `--tas-rng-per` = 10 rafales :
touches totalement aléatoires (tirage uniforme, **START exclu**), au minimum `--tas-rng-frames`
= 2000 frames (~30 s de jeu), prolongées tant que la rafale découvre, terminées après 2000 frames
sans découverte propre (plafond 216000 frames). Le mur de stagnation globale attend que tous les
snapshots aient eu leurs rafales (le budget de temps et SIGINT arrêtent toujours). Le tas étant un
chemin quasi optimal, ces rafales balaient les alentours de chaque checkpoint à peu de frais ; elles
se distinguent du jeu aléatoire classique (départ au power-on ou checkpoint du pool, touches à priors).
Valeurs observées de l'outil, pas des mesures de matériel.

Les couleurs de destination des données copiées sont retirées de la carte PNG (0.249.78) ; le
décompte par destination reste dans le texte `.map`.

## Mise à jour 0.249.79 — timeline de banques bornée

La timeline de banques ne garde plus que la **première occurrence de chaque commutation distincte**
(site, fenêtre, ancienne et nouvelle banque) ; le total des commutations reste compté. Le rapport
affiche `bank switches (N distinct of M)`. Les compteurs d'accès registres et le crédit de banques
comptent toujours chaque commutation. Avant ce changement le tableau atteignait 8 Go sur Zelda
(observation de l'outil, pas une mesure matérielle).

## Mise à jour 0.249.80 — ensembles saturables bornés (audit RAM)

Suite de l'audit RAM : trois ensembles qui restaient à croissance libre sont
bornés, chaque saturation comptée (jamais silencieuse) :

- **ensemble des commutations de banque distinctes** : plafond absolu de 4 M
  d'entrées (32 Mo) ; au-delà, les occurrences continuent de compter dans le
  total (`bank switches`) mais la timeline cesse de croître — compteur
  `bank_seen_full` (rapport texte, JSON) ;
- **ensembles de contexte par section** (éviction « même contexte ») : un
  ensemble plein ne jette plus rien (le chemin est exécuté, comme avant), mais
  le cas est compté — compteur `ctx_set_full` ;
- **journal de découvertes** : plafond de 65 536 entrées ; au-delà, compaction
  par moitié (la courbe garde sa forme, la résolution temporelle est divisée
  par deux à chaque compaction) — compteur `disc_dropped`.

Ce sont des observations de l'outil ; les plafonds ne sont pas atteignables
par les fixtures (aucun test ne les déclenche), les compteurs sont vérifiés à
zéro sur les runs normaux.

## 0.251.38 — SMS/GG : pool de workers et plafond mémoire partagé

SMS/GG acceptent maintenant `--jobs N|auto` jusqu'à 16 instances runtime isolées
(ou moins si la machine expose moins de cœurs). Les budgets globaux de pas,
d'inputs aléatoires, de closure indirecte, de jeu et de chemins sont répartis
entre les workers ; les seeds du premier passage sont distribuées à la demande
et les bursts aléatoires issus des checkpoints TAS sont eux aussi répartis entre
les workers. Le nombre de runs par checkpoint reste celui demandé.
La somme des budgets globaux reste bornée par les valeurs demandées.
`--mem-cap-mb N` surveille le pic RSS du processus et arrête la croissance des
files de tous les workers à cette limite. `--queue-max` fixe leur plafond de
croissance ; `--spool-cap-mb` borne le spool du worker principal. Le moteur
MSX/SG reste limité aux deux instances runtime disponibles.

## Noyau générique (0.302.5)

`deepeel explore rom.gb --core` utilise le noyau `dp_core_explore` : une instance m0boy par worker
(`clone` = autre copie compilée, statiques propres), `--jobs N|auto`, sondes d'événements (`$FF00`
manette), fourche d'IRQ vblank, session attract unique (`--attract-frames`, défaut 6000 ;
`--attract-stall`). Les options du noyau passent avant celles de l'ancien moteur.
Bornes de temps communes à toutes les plateformes : `--min-time`, `--max-time`, `--stall-time`.
Observation de l'outil (pas une mesure matérielle) : Super Mario Land, 50 M de pas, 1 job : natural 8945.
Parité avec l'ancien moteur non encore mesurée ; l'ancien moteur reste le défaut.
(Entrée historique : le noyau `dp_core_explore` est le défaut GB depuis la bascule documentée plus bas — `--legacy`/`DEEPEEL_GB_LEGACY=1` relance l'ancien.)

## Rejeu TAS sur le noyau (0.303.2)

`deepeel explore rom.gb --core --tas film` rejoue un film (VBM, BK2, log) dans le noyau : le compteur de trames
est porté par l'état sauvegardé (les forks reprennent à leur trame) et le profil de synchro de l'enregistreur
(`dp_tas_tune_machine`, partagé avec l'ancien moteur) est appliqué à l'instance et à ses clones. Le chemin du
film s'arrête à sa fin ; ses forks poursuivent l'exploration. Observation de l'outil sur SML (muggv3, 20 M de
pas) : natural 7086 octets ; fidélité image par image au film non vérifiée côté noyau.

### Parité GB, seconde ROM (0.303.7)

Super Mario Land 2, 40 M de pas, 8 workers (observations de l'outil). Noyau : 13 720 octets d'exécution naturels, 33 181
au total (forcé inclus). Ancien moteur : son `--cov` marque tout flag 4 (spéculatif) et ne distingue pas le naturel
(0 octet naturel), mais 141 459 octets exécutés au total — l'ancien moteur couvre beaucoup plus en spéculatif sur GB
(forks à budget plus large). Le critère « naturel ≥ ancien » tient ; la couverture totale spéculative du noyau GB reste
inférieure. Cause identifiée en partie : l'ancien moteur GB ajoute la **fermeture statique** (tour 1 : +39 007 octets
statiques, 2 535 entrées semées) dont les octets sont du code décodé, pas exécuté ; le noyau n'a pas cette boucle
fermeture→graines. Écart non résorbé : à porter (ou à écarter explicitement) avant de retirer l'ancien moteur GB.

### Rejeu TAS GB sur le noyau : vérification incomplète (0.303.7)

`--core --tas muggv3-supermarioland.vbm` (SML Rev A) applique le profil de synchro VBA et rejoue un chemin TAS
(`tas replay paths 1`, 8 234 octets d'exécution non spéculatifs sur 20–60 M de pas). La preuve que le film atteint le
monde 4 passe par les lectures de données (tuiles bank 1 $47F2–$4FB1), que le `--cov` du noyau n'exporte pas (pas de
drapeau 8) : la fidélité reste **non vérifiée**. À faire : exporter les lectures de données du noyau, ou journaliser
le dernier frame du film atteint.

### `--cov` du noyau : lectures de données (0.303.8)

Le `--cov` du noyau marque désormais le drapeau 8 (octet ROM lu comme donnée par un chemin naturel ; `DP_CORE_DATA`),
sans que cela compte comme couverture de code. Attention aux colonnes : l'ancien `--cov` GB donne l'**adresse CPU**
(`$4000`–`$7FFF`), celui du noyau l'**offset dans la banque** (`$0000`–`$3FFF`).

Mesure SML Rev A + muggv3, `--tas-solo` (le film va au bout dans les deux moteurs), observations de l'outil :
- ancien moteur : 339 octets lus dans les tuiles du monde 4 (bank 1 $47F2–$4FB1) et 22 dans le flux de niveau
  ($5832–$5965) — il atteint le monde 4 ;
- noyau : **aucune** ligne de la bank 1 (ni exécution, ni donnée) ; les banques actives sont 0, 2 et 3 seulement.

Verdict : la fidélité du rejeu GB sur le noyau **échoue** (le film se désynchronise ou la banque est mal vue au
rechargement d'état ; cause non trouvée). Piste : comparer `dp_gbl_bank_of` après `gb_load`/`gb_clone` et le profil
de synchro entre l'ancien moteur et le noyau, frame par frame.

Précision (0.303.8) : même **sans** film, `--core` sur SML Rev A (64 Kio) n'accède à aucune adresse de la fenêtre
$4000–$7FFF en banque 1 (seules les banques 2 et 3 sont vues ; sonde temporaire sur `gb_rom_index`), alors que
l'ancien moteur y lit 5 193 octets. Ce n'est donc pas propre au rejeu TAS : le noyau GB n'entre pas dans le code de la
banque 1 de ce jeu. Piste : état initial / registre de banque du mapper après `dp_machine_gb` (le jeu commence-t-il avec
la banque 1 mappée ?), ou semis d'entrées de l'ancien moteur (fermeture statique) qui visite cette banque.

Piste suivie (0.303.8, sans correctif) : à la fin du film, `rom_index(0x4000)` du noyau tombe sur la **banque 2**
(index 32768), alors que le monde 4 de l'ancien moteur lit la banque 1 ; `gb_fetch` ne lit ni la WRAM ni les E/S
(`$FFAC`, `$FFB4`, `$FF40` reviennent à `$FF`), donc l'état du jeu n'est pas observable depuis le noyau. Étapes
suivantes : (1) accès lecture RAM/E/S dans `DpMachine` (ou dump de l'état sauvegardé) ; (2) comparer frame par frame
le registre de banque et `$FFAC` entre l'ancien moteur et le noyau pour trouver la première divergence du film.

`gb_fetch` lit maintenant la WRAM ($C000–$DFFF) et la HRAM ($FF80–$FFFE) sans effet de bord. À la fin du film muggv3 sur
le noyau (message `TAS movie played to its end`, qui affiche désormais `$FFAC` et `$FFB4`) : `$FFAC=4f`, `$FFB4=11`
(niveau 1-1 si `$FFB4` code monde/niveau) — le film devrait finir en 4-3 : ~~désynchronisation confirmée~~ — **CONCLUSION RETIRÉE** : ce test
utilisait `Super Mario Land (World) (Rev A).gb` (checksums 9d/5ecf) alors que `muggv3` est enregistré sur
`Super Mario Land (World).gb` (Rev 0, 9e/416b) ; l'ancien moteur refuse ce film sur la Rev A. Le noyau ne
vérifiait pas l'identité de la ROM : il le fait désormais (même message de refus, `--tas-any-rom` pour forcer). La
vérification du monde 4 par le noyau doit se refaire sur la Rev 0.

#### Rejeu `muggv3` sur le noyau, Rev 0 (0.303.8, observations de l'outil)

Sur `Super Mario Land (World).gb` (identité vérifiée), avec `--max-total` élevé (le plafond par défaut de 20 M de pas
coupe le chemin du film bien avant ses 43 726 images), le noyau rejoue le film jusqu'à la fin mais `$FFB4=11`, aucune
exécution en banque 1 : le résultat de l'ancien moteur (monde 4) n'est **pas** reproduit.

Comparaison HRAM image par image (`DEEPEEL_TAS_HRAM`, ancien moteur `--play` contre noyau `--core`) : les 13 premières
images sont identiques (hors transitoires), puis le noyau accuse un retard d'une image du jeu (`$FFB3` : 14 contre 15 à
l'image 14). Le film n'est pas en cause (ses entrées sont à zéro jusqu'à l'image 15), pas plus que les techniques du
noyau (`--no-event-probes`, `--no-solve`, `--no-irq-jitter`, `--no-taint-cut` : même premier écart). Piste constatée :
`api->frame` n'avance pas à un des vblanks (le 15e rappel vblank porte le même `frame` que le 14e) ; compter les
rappels vblank à la place de `api->frame` ne change pas l'écart. Reste à localiser : granularité d'une instruction par
`dp_mach_run` (le noyau coupe à chaque pas) contre exécution continue de l'ancien moteur.

## Techniques 3, 4 et 7 du noyau : forme multi-ISA (0.304.0)

La sauvegarde valide (§10.2), les octets RNG appris (§10.3) et le rejeu par
index (§5.4) ne sont plus limités à `ld a,(nn)` Z80. Le noyau reconnaît le
chargement direct d'un octet RAM par ISA : Z80 `3A`, SM83 `FA`/`F0`, 6502 et
HuC6280 `LDA/LDX/LDY` absolu ou page zéro. La signature suit avec `cp n`
(`FE`) ou `cmp #n` (`C9`). La table ROM indexée est reconnue en Z80/SM83
(`ld hl,ROM` + `add hl,rr`) et en 6502/HuC6280 (`abs,X|Y` de base ROM).
Les trois ont leur option (`--no-learn-sig`, `--no-rng-learn`,
`--no-index-replay`) et leur compteur. Fixtures 6502 : `fix_nes_save`,
`fix_nes_rng`, `fix_nes_index` (tests `core_*_6502`). Limites restantes :
pas de fixture HuC6280 ni SM83 propre à ces trois techniques, index limité à
0..15.

0.304.1 : le 68000 est couvert. Chargement `move.{b,w,l} abs,Dn`, signature
`cmpi`/`cmp #n,Dn` ou `cmpi #n,abs`, table `lea`/`movea.l #ROM` suivie d'un
octet `(d8,An,Xn)`. `md_fetch` lit désormais la RAM de travail `$FF0000+`
(avant : vue ROM seule, donc un octet RAM appris restait invisible). Fixtures
`fix_md_save|rng|index`, tests `core_*_68000`.

0.304.2 : fourches d'IRQ et perturbation temporelle (technique 9) sur NES (NMI
retenu `delay` instructions puis relevé) et PCE (drapeau I tenu `delay`
instructions). Avant : seulement GB, Sega et MD. Fixtures `fix_nes_nmi` et
`fix_pce_irq`, tests `core_irq_fork_nes|pce` (compteur et option
`--no-irq-jitter`). Observations de l'outil : Raiden PCE 55 fourches (110 de
gigue), une ROM NES 77 (154).

Note de 0.304.2 : le commit 0.304.1 contient aussi, par un `git add` trop large,
(1) l'hypothèse « délai EI perdu à la coupure » de `gb_machine.c` (drapeau
`last_ei` sauvé dans l'état, `next_evt` masqué pendant le run) et (2) le
diagnostic `DEEPEEL_KDUMP`/`DEEPEEL_KWRAM` de `m0boy.c` (une ligne par vblank :
trame, empreinte, pc, ime, if, LY). Observation de l'outil : sur SML Rev 0 avec
600 M de pas, le film est joué jusqu'au bout (43726 trames) et finit à
`ffb4=11` : le monde 4 n'est pas atteint, l'hypothèse EI ne suffit pas.

## 0.304.4 — noyau : TAS GB rétabli (disposition des boutons)

Cause de la désynchronisation du rejeu de film sur le noyau (`--core --tas`) : `gb_set_input`
traduisait le masque noyau vers une disposition de pad qui n'est pas celle de `set_buttons`
(A=1, B=2, Select=4, Start=8, Droite=16, Gauche=32, Haut=64, Bas=128, celle des films et de
l'ancien moteur). Les touches arrivaient permutées (Haut → Select, etc.). Ni l'EI ni le profil
VBA n'étaient en cause : les hypothèses « délai EI perdu à la coupure » et la comparaison KDUMP
ont permis de situer la première divergence à la lecture du pad (`ldh a,(00)` en $47F6, banque 3)
puis la table de conversion. Corrections : `gb_set_input` (disposition native) et Select ajouté au
masque noyau (bit 0x80, `deepeel.c`).

Observation de l'outil sur SML Rev 0, film `muggv3` : les empreintes WRAM par vblank du noyau et
de l'ancien moteur sont identiques sur les 845 premiers vblanks comparés (une ligne dupliquée à
l'indice 15) ; fin de film (43726 trames) : `ffb4=43`, `ffac=8e` dans les deux moteurs (avant la
correction : `ffb4=11`, couverture naturelle 9818 octets ROM ; après : 12251 octets à 55 M de pas).

## 0.304.5 — noyau : TAS SMS (Castle of Illusion) rétabli

Le noyau (`--core --tas`) sur SMS ignorait le profil SMSHawk et les touches système du film.
`sega_set_input` applique maintenant le bit 6 (Start sur GG/MSX, Pause/NMI sur SG/SMS) et le bit 7
(Reset) ; `sega_run` passe par `service`/`tas_instruction` du backend ; `dp_machine_sega_tas` active le
profil de synchronisation (phase d'IRQ de ligne) au chargement du film. Observation de l'outil :
sur le film `teentee2-castleofillusionstarringmickeymouse.bk2` (V1.0), la WRAM du noyau est identique à
celle de l'ancien moteur sur 3165 trames comparées (décalage d'échantillonnage d'une trame).
`DEEPEEL_TAS_WRAM=<fichier>` écrit les 8 KiB à $C000 par trame du film. Les sessions à manette tenue
exercent désormais Pause : `core_pause_probe` coupe `--no-sessions` pour isoler la sonde d'événement.
`1344M.bk2` (autre jeu) n'est pas lu par le chargeur ; `3292M.bk2.zip` n'a pas été rejoué.

## 0.305.0 — noyau : technique 8, cellules sémantiques (toutes ISA)

Sans plage manuelle : le noyau enregistre, dans un bitmap partagé de 64 Kio, chaque adresse non-ROM lue
par le code (`obs_read`) ; la clé de cellule d'un fork forcé est le hash FNV de la cible et des valeurs
courantes de ces adresses (au plus 4096). Deux forks de même cible et de même RAM lue ne sont pas
ré-explorés (`cell-pruned forks`) — comme le pruning « les deux côtés couverts », cela n'ajoute aucun
code. `--cells LO-HI` impose encore une plage manuelle ; `--no-cells` désactive la technique.
Limite connue : le bitmap croît pendant l'exploration, donc deux clés calculées à des instants
différents peuvent différer (moins de pruning, jamais plus de perte). Fixtures `fix_{gb,pce,md,nes}_cells`
et `fix_z80_cells.sms`, tests `core_cells_auto_{sm83,huc6280,68000,6502,z80}`.
Watch SMS (0.305.0) : la fenêtre utilise l'instance SMS native de 256 colonnes.

## 0.305.1 — noyau : borne de l'index de la technique 7

Le rejeu par index n'est plus limité en dur à 0..15 : `--index-max N` (jusqu'à 255) élève la borne ;
la valeur par défaut reste 15 (coût : un état en file par index et par site). Fixture
`fix_gb_index40` (valeur utile à l'index 40), test `core_index_max_sm83`. La borne reste une limite de
budget, pas de technique : l'étendre automatiquement à la plage prouvée par la comparaison qui précède
l'accès est la suite.

## 0.306.0 — noyau : technique 6 sur toutes les ISA, sondes LY/STAT SM83, observateurs HuC6280 et 6502

- **Technique 6 (décompresseurs)** : fixtures `fix_{gb,pce,md,nes}_decomp` (32 octets de ROM étendus 1:2 en RAM) et
  tests `core_decompress_{sm83,huc6280,68000,6502}` (avec `--no-decompress` → 0). Les deux échecs initiaux
  ont révélé deux lacunes d'observation, corrigées :
  - **6502** : le crochet de lecture du cœur NES signale aussi les octets d'opérande de l'instruction ; ils
    écrasaient la dernière lecture de données et cassaient la détection de copie (seules deux copies sur 32
    étaient vues, par coïncidence de valeur). Les opérandes sont désormais ignorés (`nes_oplen`).
  - **HuC6280** : le cœur ne passe pas par le bus ; seules les lectures zp/abs de la RAM étaient décodées. Le
    décodage couvre maintenant tous les modes d'adressage des lectures et écritures (ROM incluse, jamais les
    registres matériels) et les transferts de blocs TII/TDD/TIN/TIA/TAI. Conséquence : détection de copie
    ROM→RAM/VRAM et marquage des données ROM désormais actifs sur PCE.
- **Technique 2 sur SM83** : la lecture de LY (`$FF44`) ou STAT (`$FF41`) (`ldh`/`ld a,(nn)`) donne une fourche par
  valeur plausible (LY 0, $90, $99, $8F ; STAT modes 0..3). Fixture `fix_gb_lyprobe`, test `core_event_probes_sm83`.
  Reste : sonde d'état VDP sur 68000 et sondes de pad/statut VDC sur HuC6280.

## 0.306.1 — noyau : technique 2 sur 68000 et HuC6280

- **68000** : `move.w $C00004,Dn` et `move.w (An),Dn` avec An sur le port de contrôle VDP donnent une fourche par
  valeur d'état (inactif, VBlank, HBlank, DMA, VBlank+HBlank) ; le registre de destination est écrasé dans
  l'état sauvegardé après la lecture. Fixture `fix_md_status`, test `core_event_probes_68000`.
- **HuC6280** : `lda $0000..$03FF` (état du VDC, page E/S en MPR0) donne une fourche par valeur (inactif, VBlank,
  raster, occupé) ; `dp_pce_set_a` écrase A. Fixture `fix_pce_status`, test `core_event_probes_huc6280`.
- La technique 2 est ainsi présente sur les cinq ISA (Z80 : état VDP/compteurs/pad/Pause ; 6502 : état PPU ;
  SM83 : LY/STAT et pad ; 68000 : état VDP et pad ; HuC6280 : état VDC et IRQ). Limite restante : sonde de
  pad HuC6280 (port multiplexé `$1000`) et registres de compteurs H/V du VDC.

## 0.307.0 — noyau : fermeture statique sur toutes les ISA

Le noyau générique marque désormais, depuis chaque transfert direct exécuté
naturellement (saut, appel, conditionnel), la cible et la suite : balayage
linéaire sous le mappage de banque courant, via `DpIsa->flow`, jusqu'à un retour,
un saut inconditionnel, un transfert calculé, un opcode illégal, un octet déjà
connu ou une adresse hors ROM (plafond de 4096 instructions par balayage,
compté dans `capped walks`, jamais silencieux). Ces octets portent le drapeau
`DP_CORE_STATIC` : atteignables, jamais exécutés, **jamais comptés comme
naturels**. Le rapport ajoute `static closure: roots …, bytes …, static-only …`
et `rom bytes: … static-only N`. `--no-closure` désactive la technique.
Fixtures et tests : `core_closure_{sm83,huc6280,68000,6502,z80}` (un appel dont
le site de retour n'est jamais atteint). Les nombres sont des observations de
l'outil, non des mesures de matériel.

## 0.307.1 — noyau Sega : `--text`, `--cov` partagé, `--no-closure`

Sous `--core`, `deepeel z80 explore` écrit `--text FILE` (le rapport du noyau) et
`--cov FILE` (écrivain partagé `dp_core_write_cov`, qui ajoute le drapeau données `8`).
`--no-closure` coupe aussi la fermeture statique du noyau. `--map` (PNG) et
`--summary` restent à faire côté noyau.

## Technique 5 : indépendante de l'ISA

L'ordonnancement par nouveauté et le score de site (`site_gain`, `site_picks`)
ne dépendent que de `rom_index` et des clés de site du noyau : aucune instruction
ISA n'y intervient. Ils s'appliquent donc à toutes les ISA. Le test du gain par
site est exercé sur Z80 (`core_site_score_*`) ; sur les autres ISA, une fixture
minimale ne produit aucun pick faute d'historique de gain par site (constat de
l'outil, pas une limite technique). Limite restante de la technique 2 : pad
HuC6280 (`$1000`) et compteurs H/V du VDC, pas encore sondés.

## 0.308.0 — noyau : `--map` (PNG ou texte), `--summary` et `--text` génériques

`src/explore/core_map.c` projette les drapeaux du noyau (par octet de ROM) sur les
classes `DP_MAP_*` communes — copié, code naturel, code spéculatif, code statique
(fermeture), donnée lue / décompressée, inconnu — et alimente le rendu PNG partagé
(`dp_map_png_from_evidence`, avec le journal des premières preuves tiré de
`first_seen`/`src_flags`), la carte texte `<id> map v1` et le JSON `--summary`.
Un seul chemin pour GB, Sega/MSX, NES, PCE et MD sous `--core` : `--cov`, `--map`
(PNG si le nom finit par `.png`), `--summary`, `--text`. Tests
`core_map_{sm83,huc6280,68000,6502,z80}`.

## 0.309.0 — lecteur BizHawk générique et `--unbounded` du noyau

- **`src/core/bizhawk.{c,h}`** : un lecteur unique pour les films BizHawk de n'importe quel core
  (`.bk2` zip ou `.bkm` texte). Il lit l'en-tête (`Platform`, `Core`, `GameName`, identité SHA1/MD5,
  `rerecordCount`, `Pal`, `StartsFromSavestate`), `SyncSettings.json` brut, les colonnes `LogKey`
  (groupes `#`, boutons et axes analogiques) et chaque image (masque de boutons 64 bits par mot, axes
  en entiers 16 bits). Chaque plateforme n'a plus qu'à associer des noms de colonnes (« P1 Up »,
  « Reset », « P1 X Axis ») à ses bits de manette ; les grammaires par plateforme existantes
  (`sega/tas.c`, `nes`, `pce`, `md`) restent à y basculer.
- **`deepeel tas info FILM`** et **`deepeel tas diff A B`** : description d'un film et première image
  où deux films (ou le même film vu par deux cores) diffèrent, base de la comparaison de TAS entre
  cores. Test `bizhawk_reader` (fixtures `fix_bz_*.bk2`, dont une manette analogique).
- **`--unbounded`** (noyau) : plus de plafond de pas total, de pas par chemin ni de forks par site ;
  la file en RAM déborde sur le spool disque (`TMPDIR`, sinon `/tmp`).

## 0.310.0 — chargeurs de films sur le lecteur BizHawk générique

Les chargeurs `.bk2` de Sega (SMS/GG/MSX), NES, PCE et Mega Drive passent par `src/core/bizhawk.c` (colonnes résolues
par nom via `LogKey`). Sega : masques identiques image par image sur le film Castle (42 337 images). NES : les colonnes
Reset/Power déclenchent désormais la commande de reset. MD : repli sur la grammaire positionnelle sans `LogKey`.
Restent à faire : GB, formats Meka `.mmv`, `.bkm`, `.vbm`, `.gmv` hors MD, autres cores (axes N64/SNES/PSX/Saturn).

## 0.311.0 — chargeur GB sur le lecteur générique ; correction « Input Cycle »

Le chargeur de films GB (`src/explore/tas.c`) passe par `src/core/bizhawk.c`. Les films SubGBHawk ont une colonne
`Input Cycle` (compteur, ex. `70224,`) : l'ancien analyseur la lisait caractère par caractère comme des boutons et
décalait les colonnes suivantes (masque `Down` lu `0xF8` au lieu de `0x80` sur `casualpokeplayer-…gameendglitch.bk2`).
Le lecteur générique la traite comme une valeur numérique (colonne « axe »). Conséquence : les couvertures GB lancées
avant 0.311.0 avec de tels films ont rejoué des entrées erronées ; à relancer.

## 0.312.0 — films Meka `.mmv` (Sega)

`src/platform/sega/tas.c` lit les `.mmv` de Meka (nus ou dans un zip, comme `1344M.bk2` qui n'est pas un bk2) :
magie `MMV\0`, nombre d'images à l'offset 0x08, taille d'en-tête à 0x18, MD5 de la ROM à 0xE4, puis un u16 par image dont
l'octet bas est la manette 1 dans le même plan de bits que le masque Sega. Le film Castle `1344M` est enregistré sur la
V1.0 (MD5 e9b4b92b…) : l'outil signale « different ROM » et rejoue malgré tout sur la V1.1. Observation de l'outil,
format déduit de l'en-tête (cohérence nombre d'images × 2 + en-tête = taille du fichier), non vérifié contre Meka.

## 0.313.0 — `deepeel desync` : chercheur de désynchronisations entre deux émulateurs

`deepeel desync A.dsy B.dsy [--window N] [--offset-a N] [--offset-b N] [--show K] [--ignore bloc:lo-hi] [--ring DIR]`
compare deux flux d'état par image au format d'échange `DSY1` (`src/core/desync.h` : par image, des blocs nommés —
`wram`, `vram`, `regs`, `bus`… — écrits avec `dp_dsy_frame`). Il s'arrête à la première image qui diffère, liste les
octets (adresse, A, B), et conserve en mémoire l'état complet des N dernières images des deux côtés (`--window`, 8 par
défaut) ; avec `--ring`, ces images sont écrites en fichiers pour inspection. Les plages bruyantes (pile, page sonore)
s'excluent par `--ignore`. Test `desync_finder` (fixture synthétique). **Pas encore branché** : les producteurs
(dump par image côté m0boy/deepeel ; dumper BizHawk générique par domaine mémoire) restent à écrire ; les outils
existants `tools/smshawk_dump` et `tools/gbhawk_ref` produisent des WRAM par image dans un autre format.

## 0.314.0 — producteur DSY1 côté Sega

`DP_SEGA_TAS_DSY=fichier` écrit, à chaque image rejouée d'un film Sega (worker 0), les blocs `wram` et `regs`
(BC DE HL AF, jeu alterné, IX IY SP PC, I R IM IFF1 IFF2). Contrôle de déterminisme : deux rejeux du film Castle
comparés par `deepeel desync` sont identiques sur 32 662 images (observation de l'outil). Le dumper BizHawk
générique reste à écrire pour comparer avec SMSHawk/GBHawk dans ce format.

## 0.315.4 — producteurs DSY1 côté Mega Drive

`DP_MD_TAS_DSY=fichier` (deepeel/m0boy, rejeu d'un film MD) écrit par image les blocs `wram` (64 Kio, ordre
big-endian) et `regs` (D0-7, A0-7, PC, u32 LE). `deepeel desync lr-reference` (Genesis Plus GX libretro)
écrit `wram` (octets ré-échangés). `deepeel desync m0.dsy gpgx.dsy --ignore wram:fff0-ffff` les compare.
Observation de l'outil sur Sonic (GMV jxq-783, touches appliquées dès l'image 0) : la manette RAM ($F604) concorde
avec GPGX jusqu'à l'image ≈ 1100 ; elle diverge ensuite (≈ 1200). Les écarts de piles/tampons avant sont des
décalages de phase dans l'image (m0boy rend la main à l'entrée du V-blank), pas des divergences de jeu.

`MD_REF_DSY=fichier` (`tools/md_ref_live`, ClownMDEmu) écrit aussi `wram`. Comparaison Sonic (GMV jxq-783, 6000 images,
observation de l'outil) : m0boy et ClownMDEmu ont la même position/anneaux jusqu'à l'image ≈ 2050 (écarts de phase
seulement) ; ensuite m0boy se bloque vers x=8537 (saut, sol à y≈1197) alors que ClownMDEmu continue : c'est la première
vraie divergence. GPGX/BizHawk s'écartent des deux dès l'image ≈ 600 (≈ 500 octets de RAM de jeu), donc ils ne suivent pas
ce film. Correctif m0boy : une écriture 16 bits sur `$C00008-$C0000F` (compteur HV) récursait sans fin
(`md_full_write16` → `write8` → `write16`) et plantait l'exploration après la fin du film.

## 0.315.5 — MD : GPGX/BizHawk, entrée décalée (observations de l'outil)

- GPGX (donc BizHawk) démarre le niveau de Sonic 1 **plus tard** que ClownMDEmu/Gens sur le même film : l'appui Start d'une
  trame (film, trame 490) est perdu si le film n'est pas retardé d'au moins 7 trames (`lead` ≥ 7), et le fondu
  titre → niveau dure ~12 trames de plus. Un décalage constant ne suffit donc pas (Sonic reste bloqué à x=760) :
  `GPGX_SHIFT=8:491:12` (trames neutres en tête, puis insérées après le Start) amène GPGX à x≈1300 à la trame 1000
  (ClownMDEmu : 1422), reliquat ≈ 7 trames.
- Le pad 6 boutons n'est pas en cause (`DP_LR_PAD_DEVICE=0x101` force « MD Joypad 3 Button » : même comportement).
- m0boy : deux écarts de temps 68000 corrigés (opérations de bit sur registre, +2 seulement pour les bits ≥ 16 ; TAS 10 + ea).
  `tools/md_cpu_diff.c` (test différentiel instruction par instruction contre Clown68000) ne trouve aucun écart
  de résultat sur les opcodes légaux ; la désynchronisation Sonic ~trame 2053 de m0boy n'est pas résolue.

### Gens (très vieux port Linux) : non construisible ici

`~/dev/gens` est un code x86 32 bits (assembleur nasm elf32, pointeurs castés en entiers 32 bits) : après
`touch` des fichiers autotools, la compilation s'arrête sur `gens_core/cpu/68k/cpu_68k.c:27` (initialisation non
constante). Il faudrait une chaîne 32 bits (multilib) ; limite technique de la machine, pas du moteur. Les références
GMV restent ClownMDEmu, GPGX (libretro) et BizHawk.

### MD : gel du 68000 pendant le DMA VDP (cause de la désynchro Sonic ~trame 2053)

m0boy exécutait le DMA mémoire→VDP en 0 cycle ; le matériel (et ClownMDEmu) gèle le 68000 pendant `longueur / débit`
lignes (débit en mots/ligne : H40 204 en blanking, 18 en affichage ; H32 166 / 16 ; VRAM compte double). Corrigé
dans `md_full_bus.c` : Sonic ne dérive plus de ClownMDEmu aux trames 2025/2073 (écart de X ≤ 6 px à la trame 2100,
contre 45 px). Observation de l'outil sur Sonic 1 uniquement ; le résidu reste à étudier.

### `tools/lr_dsy` : producteur DSY1 générique (références GB/NES/PCE)

`cc -O2 -std=gnu99 -Isrc tools/lr_dsy.c src/mach/libretro.c -ldl -lm -o build/lr_dsy` ; `lr_dsy CORE.so ROM masks.bin
out.dsy [N]` rejoue un film (1 octet/trame, bits U D L R B A Select Start) dans n'importe quel cœur libretro et écrit
`wram` / `vram` / `sram` par trame, à comparer par `deepeel desync`. Vérifié : Gambatte sur Zelda GB, deux runs
identiques sur 300 trames. Pour GB et GBC, le producteur natif est intégré à la relecture.

### GB et GBC : état exporté par `explore --dsy`

La relecture exporte la fenêtre WRAM visible du CPU (`wram`), les banques
physiques (`wram_banks`), la VRAM, l'OAM, la HRAM, la SRAM de la
cartouche, les registres CPU (`regs`, ordre PC, SP, A, F, BC, DE, HL,
en petit-boutiste), les octets internes des registres d'E/S (`io_raw`)
et IE. `deepeel desync` compare les blocs de même nom. Comparer les
numéros de trame indiqués dans le rapport avant d'interpréter un écart
de mémoire. Les offsets du comparateur décalent les enregistrements,
indépendamment du numéro de trame qu'ils contiennent.

Pour un BK2 CGB Gambatte à trames pilotées par le VBlank, produire le flux
de référence avec la bibliothèque native de BizHawk et le BIOS du film.

```sh
deepeel desync gambatte-reference libgambatte.so jeu.gbc bios.bin film.bk2 reference.dsy --frames 1500
deepeel desync native.dsy reference.dsy
```

Le script vérifie les SHA-1 du BK2 et conserve les directions opposées.
Les films qui démarrent depuis un état sauvegardé ou utilisent la touche
Power requièrent un autre producteur. `io_raw` reste propre à Deepeel.
Avec une bibliothèque compilée à partir de BizHawk 2.3, ajouter
`--bizhawk-23`. Cette version applique elle-même le réglage `GBACGB`
au BIOS. La référence utilise les réglages DIV et RTC de BizHawk 2.3.
Le profil natif correspondant cale aussi l'IRQ STAT de HBlank et le réveil
de HALT sur Gambatte et ajoute son cycle machine de fin à chaque bloc HDMA.
Sur le TAS Pokémon Crystal, le coût HDMA décalait la boucle de lecture de
LY à la frame 6 116, puis la lecture de DIV qui alimente le RNG à la frame
6 120.
Avec `--instructions reference.txt`, le producteur exporte aussi le PC et
les registres avant chaque instruction. `--trace-start N --trace-end M`
borne la trace d'instructions aux images N à M. Pour le flux natif, utiliser
`DEEPEEL_TAS_INSTR=native.txt` avec `--jobs 1 --replay-only --no-event-probes`
pour écarter les traces des sondes. En mode `--replay-only`, les entrées
GB issues du balayage des pointeurs ne sont plus mises en file. La commande
abrégée `deepeel ROM --tas FILM --replay-only` utilise un seul worker par
défaut et ouvre une relecture sans reprendre le dossier d'exploration.
Avec `--bizhawk-23`, le premier champ de la référence est le compteur
de cycles CPU interne du cœur. Sur l'ABI récente, c'est un compteur
d'échantillons cumulé. À vitesse normale, le multiplier par deux pour
le comparer aux cycles CPU du flux natif `DEEPEEL_TAS_INSTR`. À double
vitesse, un échantillon couvre quatre cycles CPU. La ligne suivante
montre l’état laissé par l’instruction, après une éventuelle interruption.
La dernière colonne indique un opcode préchargé. Lors d’un GDMA,
Gambatte a déjà avancé le PC d’un octet pour ce préchargement.

Le planificateur LCD de m0boy vérifie chaque ligne quand l'interruption
STAT de mode 0 est armée. Grouper les lignes après l'entrée en HBlank
retardait ou regroupait plusieurs interruptions. Sur Pokémon Crystal,
la divergence affectait les routines graphiques à partir de la frame 367.

### NES : `tools/nes_dsy` (m0boy) contre `bizhawk_dsy nes` (NesHawk)

`--dsy` sur NES n'est pas une référence exploitable : la relecture du noyau y passe par les sondes d'événements statiques
(`$2002` forcé), le jeu reste dans sa boucle d'attente de VBlank et la RAM reste à zéro (constaté sur SMB, 3816 trames
nulles). Le côté DUT honnête est donc `tools/nes_dsy.c` (compilation en tête de fichier : runtime m0boy `nes,6502,apu,ppu`),
qui joue le film (masques `tools/tas_masks.py`, 1 octet/trame, mêmes bits que `lr_dsy`) sans exploration et écrit la RAM
2 Kio par trame. Côté référence : `bizhawk_dsy nes ROM masks out.dsy N` (NesHawk ; la base de jeux et BootGod sont
initialisées depuis `BIZHAWK_GAMEDB`, défaut `~/dev/BizHawk/Assets/gamedb` ; RAM mise à zéro comme deepeel, ou
`BIZHAWK_NES_RAM=power` pour le motif FCEUX). Observation de l'outil sur Super Mario Bros. (World), 3000 trames : premier
écart à la trame 2 (`$07`), NesHawk en avance d'environ une trame au démarrage ; ensuite 283 trames identiques sur 3000, écart
moyen ~72 octets par trame (21 en comparant A[f] à B[f-1]) : phase de démarrage CPU/PPU et lecture de la manette à
aligner dans m0boy. Pas encore résolu.

### `--dsy FILE` (noyau) : producteur DSY1 natif GB/SMS/NES/PCE

`deepeel explore ROM --core --tas FILM --no-tas-jitter --dsy out.dsy` écrit, pour la relecture non décalée du film, la
RAM de travail (GB/SMS : $C000-$DFFF, NES : $0000-$07FF, PCE : $2000-$3FFF) en bloc `wram` DSY1 à chaque trame.
Vérifié sur GB (Super Mario Land + muggv3.vbm : 1664 trames) et NES (`deepeel nes explore SMB.nes --core --tas film.fm2 --no-tas-jitter --dsy out.dsy`, film fm2 synthétique de 600 trames : 600 blocs `wram` de 2 Kio écrits). PCE : `deepeel pce explore Raiden.pce --core --tas film.bk2 --no-tas-jitter --dsy out.dsy`, bk2 synthétique de 600 trames : 600 blocs `wram` de 8 Kio écrits (aucune référence PCE à comparer). La comparaison
avec `tools/lr_dsy` demande de convertir le film VBM en masques ; non fait.

`DEEPEEL_TAS_MASKS=fichier` écrit le film au format de `tools/lr_dsy` (GB, `--core --tas`). Premier essai Super Mario
Land + muggv3 : deepeel (`--dsy`) contre Gambatte (`lr_dsy`), WRAM de 8 Kio : 64 octets différents à la trame 100, 112 à la
600, 218 à la 1500 (l'état initial de la RAM diffère : deepeel à $FF/0, Gambatte avec son motif ; une partie
des écarts est ce bruit). Observation de l'outil ; pas de conclusion de synchro tant que les octets de jeu ne sont pas isolés.

Suite : les octets qui diffèrent à la trame 1200-1550 sont dans la copie OAM ($C000+ : y/x des sprites de Mario, ex. 102 contre 128),
donc les deux machines ne sont pas au même point du jeu. Le film `.vbm` est enregistré sur VBA ; deepeel applique le profil
de synchro VBA (lecture DIV +4 cycles, horloge d'image VBA), Gambatte non. Gambatte n'est donc pas une référence valide pour
rejouer ce film : la désynchro observée vient de la référence, pas démontrée côté deepeel. Une référence valide est VBA
lui-même (ou BizHawk/Gambatte avec le même profil), pas encore branchée.

### MD : Sonic 1, m0boy contre ClownMDEmu jusqu'à la trame 6000 (observation de l'outil)

Avec le gel DMA, `s6k.gmv` (6000 trames) : les deux machines passent de la zone 0 à la zone 1 (`zone=0001/0001` vers la
trame 3900) et restent à quelques pixels l'une de l'autre (X : 25c0/25bf trame 3000 ; 042d/0429 trame 3900 ; 08dc/08cf
trame 4855 ; 094d/0949 trame 5859). Des dérives de quelques pixels réapparaissent (messages « player X differs for 20 frames »
aux trames 4391, 4922, 5938) sans perte de piste. La synchro n'est donc pas à l'identique de la trame, mais le niveau est terminé
des deux côtés. Cause du résidu (timing VDP/horloge Z80 ?) non identifiée.

Premier écart m0boy / ClownMDEmu sur `s6k.gmv` (`DP_MD_TRACE_RANGE=300:1210`) : trame 399, le niveau démarre une trame plus tard
dans m0boy (X = 0 contre $50) ; X vaut ensuite $54 contre $56 pendant l'intro (trames 492-497). Le résidu de quelques pixels
est donc une phase d'une trame prise au chargement du niveau (démarrage/fondu), puis conservée. Origine non trouvée.

Essai négatif (MD) : lever le V-int de m0boy d'une ligne (224 → 225, comme l'indexation de ClownMDEmu depuis la ligne -1) ne change
aucune position X de `s6k.gmv` (mêmes valeurs aux trames 1200-5859, mêmes messages d'écart). Ce n'est donc pas la cause du
décalage d'une trame au chargement du niveau (trame 399) ni de la dérive. Candidats restants : latence d'acquittement des IRQ,
timing du HINT, bus Z80, démarrage de la machine.

### 0.315.6 — Mega Drive : durée de trame 3420/7 (cause du décalage de la trame 399)

Observation de l'outil (`DP_MD_FIRST_DIFF`, `DP_MD_MODE_TRACE` dans `tools/md_compare_reference.c`) :
le contrôle de somme de la ROM au démarrage de Sonic 1 écrit son marqueur `$FFFD` à la trame 52 chez
ClownMDEmu et à la trame 53 chez m0boy. Cause : m0boy comptait 488 cycles/ligne (127 856/trame) alors que
le matériel NTSC fait 3420 horloges maîtres/ligne, soit ~488,57 cycles 68000 (128 005/trame). Les
~150 cycles manquants par trame s'accumulaient en ~1 trame sur la phase de boot. Correctif : les coupes
de ligne utilisent `(ligne+1)*3420/7` ; le marqueur tombe désormais à la même trame. Le niveau démarre
à ±1 trame de la référence (trames 293/491 : écarts de signe opposé), la dérive de X reste (zone 1 atteinte
sur 6000 trames). Restent à aligner : `md_full_bus.c` (compteur HV et gel DMA calculés avec 488) et
`md_full_audio.c` (`FRAME_MASTER = 127856*7`).

### 0.315.7 — Mega Drive : la trame commence au V-int (parité Sonic 1 / ClownMDEmu sur 6000 trames)

Cause réelle de l'écart de ±1 trame : ClownMDEmu commence chaque trame au V-int (scanline 224, puis 225…261,
−1, 0…223), alors que m0boy commençait à la ligne 0 et déclenchait le V-int à la ligne 224. Les deux
horloges d'interruption étaient donc déphasées de 224 lignes depuis la mise sous tension, et le
V-int activé en fin d'initialisation tombait de part ou d'autre de la frontière selon le cœur (compteur
`$FE0C` en avance d'une unité dès la trame 60). Correctif dans m0boy (`md_full_cpu.c`, `md_full_bus.c`,
`md_full_audio.c`) : le créneau 0 d'une trame est la ligne VDP 224 (V-int levé au début), les 38 lignes de
blanking passent d'abord, puis les 224 lignes actives ; statut VDP, compteur HV, gel DMA et IRQ Z80 suivent.
Observation de l'outil (`tools/md_compare_reference.sh`, `s6k.gmv`, 6000 trames) : changements de mode aux
mêmes trames (294, 491, 723, 3314, 3546), X du joueur 0x08F4 des deux côtés, 10 octets de WRAM d'écart
(avant : 1788). ctest 256/256.

### 0.315.7 (suite) — GPGX/BizHawk : le « retard » est le déphasage de mise sous tension réel

Observation de l'outil : sur Sonic 1, Genesis Plus GX écrit le marqueur d'initialisation à la trame 54
(Clown/m0boy : 52) et compte son premier V-int à la trame 63 (60). Ce n'est pas un défaut du cœur : GPGX
(`core/genesis.c`, `gen_reset`) fait partir le 68000 à la ligne VDP 159 (HVC $9F21 mesuré sur matériel),
`(262-192+159)*3420+1004` horloges maîtres après le début de sa trame, alors que ClownMDEmu et m0boy
partent du V-int. Un film Gens/GMV rejoué dans GPGX arrive donc plus tard (Start perdu, fondu plus long) :
c'est de la fidélité, pas un bug à corriger à la source. `DP_MD_POWERON=gpgx` reproduit ce départ dans m0boy
(`md_full_reset` : phase 197 lignes + 1004, pas de V-int d'ouverture). Résidu : m0boy passe en mode 4 à la
trame 295, GPGX à 299 ; le reste du déphasage (fondu, latence d'entrée de GPGX) n'est pas encore modélisé,
`GPGX_SHIFT` reste le contournement pour la comparaison.

### 0.315.8 — `tools/bizhawk_dsy` : lecteur BizHawk générique (DSY1)

Un seul outil pour tout cœur BizHawk : `bizhawk_dsy SYSTEM ROM masks.bin out.dsy [TRAMES]` (`gen` = GPGX,
`sms` = SMSHawk ; ajouter un système = une ligne dans `Make`). Les blocs DSY1 sont les domaines mémoire du cœur
(`68K RAM`→`wram`, `Z80 RAM`→`zram`, `VRAM`, `CRAM`, `VSRAM`), les entrées suivent la disposition de `lr_dsy`
et sont associées aux boutons du cœur par le nom (`P1 Up`…). Sous mono les lectures de mémoire d'un cœur
waterbox coûtent cher (≈0,3 s/trame pour 5 Kio, plusieurs s/trame pour 140 Kio) : `BIZHAWK_DSY_RANGE=lo-hi`
limite la lecture à une fenêtre (le reste à zéro, à ignorer côté `deepeel desync --ignore`). `gpgx.wbx`
doit se trouver dans `dll/` à côté de l'exécutable (copie hors dépôt), `LD_LIBRARY_PATH=…/BizHawk/Assets/dll`.
Vérifié : Sonic 1, GPGX BizHawk contre m0boy, fenêtre `$FC00-$FFFF` ; premier écart à la trame 52 (marqueur
d'initialisation d'un cœur ou de l'autre, voir 0.315.7).

### Étape 2.3 : comparaison ancien moteur / noyau (Zelda Link's Awakening, GB, ~39 M pas)

Même ROM, même budget de pas (39 M), exploration sans film. Observations de l'outil, définitions des deux rapports
mises côte à côte (pas des mesures matérielles) :

| | ancien moteur | noyau (`--core`) |
|---|---|---|
| octets ROM exécutés « naturels » | 55 | 8155 |
| octets ROM exécutés sur fourche/seed spéculatif | 142 978 | 3458 |
| octets atteints par fermeture statique seule | 47 373 | 4856 |

Lecture : sur les chemins naturels, le noyau exécute bien plus (8155 contre 55) ; en revanche l'ancien moteur couvre
beaucoup plus de code spéculatif, car il ensemence des entrées (16 273 graines spéculatives, 3 tours de fermeture
résiduelle) que le noyau n'ensemence pas encore. **La parité de couverture n'est donc pas atteinte** : l'ancien moteur
reste le moteur par défaut sur GB et n'est pas désactivé. Chantier suivant : ensemencement d'entrées issu de la
fermeture statique dans `dp_core_explore`, puis nouvelle mesure.

Essai (non retenu) : un chemin forcé démarré à chaque racine de la fermeture statique (état courant, 12 553 graines)
fait passer le « forcé » du noyau de 3458 à 3963 octets seulement (même budget de 39 M pas) et casse les tests
`core_closure_*` / `core_map_*` (les octets « static-only » deviennent forcés). L'écart de couverture spéculative avec
l'ancien moteur ne vient donc pas de ces racines ; il reste à expliquer (définition de « code-forced » côté ancien moteur :
décodage des graines de cascade, tables de sauts) avant toute désactivation de l'ancien moteur.

Lecture de `old.txt` (Zelda GB) : l'ancien moteur n'exécute que 55 octets « naturels » ; les 142 978 octets « code-forced » viennent de
16 273 graines spéculatives (entrées candidates : cibles de fermeture statique, pointeurs de tables, vecteurs), chacune exécutée
en chemin forcé. L'écart vient donc de la **découverte d'entrées** (pointeurs/tables de la ROM), pas de l'exécuteur : le noyau
n'ensemence que les cibles de transferts directs naturels. Chantier : un découvreur d'entrées (tables de pointeurs 16 bits
dans la ROM, vecteurs) qui alimente `cfg->seeds` du noyau, à mesurer au même budget avant de désactiver l'ancien moteur.

### Découvreur d'entrées du noyau GB (`DEEPEEL_GB_POINTER_SEEDS=N`, `core_gbseeds.c`)

Port du scan de pointeurs de `seeds.c` : chaque mot LE de la ROM entre $0100 et $7FFF qui vise du code plausible devient une
graine `{banque, adresse}` (jusqu'à N) ; le noyau sait maintenant démarrer une graine dans une banque donnée
(`cfg->seed_banks` : écriture en $2000 sur l'état de départ). Zelda GB, mêmes 39 M pas : 200 000 graines → forcé 4519 octets ;
16 000 graines → 3458 (inchangé : les graines, au fond de la file, ne tournent pas dans le budget) ; 16 000 graines, 150 M pas,
5 workers → forcé 5356. Contre 142 978 pour l'ancien moteur : **l'écart n'est pas comblé**. Hypothèse suivante : les chemins
forcés du noyau sont coupés au premier `RET` de profondeur 0 (coupe de taint, technique 1.b) alors que l'ancien moteur poursuit
en cascade ; à tester avec `--no-taint-cut`. Désactivé par défaut (aucun test de contrat modifié).

Test de l'hypothèse : avec `--no-taint-cut`, mêmes 16 000 graines, 150 M pas, 5 workers : forcé 9593 octets (contre 5356), naturel 8922.
La coupe au `RET` explique donc une partie de l'écart, pas l'essentiel (142 978 pour l'ancien moteur) ; le reste n'est pas expliqué.
L'étape 2.3 reste ouverte, l'ancien moteur reste le défaut sur GB. (Entrée
historique : la bascule a eu lieu, voir « Bascule effective » plus bas.)

Autres essais (Zelda GB, 16 000 graines, `--no-taint-cut`) : `--max-steps 5000000 --loop-cap 100000` à 150 M pas → forcé 8528, avec
saturation de site 3 397 030 (le plafond de forks par site borne l'exploration, rapporté). `--unbounded` : à 0,1 M pas/s (file sur
disque), 580 s ne suffisent pas à conclure ; pas de résultat. L'écart reste ouvert.

Observation : à 150 M pas le noyau n'achève qu'environ 1 500 chemins (≈ 100 000 pas par chemin) contre 13 950 chemins à 39 M pas pour
l'ancien moteur (≈ 2 800 pas par chemin) : les 16 000 graines de pointeurs ne passent pas toutes. Avec `--max-steps 3000`, 39 M pas :
1 529 chemins seulement, forcé 5031, `pruned-covered` 12,7 M — le plafond de pas par chemin n'est donc pas le seul mécanisme en jeu
(le pruning « deux côtés déjà couverts » absorbe l'essentiel des pas). Piste suivante : compter, par graine, les pas consommés avant
la première coupe, pour voir si les graines meurent tôt (HALT, boucle, état incohérent).

### 0.316.0 — noyau GB : chemins courts + graines de pointeurs par défaut (étape 2.3, parité de couverture atteinte sur Zelda)

Le goulet était le plafond de pas par chemin du noyau (100 000) : à 39 M pas il n'achevait que ~1 500 chemins, l'ancien moteur 13 950.
Défauts GB du noyau : `max_path_steps = 1000` (`DEEPEEL_GB_PATH_STEPS`) et 40 000 graines de pointeurs (`DEEPEEL_GB_POINTER_SEEDS`, 0 = off).
Zelda Link's Awakening, 39 M pas, observations de l'outil (définitions de rapport côte à côte) :

| | ancien moteur | noyau avant | noyau 0.316.0 (`--no-taint-cut`) |
|---|---|---|---|
| naturel | 55 | 8155 | 30 221 |
| forcé (spéculatif) | 142 978 | 3458 | 263 170 |

Le noyau couvre donc plus que l'ancien moteur sur les deux colonnes ; les 5 tests de contrat et les 256 tests ctest passent.
Reste à faire avant de désactiver l'ancien moteur : mêmes mesures sur d'autres ROMs GB et sur MD/NES.

Deuxième ROM GB, Super Mario Land 2 (observations de l'outil) : l'ancien moteur (249 M pas, 67 553 chemins) rapporte naturel 62, forcé 140 785,
statique 43 243. Le noyau 0.316.0 à 40 M pas seulement : naturel 99 332, forcé 106 457, statique 62 774 (à 20 M pas : 53 170 / 37 379).
Le noyau atteint donc, avec six fois moins de pas, plus d'octets exécutés (naturel + forcé : 205 789 contre 140 847). Les définitions de
« forcé » des deux rapports ne sont pas identiques ; la comparaison reste indicative. Reste à mesurer : MD et NES.

Étape 2.3 — NES et MD (20 M pas, observations de l'outil ; définitions de rapport différentes, comparaison indicative) :
- NES, Super Mario Bros. : ancien moteur 1 chemin, 0 fourche, 7 763 octets naturels, 0 forcé ; noyau 930 chemins, 1 528 fourches,
  6 210 naturels, 13 327 forcés, 415 statiques seuls. Le noyau explore les deux issues des conditionnels, pas l'ancien moteur NES par défaut ;
  ses naturels sont 20 % plus bas à ce budget (mêmes entrées, mais temps partagé entre 930 chemins).
- MD, Sonic 1 : ancien moteur 5 635 chemins, 5 370 fourches, démo sans bouton 16 884 octets ROM exécutés ; noyau 439 chemins, 1 375 fourches,
  21 104 naturels, 15 274 forcés.
Avec GB (Zelda, SML2) le noyau couvre donc au moins autant que l'ancien moteur sur les quatre ROMs mesurées, sauf les octets naturels NES à
budget égal (6 210 contre 7 763). Désactivation de l'ancien moteur : décision reportée à l'accord du propriétaire (instruction : désactiver, jamais supprimer).

Essai de bascule (non retenu) : noyau par défaut sur GB (`--legacy` pour l'ancien explorateur). 14 tests ctest sur 256 échouent, car ils
exercent des fonctions de l'ancien explorateur que le noyau GB n'a pas encore : `gb_session_cells(_resume)`, `gb_prov_byte`/`gb_prov_de`
(provenance), `frontier_cli`, `rtcode_archive`/`rtcode_generated` (archive de code runtime), `event_probe_ly`, `wram_exec_trace`,
`gb_jp_table(_de)` (tables de sauts), `mapwin_cli`, `campaign_fixtures`. La couverture d'octets est atteinte (mesures ci-dessus) ; les
fonctions listées sont le reste du portage avant de désactiver l'ancien explorateur sur GB. L'ancien reste donc le défaut.

0.316.1 — technique S4 portée dans la fermeture statique du noyau (sm83/z80) : un `JP HL` exécuté précédé (≤ 24 octets) d'un `ld hl,nn`
lit une table de pointeurs de code à nn (stride 2, 64 mots max) dont les entrées valides deviennent des racines statiques ; rapport
`S4 operand tables of executed JP HL: N tables, M entries`. Les variantes stride 3 et `add hl,de/bc` de l'ancien moteur restent à porter.
Reste des 13 techniques : provenance, cellules de session, archive de code runtime, sondes d'événements, frontière, fenêtre de banque.

0.316.1 (suite) — provenance portée dans le noyau (heuristique, pas le treillis de l'ancien moteur) : `ld de/bc,nn` suivi de `ld a,(de/bc)` ou
`add hl,de/bc`, et la paire `ld b,n`/`ld c,m` + `ld h,b`/`ld l,c`, avant un `JP HL` exécuté ; ligne `provenance: N jp-hl targets, M data bytes static`.
Les cas à plusieurs registres, les « partial » et les « caps » de l'ancien moteur restent à porter.

0.316.1 (suite) — noyau : rattachement ROM→RAM exécutée (`fedsrc` : adresse RAM → octet ROM source de la copie verbatim ; l'octet ROM reçoit
le drapeau naturel, ligne `RAM-executed instructions traced to ROM copy sources`) ; `--cov` GB écrit les offsets des banques ≥ 1 en adresse CPU ($4000+),
comme l'ancien moteur. Ctest 256/256 (`lr_gambatte_parity` sauté). Tests dont le noyau satisfait maintenant la vérification : `wram_exec_trace`
(sortie `--core`) ; reste à porter : cellules de session, frontier, archive runtime, sondes LY (format de ligne), mapwin, campagne.
0.316.1 (suite) — sondes LY du noyau : ligne `event probes N at M sites: K forced variants`, option `--no-event-fork` (alias de `--no-event-probes`).

0.316.1 (suite) — noyau : `DEEPEEL_MAPWIN_DUMP` écrit la carte ROM finale (PPM, 1 px par octet, 256 de large : vert naturel, orange forcé, bleu statique, jaune donnée). La fenêtre SDL temps réel du noyau reste à faire (la fenêtre actuelle lit les structures de l'ancien moteur).

0.316.1 (suite) — noyau : frontière persistante. `--state-dir DIR` conserve à l'arrêt (budget `--max-total` atteint) la file des états en attente
(RAM puis spool disque) dans `DIR/frontier.bin` (en-tête magique, taille d'état, nombre ; enregistrements `{pc, forced, site, input}` + état) ;
`--resume` les remet en file avant les graines. Vérifié sur `fix_branch.gb` : 20 états sauvés, repris, exploration terminée (fichier supprimé quand la file est vide).
Reste : conversion en lots portables et commandes `frontier stats` / `frontier drain` côté noyau.

0.316.1 (suite) — `frontier stats DIR` lit `DIR/frontier.bin` du noyau (`frontier: N kernel states pending`) ; `frontier drain ROM DIR` le reprend jusqu'au bout (`explore --core --state-dir DIR --resume`). Lots portables du noyau : non faits.

0.316.1 (suite) — noyau : archive de code runtime (`DpRamArch` partagée avec NES/MD) : variantes (pc, octets) exécutées hors ROM, source de copie ROM ou producteur approché (dernière cellule ROM lue avant un store non verbatim), polymorphisme ; `--rtcode FICHIER` et ligne `runtime code archive: …`. Les chemins forcés sont archivés comme dans l'ancien moteur.

Seconde tentative de bascule (`DEEPEEL_GB_KERNEL=1` pour essayer, non retenue) : avec le noyau par défaut, il ne reste que 5 échecs sur 256 (14 avant) :
`gb_session_cells(_resume)` (moteur `--play`, absent du noyau), `frontier_cli` (spool/lots de l'ancien moteur), `wram_exec_trace` (corrigé : un octet copié puis exécuté n'est plus marqué « donnée » dans `--cov`),
et `campaign_fixtures`, qui échoue par dépassement de délai sur `fix_irq.gb` : le noyau y tourne à ~0,03 M pas/s (file de 32 000 forks IRQ, états de 17 Ko) et ne finit pas dans les 300 s,
alors que l'ancien explorateur termine. C'est le dernier bloqueur de performance avant la bascule. Les trois tests liés aux fonctions absentes sont épinglés à l'ancien explorateur
(`DEEPEEL_GB_LEGACY=1`, propriété de test). Les graines pointeurs (`Pending.seed`) sont abandonnées au moment du tirage si leur cible est déjà couverte.

Performance du noyau sur `fix_irq.gb` : cause trouvée, des clés d'ensembles (`keyset_insert`) qui se regroupaient dans les bits bas (sondage linéaire dégénéré). Un hachage mélangé (`keyhash`) fait passer le noyau de plus de 300 s à ~9,5 s ; le fork IRQ ignore aussi sans coût les couples (site, délai) déjà vus. Le bloqueur de performance est levé. Restent, pour la bascule du défaut : le moteur de sessions, les lots de la frontière et `coverage.bin`/`disc.bin` (`resume_cov`) côté noyau. L'ancien explorateur reste le défaut GB. (Entrée historique : la bascule effective est documentée plus bas.)

Carte de couverture persistante du noyau : avec `--state-dir`, `coverage.bin` (en-tête `COV1`, taille ROM, un octet de drapeaux par octet de ROM) est écrit à la fin et réinjecté par OR avec `--resume` (« resumed coverage map »). Un rapport repris ne sait donc jamais moins que le précédent. Le journal de découverte (`disc.bin`) reste propre à l'ancien explorateur.

Journal de découverte persistant du noyau : `disc.bin` (en-tête `DSC1`, taille ROM, un pas global `uint64` par octet de ROM) est écrit avec `--state-dir` et relu avec `--resume` en gardant, par octet, le plus petit pas non nul (« resumed discovery log »). `resume_cov` reste épinglé à l'ancien explorateur : son premier passage est en `--unbounded`, qui sur le noyau ne s'arrête qu'à l'épuisement (comportement voulu).

Sessions et cellules d'écran sur le noyau : `--play --session-cells` fonctionnait déjà dans `dp_core_explore` (sessions attract/play, cellules d'écran, élagage). Le noyau écrit maintenant la ligne `deepeel: N screen cells archived into the checkpoint pool` et persiste l'ensemble des cellules (`cells.bin`, `--state-dir`/`--resume`) : une reprise n'archive plus les cellules déjà connues. Le décompte diffère de l'ancien moteur (3 contre 1 sur `fix_branch.gb`) ; les tests `gb_session_cells(_resume)` acceptent donc tout nombre non nul au premier passage et ne sont plus épinglés à l'ancien explorateur. Restent épinglés : `frontier_cli` (lots), `resume_cov` (`--unbounded` sans fin).

Frontière du noyau : test `frontier_kernel` (exploration bornée avec `--state-dir` → `frontier.bin`, `frontier stats`, `frontier drain`, `coverage.bin`). Les « lots » du spool (`--spool-to-frontier`, `--queue-max`) sont une mécanique de l'ancien moteur ; le noyau a son équivalent (`frontier.bin` + spool disque), donc `frontier_cli` reste épinglé à l'ancien explorateur, comme son contrat est propre à lui.

Bascule effective : le noyau `dp_core_explore` est maintenant l'explorateur GB par défaut. L'ancien explorateur n'est ni supprimé ni modifié : `--legacy` ou `DEEPEEL_GB_LEGACY=1` le relance, et les tests qui visent ses mécaniques propres (`frontier_cli`, `resume_cov`) y sont épinglés. ctest : 257/257 (`lr_gambatte_parity` sauté). `campaign_fixtures` dure ~750 s sous charge ctest -j4 (à surveiller). Restent hors noyau : S4 stride 3, provenance multi-registres.

S4 stride 3 sur le noyau : `DpCoreConfig.rom_image` (image ROM complète, fournie par la voie GB de `deepeel.c`) permet de lire une table dont chaque entrée est `{lo, hi, banque}` et de parcourir statiquement la cible dans la banque nommée (`closure_walk_img`, sans passer par la banque mappée de la machine). Le stride 3 est tenté quand le stride 2 ne valide aucune entrée, ou une seule ; il n'est accepté qu'avec au moins 2 entrées valides, vérifiées avant tout marquage (sinon `gb_prov_de` régresse). Test `gb_jp_table3` (fixture `fix_jptable3`, 4 banques). ctest 258/258 (`lr_gambatte_parity` sauté). Reste côté GB : la provenance multi-registres.

Référence VBA-rr (état) : `vba-rerecording` (sources dans `../vba-rerecording`) ne se compile pas avec la chaîne actuelle, même avec `-fpermissive -std=gnu++98` et les en-têtes standard forcés. Il reste des erreurs de fond (identifiants non déclarés : `cpuSaveType`, `gbFrameSkip`, `useBios`, `soundOffFlag`, `pix` ; `LuaJoypadType` ; `theEmulator` de type incomplet), c'est-à-dire des sources incohérentes entre elles, pas seulement du C++ ancien. Une référence VBA exige un binaire externe ou un portage de ces sources ; la parité GB reste vérifiée contre les références déjà disponibles (gambatte via libretro, jeux d'essai générés).

## PCE : synchronisation m0boy ↔ TurboNyma sur le TAS Bonk 3 (observation de l'outil)

`tools/pce_dsy` (m0boy sans fenêtre) rejoue le TAS et écrit la WRAM par frame, comparée par `deepeel desync` à
`bizhawk_dsy pce` (TurboNyma). Sur les 6000 frames de la référence, hors pile (`$180–$1ff`), l'écart médian de WRAM est de 0 octet dans
chaque tranche de 500 frames ; 285 frames sur 6000 diffèrent encore hors pile (surtout les 40 premières, compteurs de boot `$0–$13`, et des rafales courtes ; jusqu'à ~55 octets, 173 au tout début) subsistent, et la pile
(`$180–$1ff`) n'est pas identique : côté m0boy, S vaut `$ff` à chaque fin de frame (`PCE_SP=1`), donc ces octets sont des résidus morts sous le pointeur ; l'écart est un décalage d'un octet de résidus d'IRQ, sans effet sur l'état du jeu (côté TurboNyma, S n'est pas relevé) (2 frames sur 6000 identiques pile comprise). Le multitap que le cœur de référence active
(compteur de port à chaque écriture `$1000`) est émulé : il expliquait 11 octets stables.
Trois choses ont fait converger les temps (trace des accès VDC comparée à Mednafen, constante à ~381 cycles maître) :
la pile temporelle du CPU absorbe les décrochages (un arrêt de bus long ne s'ajoute plus à la ligne suivante),
un commit VRAM est retenu dans une fenêtre de chaque ligne (`pce_mys_off`/`pce_mys_w`, ajustée sur les traces),
et les blocs mémoire avancent le temps octet par octet. Valeurs par défaut de `pce_dsy` : 1 frame de boot
(`PCE_PRE`), entrée sans retard (`PCE_INDELAY=0`), coupure de frame à la ligne 258 (`PCE_PHASE`).
Ce sont des observations de l'outil sur un seul jeu, pas des mesures de matériel.

## PCE : deux profils de film, Bonk 3 (PCEHawk) et Shinobi (TurboNyma) (observation de l'outil)

Le pont choisit le profil par l'en-tête du film (`Core PCEHawk`) via `dp_pce_reference` :

| | PCEHawk (Bonk 3) | TurboNyma (Shinobi J) |
|---|---|---|
| coupe de frame | ligne 4 | ligne 258 |
| attentes VRAM derrière le DMA SATB | aucune | oui |
| IRQ1 (VDC) | à la fin de ligne | +44 cycles CPU après la fin de ligne (`pce_irq_delay`) |
| période du timer | `load + 2` ticks | `load + 1` ticks (`pce_timer_extra = 0`) |
| 1re période du timer | — | +3 ticks et +480 cycles de prédiviseur (`pce_timer_phase`, `pce_timer_clk`) |

Observations (machine concrète, pas des mesures de matériel) : Bonk 3 n'a aucune divergence soutenue sur 68 420 frames. Shinobi :
première divergence soutenue à la frame 10257 sur 25 411 (2818 avant le calage SAT, 1207 avant le profil). Cause trouvée du décalage de
la frame 2533 : le HuC6270 de Mednafen bloque l'accès VRAM suivant tant que le DMA SATB n'est pas fini (`VDC_IS_BSY`) ; un accès VRAM
juste avant le VBL se valide après le début du DMA, et l'IRQ1 VBL arrive ~4 lignes plus tard. Le profil TurboNyma retarde donc la fin
du DMA SAT (`pce_sat_offset = 2000`, fenêtre `pce_mys_w = 170`) ; le DMA SAT démarre à la fin de l'affichage horizontal de la dernière ligne active (`pce_sat_hdw`, comme le HuC6270 de Mednafen), ce qui ramène la médiane des écarts à 0 jusqu'à ~la frame 3000 ; PCEHawk reste inchangé (Bonk 3 toujours sans divergence soutenue).
Il reste un écart de scène cumulatif (`$1`, `$6`) avant 10257 : le modèle d'attente VDC n'est pas encore exact. Les traces
Mednafen patché servent jusqu'à ~la frame 550. Réglages de calage : `tools/pce_bridge_dsy.c` (`PCE_IRQD`, `PCE_TPH`,
`PCE_TCLK`, `PCE_TEXTRA`, `PCE_PHASE`, `PCE_CUT`, `PCE_SATOFF`, `PCE_MYS`, `PCE_MYSW`, `PCE_SATHDW`).

Piste explorée sans succès (non conservée) : Mednafen bloque le CPU (`WS:sat`) quand une écriture VWR tombe peu avant le début
du DMA SAT (frames 1–5, 251–254, 495–516, 848–852 : la liste des frames bloquées coïncide à peu près avec celle d'un armement
anticipé du DMA SAT dans m0boy), mais la fenêtre exacte n'est pas une simple borne temporelle (écritures à −291, −195 avant VD
bloquées, à −150, −138, −132 non bloquées). Armer le blocage dès la ligne précédente fait diverger Shinobi dès la frame 1175
(contre 10157 sans), quel que soit `PCE_SATOFF` : le décalage 2000 actuel absorbe déjà cet effet. À reprendre avec un modèle
d'engagement exact (`pending_write`, `CheckAndCommitPending`) plutôt qu'une fenêtre empirique.
Faits tirés du code Mednafen (`vdc.cpp`, `DoWaitStates`) et des traces : l'attente a lieu au *début* du prochain accès de données VDC
(écriture VWR msb, lecture VRR, MARR msb) et non juste après l'écriture en attente ; la fin du DMA SAT mesurée est ≈ VD + 4090 unités
maître (1024 × 4), soit un décalage bien inférieur à 2000. Un armement anticipé avec `PCE_SATOFF` 500–1000 ramène la somme des
écarts de 386 k à ~180 k sur 11 500 frames mais introduit du bruit dès la frame ~2000 et une première divergence soutenue à ~2760 ;
non retenu.

## Fenêtre watch générique avec BizHawk (0.330.0)

`tools/watch_bizhawk.sh SYSTEM ROM FILM…` (md, pce, nes, sms) rejoue chaque film dans la fenêtre watch de deepeel et dans
BizHawk (`tools/bizhawk_dsy`, flux MDRF) avec les mêmes entrées ; les tuiles avancent en lockstep (deux images de marge, la plus
lente dicte le pas). Variables neutres : `DEEPEEL_REF_FEED`, `DEEPEEL_REF_NAME` (et `REF2`/`REF3`) ; les anciens
`DEEPEEL_MD_REF_*` restent acceptés. Chaque plateforme n'appelle que `dp_fb_sync_gate` (synchro et cadence) et `dp_watch_frame`
(légende, alerte de stagnation, publication). `DP_WATCH_FPS` (0 par défaut = vitesse maximale ; 60 cadence le rejeu sur l'affichage) :
une image par présentation, sans tressautement ; `DP_WATCH_JITTER=1` journalise l'avance par présentation.
`--watch FPS` accepte 1..60 : `--watch 1` publie une image par seconde (c'était la cause d'une fenêtre « à 2 images par seconde »).
Observations de l'outil, pas des mesures de matériel.

## Noyau : correctifs locaux P0 du plan couverture max (0.346.0)

Observations de l'outil, pas des mesures de matériel. Voir `docs/PLAN-COUVERTURE-MAX.fr.md` §A.

- **MD, copies CPU** : le hook de lecture transmet l'octet lu (au lieu de 0) et le hook
  d'écriture découpe la valeur selon la taille (octet/mot/long) ; avant, seule une copie
  d'octets nuls était reconnue. Le noyau apparie les lectures ROM aux écritures par une
  FIFO de 8 (`move.w`/`move.l`). Fixtures `fix_md_copy_b/l`, test `p0_core`.
- Cap de fourches par site, rejeu par index et octets RNG : clés par index ROM / (site, adresse),
  plus par pc seul. Clé de résolution concolique hachée.
- Fermeture : tables `jmp (abs)` 6502/HuC6280 à adresse impaire acceptées (`fix_nes_jmpind_odd`) ;
  bornes des tables `jp (hl)` tirées de la fenêtre ROM de la machine (z80 : cibles sous `$0150`
  permises) ; le `ld hl,nn` doit être une instruction exécutée (anneau des derniers pc) ; pile
  de fermeture pleine comptée (`closure_stack_dropped`).
- Rapport : ligne `losses:` (`closure_stack_dropped`, `pending_dropped`). Une file libérée au mur de
  pas sans `--state-dir` est comptée.
- Toutes les mises en file passent par `queue_push` ; `frontier_save` écrit le bit `vector`.
- RAM de travail déclarée par la machine (`work_ram_base/len`) : le DSY du noyau couvre aussi MD.
- Carte : les classes `data-musique/sample/palette/vram` ont un nom (un NULL faisait planter
  `maprender` sur NES/PCE).

## Noyau : vérité des sources, promotion du forcé (0.347.0)

Observations de l'outil. Voir `docs/PLAN-COUVERTURE-MAX.fr.md` A6, A9, B2.

- **Origine héritée (A6)** : un état fabriqué (résolution, sonde d'événement, rejeu d'index, octet RNG,
  signature apprise, graine avec préparation RAM, alternative IRQ/gigue) porte une origine
  (`DP_SRC_SOLVED/PROBE/INDEX/RNG/SIG/SEEDRAM/IRQ`) héritée par toutes ses fourches ; les octets exécutés
  en flux naturel depuis un tel état ne sont plus comptés « fork-natural ». Sessions et TAS : `session`.
  Les drapeaux `NATURAL/FORCED` ne changent pas (contrat `test_explorer`).
- **Promotion (A9)** : un côté couvert seulement en forcé passe par la résolution avant l'élagage
  (`promoted from forced` au rapport).
- **Résolution (B2)** : candidats + puissances de deux, puis repli sur les 256 valeurs de l'octet
  (fixture `fix_z80_solve256.sms`, test `p0_core`).

## Noyau : espaces et entrées, P2 du plan couverture max (0.348.0)

Observations de l'outil (machine concrète, RAM à zéro), pas des mesures de matériel.

- **C13/A3/A4** : `DpMachine.ram_index/ram_addr/ram_size` donne un index RAM dense ; `visits`,
  `rng_stamp`, `fed*`, `ramread` et `cell_key` l'utilisent (plus de repli sur les 16 bits bas, donc
  le 68000 24 bits ne confond plus deux boucles à +64 Kio). `DpObservers.on_step`, `DpMemOp.addr`
  et `DpProvRom.read` passent en 32 bits.
- **C12/A21** : masque d'entrée 32 bits (`DP_IN_*`, port 2 aux bits 16-31) ; Select NES/PCE, A/B/C
  distincts sur MD, port 2 NES. Le catalogue de sondes NES gagne Select (52 forks sur `nes_pad_probe`,
  526 sur `nes_pad_full`).
- **C14** : `DpMachine.arm_read(addr, val)` : « la prochaine lecture à X rend V » ; `event_probe`
  NES l'utilise au lieu de sauver/patcher/restaurer.

## Noyau : terminaison et report, P3 (0.349.0)

- **B5/A20/E6** : `state_hash` (NES, MD) hors horloges, pris sur les têtes de boucle visitées
  ≥ 4 fois ; un état déjà vu coupe le chemin (`state_repeats`), l'ensemble est persistant
  (`exact.bin` dans `<sortie>.state`, rechargé à `--resume`). `--unbounded` s'épuise donc sur une
  boucle principale. **Limite** : GB, PCE et Sega n'ont pas de `state_hash` (le noyau y garde les
  seuls plafonds ; à écrire par backend, pas impossible).
- **B6/A16 (partiel)** : les sorties `sat_path` et `sat_loop` reportent l'état dans la frontière
  (`deferred`) au lieu de le perdre ; `--resume --unbounded` les reprend. Restent `sat_site`, le mur
  `max_total` avec palier et la sortie de boucle forcée.
- **E11** : le contrat `--unbounded` est épinglé par `core_unbounded.py`.

## Noyau : contexte, P4 du plan couverture max (0.350.0)

- **B1** : re-armement des sondes d'un site déjà productif dans d'autres contextes
  (`--probe-ctx-cap`, défaut 8 ; compteurs `probe_rearms`, `probe_ctx_sat`).
- **B7** : une écriture dans la fenêtre ROM est un registre de mapper ; fourche une fois par
  (site, banque) sur les banques jamais montrées (source `bank-fork`, `--no-bank-forks`,
  `--bank-fork-cap`, défaut 16). **Limite** : les registres de mapper en RAM miroir (Sega
  `$FFFC-$FFFF`) et les écritures par instruction PCE (TAM) ne sont pas vus comme écritures ROM.
- **B10** : les machines déclarent la RAM de cartouche (`save_ram_base/len` : GB `$A000`, NES
  `$6000`) ; sans `--seed-ram`, le noyau la sème avec 00/FF/55/AA (`--no-auto-seed`). Les
  signatures apprises ne sont pas faites.
- **A22/B3 (partiel)** : un film TAS dépose un point de contrôle toutes les 600 trames (cap 32,
  `--tas-ckpt-every/-cap`, `--no-tas-ckpt`) et son état final ; chacun continue en chemin libre.
  Le pool commun avec sessions attract/play et les graines de pointeurs sur états vivants restent à faire.
- **A26** : les sessions à pad tenu ont leur budget (`--held-steps`, défaut 300000 par chemin ;
  `--no-held-budget`) et ne mangent plus celui du chemin naturel ; elles sont donc actives par
  défaut sur NES noyau.

### Compléments 0.350.0

- **C1 (première tranche)** : `core.c` ne nomme plus d'ISA ni de machine ; les capacités viennent de
  `DpIsa` (`code_min`, `hl_jp_table`, `abs_ind_table`) et de `DpMachine` (`save_ram_en_*`).
- **B5** : `state_hash` existe maintenant pour GB (image sans les compteurs de cycles, comme la
  déduplication de l'explorateur historique) et PCE (état de contrôle, sans horloges), en plus de NES
  et MD ; `--no-exact-state` coupe la coupe d'état exact. **Limite technique Sega/MSX/SG** : l'image
  `save` est opaque par backend (CPU, VDP et compteurs mélangés), aucune projection hors horloges
  n'est exacte sans la mise en forme de chaque backend ; un hachage approché pourrait couper un chemin
  à tort, donc il n'est pas fourni.
- **B6** : à `sat_loop`, les deux côtés de chaque conditionnel de la boucle ont déjà été mis en file à
  leurs premières visites : la « sortie de boucle forcée » n'ajoute rien hors des sites au plafond
  `fork_site_cap`, que `--unbounded` lève ; `sat_site` reste compté, non reporté, pour la même raison.
- **Observation de l'outil** (Super Mario Land, 3 M pas, 16 sessions, sans pointeurs) : octets naturels
  par sections 1034 avec les nouvelles techniques contre 635 sans (fourches de banque, graine SRAM,
  budget de sessions, points de contrôle) ; pas une mesure de matériel.

- **B8 (0.350.0)** : désassemblage spéculatif des trous (`--no-spec`). Une chaîne d'instructions légales
  démarrant dans un trou est retenue si elle finit par un retour, un saut inconditionnel, un
  halt ou un indirect, si chaque cible directe tombe sur du code connu ou sur un début d'instruction de la
  chaîne, et si ce n'est pas du remplissage (00/FF, opcodes identiques, en-tête). Résultat dans
  `DpCoreResult.spec` et la ligne « speculative gaps » : jamais compté comme connu, naturel, forcé ni
  statique. Test `core_spec_gaps` (fixture `fix_gb_gap.gb` : une routine non appelée retenue, opcodes
  indéfinis non retenus). **Limites** : disposition fenêtre 16 Kio (`bank_shift == 14`, donc GB et Z80
  banqués) ; pas encore de renfort par référence (B9) ni de graines B3.

## Noyau : références par immédiats, B9 du plan couverture max (0.351.0)

Quand le code exécuté charge un immédiat 16 bits dans une paire de registres
(`ld bc/de/hl,nn` sur SM83 et Z80, champ `DpIsa.imm_ptr`) et que cet immédiat
désigne la ROM, l'index ROM est marqué dans `refs` (compteur `imm_refs`). Un
candidat de désassemblage spéculatif (B8) visé par une telle référence est
retenu dès 2 instructions au lieu de 3 ; il reste dans `spec` et n'est jamais
compté connu. Le rapport affiche « runs reinforced by an immediate reference ».
Limite : 6502, HuC6280 et 68000 n'ont pas encore de `imm_ptr` (leurs chargements
d'adresse passent par `lda #lo/hi` ou `lea`), à porter. Observation de l'outil,
pas une mesure matérielle ; le test `core_spec_gaps` n'épingle que l'absence de
renfort sur sa fixture.

### B4 : longueur de table prouvée (0.351.0)

Sur SM83 et Z80, le rejeu par index énumère désormais toute la table prouvée
(entrées successives dont le mot désigne la ROM au-dessus de `code_min`, au plus
128, index mis à l'échelle ×2) au lieu de 0..15 quand `--index-max` n'est pas
donné. Sans longueur prouvée : 0..15 (0..255 en `--unbounded`). Limite : 6502,
HuC6280 et 68000 n'ont pas encore de preuve de longueur ; test dédié à ajouter.

### B3 : graines de vecteurs sur états vivants (0.351.0)

Les deux premiers points de contrôle du film lancent aussi les entrées RST/IRQ
du registre de la plateforme (cellules non remplies de padding) comme chemins
forcés depuis cet état de jeu, et non plus seulement depuis la mise sous
tension (option `--no-live-seeds`, compteur « vector seeds from live states »,
source `session`). Limite : seule GB déclare un registre de vecteurs au noyau ;
le pool commun choisi par cellule la moins visitée n'est pas fait.

### C3 : premier pas, un seul marcheur statique dans le noyau (0.351.0)

`closure_walk` (machine vivante) et `closure_walk_img` (image ROM en fenêtres
bank×fenêtre) étaient deux copies de la même marche. Elles passent par
`closure_run` sur une vue (`ClosureView` : machine ou image) ; seuls l'index ROM
et la source des octets diffèrent. Comportement inchangé (294 tests verts).
Reste de C3 : fusionner avec les fermetures des moteurs historiques (GB, Sega,
NES, PCE, MD) et la règle CALL commune (A13).

### Modèle de fenêtres de la machine, B8 sur NES (0.351.0)

`DpMachine.code_base` (adresse de la première fenêtre de 16 Kio) et
`fixed_high` (fenêtre haute = dernière banque fixe, la basse commute : NES ;
l'inverse sur GB) décrivent la géométrie de l'image ROM (`bank*0x4000 + offset`).
Le marcheur statique sur image et le désassemblage spéculatif (B8) les
consomment (`ImgGeo`). NES déclare `bank_shift 14`, base `$8000`, fixe haute,
et le noyau reçoit l'image PRG : B8 tourne sur NES (test `core_spec_nes`).
Limite : approximation 16 Kio pour MMC3 (fenêtres de 8 Kio) et MMC1 ; le
résultat reste spéculatif, jamais compté connu. PCE (fenêtres de 8 Kio) et MD
(espace linéaire 24 bits) restent à modéliser.

### B4 sur 6502/HuC6280 : longueur prouvée (0.351.0, non épinglée)

`table_proven_len` reconnaît aussi `lda abs,x` / `lda abs,y` depuis une base ROM
et compte les mots successifs qui désignent la ROM (≥ `$8000`, au plus 128, au
moins 2). Épinglé par `fix_nes_index20` (table de 12 mots) et `core_index_proven_6502` :
25 rejeux d'index (0..24) contre 16 avec `--index-max 15`.

### A13 dans le marcheur du noyau (0.351.0)

Le marcheur statique du noyau porte un niveau de confiance : le code atteint depuis du code exécuté est de confiance, la retombée après un CALL ne l'est plus (idiome des données en ligne). Un code sans confiance s'arrête sur les octets marqués données ou copiés ; le compteur `static walks stopped on data` le rapporte. L'arrêt sur padding (8 octets identiques 00 ou FF, sans confiance) est porté, épinglé par `core_pad_stop` ; l'arrêt sur trois mots-pointeurs consécutifs (table de dispatch en ligne) est porté et épinglé par `core_ptr_stop` ; les indices de banque restent à porter.

### B9 sur 68000 (0.351.0)

`lea (xxx).l,An`, `movea.l #imm,An` et `pea (xxx).l` exécutés désignent une adresse ROM : référence typée comptée (`references seen`), épinglée par `core_imm_ref_68000` (`fix_md_ref`). B8 est modélisé sur MD (`DpMachine.linear` : une fenêtre couvrant l'image ROM, départs alignés sur 2, vecteurs et en-tête avant `$200` exclus) : la plage désignée par la référence est renforcée (`1 runs reinforced`). B9 sur 6502/HuC6280 : l'adresse est chargée en deux instructions ; `DpIsa.imm_byte` (`lda/ldx/ldy #imm`) et deux immédiats à moins de 3 instructions d'écart (dans les deux ordres) forment une référence typée, épinglée par `core_imm_ref_6502` (`fix_nes_ref`, plage spéculative renforcée). Heuristique : deux immédiats sans rapport peuvent former une adresse ROM à tort ; la référence ne fait que renforcer une plage spéculative, jamais « connue ».

### B8 sur PCE (0.352.0, toutes les pages exécutées)

Le noyau journalise, pour chaque page ROM de 8 Kio (`DpMachine.page_shift = 13`), la fenêtre MPR où elle a été exécutée (`DpCoreResult.page_win`, partagé entre les workers ; dernière fenêtre vue). À la fin, `speculative_gaps_pages` désassemble les trous de chaque page exécutée à sa propre adresse ; l'image est le HuCard entier (hors en-tête de 512 octets). Limites : une page jamais exécutée n'est pas balayée (sa fenêtre est inconnue) ; une page exécutée à deux fenêtres différentes n'est balayée qu'à la dernière ; une cible de saut sous la fenêtre d'une page non fixe invalide la chaîne. Épinglé par `core_spec_pce` (`fix_pce_ref`, banque fixe) et `core_spec_pce_page` (`fix_pce_page` : page 1 mappée en `$4000`, routine non appelée trouvée à `$4010`). Observation de l'outil, pas mesure de matériel.

### B3 : graines de vecteurs depuis les états vivants les plus divers (0.353.0)

Les graines de vecteurs ne partent plus des deux premiers checkpoints du film : chaque checkpoint reçoit une signature (256 octets de la RAM de travail échantillonnés régulièrement), et il n'en graine que si au moins 16 de ces octets diffèrent de chaque checkpoint déjà retenu, 4 au plus. Épinglé par `core_live_seeds` (compteur « vector seeds from live states »). Limite : la diversité est mesurée sur la RAM de travail échantillonnée, pas sur des cellules sémantiques ; le pool commun avec les sessions attract/play et les chemins naturels reste à faire. Observation de l'outil, pas mesure de matériel.

Mesure (observation de l'outil, une exécution, Super Mario Land avec le film muggv3, `--core --jobs 4 --max-total 300000000`) : avec les graines vivantes 22 322 octets naturels et 9 graines issues d'états vivants ; avec `--no-live-seeds` 22 276 octets naturels. Gain de 46 octets (0,2 %), dans la marge d'une exécution parallèle non déterministe : la tranche est sans régression mais n'établit pas de hausse mesurable sur cette ROM.

Fixtures « état tardif » : un essai (compteur 16 bits à franchir avant une porte, film de 4 trames, `--tas-ckpt-every 1` contre `--no-tas-ckpt`) donne 18 octets naturels dans les deux cas : le chemin du film est lui-même un chemin naturel qui traverse les états tardifs, donc le verdict naturel/forcé ne discrimine pas l'apport des checkpoints. Un critère valable demande une branche hors du chemin du film (entrée absente du film) atteinte depuis un checkpoint ; il reste à définir. Fixture retirée, rien n'est épinglé.

## C3 option B : la fermeture Sega dans le noyau (0.354.0)

Sur Sega/MSX/SG, le noyau (`--core`) fait désormais tourner la fermeture de provenance de la plateforme
(`src/platform/sega/closure.c`) : chaque worker nourrit sa propre fermeture avant chaque instruction (hook
`before_step`, invalidation quand la signature de mapping ou un chargement d'état change), et un nouveau hook
`finish` de `DpPlatformHooks` replie les octets statiques dans le résultat (`DP_CORE_STATIC`, jamais par-dessus du
naturel/forcé). `DEEPEEL_NO_SEGA_CLOSURE=1` ou `--no-closure` le désactive.
Observation de l'outil (Addams Family GG, `--max-total 20000000`) : static-only 7139 → 7182, forcés 1789 → 3663.
Correctif lié : `load` du backend GG préserve `rom`/`cart_ram` (un état de frontière sauvé par un autre processus
portait ses pointeurs ; plantage de `--resume --jobs>1` mis au jour par ce hook). Test : `core_sega_closure_hook`.

## C9 : le noyau est le moteur par défaut partout (0.355.0)

NES, PCE, MD et Sega/MSX/SG lancent désormais `dp_core_explore` sans drapeau (comme GB depuis 0.3xx) ; `--legacy`
sélectionne le moteur historique, gardé inactif ; `--core` reste accepté (sans effet). `DEEPEEL_LEGACY=1` fixe le
défaut historique pour les scripts (un `--core` explicite l'emporte) : la suite de tests historiques l'utilise.
Test : `core_default_engine`. Observation : la bascule ne change que le moteur choisi, pas les nombres de couverture.

## C4 — inférence statique commune (0.356.0)

Le noyau (`infer_static`, `src/explore/core.c`) classe après l'exploration, sur toutes les ISA portées par le noyau, des octets que
l'exécution n'a pas touchés, **sans jamais les compter comme observés** (classes `DP_MAP_INF_*` dans la carte, ligne
`static inference:` dans le rapport, `--no-infer` pour la débrancher) :

- **bourrage** : plage répétée du même octet jamais atteinte (≥ 8 octets pour `00`/`FF`, ≥ 32 sinon) ;
- **trous** : les trous entre sections connues sont étiquetés code / données / bourrage ;
- **frères d'une table copiée** : une copie verbatim dont l'adresse source est un mot d'une table de pointeurs désigne des
  entrées sœurs de même longueur ; les octets des sœurs sont rattachés à la table (refus si l'une est déjà du code).
  Le mot de table est accepté jusqu'à 3 octets avant la copie (l'appariement lecture/écriture peut manquer le premier octet).

Test : `core_infer_siblings` (fixture `fix_z80_siblings.sms`, générée par `build_fixtures.py`). Observation de l'outil, pas
mesure matérielle. Reste de C4 : tables de sauts communes et scan `copies.c`/`report/map.c` unifié.

## C4 — tables de sauts communes (0.357.0)

`infer_static` gagne la passe « tables de sauts » : autour d'une cellule de données lue par l'exécution, les mots consécutifs
(`ptr_width`, boutisme de l'ISA) qui se résolvent, par la cartographie finale de la machine, vers du code exécuté (naturel,
forcé ou fermeture statique) forment une table de répartition, étiquetée `DP_MAP_TABLE` (jamais observée). Bornes : 256 entrées,
au moins 2. Ligne de rapport : `jump tables N (B bytes)`. Test `core_infer_jumptable` (fixture `fix_z80_jumptable.sms`).
Reste de C4 : retrait des scans historiques (`static_scan`/`jump_tables` Sega, `table_scan` NES, S1/S4 MD) au profit du module commun.

## B8 — pages jamais exécutées sur mappeur à fenêtres (0.358.0)

`speculative_gaps_pages` ne scannait que les pages dont une fenêtre CPU avait été journalisée à l'exécution. Une page jamais
exécutée est maintenant scannée à chacune des fenêtres où le mappeur a fait tourner du code (PCE : `$E000` etc.). Un candidat n'est
accepté que s'il se décode proprement (mêmes critères que B8) ; une mauvaise fenêtre ne donne donc rien, et la première fenêtre
qui accepte garde les octets. Reste spéculatif, jamais compté connu. Test `core_spec_deadpage` (`fix_pce_deadpage.pce`) ;
témoin : 0 octet sans le repli, 10 avec.

## B11 — canal de copie matériel dans le noyau (0.359.0)

`DpObservers.on_copy(src, len, canal)` (`dpmachine.h`) : une copie faite par le matériel (le CPU n'a pas lu les octets) enregistre
la source ROM comme donnée copiée (`DP_CORE_DATA|COPIED`, `DP_SRC_COPY`, `copy_bytes`). Premier canal branché : le DMA VDP du Mega
Drive (`md_on_dma_read`), jusque-là invisible au noyau. Test `core_md_dma_copy` (`fix_md_dma.md` : 32 octets distincts, 32 sources
distinctes). Restent à brancher, canal par canal, si une ROM l'exige : HDMA GB, DMC/CHR NES, transferts de bloc HuC6280 (ces
derniers passent par les accès mémoire de l'ISA et sont déjà vus comme lecture/écriture).

## B11 — DMC NES (0.360.0)

Le DMA de l'échantillon DMC (`$4015` bit 4, `$4012`/`$4013` suivis par la machine NES, repli de `$FFFF` à `$8000`) est émis comme copie
matérielle (`on_copy`). `copy_bytes` ne compte plus que les octets nouvellement copiés. Test `core_nes_dmc_copy`
(`fix_nes_dmc.nes` : 17 octets). HDMA GB : justifié technique — le runtime GB est DMG (pas de HDMA, registre CGB) ; l'OAM DMA GB/NES passe
par la boucle CPU.

## C11 — liveness des sections du noyau (0.361.0)

Chaque section du noyau rapporte `live-ram-pages N` : le nombre de pages RAM de 256 octets que ses instructions ont lues sur des
chemins naturels (bitmap par page ROM de 256 octets, `DpCoreResult.live`, attribué à l'instruction courante de la machine).
Granularité de 256 octets sur l'index RAM dense de la machine ; observation de l'outil, pas mesure matérielle. Test
`core_section_live`. Reste de C11 : projection de contexte sur `DpCtxComp` (registres, E/S) et fusion avec `sections.c`.

## B3 — checkpoints des sessions attract/play (0.362.0)

Les sessions attract et play déposent, comme les films, un état vivant toutes les `--tas-ckpt-every` trames de session
(plafond propre `--tas-ckpt-cap`, compteur `session checkpoints continued as free paths`) : chacun continue comme chemin naturel
libre, source `DP_SRC_SESSION`. `--no-tas-ckpt` les coupe aussi. Test `core_session_ckpt`. Reste de B3 : choix par cellule la moins
visitée (Go-Explore), rafales d'entrées et mutations de segments depuis les checkpoints.

## B3 — cellule la moins visitée (0.363.0)

Un checkpoint (film, attract, play) reçoit pour cellule son emplacement de code (`rom_index(pc)+1`) ; le choix du chemin suivant le
note par `(1+gain)/(1+passages)` de cette cellule (moins visitée et productive d'abord), et il n'est plus écarté parce que son pc
est déjà couvert (il reprend du code couvert par construction). Test `core_ckpt_cell`. Reste de B3 : rafales d'entrées aléatoires et
mutations de segments de film depuis les checkpoints.

## B3 — rafales d'entrées depuis les checkpoints (0.364.0)

Chaque checkpoint de session lance deux rafales d'entrées de manette (`--ckpt-burst-frames N`, 60 trames par défaut ; `--no-ckpt-bursts`
les coupe) : un chemin « play » partant de l'état vivant, avec une entrée du catalogue décalée par checkpoint, borné en trames et sans
nouveau checkpoint. L'indicateur de rafale est codé dans `input` (`SESSION_PLAY + 16 + k`), donc il survit au spool. Coût : le temps de
session grimpe d'autant (observé sur `fix_z80_rng.sms`). Test `core_session_ckpt`. Les mutations de segments de film (décalages de
trames) existaient déjà (`TAS_INPUT`).

## C6/E12 — un seul `DpMovie` pour le noyau (0.365.0)

`src/core/dpmovie.[ch]` : `dp_movie_load(plat, chemin, &film, …)` charge un film NES / PCE / Mega Drive (chargeurs de format
inchangés) et le convertit une fois en masques `DpInput` du noyau ; `deepeel.c` n'a plus que trois appels au lieu de trois
conversions recopiées. Les conversions de pad sont identiques bit à bit aux anciennes (313 tests verts, dont les rejeux TAS).
Reste de C6/E12 : les sessions (attract/play) sur l'interface trame ne passent pas encore par ce type, et les chargeurs de format
restent par plateforme (les formats diffèrent réellement : FM2, GMV, BK2, PCE).

## Retrait des moteurs historiques — étape 1 : la carte vivante sur le noyau (0.366.0)

Décision du propriétaire : retrait complet des moteurs historiques, avec un noyau extensible à de nouvelles plateformes. Ordre : réimplémenter,
vérifier, puis supprimer.

- **Références figées** (`tests/golden/`, test `parity_golden`) : les octets que les explorateurs historiques prouvaient sur les fixtures de
  parité (GB `branch`, GB `irq`, NES `nes_branch`) sont gelés (`DP_PARITY_DUMP=<dir> test_audit_parity <build>` les régénère tant que le moteur
  historique existe). Le noyau seul doit couvrir chaque octet gelé : la garantie « aucune perte » survit au retrait. Ce sont des
  observations de l'outil sur des fixtures générées, pas des mesures de matériel.
- **`--mapwin [N]` sur le noyau, pour toutes les plateformes** : `DpCoreConfig.on_live` (ou le défaut de processus
  `dp_core_live_default`) donne à un observateur le `DpCoreResult` en cours de remplissage ; `dp_kmapwin_start` (`src/gui/gui.c`) dessine un
  octet par pixel, une tuile de 16 Kio par banque/fenêtre, d'après `flags`. Il ne connaît aucune plateforme : une nouvelle plateforme obtient
  la fenêtre sans code (test `mapwin_kernel`). Le vidage d'essai `DEEPEEL_MAPWIN_DUMP` reflète désormais la fenêtre.
- Pas encore sur le noyau : la fenêtre interactive `--gui`/`--human` (sessions jouées) et `--watch` sur GB/Sega (écran du film). Elles dépendent
  toujours des moteurs historiques et sont l'étape suivante.
- Nettoyage : rapport accidentel `-` et `mono_crash.*.json` retirés (ignorés désormais).

### 0.367.0 — `--watch` générique du noyau (NES, PCE, MD, GB)

`DpMachine` gagne deux crochets optionnels : `watch(on)` (la machine capture son image, coûteux donc éteint par défaut) et
`render(argb, cap, &w, &h)` (dernière trame complète en ARGB). Le noyau (`DpCoreConfig.watch_every`) les appelle pendant le rejeu non décalé
du film et publie via `dp_watch_frame` : même fenêtre/PPM (`--watch [FPS]`, `--watch-dump FILE`) que les anciens moteurs, sans code par
plateforme dans le noyau. Posés sur NES (160x128), PCE, MD (320x224), GB (160x144, test `watch_kernel_gb`) ; Sega reste à brancher (écran dans
`DpSegaBackend`). Test : `watch_kernel`.

### 0.368.0 — retrait du moteur NES historique

Le noyau est le seul moteur NES (voir `docs/PLAN-COUVERTURE-MAX.fr.md`). `--entry`, `--seed-banks` et `--pad-full` sont portés ;
`--tree`, `--demo`, `--second-pass`, `--bank-dispatch`, `--novelty`, `--evidence`, `--heat` et la file/étagères historiques disparaissent.
Tests CLI NES : `tests/nes_kernel_fixtures.sh`. Les nombres restent des observations de l'outil.

### 0.369.0 — retrait du moteur PCE historique

Le noyau est le seul moteur PCE ; `--entry` est câblé sur le noyau par l'assistant de graines commun. Voir `docs/PLAN-COUVERTURE-MAX.fr.md`.

### 0.370.0 — retrait du moteur MD historique

Le noyau est le seul moteur MD ; `--pad-full`/`--pad-full6` sont communs. Voir `docs/PLAN-COUVERTURE-MAX.fr.md`.

## Retrait du moteur Sega historique (0.371.0)

`deepeel z80 explore <sg|sms|gg|msx>` n'a plus d'autre moteur que le noyau (voir `docs/PLAN-COUVERTURE-MAX.fr.md`, section
« Retrait du moteur Sega historique ») : options propres retirées (`--play-steps`, `--novelty*`, `--lot`, `--spool`, `--tree`,
`--input-*`…), `--mapper`/`--entry`/`--seed-banks` désormais effectifs. `--core` reste accepté sans effet.

### 0.383.0 — noyau : fermeture par l'état concret des registres (toutes ISA)

Chaque pas exécuté à flot non séquentiel amorce une marche statique portant
l'état des registres de la CPU (`DpMachine.get_regs` à l'amorçage, `DpIsa.reg_effect`
fait avancer les constantes instruction par instruction ; ce qui n'est pas modélisé
tue le registre, jamais deviné). Un transfert indirect par registre entièrement connu
(`jp (hl)/(ix)/(iy)` z80, `jp hl` SM83, `jmp/jsr (An)` 68000) est suivi statiquement.
Plafonds comptés, jamais silencieux : le rapport ajoute

```
closure registers (C3): seed walks …, indirect resolved …, indirect unresolved …,
indirect site cap …, seeds refused (site cap …, set full …)
```

`--no-closure-regs` désactive la technique ; `--unbounded` lève les plafonds. Les
nombres sont des observations de l'outil, non des mesures de matériel. Test :
`core_closure_reg_z80` (fixture `fix_z80_regclosure.sms`). Voir
`docs/PLAN-COUVERTURE-MAX.fr.md` ; `sega/closure.c` reste en place tant que le banc
octet à octet n'a pas validé l'exigence « zéro donnée déclarée code ».

### 0.384.0 — noyau : retours par la pile concrète, corrections du transfert Z80/SM83

Quand la marche porte un SP entièrement connu (l'état concret de la machine à l'amorçage), un
`ret` prend sa continuation à l'adresse lue dans la pile de la machine (cap par site, cible hors
vue comptée jamais suivie) ; un `pop rr` avec ce SP prouve la paire popée. Le rapport ajoute
« stack returns … » à la ligne `closure registers (C3)`. Corrections du transfert de constantes :
les dérivations exactes z80 (inc/dec, DJNZ, blocs ED) lisaient la sortie tuée au lieu de
l'entrée ; la fenêtre de `ld rr,nn` manquait l'octet bas ; SM83 stepping le mauvais slot de
paire (inc/dec bc/de, pop af/bc/de/hl). Tests : `core_closure_stackret_z80`, cas dpmachine
z80/sm83. Les nombres restent des observations de l'outil ; `sega/closure.c` reste en place
(banc octet à octet + zéro donnée déclarée code).

### 0.385.0 — noyau : cap d'amorces réglable, déduplication croissante, mode bloc Sega clos

Nouveau knob `--closure-seed-cap N` (états d'amorce registres distincts par site, défaut
inchangé : 4 ; 0 = sans cap ; `--unbounded` le lève). L'ensemble de déduplication des amorces
grandit par rehachage (×2) jusqu'à 1 M entrées au lieu de refuser à 48 K — le dépassement du
plafond reste compté « set full ». Banc d'étalonnage (4 ROMs, caps 4/16/64/256) : relever le
cap jusqu'à la parité Sega n'ajoute aucun octet statique seul sur trois ROMs et +52 sur Aerial
— qui sont des tuiles marquées code (erreurs) : le défaut reste 4 et la propriété de
sous-ensemble est tenue. Le « mode bloc » de `sega/closure.c` est clos en analyse : la seconde
instance BC/DE de Sega n'a aucun mécanisme absent du portage (constantes, pas de blocs ED,
DJNZ, répétitions ldir déjà génériques) ; son `c` connu ne sert que le `port_effect` (reste
ouvert, MSX). L'écart restant Sega→noyau est diagnostiqué comme la qualité des clôtures de
données (`DP_CORE_DATA`) — la suite est l'exigence « zéro donnée déclarée code » du plan.
Détails et nombres : `docs/PLAN-COUVERTURE-MAX.fr.md`, tranche 3.

### 0.386.0 — noyau : l'octet de marche non fiable est provisoire ; vraisemblance à l'entrée ; outil de vérité terrain

Trois points de l'exigence « zéro donnée déclarée code ». **Provisoire** : un octet atteint
seulement par une marche non fiable (chute après CALL, retour par pile concrète) n'est plus
déclaré statique — drapeau séparé, classe `probable-code` de la carte, compteur « provisional
N » au rapport ; il compte comme code une fois confirmé (exécution, marche de confiance, pli
Sega). **Vraisemblance à l'entrée** : une entrée non fiable dont les premiers octets portent la
signature de données de l'ISA (deux `rst $38` consécutifs, deux `ld (bc),a`/`ld (de),a`,
préfixe DD/FD sans IX/IY — via `DpIsa.entry_data_sig`) est refusée et comptée, l'octet reste
à l'inférence ; les gardes classiques de bourrage/pointeurs gardent leur compteur. La règle
générique « huit instructions sans transfert de contrôle » a été essayée puis retirée : le
banc montrait qu'elle refuse de vrai code de feuille en ligne droite (décalages déroulés,
prologues exx). **Vérité terrain** :
`tests/truth_check.py` audite une carte contre un fichier de vérité (erreur = naturel ou
statique sur un octet de données ; forcé/inféré/probable rapportés non prouvés) ;
`fix_z80_truth.sms` + sa vérité générée + `core_closure_truth_z80` l'épinglent. Un octet
provisoire ne bloque plus une racine de confiance (qui le promeut) — la classe d'un octet ne
dépend plus de l'ordre d'arrivée. Détails, banc et la régression re-marches corrigée :
`docs/PLAN-COUVERTURE-MAX.fr.md`.

### 0.388.0 — noyau : le port_effect des OUT est porté (z80, MSX/Sega)

Un OUT vers un port de contrôle mémoire peut masquer la pile RAM et la ROM : la marche
statique jette alors sa pile de retours fantômes (compteur « ghost returns discarded on
memory-control OUT (port_effect) ») et son SP concret. `DpIsa.out_port` reconnaît `out (n),a`,
`out (c),a` et `out (c),0` ; `DpMachine.port_control` porte le savoir plateforme (MSX : tout
port sauf un store connu qui rate $A8 ; GG : $3E ; SMS/SG : pairs sous $40). Sémantique de
`sega/closure.c` (port_effect + unknown_store) : jeter, jamais simuler. Fixture
`fix_msx_portout.msx` + test `core_closure_portout_msx`. Banc 4 ROMs : 0/856/45/23 retours
jetés, zéro octet perdu, sous-ensemble tenu.

### 0.387.0 — noyau : retours par la pile concrète sur 6502 et 68000

`DpIsa.sp_ret` décrit le pull de chaque opcode de retour — largeur, biais de l'adresse
(`rts` 6502 poppe l'adresse moins un) et décalage au-dessus du pointeur (le 6502 pousse en
pré-décrément : le mot de retour vit à S+1..S+2) ; `sp_addr_mask`/`sp_base` séparent la
largeur du registre SP (S 6502 = index 8 bits dans la page $0100, A7 68000 = 32 bits) de la
largeur du mot. `rti`/`rte`/`rtr` non modélisés (aucune continuation par pile, le
continuation fantôme reste) ; HuC6280 non câblé (la page de pile dépend du mapping MPR).
Fixtures `fix_nes_stackret.nes` / `fix_md_stackret.md` + tests
`core_closure_stackret_6502` / `core_closure_stackret_68000` (« stack returns » non nul,
ligne C3 absente sous `--no-closure-regs`). Banc z80 inchangé. Détails :
`docs/PLAN-COUVERTURE-MAX.fr.md`.

### Audit E11 — le contrat d'arrêt/spool `--unbounded` jugé sur disque suffisant

Observations, aucune modification de code (le dépôt reste en 0.388.0). Le contrat jugé sur
ROM réelle (Zelda — Link's Awakening FR, sessions par défaut), le spool (`TMPDIR`) et
l'état (`--state-dir`) sur la partition Windows — disque de capacité suffisante, deux
allers-retours complets : le SIGINT sauve la frontière complète (« frontier: 0 states
resumed, 262131 saved », fichier au octet près : 12 + 262 131 × 25 193, dont 196 595
déversés puis relus du spool, `pending_dropped 0`, rapport produit, sortie 0) ; `--resume`
reprend exactement les 262 131 états, OU-e la couverture au chargement et repart de l'avant
(un quart d'heure : naturels 206 → 4 819, forcés 36 059 → 105 660, 103,9 M pas), le second
SIGINT renomme atomiquement un `frontier.bin` de 14,3 Go (566 113 états), encore sans perte.
L'échec tmpfs d'essai (« failed to save complete kernel frontier », rapport absent) ne se
reproduit pas : la capacité était le seul facteur. L'état GB pèse 25 Ko — l'espace requis
est compt × état ; la frontière de 566 113 états est laissée en place sur la partition,
prête pour `frontier drain`. Chiffres complets :
`docs/PLAN-COUVERTURE-MAX.fr.md`, section « Audit E11 ».

### Comparaison des régimes — non borné vs borné, noyau seul vs closure Sega

Observations, aucune modification de code. Le même arrêt SIGINT propre appliqué à la
comparaison (Ace of Aces SMS, 7,5-10 min non borné ; obs. outil) : le statique Sega
(5 096 positions) est entièrement contenu dans les marques du noyau seul (statique ∪
provisoire, 8 899 positions, sega-only 0) et son surplus de confirmation tombe à +253
octets contre +964 en borné — plus d'exécution réelle, moins d'écart Sega→noyau. Le
régime non borné couvre bien plus de terrain réel que le borné (naturels ×6,6, inconnu
122 500 → ~40 000)… sur SMS. Sur GB il fait l'inverse : `--unbounded` met
`max_path_steps` à 0 et effondre l'accordage « chemins courts, entrées nombreuses »
(85 776 naturels bornés → 4 835 non bornés sur Zelda après 40 min) — lever les plafonds
ne doit pas lever l'accordage ; ouvert au plan. Détails :
`docs/PLAN-COUVERTURE-MAX.fr.md`, section « Comparaison des régimes ».

La campagne en deux phases est validée sur Zelda GB : bornée d'abord (défauts,
`--state-dir` — elle reporte sa frontière entière au budget : 205 612 états), puis
`--resume --unbounded` (un quart d'heure). La phase non bornée, partie d'une base large,
complete au lieu d'écraser : inconnu 35 312 → 24 358 (−31 %), naturels 85 776 → 88 800,
octets de copies 4 616 → 18 964, provisoires confirmés ×6, aucune perte sur les deux
allers-retours. Un octet peut glisser statique→copié sur la carte (précédence) quand la
copie verbatim qui le couvre est découverte — déplacement de présentation, pas une perte.

## 0.389.0

Relecture indépendante du noyau (plan final `docs/PLAN-COUVERTURE-MAX.fr.md`, §2) : chaque
défaut reproduit par fixture avant correctif, suite verte.

- **Campagne en deux phases implémentée** : `--campaign` enchaîne dans un même processus la
  phase bornée (l'accordage largeur-d'abord de la plateforme, borne explicite
  `--max-time`/`--max-total`, défaut 120 s) puis `--resume --unbounded` jusqu'à SIGINT ou
  épuisement ; un rapport par phase (phase 1 sur stderr, phase 2 sur la sortie). La phase 2
  réarme l'élagage par cellules sur les cellules archivées de la phase 1 (« resumed N archived
  cells; cell pruning re-armed ») et les reprises sont visibles (« resumed N exact states »).
  La borne `--max-time` de l'utilisateur lie chaque phase ; sous `--unbounded`, une borne
  explicite reste honorée (elle était silencieusement ignorée), le stop de stagnation reste
  coupé. Décision (canal exact de la campagne) : l'ensemble exact reste une production du
  régime non borné — une phase 1 bornée n'y dépose rien (le hachage y coûterait par pas, cf.
  Gradius 2) ; la phase 2 élague avec cellules + couverture OU-ée + sa propre dédup exacte.
- **`--unbounded` respecte l'accordage plateforme (A8)** : `max_path_steps` n'est plus mis à
  0 — lever les plafonds ne lève plus la forme des chemins (Zelda : 85 776 naturels bornés
  contre 4 835 avec l'écrasement) ; `--max-steps N` re-accorde explicitement. Les plafonds
  levés restent : pas total, fourches par site, cap d'amorces de fermeture, visites, arrêts
  mémoire.
- **Report du fourche saturée (P7, frontière différée)** : à un cap de fourches par site
  atteint (hors époque, avec `--state-dir`), la fourche rejoint la frontière différée
  (`deferred`) au lieu d'être abandonnée — comptée `sat_site`, reprise par `--resume`, jamais
  re-run dans le run courant.
- **Index ROM dans `Pending` (P2/A19)** : l'index ROM de la cible est résolu à la mise en file
  (le choix par nouveauté et le drain comparent les drapeaux au lieu de re-résoudre le pc
  dans le mapping courant du worker) — les sauts d'états couverts sont sûrs sur bancarisé.
- **Époque sérialisée (P5)** : `SpoolHead` porte l'époque de checkpoint — un état spoolé ou
  frontière reprend avec son époque (le cap par époque survit à un aller-retour disque).
- **Tables derrière `jp (ix)`/`jp (iy)` (P4)** : la fermeture suit les tables des dispatch par
  registres d'index (balayage arrière conscient du préfixe DD/FD) ; test
  `core_closure_ixtable_z80` (fixture `fix_z80_ixtable.sms` — la C3 ne résout pas ce cas, seul
  le suivi de table prouve les entrées jamais exécutées). Hygiène : la borne de fenêtres ROM
  des tables de pas 3 vient de `DpMachine.rom_top_win` (P3, pas de perte démontrée côté z80 —
  le pas 3 n'y est pas atteint avec des entrées ciblant la ROM).
- **Lectures forcées hors des cellules (P6)** : les fourches fabriquées ne marquent plus
  `ramread` — la clé sémantique de cellule n'est plus polluée par les chemins forcés.
- **`--seed-banks` PCE (P1)** : l'option était parsée puis ignorée — chaque bloc 16 Kio de
  l'image est semé à la fenêtre `$4000-$7FFF` (`dp_pce_bank16`) ; la fenêtre de semis des
  banques est un paramètre de `seedset_build` (plus de `$8000` codé en dur, la rustine Sega
  disparaît — P16).
- **Plafonds de la fermeture levés sous `--unbounded` (P11)** : profondeur de pile, retours,
  allowance de traversée et table de dédup de la marche passent de 256/4096/8192 à
  4096/65536/65536 (retombée silencieuse sur les petits tableaux si l'allocation échoue).
- **Compteurs de rapport justes (P9)** : la ligne sondes distingue bras et variantes forcées
  (`event probes N arms at M sites: K forced variants`) ; `sat_queue` (jamais incrémenté,
  la file déborde vers le spool) disparaît de la ligne saturation ; boucle morte sur `steps`
  retirée ; le compteur de contextes de sondes est atomique.
- **`--cov` géométrie (P10)** : la règle banque/offset est nommée (`cov_bank_offset`) —
  l'index compact 16 Kio donne la banque partout, l'offset reste intra-banque hors GB ;
  épinglé par `z80_cov_geom`.
- **Sega** : le pointeur thread-local de la closure Sega est réinitialisé à la fusion — un
  second passage noyau dans le même processus (`--campaign`) réutilisait un pointeur libéré.

## 0.391.0

- **P13/A9 terminé : l'acteur de première découverte par octet** — le noyau
  stampe l'acteur (`DP_ACTOR_*`) de la session qui découvre un octet pour la
  première fois (`first_actor`, écrit dans `mark()` au premier couvert, section
  `AOR1` ajoutée à `coverage.bin`, relue par `--resume`) ; le log des premières
  découvertes du PNG (chunk `fi`) ne reconstruit plus l'acteur à 0 : la
  répartition par méthode (« tas / aléatoire / démo / dirigé ») lit le vrai
  mode de jeu de la session découvreuse au lieu de tout créditer au statique.
  Les chemins hors session laissent 0 (la famille reste dans `src_flags`).


Le reste du plan (P14-P15, M1/M4-M7, A1/A2/A5/A10, la chaleur) — chaque point
vérifié en code avant écriture ; tests ciblés verts, épingles déplacées par les
compteurs réarmés (A2) mises au nouveau nombre.

- **M1 (P8) : plus aucune ISA nommée dans le noyau** — les décodes des techniques
  3/4/7 quittent `core.c` pour des hooks `DpIsa` : `ram_load` (la charge directe
  RAM, par ISA), `cmp_imm` (l'opcode de comparaison immédiate jumelée, 8 bits),
  `ram_signature_wide` (le jumelage large du 68000 : `cmpi abs` et
  `cmpi`/`cmp` Dn), `table_proven` (longueur prouvée de la table), 
  `rom_table_follows` (l'accès table indexé) et `table_entry_width` (2 mots
  partout, 4 longs 68000 — la mise à l'échelle B4 ×4). Les cinq ISA (sm83, z80,
  m6502, huc6280, 68000) portent leur propre décode ; le noyau garde la règle
  commune (index ROM, plancher de code, marche d'entrées prouvées).
- **P10 terminé : les offsets `--cov` viennent de la géométrie machine** —
  `DpMachine.bank_window` (GB/Sega/PCE 4000$, NES 8000$) ; banque 0 à 0$,
  espace linéaire (MD, PCE journalisé) aux adresses image. L'épingle
  `z80_cov_geom` porte le nouveau contrat : banque 0 intra-banque, banque
  commutée à sa fenêtre.
- **P13/A9 : chaleur d'exécution par octet** — le noyau compte les hits de
  l'octet tête de chaque instruction exécutée (`DpCoreResult.hits`, un add
  relaxé par pas) ; `--map *.png` les passe comme chaleur jouée (tuile de
  chaleur à côté de chaque banque) et le canal `dpCh` porte le bit 5.
  Écart consigné : les acteurs par octet restent 0 côté noyau (l'acteur d'une
  découverte en replay de session n'est pas propagé dans `first_seen`).
- **A2 : ré-armement par contexte généralisé** — le ré-armement de B1 (site ×
  cellule sémantique) couvre désormais les rejeux d'index, les octets volatils
  (RNG), les signatures apprises et les fourches IRQ : une technique déjà
  dépensée à un site refait une tentative quand la cellule (la RAM que le code
  lit) diffère de toutes celles vues, heuristique de visites 1-2-4-8, cap
  `probe_ctx_cap` de contextes productifs par site toutes techniques confondues
  (saturation comptée). Épingles déplacées : les fourches RNG passent de 4 à 8,
  les signatures de 1 à 2-3 (l'essai réarmé). **Coût maîtrisé (0.390.0)** : la
  clé de cellule est hachée à chaque tentative réarmée ; sur une boucle chaude,
  la cellule (les octets lus, pas leurs valeurs) ne change pas à chaque pas —
  la clé est mémoïsée par worker, directe-mappée par index ROM, invalidée par
  une époque partagée (un nouveau bit de lecture grandit l'ensemble lu), et la
  clé composée déjà insérée court-circuite le verrou. Une clé périmée ne peut
  que supprimer un ré-armement redondant, jamais en ajouter. Les contextes qui
  ne diffèrent que par les *valeurs* RAM ne réarment plus (épingles : sondes
  pad 64→48 / 2048→1536, signatures 3→2 sur les fixtures de save).
- **A1 : graines vivantes généralisées** — les checkpoints vivants amencent
  `cfg->seeds` (reset, vecteurs, entrées utilisateur, rips musicales) et non
  plus les seules entrées du registre plateforme : le redémarrage depuis un
  état de jeu des validations de boot (SRAM, init mapper) devient une amorce.
- **A5 : mémoïsation de l'élagage** — une clé (site, projection C11) dépensée
  l'est pour toujours (l'ensemble partagé ne fait que croître) : la mémo par
  worker (32 Kio) répond avant les verrous et avant le hachage de cellule.
- **A10 : élagage du non-sens PCE/MD** — `cut_pc` : page I/O matérielle HuC6280
  (`pc < 0x2000`), zone non mappée/périphériques/VDP 68000
  (`0x400000-0xE00000`). **B4 ×4** : les tables de longs 68000 mettent à
  l'échelle l'énumération d'index par 4 (`table_entry_width`).
- **P14 : les options mortes sont retirées** — `--play-pool`, `--ctx-live`,
  `--defer-tiers`, `--bank-dispatch`, `--max-paths`, `--second-pass` (plus rien
  ne les consomme depuis le retrait des moteurs) et les champs de structure qui
  les portaient. Rectification de l'audit : `--queue-max` est vivant (branché
  au noyau), `--rtcode` est produit (l'archive RAM du noyau, dorénavant aussi
  sur Sega), `--ram-code` reste accepté sans production (utiliser `--rtcode`).
- **P15/M5 : le catalogue `DpProbe` est retiré** — jamais consommé depuis le
  noyau unique ; les sondes pad (`--pad-full` sur `DpMachine.input_bits`) et
  les hooks de sonde événementielle le remplacent.
- **A6/A7 vérifiés déjà résolus** — les sondes événementielles « run+patch »
  couvrent les lectures matérielles sur toutes les plateformes (GB LY/STAT,
  Sega statut VDP, PCE statut VDC, MD statut VDP, pads) ; l'armement C14 reste
  propre à NES où la lecture-efface l'exige. Le CPU son Z80 du MD voyage dans
  chaque instantané (`MdFull` entier copié, seuls les pointeurs de callbacks
  rebindés au load) — J7 ne se perd pas en `--core` ; épinglé par le nouveau
  `md_milestone` (aller-retour save/load/save déterministe).
- **A8 précisé (contrat)** : sous `--unbounded`, les seuls arrêts restent
  l'épuisement ou SIGINT — une `--max-time` explicite y est à nouveau ignorée
  (le contrat AGENTS.md ; la phase 2 de `--campaign` s'arrête aussi par SIGINT,
  les tests campagne l'envoient). Sous A8, une mini-fixture à boucle s'épuise
  vite en non borné (chaque chemin bute sur la forme plateforme puis la file se
  vide) — arrêt légal, les tests SIGINT donnent un budget de chemin explicite.
- **Tests** : `core_unbounded` épingle le nouveau format de frontière
  (enregistrement 20 octets : l'époque P5) et le nouveau contrat d'arrêt ;
  `core_campaign_*` s'arrêtent par SIGINT ; `md_milestone` enregistré dans
  ctest ; la matrice techniques 3/4/7 × ISA (6502, huc6280, z80, sm83, 68000)
  est verte aux compteurs réarmés.

Les exports `--cov` indiquent désormais le nombre de passages enregistré sur
les débuts d'instructions ; les autres octets couverts gardent le compteur 1,
faute de compteur individuel. Les octets prouvés par la fermeture Sega portent
également la source de couverture `CLOSURE`, y compris lorsqu'ils ont aussi été
atteints par une autre méthode. L'empreinte d'état Game Boy prend en compte
l'ombre de `EI`, qui modifie le traitement de l'interruption suivante ; les
autres limites des empreintes d'état restent à examiner.
Les exports `--romdata` et `--evidence` ne sont pas encore produits par le
noyau commun. Ces options restent acceptées pour les anciens scripts et un
avertissement signale qu'elles sont ignorées ; les compteurs de lectures ROM
nécessaires à `--romdata` restent à implémenter.
Sur Sega, `--rtcode` conserve maintenant le chemin demandé jusqu'à l'écriture
de l'archive des instructions exécutées en RAM.

La file disque transfère les états vers la mémoire dans l'ordre de leur dépôt.
En mode non
borné, un état sur disque est choisi au moins tous les 32 choix tant qu'il en
reste, même si la file mémoire ne se vide pas. Sur Game Boy, `--queue-max`
règle désormais effectivement la taille de cette file avant débordement disque.

## 0.392.0

- **`--cov` exporte le code suspecté (flag 4)** : les octets de la fermeture
  statique (`code-static`), les marches non fiables (`probable-code`) et le
  code inféré (`inferred-code`) partent en lignes `flags 4` — spéculatif,
  jamais comme chaleur. Un consommateur qui les compile acquiert le suspecté
  comme code ; le démontage des trous spéculatifs (jamais connus) reste hors
  export.
- **Inférence des trous résiduels** : deux règles génériques ferment les
  formes que laisse une longue campagne (Zelda US 0.391 : les 11 derniers
  octets inconnus) — un petit trou entre deux tranches de table marquées
  (l'entrée que la détection de période a manquée) reste table, et la queue
  d'un blob de données inférées qui rencontre le remplissage ou une autre
  inférence, sans code classé de part et d'autre, reste données inférées.
  Des inférences, jamais des observations ; comptées à part.
- **`--cov-transfer ROM COV`** : rejouer la couverture d'une autre révision —
  chaque ligne exécutée ou spéculative du `.cov` dont la fenêtre de quatre
  octets est identique à l'octet près entre les deux images devient une
  graine de chemin forcé au même index compact. Rien n'est marqué connu par
  le transfert lui-même : la nouvelle ROM prouve ses octets en les exécutant
  (Zelda FR depuis la campagne US 100 % : 247 382 lignes transférées sur
  376 613, 99,45 % connus en 2 minutes bornées contre un démarrage à froid).
- **Repli du spool disque** : `TMPDIR` cassé ou absent ne piège plus la
  frontière en RAM — l'overflow essaie `TMPDIR`, puis `/tmp`, puis le
  répertoire d'état, et ne reste en RAM que si tout échoue (message explicite).
  Épinglé par `core_spool_fallback` (Zelda US : 422 k états, ~9 Go retenus
  pour un `TMPDIR` inexistant). La campagne Kirby du 17 novembre (noyau renforcé : fourches
  CALL/RET conditionnelles, écritures mapper) couvre désormais naturellement
  les boucles d'attente PPU qu'un repli interpréteur payait par ligne de
  balayage (0x20E3/0x20E5 : 3 M de pas sur 600 trames).

## 0.393.0

- **Un nom par classe, partout** : la légende du `--map` PNG (table FR) et les
  clés du `--summary` JSON n'avaient que 14 entrées pour 18 classes — les
  classes typées (musique, échantillon, palette, graphique) s'affichaient
  « (null) » dans la légende et fusionnaient en une clé `"(null)"` dans le
  JSON. Les deux tables couvrent les 18 classes.
- **État fidèle : la reprise réexporte la carte exacte** — `coverage.bin`
  embarque désormais la chaleur (`hits`, la trace d'exécution par octet du
  PNG), les classes inférées, les marches probables (`prov`) et les
  destinations typées (`dest`) en sections taguées (`HIT1`, `INF1`, `PRV1`,
  `DST1`) ; `--resume` les recharge et les fusionne après l'inférence fraîche
  (un rapport repris ne sait jamais moins). Avant : une reprise ne
  reconstituait ni `prov` ni la chaleur — la réexport d'une campagne finie
  perdait des octets (Zelda US 100 % : 23 octets revenus inconnus) et le PNG
  sortait froid.
- **`--cov-hits COV`** : charger les compteurs de passages d'un fichier de
  couverture v1 comme chaleur de départ (le maximum gagne) — la carte d'une
  campagne résumée retrouve son chaud/froid sans réexploration.
- `maprender` : un chiffre de classe hors bornes dans une carte `map v1`
  devient `unknown` au lieu de corrompre les plages.
- **Inférence de continuité alignée sur le niveau rapport** : un trou de
  données (jusqu'à 1024 octets) borné par une inférence — queue de blob
  inféré, borne table|padding ou table|table — sans code *observé* adjacent
  reste données inférées, la même forme que la règle
  `donnée↔donnée ≤1024` du niveau rapport (Zelda US : les 19 derniers
  octets ; Zelda FR : 4 plages de 79-140 octets entre tranches de table).
  Le trou ≤16 entre deux tranches de table reste table. Des inférences,
  jamais des observations.
- **Zelda US et FR à 100,0 %** : la recette générique — passes bornées avec
  `--cov-transfer` (auto-référencé pour la US, US→FR pour la FR : 302 719
  lignes transférées sur 442 162), `--cov-hits` pour la chaleur, reprise des
  produits (`coverage.bin`) entre passes, et l'inférence ci-dessus pour les
  derniers octets. Les deux cartes PNG sortent avec les apports par méthode
  (dpMt), la chaleur de jeu (dpCh) et les 18 classes légendées.

## 0.395.0

- **`--cov-transfer` et `--cov-hits` mutualisés dans le noyau** : options du
  parseur commun — elles marchent sur toutes les routes de plateforme
  (`explore` GB, `z80 explore` Sega/MSX, `md`, `nes`, `pce`), plus de code
  propre à la GB. Le transfert met en file des graines de chemin forcé au pc
  de chaque ligne identique à l'octet près, la banque montrée par la vue de la
  machine quand elle existe ; rien n'est marqué connu par le transfert.
- **Banc SMS : Castle of Illusion (256 Ko) à 100,0 %** — 0 octet inconnu,
  recette générique sans film TAS et sans code spécifique à la plateforme :
  passes bornées (60 M puis 300 M de pas), sessions de jeu à époques de pad
  élargies (`--sessions 64 --play-sessions 8` — 4 424 trames jouées), reprise
  des produits entre passes, inférence de continuité. 108 534 octets naturels,
  75 163 forcés, 30 720 lectures de données observées, le reste inférences
  étiquetées ; apports : fourche 58,3 %, statique+inféré 24,6 %, démo 0,3 %.
- **`tools/deepeel2m0boy.py`** : le pont vers m0boy (`m0recomp --target pc`
  sur les systèmes z80) — la couverture deepeel devient le profil du
  générateur (locs `banque<<16|pc`, têtes d'instruction exécutées, graines
  d'entrée par hits). Les bancs Castle/Sonic (SMS) et Ristar (GG) sortent
  100 % → natif ; sur GG l'itération de retour du harnais hôte est
  obligatoire (la couverture enregistre par banque, pas par fenêtre
  4000-7FFF / 8000-BFFF — le profil du harnais porte les vrais pc et le
  feedback d'entrées les répare ; Ristar : 306 k → 617 pas interprétés).

## 0.396.0

- **Rampes de remplissage non marquées comme code** : une instruction d'un
  octet `$FF` (rst $38 sur z80/sm83) ou `$00` dans une série d'au moins 16
  `$FF` ou 33 `$00` identiques en ROM n'est plus marquée exécutée quand le
  chemin y arrive depuis l'octet de rampe précédent, en glissant ou par le
  retour d'un rst $38 dans l'octet suivant. Le chemin continue (le code au
  bout de la série peut être une vraie entrée) ; le compte apparaît dans la
  ligne « padding ramps executed but not marked as code ». L'octet sur
  lequel tombe un saut, un appel ou la réinitialisation reste du code (le
  `nop` de $0100 avant son `jp`, une cible d'appel `nop; ret`). Les films
  TAS et `--no-nonsense` gardent l'ancien marquage. Fixture
  `fix_z80_ramp.sms`, test `core_padding_ramp`.
- **Compteurs de coupes corrigés** : `nonsense_pc`, `nonsense_sp` et
  `pad_cuts` n'étaient pas fusionnés entre workers ; la ligne « nonsense
  cuts » sous-comptait.
- **`tools/deepeel2m0boy.py --rom`** : avec l'image ROM, le pont retire du
  profil m0boy les têtes d'instruction situées dans ces mêmes rampes
  (couvertures produites avant 0.396.0). Sur Ristar GG, 24 150 instructions
  sont retirées, et les entrées de dispatch du code généré passent de
  59 899 à 39 014.

## 0.397.0

- **Entrée sans argument : `deepeel ROM`.** Le système est détecté par l'extension
  puis l'en-tête (GB/GBC, NES, PCE, MD, SMS, GG, SG-1000, MSX) ; les sorties vont dans
  `<nom>.deepeel/` (`--out DIR`), une analyse déjà présente dans `state/` est reprise
  automatiquement, le nombre de workers suit les cœurs et la RAM libres, et le run n'a
  plus de mur de pas (arrêt : épuisement, SIGINT, ou 900 s sans nouvel octet de ROM).
  Les options explicites données après la ROM prennent le pas. Les sous-commandes
  historiques (`md explore`, `pce explore`, etc.) sont inchangées.
- **File d'états bornée par la RAM** (`queue_auto`, toutes plateformes) : la file garde
  au plus 40 % de la RAM disponible au lancement (`MemAvailable`, abaissée à la marge
  restante sous la limite cgroup), divisée par la taille d'un état (MD ≈ 205 Kio, PCE ≈
  80 Kio) ; le surplus passe sur le disque. Avant, `queue_max` valait 65 536 états
  quelle que soit leur taille : Sonic MD pouvait dépasser 13 Go. Un `--queue-max`
  explicite désactive ce calcul.
- **`--queue-max` sur `md`** : l'option était ignorée sans message par `md explore`.
  Elle est maintenant lue par l'analyseur d'options commun du noyau.
- Constat de mesure : sur ces fixtures et ROMs, les chiffres sont des observations de
  l'outil, pas des mesures de matériel.

## 0.398.0

- deepeel s'expose en bibliothèque : `libdeepeel.a` (cible `deepeel_lib`), `include/deepeel.h`
  (`int deepeel_main(int argc, char **argv)`, une fois par processus ou dans un fils). L'exécutable
  `deepeel` n'est plus qu'un `main` de deux lignes. Les tests ne sont construits que hors intégration.
- m0boy (`gbrecomp` renommé `m0recomp`, devenu générique) s'expose de même (`libm0recomp`,
  `m0recomp_main`) ; `m0boy ROM` embarque les deux bibliothèques : un seul exécutable.

## 0.397.1

- `deepeel ROM` écrit aussi `<nom>.rtcode` pour la Game Boy (archive lue par m0boy).
- Le `--queue-max` explicite est respecté sur z80 (SMS/GG/SG/MSX) : l'analyseur Sega
  écrasait la valeur lue par le noyau.
- m0boy (`../m0boy/m0boy ROM [cible]`) appelle `deepeel ROM` quand aucune couverture
  n'existe à côté de la ROM.

## Balayages de la ROM (checksum) — 0.400.0

Une suite de lectures séquentielles d'au moins 4096 octets, sans écriture (ou presque), est un balayage : checksum
ou hachage de la ROM, pas une lecture de table. Ses octets ne sont plus « donnée lue » : ils restent inconnus (champ
`swept_only` du résumé JSON) et ne bloquent plus la fermeture statique. Un octet lu aussi par un accès ordinaire
reste « donnée lue ». Observation de l'outil, pas une mesure de matériel. Test : `core_checksum_sweep`.

## 0.403.0 — tables de code à base en registre (68000)

`DpCodeTable` gagne `base_reg`/`disp` : un `jmp/jsr (d8,An,Xn)` ou un `movea.l (d8,An,Xn),Am` suivi de `jsr/jmp (Am)`
(routine de dispatch partagée dont l'appelant fournit la table par `lea`) est résolu par la valeur concrète du registre
(CPU au pas exécuté) ou par les constantes prouvées d'une marche de fermeture. Seules les tables en ROM comptent ; un
registre non entièrement connu ne produit rien (jamais deviné). Le crochet `DpIsa.code_table` reste générique : toute
ISA peut renvoyer `base_reg` (index de `DpRegState`) avec un `stride`/`rel` de son choix. Le chargement `movea.l` n'est
une table de code que si l'instruction suivante appelle le registre chargé.

## 0.404.0 — idiomes de dispatch lus à la table (68000, relevés dans SoR.asm)

`DpIsa.code_table` se déclenche à la lecture de la table et regarde jusqu'à 4 instructions de colle
(`movea.l Dn,Am`, `ext.l`, `adda.l/w`, `lea`) avant le `jmp/jsr` : adresses 16 bits (`move.w T,d0 ; movea.l d0,a1 ;
jmp (a1)`), adresses 32 bits (`move.l T(pc,d0.w),d0 ; movea.l d0,a0 ; jsr (a0)`, la boucle de jeu), décalages relatifs
à un registre (`adda.w (a1,d0.w),a1 ; jmp (a1)`, `ext.l ; adda.l d0,a1`). Un `movea.l` non suivi d'un appel reste une
table de données. Test : `m68k_code_table`.

## 0.405.0 — attract : 10 minutes de jeu minimum, puis stagnation

Le défaut précédent (6 000 images) ne faisait que 100 s de jeu à 60 Hz (la doc disait à tort 10 min). La session
attract tient désormais au moins `--attract-min` images (36 000 = 10 min de jeu, défaut) ; ensuite elle s'arrête quand
`--attract-stall` images (3 600) passent sans nouvel octet ROM couvert, ou au plafond `--attract-frames` (216 000).

## 0.406.0 — forks de dispatch, constantes de `lea d16(pc)`, tables sur chemins forcés

- **Forks de dispatch** : chaque cible d'une table de code exécutée (`code_table`) pas encore couverte devient un chemin forcé, une fois par (table, cible), jamais depuis un chemin forcé ; compteur `dispatch forks` dans le rapport, `--no-dispatch-forks` pour les couper.
- **`lea d16(pc),An`** est suivi comme constante prouvée (`isa_reg_effect` 68000) : `lea table(pc),a1 ; jmp helper` résout la table lue par l'aide partagée (`sub_B186` de Streets of Rage).
- La fermeture des tables de code tourne aussi sur les chemins forcés (leurs registres sont concrets) ; les forks restent réservés aux chemins naturels.
- Mesure (observation de l'outil, SoR, 10 min, référence IDA) : code manquant 38,0 % → 22,2 %, code prouvé 26 284 octets ; 729 octets marqués code sont des données de la référence (≈ 1 %).
- Outil : `tools/cov_compare.py ref.cov ours.cov` (plus gros trous de code).

## 0.407.0 — tables d'états d'objets (`move.w T(pc,Xn),Dn ; jmp T(pc,Xn)`)

- L'idiome 68000 de Sonic 1 (`move.w Idx(pc,d0.w),d1 ; jmp Idx(pc,d1.w)`) n'était reconnu que si les deux déplacements `d8` étaient égaux ; or les deux instructions sont à des adresses différentes. La comparaison porte désormais sur la **base effective** (test `obj state table`).
- Mesure (observation de l'outil, Sonic 1 REV00, 10 min, film 1843S, référence s1disasm) : code exécuté ou prouvé 75,5 % → 89,5 % (exécuté 51,3 %, prouvé sans exécution 34 254 octets).

## 0.408.0 — tables à slots de branchements (`jmp d8(pc,Xn)` + `bra.w`)

- Un `jmp d8(pc,Xn)` dont la base porte une suite de `bra.w` / `bra.s` / `jmp` (idiome de Ristar : `jmp 2(pc,d0.w)` puis `bra.w` de 4 octets) n'est plus lu comme une table d'offsets : chaque **slot est une racine de code** (`DpCodeTable.slots`, test `bra slots`). Les slots s'arrêtent au premier opcode de classe différente.
- Mesure (observation de l'outil, Ristar USA/Europe, 10 min sans film, référence `.idb` IDA, 316 638 octets de code) : exécuté ou prouvé 36,8 % → 42,7 %.

## 0.432.0 — rejeu GB ×17 plus rapide, `tools/gb_sync_check.py`

- **Vitesse** : en rejeu pur (`--replay-only`, `--watch`), le noyau prenait encore, à chaque instruction, un
  instantané complet de l'état (fenêtre du solveur avant un conditionnel) et les instantanés des forks d'IRQ.
  Inutiles sur le chemin du film, ils sont désormais sautés (même garde `watch_lean` que les autres forks).
  Pokémon Crystal CGB (mrwint) : 43 → ~730 trames/s (observation de l'outil, un worker, sans fenêtre).
- **Vérification d'état complète** : `python3 tools/gb_sync_check.py --deepeel BIN --lib libgambatte.so
  [--bizhawk-23] --rom R --bios B --movie M.bk2 --frames N --work DIR` produit les deux flux DSY1 (m0boy via
  `explore --dsy`, Gambatte via `deepeel desync gambatte-reference`) et compare à chaque trame regs, WRAM (banques), VRAM, OAM,
  HRAM, SRAM, IE. Il rapporte, par bloc, la première trame divergente après le boot, le nombre de trames
  divergentes, les octets avec leur adresse (`$FF8B`, `bank3:$C0CA`…) et les registres de la trame précédente. Les
  octets que ni l'un ni l'autre cœur n'a écrits (motif d'allumage différent) sont ignorés. `--digest` (CRC-32 par banque,
  `DEEPEEL_DSY_DIGEST=1`) permet de balayer des centaines de milliers de trames ; `--from-frame N`
  (`DEEPEEL_DSY_FROM`) écrit une fenêtre détaillée autour d'une divergence ; `DEEPEEL_DSY_FRAMES=N` borne le natif.
- **Mesure** (Crystal mrwint, 100 000 trames, BizHawk 2.3) : aucune divergence persistante ; écarts transitoires
  seulement (PC de fin de trame décalé dans 1,7 % des trames, 1 à 57 trames par bloc pour WRAM/HRAM/VRAM).
  Observation de l'outil, pas une mesure de matériel.

## Synchro Crystal (TAS BizHawk 2.3.2) : état et méthode

- Métadonnées du film : API TASVideos obligatoire (`deepeel tasdb emu`, `tools/tasmeta.py`). Crystal = BizHawk 2.3.2 (Gambatte 2.3.2) ; `tools/gb_sync_check.py --bizhawk-232`, `GB_REF_ABI23=2`.
- Modèle de trame Gambatte 2.3.2 (vérifié sur les sources) : les événements sont traités à la première frontière d'instruction dont cc ≥ date de l'événement ; budget de trame = cc de la frontière + 70224 (sans arrondi) ; extinction LCD : `blit = cc_écriture + 456*4`.
- RTC : cycles Gambatte 2.3.2, `DEEPEEL_TAS_RTCOFF` posé par `gb_sync_check`.
- Après le correctif IRQ (IF effacé avant les événements dus au cycle du vecteur, Gambatte) : 14000 trames, une seule trame diverge (wram0 à 11840, 1 octet) ; le combat ne diverge plus.
- Le profil CGB 2.3.2 mémorise le déclenchement de la fenêtre du PPU et peut rendre la main à la fin d'une trame pendant un `HALT`. Au réveil, le PC empilé tient compte des IRQ apparues pendant la lecture de l'opcode. Les changements d'échéance de la trame invalident le cache des événements du PPU, y compris lors du premier affichage blanc après l'extinction du LCD.
- Le calcul de TIMA conserve le bon nombre de ticks au débordement du compteur CPU. TIMA et la RTC ignorent les reculs temporaires du compteur pendant la synchronisation des périphériques. Le profil CGB 2.3.2 reproduit aussi l'avance de phase de TIMA quand une écriture dans TAC ou DIV arrête l'ancienne horloge du timer. Ce tick décale une IRQ après le reset logiciel de Crystal vers la trame 455 200.
- Sur le film Crystal de la publication TASVideos 4015, les 31 000 premières trames donnent des digests identiques pour les registres, les banques WRAM et VRAM, l'OAM, la HRAM, la SRAM et IE après exclusion du bruit de démarrage. Le rejeu franchit également l'ancien blocage à 95 983 et la désynchronisation durable à 183 706.
- Sur les 604 876 trames du film, le correctif TAC élimine le décalage durable qui commençait à 455 706. Le dernier écart transitoire est à 505 349. Les digests des 99 527 trames suivantes concordent selon les filtres de `gb_sync_check.py`.

## 0.434.0 — campagne autonome : `deepeel ROM [DISQUE_DEBORDEMENT]`

Sans autre argument qu'un éventuel chemin de débordement (par ex. le disque Windows), l'exécutable
gère seul la recherche de couverture (`src/explore/auto.c`, superviseur ; les enfants sont des
`deepeel explore ...` lancés par `fork`/`exec` de l'exécutable lui-même, aucun script).

1. **Films** : `tasdb sync` si la base est vide, puis `tasdb find ROM --fetch` (API TASVideos, seule
   source). Seuls les films de **la même version de ROM** sont rejoués (un film d'une autre version
   désynchronise et gonfle la mémoire). Rejeu en parallèle, **les plus longs d'abord**.
2. **Stagnation** : `--tas-stall N` arrête un rejeu quand aucun octet de ROM nouveau n'est apparu depuis
   N trames (défaut du superviseur : 36000 = 10 min de jeu réel) ; message `TAS-STAGNATION`, rapport
   `--tas-report`, et `<sortie>/movies.txt` liste chaque film : `ok`, `stagnation` (désynchronisé ou
   incompatible) ou `failed`. Seule la stagnation arrête une recherche (pas de limite de temps ni de pas).
3. **Snapshots** : `--snap-every 600 --snap-dir D` écrit l'état machine toutes les 600 trames
   (`sN.state`, écriture atomique), repris avec `--from-state`.
4. **Exploration depuis chaque snapshot** : `--from-state S --random 10` (dix parcours à pad aléatoire,
   chacun arrêté par `--random-stall`, défaut 36000 trames sans octet nouveau) et fourches des deux côtés
   de chaque conditionnel, dans l'ordre grossier→fin (bisection des snapshots de chaque film).
   Arrêt global : une vague de explorations (2×workers, au moins 8) sans aucun octet nouveau.
5. **Ressources** : workers = cœurs − 2 ; un enfant démarré à la fois (montée en charge de 8 s) et
   seulement si `MemAvailable` couvre réserve (1/8 de la RAM, ≥ 1,5 Gio) + pic observé + marge restante des
   enfants en cours ; **jamais de swap** : si la RAM tombe sous la moitié de la réserve ou si le swap
   croît de plus de 128 Mio, le dernier enfant est arrêté (SIGINT) et remis en file. File de chaque enfant
   bornée (`--queue-max`), le reste va au spool disque de son répertoire d'état. Disque : les données
   lourdes vont en local tant que ≥ 8 Gio libres, sinon sur le chemin de débordement ; sous 1 Gio libre,
   arrêt propre.
6. **Sortie** : `<ROM>.deepeel/<ROM>.map.png` (union des couvertures de tous les enfants, réécrite toutes
   les 2 min et à la fin), `coverage.bin` fusionné, `movies.txt`, journal de supervision sur stderr
   (couverture, workers, RAM, swap, disque).
7. `--live-flags FILE` (noyau) : le noyau réécrit à chaque tick de progrès ses octets de couverture
   (format `coverage.bin`) pour le superviseur ; `--random N`, `--random-frames`, `--random-stall`,
   `--from-state`, `--snap-*`, `--tas-stall`, `--tas-report` sont de nouvelles options de `explore`.

Limites connues : la couverture des enfants n'est pas pré-semée avec l'union (chaque enfant redécouvre ce
qui est connu, la stagnation globale compense) ; Pokémon Crystal et les autres jeux CGB demandent
l'exécutable CGB (`build-cgb/deepeel`).

## Plan campagne (amendé 2026-11-25)

Réglages : tout vit dans `src/explore/campaign.h` (trames entre snapshots, stagnation film/aléatoire/attract, nombre de
parcours aléatoires par snapshot, plafonds RAM/disque, périodes d'affichage). Défauts concrets : aléatoire depuis un
snapshot = 7200 trames max (2 min de jeu) et arrêt après 3600 trames sans octet nouveau (1 min) ; film : stagnation
36000 trames (10 min de jeu) ; attract : 216000 max, 36000 min, 3600 de stagnation.

À livrer, dans l'ordre :
1. Attract depuis la mise sous tension et depuis l'état final de chaque film (paramètres `CAMP_ATTRACT_*`, `CAMP_POST_ATTRACT_*`).
2. Validation multi-plateformes : chaque ROM de test a un TAS résolu par l'API, le rejeu va à son terme (fin du film ou
   stagnation haute, journalisée) ; un jeu sans TAS atteint une couverture élevée par attract + aléatoire seuls.
3. Mode de jeu humain : jouer depuis le début ou depuis un snapshot, la trace d'entrées alimente la recherche.
4. Fenêtre « live » par défaut : une tuile par vue (couverture = carrés de `CAMP_BLOCK_BYTES` octets avec % et temps total ;
   un rejeu TAS = une tuile sans son ni limite de trames ; un jeu humain = une tuile). Taille d'une tuile = écran maximal de la machine
   source (zoom x2 ou /2) + bandeau d'infos ; la fenêtre s'adapte au nombre de tuiles. Rafraîchissement réduit.
5. Factorisation : aucun code propre à une machine hors `DpPlatform` / `DpMachine`.

### Campagne : chiffres de couverture (2026-11-25)

La campagne affiche trois taux de la ROM, calculés sur l'union de tous les enfants :

- **known** = 100 % − inconnu : tout octet classé, suspects compris (analyse statique, marches « probables », inférences de
  bourrage, tables et trous) ;
- **without suspect** : octets observés pendant l'exécution (code naturel ou forcé, données lues, copiées, compressées) ;
- **code** : octets exécutés seuls (l'ancien chiffre unique « coverage »).

Les inférences ne remontent qu'à la fin de chaque enfant : « known » progresse par paliers. Dans la carte, l'orange marque les
carrés suspects seulement. L'attract est lancé depuis l'allumage (`CAMP_ATTRACT_*`) et depuis la dernière sauvegarde de chaque
film (`CAMP_POST_ATTRACT_*`).


## Campagne : synchro des films, couverture et fenêtre (2026-11-25)

- **BIOS CGB** : un film Gambatte CGB démarre dans le boot ROM qu'il nomme (SHA-1 `GBC_Firmware_World`). L'exécutable
  le cherche seul, par empreinte, parmi les fichiers de 2 304 octets : dossier de la ROM, dossier du film,
  `~/.config/deepeel`, `~/.local/share/deepeel`, `roms/` du dépôt m0boy. `DEEPEEL_TAS_CGB_BIOS` reste prioritaire.
  Introuvable : le film est refusé (il désynchroniserait par construction).
- **RTC BizHawk 2.3.2** : quand l'API TASVideos nomme cette version, la campagne passe elle-même le
  `RTCDivisorOffset` du film au rejeu.
- Un film dont l'API ne nomme pas l'émulateur est écarté ; deux fiches aux mêmes entrées ne sont rejouées qu'une fois.
- Observations de l'outil sur Zelda DX V1.0 : les films BizHawk 2.3 atteignent la fin du jeu. Les films VBA-rr de
  cette ROM essayés (599M, 2628M) désynchronisent et sont signalés comme tels sur leur PNG.
- Les chemins contenant une apostrophe sont désormais correctement transmis aux commandes internes.
- **VBA-rr désactivé** pour l'instant ; la liste des émulateurs source et révisions suivis est dans
  [EMULATEURS.fr.md](EMULATEURS.fr.md). `movies.txt` donne désormais l'émulateur de chaque film.
- **Mémoire** : la réserve d'états différés d'un enfant est plafonnée en octets (192 Mio), le surplus va sur disque ;
  les explorations CGB ne dépassent plus le plafond de 1 Gio.

## 0.435.0 — campagne : observation, passes et chiffres

Les passes, dans l'ordre :

1. **Films TAS** (les plus longs d'abord) et **attract depuis l'allumage** (sans touche : 10 min de jeu au moins,
   arrêt après 1 min sans nouveauté, 1 h au plus). Chaque film pose un snapshot toutes les 5 s de jeu.
2. **Fin de film** : l'état final tourne sans touche, 3 min au moins, arrêt après 1 min sans nouveauté.
3. **Aléatoire** : dès qu'un film est terminé, ses snapshots sont rejoués avec des touches aléatoires, quatre à la
   fois par film : 12 runs par snapshot (6 sans jamais appuyer sur Start ni Select,
   2 sans Start, 4 avec toutes les touches),
   1 min de jeu au moins, arrêt après 10 s sans nouveauté. Des runs partent
   aussi de l'allumage. L'ordre des snapshots couvre le film du grossier au fin.
4. **Fourches** (les deux issues de chaque conditionnel) depuis l'allumage et depuis chaque snapshot, amorcées avec
   la couverture déjà réunie. Tant qu'un film tourne, elles n'occupent qu'un quart des workers.
5. **Analyse statique finale**, une seule fois, sur la couverture réunie (aussi à l'arrêt par Ctrl-C).

Les passes 1 à 3 sont des **observations** (`--observe`) : aucune fourche, aucun état déversé sur disque, seul ce qui
s'exécute est enregistré. Options associées : `--random N`, `--random-first K`, `--random-min TRAMES`,
`--random-stall TRAMES`, `--random-no-start N`, `--random-no-select N`, `--random-hold N`. Les réglages sont dans `src/explore/campaign.h`.

`--freeze ADRESSE=OCTETS` (hexadécimal, répétable, toutes plateformes ayant `poke`) réécrit ces octets à chaque trame des
sessions d'attract et aléatoires, par exemple pour figer des points de vie et atteindre la suite d'un jeu. La couverture
obtenue ainsi vient d'un jeu **modifié** : la garder dans des fichiers séparés et le signaler (ou ajouter
`--fabricated-forced` selon l'usage).

**Chiffres** (depuis 0.439.1, « known without suspects » = observé + statique prouvé + autres versions ; les suspects,
forcé compris, n'y sont plus ; auparavant « known » les additionnait et pouvait afficher 100 %). La reprise d'une
campagne conserve aussi la classe « autres versions », et `DEEPEEL_TASDB` vaut pour les films de la campagne :

- *observed code / data* : exécuté, lu, copié ou décompressé pendant l'exécution ;
- *proven static code* (bleu clair) : atteint par des sauts directs depuis du code exécuté ;
- *suspect* (orange) : code probable, données inférées ou tables, et remplissage (*padding*). Ce suspect n'apparaît
  qu'à la passe 5.

**Fenêtre live** : un film en cours (ou l'attract) occupe un écran entier avec sa trame, sa vitesse et l'émulateur
d'origine ; film terminé, sa tuile montre ses quatre runs aléatoires en quarts d'écran (snapshot, run, vitesse). La
tuile attract disparaît quand l'attract se termine. La tuile principale donne une ligne par passe.

**Machine** : les enfants tournent en priorité basse ; sous pression disque (`/proc/pressure/io`) les fourches sont
suspendues une à une puis reprises ; sous manque de mémoire le dernier enfant lancé est tué puis relancé plus tard.
Dès qu'un enfant se termine, sa couverture est réunie dans `<sortie>/coverage.bin` et ses fichiers d'état sont
supprimés. Les états déversés sont compressés (différence XOR avec un état de référence).

**0.438.2 — le forcé n'est plus compté comme observé.** Jusque-là *observed code* additionnait le naturel et le forcé :
les taux de code publiés avant cette version sont très surévalués. *observed* ne compte plus que l'exécution et les
lectures naturelles ; l'exécution des fourches forcées forme la classe *suspect: forced* (comprise dans « known »). Un
chemin issu d'un état fabriqué (`--fabricated-forced` : banque forcée, interruption injectée…) est traité en forcé de
bout en bout (lectures et analyse statique comprises). Les enfants d'observation reçoivent une graine sans le forcé.

## 0.436.1 — campagne : films, fenêtre live

- **Films** : un film ne se rejoue que sur sa propre ROM (la version que l'API TASVideos lui attribue) et avec un
  émulateur compatible. S'il vise une autre version (autre région ou révision), la campagne cherche la ROM de ce
  SHA1 **dans le dossier de la ROM donnée** et le rejoue dessus ; absente, le film est écarté et le SHA1 attendu est
  nommé dans le journal. Restent écartés les films VBA-rr (désactivés) et les doublons.
- **Transposition** (0.437.0) : la couverture observée sur l'autre version est reportée sur la nôtre par contenu
  (suites identiques de 24 octets et plus ; mêmes instructions avec adresses 16 bits masquées, à partir de code
  exécuté ; tuiles de 16 octets lues comme données). Elle forme une classe à part (« from other versions », violet :
  code, turquoise : données), jamais confondue avec ce qui a été observé sur notre ROM, et ne sert pas de graine aux
  explorations. `coverage.bin` la porte dans la section `XPO1` ; la couverture brute de l'autre version est dans
  `versions/<film>.cov`.
- **Tuiles aléatoires** : un groupe reçoit ses 4 quarts avant que le suivant commence.
- **Appuis longs** (0.438.0, `--random-hold N`) : un appui sur 32 est maintenu 0,5 à 4 s, les autres durent
  8 trames (les appuis longs font environ un tiers à la moitié du temps).
- **Notation des snapshots** (0.438.0) : un snapshot vaut ce que le film a découvert autour de lui ; les mieux notés
  passent d'abord. Une passe aléatoire qui trouve au moins 32 octets neufs est rejouée avec d'autres graines et une
  durée minimale plus longue (jusqu'à 5 passes). `snapshots.tsv` consigne score et découvertes par passe.
- **Mémoire** (0.438.0) : un quart de la RAM (3 Gio au moins) reste à la machine ; sous la moitié de cette réserve,
  l'enfant le plus récent est tué puis remis en file.
- **Code observé** (0.438.1, `--fabricated-forced`) : ce qui s'exécute dans un état fabriqué par l'explorateur
  (banque forcée, interruption ou événement injecté, valeur résolue) est compté forcé, plus naturel : les banques
  graphiques exécutées par ces fourches gonflaient le code observé. Les runs d'observation ne sauvegardent plus
  d'états pour des fourches de banque qu'ils jetaient.
- **Autre version** : ses snapshots reçoivent aussi les runs aléatoires, sur sa ROM, transposés comme son film
  (pas de fourches).
- **Fenêtre live** : la carte, banques serrées, prend exactement sa largeur ; les tuiles s'ajoutent à sa droite, une
  par une : en haut, puis juste dessous, puis la colonne suivante. Une nouvelle paire de rangées ne commence qu'au bord
  de l'écran. La fenêtre est redimensionnée sur place, sans être fermée.


**0.438.3** — Les enfants de la campagne tournent en priorité basse (nice 19, classes CPU et disque « idle » sous Linux) : la machine reste réactive. Chaque run `--random` écrit dans le log de l'enfant ses trames, les octets de code et de données nouveaux et la trame de la dernière découverte de chacun.

**0.439.0** — Campagne autonome :
- *Shot de shot* : un run aléatoire qui trouve au moins 32 octets neufs sauve l'état de la machine (au plus un toutes les 5 s de jeu) ; des runs aléatoires et une fourche repartent de ces états, sans limite de profondeur autre que les découvertes.
- Les 12 runs d'une passe sont faits en deux moitiés de 6 : toutes les premières moitiés passent avant les secondes. Parmi les snapshots d'un film, un sur quatre est joué d'abord. Rien n'est élagué.
- Répartition par passe : 3 runs sans Start ni Select, 3 sans Start, 6 avec toutes les touches. La stagnation d'un run compte les données neuves comme le code.
- La mémoire d'échange qui grossit ne tue un enfant que si la RAM disponible est sous la réserve.
- Une campagne relancée dans le même répertoire reprend la couverture déjà obtenue (les tâches sont rejouées).
- Build guidé par profil, pour la machine locale (environ 20 % de temps en moins sur les runs mesurés) : `cmake -DROM=<rom> -P cmake/pgo.cmake`, binaire dans `build-pgo/`.
- LTO activé dans `cmake/pgo.cmake` (observations sur Zelda DX, une machine) : environ 6 % de temps en moins que le PGO seul sur le run mesuré ; rejeu complet d'un film identique à `-O2` (snapshots, couverture, états par trame jusqu'à la trame 63 000). Le premier essai divergeait : l'édition de liens partielle du runtime m0boy ne voit que les définitions `weak` par défaut et supprimait l'appel à `gbl_platform_safe_point` (fin de trame pendant `HALT`) ; corrigé dans m0boy (`noipa`). Après un changement de compilation, refaire cette comparaison.

## 0.440.0 — campagne : pile de travail unifiée, segments de film

Remplace les passes en moitiés et les quotas de la 0.439 (réglages dans `src/explore/campaign.h`).

- **Une seule pile** (`src/explore/stack.c`) : chaque snapshot donne trois travaux, `random` (touches aléatoires),
  `splice` (segments de film) et `fork` (les deux côtés des conditionnels). Les films passent d'abord ; ensuite le
  travail dont on attend le plus d'octets neufs par seconde de processeur. L'attente est apprise pendant la campagne,
  par technique, première lecture ou rejeu, et ordre de grandeur du score du snapshot, puis corrigée par ce que le
  même passage du jeu (30 s de film) a rendu. Un lancement sur huit revient à la technique la moins servie, sur son
  snapshot le plus « grossier » : rien n'est oublié. Les fourches occupent au plus un quart des workers.
- **Segments de film** (`--random-movie N` avec `--tas FILM`) : les N premiers runs aléatoires rejouent, depuis le
  snapshot, des segments de 5 s du film tirés au hasard au lieu de touches aléatoires : du jeu réel (menus,
  enchaînements, longues marches) appliqué à un état sur lequel il n'a pas été enregistré.
- Un travail `random` ou `splice` fait 4 runs d'au moins 1 min de jeu ; s'il trouve au moins 64 octets neufs, il
  revient dans la pile avec d'autres graines (12 lectures au plus).
- **Un worker par cœur**, tous en priorité basse. La fenêtre live montre des tuiles de 4 quarts (un quart par
  worker, à place fixe), puis les films en tuiles pleines.
- **Reprise** : la pile est écrite dans `<sortie>/stack.tsv` toutes les 30 s et à l'arrêt, après la couverture. Une
  campagne relancée dans le même répertoire reprend les travaux en attente ou interrompus et les statistiques ; les
  films terminés ne sont pas rejoués, un film ajouté depuis l'est. Les répertoires de travail ne sont jamais
  réutilisés. Les travaux dont le snapshot a disparu sont écartés et comptés au démarrage.
- La fenêtre live remplit chaque colonne de tuiles jusqu'au bas (3 ou 4 rangées sur un écran de 1080 lignes) avant
  d'en ajouter une à droite, sans agrandir la fenêtre ; redimensionnée ou maximisée, elle est composée à sa taille.
- Une fourche n'a plus de durée maximale : seule la stagnation l'arrête (30 min sans octet neuf).
- La mémoire prévue par worker est le plus grand pic mesuré plus un quart, après quatre travaux terminés.
- `snapshots.tsv` donne par travail la technique, le score, les octets neufs et les secondes de processeur ; la ligne
  de progression donne les octets par seconde de processeur mesurés pour chaque technique.

## 0.441.0 — campagne sur toutes les plateformes

- `deepeel ROM [REP_DÉBORDEMENT]` lance la campagne autonome pour GB/GBC, NES, PC Engine, Mega Drive, Master System,
  Game Gear, SG-1000, MSX, Neo Geo Pocket et WonderSwan : même superviseur, mêmes réglages (`campaign.h`), seule la
  commande d'exploration des travaux change.
- La transposition de couverture depuis une autre version de la ROM existe sur toutes les plateformes (passes verbatim et tuiles ; la passe aux opérandes masqués ne connaît que l’encodage SM83) ; un film enregistré sur une autre version se rejoue sur la ROM de cette version, posée à côté de la nôtre.
  enregistré sur une autre version est signalé et écarté.
- **Reprise depuis un snapshot** (SMS, Game Gear, SG-1000, MSX) : l'état restauré gardait des pointeurs du processus
  qui l'avait écrit. Une fourche pouvait planter (SMS/GG) et, sur MSX, un chargement venu d'un autre processus ou
  d'un autre thread était refusé sans message.
- **Identification NES** : une ROM dont l'en-tête diffère de l'iNES 1.0 haché par TASVideos (champs NES 2.0) est
  retrouvée avec les octets 8 à 15 remis à zéro.
- **Démarrage des plateformes en campagne** : Game Gear démarrait en mode SMS, WonderSwan ne s'attachait pas, SG-1000
  et MSX ne comptaient pas les trames, la NES ne progressait presque pas (reprise en milieu de ligne et lecture
  d'observation qui touchait aux registres), la Neo Geo Pocket bouclait sur la RAM partagée avec le Z80.
- **Plusieurs threads** : des états d'exécution (registres du Z80 son NGP, PPU/APU NES, VCE et IRQ différée PC Engine,
  tampons VDP) étaient partagés entre threads ; ils sont propres à chaque instance. Les registres du Z80 NGP et
  l'état VCE/IRQ PC Engine manquants entrent dans les états sauvés.
- **Fourches PC Engine** : le chargement d'un snapshot reprenait les pointeurs du processus qui l'avait écrit
  (plantage des travaux à fourches).

## 0.441.1 — films FM2 NES

- **Films FM2 (NES)** : `T` (Start) et `S` (Select) étaient inversés, et les directions de la manette 2 s'ajoutaient aux
  boutons de la manette 1. Aucun film FM2 ne lançait la partie.

## 0.441.2 — trame NES de vblank à vblank

La trame NES va désormais d'un vblank au suivant, comme dans FCEUX et NesHawk
(elle finissait à la ligne 261). La NMI servie en début de trame lit les
manettes de cette trame, quel que soit le temps mis par le jeu pour atteindre
`$4016`. Sur Super Mario Bros., la manette lue par le jeu pouvait être celle de
la trame courante ou de la suivante selon la durée du moteur sonore ; sur
400 trames observées, elle suit maintenant le film sans écart. Limite connue :
les films FM2 de ce jeu divergent encore pendant le niveau 1-1 (observation de
l'outil, cause non isolée, aucune référence FCEUX disponible localement).

`DEEPEEL_TAS_WRAM_BASE` déplace la fenêtre de 8 Kio écrite par
`DEEPEEL_TAS_WRAM` (`0` pour la RAM de la NES).

## 0.442.0 — part des films dans la campagne, démarrage de la NES

- `CAMP_FILM_PCT` (50) : les films n'occupent au plus que la moitié des workers
  tant que des explorations depuis les snapshots attendent. Sur une ROM aux
  nombreux films (Super Mario Bros., 98 films), ils prenaient tous les workers
  pendant plus de 10 minutes. Observation de l'outil, 10 minutes, 16 threads :
  couverture connue sans suspects 49,6 % à 100 %, 56,1 % à 75 %, 56,5 % à 50 %.
- NES : le premier vblank après la mise sous tension n'a pas lieu, comme dans
  FCEUX. Sur Super Mario Bros., le joueur prend la main à la trame attendue par
  le film FM2 (196 au lieu de 216) ; la divergence dans le niveau 1-1 demeure.

## 0.442.1 — plantages des explorations depuis un snapshot

- WonderSwan : recharger un état écrit par un autre processus recopiait ses
  pointeurs hôtes (lecture de la ROM, observateurs, SRAM) : presque toutes les
  explorations depuis un snapshot plantaient. L’instance garde désormais les
  siens.
- Noyau : quand les deux côtés d’un conditionnel étaient déjà couverts avant
  l’instruction (aucun état sauvegardé) mais plus après elle (un CALL qui empile
  sur un registre de mapper change la banque), une fourche sans état entrait dans
  la file et plantait au dépilage (observé sur MSX).

## 0.442.2 — NGP : multiplications et divisions entre registres

- Le runtime TLCS-900H (m0boy, `e88c35f`) n’implémentait pas `MUL`, `MULS`,
  `DIV` et `DIVS` sous leur forme registre : la session depuis le démarrage de
  Metal Slug mettait le CPU en défaut (`MUL XWA,BC`). Observation de l’outil,
  4 minutes de campagne : 4,3 % puis 9,4 % de la ROM « known without suspects ».
- Mesuré aussi : la part de fourches de la campagne (`CAMP_FORK_SHARE` 1, 2 ou 4)
  ne change pas la couverture au-delà du bruit (Super Mario Bros., Alex Kidd) ;
  la valeur 4 est conservée.

## 0.442.3 — touches pressées par l’exploration

- Game Gear et MSX : sans film, le bit Start devenait le bouton Pause de la
  Master System, donc Start n’était jamais pressé (et les clones des workers
  perdaient le réglage avec un film). Le port `$00` de la Game Gear est aussi
  sondé (Start tenu). Observation de l’outil, Aerial Assault, 4 minutes : 30,2 %
  puis 40,8 et 41,8 % « known without suspects ».
- Chaque machine peut donner son catalogue de touches. Sega et MSX : plus de
  Reset de la Master System pendant les sessions. WonderSwan : les deux pavés
  complets (X1 à X4, Y1 à Y4) ; `Y2` était traduit en `X2`.
- Sans effet mesurable sur WS, MSX et SG en 4 minutes.

L’exploration PC Engine prend aussi en charge les images de piste de données
CD-ROM² `.pcecd`. Voir [le guide PC Engine](PCE.fr.md) pour la conversion et
les capacités du modèle CD.

En campagne de couverture, la fin de chaque film est suivie d'au moins
14 400 trames sans entrée. Ensuite, l'épilogue s'arrête après 7 200 trames
sans nouveau code ni nouvelles données ROM. La stagnation en cours de
film découvert automatiquement passe à 43 200 trames. Les films choisis
explicitement sont rejoués jusqu'au bout.

## 0.520.0 — Saturn : domaines DSY3 complets

`deepeel desync` compare maintenant aussi, natif contre Yabause : `cram`, `vdp2reg`, `vdp1` (VRAM VDP1), `vdp1reg`, `sh2` et `sh2s` (registres des deux SH-2), `scu`, `smpc`, `scsp`. Le patch de l'oracle (`tools/yabause_dsy.patch`) expose les ids 10-15 en ordre bus (big endian). Reste à couvrir : tampon d'image VDP1 et image finale, événements d'interruption côté oracle, second oracle (Ymir) hors `cdlog`.

## 0.521.0 — Saturn : domaine `image`

Domaine DSY3 `image` (320×224, RGB888) natif et Yabause : l'image finale se compare comme n'importe quel état. Le tampon d'image VDP1 n'est pas exporté côté natif (le rendu lit les tables de commandes à l'affichage, pas de tampon).

## 0.525.5 — Saturn : secteurs CD livrés en continu

- Le décalage d'environ 700 trames avec Yabause est le démarrage du vrai BIOS, que notre BIOS HLE saute : trames 441–595 de Yabause = lecture du disque par le BIOS (TOC, secteur 0x18b…), puis ~104 trames d'attente (logo) jusqu'à la première commande du jeu (`75` + `04` init, trame 699, qui correspond à la trame native 1). Les deux journaux sont identiques à partir de là (378 commandes de même durée, 242 contre 245 trames).

- Un secteur toutes les 1/150 s de temps émulé (180523 cycles maître) au lieu de deux rafales par trame. Le journal CD natif suit maintenant Yabause sur trois blocs (378, 2375 puis 222 commandes, au lieu de deux) ; la dérive du décalage d'images passe de 700→560 à 656→610 sur 1000 trames. Les divergences restantes sont des phases de scrutation du jeu (2 trames d'attente chez Yabause contre 3 chez nous).

## 0.525.4 — Saturn : le lecteur CD lit pendant un transfert hôte

- Le flux natif se suspendait pendant un transfert hôte (`xfer=1`) alors que le buffer n'était jamais plein (≤ 27 secteurs) : le débit tombait à 1,4–1,9 secteurs/trame entre les trames 750 et 1250. Le lecteur continue maintenant de lire pendant le transfert (les secteurs s'ajoutent en queue). La dérive de décalage d'images avec Yabause diminue (2000 : 604 → 628). `DEEPEEL_SAT_CDTRACE=1` trace buffer/FAD/transfert à chaque tick.

## 0.525.3 — Saturn : débit CD à 150 secteurs/s

- Le journal CD montre le jeu qui lit 2 secteurs par commande « Get then Delete » côté natif contre 1 côté Yabause : le CD natif livrait 2 secteurs par trame, le lecteur 2x en livre 2,5 (150/s). Le flux cadencé utilise désormais un accumulateur de quarts de secteur (5 par tick, 2 ticks par trame ; `DEEPEEL_SAT_QUARTERS` pour le diagnostic).
- Effet mesuré (appariement d'images natif/Yabause) : le décalage de trames entre les deux, qui dérivait de 600 à 230 sur la cinématique d'intro, reste ≈ 690 → 660 (au lieu de 1,24× plus vite). Reste ≈ 250 trames de plus que les 440 du BIOS HLE avant la trame native 750 (écrans fixes plus longs côté Yabause), non expliqué.

## 0.525.2 — `desync image` par plage ; vitesse de la cinématique d'intro Saturn

- `deepeel desync image A.dsy3 DEBUT-FIN[:PAS] 'dir/%u.ppm'` extrait une plage de trames en un passage (2 s pour 1150 trames).
- Mesure (Saturn Bomberman, intro, Yabause vs noyau, appariement image par image, écart moyen ≈ 2,5/255) : la première commande CD arrive à la trame 441 chez Yabause (vrai BIOS) contre 1 chez nous (HLE) ; ensuite la cinématique native avance ≈ 1,24 fois plus vite que celle de Yabause (natif 800 = Yabause 1406, natif 2750 = Yabause 2982). Cause suspectée : cadence de livraison des secteurs (`SECTORS_PER_TICK`, deux ticks par trame) ; la référence est la vraie Saturn (CD block 2x = 150 secteurs/s), pas Yabause.

## 0.525.1 — DSY3 : écriture des différences par mots de 8 octets

- `put_block3` (diff d'une trame contre la précédente) saute les zones identiques 8 octets à la fois ; même regroupement des différences (écart de 16 octets), fichier identique octet pour octet.
- Saturn, 900 trames avec capture : 33 s → 27,8 s.

## 0.525.0 — Saturn : domaine `image` réellement exporté, `desync image`

- Correctif : `saturn_render` renvoie 0 quand l'image est dessinée (-1 écran éteint) ; l'export du domaine `image` du DSY testait l'inverse et n'écrivait que des images noires. La vidéo native est maintenant comparable à celle de l'oracle.
- Nouvelle sous-commande `deepeel desync image A.dsy3 TRAME OUT.ppm [--width W --height H]` : extrait le bloc `image` d'une trame.
- Premières mesures (écart moyen d'image natif/Yabause, trames 300/600/900/1200/1500/1700) : 80 / 42 / 279 / 289 / 222 / 124 — les deux sont dans l'intro mais pas à la même scène.

## 0.524.2 — Saturn : décodage par table, IRQ par bits

- `saturn_decode` : table de 65536 entrées remplie avant `main` ; `saturn_irq_ready` ne visite que les sources en attente.
- 900 trames : 39,5 s → 33 s ; DSY identique octet pour octet.

## 0.524.1 — Saturn : accélération du cœur (×2)

- `getenv` retiré du chemin par instruction (`DEEPEEL_SAT_WATCHPC` mis en cache) : ≈ 9 % du temps.
- `saturn_peek`/`saturn_poke` : chemin rapide pour la RAM de travail (HWRAM/LWRAM), sans parcourir `bus_offset`.
- `saturn_irq_ready` lit IMS directement ; `saturn_devices_tick` écrit VCNT/HCNT/TVSTAT sans passer par le bus quand l'octet ne change pas.
- 900 trames de Saturn Bomberman : 82 s → 39,5 s ; DSY produit identique octet pour octet.

## 0.524.0 — Saturn : journal d'interruptions `irqlog` (2026-12-04)

Nouveau domaine DSY `irqlog` (natif) : toutes les interruptions prises, SH-2 maître et 68000 son, entrées de 16 octets
(horloge machine, pc interrompu, vecteur, source, CPU, niveau), anneau de 256 comme `cdlog`. Comparable avec
`deepeel desync log A B --domain irqlog` (alignement sur la plus longue suite commune) ; l'oracle ne l'écrit pas encore
(il faut un correctif Yabause/Ymir), donc aujourd'hui il sert à comparer deux exécutions natives et à lire la chronologie.
Complément (même version) : `irqlog` ne contient que le SH-2 maître, `irqlog68` le 68000 son ; `desync log` accepte
`--ignore-word W` (mot 16 bits de l'entrée mis à zéro des deux côtés : horloge = mots 0-1, pc = mots 2-3, source = mot 5).
`tools/ymir_hwtrace` écrit maintenant `irqlog` (tracer `Interrupt` de Ymir, horloge à 0), `sound`, `scsp`, `vdp1`, `vdp1reg`
et `vdp2reg` par lectures sans effet de bord, en plus des cinq domaines précédents. Observation (700 trames, BIOS HLE natif
contre BIOS réel Ymir) : les suites de vecteurs concordent sur 155 entrées puis le natif lève des rafales de vecteur 0x68
(5 en une trame, f67) que Ymir ne lève pas — piste à suivre.
Correctif SCSP (même version) : le mode de boucle d'un slot (LPCTL) était lu dans l'octet haut du registre au lieu de l'octet
bas ; les slots s'arrêtaient à LEA au lieu de boucler et la position `0x7A0` restait figée (0x0F depuis la trame 920), ce qui
figeait l'intro. Observation de l'outil : 8 517 entrées de journal CD à 2 400 trames (4 052 avant, arrêt à la trame 1101) et
l'image native passe à la scène suivante de l'intro. Diagnostics : `DEEPEEL_SAT_WRAMDUMP(_FRAME)`, arrêt des slots avec `DEEPEEL_SAT_SNDDBG`.

## 0.523.0 — Saturn : le 68000 du son est émulé (2026-12-04)

Le Saturn natif n'avait pas de CPU son : le jeu écrit des commandes dans la RAM son (`0x700`) et attend les réponses du
pilote 68000 (`0x7a0`, position de lecture). Le noyau 68000 de m0boy (`md_full_cpu.c`, compilé avec `MD_EXT_BUS`, symboles
renommés `sat68k_*`) tourne maintenant sur la RAM son et les registres SCSP (`saturn_m68k.c`) : timers A/B/C, registres
d'interruption des deux CPU (SCIEB/SCIPD/SCIRE/SCILV, MCIEB/MCIPD/MCIRE, source SCU 6), SNDON/SNDOFF (commandes SMPC
0x06/0x07), moniteur de position des slots (MSLC/CA, KYONEX, pas OCT/FNS, boucle/arrêt à LEA). Pas d'audio ni de DSP.
Observation de l'outil : le pilote du jeu s'exécute (interruptions de timer prises), la RAM son native à la trame 1000
ne diffère plus de Yabause que par `0x7a0` et des données PCM encore en chargement ; la pompe CD ne s'arrête plus à la trame
907 (4 052 entrées de journal CD à 1 300 trames contre 3 727). Diagnostics : `DEEPEEL_SAT_SNDDBG`, `DEEPEEL_SAT_SNDDUMP`
(+ `_FILE`), `DEEPEEL_SAT_WATCHW`, `DEEPEEL_SAT_WATCHSND`.

## 0.522.0 — desync : détail par ligne d'image, `desync hw`

`desync --ranges` détaille le domaine `image` ligne par ligne (pixels différents, premier x). `hwtrace_diff` devient la sous-commande `deepeel desync hw A.hw B.hw` (comparaison des accès aux registres natif/oracle, rapports drift/stall/progress).

## 0.526.0 — hooks BizHawk Saturnus

Le cœur `ss.wbx` de BizHawk exporte `cdlog`, `irqlog`, `sh2`, `sh2s` et `vdp2reg` comme domaines mémoire (`tools/bizhawk_ss_mednafen.patch`, `tools/bizhawk_ss_nyma.patch`) ; `bizhawk_dsy` les écrit dans le DSY1, comparables par `deepeel desync` avec Yabause et Ymir. La découverte passe par défaut par la fenêtre « live coverage » générique avec options communes transmises aux enfants.

## Saturn — entrées du rejeu BKM

Le rejeu natif décode l’ordre des boutons du BKM de BizHawk 1.x et transmet
le port 2 au SMPC lorsque le film contient des entrées sur ce port.
Le pilote BizHawk accepte les masques complets des deux manettes. L’écriture
DSY3 détecte en bloc les domaines identiques entre deux trames.

`deepeel desync --domain wram --live-b` cible le domaine choisi dans une
capture BizHawk en cours. `BIZHAWK_SAT_WATCH_WRITE=06000000:4` journalise
les écritures SH-2 qui touchent ces quatre octets, avec le compteur de bus
et le PC brut du pipeline. La reconstruction complète du cœur avec ce
hook reste à valider.


`deepeel desync log` peut comparer depuis une trame choisie dans chaque
capture et signaler le premier écart de la séquence. `--skip-op` retire les
sondages enregistrés par un seul cœur et `--report-word` localise les écarts
de réponse au sein des commandes alignées.

`desync log --only-op` filtre aussi les listes par opcode. Le contexte avant
un écart affiche les deux journaux par paires.

- Saturn accepte les films BK2 Saturnus à manettes numériques et conserve la connexion du second port indiquée dans le film.

- Saturn accepte les CUE à pistes BIN séparées et peut capturer le passage de main à l’IP avec `DEEPEEL_SAT_HANDOFF`.

## Neo Geo MVS

Le pilote BizHawk 2.9.1 capture les états natifs MAME en DSY3 et alimente
le Watch de deepeel. La commande `desync run --boot-profile` peut démarrer
m0boy à partir d'un profil de sortie du BIOS généré avec
`tools/neogeo_boot_profile.py`. Le profil conserve le numéro de trame du
film et la position du faisceau au moment de la capture.

## LTO par défaut sur tout l'arbre (2026-12-06)

Le build standalone de deepeel active l'optimisation au lien (LTO) sur tous
les noeuds quand la chaîne d'outils la supporte (`CMAKE_INTERPROCEDURAL_OPTIMIZATION`),
machine GB m0boy générée comprise : le drapeau `-flto=auto` est ajouté à
`BASE_FLAGS` de `cmake/dp_gbl_build.cmake`, qui gère déjà ce cas par
partial-link `-flinker-output=nolto-rel` (le point faible
`gbl_platform_safe_point`, corrigé par `noipa` côté m0boy, reste à surveiller
à tout changement de flags — la suite `test_core`/`gbconform` le couvre).
Les runtimes dont les symboles sont renommés par objcopy (`*_raw`) sont
explicitement exclus (propriété IPO à OFF et `-fno-lto`), y compris quand
l'IPO vient d'un projet hôte : deepeel est construit dans l'arbre par m0boy,
qui active désormais le LTO sur son propre build. `cmake/pgo.cmake` n'a pas
changé : il passe déjà LTO et `-fprofile-*` par `CMAKE_C_FLAGS`/`BASE_FLAGS`,
toutes plateformes d'entraînement comprises.

### Live Coverage et recherche des derniers trous

La campagne peut sélectionner automatiquement des snapshots dont les accès
récents passent à proximité d'une zone ROM inconnue ou suspecte. La part
d'essais ciblés augmente à mesure que le balayage avance. La fenêtre indique
l'adresse ROM ciblée sur la tuile du worker. Le premier scan Game Boy prend
désormais en compte les longues suites de `00` ou `FF` même si elles
commencent au milieu d'un bloc de la carte. Voir
[le suivi du ciblage Live Coverage](PLAN-LIVE-COVERAGE.fr.md#ciblage-automatique-des-trous).

### Watch de désynchronisation Game Boy

- `deepeel desync watch` lance le rejeu Game Boy du noyau actuel pour afficher le TAS à côté de la référence BizHawk.

### Séances VBM en couverture et en désynchronisation

Le lecteur Game Boy alimente désormais la représentation commune des films.
La longueur déclarée du VBM sert à la résolution TASVideos. Le rejeu conserve
l'entrée supplémentaire que VBA lit dans le fichier. Live Coverage et
`desync run` utilisent cette distinction. Une capture m0boy est disponible
avec `--core m0boy`. Pour comparer au VBA-rr de publication, le banc accepte
un pilote DSY2 via `--source-driver`. Un cœur libretro sélectionné
explicitement permet une comparaison entre émulateurs et le watch.

Rejeu confirmé synchronisé jusqu’à la fin avec VBA-rr v24 pour le film
2091M de *Super Mario Land* (World v1.0, démarrage à froid en DMG). La
capture DSY2 locale couvre les 43 725 trames côté m0boy.

## 0.532.0 : « gap bracket » dans le rapport du noyau

Idée reprise d'un outil tiers de recompilation SNES (rapport natif contre
interprété avec la cause de chaque reste), adaptée à la couverture de deepeel.
Le rapport ajoute la ligne `gap bracket` : chaque octet ROM non prouvé par
une exécution naturelle reçoit une seule cause, par ordre de priorité : lu
comme donnée, exécuté seulement sur un chemin forcé (condition jamais prise
naturellement), atteint par la clôture statique sans exécution, marche non
fiable seule, désassemblage spéculatif seul, code/bourrage/données inférés,
jamais trouvé. Observation de l'outil (FFMQ, 30 s, RAM à zéro) : 5 500 octets
natifs, 284 338 « jamais trouvés », 124 236 bourrage inféré.
Limite : la cause « boucle d'attente » ou « largeur de registre » d'un outil
de recompilation n'a pas d'équivalent ici, deepeel ne compile pas.

## 0.559.0 : profondeur des chemins forcés

- Le code atteint derrière un seul test forcé est tenu pour réel ; aux niveaux 2 et 3 il est marqué suspect ; aucun test n’est forcé au-delà (sauf `--unbounded`).
- Un chemin forcé s’arrête sur `BRK` ou `STP`. La coupe sur remplissage `00`/`FF` vaut désormais pour les instructions de plusieurs octets.
- La Super Nintendo reçoit les coupes que les autres machines avaient déjà (exécution dans les entrées-sorties, pile hors de la RAM basse).
- Observation de l’outil (Illusion of Gaia, 60 s) : le code vu seulement comme suspect passe de 34 243 instructions à 494, pour 14 724 prouvées (14 211 avant).
- La couverture rapportée au recompilateur (`<jeu>.ctx.cov`) porte la marque suspecte.
- La Neo Geo reçoit elle aussi ces coupes pour le 68000 (exécution hors ROM, RAM et BIOS ; pile hors de la RAM de travail).
- La chaleur (4e colonne de `rom.cov`) ne compte plus que le flux du jeu : un chemin forcé n’ajoute aucun passage.
- Le recompilateur lit les lignes de `rom.cov` par un lecteur unique (`m0boy/deepeel_cov.h`) pour la Game Boy, la Neo Geo Pocket, le profil Sega/MSX et la chaleur des lignes avec contexte.


## 0.560.0 : mêmes règles de fourche pour toutes les consoles

- Le balayage de pointeurs, propre à la GB (40 000 départs devinés), est coupé par défaut. Sur Pokémon
  (observation de l'outil, noyau seul, 3 millions de pas) il laissait 3 895 octets naturels et environ
  156 000 suspects ; sans lui : 28 135 naturels, 3 667 derrière un test forcé, environ 1 500 suspects.
  `DEEPEEL_GB_POINTER_SEEDS=N` le rétablit.
- La file sert d'abord les fourches encore tenues pour du code réel. Une telle fourche n'est plus écartée
  parce qu'un chemin suspect est déjà passé sur l'octet.
- Un chemin suspect s'arrête aussi quand il glisse dans des données : 128 instructions sans transfert,
  8 fois la même instruction, ou un octet que le jeu lit sans jamais l'exécuter.
- Toutes ces règles sont dans un seul module (`src/explore/core_forced.c`).
- Les réglages propres à une console sont déclarés dans son profil, un fichier par console sous
  `src/profiles/` avec sa carte matérielle ; aucune commande ne les pose plus à la main.
- Les points de reprise vivants relancent les vecteurs de la plateforme, sur toutes les consoles.

- `rom.cov` porte la marque suspecte (drapeau 16) sur toutes les plateformes : un octet vu seulement derrière un test forcé vaut `5`, un octet vu seulement plus profond vaut `15` (hexadécimal).
- La construction applique `--suspect-max` à `rom.cov` avant de le donner au générateur, quelle que soit la console (la Mega Drive filtre ses départs d’instructions avec la même couverture).
- Un chemin forcé s’arrête sur un opcode indéfini, pour toutes les ISA (avant : seuls `BRK` et `STP` des 6502 et 65816).
- Corrigé : le bit « lu par balayage » et la source « option du BIOS » partageaient la même position dans `src_flags`.

## 0.565.0 : films Gambatte à trames de longueur égale

- Un BK2 enregistré avec `EqualLengthFrames` avance d'une entrée tous les 70224 cycles de la machine (le double en double vitesse), et non à chaque VBlank. Les deux grilles s'écartent dès que le jeu éteint l'écran.
- Observé sur Super Mario Land (film 5867S) : avant, désynchronisation vers la trame 9 300 et 7 000 octets de ROM environ vus au rejeu ; après, les mondes 1 à 3 sont traversés jusqu'au 4-3 et 7 613 octets nouveaux. La fin du jeu n'est pas atteinte.
- L'état sauvegardé d'une Game Boy grandit de 8 octets (position dans la trame du film) : les anciens points de reprise ne se rechargent pas.

## 0.568.0

La campagne écrit `<nom>.state` ; une campagne terminée par la même version n'est pas relancée, une interrompue reprend, une d'une autre version explore de nouveau. `--dasm` est un drapeau de `deepeel ROM`.

## 0.567.0

`deepeel dasm ROM` lance la campagne complète (couverture live) si aucune couverture n'existe, accepte la carte `.png`, résout les cibles inter-banques et écrit un fichier par banque dans `<nom>.dasm/`.

## 0.566.0 : `deepeel dasm`, le listing complet de la ROM

Nouvelle commande `deepeel dasm ROM [--cov F] [-o out.asm] [--notes F] [--review F]` : listing de toute la ROM
dans l'ISA d'origine de la console (SM83, Z80, 6502, HuC6280, 68000, V30MZ), classé octet par octet d'après le
`.cov` d'une exploration (instruction, données lues, non atteint, remplissage `ds`). Étiquettes `loc_`/`sub_`/
`vector_` avec références croisées, noms des registres matériels touchés, nombre de passages et provenance
(exécuté, chemin forcé, flot statique, suspect). Commentaires de relecture humaine : marques `[à relire]`
automatiques, `--review` écrit la liste de ces lieux dans la syntaxe du fichier `--notes`, que `--notes`
refusionne par adresse (`BB:AAAA ; texte` au-dessus de la ligne, `BB:AAAA = nom` pour renommer une étiquette) :
les annotations survivent à une régénération. Essayé sur Super Mario Land (GB) ; NES, PCE, SMS/GG/SG, MD et WS
sont branchés mais pas encore essayés sur couverture réelle. Les étiquettes ne sont posées que pour les cibles
résolues dans la même banque ou la banque 0 ; les octets « non atteints » ne sont pas prouvés inutiles.

## Saturn — DMAC minuté et séquence CD de NiGHTS (2026-12-13, nuit)

Le DMAC embarqué des SH-2 est minuté : une unité par `coût(source) + coût(destination)` cycles de bus (6 pour lire la WRAM haute, 3 pour l'y écrire, 5 pour écrire la VDP2), avancée par le tick des périphériques, `TE` à la fin et `IE` pour l'interruption. Le remplissage VRAM de 262 144 mots de NiGHTS (`0604ca00 → 25e00000`) dure ainsi ~6,4 trames et la boucle BIOS `06044ec0` voit bien `CHCR` occupé. Un `Play` rend BUSY pendant le démarrage du pickup puis SEEK (`$0400`) pendant le déplacement. Le seek par défaut suit désormais les specs Sega (Overview Manual §3.6 : accès moyen de 1/3 de course ≤ 500 ms à double vitesse, course linéaire plafonnée, plancher d'une trame), et non plus `cdb.cpp`. L'horloge de Saturnus (`256000 + 2 périodes + abs(delta) * (44100*256)/300000/2`) n'est conservée que comme **patch de compatibilité pour le replay du film**, sélectionné par `saturn_cd_set_reference_seek()` : elle n'a pas de justification matérielle, elle reproduit l'émulateur sur lequel le TAS a été enregistré. Les vraies corrections matérielles remontent dans m0boy, le reste dans la couche de compatibilité TAS de deepeel. Avec ce mode, le second Play `4ddf ff80 0113` est émis (trame 707, référence 708), l'initialisation d'affichage passe de la trame 1195 à **902** (référence 918) et le tick de tâches de 1199 à **895** (référence 912) — l'outil est passé de +277 à −16 trames. Les accès CPU à l'A-bus CS2 (registres et FIFO du bloc CD) paient désormais leurs temps d'attente (8 cycles par accès 16 bits, une lecture CPU comptant deux accès), ce qui rapproche la séquence d'une trame. Reste cet écart d'avance de 16 trames, créé pendant la consommation du flux de 171 secteurs `12c7` (82 trames contre 95) : le drive livre bien 2,48 secteurs/trame dans les deux cas, la boucle chaude `060070xx` coûte 64 cycles/tour chez la référence contre 51 chez deepeel, et la lecture SCSP à 24 cycles a déjà rapproché la séquence de six trames. L'écriture SCSP (19 cycles) fait diverger le boot et n'est pas appliquée. 19/19 tests Saturn, `saturn_240p_info.py` exact. Voir les [mesures sur le TAS 3810M](platform/saturn/SYNC.fr.md).

## Saturn — NiGHTS (2026-12-13, nuit)

Le SMPC échantillonne les ports quand la commande INTBACK s'exécute et non à la publication du rapport : le pad décodé par NiGHTS tombe sur les mêmes trames que la référence pour l'appui A. 19 tests Saturn, `saturn_240p_info.py` exact et le balayage `bars` 15/15 à Ymir. La chaîne du journal reste une trame en retard, cause identifiée : le nœud de préparation `060d1b60` (queue de la liste `060fffb0`) est lié à la trame 1296 mais sa fonction n'est remplacée par `0604a4b8` (registration du script d'écran) qu'à la trame 1299 ; il attend ensuite le prochain passage du runner `0600d20a`, qui tourne chaque trame dans la référence mais une trame sur deux dans deepeel (prepare 1301 au lieu de 1300). Le démarrage du menu est daté (référence 923 contre 913) et l'attente DMAC embarqué à `06044ec0` (9 cycles par unité) reste à modéliser ; un prototype de DMAC minuté rapproche les lectures CD mais place le jeu dans une autre phase et retarde le titre, il est retiré. Les boucles HIRQ `06068368` sortent toujours en succès et le compteur `0x51` est déjà à zéro : ni drainage de partition ni attente bloquée. Voir les [mesures sur le TAS 3810M](platform/saturn/SYNC.fr.md).

## Saturn — NiGHTS (2026-12-13)

Le rendu CPU VDP1 de m0boy rétablit la nuance Gouraud neutre `0x4210`. Voir les [mesures sur le TAS 3810M](platform/saturn/SYNC.fr.md).

Les registres VDP1 passent à `0x05d00000` dans le profil et les traces. La fenêtre `0x05c80000..0x05cfffff` expose deux fois le tampon de dessin. La 240p Test Suite affiche son menu sans redessin forcé.

## Saturn — cadence vidéo 640/704 (2026-12-14)

La longueur de ligne du VDP2 suit `TVMD.HRESO` : 1708 cycles (427 points) en 320/352, 1820 (455 points) en
640/704, soit 449 204 ou 478 660 cycles par trame de 263 lignes. La valeur fixe précédente (451 308) était 5,7 %
trop courte en 640/704. Validation croisée avec la référence Saturnus sur le TAS NiGHTS 3810M : bascule de mode
aux trames 493-494 et durées de trame identiques. Voir `platform/saturn/MATERIEL.fr.md` et `platform/saturn/SYNC.fr.md`.

## Saturn — bus SH-2 partagé et cache (2026-12-14)

Le runtime modélise désormais le bus SH-2 partagé et le cache SH7604 (4 voies, 4 Kio, lignes de 16 octets) :
lecture work RAM non cachée à 7 cycles, écriture à 4, remplissage par ligne, `MA_until` par CPU, invalidation
croisée sur les écritures CPU/DMA. Sur le TAS NiGHTS 3810M, le tick utile passe de la trame 902 à 908 avec le bus/cache, puis à 907 quand les
registres on-chip SH7604 paient leur coût (boucle FRT de l'esclave : 29 916 itérations/trame contre 29 780 dans
Saturnus). La référence mesure 912. Le port SF accepte désormais l'écriture (elle affirme BUSY, comme Saturnus),
et quatre modèles d'allongement de SF (dispatch à la VBlank suivante, maintien jusqu'à la phase 388 268, latence
fixe de 80 000 cycles, SF à 388 268 avec rapport à la VBlank) ont été essayés : la libération par défaut à la
phase mesurée **388 268** a gagné deux trames (tick 907 -> 909, rafale de copie 906-907 -> 908-909) et aligné
les paires SNDON/SNDOFF 700/703 et 750/800 ; les autres modèles bloquent ou déphasent le rejeu. La sonde d'IRQ
montre que la tâche SMPC `0600629c` est appelée par l'IRQ VBlank (src=0), et le front VBlank a été corrigé à
**424 060** (INTBACK écrit à 432 669 contre 433 752 dans la référence). `DEEPEEL_SAT_BUS_CACHE=0` restaure
l'ancien modèle pour les fixtures ciblées.
Voir `platform/saturn/MATERIEL.fr.md` et `platform/saturn/SYNC.fr.md`.

### Suite complète verte : fixtures SH-2 et bus/cache

`test_sh2_decode` et `test_sh2_divu` attendaient encore le modèle d'accès libres (1 cycle par nop, branche
3/1) alors que le bus/cache SH-2 est actif par défaut : la boucle de 800 nops facturait 8 cycles pièce (FRC
800 au lieu de ~100) et les branches échouaient. Comme `test_saturn_hblank`, ces fixtures ciblées désactivent
désormais `DEEPEEL_SAT_BUS_CACHE` ; la suite complète passe à **248/248** (un test de parité externe reste
ignoré comme avant). Aucun changement runtime, marqueurs de rejeu inchangés (tick 909, copie 908-909).

### Commandes CD : appariement par arguments (2026-12-14)

Nouvel outil `tools/saturn_cdcmd_diff.py` : il reconstruit les commandes CD depuis les quatre écritures
CR1..CR4 (`DEEPEEL_SAT_CDCMD`, `REF_CDLOG`), les apparie par le **quadruplet d'arguments** avec la référence
la plus proche dans ±3 trames, puis compare les instants absolus. Sur la fenêtre de chargement, 15 299 des
15 351 commandes s'apparient avec une médiane de **75 cycles** (op `0x00` : 88, `0x51` : 80) : la conclusion
antérieure « cycle de commandes CD ~2 trames en avance à la trame 880 » venait d'un appariement par index
mélangeant des sélecteurs différents, elle est **infirmée**.

Les populations, en revanche, diffèrent : la référence émet **3 768 Get Status (`0x00`) et 1 912 lectures
`0x51` de plus** (15 351 contre 21 050 au total), à tampon identique (200 blocs) et mêmes sélecteurs. À ~700
cycles par commande cela vaut ≈ **2,8 trames**, l'ordre de l'écart restant : c'est une divergence
comportementale de la boucle de chargement, pas une latence. Piste suivante : instrumenter les
partitions/longueurs lues et la condition de boucle. Le surcoût du décodeur (`06007200`, 92 cycles/itération
ici contre 88) est un vrai bug de fidélité mais rend deepeel plus lent : à corriger après, sinon l'avance
augmente. Détail et classement dans `platform/saturn/SYNC.fr.md`.

### Livraison CD : le drive est fidèle, le jeu prend 10-18 trames (2026-12-14)

Mesure refaite dans le même run de chaque émulateur (trames 0-950), la comparaison précédente venant de
journaux de runs différents : 818 secteurs livrés ici contre 785, 767 FAD communs, 39 FAD livrés ici seulement
(`0x4ddf-0x4e05`). Les 15 `Seek` portent les mêmes FAD et le secteur visé arrive 3-4 trames après le seek des
deux côtés (ex. `12bb` : 676→680 ici, 693→696 dans la référence), donc le drive et le routage sont fidèles.
Ce qui diverge est l'**instant d'émission des commandes par le jeu** : écart nul jusqu'à la trame 526, puis
−10 à −18 trames sur les seeks de 609 à 862 (`4ddf` : 688 contre 706). Les 39 secteurs en trop sont une
conséquence (Play arrivé 18 trames tôt, interrompu par le seek suivant). Conclusion : pas de correctif
« lecture CD » à mettre dans le modèle matériel ; le temps est gagné dans le travail CPU du chargeur entre
les commandes. Un réglage non matériel irait dans la couche de compatibilité TAS, jamais dans le défaut.

### SH-2 : tableau de timing instruction par instruction (2026-12-14)

`docs/platform/saturn/cpu/SH2.md` compile pour les 125 opérations du SH7604 la forme
désassemblée, l'encodage exact (`valeur / masque`, dérivé du tableau de
décodage de Saturnus), et les cycles CPU de notre core face à **trois
oracles** : Saturnus (1 état + bus), Ymir (coût par opération + `AccessCycles`)
et Yabause (`sh->cycles += N` par opcode). L'ensemble valide est vérifié :
53 752 opcodes sur 65 536, 11 784 invalides, identiques au décodeur de
référence.

Le core facture maintenant `MUL.L` 3 états (Ymir ; Yabause 2), `DMULS.L`/
`DMULU.L` 2, `TAS.B` 4 (+ bus), et les branches conditionnelles différées
3/2 états (slot inclus) au lieu de 2/1. Sur la sonde de tick 3810M, l'horloge
passe de 415 147 267 à 415 161 143 cycles à trame égale.

Règle ajoutée à `AGENTS.md` et au document : **un patch ancien est
possiblement faux** — un correctif de fidélité réel peut n'être qu'un
bidouillage partiel du même problème ou un effet de bord, à réexaminer avec
les oracles. Constat immédiat : le tick documenté à 909 ne se reproduit plus
(897, `clock=415161143` contre `420666399`) : un patch intermédiaire a déplacé
la chronologie sans revalidation, il est désormais traité comme suspect.

### SH-2 : profils de compatibilité valués (2026-12-14)

Les timings SH-2 réels restent dans m0boy (`SAT_COMPAT_PROFILE=0`, défaut :
coûts du tableau `docs/platform/saturn/cpu/SH2.md`, bus partagé et cache). La compatibilité de
relecture n'est plus un drapeau Saturnus : `-DDP_SAT_COMPAT=none|saturnus|ymir|yabause`
sélectionne au **compilation** le profil qui remplace les coûts par opération —
`1` Saturnus (1 état + bus, plus le patch VRAM 28/40 et 6/2), `2` Ymir
(`MUL.L` 3, `DMULS/DMULU` 2, `TAS.B` 4 + accès, branches 3/2), `3` Yabause
(`MUL.L` 2, `TAS.B` 4, `TRAPA` 8, `RTE` 4, branches 4/2).
`DP_SATURNUS_TAS_COMPAT=ON` reste un alias de `saturnus`. Le profil est transmis
par `SAT_COMPAT_PROFILE` à la cible runtime ; aucun choix à l'exécution.
Marqueur par défaut inchangé (tick 897, `clock=415161143`).

### SH-2 : timing de toutes les instructions vérifié (2026-12-14)

Le timing par instruction est clos pour le SH-2 : `TRAPA` passe à **5 états +
3 accès** (Ymir), `RTE` est aligné sur Ymir (2 + slot + 2 accès) et la
convention `MAC.W/L` (1 état + 2 accès) est fixée. `saturn_sh2_extra_cycles()`
et `saturn_sh2_branch_states()` exposent la décision, et
`tests/test_sh2_timing.c` la vérifie pour les **quatre profils**
(`SAT_COMPAT_PROFILE=0` matériel, `1` Saturnus, `2` Ymir, `3` Yabause) ; les
quatre builds compilent et passent. Le patch de compatibilité Saturnus a été
régénéré sur le `sh2.c` courant (il s'appliquait au mauvais endroit après les
modifications). Marqueur par défaut inchangé (tick 897, `clock=415161143`).

Nouveau document `docs/platform/saturn/cpu/SATURN-CHIPS.md` : inventaire et timing du 68000 son,
du SCSP, du SCU DSP (**non modélisé**), du VDP1 (16 250 cycles fixes), du VDP2
(1 708/1 820 cycles/ligne, VBlank 424 060/14 560), du SMPC, du bloc CD et du
DMA, avec les oracles disponibles et l'ordre de travail.

### Documentation Saturn réorganisée sous `docs/platform/saturn/` (2026-12-14)

La doc Saturn quitte la racine de `docs/` : `docs/platform/saturn/README.fr.md`
est le point d'entrée (état actuel de tout, commandes, profils de compatibilité,
règles générales, index), `MATERIEL.fr.md` la référence matérielle,
`SYNC.fr.md` le journal des recherches de synchronisation (NiGHTS 3810M puis
Clockwork Knight/Bomberman), `PERF-CONTEXTE.fr.md` le journal de performance, et
`cpu/SH2.md` + `cpu/SATURN-CHIPS.md` le timing des processeurs et des puces.
Les anciens `docs/SATURN*.md` et `docs/cpu/*.md` sont supprimés ; les liens
internes et `AGENTS.md` pointent vers les nouveaux chemins.

### SCU DSP : interpréteur complet (2026-12-14)

Le DSP 32 bits du SCU n'est plus un trou : `saturn_scudsp.c` exécute les
programmes au rythme d'**une instruction tous les deux cycles maître** (14,3
MHz), avec les 256 mots de RAM programme, les quatre banques de 64 mots, AC et
P sur 48 bits, les bus X/Y/D1, les instructions `MVI`/`JMP`/`LPS`/`BTM`/
`END`/`ENDI`, le **slot de retard** de tout branchement et les transferts DMA
vers les bus A/B/travail (pas, `hold`, `format`, synchronisation timer 0 comme
Saturnus). Les ports `$180080` (contrôle et statut, effacement de V/END et de
l'interruption DSP), `$180084`, `$180088` et `$18008C` sont branchés sur le bus
SH-2. `ENDI` lève la source SCU 5.

`tests/test_saturn_scu_dsp` vérifie l'ALU par le bus D1, `MVI`, le branchement
conditionnel à slot de retard, le port de données et une rafale DMA vers la
work RAM. La suite Saturn + SH-2 passe **30/30**.

Sur le rejeu NiGHTS 3810M, le jeu démarre un programme DSP à la trame 206 qui se
termine par `END` au PC 33 ; le marqueur reste **tick 897, `clock=415161143`**
(observation de l'outil). Reste à comparer les résultats du programme avec
Saturnus sur une scène qui l'exploite, et à traiter séparément le DSP interne du
SCSP (réverbération).

### 68000 son : timing par opcode documenté (2026-12-14)

Le timing du 68000 son est désormais documenté et épinglé. Le cœur Mega Drive
facture la table du **manuel MC68000** (section 8) : coût de base et calcul
d'adresse effective, puis ce qui dépend des données (branche, `DBcc`, `Scc`,
décalages, `MOVEM`, `MULU/MULS`, `DIVU/DIVS`). `tests/test_saturn_m68k_timing`
vérifie les valeurs de référence (`NOP` 4, `MOVEQ` 4, `BRA` 10, `BSR` 18,
`RTS` 16, `JSR (An)` 16, `JSR abs.l` 20, `TRAP` 34, `MULU` 38 + données…).

La comparaison avec les oracles est consignée : Saturnus ne facture aucun coût
de base (0 par instruction, 2/4 cycles par accès) et son `m68k.cpp` porte le
TODO « Fix instruction timings (currently execute too fast) » ; le C68K de
Yabause ne cadence pas le 68000 son. Le défaut reste donc la table matérielle ;
aucun profil de compatibilité 68k n'est ajouté sans besoin mesuré.

### VDP1 : l'estimation d'un instantané ne suffit pas (2026-12-14)

Un compteur de durée par commande (16 cycles par fetch + 12 par ligne + pixels,
comme `vdp1_sprite.cpp`) a été instrumenté puis retiré : au moment du `PTMR`,
le rendu instantané ne voit qu'un `END` (coût 16) alors que la référence met
~16 250 cycles. La liste est donc écrite après le départ du tracé, et une durée
par commande exige un parcours de la liste au fil des cycles (fetch paresseux),
pas une estimation sur un instantané. La constante 16 250 reste en place.

### VDP1 : parcours de liste au fil des cycles (2026-12-14)

Le VDP1 ne dessine plus la liste d'un bloc avec un Draw End différé de
16 250 cycles. Il **parcourt la liste au fil des cycles**, comme Saturnus :
16 cycles par fetch de commande, puis le coût du rastériseur (12 par ligne,
1 par pixel pas-à-pas, +5 si le mode lit le mot de destination, +4 gouraud,
+16 CLUT). Le crédit est plafonné à 263 cycles par avancée, `END` lève le Draw
End (EDSR.CEF + SCU source 20), une commande invalide arrête la liste sans
interruption et `ENDR` l'abandonne. Sur le rejeu NiGHTS, les coûts par commande
reproduisent exactement l'oracle (15 580 et 3 648 pour les deux sprites).

L'échange de buffers et le démarrage automatique suivent le premier front
horizontal après le VBlank OUT (Saturnus `vbcdpending`), soit `9 × ligne`
(16 380) au lieu du saut de trame. L'IRQ `src=20` sort donc à la phase
16 381-16 384, contre 16 225-16 297 pour la référence ; l'ancienne constante de
16 250 cycles était un effet de bord qui compensait ce départ trop tôt. Les
mesures l'avaient déjà signalé : au `PTMR` la liste du rejeu ne contient qu'un
`END`, alors que la référence « met 16 250 cycles » — en réalité le Draw End est
levé tout de suite et l'interruption n'est acceptée qu'après le gestionnaire de
bordure. Le marqueur NiGHTS ne bouge pas (tick 897, `clock=415161143`).

### GB/GBC : `deepeel desync gb-boot` (2026-12-14)

Le comparateur de boot du chantier HLE GBC
([`docs/platform/gbc/HLE.fr.md`](platform/gbc/HLE.fr.md)). Il exécute un
vrai boot ROM jusqu'à la passation dans la machine m0boy, puis un second
boot sur une machine neuve — le HLE quand un build le lie, sinon une seconde
image — et compare l'état domaine par domaine (`regs`, `clock`, `io`, `ie`,
`vram0/1`, `oam`, `hram`, `wram`, état sérialisé complet) : premier domaine
et premier octet divergents. Options `--dmg-mode`, `--gba-cgb`,
`--buttons`, `--log` (trace du relevé), `--max-frames` (un boot verrouillé
est comparé à la trame de budget).

Observations de l'outil : DMG Rev 1 et CGB Rev 1 contre eux-mêmes sont
identiques, y compris l'état sérialisé ; la passation reproduit le relevé
(DMG trame 335, CGB trame 186). Le patch Gambatte 2.3 (`--gba-cgb`) passe
bien à `BC=$0100` mais **ne raccourcit pas le boot** dans notre machine
(186 trames) : l'interprétation « saute l'animation » est à revoir.

26 décembre 2026 — fenêtre de campagne : une tuile par emplacement de worker, gardée avec sa dernière image (plus de clignotement ni de tuiles qui se resserrent).

26 décembre 2026 — campagne : les runs au hasard partent d'un point commun (`start.state`, premier écran non uni de
l'attract) et martèlent Start/A pendant 600 trames ; plus de snapshot d'un écran uni ; seuls les gains d'un run
produisent des snapshots (`--snap-live`, `--snap-first`, `--tap-frames`). La fenêtre affiche un journal du superviseur.
