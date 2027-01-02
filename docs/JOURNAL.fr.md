# deepeel : journal des versions et campagnes

Notes communes à plusieurs plateformes, de la plus ancienne à la plus récente. Les notes propres à une plateforme vont dans
`platform/<plateforme>/JOURNAL.fr.md`. Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## 2027-01-01 — 0.627.0 : panneau de journal, et campagne NES

La fenêtre en direct a un panneau de journal défilant commun (`src/gui/logpanel`), masqué par défaut : F8 l'affiche, la
molette et les flèches le parcourent. La campagne y verse ses messages et les nouvelles lignes des journaux de ses
workers, relus au plus deux fois par seconde.

Relecture : après Origine, le défilement vers le bas restait sans effet sur presque toute une page (le décalage dépassait
ce que l’écran peut montrer). Le dessin le borne désormais, avec un cas dans `test_logpanel`.

Deux défauts trouvés en essayant sur Super Mario Bros (observations de l'outil) :

- la correction « 0 % » ci-dessous ne couvrait pas le raccourci `deepeel ROM --live-coverage` : la taille du fichier
  n'est remplaçable que tant que l'union est vide, plus seulement au premier fichier reçu de la bonne taille ;
- le natif temporaire NES ne se construisait jamais à la première campagne (`.cov` pas encore exporté) ; il passe
  maintenant par l'export de l'inférence, comme la Game Boy. Son binaire plantait ensuite en chargeant les états de
  l'explorateur : voir `platform/nes/JOURNAL.fr.md`.

## 2027-01-01 — construction : l’édition de liens des tests repassait au-delà de 2 Gio

Depuis l’ajout du contrôleur HuC1 dans m0boy, ses quatre formes de cartouche tombaient dans le cas général et réservaient
8 Mio de ROM par instance, soit 576 Mio de `.bss` en plus : `test_core` et `gbconform` ne se liaient plus
(« relocalisation tronquée »). HuC1 n’a que six bits de banque : ses variantes sont plafonnées à 1 Mio.

## 2027-01-01 — campagne : la couverture refusée quand la machine n’indexe pas le fichier entier

La campagne dimensionnait son union sur la taille du fichier. Une machine qui indexe moins (PRG d’une ROM NES :
16 octets d’en-tête et la CHR en moins) voyait toute la couverture de ses workers et inférences refusée : Super Mario
Bros comptait 0 % sur toute la campagne. La taille du fichier n’est plus qu’une supposition : le premier
`coverage.bin` reçu sur une union vide fixe la taille réelle (observation : 33 % de code en 30 s après correction).

## 2027-01-01 — campagne Vectrex : plus à 0 % avec un BIOS, et natif temporaire

Avec `--bios`, le noyau indexait 64 Kio (cartouche puis BIOS à `E000`) alors que la campagne compte la taille du
fichier : la couverture de chaque worker et de chaque inférence était refusée en entier (Berzerk : 0 % pendant toute
la campagne). Une campagne n'indexe plus que la cartouche ; l'exploration seule est inchangée. Conséquence : la
couverture du BIOS n'est pas comptée par la campagne.

Le Vectrex reçoit le natif temporaire (profil `.scout`, protocole `m0_train.h` dans son hôte PC de m0boy).
Observations sur Berzerk, 90 s : 75 % du code et 20 % de données, natif construit, +3 octets. Justesse : natif contre
`--interp`, 3 000 trames avec entrées, empreintes des traits, de la RAM et des registres identiques.

## 2027-01-01 — carte et rapport finaux sur la même révision

Quand le joueur ajoutait des octets après le rapport, celui-ci était refait mais pas la carte PNG. Les deux sont
réécrits depuis la même union.

## 2027-01-01 — Play ne navigue plus dans les états d’une autre version de ROM

Les flèches de Play parcouraient tous les instantanés, y compris ceux des films joués sur une autre version de la
ROM, que le clic sur leur tuile refusait. Leurs dossiers de tâche sont marqués au lancement et la liste les saute.
Vérifié à la compilation et par les tests d’interface ; pas essayé avec un tel film.

## 2027-01-01 — le dernier natif valide survit à une reconstruction

Chaque reconstruction du scout vide `scout/project/build` : le repli « le binaire précédent continue » n’avait donc
plus de binaire. Après chaque construction réussie, le superviseur en garde une copie (`scout.good`) dans le dossier
de sortie et lance les scouts depuis elle.

## 2027-01-01 — Play part de l’état présent du worker

Un clic sur une tuile dont la session publie ses images demande l’état au worker, qui l’écrit à son image suivante
(`<image>.state` en mémoire partagée). Sans réponse en 2 s, ou pour une fourche, Play part du dernier instantané,
comme avant. Les entrées humaines ne touchent pas au rejeu du worker.

## 2027-01-01 — la clé de cellule se calcule hors du verrou

À chaque fourche, `cell_key` (balayage de la RAM lue, ~8 % du profil Game Boy à un fil) tournait sous le verrou
commun. Il ne lit que la machine du fil et des marques atomiques : il est calculé avant le verrou, et la clé de
projection déjà calculée est réutilisée. 133 tests du noyau et de couverture passent. Gain à plusieurs fils non
mesuré : sur la ROM d'essai l'exploration varie du simple au double d'un run à l'autre (et varie aussi à un fil,
sans cette modification). Même profil : la file balayée dans `worker_main` ne pèse plus que 3 %, levier abandonné.

## 2027-01-01 — Fenêtres : une table d'actions commune, plein écran

Toutes les boucles d'évènements passent par `dp_sdl_action` : fermeture (Échap, q, bouton) et plein écran (F11 ou
Alt+Entrée) dans chaque vue. Le plein écran n'a pas été essayé sur un vrai affichage.

## 2027-01-01 — Carte : détail d'un carré au survol

Le survol d'un carré de la carte écrit sa plage d'octets et le nombre d'octets par classe ; un clic l'épingle, un
second clic le relâche. Scripts de campagne : nouvelle commande `click X Y`.

## 2027-01-01 — Carte de couverture : grandes ROM dans une petite case

Avec une ROM de 4 Mio ou plus et une case d'environ 100 pixels, les carrés de la carte débordaient sur les voisins.
Un carré regroupe maintenant davantage d'octets tant que la banque ne tient pas. Test : `covmap_rects`.

## 2027-01-01 — Campagne sous ThreadSanitizer

Une campagne Mega Drive de 40 s sous TSan signale trois courses entre le fil qui dessine la carte et la fusion (octets de
l'union, révision, drapeau d'arrêt), rendues atomiques. Restent des lectures d'affichage ou de suivi sur des octets en
cours d'écriture, reprises au passage suivant. Construction : `-fsanitize=thread -DDP_LTO=OFF -DDP_MACHINES=2`.

## 2027-01-01 — Rapport refait après le joueur

Quand la campagne est finie et que le joueur continue, le `.cov`, `.json` et `.txt` finaux sont réécrits s'il a ajouté des
octets. Compilé et testé par les tests de campagne sans joueur ; le chemin avec joueur n'a pas été essayé.

## 2027-01-01 — Session humaine : rejeu écrit sur disque

La session écrit au fil de l'eau `play/session.rec` (état de départ puis une manette par trame) ; le précédent est
gardé en `session.rec.prev`. `DEEPEEL_PLAY_REPLAY=fichier` fait repartir une session de cet enregistrement. Le fichier
se relit avec la même construction (états d'émulateur bruts). Tests : `play_record`.

## 2027-01-01 — Campagne : inférence statique dans la trace

La trace de campagne reçoit un évènement `inference` au lancement et à la fin : révision de l'union d'entrée et de
sortie, durée, CPU, pic de RSS, octets ajoutés, ou échec.

## 2027-01-01 — Campagne : créneau laissé vide par une tâche idle

Avec un `idle` déjà actif et un second en attente, un film au-delà de sa part n'était pas lancé : le créneau restait
vide. Le choix de la tâche suivante n'a plus qu'un prédicat « lançable » ; `stack_targets` couvre le cas.

## 2027-01-01 — Campagne : format du bloc d'écran versionné

Le bloc partagé porte un numéro de format : un enfant d'un autre format ne l'écrit pas et publie par fichier.
Avant, seul un changement de taille était refusé.

## 2027-01-01 — Campagne : tâche suspendue légendée

La vignette d'une tâche suspendue par la campagne (manque de mémoire) affiche « paused » au lieu de « still Ns ».
La mesure d'image figée et la cadence repartent de zéro à la reprise.

## 2027-01-01 — Campagne : couverture d'enfant refusée signalée

Un `coverage.bin` ou un fichier de publication d'enfant présent mais illisible (en-tête invalide, autre taille
de ROM, lecture écourtée) était fusionné comme vide, sans message. La campagne écrit désormais « coverage lost in
part » et un évènement `reject` dans la trace. Un fichier vide ou absent reste normal.

## 2026-12-31 — Campagne : image figée signalée

La légende d’une tuile dit « wait » tant que le processus n’a rien publié et « still Ns » quand son compteur de trames
n’avance plus depuis 3 s, à la place de la cadence.

Au survol d’une tuile, une ligne donne l’état que Play reprendrait (trame et âge du fichier), ou dit qu’il n’y en a pas.

Play : la touche R revient à l’état de départ (lancement, ou dernier état chargé) et rejoue les manettes enregistrées,
puis rend la main. Les manettes sont indexées par numéro de trame : après un retour en arrière, la boucle passe deux fois
sur la même trame. `play_pause` compare l’état octet à octet avant et après rejeu. L’enregistrement reste en mémoire.

## 2026-12-30 — suite complète : 371 tests, six échecs levés

Première suite entière depuis la réparation du build : 365 réussis, 6 échecs.

- `cov_loop_neogeo` : m0boy prenait une cartouche nommée `neogeo.zip` pour le BIOS posé à côté d’elle (corrigé dans m0boy).
- `ng_banks_chain` : `m68k_instructions` compte aussi l’amorçage HLE, jamais exécuté. Le total attendu est celui du témoin interprété.
- `nes_cov` : la ligne de couverture porte l’adresse CPU (`@8000`).
- `saturn_checkpoints` : `tools/dsy4read.py` lit les blocs zstd par la `libzstd` du système quand Python n’a pas le module.
- `campaign_accounting`, `m68k_scout` : disque presque plein (la campagne exige 4 Gio). Réussis avec un répertoire de travail sur un autre disque, sans modification. `m68k_scout` rejoué hors CTest.

La suite entière n’a pas été relancée après ces corrections : seuls les tests concernés l’ont été.

## 2026-12-30 — build complet réparé, `native_film` Game Boy

`cmake/m0boy-tas-compat.patch` ne s’appliquait plus depuis m0boy `74f53e14` (crochet de VBlank du démarrage) : hunk régénéré. `native_film` échouait sur Game Boy parce que la cartouche synthétique n’avait pas le logo d’en-tête, que le démarrage HLE vérifie : la console restait verrouillée. La fixture reprend `NINTENDO_LOGO` des tests m0boy. `ctest -R '^native_film$'` réussi.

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

## 0.39.0

- NES / PCE / MD : une file pleine ne jette plus l'état, il attend dans une zone
  bornée (4096) et reprend quand la file est vide ; compteurs `parked`,
  `parked_resumed`, `parked_lost` dans le rapport texte.
- Sega/MSX : les reports encore en attente en fin de run sont écrits dans le
  spool (`defer_spooled`).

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

## 0.43.1

- J3 : la politique de la frontière différée (raisons, paliers, plafonds, pertes finales comptées) vit dans `src/explore/frontier.{h,c}` ; `explorer.c` ne fait plus que l'appliquer. Aucun changement de rapport.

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

## 0.52.0

J4 : chien de garde HALT (D14) pour SMS/GG/MSX. Un HALT que rien ne réveille
tourne dans le plafond de boucle (`--loop-cap`) puis la branche est coupée ;
la coupe est désormais **attribuée** : `halt_cuts` (inclus dans `loop_cuts`),
dans le résumé JSON et la ligne `cuts:` du rapport. Pas de seuil de vblanks
comme sur GB : le plafond de visites par site borne déjà le HALT, et les
réveils par IRQ sont explorés par les fourches d'IRQ. Observation de l'outil.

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

## 0.99.0

NES : éviction par contexte grossier (C2, partielle). `--ctx-cap N` : un état
qui a passé la dédup exacte mais dont le contexte (pc, A/X/Y/S/P, registres de
mapper ; RAM et horloges exclues) a déjà été admis N fois est clos sans être
exécuté, compté (`context eviction: N states closed`) et marqué évincé dans
l'arbre. Désactivée par défaut. Ce n'est pas l'éviction GB : il n'y a pas de
liveness par section, donc un chemin dépendant de la RAM peut être coupé à
tort — d'où l'option explicite. Fixture `fix_nes_ctx.nes` (boucle qui ne
varie que par la RAM), test `nes_ctx_cap`.

## 0.99.2

PCE : identité ROM des films (J3). `dp_pce_tas_identity` compare le SHA-1
enregistré par le film (BK2 `HeaderTable`/`SHA1`) à celui de l'image, ou de
l'image privée de son en-tête de 512 octets. Le rapport affiche
`tas identity: N same ROM, N different, N unrecorded` et un film d'une autre
ROM est signalé sur stderr. Test unitaire dans `test_pce`. Un film d'une autre
ROM est quand même rejoué (comme sur NES) : l'identité informe, elle ne bloque pas.

## 0.100.0

PCE : `--evidence FILE` (O2, partielle). Même format que NES : plages de
cellules de même masque (`01` code naturel, `02` forcé, `04` donnée, `08`
copiée, `10` IRQ, `20` padding, `40` statique, `80` table), banques physiques
de 8 KiB. Fixture `fix_pce_branch.pce`, test `pce_evidence` (la plage forcée
`0018–001A` est épinglée). Pas de `.cov` ni de romdata côté PCE : il n'y a pas
de compteurs de coups par cellule.

## 0.103.0

PCE : `--ctx-cap N` (C2, partielle), même principe que NES (0.99.0). Un état
qui passe la dédup exacte mais dont le contexte (A/X/Y/S/P, pc, 8 MPR, masque
d'IRQ ; RAM et horloges exclues) a déjà été admis N fois est clos, compté
(`context eviction: N states closed`). Désactivée par défaut ; pas de liveness
par section, donc un chemin dépendant de la RAM peut être coupé à tort.
Fixture `fix_pce_ctx.pce` (WRAM en MPR1, boucle ne variant que par la RAM :
1 état clos avec `--ctx-cap 3`, aucun sans), test `pce_ctx_cap`.

## 0.106.0

PCE : cibles indirectes observées (D12, partielle). `jmp (abs)` et
`jmp (abs,X)` lisent leur cible sur le bus vivant ; les sites et les paires
(site, cible) distinctes sont comptées, bornées à 65 536 paires avec
`overflow` rapporté. Rapport : `indirect jumps: N sites, N targets, overflow N`.
Fixture `fix_pce_ind.pce` (deux sauts, deux cibles), test `pce_indirect`.
Comme sur NES, la cellule reste ◐ : les cibles sont observées, pas semées en
second passage.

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

## 0.130.0

Mega Drive : `--heat FILE` (O1). Chaque début d'instruction exécuté par un
chemin **naturel** (jamais par une fourche) incrémente un compteur par octet de
ROM ; le fichier `md heat v1` liste, par zone de 256 octets, le nombre
d'instructions jouées. Même sémantique que la chaleur GB : l'usage joué, pas la
couverture d'exploration. La cellule O1 du MD passe ✅ : carte classée, PNG,
JSON et chaleur sont tous là (fixtures seulement, aucune ROM réelle essayée).
Limite : avec `--jobs 2` l'instance secondaire ne reverse pas ses compteurs de
chaleur ; la chaleur ne reflète que l'instance principale.

## 0.133.0

Le spool disque (`spool.bin`) écrit désormais des enregistrements zlib de taille
variable (`DPSZ`) ; les anciens enregistrements bruts (`DPSR`) restent lisibles.
Raison : une run `--unbounded` sur Mario Land 2 a écrit 7,7 Gio de spool en moins
de 4 minutes (limite `ulimit -f` atteinte, SIGXFSZ) ; les images machine sont
presque toutes des zéros. Sur la fixture `fix_branch.gb`, 21 états tiennent en
5,5 Kio. La reprise recompte les enregistrements entiers en parcourant les
en-têtes. Le débit réel de croissance sur ROM réelle est à mesurer (J13).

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

## 0.150.0 (archive du code RAM sur MD, NES, SMS/MSX, PCE)

Module neutre `src/explore/ramarch.c` : une entrée par variante distincte `(pc, octets)` exécutée hors
ROM, avec compteur d'exécutions, source ROM éventuelle et compteur de polymorphisme (même `pc`, autres
octets). Option `--rtcode FICHIER` sur `md explore`, `nes explore`, `pce explore` et `z80 explore`
(même format que la GB : `pc octets hits rom_index`). MD : seul le code en RAM (`pc >= $E00000`) est
archivé, `pc` tronqué à 16 bits, octets relus après exécution. NES : toute exécution hors PRG, y compris
sur des chemins forcés dans des données (l'archive NES de DuckTales compte ~1400 variantes : bruit de
chemins forcés, pas du code de jeu). PCE : WRAM uniquement, source ROM par `ram_src`. Tests : `nes`,
`pce`, `sega_streams`. Observations de l'outil.

## 0.152.0 (J10 — chunks privés)

Les chunks binaires `dpCv`, `dpFr`, `dpTb` ne sont plus des zTXt : ce sont des chunks PNG privés
ancillaires de même nom (casse PNG respectée), contenant un flux zlib unique. `dp_png_text` lit les deux
formes, donc les anciennes cartes restent lisibles. Les chunks texte (`deepeel_meta`, `deepeel_map`,
`deepeel_heat`, `deepeel_cov`, `deepeel_rom`) restent en zTXt.

## 0.154.0 (J10 — écriture PNG incrémentale)

`dp_png_save_chunks` ne construit plus la copie brute (filtre + lignes) de l'image : chaque ligne passe
à un deflate incrémental (niveau 9) et les IDAT sortent par blocs de 64 Kio. Flux identique octet pour
octet à l'ancien `compress2`. Le tampon RVB de la grille reste complet (au plus le budget de pixels, 16 M
par défaut) : le rendu par rangée de tuiles du §9.2 n'est donc que partiel.

## 0.157.0 (J9 — limites déclarées)

Le rapport PCE se termine par une ligne « Limits » (pas de CD-ROM²/ADPCM/System Card, pas de SF2, pas de
SuperGrafx, multitap en modèle optionnel) ; le rapport MSX ajoute FM-PAC, son SCC et V9938/MSX2. Ces
surfaces restent non émulées : la ligne « exigé » de la matrice (« limites ou libretro ») est remplie par
les limites, pas par une émulation.

## 0.165.0 (J11 — session libretro en ligne de commande)

`deepeel lr play CORE ROM [--frames N] [--tas FILE] [--ppm FILE]` : session sur n'importe quel cœur libretro
(niveau A suffit) : N trames avec entrées d'un fichier texte (un masque hexadécimal par ligne), sauvegarde,
rejeu, rechargement, rejeu et comparaison des hashes d'état (code retour 3 si divergence), dump PPM du
framebuffer. Essayé sur Genesis Plus GX (observation de l'outil). Test `lr_play_cli` sur le cœur factice.
Restent : branchement sur l'explorateur, Go-Explore, mode humain, `--watch`.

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

## 0.175.0 (J11 : `lr novelty --watch`)

`deepeel lr novelty CORE ROM --watch SCALE` ouvre une fenêtre SDL2 rafraîchie depuis le framebuffer du cœur à
chaque saut d'exploration : on regarde la recherche Go-Explore sur écran en cours. Q/Échap ferme l'affichage,
l'exploration continue. Sans GUI, l'option est acceptée et ignorée. Limite : l'exploration à fourches
(`lr explore`, niveau B) avance le CPU instruction par instruction sans produire de vidéo, donc elle n'a pas de
vue en direct ; son branchement dans l'explorateur complet (typage, copies, longueurs d'instruction) reste à faire.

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

## 0.186.0 — archive neutre `rtcode` : colonne producteur (MD, NES)

Le fichier `--rtcode` des plateformes à archive neutre gagne une 5e colonne `producteur` : dernier octet ROM lu
avant le store de l'octet (approximation, comme `rt_derived` sur GB), `-1` sinon ; il vaut la source quand la copie
est verbatim. Câblé sur MD et NES ; SMS/MSX/PCE écrivent `-1`. Le compteur `derived` de l'archive existe mais
n'est pas encore rapporté dans le texte. Les tests `rtcode_md_source` (producteur = source sur copie verbatim) et
`rtcode_sms_source` suivent le nouveau format ; aucune fixture de code généré (non verbatim) sur MD/NES encore.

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

## 0.202.0 : NES et PCE, `--demo N` (aucune touche) avant le TAS et les parties (2026-11-04)

- `deepeel nes|pce explore ROM --demo N` : N trames depuis la mise sous tension, manettes au repos (mode attract),
  jouées **avant** le TAS, les parties aléatoires, la novelty et les fourches. Rapport : `demo (no button pressed,
  from power-on): N frames`. Même ordre que MD (0.200.0) : démo, TAS, le reste. Tests `nes_demo_frames`, `pce_demo_frames`.
- Les instances secondaires de `--jobs 2` ne rejouent pas la démo. GB, SMS/MSX : non faits (parties jouées sans équivalent).

## NES et PCE : site de bifurcation dans l'arbre de choix (F2) (2026-11-04, sans changement de version)

Comme pour MD : les nœuds créés par une fourche de branchement NES (cellule PRG du branchement ;
`0xFFFFFFFF` pour les autres graines) et PCE (index ROM + 1 du `pc` de la fourche ; 0 hors ROM)
portent leur site. Observation de l'outil ; pas de reprise depuis l'arbre, F2 reste ◐.

## `--spool` / `--resume` pour PCE et MD (0.224.0)

Les options communes acceptent `--spool FICHIER` (alias de `--lot`) et `--resume FICHIER` (lot repris
et vidé, alias de `--lot --lot-drain`), comme NES. Test `resume_cli` (MD : un run borné laisse un lot,
`--resume` le relit).

## PCE et MD : marquage ENTRY / IRQ par cellule (D1) (0.229.0)

Même `exec_kind` que NES (0.228.0) : `DP_PCE_X_ENTRY`/`DP_PCE_X_IRQ` (vecteurs `$FFF6-$FFFD`, fin au `RTI`)
et `DP_MDX_ENTRY`/`DP_MDX_IRQ` (vecteurs d'exception `$60-$BF`, fin au `RTE`), sur l'octet d'opcode.
Même limite : une fourche reprise au milieu d'un handler perd le marquage IRQ. Tests `pce` et
`md_explore` (`test_seed_vectors`).

## PCE et MD : l'état de handler suit les fourches (D1) (0.238.0)

Même mécanisme que NES (0.237.0) : chaque état en file porte `in_handler`, adopté par le chemin
repris. Les lots disque (`--unbounded`) ne persistent pas ce champ (format inchangé, anciens lots
relisibles) : une fourche relue depuis le disque perd le marquage IRQ. Tests `pce` et `md_explore`
(fourche dans un handler, contrôle négatif fait).

## Go-Explore : l'archive de cellules survit à la reprise (J4) (0.244.0)

Les clés de cellules écran (`--session-cells`) sont écrites en fin de `pool.bin` et relues par
`--resume` : une reprise ne ré-archive plus les écrans déjà vus (ce qui évinçait des checkpoints
utiles du pool). Anciens fichiers sans cette fin : tolérés. Test `gb_session_cells_resume`
(1 cellule au premier run, 0 à la reprise). Reste J4 : pool commun aux autres plateformes.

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

## 0.248.1 — J4 : score et remplacement des archives de cellules partagés

`dp_cell_yield`, `dp_cell_score` et `dp_cell_victim` (`src/explore/novelty.h`) remplacent les trois copies du calcul de
rendement, du score de tirage avec vies et du choix de la cellule à remplacer dans NES, PCE et MD. Sans changement de
comportement observé : 151 tests passent. 0.248.2 : `dp_zdup` factorise aussi la compression et la copie de l'état.

## 0.248.2 — J4 : compression d'état des archives partagée

`dp_zdup` (`src/explore/novelty.h`) remplace la compression zlib niveau 1 suivie d'une copie exacte, écrite trois fois
dans `nes_archive_add`, `archive_add` (PCE) et `md_archive_add`. Sans changement de comportement : 151 tests passent.
Le cœur Sega garde sa propre archive (format différent).

## 0.249.5 (J4 : choix du slot d'archive commun)

`dp_cell_slot` (`src/explore/novelty.h`) choisit le slot d'une nouvelle cellule (ajout tant que l'archive n'est pas
pleine, sinon éviction de la moins productive avec libération de son `z`) et signale le remplacement. NES, PCE, MD et
Sega l'utilisent à la place de leurs quatre copies de cette logique ; les champs propres à chaque cœur (RAM de vies,
profondeur, image cartouche) restent dans leur `*_archive_add`. Sans changement de comportement : 155 tests passent.

## J13 : ROMs réelles hors GB (0.187.5, observations de l'outil)

ROMs de `m0boy/roms` (hors dépôt), réglages par défaut (bornés), un seul run chacun, RAM à zéro, registres
événementiels statiques. Observations de l'outil, pas des mesures de matériel ; aucun run n'est une fermeture.

| ROM | pas | chemins | forks | autres observations |
|---|---|---|---|---|
| MD Sonic the Hedgehog | 250 061 | 529 | 519 (irq 1) | plafond par site atteint 67 191 fois, borne de boucle 495 ; couche statique 19 882 o de bourrage, 1 484 de table, 140 de code |
| MD Castle of Illusion | 175 901 | 173 | 162 (irq 2) | plafond par site 25 404, borne de boucle 168 ; exécution hors ROM 49 (RAM) |
| NES Super Mario Bros. | 3 045 225 | 865 | 848 | 11 sections, 294 copies, 6 fautes |
| NES DuckTales | 1 941 468 | 1 505 | 1 488 | 99 sections, 1 511 copies, 101 fautes, 496 exécutions hors PRG |
| PCE Raiden | 11 360 967 | 973 | 836 | observé 8,72 %, classé 21,30 %, inconnu 78,70 % ; 41 535 exécutions hors ROM |
| MSX Aleste | 40 524 637 | 1 025 | 692 (irq 458) | carte : connu 74,35 %, inconnu 25,65 % ; 10,3 M exécutions hors ROM, 482 écritures dans du code exécuté |
| MSX Gradius 2 | 60 000 000 | 1 763 | 3 313 (irq 2 698) | carte : connu 89,58 %, inconnu 10,42 % ; 14,6 M exécutions hors ROM, 129 440 écritures dans du code exécuté |

Lecture honnête : MD s'arrête très tôt par les plafonds par défaut (plafond de forks par site saturé), donc la
couverture MD obtenue ici est une borne basse faible ; un run `--unbounded` reste à faire. NES et PCE mesurent des
octets touchés, pas une classification complète. MSX est limité par le profil (BIOS simulé partiel, pas de MSX2/SCC).
Reste pour J13 : runs `--unbounded` MD, SMS/GG sur ROMs réelles, audit complet de la matrice §2.1.

### J13 : MD Sonic avec plafonds relevés (observation de l'outil)

`md explore` n'a ni `--unbounded` ni `--time-limit` (l'option est refusée) : c'est un écart de J1/J13 à combler.
Avec plafonds relevés à la main (`--max-total 100000000 --path-steps 5000000 --queue-max 262144 --fork-cap 16
--visit-cap 1024`), Sonic atteint le mur de pas (100 M pas, 849 chemins, 2 687 forks, 1 852 forks non lancés),
le plafond par site reste saturé (6,9 M), le code statique passe de 140 à 1 728 octets. Un essai avec `--fork-cap 64
--queue-max 4194304` a été tué (code 137, probablement mémoire). Toujours une borne basse, jamais une fermeture.

### J13 : SMS / GG / SG sur ROMs réelles (0.187.6, observations de l'outil)

Réglages par défaut (bornés, mur de 60 M pas atteint), un run chacun ; « carte » = classification de l'outil
(connu = exécuté, lu ou inféré), pas une mesure de matériel.

| ROM | pas | chemins | forks (branche / irq) | carte : connu / inconnu | hors ROM |
|---|---|---|---|---|---|
| SMS Ace of Aces | 60 M | 1 235 | 1 053 / 745 | 72,21 % / 27,79 % (exécuté seul : 29,90 %) | 1 200 193 |
| GG Alien 3 | 60 M | 1 567 | 1 388 / 680 | 84,58 % / 15,42 % (exécuté seul : 25,41 %) | 12 602 501 |
| SG Bomb Jack (32 Kio) | 60 M | 1 348 | 2 203 / 583 | 100 % / 0 % | 2 885 452 |

Le mur de pas est atteint partout : ce sont des bornes basses. Seul Bomb Jack est entièrement classé, ce qui reste
une classification de l'outil (une ROM de 32 Kio), pas une preuve de couverture du comportement.
Reste pour J13 : audit complet de la matrice §2.1, `--unbounded` MD.

### J13 : MD Castle of Illusion en `--unbounded` (0.246.0, observation de l'outil)

ROM de `m0boy/roms` (hors dépôt), `md explore --unbounded`, spool sur disque, arrêt par SIGINT après 600 s,
un run. Résultat : **32 161 858 pas dans un seul chemin**, 566 660 fourches, toutes écrites dans le spool
(566 707 écrites, **0 relues**, 4,7 Gio sur disque) ; couche statique 17 630 o de bourrage, 984 de table, 3 758 de code.
Lecture honnête : sans plafond de pas par chemin, le chemin naturel (la boucle principale du jeu) ne se termine
jamais, donc le spool grossit sans être exploré : `--unbounded` MD ne gagne ici aucune couverture dynamique par
rapport au run borné. Écart à combler : relire le spool pendant l'exécution (entrelacer), ou garder un plafond de
pas par chemin même en mode illimité. Pas une fermeture.

Diagnostic complémentaire (même ROM, observations de l'outil) : `perf` montre plus de 80 % du temps dans l'écriture
du spool (`dp_lf_put` et zlib), pas dans l'émulation ; `--exact-dedup` ne change rien (136 322 fourches en 100 s,
toujours 0 relue) ; plafonner `path_steps` ou le budget du chemin naturel n'a pas changé le compteur de pas non plus
(32 161 858 à chaque arrêt), ce qui laisse la cause du premier chemin sans fin **non élucidée** : à tracer dans
`run_path`/`run_sliced` avant de toucher aux plafonds.

Trace des tranches (`run_sliced`, observation de l'outil, run de 100 s) : la première tranche de 16 777 216 pas se
termine avec `cut=1` et `dp_stop` déjà levé ; les chemins suivants sont courts (193 à 405 185 pas) et s'arrêtent
aussitôt. Le chemin naturel n'est donc pas sans fin : le premier chemin consomme tout le temps du run
(écriture du spool), et SIGINT n'est observé qu'en fin de tranche. Le plafond reste le débit du spool
(`dp_lf_put` + zlib), pas la boucle principale ; à améliorer : écriture du spool par lots non compressés, ou
vérification de `dp_stop` plus fréquente.

Correction (0.247.1) : les « 32 161 858 pas » venaient du découpage en tranches de 2^24 pas (l'arrêt n'était vu qu'en
fin de tranche), pas d'une boucle sans fin. Avec des tranches de 2^20, un run de 20 s s'arrête à 1 048 576 pas :
le débit réel est ~45 000 pas/s, une fourche spoolée pour ~18 pas. Le spool n'est relu qu'à l'épuisement du chemin
courant ; sur cette ROM, le coût est le nombre de fourches par pas, pas un blocage.

## J13 : premiers essais NES, GG, PCE sur ROMs réelles (0.247.1)

Observations de l'outil (machine concrète, RAM à zéro, ≤ 100 s, ROMs hors dépôt, sorties sur la partition Windows) :
- NES, DuckTales (Europe), `--max-total 400000000` : PRG 128 Kio, 8 531 octets touchés (6,51 %), 1 958 188 pas, 1 527
  chemins dont 1 488 forcés, 101 fautes, exécution hors PRG 496, 1 276 écritures dans des octets exécutés (code en RAM
  auto-modifié, premier à $C1BA).
- GG, Batman Returns (USA) : carte de 262 144 octets, connu 85,01 % (inféré 156 655), 60 000 000 pas, 1 520 chemins,
  931 forks d'IRQ, `exec_outside` 89 680 ; 18 922 octets `data-copied`.
Ces chiffres sont des essais courts, pas une campagne : ni saturation levée, ni comparaison à un autre outil.
- SMS, « 20-em-1 (B) » (multicart, 262 144 octets) : connu 31,60 % par l'exécution, carte 77,96 % (inféré 56 884),
  60 000 000 pas, 1 285 chemins, 918 forks d'IRQ, `exec_outside` 264 344.
- MSX1, Aleste (Compile, 1988) : connu 2,53 % par l'exécution, carte 74,35 % (inféré 117 626), 40 524 637 pas,
  1 025 chemins, `exec_outside` 10 324 290 — l'écart entre le connu et la carte inférée est grand ; la valeur
  `exec_outside` élevée dit que l'essentiel de l'exécution se fait hors ROM (RAM/BIOS), à analyser avant de conclure.
- NES, DuckTales, second run (`--max-total 4000000000 --max-steps 2000000`, limite 900 s) : résultat identique au run
  de 100 s (1 958 188 pas, 1 527 chemins, 6,51 % du PRG touché). L'exploration s'épuise donc d'elle-même sur cette
  ROM avec ces réglages ; le plafond n'est pas le temps. 6,51 % est le résultat de l'outil à RAM nulle et entrées
  par défaut, sans `--second-pass` ni jeu : un autre mode d'entrée serait nécessaire pour aller plus loin.
- NES, DuckTales avec `--second-pass --pad-full` (100 s) : toujours 8 531 octets touchés (6,51 %) ; 2 060 169 pas,
  2 002 chemins, 512 forks de sondes de manette, 1 graine de seconde passe, 0 mot de table tracé. Ni la manette ni la
  seconde passe ne débloquent la ROM : la cause du plateau à 6,51 % reste à déterminer (le rapport compte 164 NMI et
  1 340 IRQ, donc les interruptions ont lieu ; 101 fautes et 495 exécutions hors PRG sont à examiner).
- NES, DuckTales : l'en-tête est NES 2.0, mapper 2 (UxROM, PRG 128 Kio). Avec `--seed-banks` : 4 469 octets touchés
  (3,41 %), moins que sans (6,51 %), 0 graine de dispatch de banques ; la timeline compte 1 024 changements de banque
  conservés pour 1 953 en débordement, donc le jeu bascule bien de banque pendant l'exploration. Piste non explorée :
  les 128 Kio ne se découvrent pas par les seules bascules vues ; les cellules de vue de banque (G2) ne trouvent pas
  de table de dispatch reconnaissable. À reprendre avec un `--tas` ou une séquence de jeu avant de conclure.
- NES, DuckTales avec `--play 3000 --sessions 4` (110 s, observation de l'outil) : 31 200 octets touchés (**23,80 %**
  contre 6,51 % sans jeu), 254 906 387 pas, 23 996 trames jouées, 100 021 changements de banque en débordement. Le
  plateau de l'exploration seule venait donc d'un état de jeu jamais avancé (RAM à zéro, aucune entrée), pas d'un
  défaut du moteur de fourches : les sessions jouées (Go-Explore / manette aléatoire) font évoluer la RAM qui
  choisit les banques. C'est le mode à utiliser pour les campagnes longues NES.
- PCE, Raiden (USA) avec `--play 3000 --sessions 4 --max-total 400000000` (110 s, observation de l'outil) : observé
  198 938 octets (25,30 %) contre 8,72 % sans jeu, classé 39,30 % ; 12 000 trames jouées, 113 chemins, 285 forks,
  319 sections, 1 146 copies. Même constat que le NES : le jeu fait évoluer l'état que l'exploration seule laisse nul.
- GG, SMS, MSX avec `--novelty 3000 --novelty-cells 1` (35 s chacun) : **non concluant**. Le temps part dans
  l'exploration bornée (60 010 000 pas) ; la recherche de nouveauté n'a fait qu'un essai (1 trial, 1 trame, 0 touche)
  avant l'arrêt. Cartes à la fin : GG 87,29 % (contre 85,01 %), SMS 77,83 % (77,96 %), MSX 76,21 % (74,35 %) — des
  écarts de l'ordre de la variation entre runs, sans signification. Il faut des runs d'une durée bien supérieure,
  avec la phase de jeu seule (`--max-total` réduit), pour comparer au NES et au PCE.
- Correction sur les essais Z80 ci-dessus : `--novelty N` est un budget de **pas** (une trame = 10 000 pas par défaut),
  pas un nombre de trames ; avec 3000 ou 20 000 la recherche s'arrêtait après 1 ou 2 trames. GG, Batman Returns avec
  `--max-total 2000000 --novelty 100000000 --novelty-cells 1` (100 s) : 58 essais, 9 969 trames, profondeur 168
  trames, 8 touches, 9 points archivés, 142 005 745 pas au total ; carte 84,58 % (contre 85,01 % sans jeu) : la
  phase de jeu GG n'améliore pas la carte sur cette ROM dans ce budget (observation de l'outil, un seul run).
- MD, Sonic 1 : le mode joué de MD passe uniquement par `--tas GMV` (pas de `--play`/`--novelty` comme NES/PCE/Z80) ;
  aucun GMV n'est disponible hors dépôt, donc pas de comparaison joué/non joué sur MD pour l'instant (lié à J3).
- MD, Sonic 1 (USA, Europe), exploration seule, `--max-total 50000000` (observation de l'outil) : 410 513 pas, 932 chemins,
  836 forks (1 fork d'IRQ), arrêt par épuisement de la file (rien en attente, aucun plafond saturé hors « loop bound
  885 »). ROM exécutée 2,1 % (10 794 octets), union observée 3,16 %, 47 chemins terminés par une faute machine, 6 tables
  `jmp d(pc,Xn)` (66 gestionnaires). Même schéma que NES/PCE sans jeu : l'exploration s'épuise sur un état de RAM
  initial ; la cause précise (porte d'état de jeu ou boucle d'attente d'IRQ) n'est pas isolée. À comparer avec un GMV
  quand J3 sera débloqué.
- SMS, « 20-em-1 (B) » avec `--max-total 2000000 --novelty 100000000 --novelty-cells 1` (110 s, un run, observation de
  l'outil) : 42 essais, 10 000 trames, profondeur 2 088 trames, 58 touches, 118 points archivés, 142 000 528 pas ;
  carte connue **90,71 %** contre 77,83 % à l'essai court sans vraie phase de jeu (carte précédente : 77,96 % sans jeu).
  C'est une compilation multi-jeux : le menu puis les jeux dépendent d'entrées, donc la phase de jeu aide ici, contrairement
  à GG/Batman Returns (84,58 %). Un seul run, sans répétition : écart non attribué avec certitude à la seule nouveauté.
- MSX, Aleste avec `--max-total 2000000 --novelty 100000000 --novelty-cells 1` (110 s, un run, observation de l'outil) :
  42 essais, 10 000 trames, profondeur 96 trames, 2 touches, 3 points archivés, 142 000 000 pas ; carte connue
  **81,48 %** contre 76,21 % (essai court) et 74,35 % (sans jeu). Peu de nouveauté trouvée (2 touches) : gain modeste,
  un seul run. `exec_outside` 4 651 185 pas (code hors ROM, à examiner avant d'en tirer une conclusion).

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

## 0.249.37 (D12 PCE et MD ✅)

D12 passe à ✅ pour PCE (sans plafond à 8, adresse de table gardée en 0.249.35, second passage et provenance) et MD (sans
plafond, l'adresse de table est celle que S4 retrouve, second passage). La ligne D12 est ✅ sur les six colonnes.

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

## Mise à jour 0.249.72 : enchaînement des films et vitesse de rejeu

- **File de films** : un film lancé depuis la file (le « film suivant » d'un worker qui a fini) restait bloqué au boot (écran noir/blanc, boucle sur `LY=$91`). Le chargement de l'état de départ se faisait dans le hook de vblank, donc au milieu d'une instruction de lecture. Le worker réserve désormais le film dans le hook, demande une coupure, et recharge la machine dans `run_epoch`, hors de l'exécution (même chemin qu'au démarrage). Le patch `m0boy-tas-compat.patch` remet aussi à zéro, au chargement d'un état, les statiques hors état (attente VBL, verrou du pad, `q153`, `gam_*`, cycles absolus).
- **Vitesse** : tant qu'un film est en cours de rejeu ou en attente dans la file, le fork d'exploration ne fait plus de pas entre deux époques (priorité TAS) ; ses graines sont explorées après tous les films. Un film Zelda de 13 700 images se rejoue en une quinzaine de secondes sur cette machine (observation de l'outil, pas une mesure de matériel).
- `dp_gbl_hook_trace` ne relit plus `getenv` à chaque instruction.

## Mise à jour 0.249.74 : watch en mosaïque

- `--watch` affiche tous les films rejoués en même temps (une vignette par worker, textures SDL mises à jour uniquement quand l'image change) au lieu d'un seul film sélectionné qui restait figé à sa fin. Chaque worker échantillonne son propre écran (`DpWorker.watch_img`, sous `watch_mtx`), exposé par `dp_play_watch_tiles`. La fenêtre de la carte (`--map`) garde le flux d'un seul film (`dp_play_watch_read`).
- `tools/lockstep.py` : le filtre de fenêtre et le calcul des décalages se font modulo 2³² (le compteur de cycles de deepeel est sur 32 bits) ; avant, une fenêtre au-delà du tick 2³⁰ donnait une trace deepeel vide.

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

## Noyau générique (0.253.0, jalon 1 de `PLAN-MUTUALISATION`)

`src/explore/core.c` (`dp_core_explore`) explore une `DpMachine` + `DpIsa`
quelconque : pas à pas, les deux côtés de chaque conditionnel (le côté naturel
par exécution, l'autre par fourche forcée depuis l'état d'avant l'instruction,
via `pc`/`set_pc`), clés ROM compactes, caps rapportés (`sat_*`), pruning
« les deux côtés couverts ». Seul le backend Sega fournit `pc`/`set_pc` pour
l'instant ; le noyau n'est pas encore branché sur le CLI (`--core` à venir).
Test : `kernel_explore`.

`--core` (0.254.0) : `deepeel z80 explore sms|gg|sg ROM --core` exécute ce
noyau à la place de l'ancien moteur Sega et imprime les pas, forks, saturations
et octets natural/forced. MSX n'est pas supporté (hooks à venir) — note
historique 0.254.0 : le noyau gère MSX depuis 0.287.0 (`sega_core_run`,
hooks clavier MSX). Le noyau
n'a ni seeds, ni sessions, ni TAS, ni fourches IRQ : la parité avec l'ancien
moteur n'est pas atteinte, `--core` reste donc opt-in.

Ajouts au noyau (0.255.0 → 0.264.0), toujours sous `--core` :
- `exec_outside` : instructions exécutées hors ROM (pc ≥ $8000, VRAM/WRAM).
- Copies ROM→RAM verbatim détectées par l'observation des lectures/écritures
  de données (`on_read`/`on_write`, hors fetchs d'opcode), séparées entre
  chemins naturels et forcés ; la source ROM reçoit `DP_SRC_COPY`.
- Coupure des chemins forcés qui exécutent de la RAM non alimentée par une
  copie naturelle (`forced RAM cuts`) ; désactivable par `--no-forced-ram-cut`.
- Sections maximales de ROM couverte, verdict `required` (contient du code
  natural) ou `speculative` (forcé seul) : `dp_core_sections`.
- Stockage de couverture : `flags`, `src_flags` (`DP_SRC_*` communs) et
  `first_seen` (pas global de première couverture) par index ROM.
- Options du noyau communes (`dp_core_parse_option`) : `--no-copies`,
  `--no-forced-ram-cut`, `--no-novelty-order`, `--visits-per-pc N`.
Les nombres affichés sont des observations de l'outil, pas des mesures de
matériel.

`--jobs N` du noyau (0.267.0) : pool de workers à file partagée (chaque worker
pilote son propre clone de la machine, `DpMachine.clone`), couverture mise à
jour atomiquement. Le natural est stable d'un lancement à l'autre ; le forcé
spéculatif varie avec l'ordonnancement (l'élagage « les deux côtés couverts »
dépend de ce qu'un autre worker a déjà couvert). Sega est limité à 2 workers
(`workers_short` rapporte le manque) : les instances `gg3`…`gg16` aiguillent
la banque de `fix_sega_mapper` autrement que `gg`/`gg2` (défaut à élucider,
observé avec ce build). Les callbacks de bus de chaque machine sont restaurés à
chaque `load` : un état sauvegardé par une autre instance porte les pointeurs
de celle-ci.

### 0.269.0 — noyau sur NES

`deepeel nes explore ROM --core` exécute le noyau générique sur la machine NES (`DpMachine` avec `pc`/`set_pc`, ISA 6502) ; rapport partagé `dp_core_report`. Opt-in : l'ancien moteur reste le défaut. Les nombres sont des observations de l'outil.

### 0.270.0 — noyau sur PCE

`deepeel pce explore ROM --core` (machine HuC6280 avec `pc`/`set_pc`). Opt-in ; observations de l'outil.

### 0.271.0 — noyau sur MD

`deepeel md explore ROM --core` (68000, `pc`/`set_pc` par aller-retour de l'état sauvegardé). Opt-in ; observations de l'outil.

### 0.272.0 — noyau sur MSX

`deepeel z80 explore msx ROM --core` (backend MSX, mapper propagé aux clones ; 2 workers au plus). Opt-in ; observations de l'outil.

### 0.273.0 — DpMachine.poke

Écriture d'un octet par la carte mémoire, non observée (Sega pour l'instant) : point d'entrée des techniques d'amorçage de RAM de l'étape 3. NES, PCE et MD restent à faire.

### 0.274.0 — rendement de l'ordonnancement par nouveauté

Le rapport du noyau donne les octets ROM couverts pour la première fois par des chemins issus d'un choix par nouveauté, et par des chemins LIFO ordinaires (observations de l'outil).

### 0.275.0 — cellules sémantiques (technique 8)

`--cells LO-HI` (noyau) : le hash des octets RAM `LO..HI` et de la cible d'une fourche forme une cellule ; une fourche forcée dont la cellule a déjà été empilée est abandonnée et comptée (`cell-pruned forks`). Désactivé par défaut. Observations de l'outil.

### 0.276.0 — détection des décompresseurs (technique 6)

Le noyau suit les flux de lecture ROM séquentiels (≥ 16 octets) et les écritures RAM qu'ils nourrissent ; un rapport lecture/écriture différent de 1 pose `compressed` sur les octets sources (`decompress runs`, `compressed ROM bytes`). `--no-decompress` désactive. Observations de l'outil, sans le rejeu par table de pointeurs (technique 7).

### 0.277.0 — sondes de registres événementiels (technique 2) et parité SMB

Hook `DpPlatformHooks.event_probe` : au premier passage sur un site ROM, la plateforme plante les valeurs de statut plausibles et le noyau empile un état par valeur (chemins natural-cohérents). NES : `LDA/BIT $2002` (hors NMI en attente). `--no-event-probes` désactive. Le plafond de visites NES passe à 50 000 par pc. Observation de l'outil sur Super Mario Bros. (World), 2 M de pas : code natural 4 708 octets pour le noyau contre 4 716 pour l'ancien moteur (15 avant ce jalon).

### 0.278.0 — noyau Sega : sondes VDP et plafond de visites

Hook `event_probe` Sega : `in a,($BF/$7E/$7F)` fourche une valeur plausible (statut VDP, compteurs V/H), sauf IRQ/NMI en attente. Le plafond de visites par pc du `--core` Sega passe à 262 144 (le `loop_cap` de l'ancien moteur) : la boucle de délai de boot d'Action Fighter (65 535 x 3 itérations) coupait l'exploration. Observation de l'outil, SMS Action Fighter, 43 M de pas : code natural 1 649 octets pour le noyau (36 avant), 2 460 pour l'ancien moteur ; l'écart restant tient aux fourches d'IRQ et aux sondes de manette, pas encore dans le noyau.

### 0.279.0 — fourche d'IRQ dans le noyau

Hook `irq_alt` : quand une interruption serait servie, le noyau empile aussi l'état où le service est masqué une instruction (la ligne reste armée), une fois par site ROM ; compteur `IRQ forks`. Implémenté pour Sega ; fixture `fix_z80_irq.sms` et test `core_irq_fork`. Sur Action Fighter (43 M de pas) le gain en code natural est nul : l'écart avec l'ancien moteur (2 460 contre 1 649) ne vient donc pas des fourches d'IRQ.

### 0.280.0 — perturbation temporelle des IRQ (technique 9, partielle)

`irq_alt` prend un retard `delay` : le noyau empile aussi les états où l'interruption est servie 2 et 3 instructions plus tard (`timing jitter`), une fois par (site, retard). `--no-irq-jitter` ne garde que le retard de 1. Reste de la technique 9 : décalage de ±1 à 3 trames des pressions TAS/aléatoires, qui dépend des sessions et du TAS, pas encore dans le noyau.

### 0.281.0 — sondes de manette Sega dans le noyau

Le hook `event_probe` Sega traite aussi `in a,($DC)` : une alternative par ligne de la manette 1 à zéro (haut, bas, gauche, droite, 1, 2). Fixture `fix_z80_pad.sms`, test `core_pad_probes` : les deux côtés du `jr z` sont natural avec les sondes (14 octets), un seul sans (12). Sur Action Fighter le natural reste à 1 649 octets : l'écart avec l'ancien moteur (2 460) a donc une autre cause, non identifiée (peut-être une différence de comptage ; non vérifié).

### 0.282.0 — sonde Pause (NMI) sur HALT, et cause de l'écart Action Fighter

Le hook `event_probe` Sega fourche, sur un `HALT` SMS, un état où la touche Pause arme le NMI (gestionnaire en `$66`). Fixture `fix_z80_pause.sms`, test `core_pause_probe` : le gestionnaire passe de speculative à required. Analyse de l'écart Action Fighter (43 M de pas, natural : noyau 1 444 octets-ROM dans les sections contre 2 460 pour l'ancien moteur) : les 1 438 octets vus seulement par l'ancien moteur comprennent le gestionnaire NMI `$66-$90` et des routines atteintes par ses sessions (4 547 lignes d'origine `session`). Cause attribuée aux sessions/TAS, absents du noyau ; le noyau seul ne les atteint pas, même avec sondes IRQ, manette et Pause. Observation de l'outil, une seule ROM.

### 0.283.0 — sessions à manette tenue dans le noyau

Nouvelle méthode optionnelle `DpMachine.set_input` (masque manette, bits 0 à 5). Le noyau lance, avant le chemin natural, jusqu'à 16 sessions à partir de la mise sous tension, chacune avec un masque tenu (boutons seuls et combinaisons) ; les forks d'une session héritent du masque. Plafond par session : la moitié du budget total répartie entre elles. `--pad-sessions N` (1 à 16), `--no-sessions`, compteur `held-pad sessions`. Implémenté pour Sega. Observation de l'outil, Action Fighter, 43 M de pas : natural 1 826 octets contre 1 649 sans sessions (ancien moteur 2 460). Les sessions restent plus pauvres que celles de l'ancien moteur (pas d'archive de cellules ni de pads aléatoires par trame).

### 0.284.0 — `set_input` NES, Start, sessions désactivées par défaut sur NES

`DpMachine.set_input` pour NES (masque noyau vers A, B, Start, haut, bas, gauche, droite) ; le bit 6 du masque est Start (GG Start côté Sega). Mesure de l'outil sur Super Mario Bros. (World), 2 M de pas : 16 sessions font tomber le natural de 4 708 à 2 063 octets (elles consomment la moitié du budget) ; 4 sessions le laissent à 4 708 sans gain. Les sessions sont donc **désactivées par défaut sur NES** (`--pad-sessions N` les active), actives par défaut sur Sega où elles rapportent (0.283.0).

### 0.285.0 — parité PCE/MD mesurée, option renommée

`--sessions N` du noyau masquait le `--sessions` de l'ancien CLI PCE/NES : renommée `--pad-sessions`. Parité mesurée à 2 M de pas, `--attract-frames 0`, une ROM par plateforme (observations de l'outil) : **PCE Raiden** natural 116 octets pour le noyau contre 108 pour l'ancien moteur (parité tenue). **MD Sonic 1** : 32 octets au plafond de visites de 64, 126 à 262 144 (nouveau défaut du `--core` MD) contre environ 134 pour l'ancien moteur (somme de ses deux sections requises) : parité non atteinte, écart de 8 octets non expliqué. Les deux moteurs restent bloqués très tôt dans Sonic.

### 0.286.0 — états RAM préremplis (technique 3, forme simple)

`--seed-ram LO-HI[=V,V,...]` : le noyau empile des états de départ dont la plage RAM est préremplie via `DpMachine.poke` (valeurs par défaut 00, FF, 55, AA ; liste explicite possible, jusqu'à 8). Compteur `seeded RAM states`. Fixture `fix_z80_save.sms` (`cp $AA`), test `core_seed_ram` : natural 11 sans, 15 avec (les deux côtés). **Limite** : la signature est fournie par l'utilisateur ou devinée parmi des motifs ; l'apprentissage de la constante comparée, prévu par le plan (§10.2), n'est pas fait. Seul Sega a `poke`.

### 0.287.0 — parité MSX mesurée, hooks Sega actifs sur MSX

Le `--core` MSX utilise maintenant les hooks Sega (fourches d'IRQ avec retard, sondes) ; `dp_machine_sega_set_msx` distingue MSX de SMS (`init_arg` y est le mapper : la sonde Pause NMI ne s'applique plus au MSX) ; sonde clavier `in a,($A9)` : une touche à la fois (actif bas). Observation de l'outil, Aleste (MSX), `--attract-frames 0` : noyau natural 996 octets avant, 1 062 après ; ancien moteur 1 379 (23,5 M de pas contre 14,4 M épuisés pour le noyau). **Parité non atteinte** (77 
### 0.287.0 — parité MSX mesurée, hooks Sega actifs sur MSX

Le `--core` MSX utilise maintenant les hooks Sega (fourches d'IRQ avec retard, sondes) ; `dp_machine_sega_set_msx` distingue MSX de SMS (`init_arg` y est le mapper : la sonde Pause NMI ne s'applique plus au MSX) ; sonde clavier `in a,($A9)` : une touche à la fois (actif bas). Observation de l'outil, Aleste (MSX), `--attract-frames 0` : noyau natural 996 octets avant, 1 062 après ; ancien moteur 1 379 (23,5 M de pas contre 14,4 M épuisés pour le noyau). **Parité non atteinte** (environ 77 pour cent). Le noyau n'a ni les sessions de touches MSX ni la fermeture statique de l'ancien moteur.

### 0.288.0 — coupure par contamination (technique 1.b, forme approchée)

Sur un chemin forcé, le noyau coupe à un saut calculé (`jp (hl)`, etc.) et à un `ret` qui dépile plus d'appels que le chemin n'en a faits depuis la fourche : la cible vient alors de registres ou d'une pile potentiellement corrompus par le drapeau inversé. Compteurs `forced taint cuts: indirect / ret` ; option `--no-taint-cut`. Observation de l'outil, Aleste MSX, 5 M de pas : natural 1 062 inchangé, code forcé 3 643 → 3 232 octets (10 coupures indirectes, 39 `ret`). **Limite** : ce n'est pas le suivi de contamination du plan (pas de propagation par registre/octet RAM, pas de coupure sur adresse de lecture ou numéro de banque), qui demande une extension de `DpIsa`. La résolution concolique (1) reste à faire.

### 0.289.0 — score par site de la nouveauté (technique 5)

Chaque état de la file garde le site de fourche qui l'a produit ; le noyau tient, par site, le nombre de chemins lancés et les octets ROM nouveaux qu'ils ont trouvés. Parmi les états à cible non couverte, la sélection prend le meilleur rapport (1 + gain) / (1 + lancés) : les sites rares ou productifs passent d'abord, rien n'est jeté. Option `--no-site-score`, compteur `site-scored picks`. Observation de l'outil, Aleste MSX, 5 M de pas : 85 sélections déplacées par le score, couverture inchangée (natural 1 062, forcé 3 232) : le score ne change l'ordre que sur ce budget, sans gain mesuré ici.

### 0.290.0 — signature de sauvegarde apprise (technique 3, forme Z80)

Sur un chemin natural, un `ld a,(nn)` sur une adresse non ROM suivi immédiatement de `cp n` est reconnu comme un test de signature : le noyau empile un état où l'octet vaut déjà `n` (une fois par couple adresse/valeur). Compteur `learned signatures`, option `--no-learn-sig`. La fixture `fix_z80_save.sms` passe de natural 11 à 15 sans `--seed-ram`. **Limite** : motif Z80 strict (`3A nn nn FE n`, ISA `z80`, machine avec `poke`, donc Sega/MSX) ; les comparaisons indirectes (`ld hl`/`cp (hl)`, `sub`, `xor`) et les signatures multi-octets ne sont pas apprises. Pas de mesure sur ROM réelle.

### 0.291.0 — octets volatils appris (technique 4, forme restreinte)

Sur un chemin natural, un `ld a,(nn)` d'une adresse RAM qui rend une valeur différente à une visite ultérieure du même site, dans le même chemin, désigne un octet que le jeu met à jour (RNG, minuterie). Le noyau empile alors 4 états où l'octet vaut 00, 01, 80 et FF (une fois par adresse). Compteur `rng-byte forks`, option `--no-rng-learn`. Fixture `fix_z80_rng.sms` : natural 14 sans, 18 avec. **Limites** : détection par changement de valeur entre visites, pas de reconnaissance de LFSR ni de mise à jour par trame ; motif Z80 `ld a,(nn)` seulement ; valeurs fixes, pas apprises du site qui teste. Aucune mesure sur ROM réelle.

### 0.292.0 — rejeu par index (technique 7, forme restreinte)

Sur un chemin natural, un `ld a,(RAM)` suivi, dans les 12 octets, d'un `ld hl,ROM` et d'un `add hl,de`/`add hl,bc` désigne une lecture de table ROM indexée par un octet RAM. Le noyau empile 16 états où l'octet vaut 0 à 15 (une fois par adresse). Compteur `index replays`, option `--no-index-replay`. Fixture `fix_z80_index.sms` : natural 19 sans, 23 avec (seul l'index 3 atteint la correspondance). **Limites** : la plage 0..15 est fixe, pas la plage prouvée du plan ; motif Z80 approché par fenêtre d'octets, pas par provenance ; ni tables de pointeurs, ni index 16 bits. Aucune mesure sur ROM réelle.

### Mesure des techniques 3, 4 et 7 sur ROMs réelles (sans changement de code)

Observations de l'outil, `--core --jobs 1 --attract-frames 0`, une ROM par plateforme. Action Fighter (Master System), 43 M de pas : natural 2 784 octets avec les trois techniques (4 signatures apprises, 40 fourches d'octets volatils, 16 rejeux d'index), 2 777 sans ; l'ancien moteur donnait 2 460 (valeur relevée précédemment). Cet écart de 1 826 à 2 784 depuis la mesure de 0.283.0 vient des jalons intermédiaires (hooks, sondes), et non des trois techniques seules (+7 octets) ; les conditions de la mesure ancienne n'ont pas été rejouées à l'identique. Aleste (MSX), 23,5 M de pas : natural 1 062 avec et sans, donc aucun gain mesuré ; 8 fourches d'octets volatils, 0 rejeu, 0 signature.

### Correction des mesures de parité Sega/MSX (métrique `code-natural`)

Les chiffres « ancien moteur » cités plus haut (MSX 1 379, Sega 2 460) venaient d'une somme de largeurs de sections ou d'un relevé dont la métrique n'a pas été retrouvée ; ils ne sont pas comparables à `rom bytes: natural` du noyau. Comparaison à métrique identique (ligne `code-natural` de l'ancien moteur, `--jobs 1 --attract-frames 0`, observations de l'outil, une ROM par plateforme) : **Aleste (MSX), 23,5 M de pas : ancien 990, noyau 1 062 : parité atteinte.** **Action Fighter (SMS), 43 M de pas : ancien 8 187, noyau 2 784 : écart réel et important** (le noyau est à environ 34 pour cent). La parité Sega n'est donc pas atteinte ; les valeurs NES, PCE et MD citées auparavant sont à re-vérifier avec la même métrique.

### Re-mesure de parité à métrique d'ancien moteur (NES, PCE, MD)

Observations de l'outil, `--jobs 1`, 2 M de pas, une ROM par plateforme, métrique propre à chaque ancien moteur comparée à `rom bytes: natural` du noyau. **PCE (Raiden)** : `code-natural` ancien 5 661, noyau 116. **MD (Sonic 1)** : octets ROM exécutés sur le chemin natural de l'ancien moteur environ 2 088 (10 872 exécutés moins 8 784 via fourches), noyau 126. **NES (SMB)** : l'ancien moteur n'imprime pas de total natural comparable ; le noyau donne 4 713. Les chiffres « parité 116 contre 108 » et « 126 contre 134 » cités dans les jalons 0.283.0 à 0.285.0 ne reposaient pas sur une métrique commune et sont **caducs** : l'écart réel sur PCE et MD est d'un ordre de grandeur. Il faut vérifier que les deux métriques mesurent bien la même chose (chemin natural pur contre natural incluant fourches résolues) avant de conclure ; la parité PCE/MD n'est pas acquise.

### 0.293.0 — plafond de visites PCE du noyau

`--core` PCE fixe `visits_per_pc` à 50 000 (64 par défaut ailleurs). Cause de l'écart « 116 octets » : les attentes de trame (boucles de milliers d'itérations) saturaient le plafond (54 coupures de boucle) et l'exploration s'arrêtait à 55 000 pas sur 2 M. Observation de l'outil, Raiden, 2 M de pas : natural 116 → 2 220 octets, forcé 1 231 → 4 472 (ancien moteur : `code-natural` 5 661). L'écart reste d'un facteur 2,5 environ.

### 0.294.0 — plafond de pas par chemin MD du noyau

`--core` MD fixe `max_path_steps` à 2 000 000 (100 000 par défaut : le chemin natural de Sonic 1 y était coupé). Observation de l'outil, Sonic 1, 2 M de pas : natural 126 → 163 octets, 5 chemins, exploration terminée à 337 000 pas (file vide, aucune saturation). Le noyau MD s'arrête donc de lui-même très tôt, alors que l'ancien moteur exécute environ 2 088 octets natural : la cause n'est pas un plafond. Pistes non vérifiées : le noyau MD n'a pas de hooks (pas de fourche d'IRQ, donc pas de V-blank délivré à une boucle d'attente), et ses fourches de conditionnels sont peu nombreuses (4 fourches seulement).

### Diagnostic MD (Sonic 1), sans changement de code

Un hook d'IRQ MD (V-blank niveau 6 et H-blank niveau 4, calqué sur `irq_forks` de l'ancien moteur) a été essayé puis retiré : il ne produit aucune fourche. Observation de l'outil : le chemin natural boucle entre `$0005C0` et `$0005DE` avec SR `$2700` (interruptions masquées) et le registre VDP 1 à 0 (V-blank non activé), puis la machine échoue à `pc $FFFFFFFF` après 337 342 pas. Le blocage est donc dans l'initialisation de la ROM, avant toute interruption : il faut comprendre ce que cette boucle attend (statut VDP, bus Z80, TMSS ou pad) et quelle valeur la débloque, ce que l'ancien moteur obtient par ses sondes de valeur. Ce point n'est pas résolu.

### Diagnostic MD, suite : la boucle `$05C0`-`$05DE` est le gestionnaire d'erreur

Les octets de `$0005C0` (`e9 98`, `61 06`, `51 ca ff fa`, `4e 75`, `32 00 02 41 00 0f 0c 41 00 0a 65 02 5e 41 06 41 07 c0 3c 81 4e 75`) forment une routine de conversion hexadécimale (masque `$0F`, comparaison à `$0A`, ajout de `$30`/`$07`) : c'est l'écran d'erreur de Sonic 1 qui affiche des registres. Le chemin natural du noyau MD finit donc dans un gestionnaire d'exception (SR `$2700`, VDP non configuré) au lieu d'exécuter le jeu. L'ancien moteur, lui, exécute 83 trames de démo sans entrer dans ce gestionnaire. La cause probable est une différence de pilotage de la machine : le noyau appelle `dp_mdmach_run(m, 1, ...)` instruction par instruction sans avancer les trames ni le bus Z80/VDP comme le fait la démo de l'ancien moteur. À confirmer en comparant les premiers PC des deux moteurs.

### 0.295.0 — `--core` MD : état de mise sous tension

Le noyau MD ouvrait la machine sans `dp_mdmach_reset` : le premier PC observé était `$000000` avec SR `$0000`, d'où l'écran d'erreur de Sonic 1 (diagnostic précédent). L'ancien moteur remet la machine à zéro avant chaque chemin. Correction : reset après l'ouverture. Observation de l'outil, Sonic 1, 2 M de pas : natural 163 → 404 octets, forcé 338 ; l'exploration s'arrête encore à 882 000 pas (6 chemins) contre environ 2 088 octets pour l'ancien moteur. L'écart se réduit sans être résolu.

### Diagnostic MD, suite : attente du bus Z80 à `$000C76`

Après le reset (0.295.0), le chemin natural du noyau MD sature la boucle `$000C76 btst #0,$A11100 ; $000C7E bne $C76` (attente de l'accord de bus Z80 après `move.w #$100,$A11100`), à 853 242 pas. Les quatre fourches terminent sur `pc $00FFFF` après 1 507 pas (adresse impaire, faute). Le bit lu vaut `(z80_bus ? 0 : 1)` (`md_full_bus.c`) et `z80_bus` est posé par `md_full_sound_control` : la boucle ne sort que si l'écriture de mot `$0100` est interprétée comme une requête. L'ancien moteur franchit cette boucle ; le noyau, qui appelle `dp_mdmach_run(m, 1, ...)`, non. Piste : l'ancien moteur exécute des tranches (`dp_mdmach_run` par tranches de pas) ou avance les trames, ce qui laisse le temps de bus s'écouler ; le noyau, à un pas par appel, ne fait pas avancer l'horloge Z80 de la même façon. À vérifier dans `dp_mdmach_run` / `dp_md_full_frame` avant d'ajouter une sonde.

### Rectificatif MD : l'attente du bus Z80 n'est pas un blocage

Le diagnostic précédent (boucle `$000C76`) est **corrigé** : cette boucle est franchie à chaque trame ; sa saturation à 262 144 visites vient du plafond `visits_per_pc`, cumulé sur tout le chemin. Avec `--visits-per-pc 100000000` et 20 M de pas, le chemin est borné par `max_path_steps` (2 M) et le natural reste à 404 octets : le jeu tourne (trames avancées) mais n'étend plus sa couverture. Une session de manette tenue (essai : `set_input` MD vers `dp_mdmach_set_pad`, 16 masques dont Start) n'a rien changé non plus (404) et a été retirée. Hypothèses restantes, non testées : l'écran suivant exige une combinaison de touches ou une séquence temporelle que l'ancien moteur obtient par ses pads aléatoires par trame et son archive de cellules ; le noyau MD n'a ni fourche d'IRQ ni sondes. Le natural du noyau MD reste à 404 contre environ 2 088.

### Essai : sessions à pad aléatoire dans le noyau (retiré)

Essai : 8 sessions partant de l'état d'allumage, pad redessiné toutes les 7 000 instructions (xorshift, graine par session), sur Action Fighter à 20 M de pas. Observation de l'outil : natural 1 708 octets avec et sans les sessions, aucun gain. Le code a été retiré. L'écart avec l'ancien moteur (Sega 2 784 contre 8 187 à 43 M de pas) ne vient donc pas des seuls pads aléatoires ; restent à examiner l'archive de cellules et les sondes événementielles propres à l'ancien moteur.

### Mesure : cellules (technique 8) sur Action Fighter

Le noyau possède déjà les cellules (`--cells LO-HI`). Observation de l'outil, 20 M de pas : avec `--cells 0xC000-0xC100`, 407 cellules et 91 826 fourches élaguées, mais natural identique (1 708 octets). L'archive de cellules seule n'explique donc pas l'écart de parité Sega ; il reste à chercher du côté des sondes événementielles et de l'ordonnancement de l'ancien moteur.

### Essai : combinaisons de manette et sonde `$DD` dans la sonde Sega du noyau (retiré)

Essai : à `in a,($DC)`, 11 combinaisons bouton+direction et 1+2 en plus des 6 lignes seules ; à `in a,($DD)`, TH A/TH B. Action Fighter, 20 M de pas : 238 sondes sur 19 sites (contre 85 sur 14), mais natural 1 673 octets contre 1 708 : pas de gain, légère baisse. Retiré. L'écart Sega ne vient ni des pads (sessions, combinaisons) ni des cellules ; hypothèse restante, non testée : l'ordonnancement et la profondeur des chemins de l'ancien moteur (arbre de fourches par entrée à chaque lecture), ou la gestion des IRQ.

### Mesure : budgets de pas comparés sur Action Fighter

L'ancien moteur exécute trois phases (base, entrées, indirect) de 20 M de pas chacune plus une session de jeu : 61 M de pas au total pour 8 187 octets `code-natural` (564 + 665 + 23 chemins, 212 fourches d'entrée à 8 masques par site). Observation de l'outil à 61 M de pas, `--jobs 4` : le noyau donne 3 044 octets natural (284 chemins, 477 fourches), contre 8 187. L'écart reste d'un facteur 2,7 à budget égal ; la différence de budget ne l'explique pas. Pistes : phase « entrées » (fourche d'entrée par site avec 8 masques et chemins séparés par phase), session de jeu, frontière reprise (`resumed`).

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

## 0.313.0 — `deepeel desync` : chercheur de désynchronisations entre deux émulateurs

`deepeel desync A.dsy B.dsy [--window N] [--offset-a N] [--offset-b N] [--show K] [--ignore bloc:lo-hi] [--ring DIR]`
compare deux flux d'état par image au format d'échange `DSY1` (`src/core/desync.h` : par image, des blocs nommés —
`wram`, `vram`, `regs`, `bus`… — écrits avec `dp_dsy_frame`). Il s'arrête à la première image qui diffère, liste les
octets (adresse, A, B), et conserve en mémoire l'état complet des N dernières images des deux côtés (`--window`, 8 par
défaut) ; avec `--ring`, ces images sont écrites en fichiers pour inspection. Les plages bruyantes (pile, page sonore)
s'excluent par `--ignore`. Test `desync_finder` (fixture synthétique). **Pas encore branché** : les producteurs
(dump par image côté m0boy/deepeel ; dumper BizHawk générique par domaine mémoire) restent à écrire ; les outils
existants `tools/smshawk_dump` et `tools/gbhawk_ref` produisent des WRAM par image dans un autre format.

## 0.296.0 — fourche de sonde de manette : la touche reste tenue

Dans le noyau, la sonde `in a,($DC)` (Sega) ne plantait que la valeur lue dans A ; l'ancien moteur, lui, fait de la fourche une entrée tenue. Désormais l'alternative tient aussi le bouton (`set_input`), et le noyau ne remet plus la manette à zéro au départ d'un chemin dont l'entrée vaut 0 (l'état chargé garde la sienne). Observation de l'outil, Action Fighter : 20 M de pas, natural 1 708 -> 3 002 octets ; 61 M de pas (`--jobs 4`) : 3 044 -> 3 063. Le gain concerne surtout les petits budgets ; l'écart à 8 187 (ancien moteur, 61 M) demeure. Suite complète : 216/216.

### Essai : sonde de lecture manette NES (`LDA $4016`), retiré

Même principe que Sega 0.296.0 (un bouton tenu par alternative). Super Mario Bros., 10 M de pas : 42 sondes sur 6 sites et natural 4 713 octets avant comme après : la sonde n'a jamais été atteinte (aucun site supplémentaire), le code a été retiré. Cause non élucidée (gating de la sonde NES, ou lecture manette par un autre opcode).

## 0.302.0 — workers génériques à la demande

Le noyau (`dp_core_explore`) crée ses workers de façon générique : `DpMachine.clone` renvoie une
coquille et le hook optionnel `DpMachine.attach` est appelé par le thread du worker avant tout
usage, pour y construire le runtime (état thread-local). Plus de pool fixe : `--jobs N` accepte
N quelconque sur toutes les plateformes (Sega/GG, SG, MSX, MD, NES, PCE). Un worker qui ne peut
pas se construire se retire, les autres continuent.

- Sega/SG/MSX : les runtimes m0boy sont compilés une fois en variante thread-local
  (`-DM0_TL=__thread`, symboles `dp_ggt_`, `dp_sgt_`, `dp_msxt_`) ; plus de copies `gg2..gg16`.
- MD/NES/PCE : même hook `attach` (ouverture/initialisation paresseuse remplacée).
- Une nouvelle plateforme n'a qu'à fournir `clone` + (si son état est thread-local) `attach`.

Observations de l'outil : GG Aerial Assault, 24 workers, 1,1 s contre 7,3 s à 1 worker (même budget de pas).

## 0.302.2 — `--cov` côté noyau

`--core --cov FICHIER` écrit la couverture au même format que l'ancien moteur
(`banque offset flags hits`, flags 1 = exécuté naturel, 5 = forcé spéculatif), pour
comparer octet par octet. Observation de l'outil sur Action Fighter (sms), 400 M pas,
24 workers : naturel noyau 6002 octets contre 8187 pour l'ancien moteur ; 5373 octets
couverts seulement par l'ancien (banques 0 et 1), 3188 seulement par le noyau. L'écart
vient des sessions longues de l'ancien moteur (jeu, trames d'attract) que le noyau n'a pas encore.

## 0.302.3 — `--jobs auto` adaptatif (noyau)

Avec `--core --jobs auto`, `jobs` devient un plafond (nombre de cœurs). Un thread contrôleur relit
chaque seconde `/proc/stat` (cœurs occupés) et notre temps CPU (`CLOCK_PROCESS_CPUTIME_ID`) : les
cœurs pris par d'autres processus sont retirés du nombre de workers autorisés, qui descend jusqu'à 1
et remonte quand la charge disparaît. Un plafond RAM persistant baisse d'un worker par seconde sous 10 % de RAM disponible (ou 1 Gio) et ne remonte qu'au-dessus de 20 % (2 Gio) ; le nombre de workers est le minimum entre la cible CPU et ce plafond (pas de va-et-vient entre les deux règles). Le noyau n'a pas de spool disque : une file pleine abandonne l'état (`sat_queue`). Un worker retiré finit son chemin puis attend ; aucun état n'est perdu. Chaque
changement est tracé sur stderr (`core: auto workers A -> B`). Observation : avec 16 boucles
parasites pendant 12 s, 16 → 1 worker, puis retour à 16 après leur arrêt.

Spool disque de la file (0.302.3) : quand la file en RAM atteint `queue_max`, l'état est écrit sur disque
(fichier temporaire dans `$TMPDIR` ou `/tmp`, supprimé à l'ouverture) au lieu d'être abandonné ; il revient en
RAM, les plus récents d'abord, dès que la file se vide. Rien n'est perdu (`saturation ... queue` reste 0) ;
si le disque est inutilisable, l'état reste en RAM au-delà de `queue_max`. Le rapport donne
`spool: N states spilled to disk, M left unexplored`. Observation : Action Fighter, `--queue-max 128`,
20 M pas : 270 états écrits, 0 perdu ; l'ordre d'exploration change, donc la couverture à budget égal aussi.

Débit du noyau (0.302.4) : `mark` ne fait plus d'écriture atomique sur un octet déjà couvert (lecture d'abord), le
compteur global de pas est versé par lots de 256, et chaque worker mémorise les sites de conditionnel déjà plafonnés
(`fork_site_cap`) pour sauter l'instantané et le verrou. Observation (Action Fighter, 30 M pas) : 1 worker
1,9 → 3,9 M pas/s ; 8 workers ≈ 5,5 → 12 M pas/s.

## 0.303.0 — technique 1 : résolution concolique générique

Fenêtre = les ≤ 5 instructions séquentielles avant un conditionnel (calculée une fois par site ROM, `cond_ahead`).
Le noyau sauve l'état au début de la fenêtre et note les octets non-ROM lus. Quand l'autre côté du
conditionnel n'est pas couvert, `solve_cond` rejoue la fenêtre en posant chaque octet lu à des valeurs candidates
(immédiats de la fenêtre, ±1, 0, 1, $FF) ; une valeur qui prend l'autre côté est mise en file comme état
**natural** (aucune inversion de drapeau), et le fork forcé n'est pas posé. Repli inchangé : fork forcé.
Valable pour toute ISA (utilise `flow`, `poke`, `pc`, les lectures observées), ce qui généralise aussi la
forme apprise de la technique 3 (`ld a,(nn); cp n`) hors Z80. Option `--no-solve`, compteur `solved forks (tries)`,
fixture `fix_z80_solve.sms` (test `core_solve` : natural 17 contre 15).
Observation de l'outil : Super Mario Land (GB) 20 M de pas, 285 fourches résolues, natural 8698 contre 8836 sans
(pas de gain mesuré).

## 0.303.5 — parité NES, MD, GB mesurée (observations de l'outil, 8 workers)

- NES, Super Mario Bros., 20 M de pas : noyau 4715 octets naturels ; ancien moteur `code-natural` 4716. Les fichiers
  `--cov` (banques de 16 Kio) : 4708 octets communs, 7 seulement au noyau.
- MD, Sonic 1, 40 M de pas : noyau 24 040 octets naturels ; l'ancien moteur MD n'écrit pas de `--cov` et plafonne
  autour de 2 088 (mesure antérieure).
- GB, Super Mario Land, 40 M de pas, sans film : noyau 7 440 octets naturels ; ancien moteur 77 (`code-natural`).
  Le format `--cov` de l'ancien moteur GB ne distingue pas le naturel : comparaison octet par octet non faite.
- Sega (Action Fighter) et PCE (Raiden) : voir 0.303.3 et 0.303.4.
Une ROM par plateforme : la parité sur d'autres ROMs reste à mesurer.

## 0.303.6 — technique 1 active sur NES (`poke` NES/PCE/MD), sonde de strobe manette NES

La résolution concolique exige `DpMachine.poke` : NES, PCE et MD n'en avaient pas, la technique 1 y était donc
inerte (« solved forks 0 (tries 0) »). `poke` ajouté aux trois (RAM interne, pas un accès CPU). La sonde manette NES
couvre aussi l'écriture de strobe `STA/STX/STY $4016`.
Observations de l'outil (8 workers) : NES DuckTales (30 M de pas) naturel 1 013 → 5 058 (91 forks résolus ;
l'ancien moteur donne 3 520 en `code-natural` dans son JSON, 7 159 octets au flag 1 de son `--cov`, deux
décomptes qui ne coïncident pas) ; NES Super Mario Bros. (20 M) 4 715 → 8 816 (310 résolus). PCE (Raiden) et MD
(Sonic 1) : poke présent mais 0 essai de résolution, la fenêtre d'analyse ne s'y déclenche pas encore — à étudier.

PCE (0.303.6) : le cœur HuC6280 lit la WRAM sans passer par le bus, donc aucune lecture RAM n'était observée et la
technique 1 ne s'amorçait pas. Les lectures RAM sont décodées depuis l'instruction (opérande page zéro ou absolu des
opcodes lecteurs de la famille 6502) dans `pce_trace_fn`. Observation de l'outil, Raiden, 100 M de pas, 8 workers :
naturel 21 215 → 26 191 (101 forks résolus ; ancien moteur 21 891 au flag 1 de son `--cov`). MD : `on_read` tronque
les adresses sur 16 bits, la technique 1 n'y est pas encore active.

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

## B11 — canal de copie matériel dans le noyau (0.359.0)

`DpObservers.on_copy(src, len, canal)` (`dpmachine.h`) : une copie faite par le matériel (le CPU n'a pas lu les octets) enregistre
la source ROM comme donnée copiée (`DP_CORE_DATA|COPIED`, `DP_SRC_COPY`, `copy_bytes`). Premier canal branché : le DMA VDP du Mega
Drive (`md_on_dma_read`), jusque-là invisible au noyau. Test `core_md_dma_copy` (`fix_md_dma.md` : 32 octets distincts, 32 sources
distinctes). Restent à brancher, canal par canal, si une ROM l'exige : HDMA GB, DMC/CHR NES, transferts de bloc HuC6280 (ces
derniers passent par les accès mémoire de l'ISA et sont déjà vus comme lecture/écriture).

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
- **Pont vers m0boy** (script retiré en 0.615.0 : `m0recomp` lit la couverture
  directement ; `m0recomp --target pc` sur les systèmes z80) — la couverture deepeel devient le profil du
  générateur (locs `banque<<16|pc`, têtes d'instruction exécutées, graines
  d'entrée par hits). Les bancs Castle/Sonic (SMS) et Ristar (GG) sortent
  100 % → natif ; sur GG l'itération de retour du harnais hôte est
  obligatoire (la couverture enregistre par banque, pas par fenêtre
  4000-7FFF / 8000-BFFF — le profil du harnais porte les vrais pc et le
  feedback d'entrées les répare ; Ristar : 306 k → 617 pas interprétés).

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

## 0.405.0 — attract : 10 minutes de jeu minimum, puis stagnation

Le défaut précédent (6 000 images) ne faisait que 100 s de jeu à 60 Hz (la doc disait à tort 10 min). La session
attract tient désormais au moins `--attract-min` images (36 000 = 10 min de jeu, défaut) ; ensuite elle s'arrête quand
`--attract-stall` images (3 600) passent sans nouvel octet ROM couvert, ou au plafond `--attract-frames` (216 000).

## 0.408.0 — tables à slots de branchements (`jmp d8(pc,Xn)` + `bra.w`)

- Un `jmp d8(pc,Xn)` dont la base porte une suite de `bra.w` / `bra.s` / `jmp` (idiome de Ristar : `jmp 2(pc,d0.w)` puis `bra.w` de 4 octets) n'est plus lu comme une table d'offsets : chaque **slot est une racine de code** (`DpCodeTable.slots`, test `bra slots`). Les slots s'arrêtent au premier opcode de classe différente.
- Mesure (observation de l'outil, Ristar USA/Europe, 10 min sans film, référence `.idb` IDA, 316 638 octets de code) : exécuté ou prouvé 36,8 % → 42,7 %.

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

## 0.442.1 — plantages des explorations depuis un snapshot

- WonderSwan : recharger un état écrit par un autre processus recopiait ses
  pointeurs hôtes (lecture de la ROM, observateurs, SRAM) : presque toutes les
  explorations depuis un snapshot plantaient. L’instance garde désormais les
  siens.
- Noyau : quand les deux côtés d’un conditionnel étaient déjà couverts avant
  l’instruction (aucun état sauvegardé) mais plus après elle (un CALL qui empile
  sur un registre de mapper change la banque), une fourche sans état entrait dans
  la file et plantait au dépilage (observé sur MSX).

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
CD-ROM² `.pcecd`. Voir [le guide PC Engine](platform/pce/COUVERTURE.fr.md) pour la conversion et
les capacités du modèle CD.

En campagne de couverture, la fin de chaque film est suivie d'au moins
14 400 trames sans entrée. Ensuite, l'épilogue s'arrête après 7 200 trames
sans nouveau code ni nouvelles données ROM. La stagnation en cours de
film découvert automatiquement passe à 43 200 trames. Les films choisis
explicitement sont rejoués jusqu'au bout.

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
désactive aussi les sondes d’index. Voir [le plan de suivi](CAMPAGNE.fr.md)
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

## Desync — la référence du watch passe par le tube commun (16 décembre 2026, 0.596.0)

- `desync watch --reference-producer` lance le producteur sous `desync ingest` : capture DSY3 compressée et incrémentale, sans code DSY dans le harnais.
- Le côté producteur du tube est isolé dans `src/core/refout.c`, compilable seul par un harnais externe.
- L'arrêt du watch laisse jusqu'à 5 s à la référence pour fermer sa capture.

## desync devient un projet à part (0.613.0, 23 décembre 2026)

Le format DSY4 (`libdsy4`), les comparateurs (`libdesync`), leurs décodeurs et l'outil `desync` sont sortis de deepeel, qui
les lie depuis `../desync` (`-DDESYNC_DIR=`). Les commandes `deepeel desync …` ne changent pas ; `lr_dsy` et `lr_play` sont
compilés par desync. Les bibliothèques ne connaissent aucune machine : le propre d'une plateforme passe par un décodeur enregistré.

## Frontière compressée par défaut (0.611.1, 23 décembre 2026)

`frontier.bin` est écrit en LZ4 ; `--frontier-raw` garde l'ancien format, toujours relu, et `--frontier-lz4` reste
accepté. Sur la fixture `fix_irq.gb` arrêtée à 20 000 pas : 16,5 Mo contre 2,1 Go, exploration et sauvegarde en 3,7 s
contre plus de 85 s sur le disque de travail. `frontier_kernel` échouait par dépassement du temps, il passe.
`sh2_timing` attendait un coût fixe des multiplications, remplacé depuis par l'occupation simulée du multiplieur : test et
`docs/platform/saturn/cpu/SH2.md` mis à jour. Le refus d'un état de film BizHawk affiche maintenant son vrai code d'erreur.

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

## desync dans l'arbre de deepeel (24 décembre 2026)

- libdsy4, libdesync et l'outil autonome sont dans `desync/`, avec leur historique (`git subtree`) : cloner deepeel suffit
  de nouveau à le compiler. Le dossier reste autonome et pourra redevenir un dépôt ; `-DDESYNC_DIR=` choisit un autre arbre.

## Support matériel mesuré (0.251.16), ancien §3 de la norme

### État mesuré du support matériel (0.251.16)

Pourcentage des surfaces §3.1-3.6 : « plein » = modélisé **et** alimentant la
couverture (copie/type/sonde/banque) ; « ◐ » = observé/typé sans émulation ;
« ✗ » = absent ou refusé (limite documentée). Le % pondéré crédite les ◐ à
moitié — c'est la part du matériel qui participe déjà à la portée de
couverture.

| Système | Surfaces | Plein | ◐ | ✗ | % plein | % pondéré | Manques qui bornent la portée |
|---|---|---|---|---|---|---|---|
| GB | 13 | 6 | 5 | 2 | 46 % | 69 % | RTC, CGB (VBK/SVBK/palettes), SGB rendu, APU typé seulement |
| SMS/GG/SG | 7 | 5 | 1 | 1 | 71 % | 86 % | YM2413 non émulé ; protocole phaser/paddle/3D non émulé (lignes TH/région sondées, 0.251.19) |
| MSX1 | 6 | 2 | 2 | 2 | 33 % | 58 % | BIOS simulé ; SCC non typé ; V9938/FM-PAC absents |
| NES | 8 | 6 | 1 | 1 | 75 % | 81 % | CHR-ROM non indexée ; illégaux NOP |
| PCE | 6 | 2 | 1 | 3 | 33 % | 58 % | ADPCM/CD-ROM², SF2/SuperGrafx, multitap absents |
| MD | 6 | 2 | 2 | 2 | 33 % | 58 % | Z80 son ◐ (copie driver typée 0.251.19, fourches = backport m0boy) ; SRAM/SVP/32X absents ; pad catalogue opt-in (0.251.17 : YM2612 typé par registre, pad 14 motifs par défaut) |
| NGP/NGPC | 11 | 8 | 2 | 1 | 73 % | 82 % | port de communication absent ; RTC lue statique (sonde de valeur à porter, §3.9) |

Priorité de portée (ordre de travail) : MD (Z80 son exploré : fourches, copie
du driver) → SMS/GG entrées non couvertes (phaser/paddle/3D) → NES CHR/DMC →
PCE entrées (multitap). SNES, Lynx, Vectrex, PICO-8 : hors matrice (aucune
exploration, aucun banc), 0 %.

### bis Couverture réelle mesurée sur les suites de tests (0.251.16)

`known_pct` du rapport (octets connus = code + data + padding inféré), sweep
30 s/ROM sur les suites de tests matériel hors dépôt. La médiane est élevée
partout ; le **plancher** est le signal utile (verrous harnais de test).

| Système | Suite | n | médiane | min | max |
|---|---|---|---|---|---|
| GB | gbc-hw-tests (AntonioND) | 84/180 | 100,00 % | 98,26 % (hdma_halt) | 100 % |
| NES | nesdev Emulator_tests (christopherpow) | 247/263 | 100,00 % | 16,38 % (nestest : le harnais du test est le seul chemin) | 100 % |
| PCE | CPU_Test + PCEngine_TestRoms | 6/6 | 100,00 % | 88,92 % (CPU_Test_10) | 100 % |
| SMS | smspower TestSuite/VDPTest/memtest | 4/4 | 88,57 % | 65,26 % (TestSuite) | 99,95 % |
| MD | md_test (gendev t=2565) | sweep en cours | — | — | — |

À refaire à chaque vague : tableau régénéré par sweep, planchers analysés
un à un (cause harnais vs cause moteur).

## 0.618.0 — Cortex-M0+ : la table des vecteurs est semée

`deepeel meta explore` et `pokitto explore` explorent maintenant les gestionnaires de la table des vecteurs (entrées
1 à 47), même quand aucune exécution ne prend l'interruption. Essai dans `tests/vectrex_m0plus.py`. L'état de
l'analyse statique par plateforme est dans [CONVENTIONS-PLATEFORMES.fr.md](CONVENTIONS-PLATEFORMES.fr.md).

## 0.619.0 — `desync blink` : clignotements et variations d'écran

- **`desync`** : nouvelle sous-commande `blink` (PPM numérotées ou domaine `image` DSY4, référence comparée par fréquence) qui détecte l'alternance une trame sur deux, les disparitions brèves (`--brief N`, défaut 8) et les fondus/disparitions lentes périodiques, rapporte trames, boîte, part d'écran, durée et fréquence, et écrit une image PPM des zones (`--ppm`) ; essai synthétique `desync/tests/desync_blink.py`, doc dans [DESYNC.fr.md](DESYNC.fr.md).

## 2026-12-27 : Cortex-M0+ Pokitto, garde de code lue dans la flash

- Le C autonome relisait l'opcode de garde de chaque instruction (et ses littéraux) par le bus. Il les lit
  maintenant dans l'image flash, avec repli sur le bus hors de l'image ; mêmes empreintes finales que
  `--interp`.
- `bench_pokitto` : 147,22 instructions hôte par instruction invitée avant, 107,22 après (198,78 pour
  l'interpréteur). Reste : une instruction par appel, puis horloge et exceptions à chaque instruction ; la
  traduction par chaînes du META n'est pas branchée sur la carte LPC11U68.

## 0.620.0 — le natif dès que possible, et les films en natif

La campagne construit le jeu recompilé dès le premier code (15 s), le reconstruit quand la couverture grandit, et
l'étend à SMS, GG et NGP. Les films GB, NES et NGP sont aussi joués par le natif, comme ceux de la GBA ; nouvelle
commande `deepeel native-replay`. Détails et tableau par plateforme : `COUVERTURE.fr.md` §2.9.


## 2026-12-28 : Cortex-M0+ Pokitto et SNES — chaînes et appels directs

- **Pokitto (`bench_pokitto`)** : le harnais `m0_native_pc` traduit désormais les mêmes chaînes Thumb-1
  par pages que META, sur `M0Machine` (`m0_machine_room`, `m0_machine_native.c`), avec un budget
  d'instructions exact (`m0_native_run`). Les têtes non traduites (CBZ/CBNZ, SVC/UDF, MRS/MSR,
  encodages réservés) retombent sur l'interpréteur au lieu d'être approximées.
  Mesure sans LTO : 117,78 → 19,00 instructions hôte par instruction invitée (interpréteur 209,00 →
  206,00) ; avec le LTO par défaut du script : 103,67 → 18,67. META remesuré à 12,33 (contre 12,11,
  écart de bruit). Tests : `m0plus_random` (nouveau, code Thumb-1 aléatoire, couverture complète et
  amincie, cas de faute), `m0plus_native_end_to_end`, `m0plus_cpu_core`.
- **SNES (`bench_snes`)** : appels directs `JSR`/`JSL` entre régions traduites quand la marge de la
  région appelée tient dans celle de l'appelant (reprise directe sur le site de retour vérifié par
  `SNES_RESUMED`, repli par le répartiteur sinon), et table quotient/reste par 6 pour `SNES_FETCH_AT`
  avec repli sur la division. Mesure sans LTO : 83,61 → 61,51 ; avec le LTO du script : 80,52 → 59,43
  (interpréteur 831,68). Hash du banc identique à `--interp`. Tests : `snes_recompilation_total`,
  `snes_native_end_to_end`, `snes_port_end_to_end`.
- Documentation : `docs/platform/m0plus/RECOMPILATION.fr.md`, `docs/platform/snes/RECOMPILATION.fr.md`,
  `docs/CONVENTIONS-PLATEFORMES.fr.md`, `docs/PERFORMANCES-PLATEFORMES.fr.md`,
  `tests/bench_reference.json` ; `m0boy/docs/MULTI_SYSTEM.fr.md`.


## 2026-12-28 : Neo Geo Z80 son et DOS — reprise à toute instruction, drapeaux paresseux

- **Neo Geo Z80 son (`bench_neogeo`)** : le profil `perf` et le compteur d'instructions montraient
  que le Z80 s'arrêtait à chaque évènement au milieu de la boucle ; seules les têtes de
  couverture étaient des entrées du répartiteur, donc la reprise tombait dans l'interpréteur
  (3 176 instructions interprétées par 5 trames) alors que la boucle traduite coûtait environ
  24 instructions hôte par instruction. `options.entry_all = true` dans
  `recompiler/src/system/neogeo/z80_emitter.cpp` marque chaque instruction comme entrée
  (`switch` et table de hachage) ; le compteur de rafraîchissement `R` est accumulé dans un
  local de région (`sg_rf_`, `SG_R_FLUSH`, `ADV`/`SYNC` propres à Neo Geo dans
  `neogeo_z80.h`) et replié avant un évènement, une lecture de R, un helper ou un retour.
  Sans LTO : 42,49 → 21,24 (interpréteur 124,05) ; avec le LTO par défaut du script :
  40,08 → 21,19 (interpréteur 104,84). Micro-banc du seul code traduit sur la boucle :
  24,07 → 21,74, après une hausse transitoire à 26,4 due aux étiquettes/entrées de reprise ;
  la table de hachage et le `switch` grossissent avec le nombre d'instructions (coût
  mémoire/flash non mesuré sur ROM réelle). Hash d'état natif = `--interp`
  (`463c4c3a43fb8c30` sur la cartouche du banc à 5 trames). Tests : nouveau
  `neogeo_z80_random` (code Z80 aléatoire, profils complet et aminci, 4 graines, empreinte
  d'état entière à 5 et 11 trames), `cov_loop_neogeo`, `ng_port_end_to_end`.
- **DOS (`bench_dos`)** : le profil `perf` montrait un chargement/écriture de `cpu->ticks` et
  des contrôles de segment et de RAM directe à chaque instruction, plus le calcul complet
  des drapeaux à chaque opération. Le compteur `ticks_` reste dans un registre local de
  région (relu/écrit aux sorties, services, ports et horloge) ; chaque segment plat est
  résolu une fois par région (`flat0_`…`flat5_`, mis à jour après un chargement de segment)
  et les accès plats évitent `dos_gen_mem_ok` et l'addition de base (un offset proche de
  4 Gio reprend le chemin contrôlé) ; les drapeaux arithmétiques sont calculés à la demande
  (`DosGenLazy`, emplacements CF et autres, matérialisés par `dos_gen_lazy_need` aux sauts
  conditionnels, aux helpers qui les lisent et à la sortie de région, donc au budget
  `--steps` près). Sans LTO : 38,53 → 22,29 (interpréteur 355,63) ; avec le LTO du script :
  36,24 → 19,29 (interpréteur 337,13). Reculs/trade-offs : code généré plus gros
  (descripteur de drapeaux et test de borne par accès), aucune régression mesurée sur le
  banc ni sur `dos_x86_test`. Tests : nouveau `dos_random` (6 graines, 9 budgets de pas dont
  des arrêts en pleine boucle, empreintes et RAM identiques à `--interp`), `dos_end_to_end`,
  `cov_loop_dos`.
- `neogeo_host` imprime désormais `state_hash` (état carte, 68000 et Z80 via
  `ng_state_hash`), comparé par `cov_loop_neogeo` et les tests différentiels.

## 2026-12-28 — Superviseur de campagne

La fenêtre borne les légendes à la largeur des tuiles et regroupe trois parcours de la file en un pour préparer les films et les emplacements. Avant la première compilation native, le tour d’équité respecte les restrictions de démarrage. Voir le [plan permanent](plans/DEEPEEL.fr.md).

## 2026-12-28 — Vue Play et rendu commun

Play remplace temporairement la grille dans la même fenêtre. Un clic sur une tuile active de la même ROM ouvre une session depuis le dernier instantané disponible du worker ou son état de départ. Le bouton triangulaire démarre la machine. Échap revient à la grille, F5 demande une sauvegarde, F9 son chargement, M coupe ou rétablit le son et Page précédente/suivante parcourt les états. La grille affiche l’activité du compilateur natif temporaire et de l’inférence. Le titre de Play reprend cette information.

Le module commun de création de fenêtre préfère le pilote Vulkan quand SDL le propose. La grille et Play soumettent les images et le texte au moteur de rendu. Le calcul de la carte reste sur CPU. Les détails et les étapes restantes figurent dans le [plan permanent](plans/DEEPEEL.fr.md).

## 2026-12-28 — Campagne : trace, comptes des tâches et de la couverture (P0)

La campagne écrit à la fin le compte de ses tâches et l’origine des octets observés ; `<nom>.state` porte `refused` et
`on_disk`. Avec `--unbounded`, une pile pleine déborde dans `stack.tsv.overflow`. Une sauvegarde de couverture qui échoue
conserve les fichiers des workers, ne sauvegarde pas la pile et fait sortir avec le code 1. `DEEPEEL_CAMPAIGN_TRACE` trace
la boucle en JSONL, `DEEPEEL_CAMPAIGN_SCRIPT` rejoue des commandes de fenêtre, `tools/campaign_bench.py` mesure. Relevés et
limites dans le [plan permanent](plans/DEEPEEL.fr.md).

## Conformité : couverture de `cov_loop` complétée (28/12)

- Suppression de la liste blanche DOS (`declined`) dans `tests/cov_loop.py` : tous les manques
  restants font échouer la boucle ; les 19 `cov_loop_*` passent, y compris `dos` (7 lignes
  initiales, 47 manques compilés, aucun manque restant).
- Chaque `cov_loop_*` compare maintenant aussi les empreintes du passage `--interp` du même hôte
  (en plus des deux passes natives) ; les 19 passent.
- Nouveau CTest `partial_cov_read` (`tests/partial_cov_read.py`) : deepeel relit un `*.partial.cov`
  de la forme écrite par `m0_partial_cov.h` dans une campagne GB, annonce les instructions vues par
  les binaires générés et garde l'octet marqué `# rom 150` dans la couverture exportée.

## 29 décembre 2026 — inférence spéculative et capture depuis un état

Les débuts d’instruction spéculatifs retrouvent leur position dans la banque.
Le double décalage pouvait écrire hors de la table, notamment sur une cartouche
MD de 4 Kio. Une instruction tronquée en fin d’image est désormais rejetée.
La capture commune `--dsy-boot` accepte `--from-state` et applique le premier
masque de commande avant l’exécution.

## 29 décembre 2026 — desync

La comparaison affiche les deux valeurs et leur différence pour les champs de quatre octets dont le nom contient `instructions`, interprétés en petit-boutiste (LE32).

## 30 décembre 2026 — Première divergence d’un film

Dans les rapports de session de `deepeel desync inspect DOSSIER` et de `desync run`,
une paire de film divergente indique `first_movie_divergence` si les deux flux ont
été comparés sans trou depuis la trame 1 jusqu’à l’écart inclus. Sinon ce champ vaut
`null` et `frame_a` reste la première différence observée. Le résultat porte sur les
domaines comparés et tient compte des exclusions, même si l’écart est transitoire.

## 30 décembre 2026 — Adresses du code en RAM

Les archives de code exécuté en RAM et les sorties `--rtcode` conservent les adresses CPU sur 32 bits.
Deux instructions à des adresses distinctes ayant les mêmes 16 bits bas restent séparées.

## Couverture : instructions copiées en RAM (30 décembre 2026)

Sur les processeurs 32 bits, la couverture ajoute des lignes `#ram adresse offset` (commentaires pour les autres lecteurs) pour les instructions exécutées en RAM depuis une copie de la ROM ; une campagne les conserve jusqu’à la couverture publiée. Voir `platform/RECOMPILATION-M0PLUS.fr.md`.

### 30 décembre 2026 — Comptage des écarts DSY4
`desync hashdiff` indique le nombre d’enregistrements différents de chaque plage, y compris la dernière. Les trames non échantillonnées sont exclues.

### 30 décembre 2026 — Horloge de trame Mega Drive
`desync cyclediff --md-loop --wrap-master N` conserve les fractions de cycle 68000 aux changements de trame et situe la première incompatibilité de phase.

Le 30 décembre 2026, `desync cyclediff --md-loop` compare les deux ordres de facturation des écritures longues en VRAM H40 avec `--vram-h40` et `--vram-h40-late`.

### 30 décembre 2026 — m0boy : trois correctifs des modes précis et portage

- Mega Drive précis (m0boy 21c69010) : une région quittée par `RTS` ne publiait pas son SR local, le `Bcc` de
  l'appelant prenait la mauvaise branche (Castle of Illusion, sprites absents dès la trame 421). `md_host --lockstep`
  rejoue chaque pas natif avec l'interpréteur et rapporte le premier écart (registres, mémoire, CCR quand
  l'instruction suivante le lit). La traque a d'abord été manuelle (bissection d'une plage d'adresses) ; le contrôle
  vit dans le harnais de m0boy, `deepeel desync` n'a pas été modifié.
- Game Boy portage (m0boy 51ffa27b) : une attente sur LY/STAT se réveille aussi au prochain changement de la PPU
  (Link's Awakening restait sur le logo Nintendo).
- Test `snes_port_end_to_end` (m0boy 4abf597b) : la fenêtre se construit depuis un projet `--target pc`.
- Banc DOS avec `--no-lto` : 25,8 instructions hôte par instruction invitée en natif, 362,6 interprété.

## 2026-12-31 — premier écart sonore

`deepeel desync audible` indique la première écriture hors tolérance dans l’ordre des trames,
tous registres confondus. La trame retenue est la plus précoce des deux écritures ou celle de
l’écriture sans correspondance. Vérifié sur les captures Terranigma avant et après correction.

- Exploration NES : −15 % d'instructions à sortie identique (60 M de pas : 331 → 282 milliards). Vue RAM contiguë pour
  `cell_key` / `proj_key`, ouverture paresseuse du clone sortie de `nes_fetch` (plus de canari par octet lu), marques de
  lecture RAM par blocs de 256 octets testées huit à la fois (toutes plateformes).
- Exploration : la clé de cellule lit la RAM par blocs de 32 octets (`fetch_n`) sur les machines sans vue contiguë
  dont l'index RAM est l'adresse. PC Engine : −13 % d'instructions à sortie identique (20 M de pas).
- Exploration : la clé de cellule hache la RAM lue 8 octets par pas (valeurs, positions lues, adresse) au lieu d'un
  octet par multiplication. Mega Drive, 20 M de pas : 30,9 s → 19,2 s, mêmes octets couverts. Les clés changent : un
  ensemble de cellules repris d'une version antérieure ne les reconnaît pas (ces états sont réexplorés).

## 2026-12-31 — NGP : ne plus formater le désassemblage pendant l'analyse

`dp_tlcs900_decode` écrivait le texte de chaque instruction avec `snprintf`, que seul le désassemblage lit :
62 % du temps d'une exploration NGP, surtout dans le décodage spéculatif des trous. Les analyses passent par
`dp_tlcs900_analyze`, sans texte. 3 M pas sur un jeu : 1,09 s → 0,44 s, rapport identique.

Même défaut dans le décodeur 68000 (Mega Drive, Neo Geo) : `dp_m68k_analyze` saute le formatage sans sauter
les lectures d'octets. Sonic 1, 3 M pas : 2,73 s → 2,14 s, rapport identique.

Passes de fin de run sur les tables de sauts : les fenêtres se lisent en un appel (`fetch_n`) et les réponses
de `chain_plausible`/`chain_short` sont mémorisées par adresse. Sonic 1, 3 M pas : 2,14 s → 1,62 s, rapport
identique. `ctest -R 'core|md|ngp|neogeo|68k'` : 153/153 (un test sauté, BIOS Neo Geo).

Neo Geo n'avait pas de `fetch_n` : ajouté, et les passes de tables ainsi que la fermeture lisent leurs mots et
leurs fenêtres en un appel. Exploration de 3 M pas : 2,02 s → 1,90 s, `fetch` passe de 40 % à 19 % du profil,
rapport identique. `ctest -R 'core|md|neogeo|68k|sms|z80|msx'` : 159/159 (un test sauté, BIOS Neo Geo).

Fenêtre de campagne : après F5, elle affiche « saved » quand la sauvegarde rapide est réécrite, ou « not saved » au bout de 3 s ; l’ancienne est conservée (écriture à côté puis renommage).
Après F9 ou un changement d’instantané, le processus répond dans `<fichier manette>.ack` et la fenêtre affiche « loaded » ou « load failed ».
La session jouée suit la cadence de la console (`DpMachine.frame_ns`, NTSC) au lieu de 60 Hz, et le rapport de vitesse de la fenêtre s’y réfère. DOS, GP32 et les autres machines sans valeur restent à 60 Hz.

Reprise : `coverage.bin`, `disc.bin`, `cells.bin` et `exact.bin` sont écrits à côté puis renommés. Si l’un échoue (disque plein), le précédent reste, `frontier.bin` n’est pas remplacé, le run le signale et rend un code d’erreur.

### 2026-12-31 — DOS : les fourches ne copient plus que les pages écrites

`core/keep.c` (nouveau, commun) donne à une machine les instantanés `keep`, `rewind`, `load_over` et `written_over` à partir de
la liste des parties de son état : seules les pages écrites depuis (suivi de `dirty.c`) sont copiées. DOS, dont l'état pèse
environ 5 Mio, l'utilise. Exploration de `GANJAFRM.EXE` (`--jobs 1 --max-total 2000000`) : 1,22 s avant, 0,12 s après, rapport
identique. `DEEPEEL_DOS_FULL_COPIES=1` revient aux copies entières. Sans le suivi (Linux < 6.7), rien ne change.

### 2026-12-31 — Campagne : une image inchangée n'est plus recopiée

Le bloc partagé d'un worker porte un numéro de publication ; la fenêtre ne recopie ses pixels que si le numéro ou le
worker a changé (elle les recopiait à chaque tick). 16 tests `play|live|campaign` passent.

La fenêtre borne aussi la taille annoncée par un worker avant de copier son image : une valeur corrompue est ignorée et
la dernière image valide reste affichée. Un worker tué pendant une publication ne bloque que sa tuile, le tampon étant
recréé à chaque lancement.

### 2026-12-31 — Session jouée : pause et avance d'une trame

Dans la session jouée, P met en pause ou reprend et N avance d'une trame (et met en pause). La sauvegarde F5, le
chargement F9, le changement d'état et l'arrêt restent servis en pause. La touche Origine (Home) repart de la mise sous tension. Test `play_pause` (processus joueur piloté par
son fichier de manette, sans fenêtre).

2027-01-01 : pendant une campagne, la sauvegarde rapide du joueur (F5) est copiée dans `play/seed-*.state` et ajoutée à la pile (tirages et fourches). Compilé, tests `stack_targets`, `campaign_accounting`, `play_record` et `play_pause` passés ; le chemin avec un joueur n’a pas été essayé.

2027-01-01 : fusions de couverture du superviseur vectorisées (blocs de 64 octets, replis sans écriture conditionnelle, `HIT1` lu par blocs sans allocation). Campagne Mega Drive de 90 s sous `perf` : temps propre de `merge_flags_unlocked` de 26 % à 7 % des échantillons du superviseur, total de 39 % à 21 % (observations de l'outil).

2027-01-01 : les relevés d’accès du ciblage sont lus par un analyseur hexadécimal direct au lieu de `sscanf` (14 % des échantillons du superviseur, enfants compris, sur la campagne mesurée).

2027-01-01 : les PNG (cartes et instantanés) sont compressés au niveau 6 au lieu de 9. Sur une carte de campagne : 24 ms au lieu de 118, 58 Ko au lieu de 49.

2027-01-01 : évènement de trace `target` à la fin de chaque run ciblé (octet visé, cible issue d’une table ou d’un trou, octets non résolus du secteur avant et après, cible exploitée ou non).

2027-01-01 : chemin Play, F5, fermeture essayé sans joueur avec `DEEPEEL_CAMPAIGN_SCRIPT` (`10 tile 0`, `16 key F5`, `22 key Escape`) sur une campagne Mega Drive de 60 s : l’état sauvegardé entre dans la pile et des lancements en partent.

2027-01-01 : grille de campagne au clavier : flèches ou Tab (Maj+Tab en arrière) choisissent une tuile, dont la ligne de survol s’affiche ; Entrée ouvre Play. Page précédente / Page suivante épinglent le détail du carré de carte précédent ou suivant.

## 2027-01-01 — 0.628.0 : l’analyse statique retirée de `m0recomp` arrive dans `deepeel`

- Cortex-M0+ : pointeurs impairs vers un `push {…, lr}` et tables près d’un `mov pc`.
- Vectrex : vecteurs du BIOS et entrée de cartouche. SNES : vecteurs natifs (E=0) et d’émulation.
- Neo Geo : vecteurs du Z80 son dans M1/SM1. La marche s’arrête à $8000 : au-delà, la banque n’est pas connue
  statiquement.
- Neo Geo Pocket : instructions exécutées par le Z80 son et marche statique de la RAM son, en lignes v1 RAM (`~`
  bit 63), que les lecteurs v1 indexés par la ROM ignorent. Un envoi par micro-DMA n’est pas vu. Demande le crochet
  `ngp_trace_z80` de `m0boy`.
- Master System, Game Gear, SG-1000 : vecteurs semés par défaut comme avant ; MSX : en-tête `AB`, à la place de l’absence
  de toute graine.
- DOS (MZ/COM) : fermeture statique activée.
- Toutes les marques statiques restent spéculatives (drapeaux 4 et 32), jamais comptées exécutées. Test
  `static_gaps_*` sur des fixtures synthétiques.

Écarts à l’application : l’activation pour le PC Engine CD est abandonnée (son test ne produisait aucune marque
statique seule), de même que la levée facultative du plafond de 4096 pas (test sans fin en 180 s). Pour Vectrex et SNES,
l’exploration exécute déjà elle-même les points d’entrée du test : il vérifie leur couverture, sans démontrer que les
vecteurs statiques y ajoutent quelque chose. Tests ciblés : 141 sur 141 (`static_gaps`, noyau, couverture) ; pas de
suite complète.

## 2027-01-01 — 0.632.0 : le natif temporaire est signé, réutilisé et chiffré

Le binaire publié `<sortie>/scout.good` est décrit par `scout.good.sig` : empreinte de l’exécutable deepeel (il
embarque le recompilateur et les sources du runtime), empreinte de la ROM, système natif, profil de plateforme, BIOS,
options de machine, compilateur imposé (`M0BOY_CC`, `M0BOY_CXX`), empreinte du binaire et octets de code dont il est
issu. Une campagne reprise le rejoue sans le reconstruire quand tout concorde ; sinon le motif du refus est affiché.
La version du compilateur système n’est pas comparée.

En fin de campagne, une ligne « native scout cost » (évènement `amortization` de la trace) compare le coût des
constructions et des passes au temps instrumenté qu’auraient demandé les octets rapportés, au rendement des workers
instrumentés de la même campagne, et l’estime pour une construction de plus. Les films sont exclus du rendement. C’est
une estimation d’outil, pas un critère de décision : la politique de reconstruction est inchangée.

Test `scout_reuse` (cartouche Game Boy synthétique) : construction, reprise sans construction, binaire altéré refusé,
autre compilateur refusé.

- 2027-01-01 : dans la fenêtre de campagne, les légendes des tuiles et la ligne de chiffres sous la carte ont leur propre cadence (250 ms) ; les images gardent la leur.

- 2027-01-01 : Play — format d'état vérifié avant ouverture, Maj+Page précédente/suivante (ou Maj+clic) parcourent les branches d'une même trame, la navigation écarte les états d'autres périphériques et liste les instantanés `.png`.

- 2027-01-01 : Play annonce qu'une session qui suit des fourches n'a pas d'image à rendre et qu'il prend son dernier état.

## 2027-01-01 — fenêtre commune : composition Vulkan

- Rectangles et texte sont envoyés au GPU en lots ; chaque tuile a sa texture, envoyée seulement quand son image change.
- Le dessin par lots de SDL, coupé par le choix explicite du pilote, est rétabli.
- Sans GPU, la fenêtre affiche directement le canevas CPU.
- Le zoom entier du canevas CPU ne décale plus d'une colonne (pas arrondi vers le haut).
- Option de construction `BUILD_WINDOW_VULKAN`, test `live_gpu`.

## 2027-01-02 — desync : dumps bruts et décalage négatif

`desync ingest --raw NOM:TAILLE` lit un dump sans en-tête (trames de taille fixe, voir `DESYNC.fr.md`). `desync timeline
--shift -N` ne trouvait plus aucune paire quand le candidat commençait à la trame 0 (débordement non signé) : les trames
sans vis-à-vis sont maintenant sautées. Les deux manques sont venus du jugement d'un film Mega Drive contre Gens.

## 2027-01-02 — `desync bizhawk-reference` : la fenêtre de référence s'écrit à nouveau

`bizhawk-reference` capturait le film avec BizHawk puis échouait toujours à la dernière étape (`expected an aligned
capture`) : la conversion exigeait une capture brute marquée « alignée », que l'ingestion ne marque pas. La conversion lit
désormais la capture brute sans cette exigence et écrit la référence alignée, comme auparavant. Essayé sur Ristar (film
BizHawk TASVideos 3204M, 1500 trames).

## 2027-01-02 — verdict de rejeu : entrées perdues et fin non vérifiée

Un film WonderSwan se rejouait jusqu'à la dernière trame avec le verdict `OK` alors que le chargeur ignorait les
colonnes `Rotate` et deuxième manette : le jeu restait bloqué. Deux changements communs à toutes les plateformes :

- le chargeur de film compte les boutons tenus par le film qui n'atteignent aucun bit de la machine ; le rejeu le dit
  (`WARNING: movie inputs not replayed`) et le résumé affiche `DESYNC: INPUTS NOT REPLAYED` ;
- un rejeu qui atteint la fin sans comparaison à une référence n'affiche plus `OK` mais `END REACHED, SYNC NOT VERIFIED`.

Outil ajouté pendant la même recherche : `desync first --loops` (différence hors des boucles d'attente), voir
[DESYNC.fr.md](DESYNC.fr.md).

## 2027-01-02 — campagne : films en attente à la reprise, passes natives coupées

- à la reprise d'un dossier, le build natif réutilisé prenait les créneaux avant les films en attente, qui n'étaient
  pas rejoués en instrumenté ; les passes natives leur laissent désormais la place ;
- une passe native coupée par l'arrêt de la campagne ne compte plus comme sèche.

## 2027-01-02 — campagne : fourches suspendues et pressions simulées

- une exploration suspendue (pression E/S) n'est plus comptée comme en stagnation : elle ne s'arrête plus dès sa
  reprise (`--stall-time`, `--max-time`) ;
- moyens d'essai de la pression (E/S, swap, disque, RAM) et évènement `pause` de la trace ; test `campaign_pressure`
  et comparaison suspendre, arrêter, tuer dans [plans/DEEPEEL.fr.md](plans/DEEPEEL.fr.md).

## 2027-01-02 — Fenêtre : perte de périphérique sur Vulkan

Après une perte de périphérique, SDL 3.4 (sous sdl2-compat) refait le périphérique et envoie
`SDL_RENDER_DEVICE_RESET` ; détruire ensuite les anciennes textures avec des dessins en attente plantait la fenêtre.
Elle refait désormais tout son moteur de rendu avant le dessin suivant. Nouveau test `live_vulkan` (Xvfb, lavapipe,
couche de validation, couche d'essai `tests/vk_probe`) : mesures et manques dans `docs/plans/DEEPEEL.fr.md`.

## 2027-01-02 — Campagne sans fenêtre : `start.state` n'était pas écrit

Sans fenêtre (`DEEPEEL_NO_WINDOW` ou pas d'affichage), l'attract ne demandait pas à la machine de dessiner : l'image
restait unie, « l'image montre quelque chose » échouait toujours et `start.state` n'était jamais écrit. Les runs
aléatoires depuis la mise sous tension attendaient alors jusqu'à 120 s. `--snap-first` demande désormais le dessin
(`core.c`, et `deepeel.c` pour la SNES). Observation sur une ROM SNES de 2 Mo, campagne de 100 s sans fenêtre :
145 573 octets observés avant, 231 404 après (un passage de chaque, machine chargée). Les comparaisons de campagnes
sans fenêtre faites avant cette date mesuraient donc une campagne bridée au début.

