# PC Engine : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## 2026-12-30 — précis par défaut, écritures `ST0`/`ST1`/`ST2` datées

Sur Blazing Lazers, le précis divergeait de l'interpréteur. L'interpréteur écrivait au VDC par `ST0`/`ST1`/`ST2` sans
mettre l'horloge à jour : les attentes du VDC y voyaient une heure périmée. Corrigé dans
`targets/pce/runtime/huc6280.c` ; les 825 527 écritures au VDC sont identiques et datées pareil, empreinte du run
identique sur 1 800 trames. Trouvé avec `desync syncpoints` (`--sync-log`), puis les écritures datées du runtime.

Le précis devient le mode par défaut de `--system pce` (le portage reste `--pce-port`) : sur cinq jeux, 1 800 trames,
il coûte moins d'instructions hôte que l'intermédiaire. En milliards, interpréteur / intermédiaire / précis : Blazing
Lazers 4,99 / 1,16 / 1,04 ; Bonk 4,21 / 1,01 / 0,89 ; Bomberman '93 4,45 / 1,15 / 0,83 ; Splatterhouse 4,24 / 1,57 /
1,52 ; Neutopia 4,34 / 1,11 / 0,84 (mesures d'avant la correction `ST`). Empreinte du précis identique à
l'interpréteur sur Bonk, Splatterhouse et Neutopia ; Bomberman '93 et Blazing Lazers concordent depuis la
correction `ST`.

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

## 0.99.3

Correction de la matrice (aucun changement de code) : PCE F3 et F1 étaient
notées ✗ alors que `--jobs 2` par instances `dp_pce2_` (0.56, `test_jobs`) et
le lot disque avec parc (`--lot`, `--lot-drain`) existent. Elles passent ◐ avec
leur reste explicite : pas de file de fourches partagée entre instances, pas
de `--resume` ni de file croissante côté PCE.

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

## 0.107.0

PCE : provenance de constantes (S3, partielle). Un store (`sta/stx/sty`,
zéro-page ou absolu) qui suit de moins de 4 pas une lecture de donnée ROM
retient la cellule source pour l'octet de WRAM visé ; un `jmp (abs)` /
`jmp (abs,X)` dont le pointeur est en WRAM et dont les deux octets viennent de
cellules ROM consécutives compte un mot de table (`provenance: N jump-table
words traced from ROM reads`). Fixture `fix_pce_prov.pce`, test
`pce_provenance`. Reste ◐ : comptage seulement, pas de graine de second
passage pour les cibles, pas de suivi à travers registres ni piles.

## 0.111.0

PCE : arbre de choix (F2, partielle). `--tree FICHIER` écrit l'arbre commun
`DpTree` : chaque état mis en file est un choix (parent = chemin qui l'a
produit) clos avec son issue : `done` (chemin joué), `merged` (déjà vu),
`capped` (éviction `--ctx-cap`), `spooled` (disque), `budget` (restant à l'arrêt
global). Rapport : `choice tree: N nodes`. Test `pce_tree`. Reste ◐ : site de
branchement non renseigné, pas de reprise depuis `tree.bin`, états repris du
lot sans nœud.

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

## 0.149.0 (PCE — S6)

Détecteur S6 sur l'explorateur HuC6280 : un `JSR` vers la ROM dont la première lecture de données
égale un mot de page zéro (WRAM `$2000-$20FF`) désigne un décodeur ; deux départs à pas constant
(2 à 16 octets, même page ROM de 8 Kio, même fenêtre CPU) donnent une table de mots, étendue dans les
deux sens ; chaque autre entrée est rejouée depuis l'instantané d'avant l'appel avec le mot remplacé,
poussée comme fourche forcée. Limites : pas de `BSR`, pas de pointeur `(zp),Y` hors page zéro, pas de
tables séparées octet bas / octet haut. Test `pce` (`test_streams`). Rapport : ligne `stream replay (S6)`.

## 0.155.0 (J9 — multitap PCE)

Le pont PCE modélise l'adaptateur 5 manettes, désactivé par défaut (`dp_pce_multitap(1)`). Les écritures
`$1000` pilotent un balayage (CLR haut → pad 1 ; SEL montant avec CLR bas → pad suivant) ; la lecture rend
le quartet du pad courant selon SEL. C'est un modèle de l'outil, pas une mesure de matériel : le balayage
n'est pas dans le snapshot et l'exploration n'ouvre pas encore de fourches par pad. Test `pce` (`test_multitap`).

## 0.161.0 (archive RAM — événements SMC, PCE)

Compteur SMC sur les pages WRAM `$F8-$FB` de la PCE, pour les stores `STA/STX/STY` (zéro page et absolu)
exécutés depuis la ROM ; les stores des blocs de transfert ne sont pas vus. Reste à porter : MD, SMS/MSX.
Test `pce` (`test_ramcode`).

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

## 0.206.0 : S6 PCE, tables de flux inter-pages (2026-11-04)

Le rejeu de décodeurs PCE lit aussi les tables `(page ROM de 8 Kio, ptr lo, ptr hi)` au pas de 3 :
deux départs observés avec leur page physique localisent la table ; chaque entrée est rejouée
depuis l'instantané avec la page montée sous la fenêtre du pointeur (`dp_pce_enter`, le MPR qu'un
`TAM` poserait), le PC conservé et le mot de page zéro réglé sur le pointeur. Fixture : `test_pce`
(`test_streams_banked`, flux de la page 3 jamais appelé). MMC1 NES reste à faire. Observation de
l'outil, pas une mesure matérielle.

## 0.208.0 : J1 PCE, pool de checkpoints partagé (2026-11-04)

`--play-pool N` (PCE, N ≤ 64, 0 par défaut), même schéma que NES (0.207.0) : checkpoint toutes les
256 frames des sessions aléatoires, chaque session suivante repart d'un checkpoint tiré au hasard ;
TAS et démo depuis la mise sous tension. Fixture : `test_pce` (`test_play_pool`). Reste : MD,
GB/Z80, multi-thread. Observation de l'outil, pas une mesure matérielle.

## 0.216.0 : PCE, `--seed-vectors` (G1) (2026-11-04)

`--seed-vectors` existait pour NES ; la PC Engine l'a aussi : les cibles des vecteurs IRQ2/BRK
(`$FFF6`), IRQ1 (`$FFF8`), TIMER (`$FFFA`) et NMI (`$FFFC`) partent comme racines forcées (vecteur
hors de la page haute ou hors du mapping ROM : refusé et compté). Le rapport indique
« vector roots ». Fixture : `test_seed_vectors` dans `test_pce` (cibles atteintes avec l'option,
absentes sans). Observation de l'outil, pas une mesure matérielle.

## PCE : `--seed-banks` (G3) (0.219.0)

`--seed-banks` existe pour NES (UxROM) ; la PC Engine l'a aussi : chaque page ROM de 8 Kio est
mappée dans la fenêtre `$4000` (la valeur MPR qui la désigne) et entrée à sa base, comme racine
forcée. Les pages qu'aucune valeur MPR ne désigne sont refusées et comptées (`entries_refused`).
Le rapport affiche `bank roots: N pages seeded`. Observation de l'outil sur fixture, pas une
mesure de matériel. Test : `test_seed_banks` (`tests/test_pce.c`).

## PCE : reprise de l'arbre de choix avec `--resume` (F2) (0.221.0)

Comme pour NES (0.220.0), la reprise PCE recharge l'arbre sauvegardé par le run précédent quand un
lot disque est en attente. En plus, les états écrits dans le lot portent maintenant leur identifiant
de nœud (méta de 5 octets : manette forcée + id ; les anciens lots à 1 octet se relisent avec
l'id 0). Le rapport affiche `choice tree resumed: N nodes reloaded`. Test `pce`
(`tree_loaded`) : il échoue si le chargement est désactivé. MD reste à faire.

## PCE : file croissante `--queue-max` (0.225.0)

La file d'états en attente de PCE grandit (doublement) jusqu'à `queue_max` / `--queue-max N` avant de
déborder vers le parc puis le lot disque ; le rapport affiche `queue grown N times`. Défaut 0
(comportement inchangé). Test `pce` : la file grandit au lieu de parquer.

## PCE : accès par registre matériel (D3) (0.226.0)

Le rapport PCE compte les lectures et écritures de la page matérielle registre par registre
(`reg $0002 reads N writes M`, 27 registres du registre matériel + « other ») ; `io reads` s'ajoute
à `io writes`. Les compteurs sont fusionnés par `--jobs 2`. Test `pce` : les sommes par registre
égalent les totaux. Observation de l'outil, pas une mesure de matériel.

## PCE : fermeture statique à vues de fenêtre (S2) (0.232.0)

Une arête statique qui sort de sa fenêtre MPR est résolue vers la page ROM observée dans la fenêtre
cible, quand une seule page y a été vue (mappage fixe, p. ex. MPR7). Avant, elle était abandonnée.
Une fenêtre qui a vu plusieurs pages reste ambiguë et l'arête est toujours abandonnée (vues multiples
à faire). Test `pce` : `test_static_views` (contrôle négatif fait).

## PCE : vues multiples dans la fermeture statique (S2) (0.242.0)

Une arête qui quitte sa fenêtre était résolue seulement si une seule page avait été observée dans la
fenêtre cible. Elle est maintenant suivie dans chacune des pages observées (jusqu'à 16 ; au-delà,
inconnue). C'est une sur-approximation, marquée `STATIC` comme le reste de la fermeture. Test `pce`
(`test_static_views` : deux pages en fenêtre 2, l'arête atteint l'autre page, contrôle négatif fait).

## 0.249.0 — S3 PCE : graines depuis les tables tracées par provenance

Avec `--second-pass`, les mots alignés voisins (même page de 8 Kio, ≤ 64 de chaque côté) d'un mot de table tracé
jusqu'à un `jmp (zp)` et qui nomment du code non exécuté dans la fenêtre de leur page deviennent des racines forcées
(comme le fait déjà le NES). Le rapport PCE affiche `, N roots seeded` après le nombre de mots tracés. Test
`pce_provenance_roots` (fixture `fix_pce_prov` : un second mot voisin) : 1 racine. Les tests existants sont inchangés.

## 0.249.10 (PCE, O2 : `--cov` et `--romdata`)

PCE compte les départs d'opcode (`exec_hits`) et les lectures de données ROM (`data_hits`) des chemins naturels, saturant,
fusionnés par `--jobs 2`. `--cov FILE` : « banque(8 Kio) décalage drapeaux coups » (1 exécution, 4 spéculatif, 8 donnée) ;
`--romdata FILE` : « page coups » par page de 256 octets. Test `pce_cov_romdata`. Observations de l'outil, pas des mesures
matérielles ; les lectures DMA/CD ne sont pas comptées.

## 0.249.18 (PCE, C1 : verdict `speculative`)

Même définition que NES 0.249.17 : une plage atteinte uniquement par la fermeture statique (`DP_PCE_STATIC`, ni exécutée ni
forcée), dans une page de 8 Kio, devient une section `speculative` ajoutée après les autres. Test `pce_speculative`
(`fix_pce_slide`). C1 PCE reste ◐ : pas de liveness.

## 0.249.25 (PCE : liveness par section, C1)

Chaque section PCE porte `io_reads` : un bit par bloc matériel lu par son code (registre `>> 10` : VDC, VCE, PSG, timer, pad,
IRQ). Le rapport texte l'affiche (`io $XX`) ; `--jobs 2` fusionne les masques. Les pages de RAM lues ne sont pas suivies
(le cœur n'expose pas de hook de lecture RAM) : C1 PCE reste ◐. Test : `test_liveness` (`pce`). MD n'a pas de structure de
section par plage (seulement des compteurs) : son liveness reste à faire.

## 0.249.35 (D12 PCE : adresse de table gardée)

PCE : même ajout que NES (0.249.34) pour `jmp (abs)` / `jmp (abs,X)` : `N table addresses` (l'opérande, indexé par X pour
`$7C`, d'où la cible est lue). Test `pce_indirect` mis à jour. MD n'a pas d'équivalent : `jmp/jsr (An)` lit un registre,
l'adresse de table est celle que S4 retrouve par `s4_table`. D12 reste ◐ pour PCE/MD : plafond et second passage à
confirmer cœur par cœur avant de cocher.

## J13 : PCE Raiden, exploration seule (0.249.37)

Observation de l'outil (machine concrète, RAM à zéro, ROM hors dépôt), `--second-pass --max-total 400000000 --queue 200000
--time-limit 500`, sans session jouée : 66 001 646 pas, 2 024 chemins dont 1 860 forcés, 2 147 forks (88 de manette,
111 d'IRQ), 402 évincés ; coupes : boucle 1 256, fourche 13 011 426, fourche d'IRQ 3 452 179, globales 2 ; 583 fautes ;
2 054 396 pas hors ROM ; frontière 0 parqué / 0 perdu ; second passage : 3 racines semées, 0 refusée, 0 au-dessus du
plafond ; 310 sections. Observé 102 748 octets (13,07 %), classé 205 935 (26,19 %), inconnu 73,81 %. Je n'ai pas vérifié si l'arrêt vient de la file vide
ou du plafond de temps (2 coupes globales comptées). Ce n'est pas une mesure de matériel.

## 0.250.5 — fidélité PCE : banc de comparaison Beetle PCE

`tools/pce_compare_reference.sh ROM film trames` rejoue le même film
(.bk2 PCEHawk ou texte hexadécimal, chargeur `dp_pce_tas`) sur le cœur
libretro Beetle PCE / Mednafen (`DP_BEETLE_SO`, cloné et construit hors
dépôt) et sur le runtime m0boy, diff des 8 Kio de RAM de travail par trame
(la SYSTEM_RAM de Beetle porte les banques SuperGrafx/CD au-delà ; la
comparaison prend les 8 Kio partagés). Diagnostic 0.251.12 : la « divergence » du boot
n'en est pas une. Le banc trace les écritures à la cellule `RAM[0]`
(côté référence : patch de trace hors dépôt du `.so` Beetle, activé par
`DP_PCE_TRACE=1`) : le jeu écrit un **compteur incrémenté** à cette cellule
(0, 1, 2, 3…), et les deux cœurs coupent la trame à des instants différents
— l'octet lu diffère (Mednafen $EB, m0boy $FF) sans divergence CPU. Les
diffs suivants confirment le déphasage : à 600 trames, `ramdiff` ≈ 46-52
cellules et les fenêtres diffèrent du **même flux de données décalé de
quelques octets** (ex. `$01AB-$01B5` : ref `0e 00 00 c1 41 24…` = dut
`c1 41 24 e2…` décalé). Sondes ajoutées au banc :
`DP_PCE_DUMP=FRAME` (16 premières cellules différentes de la trame FRAME)
et `DP_PCE_SHIFT=1` (référence trame N contre DUT trame N+1 : le décalage
d'une trame ne referme pas non plus le diff — plusieurs compteurs en
phases différentes). Prochaine étape : comparer à un événement aligné
(front d'appui ou fenêtre stationnaire), pas à la découpe de trame.
Observations de l'outil, pas des mesures de matériel.

## 0.249.85 — `--summary` (campagne JSON)

`pce explore --summary FILE` écrit le même profil JSON de campagne que MD
(deepeel, platform, rom_size, classes du map, known_pct, compteurs de pas,
courses, fourches, coupes, exécution hors ROM) : la matière première de
`deepeel compat compare`, qui alimente la ligne PCE du tableau comparatif
`docs/COMPARATIF.fr.md`. Test `pce_summary`. Première observation (Raiden
USA, 5 M pas, borné 120 s) : 18,3 % connus — cohérent avec le tableau
ci-dessus (les données de niveaux ne se révèlent qu'en jouant).

## 0.249.91 — frontière partagée (§6) : `--defer-tiers` (opt-in)

Comme NES (0.249.90) : l'admission des continuations coupées (`step`,
`loop`) passe par la politique partagée `src/explore/frontier.c` — reprise
à budget ×4 jusqu'à `--defer-tiers N` (0 : coupes finales, défaut), raison
bruyante bornée au quart de la zone, fourches au palier du parent, restes
au lot disque. Rapport : `frontier: deferred steps/loop; resumed; final;
dropped`. Test `pce_defer_tiers`.

## 0.298.0 — sondes d'IRQ du noyau PCE

Le noyau PCE reçoit une sonde d'événement : aux instructions qui démasquent (CLI, PLP, RTI, écriture sur $1402), une alternative par source levée (1 = VDC, 2 = timer), comme `fork_irq` de l'ancien moteur. Observation de l'outil, Raiden : 22 sondes sur 11 sites ; natural 2 M de pas : 2 220 -> 3 272 octets ; 8 M de pas : 2 220 -> 3 832 (ancien moteur : 5 661, métriques à comparer avec prudence). Suite complète : 216/216 (un test sauté).

### Diagnostic MD, retour : la boucle `$0C76` est bien un blocage (rectificatif du rectificatif)

Traces temporaires (retirées) sur Sonic 1 en mode noyau : à la première arrivée à `pc $000C76` le bus Z80 vaut 0 (`z80_bus=0`, `z80_reset=0`, `sr=$2708`, `fault=0`) puis le chemin reste sur `$000C76`/`$000C7E` jusqu'à la saturation (`loop sat pc 000C7E`, pas 853 242) ; l'historique des 16 derniers pc montre `$000C7E` répété. L'ancienne affirmation « boucle franchie à chaque trame » était donc fausse. Octets ROM : `33 FC 01 00 00 A1 11 00` (move.w #$100,$A11100) en `$0C6A` et `08 39 00 00 00 A1 11 00` (btst) en `$0C72`, `66 F6` (bne) en `$0C7A` : le `pc` rapporté par le noyau semble décalé de 4 par rapport à l'adresse de l'instruction, ce qui reste à confirmer (impact possible sur toute la cartographie MD du noyau, à vérifier avant tout autre travail MD). Une sonde d'IRQ MD (VINT/HINT aux sites frais) a été essayée : 0 sonde, car le chemin natural n'atteint jamais d'état où les interruptions sont démasquées ; retirée. Aucune modification de code conservée.

### Rectificatif : pas de décalage de 4 sur le pc MD

Le soupçon de décalage de 4 du `pc` MD (note précédente) était une erreur d'alignement de ma part : dans la ROM de Sonic 1, `move.w #$100,$A11100` est en `$0C6E`, le `btst #0,$A11100` en `$0C76` et le `bne` en `$0C7E`, exactement les adresses rapportées par le noyau. Un essai de correction (`pc` = `fault_pc` après une coupe de budget) n'a rien amélioré (natural 368 contre 404) et a été retiré. Le blocage reste inexpliqué : le bus Z80 est lu à 0 à la première arrivée en `$0C76`, alors que l'écriture de `$0100` en `$0C6E` devrait l'avoir levé ; il faut vérifier si cette écriture est effectivement exécutée quand le noyau coupe le chemin à chaque pas (budget de 1 pas par appel à `dp_mdmach_run`).

### Diagnostic MD : le noyau ne voit jamais `pc $000C6E`

Trace temporaire (retirée) à l'entrée de chaque `run` du wrapper MD : `pc $000C6E` (le `move.w #$100,$A11100`) n'est jamais observé, alors que `pc $000C76` (le `btst`) l'est dès la première arrivée, avec `bus=0` et `line=261` (fin de trame), puis `fault=126` (coupe de budget), `line=0`. Donc l'écriture qui lève le bus n'est jamais exécutée sous le contrôle du noyau : un des appels `dp_mdmach_run(m, 1, ...)` franchit une trame entière ou saute des instructions (la coupe de budget est posée par le rappel `t_step` au début de l'instruction suivante), ce qui rend les `pc` observés incohérents avec les instructions réellement exécutées. À examiner en priorité : le comptage de pas par instruction dans `t_step`/`run_slice` et le rôle de la reprise de trame (`dp_md_full_frame` avec `resume`) ; la traversée de trame par un seul appel est le signe le plus net.

### Essai : signature apprise généralisée (`and n`, `bit b,a`, `and a`/`or a`), retiré

Généralisation de la technique 3 apprise : après `ld a,(nn)` de RAM, tout test (`cp n` déjà, plus `and n`, `bit b,a`, `and a`/`or a`) met en file un état dont l'octet prend une valeur de chaque côté. Observations de l'outil, 10 M de pas, Alex Kidd : 23 signatures apprises, natural 2 810 octets, contre 3 216 avec la forme `cp n` seule (1 signature) et sans apprentissage : la dilution du budget par les chemins supplémentaires coûte plus qu'ils ne rapportent. Action Fighter (20 M) : 46 signatures, natural inchangé à 3 002. Retiré ; la forme `cp n` reste.

### 0.299.0 : replay TAS dans le noyau (technique 9, forme film)

`DpMachine.frame` (compteur de trames, Sega via `frame_count`) et `DpCoreConfig.tas_masks/tas_frames` : `--core --tas FILM` met en file le film depuis la mise sous tension, non décalé puis décalé de ±1..3 trames (`--no-tas-jitter` : non décalé seul). Le chemin TAS est exempt du cap de pas et du cap de visites par pc (le film borne le chemin) ; à la fin du film il continue manette relâchée. Compteur : `tas replay paths`. Observation de l'outil, SMS Castle of Illusion, 40 M de pas, film `teentee2` : natural 17 261 octets avec le film, contre 2 566 sans. Le budget est consommé par le premier chemin : les variantes décalées ne tournent pas à ce budget (à vérifier avec un budget plus grand). Pas de fixture film dans le dépôt (aucune ROM, pas de film synthétique) : le compteur est la seule vérification automatique pour l'instant.

Mesure complémentaire (Castle of Illusion, 400 M de pas, 4 tâches) : `tas replay paths 1` avec et sans `--no-tas-jitter`, natural 20 595 contre 20 526 (écart dû à l'ordonnancement parallèle, pas aux variantes). Les chemins décalés sont au fond de la file LIFO sous les fourches du chemin non décalé : ils ne sont jamais atteints dans ce budget. La technique 9 sous forme film n'est donc pas encore exercée ; il faut leur donner une priorité (par exemple les passer avant les fourches une fois le film non décalé fini).

### 0.299.1 : variantes décalées mises en file à la fin du film

Les six variantes ±1..3 sont maintenant mises en file par-dessus la file quand le film non décalé se termine (l'état de mise sous tension est conservé pour cela). Cause du constat précédent : le film non décalé demande ≈253 M de pas (≈6 000 pas par trame sur Castle of Illusion) et n'avait pas fini à 400 M. Observation de l'outil, 1,5 G de pas, 8 tâches : `tas replay paths 5`, trois replays terminés (trames 42 334..42 337), natural 20 629 contre 20 610 avant les variantes : gain négligeable sur cette ROM.

### 0.300.0 : cause du blocage MD trouvée et corrigée

Le noyau MD ne voyait jamais `pc $000C6E` parce que la coupe de budget d'un pas est levée par `t_step` **après** la lecture des mots de l'instruction : `m->pc` avait déjà avancé quand l'appel revenait, et l'appel suivant reprenait au milieu de l'instruction (trace : `206 20E 216 …` au lieu de `206 20C 20E 214 …`). Deux correctifs : (1) `dp_mdmach_run` remet `pc` sur `fault_pc` quand la coupe est une coupe de budget ; (2) la copie de `md_full_frame` construite par CMake saute la fin de ligne (hook, rendu, décrément du compteur HINT) quand la ligne est interrompue par une coupe. Observation de l'outil, Sonic 1, 20 M de pas : natural 474 octets (404 avant). L'ancien moteur donne ≈2 088 à budget très supérieur ; la parité MD n'est pas atteinte. Les anciens diagnostics « le noyau ne voit jamais `$0C6E` » de ce document décrivent ce défaut.

### MD : récursion infinie dans m0boy et plateau du noyau

Avec le correctif 0.300.0, le noyau MD va plus loin et atteint `md_full_read16` à `$C0000C` : `md_full_read16` rappelle `md_full_read8`, qui rappelle `md_full_read16` (miroirs du compteur HV non traités) ; segfault à pile épuisée. Correctif dans `../m0boy/targets/megadrive/runtime/md_full_bus.c` (non commité dans m0boy : `$C0000C` traité comme le compteur HV, `$C00010+` renvoie 0). Observation de l'outil, Sonic 1, `--max-total 150000000` : l'exploration s'épuise à 61,8 M de pas, natural 474 octets, forcé 538. Le noyau MD n'a ni manette tenue (`set_input`), ni sonde d'IRQ, ni `clone` (un seul thread) : ce sont les écarts avec l'ancien moteur (≈2 088).

### Essai : `set_input` MD (manette tenue), retiré

Après le correctif 0.300.0 : `md_set_input` (flèches, bouton 1 = A+C, bouton 2 = B, Start) et les 16 sessions de manette tenue du noyau. Observation de l'outil, Sonic 1, 150 M de pas : 93,7 M de pas, natural 474 / forcé 538, identique sans sessions. Les sessions tenues ne passent pas l'écran-titre ; l'ancien moteur y arrive par sa session de jeu et ses sondes aux lectures de manette. Retiré. `clone` MD n'est pas possible tel quel : `md_trace` et `cur` sont des globales de m0boy/mdmach.c, non sûres entre threads.

## 0.303.4 — PCE : le noyau en parallèle (`line_no` partagé) et `--cov` générique

Cause du naturel PCE instable avec `--jobs` ≥ 2 (Raiden : 4 600 à 6 000 octets au lieu de 20 946 à 1 worker) :
`line_no` et `line_budget_` du pont PCE (`pcemach.c`) étaient des globales partagées entre threads, alors que
`line_left` était déjà locale au thread. Les workers se disputaient le compteur de lignes, qui dépassait 262
sans jamais valoir 262 : aucune trame n'était comptée, la session attract s'arrêtait au premier verrou de
boucle (0 trame jouée). Les deux sont maintenant `M0_TL` (ainsi que `tap_on`).

Observation de l'outil, Raiden (USA), 100 M de pas, 8 workers : naturel noyau 21 215 octets (deux essais
identiques, 1 623 trames d'attract) ; ancien moteur 10 602 (`code-natural`, 111 M de pas). Les deux ne
comptent pas pareil (le fichier `--cov` de l'ancien donne 21 891 entrées au flag 1) : l'égalité de couverture
octet par octet n'est pas encore établie sur PCE. `--cov FICHIER` s'écrit maintenant pour NES, PCE, MD et GB
(`dp_core_write_cov`, banques de 16 Kio côté noyau, de 8 Kio côté ancien moteur PCE).

Parité PCE octet par octet (Raiden, 100 M de pas, 8 workers, `--cov` des deux moteurs, banques converties en index
ROM) : 21 086 octets communs, 805 seulement à l'ancien moteur, 81 seulement au noyau (21 167 contre 21 891).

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

## B8 — pages jamais exécutées sur mappeur à fenêtres (0.358.0)

`speculative_gaps_pages` ne scannait que les pages dont une fenêtre CPU avait été journalisée à l'exécution. Une page jamais
exécutée est maintenant scannée à chacune des fenêtres où le mappeur a fait tourner du code (PCE : `$E000` etc.). Un candidat n'est
accepté que s'il se décode proprement (mêmes critères que B8) ; une mauvaise fenêtre ne donne donc rien, et la première fenêtre
qui accepte garde les octets. Reste spéculatif, jamais compté connu. Test `core_spec_deadpage` (`fix_pce_deadpage.pce`) ;
témoin : 0 octet sans le repli, 10 avec.

## 0.447.0 — retour des fourches pad dans le noyau

Le détecteur de lecture manette de l'ancien moteur (`reads_pad`, `fork_pad`)
revient dans le hook `pce_event_probe` : une lecture abs de `$1000-$13FF` sous
la page `$FF` (MPR0 au boot m0boy) sème un état par bouton tenu, tous les
masques avec `--pad-full` (D10 du noyau, plafonnement et compteurs génériques).
`m->input_bits` est posé. Les vecteurs : l'entrée NMI (`$FFFC`) complète les
entrées IRQ du registre plateforme (G1 générique — le semis par le registre
couvrait déjà IRQ2/IRQ1/timer ; l'option morte `--seed-vectors` est retirée).
La donnée couleur VCE (`$0404-$0405`) est typée `DP_DEST_CRAM` dans
`data_dest` : les palettes entrent dans la couverture typée. Fixtures
`fix_pce_pad` (16 variantes, 512 avec `--pad-full`) et `fix_pce_vec` (4
graines de vecteurs) ; `tests/kernel_fixtures.sh`. Observations de l'outil.
`fix_pce_tam*` (0.447.0, même version) : le motif `lda #page ; tam #bit` revient
sous forme générique — `DpIsa.acc_map_write` (le `tam` y est reconnu) et
`DpMachine.map_sel_write` (`dp_pce_set_mpr_mask`) prolongent la simulation de
banques de la closure (`closure_banks`) : la continuation du parcours statique
est suivie sous les fenêtres re-mappées (compteur « closure bank writes
simulated during walks », fixture `fix_pce_tam`). Là où l'exécution naturelle
a déjà changé les MPR, la closure voit la vue courante ; le gain porte sur le
côté non exécuté d'un conditionnel prouvé statiquement.

### Jouer au CD sur PC dans m0boy

Depuis m0boy, configurer CMake avec `-DDEEPEEL_DIR=/chemin/vers/memscan`
et SDL2, puis compiler la cible `pce_cd_pc`. Le programme
`build/bin/pce_cd_pc disque.pcecd` utilise le frontend partagé de m0boy,
son HuC6280, son VDC et son PSG, avec le matériel CD et le BIOS HLE de
deepeel. La manette SDL est détectée à l'ouverture et au branchement.
Au clavier, les flèches déplacent, X et Z correspondent à I et II, Entrée
à RUN et Maj à SELECT. `--record-input` enregistre les boutons par trame,
`--input` les rejoue et `--cd-hle-trace` affiche les appels BIOS.
Pour activer la musique CDDA et conserver les sauvegardes du jeu entre
lancements, fournir le fichier de pistes produit par le convertisseur et
un chemin BRAM. Le frontend écrit la BRAM à la fermeture si elle a changé.

```bash
python3 tools/pce_cd_image.py disque.zip disque.pcecd --audio disque.pceaudio
build/bin/pce_cd_pc disque.pcecd --cd-audio disque.pceaudio --bram disque.bram
```

Avec `--bios /chemin/syscard3.pce`, m0boy exécute une System Card de
256 Kio fournie par l’utilisateur, dès le vecteur de reset du HuC6280, via
les registres du lecteur émulé. Ce mode exécute aussi le pilote PSG du
firmware. Pour les jeux qui demandent l’extension Arcade Card, ajouter
`--arcade-card`. Munir le lancement du fichier `.pceaudio` pour fournir la
table des pistes complète et les secteurs CDDA au BIOS. Sur Ys III, ce mode
passe le démarrage et charge le jeu. Des corruptions graphiques restent
observables avec la System Card native. Le lecteur utilise le mode HLE par
défaut.

Le fichier `.pceaudio` contient la table des pistes et les secteurs PCM
stéréo de 2 352 octets. Il ne change pas les offsets de couverture de la
piste de données.

Pour Ys III, la System Card établit le mode vidéo avant l'IPL. Le HLE
reproduit le compteur de vblank attendu par `EX_VSYNC`, applique les
registres vidéo mémorisés par le BIOS et restaure l'index VDC au retour
des callbacks. Il reproduit aussi les transferts de la palette et la
sélection du port VRAM par `EX_SETWRT` et `EX_SETRED`.
Les transferts de couleur comptent par palette de 16 couleurs, soit
32 octets. Le frontend PC recadre chaque image sur les lignes actives
effectivement émises par le VDC et suit les changements de largeur
programmés par le jeu, notamment le mode 192 × 144 de la cinématique de Ys III.

## Retour du PCE dans le noyau (inventaire du retrait 0.369.0)

Le retrait du moteur PCE historique (dc20e4d4, 0.369.0) a consigné ses écarts de
couverture dans `PLAN-COUVERTURE-MAX.fr.md` (`fix_pce_tam*`, `fix_pce_disp`,
`fix_pce_sibling`, `fix_pce_adpcm`/`fix_pce_sgx`, `fix_pce_slide`, `fix_pce_ind`).
L'inventaire complet de l'ancien `pce/explore.c` (2 130 lignes) contre le noyau a
relevé quatre écarts **non consignés** et plusieurs pertes acceptables. Ce plan
traite les non-consignés d'abord ; les consignés restent au plan général.

### Fait ici (tranches 1)

1. **Fourches pad `$1000` (S2 de l'ancien moteur)** — le mécanisme générique D10
   (`pad_full`, `core.c:3015`) est câblé mais le hook `pce_event_probe`
   (`pce_machine.c`) ne couvre que VDC-status et les unmask IRQ : aucun
   détecteur de lecture manette. Retour : `lda/tst abs $1000-$13FF` sous la
   page `0xFF` (le pont route `(at & 0x1C00) == 0x1000` vers le pad seulement
   là), un bouton par alternative, tous les masques avec `--pad-full`. Le
   détecteur vient de l'ancien `reads_pad()` ; le plafonnement (site, compteur
   saturant) est celui du noyau. `m->input_bits = 0xFF` sur la machine.
2. **Vecteurs (G1)** — le semis par le registre plateforme couvrait déjà
   IRQ2/IRQ1/timer (`pce_entries`, `cell = 1`) ; il manquait le NMI
   (`$FFFC`), ajouté. L'option morte `--seed-vectors` répond « option
   retirée » (l'ébauche d'un `m->vector_seeds` dédié a été abandonnée :
   doublon du mécanisme générique).
3. **CLI honnête (P14/M4 côté `pce`)** — retrait des lignes mortes de
   `cmd_pce` (`--seed-vectors`, `--pad-fork-cap`, `--irq-fork-cap`,
   `--no-static`, `--no-infer`, `--loop-cap`, `--ctx-cap`, `--ctx-live`,
   `--novelty*`, `--bank-dispatch`, `--demo`, `--lot`, `--tree`,
   `--export-state`, `--second-pass`) : réponse explicite « option retirée
   avec le moteur historique ». Alias `--play`/`--sessions` →
   `--play-frames`/`--play-sessions` du noyau (le compteur frame du pont les
   porte déjà). Usage-string aligné sur les options réelles. Le volet commun
   des macros `DP_CLI_*` (NES en profite autant) reste à M4.
4. **VCE : la donnée couleur est typée** — le port de donnée couleur VCE
   (`$0404-$0405` du bus, `pce_data_dest`) retourne `DP_DEST_CRAM`, comme le
   port de donnée VDC retourne déjà `DP_DEST_VRAM` : les palettes entrent dans
   la couverture typée du noyau (canal 3 de l'ancien moteur, sans sa fusion de
   flux — l'essentiel est le typage, pas le journal).

Fixtures : `fix_pce_pad` (lecture pad, deux bras), `fix_pce_vec` (deux
vecteurs distincts), lignes dans `tests/kernel_fixtures.sh`.

### Non consigné, délibérément pas repris

- BBR/BBS inversion de bit, IRQ forks + jitter, sessions aléatoires, jobs 2,
  music-rip, compteurs de coupures : équivalents génériques du noyau (vérifié).
- `pstm` (rejeu de décodeurs), journaux détaillés (interruptions, écritures
  registres), play-pool, loop-cap à paliers : rendement jamais isolé ou
  remplacé par la frontière/pool du noyau.

### Fait ici (tranches 2)

5. **Suivi `lda #page ; tam #bit` (S2, `fix_pce_tam*`)** — `DpIsa.acc_map_write`
   + `DpMachine.map_sel_write`, la simulation de banques de la closure suit la
   continuation sous les fenêtres re-mappées (générique : toute ISA à
   sélecteur écrit par A peut l'utiliser).

### Tranches suivantes (au plan général, pas ici)

| Objet | Où |
|---|---|
| Suivi `lda #page ; tam #bit` + fermeture par fenêtres MPR (`mapchange` dans `DpIsa`, M1) | `fix_pce_tam*` |
| Bank-dispatch statique (runs ≥3 mots à bits de fenêtre) + consommateur JPT1-PCE | `fix_pce_disp` |
| Siblings S5 (voisins des mots copiés vers le VDC) | après les canaux de copie |
| Timeline MPR (journal seq/pc/fenêtre old→new) en sortie | diagnostic |
| Énumération complète des index de table (`--rom-table-limit` du projet de référence, 256 index sans hypothèse d'alignement) | `fix_pce_ind` |

Technique de référence pour l'énumération d'index :
[rages4calm/pcenginerecomp](https://github.com/rages4calm/pcenginerecomp) (MIT),
dont l'analyseur statique opt-in par politiques de faits (ALU/branch/stack,
`docs/STATIC_DISCOVERY.md`) est aussi le modèle le plus propre de couche
statique composable — à comparer avec le solve concolique du noyau.
| Typage CD-ROM2/ADPCM par origine (taint disque) | `fix_pce_adpcm` |
| Go-Explore générique (archive d'états, empreinte écran, octet de vies ; 23,6 % observés sur Raiden contre 17,6 % en jeu aléatoire) | §3 du plan général |

Les nombres produits sur ROMs réelles restent des observations de l'outil.

## Fidélité d'après l'audit (27/12/2026)

`huc_isa` (inférence des MPR) traitait les opcodes `$53`-`$5A` et `$43`-`$4A` comme des TAM/TMA ; seuls `$53` et `$43`
le sont, avec le masque en opérande. Le runtime m0boy embarqué change aussi (ADC décimal, raster `$40`, première ligne
du fond, lecture de `$1402` et du VCE, bruit PSG) : voir [la contre-vérification](../../audits/pcengine-conformite.fr.md).

## Banc PC Engine CD (28/12)

- `bench_pcecd` ajouté dans `memscan/tests/bench_platforms.py` et la boucle CTest : disque
  synthétique de quatre secteurs, IPL chargeant le secteur 2 en RAM CD `$4000`, boucle de calcul de
  8 instructions en RAM CD, harnais CPU seul (sans trame ni VDC) avec K=64/192 calibré à la sortie
  de boucle. Référence : 14,50 instructions hôte par instruction invitée (interpréteur 58,75),
  consignée dans `bench_reference.json`, `CONVENTIONS-PLATEFORMES.fr.md` et
  `PERFORMANCES-PLATEFORMES.fr.md`. Test `bench_platforms.py ... pcecd` code 0.

## Différentiel aléatoire HuC6280 (30 décembre)

`m0boy/tests/test_pce_random.py` (CTest `pce_random`) : HuCards aléatoires, interpréteur contre code traduit (couverture entière et amincie, mode précis). Cinq défauts, tous corrigés dans m0boy :

- `BRK` était traduit en `STA` immédiat (le groupe `STA` de la table passait l'opcode 0 pour le mode absent) ;
- `SET` effaçait `T` aussitôt, et `PLP` effaçait le `T` qu'il venait de dépiler ;
- `TST` prenait `N` et `V` sur l'immédiat au lieu de l'octet lu ;
- **interpréteur** (donc aussi l'exploration deepeel) : `TRB` calculait `Z` sur `M & A` au lieu de `M & ~A` (lecture des deux cœurs mednafen) ;
- mode rapide : un `V` encore utile était jugé mort devant un `ADC`/`SBC`, qui ne l'écrit pas en décimal.

L'hôte PCE généré accepte désormais `--sync-log` : un point par instruction interprétée et par entrée native, suivi des registres ; `desync syncpoints` désigne le premier point dont le chemin ou l'état diffère.

Huit graines identiques, `pce_fidelity`, bout en bout et portage PCE verts. La suite complète reste à lancer.

## 0.630.0 : natif temporaire PC Engine

Les instantanés de l'exploration sont relus par l'hôte généré (`pce_bridge_state_io`), cartes HuCard seulement. La
campagne construit un scout natif dès la première couverture utile. Essai : `tests/pce_scout.py` (carte synthétique).
