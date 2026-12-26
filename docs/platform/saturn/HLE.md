# Saturn — HLE BIOS intégral sans BIOS

Plan de refactorisation, contexte, pistes, tests, faits et échecs.

Statut : **plan directeur et journal d'implémentation**, 20 décembre 2026.
Aucune ligne de ce document n'est
une mesure matérielle : ce sont des observations de l'outil ou des décisions de
construction. Les nombres cités restent des observations sur cette machine.

---

## 1. Objectif et périmètre

### 1.1 Objectif

Remplacer intégralement le BIOS Saturn, pour tous les usages de la machine
émulée, par un **HLE par services** :

- aucun fichier BIOS à l'exécution ni à la compilation ;
- aucun octet de BIOS embarqué dans le dépôt (code, tables, chaînes copiées
  d'une image, instantané de WRAM post-boot) ;
- toutes les fonctionnalités du BIOS sont modélisées par du code et des
  descripteurs de révision, pas par un état figé ;
- toutes les révisions officielles du BIOS sont couvertes par des profils
  déclaratifs vérifiés, sans code spécifique dupliqué ;
- la machine HLE produit l'état observable de la passation BIOS → IP, les
  services système, les interruptions, les périphériques de sauvegarde, le
  chemin disque/CD, le son, les états des puces et les réponses d'erreur, dans
  les mêmes ordres d'accès, timings et registres que le BIOS réel lorsqu'ils
  sont observables par le jeu.

**HLE intégral** signifie : tous les points d'entrée publiés par le BIOS, toutes
les routines appelées par l'IP ou les jeux, tout l'état matériel que le BIOS
laisse derrière lui, et tous les chemins d'échec observables. Un service inconnu
ne doit jamais être un « no-op silencieux » ni un arrêt sur fetch non mappé :
il doit être inventorié, implémenté ou explicitement déclaré inobservable avec
preuve et diagnostic.

### 1.2 Périmètre fonctionnel

Sont dans le périmètre :

- démarrage et passation : reset, initialisation des puces, chargement de l'IP,
  validation de l'IP/du disque, région, chargement du programme de jeu, vecteurs,
  piles, registres, caches, WRAM-H/WRAM-L ;
- tous les services système `SYS_*` publiés dans la table de travail ;
- toutes les routines BIOS-ROM publiées (pointeurs de la table de travail, table
  publique de la ROM BIOS, routines d'aide CD/périphériques) ;
- le pilote hybride PER/BUP : ses 11 emplacements, la bibliothèque de sauvegarde
  complète, le format des chaînes de blocs, les dates, les codes d'erreur ;
- les interruptions : tables VBR maître/esclave, vecteurs par défaut, stubs et
  dispatcher SCU, registres on-chip (INTC, FRT, WDT, DMAC, DIVU, BSC, cache),
  NMI et exceptions fatales ;
- le démarrage de l'esclave SH-2 (maintien en reset, SSHON/SSHOFF, main de
  fer `2RDY`/`2RDS`, VBR, SP, point d'entrée, boucle d'attente) ;
- le SMPC et l'horloge : commandes de boot, INTBACK, SF, RTC, SMEM, langue,
  zone, reset/NMI ;
- le bloc CD côté BIOS : authentification, lecture du disque et de l'IP,
  TOC/session, lecture de secteurs, lecture de fichiers ISO 9660, MPEG,
  erreurs et chronologie ;
- le pilote sonore du BIOS : état de la RAM sonore, vecteurs 68000, table du
  gestionnaire mémoire, interface de commandes, chargement de répertoire ;
- l'état vidéo et mémoire laissé par le BIOS : VDP1/VDP2, CRAM, VRAM, SCU,
  SCSP, sauvegarde interne, NVRAM, cartouche RAM 4 Mio si présente ;
- le pilote périphérique PER : manettes, ports, détection des dispositifs,
  réponses d'absence ;
- la compatibilité exploration/couverture, rejouez TAS, snapshot/clone,
  sauvegarde d'état et cibles natives recompilées.

Hors périmètre initial (à traiter comme applications du firmware, pas comme
services du BIOS) : le shell Sega Player, le lecteur CD, le lecteur Vidéo-CD,
les écrans de réglage et le gestionnaire de mémoire du BIOS. Ils peuvent être
ajoutés ensuite comme couche d'interface au-dessus des mêmes services, mais ne
doivent pas être nécessaires pour lancer un jeu. Le boot « complet » avec
animation et écran de sécurité reste étudié dans le lot H10 pour les captures
qui en dépendent.

### 1.3 Contraintes de clean-room

- Ne pas copier de code, de tables, de commentaires ni de documentation
  d'implémentation d'erings, Yabause, Ymir, Saturnus, BizHawk, Mednafen ou de
  tout autre émulateur.
- Sources autorisées : documentation matérielle publique Sega (manuels du
  SH-2/SH7604, specifications disque ST-040, documentation des puces), notre
  propre code et nos propres observations (traces de bus, captures DSY, sondes
  du runtime, journaux `SYNC.fr.md`), et des expériences écrites par nous.
- Les émulateurs de référence peuvent servir d'**oracles boîte noire** pendant
  le développement via `deepeel desync`/les sondes existantes, sans lecture de
  leur source et sans que leurs sorties soient recopiées dans le dépôt.
- Aucun fichier BIOS, dump complet de WRAM post-boot ou extrait de ROM BIOS
  n'entre dans le dépôt. Les fixtures de test sont synthétiques et générées à
  la construction (`tests/build_fixtures.py`).
- Un fait observé n'est pas une mesure matérielle. Toute affirmation de
  fidélité est reliée à une trace, un test ou une source documentaire.

---

## 2. Faits établis sur l'existant (20 décembre 2026)

### 2.1 Ce que fait le HLE actuel

- Le HLE Saturn vit dans `m0boy/targets/saturn/runtime/saturn_bios_hle.c`
  (804 lignes). Il contient `k_work_area[]` : 669 longwords d'état observé,
  dont du code SH-2 réel et des tables, injectés dans la WRAM-H aux offsets
  `$000–$AFC`.
- Deux profils existent : `jp-1.00` et `us-1.00a`. Ils modifient quelques
  longwords (chaîne de révision, résultats de boot, quelques pointeurs) et
  recopient l'en-tête System ID du disque dans la zone de travail.
- `saturn_hle_seed_profile()` fixe PC, SP, SR, VBR, GBR, le cache et l'horloge
  SMPC, puis `saturn_hle_seed()` recopie les tables. Le seed est aussi copié
  dans la table par défaut de `$00000600` pour `SYS_SETSINT`.
- Le runtime n'exécute un service HLE en C que pour quatre familles d'adresses :
  - `$000004C8` (chaîne `SYS_CHGSYSCK`/SMPC) ;
  - `$00001800` (init SCU) ;
  - `$0007D600` (`PER_Init`/init du pilote BUP) ;
  - `$0007D700 + 2n` (entrées BUP `n = 1..10`).
  Tout le reste des services présents dans l'instantané s'exécute comme du vrai
  code SH-2 depuis la WRAM-H. Les routines BIOS-ROM non hookées (par exemple
  `SYS_CHKMPEG` à `$00003174`, fill/copy `$000002AC/$02BC`, chargement du jeu
  `$00001C90`, helpers CD, routines de la table publique `$0005D8–$0005FC`)
  ne sont pas mappées : leur appel finit en `BAD_FETCH`.
- `saturn_bus.c` installe un `rts; nop` de 4 octets à l'adresse zéro et une
  petite table de pointeurs du pilote sonore. Il n'y a pas de ROM BIOS virtuelle.
- `saturn_image.c` effectue un quick-boot hôte : il place l'IP à `$06002000`,
  précharge le premier fichier racine ISO 9660 à l'adresse de première lecture
  (`$060002B0`) et copie les 256 premiers octets du secteur 0 à `$06000C00`.
  Le HLE ne charge donc pas le jeu par le service `sub_1C90` ; le chargeur le
  fait avant le démarrage.
- `saturn_cd_boot_hle()` initialise quelques registres du bloc CD au handoff ;
  `slave_hle_start()` place l'esclave sur `$06000250` ou en attente ; le son
  est partiellement simulé par `bios_stand_in()` et le chemin sonore de
  `saturn_devices.c`.
- Le « frozen state » n'a pas été retiré : le 11 décembre 2026, le fichier
  `src/platform/saturn/bios_hle.c` a été supprimé de `memscan` par `9eaac406`
  (« Saturn BIOS stand-in... come from m0boy »), mais le même fichier de
  804 lignes a été ajouté dans `m0boy` par `8bea39c`. Les branches
  `saturn-*` et les worktrees `m0boy-wt/{base,gpu,sh2,m68k}` contiennent toutes
  `k_work_area`. Le seul changement ultérieur (`18c715e`) ne touche que trois
  lignes d'accès au contexte SH-2.
- Les tests actuels : `tests/test_saturn_hle.c` (seed, profils, BUP, dates,
  format, tail-call SCU/SMPC, CD boot, RTC), `tests/test_saturn_bup.c`,
  `tests/test_saturn_cd.c`, `tests/test_saturn_native.c`, etc. Ils vérifient le
  comportement du seed et des hooks, pas l'absence de BIOS ni l'exhaustivité
  des services.

### 2.2 Observations de fidélité déjà connues

- Avec le HLE, Saturn Bomberman (US) et Clockwork Knight (US) atteignent le IP
  et le menu ; NiGHTS démarre sans BIOS (logo observé vers la trame 265,
  intro vers 1245, selon le journal de la reprise du 20 décembre).
- Pour Bomberman et Clockwork Knight, les profils `jp-1.00` et `us-1.00a`
  rendent la WRAM et les registres SH-2 identiques au handoff réel au même PC,
  mais la vidéo, le son et les échéances des périphériques restent différents
  de la fin du démarrage complet (MATERIEL.fr.md).
- Sur R-Type Leo, le HLE et le BIOS réel ne sont pas identiques à l'entrée du
  jeu : VRAM/CRAM laissées par le boot diffèrent (SYNC.fr.md).
- Sur Bomberman, les commandes CD du HLE et de BizHawk/Yabause diffèrent en
  chronologie ; le HLE ne modélise pas MPEG/filtres/sous-code ; certaines
  commandes CD sont comptées non traitées ; les délais `SEEK` dépendent d'un
  mode de compatibilité TAS.
- Les services BUP ont d'abord été partiels (lecture/écriture/format), puis
  complétés progressivement avec des quirks observés : dates à 366 jours,
  `SetDate` avec champs bruts, coût `BUP_Read` de 30 cycles/octet et +78 par
  frontière de bloc, formats de chaînes/continuation. Ces faits sont épinglés
  par `test_saturn_hle.c` mais restent liés au profil US.
- Le saut de trames du BIOS par le HLE (`dp_saturn_hle_skipped_frames`) est une
  table par émulateur d'enregistrement (par exemple 460 trames pour un film
  BizHawk 2.2.1), pas une propriété du BIOS HLE lui-même. Elle est fragile dès
  qu'une révision ou un film change.

### 2.3 Échecs et leçons

| échec / piège | leçon pour le refactor |
|---|---|
| Croire le frozen state supprimé parce que `memscan/src/platform/saturn/bios_hle.c` a été supprimé | vérifier le fichier réellement compilé et appelé dans `m0boy` ; un déplacement n'est pas un retrait |
| Charger IP et premier fichier par `saturn_image.c` | le HLE ne peut pas prétendre au boot intégral tant que le chargeur hôte contourne ses services ; séparer le chargement disque de l'émulation BIOS |
| Hooks C seulement pour les adresses ROM non présentes dans la WRAM | toute adresse publiée non hookée devient un `BAD_FETCH` ; il faut une table de services complète et une ROM virtuelle de secours |
| Instantané WRAM recopié depuis un dump | les données du BIOS et le code réel se retrouvent dans le dépôt ; les révisions non capturées ne marchent pas ; les différences de tables/vecteurs sont difficiles à auditer |
| Tables de pointeurs recopiées à la main | une seule valeur mal recopiée casse les jeux qui lisent un slot comme donnée ; générer par formules et descripteurs, tester chaque slot |
| No-op silencieux ou `BAD_FETCH` pour un service non implémenté | ajouter un diagnostic explicite et un inventaire verrouillé ; ne jamais laisser un service non résolu sans trace |
| `BUP_Write`/`Verify`/`Dir` partiels puis rustines par jeu | implémenter le format complet et tester chaînes/continuations/erreurs ; les quirks de date/timing appartiennent au profil de révision |
| Caler les timings de service sur un seul BIOS ou sur un émulateur | isoler les coûts observés par révision dans le profil ; garder la compatibilité TAS dans une couche séparée |
| Quick-boot et boot complet comparés sans aligner les phases | distinguer explicitement les deux modes et leurs trames sautées ; ne pas mélanger les preuves |

---

## 3. Architecture cible

### 3.1 Modules proposés

Créer un sous-répertoire `m0boy/targets/saturn/runtime/hle/` (ou des fichiers
`saturn_hle_*.c` dans `runtime/` si le CMake des cibles générées doit rester
simple) :

| module | responsabilité |
|---|---|
| `saturn_hle.h` | API publique : profil, init, dispatch, métriques, hooks d'observation |
| `saturn_hle_core.c` | état HLE par machine, table de services, adresses magiques, trap avant fetch, facturation des cycles, drain des événements |
| `saturn_hle_profile.c` | registre des révisions, sélection automatique/explicite, descripteurs symboliques |
| `saturn_hle_boot.c` | séquence de boot, validation IP/disque, région, pose de l'état de passation, chargement du jeu |
| `saturn_hle_mem.c` | génération de la zone de travail, tables VBR/priorités/sémaphores, ROM BIOS virtuelle, chaînes et données de révision |
| `saturn_hle_sys.c` | services `SYS_*` et routines d'aide (fill/copy, IST, CHGUIPR, CHGSCK, CHKMPEG, etc.) |
| `saturn_hle_intc.c` | stubs SH-2 générés, dispatcher SCU, VBR maître/esclave, on-chip, esclave |
| `saturn_hle_per.c` | `PER_Init`, table des 11 emplacements, état du pilote, ports/manettes |
| `saturn_hle_bup.c` | bibliothèque BUP complète et format de sauvegarde interne/externe simulé |
| `saturn_hle_cd.c` | interface BIOS du bloc CD, authentification, chargement IP/jeu, MPEG, ISO 9660 |
| `saturn_hle_sound.c` | état RAM sonore/68000, pilote sonore synthétique et gestionnaire mémoire |
| `saturn_hle_smpc.c` | séquence de boot SMPC, INTBACK, RTC/SMEM, langue/zone, reset/NMI |
| `saturn_hle_devices.c` | état initial VDP1/VDP2/CRAM/VRAM/SCU/SCSP/DMAC/caches et cartouche RAM |
| `saturn_hle_rom.c` | fenêtre BIOS ROM virtuelle : réponses aux lectures, sentinelles, adresses de service |
| `saturn_hle_trace.c` | événements de service (`SAT_EV`), compteurs, auto-test d'inventaire |

Le fichier `saturn_bios_hle.c` est supprimé à la fin du lot H10, après que
tous les appelants et tests ont migré. Pendant la transition, l'ancien chemin
reste disponible derrière un commutateur de développement (jamais par défaut)
pour comparer les deux implémentations, mais aucun nouvel appelant ne doit
l'utiliser.

### 3.2 Dispatch des services

Deux mécanismes complémentaires, tous deux sans BIOS :

1. **Adresses magiques de service** dans une plage réservée, par exemple
   `$A0000000–$A0000FFF`, avec une entrée par service/alias. Le bus ne mappe pas
   cette plage. Avant tout fetch, `sh2.c` (chemin interprété **et** chemin
   généré/natif) reconnaît la page quand le HLE est actif et appelle le service
   en Go/C du runtime. Les registres, `PR`, `SR` sont exactement ceux d'un
   appel `JSR` normal ; le retour fait `PC := PR`, sans exécuter d'opcode à
   l'adresse magique. Le service lit R4–R7 et la pile via le bus, écrit le
   résultat dans R0, et peut poser `PR` pour les services qui réorientent le
   retour (init esclave, tail-call).
   - Le contrôle de plage est hors du chemin chaud quand le HLE est inactif
     (drapeau par machine) et une seule comparaison de page quand il est actif.
   - Les alias cache-through/P0/P1 sont canonisés avant comparaison ; il n'y a
     pas de service exécutable par un fetch non canonique.
2. **Stubs SH-2 réels émis au boot** pour les chemins qui ne peuvent pas
   revenir par `PC := PR` :
   - `RTE; NOP` par défaut ;
   - halte fatale pour les vecteurs 4, 6, 9, 10 ;
   - trampolines SCU de 6 octets par vecteur (40–41, 43–4D, 50–5F) et
     H-Blank-IN 42, branchement vers un dispatcher commun ;
   - dispatcher qui sauvegarde/restaure R0–R7, GBR, PR, applique SR et le
     masque IMS, appelle le handler utilisateur installé, met à jour IST/AIACK,
     puis `RTE` ;
   - boucle de halte de l'esclave.
   Les instructions sont émises symboliquement depuis le manuel SH-2 (pas de
   blobs binaires copiés d'une ROM), à des adresses fournies par le profil de
   révision. Un test vérifie chaque mot émis.

Chaque service est décrit dans une **table de services** :
`{ id symbolique, adresse magique, convention d'appel, handler, coût/cycles,
  validation des arguments, politique d'observation }`.
La table est complète : tout emplacement publié dans l'état de passation pointe
soit vers un service, soit vers un stub généré, soit vers une donnée déclarée.
Une entrée manquante fait échouer un test d'inventaire au démarrage et produit
un diagnostic `[HLE] service non résolu` en exploration.

### 3.3 ROM BIOS virtuelle et état de passation

Aucun octet d'une image BIOS n'est présent. `saturn_hle_rom.c` répond aux
lectures et aux fetch dans la fenêtre BIOS comme le ferait la ROM pour les
données observables :

- tables de vecteurs, table publique, constantes de révision et chaînes
  dérivées de la spécification et du profil (voir 3.4) ;
- instructions des stubs générés (RTE, haltes, trampolines, dispatcher) ;
- sections non utilisées : lecture ouverte (`$FF`/valeur documentée) ou zéro
  cohérent avec le matériel, jamais de tableau de code copié ;
- un fetch dans une zone BIOS sans handler déclaré ne tombe pas en
  `BAD_FETCH` silencieux : il déclenche le service de diagnostic « adresse
  BIOS non publiée » et suit une politique déclarée par le profil (no-op
  documenté ou arrêt annoté). Toute politique d'arrêt est vérifiée par test.

L'état de passation est construit par `saturn_hle_boot.c` à partir de :

1. du profil de révision (règles, constantes, adresses symboliques, quirks) ;
2. de l'en-tête System ID de l'IP (adresses, taille, zone, version de disque,
   ID matériel) ;
3. de l'état NVRAM/RTC/langue fourni par l'hôte ou par le TAS ;
4. de l'état des périphériques après la séquence de boot (CD, SMPC, VDP,
   SCU, SCSP, sauvegarde, RAM carte).

Le résultat est écrit via les chemins d'accès mémoire observés (pas
`saturn_poke` direct sur l'état) afin que les sondes de couverture, les
journaux d'événements et les vérifications de temps restent cohérents.

### 3.4 Profils de révision

Un profil est un **descripteur déclaratif**, pas un dump. Il contient :

- identifiant (`jp-1.00`, `us-1.00a`, `eu-1.00`, …), ensemble de régions/zone,
  chaînes de version/date/constructeur synthétisées en ASCII par le code ;
- carte symbolique des emplacements publiés (identifiant de service + adresse
  observable si le jeu relit la valeur comme donnée) ;
- valeurs initiales des tables calculables (VBR, priorités SCU, masques,
  vecteurs par défaut, tables de sémaphores) via formules et exceptions
  scalaires ;
- état initial des puces à la passation (latches SCU, registres VDP, SMEM,
  état du bloc CD, registres sonores, valeurs du périphérique PER) ;
- comportement du boot : règles de validation de région/disque, formatage
  de la sauvegarde, commandes SMPC/CD émises, valeurs de main ;
- quirks de service observés (débordements de dates, coûts de cycles, erreurs
  de bord, ordre d'accès) ;
- métadonnées de preuve : date, méthode d'observation, suite de tests qui
  valide ce profil (sans contenu de BIOS).

Le registre est la **source unique** de toutes les différences de révision.
Aucun `#if` par révision, aucun offset codé en dur hors du profil. Les profils
sont sélectionnés par :

- `--bios-hle <id>` ou variable d'environnement explicite ;
- sinon, détection depuis l'en-tête du disque (codes de zone) et les
  métadonnées TASVideos quand le film en impose une ;
- sinon, profil de famille par défaut explicitement nommé dans le diagnostic
  (`auto -> us-1.00a`) ; une zone inconnue ou un disque douteux produit un
  avertissement, jamais un choix silencieux.

La couverture de **toutes les révisions** est un critère de sortie : le tableau
des révisions connues (JP, US, EU, autres zones/versions officielles) est
maintenu dans ce document avec, pour chacune, l'état du profil et les preuves.
Toute nouvelle révision découverte entre dans le registre par des faits
observés et des tests synthétiques ; elle n'exige ni dump embarqué ni code
spécifique.

### 3.5 Gestion du temps, des accès et de l'observation

- Les services effectuent leurs accès mémoire et registres via les primitives
  du bus/runtime qui facturent les cycles et tickent les périphériques dans le
  même ordre que le BIOS réel. Une écriture visible ne doit pas contourner ces
  primitives.
- Un service atomique peut durer plusieurs dizaines/centaines de cycles
  (exemple observé : `BUP_Read` 30 cycles par octet plus 78 par frontière de
  bloc). Le noyau découpe la facturation sur les échéances d'événements
  (`saturn_next_event`/`saturn_devices_tick`) pour ne pas déplacer une IRQ ou
  un DMA. Les frais par défaut viennent du profil ou d'une table de coûts par
  service ; les devs mesurent avec des traces réelles et consignent la preuve.
- Les accès mémoire d'un service doivent apparaître dans l'ordre exact et avec
  la bonne largeur/alignement. Les lectures/écritures `byte/word/long` via les
  alias cache/cache-through et WRAM-L/H sont testées.
- En mode exploration/couverture, les accès HLE ne créditent jamais d'octets
  de ROM BIOS inexistants ; ils émettent les événements appropriés
  (`SAT_EV`/journal) et ne perturbent ni les fourches ni les états sauvegardés.
  Le hash d'état inclut l'état HLE (profil, services appelés de façon
  observable, compteurs si exportés) de manière stable.
- Interpréteur et natif recompilé doivent produire le même état : le contrôle
  du PC de service précède tout chargement de mot et toute région générée
  sort au PC de service.

---

## 4. Inventaire exhaustif des fonctionnalités à couvrir

Chaque ligne devient un identifiant de service/structure avec test dédié.
L'inventaire part de nos propres journaux et de la documentation Sega ; il doit
être complété par une campagne de relevé des appels réellement publiés
(lot H0), sans extraire de contenu BIOS dans le dépôt.

### 4.1 Démarrage et passation

- reset maître/esclave : PC/SP depuis vecteurs, SR, VBR, GBR, cache (CCR=01),
  BCR/WCR/MCR/caches, état BSC et on-chip ;
- séquence de boot : ordre des commandes SMPC, initialisation SCU/DMA/timers,
  initialisation VDP1/VDP2/CRAM/VRAM, son/68000, CD, sauvegarde ;
- lecture de l'IP (16 secteurs bruts), validation de l'en-tête System ID,
  contrôle de taille/zone/type de disque, écran de sécurité et contournement
  documenté, région ;
- chargement du 1er fichier racine / File ID 2 à l'adresse de première lecture
  (WRAM-H ou WRAM-L), gestion des tailles et erreurs ;
- copie des 256 octets du secteur 0 à `$06000C00`, bloc System ID dans
  `$060002A0..$060002BF`, pointeurs de pile maître/esclave ;
- état de passation complet : PC `$06002100`, R0–R15, PR, SR, VBR, GBR,
  MACH/MACL, CCR, registres non-cachés et état mémoire observable ;
- modes de boot : direct (sans animation) avec table de trames sautées par
  profil/émulateur d'enregistrement ; boot complet (phases d'animation/écran de
  sécurité) pour les captures qui en dépendent ;
- disques non-jeux (audio, données sans IP) : comportement BIOS documenté et
  erreurs, pas de crash.

### 4.2 Services système et routines BIOS publiées

Inventaire à verrouiller dans la table de services ; comprend a minima :

- `SYS_SETUINT`, `SYS_GETUINT` : index de vecteur, écriture/lecture de la table
  de handlers utilisateur, substitution du handler par défaut quand 0 ;
- `SYS_SETSINT`, `SYS_GETSINT` : table VBR, handler 0 → table de défauts de la
  ROM virtuelle, bornes SH-2 ;
- `SYS_TASSEM`, `SYS_CLRSEM` : sémaphores en RAM de travail, accès non caché
  partagé entre CPU, valeur `$80`/`0`, visibilité inter-CPU ;
- `SYS_SETSCUIM`, `SYS_CHGSCUIM` : registre IMS write-only, ombre `$06000348`,
  propagation IST/AIACK, masquage des sources ;
- `SYS_CHGSYSCK` : mode d'horloge 320/352, chaîne SMPC (`RESDISA`, `SSHOFF`,
  `SNDOFF`, `CKCHG`), reset VDP2/SCSP, reset SCU/DMA/timers, tail-call
  `SYS_CHGSCUIM`, réponses de registres et ordre temporel ;
- `SYS_CHKMPEG` : authentification MPEG (`E0/E1`), état laissé au bloc CD,
  codes de retour, présence/absence de carte selon le profil ;
- `SYS_GETSYSCK` et lecture directe de `$06000324` (donnée, pas un pointeur) ;
- routines d'aide : fill/copy `sub_02AC`/`sub_02BC` (table de compteurs/
  destinations/sources, avance de R0), clear IST `$06000664`, `SYS_CHGUIPR`
  (copie de 32 longwords vers la table priorité/masque, mise à jour registres),
  `sub_1C90` (chargement du jeu), helpers CD BIOS, init région `sub_1A18`,
  init SMPC `sub_04C8`, remise à zéro GBR `sub_1800` ;
- table publique BIOS-ROM `$0005D8–$0005FC` : init registres matériels, upload
  de police/écran de sécurité, dessin de texte, soft reset, décompression
  LZSS `sub_1F04` ; chaque entrée a un comportement défini (service réel ou
  no-op documenté avec preuve d'inobservabilité) ;
- fonctions internes appelées par l'IP ou les jeux et découvertes par relevé :
  toute adresse publiée dans `$06000200–$06000B00` et toute entrée de la table
  publique de la ROM doit être classée (service, stub, donnée, inatteignable
  avec preuve).

### 4.3 Interruptions, exceptions et on-chip

- tables VBR maître (`$06000000`) et esclave (`$06000400`) par vecteur, y
  compris vecteurs NMI/exception et valeurs par défaut de `SYS_SETSINT` ;
- handlers de défaut : `RTE; NOP`, halte fatale pour 4/6/9/10, comportement
  des vecteurs non implémentés ;
- stubs SCU et dispatcher : sauvegarde/restauration complète de l'état
  appelant, application de SR/IMS, mise à jour de l'ombre IMS, écriture IST
  (W1C), AIACK conditionnel, ordre des opérations, profondeur d'imbrication ;
- table priorité/masque par vecteur (formule/profil) et son utilisation par le
  dispatcher ;
- on-chip des deux SH-2 : INTC (ICR/IPRA/IPRB/VCRA–D/VCRWDT/VCRDMA0/1/VCRDIV),
  FRT (TIER, FTCSR, FRC, OCR, TCR, TOCR, ICI/OCI/OVI), WDT, DMAC, DIVU, BSC,
  cache et CCR ; état initial exact à la passation et réponses aux
  déclenchements MINIT/SINIT ;
- NMI et réveil : vecteur NMI, requête SMPC, chemin de reset ;
- init de l'esclave : maintien en reset, SSHON/SSHOFF, handshake `2RDY`/`2RDS`,
  VBR, CCR, SR, SP, point d'entrée, boucle de halte, réception d'IRQ en halte,
  cohérence des mémoires partagées.

### 4.4 PER et bibliothèque BUP

- `PER_Init` : zones tampon acceptées (WRAM-H, WRAM-L, RAM sonore, VRAM VDP1),
  table des 11 emplacements, pointeur de tampon de travail, marqueurs d'état
  du pilote, configuration initiale `BupConfig`, registres de sortie R4/R5 ;
- emplacement 0 : ré-init/relocalisation idempotente, inscription
  `$06000354` ;
- emplacements 1–10 : `BUP_SelPart`, `BUP_Format`, `BUP_Stat`, `BUP_Write`,
  `BUP_Read`, `BUP_Delete`, `BUP_Dir`, `BUP_Verify`, `BUP_GetDate`,
  `BUP_SetDate` ;
- format disque interne : 32 Kio, 512 blocs de 64 octets, magie
  `BackUpRam Format` ×4, bloc 1 réservé, entrées de répertoire, listes de blocs
  dans l'entrée et pages de continuation, queue de fichier dans l'entrée,
  chaînes croisées/cycles, blocs réclamés, allocation, tailles maximales,
  `datasize`/`datanum`/blocs libres ;
- codes d'erreur `0..8`, `BUP_FOUND` avec écrasement, `BUP_NO_MATCH`,
  `BUP_BROKEN`, propagation des erreurs de préparation, comportement sur
  pointeurs invalides/alignés et sur `R6 = 0`, tampons hors RAM ;
- dispositifs non internes : `R4 = 1` (série) et `R4 = 2` (cartouche A-bus)
  retournent le code d'absence/protection documenté, sans accès mémoire ;
  cartouche RAM 4 Mio distincte si configurée ;
- dates : minutes depuis 1980-01-01, années bissextiles et années 2100,
  weekday, débordements, jour 366, validation mois/jour/heure, comportement
  exact par révision ;
- coûts de cycles et ordre des octets lus/écrits pour les chemins BUP, y
  compris transferts longs et franchissement de blocs ;
- tampon par entrée à `driver_base+$78`, champs d'état du pilote, formats
  attendus par les jeux qui appellent slot 3/5 directement.

### 4.5 Bloc CD, disque et authentification

Le HLE BIOS doit couvrir l'interface BIOS du bloc CD, en s'appuyant sur le
modèle de périphérique `saturn_cd.c` (qui reste le propriétaire des registres,
de la file de commandes et du temps du bloc) :

- remise à zéro du bloc, HIRQ/masque/CR1–CR4, FIFO de données, CMOK/DRDY et
  interruptions EXT0/SCU ;
- commandes du BIOS/boot et des jeux : Get Status, Get Hardware Info, Get TOC,
  Get Session Info, Initialize, End Data Transfer, Play Disc, Seek, Scan,
  Get Subcode, Set/Get Connection, filtres/sélecteurs, Get Buffer Size, Get
  Sector Number, Calculate/Get Actual Size, Get Sector Info, Get Sector Data,
  Delete Sector Data, Get-Then-Delete, file system 70–75 (Change Directory,
  Read Directory, Get File System Scope, Get File Info, Read File, Abort File),
  authentification/MPEG `E0/E1` et commandes MPEG utilisées par le BIOS/les
  jeux ;
- états BUSY/SEEK/PLAY/PAUSE, livraison des secteurs, fins de flux, erreurs
  (EHST, DRDY, PEND, EFLS, CSCT), délais matériels et mode de compatibilité TAS
  clairement séparé ;
- lecture des secteurs bruts pour l'IP (16 secteurs, en-tête IP), lecture des
  fichiers ISO 9660 (File ID 2 et autres), cache/lecture depuis CUE/BIN/CHD,
  pistes audio et Mode 2 le cas échéant ;
- validation de disque/sécurité/région et messages d'erreur visibles ;
- MPEG : authentification toujours cohérente avec la présence déclarée de la
  carte, état du bloc après `SYS_CHKMPEG`, décodage/stockage si la carte est
  activée par le profil ou l'option utilisateur.

### 4.6 SMPC, horloge, NVRAM et sauvegarde

- commandes SMPC complètes utilisées par le BIOS et les jeux : `MSHON`,
  `SSHON`, `SSHOFF`, `SNDON`, `SNDOFF`, `CDON`, `CDOFF`, `RESENAB`, `RESDISA`,
  `SYSRES`, `CKCHG352`, `CKCHG320`, `SETTIME`, `SETSMEM`, `INTBACK`,
  `NMIREQ` et commandes d'état/config ;
- machine d'état INTBACK (étapes, formats, ports 1/2, périphériques, relâche
  SF, CONTINUE/BREAK, VBlank, statuts), écho OREG0–OREG31 ;
- RTC (`SETTIME`/lecture INTBACK), `SETSMEM`, langue, zone, `RESD`/`ST`/`RESD`
  drapeaux, persistance NVRAM et formatage initial de la sauvegarde ;
- reset système et NMI, interaction avec le CPU maître/esclave, le son et le
  bloc CD ;
- ordre et durée des commandes de boot (par exemple `RESDISA`, `CKCHG*`,
  `INTBACK`, `RESENAB`, `SSHON`), et drapeaux observés `smpc_done`/`sf`.

### 4.7 Son, 68000 et mémoire sonore

- état de la RAM sonore et des vecteurs 68000 à la passation ;
- pilote sonore du BIOS : table du gestionnaire mémoire aux adresses publiées,
  interface de commandes (`$700`), chargement de répertoire, remise à zéro
  `SNDOFF`/`SNDON`, interaction avec le 68000 émulé ;
- si le pilote doit être exécuté : programme 68000 **écrit par nous** à partir
  de la spécification et des traces, couvrant les commandes et le service
  mémoire observés ; aucun octet du driver BIOS n'est recopié ;
- si le pilote est simulé en HLE côté son : même contrat observable (lectures/
  écritures en RAM sonore, période, IRQ, réponse aux commandes), testé contre
  le comportement documenté ;
- distinction explicite entre les limites du périphérique SCSP/DSP (hors HLE
  BIOS) et les fonctionnalités du BIOS sonore.

### 4.8 État des puces et registres à la passation

- VDP1 : registres, commandes/fin de commande, buffers, état d'effacement ;
- VDP2 : registres, CRAM, VRAM, modes vidéo, résolution, PAL/NTSC, couches ;
- SCU : tous les registres DMA, timers, DSP, A-bus, latches et échéances ;
- SCSP : registres, RAM sonore, timers, IRQ, état du 68000 ;
- DMAC/caches/BSC des SH-2 : registres et état de cache non initialisé ou
  purgé selon la révision ;
- sauvegarde interne formatée/vide, cartouche RAM 4 Mio optionnelle, NVRAM ;
- chaque valeur est produite par une règle du profil ou la séquence de boot,
  pas par une recopie de dump ; les valeurs non documentées sont marquées
  « ouvertes » et testées pour leur stabilité, pas inventées comme matérielles.

---

## 5. Lots de travail

Chaque lot se termine par ses tests verts, une note datée dans ce document
(faits/échecs) et, si le comportement visible change, la mise à jour de la
version du projet et de `docs/GB-HISTORIQUE.fr.md` (règle AGENTS). Les lots
sont conçus pour être exécutés dans l'ordre, avec des branches/worktrees pour
ne pas perturber les travaux de synchronisation en cours.

### H0 — Inventaire et socle de preuve

- établir la matrice complète des emplacements publiés : table système,
  pointeurs de routines BIOS-ROM, table publique, pointeurs PER/BUP, tables
  d'interruption, vecteurs on-chip, pointeurs sonores ; chaque entrée reçoit un
  identifiant symbolique et un état (service/stub/donnée/absent) ;
- lister les révisions officielles connues et les zones ; décrire pour chacune
  les faits observés disponibles et les lacunes ;
- poser les fixtures synthétiques (IP, disque ISO 9660 minimal, réponses CD,
  sauvegardes) dans `tests/build_fixtures.py` ; aucun BIOS/ROM ;
- ajouter un test d'inventaire qui échoue si un emplacement publié n'est pas
  classé.
- **Sortie** : matrice dans ce fichier, fixtures, test d'inventaire (peut
  démarrer rouge/documenté).

### H1 — Infrastructure runtime et dispatch

- créer `saturn_hle_core.[ch]`, `saturn_hle_rom.[ch]`, `saturn_hle_profile.[ch]` ;
- plage de service magique, table de handlers, API de service et d'arguments,
  trap avant fetch dans `sh2.c` (interpréteur et natif), facturation des cycles
  et découpage des événements ;
- ROM BIOS virtuelle avec réponses de données, stubs symboliques, politique
  d'adresse inconnue ; pas de `BAD_FETCH` sur service publié ;
- descripteur de profil et registre minimal (`us-1.00a`, `jp-1.00` en
  traduction du comportement existant pour commencer la migration, sans
  conserver de données BIOS) ;
- tests : trap/retour `PC := PR`, préservation des registres, alias de cache,
  interactions avec fork/state hash, mode sans HLE neutre.
- **Sortie** : un service factice passe par le trap en interprété et en natif ;
  table d'inventaire branchée.

### H2 — Boot, zone de travail et profils

- écrire `saturn_hle_boot.c` et `saturn_hle_mem.c` : génération de toute la zone
  de travail par formules/tables de profil ; suppression progressive de
  `k_work_area` ;
- implémenter la sélection de profil (explicite, zone de disque, métadonnée
  TAS) et l'état de passation initial (CPU, caches, VBR, piles, GBR, SR) ;
- porter les deux premiers profils sur la nouvelle description puis ajouter
  les révisions suivantes selon les faits disponibles ;
- séparer le boot direct du boot complet ; table des trames sautées par
  profil/émulateur, sans constante universelle ;
- tests : boot synthétique pour chaque profil, état attendu dérivé du profil,
  aucun accès à une image BIOS (`bios == NULL`), absence de `k_work_area`.
- **Sortie** : un jeu synthétique (IP+petit programme) atteint le point d'entrée
  et exécute un service système sans aucun octet BIOS ; tous les profils
  déclarés au H0 ont un test.

### H3 — Services système et routines publiées

- implémenter `saturn_hle_sys.c` : services système et routines d'aide listés
  en 4.2 ;
- reproduire en particulier les effets de `SYS_CHGSYSCK`, `SYS_INITSCU`/
  `sub_1800`, `SYS_SETSCUIM`/`CHGSCUIM`, `SYS_CHGUIPR`, `IST clear`,
  `SYS_CHKMPEG`, fill/copy, `sub_1C90` et le chargement de jeu ;
- stubs/no-ops documentés pour les routines restantes de la table publique, avec
  tests de non-régression et compteur de diagnostic ;
- tests par service : arguments, registres modifiés, mémoire, ordre/coûts de
  bus, valeurs de retour, cas limites et révision.
- **Sortie** : chaque emplacement classé « service » du H0 a un test comportant
  au moins un cas nominal, un cas d'erreur et un cas de révision.

### H4 — Interruptions, exceptions, on-chip et esclave

- générer les stubs SH-2 (RTE, haltes, trampolines, dispatcher, boucle de
  l'esclave) via un émetteur symbolique testé mot à mot ;
- peupler VBR maître/esclave, tables priorité/masque, tables par défaut et
  handlers à partir du profil ;
- implémenter l'état on-chip et la séquence d'init FRT/DMAC/WDT/DIVU/BSC/cache
  des deux CPU ; valider les réponses aux IRQ/FRT/DMAC ;
- implémenter les phases de démarrage de l'esclave et ses chemins de halte ;
- tests : chaque vecteur, niveau de masque, imbrication, IST/AIACK, NMI,
  exception fatale, reset esclave, handshake maître/esclave.
- **Sortie** : scénarios d'IRQ synthétiques (maître et esclave) identiques en
  interprété/natif ; tous les vecteurs publics résolus.

### H5 — PER et BUP complets

- `saturn_hle_per.c` : init, table 11 emplacements, zones tampon étendues,
  état du pilote, réponses de `PER_Init`, dossier de travail ;
- `saturn_hle_bup.c` : format complet, toutes les opérations et erreurs,
  chaînes et continuations, dates et quirks par profil, coûts de cycles ;
- tests : format/stat/écriture/lecture/vérification/effacement/répertoire,
  fichiers minuscules et maxima, chaînes corrompues/cycles/blocs réclamés,
  pointeurs invalides, tampons en WRAM-H/L/RAM sonore/VRAM VDP1, dispositifs
  non internes, calendrier et coûts.
- **Sortie** : aucune opération BUP ne tombe en code non mappé ; tests de
  propriétés (tout fichier écrit est relu et vérifié, erreurs cohérentes,
  allocation sans chevauchement).

### H6 — Bloc CD, disque, ISO 9660, MPEG et sécurité

- compléter l'interface BIOS du bloc CD au-dessus de `saturn_cd.c` :
  commandes, sélecteurs/filtres, file, statuts, TOC/session, lecture/erreurs,
  fichiers 70–75, authentification/MPEG ;
- intégrer `sub_1C90`, chargement IP/File ID 2, validation IP/région et
  contournement documenté de l'écran de sécurité ;
- assainir les chemins rapides (délais `SEEK`/`Play`, compatibilité TAS
  séparée) et documenter chaque écart observé ;
- tests : fixtures synthétiques de disques (TOC, sessions, fichiers, pistes
  audio, erreurs, Mode 2), séquences de boot CD, commandes par code, ordre bus,
  interruptions EXT0, chargement en WRAM-H/L, MPEG présent/absent.
- **Sortie** : un disque synthétique avec IP et fichier de jeu boote et exécute
  un service de fichier ; aucune commande du chemin BIOS n'est non traitée
  silencieusement.

### H7 — SMPC, RTC/NVRAM et son

- `saturn_hle_smpc.c` : séquence de boot, machine INTBACK complète, SF,
  commandes, reset/NMI, RTC/SMEM/langue/zone, persistance et formatage ;
- `saturn_hle_sound.c` : état de la RAM sonore, vecteurs et programme 68000
  synthétique/contrat de commandes, gestionnaire mémoire du BIOS sonore ;
- tests : commandes SMPC une par une, INTBACK multi-étapes et formats, SF et
  IRQ, RTC (dates limites, fuseaux/horloge absente), reset/NMI, NVRAM
  aller-retour, chargement de répertoire sonore et réponses aux commandes ;
- **Sortie** : boot synthétique avec séquence SMPC/INTBACK complète et son
  initialisé ; aucune dépendance à un état figé.

### H8 — État des puces et suppression des raccourcis hôtes

- `saturn_hle_devices.c` : état VDP1/VDP2/CRAM/VRAM/SCU/SCSP/DMAC/cartouche
  selon le profil et le boot ; comparaison des états à la passation avec les
  observations disponibles ;
- supprimer le préchargement implicite de `saturn_image.c` (IP/jeu/secteur 0)
  ou le déplacer derrière une option de compatibilité, le HLE assurant le
  chargement par ses services ; adapter `saturn_image.c` pour ne fournir que
  l'accès brut au disque ;
- harmoniser les chemins `saturn_host`, `deepeel saturn explore/play`,
  `--bios-handoff` (BIOS réel) et HLE ; `--bios-handoff` reste un outil de
  mesure distinct ;
- tests : boot depuis un CUE/CHD/ISO synthétique sans préchargement hôte ;
  comparaison des deux chemins (sans préchargement vs option) ; état des puces
  par profil.
- **Sortie** : `saturn_image.c` ne contient plus de logique BIOS ni de
  préchargement de fichier de jeu requis par le boot.

### H9 — Native, exploration, désync et performance

- vérifier que le trap de service et les stubs fonctionnent sur les cibles
  recompilées/natives (`saturn_host`, cibles générées) et que le chemin sans
  HLE n'a aucun surcoût ;
- intégrer les événements/diagnostics HLE dans `deepeel` sans polluer les
  captures ; vérifier clone, fork de couverture, snapshots, sauvegarde d'état,
  reprise de campagne et `--unbounded` ;
- mettre à jour les tables de saut de trames TAS par profil et émulateur ;
  vérifier replays et `dp_saturn_hle_skipped_frames` ;
- mesurer le coût du HLE sur NiGHTS/Bomberman/Clockwork Knight et consigner les
  observations ;
- tests : `test_saturn_native`, parité interprété/natif à 60 M/200 M/600 M,
  DSY identique entre modes, tests de couverture et de hash d'état.
- **Sortie** : aucune régression des suites Saturn/SH-2 ; parité native et
  interactivité ; docs de perf mises à jour.

### H10 — Qualification toutes révisions, retrait du frozen state et docs

- compléter/valider le registre de toutes les révisions officielles ;
  ajouter les profils manquants et les preuves associées (sans contenu BIOS) ;
- supprimer `saturn_bios_hle.c`/ancien seed et toutes références
  (`CMakeLists`, tests, hôtes, générateur de cibles) ;
- mettre à jour la documentation utilisateur et de travail :
  `docs/platform/saturn/{README,MATERIEL,NATIF,PLAN-NATIF,SYNC,RECOMPILATION}.fr.md`,
  `docs/GB-HISTORIQUE.fr.md`, ce `HLE.md` (journal daté) et la version du
  projet ;
- exécuter la campagne complète : `ctest --test-dir build --output-on-failure`,
  tests de révision, tests natifs, campagnes de couverture, replays TAS et
  comparaisons de captures disponibles ;
- **Sortie** : fonctionne sans aucun fichier BIOS sur tous les profils testés ;
  aucun octet BIOS dans le dépôt ; documentation et matrice de couverture à
  jour.

---

## 6. Stratégie de tests et de preuves

### 6.1 Niveaux de test

1. **Unitaires de service** (C, `tests/test_saturn_hle.c` remanié ou
   `test_saturn_hle_*.c`) : convention d'appel, registres, piles, ordre et
   largeur des accès, cache-through, retours, cas d'erreur, coûts.
2. **Générateurs de tables/profils** : chaque profil produit une carte de
   services et des tables déterministes ; test d'inventaire exhaustif
   (service/stub/donnée) ; aucun pointeur non résolu.
3. **Tests de boot synthétique** : IP et disque générés par
   `tests/build_fixtures.py`, programme invité qui appelle chaque service,
   vérifie les retours et l'état, avec `s->bios == NULL`. Un cas par profil de
   révision ; le même fixture ne doit pas dépendre d'undump.
4. **Intégration périphériques** : BUP/PER, CD/ISO/MPEG, SMPC/INTBACK/RTC,
   interruptions/on-chip/esclave, son/68000, VDP/SCU/SCSP.
5. **Parité interpréteur/natif** : dumps d'état `hle × interp × natif` à
   60 M, 200 M et 600 M pas (procédure existante du plan natif), comparaison
   champ par champ et hash ; toute divergence est localisée au premier pas.
6. **Replay et désync** : replay TAS avec le HLE après table de saut de trames ;
   comparaison `deepeel desync` HLE vs BIOS réel sur les domaines documentés
   avec filtres justifiés ; vérifier que les écarts connus ne grossissent pas.
7. **Exploration/couverture** : deux côtés des conditionnels, fork/clone,
   états HLE stables, aucune provenance ROM fantôme créditée, `--unbounded` ne
   fuit pas ; tests `test_core`/`test_coverage` restent verts.
8. **Fuzz et robustesse** : arguments aléatoires de services (pointeurs hors
   RAM, tailles énormes, chaînes BUP cycliques, commandes CD inconnues) sans
   boucle infinie ni corruption ; les limites sont des retours documentés ou
   des diagnostics, jamais des crashs.
9. **Tests de régression historiques conservés** : les quirks déjà épinglés
   (dates BUP, `BUP_Read` 30/78, format BUP, `CHGSYSCK`, tail-call SCU, etc.)
   restent couverts, mais rattachés au profil et à la source d'observation.

### 6.2 Oracles de développement

- Les images BIOS réelles et les dumps de handoff fournis par l'utilisateur
  restent **hors dépôt**, dans `output/` ou un répertoire local ignoré.
- On peut exécuter un boot BIOS réel avec `--bios` / `--bios-handoff` pour
  relever des faits et comparer à la machine HLE pendant le développement.
  Seuls les tests synthétiques et les faits scalaires documentés entrent dans
  le dépôt.
- Toute nouvelle règle de profil est justifiée par : la documentation Sega, une
  trace de bus/DSY locale, ou un test synthétique ; « X fait comme ça » sans
  preuve n'est pas accepté.
- Les comparaisons à des émulateurs tiers se font en boîte noire via les
  sondes/`desync` existants, sans lire ni recopier leur source.

### 6.3 Commandes minimales de vérification

```sh
cmake -G Ninja -B build . -DBUILD_TESTS=ON
ninja -C build
ctest --test-dir build --output-on-failure
```

Puis, selon le lot : tests Saturn ciblés (`test_saturn_hle`, `test_saturn_bup`,
`test_saturn_cd`, `test_saturn_native`, `test_saturn_scu_dma`,
`test_saturn_slave`, …), diff natif/interprété, replay TAS et captures DSY.
Aucun test ne doit exiger une ROM ou un BIOS dans le dépôt.

---

## 7. Journal des faits, échecs et mises à jour

Format : entrée datée, faits observés de l'outil séparés des hypothèses, tests
ajoutés, échecs conservés pour éviter de les répéter.

### 2026-12-20 — état initial du chantier

Faits :

- Le HLE Saturn compilé est `m0boy/targets/saturn/runtime/saturn_bios_hle.c`
  (804 lignes, `k_work_area` de 669 longwords), avec seulement quatre familles
  de hooks C dans `sh2.c` (`$4C8`, `$1800`, `$7D600`, `$7D700+2n`).
- Le fichier a été déplacé de `memscan/src/platform/saturn/bios_hle.c` vers
  `m0boy` le 11 décembre 2026, pas supprimé ; toutes les branches/worktrees
  Saturn examinées le contiennent encore.
- `saturn_image.c` précharge IP + premier fichier racine + secteur 0 et
  `saturn_bios_hle.c` injecte un état post-boot observé ; le HLE n'est donc pas
  autonome pour le chargement du disque.
- Écarts connus HLE vs BIOS réel : état vidéo/son/échéances (Bomberman,
  Clockwork Knight), entrée de jeu R-Type Leo, chronologie des commandes CD,
  services BUP initialement partiels, limites du bloc CD (MPEG/filtres/
  sous-code), saut de trames TAS dépendant de l'émulateur d'enregistrement.
- Échec de méthode : croire le frozen state retiré sur la seule suppression
  du fichier dans `memscan` ; vérifier le fichier réellement compilé et ses
  appelants (`CMakeLists.txt`, `saturn_machine.c`, `saturn_host.c`, tests).

Décision :

- appliquer le présent plan en commençant par H0/H1 ; ne pas modifier le
  comportement par défaut avant que le nouveau chemin ait ses tests de parité ;
  ne pas copier de code/table d'un autre émulateur.

### Entrées suivantes (à remplir à chaque lot)

- date, lot, ce qui a été observé (fait), ce qui a échoué (échec conservé),
  tests ajoutés/modifiés, révisions et profils concernés, mise à jour
  d'historique/version si comportement visible changé.

---

## 8. Risques ouverts et questions à trancher

1. **Périmètre du son.** Le pilote sonore du BIOS est-il simulé par un contrat
   HLE côté RAM/68000, ou faut-il un programme 68000 propre complet ? Décider
   au lot H7 après inventaire des accès observés ; ne pas recopier le driver
   BIOS.
2. **Boot complet.** Les écrans/animations du BIOS sont-ils nécessaires à des
   films TAS ou captures ? Le lot H10 doit définir le sous-ensemble exact à
   émuler et la table de trames sautées par profil/émulateur.
3. **Révisions inconnues.** Le registre doit-il refuser une révision non
   cataloguée ou utiliser un profil de famille avec avertissement ? Proposition :
   profil de famille nommé + avertissement, jamais de choix muet.
4. **MPEG et périphériques rares.** Toutes les fonctionnalités du BIOS seront
   couvertes ; les dispositifs matériels non modélisés (carte MPEG absente,
   périphériques non émulés) répondent « absent » selon le contrat, et toute
   présence simulée est testée.
5. **Fenêtre BIOS lue comme données.** Certains jeux lisent des pointeurs ou
   chaînes du BIOS. La génération par profil doit couvrir ces lectures sans
   embarquer de contenu ; les cas observés seront ajoutés au test d'inventaire.
6. **Coût du trap de service.** Le contrôle de page avant fetch doit rester
   hors du chemin chaud quand le HLE est inactif et être mesuré quand il est
   actif (lot H9).
7. **Disques non-jeux.** Le comportement du BIOS réel sur CD audio/données
   sans IP doit être spécifié et testé ; le HLE ne doit ni planter ni inventer
   un succès.
8. **Parité TAS.** Les tables de trames sautées et les profils de compatibilité
   de lecture (Saturnus/Ymir/Yabause) restent séparés du comportement matériel ;
   toute exception est documentée et justifiée par une mesure.

---

## 9. Annexes

### 9.1 Esquisse d'API interne (indicative)

```c
typedef enum { SAT_HLE_MASTER = 0, SAT_HLE_SLAVE = 1 } SaturnHleCpu;

typedef struct SaturnHleProfile SaturnHleProfile;
typedef struct SaturnHleMachine SaturnHleMachine;

typedef struct {
    const char *id;              /* ex. "us-1.00a", "jp-1.00", "eu-1.00" */
    uint32_t region_mask;        /* zones/regions acceptées */
    const char *version_text;    /* chaînes synthétisées, pas copiées d'un dump */
    const char *date_text;
    const SaturnHleSlotMap *slots;
    const SaturnHleQuirks *quirks;
    /* tables calculées par fonctions, pas de tableau binaire de BIOS */
} SaturnHleProfileDesc;

SaturnHleMachine *saturn_hle_create(Saturn *s, const SaturnHleProfile *p);
int  saturn_hle_boot(SaturnHleMachine *h, const SaturnImage *image);
bool saturn_hle_dispatch(SaturnHleMachine *h, SaturnHleCpu cpu, uint32_t pc);
void saturn_hle_step_events(SaturnHleMachine *h, unsigned cycles);
void saturn_hle_destroy(SaturnHleMachine *h);

/* Un service reçoit le CPU et le bus par les primitives observées. */
typedef void (*SaturnHleServiceFn)(SaturnHleMachine *h, SaturnHleCpu cpu,
                                   struct SaturnCpuRegs *regs);
```

Les noms exacts, structures et fichiers seront fixés en H1 ; l'important est
qu'un service n'accède jamais à une image BIOS et que toute variation de
révision passe par `SaturnHleProfile`.

### 9.2 Matrice de révisions

| profil | zone(s) | statut | faits/preuves | tests |
|---|---|---|---|---|
| `jp-1.00` | Japon | profil déclaratif + boot synthétique | marqueur de révision, hachés, emplacements d'aide et masques observés ; relevé local | `test_saturn_hle_services` |
| `us-1.00a` | USA | profil déclaratif + boot synthétique | profil par défaut de la famille US ; même surface vérifiée | `test_saturn_hle_services` |
| `jp-1.01` | Japon | profil de famille à valider par révision | mêmes faits scalaires que `jp-1.00`, marqueur `1.01` | `test_saturn_hle_services` (boot) |
| `us-1.00` | USA | profil de famille à valider par révision | mêmes faits scalaires que `us-1.00a` | `test_saturn_hle_services` (boot) |
| `us-1.01` | USA | profil de famille à valider par révision | variante de marqueur, même famille | `test_saturn_hle_services` (boot) |
| `eu-1.00` | Europe | profil de famille PAL à valider par captures | détection de zone disque `E`, latches européens à confronter aux captures | `test_saturn_hle_services` (boot) |
| `eu-1.01` | Europe | profil de famille PAL à valider par captures | variante de marqueur | `test_saturn_hle_services` (boot) |

La sélection automatique lit les codes de zone du disque (priorité
U/J/K/E/B/T/A/L) ; un nom inconnu ou une zone non cataloguée produit un
avertissement et un profil de famille explicitement nommé. Aucune ligne ne
contient d'octets de BIOS : les marqueurs sont des scalaires de descripteur et
le reste de la zone de travail est généré par formules.

### 9.3 Journal d'implémentation — 2026-12-20

Faits (observations de l'outil et tests synthétiques) :

- `m0boy/targets/saturn/runtime/saturn_bios_hle.c` et son en-tête de
  compatibilité ont été supprimés ; `k_work_area[]` (669 longwords dont du code
  SH-2 et des tables issus d'un relevé) n'existe plus. Le runtime est découpé en
  `saturn_hle_{core,profile,mem,rom,sys,bup,cd,boot,devices,smpc,sound}.c` avec
  `saturn_hle.h` et `saturn_hle_internal.h`.
- La zone de travail est reconstruite par formules et descripteurs : tables
  VBR maître/esclave, table de vecteurs par défaut, table publique
  `$0005D8–$0005FC`, en-tête de révision, pointeurs de services, masques,
  gestionnaire d'interruptions et table de priorités/masques. Les stubs SH-2
  (RTE/NOP, boucle fatale, boucle d'attente de l'esclave, trampolines de 6
  octets, répartiteur commun `$060008F4`) sont émis mot à mot et testés.
- Le dispatch avant fetch (`sh2.c`, chemins interprété et natif) résout les
  adresses ROM publiées et les alias de la zone de travail. Chaque service
  facture ses accès par le bus existant et découpe ses cycles sur les
  échéances d'événements. Une adresse publiée ne tombe plus en `BAD_FETCH`.
- Profils enregistrés : `jp-1.00`, `jp-1.01`, `us-1.00`, `us-1.00a`,
  `us-1.01`, `eu-1.00`, `eu-1.01` ; API de registre, sélection par zone et
  fallback avec avertissement. `--bios-hle NOM` et `--bios-hle auto` sont
  acceptés par `deepeel saturn` et l'hôte Saturn.
- Services implémentés dans le nouveau module : `SYS_CHGSYSCK`,
  `SYS_INITSCU`, `SYS_SETSCUIM`/`SYS_CHGSCUIM`, `SYS_CHGUIPR`, clear IST,
  fill/copy, `SYS_TASSEM`/`SYS_CLRSEM`, `SYS_GETUINT`/`SYS_SETUINT`,
  `SYS_GETSINT`/`SYS_SETSINT`, `SYS_GETSYSCK`, `SYS_CHKMPEG` (présence/carte
  et émission E0/E1), `sub_1C90` (rechargement du premier fichier racine),
  LZSS, table publique et points d'entrée historiques classés (les helpers
  triviaux sont déclarés et comptés, jamais silencieux). PER/BUP conserve le
  format complet, les dates, erreurs et coûts observés.
- Le boot HLE (`saturn_hle_boot`) lit l'IP et le premier fichier racine depuis
  le disque brut, sans dépendre de `image->bytes` ; `saturn_boot` ne précharge
  plus les octets d'un disque à en-tête Sega valide, le chargement passant par
  les services. Les fixtures sans en-tête gardent le chemin synthétique.
- `saturn_hle_boot` établit l'état de passation (PC d'entrée, VBR, SR, SP,
  périphériques VDP/SCU/SMPC, table sonore générée) pour tous les profils.

Faits du complément « helpers publiés » (même jour) :

- `SYS_GETSINT`/`SYS_SETSINT` lisent/écrivent la table VBR du CPU courant ; le
  bit `$100` de `Num` cible la table du SH-2 esclave depuis le maître
  (STN-18). `SYS_GETUINT`/`SYS_SETUINT` lisent/écrivent la table des routines
  SCU à `$06000900 + vecteur*4`, avec le handler par défaut `$0600083C`.
- `SYS_SETSCUIM`/`SYS_CHGSCUIM` écrivent l'ombre `$06000348`, IMS, IST
  (sémantique W1C du bus) et AIACK conditionnel, en restaurant SR.
  `SYS_GETSCUIM` lit l'ombre.
- Les helpers publiés ne sont plus des retours triviaux :
  les services du disque (`$1874` à `$31F4` : voir la section datée « Services
  du disque » en fin de document, qui remplace les premières lectures,
  fausses, « région / horloge / son »), `sub_082C` (remise de la table de handlers), `work_06B0`
  (changement d'horloge + init SCU), `sub_01CF4` (acquittement VBlank source 0)
  et `sub_0420` (retour NMI).
- Les alias japonais `$2806/$2898/$1C40/$2924/$26A8/$284A/$1DA0` sont
  enregistrés vers les mêmes services.
- La table publique `$0005D8–$0005FC` (cinq entrées, les autres mots sont
  nuls) a des effets concrets : `$5D8` init SCU/VDP ; `$5E4` police de licence
  8×16 dessinée par nous, en 1 et 4 bits par point ; `$5E8` avis de licence
  (R4 = 20 + 12 caractères, R5 = nom de la société) ; `$5EC` fin du code de
  sécurité ; `$5F8` LZSS borné.
- `$5EC` ne remet **aucun** périphérique à zéro : SR = `$F0`, pile remise à
  `[$060002A8]` ou `$06002000`, effacement de `$06000D00–$06001FFF`, retour à
  l'appelant. L'ancienne version coupait le VDP, le SMPC et le SCU : Saturn
  Bomberman restait sur un écran noir ; il atteint maintenant son introduction.
- Répartiteur SCU `$060008F4` (2026-12-23) : il masque dans le SCU les sources
  qui doivent attendre (copie `$06000348` et registre IMS), descend SR au
  niveau de la table `$06000A80`, appelle le gestionnaire, puis rend les
  masques. Avant, il n'appliquait rien et la table par défaut avait le niveau
  dans le mauvais demi-mot : un gestionnaire qui remet SR à 0 était repris par
  sa propre source à chaque ligne, jusqu'à écraser la mémoire
  (sonicbosstechdemo, arrêt à la trame 180 ; il tourne maintenant).
- Banc de 12 disques, 3 000 trames, Start régulier (observations de l'outil) :
  Sega Rally, Clockwork Knight, R-Type Leo, Saturn Bomberman, Jackycar,
  sonicbosstechdemo, sweeper, telocation, Utenyaa, 240p Suite et les deux
  `bestentry` tournent en HLE comme avec le BIOS US ; les jeux du commerce
  n'en sont pas au même moment (durée du démarrage). `bestentry` n'efface pas
  la VRAM et montre ce que le BIOS y a laissé : le fond diffère, faute de
  copier les graphismes du BIOS.
- Tests : `saturn_hle` de m0boy (table publiée, `$5EC`, imbrication) et
  `saturn_hle_services` de deepeel.
- `saturn_hle_boot` renseigne aussi `s->disc`, `s->disc_sector` et la table des
  pistes à partir de l'image, ce qui rend les helpers CD immédiatement
  observables.

Validation par oracle BIOS réel hors dépôt (même jour) :

- Le BIOS US v1.00a local (`m0boy/roms/saturn/...`, non versionné) a été
  exécuté sur la fixture `build/tests/fix_saturn.iso` jusqu'à l'exécution du
  programme (16 M pas, trame 73, PC `$06040010`) avec un harnais temporaire
  hors dépôt. Les pointeurs de la zone de travail observés concordent avec la
  table générée : `$234/$238/$23C = $2AC/$2BC/$350`, `$250 = $06000646`,
  `$258/$25C/$308/$30C/$318/$31C/$338/$33C = $0600083C`, `$26C = $186C`,
  `$270 = $30DC`, `$274 = $3174`, `$280 = $06000810`, `$284 = $1C90`,
  `$288 = $18A8`, `$28C = $1874`, `$298 = $31F4`, `$29C = $1904`,
  `$2C8 = $1A3C`, `$2CC = $1912`, `$2D0 = $2F48`, `$2D4 = $18FE`,
  `$2D8 = $3126`, `$2DC = $2650`, `$300/$304/$310/$314 = $794/$77C/$784/$774`,
  `$320 = $060006B0`, `$328/$32C = $4C8/$1800`, `$330/$334 = $060007F0/$7FE`,
  `$340/$344 = $060007B0/$7C0`, `$358/$35C = $7D600/$7D660`.
- Champs scalaires alignés sur cette observation : `$240 = "2RDY"`,
  `$248 = $2000`, `$254 = $1A18`, `$260 = $06000D00`, `$290 = 0`,
  `$338/$33C = $0600083C`, chaîne copyright `$3C0` de 64 octets. La table
  complète des 45 pointeurs publiés est désormais épinglée par
  `test_saturn_hle_services`. Les champs
  `$220/$224/$228` restent les marqueurs de profil épinglés par les tests
  historiques ; ils diffèrent du relevé sur fixture (`0/1/0`), ce qui montre
  qu'ils dépendent du démarrage et ne doivent pas être utilisés comme une
  signature fixe.
- Appels directs des routines du BIOS réel avec pile contrôlée et restauration
  d'état entre chaque appel (harnais hors dépôt) : `$1A18` ne revient pas (il
  entre dans la boucle de shell ; c'est `SYS_EXECDMP`), `$1874/$18A8/$1912`
  rendent `r0=$FFFFFFFF, r1=0`, `$18FE/$2650` rendent `r0=$FFFFFFFE`, `$1A3C`
  rend `r0=$FFFFFFFF` en ne touchant pas `r1-r3`, `$30DC/$1904` attendent une
  échéance puis rendent `r0=0`, `$3126` rend `r0=0`, et `$31F4` reste en
  attente sur la fixture. Les handlers HLE correspondants ont été corrigés ou
  déclarés conventions non observables ; `$1A18` est désormais `SYS_EXECDMP`
  (marqueur `shell_entered`, arrêt sur la boucle d'attente générée).
  Complément : `$186C` appelé directement avec une pile contrôlée sur la
  fixture part dans le code de démarrage/shell à `$06001662` sans revenir ;
  `$31F4` reste en attente après 3 M pas. Sur NiGHTS HLE (20 M pas), les
  services effectivement appelés sont `PER_Init`, `SYS_SETUINT`,
  `SYS_CHGSCUIM`, `SYS_SETSINT`, `sub_186C` et `work_06B0`, sans service
  inconnu.
- Contrat sonore HLE complété (état initial du lot, remplacé par le relevé
  ci-dessous) : la RAM sonore reçoit des vecteurs 68000 valides
  (pile `$07FFF0`, PC `$0800`) et une boucle `bra.s .` générée ; SNDON démarre
  donc un 68000 valide au lieu de PC 0. La commande `$700` (dont `$08` de
  rechargement de répertoire) est servie par le contrat HLE même quand le
  68000 est actif, sans écraser `snd.on`.
- Oracle BIOS réel US 1.00a (hors dépôt), fixture à la trame 73 : la RAM
  sonore observée laisse le 68000 actif (`snd.on=1`, vecteurs pile `$A000`,
  PC `$1000`) et expose la table système documentée : `$400=$440`,
  `$404=$700`, `$408=$500`, `$40C=$600`, pointeur interface système à `$412`
  valant `$480` ; table d'information `$440/$444/$448/$44C/$450/$454 =
  $1000/$5000/$A000/$1000/$6000/$4000` pour ce profil ; le travail
  d'interface hôte occupe `$700–$7FF` (blocs de commande puis statut `$780`).
  Le HLE génère désormais les mêmes vecteurs et tables sans copier de
  programme : boucle `BRA.S` de 2 octets à `$1000`, contrat de commandes en C.
- Contrat pilote sonore HLE d'après la spécification publique ST-241/ST-166 :
  huit blocs de commande de 16 octets à `$700`, statuts `$780–$7FF`, drapeau
  de synchronisation `$4A0` et mot de contrôle `$4A1` ; poignée de main par
  code de commande ou par drapeau temporel (exécution ordonnée 1→8 puis
  remise à zéro du drapeau). Commandes traitées : `01` séquence start, `02`
  stop, `03` pause, `04` continue, `06` stop all, `08` changement de carte
  d'aire (copie de la carte `$A000` vers le travail CRNT `$500`), `10` init
  son, `80` niveau CD-DA (EFSDL[7:5] des slots SCSP 16/17 à `$100217/$100237`),
  `81` pan CD-DA (EFPAN[4:0]), `82` volume total (niveau maître SCSP `$401`),
  `89` contrôle matériel (résultat mot `$418`). Les commandes internes sans
  effet observable (`05/07/09/0A/0B/83/85–88`) sont acquittées sans invention
  d'état ; SNDOFF suspend le service, SNDON le reprend avec le 68000 généré.
- Validation directe complémentaire des helpers sur BIOS réel US 1.00a :
  `$30DC` et `$1904` rendent `r0=0,r1=$1A4,r2=0,r3=$FFFFFF0F` (~152 k pas) ;
  `$3126` rend `r0=0,r1=0,r2=$200,r3=$40D6` (~559 k pas) ; `$31F4` reste en
  attente après 4 M pas sur la fixture ; `$18FE` rend
  `r0=$FFFFFFFE,r1=$2F48,r2=$20,r3=$40D6` et `$2650` rend
  `r0=$FFFFFFFE,r1` préservé, `r2=$20,r3=$40D6`. Les handlers HLE ont été
  alignés et testés ; `$1904` n'écrit plus une commande `$08` inventée.
- Revalidation après ce lot : les 4 tests HLE ciblés passent
  (`saturn_hle`, `saturn_hle_services`, `saturn_bup`, `saturn_cd`), la suite
  Saturn complète reste à 17/26 avec les 9 échecs connus hors HLE,
  `deepeel saturn explore` sur la fixture et sur NiGHTS (200 k pas,
  `--bios-hle us-1.00a`) termine sans erreur de service, et le rejeu HLE
  NiGHTS 20 M pas ne signale ni service inconnu ni trivial.
- Réalignement des tests Saturn obsolètes sur le modèle courant et
  correction SCU : lectures B-bus SH-2 à 2 × 24 cycles quelle que soit la
  largeur (`saturn_sound_byte_0/1`), esclave à 2/2 cycles (`saturn_slave`),
  lecture VDP2 à 41 puis 44 states sur les deux alias (`saturn_hblank`),
  barème cumulé VDP2/B-bus (`saturn_native`) et modèle cache/écriture postée
  (`saturn_bus`). `saturn_devices.c` corrige l'écriture IST de la SCU :
  la précédence de `&=` masquait les bits pendants restaurés, remplacée par
  `irq_pending = (irq_pending & ~scu_sources) | pending` (`saturn_scu_dma`).
  Les scènes synthétiques VDP1 repartent d'une VRAM/tampon propre (motifs
  de mise sous tension et absence d'effacement au StartDrawing) :
  `saturn_vdp` et `saturn_vulkan` passent. La suite Saturn complète est
  désormais **26/26**.
- Boot complet HLE (`--hle-boot full`, API `saturn_hle_boot_mode`) : le boot
  rapide reste direct à la trame 0 ; le mode complet exécute les phases
  déclaratives du profil (`boot_dark_frames=104`, `boot_intro_frames=456`,
  `boot_security_frames=128`, calibrées sur la chronologie DSY réelle US
  1.00a avec RTC) : 104 trames noires TVMD éteint, puis écran VDP2 NBG0 RGB555
  généré (intro à défilement 456 trames, écran de sécurité et barre de
  progression 128 trames, police 5×7 propre), sans aucun octet d'image BIOS.
  Au terme de la trame 688, les registres VDP2 sauvegardés et l'état CPU de
  passation sont restaurés, la VRAM générée est effacée et le jeu démarre ;
  `saturn_hle_boot_phase`/`saturn_hle_boot_frame` exposent la phase
  (`DARK`/`INTRO`/`SECURITY`). Tests synthétiques : transitions
  104→105→560→561→687→688, captures d'écran distinctes entre phases et
  progression, restauration registres/CPU, puis exécution du programme IP.
- Synthèse sonore interne HLE : le générateur 68000 écrit les commandes de
  séquence dans les boîtes aux lettres sonores (`05` volume `$B120+voix`,
  `0E` pan `$B148+voix`, `01` banque/song/priorité `$B128+voix*4`, `83`
  effet `$B151`, `87` mélangeur `$B150`, `88` trim `$B152`). Le boot génère
  huit tables d'onde de 32 échantillons à `$B200`, les volumes initiaux et le
  niveau maître SCSP `$401`. Le moteur HLE (`saturn_hle_sound_mix`) mappe les
  statuts actifs `$780..$78F` sur les huit slots PCM SCSP 0..7 (boucle 16
  bits, pitch par voix/banque/song, sélection de la table par effet), applique
  volume de voix, trim, pan (gauche/droite/centre, inversion mélangeur) et
  volume maître, coupe/réactive sur pause/continue/stop et suit le mélangeur
  sans octet BIOS. S'ajoutent une table de banques de séquences générée à
  `$C000` (16 banques × 16 chansons × 4 pas, avancement de note toutes les
  400 k cycles selon banque/chanson) et un effet de délai simple (bit 3 de la
  commande `83`, tampon 1024 échantillons dans l'état HLE) appliqué au mixage
  SCSP. Le format public de carte d'aire est aussi décodé : unités de 8 octets
  `{data ID: E bit7/type bits4-6/numéro bits0-3, adresse 20 bits, marque de
  chargement bit7, taille 20 bits}`, codes de fin `0xFF` par carte et
  tout-fin, CRNT work `$500` (32 unités max) ; la commande `08` passe par la
  boîte `$B153`, sélectionne la carte P1 dans `$A000..$AFFF` (absente →
  CRNT vidé) et une banque de séquence `type1/num=P2` mappée fournit son
  adresse/taille pour les pas de note. Tests : copie multi-cartes, marque de
  chargement, fin de carte, carte absente, banque de séquence mappée.
  Le flux de séquence public ST-066 est décodé : en-tête de banque (compte de
  chansons sur 16 bits + table d'offsets 32 bits), en-tête de chanson
  (résolution, nombre de pistes, drapeaux, taille, offsets des pistes, piste
  tempo ignorée), puis piste régulière : Note On `00–7F` avec bits D0–D6
  d'omission/extension (gate 9 bits, step 10 bits), Rest `81`, Loop Start
  `84`, End of Track `8E`, pression poly `91`, programme `92`, pression canal
  `93`, pitch bend `94/95`, contrôle `A0–A6`, extensions gate/step `B0–BF`.
  Reserve `82` (N événements suivants sans octet de statut, statut répété) et
  Reference `83` (position 16 bits depuis le début de piste, N événements
  rejoués sans omission ni Reserve, avec compteur d'événements) sont décodés ;
  les notes/vélocités décodées pilotent le pas de séquence (test banque
  ST-066 synthétique à `$18000` : pitch bend + Reserve de deux pitch bends,
  notes 72, 84, 60 puis Reference de la note 60, pitches `0x0340`→`0x0120`→
  `0x0160`→`0x0160`).
  Le format public SCSPBIN des banques de tonalité est décodé en entier pour
  sa structure : en-tête d'offsets (mixer/VL/PEG/PLFO + table des voix),
  mixers de 18 octets EFSDL (bits7-5)/EFPAN (bits4-0) sélectionnés par la
  commande `87`, VL de 10 octets (4 pentes, 3 points de vélocité et niveaux),
  PEG de 10 octets, PLFO de 4 octets, voix de 4 octets (bend/porta/layers-1/
  volume bias signé) suivies de couches de 32 octets (notes début/fin,
  23 octets de registres SCSP, base note, fine tune signé, GN, numéros VL/
  PEG/PLFO) et données d'onde après la dernière voix. La couche `$16` fournit
  le niveau/pan direct (DISDL/DIPAN), la table VL convertit la vélocité en
  niveau, la base note/fine tune modifie le pitch et la route mixer choisie
  est recopiée dans `$17` du slot synthétique (test banque SCSPBIN `$10000` :
  deux mixers, VL niveau 48/127, couche DISDL 4/DIPAN 15, base 65/-4, pitch
  `0x0364` puis `0x0144`, send/pan `0x6f` après VL et route `0x6e`→`0x51`
  par la commande `87`).
  Tests historiques conservés : sortie audio non nulle au callback, silence
  volume 0, maître 0/15, pan 15/31/0, effet changeant la table, trim,
  pause/continue, deux voix simultanées, métadonnées/avancement de séquence,
  queue d'écho après arrêt et stop ciblé/global.
- Confrontation du boot complet généré aux captures DSY4 réelles (BIOS US
  1.00a local hors dépôt) :
  - `fix_saturn.iso`, 73 trames : le BIOS réel laisse `TVMD=0000` et l'image
    entièrement noire aux trames 1–69, allume `TVMD=8000` à la trame 70 et
    reste noir jusqu'à la trame 73 ; l'ancien HLE full (avant calibration)
    avait `TVMD=8000` dès la trame 1 et passait à l'écran de sécurité à la
    trame 60. `cram` et `vdp1` sont égaux sur les trames comparées,
    `vdp2reg` et `vram` diffèrent partout.
  - NiGHTS, 60 premières trames : le BIOS réel reste `TVMD=0000`/noir ; le
    HLE full affiche son écran généré. L'écart visuel reste : les pixels des
    écrans HLE sont synthétiques et ne reproduisent pas les visuels du BIOS.
  - NiGHTS, captures longues (BIOS réel US 1.00a) : sans RTC, 1500 trames :
    noir 1–92, `TVMD=8000` aux trames 68–80 puis 83 et après (off 81–82),
    apparition progressive 93–122, puis boucle d'animation de période 96
    trames (rythme 2 trames, 59 images uniques) jusqu'à 1500 sans passage IP.
    Avec `DEEPEEL_SAT_RTC=1994-01-01T00:00:00,0`, 800 trames : `TVMD=0000`
    1–104, `TVMD=8000` dès 105, image croissante 109→348, plein écran 348–558,
    extinction 559–560, nouvelle séquence 561–688, extinction 689–691 puis
    `TVMD=8101` à 692 et `0101` à 709 (passage/écran noir de jeu). Le HLE
    est recalé sur `104` trames sombres + `456` d'intro + `128` de sécurité
    (passation trame 688, soit ~1 trame avant l'extinction réelle 689 et
    ~4 avant le mode 8101) ; les visuels HLE restent générés, donc la
    chronologie est calibrée mais pas la parité pixel/DSY.
- Campagnes DSY bornées : capture réelle NiGHTS 60 trames HLE directe
  (`/tmp/nights_hle_ext.dsy`, 580 277 octets, rc 0) et HLE full intro
  (`/tmp/nights_full_intro.dsy`, 511 009 octets, rc 0) ; les 7 profils
  (`jp-1.00`, `jp-1.01`, `us-1.00`, `us-1.00a`, `us-1.01`, `eu-1.00`,
  `eu-1.01`) produisent une capture DSY de 3 trames en `--hle-boot full`
  sur la fixture avec rc 0 (24 800–24 804 octets). En mode direct sur cette
  fixture, le petit IP synthétique s'arrête à la trame 4 (état arrêté
  consigné par DSY) : campagne limitée en conséquence.
- Campagne DSY étendue sur les jeux réels disponibles (HLE `us-1.00a`,
  30 trames, `--max-total 20000000`, rc 0) : `jackycar.iso` (123 383 o),
  `bestentry/trck2.iso` (366 218 o), `240pSuite.iso` (312 357 o),
  `sonicbosstechdemo/game.iso` (169 863 o), `sweeper/game.iso` (181 789 o),
  `telocation/game.iso` (193 921 o), `utenyaa/build.iso` (186 565 o). Les
  `.cue` correspondants refusés par l'ouverture Saturn (ils demandent des
  pistes non MEGA1/2352) ont été remplacés par leur `.iso`.
- Campagne DSY des 7 profils sur `jackycar.iso`, 30 trames : rc 0 pour
  `jp-1.00`/`jp-1.01` (123 380 o), `us-1.00`/`us-1.00a`/`us-1.01`/`eu-1.00`/
  `eu-1.01` (123 383 o). Aucun film TAS Saturn local (`.bk2`/`.bkm`) n'est
  présent : la parité TAS complète reste à exécuter avec un film fourni.
- Revalidation après ce lot (HLE `us-1.00a`, 30 trames, `--max-total
  20000000`, rc 0) : `jackycar.iso` et `bestentry/trck2.iso` identiques octet
  pour octet aux captures précédentes (123 383 et 366 218 o) ; `240pSuite.iso`
  312 357 o.
- Taux EG et interpolation (`saturn_scsp_sound.c`) : l'échelle 5 bits est
  remplacée par un index 6 bits `KRS/octave/FNS + 2×R` borné `0..63`
  (KRS=15 désactive le scaling) et un pas fractionnaire Q12 (index 62 =
  128/1024 d'atténuation par échantillon, doublement tous les 4 index ;
  vitesse non nulle jusqu'à l'index 2, arrêt à 0). Les taux 31 conservent
  leurs valeurs de test. Interpolation linéaire des échantillons PCM 8/16
  bits sur la partie fractionnaire de la phase (et de la phase décalée FM,
  dont le décalage MDL garde désormais sa fraction) ; test `FNS=512`
  (pas 1,5 échantillon) : rampe `$0000,$1000,$2000` → `$1800` au 2e
  échantillon ; test AR=1/KRS=15 : `1023→1022+4080/4096` après un
  échantillon.
- LFO matériel SCSP par slot (`saturn_scsp_sound.c`) : registre `$12/$13`
  décodé (`LFORE`, `LFOF` 5 bits, `PLFOWS`/`PLFOS`, `ALFOWS`/`ALFOS`),
  fréquence selon la table publique ST-077 4.21 (0,17 à 172,3 Hz), formes
  d'onde publiques 4.22/4.23 (ALFO : dents de scie 0..FF, carré 0/FF,
  triangle, bruit ; PLFO signé : rampe -128..+127, carré ±max, triangle,
  bruit), `LFORE=1` remet la phase à zéro ; sensibilités 4.24 : ALFOS ajoute
  jusqu'à 0,4..24 dB à l'atténuation EG, PLFOS module le pas de phase de
  ±7..494 cents (table Q16). Tests `saturn_scsp_sound` : ALFO carré +
  ALFOS 7 → atténuation 255 pas et sortie `$0410`, `LFORE` phase nulle et
  sortie `$4000`, PLFO carré + PLFOS 7 → pas de phase 1359 puis 685.
- Source sonore SCSP (`saturn_scsp_sound.c`) : les 32 slots sont avancés à
  44,1 kHz avec EG ADSR 10 bits (`000H` fort → `3FFH` silence) : attaque
  `AR`/`EGHOLD`, décroissance 1 vers `DL<<5` selon `D1R`, décroissance 2
  `D2R` (0 = maintien), release `RR` sur KEY_OFF ; l'index de taux 5 bits est
  décalé par `KRS` (15 = scaling off) via l'octave/FNS puis converti par une
  échelle HLE `1<<((r-1)/4)` ; `SDIR=1` contourne EG/TL, sinon `TL` applique
  la table publique ST-077 4.18 (bit4 = 1/2, etc.) et l'EG une atténuation
  linéaire 64 pas/6 dB. Sources : `SSCTL=0` PCM 8/16 bits (SA/LSA/LEA,
  `SBCTL` inversion bits/signe, `PCM8B`, boucles `LPCTL` off/normal/reverse/
  alternate), `SSCTL=1` bruit LFSR 16 bits déterministe par slot, `SSCTL=2`
  zéro interne, `SSCTL=3` silence. FM : SOUS deux générations (`hist_last`/
  `hist_prev`), sélection `MDXSL`/`MDYSL` (cible `(slot + low5) & 31`,
  dernière génération si `1Ch..3Bh`, sinon précédente), moyenne
  `(XD+YD)/2`, taux `MDL` (`0..4` nul, sinon décalage de phase
  `32<<(MDL-5)` mots, `ZD*shift>>15`), testé en mode sans modulation
  (`MDL=4`, index 1 → `$0200`) et avec modulation (`MDL=5`, X dernière /
  Y précédente → `$0A00`). KEY_ON/OFF passent par `KYONEX/KYONB`,
  `saturn_scsp_sound_sample` avance aussi sans callback audio. Tests dédiés
  `saturn_scsp_sound` (ADSR/TL/EGHOLD, FM, bruit/zéro). Le pilote HLE génère
  maintenant `AR=31, RR=31, KRS=15, SDIR=0, TL=0` au lieu de contourner l'EG.
- DSP et mixer matériels SCSP (`saturn_scsp_dsp.c`, `saturn_m68k.c`) :
  programme 128 pas × 4 mots 16 bits (MPRO `$800`), coefficients 13 bits
  signés (`$700`), adresses MADRS (`$780`), ring buffer RBP/RBL (`$402`) avec
  masque 8/16/32/64 K mots et DEC, lecture mémoire pipelinisée (`MRD`/`NOP`/
  `IWT`), conversion 16 bits linéaire (`NOFL=1`) ou flottant 16 bits
  (signe/4 bits d'exposant/11 bits de mantisse), écriture `MWT`, TEMP/MEMS/
  MIXS, accumulateur 26 bits, décalages avec/sans protection, sorties
  `EFREG` (miroir `$EC0..$EDF`) et `EXTS` (`$EE0..$EE3`). Le mixer matériel
  route le direct par slot `$16` DISDL/DIPAN, alimente les 16 `MIXS` par
  slot `$15` ISEL/IMXL, puis additionne `EFREG0..15` avec les `EFSDL/EFPAN`
  des slots `0..15` (`$17`) et `EXTS0/1` avec les slots 16/17, avant MVOL
  `$401`. Le DSP et le mixer avancent à chaque échantillon 44,1 kHz même
  sans callback audio (les écritures ring buffer persistent). Tests
  `saturn_scsp_dsp` : slot8 PCM `$4000` → MIXS15 → DSP (COEF `$0FFF`) →
  EFREG8 = `16380`, routage centre/droite/gauche et EFSDL 6 = `8190`,
  IMXL 6 = `8190`, lecture ring buffer avec wrap RBP=1/MADRS `$2005` vers
  `$200A`, écriture `MWT` `$1232`, pack `$200000`→`$0800` et unpack inversé.
- Intégration SCSPBIN à la synthèse HLE : les registres SCSP de la couche
  (SA/LSA/LEA, données d'onde dans la banque) remplacent la table générée
  quand la région est valide ; les tables PEG/PEG (10 octets) et PLFO
  (4 octets) non nulles modulent le pitch par une horloge d'événements
  déterministe (approximation HLE documentée, testée par changement et
  restauration du pitch). Le test banque `$10000` vérifie l'onde à `$10100`
  (SA `$100`, LEA 16) et le pitch modifié par PEG/PLFO.
- Pilote sonore exécuté par le 68000 émulé (et non plus côté C) :
  `saturn_hle_sound_boot_state` génère un programme 68000 de 484 octets à
  `$1000` à partir du contrat documenté (balayage des 8 blocs `$700`, poignée
  de main par code ou drapeau `$4A0`, commandes `01/02/03/04/06/08/10/80/81/82/89`,
  sous-programme de statut voix, boucle de carte `$A000`→`$500`, champs SCSP
  slots 16/17 `$100217/$100237`, volume `$100401`, résultat `$418`). Le
  service C `saturn_hle_sound_tick` est retiré : seul le 68000 actif sous
  SNDON traite les commandes. Tests : les commandes sont vérifiées après
  exécution réelle du programme (statuts `$780+`, SCSP, carte, drapeau
  temporel, SNDOFF/SNDON).

Échecs/limites conservés :

- Les helpers `$186C` à `$31F4` étaient des conventions ; ils sont comparés au
  vrai BIOS depuis le 23 décembre 2026 (section « Services du disque »).
- Les phases de boot complet sont présentes en mode `--hle-boot full` avec
  des écrans générés (animation et écran de sécurité, durées déclaratives par
  profil) ; leur pixels ne reproduisent pas les visuels originaux du BIOS et
  restent à confronter aux captures DSY. La synthèse sonore interne couvre les
  séquences simples (8 voix, 8 tables d'onde générées, format déclaratif de
  carte d'aire public décodé pour sélectionner les banques de séquence,
  flux ST-066 public complet (Note/Rest/Reserve/Reference/Program/Contrôle/
  extensions) décodé pour les notes, structure SCSPBIN publique complète
  (mixers, VL, PEG, PLFO, voix/couches, onde) décodée, ondes SCSPBIN et
  modulation PEG/PLFO appliquées par approximation HLE, volume/mélangeur/pan/
  trim, enveloppe/ADSR et TL, sources PCM/FM/bruit, DSP 128 pas et mixer
  matériel complets avec ring buffer et routage EFREG/EFSDL/EFPAN/MIXS,
  interpolation linéaire PCM/FM, LFO matériel) ; les valeurs numériques
  exactes des 64 taux EG ne sont pas publiées par Sega et restent une échelle
  HLE déterministe, le bruit est un LFSR HLE, la FM garde deux générations
  SOUS, les temps PEG/PLFO SCSPBIN sont une approximation déclarative et les
  visuels du boot restent générés (comparaison DSY réelle : écart pixel
  documenté ci-dessus). La parité TAS/DSY
  étendue et les campagnes sur tous les jeux réels/profils restent à faire
  (H9/H10) ; les tests ajoutés sont synthétiques et ne remplacent pas les
  captures.
- `deepeel` a été reconstruit et lié avec succès via `build-nolto/deepeel`
  (copié dans `build/deepeel`) après l'échec LTO précédent sur quota `/tmp`.
  `deepeel saturn explore` sur NiGHTS avec `--bios-hle us-1.00a` (1 M pas)
  démarre, charge l'image et explore sans erreur de service ; sur la fixture
  `fix_saturn.iso`, 15 pas mènent à la boucle d'attente, sans commande CD non
  traitée.
- `ctest -R '^saturn'` après ce lot : **28/28** tests Saturn réussissent
  (dont `saturn_scsp_dsp` et `saturn_scsp_sound`), y compris les tests HLE
  ciblés `saturn_hle`, `saturn_hle_services`, `saturn_bup`, `saturn_cd`.
- Revalidation DSY après l'ajout du moteur de slots (EG/FM/bruit) :
  `jackycar.iso` et `bestentry/trck2.iso` (30 trames, rc 0) gardent des
  domaines identiques (`desync --ranges` : « identical over 30 frame(s) »,
  tailles 123 383 et 366 218 o) ; le hash d'état change avec le nouvel état
  `SaturnScspSound`.

## Rendre la console : `SYS_EXECDMP` (23 décembre 2026)

- Le vecteur `[$0600026C]` (ROM `$186C`) est `SYS_EXECDMP` : le programme rend la console au lecteur et l'appel ne
  revient pas. L'ancienne lecture de `$186C` (« langue / zone ») était fausse ; elle est retirée.
- `$18A8` (démarrer le disque) fait la même chose si le disque est un disque Saturn, sinon il rend -1.
  `$1A18` (lecteur) se comporte comme `SYS_EXECDMP`.
- **Avec un disque Saturn**, le HLE relance ce disque : remise à zéro complète de la machine, puis chargement.
  Restent les sauvegardes, les réglages, l'horloge, les manettes et la RAM de cartouche. **Sans disque Saturn**, il attend.
- **RAM effacée** : le vrai BIOS US l'efface à l'allumage (motif `$A7` posé avant le démarrage, plus rien ensuite).
  Mesure sur le vrai BIOS : voir « Retour au lecteur CD (`SYS_EXECDMP`), mesuré » en fin de page.
  Sega Rally reste noir si la RAM haute n'est pas effacée.
- **Essai** (moteur interprété, saut forcé au vecteur à la trame 1800, puis 1800 trames) : Clockwork Knight, NiGHTS,
  Sega Rally et Bomberman retrouvent la scène d'avant la relance. Aucun appel spontané n'a été observé.

## Services du disque, comparés au vrai BIOS (23 décembre 2026)

Les anciens handlers de `$1874` à `$31F4` étaient des conventions inventées. Ils sont réécrits d'après ce que fait le vrai BIOS :
ils pilotent le bloc CD par ses **vraies commandes** et rendent les mêmes réponses. Aucun octet du BIOS n'est copié.

| Vecteur | US | JP | Rôle | Réponses |
|---|---|---|---|---|
| `$270` | `$30DC` | `$2806` | faire reconnaître le disque | 0, -2 sans disque |
| `$2D8` | `$3126` | `$284A` | attendre cette reconnaissance | 0, ou le lecteur si ce n'est pas un disque Saturn |
| `$29C` | `$1904` | `$1904` | lancer la lecture de la zone système | 0, -2 |
| `$2CC` | `$1912` | `$1912` | lecture finie ? | 0 en attente, puis sa taille (`$8000`), -1 |
| `$2C8` | `$1A3C` | `$1A3C` | zone système valable ? | 0, -1, -8 (zone de la console) |
| `$28C` | `$1874` | `$1874` | les deux à la suite | 1 en attente, 0 prêt, -2 pour un disque de lecteur |
| `$288` | `$18A8` | `$18A8` | pareil, puis démarrer | 1, erreur, ou ne revient pas |
| `$2D4` | `$18FE` | `$18FE` | placer le lecteur sur le premier fichier | 0, -2 |
| `$2D0` | `$2F48` | `$26A8` | lire le premier fichier | nombre d'octets, -75, -77, -78, -79 |
| `$284` | `$1C90` | `$1C40` | le charger où la zone système le demande | 0 ou l'erreur |
| `$2DC` | `$2650` | `$1DA0` | remettre le lecteur au repos | 0, -2 |
| `$274` | `$3174` | `$2898` | carte MPEG présente ? | -31 sans carte |
| `$298` | `$31F4` | `$2924` | ROM de la carte MPEG | -92 après l'échéance |

- **Attente** : un service qui attend le lecteur garde le PC sur son adresse et rend la main tous les 256 cycles. Les
  interruptions du jeu passent, comme pendant la boucle du BIOS.
- **Fin d'une lecture** : le service attend que le lecteur soit en pause. Sans cela, l'indicateur de fin de fichier, posé en
  retard, passait pour celui de la commande suivante et la lecture suivante échouait.
- **Bloc CD** : `$74` (lire un fichier) envoie maintenant les secteurs dans le filtre que la commande nomme. Avant, ils
  suivaient le dernier filtre choisi ; après une remise à zéro complète du lecteur, ils étaient perdus.
- `$36C` (redémarrage logiciel) ne touche que le SH-2 et finit par le vecteur `[$060002DC]`, que NiGHTS remplace.
  `$374` rend -1. `[$06000290]` vaut 3 après un démarrage sur disque. Le vecteur 64 vaut `$1CA4` au Japon, `$1CF4` ailleurs.
- **Comparaison** (banc hors dépôt, mêmes appels dans le même ordre, vrai BIOS puis HLE) : réponses et mémoire **identiques**
  pour NiGHTS et Bomberman avec le BIOS US ; durées à une ou deux trames près. Avec le BIOS JP, deux écarts, élucidés le
  24 décembre 2026 : l'état de la lecture (16 bits) est en `$3A0` aux États-Unis et en `$380` au Japon, où la table des masques
  commence un mot plus loin (`$384`-`$3A3`). Le HLE écrivait `$3A0` partout et abîmait donc le dernier masque japonais :
  corrigé, avec un test pour les deux zones. `$5D8` n'est pas un service au Japon (le mot n'y est pas une adresse) ; le HLE y
  laisse le service américain, sans effet sur un programme japonais, qui ne peut pas l'appeler.
- **Film NiGHTS** natif, 69 110 trames : un seul octet de RAM diffère, `[$06000293]` (0 avant, 3 maintenant, comme la
  console). Les 511 autres pages de RAM sont identiques à chaque trame. Référence à jour : `n6h-hle.tick`.
- `[$254]` à l'entrée du jeu dépend du disque (`$06002100` pour NiGHTS, `$1A18` pour Bomberman) ; règle non établie, le HLE
  laisse `$1A18`.
- **Écarts voulus** : le code de sécurité (-4) et les blocs de licence (-8) ne sont pas comparés à ceux du BIOS, puisque ces
  images ne sont pas dans le dépôt.
- **Portée** : aucun des 13 disques locaux n'appelle ces services en HLE pendant les essais. Le banc de 12 disques
  (3 000 trames) tourne comme avant.
- **Tests** : `saturn_hle` de m0boy (relance par `$29C` puis `$288`) et `saturn_hle_services` de deepeel (disque synthétique,
  US et JP).
- **État laissé au jeu** (NiGHTS, BIOS US) : registres VDP2 identiques sauf la position du balayage. Le vrai BIOS laisse à zéro
  le niveau de la musique CD (`$100217`, `$100237`), comme le HLE : le programme doit le régler, rien n'est à ajouter. Le HLE
  ne laisse pas en RAM son le pilote et les sons du BIOS.
- **Changement d'horloge** (`$320`, `$328`) : le vrai BIOS dort environ trois trames jusqu'au NMI. Le HLE le fait aussitôt,
  c'est voulu. Mode, registres et écran éteint sont les mêmes ; seule la durée change. NiGHTS l'appelle une fois au
  démarrage : attendre décalerait son film.
  `SATURN_CLOCK_WAIT=1` fait attendre les trois trames (interruptions masquées, écran éteint, second processeur arrêté), pour
  un programme qui en dépendrait ; test `saturn_hle`.
  Défaut de la première version (`cef5e10`), corrigé aussitôt : dans le code recompilé, un service qui attend ne rendait pas
  la main (`port_interp`) ; les trois trames passaient d'un bloc et la relecture s'arrêtait à la trame 11. Le test `saturn_hle`
  passe par l'interpréteur et ne le voyait pas ; vérifié sur NiGHTS recompilé (3 000 trames, image affichée), pas encore
  par un test automatique.

### Retour au lecteur CD (`SYS_EXECDMP`), mesuré (23 décembre 2026)

`[$0600026C]` appelé depuis le premier code de NiGHTS, image US 1.01 puis HLE :

| | Vrai BIOS | HLE |
|---|---|---|
| RAM de travail haute et basse | effacées en 4 à 15 trames | effacées à la trame suivante |
| Réglages SMPC | gardés | gardés |
| Écran | le lecteur CD attend l'utilisateur, sans limite de temps (2 400 trames observées) | aucun |
| Relance du disque | bouton A, choix par défaut | automatique, 13 trames |
| État au retour dans le jeu | R15 `$06001FFC`, SR 1, `[$248]` `$2000` | identique |

Seul écart voulu : le HLE n'a pas de lecteur CD, il choisit « démarrer le jeu ». Les RAM son et vidéo, elles, sont
effacées par le HLE ; le vrai lecteur les recouvre en partie avec ses propres données.

### Appel du BIOS en `0007D600` : non fourni (observé le 26 décembre 2026)

WipEout (Europe) et Sega Rally (Europe) lisent ou exécutent `0007D600`-`0007D714` dès les trames 44 et 58 ; le HLE
signale « nothing at BIOS address » et les deux jeux continuent (quatre minutes observées, sans vérifier l'effet). La
routine reçoit une fonction et deux arguments, prépare un bloc par le pointeur en `0600035C`, puis appelle la fonction.
À étudier avant de la reproduire.
