# SNES : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## 2026-12-30 — portage : données sonores perdues, `desync romcopy`

Le portage écrivait sur les ports du SPC700 plus vite que celui-ci ne lisait : 335 zones d'échantillons altérées
(Illusion of Time, 450 trames), image correcte. Coût de 36 horloges maître par accès à `$2140-$2143` en portage : zéro
zone altérée. Nouveaux instruments : `--aram` dans l'hôte, `deepeel desync romcopy`. L'essai de franchissement des
évènements par la seule horloge fonctionne avec ce coût, mais ne gagne rien au total (29,4 milliards d'instructions
sur trois jeux contre 29,1) : non retenu.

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

## 0.584.0 : capture SNES 4540M alignée reproduite

- `desync run` sur 4540M avec lsnes rr2-β23 et `--compat lsnes-v085` reproduit
  une capture alignée de 120 trames. Premier écart : PC S-CPU à la trame 4
  (`$…BC` vs `$…C1`). VRAM/OAM/CGRAM identiques ; les écarts WRAM sont des
  compteurs de phase (`$F1A`, `$1E6/$1E1/$1F2`), pas un état de jeu persistant.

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

## Contre-vérification de l'audit du cœur (27/12/2026)

- m0boy : LoROM au-delà de 2 Mio, fenêtres DSP-1, zone `$6000-$7FFF`, WRIO au reset, demi-teinte sur le fond en
  couleur fixe, V du SBC décimal, écritures SPC `$F4-$F7`. Détail : [snes-conformite](../../audits/snes-conformite.fr.md).
- m0boy (suite) : registres DMA à `$FF` au reset, adresse A du DMA fermée aux pages d'E/S, sauvegarde `.srm` de
  la fenêtre PC (`--save`).

## 28 décembre 2026 — coût du CPU traduit

Le profil du banc `bench_snes` (2 000 000 cycles, boucle avec RAM et JSR/RTS) a montré le coût du
répartiteur entre régions à chaque appel/retour et la division par 6 de `slow_` à chaque fetch. Les
`JSR`/`JSL` vers une région traduite deviennent des appels C directs lorsque la marge de la région
appelée tient dans celle de l'appelant, avec reprise directe sur le site de retour après vérification
`SNES_RESUMED` (et repli sur le répartiteur si le contexte ou la pile ne correspondent plus) ; la
reprise utilise l'adresse de l'instruction suivante (`in.next`, et non l'adresse empilée) pour que le
`RTS`/`RTL` revienne dans la région appelante. `SNES_FETCH_AT` lit le quotient et le reste par 6 dans
une table bornée, avec repli sur la division générale. Le hash du banc reste identique à `--interp`.
Mesure : 80,52 → 59,43 instructions hôte par instruction invitée avec le script (sans LTO : 83,61 →
61,16). `snes_recompilation_total` (2 048 cas), `snes_native_end_to_end` et `snes_port_end_to_end`
restent verts.

## 28 décembre 2026 — 6502-1b : dépassement d'échéance, événements et spin BRA

Le témoin `b54d0a91` dépassait l'échéance de 20 000 000 cycles de 11 cycles (`$801C` contre `$8010`)
parce que le mode rapide, qui ne contrôle qu'aux étiquettes, recevait une marge de fenêtre limitée à la
plus chère instruction au lieu du segment entier entre deux contrôles ; le même trou faisait diverger
la fixture HDMA/lectures `$4212` en mode rapide. La marge porte sur le segment ; de plus, `BRA *` ne
facture plus deux fois sa récupération d'opérande avant `SNES_SPIN`, ce qui supprime un écart d'une
trame/cycle sur le scénario audio SPC/DSP. Les échéances voisines (1..600, 2M, 20M), les scénarios
précis/rapide et le son concordent maintenant sans filtrage avec `--interp` ; le banc reste à 59,44 /
831,68. Captures `desync syncpoints` et limites : [RECOMPILATION-6502](../RECOMPILATION-6502.fr.md).

## 30 décembre 2026 — instruments du portage sonore (étape 0)

Le plan [PLAN-PORTAGE-SON](PLAN-PORTAGE-SON.fr.md) juge le portage à l'oreille ; cette étape donne à
chaque producteur la matière de `desync audible` :

- **Runtime m0boy** : sink `dsp_write` (une seule entrée, `snes_dsp_write`) et sink `frame_flip` au
  wrap de scanline 0. Aucun des deux ne touche au chronométrage : le fidèle reste bit-identique
  (trace DRP1 du harnais identique à l'octet avant/après les sinks).
- **Hôtes m0boy** (`snes_host`, fenêtre `snes_pc`) : avec `DEEPEEL_REF_PIPE`, une trame DRP1 portant
  « audio » (les échantillons stéréo de la trame) et « events » (les écritures DSP en rangées de
  16 octets, genre 4). `desync ingest --aligned` en fait la référence `.dsy`. La fenêtre générée
  sans `SNES_TRACE` ne porte que « audio » (les sinks sont derrière le gate, cf. `fb184b5e` de
  m0boy) — à lever à l'étape 2 si la preuve du portage veut ses écritures.
- **Machine deepeel** : domaines `audio` (vue : les échantillons de la dernière frontière de trame,
  collectés à la capture d'après le marqueur de `frame_flip`) et `events` (les écritures depuis la
  frontière). Étiquettes : `sound,pcm` et `sound,reg,time`.
- **`desync audible --shift N`** : juge la trame f de A contre f+N de B — la mesure « fidèle contre
  fidèle décalé d'une trame » devient une commande. Sur Actraiser (600 trames) : niveau 0,452 et
  spectre 0,7066 au pire — les tolérances par défaut (0,15 / 0,95) ne confondent pas un glissement
  d'une trame.
- **Références** : `tools/snes_sound_ref.py DEEPEEL SNES_HOST --frames 600 --out DIR ROM...`
  régénère les références des cinq jeux (rien de versionné ; les images restent hors dépôt).
  Générées sur Actraiser, Illusion of Time, Terranigma (Quintet), Dr. Mario et Yoshi's Island
  (Nintendo) : 600 trames chacune, de 4 fenêtres audibles (Terranigma, l'amorçage est calme) à 115
  (Dr. Mario), et 41 135 à 54 089 écritures DSP (22 à 86 registres).

Comparaison croisée deepeel contre harnais sur Actraiser : écritures identiques (52 605, zéro trame
d'écart) ; le PCM de la capture deepeel porte un enregistrement de phase (son enregistrement 1 est
l'état d'amorçage, le harnais commence à la première trame émulée) — le croisement se lit avec
`--shift 1` et tombe alors à niveau 0,000, spectre 1,0000. Les comparaisons de la preuve (fidèle
`--interp` contre portage) viennent du même producteur m0boy et s'alignent sans décalage.

Le piège du plan (l'attente du pilote sur les ports) est hors de l'étape 0 : rien n'y a été touché.

## 30 décembre 2026 — découverte du pilote SPC700 (étape 1)

Le plan [PLAN-PORTAGE-SON](PLAN-PORTAGE-SON.fr.md) veut, pendant la couverture, les blocs transférés vers l'A-RAM,
les adresses exécutées, les points d'entrée, les sauts indirects et les réécritures, avec une empreinte de pilote.

- **m0boy** (`snes.h`, `snes_smp.c` 6de7b665 + 6d96d286) : sinks `smp_exec` (boucle à dette, boucle de commit,
  lanceur compat, modèle IPL), `smp_store` (posé avant l'écriture, l'octet précédent lisible) et `smp_ind`
  (`JMP (abs+X)`). Le fidèle reste bit-identique : trace DRP1 Actraiser contre la référence de l'étape 0,
  52 605 écritures, niveau 0,000, spectre 1,0000.
- **deepeel** (`src/mach/snes_machine.c`) : provenance par octet (anneau des écritures `$2140-$2147` avec origine =
  dernière lecture ROM de valeur égale, repli sur un anneau des lectures ROM pour les protocoles à compteur), points
  d'entrée (sortie d'IPL, cibles indirectes), sauts indirects, réécritures de code, hook `report_extra` sur
  `DpMachine` appelé après le rapport générique.
- **Empreintes** : code = fnv1a64 des octets de la ROM des plages d'origine des octets exécutés (octets seuls dans
  le hach : la place dans la ROM, le découpage et les échantillons ne comptent pas) ; upload = fnv1a64 de l'ombre
  des stores. **L'ombre `spx_bytes` est la leçon de l'étape** : la RAM au moment du rapport appartient à la dernière
  fourche de l'exploration, pas au pilote — la première exportation n'a sorti que des zéros.
- **`--spx F`** (hook `export_extra`) : empreinte, entrées, sauts indirects, et par plage exécutée contiguë une ligne
  `code début fin fnv1a64 <octets>` (pad de 3 octets, octets de l'ombre). Format `spx-driver v1`, rien de versionné.

Sur les cinq jeux (`deepeel snes explore ROM --attract-frames 1800 --attract-min 600 --attract-stall 600
--max-total 20000000 --cov f.cov --spx f.spx`, ~2 min par jeu) : 83/84/82 % d'adresses exécutées rattachées sur les
Quintet, 46 % (Dr. Mario) et 63 % (Yoshi's Island) — le reste est nommé et expliqué dans le rapport (IPL matériel,
octets de protocole, écrit par le S-SMP, RAM initiale exécutée : cascade BRK de Dr. Mario à travers `$74D0-$CFFF`,
code de canaux régénéré de Yoshi's Island). Entrées : `$0400`/`$0300` par `JMP ($0000+X)` après l'IPL sur les cinq.
**Le pilote n'est pas partagé tel quel entre les trois Quintet** (2 888 / 3 018 / 2 965 octets de code, cinq
empreintes différentes). Terranigma téléverse son propre boot sur `$FFC0` : ces adresses sont rattachées, le reste
IPL ne les compte plus (correctif de comptage, 762+29+137=928).

Écarts laissés ouverts : réécritures saturées (anneau de 64, 769 à 59 665 jetées selon le jeu — rapportées ;
l'ombre d'octets portant la valeur finale, rien dans la traduction n'en dépend) ; blocs de provenance fragmentés à
l'octet (6 129 blocs Actraiser — le rapport liste, l'émetteur de l'étape 2 décidera de son propre groupement).
La suite (étape 2, m0boy) est dans le plan ; le fidèle reste l'oracle, la construction deepeel ne définira jamais
`SNES_SMP_NATIVE`.

## 30 décembre 2026 — SPC700 traduit en C (étape 2)

m0boy `6d6e8eed`. L'émetteur (`recompiler/src/system/snes/spx_emitter.cpp`, lancé par `m0recomp --spx F`) lit le
`spx-driver v1` de deepeel et écrit `snes_smp_gen.c` dans le projet généré : une fonction C par suite d'instructions
voisines, la sémantique de l'interpréteur (macros et aides partagées dans `snes_smp_gen.h`), registres en locales,
commit par instruction, sortie sur budget, chaîne, transfert non suivi ou garde. Le dispatcher (`SNES_SMP_NATIVE`
dans `snes_smp.c`, que le fidèle ne définit jamais) entre quand le pc tombe sur une région aux octets intacts ;
l'accès port rend la main par le `setjmp` de l'interpréteur, l'instruction rendue est retentée à son début.

- Garde : `snes_smp_gen_touch` sur tout store en A-RAM (préfiltre des plages), bail par instruction, re-hachage
  fnv1a64 paresseux — Yoshi's Island (code de canaux régénéré) retombe dans l'interpréteur et remonte seule quand le
  jeu réécrit les octets.
- Base de rendement `smp_yield_base2` posée à chaque étiquette : la dette du rend se charge depuis le début de
  l'instruction qui rend (sans elle, +53 M d'horloges de dérive sur Actraiser).
- Longueurs d'instructions auditées complètes contre les lectures d'opérandes de l'interpréteur (les formes dp 2
  octets, `E7`/`F7`, les décalages accumulateur 1 octet, `MOVW dp,YA` idle?4:5 corrigés) ; cibles des branchements
  3 octets (rel à pc+2) et des `3F`/`5F` calculées à la découverte.

Fidélité — `m0recomp --system snes ROM --target desktop --output DIR --spx F.spx`, exécution
`DEEPEEL_REF_PIPE=p.bin DEEPEEL_SNES_APU_TRACE=t.tr host --frames 600`, `deepeel desync ingest p.bin o.dsy
--aligned`, `deepeel desync audible fidèle.dsy o.dsy` — les cinq jeux à l'octet (niveau 0,000, spectre 1,0000,
écritures apparées à 0 trame) ; Actraiser de plus à trace O identique et cycles identiques (41 282 293). Part
interprétée (`s-smp: …` du harnais) : Actraiser 13,8 %, Illusion of Time 12,0 %, Terranigma 95,9 % (code de canaux
régénéré : la garde fait son travail), Dr. Mario 22,8 % (cascade BRK dans la RAM initiale), Yoshi's Island 14,8 %.

Essai différentiel aléatoire `tests/test_snes_spx_random.py` (enregistré `snes_spx_random` dans CTest, sans jeu il
ne fait rien) : référence sans `--spx` (tout interprété), `--spx` complet, et éclaircis (moitié au hasard des plages
laissée à l'interpréteur) doivent imprimer la même ligne `frames=`. PASS Actraiser + Dr. Mario, 60 trames, graine 1.
Écarts du jour : le premier passage du test a buté sur le script lui-même (driver déposé dans le dossier projet que
m0recomp nettoie avant lecture) ; et le message de commit annonce 1,3 % pour Actraiser — c'est le chiffre faux d'une
mesure intermédiaire, la part vérifiée est 13,8 % (cf. plan, tableau de l'étape 2).

## 31 décembre 2026 — Synchronisation aux ports, +36 retiré (étape 3)

m0boy (snes_smp.c, snes.c, snes_cpu.c) et deepeel 0.626.0 (`desync dedup`). Le +36 horloges par accès port
(`snes_gen_port_time`) est supprimé : une fois l'étape 2 exacte, le portage au pas du fidèle est à l'octet près sans
aucune compensation — le réglage mesuré du 30 décembre était devenu de la sur-compensation pure. L'oracle « aucune
valeur perdue » : `DEEPEEL_SNES_SPC_PORTREADS` (quatre octets par lecture de `$F4-$F7` : port, valeur, pc du lecteur)
des deux moteurs, comparés par `deepeel desync dedup` (flux bruts, doublons consécutifs exclus, verdict exact).
Transferts : `--aram` 450 trames des deux hôtesses + `deepeel desync romcopy ROM REF CAND` sur les cinq jeux.

- La coroutine aux ports est écrite et mesurée, et reste derrière `DEEPEEL_SNES_SPC_PARK` (hors par défaut) :
  `smp_park_note` reconnaît l'attente (même instruction/port/valeur deux fois), `snes_smp_coro_grant` (sur chaque
  accès `$214x`) court le pilote jusqu'au parc contre la seule dette murale, sans inventer de temps. La mesure
  Actraiser a rejeté les variantes actives : la fenêtre (côté écriture comme côté lecture) fait consommer au pilote
  sa passe de planificateur en avance — ~0,07 % des lectures se réordonnent, le son glisse (audio_hash différent) ;
  rejouer les boucles d'attente en bloc perd les instructions du corps sans note. Un pilote à planificateur timer ne
  parc jamais sur le port ; le pas du fidèle est exact à l'octet. Le réveil attend les pilotes qui parquent sur port
  et le modèle par blocs des étapes 4-6.
- Écarts de la session : les appels du grant étaient sous `#ifdef SNES_PORT` dans `snes.c`, qui ne voit jamais cette
  macro (`snes.h` ne tire pas `snes_config.h`) — compilaient hors, `grants=0` silencieux ; l'entrée de
  `smp_run_master` réécrivait `smp_park_mode` à chaque appel et annulait la fenêtre du grant ; une version de la
  fenêtre doublait l'avance (sync murale + don de 2048 ticks) et l'SPC courait ~700 fois trop vite (1,54 G de cycles
  SPC en 130 trames) ; l'écriture d'un tableau d'observé appendait au lieu de réécrire (39 Mo de vidages A-RAM). Le
  lien LTO deepeel a débordé deux fois le quota tmpfs (/tmp en usrquota) — caches ~/.cache et arbres /tmp libérés.
  La reconstruction de deepeel pendant la matrice de validation a remplacé le binaire sous ses appels — drmario,
  La reconstruction de deepeel pendant la matrice de validation a remplacé le binaire sous ses appels — drmario,
  terranigma, yoshisland rejoués ensuite. Le tuyau DRP1 a sa course : `desync ingest` lancé avant l'hôtel perd le
  mkfifo quand le fopen de l'hôtel crée le fichier d'abord — l'ingest lit un fichier en croissance et s'arrête aux
  premières trames ; les .pipe bruts restent complets, ingest et audible rejoués après coup.

Résultats (600 trames) — les cinq jeux, portage contre fidèle du même m0recomp : `frames=` à l'octet (cycles,
hashes run/image/audio identiques), audible dans la tolérance (niveau 0,000, spectre 1,0000, écart 0 trame ; 4 à
115 fenêtres audibles, 41 135 à 54 089 écritures apparées sur 22 à 86 ports), lectures du pilote égales doublons
exclus (`desync dedup`, de 486 719 à 968 055 octets gardés, mêmes doublons des deux côtés), `romcopy` sans zone
altérée. Part S-SMP interprétée après le retrait du +36 : 11,7 % (Actraiser), 11,8 % (Illusion of Time), 22,4 %
(Dr. Mario), 95,0 % (Terranigma), 14,4 % (Yoshi's Island).

## 31 décembre 2026 — DSP par blocs (étape 4)

m0boy (snes_dsp.c, snes.h, generator.cpp). `SNES_DSP_BLOCK`, posé par `--snes-port` dans la config générée
(jamais chez le fidèle) : les échantillons dus se rendent d'un coup à la borne suivante — un pli par échantillon
(`dsp_sample_fold`, les 32 phases du chart inlinées avec le numéro de phase littéral, les mêmes opérations dans
le même ordre) remplace 32 appels de `snes_dsp_clock` et leur aiguillage. La dette (`machine.dsp_block_owed`,
portée par les instantanés) est vidée avant chaque accès `$F2/$F3` et au bord de trame : écritures de registres
datées à l'échantillon, `ENVX`/`OUTX`/`ENDX` répondent aux bornes, l'écho tombe avant la vidange de la trame.
`snes_dsp_echo_hit` nomme la fenêtre d'écho (posée, hors du chemin : aucun pilote des cinq ne relit la fenêtre
en trame — la garde s'ajoutera le jour où un pilote le fait). Les cycles SPC ne bougent pas (identiques à
l'étape 3 sur les cinq jeux), l'image A-RAM non plus ; l'audio glisse dans la tolérance.

- Écart de la session : sans `__has_include("snes_config.h")`, `snes_dsp.c` ne voyait jamais la macro — le code
  bloc compilait hors et la première mesure courait encore le grain (audio_hash identique au fidèle, signe
  révélateur). Leçon de l'étape 3 (`#ifdef SNES_PORT` mort dans snes.c) réapprise ; les symboles se vérifient
  au `nm` avant chaque mesure maintenant.
- Écart d'outillage : le premier balayage a perdu le rendez-vous du tuyau trois fois de suites — l'hôtel sans
  `DEEPEEL_REF_PIPE` dans son environnement (run muet de 2 s, .dsy de 13 octets, ingest « producer silent »
  300 s), puis l'ingest lancé avant l'hôtel qui crée le fichier avant le mkfifo. Le motif retenu : l'hôtel écrit
  un fichier plein, l'ingest le lit après coup — zéro course.
- Écart ctest : `dos_desync` échoue sur master pour une cause préexistante (le m0recomp embarqué de deepeel ne
  copie pas `dos_mz.h`, drift de templates) — hors du périmètre desync, à reprendre à la passe de tests finale.

Mesures : `desync audible` dans la tolérance sur les cinq jeux contre les références fidèle de l'étape 0
(niveau 0,044 au pire, spectre 0,9927 au pire, écritures apparées à zéro trame) ; part du DSP dans le temps
d'exécution (perf, 400 trames) : 12,01 % → 4,95 % sur Actraiser (÷2,4 — la porte du plan, « au moins divisée
par deux », est tenue), et 2,21 % (Dr. Mario), 3,03 % (Illusion of Time), 2,92 % (Terranigma), 2,46 %
(Yoshi's Island) à blocs.

## 31 décembre 2026 — transferts directs (étape 5)

La porte de l'étape (« mémoire du SPC700 identique après chaque transfert, plus aucune attente de port pendant »)
est tenue par la forme preuve : la reconnaissance des boucles d'attente — déjà générique depuis l'étape 3
(`smp_skip_port_poll`, `CMP dp,#imm` + `BNE`/`BEQ` sur soi-même sur `$F4-$F7`) — devient mesurable, et
l'identité des transferts se mesure après coup sur les cinq jeux. Le récepteur avide écrit d'abord (arrêt de
l'S-SMP à l'entrée de l'attente, réveil à l'écriture du 65816 pour que le récepteur consomme à l'accès) a été
mesuré et retiré :

- Ce qu'il atteignait : A-RAM trames 30/60 = 0 octet contre le fidèle, `romcopy` 0 zone, image identique,
  cycles SPC +3 sur 600 trames, cycles par trame identiques au fidèle sur 200 trames.
- Ce qui le cassait : `desync audible` DIFFERENT à la trame 133 (« 1 windows with another number of samples »,
  niveau 1.000, spectre 0.0000) — le réveil exécute les instructions du récepteur en avance, leurs tops avancent
  `dsp_acc` en avance, un échantillon DSP franchit le bord de trame. Pas un problème de temps SPC : un problème
  de place de l'échantillon. La leçon de l'étape 3, mesurée une seconde fois : on ne réordonne pas un pilote
  planifié par l'horloge.
- La règle desync : l'outil a remonté le cas seul, génériquement (la fenêtre « another number of samples ») —
  aucun enrichissement nécessaire. Retrait par `git checkout` ; la mesure reste la trace (cycles 41282296,
  run_hash `9030acbf`, audio_hash `053c8dbb`, image_hash `4a94638c`).

La forme retenue (poussée : `snes_smp.c`) : compteur `smp_stat_pollskips` incrémenté là où `smp_skip_port_poll`
facture k itérations en lot (`debt -= k*iter`) — l'attente est chargée au prix fidèle, jamais exécutée
littéralement ; colonne `skips=` de la ligne `SPCCORO` (`DEEPEEL_SNES_SPC_STATS=1`). Le fidèle n'exécute jamais
le chemin.

Commandes : hôtes portage regénérés (`m0recomp --system snes ROM --target desktop --output DIR --snes-port
--spx PILOTE`, `nm` vérifiant `smp_stat_pollskips` avant mesure), hôtel avec
`DEEPEEL_SNES_SPC_STATS=1 DEEPEEL_REF_PIPE=fichier` puis `desync ingest fichier out.dsy --aligned` après la
sortie de l'hôtel (le motif sans rendez-vous de l'étape 4), `desync audible` contre les références fidèle de
l'étape 0, `--aram` trames 30/60/600 fidèle contre portage, `desync romcopy ROM ref cand`.

Mesures (600 trames, contre les hôtes fidèle de l'étape 3) : skips 34 383 (Actraiser), 2 480 (Dr. Mario),
5 647 (Illusion of Time), 29 435 (Terranigma), 6 206 (Yoshi's Island) — posés au boot (signature puis
transfert), figés ensuite ; cycles SPC/k/pc identiques au fidèle sur les cinq (41282293/02/a948,
34775457/80/8d42, 41649865/82/8051, 41653118/86/8009, 40766887/00/80f1) ; A-RAM trame 30 et 60 (Actraiser),
trame 60 (quatre autres) identiques ; audible dans la tolérance sur les cinq (niveau 0,044 au pire, spectre
0,9929 au pire, écritures apparées à zéro trame) ; `romcopy` 600 : 0 zone ROM altérée partout (Yoshi's Island
0 octet ; les autres, du workspace à la phase de temps près — la classe que la tolérance audible couvre).

Écarts : le tmpfs partagé a saturé son quota en plein balayage — deux générations mortes sur « Débordement du
quota d'espace disque » (même `pwd` échouait), diagnostic par `df`/`du`, arbres de projets passés libérés,
hôtes de référence déplacés dans `/tmp/e5-hosts`, dumps `.aram` et journaux gardés. Leçon : l'espace de /tmp
est une ressource du plan — le balayage regénère tout, ne garder que les binaires et les mesures.

## 31 décembre 2026 — remesure du son natif, pause

deepeel ec76fc14. m0boy main était en retard de 16 commits, avec les fichiers SNES de f21cf0c7
déjà dans l’arbre. Reprise locale exacte 91c0a04e puis correctifs 5a99d443. Réconcilier main avec
origin/main avant publication, sans écraser les travaux Mega Drive. Aucun push à cette pause.

Sur les trois Quintet, `desync audible` a détecté une rupture avec le récepteur publié. La lecture
spécialisée sautait l’opérande. Elle passe maintenant par SMP_P8 et SMP_RD. L’export Dr. Mario contient
une longue plage de zéros. La compilation déroulée a été interrompue sous pression mémoire. Une boucle
native par région de NOP ramène le C généré de 47 à 3,6 Mio en conservant les entrées et les pas.

Reproduction depuis memscan, après reconstruction de deepeel, m0recomp et du harnais fidèle.
Les ROMs sont hors dépôt, les trois SMC dans ~/Téléchargements et les deux SFC dans ../m0boy/roms/snes.
Utiliser un répertoire neuf sur le volume Windows et TMPDIR dans build (quota de /tmp atteint).

```sh
python3 tools/snes_sound_ref.py build/deepeel ../m0boy/build/bin/snes_host --frames 1800 --out "$refs" "${roms[@]}"
bash tools/snes_sound_port.sh build/deepeel build/bin/m0recomp "$refs" "$out" "${roms[@]}"
```

Cette session a utilisé le générateur puis recompilé directement l’émetteur SPX et remplacé les sources
corrigées dans les projets temporaires. Reconstruire m0recomp pour intégrer les derniers changements.
Le script regroupe les commandes et refuse une référence de 600 trames. Captures dans
`/run/media/m/Windows/snes-son/mesure-spx-1800/<jeu>/fixed.dsy`, références dans `/tmp/s6pc/ref`.
Résultats détaillés dans le [plan](PLAN-PORTAGE-SON.fr.md). Quatre jeux conformes, toutes leurs écritures
DSP à la même trame. Terranigma reste divergent, y compris avec une garde par plage testée séparément.
Pas de validation à l’oreille, de suite complète ni de shunt CPU à cette étape.

## 31 décembre 2026 — Terranigma, appels vectorisés SPC700

Depuis deepeel d83c3799 et m0boy 5a99d443, même export SPX et même DSP que la mesure précédente.
Avec `snes_smp_gen_lookup` forcé à −1, les 9 277 863 pas interprétés donnent 179 695 écritures conformes.
Sur 55 trames, limiter temporairement les entrées natives par PC et comparer chaque capture par
`deepeel desync audible` avec celle sans entrée native. La dichotomie sur la borne haute passe à $0347,
échoue à $0348. L’entrée $0348 seule suffit à reproduire le défaut. La région enchaîne un MOV immédiat
et TCALL 6. Le générateur comptait les huit cycles sans effectuer l’appel. m0boy 00670bc9 émet
SMP_CALL avec lecture dynamique du vecteur pour les seize variantes.

Recompiler l’émetteur SPX puis régénérer le C depuis game.spx, relier aux autres objets du projet
sans limite de PC. Essai local via `bash build/tcall.sh` (temporaire), SDL factice, sans rendu.
Sur 1 800 trames, 8 229 887 pas traduits, 1 047 976 interprétés. Même hash audio 3058e6f5 que
l’interpréteur, 179 695 écritures sur 60 registres à la même trame que le fidèle. Les 414 111 lectures
comptées ne constituent toujours pas un shunt. Pas de nouvelle mesure des quatre autres jeux.
Le binaire m0recomp reste à reconstruire. Le rebase m0boy reste bloqué par les modifications
locales hors SNES. Fetch effectué, ne pas écraser le travail Mega Drive. Pause avant Actraiser.

Après reconstruction de deepeel, `desync audible` sur la référence et l’ancien fixed.dsy signale
automatiquement la trame 18, registre $6D, écriture 0 (code retour 1), avant $0D aux trames 20/22.
Même commande avec build/tcall.dsy conforme (code retour 0).

## 31 décembre 2026 — Actraiser, écho direct 8 bits (m0boy 5adb72b8)

m0recomp reconstruit avant et après depuis 00670bc9. Sur la couverture existante, 2 965 instructions
65816 et 401 régions. Six boucles CMP $2140 / BNE en mode 8 bits sont fusionnées, dont deux précédées
d’un STA direct. Le point de reprise reste la comparaison. Les autres motifs et largeurs gardent le bus.
L’API échange les octets avec la boîte aux lettres du pilote au même instant que le bus. Le décodage
des commandes reste observateur. Aucune avance du SPC, aucun remplacement des transferts 16 bits.

Sur 1 800 trames sans rendu, SDL factice, 35 envois et 89 643 lectures directes dont 30 163 échos
concordants. Avec `--io-log /dev/null`, zéro accès direct. Témoin avant modification, chemin direct et
repli ont les mêmes empreintes run ec719440, image e5c51dc5, audio aef3ad51. `desync audible` confirme
175 411 écritures DSP sur 86 registres à la même trame, écart de niveau nul et spectre 1,0000.
8 520 883 pas SPC traduits et 903 797 interprétés. Mesures locales dans build/s7base et build/s7test.

**Échec face au fidèle** avant et après modification. Première écriture divergente à la trame 7,
$0C, puis niveau hors tolérance à la trame 117. La mesure sans couverture CPU reste distincte.
Prochaine expérience dans le [plan](PLAN-PORTAGE-SON.fr.md).

Reproduction avec game.cov et game.spx de la campagne précédente et référence dans /tmp/s6pc/ref.
Générer avec `--snes-port --coverage game.cov --spx game.spx`, CMake sans LTO, Release -O1, -j2.
Pour régénérer aussi la couverture, le script accepte désormais la commande suivante (syntaxe vérifiée,
étapes de comparaison exécutées séparément, retour non nul attendu face au fidèle).

```sh
SNES_CPU_COVERAGE=1 bash tools/snes_sound_port.sh build/deepeel ../m0boy/build/bin/m0recomp "$refs" "$out" ~/Téléchargements/Actraiser.smc
```

Pas d’écoute ni de suite complète. Rebase deepeel effectué. Rebase m0boy bloqué par des modifications
locales hors SNES, aucun push. Pause.

## 31 décembre 2026 — Actraiser, avance au démarrage du portage CPU

Base deepeel c1f489d5, m0boy 5adb72b8 inchangé. Comparaison par lots de couverture avec
le même game.spx. Référence courte reconstruite avec snes_host --interp --no-render --frames 200,
DEEPEEL_REF_PIPE, puis desync ingest --aligned. Sur les projets de mesure, seul snes_gen.c
est recompilé à -O0 et relié aux objets communs -O1. Avec desync audible --ports 0c,
la première écriture de valeur $60 arrive à la trame 19 en fidèle, 7 pour la seule page
$02:C3xx (63 instructions), 13 pour chacune des deux boucles prise isolément. Il s’agit
d’effacements WRAM sans décompte de cycles dans le portage. La seule page $02:99xx
avec 76 659 interrogations directes donne 19. Ces mesures concernent le premier envoi DSP.

Contre-épreuve sur 1 800 trames, couverture complète sauf $02:C3xx, référence /tmp/s6pc/ref.
desync audible donne le premier écart hors tolérance à la trame 23 ($0D, écriture 25),
niveau 1 et spectre 0 à 117. Les 89 657 accès évités ne rétablissent pas la chronologie.
Aucun changement du pilote ou de l’horloge dans cette étape.

Reproduction longue avec le nouveau filtre de tools/snes_sound_port.sh, prioritaire sur
SNES_CPU_COVERAGE. Pour isoler chaque boucle, ne garder qu’une des alternatives de la regex.
La sélection retient tous les contextes du PC, les lignes sans PC et le SPC complet.

```sh
SNES_CPU_PC_RE='^02c3(d[0345]|e[2567])$' bash tools/snes_sound_port.sh build/deepeel ../m0boy/build/bin/m0recomp "$refs" "$out" ~/Téléchargements/Actraiser.smc
```

Après reconstruction (TMPDIR=$PWD/build/s6tmp cmake --build build --target deepeel -j2),
desync audible signale automatiquement le sens et l’amplitude du premier décalage à valeur
identique et compte les ports présentant cette même paire de trames au même rang dans A et B.
Vérifié sur 14 ports, avance de 6 puis 12 trames, retard de 12 en inversant les captures,
référence contre elle-même conforme. bash -n et filtre testé (12 entrées). Commande longue
ci-dessus non rejouée intégralement. Pas d’écoute ni de suite complète. Rebase deepeel à jour,
m0boy toujours bloqué par les modifications locales hors SNES. Aucun push. Pause.

## 2026-12-31 — cycles des effacements WRAM en portage, m0boy 3703fec9

Depuis deepeel 4311998e, reconstruction avec TMPDIR=$PWD/build/s6tmp et
`cmake --build ../m0boy/build --target m0recomp -j2`. Le générateur conserve les débits
fidèles de STZ $0000,X, INX, INX, BNE vers STZ en contexte 16 bits DBR $7E ou $7F.
Si le coût maximal de la prochaine instruction dépasse la fenêtre disponible, le dispatcher
l’exécute une fois dans l’interpréteur. Aucun ajustement du temps SPC.

Actraiser, SDL factice, sans rendu, couverture et SPX du jalon précédent. Filtres PC
`^02c3d[0345]$`, `^02c3e[2567]$`, puis leur union. Sur 200 trames, desync audible
contre le fidèle donne dans les trois cas 11 959 écritures sur 58 ports sans décalage,
niveau maximal 0,001, spectre minimal 1,0000. Projets temporaires dans build/s9.

Avec toute la couverture, `bash build/s9/run all 1 1800` puis
`build/deepeel desync audible /tmp/s6pc/ref/Actraiser.dsy build/s9/all.dsy`.
35 envois et 89 650 lectures directes. Avec --frame-tol 0, $0C trame 20 contre 19.
En tolérance normale, premier écart $0D rang 25 trame 26 contre 23, même retard sur
9 ports. Puis $00 trame 128 contre 147. Niveau maximal 1, spectre minimal 0.
Pas d’écoute ni de suite complète. Rebase deepeel à jour, m0boy bloqué par les
modifications locales hors SNES. Commits locaux, aucun push. Pause.

## 2026-12-31 — cadence des acquittements son directs, m0boy 820317e4

Depuis deepeel 72c7ca6e, Actraiser sur 200 trames, mêmes exports et référence que précédemment.
Filtres SNES_CPU_PC_RE avant correction, premier écart hors tolérance avec desync audible.
La page ^02c3 donne $5C trame 59, ^02(c3|99) et ^0299 donnent $0D trame 53.
^029a seule reproduit $0D rang 25 trame 23 contre 26, même résultat en repli forcé.
^029a6[25] seul donne $0C trame 21 contre 19. ^029a4[ad] et ^029a(ae|b1) seuls conformes.

SNES_SOUND_ACK conserve les cycles de CMP et BNE, relit la boîte aux lettres dans la même
fenêtre CPU et délègue une instruction à l’approche d’un événement. Fusion possible aussi
en fin de région. Reconstruction avec TMPDIR=$PWD/build/s6tmp et
`cmake --build ../m0boy/build --target m0recomp -j2`. Essais locaux build/s9/testack,
SDL factice sans rendu. ^029a6[25] donne 29 950 lectures directes, 11 959 écritures DSP
synchrones sur 58 ports. Premiers écarts pour ^029a à 69 ($0D rang 229, 92 en portage),
^0299 à 63 et ^02(c3|99|9a) à 59. Les quatre essais concordent avec --io-log /dev/null.

Couverture complète, 1 800 trames. `build/deepeel desync audible build/s9/ackbus.dsy build/s9/ackall.dsy`
donne 174 767 écritures synchrones sur 78 ports, niveau 0, spectre 1, audio_hash 650fcf1a.
35 envois et 309 829 lectures directes contre 89 650 lectures auparavant. Le coût augmente
en nombre de lectures. La commande de haut niveau reste à traduire.
Avec /tmp/s6pc/ref/Actraiser.dsy en A, $0C synchrone à 19, premier écart hors tolérance
$5C rang 256 ($00 contre $FF à 56), puis $00 à 124 au lieu de 147 (128 avant).
Niveau maximal 1, spectre minimal 0. Pas d’écoute ni de suite complète.
Rebase deepeel à jour, m0boy bloqué par les modifications locales hors SNES. Aucun push. Pause.

### 31 décembre 2026 — Durée des copies indexées vers WRAM (m0boy 9fd84254)

Actraiser, SDL factice sans rendu. Avec 820317e4, couverture ^02c3(7e|82|86|87|8a)$
seule, desync audible relève $5C à 59 et $00 à 143 contre 147. ^02c3(c3|c6|c7|c8|cb)$
reste conforme. Le traducteur conserve maintenant les cycles de LDA long,X, STA long,X
vers WRAM, INX, CPX immédiat, BNE arrière (A8, X16), avec les mêmes contrôles
d’événements que pour STZ. Aucun PC de jeu dans le traducteur.

Reconstruction avec TMPDIR=$PWD/build/s6tmp et cmake --build ../m0boy/build --target m0recomp -j2.
Essais locaux bash build/s9/testten, filtres CPU ci-dessus sur game.cov et même game.spx.
Sur 200 trames, 11 959 écritures synchrones pour la copie, à une trame près pour ^02c3.
Avec ^02(99|9a), premier écart $5C rang 382 à 63, à 62 avec ^02(c3|99|9a).
Les quatre sélections concordent avec le bus forcé par --io-log /dev/null.

Sur 1 800 trames, build/deepeel desync audible build/s9/tenbus.dsy build/s9/tenall.dsy
donne 174 751 écritures synchrones sur 78 ports, audio_hash 458a169a dans les deux cas.
Avec /tmp/s6pc/ref/Actraiser.dsy en A, premier écart $5C rang 320 ($00 à 60 contre
$FF à 59), $00 à 126 au lieu de 147 (124 avant), niveau 1 et spectre 0 à 125.
Pas d’écoute ni de suite complète. Rebase deepeel à jour, m0boy bloqué par les
modifications locales hors SNES. Aucun push. Pause.

### 31 décembre 2026 — Écho 16 bits et coût du bus (m0boy 04756531)

CMP absolu $2140 suivi de BNE arrière, A16. Lecture basse puis haute avec synchronisation
et observation par octet, cinq cycles avant branchement. Compteurs par octet.
Reconstruction m0recomp -j2, essais locaux build/s9/wtest. Le test synthétique widecheck.c
simule une différence sur le seul octet haut puis l’égalité et un arrêt avant BNE.
Sur 200 trames, ^0299(ea|ed)$ reste synchrone (11 959 écritures), ^0299 et ^02(99|9a)
divergent du fidèle sur $5C à 63. Contrôles bus forcé conformes.
Sur 1 800 trames, desync audible widebus.dsy wideall.dsy donne 174 751 écritures
synchrones sur 78 ports. 34 envois et 417 374 lectures directes. Avec le fidèle en A,
$5C rang 320 à 59 contre 60, $00 à 126 contre 147, PCM toujours divergent.

Chronométrage local build/s9/bench, Actraiser_host -O1 --frames 1800 --no-render,
SDL factice, sans capture ni --io-log. Même code généré, variante bus obtenue en
recompilant seulement snes_cpu.c avec retour immédiat par snes_gen_port_rd_s ou
snes_gen_port_wr_s dans snes_gen_sound_access, puis réédition des liens.
Temps mural du processus, huit passages par variante en ordre alterné, deux premiers
écartés. Médianes bus/direct 9fd84254 1,4856/1,4525 s (−2,2 %), 04756531
1,5082/1,4957 s (−0,8 %). Hash 458a169a partout. Plages finales 1,476–1,550 s
et 1,470–1,508 s. Gain incertain, aucune mesure du coût isolé du SPC ni du gain
global face au mode fidèle. Pas d’écoute ni de suite complète. Rebase deepeel à jour,
m0boy bloqué par les modifications locales hors SNES. Aucun push. Pause.

### 31 décembre 2026 — Envois directs 16 bits (m0boy bbe4e846)

Actraiser, couverture CPU et SPX, SDL dummy sans rendu. Avec 04756531, les filtres
PC ^0299(d[ef]|[ef].)$ et ses deux parties séparées avant/après $99F0 passent
sur 200 trames (11 959 écritures, 58 ports, mêmes trames). Quatre STA absolus
traduits en envois directs sans point d’entrée n’augmentent pas le compteur.
À ce stade ^0299[c-f].$ passe, ^0299[b-f].$ diverge sur $5C, rang 382, trame 63.

Après reconstruction de m0recomp (-j2), point d’entrée explicite sur STA 16 bits
$2140 en banque I/O. Deux octets ordonnés avec synchronisation SPC intermédiaire.
Corps isolé sur 200 trames conforme, 74 864 octets envoyés directement. Couverture
complète sur 1 800 trames, 87 556 envois et 456 205 lectures. Comparaison par
`build/deepeel desync audible` des captures alignées entrybus/entryall dans build/s9
(bus forcé par --io-log /dev/null) conforme, 174 751 écritures sur 78 ports aux
mêmes trames, hash 488c8a81. Face à wideall (04756531), une trame maximum,
niveau 0,054 et spectre 0,9589, hash différent. Face au fidèle, premier écart
$5C à 59, $00 à 126 contre 147. Le shunt de la boucle entière reste à faire.

Chronométrage sans trace selon le protocole précédent (build/s9/bench, variante
bus recompilée, huit passages alternés par mode dont deux écartés). Médianes
bus/direct 1,498/1,474 s puis 1,478/1,473 s (−1,6 % puis −0,34 %).
Première série en partie concurrente avec desync. Gain incertain. Pas d’écoute
ni de suite complète. Rebase deepeel à jour, m0boy bloqué par les modifications
locales hors SNES. Commits locaux, pause.

### 31 décembre 2026 — Cadence du parcours de blocs (m0boy 180f15d0)

Actraiser, SDL dummy sans rendu, couverture CPU filtrée et SPX. Avec bbe4e846,
`^0299(b[8-f]|[c-f].)$` passe, étendre à B6 décale $5C rang 382 à la trame 63.
Compter uniquement STA 16 bits ne suffit pas. Le générateur conserve les cycles
et les limites de budget du parcours ADC dp, STA dp, BCC arrière en largeur 16,
jusqu’à la cible dans la région contiguë. Les entrées intermédiaires sont gardées.
Arrêter le traitement à la première entrée dynamique laissait la page divergente.

`cmake --build ../m0boy/build --target m0recomp -j2`, puis `build/deepeel desync audible`
sur captures alignées (build/s9/walkprobe, walktest). Sur 200 trames, départs
$99B6, $99C0, $99B0 et page $02:99 entière conformes, 11 959 écritures sur
58 ports aux mêmes trames. $02:9A seule diverge, réduit à ^029a[8-f] ($0D
rang 229, 69 contre 92 sur neuf ports). ^029a[0-3] et ^029a[4-7] passent
séparément. Pages 99 et 9A réunies, premier écart $5C trame 63.

Sur 1 800 trames, walkall et walkbus (--io-log /dev/null) identiques, 174 731
écritures sur 78 ports, hash 2c6a1344, 87 661 envois et 456 290 lectures directes.
Face à entryall (bbe4e846), 20 écritures de moins, décalage 99 vers 112 sur
huit ports, verdict différent malgré niveau max 0,021 et spectre min 0,9804.
Face au fidèle, $5C trame 59 et $00 à 126 contre 147 persistent. Pas de nouveau
chrono, d’écoute ni de suite complète. Rebase deepeel à jour, m0boy bloqué par
les modifications hors SNES. Commits locaux, pause.

## 2026-12-31 — Actraiser, réduction de la couverture CPU autour du retard DSP

m0boy 180f15d0, 200 trames sans rendu, audio factice. Chaque sous-plage de
16 octets de $02:9A80 à 9AFF passe isolément. Les paires 8x+9x et 9x+Ax
passent aussi. Les trois ensemble reproduisent le retard.

`tools/snes_sound_reduce.py` rogne les deux extrémités par dichotomie répétée.
Il garde tous les contextes d’un PC et réessaie les bornes après réduction.
La traduction dépend des voisins, donc aucun minimum global garanti.
Essai synthétique de toutes les paires de bornes sur 1 à 29 PC réussi.
Commande locale depuis memscan avec TMPDIR=$PWD/build/s6tmp exporté :

    python3 tools/snes_sound_reduce.py build/s9/sector3.cov '^029a[89a]' 'A 69, B 92' bash build/s9/reduceprobe

La sonde locale reçoit la regex en dernier argument, filtre la colonne 5 de
game.cov sans le @ (conserve les données), régénère avec --snes-port et le
même game.spx, compile snes_gen.c à -O0, rejoue puis imprime le rapport
`deepeel desync audible` contre le fidèle après ingest --aligned. Pour une
campagne complète, la sortie du réducteur sert de SNES_CPU_PC_RE à
tools/snes_sound_port.sh. Filtre obtenu en 13 essais sur 25 PC :

    ^(029a81|029a82|029a83|029a85|029a86|029a87|029a8a|029a8c|029a8f|029a91|029a92)$

Sans 81 ou sans 92, le retard ciblé disparaît. Contrôle tight11 avec et sans
--io-log /dev/null, zéro envoi et zéro lecture directs dans les deux cas.
Entre eux, 11 959 écritures synchrones sur 58 ports. Contre le fidèle,
$0D rang 229 à 92 au lieu de 69 sur neuf ports, puis $00 à 145 contre 147.
Le shunt des accès n’est donc pas nécessaire pour déclencher ce retard.
Aucun nouveau chrono. Rebase deepeel à jour, m0boy bloqué par les changements
locaux laissés intacts. Pause après commit local.

## 2026-12-31 — m0boy e54f240c, arguments directs et cadence CPU

STA absolu 8 ou 16 bits entièrement compris dans $2140–$2143 en banque E/S.
Conserver les deux bits de port et les accès ordonnés. Décompter la préparation
contiguë des arguments (INY, TAX, LDA [dp],Y, CPX immédiat, LDA immédiat,
ROL A) et leur dépôt hors $2140, avec repli à la limite du budget.

Après reconstruction m0recomp -j2 et copie de snes_cpu.c dans le projet de test,
`bash build/s9/mailprobe mail`, Actraiser 200 trames. Les 11 PC (37 envois)
et ^029a (12 804 envois, 90 178 lectures) passent en direct et via le bus,
11 959 écritures synchrones sur 58 ports face au fidèle. ^02(99|9a) diverge
encore, $5C rang 382 à 63 (FF fidèle, 00 portage), $00 à 145 contre 147.

`bash build/s9/mailtest`, 1 800 trames sans rendu, audio factice. Direct et
--io-log /dev/null identiques, hash 6baec1e2, 174 731 écritures synchrones
sur 78 ports. 91 074 envois et 456 128 lectures directs. desync audible entre
walkall et mailall conforme à une trame près, niveau max 0,045, spectre min
0,9779. Face au fidèle, $5C rang 320 à 59 contre 60, $00 à 126 contre 147,
PCM hors tolérance à 125.

Comparaison locale -O1, même portage CPU, bus forcé sans journalisation,
8 passages alternés par variante dont 2 de chauffe. Médianes bus puis direct
de build/s9/bench, 2,785 et 3,115 s murales (+11,8 %, forte dispersion).
Seconde série build/s9/benchcpu, 2,398 et 2,487 s CPU utilisateur (+3,7 %).
Aucun gain démontré. Pas de comparaison de vitesse au fidèle, ni écoute ou suite
complète. Rebase deepeel à jour, m0boy empêché par les changements locaux
hors SNES laissés intacts. Commits locaux, pause.

## 1er janvier 2027 — son : remesure du SPC700 traduit et deux régressions

Commandes : `deepeel snes explore ROM --max-total 20000000 --cov F.cov --spx F.spx` ; `m0recomp --system snes ROM
--target desktop --output DIR --snes-port [--coverage F.cov] --spx F.spx` ; `DEEPEEL_SNES_SPC_STATS=1` sur 600 trames ;
`tools/snes_sound_ref.py` puis `desync audible`. Résultats : tableau du [plan son](PLAN-PORTAGE-SON.fr.md).

Écart 1 : depuis `516ea15a`, une attente `CMP $2140/BNE` du 65816 brûlait le budget de tours au lieu de rendre la main. Elle rend de nouveau la main, sous l’étiquette `may_wait` (pas une preuve).

Écart 2 : le pilote traduit lisait `$F4-$F7` sans avancer le compteur ordinal. Trouvé par dichotomie sur les plages du
`.spx` puis par comparaison des traces APU (`DEEPEEL_SNES_APU_TRACE`, construction `SNES_TRACE`) du même portage avec
et sans pilote traduit. Après correctif : Illusion of Time, mêmes écritures DSP à 0 trame ; Actraiser, 53 324
écritures appariées à une trame près, son identique jusqu'à la trame 505 puis décalé d'au plus une trame.

`tests/test_snes_spx_random.py` ne couvre rien dans `ctest` faute de cartouche : le lancer avec `--rom` après tout
changement de l'émetteur SPC700.

Écart 3 : `SpxEmitter::walk` faisait `break` sur une instruction déjà décodée par le span précédent. Terranigma,
portage avec couverture, 600 trames : 545 899 instructions interprétées (18,8 %) avant, 311 487 (10,3 %) après,
empreintes inchangées.

Écart 4 : l'émetteur n'avait aucun cas `TCALL` (`$x1`) ; l'instruction était émise sans corps. Trouvé avec
`DEEPEEL_SNES_APU_TRACE` et `desync trace-cmp` (Terranigma, divergence après 83 100 instructions, `TCALL 6` en
`$034A`). Un opcode sans traduction fait maintenant échouer la construction, et `snes_spx_random` vérifie les 256
opcodes sans cartouche.

Écart 5 : `walk()` arrêtait une plage fusionnée à sa première instruction terminale, et l'entrée d'une instruction
marquée pouvait prendre la garde d'une plage voisine réécrite. Trouvé par un histogramme des PC interprétés (copie
instrumentée de `src/snes_smp.c` d'un projet généré). Part interprétée avec couverture : 10,4 / 10,9 / 10,3 % avant,
1,2 / 1,2 / 0,6 % après (Actraiser, Illusion of Time, Terranigma).
`snes_smp_gen_touch` parcourait toutes les plages à chaque écriture en A-RAM (89 % du temps de `smp_write`) : recherche
dichotomique sur les plages triées, Terranigma 4,87 G → 4,33 G instructions hôte (`perf stat`, 600 trames, Release),
Actraiser −0,3 %, empreintes identiques.

1er janvier 2027 : profils des trois portages (tableau dans `PLAN-PORTAGE-SON.fr.md`). Essai du rafraîchissement DRAM
payé d'avance abandonné : le gain apparent (28 % sur Illusion of Time, 32 % sur Terranigma) venait d'un blocage sur
écran noir au chargement d'une musique ; sur Actraiser, sain, le gain est de 1 %. Aucun changement de code.
`desync ports A B` compare désormais deux traces de ports sans tenir compte du temps. Sur ce blocage, il remonte
seul l'arrêt des écritures du 65816 après `p0 f0` (trame 385), le `00` attendu, et une première différence des
réponses du pilote sur `p3` dès la trame 90.

## 2027-01-01 — runtime SNES : correctifs de fidélité matérielle (m0boy)

Profil matériel seulement (le profil snes9x et le portage répondent d’emblée, sans compter les cycles) : latence
du multiplicateur et du diviseur, manette décalée pendant la lecture automatique, IRQ verticale seule à H=2,5,
écriture de `$4200` qui annule la comparaison en cours, taille de mosaïque appliquée à la fin du bloc. Communs :
SRAM jusqu’à 128 Kio et pile des cartes SA-1 / SuperFX dans l’hôte PC. Le bloc de mosaïque se réarme aussi quand la
ligne revient en arrière : en overscan la ligne 0 n’est jamais rendue, et Dr. Mario perdait son décor.

Comparaison sur les ROM locales (3000 trames) : seul Star Ocean change (236 cycles de plus, image et son
identiques) ; l’ancien placement de l’IRQ verticale redonne exactement l’ancien relevé.

## 2027-01-01 — ExHiROM et unité arithmétique du SA-1

Deux défauts trouvés à la lecture (m0boy) : en ExHiROM, les bancs `$80-$BF` voyaient la seconde moitié de la cartouche ;
l'unité de calcul, le lecteur de bits et les compteurs HV du SA-1 répondaient au S-CPU au lieu du SA-1, et le port
`$230C/$230D` manquait. Corrigés, avec cas dans `test_snes_runtime` (2 tests passent). Aucune cartouche SA-1 ni ExHiROM
réelle n'a été essayée.

Suite : les cartouches PAL sont cadencées à 50 Hz dans la fenêtre PC et le lecteur, et l'IRQ de STOP du SuperFX est levée
immédiatement au lieu d'attendre la fin de ligne. Seuls `m0play_snes` et le test runtime ont été recompilés ; la
comparaison sur Yoshi's Island n'a pas été relancée.

Restes de l'audit : bancs hauts `$40-$7D/$C0-$FF` compilés pour les LoROM sans coprocesseur, adresses `long,X/Y`
masquées sur 24 bits, miroirs `$43xx`, rechargement OAM à la levée du blanc forcé sur la première ligne de vblank
(comme bsnes), fenêtre DSP-1 HiROM alignée, ExHiROM signalé par `inspect`, minuteur H/V du SA-1. Tests ciblés :
`snes_runtime*`, `snes_fidelity`, `snes_native_end_to_end` (avant le minuteur). Restent : DSP-1B LoROM `$20-$2F`
(à confirmer), RAM GSU de 64 Kio, TEST `$F0` du SPC700. Aucune vraie cartouche SA-1 essayée.

## 0.629.0 : natif temporaire SNES

La campagne construit un scout natif dès la première couverture utile et lui fait rejouer les instantanés.
Essai : `tests/snes_scout.py` (cartouche synthétique) ; aucune cartouche réelle essayée.

## 2027-01-01 : RAM GSU de 64 Kio et TEST `$F0`

RAM du SuperFX : 32 Kio, ou 64 Kio quand l'en-tête étendu le déclare (`$FFBD` = 6 avec `$FFDA` = `$33`), pour le CPU
(banques `$70/$71`), le GSU et le domaine `fx_ram` de `desync`. TEST du SPC700 (`$F0`, écrit avec P à 0) : arrêt des
timers (bit 0), écriture de la RAM audio (bit 1, SPC700 et S-DSP), marche des timers (bit 3) ; ignoré sous le profil
snes9x. Restent non modélisés : bit 2 et états d'attente (bits 4 à 7). L'état sauvé garde sa taille (octet de
remplissage). Essais : `snes_runtime_bus_interrupt` et `snes_runtime_port` passent ; aucune cartouche réelle essayée.

## 2027-01-02 — portage : commande sonore perdue, Illusion of Time bloqué

Avec la couverture du 65816, Illusion of Time restait sur un écran noir avant la trame 600 (attente de `$BBAA` en
`$82:90B2`). Cause, établie en instrumentant une copie générée : le portage écrit `$FF` sur `$2140` 9 cycles avant
que le pilote efface ses ports d'entrée par `$F1` ; la commande est perdue. En version saine, l'effacement précède
l'écriture de 28 cycles. Correctif (m0boy, `snes_apu_sync_access`, portage seulement) : le SPC700 prend 72 horloges
maître d'avance avant chaque écriture du CPU (36 suffisaient), sans cumul. Images identiques à l'interpréteur à la
trame 1800 sur les trois jeux ; neuf tests `snes` verts ; chemin direct et chemin bus au même son.

`desync audible` contre la référence fidèle reste `DIFFERENT` quand le 65816 est traduit, avec ou sans le
correctif (mesuré avec une avance nulle) : l'écart précède ce changement et reste ouvert. L'essai abandonné du
1er janvier (écran noir après `$F0` sur `$2140`, rafraîchissement DRAM payé d'avance) ressemble à la même course,
sans avoir été revérifié.

`desync ports` signale désormais seul ce cas : la trace `DEEPEEL_SNES_APU_TRACE` écrit `L f= p= v=` quand `$F1`
efface un port que le S-SMP n'a pas lu. Sur la capture, sans avance : `L f=393 p=0 v=ff` ; avec l'avance : rien.

## 2027-01-02 — reprise après appel : M et X inversés

`SNES_RESUMED` (m0boy, `snes_gen.h`, depuis le 27/12) comparait les drapeaux M et X à l'envers. La reprise après un
JSR/JSL traduit échouait quand la largeur était la bonne (le natif rendait la main à chaque retour) et réussissait
quand le sous-programme l'avait changée (code 8 bits repris avec un accumulateur 16 bits). Corrigé ; `test_snes_port`
couvre un sous-programme qui rend la main une fois sur deux en 16 bits (sans le correctif, il boucle sans fin).
`bench_snes` : 66,25 → 43,79 instructions x86 par instruction d'origine.
