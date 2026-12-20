# NiGHTS natif PC — reprise du 20 décembre 2026

[Guide complet du natif PC](NATIF.fr.md) — campagne, compilation, jeu,
collecte du `-found.code`, recompilation et comparaison des exécutions.

**Depuis 13h40, la reprise suit [PLAN-NATIF.fr.md](PLAN-NATIF.fr.md)** : organisation
(superviseur, sous-agents GLM-5.4 et GLM-5.3-Flash), arbres et worktrees, décisions
d'architecture, paquets de travail P0 à P10 et procédures. Les sections plus anciennes de
ce fichier restent valables comme historique ; en cas de contradiction, le plan prime.

## Reprise du 20 décembre, 13h20-13h45

Observations de l'outil sur cette machine.

- **Couverture fusionnée** : la partie jouée par le propriétaire
  (`<CUE>-found.code`, 11 273 mots) et la campagne finale (11 097 mots) donnent
  11 681 mots, dont 584 nouveaux, dans `aot10/reprise/coverage-union.sh2`. Le lecteur
  régénéré spécialise 9 924 mots. État identique interprété/natif à 60 M, 200 M et 600 M
  pas avec le BIOS réel.
- **HLE suffisant** : sans aucun BIOS (`saturn_host CUE --window`), NiGHTS démarre — logo
  Sega à la trame 265 (60 M pas), intro à la trame 1245 (300 M), image correcte. Le lecteur
  final n'a pas besoin du BIOS.
- **Mesures de base** (300 M pas maître, sans fenêtre) : ancien lecteur 13,0 s ; lecteur
  fusionné avec LTO : ≈ 13,48 G instructions hôte en interprété, ≈ 12,89 G en spécialisation
  par mot (−4,4 %). Profil `perf` de l'ancien lecteur : `chain` 24 %, `step_inner` 12 %,
  `native_sequential` 11 %, périphériques 8 %, accès mémoire 20 %, 68000 3 %.
- **Références fraîches** depuis `8abee05` (worktree `m0boy-wt/sh2`) : dumps d'état
  `bios|hle × interp|natif × 60 M|200 M|600 M` dans `aot10/reprise/v3-base/ref`, les six
  paires identiques ; rejeu deepeel interprété de 1 500 trames (`aot10/reprise/dsy-base/
  nochain-1500.dsy`) identique à `batch/baseline.dsy` et à `aot10/ref.dsy` sur leur plage
  commune. `ref.dsy` reste donc la référence des 10 000 trames pour tout code issu de
  `8abee05` sans changement de comportement.
- **Session concurrente** : DeepSeek modifie `targets/saturn/runtime/sh2.c` dans l'arbre
  principal de m0boy (synchronisation TAS). Le travail sur le natif passe par des worktrees
  sur branches (`saturn-sh2-cores`, `saturn-m68k-native`, `saturn-gpu-max`) ; la fusion dans
  `main` attend la fin de DeepSeek.


## Arrêt demandé et archive du duo 2649463

Ne pas relancer. À 26 min 44, la fusion avant inférence compte 3 288 268
octets sur 17 233 276 (19,080922 %), dont 105 332 de code. Copie indépendante
dans `output/nights/aot10/archive-2649463/observations/` avec m1, b2,
coverage.bin et coverage.sh2. Vérifier par `sha256sum -c SHA256SUMS`
depuis le dossier parent. L’inférence automatique a repris les 3 288 268
octets. Les ajouts de suivi matériel décrits dans README.fr.md sont
postérieurs à cette campagne. La validation des régions a fini avec
parité binaire sur 10 000 trames (batch/validation.log).

## Reprise du duo et des régions SH-2

Le dossier initial était `output/nights/aot10/duo-aligne/`. Ne pas le relancer
par-dessus. Le parent écrit dans `duo-aligne.log`, son PID est dans
`duo-aligne.pid`. Les deux journaux sont `data/{m1,b2}/log.txt`.
TASVideos a résolu 3810M, 69 997 trames, BizHawk 2.2.1. Le film a passé
le relais BIOS à 483, entrée 483 pour la trame 484. La carte a bien
17 233 276 octets. Vérifier la fin à 10 000, puis `data/final/log.txt`
après l'attract. Le cache de ce premier départ était froid.

### Contrôle à 12 minutes, avant compactage

Le parent 2649463 et les deux enfants 2649531 (m1) et 2649532 (b2)
tournaient encore. RSS de b2 à 411 Mio, ancien point de coupure dépassé.
Validation 2651435 en attente de m1. Vérifier les PID avant toute action.
Dans `output/nights/aot10`, `python batch/count.py` décompresse le COV1
et les deux LDV1 de cette session (PID en dur). Le total connu est passé
de 2 571 110 à 2 571 166, le code de 97 833 à 98 159. La carte continue
de progresser à 14,9 % affichés. Voir [la méthode](README.fr.md#lire-la-couverture-en-direct).
Suite complète terminée, 237 réussites, 13 échecs et un test ignoré.
Journal `batch/alltest.log` et détails dans [SYNC.fr.md](SYNC.fr.md).
Aucun commit. Ne pas écraser le travail simultané dans m0boy.

### Mémoire de l’attract

L'essai isolé en rendu logiciel (`aot10/memtest/log`) reproduit la hausse.
Sur 670 échantillons de défauts de page, 98,36 % aboutissent à
`keyset_insert` au redimensionnement de 64 à 128 Mio. Le chemin Saturn
active `exact_bounded` et stocke les empreintes des boucles hors TAS.
Dans le duo seul, le parent ajoute désormais `--no-exact-state` à b2.
Le minimum, la stagnation et le maximum restent 36 000, 3 600 et 216 000
trames. Le plafond de 1 024 Mio reste actif.

### Recompilation

Le répertoire local `aot10/batch/` contient le patch `regions-v2.patch`
pour m0boy 5f17b6c, le profil généré `real.inc`, le binaire épinglé
`deepeel` et le test synthétique (`check.c`, `region.inc`, `test.sh`).
La copie de compilation est `/tmp/nights.eFO5/full`, build `../pc`.
Le dépôt m0boy partagé n'a pas reçu ce patch. Le rejeu rapide de deepeel
détecte `SATURN_HAS_REPLAY_BATCH` à la compilation et garde le pas simple
jusqu'à l'entrée IP, pour les sondes PC et les captures de ligne.
Les 1 036 cas synthétiques passent. Le désassemblage de `chain` dans le
test ne contient plus d'appel à `sequential`.

Sur 1 500 trames, `region.dsy` est identique selon `deepeel desync` à
la référence historique `aot10/ref.dsy` sur leur plage commune.
78 045 018 instructions en région, aucun mot inattendu. Le compteur
de mots inattendus ne compte pas les PC hors région. Le rejeu ordinaire
`regular.dsy` diverge à la trame 44, avant le relais BIOS, y compris face
au prototype sans chaînage (`nc.dsy`). Le dépôt m0boy a changé en parallèle
sur les délais LDS.L, LDC.L et STC.L (`concurrent-sh2.diff`). Ne pas
comparer les performances de ces deux versions. La campagne utilise le
binaire courant, la recompilation isolée utilise la base historique.

`batch/validate.sh` est lancé en attente de la sortie de m1 et de
`f10000.ram` pour respecter la limite de deux jeux simultanés. Il résout
à nouveau le film via tasdb, compare deux captures du même binaire avec
et sans chaînage à 1 500 trames puis vérifie la capture à 10 000 face
à la référence. Voir `batch/validation.log`, `batch/comparison.log`
et les compteurs perf des fichiers `baseline.log`, `check.log`, `long.log`.
Ces contrôles portent sur le rejeu de m0boy, sans validation du boss
contre Saturnus.

## Correction du départ du TAS 3810M

Le propriétaire situe la perte de synchro vers **8 800 trames**, au boss.
La limite historique de 10 000 trames est un plafond de capture. Elle ne
valide pas la synchro. Le travail de cette reprise porte sur le départ seul.

Le profil TASVideos BizHawk 2.2.1 définit déjà `DP_TAS_PAD_SHIFT=1` et
`DP_TAS_PAD_SHIFT_FROM=auto`. La capture DSY directe en tenait compte.
Le noyau de couverture ignorait la seconde variable et retardait aussi
les entrées du BIOS. Les deux chemins partagent désormais `dp_tas_pad_index`.
Le BIOS consomme les entrées normales. Au premier échantillonnage après
l'entrée IP, le jeu reçoit de nouveau la dernière entrée du film utilisée.
Le retard reste d'une trame ensuite. Ne pas décaler manuellement le BK2.

La tentative `aot10/duo` antérieure à la correction est à exclure.
Le superviseur a arrêté l'attract à 1 033 Mio pour un plafond de 1 024 Mio.
Film interrompu à la trame 3 357. Pas d'inférence finale. Le correctif
d'initialisation de la carte utilise désormais aussi la taille des deltas
LDV1. Le dépassement mémoire de l'attract reste à diagnostiquer.

### Point d’arrêt antérieur

**Départ vérifié, aucun jeu en cours.** Dans `output/nights/aot10/sync/`,
`campaign.log` confirme le profil BizHawk 2.2.1 (deux réglages), puis
`BIOS handoff frame 483, input frame 483 for frame 484`. Le film 3810M
a été résolu via TASVideos. Le test a atteint son arrêt volontaire à 750
(`report.txt`, `interrupted=1` attendu avec `--save-frames`).
Ne pas figer 483 dans le code. Les 680 trames de l'attract sans entrée
correspondent à un autre démarrage.

La capture directe avec cartouche backup, avant (`backup.dsy`) et après
(`after.dsy`) mutualisation du calcul, est identique sur 1 800 trames,
SHA-256 `556d14a0eac8ef0e9d2038b991d13a8436b51d83497cffd7e2a7f4fb9a64457b`.
Ce contrôle porte sur la stabilité du chemin DSY de m0boy. Pas de nouvelle
comparaison contre Saturnus ni d'analyse du boss. Le profil choisit le
décalage, la cartouche reste à sélectionner par `DEEPEEL_SAT_CART=backup`.
Pour une comparaison ultérieure après le passage au jeu, utiliser
`deepeel desync A.dsy B.dsy --lag-b 1 --from F` (A m0boy, B Saturnus).
Ne pas appliquer ce décalage aux trames BIOS.

Code modifié localement, sans commit. Voir `src/core/tas_pad.h` (nouveau),
`src/deepeel.c`, `src/explore/core.{c,h}`, `src/mach/saturn_machine.c`,
`src/explore/auto.c` et `tests/test_core.c`. Tests `core` et `coverage`
verts, `git diff --check` propre. Compilation générale interrompue à la pause,
la suite CTest complète reste à rejouer. Essai isolé LDV1 puis COV1 réussi
(taille inconnue, bloc terminal partiel, doublon et union).

Pour vérifier de nouveau uniquement le départ, depuis `output/nights`,
choisir un dossier neuf. Le script local `run.sh` consulte tasdb.

```bash
set -eu
dest=$(mktemp -d "$PWD/aot10/depart.XXXXXX")
DEEPEEL_SAT_CART=backup bash run.sh --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --observe --no-start-attract --no-sessions --no-infer --no-closure \
  --no-tas-ckpt --no-event-probes --no-spec --random 0 --jobs 1 \
  --max-total 4611686018427387904 --save-frames 750 --save-dir "$dest" \
  --flight-mb 0 --tas-report "$dest/report.txt" >"$dest/campaign.log" 2>&1
grep 'BIOS handoff' "$dest/campaign.log"
```

Avant toute reprise du duo, diagnostiquer la hausse de mémoire de b2.
Ne pas fusionner `duo/` avec une nouvelle campagne. Le prototype de régions
a seulement été essayé dans une copie temporaire `/tmp/nights.eFO5` (volatile).
Dans cette copie, 1 036 cas synthétiques ont passé la comparaison d'état
et de lectures WRAM. GCC gardait des appels à `sequential` dans `chain`
jusqu'à l'ajout expérimental de `always_inline`. Le patch archivé initial
reste inchangé, le dépôt m0boy aussi. Aucun branchement du prototype dans
le rejeu courant, aucune mesure de vitesse validée.

## Décisions et état de la session initiale

Reprendre dans `/home/m/dev/memscan` (deepeel, HEAD `dacf4f0c`), avec
`/home/m/dev/m0boy` (HEAD `5f17b6c`). Modifications locales non commitées.
Lire les AGENTS des deux dépôts. Ne pas ajouter de ROM, BIOS, film, état ni
profil réel à Git. Les données de travail sont sous `output/nights/aot10/`.
Le dossier Bomberman et le fichier SRM à la racine préexistaient.

- Demande finale de couverture pour ce PC : **TAS 3810M et attract sans
  entrée en parallèle**, deux processus de jeu au maximum, puis **analyse
  statique** de leur union. Pas de random, splices, fourches, recherches
  depuis snapshots, scouts ni inférence concurrente. Le TAS garde son BIOS
  et ses entrées. L'attract commence à l'entrée IP après amorçage en cache.
  Couper le film à **10 000 trames** car il se désynchronise ensuite.
  Le visionnage initial n’a pas validé la synchro trame par trame.
- Cible PC Vulkan. Générer du C statique par régions en minimisant les
  instructions hôte par instruction SH-2. Partager la sémantique et le
  runtime avec m0boy. S'inspirer des générateurs Mega Drive, SNES et NES.
  Écarter la piste JIT Yaba. Voir [le plan](RECOMPILATION.fr.md).
- Ne pas attendre en temps réel les latences Saturn. Calculer les échéances
  virtuelles du bus, des IRQ, du DMA et des deux CPU. Ne supprimer un tour
  de boucle que si les lectures et événements observables sont préservés.
  Aucun gain de vitesse mesuré à ce stade.

## Reprendre la couverture avec la carte

Depuis la racine memscan, utiliser un répertoire distinct des campagnes
mixtes `camp/` et `ip/`. Une couverture déjà présente est fusionnée même si
la file de travaux est distincte. La commande suivante est le profil de
reprise. Le mode général de deepeel reste disponible sans ces variables.

```bash
set -eu
ninja -C build-nolto -j4 deepeel
cd output/nights
export DEEPEEL_TASDB="$PWD/../../build/tasdb"
export DEEPEEL_SAT_TAS_ATTRACT=1 DEEPEEL_MOVIE_STOP_FRAME=10000
export DEEPEEL_AUTO_ECHO=1 DEEPEEL_SAT_CART=backup
mkdir -p aot10
../../build-nolto/deepeel saturn explore *cue --live-coverage \
  --movie-id 3810M --bios "$PWD"/../../../m0boy/roms/saturn/*BIOS*US*bin \
  --no-build --no-dasm --out "$PWD/aot10/duo-aligne" >aot10/duo-aligne.log 2>&1
```

La commande résout le film avec TASVideos. Vérifier dans le journal
`3810M`, BizHawk 2.2.1, 69 997 trames publiées, et `--save-frames 10000`
sur le film. Ne jamais utiliser l'en-tête BK2 pour les métadonnées.
Les commandes Python passent par `tools/tasmeta.py`. Le cache de démarrage
dépend du binaire, du BIOS, du disque et de l'état initial. Un premier
amorçage peut prendre du temps. Le parent apprend la taille de la carte
Saturn dès le premier relevé LDV1 ou COV1 (17 233 276 octets sur ce disque).
Le compteur initial à zéro est donc transitoire. Les enfants écrivent
`data/*/log.txt`. Sur arrêt volontaire, le mode restreint évite de lancer
l'inférence finale. Sur fin normale, chercher `data/final/log.txt`.

## Mesures déjà acquises

La capture directe sans fenêtre de 10 000 trames est **terminée** en
5 min 38 s, build Release `build-nolto`, `DP_SAT_COMPAT=none`, BIOS US
v1.00a et profil de rejeu BizHawk. Observations du logiciel uniquement.
Ne pas confondre avec `live.sh2` interrompu, les campagnes mixtes arrêtées
ou l'ancien relevé de 10 050 trames.

| Fichier dans aot10 | Utilité |
|---|---|
| `ref.dsy` | DSY4 sans image, environ 243 Mio, SHA-256 `1451b9945c2621921a9daeb247cd8132b4add2958a3cb02376d3fd582dc9a07d` |
| `n.sh2` | 10 658 mots distincts avant filtrage des séquentiels, format v1 |
| `n.sites` | 81 812 lignes de sites hors en-tête et fin, SHA-256 `275f86251c7eafff98b2a50bbb71968db2eb9a9bf44f183a2e454f118ac4f36f` |
| `m0boy-regions.patch` | Brouillon local non appliqué, hors Git, copie de `/tmp/dp-night.patch`, SHA-256 `65aa3b19ae91f3bb995a84cf1e832da563dda47b69d1c1d3704df21124134dd1` |

Le maître a observé 2 650 521 988 fetchs dont 97 504 365 slots.
L'esclave en a observé 1 701 956 421 dont 235 076 085 slots. Sur le maître,
`06004bde:c403`, `06004be0:4011`, `06004be2:89fc` apparaissent chacun
264 261 788 fois. Sur l'esclave, `06005f9e:6020`, `06005fa0:2018`,
`06005fa2:8dfc` et le slot `06005fa4:7401` approchent chacun 179 millions.
Étudier les producteurs des valeurs lues avant toute accélération. Le
prototype ALU seul ne traite pas la lecture en tête de ces deux boucles.

Pour refaire la capture directe, depuis `output/nights`, conserver la
référence et écrire dans un nouveau dossier. Le script local `run.sh`
résout le film par `tasdb emu` et échoue sans réponse.

```bash
mkdir -p aot10/recheck
bash run.sh --bios ../../../m0boy/roms/saturn/*BIOS*US*bin --replay-only \
  --dsy aot10/recheck/ref.dsy --dsy-no-image --dsy-frames 10000 \
  --sh2-coverage aot10/recheck/n.sh2 --sh2-sites aot10/recheck/n.sites
```

## Code et limites

- `src/mach/saturn_machine.c`, `src/platform/saturn/saturn_platform.h`,
  `src/deepeel.c` ajoutent `--sh2-sites` au chemin DSY direct. Table de
  hachage privée au rejeu, triée à la fermeture. Format provisoire
  `deepeel-sh2-sites-v1`, lignes CPU, PC logique hex, mot hex, slot, nombre
  de fetchs, puis `end N`. Le callback utilise fault_pc déjà rempli par
  fetch et le compare au PC courant. Les variantes restent distinctes.
  Ce profil ne contient ni séquences ni identités BIOS/disque ni fusion
  idempotente. Il ne faut pas l'envoyer à prof_merge v1.
- `src/explore/auto.c` sépare la file `films.tsv` du mode restreint.
  La limite de trames emploie la sauvegarde terminale du noyau.
  Les enfants Saturn hors film et hors reprise utilisent le cache BIOS.
  Le format de cache v2 inclut la provenance WRAM et son hash. Avant
  correction, l'attract restait à la configuration de l'heure. Dans
  `ip/data/b1/log.txt` et `r3/log.txt`, cache atteint à la trame 680.
  Le film n'a pas reçu cette avance. La fenêtre Vulkan a confirmé
  rasterisation VDP1 et présentation directe. Aucun nouveau shader.
- Le patch m0boy a passé `git -C ../m0boy apply --check "$PWD/output/nights/aot10/m0boy-regions.patch"`
  uniquement. L'application a été interrompue. Aucun changement de ce
  prototype dans m0boy, aucune compilation du patch. Il propose un
  émetteur de 256 PC maître en WRAM, labels, BT/BF, ALU, contrôle du mot
  et repli avec le mot déjà lu, commit partagé et saturn_replay_batch.
  Vérifier la liste d'opcodes, interlocks, compteurs, IRQ et sorties de
  budget avant usage. Le rejeu deepeel appelle encore saturn_step.
- Tests antérieurs à ce travail : 24/25 tests Saturn verts, neuf assertions
  de saturn_bus en échec, journal `/tmp/memscan-yaba-tests.log` si conservé.
  Refaire la référence avant de modifier le bus. Aucun changement de
  `src/explore/core.c`. Suite complète non rejouée pendant cette pause.

## Plan initial de recompilation (différé)

1. Vérifier la campagne duo jusqu'à la limite, puis les sorties statiques.
   Comparer les journaux de cache froid et chaud, vérifier la provenance.
2. Relire le patch local, le tester dans une copie de travail m0boy.
   Générer une fixture synthétique de boucle, reprise au milieu, branche,
   échéance et réécriture WRAM. Comparer les états complets et le nombre
   de fetchs avant de toucher au profil réel. Vérifier que le compilateur
   spécialise réellement sequential et inspecter l'assembleur produit.
3. Relier le runtime généré au rejeu rapide de deepeel, garder le pas
   normal pour les sondes et arrêts précis. Comparer 1 500 puis 10 000
   trames contre la référence avec un nombre positif de pas en région.
   Ne pas dépasser 10 000. Mesurer les instructions hôte par trame et les
   replis avant d'étendre aux lectures mémoire et à l'esclave.

## Contrôle historique avant la première pause

`build-nolto/deepeel` reconstruit avec Ninja. Essai court sans fenêtre,
`--time 3`, dans `aot10/pair-test.log` : deux enfants simultanés (m1 TAS,
b2 attract), 2/2 actifs, aucun random ni inférence concurrente, arrêt
contrôlé à la trame 68 du film. Aucune campagne laissée en cours.
La fin normale du duo avec inférence reste à tester. `git diff --check`
propre. La capture DSY directe de 10 000 trames reste la référence.
