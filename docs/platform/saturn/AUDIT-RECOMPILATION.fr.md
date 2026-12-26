# Saturn : audit de la pile de recompilation statique et plan (26 décembre 2026)

## Lecture de la demande

La demande parle d'instructions x86 « par instruction ARM ». Sur Saturn, les processeurs invités sont deux SH-2 et un
68000 sonore (le SCSP a en plus un DSP). La métrique prioritaire est donc ici le **nombre d'instructions hôte par
instruction SH-2** (et, à part, par instruction 68000). Le travail devra ensuite continuer sur ARM, 68000, Z80 et les
autres processeurs : la section « Ce qui se généralise » dit ce qui s'y transporte.

## Sources, mesures et limites

Code lu : m0boy `018d3be` (`recompiler/src/saturn_port.h`, `targets/saturn/runtime`). Mesures sur le binaire existant
`br/perf/scout` (Burning Rangers, construit avant `018d3be` : quelques lignes de `saturn_port_core.h` diffèrent). Ce sont
des **observations de l'outil**, pas des mesures de matériel.

C'est un binaire **d'exploration** (éclaireur) : il contient des coûts que le binaire final n'a pas (`P_BLOCK` qui teste
un octet par bloc, `saturn_port_coverage`, envoi d'images et d'états). Deux mesures, à ne pas mélanger :

| Mesure | Fenêtre | Total |
|---|---|---|
| A : `perf record -e instructions:u` | 12 000 trames | 95,2 G, soit 7,9 M par trame |
| B : `callgrind --dump-instr=yes` | 1 235 premières trames (démarrage, chargement) | 10,6 G |

Le nombre d'instructions SH-2 exécutées n'est connu que pour B : environ **122 millions**, obtenu en comptant les
exécutions des tests `P_BLOCK` et la taille de chaque bloc (93 % des exécutions résolues, le reste extrapolé ; les tours
d'attente comptés par `P_IDLE` sans être exécutés ne sont pas dans le dénominateur). Pour B, l'image envoyée par
l'éclaireur (`bg_pixel` et la boucle de `main`, 4,0 G) est retirée : elle est déclenchée à l'horloge murale, et la
lenteur de callgrind la gonfle. Il reste **environ 55 instructions hôte par instruction SH-2** (« /SH2 » ci-dessous).
La mesure précédente était de 43 sur une autre fenêtre ; les deux ne sont pas comparables directement.

68000 : environ 15,0 millions d'instructions exécutées dans B (comptage des gardes `memcmp`), et **16,7 instructions hôte
par instruction 68000 dans le seul code généré**, sans les accès mémoire ni le SCSP.

À faire en premier (non fait ici, car il faut reconstruire) : une construction avec `-DSATURN_PORT_COUNT`
(`saturn_port.h`, `P_COUNT`) donne le vrai rapport sur les 12 000 trames de `br/dbg/fixed.sh`, sans extrapolation.

### Répartition

| Poste | B : /SH2 | A : part |
|---|---:|---:|
| code SH-2 généré (dont aides mémoire non intégrées en B) | 11,8 | 20,7 % |
| aiguillage (`port_exec`, `port_slave`, `port_call`, `port_account`) | 8,7 | environ 25 % (`main`/`port_run` compris) |
| bus et registres (`read_bus`, `saturn_peek`, `saturn_poke`, `bus_offset`, `port_read_device`) | 15,1 | environ 22 % |
| périphériques (`saturn_devices_tick`, CD, VDP1 temporel) | 9,4 | environ 14 % |
| son (68000, SCSP, DSP) | 5,1 | environ 9 % |
| vidéo hors image de l'éclaireur (effacement et parcours VDP1) | 3,4 | environ 3,5 % |
| autres | 1,0 | environ 2 % |

Autres compteurs de A : 108,8 millions d'aiguillages (9 060 par trame, soit un pour environ 880 instructions hôte),
67,7 millions de lectures et 22,5 millions d'écritures lentes, 278 tranches par trame. Dans B, un bloc fait en moyenne
3,4 instructions SH-2 (17 % des blocs exécutés n'en ont qu'une, 23 % en ont deux). Le code généré occupe environ
13,9 instructions statiques par instruction SH-2 (avec les chemins froids de l'éclaireur).

**Conclusion principale** : le code généré pèse un cinquième. Le reste est autour : on rend la main trop souvent, chaque
accès à un registre remet tous les périphériques à jour, et le bus est parcouru octet par octet.

## Trouvailles, par priorité

Les gains sont des **estimations** en /SH2 sur la base de 55, sauf « mesuré » qui désigne le coût actuel. Ils se
recouvrent en partie et ne s'additionnent pas exactement. Effort : P petit, M moyen, G grand.

Vérification commune (dite « état ») : à entrées égales, comparer l'état de la machine à des trames fixes avec l'ancien
binaire, faire passer `tests/saturn_port_test.c` et les tests Saturn, relire les compteurs `SATURN_PORT_STATS=1`, puis
`perf stat` avec `br/dbg/fixed.sh`. Les rejeux de films de NiGHTS servent de témoin de synchronisation.

### T1. L'esclave en attente est relancé à chaque retour du maître (simplifier)

- Où : `saturn_port_core.h:733` (`port_slave`), `:823` (`port_run`).
- Coût mesuré (B) : 1,68 million d'entrées dans `port_slave`, 1 360 par trame, et presque autant dans une seule fonction
  générée (`f272` de ce projet), qui est la boucle d'attente de FTCSR de l'esclave. Elle est reconnue (`P_IDLE`), mais on
  paie à chaque fois l'aiguillage, le chargement de 13 registres, une lecture de FTCSR et la sortie. `port_slave` inclus
  pèse 6,0 /SH2 (cette attente en fait l'essentiel).
- Faire : quand la dernière sortie de l'esclave était une attente (`port.idle`) sur une adresse connue, sans interruption
  possible et sans écriture depuis (MINIT, DMA, timer avant la cible), avancer seulement ses timers et
  `slave_cycles`, sans exécuter. `P_IDLE` doit pour cela dire quelle adresse il attend.
- Gain : 4 à 5 /SH2. Effort : M. Risque : moyen (réveil de l'esclave ; le cas MINIT est déjà explicite).
- Vérifier : état ; NiGHTS et un jeu SGL (file de commandes entre les deux SH-2, voir le commentaire de `port_run`).

### T2. Toute lecture de registre remet les périphériques à jour (généraliser l'échéance)

- Où : `saturn_port_core.h:518` (`port_read_device`), `:477` (`port_sync`), `saturn_devices.c:683`.
- Coût mesuré (B) : 2,03 millions d'appels à `saturn_devices_tick` pour 340 000 tranches ; 1,27 million viennent des
  lectures, soit 6,0 /SH2 inclus.
- Faire : deux voies rapides existent déjà (FTCSR, HIRQ du CD) sur le principe « rien ne change avant l'échéance ».
  L'étendre à tous les registres lus en boucle (TVSTAT, HCNT, VCNT, registres CD, SCU IST, timers) : une table par
  registre donne l'échéance qui peut changer la valeur ; si l'instant courant la précède, répondre sans tick.
- Gain : 4 à 5 /SH2. Effort : M. Risque : moyen (chaque registre doit déclarer son échéance juste).
- Vérifier : état, plus une option qui fait le tick en parallèle et compare les valeurs rendues.

### T3. Compteurs vidéo recalculés à chaque tick (paresseux)

- Où : `saturn_devices.c:760` et suivantes (`vdp2reg_set` de VCNT, HCNT, TVSTAT), `:63`.
- Coût mesuré (B) : depuis `saturn_devices_tick`, 2,5 millions de `store_bus_byte` et 1,1 million de `saturn_poke`
  (192 M au total, 1,6 /SH2) ; le corps du tick pèse 6,0 /SH2 à lui seul.
- Faire : calculer HCNT, VCNT et TVSTAT à la lecture depuis `video_phase`. Dans le tick, sortir tôt quand aucune ligne,
  VBlank, DMA ou échéance n'est franchie ; garder une « prochaine échéance » unique au lieu de tester chaque organe.
- Gain : 3 à 4 /SH2 avec T2. Effort : M. Risque : moyen (les images d'état contiennent ces octets : les écrire avant une
  capture).

### T4. Bus des périphériques octet par octet (factoriser en table de gestionnaires)

- Où : `sh2.c:884` (`read_bus`), `:1167` (`write_bus`), `saturn_bus.c:30` (`bus_offset`), `:164` (`saturn_peek`),
  `:323` (`saturn_poke`), `:232` (`store_bytes`) ; `saturn_port_core.h:572` (`port_write_device`).
- Coût mesuré (B) : `read_bus` 7,1 /SH2 inclus (220 instructions propres par appel, plus un `saturn_peek` par octet) ;
  `saturn_poke` 4,4 millions d'appels, environ 115 instructions par octet avec `bus_offset` (échelle d'une quinzaine de
  comparaisons, 40 instructions par appel). Une écriture longue en VRAM VDP2 passe quatre fois par là.
- Faire : dans le port, table de gestionnaires par page de 64 Kio (lecture et écriture de 8, 16 et 32 bits). VDP2, CRAM
  et registres VDP : un seul rangement avec `bswap`, plus le journal d'affichage (`note_write`) seulement pendant la
  collecte. Registres CD et SCU : fonctions directes. Retirer de ce chemin ce que le port n'a pas (cache simulé,
  observateurs, sondes, traces `getenv` de `write_bus`).
- Gain : 8 à 10 /SH2. Effort : M. Risque : moyen (effets de bord des registres ; FIFO du CD).
- Vérifier : état, et test différentiel de chaque gestionnaire contre `read_bus`/`write_bus` sur des valeurs aléatoires.

### T5. Aides mémoire non intégrées et registres déversés (code généré)

- Où : `saturn_port.h:46` à `:74` (`PORT_READ`, `PORT_WRITE`) ; `recompiler/src/saturn_port.h:736` (`LOAD`/`SAVE`).
- Coût mesuré : GCC a laissé les aides hors ligne (219 copies `port_[rw][bwl]`, 44 600 sites d'appel statiques). Une
  fonction à une douzaine de registres invités en locales les déverse alors sur la pile et les recharge autour de chaque
  appel ; `LOAD` charge à l'entrée tous les registres utilisés par la fonction entière, et chaque appel invité fait
  `SAVE`, `port_call`, `LOAD`. Gardes mémoire et déversements font l'essentiel des 11,8 /SH2 (non ventilé).
- Faire, à essayer dans cet ordre et mesurer : (a) `always_inline` du chemin rapide, chemin lent `noinline, cold` ;
  (b) ne charger qu'à la première utilisation par bloc d'entrée, et ne sauver que ce qui a changé ; (c) comparer avec une
  variante sans locales (registres dans `c->r[]`, pointeurs `restrict`), préférable pour les petits blocs ; (d) essayer
  clang (`preserve_most` sur le chemin lent supprime les déversements).
- Gain : 3 à 6 /SH2. Effort : P pour (a), M pour le reste. Risque : faible pour la fidélité ; taille du code et temps de
  compilation à surveiller.
- Vérifier : `objdump` (instructions par instruction invitée d'une fonction témoin), état.

### T6. Retour à l'aiguilleur coûteux (résoudre à la traduction)

- Où : `saturn_port_core.h:409` (`port_enter`), `:425` (`port_call`), `:712` (`port_exec`).
- Coût mesuré : `port_exec` 12,9 % de A en propre, environ 100 instructions par aiguillage ; `port_call` 48 instructions
  par appel en propre. Le chemin refait `port_slot_index`, la table, la région, deux indirections.
- Faire : (a) appel direct quand la cible est constante et dans le même projet, gardé par `port_t.active[id]` ;
  (b) petit cache par site pour `JSR @Rn` (dernière cible et fonction) ; (c) dans `port_exec`, un seul mot « quelque
  chose à faire » (NMI, IRQ, arrêt) tenu à jour par les écrivains.
- Gain : 3 à 4 /SH2. Effort : M. Risque : faible si la garde d'invalidation est conservée.

### T7. Une interruption masquée force des sorties à répétition

- Où : `saturn_port_core.h:518` à `:620` (`if (... P_IRQ) port_break(s)`), `saturn_port.h:100` (`P_IRQ`),
  `saturn_devices.c:214` (`saturn_irq_ready`).
- Coût mesuré (A) : le calcul de `saturn_irq_ready` et de sa boucle sur les bits en attente fait 11 % des échantillons de
  `port_exec` (environ 1,4 % du total). Dans B, le maître entre environ 5,7 fois par tranche dans `port_exec`.
- Hypothèse à vérifier : `P_IRQ` est vrai dès qu'une demande attend, même masquée ; chaque accès à un registre rend alors
  la main, ce qui relance aussi l'esclave (T1). Compter les `port_break` par cause avant de changer.
- Faire : tenir un booléen « acceptable » recalculé seulement quand les demandes, IMS ou SR changent, et ne couper que
  s'il passe à vrai. L'audit précédent (PERF-CONTEXTE) l'avait laissé pour un gain plafonné à 5 % sur l'ancien moteur ;
  le port change la donne parce que la condition provoque aussi des sorties.
- Gain : 1 à 3 /SH2. Effort : P. Risque : faible (tester LDC SR, IMS et les acquittements).

### T8. Attentes comptées non reconnues (shunt)

- Où : `recompiler/src/saturn_port.h:642` (`idle_loop`).
- Coût mesuré (B) : une boucle d'attente avec compteur de délai d'un registre du CD (`f1926` de ce projet) fait 590 000
  lectures lentes, 4,1 /SH2 inclus. `idle_loop` la refuse parce que le compteur sert au test de sortie.
- Faire : reconnaître « lire un registre, tester, incrémenter, comparer à une borne » : nombre de tours sautés =
  minimum entre le temps jusqu'à l'échéance du registre (T2) et ce qui reste avant la borne. Étendre aux attentes dont
  le corps appelle une fonction feuille sans effet.
- Gain : 2 à 3 /SH2 sur cette fenêtre (dépend du jeu). Effort : M. Risque : faible si le compteur et le temps sont exacts.

### T9. Effacement du tampon VDP1 (shunt)

- Où : `saturn_vdp1_thread.h:188` (`v1_erase`), appelé par `vdp1_exchange` (`saturn_devices.c`).
- Coût mesuré : environ 137 000 instructions par échange (170 M dans B, 1,4 /SH2 ; 1,2 % de A). La boucle écrit deux
  octets par point avec un masque sur chaque indice.
- Faire : remplir chaque rangée par mots de 32 octets (hors repli de l'abscisse), ou laisser le GPU ou le fil VDP1
  effacer quand le tampon n'est pas relu.
- Gain : environ 1 /SH2. Effort : P. Risque : faible.

### T10. 68000 : garde et test d'échéance à chaque instruction

- Où : `recompiler/src/cpu/m68k/emitter.cpp:731` (`memcmp` par instruction), `M68K_OVER` après chaque instruction,
  `saturn_m68k.c:383` (`saturn_snd_tick`, exécution échantillon par échantillon).
- Coût mesuré : 16,7 instructions hôte par instruction 68000 dans le code généré ; code 68000 4,4 % de A, SCSP et DSP
  3,7 %.
- Faire : appliquer le modèle du SH-2 (garde par région invalidée à l'écriture, temps par bloc, échéance testée aux têtes
  de boucle), puis détection des attentes. Le pilote en RAM se modifie : reprendre le mécanisme de formes (`Patches`).
- Gain : 16,7 vers environ 8 par instruction 68000, soit 1 à 2 /SH2 ramené au SH-2. Effort : G. Risque : moyen (ordre des
  écritures SCSP et échantillons : comparer le PCM).

### Les quatre leviers inscrits dans PLAN-VDP-MODERNE : réévaluation

| Levier | Constat | Gain estimé |
|---|---|---|
| Compter le temps seulement aux retours de boucle | le test est déjà aux seules têtes de boucle ; reste un `sub` par bloc | au plus 0,3 à 0,6 /SH2 : **faible priorité** |
| Traduire par fonctions entières | utile avec T5 et T6, à condition que la garde reste par morceaux | 2 à 4 /SH2, déjà comptés dans T5 et T6 |
| Résoudre les adresses à la traduction | vaut surtout pour les registres (T4, diviseur) ; en WRAM, la carte coûte 2 ou 3 instructions par accès | 1 à 3 /SH2 |
| Garder la mémoire dans l'ordre du PC | supprime un `bswap` par accès ; change l'état, le HLE et tous les périphériques | moins de 0,5 /SH2 : **ne pas faire maintenant** |

Sur les fonctions entières : la coupure des régions aux adresses signalées (`across`, `recompiler/src/saturn_port.h`,
fonction `regions`) est voulue, car une région ne répond que si tous ses octets sont en mémoire. Ne pas la retirer ;
permettre plutôt à une fonction d'avoir une garde par bloc. La règle `diff * 200` de `leaders` (`:312`) et les points
`E` expliquent une partie des blocs d'une ou deux instructions : compter leur poids avant d'y toucher.

Le diviseur intégré (DIVU) passe aussi par `port_write_device`, `port_put` octet par octet et `divu_write`. Il est
rare dans B, probablement pas dans les jeux en 3D : à intégrer dans le code généré quand l'adresse est constante
(P, gain non mesuré).

## GPU

Déjà sur le GPU dans la fenêtre : tracé VDP1 (`saturn_vulkan_vdp1.h`), composition VDP2. Ce qui reste sur le processeur :

| Travail | Où | Possibilité |
|---|---|---|
| durée du tracé VDP1 | `saturn_vdp.c:975` (`saturn_vdp1_walk`), 1,7 /SH2 dans B | ce n'est pas un travail de GPU (le jeu observe la fin) ; l'estimer depuis les en-têtes de commandes, à comparer sur films avant de l'adopter |
| effacement du tampon | T9 | GPU quand rien n'est relu |
| tracé logiciel gardé pour la relecture | `saturn_vdp1_thread.h` | à n'activer que si le jeu relit le tampon (détecter la première lecture) |
| journal d'affichage et copie des registres par ligne | `saturn_devices.c:737`, `saturn_bus.c:204` | copier seulement les lignes dont un registre a changé (petit) |
| image de l'éclaireur | `host/saturn_scout_host.c` | gain d'exploration seulement : ne composer que la trame envoyée |
| transformations 3D du SH-2 | code du jeu | seulement via un HLE de bibliothèque (ci-dessous) et si le jeu ne relit pas les résultats ; non mesuré |
| son (mixage, DSP SCSP) | `saturn_scsp_sound.c` | non recommandé : volume faible, latence, DSP série |

Le GPU réduit peu le rapport instructions hôte par instruction invitée : le coût dominant est dans la machine émulée.

## HLE et reconnaissance de formes

| Cible | État | Proposition |
|---|---|---|
| BIOS | fait (`saturn_hle_*.c`) | rien de nouveau |
| boucles de copie, remplissage, somme | des sommes étaient réduites dans l'ancien moteur (`sh2.c`), pas dans l'émetteur du port | idiomes dans l'émetteur : copie à pas fixe en WRAM (un exemple mesuré : `f2177`, 2,4 % des instructions de B) devient une boucle C vectorisable ; bornes de temps et recouvrement de code testés avant |
| attentes comptées | T8 | à faire |
| bibliothèques du SDK (SGL, SBL, GFS) | aucun HLE | **hypothèse** : reconnaître des fonctions par leurs octets et les remplacer en C (mécanisme `saturn-edits-v1` à étendre à une fonction entière). D'abord identifier les fonctions chaudes sur plusieurs jeux. Risque élevé pour la synchronisation |
| pilote sonore du SDK | HLE du pilote BIOS seulement | **hypothèse** : un HLE du pilote commun supprimerait le 68000 pour les jeux qui l'utilisent (A : au plus environ 8 % du total avec le SCSP, qui en partie resterait). Vérifier quels jeux l'utilisent ; risque élevé |
| DSP du SCU | interprété (`saturn_scudsp.c:448`) | le traduire comme le DSP du SCSP ; non dominant ici, à mesurer sur un jeu 3D |

## Plan par phases

Repère : B hors image de l'éclaireur, environ 55 /SH2. **Les cibles sont des estimations.**

| Phase | Contenu | Cible | Conditions pour y arriver |
|---|---|---:|---|
| 0 | mesure : `P_COUNT` sur 12 000 trames, binaire de jeu (pas éclaireur), trois jeux (2D, 3D, deux SH-2 actifs), script de répartition dans le dépôt | référence | états témoins enregistrés |
| 1 | T1, T4, T7, T9, T5(a) | 38 ou moins | l'attente de l'esclave porte bien l'essentiel de `port_slave` ; les gestionnaires couvrent VDP2, CD et SCU |
| 2 | T2, T3, T6, T8, T5(b à d) | 25 ou moins | chaque registre déclare son échéance ; appels directs ; GCC (ou clang) garde les registres sans déversements |
| 3 | une seule file d'échéances pour les périphériques, fonctions entières, idiomes, T10, adresses constantes | 18 ou moins | moins d'un aiguillage pour 3 000 instructions hôte ; code généré à 5 /SH2 |
| au-delà | HLE de bibliothèques et du pilote sonore | non chiffré | fonctions communes à plusieurs jeux identifiées et vérifiées |

Arrêter une piste qui, mesurée, donne moins de la moitié de son estimation basse, et le consigner ici.

## Gains rapides indépendants

1. T9 : effacement VDP1 par mots larges.
2. T5(a) : `always_inline` du chemin rapide mémoire et chemin lent froid.
3. T4 en partie : écritures 16 et 32 bits directes en VRAM VDP2, CRAM et registres VDP, sans `saturn_poke` par octet.
4. T7 : compteurs de `port_break` par cause, puis booléen d'interruption acceptable.
5. T3 en partie : HCNT, VCNT et TVSTAT calculés à la lecture.
6. T1 : ne pas relancer un esclave en attente quand rien n'a changé.
7. Traces `getenv` de `write_bus` et `saturn_snd_tick` compilées hors du port (gain faible, sans risque).
8. Éclaireur : composer seulement la trame envoyée.

## Ce qui se généralise aux autres recompilateurs

Les cœurs ARM, 68000, Z80 et autres **n'ont pas été audités** : la colonne dit ce qui est transposable, et la première
chose à faire pour chacun est la même mesure (instructions hôte par instruction invitée, répartition).

| Trouvaille | Généralisation | À mettre en infrastructure commune |
|---|---|---|
| T1 (second processeur en attente) | Saturn (68000 sonore), Mega Drive et Neo Geo (Z80), GBA et GP32 en HALT ou attente d'IRQ | état « en attente sur une adresse ou un évènement » que l'ordonnanceur connaît |
| T2, T3 (échéances, valeurs paresseuses) | tous : compteurs de ligne, statut vidéo, timers | ordonnanceur à échéances et registres paresseux, avec mode de contrôle différentiel |
| T4 (table de gestionnaires) | tous ; en particulier les bus 8 ou 16 bits recomposés octet par octet | table par page, accès par largeur, chemin observateur réservé à l'exploration |
| T5 (chemin rapide intégré, registres) | tout émetteur C, dont ARM natif (GBA, GP32) ; sur hôte ARM, à remesurer (autre jeu de registres, `preserve_most` avec clang) | politique commune de registres et d'aides `hot`/`cold` |
| T6 (appels directs, caches d'appel) | tous les traducteurs par fonctions | aiguilleur, pages de code et invalidation communs |
| T7 (interruption acceptable) | ARM (CPSR.I et IE/IF), 68000 (niveau IPL), Z80 (IFF) | un seul drapeau recalculé aux seuls changements |
| T8, idiomes | tous ; à reconnaître sur une représentation commune (`recompiler/src/ir`) | passe de boucles : inactive, comptée, copie, remplissage, somme |
| T10 (gardes par région) | l'émetteur 68000 est partagé par Saturn, Mega Drive et Neo Geo : un seul travail pour les trois | garde par région et suivi des écritures |
| mesure | tous | compteur d'instructions invitées dans chaque émetteur (`P_COUNT`) et script de répartition versionné |

GBA et GP32 : le runtime Saturn n'y est pas partagé. Les principes (échéance du bus, détection des attentes, idiomes) y
valent ; les chiffres de ce rapport, non.

## Déjà essayé, à ne pas refaire sans raison

- Micro-optimisation de `step_inner` et du décodage : l'interpréteur cycle par cycle n'est plus le chemin du port.
- Échange sur place de `swap_side` : aucun gain.
- Garde sur HCNT/VCNT/TVSTAT dans l'ancien moteur (PERF-CONTEXTE, annulé) : T2 et T3 diffèrent, car la valeur est
  calculée au lieu d'être devinée inchangée ; relire la raison de l'annulation avant de commencer.
- Forme fermée de l'esclave en attente (lot R0 de l'audit NiGHTS) : conçue pour le modèle au cycle ; T1 en est la version
  du port, plus simple car le temps est compté par blocs.
