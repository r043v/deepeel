# NiGHTS — plan de travail et contexte de reprise de la recompilation Saturn

## Reprise immédiate après effacement du contexte

### Rejeu du 28 décembre 2026 et mise en attente

**NiGHTS passe en dernière priorité** (décision du propriétaire : trop long pour le gain attendu).

Mesuré (observations de l'outil), film `port/tas/n9c0.pads`, 69 110 trames, témoin `port/out/n9w-hle.tick`, HLE,
allure 100, NVRAM neuve :

| Binaire | Chemin | Enregistrements différents | Instructions hôte | Cycles |
|---|---|---:|---:|---:|
| livré `jouer/Nights` = `Nights-max` (24/12, md5 `86713f3e…`) | `--pads`, sans fenêtre | 3 | 1 133,61 G | 445,04 G |
| `br/tas-watch/Nights-26` (md5 `097ea20f…`) | `--pads`, sans fenêtre | 0 | 1 139,22 G | 443,29 G |
| livré | `--window` sur `Nights.satpack`, qualité max, Vulkan (`offscreen`), `SATURN_WINDOW_PADS` | 3 | 791,75 G | 445,36 G |

- Les trois écarts du binaire livré sont aux trames 42560, 50548 et 50582, un enregistrement à chaque fois. Seules
  les empreintes des pages 510 et 511 de la WRAM diffèrent (haut de la WRAM haute) ; la page du temps de jeu, les
  appuis et tous les enregistrements suivants sont identiques. Les octets en cause ne sont pas identifiés.
- L'état final sans fenêtre du binaire livré et de `Nights-26` est identique (md5 `5d74dc1c…`). L'ancienne conclusion
  « le binaire livré désynchronise au boss vers 42560 » venait d'un `cmp` qui s'arrête au premier octet différent :
  ce rejeu ne montre pas de désynchronisation durable.
- **La désynchronisation vers la trame 45 000 signalée par le propriétaire n'est pas reproduite** avec ce film, ni sans
  fenêtre, ni en fenêtre sans écran. On ne sait pas quel film, quelle NVRAM ni quelles options il a utilisés.
  Non vérifié : écran réel avec synchronisation verticale, son réel, limiteur d'allure actif (`DEEPEEL_NO_PACE` posé).
- L'état final en fenêtre (`c29e8fba…`) diffère de celui sans fenêtre alors que les 69 110 enregistrements sont les
  mêmes entre les deux passages ; non analysé.

**Non mesuré** : aucun binaire du `origin/main` actuel (m0boy `ee610de6`, avec les correctifs de fidélité du 28/12)
n'a été généré ni rejoué. La synchronisation du film avec lui et son coût face au binaire du 27/12 restent inconnus.

**Prochaine action**, quand NiGHTS reprendra, dans un dossier de travail avec `-j1` et sans LTO :

1. Construire `m0recomp` depuis m0boy `origin/main` (la construction a été arrêtée avant la fin).
2. `deepeel saturn static DISQUE.cue --profile nightscov/full/code-19490-7f340c36b000.partial.cov -o static.sh2`.
   Essayé : 18 fichiers, 210 809 instructions SH-2 (145 990 jamais exécutées), 4 785 instructions du pilote son,
   6 programmes d'effets, 64 001 lignes de profil. La sortie a été supprimée.
3. `m0recomp DISQUE.cue --target pc -o projet --coverage code-….partial.cov --coverage static.sh2`, construire
   `saturn_host`, rejouer le film avec l'environnement de `port/replay-n9.sh`, puis comparer **tous** les enregistrements
   (pas seulement le premier écart).
4. Comparer les instructions hôte à un binaire du 27/12 construit avec les mêmes options.
5. Ajouter à `deepeel desync` la comparaison de deux journaux `SATURN_TICK_LOG` (tous les écarts, champs, reprise) :
   la comparaison ci-dessus a été faite par un script jetable.

### Relire le film adapté, ou l'adapter (23 décembre 2026)

- **Film valable** : `nights/port/tas/n9c0.pads` (69 110 trames), HLE, **`SATURN_PORT_PACE=100`**, horloge à 28,6 MHz.
  Référence : `out/n9c0-hle.tick`. Un film est adapté à un code généré précis : `n6.pads` ne vaut que pour `gen-n6`,
  `n9c0.pads` pour `gen-n8`.
- **Sauvegarde neuve obligatoire** : effacer le fichier `--nvram` avant chaque relecture. Avec celle d'un essai précédent,
  les menus changent et le film se décale sans aucun message.
- **Relire** : `port/replay-n9.sh BINAIRE NOM`, qui compare à la référence. **Livrer** : `livre-n9.sh` (entraînement PGO,
  Linux, Windows, relecture complète des deux ; l'installation reste manuelle).
- **Adapter** : `play4.sh` seulement, **avec l'allure 100 aussi** : sans elle, l'adaptation va au bout mais le film
  obtenu ne vaut rien à la relecture. Donné à un film déjà adapté, `play4.sh` le modifie : partir de `3810M.pads`.
- **Régénérer le C** : `gen.sh DOSSIER` (toutes les couvertures), puis réadapter le film.

### DSP du son compilé, 68000 mutualisé, éclaireurs (moteur 3ab5019, 23 décembre 2026)

- **DSP du SCSP** : ses programmes d'effets sont compilés en C (`runtime/port_dsp.c`). Sources : les fichiers `.EXB`
  du disque (0x540 octets, nom de 32 octets finissant par `.EXB\0`, programme de 1 Kio à +0x140) et les lignes `D`
  du `.found.code`. Un programme inconnu reste interprété et est noté pour la prochaine génération.
- **68000** : un seul runtime, `targets/m68k/runtime/`, pour la Mega Drive et le son Saturn
  (`saturn_m68k_cpu.h`) ; la RAM son est lue en place. Neo Geo : étape en cours.
  Observation : −0,80 % d'instructions hôte sur 9 700 trames ; gain en temps non démontré.
  Conséquence : `port_sound.c` doit être régénéré (`gen.sh`) après cette fusion.
- **Son** : enveloppes d'après les durées du manuel Sega et horloge à 28,6 MHz en BIOS HLE. L'horloge change le
  déroulement : un film adapté avec l'ancienne ne vaut plus.
- **Éclaireurs** : `SATURN_SCOUTS` fait écrire au jeu natif des états de départ pour `deepeel saturn explore --scouts`
  (voir `COUVERTURE.fr.md`).
- **Sortie du jeu** : le fil VDP1 est arrêté avant la libération de la machine (plantage de sortie vu une fois).
- **`emit.sh` veut toujours `--disc`** : sans lui, le code et les effets du disque manquent.
- **Vérifié** : 9 700 trames du film identiques ; tests moteur verts, sauf `megadrive_m68k_end_to_end` (déjà en échec).

### Le 68000 du son est recompilé (moteur be51d20, 23 décembre 2026)

Observations de l'outil sur NiGHTS, 8 000 trames en fenêtre, sans LTO ni PGO.

- **Décision** : oui, le 68000 est compilé, avec le même émetteur que la Mega Drive.
  - Mega Drive : c'était déjà une vraie recompilation (une fonction C par région).
  - Neo Geo : blocs compilés et enchaînés, chaque instruction vérifiée ; inchangé.
  - Saturn : nouveau mode « programme en RAM », car le pilote est chargé puis modifié en mémoire. Chaque instruction
    compare ses propres octets à la RAM ; si elles diffèrent, l'interpréteur exécute celle-là.
- **Sources du code** : les fichiers 68000 du disque (`SDDRVS.TSK`), plus les lignes `M` du fichier `.found.code`.
- **Résultat** : même état final, octet pour octet. 4 737 instructions compilées ; après retour des 106 formes
  découvertes (`out/sound1.miss`), plus aucune instruction 68000 interprétée sur ces 8 000 trames.
- **Gain** : 71,5 → 68,3-69,1 G cycles (−3 à −4 %). Le 68000 passe d'environ 10 % à environ 5 % du temps.
  La suite du gain est ailleurs : voix (11 %), DSP (10 %), `v1_quad` (28 %, sur son propre fil).
- **Défaut trouvé dans l'émetteur commun** : `MOVE An,-(An)` et `MOVE An,(An)+` écrivaient le registre déjà modifié.
  Corrigé, donc aussi pour la Mega Drive et la Neo Geo. Les jeux de ces machines n'ont pas été rejoués.
- **Test** : `saturn_sound` compare 3 730 opcodes compilés à l'interpréteur (registres, temps, RAM). Les autres lignes
  du test sont des codages invalides. Il ne prouve pas l'interpréteur, seulement l'accord des deux.
- **Échec antérieur, non corrigé** : `megadrive_m68k_end_to_end` appelle `--megadrive-sweep`, option retirée.
- **Fichiers** : `recompiler/src/saturn_sound.h`, `Emitter::ram`, `runtime/saturn_m68k_native.h`.

### Livraison native et son du CD (moteur 031216b, 23 décembre 2026)

Guide complet : `targets/saturn/LIVRAISON.fr.md` du moteur. Observations de l'outil sur NiGHTS.

- **Trois formes**, cible CMake `delivery` d'un projet exporté : `-DSATURN_DELIVERY=single` (un seul exécutable, défaut),
  `pack` (exécutable + disque compressé), `disc` (exécutable + disque d'origine).
- **Tailles** : disque d'origine ≈ 540 Mo ; pack Opus 169 Mo ; pack sans perte 396 Mo ; exécutable unique 183 Mo.
- **Vérifié** : les trois formes, et le projet construit par `m0boy.build` sans CMake, finissent 8 000 trames du film
  dans le même état que le CUE d'origine. Le pack sans perte redonne les 21 pistes à l'octet près.
- **Les pistes audio du CD sont maintenant jouées** : elles ne l'étaient pas du tout. Le son du CD entre par les slots
  16 et 17 du SCSP ; le pas du DSP l'effaçait aussi avant le mixage. Test : `saturn_pack`, exact à l'échantillon.
  Pas encore écouté dans NiGHTS, ni vérifié que le pilote son HLE règle bien le volume du CD.
- **`m0boy.build` corrigé** : libchdr, zstd, Opus, shaders VDP1 et 68000 du son natif y manquaient.
- **Reste** : l'exécutable unique a encore besoin des bibliothèques SDL2, Vulkan et Opus du système.

### Code du disque entier, découverte, fil VDP1, affichage (moteur e27ed48)

**23 décembre 2026.** Observations de l'outil, film entier, allure 110.

- **Tout code connu est compilé.** Les images de code viennent maintenant des fichiers du CD (`saturn_emit_port
  --disc`, `m0recomp`), et non des seules captures : 24 images, 7 038 régions, 233 367 instructions SH-2.
  Instructions interprétées sur le film : 30,1 M (6 939 adresses) → **37 326 (22 adresses)**.
- **Faux code réécrit corrigé** : deux surcouches du disque qui se ressemblent passaient pour un même code
  modifié en mémoire (81 formes → 8, soit 4 adresses vers `0601f1ec` et `0601f2a6`).
- **Fichier de découverte** : le binaire final écrit `<image>.found.code` dès qu'il rencontre du code non compilé.
  `SATURN_PORT_MISS=chemin` le déplace, une valeur vide le coupe. Il se redonne tel quel au recompilateur.
  Limite : le code du BIOS hors de la RAM de travail n'y figure pas.
- **`m0recomp`** exporte directement le projet du port ; `-DSATURN_FAITHFUL=ON` revient à l'ancienne méthode. Projet
  exporté : aucun fichier généré différent, même état après 1 500 trames. `m0boy.build` : voir la livraison ci-dessus.
- **VDP1 sur un second fil** en fenêtre (`SATURN_VDP1_THREAD`) : 8,1 → 6,7 s sur 3 000 trames, états finaux identiques.
  Coupé pendant l'adaptation d'un film (`SATURN_TICK_PADS`), dont les essais sont des `fork()`.
  Film entier avec et sans fil : pas encore comparé.
- **Affichage** : `--display fit|fill|crop|integer`, F10 pour changer, F11 plein écran,
  `M0BOY_WINDOW=1280x720|full`. Les quatre modes ont été regardés en 1280×720.
- **Le film adapté est à refaire** : la nouvelle découpe change la cadence. Une adaptation complète suit la
  référence jusqu'à la trame ≈ 41 300 du port puis la perd ; une reprise y greffe le passage de l'ancien film.
  D'ici là `tas.sh` garde l'ancien binaire (`host-w20-pgo`), seul valable avec `3810M-port-hle.pads`.
- **Outils** (`nights/port`) : `proj.sh` (projet exporté, comparé et rejoué), `suivi.py`, `follow.py RÉF PORT`.
- **Tests** : 8/8 `saturn_*`.

### Film TAS suivi en entier (moteur fc4c438)

**23 décembre 2026, matin, moteur fc4c438 — le film TAS 3810M est suivi en entier par le port natif.**
Observations de l'outil ; référence Saturnus 2.2.1, 69 997 trames ; port HLE, allure 110.

- **Résultat** : la dernière manette de la référence est donnée à la trame 69 695 du port. Le joueur reste à moins
  de 9 pixels de la référence sur les 1 000 dernières trames, souvent à 0,00. Des pertes brèves (10 à 40 trames)
  subsistent aux chargements, sans suite. Ce n'est pas une identité trame à trame avec Saturnus.
- **Film adapté** : `port/tas/3810M-port-hle.pads` (69 696 trames, attentes comprises). Rejoué seul, sans essais ni
  référence, il redonne la même RAM de travail et la même page d'état sur les 69 695 trames. Il n'est valable qu'avec
  **la même allure (110), en HLE, sans `SATURN_PORT_BUS`** ; un changement de cadence du moteur oblige à le refaire.
- **Le voir** : `port/tas.sh` (vitesse libre) ou `port/tas.sh 60` (cadence d'origine).
- **Dernière cause** : le temps du jeu `060ffc0e` a 16 bits et repasse à zéro vers la trame 69 045 du port. Le suivi
  le déroule maintenant sur 32 bits (`ticks_unwrap`).
- **Vitesse** : rejeu entier en 291 s, soit ≈ 240 trames/s et 42,6 M instructions hôte par trame (sans affichage,
  tests lancés en même temps).
- **Refaire le film** : `BIN=… SATURN_PORT_PACE=110 MODES=hle ./play4.sh 70500 $PWD/out/full.tick NOM` (≈ 20 min), puis
  prendre les octets 12 à 19 de chaque enregistrement de 2 324 octets.
- **Reste** : l'allure 120 perd le film dans la seconde moitié (cause non cherchée) ; le vrai BIOS n'est pas
  rejoué sur le film entier ; le son n'est pas vérifié à l'écoute.

### Vitesse de la fenêtre (moteur 201e8b5)

Observations de l'outil : Ryzen + Radeon intégrée (RADV), film adapté, allure 110, surface Vulkan hors écran
(`SDL_VIDEODRIVER=offscreen`), son `dummy`, vitesse libre. Chaque étape redonne la même RAM de travail que le rejeu
de référence, trame par trame (`SATURN_TICK_LOG` marche maintenant aussi en fenêtre).

| Étape | Trames | Vitesse | Cause |
|---|---|---|---|
| Avant (VDP1 et VDP2 en Vulkan) | 8 000 | 143 trames/s | le CPU attend le shader VDP1, ≈ 4 ms par liste, sans relecture |
| VDP1 logiciel par défaut dans un port | 8 000 | 235 trames/s | `DEEPEEL_SATURN_VDP1_VULKAN=1` rétablit le GPU |
| LTO + PGO | 16 000 | 326 trames/s | 209 → 175 G cycles (−16 %) à film égal |

- **PGO sans effet jusqu'ici entre deux dossiers** : GCC met le chemin de l'objet dans le nom du profil, et `bgen` et
  `bg` diffèrent ; l'avertissement étant coupé, rien ne le disait. Corrigé par `-fprofile-prefix-path`. Tout ancien
  chiffre LTO + PGO obtenu avec **deux dossiers de build** est à considérer comme du LTO seul.
- **Refaire le binaire** : `ninja -C bgen saturn_host`, jouer 12 000 trames avec, `ninja -C bg saturn_host`, copier
  en `out/host-…-pgo` (utilisé par `tas.sh`). Vider `pgo3/` si le code a changé.
- **VDP1 GPU** : était inexact (0 à 683 pixels d'écart sur six captures) ; exact depuis le 23 décembre, voir plus bas.
- **Profil restant** : `v1_quad` 21 %, DSP 11 %, voix 10 %, tranches son 9 %, code du port 7 %. Profil plat.
- **Fait depuis** : les listes VDP1 sont dessinées sur un second fil, par le CPU ou par le GPU.

### VDP1 en Vulkan, exact et sans attente (23 décembre 2026)

Le fil VDP1 peut remettre ses formes au GPU (`DEEPEEL_SATURN_VDP1_VULKAN=1`). Détail dans `targets/saturn/VIDEO.fr.md`
du moteur. Mesure : `gpu.sh 8000 0 1` (dossier `port`), build sans LTO ni PGO, 8 000 trames, deux passages chacun.

| VDP1 | Vitesse libre | Cycles CPU | GPU par lot |
|---|---|---|---|
| fil CPU (`0`, défaut) | 457 trames/s | 71,3 G | – |
| fil + GPU (`1`) | 400 trames/s | 54,8 G (−23 %) | 1,5 ms |

- États finaux identiques octet pour octet entre les deux.
- Le défaut reste le CPU : sans limiteur, la fenêtre attend le GPU intégré avant de composer l'image suivante.
- **Suite** : résolution interne multipliée, où la voie GPU devient utile ; deux compositions en vol pour l'attente.

### Troisième boss (8c974cb)

**23 décembre 2026, matin, moteur 8c974cb — le troisième boss passe, en copie exacte.**
Observations de l'outil ; référence Saturnus 2.2.1, port HLE, allures 110, 115 et 120.

- **Résultat** : du chrono `1c1c` (réf. 28096) à `199b` (mort du boss), position du joueur, caméra et état `+38`
  sont égaux à la référence (écart 0,00) sur les trames comparées à temps de jeu égal, sauf l'instant de capture
  (une trame d'un tour contre l'autre). La scène suivante est suivie. Film entier : voir ci-dessus.
- **Cause** : le tour qui met la scène en place dure deux trames en référence, donc compte 2 pas de gravité ; il
  en durait une ici. Le joueur entrait à `3804` au lieu de `5404` (0,1 pixel par tour), et 340 trames plus tard
  un contact limite (35,12 contre 35,25 pixels) tombait un tour trop tard.
- **Seconde moitié** : avec la bonne attente seule, la caméra part en miroir, car ce tour doit encore
  lire le stick d'avant (`ff80` et non `56`). Attente et stick séparés paraissent donc mauvais l'un et l'autre.
- **Correction** (`ticks_enter`) : 25 attentes × 5 retards du stick (0 à 4 trames *du port*) essayés ensemble, notés
  sur les seules positions au 1/256 de pixel, dans une fenêtre de ±6 trames, les 16 premières trames exclues.
  Une entrée juste se voit : sa note est proche de zéro. Décaler le stick en trames de la
  *référence* ne marche pas : le suivi y avance de deux trames d'un coup.
- **Hypothèses réfutées** : `+0e` n'est pas un compteur de VBlanks mais de pas logiques (`0602f51c`) ; pousser
  le stick plus tôt ne change pas la vitesse ; aucun des 25 placements de l'appui `1000` ne rattrape le contact.
- **Autres ajouts du suivi** : `SATURN_TICK_PLACE` est une liste (joueur, caméra) ; les tours sont comptés (recalage si
  l'écart dépasse 64) ; un joueur qui s'écarte est ramené par de petites corrections du stick ; un
  appui est examiné 4 trames plus tôt ; un appui long finit avec celui de la référence.
- **Outils** (`nights/port`) : `near3.py PORT.tick DE RÉF_DE RÉF_À [PAS]` compare joueur, caméra et état à temps de jeu
  égal (le chrono figé en fin de combat donne des lignes sans valeur) ; `boss.sh ALLURE REPRISE.tick UNTIL TRAMES NOM`
  (chemin de reprise **absolu**) ; `wramdiff.py`, `tasks.py`, `boss_trace.py` sur des captures DSY.
  Forcer un pad ou une attente à la main dans un `.tick` puis le rejouer isole une cause en 2 à 4 minutes.
- **Optimisation** : 62,9 → 41,1 G instructions sur la même mesure (VDP1, DSP, rafales), sans changer
  1,2 M de quads ni 20 000 programmes DSP comparés. `SATURN_PORT_BUS=1` est incompatible avec les reprises `k*`.
- **Tests** : 8/8 `saturn_*`.

### Boss précédents (f7148ad)

**23 décembre 2026, nuit, moteur f7148ad et suite — le port passe les boss du film TAS 3810M.**
Observations de l'outil ; référence Saturnus 2.2.1, 69 997 trames (`port/out/full.tick`), port en HLE.

- **Pourquoi le port perdait le premier boss.** Ce n'est pas un défaut de calcul. Une scène de combat
  s'initialise, puis joue son premier tour. Selon le moment du tour où finit le chargement, ce premier
  tour passe avant ou après la lecture de la manette : NiGHTS prend un tour de retard sur sa trajectoire
  et le combat est perdu. Aucune allure du port ne garantit le bon côté.
- **Ce que fait le suivi** (`targets/saturn/host/saturn_ticks.h`) :
  1. *Temps du jeu* : la manette suit scène, temps, état et tour, pas le numéro de trame.
  2. *Fin de scène comptée à rebours* : une copie du processus (`fork()`) cherche la fin de la scène
     jusqu'à 48 trames à l'avance ; sticks et boutons des 32 dernières trames sont alors comptés depuis la fin.
  3. *Attente d'entrée de scène* : des copies essaient de retenir les deux SH-2 de 1/6 à 8/6 de trame, sur les
     premières trames d'une scène et, si sa fin est connue, dès la trame qui la termine. L'attente
     n'est gardée que si l'écart avec la référence baisse de plus de 1/8. Elle est écrite dans
     l'octet 7 de l'enregistrement de manette (unité : 20 000 cycles) : le film adapté la contient,
     la fenêtre (`SATURN_WINDOW_PADS`) l'applique.
  4. *Appuis* : 25 places essayées. En tour régulier, la place exacte reste la règle, sauf gain de plus
     de 1/8 : un appui d'une trame au menu tombait 1 à 2 trames avant que le port soit prêt.
- **Reprendre un essai sans refaire les recherches** : `SATURN_TICK_RESUME=ancien.tick SATURN_TICK_UNTIL=n` rejoue
  tels quels les appuis des `n` premières trames.
- **Allure** : `SATURN_PORT_PACE=110` compte 110 cycles là où le port en compte 100 ; `SATURN_PORT_BUS=1`
  facture les accès vidéo et son. Les deux ne servent qu'à rapprocher la durée des chargements.
- **Repères du film** (détail dans `SYNC.fr.md`) : coups au premier boss 8607, 8690, 8752, défaite 8784.
- **Scripts** (`/run/media/m/Windows/nights/port`) : `play4.sh TRAMES REF.tick NOM` (`BIN=`, `MODES=hle`),
  `follow.py REF.tick PORT.tick` (où le port suit ou perd la référence), `init.py` (durée d'entrée des
  scènes), `tas.sh` (fenêtre).
- **Limite** : le film est adapté au port par essais ; ce n'est ni un rejeu trame à trame, ni une identité de
  la mémoire.

### Première version du suivi (2fefd14)

**23 décembre 2026, suite, moteur 2fefd14 — le port suit le film TAS 3810M par le temps du jeu.**
Observations de l'outil, référence Saturnus 2.2.1 (4 600 premières trames) :

- **Résultat** : le port passe les menus et la saisie du nom, puis joue la première partie.
  Position de NiGHTS et chronomètre : 2 584 trames sur 2 589 ont une position présente chez Saturnus
  en HLE, 2 299 sur 2 304 avec le vrai BIOS, jusqu'à la fin de la capture ou du rejeu. Les 5 absentes se suivent
  (chronomètre `1c1e` à `1c1a`), sans suite sur la trajectoire. Le reste de la page d'état
  diffère encore (compteurs, son, 3 à 10 octets sur 256 par trame) : ce n'est pas une
  identité de toute la mémoire.
- **Méthode** (`targets/saturn/host/saturn_ticks.h`) : la manette suit la scène `060ffc00`, le temps
  `060ffc0e`, l'état `060ffc38` et le tour `060ffc6d` (un tour = 2 trames), pas le numéro de
  trame. Un chargement plus court décale le temps à l'entrée d'une scène. Un appui dans un tour
  long est placé par essais : 12 `fork()`, 60 trames chacun, on garde celui dont la page d'état est
  la plus proche de la référence. Le film est donc adapté au port ; ce n'est pas un rejeu trame à trame.
- **Film corrompu** : `tools/saturnpads.c` écrivait l'index de la table au lieu des boutons.
  Tous les `.pads` antérieurs au 23/12 (`p1500.pads`, `3810M.pads` de `aot10`, `native-20261221`)
  sont faux : les mesures et profils ci-dessous ont joué des boutons absurdes. À refaire.
- **Hypothèse réfutée** : le `rts/nop` réécrit par le jeu est bien respecté ; `--interp` donne le
  même comportement. `38/39/3a` (GBR) est la file de commandes sonores.
- **Cadence** : la boucle maître attend déjà le VBlank. La fenêtre est limitée à 59,82 Hz :
  600 trames de plus prennent 10,0 s. `DEEPEEL_NO_PACE=1` lève la limite (≈ 180 trames/s,
  1 200 premières trames, sans affichage).
- **Vitesse avec le vrai film** : 900 trames, 5,98 G cycles traduit contre 36,94 G avec `--interp`.
- **Tests** : 8/8 `saturn_*`. La cible Meta du même arbre ne compile pas (`gbl_insn_cyc`).
- **En cours** : référence des 69 997 trames (`port/sattick/`, Saturnus écrit directement les
  `.tick`), à rejouer ensuite. `saturn_host` fidèle avec BIOS part 4 trames avant Saturnus et ne suit pas
  ce film : ne pas s'en servir de référence.

### État précédent (mesures faites avec le film corrompu)

**23 décembre 2026, nuit, moteur e772b44 — le port natif existe et NiGHTS tourne dessus (HLE et
BIOS).** Il se choisit à la compilation (`SATURN_PORT`, posé par la variable CMake
`SATURN_PORT_DIR`) ; sans elle, le modèle cycle exact est construit comme avant
(états HLE et BIOS à 1 500 trames identiques à ceux de 94f0031).

- **Émetteur** `recompiler/src/saturn_port.h` : une fonction C par région (blocs
  reliés par des `goto`, registres SH‑2 en variables locales, une instruction = une
  ligne de C). Le jeu charge plusieurs codes à la même adresse : le profil est
  trié en 3 images cohérentes, une région n'est active que si ses octets sont
  en RAM, et tombe quand on écrit dessus.
- **Exécution** `targets/saturn/runtime/saturn_port.h` et `saturn_port_core.h`
  (inclus par `sh2.c`) : tranches jusqu'au prochain événement (une ligne au plus),
  maître puis esclave, 256 cycles d'avance au plus quand les deux travaillent.
  L'interpréteur ne prend que le code non traduit.
- **Banc** `saturn_port` (ctest) : chaque opcode séquentiel, code émis contre
  interpréteur, 19 040 cas. Il ne couvre ni les branches, ni les appels, ni les IRQ.
- **Pas encore fait** : `m0recomp` n'appelle pas cet émetteur (outil
  `tests/saturn_emit_port.cpp` à lancer à la main).

Observations de l'outil sur NiGHTS, binaires GCC sans LTO ni PGO, une seule
série ; la référence est l'interpréteur cycle exact du même arbre :

| Mesure | Fidèle | Port |
|---|---|---|
| 1 500 trames HLE, cycles hôte | 47,9 G | 9,9 G |
| 1 500 trames BIOS, cycles hôte | 42,3 G | 9,9 G |
| Émulation par trame, HLE (3 301 trames, 4 processus en parallèle) | 14,1 ms | 3,6 ms |
| Émulation par trame, BIOS (idem) | 12,8 ms | 3,5 ms |

Instructions hôte par instruction SH‑2 traduite, HLE : **≈ 6,4** dans le code
généré (6,7 % de 32,7 G, pour 341 M instructions), **≈ 30** avec le runtime SH‑2
(majorant : une partie sert aussi aux DMA). Statique : 10,5 (983 551 / 93 429).
Interprété : 456 k instructions en HLE (0,13 %) ; 19,5 M en BIOS (≈ 9 %), la ROM
BIOS n'étant pas traduite. Répartition des instructions hôte en HLE : son 30 %,
runtime SH‑2 25 %, VDP1 11 %, code généré 7 %, DMA 4 %, CD 4 %, reste 19 %.

**Avance sur le fidèle** : avec le même film de manette, le port passe les mêmes
scènes que le fidèle mais plus tôt, donc les images ne se comparent pas trame à trame.
Planche HLE toutes les 100 trames jusqu'à 1 500 : le titre apparaît vers la trame 400
contre 500, et l'écart reste ensuite d'environ 100 trames jusqu'à 1 300. Le fidèle
privé de ses coûts mémoire (`DEEPEEL_SAT_NOCACHE=1 DEEPEEL_SAT_BUS_CACHE=0`) prend lui aussi
de l'avance (titre vers 400). L'explication la plus probable est donc le temps mémoire
retiré, pas une erreur du port ; la part du CD n'a pas été isolée. Conséquence : un
film TAS calé sur la console ne restera pas synchrone sur le port tel quel.
NMI corrigée au passage (vecteur 11, niveau 15) :
sans cela le BIOS ne lançait pas le jeu.

**Boucles d'attente, audit du profil `rc02`** (part des passages, boucles courtes) :

| Boucle | Part | Attend | Port |
|---|---|---|---|
| maître `06004bde` | 36,7 % | octet `@(3,GBR)` non négatif → négatif, en RAM | sautée |
| esclave `06005f9e` | 17,8 % | bit de FTCSR (ICI du maître), en comptant dans R4 | sautée |
| `060062b2` | 0,9 % | rien : délai compté dans R6 | exécutée |
| `0601f242`, `0601f2fc` | < 1 % | mot `@(2,R12)` non nul, en tête d'une boucle de travail | un bloc : sautée |

Les autres boucles chaudes relevées dans la liste travaillent (géométrie, copies).
`0606824a` n'est pas dans les 24 premières. Une boucle sautée rend la main à la fin de la
tranche : le réveil est vu au plus une ligne plus tard. Étendre `idle_loop` aux boucles
de plusieurs blocs ne rapporterait donc presque rien sur ce profil.

Essai précédent `nights/portq` (23/12, 00h45) : tolérance du jeu à un temps
grossier (`DEEPEEL_SAT_NOCACHE=1`, `DEEPEEL_SAT_BUS_CACHE=0`) ; aucune conclusion écrite.
Le brouillon de compactage GEN du 22/12 est dans un `git stash` du worktree et dans
`nights/compact-wip`.

Reprendre (dossier `/run/media/m/Windows/nights/port`, hors dépôt car le code
généré contient des extraits du jeu) :

```sh
./emit.sh $PWD/gen ../rc02/code-merged.rows   # profil -> C ; ajouter les manques à la suite
ninja -C b                                    # hôte du port ; ref/ = hôte fidèle ; bc/ = SATURN_PORT_COUNT
./run.sh $PWD/b/saturn_host TAG hle 1500 SATURN_PORT_STATS=1 SATURN_PORT_MISS=$PWD/out/miss-hle.rows
./cap.sh $PWD/b/saturn_host TAG hle 2700,3300 3301   # captures ; planche : sheet.py
```

Suite : 1) isoler la part du CD dans l'avance, 2) relier le code au `m0recomp`,
3) réduire le runtime SH‑2 (accès lents, `saturn_peek`/`poke` des DMA) et le son,
4) LTO/PGO, 5) mode rapide derrière un define (CD pleine vitesse).

**Orientation du 23 décembre 2026 (soir) — cible : un port, pas un émulateur
cycle exact.** Le propriétaire veut le jeu en C compilable partout, comme si
les développeurs l'avaient porté : « si les dev avaient porté le jeu ailleurs
il n'aurait pas été cycle exact ». La synchronisation instruction par
instruction servait à la couverture ; elle n'est pas obligatoire dans le
binaire natif. Constate : ≈ 55 trames/s, soit 1×, plus lent qu'un émulateur ;
l'objectif est d'en être très au-delà. Avis de l'agent, suivi :

- Le code généré exécute l'opération et l'accès mémoire, rien d'autre. Sont
  retirés du chemin natif : attente de cache, occupation du multiplieur,
  verrou de chargement, `dly_adjust`, `fault_pc`, `code_seen` (couverture :
  outil d'exploration seulement). Ces délais sont les défauts du SH‑2, pas
  le jeu.
- Le temps avance par événements — ligne, trame, échantillon son, attente —
  et non par cycle. Chaque CPU court par blocs jusqu'à ce qu'il attende
  (parc déjà détecté par `slave_park`, `SLEEP`) ou jusqu'à un budget de
  blocs, puis l'ordonnanceur traite l'événement suivant et appelle les
  gestionnaires d'interruption entre deux blocs.
- Pas de thread pour l'instant : l'ordre des communications maître/esclave
  doit rester celui du jeu. Le protocole réel (FTCSR, ICI, son) est à
  relever avant de choisir.
- Ce qui doit être conservé n'est pas le cycle mais le protocole : échanges
  entre CPU, sections critiques (masquage d'interruption), effets par ligne
  (interruption HBlank, pas boucle calibrée), code modifié en RAM.
- La validation change : plus d'états à 1 500. Juges : images par trame
  contre les captures de référence (écart toléré, à chiffrer), son, TAS,
  courses longues. La recompilation cycle exacte reste l'oracle des
  sémantiques d'instruction : c'est ce qu'elle a établi et c'est à garder.

À évaluer sur la ROM : boucles de délai calibrées (CD, manettes) qui
n'attendent rien, et le découpage du son (68K) par échantillon.

**Point d'arrêt demandé le 22 décembre 2026, troisième séance (quatrième
reprise l'après-midi : recompilation en place, campagne R4 en cours).** Objectif du
propriétaire, réaffirmé : **une véritable recompilation C intégrale** du code
couvert. La recherche de couverture a été faite pour ce but final. Les traces
de 3 à 8 opérations registre et la spécialisation par opcode ne sont pas une
recompilation : elles ne couvrent que 1,4 % des entrées de bloc en jeu.

**Fait établi à conserver** — la source générée par m0recomp **embarque sa
propre copie** du runtime (`source/runtime/*.c`, `source/host`, `source/video`).
Un build qui ne superpose pas `targets/saturn` de la révision moteur compile
un ancien runtime. Les six exécutables de rank02 utilisaient le runtime
85c469f et un `saturn_blocks.inc` vide. Toute comparaison doit superposer la
révision avec `overlay.sh` (commandes ci-dessous).

**État au 22 décembre 2026, 18h45 — moteur saturn-p7-lto-pgo e378256 (commité,
poussé), 7 tests Saturn verts.**

- **Fait** : `blk_run` répartit des runs recompilés par PC (`SATURN_CODE_HEADER`).
  Émetteur `recompiler/src/saturn_code.h` : 11 384 runs, 74 426 instructions,
  en 76 unités de compilation de 150 runs (`SATURN_CODE_SPLIT`, 353c87c) :
  `sh2.c` avec tout le code généré (13 Mo de C) demande plus de 4,5 Go à GCC
  comme à clang. Chaque partie recompile `sh2.c` (interpréteur dupliqué),
  définitions multiples admises au lien (`-Wl,--allow-multiple-definition`).
  Build rapide : ≈40 min à `-j1`, compilateur sous `ulimit -v 3 Go` et
  `oom_score_adj 800` (victime OOM prioritaire : la session survit).
- **Fait** : parc esclave, bancs `saturn_park` et `saturn_code` (deux unités).
- **Fait, e378256** : premier essai sur ROM → états BIOS et HLE à 1 500
  différents (3 500 octets). Cause : les runs levaient `irq_pipe` quand une
  IRQ était prête au début d'une instruction (le pas enchaîné le laisse à 0)
  et ne rendaient pas la main quand une IRQ devenait prête après une
  instruction. Corrigé dans les macros `GEN_*`. **États BIOS et HLE à 1 500
  identiques à slave-pgo/linux** (source rc02 sur le disque Windows,
  `/run/media/m/Windows/nights/rc02`).
- **Mesure (22/12, 3 séries alternées, GCC sans LTO ni PGO des deux côtés,
  préfixe p1500, une passe par série)** : recompilé **plus lent** —
  BIOS 14,5 s → 20,7 s, HLE 17,0 s → 24,2 s (+42 %). Instructions hôte
  BIOS 155,0 → 172,6 G (+11 %), cycles 45,8 → 65,2 G (+42 %) ; HLE 182,4 →
  202,3 G et 53,7 → 76,2 G. L'écart est donc en attentes mémoire, pas en
  volume d'instructions.
- **Diagnostic** : ≈540 octets de code machine par instruction SH‑2 (≈40 Mo
  pour les runs, binaire de 137 Mo) contre un cœur d'interpréteur qui tient
  dans le cache L1i. Dans le chemin rapide : `fault_pc`/`fault_opcode` posés
  puis effacés, `*from`, deux compteurs, `dly_adjust`, test `code_seen`, deux
  lectures non pliables de la table d'interlock, rechargements depuis la pile.
- **À faire** : compacité (compteurs et `*from` engagés en sortie seulement,
  `fault_*` et `dly_adjust` seulement autour des accès bus, `code_seen` gardé
  en registre, constantes d'interlock émises), puis LTO + PGO et séries
  alternées contre fix02. Si la compacité ne suffit pas, la décision se prend
  sur mesure.
- **Threads** : second SH‑2 et 68k écartés (bus et horloges partagés, 68k ≈ 1 %
  du profil, mesure périmée : il pesait environ 10 % une fois le SH-2 compilé, 5 % depuis qu'il est compilé aussi). R5 garde la présentation sur un thread propre.
- **Machine** : `/` plein, `/tmp` = tmpfs sur la RAM. Sources et builds sur
  `/run/media/m/Windows/nights`. Tout journal de trace est borné.

**Prochaine action** — 1) compacité des macros `GEN_*`, banc, rebuild rc02
(`partlink.sh` : partie → `ar.cmd` → `sh2.cmd` → `link.cmd`), états à 1 500,
séries alternées sans LTO contre `/run/media/m/Windows/nights/ref-quick` ;
2) si le gain est là, `train2.sh` LTO + PGO, état à 3 300, `.code`, captures ;
3) PERF.fr.md moteur, commit, push, archive de campagne. Ne pas activer le
classement.

**Reprise des essais** — /tmp/nights23 est temporaire (archive
output/nights/native-20261221/rank02/campagne.tar.gz, 56 Mio, SHA256 vérifié,
extraite dans /tmp/nights23). Elle ne contient ni la source superposée ni
les builds des séances 2 et 3 : refaire une archive avant interruption. Le
build de tests est /tmp/nights23/tests2 (`cmake -G Ninja -S "$G" -B tests2
-DBUILD_TESTS=ON`, m0recomp dans `tests2/bin`). Les scripts play, measure,
train2.sh et archive conservent les chemins de cette machine. Toujours passer
--nvram avec un fichier propre à chaque fenêtre. Ne versionner aucune ROM,
image BIOS ni sortie de jeu ; les profils `.blocks` et `.code` contiennent des
extraits du jeu et restent hors du dépôt, ainsi que le `saturn_code.inc`
généré.

**Travail restant hors recompilation** — 1 reste optionnel
(DEEPEL_SAT_RECOVER=1). Pour 2, le cache expérimental (e411524) reste
désactivé. Ouvert : la branche BT/S non alignée du jeu (563 941 sondages)
n'est pas admissible seule ; son admission déplaçait `scu_dsp.cycle_acc` de 1
à 3 cycles. Les lots 4 et 5 restent ouverts, y compris TAS complet, PCM et
Windows. Le cache build de deepeel vise ../m0boy, pas le worktree gpu.

**Ce fichier est le contexte de travail à maintenir pendant l'implémentation.**
À chaque avancée, mettre à jour l'état, la prochaine action et le journal
ci-dessous, y compris si un essai est rejeté. Conserver les mesures initiales
datées pour comparaison. Commit et push à chaque avancée sur les branches
existantes, sans créer de branche. Citer le commit moteur dans le journal.
Respecter les AGENTS.md locaux, les modifications tierces et les signatures
de co-auteur. Ne versionner aucune ROM, image BIOS ni sortie de jeu.

| État | Lot | Preuve attendue avant de cocher |
|---|---|---|
| [x] | 0. Audit Spring Valley | Profils, captures et référence ci-dessous |
| [ ] | 1. Cadence et instrumentation | Mesures cadencées BIOS et HLE, images, audio et latence |
| [ ] | 2. Décodage des attentes | Coût CPU et tests d’invalidation, dont DMA et alias |
| [ ] | 3a. Collecte avec esclave actif | Fréquences par CPU et perturbation de la collecte |
| [x] | 3b. Synchronisation des SH‑2 | d1ff806 superposé (fix02) : états BIOS et HLE à 1 500 identiques en LTO + PGO ; état à 3 300 identique en jeu |
| [x] | R0. Parc esclave | c48b6f7 : banc parc contre pas à pas vert, 7 tests Saturn ; état à 3 300 à confirmer dans rc02 |
| [x] | R1. Relevé de code | 81 106 PC, quatre relevés fusionnés (hors dépôt) |
| [ ] | R2. Émetteur SH‑2 → C | 74 426 instructions traduites ; états à 1 500 identiques (e378256) ; 3 300 à faire ; plus lent sans LTO (voir R4) |
| [x] | R3. Banc différentiel | c48b6f7 : 150 et 400 cas × 2 modes, deux semences, vert |
| [ ] | R4. Campagne recompilée | Séries alternées, p95, PCM, captures |
| [ ] | R5. Suites | Esclave recompilé, threads, `-march` |
| [x] | 3c. Blocs C directs | Clos : 705 239 admissions pour 51,7 M d’entrées (1,4 %), remplacé par R2 |
| [ ] | 4. Son et vidéo | Décision chiffrée pour 68k, DSP, timers et GPU |
| [ ] | 5. Validation et archivage | TAS complet, couverture, sources, Linux et Windows |

## Dépôts et références à préserver

- Documentation et campagne deepeel dans `/home/m/dev/memscan`, branche
  `master`. Lire les consignes du dépôt. Le [journal antérieur](CONTEXTE-RECOMPILATION.fr.md)
  conserve l’historique. [PLAN-NIGHTS](PLAN-NIGHTS.fr.md) traite aussi de
  la synchronisation TAS, qui reste une question distincte.
- Moteur et générateur dans `/home/m/dev/m0boy-wt/gpu`, branche
  `saturn-p7-lto-pgo`. Les chemins de code de ce plan sont relatifs à ce
  dépôt. Vérifier le chemin m0boy du cache CMake de deepeel avant intégration,
  car il peut viser une autre copie sous `/home/m/dev/m0boy`.
- Référence corrigée `a4633da`. Le HLE tronquait le vecteur 0x94 en 0x14.
  L’entrée esclave doit être à VBR+0x250 et SSHON écrit 2RDS à 0x06000244.
  À 1 500 trames du préfixe 3D, empreinte mémoire BIOS
  `786f12d10c6bab88`, HLE `c15262e1f0fe8ed1`. Comparer aussi les états
  complets. L’ancien HLE pouvait afficher 100 % en restant au menu.
- Les archives `final/` précèdent ce correctif. Conserver `final/coverage/`
  (PNG, .cov, coverage.sh2, hot.blocks), les manifestes, archives et
  exécutables. Utiliser **slave-pgo/linux** comme référence actuelle.
  Ne jamais régénérer dans les dossiers de référence. Les scripts locaux
  et artefacts sous output sont ignorés par Git.

## Commandes de reprise sur cette machine

Depuis un shell Bash, choisir un nom inédit pour chaque essai. Pour le
premier lot, partir de la source générée corrigée et remplacer uniquement
la fenêtre après modification dans le dépôt moteur.

```bash
M=/home/m/dev/memscan
G=/home/m/dev/m0boy-wt/gpu
D="$M/output/nights/native-20261221"
V=cadence-01
git -C "$M" status -sb
git -C "$G" status -sb
mkdir "$D/$V" || exit 1
cp -a "$D/slave-pgo/source" "$D/$V/"
cp "$G/targets/saturn/host/saturn_window.c" "$D/$V/source/host/"
sed "s|/tmp/satopt/base[.]|$D/slave-pgo/linux/|g" "$D/build-final.sh" > "$D/$V-build.sh"
bash "$D/$V-build.sh" "$V" linux > "$D/$V/build.log" 2>&1
```

Vérifier que le dossier a bien été créé avant de poursuivre. Le script
local original compare au HLE antérieur dans /tmp, d’où la copie adaptée.

**Avant tout build, superposer le runtime de la révision moteur** (la source
générée embarque la sienne) :

```bash
# overlay.sh BASE_SOURCE REV NOM : copie BASE_SOURCE puis remplace runtime, host et video par REV
bash /tmp/nights23/overlay.sh /tmp/nights23/p64/source "$REV" "$V"
cd "$V" && cmake -G Ninja -S source -B trace -DCMAKE_BUILD_TYPE=Release -DM0BOY_LTO=OFF \
  -DCMAKE_C_FLAGS=-DSATURN_TRACE_PROFILE && ninja -C trace saturn_host
bash /tmp/nights23/measure-trace "$V" "$V-m"   # état à 3300, .code, captures, master_traces
```

La référence de fenêtre est p64/source (runtime e411524 = cd89d27 pour sh2.c,
`saturn_blocks.inc` de 38 457 octets). Sur cette source, cd89d27 et af8ddab
donnent 51 713 753 entrées, 514 573 admissions et 1 239 816 refus esclave.
Le préfixe sans fenêtre vérifie la simulation uniquement. Pour un changement
du générateur, reconstruire m0recomp puis régénérer la source dans un autre
dossier avec les deux entrées `final/merged.code` et
`final/coverage/hot.blocks`. Ne pas réutiliser les anciens profils GCC.

```bash
cmake --build /tmp/satopt/tests -j4 --target saturn_trace_test saturn_sound_cpu_test saturn_mix_test saturn_block_test saturn_dsp_test
ctest --test-dir /tmp/satopt/tests -R '^saturn_' --output-on-failure
```

Ce build temporaire peut disparaître. Vérifier son CMakeCache ou reconfigurer
depuis le dépôt moteur. Pour tester la fenêtre, les scripts d’audit visent
un binaire fixe. Les copier avec un nom neuf et garder le même répertoire
pour leurs chemins relatifs. Les noms commençant par bios activent le BIOS.

```bash
cd "$D/audit-jeu"
sed "s|../slave-pgo/linux/saturn_host|../$V/linux/saturn_host|g" paced > "$V-paced"
bash paced "bios-ref-$V"
bash "$V-paced" "bios-$V"
bash paced "hle-ref-$V"
bash "$V-paced" "hle-$V"
python3 stats.py "bios-ref-$V" "bios-$V" "hle-ref-$V" "hle-$V"
```

Répéter avec des noms distincts et inverser l’ordre. Utiliser aussi
`unpaced` pour contrôler le débit libre. Les commandes historiques du
protocole ci-dessous écrasent les relevés homonymes si relancées telles quelles.
Pour la campagne, `src/explore/auto.c` et `tools/saturn_native.py` lancent
la collecte native via DEEPEEL_SAT_NATIVE et DEEPEEL_SAT_SEED. La provenance,
les données, les fourches et la carte PNG dépendent encore de deepeel.
Résoudre les métadonnées via TASVideos avec deepeel tasdb avant tout replay
de film. Le test synthétique de fenêtre est autonome.

## Journal d’implémentation

| Date et lot | Révision et essai | Résultat et limites | Décision et prochaine action |
|---|---|---|---|
| 22/12/2026 · 0 | a4633da, audit-jeu | BIOS cadencé 54,02 trames/s. Les 75 % sur bureau restent à reproduire. | Tester le retard borné à une trame avec le même scénario en BIOS et HLE. |
| 22/12/2026 · 1 | 9e6e35e, cad01-build.sh et audit-jeu/bios-ref-cad01 | Référence a4633da à 53,94 trames/s. TASVideos via tasdb emu 0 --id 3810M confirme BizHawk 2.2.1. | Comparer avec et sans DEEPEEL_SAT_RECOVER=1, option désactivée par défaut. |
| 22/12/2026 · 2 | 18b7ba2, wait01/linux/bios.log, compilation avec SATURN_WAIT_PROFILE | 5 tests verts, état BIOS identique à 1 500 trames. 24 666 367 appels maître 06004bde, zéro tour évité. 21 958 348 refus esclave 06005fa2 sur branche retardée. | Tester la garde esclave en premier. Analyser cad01 avec `python3 tools/saturn_frame_audit.py LOG...` (test synthétique et série incomplète vérifiés). |
| 22/12/2026 · 1 | 9e6e35e, audit-jeu/{bios,hle}-{old,new}-cad01.log | États BIOS et HLE identiques à 1 500. Captures GPU et logiciel identiques à 2 700 et 3 300. BIOS 53,99 → 51,34 tr/s (trame 2 985 de 1 336 ms entre lecture et présentation, compilation concurrente), HLE 51,35 → 54,13. p95 lecture → présentation suivante 32,44 → 27,21 et 34,97 → 30,97 ms. Files vides 287 → 251 et 139 → 101 sur 599, 299 échanges chacun. | Série perturbée, ne pas activer par défaut. Audio dummy, files vides et délai logiciel ne mesurent ni coupures réelles ni latence écran. |
| 22/12/2026 · 2 | 96560ee, cad01/linux → guard01/linux avec cad01-build.sh guard01 linux | 5 tests verts, états identiques à 1 500. Instructions hôte BIOS 144,79 → 133,84 milliards, cycles 37,10 → 33,74. HLE 177,23 → 157,01 et 45,64 → 40,02. Une passe, compilation concurrente pendant une partie de la campagne. | Conserver la garde avant décodage. Aucun cache persistant, les lectures restent vivantes. Mesurer en jeu et tester le cache séparément. |
| 22/12/2026 · 1–2 | 96560ee, audit-jeu/*-guard01.log, série isolée, ordre rattrapage puis ancienne cadence puis libre | BIOS 53,36 → 59,43 tr/s, HLE 51,17 → 56,75. p95 entrée → présentation suivante 34,99 → 26,94 et 37,50 → 29,67 ms. Files vides 287 → 248 et 133 → 47. Libre 78,84 et 70,65 tr/s, p95 double 35,77 et 38,94 ms. 24 captures conformes à cad01. | Cible HLE et p95 double manqués. Répéter en alternance, tester le bureau réel. blocks01 perd 13 944 échantillons maître, tester blocks02. |
| 22/12/2026 · 3a | 7aed34a, blocks02/linux, SATURN_BLOCK_PROFILE=fichier SATURN_BLOCK_CPU=master ou slave SATURN_BLOCK_FIRST=1200 SATURN_BLOCK_END=1500 (fin exclue) | 5 tests verts, état BIOS identique à 1 500, sans perte signalée. 23 075 078 entrées maître dont 17 754 563 à 06004bde. 27 504 570 candidats esclave dont 8 685 904 à 06005fa2. Temps utilisateur sur préfixe, sans LTO, 14,23 s sans profil, 14,53 maître, 14,34 esclave. | Une passe. L’esclave est observé avant chaque pas de rattrapage, le maître à l’entrée de blk_run. Mesurer aussi la partie et les sorties. Ne pas fusionner les deux profils. |
| 22/12/2026 · 3b | af8ddab, fenêtre FTCSR, 5 tests Saturn verts, 1 120 combinaisons face au pas normal | Au plus 12 cycles manquants, MOV.B aligné, TST ou BT/S avec ADD et attente MA prouvée. Repli si IRQ en attente, DSP actif ou borne incertaine. Mesures en jeu à refaire. |
| 22/12/2026 · 3b | 85c469f, lead01, 5 tests verts | 280 combinaisons supplémentaires de test face au pas normal (avance 0–9, cache, échéance, deux traces). États BIOS et HLE identiques à 1 500. | Admettre seulement les traces entièrement couvertes par l’avance déjà acquise, attentes comprises. Aucun report de pas esclave. Mesurer l’utilisation avant toute extension. |
| 22/12/2026 · 3a | 85c469f, audit-jeu/bios-{none,master,slave}-lead01.log, BIOS libre sans LTO ni PGO | 66,85 → 65,69 ou 64,76 tr/s, une passe par mode. 12 captures identiques à cad01. Aucun rejet de table signalé. | Profils utilisables pour sélectionner les candidats, ne pas comparer le débit à guard01 LTO + PGO. |
| 22/12/2026 · 3c | Prototype local rank01/game, sans modification moteur | 8, 32 et 64 cas donnent 3 968, 13 222 et 29 592 octets de source C sur master-lead01.blocks. | Essai de génération isolé. Aucune mesure de code machine ni de gain sur ces variantes. |
| 22/12/2026 · 3c | 0d311a4, générateur et 5 tests verts, final/merged.code et audit-jeu/master-lead01.blocks | Sélection historique vide sur ce profil. SATURN_BLOCK_LIMIT=8, 32 ou 64 produit 3 968, 13 222 ou 29 592 octets. tasdb emu avec le CUE, 0 --id 3810M confirme BizHawk 2.2.1. | Classement facultatif. Entraînement commun avec les deux préfixes et les 3 300 trames synthétiques BIOS. |
| 22/12/2026 · 3a | 2d8b287, 5 tests verts, dont bilan des refus et cas à quatre pas | Compiler avec -DSATURN_TRACE_PROFILE et régler SATURN_BLOCK_FIRST et SATURN_BLOCK_END sans SATURN_BLOCK_PROFILE pour préserver les boucles liées. La ligne master_traces distingue entrées, candidats, pas potentiels, admissions, pas effectués et six refus. | Les lectures FTCSR liées comptent dans executed. Le C de diagnostic change la taille source et remplace 060063da par 0600d5b6 à 64 cas. Les ensembles 8 et 32 restent identiques. Mesurer séparément. |
| 22/12/2026 · 3c | 0d311a4 et 2d8b287, train.sh et p64/game.log | Essai rejeté. --pads attend 8 octets par trame et ne lit que 825 trames du fichier de 6 600 octets. | Repartir sans réutiliser les profils, avec SATURN_PADS, le lecteur de fenêtre sous Xvfb et la limite à 3 300. Contrôler movie frame 3000. |
| 22/12/2026 · 3a | 2d8b287, p64/window.log, BIOS 2 700–3 299, sans PGO | 51 393 554 entrées, 2 012 733 candidats, 533 247 admissions. 2 029 948 pas directs pour 8 202 838 potentiels. 1 372 983 refus esclave et 106 503 échéances, bilan exact. | La fenêtre de synchronisation reste le frein principal parmi les candidats. Aucune conclusion de débit pendant les builds. |
| 22/12/2026 · 2 | e411524, SATURN_WAIT_CACHE, 5 tests verts | Validation des 12 octets du balayage à chaque consultation. Tests de modification des données, alias, restauration de mémoire, écriture esclave et DMA. | Cache expérimental désactivé par défaut. Mesurer le coût de comparaison. |
| 22/12/2026 · 2 | e411524, p64/{plain,cached}-{bios,hle}.log, LTO sans PGO, compteurs de traces actifs | Les quatre états à 1 500 sont identiques aux références respectives. Cycles BIOS 49,37 → 47,08 milliards et HLE 57,95 → 55,37. Instructions BIOS 153,32 → 153,52 et HLE 180,45 → 180,83 milliards. | Une passe avec concurrence. Hausse des instructions et baisse des cycles inférieure à 5 %, maintenir le cache désactivé. |
| 22/12/2026 · 4 | cd89d27, cinq tests verts et python3 tests/test_saturn_frame_audit.py | Compiler avec -DSATURN_DEVICE_PROFILE, activer DEEPEEL_SAT_FRAME_AUDIT=1 et DEEPEEL_SAT_VAUDIT=1. python3 tools/saturn_frame_audit.py --compare-pcm LOG1 LOG2 compare les empreintes des mots stéréo avant mise en file. | Les temps incluent le coût des sondes. Longue si simulation à fin de présentation dépasse 1/59,82 s. Le temps Vulkan mesure les attentes CPU sur les clôtures. |
| 22/12/2026 · 4 | cd89d27, device/window.log, BIOS sans LTO, simulation à présentation | Sur 599 trames, 151 longues avec 263 commandes VDP1 et 1,90 ms d’attente Vulkan en moyenne contre 77 et 0,19 ms. DSP 0,87 ms, 68k et transfert du contexte 0,47 ms, voix 0,35 ms, mixage 0,10 ms, timers 0,03 ms. | Compilations simultanées. Ne pas prioriser le 68k complet. Les commandes sont comptées par trame, une liste peut en traverser plusieurs. |
| 22/12/2026 · 2–3 | e411524, p64/plain-game et cached-game | À 3 300, .code et compteurs identiques mais 15 octets différents dans les états. La fenêtre met à jour le .cue.nvram partagé, dont la RTC. | Rejeter cette comparaison. Script play corrigé pour isoler les sauvegardes. Premiers entraînements ref et 8 sur fichier partagé, ne pas conclure sur leur vitesse face à 32 et 64. |
| 22/12/2026 · 2 | cd89d27, device/{isolated,cache}, deux NVRAM neuves | États, .code et NVRAM identiques. --compare-pcm --first 1 --last 3300 valide les empreintes des 4 287 216 mots. p64/match avec le cache reproduit aussi exactement plain-game sans cache en repartant de seed2 (RTC 00:23:24). | Écart antérieur reproduit par la sauvegarde. seed2 provient de la reconstruction locale, identique à replay.nvram. Utilisé pour les entraînements 32 et 64. Aucun gain retenu. |
| 22/12/2026 · 3c | 0d311a4, ref et 8 linux2, états BIOS et HLE à 1 500 conformes | Instructions en milliards 134,18 → 135,37 et 157,36 → 158,87. Section text de size 1 543 116 → 1 548 612 octets. | Contrôler en jeu avant décision. |
| 22/12/2026 · 3c | 0d311a4, rank02, train2.sh, linux2, ordre base1, eight1, rank32, rank64, eight2, base2 | Quatre train.code identiques. Huit états de préfixe conformes aux références BIOS et HLE. Six fenêtres BIOS à 3 300 trames avec états, .code, NVRAM et quatre captures identiques. | Conserver la sélection historique. Le classement accroît les instructions dans chaque comparaison. Les temps restent à confirmer. |

| 22/12/2026 · 3b | Séance 2, /tmp/nights23, extraction de campagne.tar.gz (SHA vérifié) | Constat : la source générée embarque son runtime. ref/source = 85c469f avec inc vide ; p64/source = e411524 avec inc de 38 457 octets. Un premier build ftcsr01 compilait l’ancien runtime, arrêté. | Superposer targets/saturn de la révision (overlay.sh) avant tout build. Ne pas comparer les exécutables rank02 à un build superposé. |
| 22/12/2026 · 3b | cd89d27 et af8ddab superposés sur p64/source (cd02, ftcsr03), build sans LTO avec SATURN_TRACE_PROFILE | Compteurs identiques : 51 713 753 entrées, 1 840 757 candidats, 514 573 admissions, 1 920 165 pas, 86 368 échéances, 1 239 816 refus esclave. .code et NVRAM identiques. | Le lot 3b n’admet rien de plus en jeu. |
| 22/12/2026 · 3b | Sonde locale poll01 sur ftcsr03, non commitée | Deux exécutions, 2 610 857 puis 2 948 180 sondages, zéro admission. Hors motif d’opcode : 2 136 055 puis 2 309 113 ; retard esclave > 12 cycles : 474 802 puis 639 067. À la PC esclave (seconde exécution) : 06005fa2 (BT/S) 563 941, 06005f9e (MOV.B @FTCSR) 402 753, 06005fa0 (TST) 176 437. Retard 1 cycle 334 186, 2 : 432 331, 3 : 937 777, 4 : 163 152, 8 : 169 004 ; `ma_until ≥ fin` sur 208 487 sondages. | Cause : `trace_slave_poll` lit à `PC & ~3` ; la boucle du jeu commence à ≡ 2 mod 4. La version instrumentée compte 51 393 340 entrées, la fenêtre émulée varie légèrement avec la vitesse de l’hôte. |
| 22/12/2026 · 3b | Essai relax01, sonde sans motif d’opcode, même source | Admissions 1 354 099, pas 5 504 091, refus esclave 400 245, `operands` 45. État à 3 300, .code, NVRAM et 4 captures identiques. | Rejeté comme solution : les cas générés contiennent des chargements et stockages (89fa, 2089, 24d9…), la commutativité maître/esclave n’est pas prouvée. Sert de borne haute (+163 % d’admissions). |
| 22/12/2026 · 3b | d1ff806, correctif : chargement à la PC esclave, test à PC−2, 5 tests Saturn verts | 560 combinaisons ajoutées en disposition du jeu. Une version admettant aussi la branche BT/S non alignée divergeait : `scu_dsp.cycle_acc` de 1 à 3 cycles face au pas normal sur 31 combinaisons, DSP à l’arrêt ; branche laissée refusée. En jeu (fix01, sans LTO) : admissions 514 573 → 705 239, pas 1 920 165 → 2 645 298, refus esclave → 1 049 150, échéances 86 368 inchangées. État à 3 300, .code et captures identiques. | Conserver. Construction LTO + PGO de d1ff806 (fix02) et de cd89d27 (cd02) superposés, puis séries alternées. |
| 22/12/2026 · 3b | d1ff806 superposé (fix02), LTO + PGO, train2.sh, états BIOS et HLE à 1 500 | Identiques à slave-pgo/linux (bios.state, hle.state). En jeu à 3 300 : admissions 705 239, pas 2 645 298. | Lot clos côté état. Les séries alternées contre cd02 restent à faire, priorité basse. |
| 22/12/2026 · R | Audit de la séance 3 : générateur (agent), perf fix02, ICOUNT, HISTF 2700–3290, saturn_frame_audit.py | Le générateur ne traduit aucun code de jeu. L'esclave passe ≈ 84 % de son horloge dans sa boucle FTCSR, exécutée à la pièce. `blk_run` 30,6 %. 13,94 ms par trame, p95 28,92 ms. | Objectif réaffirmé par le propriétaire : recompilation C intégrale. Lots R0 à R5 ci-dessus. |
| 22/12/2026 · R2 | b395b8e, 5024374 : accueil des runs recompilés, relevé par instruction, tampon WRAM | 5 tests Saturn verts après chaque commit. Aucun run généré encore : l'émetteur est en cours. | Conserver. `sequential` toujours inline quand `SATURN_CODE_HEADER` est défini. |
| 22/12/2026 · R1 | code00 (5024374 superposé, `-DSATURN_CODE_PROFILE`, sans LTO), fenêtre test.p1 | BIOS : 50 520 PC couverts ; HLE : 42 091. TAS complet BIOS terminé (`rowsA`), HLE en cours (`rowsC`). | Fusionner les quatre relevés avant régénération. Les relevés restent hors du dépôt. |
| 22/12/2026 · R0–R3 | c48b6f7 : parc esclave, émetteur `saturn_code.h`, accueil des runs dans `blk_run`, bancs `saturn_park` et `saturn_code`, 7 tests Saturn verts | Essais rejetés en chemin : émetteur périmé (aucune branche différée émise, détecté au banc) ; BT/S et BF/S émis sans slot (`GEN_COND`) ; pipeline IRQ forcé à 0 par le code généré (capturé à l'entrée du pas, effacé par une instruction masquante) ; boucle directe `blk_kind` qui court-circuitait les runs ; attente `in_dmac` non gardée. Cas 99 : un maître arrêté mi-instruction laisse `extra_cycles` au pas esclave suivant dans l'interpréteur, exclusion explicite (pas une mesure). Deux kills par RAM : journal de trace non borné dans le tmpfs. | Conserver. Banc vert (150 et 400 cas × 2 modes, semences 0 et 0x5bd1e995). Régénérer et lancer la campagne R4. |
| 22/12/2026 · R4 | c48b6f7, source rc02 sur le disque Windows (m0recomp de tests2, `code-merged.rows` + `final/coverage/hot.blocks`) | Première tentative : `--coverage $N/final/merged.code` puis `$N/hot.blocks`, chemins inexistants (en-tête invalide) ; bons fichiers : `/tmp/nights23/final/code-merged.rows` et `native-20261221/final/coverage/hot.blocks`. Source : 11 384 runs, 74 426 instructions, runtime identique à l'arbre, +44 `GEN_DELAYED`. Build sans LTO en cours. | Vérifier les états à 1 500, puis LTO + PGO. |
| 22/12/2026 · R4 | 353c87c : code généré en 76 unités de 150 runs, `-Wl,--allow-multiple-definition` | Un seul `sh2.c` de 13 Mo dépasse 4,5 Go sous GCC (même avec `ggc-min-*`) et sous clang (`-O1` compris) ; tué deux fois. Banc `saturn_code` en deux unités (une bibliothèque objet créait un cycle Ninja, jamais construite : copie générée par `file(GENERATE)`). | Conserver. Build rapide complet : 133/134, `-j1`. |
| 22/12/2026 · R4 | c48b6f7 + découpage, build rapide rc02, états à 1 500 | BIOS et HLE différents (3 573 et 4 305 octets). Essais rejetés en chemin : `SATURN_CODE_LIMIT=n` dichotomie (0 à 128 runs identiques, divergence dès le run 284) ; « run 285 coupable » faux (index de bloc +1) ; instrumentation qui sautait la comptabilité (instruction exécutée deux fois) ; champs d'opcode mal lus dans `saturn_op_uses_bus` (les cas 2 et 6 étaient exacts : `0x2219` est AND, `0x6ee9` un SWAP) ; recompilations de partie qui n'entraient jamais dans l'archive statique liée ; commandes Ninja capturées avec guillemets échappés (en-tête non inclus). | Outils fiabilisés : `part.cmd`, `ar.cmd`, `sh2.cmd`, `link.cmd` sans échappement, archive reconstruite après chaque partie. |
| 22/12/2026 · R4 | e378256 : pipeline IRQ des runs comme le pas enchaîné, sortie sur IRQ prête | 7 tests Saturn verts, banc 400 cas × 2 modes, 2 semences. **États BIOS et HLE à 1 500 identiques** à slave-pgo/linux. | Conserver. Première exécution recompilée exacte sur la ROM. |
| 22/12/2026 · R4 | e378256, rc02/quick contre ref-quick (fix02 sans LTO), 3 séries alternées, préfixe p1500 | **Recompilé plus lent** : BIOS 14,5 → 20,7 s, HLE 17,0 → 24,2 s. Instructions 155,0 → 172,6 G (BIOS), 182,4 → 202,3 G (HLE) ; cycles 45,8 → 65,2 G et 53,7 → 76,2 G. ≈540 octets de code par instruction, 137 Mo de binaire. | Pas de gain : le cache d'instructions est perdu. Réduire le chemin rapide avant toute campagne PGO. L'estimation de −15 à −25 % était fausse. |
| 22/12/2026 · R4 | e378256, source rc02 instrumentée (compteurs de sortie de `chain()`, refus d'`idle()`), hors dépôt, 1 500 trames, états identiques | HLE, chemin libre : attente non sautée 46 % des pas (2,9 par appel), IRQ possible non prête 20 % (62 M d'appels à 1,2 pas), vidange à l'échéance 34 % (11,4 par appel). BIOS : idem plus 18,6 M d'appels à 0 pas (PC hors WRAM, donc pas complet). Les refus d'attente (59,7 M) tiennent à une seule paire : maître `0606824a` (délai compté `ADD #-1,R5 … CMP/GE … BT/S`, deux accès WRAM) pendant que l'esclave est dans le parc FTCSR (`06005f9e`) ; `idle()` n'écoute que `slave_waits`, pas `slave_park`. | Attributions par catégorie à ±20 % entre deux builds (même état) ; les totaux par sortie sont stables. Rectifier : ≈1,8 Ko de code généré par instruction (137 Mo / 74 426), pas 540 octets. |
| 22/12/2026 · R4 | Deux essais pour sauter cette attente, non conservés | a) `idle()` accepte l'esclave parqué et prend `idle_ticked` : refus 58 M → 6,5 M, BIOS identique, **HLE à 9 octets dès la trame 26, son seulement** (`slot_pos[7]`, un registre du slot 7, état SCSP). Cause : `saturn_snd_tick` exécute le 68K du tick puis synthétise les échantillons ; l'ordre écriture de registre / échantillon dépend de la taille des ticks. b) même acceptation par le chemin pur (`owed += laps×coût`, pas de tick) borné au prochain événement de timer de l'esclave : diverge dès la trame 29 sur le CPU (HLE 11 651 octets, BIOS 9 812) ; cause non étabie, abandonné. | Un saut de tours n'est exact que si aucun tick de périphérique n'est regroupé. Option à décider : découper le son par échantillon (68K jusqu'à l'instant de l'échantillon, puis un échantillon), indépendant du découpage des ticks — plus fidèle, mais change la référence (états et captures à refaire). |
| 22/12/2026 · R4 | Correctif de `chain()` : arrêt seulement si une IRQ est prête au niveau SR actuel ou si SR vient de changer (LDC, RTE) | 7 tests Saturn verts (arbre propre HEAD + correctif, GCC sans LTO, disque Windows). Sur ROM (binaire diagnostic rc02, 1 500 trames) : **états BIOS et HLE identiques** ; sorties « IRQ possible » 88 M → 5 M (HLE), 81 M → 5 M (BIOS), sorties à un seul pas 158 M → 74 M. Temps (séries alternées, rc02 avec runs recompilés) : HLE 27,0 → 25,5 s (−5,5 %), BIOS 22,9 → 22,1 s (−4 %). Premier essai sans effet : critère posé après `step_body` seulement, alors que les sorties viennent des runs générés (2 188 arrêts) ; critère déplacé au test commun de fin de boucle. | Conserver. L'arbre de tests clang (`tests2`) ne construit plus : erreur sans rapport dans `targets/meta/runtime/gbl_boot_hle.c` (`gbl_insn_cyc`), à part. |
| 22/12/2026 · R4 | Correctif du son, commité `94f0031` (moteur) : `saturn_snd_tick` coupe la tranche à chaque échantillon (68K jusqu'à l'échantillon, échantillon, recommence) ; `idle()` saute l'attente maître quand l'esclave est dans le parc FTCSR (`slave_park`). Arbre propre GCC sans LTO. | **Captures BIOS à 3 300 trames identiques à la référence** (GPU et logiciel, 2 700 et 3 300). 7 tests Saturn verts. États à 1 500 : **6 160 octets (BIOS), 3 295 (HLE)** contre l'ancienne référence, CPU maître identique ; écarts dans le driver son, l'ordre du journal d'IRQ, les tags de cache, 6 octets de l'esclave en BIOS. Nouvelle référence : `native-20261221/slave-pgo/linux-94f0031/`. Temps d'une exécution, 1 500 trames avec pads : BIOS 14,9 s, HLE 16,1 s (non comparable aux relevés rc02 instrumentés ; HLE à remesurer au calme). | Un premier report du patch dans l'arbre propre avait perdu l'appel du 68K : budget inchangé, boucle infinie dans `saturn_park_test`. Le test bloqué était un vrai défaut. Pas d'oracle PCM sur cette passe (pas de `DEEPEEL_SAT_VAUDIT`). |
| 22/12/2026 · R4 | `94f0031` contre `7a9595b`, deux binaires GCC sans LTO construits dans le même arbre avec les mêmes options, 1 500 trames avec pads, 3 séries alternées, temps mur d'une exécution | BIOS 15,6–15,8 s contre 15,6–15,8 s ; HLE 18,4–18,7 s contre 18,7–18,9 s. | **Pas de gain mesurable** (à ±1 %) : le saut de 46 % des pas du chemin libre ne se voit pas sur ces exécutions. Les 25,0 → 20,5 s vus sur la source rc02 venaient du coût des compteurs de refus d'`idle()`, pas du jeu. Le correctif du son est gardé pour son exactitude (le son ne dépend plus de la taille des tics) ; le saut d'attente est gardé parce qu'il est validé et réduit les pas à profiler, pas pour son temps. |
| 22/12/2026 · R4 | Compactage GEN (brouillon non commité, sauvegarde hors dépôt `W/compact-wip/`) : `n`, `from`, compteurs de pas et registres de faute gardés en registres et rendus aux sorties du run, interlock remplacé par une constante par opcode. Banc `saturn_code_test`. | Banc rouge (`ran=4 stepped=3` sur un `BF/S`) : le brouillon faisait `n += 2` pour une branche différée. À `HEAD`, `n` compte un pas et seul `native_steps` reçoit ses deux états, comme l'interpréteur. Corrigé : `n++`, compteurs séparés. Vert, 6 graines, 150 cas ; 7 tests Saturn verts ; états à 1 500 identiques à `linux-94f0031`. | Défaut ouvert, **présent aussi à `HEAD`** : au-delà de 393 cas (graines 2, 3, 4), cas avec esclave, maître arrêté (`stop=2`) : `dly_adjust` 1 contre 0, état identique. À reprendre avec le parc esclave. |
| 22/12/2026 · R4 | Compactage GEN contre `94f0031`, deux binaires GCC sans LTO construits dans le même arbre, 1 500 trames avec pads, 3 séries alternées, temps mur d'une exécution | BIOS 14,0–14,1 s contre 14,1 s ; HLE 15,6 s contre 15,8–16,0 s. | **Pas de gain, HLE 1 à 2 % plus lent : non conservé.** La charge par instruction n'est pas dans les compteurs mais dans les appels et contrôles par instruction (`sequential()`, `bus_fetch_wait`, `GEN_TAIL`). L'émetteur reste à refaire : opération seule par instruction, contrôle du délai par `room--`, le reste en fin de run. |
| 23/12/2026 · R4 | **Correction des trois relevés ci-dessus** : `saturn_host` de `wt-chain` et des binaires `saturn_host-7a9595b/94f0031` sont construits **sans code recompilé** (l'en-tête n'est donné qu'aux builds diagnostics rc02). Profil `perf` de ce binaire, HLE 1 500 trames, sans symboles `code_NN` : `blk_run` 27 %, `slave_park` 10 %, `chain` 4,6 %, `step_inner` 3,5 %, `wait_loop` 1,6 %, `idle` 0,9 %. Désassemblage d'un run recompilé (rc02) : 10 instructions SH-2 → 5 Ko, ≈500 octets par instruction, sorties froides (vidange) gardées en ligne. | Les « pas de gain » de `94f0031` et du compactage valent pour le chemin **non** recompilé : compactage inerte dans ce binaire, ses macros ne sont compilées qu'avec l'en-tête. Captures 3 300 et états à 1 500 de `94f0031` validés sans recompilation aussi ; les variantes F/G rc02 l'ont été à 1 500 seulement. | Base recompilée propre en construction : `W/wt-base` (`94f0031` + en-tête rc02, 76 parties) et `W/wt-chain/bc` (compactage + en-tête régénéré). Le temps différé d'`owed` en fin de run est écarté : `bus_fetch_wait`, `cpu_now` et `slave_catch_up` lisent `cycles + owed` à chaque instruction. |
| 22/12/2026 · R0 | Parc esclave, non commité, banc `saturn_park_test` (parc contre pas à pas, 24 000 cas) | Six défauts trouvés et corrigés ; dernier correctif non rejoué (interruption). Tests existants verts après les quatre premiers. | Rejouer, inscrire au CMake, commité. Le parc est refusé sans `bus_cache`, comme `trace_slave_poll`. |
| 23/12/2026 · soir | **Changement de cible : un port natif** (orientation en tête de document). Aucune mesure nouvelle. | Le code généré ne doit plus porter le micro‑timing du SH‑2 ni la comptabilité de couverture ; le temps avance par événements (ligne, trame, échantillon, attente), pas par cycle. La comparaison d'états à 1 500 cesse d'être le juge du binaire natif. | Les builds rc02 et `wt-base/b`, `wt-chain/bc` restent utiles comme oracle cycle exact. Prochain lot : code généré « opération + mémoire », ordonnanceur par événements, puis relever le protocole maître/esclave sur la ROM. |

### Bilan de la première comparaison 3c

Même générateur et même profil maître, aucune trace émise par la sélection
historique. Les préfixes à 1 500 trames comptent 372 095 467 pas maître
sous BIOS et 365 088 066 en HLE. Les colonnes BIOS et HLE donnent les
milliards d’instructions utilisateur des préfixes. Les colonnes suivantes
concernent les 3 300 trames BIOS, démarrage et processus de fenêtre inclus.
La dernière colonne couvre les trames 2 701–3 299, via saturn_frame_audit.py.

| Essai | text (octets) | BIOS | HLE | Instructions (Md) | Cycles (Md) | Défauts L1i (M) | p95 double (ms) |
|---|---:|---:|---:|---:|---:|---:|---:|
| base1 | 1 543 116 | 134,18 | 157,36 | 368,21 | 115,77 | 33,10 | 161,24 |
| eight1 | 1 548 612 | 135,37 | 158,87 | 371,30 | 108,64 | 32,11 | 37,53 |
| rank32 | 1 554 564 | 136,56 | 160,27 | 373,73 | 106,12 | 29,83 | 38,01 |
| rank64 | 1 564 468 | 136,49 | 160,19 | 373,67 | 105,94 | 28,58 | 37,35 |
| eight2 | 1 548 612 | 135,37 | 158,87 | 371,53 | 104,55 | 41,62 | 36,65 |
| base2 | 1 543 116 | 134,18 | 157,36 | 368,75 | 175,85 | 30,62 | 49,15 |

base1 subit une forte pression mémoire pendant les compilations. Les cycles
de base2 restent atypiques malgré la fin des builds. La dispersion empêche
de conclure à un gain de vitesse. Aucun p95 double ne passe sous 33,43 ms.
Le PCM a été comparé pour le cache, pas pour les quatre exécutables PGO.

| Vérification locale | Résultat |
|---|---|
| SHA-256 de campagne.tar.gz | d018512307cc117caa9846919a212cd5f3285a233e82b876ce8f75a39f28380c |

Dans `audit-jeu`, script `bash lead01-free bios-NOM` avec
`DEEPEEL_SAT_FRAME_AUDIT=1`, `SATURN_BLOCK_FIRST=2700`,
`SATURN_BLOCK_END=3300`. Laisser SATURN_BLOCK_PROFILE absent pour la référence.
Pour chaque CPU, fixer SATURN_BLOCK_CPU à master ou slave et SATURN_BLOCK_PROFILE
à un chemin absolu inédit. Les fichiers `master-lead01.blocks` et
`slave-lead01.blocks` contiennent respectivement 10 048 et 1 676 lignes de
données. Le maître entre 34 690 538 fois à 06004bde sur 51 466 548 entrées.
L’esclave présente 14 252 680 fois chacun des PC 06005f9e, 06005fa0 et
06005fa2 sur 73 167 966 candidats. Les unités des deux profils diffèrent.

`DEEPEEL_SAT_FRAME_AUDIT=1` écrit sur stderr une ligne `frame_audit` avec
le numéro de trame, les instants monotones en ns (entrée et sortie de
saturn_run, lecture des commandes, début et fin de présentation, début et
fin de temporisation), les octets audio en attente avant ajout, le changement
de tampon VDP1 et le masque de commandes. Un échange ne garantit pas des
pixels différents. Le rattrapage conserve une période au maximum et oublie
le retard après changement de focus ou quatre périodes de retard.

Ajouter une ligne par expérience avec les commandes ou le chemin des relevés,
la référence, les mesures avant/après, les tests, les écarts éventuels et
la raison de conserver ou d’abandonner la modification. Noter tout travail
non commité avant une nouvelle interruption.

## Audit de référence du 22 décembre 2026

### Décision

Traiter en premier la régulation des trames et les attentes SH‑2. Pour augmenter
le débit du C généré en jeu, rendre les blocs compatibles avec un esclave actif
avant d’en émettre davantage. Reporter le portage GPU supplémentaire et la
recompilation complète du 68000 jusqu’à une nouvelle mesure après ces travaux.

## Protocole

- Lecteur Linux LTO + PGO, runtime m0boy a4633da, SHA‑256
  `2d1992253435632a772dc4da37908c8df1eb2d5b240563b23bd6392393f64c11`.
  Ryzen 7 PRO 6850H, Vulkan sous Xvfb, SDL audio dummy. Le mixage et la mise
  en file sont sollicités, le serveur audio et le compositeur du bureau restent
  hors mesure. Le processus cadencé utilise amdgpu (compteur DRM gfx actif).
- Dans `output/nights/native-20261221/audit-jeu/`, scripts locaux
  `bash run bios`, `bash run hle`, `bash paced biospace`,
  `bash unpaced biosmute --mute`. Un processus à la fois, chacun sur 3 300
  trames. Entrée synthétique de fenêtre, Start pendant 5 trames sur 90,
  masque libretro 8 sur deux octets little-endian, zéro sinon.
  Le film de couverture reste indépendant de ce test.
- `DEEPEEL_SAT_VAUDIT=1`, `perf record -e cycles:u -F 199`.
  Un intercepteur local date SDL_GetKeyboardState avec CLOCK_MONOTONIC
  une fois par trame. `python3 stats.py bios hle biospace biosmute` isole
  les 598 intervalles entre les relevés 2701 et 3299, hors captures GPU
  et log des captures aux trames 2700 et 3300. Les deux modes n’atteignent
  pas les mêmes positions au même numéro de trame. Comparer les variantes
  à entrées et mode identiques. Une passe par configuration, chiffres
  indicatifs sur cet hôte.

## Mesures dans Spring Valley

Les captures Vulkan de 2700 et 3300 montrent la partie dans les deux modes.
Le budget NTSC est de 16,72 ms à 59,82 Hz. Le débit brut correspond au
nombre de trames divisé par la durée totale, sans moyenne de fréquences.

| Mode | ms/trame | Médiane ms | p95 ms | Trames/s | Au-delà du budget |
|---|---:|---:|---:|---:|---:|
| BIOS libre | 13,92 | 10,77 | 26,21 | 71,82 | 23,4 % |
| HLE libre | 15,24 | 11,73 | 28,78 | 65,61 | 23,4 % |
| BIOS libre muet | 13,78 | 10,61 | 25,51 | 72,56 | 23,4 % |
| BIOS cadencé | 18,51 | 16,73 | 31,84 | 54,02 | — |

Sous BIOS cadencé, 90,3 % de la cible. Les captures GPU de 2700 et 3300
sont identiques octet pour octet au mode libre. La temporisation volontaire
rend le taux de dépassements peu informatif en mode cadencé. Le témoignage
de 75 % sur le bureau reste à reproduire avec le son réel, la même scène
et le même environnement graphique.

En muet, l’écart de débit brut est proche de 1 % sur une passe.
Les captures BIOS restent identiques. saturn_snd_tick représente encore
9,1 % des cycles utilisateur.

### Où vont les cycles utilisateur en jeu ?

| Symbole, coût propre après LTO | BIOS | HLE |
|---|---:|---:|
| blk_run | 27,6 % | 26,3 % |
| wait_loop | 11,2 % | 10,8 % |
| slave_catch_up_run | 10,1 % | 9,5 % |
| saturn_snd_tick | 8,9 % | 8,5 % |
| step_inner | 6,8 % | 7,8 % |
| chain | 6,1 % | 6,4 % |
| saturn_vdp1_walk | 4,4 % | 4,7 % |
| native_sequential | 4,0 % | 4,7 % |
| sat68k_md_full_execute | 1,2 % | 1,0 % |

Les fonctions intégrées par le compilateur sont attribuées à leur appelant.
Ces parts d’échantillons indiquent les zones à étudier, sans prédire les gains.

Sur les 3 300 trames, démarrage inclus, le temps moyen dans present est
de 0,19 ms sous BIOS et 0,26 ms en HLE. Les attentes Vulkan cumulées
représentent 0,27 et 0,31 ms/trame, susceptibles de recouvrir d’autres
mesures. Le compteur Vulkan frames reste à zéro dans ce chemin, utiliser
le dénominateur de la fenêtre. Une partie du travail VDP1 a lieu pendant
saturn_run. Une mesure GPU horodatée reste nécessaire avant tout déplacement
du parcours des commandes.

## Audit de la recompilation du 22 décembre 2026 (séance 3)

Lecture du générateur et du runtime à d1ff806, puis mesures sur fix02
(d1ff806 superposé, LTO + PGO, fenêtre 2700–3 300, unpaced, une passe).

### Générateur (m0recomp)

- La branche Saturn de `recompiler/src/main.cpp` recopie `targets/saturn` et
  n'écrit que deux fichiers dérivés du jeu. `saturn_native_ops.inc` contient
  un `SATURN_NATIVE_OP(word)` par opcode observé dont le décodage est
  séquentiel, sans seuil de fréquence (9 037 entrées pour NiGHTS, table de
  sauts de 256 Kio). `saturn_blocks.inc` vient de `saturn_blocks.h` : au plus
  32 traces de 3 à 8 opérations registre, plancher max(10 000, maximum / 16).
  **Aucun code de jeu n'est traduit en C** et le générateur n'a pas d'émetteur
  SH‑2. La spécialisation par opcode avait été mesurée à ≈0 (PERF.fr.md).
- `add_optimise()` n'est jamais appelé pour Saturn : les projets générés par
  CMake n'ont ni `-march` ni `M0BOY_PGO` par le module commun. La liste de
  recopie du runtime est codée en dur (un fichier nouveau est oublié).
- Entrées de couverture disponibles : `coverage.sh2` (13 885 opcodes, sans
  adresses) et `hot.blocks` (24 221 entrées de bloc du maître, 16 octets
  chacune, échantillonnées esclave à l'arrêt). Aucune ne donne les octets de
  chaque instruction exécutée : entrée manquante d'une recompilation intégrale.

### Exécution en jeu

| Mesure (fenêtre 2700–3 300) | Résultat |
|---|---|
| `perf`, coût propre | `blk_run` 30,6 %, `step_inner` 14,3 %, `slave_catch_up_run` 6,1 %, `chain` 5,1 %, `native_sequential` 4,5 %, son (DSP, `saturn_snd_tick`, 68k) ≈9 %, VDP1 ≈3 % |
| Horloge par trame | 478 660 cycles SH‑2 pour chaque CPU |
| Pas interprétés par trame (`DEEPEEL_SAT_ICOUNT`, trames 2900–2999) | maître 6 319, esclave 107 833 |
| Histogramme des PC interprétés (`DEEPEEL_SAT_HISTF`, 591 trames) | esclave 72 364 782 pas, dont 27 972 114 à 06005fa0 (TST, BT/S, sortie) et 13 988 046 à 06005fa0 − 16 (MOV.B @FTCSR) ; maître 6 220 068 |
| Boucle FTCSR de l'esclave (06005f9e) | 58 % des pas interprétés, ≈ 23 700 tours par trame, 16 ou 17 cycles le tour : ≈ 84 % de l'horloge esclave |
| Traces générées (fix01) | 705 239 admissions pour 51 713 753 entrées de bloc (1,4 %) |
| Cadence libre (`saturn_frame_audit.py`) | 13,94 ms de simulation, 0,41 ms de présentation, p95 28,92 ms, p99 30,91 ms, p95 double 40,51 ms |

Les compteurs de diagnostic forcent la boucle esclave par `step_inner`. Sans
eux, `slave_poll_step` exécute les trois instructions à moindre frais, mais
toujours avec un tick périphérique chacune et un rattrapage après chaque
instruction du maître. La boucle attend `FTCSR & R1` non nul (R1 porte
l'adresse de FTCSR, donc le bit 7 de capture, pas le débordement) : le
maître réveille l'esclave par une écriture MINIT. Le second pôle esclave
(0600f3a0–0600f990, ≈ 30 M de pas) est du travail réel interprété.

### Diagnostic

1. Le coût dominant vient de l'esclave parqué dans sa boucle de scrutation,
   exécuté à la pièce bien que son état soit une fonction fermée de l'horloge
   jusqu'au prochain événement de ses timers.
2. Le maître s'exécute dans `blk_run` : lecture de l'opcode, table de genre,
   extraction des champs, `switch`, à chaque instruction. Le C généré ne
   couvre que les traces courtes.
3. Son et vidéo pèsent ≈12 % ; ils viennent après les deux CPU.

### Décision

Recompilation C intégrale du code couvert, par PC, avec l'interpréteur pour
tout ce qui n'est pas couvert ou dont les octets ont changé. Le parc esclave
en forme fermée est son prérequis : il rend le rattrapage après chaque
instruction du maître quasi gratuit.

## Plan par ordre de priorité

### 1. Réguler les trames longues et mesurer leur cause

Dans `targets/saturn/host/saturn_window.c`, un dépassement remet l’échéance
à l’heure courante. Une trame courte qui suit perd alors son avance.
Sur les intervalles libres, simuler un rattrapage plafonné à une période
donne 53,88 → 58,43 trames/s sous BIOS et 51,49 → 55,55 en HLE
(`python3 cadence.py bios hle`). Modèle idéal à coût constant, sans
granularité de SDL_Delay. Le p95 sur deux trames atteint 37,45 et 40,44 ms
pour 33,43 disponibles. La régulation seule ne suffira pas.

- Ajouter un relevé facultatif par trame avant/après saturn_run, présentation,
  attente, taille de file audio et échanges de tampons VDP1. Distinguer les
  trames émulées des images effectivement renouvelées. Garder les métriques
  désactivées en production.
- Essayer une échéance absolue avec un retard récupérable d’une trame,
  réinitialisée après pause ou perte de focus. Aucun saut d’instruction,
  d’entrée ou de trame. Conserver si le débit cadencé monte sans hausse des
  coupures audio ni de la latence des commandes. Vérifier sur le bureau réel.

### 2. Éviter de redécoder les mêmes attentes

`targets/saturn/runtime/sh2.c`, fonctions wait_loop, idle, slave_waits.
Le détecteur cherche la branche, copie les registres et simule jusqu’à deux
passages. Compter les appels, refus par motif et tours évités par PC et CPU.
Tester un cache de la structure décodée et des refus purement syntaxiques.
Invalider à toute écriture sur les pages de code, y compris via alias, DMA,
chargement d’état ou second SH‑2. Relire registres, T, données et horloges
à chaque décision. Ne jamais mémoriser un verdict dépendant des données.
Cible expérimentale de 5 % de cycles utilisateur en moins à état identique.

### 3. Recompilation C intégrale (lots R0 à R5)

Le lot 3 d'origine (rendre les traces admises avec l'esclave actif) est clos :
en jeu, 1 239 816 des 1 840 757 candidats étaient refusés par le manque
d'avance esclave avant d1ff806, et le correctif ne couvre que 1,4 % des
entrées. Les lots ci-dessous le remplacent, dans l'ordre de gain attendu.

**R0. Parc esclave en forme fermée** (`sh2.c`, `slave_catch_up`). Quand
l'esclave est dans sa boucle MOV.B @FTCSR,R0 / TST R0,Rj / BT/S −4 /
ADD #imm,Rk, à l'un des trois PC, avec SR I = 0xF, `FTCSR & Rj` nul et le DSP
SCU à l'arrêt, son état à l'horloge cible du maître se calcule : un tour vaut
1 cycle, l'attente MA au test aligné, 1, puis 3 (branche prise et slot), soit
16 ou 17 cycles dans la disposition du jeu et 14 dans l'autre alignement.
Seuls Rk, PC, R0, T, `ma_until` et `pending_load` changent ; les timers
esclave reçoivent la somme en un tick, additive tant que le DSP ne tourne
pas. Valide jusqu'à l'événement suivant des timers esclave (comparaison FRT,
débordement, WDT), rigoureusement après la cible ; sinon pas à pas ordinaire,
toujours exact. Preuve : banc différentiel (parité, phase, cible, échéance
de timer, changement de FTCSR par MINIT, DMA), état à 3 300 identique.

**R1. Relevé de code.** `SATURN_CODE_PROFILE=fichier` dans l'hôte, compilé
avec `-DSATURN_CODE_PROFILE` (coût nul sinon) : une ligne par instruction
exécutée, format `saturn-code-v1`, `hits pc octets(16)` en hexadécimal,
table de 1 Mio d'entrées (les deux moitiés de WRAM), fusion d'un fichier
existant. Le relevé parvient au maître dans `blk_run`, `step_body` et à
l'esclave dans son rattrapage. Hors du dépôt (extraits du jeu).

**R2. Émetteur SH‑2 → C.** `recompiler/src/saturn_code.h`, appelé par la
branche Saturn de `main.cpp` pour un `--coverage` au format `saturn-code-v1`,
écrit `runtime/saturn_code.inc`. Un bloc est une suite d'instructions
couvertes consécutives ; il finit à un transfert de contrôle (branche et son
slot), à une adresse non couverte, à 64 instructions, hors
060006b0–0600082c (services HLE). Toute PC couverte est une entrée
(`switch (entrée)` avec chute) et la garde compare les octets de l'entrée à
la fin du bloc. Chaque instruction est traduite : palier 1 statique
(registre, décalages, chargements et stockages WRAM alignés, BT/BF,
branchements différés et leur slot, comme `blk_run`) ; palier 2, toute autre
instruction séquentielle par `sequential` à opcode constant (le code même de
l'interpréteur, plié par le compilateur), RTE, TRAPA, BRAF, BSRF. Le bloc
rend la main avant tout accès hors WRAM, à l'échéance (vidange puis
rattrapage esclave), à une branche, à un arrêt, à un stockage recouvrant sa
suite, sur `closes_wait`. Le répartiteur de `blk_run` consulte une table par
PC ; `interp_only`, observateurs et sondes ne l'atteignent jamais.

**R3. Banc différentiel.** `tests/saturn_code_test.c` : un programme
synthétique couvre chaque classe d'instruction ; sa couverture passe par
l'émetteur au moment de la construction, le test compare `saturn_run` au code
généré à `saturn_step` pas à pas, états entiers, sur des registres et
échéances aléatoires, esclave parqué puis actif.

**R4. Campagne recompilée.** Relevés sur le préfixe BIOS et HLE
(p1500.pads) et la fenêtre (test.p1), fusion, m0recomp reconstruit,
régénération, LTO + PGO par `train2.sh`, états à 1 500 et 3 300, `.code`,
captures et PCM, trois séries alternées face à fix02.

**R5. Suites.** Esclave recompilé (même fichier, entrée esclave sélectionné,
tick par instruction) ; threads : présentation sur un thread propre (sans
effet sur l'état), génération parallèle, puis DSP si un gain reste ;
`-march=x86-64-v3` par `add_optimise` pour Saturn ; retrait de la table de
sauts de 256 Kio si les opcodes natifs ne servent plus.

### 4. Son, périphériques et vidéo

- Décomposer saturn_snd_tick entre 68k, DSP, voix, timers et transferts.
  Le mode muet conserve la simulation sonore. Mesurer les échéances déjà
  calculées avant de regrouper les ticks jusqu’au prochain échantillon,
  timer, IRQ ou accès visible à la RAM sonore. Comparer aussi les PCM.
  Réexaminer le 68k natif complet si son exécution devient dominante.
- Mesurer la longueur des listes VDP1 et les attentes GPU sur les seules
  trames longues. Si le coût vient du parcours CPU, tester le décodage
  incrémental invalidé à l’écriture. Conserver sur CPU le moment observable
  de fin de dessin et les interruptions. Ne déléguer davantage au GPU
  qu’après mesure des synchronisations et comparaison des images.

## Validation et décision de livraison

- Faire trois séries alternées référence/variante, avec le même compilateur,
  le même entraînement PGO, la même scène et le même mode de son. Ajouter
  au profil PGO une séquence de jeu, le préfixe BIOS de 1 500 trames couvre
  surtout le démarrage. Mesurer cycles et instructions hôte par pas maître,
  instructions des deux SH‑2, débit, p95 et p99. Suivre séparément le coût
  des observateurs de couverture.
- Critères proposés pour la partie NTSC sur l’hôte cible, au moins 59
  trames/s en cadence et p95 sur deux trames libres sous 33,43 ms, sans
  sous-alimentation audio. Contrôler aussi les images et la réponse du jeu.
- Pour chaque changement d’exécution, cinq tests Saturn, cas limites
  IRQ/DMA/cache, états binaires à plusieurs points en BIOS et HLE face
  à leur propre référence corrigée, comparaisons des captures et du son.
  Rejouer ensuite le TAS complet résolu via TASVideos, contrôler la
  couverture et conserver séparément profils, sources et exécutables.
  Si l’état diverge, isoler la première instruction différente avant
  d’attribuer un gain à la variante.

## Binaires Linux et Windows (2026-12-23)

- Lecteur natif porté sous Windows (mingw-w64, LTO et profil PGO de Linux) ; recette dans
  `targets/saturn/LIVRAISON.fr.md` du moteur, scripts dans `nights/win/`.
- Film NiGHTS entier : état identique trame par trame à la référence, pour le binaire Linux
  et pour le binaire Windows sous Wine (4 min 07 s sans son). Vrai Windows non essayé.
- Livraison : `nights/jouer/` (Linux), `nights/jouer-windows/` (Windows). Le disque peut être le
  `.satpack` ou le `.cue` d'origine.

## Fusion dans `main` et 68000 de la Neo Geo (2026-12-23)

- La branche `saturn-p7-lto-pgo` est fusionnée dans `main` de m0boy : c'est `main` qui sert de base désormais.
- Étape 3 du 68000 commun fusionnée aussi : la Neo Geo utilise `targets/m68k/runtime/`, comme la
  Mega Drive et le son Saturn, et son code est compilé par régions. `bus()` et `MD_EXT_BUS` sont retirés.
- Mesures (600 trames, instructions hôte) : Metal Slug natif −9,2 %, Top Hunter natif −17,6 %.
  Natif = interprété = ancien moteur, trame par trame, sur ces deux jeux avec le BIOS HLE.
- Non vérifié : vrai BIOS Neo Geo, autres jeux Neo Geo.
- Étapes 4 et 5 faites (`1fccb02` dans m0boy) : `tests/m68k_forms*` compare le C compilé à l'interpréteur pour toutes les
  formes d'instruction (308 700 exécutions par machine), `docs/M68K.fr.md` décrit l'architecture commune. Deux défauts
  trouvés et corrigés : un MOVEM compilé comptait son temps après ses accès aux périphériques ; les temps DIVU/DIVS du
  profil Gens de la Mega Drive étaient écrasés par la mutualisation.
- Revérifié après ces corrections : film NiGHTS entier, six jeux Mega Drive (natif et interprété, 6 000 trames), Top Hunter
  et Metal Slug, tous identiques.
- Constructions Game Boy monochromes réparées (`780ef31`) ; `native_chain` de deepeel repasse. `sh2_timing` et
  `frontier_kernel` échouent comme avec l'ancien moteur : à analyser.
- Profil de NiGHTS par fil (16 000 trames, sans PGO) : fil principal 68,3 %, fil VDP1 31,7 %. La vitesse dépend donc du
  fil principal, et le son en fait un quart (`saturn_snd_tick`, 17 % du total). C'est le levier suivant.

## Son, Gouraud, bus et bruitages (2026-12-23)

Film NiGHTS entier (69 126 trames, HLE, sans profil PGO), instructions hôte ; un seul passage par ligne.

| Étape (m0boy) | Instructions | Écart | Vérification |
|---|---:|---:|---|
| avant | 2 013,8 G | | |
| `1567d06` voix du SCSP par tables et mots entiers | 1 961,5 G | −2,6 % | film et WAV complet identiques |
| `9d09dd0` Gouraud en un mot, diviseur et copies VDP2/CRAM directs | 1 804,8 G | −8,0 % | film et WAV complet identiques |
| `cbd6d02` synthèse HLE coupée quand le jeu a son pilote | 1 751,1 G | −3,0 % | film synchrone, son volontairement différent |
| `0197c6f` son par blocs de 32 échantillons | 1 661,7 G | −5,1 % | film et WAV complet identiques |
| `35f4417` VDP1 : lignes coupées, réduites, en damier tracées directement | 1 385,1 G | −16,6 % | film et WAV complet identiques |

- **Défaut sonore corrigé.** La synthèse de secours du BIOS HLE lisait ses boîtes aux lettres (`$780`, `$B120`) dans la RAM
  son alors que NiGHTS y avait chargé son propre pilote : ces octets étaient des données du jeu, d'où des notes et un écho
  inventés par-dessus la bande-son. Cause probable des bruitages incorrects signalés ; **à confirmer à l'oreille**. Le
  programme de départ du 68000 est maintenant comparé à celui du HLE à chaque SNDON (`game_sound`).
- Effet sur le film : l'état du jeu (page `$060FFC00`) diffère sur 296 trames de 69 106, par petits décalages qui se
  rattrapent ; la dernière image est identique. Le 68000 n'étant plus perturbé, ses réponses au SH-2 tombent à d'autres
  instants. La référence de relecture devient donc `out/n2r-hle.tick`, et `out/hle1.wav` pour le son
  (`REF=hle1 snd.sh NOM`). Les anciennes, `n1r-hle.tick` et `movem.wav`, ne valent plus que pour les versions antérieures.

- **Son par blocs** : `saturn_scsp_sound_render` calcule 32 échantillons par voix, dans l'ordre des modulations. Tout accès
  du 68000 ou du SH-2 au son vide d'abord le bloc en attente (`saturn_sound_settle`).
- **VDP1** : plus de la moitié des pixels passaient par la boucle générale (réduction rapide 26 %, lignes coupées par le
  bord 17 %, temps seul 17 %). `v1_cut` donne maintenant en forme fermée les positions visibles d'une ligne et son coût ;
  la boucle générale ne sert plus que si la texture peut arrêter une ligne coupée ou si aucune position n'est visible.
- Tests m0boy : tous verts après ces deux étapes ; `meta_pc_target` prend 424 s seul et dépasse son délai de 600 s
  quand la machine est chargée.

## Cache direct, voix rapides, code découvert et image agrandie (2026-12-23, suite)

16 000 premières trames du film (HLE, sans profil PGO), instructions hôte ; un seul passage par ligne.

| Étape (m0boy) | Instructions | Écart | Vérification |
|---|---:|---:|---|
| avant | 293,6 G | | |
| `cc86e22` cache du SH-2 utilisé comme mémoire de travail : accès direct | 278,2 G | −5,2 % | film entier identique |
| `396e490` voix sans évènement dans le bloc : boucle dédiée | 265,0 G | −4,7 % | film et WAV complets identiques |

- **`gen-f` remplace `gen-m`** : le code trouvé par les fichiers `.found.code` y est compilé. Effet sur le film : 1 206 trames
  diffèrent (de 66 183 à 68 609) par petits décalages rattrapés avant la fin ; WAV et dernière image identiques. Sa référence
  de relecture est `out/n2r-genf.tick` ; `out/n2r-hle.tick` reste celle de `gen-m`. Le binaire signale encore 91 instructions
  dans son `.found.code` : à vérifier, le fichier peut être cumulatif.
- **Image agrandie** (`dc8a3dc`) : `SATURN_SCALE=2..4` ou `window`, VDP1 et VDP2 redessinés en Vulkan à 2, 3 ou 4 points par
  point ; les tampons lus par la machine restent exacts. Détails et mesures dans `targets/saturn/VIDEO.fr.md` de m0boy.
  NiGHTS, 6 000 trames sans limiteur, Radeon intégrée : 201 images/s à ×2, 141 à ×3, 102 à ×4.
- Un premier essai à ×3 sur des listes aléatoires a fait réinitialiser le GPU par le pilote. Deux causes traitées : lots
  désormais bornés, et recherche du code de fin de texture faite une fois par ligne au lieu d'une fois par tuile.
- Tests m0boy avant fusion de l'image agrandie : 121 réussis sur 124, 2 ignorés, `meta_pc_target` hors délai (600 s) sous
  charge ; son délai passe à 1 200 s (`ae905bc`), sans nouvelle exécution depuis. Après fusion : les 15 tests Saturn passent.
- `meta_pc_target` passe depuis, en 530 s sous charge.

## Livraison entraînée, format large et 60 images par seconde (2026-12-23, suite)

- **Livraison Linux entraînée** (`gen-f`, profil PGO pris sur le film complet) : 1 146,65 G instructions et 433,6 G cycles pour
  69 126 trames, film identique. Windows : il manquait `vkCmdFillBuffer` dans le `.def` de l'éditeur de liens.
- **Retouches d'un jeu** (`dc92d4f`) : l'émetteur accepte un fichier `*.edits` avec les profils. Chaque ligne donne une adresse,
  l'instruction attendue et le C qui la remplace ou la suit ; l'émission échoue si le disque porte autre chose.
  `targets/saturn/games/nights.edits` contient 20 retouches : le jeu garde les objets jusqu'à `port_wide` points hors de
  l'écran. À 0, film identique sur 69 106 trames comparées. **`gen-w` = `gen-f` + ces retouches**, à utiliser désormais.
- **Format large** (`1444bb2`) : `SATURN_WIDE=16:9`, marges du VDP1 et du VDP2 en Vulkan. Film complet dans la fenêtre :
  les 59 scènes de la référence sont là jusqu'au bout, une seule arrive une trame plus tard ; la position du joueur diffère
  sur 204 trames sur 69 126, écarts toujours rattrapés. Les empreintes de la RAM diffèrent presque partout : le jeu y range
  davantage de polygones. Dans les menus, des objets que le jeu croyait hors de l'écran peuvent se voir sur les côtés.
- Une fenêtre VDP2 « 0..0 » (fermée par le jeu, une colonne visible sur console) traçait un trait vertical à l'ancien bord
  gauche : avec une marge, une fenêtre réduite à la première ou à la dernière colonne compte comme vide.
- **60 images par seconde** (`1bc6c59`) : `SATURN_SMOOTH=1`, images intermédiaires à l'écran seulement, une trame de latence.
  6 000 trames : état du jeu identique à l'octet ; 137 images/s sans limiteur en ×2 et 16:9. Voir `VIDEO.fr.md` de m0boy.
- **Tests m0boy** : 110 tests hors Saturn, tous réussis sauf 2 ignorés (`meta_register_ir_*`) ; 18 tests Saturn réussis.
- **Livrer** : `nights/livrer.sh` (depuis `wt-main`, `gen-w`).

## Lecteur CD accéléré et son sur un fil séparé (2026-12-23, suite)

- **`SATURN_CD_SPEED=2..64`** (m0boy `89a25c4`) : secteurs de données, déplacements et lecture du répertoire plus rapides ; les
  pistes audio gardent leur vitesse. À 1, valeur par défaut, le film complet reste identique.
- NiGHTS, entrée dans le premier niveau depuis le menu : 483 trames à ×1, 437 à ×4, 427 à ×16. Le gain est modeste : le reste
  de l'attente ne vient pas du lecteur.
- Un premier essai à ×8 bloquait le jeu après la trame 590 : les 200 secteurs du tampon étaient pleins avant le démarrage de
  la vidéo. L'accélération s'arrête donc dès que le tampon tient 50 secteurs. ×16 et ×64 passent depuis.
- **Fil séparé pour le son : mis de côté.** Gain estimé à 12 % du calcul au plus, et les écritures du 68000 dans la RAM son ne
  passent pas par `saturn_sound_settle` : le résultat dépendrait de l'ordre des fils.
- **Profils PGO périmés** : toute modification du runtime après `livrer.sh` demande un nouvel entraînement (gcc refuse un
  profil dont les fonctions ont changé). `livrer2.sh` ne sert que juste après `livrer.sh`, sur le même code.

## Code du vrai BIOS compilé, livraison refaite (2026-12-23, suite)

- **BIOS réel** (m0boy `a340988`) : `saturn_emit_port --bios IMAGE` (répétable) ou `SATURN_BIOS` pour `m0recomp` (essayé depuis : voir
  « Livraison n6 »). Le code en ROM a ses emplacements aux adresses cachées et non cachées ; ses littéraux sont lus dans l'image
  fournie. Le suivi statique part du reset : 5 237 instructions (US), 5 431 (JP) ; le reste vient des relevés.
- Instructions hôte avant puis après cinq tours de relevés, image finale identique :

| Essai | US 1.00a | JP 1.00 |
|---|---:|---:|
| 3 000 trames, manette neutre | 47,6 → 33,6 G | 111,4 → 34,1 G |
| 2 500 trames, appuis | 39,2 → 26,2 G | 76,3 → 26,9 G |

- **Cumuler les relevés `.miss`** : chacun ne contient que ce que le binaire ne tient pas. Sans cumul, un tour perd le code du
  précédent.
- **Deux BIOS dans un binaire se gênent** : les tours alternent, l'un gardant 0,4 à 1 M d'instructions interprétées quand l'autre
  tombe sous 3 000. Cause non établie ; un BIOS par binaire évite la question.
- Sans BIOS, film de 69 126 trames identique avec ce runtime. Le binaire qui contient les deux BIOS s'écarte sur 1 206 trames
  entre 66183 et 68609 et redonne l'ancienne référence `n2r-hle` ; cause non cherchée.
- Tests Saturn : 20 sur 20 ; `saturn_port_test` couvre aussi le code en ROM.
- **Livraison** : Linux et Windows reconstruits avec un profil entraîné sur le film ; film Linux identique ; Windows sous wine,
  16 000 trames, image finale attendue ; fenêtre ×2, 16:9, 60 images/s ouverte en Vulkan logiciel. Le binaire Windows ne se
  compilait plus : un champ `far` de `saturn_smooth.h`, macro de `windows.h`, est renommé.

## Livraison n6 (2026-12-23)

- **C généré** : 34 images, 7 065 régions, 234 338 instructions SH-2, 20 éditions sur 20 appliquées.
- **Film** réadapté (`n6.pads`, 69 110 trames, allure 100) : identique avec le binaire d'entraînement, le binaire optimisé et
  la livraison Linux. Livraison : 1 153,43 G instructions, 504,00 G cycles.
- **Installé** en forme `pack` (exécutable et `Nights.satpack` à côté) : Linux 14,6 Mo, Windows 17,2 Mo, disque compressé 169,2 Mo.
  Windows est construit ; le film n’y a pas été rejoué.
- **BIOS compilé par `m0recomp`** (`SATURN_BIOS=IMAGE`) : essayé sur Jackycar, 3 000 trames, BIOS US. Au second tour,
  24 391 instructions interprétées contre 163 millions, 41,0 G instructions hôte contre 125,6, image identique. `m0recomp`
  refusait les `.found.code` contenant des lignes du DSP sonore : corrigé, avec une ligne de ce genre dans le test.
- **Film complet avec le binaire Windows** (`Nights.exe` livré, sous wine, HLE, allure 100) : 69 110 trames identiques à la
  référence du binaire Linux de la même livraison. Un vrai Windows reste à essayer.
- **Livraison refaite** (23 décembre 2026, soir) avec le moteur `ee83429` : 35 images, 7 066 régions, 234 340 instructions.
  Film Linux et film Windows (wine) identiques à `n6h-hle.tick` sur 69 110 trames ; Linux : 1 153,42 G instructions hôte,
  440,11 G cycles. `livre-n6.sh` compare désormais à cette référence.

## Traduction vérifiée, suivi statique et qualité d'image (2026-12-23, nuit)

- **Audit structurel** (`m0boy/tools/saturn_port_audit.py`, test `saturn_port_audit`) : il lit le C généré puis le code machine.
  NiGHTS : 7 066 régions, 222 591 instructions SH-2, 2 097 654 instructions x86, soit 9,4 pour une, chemins rares compris.
  Aucune région n'atteint l'interpréteur ; un appel ajouté exprès fait bien échouer l'audit.
- **Suivi statique seul** (disque sans aucun relevé) : 99,7 % du code exécuté par le film est trouvé (98,2 % auparavant).
  Film joué jusqu'au bout avec ce binaire : 29,9 millions d'instructions interprétées, contre 93 millions auparavant. Son état
  s'écarte de la référence dès les premières trames : mesure de couverture seulement.
- **Piège de mesure** : le `.found.code` à côté du disque est cumulé d'une session à l'autre. Toujours donner
  `SATURN_PORT_MISS=FICHIER` pour un essai.
- **Qualité maximale** (`SATURN_QUALITY=max`) : agrandissement du VDP1 réglé sur la charge du GPU, textures filtrées, dernière
  passe le long des contours. Radeon intégrée, 4 001 trames : 38,7 s, entre ×2 et ×4. Détail : `m0boy/targets/saturn/VIDEO.fr.md`.
- **Grande fenêtre essayée** (1920 × 1080, qualité max) : deux défauts corrigés. La résolution automatique montait à ×7 et
  divisait la vitesse par quatre ; les images intermédiaires tordaient les faces des objets qui tournent. Mesure sur 4 000 trames,
  sans limiteur, une autre fenêtre du jeu ouverte : 71 images/s en 1920 × 1080 et 77 en 640 × 480, contre 249 et 330 en SD
  (la SD a été mesurée avec le binaire précédent).
- **Piège Windows** : `near` et `far` sont des macros de ses en-têtes, donc interdits comme noms de champ ou de variable.
- **Livraison du 24 décembre 2026** (moteur m0boy `822098c`, code `gen-n8`, film `n9c0`) : exécutables Linux et Windows (wine)
  identiques à la référence sur 69 110 trames. Linux, HLE : 1 162,18 G instructions hôte, 463,61 G cycles (machine partagée avec
  une fenêtre du jeu). Installés en forme `pack` dans `nights/jouer` et `nights/jouer-windows`, qualité max par défaut ;
  versions précédentes dans `ancien/`. La fenêtre Windows et un vrai Windows restent à essayer.
- **Livraison refaite** le même jour (moteur `e1914fd` : VDP1 dessiné depuis la forme du dessus, masque japonais du HLE) :
  films Linux et Windows (wine) identiques à `n9c0-hle.tick` sur 69 110 trames, 1 162,19 G instructions hôte. Installée aux
  mêmes endroits ; les précédentes sont dans `ancien/`.
- **Scènes lourdes** : le facteur automatique décide en 2 trames au-delà de 180 % (4 trames avant) : baisse à la trame 1426
  au lieu de 1428 à la première scène lourde. Pas de prédiction par le nombre de points : l'horloge du GPU varie. Film Linux
  identique sur 69 110 trames. Livraison refaite avec le moteur `b18919c` (scènes lourdes, attentes du HLE) :
  films Linux et Windows (wine) identiques sur 69 110 trames, installée aux mêmes endroits.
- **Recherche statique du recompilateur** : le disque est lu une seule fois et les fichiers sont analysés en parallèle.
  Génération sans relevé : 1,86 s → 1,20 s ; avec tous les relevés : 4,17 s → 2,75 s. Code généré identique octet pour octet.
- **Défaut corrigé** : `m0recomp` sans aucun relevé ne produisait aucun code Saturn recompilé. Il en trouve maintenant 3 243 régions
  (221 591 instructions) sur NiGHTS. Ce binaire joue 10 000 trames du film avec les mêmes images aux trames 7 300 et 9 500 ;
  des compteurs internes diffèrent un peu, et il relève 1 055 lignes que la recherche n'avait pas trouvées.
  Test : `saturn_unseen_disc`.
- **Explorateur deepeel** : 6 millions de pas en 24,3 s au lieu de 36,1 s, sorties identiques. Voir `COUVERTURE.fr.md`.
- **Audit structurel refait sur le code actuel** (`gen-n8`) : 7 730 régions, 250 421 instructions SH-2, 2 558 995 instructions
  x86, soit 10,2 pour une, chemins froids compris ; aucun appel d'interpréteur dans une région. 68000 : `m68k_runtime`,
  `m68k_forms_md`, `m68k_forms_ng` et `megadrive_m68k_end_to_end` réussis.
- **Fonds du VDP2 filtrés entre texels** en haute résolution (m0boy `040a8b4`) : les décors n'ont plus de pixels carrés et les
  contours ne bougent pas. Coût sur NiGHTS à ×3 perdu dans la dispersion des mesures. Le nouveau test aléatoire `saturn_vdp2_gpu`
  (tracé logiciel contre Vulkan) a fait corriger deux défauts de zoom du tracé logiciel. Détails : `VIDEO.fr.md` de m0boy.
  Livraison refaite avec ce moteur : films Linux et Windows (wine) identiques sur 69 110 trames, rejoués avec les copies installées.
- **Preuves refaites sur la livraison installée** (20 000 premières trames du film, 19 980 comparées) :
  - *Exécutable unique* : `saturn_pack` accepte maintenant un `.satpack` déjà fait. `NightsSeul` (185 Mo, lancé seul, sans disque
    à côté) : état identique ; `NightsSeul.exe` sous wine : identique sur 4 980 trames.
  - *VDP1 sur un second thread*, sans fenêtre, donc tracé logiciel : 41,4 / 41,2 / 58,5 s sans thread, 30,7 / 38,7 / 39,8 s avec
    (machine partagée). État identique et image finale identique à l'octet.
  - *60 images par seconde* : `SATURN_SMOOTH`, actif en qualité max, montre une image intermédiaire ; la logique du jeu reste à 30.
    En 1920 × 1080, 3 000 trames : 87 images/s avec, 78 sans, à des facteurs d'agrandissement différents (×3 et ×4 à la fin).
- **Qui dessine le VDP1** (contrôlé par `perf`, fenêtre 1920 × 1080, qualité max) : `v1_row_run`, le tracé des pixels par le
  processeur, est absent du profil ; tout passe par Vulkan. Il reste au processeur la lecture de la liste et le calcul du
  temps (`v1_command`, 4,2 %). À la taille d'origine, le processeur sur son second thread reste le défaut : 6 000 trames en
  15,5 / 15,4 / 16,1 s contre 16,3 / 18,1 / 17,0 s par Vulkan (Radeon intégrée ; `DEEPEEL_SATURN_VDP1_VULKAN=1` pour l'imposer).
  Remesuré le 2026-12-24 : égalité, le GPU est devenu le défaut (dernière section).

## Lectures du BIOS que le HLE ne connaît pas (2026-12-24)

Le HLE (m0boy `8d6dfec`) compte toute lecture sous `0x80000` à une adresse qu'il ne publie pas, et nomme chaque mot de
32 bits une seule fois (16 au plus) avec le PC et la trame ; le total est affiché à la fin. Avant, elle rendait 0 en silence.

- **NiGHTS, film entier (69 110 trames)** : identique à la référence, 1 306,1 G instructions hôte (binaire sans profil PGO). Un seul
  mot demandé, l'adresse 0 (797 568 octets lus). C'est une attente du jeu : `060c1682`-`060c1688` lit 32 fois l'adresse 0 dans
  `r3`, puis écrase `r3` sans s'en servir. La valeur rendue est donc sans effet ; le HLE garde 0.
- **Huit autres disques**, 200 M de pas chacun (674 à 1 613 trames) : aucune adresse inconnue, aucun arrêt. Ce sont des
  démarrages, pas des parties complètes. R-Type et Bomberman : essayés ensuite, voir la dernière section.

Le compteur ne voit que les lectures. Un service publié mais incomplet n'y apparaît pas.

## Durée des tracés VDP1 et mémoire du cache (2026-12-24)

m0boy `af4655a`. Mesures sur les 20 000 premières trames du film, instructions hôte, binaire sans profil PGO.

| Changement | Instructions | Cycles |
| --- | ---: | ---: |
| Départ | 346,1 G | 114,7-115,4 G |
| Éclairage Gouraud intégré dans la boucle de pixels (fil VDP1) | 336,7 G | 114,0-114,2 G |
| Durée d'une forme entièrement dans le cadre tirée de ses bords seuls (fil principal) | 329,0 G | 110,4-110,6 G |
| Accès court à la mémoire du cache SH-2 utilisée comme RAM | 325,7 G | 108,4 G (second passage perturbé : 133,3 G) |

- **Durée des tracés.** Quand le dessin se fait sur le second fil, le fil principal n'a besoin que de la durée. Si les quatre coins
  sont dans le cadre et qu'aucun code de fin ne peut arrêter la ligne, une ligne coûte `|dx| + |dy| + 1` pixels ; bords parallèles :
  une multiplication. Environ deux tiers des lignes sont dans ce cas. `saturn_vdp1_row` compare ce coût à celui du tracé réel.
- **Mémoire du cache.** 146 millions de lectures lentes sur ce passage visent cette mémoire ; les autres sont au moins sept fois plus rares.
- **Film entier** : identique sur 69 110 trames, 1 306,1 → 1 239,6 G instructions (−5,1 %).
- **Ce qui reste sur le fil principal** (cycles, relevé avant les deux derniers changements) : voix du son 12 %, périphériques 4 %,
  aiguillage 4 %, puis un profil plat. Sur le second fil, 61 % vont aux lignes de pixels et 33 % à leur préparation.

### Livraison refaite avec ce moteur (m0boy `af4655a`, 2026-12-24)

- Réentraînée sur le film. Films Linux et Windows (wine) identiques à la référence sur 69 110 trames, joués avec les binaires sortis
  de la compilation ; les copies installées en sont les versions `strip`. Linux : 1 162,2 → 1 133,6 G instructions hôte (−2,5 %).
  Les profils avaient donc déjà trouvé environ la moitié du gain mesuré sans eux.
- `NightsSeul` (Linux), copie installée, sans disque à côté : même état final à 20 000 trames. `NightsSeul.exe` : contenu vérifié par
  `saturn_pack`, non relancé. Vrai Windows : toujours non essayé.
- **En fenêtre, le gain ne se voit pas.** 1920 × 1080, qualité max, 3 000 trames, ancien et nouveau en alternance : 34,9 / 35,7 s
  contre 35,2 / 34,9 s (environ 86 images/s). L'émulation prend 1,7-1,8 ms par trame, l'affichage 9,2-9,4 ms, et le facteur
  d'agrandissement monte tant que la carte graphique a de la marge. Mesure sous Xvfb, où l'image est recopiée par le processeur.
- Versions précédentes gardées dans `ancien/` (`040a8b4`).

## Temps d'affichage et VDP1 en Vulkan par défaut (m0boy `3ff27a4`, 2026-12-24)

- **Le temps d'affichage en qualité max est surtout de l'attente du GPU**, voulue : le facteur d'agrandissement monte tant qu'il
  reste de la marge. 3 000 trames en 1920 × 1080 : 34,9 s en automatique, 16,4 s avec `SATURN_SCALE=3` (183 images/s), 10,0 s avec
  `SATURN_SCALE=1` (299 images/s).
- **`pump` (lecture des évènements) n'est pas à optimiser.** Son coût suit la taille de la fenêtre : 0,01 ms par trame en 320 × 240,
  0,02 en 960 × 540, 0,57 en 1920 × 1080. Il vient très probablement de l'image recopiée par la connexion X du banc (Xvfb) ;
  non mesuré sur un vrai écran.
- **VDP1 par le GPU, défaut à la taille d'origine** (il l'était déjà en image agrandie), sauf si Vulkan est lui-même calculé par le
  processeur. 9 000 trames, trois passages alternés : 14,3 / 14,2 / 18,5 s contre 15,1 / 13,4 / 18,9 s par le processeur, donc
  égalité au bruit près ; cela remplace la mesure de la veille, favorable au processeur. 28 images relevées de la trame 600 à la
  trame 8 700 : identiques. `DEEPEEL_SATURN_VDP1_VULKAN=0` revient au processeur.
- Les binaires livrés (`af4655a`) gardent l'ancien défaut ; en qualité max ils utilisent déjà le GPU.
- **`NightsSeul.exe` rejoué sous wine**, copie installée, sans disque à côté : identique à la référence sur 20 000 trames.

## HLE : Saturn Bomberman et R-Type Leo (2026-12-24)

Deux disques qui n'avaient pas encore pu être essayés, sans image de BIOS :

| Disque | Résultat en HLE | Lectures du BIOS sans réponse |
| --- | --- | --- |
| Saturn Bomberman (US), 3 600 trames | film d'introduction affiché | deux |
| R-Type Leo v30 (adaptation amateur), 3 000 trames | jusque dans une partie, avec `--cart-ram-4m` | aucune |

- **R-Type Leo sans la cartouche de 4 Mo** s'arrête sur « NO G.BIN98 », en HLE comme avec le vrai BIOS : le HLE n'y est pour rien.
- **Bomberman, `0609e47e`** : boucle d'attente qui jette la valeur lue, comme dans NiGHTS.
- **Bomberman, `060a687e`** : recopie de quatre octets à travers un pointeur nul. Essai avec les valeurs du vrai BIOS : à
  1 600 trames, un octet du jeu change (`061c1712`, 0 au lieu de 32), plus de la pile ; à 3 600 trames, mêmes cycles, mêmes
  interruptions, même image. Aucun effet vu ; le HLE garde 0, et la suite du jeu n'est pas vérifiée.
- L'image `.mdf/.mds` de Bomberman n'est pas lue directement : elle a été convertie en `.cue/.bin` (2 352 octets par secteur).
- `SATURN_BIOS_ROM` retirée (m0boy) : une image de BIOS présente coupe les services HLE, l'option ne faisait qu'échouer.
