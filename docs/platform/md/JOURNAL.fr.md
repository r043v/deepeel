# Mega Drive : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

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

## 0.117.0

MD : tables de dispatch (G2, partielle). `--bank-dispatch` : une suite d'au
moins 3 mots longs alignés, tous pairs, ≥ `$200` et dans la ROM (≥ 3 distincts),
est une table candidate de pointeurs de code ; chaque cible non exécutée dont
les 6 premières instructions se décodent (sans suite de 8 octets identiques)
est semée comme chemin forcé (plafond de 256 graines partagé avec
`--second-pass`). Rapport : `dispatch tables: N tables, N seeds, N refused
targets`. Test `md_dispatch` (`fix_md_disp` : 1 table, 3 graines, 2 → 20 octets
exécutés). Reste ◐ : tables d'offsets 16 bits relatifs, tables en RAM.

## 0.126.0

Mega Drive : inférence de voisins S7 (partielle). Après l'exploration, les
plages non observées d'un même octet (00/FF dès 8 octets, autres dès 32) sont
du remplissage inféré ; un trou de 3 octets au plus entre deux octets exécutés
est du code inféré ; un trou de 1024 octets au plus voisin d'octets observés est
de la donnée inférée. Le résultat vit dans `inferred`, jamais dans `flags` : une
inférence ne masque pas une observation. Ligne de rapport `map inference (S7,
not observations)`. Reste ◐ : pas de carte `.map` classée ni de rendu PNG pour
le MD (O1), donc l'inférence n'est visible que par ses compteurs.

## 0.129.0

Mega Drive : `--summary FILE` écrit un profil JSON compact de la run : octets
par classe de la carte (somme égale à la taille de la ROM), part connue,
compteurs de recherche (pas, chemins, fourches) et de saturation
(`sat_total/path/visit/queue/site`). Observations de l'outil, pas des mesures
de matériel. Reste ◐ pour O1 MD : pas de carte de chaleur.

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

## 0.135.0

MD C1 : le rapport donne `sections: N executed runs, R required (natural path), F
forced only` (une section = plage exécutée maximale ; requise si un octet a
tourné sur le chemin naturel) et le `--summary` JSON ajoute `sections` et
`sections_required`. Test `md_sections`. Pas de liveness par section.

## 0.140.0 (MD)

Films BizHawk `.bk2` pour Mega Drive (`--tas`) : le journal d'entrées est converti
en octets de manette 3 boutons (X/Y/Z/Mode ignorés), l'en-tête (clé `SHA1`/`MD5`
de 32 hex) est comparé au MD5 de la ROM (`src/core/md5.c`). Une différence donne
un **avertissement**, pas un refus : le film réel essayé (Sonic 1, 60 053 images)
porte une valeur d'en-tête différente du MD5 de la ROM jouée et se rejoue pourtant
jusqu'à la dernière image (« GMV replay: 60053 / 60053 frames », observation de
l'outil : 51 716 octets de ROM exécutés, 9,9 %, en 2 min avec `--max-total 2e9`).
Test `md_bk2_movie`. Option `--tas-any-rom` acceptée côté MD (supprime l'avertissement).

## 0.163.0 (archive RAM — événements SMC, MD)

Compteur SMC sur la RAM de travail MD (`$E00000+`, miroir 64 Kio) : un store (octet, mot ou long) dans des
octets déjà exécutés est rapporté « self-modifying RAM code ». Le compteur existe désormais sur GB, NES,
PCE, SMS/GG/SG/MSX et MD. La RAM du Z80 son MD n'est pas suivie. Test `md_explore` (fixture `fix_md_smc`).

## 0.164.0 (J11 — essai sur un vrai cœur)

`tools/lr_trial.c` charge un vrai cœur libretro (Genesis Plus GX, hors dépôt) sur une ROM fixture MD :
état sérialisé de 1 036 288 octets, rejeu de 20 trames identique après rechargement de l'état, RAM système
de 64 Kio exposée. `deepeel lr explore` refuse proprement sur ce cœur (niveau A : pas de trace) et rapporte
les dégradations. Le branchement sur les sessions de l'explorateur reste à faire.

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

## 0.185.0 — MD : source ROM dans l'archive `rtcode`, octets RAM corrigés

- Une écriture en RAM 68000 du même `MOVE` qui vient de lire la ROM (valeur contrôlée octet par octet) enregistre
  l'index ROM source ; l'archive `--rtcode` MD le porte pour le premier octet du code exécuté en RAM (`-1` sinon).
- Correctif : les octets archivés du code RAM venaient d'un `peek` de la ROM (donc faux, souvent 0) ; ils sont lus
  dans la RAM de travail. Fixture `fix_md_ramsrc.md`, test `rtcode_md_source`.
- Seules les copies d'un seul `MOVE` (ROM → RAM, même taille) sont rattachées ; `MOVEM`, blocs DMA et copies
  transformées ne le sont pas.

## 0.186.1 — MD : code généré, producteur rapporté

Le rapport MD ajoute `runtime code archive: N variants, A attached…, D generated with an approximate ROM producer…`.
Fixture `fix_md_ramgen.md` (mot ROM lu, inversé, stocké en RAM + `rts` immédiat), test `rtcode_md_generated`.
Limite constatée, épinglée par le test : le producteur est le dernier octet ROM lu avant le store, donc l'`rts`
stocké en immédiat reçoit aussi `1024` alors qu'il n'en dérive pas. Seule une provenance de dépendances exacte
(J14, reste ouvert) lèverait cette imprécision.

## 0.187.0 — MD : producteur par propagation à travers les registres

Le producteur de l'archive `rtcode` MD n'est plus « le dernier octet ROM lu » : une teinte (index ROM) suit D0–D7/A0–A7
et la RAM de travail, propagée instruction par instruction d'après le texte du désassemblage (`move`/`movea`,
`moveq`/`clr`, `lea`, ALU à deux opérandes, formes à un opérande ; `movem` et les pushs ne propagent rien). Le `rts`
stocké en immédiat n'a plus de producteur (`-1`), le mot ROM lu puis inversé puis stocké garde `1024`.
Limites : un seul index représentatif (pas l'ensemble des dépendances) ; modes d'adressage lus seulement comme
texte ; teintes des registres non remises à zéro entre chemins ; `movem`, `DIV/MUL` à paires, `exg`, `swap`
inter-registres non modélisés. J14 « provenance exacte » reste donc ouvert sur les autres plateformes et sur ces cas.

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

## 0.192.0 : MD, sessions jouées réparties sur `--jobs 2` (2026-11-04)

- `--jobs 2` accepte désormais une seule entrée si `--play-frames` et `--play-sessions ≥ 2` : l'instance
  primaire joue les sessions paires, la secondaire les impaires (`play_from/play_step`), puis fusion.
- Le rapport additionne `played sessions` des deux instances ; test `md_play_jobs` (union observée
  identique à l'exécution mono-instance sur la fixture).
- Limite : pas de pool de checkpoints partagé entre instances ; deux instances seulement.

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

## 0.209.0 : J1 MD, pool de checkpoints partagé (2026-11-04)

`--play-pool N` (MD, N ≤ 64, 0 par défaut), même schéma que NES et PCE : checkpoint toutes les 256
frames jouées (hors démo), chaque session suivante repart d'un checkpoint tiré au hasard au lieu de
la mise sous tension. Test : `md_play_pool` (« checkpoint pool: K kept, S sessions started from
one »). Reste : GB/Z80, multi-thread. Observation de l'outil, pas une mesure matérielle.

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

## MD : reprise de l'arbre de choix avec `--resume` (F2) (0.222.0)

Comme NES (0.220.0) et PCE (0.221.0), la reprise MD recharge l'arbre sauvegardé quand un lot disque
est en attente ; les éléments du lot portaient déjà leur identifiant de nœud, qui était remis à zéro
à la relecture : il est maintenant conservé (ramené à 0 s'il dépasse l'arbre rechargé). Rapport :
`choice tree resumed: N nodes reloaded`. Test `md_explore` : il échoue si le chargement est
désactivé.

## MD : coupe de glissade de padding par défaut (D13/D14) (0.231.0)

Seize octets nuls consécutifs exécutés comme code (`ori.b #0,d0` en glissade) coupent désormais le
chemin par défaut, comme sur NES et PCE ; `--no-cut-padding` rétablit l'ancien comportement. Le
compteur `padding cuts` reste rapporté. Risque assumé : une ROM dont du vrai code serait fait de 16
mots nuls consécutifs serait coupée (cas jamais observé en pratique, signalé par le compteur). Les
fixtures `md_entry` et `md_second_pass`, qui exécutent volontairement des zéros, passent
`--no-cut-padding`.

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

## MD : `--pad-full`, les 256 masques du pad (D10) (0.245.0)

Même option que NES : à chaque site de lecture du pad (`$A10002/3`), les 244 masques à trois
boutons absents du catalogue de 14 sondes sont proposés (clé site × masque, une fois). Hors
défaut. Test `md_pad_full` (258 sondes sur le site de la fixture : 14 + 244).

## 0.247.1 — MD : arrêt vérifié toutes les 2^20 instructions

`run_sliced` (MD) découpait le chemin en tranches de 2^24 pas et ne regardait SIGINT/limite de temps qu'entre deux
tranches : un `--unbounded` arrêté ne répondait qu'après la tranche en cours. Tranches ramenées à 2^20 pas.
Observation de l'outil (Castle of Illusion, `--unbounded`, SIGINT à 20 s) : 1 048 576 pas, 57 389 fourches spoolées,
soit une fourche pour 18 pas environ ; le « chemin sans fin » du diagnostic J13 n'était donc pas un blocage mais un
débit de ~45 000 pas/s dominé par l'écriture du spool.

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

## 0.249.6 (MD, S3 : `movea.l d16(Am),An`)

`s4_ptr_table` accepte aussi `movea.l d16(Am),An ; jmp (An)` : Am (valeur vivante) + d16 désigne l'entrée lue, et les
longs qui la suivent sont les entrées voisines. Même validation (la cible observée doit être une des entrées lues, au
moins deux entrées valides en ROM). Les entrées *avant* l'entrée lue ne sont pas explorées (la base de la table n'est
pas connue dans ce cas). Fixture `fix_md_s4p5`, test `md_s4_ptr_disp`. Reste : An calculé par ALU (`adda`).

## 0.187.6 — `md explore --time-limit SEC`

Arrêt gracieux au mur d'horloge (alarme → drapeau vérifié par la boucle principale ; le rapport est écrit, comme
pour un mur de pas). Vérifié sur Sonic : `--time-limit 30` s'arrête à 30,6 s réelles, 62,5 M pas. Vérifié aussi avec `--jobs 2` (21 s réelles pour 20 demandées, 42,5 M pas ; temps utilisateur ≈ temps réel, donc un seul cœur : `--jobs 2` partage le travail par `--entry` (`jobs.c`) et retombe sur une instance, avec un message sur stderr, s'il y a moins de deux `--entry` ; sans `--entry`, il n'y a rien à répartir). `--unbounded` est ajouté en 0.187.8 (ci-dessous).

## 0.187.8 — `md explore --unbounded`

Exception décidée par le propriétaire (cf. `AGENTS.md`) : lève les plafonds de pas total, de pas par chemin, de forks
par site et de visites par instruction ; la file en RAM reste modeste (`--queue-max` ≥ 4096 par défaut) et l'excédent
va dans un lot disque `<texte>.lot` (ou `--lot`), repris par un run ultérieur. Le seul arrêt est l'épuisement,
`--time-limit` ou SIGINT. Le pruning « les deux côtés couverts » est conservé.

Pour que l'arrêt soit honoré sans borne de pas : l'exécution est découpée en tranches de 2^24 pas (`run_sliced`) et
`push` refuse tout nouveau travail une fois l'arrêt demandé. Vérifié sur Sonic : `--unbounded --time-limit 30` rend la
main à 43 s réelles (rc 0, rapport écrit) ; 16,7 M pas, 65 024 forks écrits au lot. Observation de l'outil, pas une
mesure de matériel. Attention : le lot grossit vite (≈ 3,4 Go en quelques minutes sur Sonic) — surveiller le disque.
Non vérifié : un run `--unbounded` jusqu'à épuisement.

## 0.249.9 (MD, O2 : `--cov` et `--romdata`)

MD compte les lectures de données du CPU par octet de ROM (`data_hits`, chemins naturels, saturant) à côté des départs
d'instruction (`exec_hits`). `--cov FILE` écrit « décalage drapeaux coups » (1 exécution, 4 spéculatif, 8 donnée ; les
coups ne comptent que les chemins naturels, un octet atteint seulement par un fork garde 0) ; `--romdata FILE` écrit
« page coups » par page de 256 octets lue. Le format `.cov` MD n'a pas de colonne de banque (une seule fenêtre linéaire).
Test `md_cov_romdata`. Les lectures DMA ne sont pas comptées.

## 0.249.14 (MD, C3 : dédup exacte persistée)

Avec `--exact-dedup` et `--spool`/`--resume`, MD écrit l'ensemble des hachages « hors horloges » dans `<spool>.exact`
(en-tête `DPXS`, étiquette = taille de la ROM, helpers `dp_set_save`/`dp_set_load` dans `src/core/hashset.h`) et le recharge
à la reprise ; le rapport ajoute « N hashes loaded from the previous run ». Plafond de l'ensemble porté de 2^10 à 2^22 clés ;
un ensemble plein renvoie -1 et l'état est conservé (jamais jeté). Test `md_exact_persist`. L'étiquette ne contrôle que la
taille de la ROM, pas son contenu : reprendre avec une autre ROM de même taille chargerait des hachages sans rapport.

## 0.249.16 (MD, D10 : `--pad-full6`)

`--pad-full6` (implique `--pad-full`) sonde, à chaque site de lecture de manette, les 256 masques du pad 3 boutons combinés
aux 16 états X/Y/Z/Mode du pad 6 boutons (4 096 forks par site, dédupliqués par (pc, masque, ext)). Hors défaut : coûteux.
Test `md_pad_full6` (4 352 sondes sur `fix_md_pad6`). Le multitap n'est toujours pas modélisé : D10 MD reste ◐.

## 0.249.19 (MD, C1 : `speculative` compté)

Le rapport MD ajoute « N speculative (static closure only) » : plages maximales d'octets marquées par la fermeture statique
(`stat` 3) mais jamais exécutées ni forcées ; le `--summary` JSON gagne `sections_speculative`. MD n'a pas de liste de
sections typée : seul le compte est exposé. Test `md_speculative` (`fix_md_dma_fault`). C1 MD reste ◐ : pas de liveness.

## 0.249.27 (G3 MD ✅)

G3 MD : `--entry ADDR` est fait ; `--seed-banks` est sans objet tant que la machine MD ne modélise pas de commutation de banque
ROM du 68000 (SSF2 non modélisée, la fenêtre de banque du Z80 est suivie à part). La cellule passe ✅ sur ce périmètre ;
elle sera rouverte si SSF2 est modélisée. Aucun changement de code.

## 0.249.28 (MD : shoots du film, J2 ✅)

Pendant le rejeu d'un film MD (GMV/BK2), l'état de la machine est mis en file d'exploration tous les `--shoot-every N` cadres
(défaut 256, 0 = aucun) : le code atteint par fourche depuis ces points du chemin joué est exploré comme les autres fourches
(étiquette « forcé », jamais « naturel »). Le rapport affiche `GMV shoots: N checkpoints queued`. Test `md_movie_shoots`
(`--shoot-every 1`, 3 états pour 4 cadres). Cellule J2 MD passée ✅.

## 0.249.39 (MD : reprise d'un spool dans un autre processus)

`dp_mdmach_load` recopiait l'état entier, pointeurs compris : après une reprise de `--spool` par un nouveau processus,
le Z80 sonore appelait un `read` mort et plantait (SIGSEGV observé sur Sonic). La charge conserve désormais les
pointeurs du processus courant (callbacks du bus Z80, `ym_log`, `coverage`, `screen`, hooks). 172 tests verts. La
reprise de Sonic tourne ensuite sans plantage (observation de l'outil ; fin du run non encore documentée).

## 0.249.82 — sections vivantes (C1 liveness)

Les sections (courses exécutées maximales) sont désormais construites en
direct pendant l'exploration et portent leur **liveness matérielle** : les
blocs que la section lit ou écrit réellement (video, sound, input, bank/mapper,
sram, sys), dérivés des accès registres attribués à l'instruction courante.
Le rapport liste les 64 premières sections avec leur verdict (required/forced)
et leurs blocs vivants ; les suivantes sont comptées. Avec `--jobs 2`, les
sections du secondaire rejoignent celles du primaire (union des courses, hits
au plus grand compte, liveness OU-ées) et toutes sont triées en ordre
canonique (premier octet) au moment de la finalisation. Test
`md_section_liveness`. Ces liveness préparent l'éviction par contexte C2 sur
le modèle GB (projection de l'état sur ce que la section lit réellement).

## 0.249.84 — C2 par liveness de section : `--ctx-live` (mesuré, rejeté par défaut)

`--ctx-cap N --ctx-live` remplace la clé grossière (pc, D0-D7, A0-A7, SR) par
l'identifiant de la section cible et l'état machine **projeté sur les blocs
que cette section touche** (`dp_mdmach_state_ctx_hash_live` : registres et SR
toujours ; VDP, son, bank/SRAM, interruptions selon la liveness apprise).
Quand la liveness d'une section grandit, son haché change et les admissions
se rouvrent sans réinitialiser l'ensemble vu.

Mesure (Sonic the Hedgehog, 3 M pas, cap 1) : la clé projetée **réduit le
travail de moitié mais aussi la couverture de moitié** (261 571 pas, 493
courses, 5 184 octets exécutés contre 410 513 pas, 932 courses, 10 794
octets sans éviction ; la clé grossière garde les 10 794 octets avec 419 761
pas). Cause : la projection ne porte ni la RAM de travail ni la VRAM (64 Kio
chacune, uniques à quasi chaque push — mesuré sur la fixture `md_ctx_cap` :
15 courses au lieu de 2) ni la manette (la différence même des sondes D10 :
chaque génération de boucle de lecture se ré-admet). Les états évincés
différaient donc par des composantes non modélisées que la section lit
réellement — même échec que le C2 NES par fenêtres 16 Kio. Le défaut reste
la clé grossière ; reprise quand les sections porteront leurs pages de RAM
lues (sémantique GB). Test `md_ctx_live` (la clé projetée évince et le
rapport dit « section-projected »).

## 0.249.92 — frontière partagée (§6) : `--defer-tiers` (couverture en hausse)

Comme NES et PCE (0.249.90-91) : l'admission des continuations coupées passe
par la politique partagée `src/explore/frontier.c`. Une course dont le
budget propre (`--path-steps`) s'épuise — sans mur global ni SIGINT — garde
son état machine (registres, writers, watch) et reprend avec un budget ×4,
jusqu'à `--defer-tiers N` (0 : coupes finales, défaut). Les fourches
héritent du palier de leur parent, les restes vont au lot disque, la raison
reste ouverte (issue `deferred` dans l'arbre). Mesure (fixture `fix_md_pad`,
`--path-steps 50`) : 28 continuations reportées et toutes reprises, 57
courses contre 29 sans déferral au même budget. Rapport : `frontier:
deferred steps/loop; resumed; final; dropped`. Test `md_defer_tiers`.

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

## 0.301.0 — workers génériques (clone), sonde manette MD, avancement

- **Un worker = un contexte complet et propre** (CPU, RAM, VDP, etc.) : `clone`
  est maintenant fourni par MD, NES et PCE (Sega l'avait déjà pour 2 backends).
  Les globales de m0boy (`md_trace`, `machine`, caches PPU/VDC, `nes_trace`)
  sont compilées `__thread` (`MD_THREAD_LOCAL` / `M0_TL`, vides par défaut
  côté m0boy). NES/PCE ouvrent leur runtime paresseusement dans le thread du
  worker, et le noyau pose les observateurs depuis ce thread.
- Observations de l'outil : NES SMB 1 job 2,9 s, 4 jobs 1,7 s, natural 4720 →
  4715 ; PCE Raiden natural 3832 → 3835 (4 jobs, sans gain de débit pour
  l'instant) ; MD Sonic 8 jobs : natural 474 identique.
- **Sonde manette MD** (technique 2) : `dp_machine_md_hooks()` fork une
  variante par manette tenue quand une instruction lit $A10003/$A10005. Sur
  Sonic 1 elle ne se déclenche pas (0 site) : les chemins restent dans le boot
  (le registre 1 du VDC n'active jamais l'IRQ vblank, SR=$2700), la lecture
  de manette est donc hors d'atteinte. Piste : forcer l'IRQ vblank (fork d'IRQ).
- `max_path_steps` MD à 50 M, `visits_per_pc` à 2 M (boot : 262 144 itérations
  du checksum).
- **Avancement** : une ligne sur stderr toutes les 5 s (`--progress N`, 0 =
  silence) : pas, débit, chemins, file, workers actifs, octets ROM natural/forced.
  Compteurs atomiques + thread moniteur ; pas de bus d'événements.

## 0.302.1 — MD : coupe de budget sans double exécution

Cause du plafond MD à 474 octets sur Sonic 1 : le crochet de pas du runtime m0boy levait le
défaut « budget » mais l'instruction s'exécutait quand même ; `dp_mdmach_run` remettait alors
le pc sur elle et elle était rejouée (un `bsr` coupé poussait deux adresses de retour, le `rts`
suivant dépilait 0 et relançait le boot). Correctif dans `md_full_step_interp` (m0boy) : pas
d'exécution après un défaut. Observation de l'outil sur Sonic 1 (`--max-total 40000000`) :
naturel 474 → 3518 (1 worker), 3274 (4 workers) ; forks IRQ 197, sondes manette 14 sur 2 sites
(ancien moteur ≈ 2088).

## 0.302.5 — sessions longues, bornes de temps, correctif ROM MD partagée (noyau)

Sessions mutualisées (toutes plateformes exposant `DpMachine.frame` : Sega, NES, PCE, MD) : une seule session
*attract* (aucune entrée) de `--attract-frames N` trames (6000 par défaut, ≈ 10 min de jeu), prioritaire au tirage,
avec son propre budget de pas (ni consommé ni borné par `--max-total`). `--attract-stall N` l'arrête après N trames
sans nouvel octet de ROM exécuté par la session (1200 par défaut, 0 = jamais). `--play-frames`/`--play-sessions`
restent disponibles (désactivés par défaut). Le compteur de trames est une horloge relative, hors état sauvegardé.

Bornes génériques optionnelles, valables pour toute plateforme passant par le noyau : `--min-time S` (aucun arrêt
par stagnation avant S secondes), `--max-time S` (arrêt dur), `--stall-time S` (arrêt après S secondes sans nouvel
octet de ROM couvert). L'arrêt vide la file (le spool disque restant est rapporté) ; le rapport dit `halted: ...`.

Correctif MD : le tampon ROM `md_rom` est global ; chaque worker qui s'attachait le remettait à zéro puis le
recopiait pendant que les autres l'exécutaient (workers à 0 % CPU, couverture aléatoire avec `--jobs ≥ 5`).
`dp_mdrom_set` ne recharge plus que si le contenu change, sous verrou. Observation de l'outil (Sonic, 50 M pas) :
24182 octets naturels avec 5, 8 et 16 jobs (avant : 437 à 1148 selon les exécutions).

## 0.303.7 — technique 1 active sur MD ; `flow` et `on_read` en 32 bits

Trois défauts empêchaient la résolution concolique sur MD : `DpObservers.on_read/on_write` tronquaient les adresses
sur 16 bits ; `DpIsa.flow` recevait un `pc` 16 bits, donc les cibles de Bcc au-delà de 64 Ko étaient fausses et ces
conditionnels jamais forkés ; `dp_mdmach_rom_visible` déclarait « ROM » toute adresse (y compris $A1xxxx), si bien que
les lectures de RAM/E-S n'étaient pas suivies. Tous passés en 32 bits / bornés à $400000.
Observation de l'outil, MD Sonic 3, 60 M de pas, 8 workers : forks résolus 0 → 1 726 ; naturel 31 744 → 31 904,
forcé 3 132 → 10 176. Suite complète à rejouer.

Parité MD, seconde ROM (QuackShot, 60 M de pas, 8 workers, observations de l'outil) : octets d'exécution naturels
noyau 22 230 contre ancien moteur 22 218 (`--cov` : flag 1 sans flag 4 ; le champ flags de l'ancien MD est en 2ᵉ colonne,
celui du noyau en 3ᵉ). Noyau ≥ ancien ; avec Sonic 3 (31 904 naturels) la parité MD porte sur deux ROMs.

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

## Fourches d'interruption du noyau (0.342.0)

La fourche IRQ du noyau (`irq_alt`) offre désormais les **deux sources** : `delay` 1
synthétise la V-int à ce site (le jeu a les interruptions de trame armées, bit 5 du
registre VDP 1), `delay` 2 la **H-int** (bit 4, le compteur de lignes du registre VDP 10) —
le runtime lève les deux naturellement sur ses propres lignes, la fourche ajoute la
variante où l'interruption tombe ici ; le masque IPL (`SR >= 6`) vette tout. Les sources
sèment le handler dans des contextes que le flux naturel ne produit pas (l'interruption
entre deux instructions arbitraires du site), bornées par les caps de fourches existants.

## Index musical (0.340.0 — sans objet sur MD)

`--music-index` n'existe pas sur MD : aucun format rip de chip-musique 68000 n'est
porté par l'index DPMDX002 (gbs→GB, nsf→NES, hes→PCE, kss→MSX et Sega 8 bits, et le
kss ne couvre pas le 68000). La voie MD reste le replay TAS/moteur Z80 documenté
ailleurs ; ajouter un format MD (VGM avec table d'entry points) est une ouverture,
pas une promesse.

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

## 0.406.0 — forks de dispatch, constantes de `lea d16(pc)`, tables sur chemins forcés

- **Forks de dispatch** : chaque cible d'une table de code exécutée (`code_table`) pas encore couverte devient un chemin forcé, une fois par (table, cible), jamais depuis un chemin forcé ; compteur `dispatch forks` dans le rapport, `--no-dispatch-forks` pour les couper.
- **`lea d16(pc),An`** est suivi comme constante prouvée (`isa_reg_effect` 68000) : `lea table(pc),a1 ; jmp helper` résout la table lue par l'aide partagée (`sub_B186` de Streets of Rage).
- La fermeture des tables de code tourne aussi sur les chemins forcés (leurs registres sont concrets) ; les forks restent réservés aux chemins naturels.
- Mesure (observation de l'outil, SoR, 10 min, référence IDA) : code manquant 38,0 % → 22,2 %, code prouvé 26 284 octets ; 729 octets marqués code sont des données de la référence (≈ 1 %).
- Outil : `tools/cov_compare.py ref.cov ours.cov` (plus gros trous de code).

## 0.407.0 — tables d'états d'objets (`move.w T(pc,Xn),Dn ; jmp T(pc,Xn)`)

- L'idiome 68000 de Sonic 1 (`move.w Idx(pc,d0.w),d1 ; jmp Idx(pc,d1.w)`) n'était reconnu que si les deux déplacements `d8` étaient égaux ; or les deux instructions sont à des adresses différentes. La comparaison porte désormais sur la **base effective** (test `obj state table`).
- Mesure (observation de l'outil, Sonic 1 REV00, 10 min, film 1843S, référence s1disasm) : code exécuté ou prouvé 75,5 % → 89,5 % (exécuté 51,3 %, prouvé sans exécution 34 254 octets).

## Tables de code : deux trous trouvés en comparant aux dasm (0.409.0, observations de l'outil)

Chaque essai de couverture est comparé au désassemblage de référence ; les écarts ont désigné deux limites du suivi des tables de code (`code_table_targets`, `isa_code_table`).

- **Plafond de 128 entrées** : la table d'objets de Sonic 1 (`Obj_Index`, pointeurs longs) a des ids jusqu'à `$8C` ; au-delà de 128 entrées, ses objets (ex. `ScrapEggman`) n'étaient jamais suivis. Le plafond est `DP_CODE_TABLE_MAX` = 256 (ids sur un octet). Sonic 1, film 1843S, 10 min : code de référence « exécuté ou prouvé » 77,2 % → 96,4 % (la part exécutée, 52 %, ne change pas : le film couvre le début du jeu).
- **Mot haut posé par le dispatcheur** : Streets of Rage appelle `lea Table(pc),a1 ; jmp $15848(pc)` ; le dispatcheur fait `moveq #1,d0 ; swap d0 ; move.w 0(a1,d0.w),d0 ; movea.l d0,a1 ; jmp (a1)`, donc les entrées 16 bits sont des adresses `$1xxxx`. Le suivi lisait `$750A` au lieu de `$1750A`. `DpCodeTable.hi` reprend le `moveq #k,Dn ; swap Dn` qui précède la lecture. Streets of Rage, exploration autonome 10 min : code de référence manquant 22,0 % → 15,3 % (prouvé sans exécution 23 840 → 40 038 octets ; la part exécutée est plus basse qu'à 47 min).

Ces chiffres sont des observations de l'outil (pas des mesures de matériel). - **Base de table posée par l'appelant** (`lea T(pc),a5 ; jmp helper`, Streets of Rage) : trois causes cumulées. `jmp` effaçait tous les registres connus ; les ALU vers Dn (`andi.w #$7F,d0`…) aussi, alors qu'elles n'écrivent qu'un registre : `reg_effect` du 68000 n'efface plus que le registre écrit. Un helper déjà connu est reparcouru une fois par contexte de registres (adresses ROM tenues). Le budget d'un parcours croît avec le nombre d'entrées de table (borné à 16 × `CLOSURE_INSTR`). Streets of Rage, exploration autonome 10 min : code de référence manquant 15,3 % → 10,0 % (prouvé sans exécution 39 288 → 43 952 octets).
- **Tables reconnues aussi en parcours non fiable** (après un `jsr`, dont la suite n'est pas de confiance) : cibles provisoires, confirmées par un parcours fiable ou l'exécution. Streets of Rage, 10 min : manquant 10,0 % → 4,8 % (prouvé sans exécution 43 952 → 49 124 octets).
- **Base de saut décalée** (`tdelta`) : quand le `jmp 2(pc,d0.w)` du dispatcheur a sa base quelques octets après celle de la lecture (`move.w 4(pc,d0.w),d0`), `isa_code_table` conserve l'écart (champ `tdelta`, pairs, ±8 octets) et `code_table_targets` l'ajoute à chaque cible (Streets of Rage, dispatcheur `$293C-$2944`).
- **Relecture TAS sans plafond** : `DP_WATCH_FPS=0` lève le plafond de cadence du watch. Constat : sur Sonic 1 1843S, la WRAM du noyau est identique, trame par trame, à celle du harnais m0boy en réglages par défaut (3600 trames) ; l'écart avec Gens (ressort vers la trame 3400) vient donc des réglages de l'horloge (Clown exact / mode Gens) et non du noyau d'exploration.
- **Échantillon à la V-int côté noyau** (`DP_MD_DSY_VINT=<fichier>`, diagnostic) : le noyau écrit un DSY1 (WRAM + registres) à l'entrée du vecteur de V-int, pour la seule relecture principale (les forks restaurés sur la même machine rejouent des trames déjà vues et sont écartés : sans ce filtre, les échantillons sont pollués et l'on croit à tort le noyau décalé). Observation de l'outil, Sonic 1 1843S, réglages Gens (`DP_MD_CLOCK_OFF=0`, `DP_TAS_PAD_SHIFT=1`) : le noyau est identique au harnais m0boy en mode Gens (WRAM hors pile) sur les échantillons 0 à 123 ; la première différence est l'échantillon 124 (`$F62A` : 18 chez Gens et le harnais de référence, 0 chez le noyau), exactement la divergence m0boy/Gens déjà décrite. Cette divergence au V-int 124 était en réalité un défaut du noyau (voir ci-dessous), pas de m0boy.
- **Cause de l'écart noyau/harnais (corrigée, 0.411.0)** : le noyau découpe l'exécution en budgets de pas ; une reprise en milieu de ligne rejouait le travail de début de ligne, dont `md_full_gens_dma_line` (avance du DMA à la manière de Gens). Le DMA finissait trop tôt, la section masquée du chargement de niveau était plus courte (V-int 123 à la trame 334 ligne 258 au lieu de 336 ligne 144) et le V-int 124 arrivait trop tôt (`$F62A` = 0 au lieu de 18). Le travail de début de ligne n'est plus rejoué à la reprise (adaptation CMake). Observation de l'outil, Sonic 1 1843S, réglages Gens : le noyau est identique au harnais m0boy sur 2900 échantillons de V-int, et à Gens-rr sauf les échantillons 168 et 386 (transitoires, déjà connus).
- Options de relecture : `DP_TAS_PAD_SHIFT=k` (le film voit son entrée k trames plus tard, films Gens-rr : 1) et lissage du watch (tampon de 360 images, `DP_WATCH_SMOOTH=0` le coupe).
- **Entrée verrouillée à la première ligne active** (`DP_MD_PAD_LINE0=1`, avec `DP_TAS_PAD_SHIFT=0`) : Gens-rr applique l'entrée de la trame n dès la première ligne active, alors que le noyau l'applique au V-int qui ouvre la trame. Les lectures faites pendant l'affichage actif voyaient donc l'entrée précédente (décalage d'une trame qu'aucun `DP_TAS_PAD_SHIFT` entier ne corrige). Avec cette option le noyau applique l'entrée en attente à la ligne 38 de sa trame. Observation de l'outil, Streets of Rage film 1064M, réglages Gens : identique à Gens-rr sur les 556 échantillons de V-int du dump, alors que le réglage `DP_TAS_PAD_SHIFT=1` divergeait à l'échantillon 92 (Start lu une trame plus tard). Castle of Illusion film 233S : identique à Gens-rr sur les 2581 échantillons avec cette option (le réglage `DP_TAS_PAD_SHIFT=1` donnait un écart dès l'échantillon 78 sur ce dump). SoR 130M : sans changement, première différence à l'échantillon 4760 (`$DB9D`, octet de phase, hors entrée). Sonic 1 non revérifié avec cette option (mode par défaut inchangé).

## Technique B10 : adresse de routine immédiate parquée en RAM (0.412.0)

Un `move.l #routine,<case RAM>` exécuté (taille mot long, source immédiate, destination en RAM `$FF0000+` ou Z80)
dépose une adresse de code dans une variable que le jeu appelle plus tard par `movea.l`/`jsr (a1)` — c'est le
dispatch par état de Ristar et de Streets of Rage. Le noyau marche désormais cette adresse comme entrée non
fiable (confiance 0) de la fermeture statique ; le compteur « RAM-parked code pointers » l'indique dans le résumé.
Observations de l'outil face aux dasm : Ristar 49,9 → 66,5 % du code IDA couvert (34 393 pointeurs parqués) ;
Streets of Rage, code de référence manquant 9,1 % → 4,8 % (sans film). Restes : blocs atteints par des tables de
sauts indexées ($294E, $1727A, $113C8 en SoR ; $397EC en Ristar).

## Technique B11 : tables d'adresses de routines reconnues par leur forme (0.414.0)

Streets of Rage range ses objets dans une table de mots `$1D40-$1E0E` (`$2140 $2140 … $291E $291E …`) dont le lecteur n'est
jamais exécuté par l'exploration sans film : aucune lecture de la table n'est observée, donc aucune cible suivie (`$294E`,
`$284A`, `$291E`, premier trou de la comparaison au dasm). Au démarrage, le noyau cherche dans la ROM (68000, adresses < 4 Mio)
les suites d'au moins 6 entrées alignées de 16 ou 32 bits dont chaque valeur pointe une adresse ROM paire précédée d'un
terminateur (`rts`, `rte`, `rtr`, `bra`, `jmp`) ; les zéros sont tolérés dans la suite, un mot isolé aussi en 16 bits. Chaque
entrée est marchée comme entrée non fiable (code provisoire, jamais « exécuté » ; compteur « RAM-parked code pointers »
partagé). Observation de l'outil, SoR sans film, 150 s, 4 fils : code de référence manquant 12,1 % → 9,0 % (prouvé sans
exécution 77 587 → 80 601 octets). Ristar, 150 s : statique/spéculatif 55,6 → 60,7 % du code IDA (les parts exécutées
diffèrent d'un run à l'autre). Limite : une table dont les cibles ne suivent pas un terminateur n'est pas vue.

Extension de B11 (même version) : les entrées 16 bits sont aussi complétées par un numéro de banque `k` (`moveq #k,Dn ; swap Dn`
du dispatcheur, tables d'états de SoR vers `$1xxxx`), une valeur répétée prolonge la suite (état au repos répété), et une cible
est plausible quand elle suit un terminateur **ou** démarre une chaîne d'au moins 3 instructions légales finissant par un retour
ou un saut (les routines d'une table ne suivent pas toujours un `rts`) ; la suite doit alors compter au moins 12 entrées.
Observation de l'outil, SoR sans film, 150 s : code de référence manquant 9,0 % → 3,2 % (prouvé sans exécution 80 601 →
86 295 octets) ; contrepartie : 10 457 octets provisoires hors du code de référence (49 % de précision sur le gain), tous en
code provisoire (jamais « exécuté »). Avec un seuil de 6 entrées : 0,8 % manquant mais 16 455 octets hors référence.

Ristar avec B11 étendu (seuil 12), sans film, 150 s, 4 fils : code IDA couvert 66,1 % → 99,7 % (exécuté 11,8 % + statique/spéculatif 87,9 %), 1 463 octets exécutés hors du code IDA. Observation de l'outil ; la part statique est provisoire (non exécutée).

Mesures finales de la session (B11, seuil 12, observations de l'outil) : Streets of Rage sans film, 600 s, 4 fils : code de référence manquant 1,3 % (exécuté 42,7 %, prouvé sans exécution 54 329 octets) ; plus grands trous restants `$1893A` (82 octets), `$1884A` (78), `$188F2` (64). Ristar : quatre adresses du dasm IDA restent non couvertes (`$397EC`, `$3BDBA`, `$3B134`, `$DA9A`) : elles suivent des données (pas de terminateur) et `$DA9A` est une entrée de table longue mêlée de cases partagées ; assouplir la forme (cases ROM quelconques) n'a rien gagné (99,6 %), essai retiré.

Films Gens anciens (`TEST6` et avant, ex. Castle 250S) : sans octets de manettes dans l'en-tête, ils étaient refusés (« unsupported controllers ») et le watch tournait sans entrées. Un champ vide sur une version < `A` vaut deux manettes à 3 boutons. Castle 250S, réglages Gens : 2258 échantillons de V-int, WRAM identique à Gens-rr (0 échantillon à plus de 30 octets d'écart). Observation de l'outil.

## 2026-12-27 — conformité du runtime m0boy

Avec m0boy `8d2da8df` : DMA fill et copy, règles des ports VDP, miroirs de la RAM, PSG à l'atténuation 15.
Sonic 1 (2410M) et Streets of Rage (1064M) inchangés (RAM et image, trames échantillonnées).
Détail : [megadrive-conformite](../../audits/megadrive-conformite.fr.md).

## 2026-12-28 — mapper SSF2 (plan 68000, M1)

deepeel accepte les cartouches jusqu'à 32 Mio : les registres `$A130F3` à `$A130FF` changent la banque de 512 Kio d'une
fenêtre, et la couverture est indexée par l'offset en ROM. Un `STOP` qui masque tous les niveaux termine le chemin au lieu
de boucler sans fin. Témoin `md_ssf2_chain` ; limites dans le [plan 68000](../RECOMPILATION-M68K.fr.md).

## 2026-12-28 — trace desync et code en WRAM (plan 68000, M2)

`md_pc` et `md_host` écrivent leurs trames en DRP1 (`DEEPEEL_REF_PIPE`) : `deepeel desync` compare natif et `--interp`.
Témoin `md_wram_chain` : routine copiée en WRAM, mot d'extension modifié puis rétabli ; la couverture garde la provenance
ROM et le programme recompilé interprète ces passages. Détail : [plan 68000](../RECOMPILATION-M68K.fr.md).

## Conformité : restitution v1 des manques par le profil compact (28/12)

- `m0boy/targets/megadrive/runtime/md.c` inclut `m0_partial_cov.h` et signale chaque instruction
  interprétée par `md_seen`/`m0_cov_add_v1` ; le générateur copie l'en-tête dans le projet compact.
- `m0recomp` accepte `--coverage` avec `--target desktop` ; `cov_loop_md` couvre aussi une fixture
  compacte (`md_desktop`, branche au-dessus d'un trou, RAM de travail) : 18 lignes initiales,
  13 manques compilés, aucun manque restant, empreintes égales au passage `--interp`.
  `test_megadrive_e2e.py` reste vert.

## Mega Drive desktop : émetteur 68000 commun par régions (28/12)

- `--target desktop` passe par `generate_full_native` : runtime complet (MdFull, VDP, Z80, son) et
  émetteur 68000 commun par régions ; l'hôte sans SDL `md_host` (`md_host_full.c`) rend la dernière
  image en PPM et imprime les empreintes.
- `cov_loop_md` cible `desktop` vérifie sur la fixture à deux blocs séparés qu'au moins 2 régions
  sont émises et qu'aucun `switch (m->pc)` n'est produit ; `cov_loop_md` et
  `test_megadrive_e2e.py` passent. Le profil compact n'est plus généré ; `md_ssf2_chain.py` attend
  l'acceptation de la cartouche bancée par desktop.

## Mega Drive : suppression du décodeur 68000 local (28/12)

- `system/megadrive/generator.cpp` ne porte plus `Instruction decode()` ni la branche du profil
  compact : desktop, pc et aka passent tous par `m68k::emit_m68k` (traducteur commun).
- `test_one_translator.py` retire l'exception datée du manque 12 ; avec le décodeur supprimé et
  l'exception encore présente le test échouait (« stale dated exception »), puis passe :
  `one translator per processor: 11 processors checked`. `cov_loop_md` et
  `test_megadrive_e2e.py` restent verts.

## 30 décembre 2026 — Recompilation du 68000 en WRAM

Les profils `--cov` contiennent les variantes exécutées en WRAM avec adresse, visites et octets
(`# m68k-ram ff8000 38 303cc001`). Ces commentaires préservent les index ROM et les anciens lecteurs.
Le générateur compile une variante par adresse et contrôle les octets avant chaque instruction.

## 30 décembre 2026 — Rejeu BizHawk 2.9.1
Le lecteur BK2 transmet A, B et C sur les bits 4, 5 et 6, avec ou sans LogKey.
Le profil Mega Drive règle les délais du VDP et du Z80. Sur Ristar JP 5863M,
la première différence WRAM passe de la trame 158 à 165. La synchronisation reste partielle.

## 30 décembre 2026 — Son Mega Drive : journal PSG+YM, rejoueur hors machine, coût du son (étape 0 du [plan](PLAN-PORTAGE-SON.fr.md))

- `--ym-log` journalise désormais toutes les sources du son, datées à l'échantillon FM
  (`audio_time/1008`, une écriture datée k précède l'échantillon k) : `S B RR VV` (YM2612, forme
  historique), `S p VV` (PSG SN76489), `S r` (ligne de reset du YM2612), en-tête `# md audio log pal=N`,
  trailer `samples N` (le nombre d'échantillons FM produits — il fixe la longueur de sortie). Écriture
  factorisée dans `md_audio_core.h` (`md_audio_journal_*`).
- `md_audio_core.h` (en-tête seul, sans CMake de projet généré à changer) : le PSG et le « tuyau »
  (rééchantillonnage 44,1 kHz, retrait du continu, anneau de sortie, `audio_hash`) sortis de
  `md_full_audio.c`/`md_full.h` ; `MdFull` embarque `MdAudioPipe` à la place des champs éclatés, disposition
  inchangée, état io préservé. La machine et le rejoueur pilotent les mêmes fonctions.
- `md_audio_replay.h` + outil `md_audio_replay LOG [--wav F]` : le journal relu sans la machine (puces
  remises à zéro, évènements datés k appliqués avant l'échantillon k, même hachage que la machine).
- Test `megadrive_audio_replay` : journaux aléatoires (2 NTSC, 1 PAL, ~3 900 évènements) rendus par la
  machine puis rejoués — `audio_hash` **et** PCM complets identiques à l'octet. Le journal réel de Sonic
  (176 550 évènements, 1 333 392 échantillons) rejoué : `audio_hash=2a20a82e`, celui de la passe de jeu ;
  `test_megadrive_sonic_pc.py` fait cette vérification à chaque passage (`--replay`).
- Coût du son en portage PC (ablation `MDPERF_NO*`, deltas de `bench_ms_avg`, 1 800 trames épinglées,
  projet généré avec `--coverage` ; observations de l'outil, deltas qui se chevauchent — détails et
  réserves dans le plan) :

  | jeu | natif | son total | Z80 | YM2612 | PSG | mélange | reste |
  |---|---|---|---|---|---|---|---|
  | Sonic | 0,636 | 0,295 | 0,386 | 0,240 | 0,077 | 0,110 | 0,341 |
  | Streets of Rage | 0,424 | 0,238 | 0,273 | 0,210 | 0,130 | 0,107 | 0,186 |
  | Ristar | 0,383 | 0,161 | 0,152 | 0,159 | 0,027 | 0,019 | 0,222 |

  (ms/trame, hôte x86-64 ; la colonne Z80 couvre les accès son du Z80, ~6 000 à 6 900 par trame.)
  `tools/megadrive/bench_host.sh` : `ABLATION=1` ajoute les cinq passes ; `BENCH_TASKSET` épingle.
- deepeel : `mdmach.c` conserve `snd_log` au chargement d'état comme `ym_log`. Reste : étape 1
  (interface `chip_write/chip_status/chip_render`).

## 30 décembre 2026 — Son Mega Drive/Neo Geo : les puces derrière l'interface `chip_write/chip_status/chip_render` (étape 1 du [plan](PLAN-PORTAGE-SON.fr.md))

- `md_chip.h` (en-tête seul, copié par le générateur) : `MdChip` — l'état YM2612, une file d'écritures datées à
  l'échantillon FM et `count` (échantillons rendus) ; `md_chip_write` (rend les échantillons précédant la date puis
  met en file), `md_chip_render` (un bloc, écritures appliquées à leur échantillon), `md_chip_status` (rend avant la
  date, applique les écritures datées d'elle, rend le status), `md_chip_flush`/`md_chip_skip` (ablation MD_PERF).
  `md_ym_write` ne lisant aucune horloge, appliquer une écriture datée juste avant son échantillon — au lieu de à
  l'émission, après le rattrapage que la machine a déjà fait — donne les mêmes registres à chaque échantillon et à
  chaque lecture.
- Mega Drive : `MdFull` embarque `MdChip chip` (`ym` premier membre, décalage de layout sans effet sur l'état io
  plat) ; `sound_store` passe par `md_chip_write` (le busy, horloge maître qu'une date d'échantillon ne porte pas,
  reste posé à l'émission), `sound_load` par `md_chip_status` (le bit busy reste du côté machine), `audio_run` rend
  par blocs de 256 et nourrit le tuyau échantillon par échantillon comme avant ; le reset Z80 purge la file avant
  `md_ym_reset`. Le rejoueur (`md_audio_replay.h`) écrit ses évènements YM via `md_chip_write` et rend via
  `md_chip_render` — un seul chemin d'écriture datée pour la machine et le rejoueur.
- Neo Geo : `NgAudioState` est devenue la puce — le fichier de registres (`regs`, ex-`NgState.ym_regs`) et une
  écriture datée en vol (`ng_chip_write`, date = échantillon que `next` ouvre ; l'écriture plus ancienne est appliquée
  d'abord, l'ordre d'émission reste donc visible pour les fronts de 0x27). `busy_until` (288 horloges de carte après
  l'écriture) et l'armement des minuteries (`ym_at`, phase exacte de l'écriture) restent posés à l'émission côté
  carte — une date d'échantillon ne les porte pas encore (étape 2). Les lectures qui voient les registres (port $5,
  feu de minuterie, eos) purgent l'écriture en vol ; `ng_ym_sample` l'applique avant l'échantillon daté.
- Identité vérifiée : tests différentiels aléatoires (empreintes identiques à l'étape 0 : `f0b196c1`, `1a4cee61`,
  `ebac0b51`), `megadrive_ym2612_matches_ymfm`, journal réel de Sonic rejoué (`2a20a82e`), banc réel Sonic
  régénéré (`audio_hash=8042815b`, `native_hits=878768` identiques, y compris passes `MDPERF_NO*`), `megadrive_m68k_
  end_to_end` (audio natif == interpréteur), NG `neogeo_hardware_behaviour`, `neogeo_native_parity`,
  `neogeo_z80_random`. `megadrive_sonic_pc_native` garde son échec natif pré-existant (audité sur main vierge à
  l'étape 0) ; l'assertion de rejeu du journal, elle, passe.
- Mesures re-prises machine au repos (le tableau de l'étape 0 du plan est actualisé) : la passe Sonic initiale
  portait la charge d'un chantier parallèle (0,636 puis 0,405 ms/trame sur le même binaire, empreintes identiques) ;
  bruit ±0,04 entre deux runs. Son total ~0,21-0,24 ms/trame sur les trois jeux, dominé par la synthèse YM2612.
- deepeel : `mdmach.c` (`m->chip.ym.addr`), `neogeo_dsy.c` (`s->audio.regs`) ; build propre. Reste : étape 2 (état
  sans synthèse : minuteries, drapeaux, busy calculés aux dates, CSM en évènement daté).

## 31 décembre 2026 — Son Mega Drive : PSG mutualisé, tuyau par blocs, portage par trame (étapes 4 à 6 du [plan](PLAN-PORTAGE-SON.fr.md))

m0boy `0a83e825` (PSG), `fea31e33` (tuyau), `f8eda70e` (puce). Les trois étapes sont allées dans une même session
sur le même cœur, un commit par étape ; la correction du PSG a repassé tous les tests de la chaîne.

- Étape 4 — `psg76489.h` : la bibliothèque commune. Un état (`Psg76489`), une écriture de registre, une portée à
  fronts calculés (`psg76489_span`, les périodes des canaux remplacent le comptage à fM/16), les variantes en
  paramètre : Mega Drive (bruit 0x10 << taux, emprunt ×1), Game Gear/SMS (0x20 << taux, emprunt ×2, plancher 2),
  SG-1000 AN (17 bits, ton 0 = 0x400, plancher 2048). La Mega Drive l'utilise dans `md_audio_core.h`, les consoles
  8 bits dans `sg_psg.h` (le MSX y porte le LFSR de bruit de son AY), les générateurs copient l'en-tête dans les
  projets natifs. Test `psg76489_spans` : portées calculées contre le pas à pas, trois variantes.
  **Une divergence trouvée et corrigée** : le chemin silencieux de `noise_block` stockait ensuite le compteur
  d'entrée du bloc par-dessus celui que `psg76489_skip` avait écrit — le compteur de bruit restait à 0 et le LFSR
  avançait trop, d'où un WAV GG différent de l'ancien cœur à partir du 467e échantillon (comparaison WAV ancien
  hôte HEAD contre nouveau, puis dump par image des champs PSG : seul `counter[3]`/`lfsr` divergeait). Après
  correction : WAV, image et état PSG identiques à l'octet sur 60 trames, `run_hash=d82633fb` comme HEAD
  (**invariant** avec et sans `--wav` — les hash d'exécution gardent le choix HEAD : seuls les registres du PSG,
  pas les compteurs ni le LFSR qui suivent la cadence audio).
- Étape 5 — le tuyau (`md_audio_core.h`) : mélange, rééchantillonnage 44,1 kHz et retrait du continu rendus par
  blocs, phases en locales, aucune division dans les boucles. Test `megadrive_pipe_block` : identique à l'octet à
  l'émetteur pas à pas, NTSC×2 + PAL×1.
- Étape 6 — portage par trame : `md_chip_post` accumule les écritures datées dans la file, la trame rend un bloc à
  la fin (`MD_PORT`), plus de rattrapage à chaque accès ; `md_chip_status` calcule son octet sans toucher l'avenir
  de la file. Journal réel de Sonic (1 800 trames) : `run_hash=59b1cae5`, `audio_hash=d2ad7cb2` identiques en
  accumulation et en immédiat — l'accumulation ne change pas un échantillon.
- La puce : la scan des bornes de `md_chip_timers_to` ne consomme plus les écritures déjà vues (`seen`) et vise
  `d == k` (une lecture à la date de l'écriture voit ses effets, comme la machine) ; une écriture sortie par le
  flush sans borne passée y applique d'abord ses effets de flux (`md_chip_tim_effects`) à sa propre position de
  flux, les `seen` ne reçoivent que leurs registres (`md_ym_write_regs`, les recharges 0x27 et les acquittements
  de drapeaux déjà faits à leur date). `md_ym_write` est scindé (`md_ym_write_regs`) ; `md_chip_ym_reset` porte
  la ligne de reset du Z80 dans le rejoueur.
- Tests après correction : `megadrive_md_chip_state`, `psg76489_spans`, `megadrive_audio_replay`,
  `megadrive_pipe_block`, `sg1000_runtime_devices`, `gg_sms_runtime_reference` ; e2e natives et portage MD, GG,
  SMS, SG-1000, MSX, GB, NES, PCE, NGP, NG, GP32 — tous verts (24 sur 24 puis 6 sur 6 dans le filtre ciblé).
  `megadrive_sonic_pc_native` : échec natif pré-existant, pas de ce chantier (68000, autre agent).
- Reste : étape 7 (vitesse : SIMD x86 si gagnant, second cœur AKA, mesures), puis la suite complète des deux dépôts.

## 30 décembre 2026 — Son Mega Drive : état sans synthèse, YM2612 par blocs (étapes 2 et 3 du [plan](PLAN-PORTAGE-SON.fr.md))

- Étape 2 — `md_ym2612.c` scindé : `ym_body` (la synthèse d'un échantillon, après les touches) et `md_ym_timers_jump`
  (les minuteries de n échantillons en un saut : compteurs, drapeaux collants, séquence CSM — les deux compteurs sont
  sous leur débordement, premier débordement, période et reste suffisent). `md_chip.h` tient deux flux : `count`
  (rendus) et `timed` (minuteries comptées) ; `md_chip_status` saute les minuteries à sa date **sans synthèse**,
  en découpant aux écritures datées de la file (chaque saut voit ses registres). Le CSM arrive aux rendus en
  séquences datées (premier échantillon, période ; les séquences se fusionnent tant que les dates s'alignent, la
  table ne déborde pas) ; l'appui posé par un débordement survit au changement de mode d'une écriture intercalée,
  comme au pas à pas. Le busy reste posé à l'émission côté machine : sa fenêtre (32×6×7 horloges maître) fait 4/3
  d'échantillon, qu'aucune date d'échantillon ne porte. `md_chip_ym_reset` (ligne de reset Z80) purge la file, tue
  les séquences CSM et recale le flux de minuteries.
- Étape 3 — `md_ym_block` : entre deux écritures, les canaux tournent canal par canal sur tout le bloc — LFO et
  compteur d'enveloppe rejoués une fois pour le segment, registres en locales, neuf boucles inlinées (huit
  algorithmes + DAC), opérateurs silencieux réduits à l'enveloppe, canal sans touche au plancher réduit à la navette
  de rétroaction et au pas d'échelle constant. Chaque canal garde l'ordre pas à pas (touches, enveloppe, SSG-EG,
  phase, navette S1) ; les canaux ne partagent aucun état mutable, les sorties s'additionnent dans le même ordre.
  `md_chip_render` découpe aux écritures datées et nourrit `md_ym_block` par tronçons (table CSM par échantillon).
  La Neo Geo reste à l'échantillon (ADPCM et SSG entrelacés) ; retour possible à l'étape 7.
- Test `megadrive_md_chip_state` (nouveau) : journaux aléatoires — écritures (minuteries et 0x27 pondérés, recharges
  biaisées courtes), lectures dont à des milliers d'échantillons (le saut), rendus, écritures datées au futur qui
  découpent les blocs — contre la référence pas à pas (file FIFO vidée à chaque borne d'échantillon,
  `md_ym_sample`) : **chaque octet de status, le PCM complet et l'état YM entier (memcmp : compteurs, drapeaux,
  enveloppes, phases, LFO) identiques**, 4 graines dont une ablation `md_chip_skip` (mêmes minuteries, mêmes
  drapeaux). Un seed fait aussi jouer les lectures loin devant puis le rattrapage par blocs.
- Identité réelle : journal Sonic rejoué `2a20a82e` ; banc Sonic régénéré `audio_hash=8042815b`,
  `native_hits=878768`, `run_hash=8cdc1f95` identiques (y compris passes ablation : `NOPSG 50e564c1` stable,
  `NOYM` hash de pile non initialisée — contenu sans signification, variable d'un build à l'autre ;
  `NOZ80` diverge, attendu) ; `megadrive_ym2612_matches_ymfm`, `megadrive_audio_replay` (NTSC×2+PAL),
  `neogeo_hardware_behaviour`, `neogeo_native_parity` verts. `megadrive_sonic_pc_native` : même échec natif
  pré-existant (compteurs identiques à l'audit d'étape 0), l'assertion de rejeu passe.
- Protocole du banc noté : la couverture `deepeel` v1 fraîche (`md_pc --coverage` sur une passe interprétée de 1 800
  trames, puis re-génération avec `--coverage`) donne 336 régions natives / 5 702 instructions ; sans elle,
  0 région — tout à l'interpréteur, empreintes sans rapport. La mesure complète du coût (trois jeux) est reprise en
  fin de plan ; les passes de cette session portaient une charge parallèle.
- Reste : étape 4 (PSG par blocs, mutualisé SG/SMS/GG).

## 2026-12-30 — Z80 son natif dans l'hôte sans fenêtre

m0boy `d0ec8363`. `md_host_full.c` n'installait pas `z80_ram_run` : sans fenêtre, le Z80 restait interprété même
traduit, et les relevés de performance précédents en tiennent compte à tort. Castle of Illusion, 1 800 trames,
couverture deepeel complétée par `M0_COVERAGE` pour le Z80 (2 064 instructions, 72 régions) : 6,49 → 5,25 G
instructions hôte (−19 %), précis comme portage, même `run_hash` que `--interp`. CTest Mega Drive : 11 sur 11.
Reste dominé par le son : `md_ym_block`, `audio_run` et `phase_base` font environ 74 %
([plan son](PLAN-PORTAGE-SON.fr.md)).

## Z80 en RAM synchronisé par bloc en portage : essayé, rejeté (30 décembre 2026)

Castle of Illusion, 1 800 trames sans rendu. Le Z80 son émis comme celui de la NGP (cycles sommés par bloc,
évènements aux têtes de boucle et après les écritures) au lieu d’un `SYNC` par instruction : 5,25 → **5,85 G**
instructions hôte (+11 %), même `run_hash=6c53965f`. Le profil montre `z80_step_fast` à 5,4 % contre 1,8 % : davantage
d’instructions repartent à l’interpréteur ; la cause exacte n’a pas été cherchée. Le portage garde donc l’émission par
instruction. Le Z80 (natif, interprété et lancement) ne pèse qu’environ 10 % du portage de ce jeu.

## Le défaut RTS retrouvé par desync (30 décembre 2026)

Le défaut des drapeaux perdus au RTS (m0boy `21c69010`) avait été trouvé à la main. `md_host` écrit maintenant les
journaux de `desync syncpoints` (`M0_SYNCPOINTS`). Sur la ROM de test `rts_flags`, correctif retiré à la main dans le
projet généré : `DIVERGENCE at sync point 4: candidate at clock 52 pc 0020a` (le `ADDQ` que le `BEQ` doit sauter) ;
correctif en place : 14 612 points identiques.

## 0.626.1

- Plantage corrigé : depuis 0.611.0, l'exploration parallèle s'arrêtait (SIGSEGV) au clonage de la machine, qui posait
  ses crochets avant d'exister. Vérifié sur Sonic avec 14 explorateurs.
- La couverture porte de nouveau le code que le Z80 exécute en RAM (perdu au retrait du moteur historique, 0.370.0) :
  une ligne v1 par variante, chemins naturels seulement. Sonic : 111 instructions à 500 M de pas.

## 2027-01-02 — films Gens : attentes du Z80 coupées dans le profil Gens

Depuis m0boy 0795cfbd, chaque accès du Z80 au bus 68000 ou au VDP coûte 3 états d'attente, y compris avec le profil de
compatibilité Gens. Gens ne les compte pas : les films Streets of Rage se rompaient plus tôt contre Gens-rr 11c (1064M :
trame 7004 au lieu de 13214 ; 130M : 12749 au lieu de 14109). Le profil pose désormais `DP_MD_GENS_Z80NOWAIT` ; le défaut
(matériel) garde les 3 états. Les deux films retrouvent leur trame de rupture d'avant. Causes restantes de ces ruptures :
non traitées.
