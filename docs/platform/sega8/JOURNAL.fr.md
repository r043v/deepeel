# Master System, Game Gear et SG-1000 : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## Campagne chiffrée et audit de parité

`tools/scan_all.py scan-z80 --system <sg|sms|gg|msx> --roms DIR` applique la
recette générique — 20 M pas par phase (base, sondes d'entrées, indirect),
`--seed-banks`, `--jobs 2`, rejeu des films TAS appariés par nom de fichier,
`--summary` JSON par ROM — et `digest-z80` agrège les résumés en
`REPORT.md` : couverture, classes de la carte, murs et saturations, verdicts
des sections, mécanismes bloquants. Les chiffres ci-dessous, comme partout,
sont des **observations de l'outil** (machine concrète, RAM à zéro, registres
événementiels statiques) — pas des mesures de matériel.

Campagne du 2026-11-01, budgets 20 M pas par phase, 2 instances pour GG :

| Système | ROMs | connu moyen | connu médian | min–max | ≥ 50 % |
|---|---|---|---|---|---|
| SG-1000 | 68 | 77.3 % | 81.3 % | 11.8–100.0 % | 58 |
| Master System (top 10) | 10 | 39.2 % | 34.9 % | 14.8–74.4 % | 2 |
| Game Gear | 225 | 39.5 % | 35.4 % | 10.2–100.0 % | 56 |
| MSX1 | 2 | 35.0 % | 35.0 % | 31.8–38.3 % | 0 |

Meilleures cartes : *Cosmic Spacehead* (GG) 100.0 %, *C-J Elephant Fugitive*
(GG) 95.9 %, *The Battleship* (GG) 88.4 %, *Columns* (GG) 87.1 % ;
côté SMS, *Psycho Fox* 74.4 % et *Alex Kidd in Miracle World* 66.0 % (avec
rejeu de 5 films TAS : 1 714 trames jouées, 2 014 refusées par le budget).
Les sections verdictées `played` restent rares : la quasi-totalité des
sections touchées par une session ou un film porte aussi un marqueur
`required` (démarrage, IRQ, copies) ou `forced`, qui domine le verdict.

Le mécanisme bloquant dominant sur l'ensemble de la campagne est le cap de
fourches par site (jusqu'à 6.4 M fourches bouchées sur *Shinobi*), suivi du
refus de graines par cap (jusqu'à 3.5 M sur *Phantasy Star*) : la couverture
résiduelle est bornée par les budgets, jamais par une saturation silencieuse.
Le rapport complet par ROM est dans `output/batch-z80/<système>/REPORT.md`
(hors dépôt).

## Audit de parité avec l'explorateur GB

| Fonction GB | Équivalent z80 | Vérification |
|---|---|---|
| Graines : tables de pointeurs, banques, entrées | `--seed-cap/--seed-banks/--entry`, vues exactes vérifiées par `rom_index` | `test_sega_seeds` |
| Sections, liveness, éviction par contexte | `DpSegaSection`, masques appris, `contexts evicted` | `test_sega_sections` |
| Verdicts required/played/forced | boot/IRQ/copies > session > forcé | `test_sega_play`, `test_sega_tas` |
| File croissante, spool disque, `--resume` | `--queue-max`, `--spool`, `--resume`, union des passages | `test_sega_spool` |
| Arbre de choix persistant | `--tree` (nœuds, codes de clôture) | `test_sega_spool` |
| Cibles indirectes observées + cascade | enregistrement par site, phase dédiée, budgets partagés | `test_sega_indirect` |
| Cartes au jeu de classes GB + inférence | 12 classes, précédence GB, `maprender --z80` | `test_z80_static_data` |
| Sessions jouées | `--play-steps`, époques du catalogue | `test_sega_play` |
| TAS `.bk2` / log, prioritaire | `--tas`, une époque par frame, budget compté | `test_sega_tas` |
| Drain parallèle `--jobs` | 2 instances préfixées, fusion après join | `test_sega_jobs` |
| Campagne multi-ROMs | `scan_all.py scan-z80/digest-z80` | campagne ci-dessus |
| GUI temps réel, instantanés d'écran, `.sta` | **hors périmètre assumé** | — |

## 0.38.0

- `--frontier-cap-gb N` : plafond disque des lots ; au-delà, la perte est finale
  et comptée par raison (`frontier.final`).
- `frontier drain` ne réamorce plus la racine : seules les continuations
  sauvegardées tournent. Le dossier d'état est créé s'il manque.
- Un spool plein au flush reporte l'état dans la frontière au lieu de le jeter.
- JSON : `frontier.inbox_dropped` (inbox de sessions pleine).
- Sega : `fork_deferred`/`fork_final` (plafond de chemins, file pleine).
- Les anciens spools `DPSR` restent lus tels quels (pas de conversion nécessaire).

## 0.40.0

- Pool parallèle : si le spool est plein, le worker reporte l'état dans sa zone (fusionnée dans celle du chef à la jointure) au lieu de le perdre ; `queue_overflows` reste compté.
- `--spool-to-frontier` (avec `--resume --state-dir`) convertit un spool `DPSR` en lots `.dpf` de raison `paths`.
- Tests : `frontier_cli` (spool → conversion → `frontier stats` → `drain`), Sega « report en attente au mur ».
- Observations de l'outil, pas des mesures matériel.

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

## 0.156.0 (J9 — audio typé SMS/GG/SG)

Le rapport Sega ajoute « audio (music data…) » avec le nombre d'écritures PSG (`$7E/$7F`) et YM2413
(`$F0/$F1`) observées. La puce FM n'est pas émulée : c'est une observation d'accès, pas de la musique
décodée. Test `sega_streams`.

## 0.162.0 (archive RAM — événements SMC, SMS/GG/SG/MSX)

Compteur SMC sur la RAM Z80 des systèmes Sega et du MSX : une écriture dans un octet déjà exécuté
depuis la RAM est rapportée « self-modifying RAM code » (compte + premier pc). Reste à porter : MD.
Test `sega_streams`.

## 0.184.0 — SMS/GG/SG/MSX : source ROM dans l'archive `rtcode`

Le code exécuté hors ROM renseigne l'index ROM du premier octet quand la provenance Z80 (copie contrôlée par
valeur, `valid_origin`) le rattache à la ROM ; `-1` sinon. Les tests existants passent ; aucune fixture SMS/MSX
n’affirmait la valeur de la source en 0.184.0 ; le test `rtcode_sms_source` (0.184.1, fixture `fix_sms_ramsrc.sms`) épingle `c000 3e42 → ROM 512`.

## 0.193.0 : SMS/GG, écritures YM2413 typées (2026-11-04)

- Le rapport `deepeel z80 explore sms|gg` ajoute `YM2413 typed writes` : les écritures de données `$F1`
  sont classées selon le registre verrouillé par `$F0` (instrument utilisateur 00-07, rythme 0E,
  F-number 10-18, key/block 20-28, instrument/volume 30-38, autre).
- Observation de l'outil sur les chemins explorés (naturels et forcés comptés) ; la puce FM n'est
  toujours pas émulée. Fixture `fix_sms_ym2413`, test `sms_ym2413_typed`.

## 0.204.0 : S6 Sega/Z80, tables de flux inter-banques (2026-11-04)

Le rejeu de décodeurs de la famille Z80 (SMS/GG/SG-1000) lit aussi les tables
`(banque, ptr lo, ptr hi)` au pas de 3 : deux départs observés avec leur banque physique
localisent la table, chaque entrée est rejouée depuis l'instantané avec la banque écrite au
registre de slot ($FFFE/$FFFF) puis HL/DE/BC = pointeur. Le rejeu est aussi déclenché à la
sortie de la phase 0 quand la file est vidée (il ne l'était que sur une clôture à file vide).
Fixture : `test_sega_streams` (flux de la banque 3 jamais appelé, lu par la table).
Observation de l'outil, pas une mesure matérielle.

## 0.210.0 : J1 famille Z80, pool de checkpoints partagé (2026-11-04)

`--play-sessions N` découpe le budget `--play-steps` en N sessions ; `--play-pool P` (P ≤ 64) garde
un checkpoint à chaque frontière d'époque d'entrée (remplacement aléatoire quand le pool est
plein) et chaque session suivante repart d'un checkpoint tiré au hasard ; le catalogue d'entrées est
décalé d'une position par session. Rapport : « checkpoint pool: K kept, S sessions started from
one ». Test : `sms_play_pool`. Reste : GB, multi-thread. Observation de l'outil, pas une mesure
matérielle.

## 0.249.1 — J4 : Sega sur les helpers d'archive partagés

`sega_cell_add` et le tirage de `novelty_session` utilisent `dp_zdup`, `dp_cell_victim`, `dp_cell_yield` et
`dp_cell_score` (`src/explore/novelty.h`) comme NES, PCE et MD : plus aucune copie du score ni du remplacement. Sans
changement de comportement : 152 tests passent. Le format de la cellule Sega (état || image cartouche) reste propre
au cœur.

## J14 : banc GG/SMS — chargeur bk2 continu et films SMS complets (0.251.24/0.251.25, observations de l'outil)

Deux bugs du chargeur de films `.bk2` expliquaient les « attract modes » des relectures SMS. Premier coup : le
tokenizer LogKey coupait sur l'espace (« P1 Up » devenait deux colonnes) — corrigé en 0.251.24. Second coup, le vrai
pour Castle : les cellules d'une ligne (`|Reset Pause|P1×6|P2×6|`) sont des **groupes de colonnes continues**, pas des
contrôleurs redémarrant à zéro — l'index est continu sur la ligne (0.251.25). Le TAS Castle 3292M presse **B1 à la
trame 74** pour sauter l'écran copyright (le jeu teste les fronts B1/B2 à `$0CEE` : `ld a,($C01C) ; and $30`) ; lu
comme Left, le saut ne se produisait jamais et les 42 337 trames restaient en attract, écran identique au contrôle
sans entrée, dans m0boy comme dans GPGX.

Vérité de terrain : la vidéo officielle du TAS (archive.org, décalage +105 trames — carte d'intro TASVideos) montre
le même enchaînement copyright → B1 → menu PRACTICE/NORMAL → niveau 1 ; notre relecture suit trame par trame jusqu'au
spring (~trame 4000, même scène). Verdicts :

| Film | Cœurs | Resultat |
| --- | --- | --- |
| Alex Kidd 5136S (ROM (U) V1.0, MD5 du Header.txt) | m0boy / GPGX | film complet 35 432 trames, en jeu dès ~600, ramdiff moyen 60 (déphasage de position) |
| Castle 3292M (ROM (U) V1.1, MD5 exact) | m0boy / GPGX | film complet 42 337 trames, skip + menu + niveau 1 conformes à la vidéo ; `DP_GG_PAD_SHIFT=-1` : ramdiff moyen 54 (contre 1785), 48 % d'écrans identiques trame à trame |

Divergence ouverte : à partir de ~trame 4500 nos deux cœurs (ensemble — pas un écart m0boy/GPGX) dérivent du run
original (mort au spring puis reprise dans la section à trois portes, HUD figé, alors que le run original finit le
jeu). C'est un problème de synchronisation d'entrées à la trame près (lag frames BizHawk, phase de lecture du pad
dans la trame), pas une divergence de cœur ; les décalages entiers testés (-3..+1) donnent -1 comme meilleur.

**Correction (0.251.28)** : les ramdiff 60 (Alex Kidd) et 54 (Castle) ci-dessus ont été mesurés avec les masques
faux de l'extraction ad hoc (le second bug du chargeur, colonnes continues, s'y était répercuté) — toujours extraire
les masques avec `tools/mkmask` (le même chargeur `dp_sega_tas_load` que le banc). Avec les masques corrects, la
resynchronisation SMSHawk (BizHawk 0.251.27, dumper `tools/smshawk_dump`) est établie sur Castle : pressions aux
mêmes trames des deux côtés (73/139/286/…), m0boy **sans** `DP_GG_PAD_SHIFT` (GPGX garde son -1 propre), IRQ vblank
BizHawk traitée avant les pas CPU de la scanline (placement amont ; après les pas → divergence à f3533, intra-
scanline équivalent) : ramdiff m0boy↔SMSHawk 2,9 @1000 puis < 0,5 jusqu'à **f4029**. Là, un état objet ($C31F,
écrit par la routine $86c7-$86e0 avec un compteur $C325 reincrémente `AND $0F`) prend une valeur d'avance (2 contre
1) dès la trame de transition f3921 — tous les octets visibles au repos sont identiques : la divergence est
intratrame (une itération de plus du compteur d'objet chez m0boy dans cette trame), la dérive de phase sous-trame
déjà documentée en e3cb130, pas un décalage d'entrées. Replay complet 42 337 trames : les deux cœurs jouent le film
jusqu'au bout, ramdiff moyen 1785 (un seul point de rupture). Observations de l'outil.

**Chasse intratrame (outillage `DP_GG_TRACE_FRAMES`/`SMSSHAWK_WATCH=ALL`)** : sur la trame de transition, la même
écriture `$C31F` part du même pc ($86de, `ld (ix+$1f),a`) avec A=2 chez m0boy contre 1 chez hawk ; la chaîne est
`ld a,(ix+$0d)` → `cp $80` → `ret` → dispatch → `and $01` ($86dc) → `inc a` → stockage : m0boy arrive au `and $01`
avec **A=01**, hawk avec **A=00** — un bit produit par le dispatcheur d'objets entre les deux (une itération de
dispatch de plus chez m0boy dans cette trame). Les séquences d'écritures diffèrent aussi d'un facteur ~2 (hawk 415
écritures contre 221) : le travail de trame n'est pas le même dès cette trame, alors que l'état au repos est
identique octet pour octet — la divergence naît d'une lecture intratrame, pas d'un état. Observations de l'outil.

**Cause racine (0.251.30) : le RNG du jeu lit le registre R.** La trace registres pleine trame montre le chaîne :
après le `ret` ($86d7), le dispatcheur passe par une routine de hachage à $8166 — `ld hl,($C063)`, rotations,
**`ld a,r` (ED 5F)**, `xor l`, stockage $C063/$C064 — et le bit consommé par le `and $01`/`inc a`/`ld (ix+$1f),a`
vient de ce R. Or R compte les instructions exécutées : les boucles d'attente de m0boy et de BizHawk ne sortent pas
au même nombre d'itérations (1801 contre 1798 itérations du poll $BF à f3921 — BizHawk rend le drapeau vblank
visible en cours d'instruction, m0boy aux frontières d'instruction seulement), donc R diffère (offset 0-127,
erratique, mesuré trame par trame des deux côtés avec DP_GG_RTRACE / SMSSHAWK_REGTRACE) bien que la RAM soit
identique. Le premier `ld a,r` du jeu (transition de scène f3921) transforme cette dérive invisible en divergence
d'état permanente. Le comptage de R lui-même est correct des deux côtés (+2 par préfixe DD/FD/ED, rien pendant le
halt — la dérive de m0boy pendant le halt est retirée au passage). Refermer le desync exige une équivalence de
comptage d'instructions trame par trame, c'est-à-dire la visibilité du drapeau vblank au même T-state que BizHawk :
chantier de cyclicalité exacte, pas un bug d'état. Observations de l'outil.

**Référence corrigée et phase refermée (0.251.31).** Trois causes distinctes se cachaient derrière ce desync :

- *Le dumper SMSHawk jouait le film avec une trame de retard.* Le constructeur de `DummyFrontend` avance le cœur
  d'une trame (`FrameAdvanceTo(0)` exécute son `FrameAdvance` final sans condition) avant la boucle du dumper : toute
  la référence était décalée, et R avec elle — offset **constant de 14** à chaque `ld a,r` du jeu (f3427, f3674,
  f3922, f7403…), invisible tant que le jeu ne consomme que le bit 0. Le dumper compte désormais cette trame comme la
  trame 0 du film (`SMSSHAWK_PREFRAME=1` rétablit l'ancien décalage). Les références produites avant 0.251.31 sont à
  régénérer.
- *Phase de reset.* Le Z80A de BizHawk passe 3 T-states dans sa séquence de reset avant le premier M1 : chaque
  frontière d'instruction tombe 3 T plus tard face au VDP. `DP_GG_RESET_T=3` applique cette phase au DUT — patch de
  compatibilité TAS côté banc (phase de mise sous tension d'un émulateur, pas une mesure de matériel).
- *T-state de lecture du statut.* Un `IN A,($BF)` échantillonne le bus à son dernier T-state (11ᵉ) : le drapeau
  vblank levé pendant l'instruction est vu par cette lecture. Corrigé dans le runtime m0boy (`GG_STATUS_READ_T`, 10
  par défaut). La note 0.251.30 parlait de « k = 4 » : les essais d'alors tournaient sur une archive
  `libdeepeel_sms.a` périmée (la cible `dp_sms_runtime` n'était pas dans `ALL` — corrigé), et `IN A,(n)` fait bien
  11 T chez BizHawk (3 de fetch + 8 micro-pas), pas 8.

Mesure : comparer R au bord de trame ne vaut rien (BizHawk s'arrête en cours d'instruction, m0boy à une frontière) ;
`DP_GG_LDAR=1` / `SMSSHAWK_LDAR=1` tracent R à chaque `ld a,r` exécuté, là où le jeu le lit. Avec
`DP_GG_RESET_T=3` et la référence régénérée : les **17 premiers tirages** (jusqu'à f7657) sont identiques des deux
côtés, pc et R ; premier écart au tirage de **f7826** (R=$6E contre $71, 3 comptes), la RAM divergeant durablement à
partir de là (contre f4029 avant). Reste donc une dérive de 3 incréments de R entre f7657 et f7826, à chasser avec le
même outillage. Observations de l'outil.

Preuves du pad lui-même : ROM de test Xch3l (sms_padtest, assemblée WLA-DX hors dépôt) affiche `0F0F0F0F` (U D L R
B1 B2 pressés) à l'identique sur les deux cœurs avec un film synthétique all-buttons ; lecture du pad confirmée à
$DC/$DD (29 passes/trame dans la boucle d'attract de Castle). Diagnostic : l'INT vblank n'est jamais prise par ce jeu
(il scrute $BF, bit7 vu à 1 chaque trame), les line IRQ ne partent pas (reg10 hors écran) — conforme à ce que le code
du jeu attend, vérifié par DP_GG_PC_SAMPLE/PC_RANGE/TRACE_ADDR.

**Complément 0.251.32.** La conclusion précédente sur les IRQ était fausse : les traces instruction par instruction
montrent des IRQ de ligne et de trame pendant le jeu. SMSHawk déclenche son compteur de ligne en début de ligne ; son
CPU accepte aussi une IRQ de trame arrivant exactement à la frontière d'instruction après l'instruction suivante.
Le profil de rejeu SMS reproduit ces deux phases ainsi que les 3 T de reset, sans changer le runtime matériel m0boy.
Le rejeu change maintenant les boutons à la fin d'une trame VDP plutôt qu'après un nombre fixe d'instructions.

Avec le film Castle entier (42 337 trames), le rejeu deepeel achève 253 169 986 pas sans faute ni trame refusée.
Les 38 lectures de `R` observées coïncident avec SMSHawk ; hors les 256 derniers octets de pile, la RAM du rejeu
correspond exactement à celle du banc m0boy à chaque fin de trame. En comparaison avec SMSHawk, 639 fins de trame
présentent une ou deux différences hors pile (maximum deux), compatibles avec les phases d'arrêt différentes ; ces
chaque octet concerné redevient identique à la trame suivante. Par exemple, à f42 `$C02B` vaut `$30` côté deepeel
et `$C3` côté SMSHawk : les deux exécutent les mêmes écritures, mais `$30` tombe en f43 côté SMSHawk. Ces écarts
de bord de trame ne démontrent pas une égalité cycle par cycle ni une égalité de rendu vidéo.
Le dump SMSHawk utilisait auparavant un fichier de 8 000 masques : au-delà les boutons étaient silencieusement
relâchés. Le dumper refuse désormais un fichier plus court que le nombre de trames demandé et refuse une première
trame non nulle qu'il ne peut pas fournir au constructeur de son frontend. Observations de l'outil, ROM hors dépôt.

**Complément 0.251.33 — version du cœur et parcours complet.** La comparaison précédente utilisait le SMSHawk
actuel : les deux exécutions restaient synchrones mais Mickey restait dans le hall, alors que le film publié termine
le jeu. Son en-tête indique SMSHawk de BizHawk 1.11.4. En reconstruisant ce cœur depuis le tag local et en lui
fournissant les 42 337 entrées, on observe le niveau à f8000 et le château final à la dernière trame.

Le Z80 historique ne compte pas l'acquittement d'une interruption dans `R`, compte trois rafraîchissements pour
les instructions indexées à double préfixe et facture 16 T à `ADD A,(IX/IY+d)`. Son moteur traite une interruption
signalée en début de ligne après l'instruction suivante. Ces particularités de compatibilité appartiennent au rejeu
deepeel ; elles ne modifient pas le cœur matériel m0boy. Les profils partagent le déclenchement de ligne et activent
leurs autres correctifs selon la version : l'en-tête SMSHawk 1.11.4 sélectionne le profil historique ; les autres
en-têtes et les journaux sans en-tête gardent le profil actuel par défaut. Ce choix est commun au rejeu et au banc.
Dans cet essai, la RAM hors les 256 derniers octets de pile est identique à chaque fin de trame avec le SMSHawk
historique ; le rejeu de l'explorateur et le banc sont identiques sur toute la RAM. L'explorateur exécute
252 093 239 pas de film sans faute ni trame refusée. Ces observations ne démontrent pas une équivalence générale
pour les autres jeux ou toutes les versions de SMSHawk. Une comparaison des empreintes vidéo signale 784 trames
différentes sur 42 337 ; à f1739, par exemple, 13 pixels diffèrent. L'image finale a la même empreinte. Les écarts
de rendu restent à analyser et les empreintes ne sont pas une preuve d'égalité pixel par pixel.

Pour observer simultanément m0boy et les deux SMSHawk, exécuter
`tools/gg_watch_smshawks.sh ROM film.bk2 42337`. Le script construit le cœur historique dans `build/` à partir du
tag `1.11.4` du dépôt BizHawk voisin ; les images transitent par des tubes temporaires. Les FPS affichés mesurent
les trames effectivement présentées dans cette comparaison synchronisée, qui est limitée par le plus lent des cœurs
et par la cadence de la fenêtre.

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

## 0.312.0 — films Meka `.mmv` (Sega)

`src/platform/sega/tas.c` lit les `.mmv` de Meka (nus ou dans un zip, comme `1344M.bk2` qui n'est pas un bk2) :
magie `MMV\0`, nombre d'images à l'offset 0x08, taille d'en-tête à 0x18, MD5 de la ROM à 0xE4, puis un u16 par image dont
l'octet bas est la manette 1 dans le même plan de bits que le masque Sega. Le film Castle `1344M` est enregistré sur la
V1.0 (MD5 e9b4b92b…) : l'outil signale « different ROM » et rejoue malgré tout sur la V1.1. Observation de l'outil,
format déduit de l'en-tête (cohérence nombre d'images × 2 + en-tête = taille du fichier), non vérifié contre Meka.

## 0.314.0 — producteur DSY1 côté Sega

`DP_SEGA_TAS_DSY=fichier` écrit, à chaque image rejouée d'un film Sega (worker 0), les blocs `wram` et `regs`
(BC DE HL AF, jeu alterné, IX IY SP PC, I R IM IFF1 IFF2). Contrôle de déterminisme : deux rejeux du film Castle
comparés par `deepeel desync` sont identiques sur 32 662 images (observation de l'outil). Le dumper BizHawk
générique reste à écrire pour comparer avec SMSHawk/GBHawk dans ce format.

## 0.301.1 — noyau Sega : tous les workers GG

`sega_core_pick` ne fournissait que gg2 (worker 1). Les copies gg3..gg16
(préfixes de symboles) sont maintenant utilisées par le noyau
(`dp_sega_backend_gg_worker`). Observation de l'outil : Aerial Assault,
natural 228 octets pour 1, 2, 4, 8 et 15 jobs ; fixture `fix_sega_mapper`
identique (natural 16, forced 8) de 1 à 16 jobs. La réserve de l'ancien
commentaire (« gg3..gg16 résolvent la fixture autrement ») ne se reproduit plus.
SG-1000 et MSX restent limités à 2 instances.

## 0.303.3 — parité Sega mesurée (Action Fighter UE)

Observation de l'outil, 8 workers : noyau `--core`, 100 M de pas (20 s) → naturel 9524 octets ; ancien moteur,
342 M de pas → 8187. Comparaison octet par octet des fichiers `--cov` (flags = 1) : 8174 octets communs, 13 seulement
couverts par l'ancien, 1350 seulement par le noyau. Sur cette ROM le noyau couvre donc un sur-ensemble quasi
complet de l'ancien (l'écart 6002 / 8187 de 0.302.2 est comblé par les sessions et la résolution concolique).
Une seule ROM : la parité des autres ROMs Sega reste à mesurer.

## C3 option B : la fermeture Sega dans le noyau (0.354.0)

Sur Sega/MSX/SG, le noyau (`--core`) fait désormais tourner la fermeture de provenance de la plateforme
(`src/platform/sega/closure.c`) : chaque worker nourrit sa propre fermeture avant chaque instruction (hook
`before_step`, invalidation quand la signature de mapping ou un chargement d'état change), et un nouveau hook
`finish` de `DpPlatformHooks` replie les octets statiques dans le résultat (`DP_CORE_STATIC`, jamais par-dessus du
naturel/forcé). `DEEPEEL_NO_SEGA_CLOSURE=1` ou `--no-closure` le désactive.
Observation de l'outil (Addams Family GG, `--max-total 20000000`) : static-only 7139 → 7182, forcés 1789 → 3663.
Correctif lié : `load` du backend GG préserve `rom`/`cart_ram` (un état de frontière sauvé par un autre processus
portait ses pointeurs ; plantage de `--resume --jobs>1` mis au jour par ce hook). Test : `core_sega_closure_hook`.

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
- **Rampes retirées du profil m0boy** (pont Python d'alors, retiré en 0.615.0 ;
  l'émetteur de m0boy les écarte lui-même) : avec l'image ROM, le pont retirait du
  profil m0boy les têtes d'instruction situées dans ces mêmes rampes
  (couvertures produites avant 0.396.0). Sur Ristar GG, 24 150 instructions
  sont retirées, et les entrées de dispatch du code généré passent de
  59 899 à 39 014.

## Ancien moteur Sega (retiré en 0.371.0) : description conservée

Cette partie décrit un code qui n'existe plus ; elle garde les mesures et les choix d'alors.

### État de cette première intégration

Le moteur CPU vient de `M0BOY_DIR/targets/sg1000/runtime/z80.c`, sans copie
locale de l'interpréteur. Les machines SG-1000 et SMS/Game Gear viennent
également de m0boy (VDP, PSG, mapper, événements vidéo). Les bibliothèques
SG et GG ont des espaces de symboles séparés ; leur instance est unique et
l'exploration est **séquentielle**. Elles ne partagent aucun état avec les
instances GB utilisées par GLM.

Le support fournit un décodeur/désassembleur Z80, un registre des ports et
une première exploration concrète à fourches, avec rapports texte et carte,
suivi d'origine des octets, enregistrements de copie ROM→RAM/VDP, graines de
tables de pointeurs, de banques et d'entrées supplémentaires, sections
exécutées avec éviction par contexte et verdicts de nécessité, puis cibles
`jp (hl)` observées et re-semées par un passage dédié.
Il **atteint la parité fonctionnelle avec l'explorateur GB hors GUI** :
l'audit du 2026-11-01 fixe l'état des lieux — graines (pointeurs, banques,
entrées), sections avec éviction par contexte et verdicts
required/played/forced, file croissante avec spool disque, `--resume` et
arbre de choix, cibles indirectes re-semées en cascade, cartes au jeu de
classes GB avec inférence, sessions jouées, rejeu TAS `.bk2`, égouttage
parallèle `--jobs`, et campagne chiffrée par `tools/scan_all.py
scan-z80/digest-z80`. Hors périmètre, assumé : la GUI temps réel (les
rapports et la fenêtre restent GB), les instantanés d'écran des
sessions/TAS (preuves d'état seulement), et les instantanés `.sta` des
passages z80.
Les compteurs de saturation indiquent précisément les limites de recherche.
Des sondes de manette bornées complètent ce passage dans une phase dédiée,
avec leur budget propre et restauration intégrale de l'état matériel.

Les parts `apport` sont calculées sur les octets prouvés : les octets inférés
sont crédités à `statique+infere`, afin que les parts affichées correspondent
à la couverture finale de la carte. Les méthodes à 0,0 % sont omises.
Par défaut (SMS/GG), chaque worker reçoit le budget complet de chaque phase
(20 M pas) : plus de workers signifie plus de travail, jamais moins.
Quand `--max-total`, `--input-total`, `--indirect-total` ou `--max-paths`
sont donnés explicitement, la valeur devient un plafond global réparti entre
les N workers. Défauts SMS/GG orientés couverture : `--jobs` = tous les
cœurs, `--seed-banks` actif, `--queue-max 65536`, `--mem-cap-mb` = moitié de
la RAM physique.

`known_pct` (résumé) et `known` (carte texte) excluent le code forcé :
il est spéculatif (côté non pris d'un conditionnel) et compté à part
(`speculative_pct`, « speculative forced code »). Un chemin forcé qui
exécute de la RAM qu'aucune copie ROM n'a alimentée est fermé après cette
instruction, compté dans « forced RAM cuts » : il exécute des octets
indéterminés, pas du code de la ROM.

```sh
build/deepeel regs sg                 # alias sg1000 accepté
build/deepeel regs sms
build/deepeel regs gg
build/deepeel z80 dis jeu.sms 0100 24 # offset physique hexadécimal
build/deepeel z80 explore sms jeu.sms --text rapport.txt --map carte.map
build/deepeel z80 explore gg jeu.gg --max-total 50000000 --queue 256
build/deepeel z80 explore sg jeu.sg --no-vector-seeds
build/deepeel z80 explore sms jeu.sms --max-total 20000000 --input-total 20000000
build/deepeel z80 explore gg jeu.gg --input-forks 128 # davantage de combinaisons
build/deepeel z80 explore gg jeu.gg --input-total 0   # passage initial seul
build/deepeel z80 explore sms jeu.sms --seed-banks    # chaque banque à sa fenêtre
build/deepeel z80 explore sms jeu.sms --entry 3:8005  # graine explicite
build/deepeel z80 explore sms jeu.sms --spool deb.bin # les débordements survivent
build/deepeel z80 explore sms jeu.sms --resume deb.bin # reprendre exactement
build/deepeel z80 explore sms jeu.sms --tree arbre.bin # arbre de choix
build/deepeel z80 explore gg jeu.gg --indirect-total 0 # sans passage indirect
build/deepeel z80 explore sms jeu.sms --play-steps 200000 # session jouée
build/deepeel z80 explore sms jeu.sms --tas film.bk2     # rejeu TAS prioritaire
```

La commande Z80 est explicite : une image Sega ne passe jamais par le
chargeur d'en-tête GB. Les images SMS/GG ayant un en-tête de copieur de
512 octets (taille modulo 16 Kio = 512) sont débarrassées de cet en-tête.
Les lectures machine disposent d'une fin de banque remplie de FF ; cette
extension ne compte pas dans la taille de ROM à expliquer. Limites de
chargement : 48 Kio en SG-1000 sans mapper, 4 Mio en SMS/GG.



### Exploration et rapports

Le reset est exécuté naturellement. Les entrées RST et `$66` non entièrement
en padding sont ajoutées comme sondes forcées, désactivables par
`--no-vector-seeds`. Leur contexte initial est celui du reset, pas un état
prouvé à l'entrée d'un handler. Chaque branche conditionnelle propose
l'autre issue ; à une interruption acceptable, une fourche retarde sa prise
d'un pas. Les snapshots gardent la machine complète et la RAM cartouche.

### Graines de pointeurs, banques et entrées

Le passage des graines reprend la méthode GB (`dp_seed_gb`) sur les vues de
banques z80. Un mot ROM pointant dans l'espace cartouche (hors `<$0008`,
au-delà de la fenêtre cartouche du système) sème sa cible ; un mot encadré
par deux autres mots de fenêtre commutable est une **entrée de dispatch** :
la vraie banque est inconnue, donc chaque vue de banque commutable de la
cible est semée. Un mot isolé ne sème que la vue de démarrage. Les cibles
en padding (8 octets identiques `$00`/`$FF`, ou au-delà de la ROM) sont
écartées, la dédup se fait par octet physique
(`bank * $4000 + (addr & $3FFF)`). Contrairement à GB/NES/PCE, ce moteur
n'a pas de déduplication exacte d'états complets : deux chemins d'états
différents menant au même PC restent deux chemins ; l'éviction par contexte
est le garde commun.

Les vues s'appliquent par écritures brutes des latches mapper — sans
observation par l'instrumentation ni entrée dans la chronologie de banques,
comme les graines GB — puis chaque vue est **vérifiée par `rom_index`**
avant d'entrer dans la file : une vue impossible (fenêtre non commutable,
banque masquée par le mapper) est refusée et comptée. Sur MSX, une cible
au-dessus de `$7FFF` implique que le jeu y a sélectionné la cartouche par
le PPI `$A8` : la vue de semis applique aussi ce slot, sur le profil de
slot primaire fixe actuel. Les graines entrent **sous** la frontière en
attente : reset et vecteurs s'exécutent d'abord, les fourches de branche
gardent la priorité DFS, et les graines restantes ferment en travail en
attente compté. `--seed-banks` sème en plus chaque fenêtre commutable
entrée à sa base dans chaque banque ; `--entry bank:addr` (répétable,
32 max) seme une vue physique explicite — la vue doit montrer exactement
`bank:addr` sinon refus compté ; `--seed-cap N` (défaut 1 024, max 65 536,
0 coupe le scan) borne le scan de pointeurs ; `--no-pointer-scan` le
désactive. Le rapport compte les spécifications par sorte, les admissions,
les cibles padding écartées, les refus (vue, file, cap) et les graines
restantes.

### Sections, éviction par contexte et verdicts

Comme l'explorateur GB, le moteur regroupe les octets exécutés en
**sections** : une course contiguë d'octets physiques dans une même banque
de 16 Kio, prolongée tant que l'exécution reste séquentielle. Chaque accès
d'une instruction (lecture RAM/ROM, port IN, copie) est attribué à la
section de son pc ; c'est là que vivent les statistiques de nécessité.

À l'entrée de chaque chemin, le **contexte entrant** de la section visée est
projeté en hachage : registres (sauf R et les cycles), entrées tenues, vues
mapper, pages WRAM/cartouche et ports que la section a effectivement lus
(liveness apprise par section ; un masque qui grandit réarme l'ensemble des
contextes vus). Un contexte déjà admis ferme le chemin sans l'exécuter —
éviction comptée dans `contexts evicted`, désactivable par
`--no-context-evict`. Les valeurs lues sur les ports IN ne sont pas
hachées : lire un port arbitraire peut toucher un périphérique ; l'ensemble
des ports lus sépare tout de même les sections. Les fourches d'entrées ne
sont jamais évincées par erreur : l'état des manettes fait partie du
contexte, comme l'octet P1 côté GB.

En fin de course, chaque section reçoit un verdict de nécessité :
**required** si elle porte des hits de boot (chemin du reset), un handler
d'interruption acceptée ou des copies ; **played** restera hors d'atteinte
tant qu'il n'y a pas de sessions ; les autres sont **forced** — atteintes
uniquement par des sondes, donc une couverture spéculative. Le rapport
liste les sections (256 max) avec leurs compteurs et verdicts.

Valeurs par défaut et gardes indépendants :

| Option | Défaut | Compteur de saturation |
|---|---:|---|
| `--max-total` | 20 000 000 pas pour la phase initiale | `base ... pending`, chemin courant coupé compris |
| `--input-total` | 20 000 000 pas supplémentaires pour les sondes (0 coupe) | `inputs ... pending` |
| `--max-steps` | 2 000 000 pas/chemin | `steps` |
| `--max-paths` | 4 096 états créés par phase | `paths`, `input frontier cuts: paths` |
| `--queue` | 128 états par file, maximum 4 096 | `queue`, `input frontier cuts: queue` |
| `--loop-cap` | 262 144 visites d'un PC/chemin | `loop` |
| `--fork-cap` | 2 fourches/site et phase ; SMS/GG : 4 (0 les coupe) | `fork` |
| `--stagnation` | 32 768 pas sans nouvelle évidence dans une sonde forcée (0 désactive) | `forced stagnation cuts` |
| `--copy-cap` | 4 096 descripteurs de copie, maximum 65 536 (0 coupe le journal) | `bytes not recorded` |
| `--input-forks` | 8 masques par site/surface, maximum 128 (0 coupe) | `site-cap cuts` |
| `--input-sites` | 4 096 couples PC physique/surface, maximum 65 536 | `site drops` |
| `--seed-cap` | 1 024 graines de pointeurs, maximum 65 536 (0 coupe le scan) | `seeds: ... cap`, `pending` |
| `--seed-banks` | coupé par défaut ; SMS/GG : actif — chaque fenêtre × banque à sa base | `seeds: bank sweep` |
| `--entry` | aucune entrée supplémentaire (32 max, `bank:addr`) | `seeds: entries`, `refused view` |
| `--no-context-evict` | éviction activée par défaut | `contexts evicted`, `grew`, `full` |
| `--queue-max` | 4 096 places ; SMS/GG : 65 536 — la file croît de `--queue` vers ce plafond | `queue growths`, `queue` |
| `--spool FILE` | coupé : les états en excès survivent dans le fichier | `spool writes/reads/flushed/refused` |
| `--resume FILE` | coupé : relit les enregistrements du fichier avant tout | `spool reads` |
| `--tree FILE` | coupé : écrit l'arbre de choix binaire | `tree nodes` |
| `--indirect-total` | 20 000 000 pas pour le passage des cibles indirectes (0 coupe) | `indirect jumps: pending`, `refused budget` |
| `--play-steps` | SMS/GG : 1 000 000 pas; autres profils : 0 | `play session: steps/epochs` |
| `--attract-frames` | 216 000 images sans entrée au plus (1 h à 60 Hz) ; `--attract-min` 36 000 (10 min de jeu) avant tout arrêt par stagnation ; `--attract-stall` 3 600 | `attract mode: frames` |
| `--tas FILE` | coupé : rejeu prioritaire d'un film (.bk2 ou log texte) | `tas replay: frames/steps/refused` |
| `--tas-total` | 2 000 000 pas pour les explorations complémentaires | `tas replay: burst steps` |
| `--tas-frame-steps` | plafond de 20 000 instructions par trame du film | `tas replay: steps` |
| `--jobs` | 1 cœur : 2 au plus (instances préfixées) | `drain: jobs capped` |

Le passage d'attract SMS/GG démarre en premier, depuis une mise sous tension
propre. Il réinitialise la garde anti-boucle à chaque image, comme le rejeu
TAS et les bouffées aléatoires, afin que cette garde ne coupe pas le passage
avant le budget demandé de 6 000 images.

Les deux budgets de pas sont **additionnels** : par défaut, au plus 40 M
pas, pas 20 M. Le rapport affiche séparément les pas, chemins, octets
connus et frontières coupées de chaque phase. Les sondes sont collectées
dans une file distincte pendant le passage initial, sans consommer ses
places ni son plafond de chemins. Après ce passage, la phase d'entrées
alterne ses graines et les descendants de branche/IRQ. Elle réarme les
plafonds de fourches de branche/IRQ, mais conserve les cartes et les
plafonds de sondes d'entrée. La couverture initiale n'est donc pas sacrifiée
aux nouvelles entrées. `--input-forks 0` ou `--input-total 0` rétablit le
passage initial seul.

### Session jouée

`--play-steps N` ouvre l'exploration par une **session jouée** : la machine
tourne depuis le reset, les mains lâchées pour la première époque puis les
huit masques du catalogue (bouton 1, touche système, bouton 2, directions)
tenus à tour de rôle, chaque époque durant N/9 pas. Tout est journalisé
comme preuve naturelle — exécution, lectures de données, ports, copies,
chronologie de banques — sans aucune fourche : une session est un passage
concret. La touche système du pad 1 est Start sur GG et **Pause sur
SG/SMS** — lever Pause déclenche la NMI `$66`, ce qui couvre les handlers
inatteignables sans console. À la fin, la machine revient à l'état de reset
exact : les phases d'exploration démarrent propres. Chaque section touchée
compte ses hits de session (`played` dans la table des sections) et le
verdict suit GB : **required** (boot, IRQ acceptée, copies) d'abord, puis
**played** quand la section n'a été couverte que naturellement par une
session, sinon **forced** — un code atteint à la fois par un joueur et par
une sonde forcée reste required.

### Rejeu TAS
`--tas FICHIER` ouvre l'exploration par le **rejeu d'un film TAS** — un
`.bk2` BizHawk (zip, parfois imbriqué, avec son `Input Log.txt`), un film
Meka `.mmv` (ou un `.mmv` dans un zip), ou un
journal d'entrées brut (lignes commençant par `|`, par exemple extrait
d'un `.bk2`). Comme la session jouée, mais en phase **prioritaire** et
avec **une époque par frame** : chaque frame du film tient ses touches
pendant une trame de 59 736 T-states, bornée par `--tas-frame-steps` (20 000 pas par défaut).
Une trame qui atteint ce plafond sans finir interrompt le rejeu ; elle et les trames restantes sont
comptées comme refusées (`tas replay: frames refused`). Le budget `--tas-total` borne les explorations
complémentaires, pas la longueur du film. Les noms de
touches BizHawk des trois consoles se projettent sur le layout sega —
Up/Down/Left/Right, B et C (SMS/GG) ou Button1/2, Start sur GG, Pause
(SMS/SG) et Return (MSX) pour la touche système, Reset SMS sur le pad 2 ;
sans `LogKey:`, l'ordre positionnel droite, gauche, haut, bas, B, C,
système, Reset s'applique. La couverture est la même preuve naturelle que
la session (verdict `played`), et la machine revient à l'état de reset
exact avant les phases d'exploration. À l'image des sessions GB, le rejeu
ne produit pas d'instantanés d'écran — preuves d'état seulement.

Le rejeu SMS utilise le profil temporel SMSHawk : phase initiale de 3 T, interruption
de ligne au début de la ligne et échantillonnage de l'IRQ de trame à la
frontière CPU. Ce profil de compatibilité reste propre au rejeu ; il ne
modifie pas le modèle matériel par défaut de m0boy. Pour comparer les états,
`DP_SEGA_TAS_RAM_DUMP=chemin` écrit la RAM de travail à chaque trame achevée.

#### Le Master System derrière le même banc (0.250.6)
`DP_SEGA_SYS=sms tools/gg_compare_reference.sh ROM film.log trames` : le
même cœur Genesis Plus GX, le profil SMS du même runtime (l'horloge VDP et
les 8 Kio de RAM sont ceux de la machine). Premier résultat (Hello World
Test 1 PD, film texte 300 trames sans touches) : la référence **remplit la
RAM de `$F0` à la trame 1** (le BIOS SMS que GPGX exécute, le m0boy boote
sans — 7839 octets à la trame 1), puis la divergence retombe à ~10 octets
(`$1F9D` zone pile) à la trame 300 — même famille que la pile de boot GG ;
à comparer sur un jeu qui nettoie sa RAM lui-même.

#### Jeux aléatoires depuis le film (J3)
`--tas-rng-per N` (0 : off) garde un instantané toutes les N images du film
(défaut 600, soit 10 secondes à 60 Hz). Chaque instantané lance ensuite
`--tas-rng-bursts` parties (défaut 10). Chaque partie tient au moins
`--tas-rng-frames` images (défaut 2000) et continue jusqu'à 2000 images sans
nouvelle découverte. Les touches aléatoires uniformes sont redessinées toutes
les 15 images; la touche système est tirée à 1/8. Ces valeurs sont communes
aux plateformes de session GB et Z80 et peuvent être remplacées par les options
de chaque plateforme. Les compteurs `tas bursts` indiquent les parties
lancées et leurs pas. Avec le budget TAS par défaut, les parties ne sont pas
tronquées par `--tas-total`.

### Égouttage parallèle (--jobs)

`--jobs N` répartit les graines de haut niveau (tables de pointeurs,
balayage de banques, entrées, vecteurs) en round-robin sur N ouvriers ;
chaque ouvrier tourne dans sa **propre instance du runtime**, compilée une
seconde fois et dont tous les globales sont renommés par `objcopy
--redefine-syms` (la généralisation de la technique MSX) — chaque profil a
son clone : SMS/GG montent à 16 instances, SG et MSX à 2. Les ouvriers ne partagent **aucun état
mutable** pendant la course : un résultat `DpSegaResults` privé chacun, la
fusion se fait après la join — preuves par octet en OU, sections
concaténées (l'ouvrier 0 garde l'attribution d'un octet, les conflits sont
comptés), journaux bornés concaténés (l'excès abonde les mêmes compteurs de
débordement), compteurs sommés, verdicts recalculés sur l'ensemble fondu.
L'ouvrier 0 reste seul à tenir la session jouée, le rejeu TAS, le chemin de
reset et les fichiers spool/arbre ; ses compteurs de graines **engendrées**
sont sommés tels quels (chaque ouvrier engendre la même liste, donc le
double des graines d'un cœur unique — les admissions, elles, restent
disjointes). Au-delà du plafond du profil (16 pour SMS/GG, 2 pour SG et
MSX), l'excès est compté (`jobs capped`, jamais silencieux). La remarque
historique « MSX n'a pas de clone » est obsolète : le clone MSX existe
(`dp_msx_backend2`), `test_sega_jobs` le vérifie. Les numéros de chemins des enregistrements sont par ouvrier — le
rapport le rappelle sur la ligne `drain:`.

### Cibles indirectes observées et passage dédié
Un `jp (hl)`, `jp (ix)` ou `jp (iy)` réellement exécuté enregistre le site
et ses cibles distinctes (8 par site, au-delà l'excès est compté). La
fermeture statique prouve beaucoup de ces sauts par ses constantes de
registres ; ceux qu'elle ne prouve pas reçoivent un **passage dédié**
(troisième phase, budget propre `--indirect-total`) : chaque cible observée
sans aucune évidence d'exécution — typiquement parce que le mur de pas a
coupé le chemin juste après le saut — est semée comme vue physique exacte,
vérifiée par `rom_index`, et le passage réarme les plafonds de fourches
comme la phase d'entrées. Les graines restantes ferment en travail en
attente compté (`indirect jumps: pending`), les refus de budget aussi.
La fermeture statique tourne ensuite sur l'ensemble des octets atteints :
c'est le pas de cascade.

### Cartes au niveau GB

La carte `.map` passe au jeu de classes GB — mêmes noms, même précédence —
et `maprender --z80` la rend sans conversion supplémentaire. Les classes
observées (code natural/forced/static, données copied/read/static) gardent
leurs preuves dynamiques ; deux classes statiques s'y ajoutent, produites
par un scan sans machine consigné dans un tableau séparé (`--evidence`
continue de n'exposer que les bits observés, plus `40` table et `80`
padding) : **table** — un mot de fenêtre commutable encadré de deux autres
mots de fenêtre, la même heuristique que le scan de graines — et
**padding** — une course d'au moins 8 octets identiques `$00`/`$FF`. Les
classes **inferred-data**, **inferred-code** et **inferred-padding**
complètent la carte par inférence sur les courses inconnues de chaque
banque de 16 Kio : remplissage pur d'au moins 4 octets, code encadré de
code (3 octets au plus), données encadrées de données (1 024 au plus) —
toujours étiquetées comme déduites, jamais observées. La précédence est
celle de GB : le code (natural > forced > static) bat les données
(copied > static > read), qui battent le scan statique. Le rapport liste
les classes présentes avec leurs effectifs, le total inféré et l'agrégat
code/données dérivé de la carte. Les sondes d'entrées restent bornées à leur phase
dédiée : le passage indirect n'ouvre jamais de seconde frontière d'entrées.

### File croissante, spool disque, reprise et arbre de choix

La frontière n'est plus une file fixe : elle démarre à `--queue` places et
**croît par doublement** jusqu'à `--queue-max` (croissances comptées dans
`queue growths`). Quand même la croissance ne suffit plus, un état en excès
n'est plus perdu : il est écrit dans le fichier `--spool` (image machine
complète, RAM cartouche, origines de provenance, drapeaux de fourche) et
**ré-alimenté dès que la frontière redescend** — un passage avec un spool
couvre autant que le même passage sans spool, seul l'ordre change. Le
curseur d'écriture et le curseur de lecture sont séparés : les écritures se
font toujours en fin de fichier, jamais à l'endroit d'une lecture.

`--resume FILE` rouvre ce fichier en lecture avant l'exploration et rejoue
les enregistrements restants — un passage interrompu par un mur de budget
reprend exactement là où il s'était arrêté, l'union des deux passages
couvrant ce qu'un passage sans contrainte aurait couvert. Les refus (cap
`--spool-cap-mb` atteint) sont comptés dans `spool refusals`, jamais
silencieux.

Chaque chemin mis en file est un nœud d'**arbre de choix** : parent (le
chemin qui a créé la fourche), site physique et pc d'entrée, sorte (reset,
vecteur, graine de pointeur/banque/entrée, fourche de branche, fourche IRQ,
sonde d'entrée) et issue close quand le sort du chemin est connu (`done`,
`spooled`, `evicted`, `deferred`). `--tree FILE` écrit ces nœuds en binaire ;
l'éviction même-contexte ferme le nœud sans exécuter le chemin, et rend donc
la couverture sensible à l'ordre des chemins (le masque de liveness d'une
section grandit pendant la course) — ce n'est pas un contrat d'ordre.

Les pas comprennent instructions, services d'IRQ et cycles HALT. Le compteur
de boucles porte sur les visites PC cumulées dans un chemin : c'est un garde,
pas une preuve de boucle infinie. Le défaut laisse passer les boucles de
délai 16 bits du boot. Les sites ROM utilisent les index physiques ; les
sites hors ROM ont une table CPU séparée. Une file pleine peut refuser une
fourche : les refus sont comptés et peuvent réduire la couverture. Le DFS
actuel peut consacrer beaucoup de budget à quelques chemins ; une meilleure
politique de frontière et la dédup restent nécessaires.

Le chemin concret du reset conserve son budget entier même sans découverte :
il peut traverser un délai de boot légitime. Une sonde forcée devenue
improductive est arrêtée après le seuil de stagnation. Les premières
exécutions, lectures ROM, preuves de copie et nouveaux sens d'accès aux
ports réinitialisent ce compteur. Il s'agit d'un garde déclaré, pas d'une
preuve qu'aucune découverte future n'était possible.

### Sondes des entrées

Une instruction `IN`, y compris INI/IND/INIR/INDR et les préfixes ignorés,
peut proposer un autre état matériel **avant son exécution**. Le CPU lit
ensuite cet état normalement : on ne substitue pas une valeur dans A ni
un résultat de drapeaux déjà calculé. Le port 16 bits est celui de
l'instruction (A ou BC fournit l'octet haut) ; la console décode ses miroirs
dans l'octet bas. Un même site `IN (C)` peut sonder des surfaces différentes
(pad, Start…), chacune avec son propre ensemble de masques.

Les huit propositions initiales sont : relâchement, bouton 1, touche système,
bouton 2, haut, bas, gauche, droite. La touche système est Start sur GG,
Pause sur le pad 1 SG/SMS, Pause sur le pad 2 SG et Reset sur le pad 2 SMS.
Les limites supérieures énumèrent jusqu'aux 128 combinaisons des six
boutons d'un pad et de cette touche. Les bits Up/Down du pad 2 partagés par
le port `$DC` ont également leurs quatre états proposés indépendamment.
Cela ne prétend pas épuiser les combinaisons simultanées de deux pads et
toutes les séquences possibles de frames.

Start GG est lu au port `$00`, sans NMI. Pause SG/SMS produit un front NMI
à la pression, pas à chaque lecture tant qu'il reste tenu. Une sonde Pause
est aussi possible pendant HALT : la copie porte alors le PC de reprise
après HALT et le handler peut effectivement réveiller la machine. Le parent
est restauré par snapshot complet ; relâcher Pause ne suffirait pas à
retirer le NMI déjà en attente ou à restaurer le prochain événement.

Chaque masque changé est proposé au plus une fois par site/surface. Il
reste tenu jusqu'à une autre sonde ; les relâchements font partie des
propositions. Toutes ces branches restent marquées forcées. Une file pleine
ou un plafond de chemins refuse explicitement une sonde. Dans une boucle
de polling, les tentatives bloquées attendent qu'une place de cette file
soit consommée, au lieu de recopier des snapshots pour chaque lecture ;
`deferred retry skips` compte ces tentatives évitées. Le journal conserve
1 024 propositions acceptées (parent, pas global, PC, port ou HALT, pads,
Start/Pause/Reset) et compte son débordement. Ce ne sont pas encore des
sessions jouées ou des séquences TAS.

Le rapport distingue code naturel, code forcé et données. Une donnée
prouvée copiée sans transformation est conservée comme donnée face à une
exécution seulement forcée ; le code naturel reste prioritaire.

### Origine des octets et copies

Chaque registre octet et chaque cellule de RAM suivie peut porter un index
ROM physique d'origine. Une origine inconnue est distincte de l'index ROM 0.
Les transferts purs conservent cet index : `LD`, mots de 16 bits, moitiés
d'IX/IY, registres alternatifs, échanges, pile, `LD I,A`/`LD A,I`, copies
de bloc et sorties ports. Les constantes immédiates ont pour origine leur
octet opérande dans la ROM ; les compter comme copiées ne transforme pas
ces octets de code naturel en données.

Les opérations arithmétiques ou de bits invalident l'origine, **même si la
valeur reste identique** (`XOR 0`, `AND $FF`, bit déjà positionné…). Les
drapeaux modifiés, le compteur R rafraîchi et les entrées IO non suivies ne
conservent pas une origine fictive. Les substitutions d'une fourche
invalident aussi les seules origines modifiées dans la copie. Le dernier
octet ROM lu n'est plus utilisé comme preuve par simple égalité de valeur.

Les miroirs WRAM partagent leurs cellules d'origine ; les deux banques
SRAM Sega sont distinctes. Les snapshots gardent ces origines, les registres
et le latch de couleur GG avec l'état machine. Une séquence comme
`LD A,(HL)` → `PUSH AF` → `POP DE` → `LD A,D` → `OUT ($BE),A` ou une copie
ROM→WRAM→VDP est donc reliée à sa source ROM initiale, y compris après
changement de banque. Chaque transfert revendiqué est comparé à son octet
source immuable ; un désaccord invalide l'origine et incrémente
`provenance mismatches`.

Les destinations sont distinguées : WRAM (offset physique), SRAM (offset
physique incluant la banque), VRAM et CRAM. Le code de commande VDP et son
adresse sont pris **avant** l'écriture. En GG, une écriture CRAM paire
charge le latch sans prouver une copie en palette ; la suivante à une
adresse impaire valide les deux octets. Une nouvelle adresse impaire peut
réutiliser le précédent latch. Le suivi respecte ce mécanisme, documenté
dans le [manuel officiel GG retranscrit](https://www.smspower.org/Development/GGOfficialDocs).
Les couleurs SMS ne gardent que six bits et l'octet impair GG quatre bits :
si des bits source sont perdus, le transfert est marqué `masked`, pas
`verbatim`. Il ne crée pas à lui seul une preuve `data-copied` de l'octet
ROM entier. Le stockage brut du moteur importé peut garder ces bits dans
son tableau C ; la preuve tient compte de leur absence dans la couleur.

Le journal porte source compacte, destination, chemin, PC, premier/dernier
pas, longueur, pas d'avancement source/destination et nombre d'occurrences.
Les pas valent −1, 0 ou +1 : ils décrivent aussi les remplissages à partir
d'une constante et OTDR, où la source recule tandis que la VRAM avance.
Les répétitions du même descripteur dans un chemin sont agrégées, sans
prétendre conserver l'horodatage de chacune. Le plafond limite les
descripteurs uniques, pas les compteurs d'octets ni la carte des preuves.
Même après saturation, les descripteurs déjà présents continuent à compter
leurs occurrences ; les nouveaux octets non enregistrés sont comptés.
L'invariant contrôlé est : somme `longueur × occurrences` du journal,
plus `bytes not recorded`, égale aux octets copiés vers RAM et VDP.
Ce sont des nombres de transferts, avec répétitions, pas des nombres
d'octets ROM distincts : une constante immédiate réutilisée peut être la
source de nombreux transferts sans augmenter la part connue de la ROM.

Les données transformées/décompressées et le retour VRAM→CPU n'ont pas
encore de provenance exploitable. Les lectures de leur source ROM restent
consignées comme données ; elles ne deviennent pas des copies verbatim.

Les accès ports sont comptés par octet bas et sens, avec leur nom matériel.
Les changements de vue ROM ont une timeline (chemin, pas global, PC,
adresse et valeur écrites). Elle conserve 1 024 événements ; les suivants
sont comptés dans `timeline overflow`. Un snapshot restauré n'est pas une
écriture mapper et ne crée pas un événement matériel fictif.

Le `.map` est une partition complète, ordonnée, sans chevauchement ni trou :
`banque_physique offset_début offset_fin classe` (fin incluse). Les offsets
sont dans `$0000-$3FFF`, **pas des adresses CPU** : la même banque peut être
visible dans plusieurs fenêtres. Les classes sont `code-natural`,
`code-forced`, `data-copied`, `data-read`, `code-static`, `data-static` et
`unknown`. La priorité est code naturel, copie, code forcé, donnée lue, code
statique, donnée statique.
Le code statique est une déduction de flux, pas une exécution observée.

### Traces des registres VDP et interruptions acceptées

Chaque seconde écriture de commande VDP reconnue produit une trace : chemin,
pas, PC, port Z80 complet, registre, valeur et flux naturel/forcé. SG décode
le bit 7 et trois bits de registre ; SMS/GG décode la commande `%10` et quatre
bits, avec R11–R15 ignorés par la machine intégrée. Ces commandes ignorées
sont comptées et journalisées séparément. Les lectures de statut et accès
data qui annulent le premier octet n'inventent aucune écriture de registre.
Les compteurs R0–R10 restent complets après saturation du journal.

Les interruptions **acceptées** sont distinctes des fourches d'IRQ. Le rapport
compte IM0, IM1, IM2 et NMI séparément, et conserve PC interrompu, SP avant
empilement, cible CPU, index ROM physique de la cible (`-1` hors ROM), I et
octet du bus pour INT. Les causes VDP ligne/frame reflètent les sources
activées et pendantes avant la prise ; les deux peuvent contribuer ensemble.
Une NMI ne reçoit pas artificiellement une cause VDP. Le compteur de sondes
retardées désigne les essais forcés où la prise est inhibée une fois.
Une restauration de snapshot ne produit aucun événement fictif.

Les deux journaux ont chacun 1 024 entrées. Les événements suivants incrémentent
`timeline overflow` et les compteurs complets continuent. Ces traces décrivent
les machines concrètes de l'outil, y compris les chemins forcés ; elles ne
mesurent pas le comportement d'une console physique.

Contrôle local à budgets par défaut : Action Fighter SMS produit 3 681 prises
d'interruption et 906 écritures VDP ; Aerial Assault GG en produit 26 234 et
42 258. Les pertes déclarées vérifient « journal + pertes = compteurs ».
Cartes, pas, chemins, fourches, lectures et copies sont identiques aux essais
précédant ces traces (`output/z80-hardware/validation.json`, sorties ignorées).

### Fermeture statique bornée

Après les deux phases concrètes, un passage sans exécution suit les branches
et appels directs dans les vues de banques observées. Il marque `code-static`
sans fabriquer de lectures, copies, accès ports ou pas machine. Il conserve
SP et C lorsque leur valeur reste démontrable. Il suit aussi les octets
constants de HL, IX et IY pour résoudre `JP (HL/IX/IY)`. Les valeurs initiales
viennent des observations concrètes ; les chargements immédiats, transferts
purs et chargements de mots ROM à adresse absolue peuvent les conserver ou
les établir. `INC/DEC HL/IX/IY` conserve une paire entièrement connue par
calcul exact sur 16 bits. L’affinement BC/DE suit également les incréments
et décréments des octets de registres et `DJNZ`, sans inventer un octet
haut inconnu. Les autres transformations arithmétiques, les
échanges avec un registre non suivi, les lectures RAM ou un mot ROM tronqué
invalident la preuve concernée.
Les préfixes DD/FD respectent les cas H/L ordinaires et IXH/IXL/IYH/IYL ;
A peut conserver un octet obtenu par transfert statique, notamment pour
recomposer une adresse à partir de deux lectures ROM. Sa valeur initiale
observée n’est pas injectée dans cette analyse. L’affinement séparé des blocs suit aussi BC/DE à partir des chargements
statiques ; C conserve la connaissance déjà observée pour les ports. B et DE
ne sont pas initialisés depuis les registres concrets. Les registres
alternatifs restent inconnus dans ce suivi de cibles. Aucune adresse de
lecture indirecte n’est devinée.
CALL/RST déposent jusqu'à huit
preuves de retour en WRAM ; RET peut suivre une preuve intacte ou un mot de
retour en ROM. Une écriture pouvant écraser la pile invalide ces preuves,
y compris via les miroirs RAM. Les sauts indirects non résolus restent inconnus.

Les écritures mapper invalident les fenêtres concernées, sans deviner leur
nouvelle banque. Le préfixe fixe Sega reste disponible ; une sortie pouvant
modifier le contrôle mémoire invalide aussi ce préfixe. Le passage s'arrête
sur HALT, les données copiées sans exécution naturelle et les suites uniformes
de huit octets $00/$FF. Ces règles sont conservatrices et ne constituent pas
une preuve que chaque instruction sera réellement atteinte.

Les lectures d’octets `LD r,(HL/IX/IY+d)` demandent une paire complète
connue avant l’instruction ; `LD A,(nn)` utilise l’adresse absolue décodée.
Seule une fenêtre ROM encore connue peut fournir la valeur. Le déplacement
indexé est signé. Le passage peut ainsi résoudre `LD A,(HL); INC HL;
LD H,(HL); LD L,A; JP (HL)`, des variantes à IX/IY, ou une table parcourue
à rebours. Une adresse partielle ne lit pas artificiellement la ROM à zéro ;
un slot RAM, BIOS ou SCC et une banque invalidée ne fournissent pas de
constante ROM. Une table tronquée ne complète pas son octet manquant.
Ces constantes numériques restent distinctes des origines de copie : calculer
la valeur d’un pointeur après INC ne prouve pas une copie ROM pure de ce pointeur.
Les octets ROM consultés statiquement reçoivent une preuve `data-static`.
Ils ne sont pas comptés comme lectures machine et ne reçoivent pas
artificiellement la classe `data-read` d’une donnée observée.

Les constantes complètes HL/IX/IY servent aussi à calculer l’adresse d’une
écriture indirecte, avec déplacement signé et bouclage sur 16 bits. Dans la
frontière de cibles, les écritures `LD`, `INC/DEC` mémoire, CB/DDCB/FDCB,
RLD/RRD et INI/IND n’invalident alors que les fenêtres de mapper et preuves
de pile réellement recouvertes. BIT ne devient pas une écriture. Une adresse
inconnue garde la barrière conservatrice. Les miroirs RAM Sega et les slots
MSX restent ceux de la vue observée. `LD SP,HL/IX/IY` peut établir SP lorsque
la paire est entièrement connue ; une paire partiellement connue ne suffit pas.
Le compteur `memory addresses resolved` compte ces traitements statiques,
pas des accès matériels ou des sites distincts. Aucun pas, lecture, écriture,
copie ou événement de la machine concrète n’est fabriqué par ce passage.

### Preuves de données et export complet

`data-static` désigne un octet ROM explicitement consulté par l’analyse pour
établir une constante : octet de table, mot ROM chargé, mot de retour en ROM.
Le décodage des instructions et les sondes de padding ne produisent pas
cette marque. Les lectures BIOS/RAM/SCC, les banques invalidées et le padding
hors image ne deviennent pas des preuves de données ROM. Une table tronquée
peut prouver son octet accessible, sans inventer celui qui manque.

Les lignes `closure ROM data` et `target ROM data` comptent les consultations
statiques réussies (répétitions incluses) et les nouvelles preuves de données.
Une nouvelle preuve correspond à l’ajout du bit sur un octet physique ; un
second passage ne le recompte pas. Elle peut concerner un octet déjà connu
comme code ou donnée observée. Les compteurs `new code bytes` conservent les
nouvelles preuves de code, même si un bit `data-static` était déjà présent.
Ces compteurs de preuves ne s’additionnent pas pour recalculer le total connu :
le résumé classe et compte chaque octet une seule fois selon la priorité.
Une preuve de donnée statique ne bloque pas une instruction qui atteint
également cet octet ; les deux bits restent conservés.

```sh
build/deepeel z80 explore sms jeu.sms --map carte.map --evidence preuves.evidence
```

`--evidence` exporte l’état final complet du bitmap, y compris les preuves
superposées masquées par la classe principale de `.map`. Chaque ligne donne
banque physique, début, fin inclusifs et masque **hexadécimal**. Les groupes
font 16 Kio et ne traversent pas une frontière de banque ; une fin partielle
reste bornée à la taille exacte de la ROM. Les bits sont :

| Masque hex. | Preuve |
|---|---|
| `01` | code naturel |
| `02` | code forcé |
| `04` | donnée lue par la machine |
| `08` | source ROM copiée |
| `10` | code statique |
| `20` | donnée statique |

Ainsi, `30` conserve code et donnée statiques, tandis que `24` conserve une
lecture machine et une preuve de donnée statique. L’export ne remplace pas
les journaux temporels du rapport. Les index reconstruits restent compacts :
`bank * 0x4000 + offset`, jamais `bank << 16`.

### Frontières et budgets

La recherche des cibles utilise une deuxième frontière, après la fermeture
initiale. Elle ne consomme ni ses graines ni ses contextes : les preuves
initiales restent conservées, puis les nouvelles preuves sont réunies.
`--no-target-closure` désactive cette deuxième frontière, en conservant
la fermeture initiale. Les nouvelles preuves de code de `target closure`
s’ajoutent à celles de `static closure` ; elles ne les recompteront pas.

L’affinement BC/DE et des blocs s’exécute **après** cette recherche de
cibles, avec ses propres contextes. `--no-block-closure` le désactive sans
retirer les preuves précédentes. Il reçoit uniquement le solde des budgets
de nœuds, graines et vues des cibles ; il ne leur prend aucun emplacement.
Les limites restantes et chaque saturation figurent dans `block closure`,
`block cuts`, `block stack` et `block ROM data`. Une observation acceptée
avant la fermeture peut être écartée lorsque ce solde est épuisé ; elle est
alors comptée dans les graines ou vues refusées.

Bornes par défaut pour la fermeture initiale et pour le budget partagé des
cibles : `--closure-nodes 262144`, `--closure-seeds 65536`,
`--closure-views 256`. Le total traité reste au plus 524 288 nœuds,
131 072 graines et 512 vues. Les tampons d’observation de chaque étape
restent séparément bornés ; ils peuvent conserver avant filtrage des
graines ensuite écartées par le solde disponible. `--closure-contexts 8` s’applique par adresse/vue et par étape ;
les observations réservent au plus la moitié de ces contextes, avec un
minimum d’un, pour les suites statiques. Les structures d’observation de
chaque étape sont bornées. `--no-target-closure` désactive les cibles et
l’affinement des blocs ; `--no-closure` désactive toute la fermeture statique.

Le rapport compte séparément nouveaux octets, nœuds, vues, doublons, retours
résolus, sauts indirects résolus, invalidations de pile et chaque saturation ou cible abandonnée.
Un saut dont la cible CPU est connue n’est pas pour autant une exécution :
les barrières de mapping, la validité de l’index ROM, les données copiées et
les plafonds de contexte continuent de s’appliquer. Le compteur de sauts
résolus compte les traitements, sans promettre autant de sites ou d’octets
nouveaux. `test_z80_targets` vérifie ces règles sur les quatre profils,
avec lectures ROM tronquées et banques invalidées. Il vérifie également
que l’activation de la deuxième frontière conserve les compteurs et toutes
les preuves de la première.
Les pourcentages historiques ci-dessous précèdent ce passage statique.
Une nouvelle passe sur Action Fighter SMS et Aerial Assault GG conserve
respectivement 62,50 % et 42,27 % : aucun octet supplémentaire sur ces deux
essais. Les partitions et compteurs sont contrôlés dans
`output/z80-closure/validation.json` (sorties locales ignorées).

### Portage générique de la fermeture Sega (0.383.0, en cours)

Le noyau amorce désormais, à chaque pas exécuté à flot non séquentiel, une
marche statique portant l'état concret des registres Z80 (`DpMachine.get_regs`)
et le fait avancer par la table de l'ISA (`DpIsa.reg_effect`, construite sur le
moteur de provenance partagé `src/cpu/z80/provenance.c`, les mêmes règles que
`target_constants` de la fermeture Sega ; inc/dec de paires et d'octets, DJNZ et
les pas des blocs ED sont re-dérivés exactement). Un `jp (hl)/(ix)/(iy)` dont la
paire est entièrement connue est suivi ; tout ce qui n'est pas modélisé tue le
registre, jamais deviné. Depuis 0.384.0, un `ret` dont le SP de marche est
entièrement connu suit l'adresse lue dans la pile de la machine (le `pop`
prouve alors la paire popée) et les dérivations exactes (inc/dec de paires
et d'octets, DJNZ, pas des blocs ED) partent de l'état d'entrée, comme le
`before` de la fermeture Sega. Plafonds comptés au rapport (« closure
registers (C3) »), `--no-closure-regs` les coupe. Depuis 0.385.0 le cap
d'amorces par site est réglable (`--closure-seed-cap N`, défaut 4, 0 = sans
cap) et l'ensemble de déduplication grandit par rehachage jusqu'à 1 M entrées ;
l'étalonnage sur quatre ROMs montre que monter le cap jusqu'à la parité Sega
n'ajoute aucun code (les +52 d'Aerial sont des tuiles marquées code : erreurs).
Le « mode bloc » Sega est clos en analyse : constantes BC/DE, pas des blocs ED,
DJNZ et répétitions ldir sont déjà génériques (le `c` connu de Sega ne sert que
son `port_effect`, non porté — mappers MSX par port) ; `sega/closure.c` reste
en place tant que le banc octet à octet SMS/GG/MSX n'a pas validé
l'exigence « zéro donnée déclarée code » (voir
`docs/PLAN-COUVERTURE-MAX.fr.md`). Depuis 0.386.0 cette exigence a ses
outils : l'octet de marche non fiable (chute d'appel, retour par pile
concrète) est provisoire (classe `probable-code`, compté à part, code une fois
confirmé) ; une entrée non fiable qui porte la signature de données de l'ISA
(deux `rst $38`, deux `ld (bc),a`/`ld (de),a`, préfixe DD/FD sans IX/IY —
`DpIsa.entry_data_sig`) est refusée et comptée ; `tests/truth_check.py` audite la carte contre un fichier de
vérité (`fix_z80_truth.sms` en montre le cycle complet). Depuis 0.388.0 le
`port_effect` des OUT est porté : un OUT vers un port de contrôle mémoire
(MSX — tout port sauf un store connu qui rate la sélection de slot $A8 ;
GG — $3E ; SMS/SG — pairs sous $40, via `DpMachine.port_control`, l'OUT
reconnu par `DpIsa.out_port`) fait jeter à la marche sa pile de retours
fantômes et son SP concret — jeter, jamais simuler la nouvelle vue, comme
`sega/closure.c`.

### Vérifications et suite

`test_sega_hardware` couvre le décodage des commandes, les annulations de
latch, les trois modes INT, les sources ligne/frame, la cible IM2 dans une
banque commutée et la saturation des deux journaux.
`test_sega_seeds` épingle les graines : table de dispatch SMS dont chaque
vue de banque 2/3 est semée et exécutée, cibles padding écartées, refus de
vue à zéro ; `--no-pointer-scan` laisse les mêmes banques inconnues ;
`--seed-banks` entre la banque 3 à sa base ; `--entry 3:8005` sème la vue
physique exacte ; Korean150 atteint ses banques par le mode `$00` ;
ASCII8 sème la banque 3 à `$8005` avec le slot PPI appliqué.
`test_sega_sections` épingle les sections : course contiguë par banque,
verdict required par hits de boot et par copies attribuées (LDIR), verdict
forced pour un côté de branche et une graine sans preuve de boot/IRQ/copie,
éviction du contexte entrant identique (graine dupliquée comptée, trois
contextes légitimes admis), liveness WRAM nul quand rien n'est lu, et
`--no-context-evict` qui laisse les deux graines dupliquées s'exécuter.
`test_sega_spool` épingle la frontière croissante (croissances comptées,
plus aucune coupe par défaut, refus visibles avec `--queue-max`), le spool
transparent (couverture d'un passage à une place identique au passage sans
contrainte, éviction désactivée car elle rend la couverture sensible à
l'ordre), l'interruption par mur de budget suivie de `--resume` rejouant les
enregistrements jusqu'à la couverture de référence, et l'arbre de choix relu
depuis son fichier binaire (parent dans l'étendue, reset racine, issues
done/spooled).
`test_sega_indirect` épingle le passage indirect : un `jp (hl)` calculé
par table, coupé au mur des pas, voit sa cible `$0130` enregistrée puis
semée (forced, pas de phase connue hors le passage), le passage coupé par
`--indirect-total 0` laisse la cible inconnue, et `--indirect-total 1`
borne le passage à un pas avec travail en attente compté.
`test_z80_static_data` épingle la carte au niveau GB : précédence GB sur
les combinaisons de preuves (le code bat les données, copied devient
code-forced face à forced), noms de classes identiques à ceux du rendu GB,
agrégat du rapport dérivé de la carte, et aller-retour `--evidence`.
`test_sega_play` épingle la session : la Pause NMI couvre son handler
(session seule, verdict played — un handler qui écrit en RAM produit une
copie et reste required, sémantique GB), le poll manette ne procède que
bouton 1 tenu (le fourche de branche couvre l'autre côté : required),
couverture déterministe d'une session à l'autre, et `--play-steps` à zéro
ne couvre ni l'un ni l'autre.
`test_sega_tas` épingle le rejeu TAS : le `.bk2` synthétique construit au
test (zip stocké écrit à la main — aucune ROM ni aucun film réel dans le
dépôt) et le journal brut donnent les mêmes masques sega (Up, C, Start,
Reset, Button1 ; `anchored` lu du Header), le rejeu prioritaire couvre le
handler Pause NMI en verdict played (boucle idle sans autre chemin), le
plafond par trame interrompt le film et compte les trames refusées,
et un format inconnu est rejeté avec un message.
`test_sega_jobs` épingle l'égouttage parallèle : sur une fixture à
sous-arbres de graines disjoints, les preuves fusionnées de `--jobs 2` et
même d'une demande plafonnée `--jobs 3` sont identiques octet pour octet à
celles du cœur unique, les graines hors-course et le plafonnement sont
comptés, et MSX sans clone retombe sur un cœur sans perdre de couverture.
`test_sega_closure` couvre les retours symboliques, leur écrasement, les
fenêtres invalidées et la récursion bornée, sans modifier la machine.
`test_z80` couvre les familles de préfixes, longueurs, troncatures,
conditions, DJNZ, IM0/1/2, priorité NMI, délai EI et résolution des ports.
Les huit répétitions ED sont également exécutées sur leurs deux issues.
`test_sega` couvre les trois machines, miroirs RAM, VDP/read-ahead/INT,
mapping Sega, sauvegarde/restauration, copies LDIR/OTIR, deux issues d'un
conditionnel, forks d'IRQ, code RAM et compteurs de saturation.
`test_provenance` vérifie la cohérence des origines conservées sur les sept
familles de 256 opcodes et les transformations qui laissent la valeur
inchangée. `test_sega_copies` couvre les transferts entre instructions,
pile/échanges, RAM/SRAM et miroirs, changement de banque, restauration des
origines et du latch GG, palette masquée, copies inverses, remplissages,
agrégation et saturation. Ce contrôle d'origine n'est pas une seconde
validation exhaustive de tous les effets du CPU.
`test_sega_inputs` vérifie les pads et leurs miroirs, TR/TH numériques,
Reset logiciel, Start sans NMI, fronts Pause et réveil HALT, données d'INIR,
sites `IN (C)` partagés, tous les 128 masques d'un pad, plafonds de tables
et files, phase initiale conservée et budget propre aux sondes. Ses cibles
indirectes nécessitent des entrées réellement modifiées : les fourches de
drapeaux conditionnels sont désactivées dans ces cas.

Essais sans sondes d'entrée (`--input-forks 0`, plafond de 20 M pas) :
Action Fighter SMS, 61 437 octets connus sur 131 072 (46,87 %,
11 809 162 pas) ; Aerial Assault GG, 52 855 sur 131 072 (40,33 %,
20 M pas). Avant le garde de stagnation et les fourches de répétition ED,
ces mêmes essais donnaient respectivement 21,49 % et 11,64 %.
**Observations de l'outil**, RAM à zéro, inputs relâchés,
sans BIOS ; ni mesures matérielles, ni preuve d'exhaustivité. Aucune image
SG-1000 commerciale n'était présente dans `roms/sg` lors de l'essai ; le
backend SG est vérifié par les cas synthétiques.

Avec les sondes par défaut et leur budget supplémentaire maximal de 20 M
pas, Action Fighter atteint 81 920 octets connus (62,50 %, 31 809 162 pas
au total) et Aerial Assault 55 401 (42,27 %, 33 625 932 pas). Les phases
initiales conservent exactement leurs comptes ci-dessus. Ces gains restent
des observations de chemins forcés, pas des mesures d'une partie réelle.
Les fichiers de comparaison sont dans `output/z80-inputs/` (ignoré).

Campagne complémentaire, avec les mêmes plafonds de 20 M + 20 M pas et
le journal détaillé de copies coupé (`--copy-cap 0`, compteurs et preuves
conservés) :

| ROM locale | Phase initiale | Après les sondes |
|---|---:|---:|
| Action Fighter SMS | 46,87 % | 62,50 % |
| Aerial Assault GG | 40,33 % | 42,27 % |
| Alex Kidd in Miracle World SMS | 45,91 % | 48,08 % |
| Columns SMS | 16,12 % | 17,00 % |
| Wonder Boy SMS | 22,29 % | 32,78 % |
| Sonic the Hedgehog SMS | 19,80 % | 31,05 % |
| Columns GG | 13,72 % | 98,96 % |
| Sonic the Hedgehog GG | 13,46 % | 13,99 % |

Les huit exports ont une partition `.map` exacte et aucun désaccord
d'origine. Les budgets de phase, comptes de snapshots et plafonds des
tables/journaux ont été contrôlés. Pour les deux premiers jeux, tous les
octets connus sans sondes et tout le code naturel restent présents après
les sondes. Le bilan vérifié est dans `output/z80-inputs/validation.json`.
Ces parts connues comprennent les données et chemins forcés de l'outil.

Les essais du suivi d'origine, avec `--copy-cap 65536`, ne présentent aucun
`provenance mismatch`. Les journaux saturent néanmoins : 916 665 octets de
transfert supplémentaires sans descripteur dans Action Fighter, 2 747 859
dans Aerial Assault. Ces pertes sont déclarées ; les preuves par octet et
les compteurs complets continuent. Les partitions `.map`, les bornes des
copies, les masques CRAM, la priorité des preuves et l'égalité
« journal + pertes = compteurs » ont été contrôlés sur les fichiers
exportés (`output/z80-provenance/validation.json`, essais locaux ignorés).

Validation : vingt-deux tests CTest verts (les six tests existants compris), et
seize tests Z80/Sega/MSX sous AddressSanitizer/UndefinedBehaviorSanitizer.
LeakSanitizer est désactivé dans cette dernière passe, car l'environnement
d'exécution sous ptrace ne le permet pas ; aucune validation d'absence de
fuite ne doit en être déduite.

La suite doit améliorer la couverture et la fidélité ensemble : politique
de frontière/dédup,
graines de banques/pointeurs, provenance des données transformées et du retour VRAM,
sessions jouées et séquences d'entrées, nécessité par section et intégration aux rapports/GUI
communs. Le pont [MSX1](../msx/COUVERTURE.fr.md) ajoute maintenant une machine isolée avec slots,
mappers, PPI, AY et BIOS simulé. Il dispose de l’exploration dynamique et
d’une fermeture statique adaptée aux slots ; cela ne signifie pas que
toutes les variantes MSX sont prises en charge.


Contrôle local du suivi des cibles : quatre images Sega, options par défaut
et `--copy-cap 0`, gardent leurs compteurs dynamiques et leurs anciennes
preuves (`output/z80-targets/validation.json`, sortie ignorée). Columns SMS
compte 22 848 octets connus (17,43 %), dont 572 ajoutés par la fermeture
initiale par rapport au passage dynamique à 22 276 octets (17,00 %).
La nouvelle frontière ne découvre pas d’octet supplémentaire sur ces quatre
images : résoudre un saut n’implique pas un gain de carte. Le passage sur
une frontière partagée perdait 12 octets dans Columns SMS ; les budgets
séparés conservent exactement la fermeture initiale et corrigent ce recul.
Sur une cartouche MSX synthétique, avec un seul pas CPU, la nouvelle frontière
atteint le HALT derrière `JP (HL)` : 8 octets connus contre 7, sans changement
des compteurs dynamiques ou de la fermeture initiale. Il s’agit de preuves
et d’observations de l’outil, sans mesure de matériel réel ni gain commercial
MSX revendiqué.


Le raffinement des adresses d’écriture ajoute ensuite 319 octets `code-static`
sur Columns SMS, aux mêmes options : 23 167 octets connus sur 131 072
(17,68 %), dont les 572 de la fermeture initiale et 319 de la frontière de
cibles. Les nouvelles plages sont `$12A9-$12C7`, `$35EF-$35F5`,
`$35F7-$3610`, `$43B4-$4442`, `$82A8-$8317` (offsets ROM physiques).
Les cartes conservent toutes les preuves précédentes, les compteurs dynamiques
et les compteurs de la fermeture initiale sur les quatre images testées.
Les trois autres cartes ne gagnent pas d’octet dans cet essai. Les sorties,
contrôles de partitions et désassemblages des nouvelles plages sont conservés
dans `output/z80-known-stores/` (ignoré). Ces octets statiques ne sont pas des
exécutions observées ni une mesure de matériel réel.

`test_z80_stores` couvre les quatre profils : écritures connues et inconnues,
préfixes et déplacements signés, RLD/RRD/INI/IND, adresses modulo 16 bits,
chargements SP depuis HL/IX/IY, pile recouverte ou intacte, différences de
miroirs SG/SMS/MSX, décodeurs des quatre mappers MSX et slots de cartouche
cachés. Les deux frontières restent bornées et l’état CPU demeure inchangé.


Contrôle des tables d’octets : `test_z80_targets` ajoute des reconstructions
via A, IX/IY et déplacements signés, le franchissement d’un segment de
1 Kio, les incréments avec retenue/bouclage, les paires partielles, les
lectures RAM, les tables tronquées et les banques invalidées. Les cartes
et compteurs dynamiques des quatre images Sega du contrôle précédent sont
identiques (`output/z80-byte-tables/validation.json`, ignoré). Columns SMS
garde ses 23 167 octets connus (17,68 %) et ses 319 octets supplémentaires
acquis auparavant. La nouvelle analyse y résout 48 sauts indirects contre
45, et 19 contre 18 dans Columns GG, sans octet nouveau sur cet échantillon.
La cartouche MSX synthétique, limitée à un pas CPU, atteint le HALT derrière
une table lue octet par octet : 12 octets connus contre 11 avec la fermeture
initiale seule, sans ajouter de lecture machine. Aucun gain de carte MSX
commerciale ni mesure de matériel réel n’est revendiqué.


Le contrôle `data-static` (`output/z80-static-data/validation.json`, ignoré)
conserve les quatre cartes Sega, les compteurs dynamiques et les graphes de
fermeture précédents. Il ajoute 115, 72, 193 et 93 preuves de données ROM
respectivement sur Action Fighter SMS, Aerial Assault GG, Columns SMS et
Columns GG ; tous ces octets étaient déjà connus sous une autre preuve.
Il n’y a donc aucun gain de pourcentage sur ces quatre images. L’export
complet d’Aerial Assault reconstruit exactement 131 072 octets en 745 plages,
dont 72 portent le bit de donnée statique, sans changement du rapport ou
de la carte principale dû à l’export.

Sur la cartouche MSX synthétique du contrôle précédent, les deux octets de
table passent de sans marque à `data-static` : 14 octets connus contre 12,
avec toujours un pas CPU et aucune lecture ROM dynamique. `--evidence`
conserve leurs masques `20`. `test_z80_static_data` vérifie tables en octets
et mots, déduplication entre frontières, preuves code/donnée superposées,
priorités, table tronquée, exclusions RAM/BIOS/SCC et banques invalidées,
plafond de nœuds et reconstruction des masques, y compris la dernière
banque partielle. Aucun résultat statique n’est présenté comme une
observation d’exécution ou une mesure de matériel réel.


L’affinement BC/DE propage leurs octets via chargements immédiats, mots ou
octets ROM, transferts de registres et `EX DE,HL`. Une lecture via `(BC)` ou
`(DE)` nécessite les deux octets de l’adresse ; les valeurs par défaut d’un
registre inconnu ne deviennent pas une adresse zéro. Les écritures via ces
paires invalident le décodeur de banque et les cellules de pile réellement
visés. Le suivi de C issu des transferts peut aussi préciser la sélection
d’un port ; mémoire et ports restent deux bus distincts.

LDI/LDD, CPI/CPD et leurs répétitions mettent à jour HL, DE et BC selon
l’instruction ; INI/IND et OUTI/OUTD ne décrémentent que B, en conservant C.
Les calculs débordent comme les registres Z80 sur 8 ou 16 bits. Les répétitions
restent des branches statiques explorées sous plafonds, pas une simulation
sans borne d’une copie de 65 536 octets. La RAM concrète n’est ni lue comme
constante ni écrite par l’analyse. Les drapeaux ne sont pas propagés : les
deux issues restent des possibilités spéculatives. Les origines des copies
réellement exécutées conservent leurs règles de transfert pur indépendantes.

`test_z80_blocks` vérifie transferts BC/DE, tables, préfixes ignorés, retenues,
`DJNZ`, mises à jour des blocs, ports, pile recouverte ou intacte et miroirs.
Les cas positifs sont comparés à une exécution CPU bornée jusqu’à la cible.
Les tests vérifient également les budgets partagés (y compris un solde nul),
la conservation exacte des compteurs et preuves précédents, la fermeture de
la fenêtre d’observation et l’idempotence d’un second appel de fermeture.


Contrôle local de l’affinement (`output/z80-blocks/validation.json`, ignoré),
aux mêmes options et budgets que le contrôle précédent : les quatre images
conservent leurs compteurs dynamiques, les compteurs des deux recherches
antérieures et toutes les classes déjà prouvées. Columns SMS passe de
23 167 à 23 169 octets connus, avec deux données statiques aux offsets
physiques `$3493-$3494` et toujours 891 octets de code statique. Aerial
Assault GG passe de 55 401 à 55 402 octets connus, avec une donnée statique
à `$17FC6`. Les parts arrondies restent 17,68 % et 42,27 %. Les deux autres
cartes ne gagnent pas d’octet. L’export de Columns reconstruit ses 131 072
masques et les 355 octets portant une preuve de donnée statique, dont seuls
deux n’avaient aucune autre preuve.

Les nœuds, graines et vues de l’affinement ajoutés à ceux des cibles restent
sous leurs budgets partagés. Un contrôle CLI séparé sur une cartouche MSX
synthétique atteint le HALT après `LD DE,target; EX DE,HL; JP (HL)` : neuf
octets connus contre huit avec `--no-block-closure`, pour un pas CPU et zéro
lecture ROM dynamique dans les deux cas. Ces résultats décrivent l’outil,
pas des exécutions observées des chemins statiques ni des mesures matérielles.


### Contrôle mémoire Sega

Le profil SMS décode les miroirs de `$3E` par `(port & $C1) == 0` ;
GG ne décode que l’octet bas `$3E`. Le pont démarre sans BIOS, carte ni
extension, avec latch `$AB` sur SMS et `$A8` sur GG, RAM initialisée à zéro.
Il ne simule pas une séquence de boot BIOS ni son éventuelle copie du latch
à `$C000`. Sur SMS, les bits actifs bas 6, 4 et 2 activent respectivement
cartouche, WRAM et entrées. Sur GG, seul le bit 4 agit dans ce profil sans
BIOS ; les bits de gate cartouche et entrées sont ignorés.

Désactiver la cartouche SMS retire aussi le premier Kio fixe et empêche ses
écritures de mapper/SRAM. La WRAM conserve son contenu et peut encore être
écrite si sa propre gate reste ouverte. Inversement, une WRAM désactivée
ne reçoit aucune écriture, tandis qu’un mapper de cartouche active reste
accessible à `$FFFC-$FFFF` (ou `$FFF3` pour le profil coréen).
Les lectures de zones désactivées rendent `$FF` dans ce pont déterministe,
sans index ROM ni origine RAM. Ce choix ne reproduit pas les variantes de
bus flottant entre révisions matérielles. La désactivation des entrées SMS
rend `$FF` aux lectures de pads ; le VDP, le PSG et les IRQ restent indépendants.

Chaque snapshot inclut le latch. Les changements de visibilité cartouche ou
WRAM invalident la vue statique et entrent comme `OUT` dans la timeline de
banques existante : plafond 1 024 événements, surplus compté par
`timeline overflow`. Toutes les écritures acceptées, y compris celles sans changement de
visibilité, restent comptées dans les accès ports et disposent d’un journal
séparé `memory control writes`. Chaque entrée conserve chemin, pas, PC, port
16 bits, latch précédent, valeur écrite, masque de bits actifs dans le profil
(`$54` SMS, `$10` GG), et preuve naturelle/forcée. `effective latch changes`
compte les écritures modifiant au moins un de ces bits, y compris la gate des
entrées qui ne provoque pas de changement de banque. Le plafond est de
1 024 entrées ; `overflow` compte chaque écriture non conservée. Aucun
nouveau chemin d’exploration n’est introduit par ce journal. Le code en RAM continue d’être compté par
`exec outside`, sans produire de preuve d’exécution ROM.

Références : [manuel Sega, registre de contrôle mémoire](https://www.shadow-eclipse.net/tipus_manuals/consoles/sega/Sega%20Master%20System%203%20Manual.pdf)
et [implémentation de référence ares, bus SMS/GG](https://raw.githubusercontent.com/ares-emulator/ares/master/ares/ms/cpu/memory.cpp).
Ces références ne constituent pas une validation sur matériel du pont.
Le déplacement de SRAM vers `$C000-$FFFF` par le registre mapper `$FFFC.4`,
les conflits de bus entre périphériques et le BIOS GG restent hors modèle.


`test_sega_hardware` vérifie ces gates séparées, les miroirs de ports,
le premier Kio fixe, WRAM/SRAM et mapper, les snapshots, les callbacks CPU,
les entrées et IRQ VDP, les écritures répétées ou ne modifiant que des bits
ignorés, le journal et la restauration du latch entre deux côtés d’un
branchement, ainsi qu’un programme copié en RAM qui cache puis
réactive la cartouche. Une boucle de changements WRAM sature le journal
et vérifie que chaque événement supplémentaire est comptabilisé.
La suite complète compte 24 tests ; les 17 tests unitaires Z80/Sega/MSX passent aussi sous
ASan/UBSan (sans contrôle des fuites dans cet environnement).

Le contrôle local `output/z80-memory-control/validation.json` conserve les
quatre cartes précédentes à budgets identiques : Action Fighter SMS 62,50 %,
Aerial Assault GG 42,27 %, Columns SMS 17,68 %, Columns GG 98,96 %.
Les compteurs dynamiques restent identiques ; seule la fermeture statique
Columns SMS compte quatre invalidations de pile supplémentaires autour des
ports de contrôle mémoire, sans changer ses preuves ROM. Ces résultats sont
des observations du pont, sans mesure matérielle ni preuve d’exhaustivité.


Le contrôle du journal (`output/z80-memory-journal/validation.json`, ignoré)
conserve aussi les quatre cartes et tous les compteurs/journaux antérieurs,
avec les mêmes budgets. Ces parcours ne produisent aucune écriture acceptée
au contrôle mémoire : la validation des valeurs, des bits actifs, des fourches
et de la saturation repose sur les programmes synthétiques du test matériel.
Les 17 tests unitaires Z80/Sega/MSX passent également sous ASan/UBSan.


### Choisir le mapper SMS/GG

```bash
build/deepeel z80 explore sms jeu.sms --mapper auto
build/deepeel z80 explore sms jeu.sms --mapper sega
build/deepeel z80 explore gg jeu.gg --mapper codemasters
build/deepeel z80 explore sms jeu.sms --mapper korean150
```

`auto` reste le défaut et conserve l’heuristique de m0boy. Le rapport ajoute
`Sega mapper: NAME (auto|explicit)` : ce choix est une hypothèse de carte,
pas une détection matérielle prouvée. Un checksum ressemblant à une signature
Codemasters peut être ambigu ; `sega` force alors le profil Sega sans modifier
les octets de l’image. La sélection précède toutes les graines, snapshots,
sondes d’entrées et vues statiques : leurs offsets physiques utilisent donc
le même décodeur. L’API expose `DpSegaOptions.sega_mapper`, nul en mode auto,
ou une constante `DP_SEGA_MAPPER_*` pour un choix explicite.

Le profil `korean150` est précisément celui du Super Game 150 déjà implémenté
par m0boy ; ce nom ne couvre pas toutes les cartes coréennes. Ses fenêtres de
8 Kio n’ont pas le préfixe fixe du mapper Sega. Le pont refuse une image de
plus de 2 Mio pour ce profil à index de banque sur huit bits, même si les
profils Sega/Codemasters acceptent jusqu’à 4 Mio. Les images plus petites
restent soumises aux miroirs du runtime. Aucun nouveau mapper, BIOS ou mode
SRAM Codemasters n’est ajouté par cette sélection.

SG-1000 conserve sa carte de base sans mapper : l’option CLI n’y est pas
acceptée. MSX garde ses propres valeurs de `--mapper`, décrites dans
[MSX.fr.md](../msx/COUVERTURE.fr.md), sans mélanger leurs décodeurs avec les profils Sega.
Une valeur inconnue ou réservée à un autre système provoque une erreur
d’usage avant de lire la ROM.

`test_sega_mappers` exerce les trois profils en SMS et GG : adresses de
mapper, préfixe fixe ou mobile, fenêtres physiques, snapshots et cartouche
synthétique délibérément ambiguë. `sega_mapper_cli` vérifie aussi les choix et
les rejets par la commande réelle, sur une fixture `.sms` générée au build
par `tests/build_fixtures.py`. Aucune ROM n’est ajoutée au dépôt.


Le contrôle local `output/z80-mapper-selection/validation.json` compare les
quatre images Sega précédentes aux mêmes budgets (20 M pas initiaux et
20 M pour les entrées) : `auto` conserve les cartes, compteurs et journaux
antérieurs ; `--mapper sega` produit les mêmes observations, à la ligne de
sélection près. Aucun gain de couverture n’est revendiqué pour ces quatre
images. Les changements de fenêtres dus à un autre choix sont exercés par
les cartouches synthétiques, pas validés sur cartes physiques.

## 0.615.0 : fenêtres CPU dans la couverture

Le noyau retient, par octet de ROM, les fenêtres de 8 Kio par lesquelles il a été exécuté ou atteint
statiquement, les conserve dans `coverage.bin` (section `WIN1`, union en campagne) et les écrit dans la
couverture (jetons `@adresse` en fin de ligne). `m0recomp` lit ainsi le fichier de deepeel directement, y compris pour les
cartouches MSX à mapper, que le pont Python retiré ne savait pas convertir.


## 0.615.0 : l'analyse statique de m0boy passe à deepeel

Le balayage spéculatif de m0boy (`--no-scan`, `--no-infer-data`, `code_scan.h`) est retiré. Son équivalent
dans deepeel est le désassemblage spéculatif des trous (B8) : sur les machines Sega et MSX, les suites qui
commencent là où une routine peut commencer (après du code connu, un `RET` ou deux octets de remplissage)
sont désormais écrites dans la couverture, comme code suspect (drapeaux 20).

Observations de l'outil sur les fixtures générées (`explore --max-total 200000`, puis 120 trames) :
instructions compilées avant → après, à interprétées et empreintes identiques (égales à l'interpréteur).

| Fixture | Compilées | Interprétées | Empreinte |
|---|---|---|---|
| Game Gear / Master System (`gg_fixture.py`) | 201 → 179 | 10 → 10 | `a8de619b` / `76ebb3bc` |
| `fix_z80_jumptable.sms` | 14571 → 529 | 0 → 0 | `711d73c7` |
| `fix_z80_siblings.sms` | 14592 → 575 | 0 → 0 | `d85063c0` |
| Routine jamais appelée (essai manuel) | 53 → 52 | 0 → 0 | `bfffff1f` |
| SG-1000 (`test_sg1000_e2e.py`) | 77 → 77 | 1467103 → 1467103 | `879255e9` |
| MSX (`msx_fixture.py`) | 137 → 137 | 4745 → 4745 | `6867927a` |

Limite connue : une routine jamais référencée de moins de trois instructions n'est pas proposée.

## Contre-vérification de l'audit (m0boy)

Compteur H latché par TH (Master System), stéréo Game Gear dans le mélange mono, coïncidences des sprites TMS9918
transparents ou hors écran ([sms-msx-conformite](../../audits/sms-msx-conformite.fr.md)). Les nombres obtenus avec
ces registres peuvent différer d'une version précédente.

## Z1 — couverture SMS de deux banques au même PC (28 décembre 2026)

Fixture synthétique de 48 Kio à trois banques (`tests/cov_loop.py::sms_bank_fixture`) : la banque 0 appelle
`$4000` huit fois avec la banque 1 puis huit fois avec la banque 2. `deepeel z80 explore sms` écrit deux lignes
`01 4000 … @4000` et `02 4000 … @4000` : la machine Sega n’a pas de `cov_context`, donc pas de jeton `~`, la
banque vient du champ `bank` et le PC de `@`. `m0recomp` produit deux destinations `0x014000` et `0x024000`
(régions `r_1`/`r_2`) ; les exécutions interprétée, précise et rapide donnent `C000..C002 = 23 11 23` et
`run_hash=74dcb885`. Détails, commandes et observation du repli d’un `CALL` non marqué entrée dans le journal du
plan [RECOMPILATION-Z80.fr.md](../RECOMPILATION-Z80.fr.md).
