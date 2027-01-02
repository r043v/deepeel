# Recompilation WonderSwan et DOS

Contexte permanent entre deepeel et m0boy. Audit du 28 décembre 2026 sur
deepeel `8ede6f2e` et m0boy `a801a6f2` (répertoire voisin `../m0boy`).
À chaque reprise, actualiser les révisions, la dernière preuve et la prochaine
action. L'ordre proposé ici est interne au chantier WS/DOS.

## Mise en commun des deux traducteurs x86 — 2 janvier 2027

Les deux traducteurs de m0boy (`recompiler/src/system/{dos,wonderswan}/emitter.cpp`) partagent le décodeur
`recompiler/src/cpu/x86` et l'analyse des attentes `pattern_loop`. Inventaire des différences, ce qui a été porté ou
mis en commun, et ce qui reste (bases m0boy `90c2ecff`, memscan `8e12b312`).

| Point | WonderSwan (V30MZ) | DOS (386, réel et plat) | Meilleur | Suite |
|---|---|---|---|---|
| Parité, extension de signe, conditions | code propre | code propre, trois copies de la parité | `__builtin_parity` | commun : `x86_gen.h`, `x86::cond_flags` |
| Lecture RAM 16 bits groupée | portage seulement | lectures groupées | groupée | aussi en fidèle WS |
| Drapeaux | vivacité statique par bloc | enregistrements paresseux, matérialisés à la demande | non mesuré | à comparer |
| Règles d'ALU, décalages, multiplications | V30MZ | 386 | sémantiques différentes | non partagées, volontairement |
| Accès mémoire | banques, ports de la cartouche | segments, limites, segments plats | propre à la machine | reste à part |
| Chaînes | interprétées en fidèle, boucles C en portage | toutes formes traduites | selon le mode | voir « Reste » |
| `REP` dans la région | oui en portage | une itération par sortie de région | WS | porté vers DOS |
| Formation des régions | appels et boucles, 512 | tranches contiguës, 128 | WS | commun : `x86_regions.h` (DOS reste à 128) |
| `CALL`/`RET` proches dans la région | oui | toujours par le répartiteur | WS | porté vers DOS |
| Attentes | analyse commune, période en cycles | analyse commune, saut de ticks jusqu'à l'évènement d'horloge | propre au temps de la machine | rien |
| Budget et interruptions | contrôle en tête de bloc (fidèle) ; évènements aux attentes (portage) | `limit_` et `ip_` à chaque instruction | WS | à porter, voir « Reste » |
| Code modifié ou en RAM | ROM seulement, le reste interprété | garde d'octets par suite d'instructions | propre à la machine | rien |
| Répartiteur | table de hachage, 4 octets de ROM vérifiés | recherche dichotomique, garde par instruction | non mesuré | à comparer |
| Mode portage | `--ws-port`, sans cycles | absent | WS | voir « Reste » |
| Tests | CPU, bout en bout, aléatoire fidèle et portage | CPU, bout en bout, aléatoire plat et réel, programmes réels | complémentaires | `REP` ajouté à l'aléatoire plat |

### Commits m0boy

- `a1763edb` : `x86_gen.h` et `x86::cond_flags` communs, lecture groupée en fidèle WS ;
- `37ed544d` : côté DOS, une itération `REP` reste dans la région (saut à l'étiquette de l'instruction, qui reteste
  `limit_` et les octets traduits) ;
- `361c6564` : `x86_regions.h` commun ; `CALL` relatif et `RET` proche locaux côté DOS.

### Mesures

Instructions hôte par instruction invitée, `tests/bench_platforms.py` (`dos_rep` et `dos_call` sont nouveaux).
Observations de l'outil sur programmes synthétiques.

| Banc | Avant | Après | Interprété |
|---|---:|---:|---:|
| `ws` (fidèle) | 52,67 | 47,56 | 313,24 |
| `ws_port` | 21,11 | 21,11 | 313,21 |
| `dos` (LE plat) | 26,30 | 25,80 | 384,63 |
| `dos_com` | 29,46 | 29,46 | 358,77 |
| `dos_rep` (par itération) | 379,75 | 65,15 | 535,57 |
| `dos_call` | 181,20 | 34,69 | 356,87 |

Compilation d'un programme DOS synthétique de 4 081 instructions (`-O3`, sans LTO, un processus, machine partagée) :
329,8 s avec les tranches contiguës de 128, 417,6 s avec le regroupement à 512, 347,5 s avec le regroupement à 128 ;
pointe de 1 450 Mo dans les deux premiers cas. Le plafond DOS reste donc à 128.

### Preuve WonderSwan (3199M)

Publication résolue comme à l'étape 1. Après la formation des régions commune, `ws_gen.c` engendré avec la couverture
du film est identique à l'octet près à celui d'avant, en fidèle comme en portage. Avec tous les changements, le rejeu
(procédure de l'étape 5, `bash run5 faithful` puis `bash run5 port`, Clang sans LTO) donne 234 919 lectures et autant
d'empreintes RAM, sans orphelin ni écart selon `deepeel desync` : 78 461 trames en fidèle (image `3d212151`, état
`c20d94dc3eeba10c`), 78 306 en portage (état `365c15c85c0c6fd0`).

Vérifications m0boy : `ctest` `patterns`, `x86_decoder`, `dos_x86_test`, `wonderswan_cpu`, `dos_end_to_end`,
`dos_random` ; `test_ws_e2e.py`, `test_ws_random.py`, `test_dos_real.py`, `test_dos_real_random.py`.

### Reste

- **Budget par bloc côté DOS.** Chaque instruction écrit `ip_` et teste `limit_`. Un contrôle en tête de bloc,
  comme côté WS, demande un chemin de reprise pour les arrêts au pas près, dont dépendent les tests contre
  l'interpréteur et la capture pour `desync`. Gain non mesuré.
- **Chaînes en WS fidèle.** L'interpréteur y sert d'oracle, avec ses cycles et ses interruptions par itération ;
  les traduire demande de reproduire ce calendrier. Non fait.
- **Boucles C pour `REP` côté DOS.** Les 65 instructions hôte par itération viennent des contrôles de segment, du bus
  et de l'horloge à chaque tour. Une copie en bloc doit borner sa longueur à la tranche et à l'évènement d'horloge.
- **Mode portage DOS.** Absent : c'est un chantier à part (temps, évènements, hôte).
- **Drapeaux et répartiteur.** Vivacité statique contre enregistrements paresseux, hachage contre dichotomie : aucune
  mesure ne départage les deux.
- **Adresses effectives 16 bits.** Le calcul se ressemble, mais les registres et les segments par défaut sont écrits
  différemment dans chaque émetteur ; le gain serait de quelques lignes.

## Prochaine action WS : optimiser le portage en préservant le rejeu de 3199M — 2 janvier 2027

**État** (bases m0boy `ad671480`, memscan `8f9ec334`). Le film se rejoue en mode fidèle, interprété comme natif
(« Film WonderSwan de référence » et « Étape 5 » ci-dessous). En `--ws-port` avec le relevé fidèle, les entrées sont
désormais synchrones. Le repère IRQ est intégré à l’hôte instrumenté (étape 5). Les 234 919 empreintes RAM concordent avec le nouveau relevé. La règle du propriétaire vaut pour le portage : le TAS doit se rejouer, film inchangé ;
une désynchro est un défaut du mode.

**Cause établie.** Le portage ne compte aucun cycle. Les trames en retard du jeu disparaissent, alors que le film donne
ses entrées par trame : elles se décalent.

**Contrainte.** Le portage reste sans comptage de cycles ([modèle de portage](../RECOMPILATION-PORTAGE.fr.md)).

**Étape 1 — cadence de la manette, 2 janvier 2027.** Publication confirmée par
`build/deepeel tasdb emu "$D"/rom/*.ws 78461` avec `D=/run/media/m/Windows/nights/build/agent7-ws`.
Sonde temporaire dans `/tmp/ws3199poll` sur l’interpréteur de m0boy (`ws_host.c` avec
`ws_boot_bizhawk`, `bizhawk_legacy=true`, `WS_ENABLE_BIZHAWK_TIMING=1`). Entrées du BK2
de `build/tasdb/movies/1776/3199M`, bascule P1/P2 sur front de Rotate. Relevé de
`ws.frames + 1` et du sélecteur aux écritures et lectures de `$B5` dans `ws.c`.

```sh
cd /tmp/ws3199poll
./latch "$D"/rom/*.ws both.pgm 78461 --color --bizhawk-timing --input keys >events
python3 measure.py
```

Les deux passages fidèles (lectures seules puis écritures et lectures) donnent exactement
les mêmes 234 919 lectures sur 78 461 trames. On observe 78 306 triplets `$40, $20, $10`
puis une lecture `$40`. 78 083 triplets chevauchent deux trames. Le motif est stable,
mais cela ne démontre pas qu’un triplet correspond à une image logique.

**La trame à retenir est celle de l’écriture.** Le profil BizHawk mémorise les touches
à la sélection de la rangée. Pour 77 357 lectures, la trame a changé depuis l’écriture.
Dans 5 279 cas, utiliser les touches de la trame de lecture changerait les bits de la
rangée sélectionnée. Sur 234 921 écritures, la première vient de l’amorçage et la dernière
(`$20`) reste sans lecture à la fin du film (`4000:0261`). Il reste donc 234 920 écritures
à servir, dernière comprise. Aucun essai en portage ni verdict RAM à cette étape.

**Étape 2 — rejeu sur les accès manette, 2 janvier 2027.** Hôte de bureau instrumenté de
m0boy, sources modifiées sur `302b3eb2`. Après l’amorçage, `--pad-record` consigne chaque
écriture et lecture de `$B5` (opération, trame du film à partir de 1, sélecteur), puis les
deux totaux. Le relevé ne contient aucune touche. `--pad-replay` lit les touches dans
`--input` à la trame indiquée pour chaque écriture, avant la mémorisation de la rangée,
y compris pour un port constant. Il vérifie l’ordre, les sélecteurs et la fin du relevé.
Aucune hypothèse de triplet. Le plafond de trames du portage est un garde-fou. Le dernier
accès termine la capture. L’hôte rend la main au retour du pas natif, qui peut dépasser
cet accès. Comparer les points capturés, pas le PC final.

Commandes depuis `/tmp/ws3199poll` (hôtes générés par `build/bin/m0recomp --system ws ROM
--target desktop --output-prefix proof` avec `--interp`, puis `--coverage movie.cov` et,
pour `fast`, `--ws-port`). Même fichier `keys` qu’à l’étape 1, une valeur hexadécimale
par trame. `--legacy-cygne` correspond au profil BizHawk 1.11.6 vérifié via TASVideos.
Les captures brutes commencent à l’indice 0 dans desync.

```sh
M0_COVERAGE="$PWD/movie.cov" interp/build/proof_host --frames 78461 --legacy-cygne --input keys
interp/build/proof_host --frames 78461 --legacy-cygne --input keys --pad-record sched --pad-reads ref.read --pad-ram ref.ram
faithful/build/proof_host --frames 78461 --legacy-cygne --input keys --pad-record native.sched --pad-reads faithful.read --pad-ram faithful.ram
fast/build/proof_host --frames 80000 --legacy-cygne --input keys --pad-replay sched --pad-reads fast.read --pad-ram fast.ram
for m in ref faithful fast; do
  deepeel desync ingest "$m.read" "$m.read.dsy" --raw wram:1 --aligned --first 0
  deepeel desync ingest "$m.ram" "$m.ram.dsy" --raw wram:8 --aligned --first 0
done
for m in faithful fast; do
  deepeel desync timeline ref.read.dsy "$m.read.dsy" --domain wram
  deepeel desync timeline ref.ram.dsy "$m.ram.dsy" --domain wram
done
```

`--pad-reads` enregistre l’octet lu. `--pad-ram` écrit à chaque lecture l’empreinte FNV-1a
64 bits de toute la RAM (64 Kio), en petit-boutiste. Pour localiser un écart, ajouter
`--pad-dump N fichier` (numéro de lecture à partir de **1**) aux deux commandes et comparer
les deux RAM complètes avec `desync ingest --raw wram:65536 --aligned --first 0` puis
`desync timeline`.

**Résultats.** memscan `b05001b0`, m0boy `302b3eb2` + modifications WS locales
(HEAD passé à `e0f8ea8d` pendant les mesures, sans changement WS). Reconstruire
`m0recomp` et `deepeel` avant l’essai. Les exécutables du 31 décembre sont obsolètes
(échecs sur les tests WS, option `ingest --raw` absente). Hôtes Clang sans LTO,
26 287 instructions traduites pour le portage. Observations de l’outil :

- Interpréteur et natif fidèle : 78 461 trames, même relevé, mêmes empreintes finales
  d’image `3d212151` et d’état `c20d94dc3eeba10c`.
- Portage : 78 306 trames achevées, 63 régions visitées. Les 234 920 écritures et
  234 919 lectures sont consommées dans l’ordre. Les 234 919 valeurs lues concordent.
  Même empreinte d’image finale. Aucun cycle ajouté.
- Empreintes RAM : 3 écarts aux lectures 1 à 3, puis 234 916 concordances jusqu’au
  dernier point. Les captures intégrales des lectures 1 à 4 confirment deux octets
  différents aux trois premières (`$0DF6` = `00/07`, `$0DF8` = `2E/38`, fidèle/portage)
  et aucun à la quatrième. Aucun octet masqué.
- `CC=clang python3 ../m0boy/tests/test_ws_e2e.py build/bin/m0recomp` et
  `test_ws_random.py` passent (six cartouches aléatoires). Test de rejeu sur cartouche
  synthétique avec sélecteur incorrect et relevé tronqué. Banc
  `python3 tests/bench_platforms.py --m0recomp build/bin/m0recomp --deepeel build/deepeel ws_port`
  à 26,33 instructions hôte par instruction invitée (référence 26,44).

**Reprise après compactage — pause en fin d’étape 2.** Modifications non commitées dans
ce plan et dans `../m0boy` (`targets/wonderswan/host/ws_gen_host.c`, `runtime/ws.c`,
`runtime/ws.h`, `runtime/ws_gen.h`, `tests/ws_fixture.py`, `tests/test_ws_e2e.py` et
`docs/platform/ws/RECOMPILATION.fr.md`). Autres chantiers en cours dans les deux dépôts.
Les hôtes, `keys`, `sched`, `native.sched` et les captures sont dans `/tmp/ws3199poll`
(temporaire). Depuis ce dossier, `bash compare fast`, `bash compare faithful`, puis
`bash snapshot` rejouent les contrôles avec le nouveau `build/deepeel`. Lire les bilans
de timeline. Les erreurs « Permission denied » en fin de `fast.log` et `faithful.log`
correspondent à une tentative pendant l’édition de liens. Comparaisons relancées après
construction, résultats ci-dessus confirmés. Fidèle contre interpréteur : zéro écart sur
les 234 919 lectures et empreintes RAM, aucun point orphelin. Les relevés sont identiques.
Le BK2 reste dans `build/tasdb/movies/1776/3199M`, la ROM dans `$D/rom` (étape 1).

**Étape 3 — diagnostic de l’IRQ de démarrage, 2 janvier 2027.** memscan
`b05001b0`, m0boy `e0f8ea8d` avec les changements WS de l’étape 2. Sonde temporaire
sur des copies des deux projets générés. Dans `/tmp/ws3199poll`, lancer
`bash probe.sh` (Clang -O0), puis `bash format probe`. La sonde relève les accès CPU
à $0DF6–$0DF9 dans les chemins directs de ws_gen.h et sur le bus de ws.c, avec
CS:IP compacté sur 32 bits et les lectures de manette comme repères. Pour les accès
du bus, IP est la valeur courante, qui peut déjà pointer sur le retour.
`format` met les champs en minuscules pour `deepeel desync trace-cmp --align 2`,
compare les écritures en remontant depuis la lecture 3 puis les lectures en avant
depuis la lecture 1. Le premier écart de PC observé ($00A8/$00A7 pour une écriture
identique de $0098) ne suffit pas à expliquer les valeurs restantes.
Avec `bash watch.sh` puis `bash format watch` (Clang -O2), `desync trace-cmp`
confirme les mêmes traces qu’en -O0 (76 événements fidèles, 74 en portage).

| Adresse | Dernière écriture avant lecture 1 (fidèle / portage) | Première utilisation après lecture 3 |
|---|---|---|
| $0DF6 | $4000:00DF, PUSH AX, $0000 / $0007 | $4000:0158, POP AX |
| $0DF8 | entrée en interruption, IP $002E / $0038 | $4000:0159, IRET |

Aucun accès CPU à ces mots entre les lectures 1 et 3. **Les deux valeurs sont
utilisées** avant la lecture 4. Le désassemblage (`deepeel ws dis "$D"/rom/*.ws
0x140000 28`, puis $1400DF et $140158) explique la différence. En profil Cygne,
`ws_interp_step` teste les IRQ sans délai après STI ($002D). Le fidèle prend
l’interruption avant MOV AL,1. Le portage atteint les sorties $14 et $00, charge
AX avec 7 et exécute HLT ($0037) avant l’interruption. Le retour reprend donc
à deux endroits différents. Les 17 événements surveillés à partir de la lecture
de $0DF9 par IRET concordent (`desync trace-cmp faithful.endtrace fast.endtrace
--align 2`). Cela ne prouve pas l’identité de toutes les instructions.

`bash snapshot` reconfirme les écarts aux points 1–3 et l’égalité au point 4.
`bash compare fast` sur les captures intégrales existantes retrouve 234 919 valeurs
identiques et trois écarts d’empreinte RAM, zéro point orphelin. Aucun masque,
aucun correctif du moteur à cette étape.

**Reprise après compactage — pause en fin d’étape 3.** Prochaine étape vérifiable :
relever la source IRQ, le masque, les requêtes en attente et la ligne vidéo au STI
et à l’entrée du gestionnaire dans les deux modes. Identifier l’événement qui manque
au portage avant STI et tester une règle générique sans cycles, sans forcer une IRQ
à chaque STI. Refaire les quatre captures puis le film complet sans masque.

**Étape 4 — première IRQ, 2 janvier 2027.** memscan `b05001b0`, m0boy
`fbdbd935`. Essais temporaires sur les sources générées de l’étape 2, sans
modification du moteur dans le dépôt. Publication 3199 reconfirmée avec la
commande TASVideos de l’étape 1. Depuis `/tmp/ws3199poll`, `bash test.sh`
recompile uniquement `ws_cpu.c` et relie les objets optimisés des deux hôtes.
`bash irq.sh` reproduit le constat avec les hôtes de sonde. Avec
`dp=/home/m/dev/memscan/build/deepeel` :

```sh
"$dp" desync trace-cmp test{faithful,fast}.trace --align 1
for m in faithful fast; do
  (echo 'I fffffffe boot=1'
   grep source test$m.trace | head -1 | sed -E 's/I (........)/I ffffffff pc=\1/') >$m.entry
done
"$dp" desync trace-cmp {faithful,fast}.entry --align 1
```

Le marqueur commun de départ sert à aligner les traces. À la sortie de STI
($4000:002E), masque $40 des deux côtés. Le fidèle a franchi le VBlank
(trame interne 1, ligne $98, requête $40). Le portage est encore en trame 0,
ligne $91, sans requête. À la première IRQ, même source 6 et requête $40.
Le fidèle empile $002E à la ligne $98, le portage $0038 à la ligne $90.
Dans `ws_video_clock`, l’arrivée à la ligne 144 déclenche le VBlank et le
compteur Cygne avance en quittant cette ligne. La ligne seule ne date donc
pas l’événement.

`bash trial.sh` teste d’abord l’attente jusqu’à la trame 1 avec le masque
observé. `bash guided.sh` extrait ensuite du premier relevé `irq_shadow` de
`testfaithful.trace` la trame, le masque et les requêtes actives. Au premier
`irq_shadow`, si le masque concorde et que le portage est en retard, il laisse
`ws_gen_port_wait` avancer les périphériques jusqu’à une requête attendue ou
la trame cible (512 appels maximum). Aucun cycle invité compté, aucune IRQ
injectée. Le prototype compile ces paramètres dans une copie temporaire de
`ws_cpu.c`. Le premier `irq_shadow` correspond ici à STI. Ce repère peut aussi
provenir d’une autre instruction sur une autre cartouche.

**Résultat des deux essais.** Les quatre premières captures de 65 536 octets
concordent intégralement. Sur le film entier, `bash compare guided` confirme
avec `desync timeline` 234 919 lectures identiques et 234 919 empreintes RAM
identiques, zéro point orphelin, sans masque. 234 920 écritures, 78 306 trames
achevées, image finale `3d212151`. L’état global final `29b96fa95649ee5d`
reste distinct de celui du fidèle. La preuve porte sur les points de lecture.

**Reprise après compactage — pause en fin d’étape 4.** Intégrer le repère
initial au relevé optionnel dans m0boy, avec vérification du contexte CPU,
du masque et de l’arrivée effective de la requête. Prévoir un diagnostic si
l’attente bornée échoue. Garder le fonctionnement sans relevé inchangé.
Tester sur fixture avec et sans requête, puis régénérer les hôtes et refaire
les quatre captures et le film complet. Ne pas reprendre les constantes de
`trial.sh`. Le relevé `sched` actuel ne contient pas encore ce repère.

**Étape 5 — intégration du repère IRQ, 2 janvier 2027.** memscan `b05001b0`,
m0boy `fbdbd935` avec modifications locales. Sous `WS_INSTRUMENT`, le premier
`irq_shadow` observé dans `ws_interp_step` appelle la sonde de l’hôte avant
la décision d’interruption. Le relevé inclut désormais `I 1 4000002e 40 40`
pour 3199M (trame interne, CS:IP, masque, requêtes actives). L’hôte contrôle
l’adresse, le masque et les requêtes. En portage, il attend au plus 512 événements
avec `ws_gen_port_wait`, au plus jusqu’à la fin de la trame indiquée, et s’arrête
à la première requête active. La minuterie HBlank de la fixture audio peut
déclencher dans la même trame. Une requête différente fait échouer le rejeu
avec le diagnostic `pad IRQ`. Pas d’IRQ injectée ni de cycles CPU ajoutés.
Les anciens relevés W/R/E restent lisibles sans correction de démarrage.

Fichiers m0boy de cette étape : `targets/wonderswan/runtime/{ws.h,ws_cpu.c}`,
`targets/wonderswan/host/ws_gen_host.c`, `tests/test_ws_e2e.py` et
`docs/platform/ws/RECOMPILATION.fr.md`. Depuis memscan, après vérification
TASVideos de l’étape 1, avec les fichiers de l’étape 2 :

```sh
P=/tmp/ws3199poll
CC=clang CMAKE_BUILD_PARALLEL_LEVEL=5 python3 ../m0boy/tests/test_ws_e2e.py build/bin/m0recomp "$P/e2e5"
for m in faithful fast; do bash "$P/generate5" "$m"; done
cd "$P"
bash run5 faithful   # écrit sched5
bash run5 fast       # relit sched5
bash snapshot
fast/build/proof_host --frames 78461 --interp --pad-record interp5.sched --input keys --legacy-cygne --pad-reads interp5.read --pad-ram interp5.ram
bash compare interp5
cmp sched5 interp5.sched
```

**Critère de rejeu atteint avec relevé.** Les deux modes fidèles produisent le
même relevé octet pour octet et le même état final `c20d94dc3eeba10c` en
78 461 trames. Le portage consomme 234 920 écritures et 234 919 lectures
en 78 306 trames achevées. Pour chaque mode, `deepeel desync timeline`
contre la référence de l’étape 2 donne 234 919 octets lus et autant
d’empreintes RAM concordants, zéro point orphelin. Les quatre captures
intégrales initiales concordent aussi. Même image finale `3d212151`.
État global du portage `29b96fa95649ee5d`, distinct comme à l’étape 4.
Les résultats ne prouvent pas l’identité de la RAM entre les lectures.

Non-régression validée : `test_ws_e2e.py` (fenêtre PC incluse, anciens
relevés, absence de requête, VBlank, minuterie et rejets pour masque,
adresse ou requête incompatibles), `CC=clang python3 ../m0boy/tests/test_ws_random.py build/bin/m0recomp`
(six cartouches) et banc `ws_port` de l’étape 2 à 26,33 contre 26,44.
Le premier essai de fixture demandait à tort un VBlank seul sur la cartouche
audio avec minuterie active. Le test positif VBlank utilise désormais la
cartouche mono sans minuterie. Le cas audio vérifie le rejet de cette attente.

**Reprise après compactage — pause en fin d’étape 5.** Intégration m0boy
commise dans `ad671480`. Utiliser `sched5` pour 3199M, car `sched`
ne contient pas le repère. Le film reste inchangé. Le rejeu dépend du relevé
fidèle et des touches extraites dans `keys`. Piste de reproductibilité différée pour donner priorité aux performances :
rendre la preuve reproductible depuis le BK2 et la ROM avec une commande
de validation qui résout la publication via TASVideos, régénère les entrées
et le relevé, puis vérifie les deux flux avec desync sans dépendre de
`/tmp/ws3199poll`.

**Étape 6 — coût du portage, 2 janvier 2027.** Dans
`../m0boy/targets/wonderswan/runtime/ws_gen.h`, sous `WS_PORT`, un seul test
de plage suffit pour lire un mot entièrement en RAM, même non aligné.
Les autres lectures gardent le chemin octet par octet, y compris au retour
à zéro sur 20 bits. GCC et Clang calculent la parité de l’octet bas via
`__builtin_parity`. Le mode fidèle garde son code.

- Répertoire local `P=$PWD/build/ws-opt6`, `export TMPDIR=$P` après saturation
  du quota de /tmp. Sonde temporaire `check.c` sous GCC et Clang à -O2,
  parité sur 65 536 valeurs et comparaison avec deux lectures 8 bits
  (valeur, nombre et ordre des accès au bus simulé) aux 1 048 576 adresses
  pour chacun des modes mono, couleur et BizHawk. Aucun écart.
- `python3 tests/bench_platforms.py --work "$P/bench" --m0recomp build/bin/m0recomp --deepeel build/deepeel ws_port`
  donne **21,11** instructions hôte par instruction V30MZ contre 26,33
  à l’étape 5 (−19,8 %). Cinq répétitions de la différence K128−K64
  sur les binaires produits donnent toutes 21,11 à deux décimales.
  Ce ratio concerne uniquement la boucle synthétique.
- Film confirmé par la même requête TASVideos qu’à l’étape 1. Depuis
  `$P`, avec les fichiers `keys`, `sched5`, `movie.cov`, `ref.read` et
  `ref.ram` repris de l’étape 5, `bash run5 port6` après génération
  (`bash "$P/generate" port6` depuis memscan). Les deux comparaisons
  desync donnent chacune 234 919 points, zéro orphelin et zéro écart.
  Toujours 78 306 trames complètes, image `3d212151` et état portage
  `29b96fa95649ee5d`. La synchronisation porte sur les entrées et les
  empreintes RAM, pas sur l’état global du mode fidèle.
- `perf stat -e instructions:u -x, "$h" --frames 80000 --pad-replay sched5 --legacy-cygne --input keys --stats`
  depuis `$P`, SDL audio et vidéo dummy, Clang sans LTO. Pour
  `h=/tmp/ws3199poll/fast/build/proof_host` puis `h=port6/build/proof_host`,
  122 929 439 888 puis 120 418 901 856 instructions hôte (−2,04 %),
  sans le coût de production des empreintes. Même source `ws_gen.c`.
- Tests m0boy avec `CC=clang CMAKE_BUILD_PARALLEL_LEVEL=4`,
  `test_ws_e2e.py build/bin/m0recomp` réussi, fenêtre PC comprise.
  `test_ws_random.py build/bin/m0recomp` réussi sur les six cartouches.

**Objectif de l’étape 7.** Profiler le portage sur le film sans
empreintes, identifier les boucles et appels les plus coûteux avant le
prochain shunt. Examiner les 479 480 passages sans entrée native et le
coût des drapeaux aux sorties de blocs. Refaire le banc et les deux
comparaisons desync après chaque lot.

**Étape 7 — profil du film et rendu mono, 2 janvier 2027.** Bases
m0boy `19969d39`, deepeel `f6ed381b` (étape 6 publiée). Depuis
`build/ws-opt6`, mêmes options de rejeu que ci-dessus, sans empreintes,
`perf record -c 1000003 -e instructions:u -o film.data` puis
`perf report -i film.data --stdio --no-children`. Sur 120 417 échantillons,
`ws_render_line_rgb` représente 58,74 %, `audio_run` 6,84 %, `capture_line`
4,17 %, la première région native `r_8` 2,88 %, `ws_gen_lookup` 1,85 %
et `ws_interp_step` 1,40 %. Pas de boucle CPU dominante dans ce profil.

- Dans `targets/wonderswan/runtime/ws_video.c`, chemin SSSE3 commun aux
  deux modes, déballage des huit nuances une fois par ligne, résolution
  de quatre palettes par mélange SIMD et spécialisation de la boucle mono
  par couche. Aucun saut de ligne ou de trame. Test temporaire `bash pixels`
  avec Clang et GCC, 100 000 lignes RGB pseudo-aléatoires par compilateur
  (tous modes vidéo, fenêtres et sprites), identiques à la version précédente.
- Reliaison de l’hôte Clang sans LTO de l’étape 6 en remplaçant seulement
  l’objet vidéo (`port7/build/proof_host`). Même commande perf stat,
  **105 339 890 294** instructions hôte contre 120 418 901 856 (−12,52 %).
  Rejeu avec `--pad-reads port7.read --pad-ram port7.ram` puis
  `bash compare port7`. Les deux comparaisons desync donnent 234 919
  concordances sans orphelin. Image `3d212151`, état portage
  `29b96fa95649ee5d`, 78 306 trames complètes.
- Sonde temporaire `probe.c` dans le répartiteur, compteur par adresse
  linéaire avant chaque repli `WS_WHY_NO_ENTRY`. Les 479 480 passages
  sont entièrement expliqués. Dans le segment 4000, MOVSB à 087B
  (308 358) et 08DB (92 672), HLT à 0037 (78 306), STOSW à 2513 (144).
  Ces quatre sites figurent dans `movie.cov`. L’émetteur réserve le
  chemin natif des chaînes à celles avec répétition (`memory_rep`).
- Mêmes commandes de test qu’à l’étape 6 avec le répertoire de banc `bench7`.
  `ws_port` stable à 21,11, `test_ws_random.py` réussi sur les six cartouches
  et `test_ws_e2e.py` réussi, fenêtre PC comprise.

**Étape 8 — MOVS et STOS simples, 2 janvier 2027.** Étape 7 publiée
(m0boy `21c76abf`, deepeel `2d0ea398`). En portage, les quatre formes
sans REP partagent le corps natif des formes répétées, sans boucle ni
modification de CX. Le mode fidèle et HLT restent inchangés.
`test_ws_random.py` vérifie le code émis et compare la RAM à celle de
l’interpréteur (DF, source CS, débordement SI, CX nul puis non nul).
Six cartouches réussies, `test_ws_e2e.py` réussi avec fenêtre PC,
banc `bench8` stable à 21,11 instructions hôte par instruction V30MZ.

- Après résolution TASVideos et reconstruction de m0recomp, mêmes commandes
  qu’à l’étape 6 avec `port8` (`bash $P/generate port8` puis depuis
  `build/ws-opt6`, `bash run5 port8`). Replis `no_entry` de 479 480
  à 78 306 (nombre de HLT attendu), 298 replis `shadow`. Les deux
  timelines desync donnent 234 919 concordances et zéro orphelin.
  Image finale `3d212151`, 78 306 trames, 12 450 656 pas.
  Même perf stat sans captures, 104 993 215 472 instructions hôte
  contre 105 339 890 294 (−0,33 % sur le film entier).
- Écart résiduel entre portages 7 et 8. État final `e976c287ccd341bc`.
  Rejouer les deux hôtes avec `--save-state portN.end`, puis
  `../deepeel desync ingest portN.end portN.end.dsy --raw state:103520 --aligned --first 0`.
  Copier `p8.drp.fields` (produit par `--frames 1 --trace p8.drp`)
  vers chaque `portN.end.dsy.map`. Avec
  `../deepeel desync port7.end.dsy port8.end.dsy --domain state --show 10`,
  les huit octets différents sont exclusivement dans `audio.phase` et
  `audio.index`. La synchronisation logique reste acquise. L’identité
  sonore ne l’est pas.

**Étape 9 — origine de l’écart audio, 2 janvier 2027.** Mêmes bases
et modifications locales qu’à l’étape 8. Expériences dans `build/ws-opt6`
uniquement. Le témoin 7 utilise les objets de port6 avec la vidéo de port7.

- `bash short9 110` avec `sched9` (premiers 300 couples W/R de sched5
  et marqueur initial, fin `E 300 12c`). Sur 99 trames complètes, desync
  trouve les mêmes registres, états de fin de trame et événements ordonnés.
  Premier écart audio à la trame 47 (numérotation DRP à partir de 1),
  quatrième échantillon, gauche et droite. `bash causal9` neutralise dans
  le témoin les avances vidéo des trois sites de transfert interprétés.
  Cela seul laisse subsister cet écart.
- `bash timed9` renseigne temporairement l’horodatage des événements par
  `line * 256 + line_clock`. Premier décalage à la trame 7 sur le port
  $90. Avec `../deepeel desync t6.9.dsy t8.9.dsy --domain events --from 47 --show 1`,
  écriture $44 sur $8B à 37600 puis 37632. La traduction change le nombre
  de retours au répartiteur qui décrémentent `ws_gen_fuel`. Son épuisement
  avance les périphériques même sans comptage de cycles CPU.
- `bash reset9` remet le budget à 4096 à chaque HLT des deux variantes.
  Les 99 premières trames audio concordent. Sur le film entier, les deux
  variantes h6/h8 passent `bash compare` (234 919 lectures et empreintes
  chacune), image 3d212151. Il reste cinq octets différents en fin de jeu
  dans l’état audio. `bash audio9` enregistre le FNV32 audio de chaque trame
  complète. Premier écart à l’index 364 (365e trame).
- `bash both9` combine côté témoin la remise à zéro du budget à HLT et
  la neutralisation des avances vidéo des transferts. Réingérer les fichiers
  a6, a8 et b6 avec `../deepeel desync ingest $m.raw $m.all.dsy --raw audio:4 --aligned --first 0`
  (le 1 des scripts saute la première trame). Avec
  `../deepeel desync timeline b6.all.dsy a8.all.dsy --domain audio`,
  **78 306 empreintes concordantes**, aucun orphelin et même état final
  365c15c85c0c6fd0. Ces témoins isolent deux effets du passage en natif.
  Ils ne prouvent pas la fidélité audio au mode fidèle.

**Étape 10 — stabilisation du temps en portage, 2 janvier 2027.**
Bases m0boy `21c76abf`, deepeel `2d0ea398`, avec les changements de
l’étape 8. Le budget de secours est renouvelé par `ws_gen_port_wait`
(attente reconnue ou budget épuisé) et lors du sommeil effectif en HLT.
En repli ordinaire faute d’entrée native, les MOVS et STOS sans REP
n’avancent plus l’horloge vidéo. Aucun test d’adresse dans le moteur.
Pas à pas, observateurs, ombres d’interruption et mode fidèle conservent
leur traitement. Voir aussi la section « Mode --ws-port » de m0boy.

- Même résolution TASVideos et construction qu’à l’étape 8, avec `port10`.
  Depuis `build/ws-opt6`, le témoin `old10` reprend les répertoires host
  et src de port6 avec ws_cpu.c, ws_gen.h et ws_video.c actuels. Il exécute
  donc encore les transferts via le répartiteur. `bash run5 old10` puis
  `bash run5 port10` donnent chacun 234 919 lectures et autant d’empreintes
  RAM conformes au fidèle, sans orphelin. Replis no_entry de 479 480
  à 78 306, 298 replis shadow dans les deux cas. Même image 3d212151,
  même état 365c15c85c0c6fd0 et 12 450 656 pas.
- `bash audio10` relie les deux exécutables avec un hôte temporaire
  (`samples10.c`, trace DRP limitée au bloc audio pour tenir sur disque).
  `../deepeel desync timeline old10.all.dsy port10.all.dsy --domain audio`
  compare directement les échantillons des 78 306 trames complètes,
  zéro écart, zéro orphelin. Empreinte globale 8ec89695. Ce contrôle
  porte sur les deux portages, la référence fidèle reste celle des entrées
  et de la RAM. Même perf stat sans captures, 105 093 695 186 instructions
  hôte (+0,10 % face à l’étape 8).
- Six cartouches de `test_ws_random.py` réussies. Nouvelle sonde
  `tests/ws_port_wait.c` dans `test_ws_e2e.py` pour les transferts en RAM,
  le sommeil, le budget épuisé et le pas à pas.
  Suite de bout en bout réussie en mono et couleur, fenêtre PC comprise.

**Étape 11 — audio sans sortie, 2 janvier 2027.** m0boy `6bbe8b29`, base
deepeel `54916ded`. Sur port10, `perf record -e instructions:u -c 2000000`
attribue 7,15 % à `audio_run` et 54,37 % à `ws_render_line_rgb`. Premier
essai sans balayage ni DMA écarté (105,19 milliards). Dans `ws_audio.c`,
en l’absence de sortie et de verrouillage PCM, avancer les voix actives
jusqu’au prochain balayage ou transfert DMA, en gardant la position modulo
128. Au-delà de 65 535 horloges, conserver le découpage pour borner les
additions de phase. Le chemin avec sortie continue de produire chaque échantillon.

Dans `build/ws-opt6`, `bash test11` recompile uniquement le module audio et
refait le lien avec port10. Sur 3199M sans sortie, `perf stat -e instructions:u`
passe de 105 093 695 186 à 103 883 885 526 (−1,15 %). Mêmes empreintes
finales `3d212151` et `365c15c85c0c6fd0`. Avec `--pad-reads port11.5.read
--pad-ram port11.5.ram`, `bash compare port11.5` confirme 234 919 lectures
et autant d’empreintes RAM identiques au fidèle, sans orphelin. Avec sortie,
`bash audio11` confirme par desync 78 306 trames audio identiques à port10
sans orphelin (`8ec89695`). Sonde locale `check11.c` sous Clang, 100 000 cas
par configuration `WS_ENABLE_COLOR=0/1`, même état audio avec et sans sortie.
Après reconstruction de m0recomp, le banc `tests/bench_platforms.py ws_port`
reste à 21,11 instructions hôte par instruction V30MZ en natif (313,21 en interprété).

**Étape 12 — décodage des plans vidéo, 2 janvier 2027.** Bases m0boy
`6bbe8b29` et deepeel `08fb5480`. Sur port11, `perf record -e instructions:u
-c 2000000` attribue 55,64 % à `ws_render_line_rgb`. Dans `build/ws-opt6`,
`perf annotate -i prof12 --stdio ws_render_line_rgb` montre les constantes
de `spread8` dans la boucle chaude. Sur les cibles 64 bits, `ws_video.c`
précalcule à la compilation les 256 expansions possibles (2 Kio en lecture
seule). Le chemin 32 bits reste inchangé.

`bash pixels12` compare 100 000 lignes RGB aléatoires à port10 sous Clang
et GCC, sans écart. `bash test12` recompile la vidéo et refait le lien avec
les objets port10 et l’audio port11. Sur 3199M sans sortie audio, le total
`instructions:u` passe de 103 883 885 526 à 99 419 189 186 (−4,30 %).
Les empreintes finales restent `3d212151` et `365c15c85c0c6fd0`.
Avec `--pad-reads port12.5.read --pad-ram port12.5.ram`, `bash compare port12.5`
confirme par desync 234 919 lectures et autant d’empreintes RAM identiques
au fidèle, sans orphelin.

**Étape 13 — retournement horizontal, 2 janvier 2027.** Bases m0boy
`76b82bdd` et deepeel `91b62dd1`. Dans `build/ws-opt6`, le profil de port12
(`perf annotate -i prof13 --stdio ws_render_line_rgb`) montre les inversions
et sélections séparées des deux demi-tuiles. Sur GCC et Clang 64 bits,
`tile_row` inverse désormais les huit pixels avec `__builtin_bswap64`.
Les autres configurations gardent le chemin précédent.

`bash test13` recompile la vidéo et refait le lien avec port10 et l’audio
port11. `objdump -d port13/video.o` confirme les inversions 64 bits.
Sur 3199M sans sortie audio, `instructions:u` passe de 99 419 189 186 à
97 487 885 160 (−1,94 %), empreintes finales `3d212151` et `365c15c85c0c6fd0`.
`bash pixels13` confirme 100 000 lignes RGB identiques à port12 par compilateur
(GCC et Clang). Avec `--pad-reads port13.5.read --pad-ram port13.5.ram`,
`bash compare port13.5` confirme par desync 234 919 lectures et autant
d’empreintes RAM identiques au fidèle, sans orphelin.

**Étape 14 — tuiles entières, 2 janvier 2027.** Bases m0boy `99be9702`
et deepeel `1e4e1127`. Dans `build/ws-opt6`, le profil de port13
(`perf annotate -i prof14 --stdio ws_render_line_rgb`) montre le test
de largeur et le calcul des adresses dans la boucle chaude. En monochrome
SIMD, sans trou de fenêtre, `draw_screen` parcourt désormais les tuiles
entières par pas de deux octets dans la ligne de carte, avec retour modulo
64. Les bords partiels passent toujours par le chemin général. Les deux
boucles partagent la composition SIMD dans `draw_full_row`.

`bash test14` recompile la vidéo et refait le lien avec port10 et l’audio
port11. Sur 3199M sans sortie audio, `instructions:u` passe de 97 487 885 160
à 86 520 513 600 (−11,25 %), empreintes finales `3d212151` et
`365c15c85c0c6fd0`. La section text mesurée par `size` sur video.o passe
de 9 019 à 9 355 octets. Sous Clang et GCC, `bash pixels14` et `bash edge14`
confirment chacun 100 000 lignes RGB identiques à port13 par compilateur
(cas aléatoires puis défilement et bords de fenêtres monochromes).
Avec `--pad-reads port14.5.read --pad-ram port14.5.ram`, `bash compare port14.5`
confirme par desync 234 919 lectures et autant d’empreintes RAM identiques
au fidèle, sans orphelin.

**Étape 15 — rangées transparentes, 2 janvier 2027.** Bases m0boy
`36194d5a` et deepeel `f9ebbdf1`. Dans `build/ws-opt6`, `bash testCount`
instrumente localement la boucle monochrome SIMD de port14 sur 3199M.
Sur 609 753 600 rangées entières, 211 508 687 utilisent une palette où
l’indice zéro est transparent et 206 560 870 sont entièrement transparentes
(33,88 % du total). Pour ces palettes, `tile_row` teste les deux octets
avant expansion et retournement. Les palettes opaques dessinent toujours
la couleur zéro. Les sprites et la boucle générale gardent leur traitement.

Sans compteurs, `bash test15` recompile la vidéo et refait le lien avec
port10 et l’audio port11. Sans sortie audio, `instructions:u` passe de
86 520 513 600 à 84 666 693 899 (−2,14 %), empreintes finales `3d212151`
et `365c15c85c0c6fd0`. Sous GCC et Clang, `bash pixels15`, `bash edge15`
et `bash blank15` donnent chacun 100 000 lignes RGB identiques à port14
par compilateur (aléatoire, fenêtres, plans monochromes nuls).
Avec `--pad-reads port15.5.read --pad-ram port15.5.ram`, `bash compare port15.5`
confirme par desync 234 919 lectures et autant d’empreintes RAM identiques
au fidèle, sans orphelin.

**Étape 16 — répétitions horizontales, 2 janvier 2027.** Bases m0boy
`6554f071` et deepeel `5bc03766`. Dans `build/ws-opt6`, `bash testCount16`
relève sur 3199M 302 905 104 répétitions parmi 609 753 600 entrées
monochromes entières (49,68 %), dont 108 039 692 à palette opaque.

Sans compteurs ni sortie audio, garder les indices décodés (`bash test16`)
coûte 84,94 milliards d’instructions hôte. Deux boucles de parcours par
séries (`test16b`, `test16c`) donnent 84,40 puis 83,70 milliards.
Variante retenue, `bash test16d` recompile la vidéo et refait le lien avec
port10 et l’audio port11. La boucle mémorise uniquement l’attribut précédent,
copie les huit pixels opaques ou ignore une répétition vide. Une rangée
visible à palette transparente invalide la mémorisation pour recomposer
le fond suivant. Le total `instructions:u` passe de 84 666 693 899 à
81 529 703 274 (−3,71 %), empreintes finales `3d212151` et `365c15c85c0c6fd0`.

Sous GCC et Clang, les scripts locaux `pixels16d`, `edge16d`, `blank16d`
et `repeat16d` confirment chacun 100 000 lignes RGB identiques à port15
par compilateur, y compris les motifs répétés sur fonds variables.
Avec `--pad-reads port16d.5.read --pad-ram port16d.5.ram`, `bash compare port16d.5`
confirme par desync 234 919 lectures et autant d’empreintes RAM identiques
au fidèle, sans orphelin.

**Reprise après l’étape 16.** Reprofiler port16d sans compteurs et comparer
le poids du rendu à celui de la capture de ligne. Reconstruire m0recomp
et régénérer le projet complet pour contrôler les gains cumulés et les
deux timelines avec les sources intégrées.

**Critère de sortie.** Sur les 78 461 trames, même suite d'états de RAM aux points de synchro choisis (image logique du
jeu, pas numéro de trame) entre fidèle et portage, prouvée par `deepeel desync`. Toute divergence se traque avec
desync, qui doit savoir comparer par points logiques sans règle propre à ce jeu
(`desync syncpoints` existe ; voir la doc WS de m0boy).

**Vérifications de non-régression.** `test_ws_e2e.py` et `test_ws_random.py` (m0boy), natif fidèle égal à
l'interpréteur sur le film, banc `ws_port` de référence 26,44.

**Contrôle avec les sources intégrées — 2 janvier 2027.** m0boy `e4f6c61a`, `m0recomp` reconstruit, projets
fidèle et `--ws-port` régénérés depuis le même relevé, hôtes compilés sans LTO. Film 3199M entier : 78 461 trames en
interprété et en fidèle, même image et même état ; le portage, rejoué avec le relevé de manette **portant le repère
IRQ** (étape 5), concorde sur les 234 919 lectures et les 234 919 empreintes RAM (`desync timeline` : aucun écart,
aucun orphelin ; `cmp` identique). Le critère de sortie est atteint. Avec un relevé d’avant l’étape 5, sans repère,
les lectures 1 à 3 diffèrent encore. Prochaine action : aucune pour la synchronisation ; l’optimisation continue
sur profil.

## Décision de départ

Consolider WonderSwan en premier. Le meilleur point de départ pour DOS réel
est le chemin 16 bits déjà exercé sur WS. DOS LE sert de témoin de régression
32 bits dès le premier changement partagé. Les trois parcours ont des
contrats de mémoire et de temps différents.

| Parcours | Exécution et couverture dans deepeel | Production de code dans m0boy |
|---|---|---|
| WS et WSC | `src/mach/ws_machine.c`, ISA statique `src/cpu/v30mz/`, adresse segmentée sur 20 bits puis résolution du mapper vers la cartouche | `src/profiles/ws.c` déclare `native_system = "ws"`. Régions C fidèles par défaut, oracle `--interp`, portage partiel `--ws-port`. |
| DOS réel MZ/COM | `src/mach/dos_machine.c` inclut `ws_cpu.c` sous le nom `dos_step`, réemploie le flot V30MZ et intercepte les services INT. PSP, image relogée, offsets du fichier d'origine. | `src/deepeel_cli.c`, fonction `build_recompiled`, publie directement `dos_native_host` et le programme. L'hôte interprète les instructions. |
| DOS LE/DPMI plat | `deepeel dos explore-hle`, objets LE chargés et relogés, clôture statique, CPU `DosX86` | `m0recomp --system dos --target desktop --coverage …` traduit déjà des régions x86 en C. Cette commande distincte n'est pas appelée par la branche DOS de publication ci-dessus. |

Le commentaire « DOS has no recompiler » de `CMakeLists.txt` décrit seulement
la publication de l'hôte. Le test `dos_native_chain` vérifie sa terminaison en
six pas. Il ne prouve aucune traduction. Le partage de `ws_cpu.c` décrit
l'oracle actuel du mode réel et ne garantit pas la compatibilité de toutes
les instructions NEC et Intel.

### Où intervenir

Dans m0boy, partir de `recompiler/src/cpu/x86/decoder.cpp` et des couples
`generator.cpp` et `emitter.cpp` sous `recompiler/src/system/{wonderswan,dos}/`.
Le décodage de traduction est partagé. Le décodeur de flot de deepeel reste
à contrôler séparément. La couverture v1 donne les têtes via `kStart`
(`each_cov_head`). Conserver l'index compact `bank * 0x4000 + (addr & 0x3fff)`.
Une tête identifie une source de code, sans garantir les octets présents
à l'exécution après commutation de banque, relogement ou écriture.

- WS fidèle conserve le SoC, les budgets jusqu'au prochain événement et le
  prologue IRQ dans `targets/wonderswan/runtime/ws_cpu.c`. Les observateurs
  peuvent désactiver le natif. Vérifier la prise des régions hors traçage.
- WS port avance aux attentes reconnues, spécialise certains ports constants
  et sépare des entrées de fonctions. Une image identique sur la fixture
  ne valide ni le son ni la livraison des IRQ sur un jeu complet.
- LE possède ses propres aides dans `targets/dos/runtime/dos_gen.h`,
  ses ticks et ses services. Les tests de boucle tolèrent encore des replis
  DOS pour les octets CD, EE et 8E. Mesurer les occurrences dynamiques
  avant de choisir les formes suivantes.

Lire les [contrats de couverture](../COUVERTURE.fr.md), les fiches
[WS](ws/COUVERTURE.fr.md) et [DOS](dos/COUVERTURE.fr.md), puis dans m0boy
`docs/platform/{ws,dos}/RECOMPILATION.fr.md`. Conserver la
[machine fidèle](../RECOMPILATION-MODELE-SATURN.fr.md) comme oracle du
[portage natif](../RECOMPILATION-PORTAGE.fr.md). Garder la fenêtre commune
pour tous les modes interactifs.

**État au 28 décembre 2026 (branche `ag-wsdos-1228`) : étape 1 faite et verte** ; le son du portage est réglé (voir
« Son du portage » ci-dessous), puis le portage refait au rythme des lignes (« Portage cadencé par les IRQ » en fin de
document, qui remplace ce choix). **Étape 1bis faite pour WS** (« Étape 1bis » en fin de document) ; l'étape 2 est la
suite.

## Plan et critères de sortie

1. **Établir la preuve WS de bout en bout.** Étendre `tests/cov_loop.py`
   ou un test adjacent pour fournir la même couverture deepeel aux trois
   modes sur les fixtures mono et couleur. Aujourd'hui la boucle compare
   deux générations et `test_ws_e2e.py` alimente le port avec la couverture
   de l'interpréteur mono. Relever têtes, régions réellement entrées, pas
   interprétés par motif et attentes. Exiger RAM et empreintes identiques
   entre fidèle et interpréteur, puis image, audio et ordre des événements
   aux mêmes points de synchronisation pour le port. Refuser un succès
   obtenu intégralement par repli.
2. **Sécuriser le socle 16 bits.** Générer des cas préfixes, ModRM,
   dépassement IP, alias CS:IP, appels proches et lointains, REP interrompu
   et changements de banque entre deux entrées. Modifier aussi un immédiat
   sans toucher l'opcode. Comparer longueur, flot et destination entre
   analyse, traduction et exécution. Exiger une sortie avant tout effet
   obsolète. Factoriser les opérations validées et isoler les différences
   NEC, les accès mémoire, les interruptions et l'horloge par profil.
3. **Achever progressivement le port WS.** Prioriser les replis chauds du
   relevé de l'étape 1. Former des fonctions C avec registres locaux et
   appels directs prouvés, matérialiser l'état aux sorties indirectes.
   Tester réveil HLT, timers, VBlank, DMA et reprise d'état en pleine
   attente. Accepter chaque lot sur les deux modèles WS avec les contrôles
   de l'étape 1 et publier séparément le coût hôte à travail égal.
4. **Ajouter DOS réel fidèle.** Réutiliser le chargeur et les services du
   pont. Établir la correspondance fichier → image relogée → CS:IP avant
   émission. Garder les octets relogés attendus, sortir sur code modifié
   ou inconnu, revenir au pont pour INT. Tester COM, MZ avec relogement,
   retour lointain et auto-modification. Exiger des régions prises et
   comparer CPU, mémoire, sorties et motif d'arrêt à l'hôte actuel.
5. **Unifier la publication DOS.** Détecter LE par validation de l'image
   avant de retenir MZ, y compris avec un stub DOS. Tester les trois formats
   via la commande utilisateur, conserver l'oracle sélectionnable et annoncer
   explicitement le mode obtenu. Vérifier pour chacun la réinjection de
   `M0_COVERAGE` et les empreintes après régénération. Puis porter les
   fonctions DOS chaudes en synchronisant aux services, attentes et événements
   d'horloge, avec les mêmes contrôles de sorties que le fidèle.

Toute divergence passe par `deepeel desync` contre référence. Vérifier dès
l'étape 1 que le pilote capture le binaire généré dans le mode demandé.
Ajouter le branchement ou le domaine manquant avant le diagnostic. En DOS
réel l'unité DSY est l'instruction, REP comprise en une unité. Ne pas
transposer ce découpage aux trames WS. Toute analyse manuelle impose de
généraliser le diagnostic dans desync, de le tester sur la capture et de
le commiter. Les fixtures restent dans le build ou un répertoire temporaire.

## Manques relevés à la relecture (28 décembre 2026)

Lecture de code sur m0boy `a801a6f2`, sans essai.

| Manque | Constat | À faire, et à quelle étape |
|---|---|---|
| **Aucun natif en campagne** | `ws.c` et les profils DOS de deepeel ne posent pas `.scout`. La règle du propriétaire demande un natif dès que possible. | Étape **1bis** pour WS, puis à la fin de l'étape 4 pour DOS : export des replis réinjecté, empreintes égales à l'instrumenté avant de créditer un apport. **Fait pour WS** (« Étape 1bis » ci-dessous) ; DOS reste. |
| Mesure de départ | L'étape 3 parle de « coût hôte » sans référence. Elles existent : `bench_ws` 44,44 et `bench_dos` (LE) 19,29 instructions hôte par instruction invitée. Le portage WS et le DOS réel n'en ont pas. | Les relever à l'étape 1, les reporter à chaque lot ; ajouter un banc portage et un banc MZ/COM. |
| **Fenêtre DOS à part** | Réglé : `targets/dos/host/dos_window.c` passe par `pc_frontend`. | **Fait**, états compris (« États DOS » ci-dessous). |
| **Programmes DOS compactés** | LZEXE, PKLITE ou EXEPACK décompressent en RAM : le code exécuté n'est pas dans le fichier. | **Fait dans m0boy** (1er janvier 2027, « Code en RAM » ci-dessous). La publication les produit elle-même. Reste : aucun vrai programme LZEXE, PKLITE ou EXEPACK n'a été essayé. |
| Périphériques DOS | EMS et XMS absents du runtime (le son passe par le pilote STK). Interruptions matérielles détournées par le programme. | `INT 9` livré ; `INT 8`/`INT 1Ch` livrés en mode réel depuis le 1er janvier 2027 (« Timer DOS » ci-dessous), en mode protégé (LE) depuis le 2 janvier, comme l’EMS et le XMS du mode réel (« EMS, XMS et timer LE » ci-dessous). Restent dehors : les canaux PIT 1 et 2, les lectures des ports `$40`-`$43`, EMS et XMS en mode protégé. |
| Déterminisme WS | Un `state_hash` non reproductible a été soupçonné sur `wonderswan_end_to_end`. Non revérifié ici. | À l'étape 1 : relancer le test en série (cent fois) avant de s'appuyer sur les empreintes ; corriger avec `deepeel desync` s'il diverge. **Fait** : cause trouvée et corrigée, voir les résultats. |
| Aléatoire | `wonderswan_random` et `dos_random` existent. L'étape 2 ne dit pas de s'y appuyer. | Étendre ces deux tests aux cas listés (préfixes, alias CS:IP, REP interrompu, banques), sans en créer de parallèles. |
| Films TAS | Aucune étape ne rejoue un film. | À l’étape 3 : un film WS de référence en fidèle et en port, sans adaptation, métadonnées par l’API TASVideos. **Fidèle fait** (« Film WonderSwan de référence ») ; le port ne le rejoue pas (« Étape 3 »). Pour DOS, vérifier ce que deepeel sait rejouer et l’écrire. |
| Vidéo | WS a un backend Vulkan (`wonderswan_vulkan`), DOS n'en a pas. | Garder le test WS vert ; pour DOS, qui dessine au CPU, afficher le tampon par le shader commun à l'étape 5. |
| Conventions | Les six points de [CONVENTIONS-PLATEFORMES](../CONVENTIONS-PLATEFORMES.fr.md) ne sont pas repris pour le DOS réel ni pour le port WS. | Chaque lot nomme son test pour (a), (b), (c) et (e), ou justifie. |

## Reproduction et journal

Depuis deepeel avec un build configuré sur le même arbre m0boy que les
sources du runtime, reconstruire le générateur avant les essais.

```sh
cmake --build build --target deepeel m0recomp -j1
ctest --test-dir build --output-on-failure -R '^(ws_bridge|ws_regs_parity|core_dos|dos_native_chain|cov_loop_ws|cov_loop_dos)$'
python3 ../m0boy/tests/test_ws_e2e.py "$PWD/build/bin/m0recomp"
python3 ../m0boy/tests/test_dos_e2e.py "$PWD/build/bin/m0recomp"
```

### Point de reprise du 28 décembre 2026

Les six CTest ciblés ont réussi sur fixtures, dont cinq au premier passage.
`cov_loop_dos` échouait à la compilation autour de `dos_gen_after`, puis
a réussi après reconstruction de la seule cible `m0recomp`. Écarter le
binaire local `../m0boy/build-ws/bin/m0recomp` qui ignore le système DOS
et échoue au contrôle des ports constants WS. Avec `build/bin/m0recomp`
reconstruit, les deux tests m0boy passent (WS mono et couleur, fenêtre PC,
DOS LE 38 instructions traduites et 49 lignes de couverture). Aucun jeu
réel testé. Prochaine action, étape 1, commencer par ajouter la variante
couleur au contrôle du port avec couverture issue de deepeel.

## Étape 1 : résultats (28 décembre 2026)

Base : deepeel `80d40c79`, m0boy `4f35dd1e`, branche `ag-wsdos-1228` dans les deux dépôts.

### Commandes

```sh
cmake -G Ninja -S . -B build -DCMAKE_BUILD_TYPE=Release -DDP_LTO=OFF -DDP_MACHINES=2 -DBUILD_SATURN_VULKAN=OFF
cmake --build build --target deepeel m0recomp dos_native_host test_ws_bridge desync -j1
python3 tests/ws_recomp_proof.py build/deepeel build/bin/m0recomp          # CTest ws_recomp_proof
python3 ../m0boy/tests/test_ws_e2e.py build/bin/m0recomp
python3 ../m0boy/tests/test_ws_random.py build/bin/m0recomp
python3 tests/bench_platforms.py --m0recomp build/bin/m0recomp --deepeel build/deepeel \
  --check tests/bench_reference.json ws ws_port dos dos_com
```

`-DBUILD_GBA_VULKAN=OFF` ne compile pas sur la base (`gba_machine.c` utilise `video_need_full`, déclaré seulement
avec le compositeur) : défaut GBA, non corrigé ici.

### Preuve

Fixture synthétique `ws_fixture.fixture(av=True)` (son modifié par l'interruption VBlank ; en couleur, DMA et palette),
60 trames, couverture de `deepeel ws explore --attract-frames 0 --max-total 200000`.

| | mono | couleur |
|---|---:|---:|
| Têtes données / instructions traduites | 763 / 742 | 786 / 765 |
| Instructions de l'interpréteur | 629 688 | 629 819 |
| Fidèle : régions distinctes / entrées / attentes sautées | 2 / 19 671 / 18 764 | 2 / 20 194 / 18 764 |
| Fidèle : pas interprétés (échéance / sans entrée / ombre d'IRQ) | 1 264 (1 240 / 20 / 4) | 1 307 (1 283 / 20 / 4) |
| Portage : régions / entrées / attentes servies | 46 / 18 869 / 18 764 | 46 / 18 869 / 18 764 |
| Portage : pas interprétés (sans entrée / ombre d'IRQ) | 24 (20 / 4) | 24 (20 / 4) |

Le test refuse un natif qui n'entre dans aucune région, ne saute aucune attente ou interprète plus de 10 % des
instructions.

- **Fidèle contre interpréteur** : identiques sur tous les domaines (RAM, image, son, événements, registres, état
  complet) à chaque trame ; mêmes `run_hash`, `state_hash`, empreinte sonore, RAM et image finales.
- **Portage contre interpréteur**, au point commun de fin de trame : image et événements (interruptions et écritures
  de ports, dans l'ordre) identiques sur les 60 trames. **Son différent sur les 60 trames** (environ un tiers des
  échantillons). RAM différente aux trames 2 et 3 en mono (un octet sous le sommet de pile), registres différents à la
  trame 1 en couleur.
- **Déterminisme** : 100 exécutions en série par mode et par modèle, empreintes identiques.

### Écart relevé alors : le son du portage (réglé depuis)

Le portage ne compte pas les cycles : une écriture dans un registre sonore prend effet au point de synchronisation et
non à son instant dans la trame. À la trame 1, `desync` ne trouve dans l'état que `audio.pending`, `audio.due`, la
phase et `line_clock` ; la suite ordonnée des écritures est identique. L'explication par l'instant d'écriture est
cohérente avec ces relevés mais n'est pas prouvée échantillon par échantillon. Le critère « son identique aux mêmes
points de synchronisation » n'est donc pas atteignable avec le modèle actuel du portage. À décider à la relecture :

1. faire compter au portage les cycles des blocs jusqu'aux seules écritures sonores (et mesurer le coût) ;
2. ou redéfinir le critère sonore du portage (mêmes écritures, mêmes valeurs, même trame), ce que le test vérifie déjà.

Décision du propriétaire : « ok fais au mieux », option 1.

### Défauts trouvés et corrigés

| Défaut | Constat | Correctif et non-régression |
|---|---|---|
| Saut d'attente après une interruption (fidèle et portage) | natif « fidèle » décalé d'un coup d'horloge à la trame 3, image et RAM identiques ; l'ancien e2e ne le voyait pas | `emitter.cpp` : saut seulement si le corps de la boucle vient d'être exécuté ; variantes sonores dans `test_ws_e2e.py` |
| `state_hash` non reproductible d'un hôte à l'autre | bourrage de `WsRom`, `WsEeprom`, `WsFlash` recopié de la pile dans l'état haché | affectation champ par champ ; contrôle dans `ws_cpu_test` |
| Trace : interruptions logicielles absentes du natif | `ws_gen_interrupt` ne passait pas par `interrupt()` (défaut de la seule instrumentation) | corrigé |

La première divergence a demandé une trace manuelle pour arriver à l'instruction. `desync` a donc reçu
`syncpoints` : chaque point observable du natif (entrée de région, repli) doit être, à la même horloge et au même PC,
sur le déroulé de l'interpréteur. Essayé en remettant le défaut : il désigne seul le dernier point commun
(horloge 118562, `f0855`, le `jb` au retour d'interruption). Test `desync/tests/desync_syncpoints.py`.

### Mesures de départ (instructions hôte par instruction invitée)

| Banc | Départ (modèles d'avant ce lot) | Après | Remarque |
|---|---:|---:|---|
| `ws` (fidèle) | 44,44 | 44,51 | interpréteur 283,31 |
| `ws_port` (nouveau) | 73,78 | 75,78 | **plus cher que le fidèle** |
| `dos` (LE) | 19,29 | 19,29 | interpréteur 337,13 |
| `dos_com` (nouveau) | 228,15 | 228,15 | hôte `dos_native_host`, aucun recompilateur |

La colonne « Après » inclut l'instrumentation du banc de bureau (`WS_INSTRUMENT` : compteurs et rappel à chaque point
observable), soit environ 2 à 3 % sur le portage.

Le surcoût du portage n'est pas analysé par profil. Piste à vérifier à l'étape 3 : les retours locaux de `CALL`
(`emit_return_switch`) ne sont émis qu'en mode fidèle.

### Non fait, non vérifié

- Étape 1bis (natif WS en campagne, `.scout`) : pas commencée à ce moment-là ; voir plus bas.
- Aucun jeu réel ni film ; aucune référence externe (BizHawk) pour ces fixtures : l'oracle est l'interpréteur m0boy.
- Fenêtre PC : vérifiée par `test_ws_e2e.py` (empreinte et image, pilote factice), pas par la preuve à trois modes.
- Timers, UART, RTC, DMA sonore et `HLT` répété ne sont pas exercés spécifiquement par la fixture.
- CTest complets de deepeel et de m0boy non lancés (seulement les tests WS et les bancs ci-dessus).

## Son du portage (28 décembre 2026)

Remplacé le même jour : voir « Portage cadencé par les IRQ ». Ce qui suit vaut toujours pour le mode fidèle.

### Ce qui a été fait

L'instant d'une écriture dépend de toutes les instructions précédentes, interruptions comprises : compter « jusqu'aux
seules écritures sonores » n'est pas possible. `--ws-port` reprend donc **le modèle de temps du fidèle** (cycles,
échéances, interruptions, attentes, mêmes régions) et ne garde en propre que les accès directs aux ports constants,
sans sortie de région après un port sans effet sur l'aiguilleur ; une attente peut scruter un tel port. Retirés : le
temps avançant aux seules attentes (`ws_gen_port_wait`) et la fonction C par fonction du jeu avec appels directs. Cela
s'écarte du [modèle de portage](../RECOMPILATION-PORTAGE.fr.md) (« aucun comptage ») : pour WS, l'étape 3 devra partir
de ce socle exact.

**Défaut du fidèle trouvé au passage.** Une région versait ses cycles à sa sortie : une table d'onde ou un tampon de
DMA sonore réécrit par le programme agissait sur des échantillons antérieurs. Avec la fixture étendue et le code
d'avant, `desync` sort le bloc son à la trame 5 (natif fidèle contre interpréteur, tous les points de synchronisation
CPU identiques). Le code généré verse maintenant les cycles avant d'écrire dans ces zones. La région ne compte plus
que `budget_` (cycles à verser : `mark_ - budget_`), le second compteur coûtant à chaque écriture.

### Fixture

`fixture(av=True)` ajoute : voix logicielle écrite par le port `0x89` dans un gestionnaire du timer HBlank (toutes les
2 lignes), table d'onde et tampon de flux réécrits par la boucle principale, DMA sonore en boucle depuis la RAM et
Hyper Voice en couleur, attente sur le compteur de ligne (port 2), lecture du compteur du timer.

### Résultats

`ws_recomp_proof` sort en 0 (100 répétitions) : portage et fidèle identiques à l'interpréteur sur tous les domaines et
toutes les empreintes, mono et couleur. Natif : 2 régions, 3,0 à 3,5 % d'instructions interprétées aux échéances.

| Banc (instructions hôte par instruction invitée) | avant | après |
|---|---:|---:|
| `ws` (fidèle) | 44,50 | 47,32 |
| `ws_port` | 75,78 | 47,32 |

Le fidèle paie 6 % pour l'exactitude des écritures lues par le son (52,55 avec une première version à deux compteurs).
La piste notée se confirme : le surcoût du portage venait de la traduction par fonctions, où chaque appel passait en
appel C et chaque `RET` revenait à l'aiguilleur, sans retour local possible. Avec les régions du fidèle il disparaît
(les deux causes n'ont pas été mesurées séparément).

Vérifié aussi : `test_ws_e2e.py` (le portage doit égaler état et RAM), `test_ws_random.py` (6 cartouches, portage
ajouté), CTest `ws_bridge`, `ws_regs_parity`, `cov_loop_ws`, `cov_loop_dos`, `core_dos`, `dos_native_chain`.

### Non vérifié

Aucun jeu réel. La suite CTest complète n'a pas été lancée. Le test d'écriture ne couvre que ce que le son lit
(tables d'onde, source du DMA sonore) ; en temps non BizHawk, la copie des sprites à la ligne 144 lit aussi la RAM en
cours de ligne (les projets générés emploient le temps BizHawk, où elle est faite à une échéance).

## Étape 1bis : natif WS en campagne (28 décembre 2026)

### Ce qui a été fait

- `ws.c` de deepeel pose `.scout = DP_SCOUT_EARLY` : la campagne construit le jeu et le fait jouer comme éclaireur.
- m0boy `ws_pc.c`, sous `deepeel scout-run` (`m0_train.h`) : sans fenêtre, il reprend les instantanés de
  l'exploration avec des boutons aléatoires (`select` porte la croix sur le pavé X), ne dessine qu'une trame sur 64,
  envoie l'image au plus deux fois par seconde et rend des états là où du code neuf apparaît. La sauvegarde `.sram`
  n'est ni lue ni écrite. Une machine qui s'arrête repart du démarrage.
- Un état WS est la seule structure machine, comme un instantané deepeel, sans la SRAM (`M0_TRAIN_NO_TAIL` dans
  `m0_train.h`, qui est désormais copié dans le projet généré).
- `--load-state` du jeu construit accepte un instantané deepeel d'une cartouche à SRAM (il la refusait :
  `short state file`).

### Commandes

```sh
cmake --build build --target deepeel m0recomp -j1
ctest --test-dir build -j1 --output-on-failure -R '^ws_scout$'
```

`tests/ws_scout.py` : cartouche synthétique mono, puis couleur avec 8 Kio de SRAM. Instantanés pris par deepeel sur
un film synthétique, éclaireur construit d'une couverture amputée des gestionnaires d'interruption, puis reconstruit
avec ce qu'il a rendu.

### Résultats

| | mono | couleur avec SRAM |
|---|---:|---:|
| Instantanés deepeel rejoués | 5 | 5 |
| Têtes retirées de la couverture | 63 | 103 |
| Retirées et rendues par l'éclaireur | 28 | 46 |
| États rendus (relus par deepeel) | 1 | 1 |

Après reconstruction, aucune des têtes rendues n'est à nouveau interprétée. Depuis un instantané deepeel, le natif et
`--interp` du même binaire donnent les mêmes `run_hash` et `state_hash`.

Campagne réelle sur la cartouche couleur de la fixture (`--time 120`, bornée à 4 cœurs et 3 Gio) : éclaireur
construit et prêt à environ 1 min ; trois passes ont rendu chacune 29 instructions et un état, sans octet de ROM
nouveau (la campagne avait déjà tout le programme) ; trois autres ont été coupées par `--time` et notées
`interrupted or failed`, journal vide. Cette campagne montre que la chaîne tourne, pas un gain de couverture.

### Non fait, non vérifié

- L'exigence « empreintes égales à l'instrumenté avant de créditer un apport » n'est pas un contrôle automatique : la
  campagne crédite les rapports comme sur les autres plateformes. La garantie vient de `ws_recomp_proof` et de la
  comparaison natif / `--interp` de `ws_scout`, pas d'une comparaison avec la machine deepeel depuis l'instantané.
- Les instantanés deepeel n'emportant pas la SRAM, l'éclaireur garde la sienne d'un instantané au suivant.
- Film rejoué en natif (`scout_replays`, `native-replay`) : pas pour le WS.
- Fourches natives, Windows, DOS et jeu réel : non faits.
- Une campagne sans film n'a pas été examinée pour savoir quels instantanés elle offre à l'éclaireur au-delà de cette
  fixture.
- `native_film` (GB) échoue (`the code behind A was not reported`), aussi avec un m0boy sans les changements de ce
  lot : défaut antérieur, non analysé.

### Prochaine action

Étape 2 (socle 16 bits) : étendre `tests/test_ws_random.py` (`wonderswan_random`) aux préfixes, au dépassement d'IP,
aux alias CS:IP, au REP interrompu et au changement de banque entre deux entrées, et comparer longueur, flot et
destination entre analyse, traduction et exécution.

## Portage cadencé par les IRQ (28 décembre 2026)

Décision du propriétaire : le portage n'est pas strict, il vise la vitesse ; l'exactitude reste au fidèle et au mode
trame ou ligne ; compter des cycles n'est admis que si aucun raccourci ne donne un son juste à l'oreille. La règle est
dans le [modèle de portage](../RECOMPILATION-PORTAGE.fr.md).

### Ce qui a été fait

- `--ws-port` ne compte plus aucun cycle : le temps passe d'une ligne aux attentes reconnues, et un filet (`WS_GEN_FUEL`,
  4096 retours en arrière ou entrées de région) empêche une attente non reconnue de bloquer. `REP MOVS`/`STOS` sont des
  boucles C. Détail et limites : `docs/platform/ws/RECOMPILATION.fr.md` de m0boy.
- Nouvelle commande `deepeel desync audible` : niveau et spectre du PCM par fenêtre, suite des écritures par registre
  sonore. Sert la preuve ; options `--show` et `--list PORT` ajoutées pendant le diagnostic.
- `ws_recomp_proof` : fidèle inchangé (identique à l'interpréteur sur tout) ; portage jugé par `audible` et par l'image.

### Tolérance écrite

Mêmes valeurs par registre sonore, à 1 trame près. Par fenêtre de 4 trames à partir de la trame 5 (la première contient
l'amorçage, instantané dans le portage) : niveau à 10 % près, cosinus des spectres à 0,90 au moins ; 0,75 pour le seul
haut-parleur de la cartouche couleur.

### Résultats (observations de l'outil, cartouches synthétiques)

| | mono | couleur |
|---|---:|---:|
| Écritures sonores concordantes | 4887 sur 8 ports | 9656 sur 18 ports |
| Écart de niveau, au pire | 3,2 % | 2,0 % |
| Spectre, au pire : haut-parleur / gauche / droite | 0,982 / 0,949 / 1,000 | 0,783 / 0,997 / 0,998 |
| Instructions interprétées, fidèle puis portage | 30 737 puis 21 | 31 928 puis 21 |

| `bench_platforms.py` | portage d'origine | portage au cycle | portage actuel | fidèle |
|---|---:|---:|---:|---:|
| instructions hôte par instruction invitée | 75,78 | 47,32 | 26,44 | 47,30 |

Vérifié aussi : `ws_recomp_proof` avec 100 répétitions, `test_ws_e2e.py`, `test_ws_random.py` (le portage y joue des
cartouches qui s'arrêtent, avec une attente non reconnue et des `REP`), CTest `ws_scout`, `ws_bridge`, `ws_regs_parity`,
`cov_loop_ws`, `bench` `ws` et `ws_port`.

### Défauts trouvés en route

- `WS_GEN_SPEND()` versait encore les cycles à chaque sortie de région : le temps passait deux fois et environ 7 IRQ de
  timer par trame se perdaient. Trouvé avec `desync audible` (retard progressif des écritures), puis `--trace-lines`.
- Haut-parleur couleur à 0,783 : la voix 2 y est écrite par le DMA sonore tous les 128 cycles et par l'IRQ du timer ; la
  valeur entendue dépend du cycle de l'IRQ dans la ligne. Confirmé par un essai temporaire sans l'écriture de l'IRQ
  (0,901). La fixture n'est pas modifiée. **Ce n'est pas jugé à l'oreille** : à écouter si un jeu fait de même.

### Non fait, non vérifié

Aucun jeu réel, aucune écoute humaine. Un son échantillonné cadencé par une boucle de délai, sans timer, serait faux en
portage. Les trames en retard du jeu d'origine disparaissent. Les `LODS`/`CMPS`/`SCAS` répétés sont traduits eux aussi (m0boy `1ac28be8`, `wonderswan_random` passe ; le mode fidèle les laisse à l'interpréteur).

### Prochaine action

Étape 2 (socle 16 bits), comme ci-dessus. Pour le portage : écouter un jeu réel hors dépôt et comparer avec `audible`
une capture fidèle et une capture portage.


## Portage WonderSwan sur deux jeux réels — 30 décembre 2026

Deux jeux hors dépôt, 600 trames sans entrée, portage contre interpréteur, `desync audible` (fenêtres de 4 trames,
niveau 10 %, spectre 0,90, à partir de la trame 5). Image finale identique sur les deux.

- La couverture compte plus que le traducteur : avec celle d'une exploration courte, le second jeu interprétait
  2 088 689 instructions en portage ; avec celle enregistrée par l'hôte interprété (`M0_COVERAGE`), 22 057.
- Jeu 1 : 1 513 écritures sonores concordantes à 2 trames près ; les seules hors tolérance sont les initialisations du
  démarrage, faites 3 trames plus tôt par le portage (boot instantané).
- Jeu 2 : 2 814 écritures concordantes à 1 trame près, mais deux canaux hors tolérance (spectre minimal 0,826 à la
  trame 129, écart de niveau 10,5 % à la trame 501). Cause non isolée ; **pas écouté par un humain**.

## Étape 2, premier lot — 29 décembre 2026

`tests/test_ws_random.py` (m0boy) produit maintenant des préfixes de segment sur opérandes mémoire, des `REP STOS/MOVS`
jusqu’à 1 500 tours coupés par l’interruption VBlank (dont source `CS:`) et des `CALL FAR` par des segments alias du
segment de code (appel proche sous ce `CS`, retour `RETF`). Huit cartouches, couverture complète et amincie, portage :
état et RAM égaux à l’interpréteur. Ajouté ensuite : changement de banque de la fenêtre `$2000` entre deux appels à la même adresse (le test échoue si
ce code ne s’exécute pas). Ajoutés ensuite : routine écrite en IRAM dont seul l’immédiat change entre deux appels, et dépassement d’`IP` en
fin de segment (chute de `$FFFF` à `$0000` entre deux instructions, et instruction à cheval) ; natif et portage égaux
à l’interpréteur sur trois cartouches. **Restent pour l’étape 2** : comparaison longueur/flot/destination entre analyse
et traduction, factorisation et profil NEC ; les mêmes cas côté DOS.

## Étape 2, DOS : code modifié — 29 décembre 2026

Défaut trouvé par `test_dos_random.py` (immédiat réécrit par le programme avant son exécution) : la garde d’octets ne
couvrait que les entrées par l’aiguilleur, l’enchaînement interne gardait l’ancienne constante (graine 2, pas 19).
Corrigé : chaque suite droite vérifie ses octets (entrée du `switch`, cible de saut interne, instruction qui suit une
écriture ou une interruption logicielle), par comparaisons de mots sur la RAM plate. Six graines égales à
l’interpréteur, `cov_loop_dos` et le bout en bout DOS verts. Coût : `bench_dos` passe de 19,29 à 25,46 instructions
hôte. L’écart a été localisé par recherche du premier pas différent : `desync` n’a pas de capture DOS (à ajouter).

## Étape 2, analyse contre traduction — 30 décembre 2026

`v30mz_decoders` compare longueur et destination directe des deux décodeurs WS ; un défaut de l’analyse corrigé
(voir le journal WS). Restent acceptées d’un seul côté des formes à préfixes multiples et, côté analyse, des
encodages non définis (`8C`/`8E` segment ≥ 4, `8F`, `C6`/`C7`, `C0`/`C1`/`D0`–`D3` avec `reg` non défini) que la
traduction laisse à l’interpréteur. Restent pour l’étape 2 : factorisation et profil NEC.

La même comparaison couvre le Z80, le 6502 et le SM83 (`isa_decoders`, 2 000 000 de suites en SM83) : aucun écart de longueur ni de destination
sur les instructions documentées (2 000 000 et 1 000 000 de suites) ; les opcodes 6502 non documentés sont laissés à
l’interpréteur par la traduction.


## Étape 2, factorisation — 30 décembre 2026

Le classement du flot (`x86::flow`, `cpu/x86/decoder.cpp`) sert aux deux traducteurs. Les différences NEC sont déjà
isolées : le décodeur sans `flat` ne lit ni `0F` ni les préfixes 386, et chaque système garde son émetteur, ses accès
mémoire, ses interruptions et son horloge. Tests `dos_e2e`, `dos_random`, `ws_e2e`, `ws_random` (dont l’assertion sur la
routine en RAM, fausse pour la graine 4, est corrigée). **Étape 2 close.** Constat pour la suite : DOS laisse `LOOP`
(`E0`–`E3`) à l’interpréteur.

`LOOP`, `LOOPE`, `LOOPNE` et `JCXZ` sont traduits en DOS (30 décembre), couverts par `dos_random`.

## Capture DOS pour desync — 30 décembre 2026

La machine DOS déclare les domaines `cpu` et `ram`, en mode réel comme en mode LE (qui ne capturait rien).
`dos_native_host --capture FICHIER.dsy [--capture-from PAS]` écrit un enregistrement par instruction, avant son
exécution. `dos_native_chain` compare deux captures avec `deepeel desync` ; `core_dos` vérifie les deux domaines.
Côté traduit, l’hôte généré écrit un flux DRP1 (`--capture FICHIER [--capture-every N]`), importé par
`desync ingest --aligned`. Le test `dos_desync` compare les deux à chaque instruction puis toutes les 16
(programme LE synthétique, graine 3) : identiques. Mode LE seulement, puisque `m0recomp` ne traduit pas
encore le mode réel.

## Fenêtre commune pour l’hôte DOS de m0boy — 30 décembre 2026

`dos_host --video` passe par `pc_frontend` : échelle, filtres, plein écran, capture F12, pause, cadence, titre de
vitesse et audio communs. Le clavier et la souris vont au programme par le nouveau crochet `event_sink` ; la fenêtre
garde F8, F11, F12, Pause et la fermeture. `M0BOY_RECORD` et `M0BOY_REPLAY` enregistrent et rejouent clavier et souris,
un enregistrement par trame. Vérifié sans écran sur la fixture LE rendue bouclante : trames enregistrées puis rejouées.
Non essayé avec un vrai clavier ni un vrai jeu. Restent : pas d’états sauvegardés en DOS, et l’hôte des projets générés
(`dos_gen_host.c`) n’a pas de fenêtre.


## Étape 5, LE reconnu avant MZ — 30 décembre 2026

Un programme LE porte un stub MZ : la campagne et `dos_native_host` retenaient le stub. L’image LE est maintenant
validée d’abord (`dp_dos_is_le`), la campagne lance `dos explore-hle` et les deux annoncent le mode. L’oracle reste
sélectionnable : `deepeel dos explore` et `dos_native_host --real`. Vérifié sur la fixture LE (campagne d’une seconde :
116 octets observés, hôte publié en « flat LE ») ; `core_dos` et `dos_native_chain` passent. Restent pour l’étape 5 :
publier un natif recompilé plutôt que l’hôte interprété, et les fonctions DOS chaudes en portage.

## Étape 5, fenêtre des projets DOS générés — 30 décembre 2026

La fenêtre DOS de m0boy est un module (`targets/dos/host/dos_window.c`) partagé par `dos_host` et l’hôte des projets
générés, qui accepte désormais `--video` quand SDL2 est présent : mêmes échelle, filtres, plein écran, pause, capture,
son, enregistrement et rejeu que partout.

## Étape 5, publication du natif LE — 30 décembre 2026

`deepeel programme.exe` publie maintenant pour un programme LE l’hôte **traduit** (`<nom>_host`, programme embarqué,
`run.sh` qui ouvre la fenêtre commune), construit par `m0recomp_build` avec la couverture de la campagne. Le mode réel,
et un LE dont la construction échoue (annoncé), gardent l’hôte interprété `dos_native_host`. Côté m0boy : la cible `pc`
devient `desktop` pour le générateur DOS, le projet CMake est pris dans `project/host`, et `CMake` est requis pour ce
système. `dos_native_chain` exige la recompilation et compare deux captures avec `desync` ; `dos_native_chain` et
`core_dos` passent. Restent pour l’étape 5 : les fonctions DOS chaudes en portage (et la traduction du mode réel).

## États DOS dans la fenêtre commune — 30 décembre 2026

F5 et F7 sauvent et rechargent le processeur, les services DOS, la RAM et les touches en file ; F6 choisit le slot
(fichiers `<programme>.state[N]`). Ces trois touches ne sont plus transmises au programme. Vaut pour `dos_host` et les
hôtes générés. Test `dos_window_state` ; `core_dos` non relancé (aucun changement dans memscan).

## Étape 4, DOS réel traduit par `m0recomp` — 30 décembre 2026

`m0recomp` accepte maintenant les programmes MZ (sans en-tête LE) et COM. Chargeur commun au générateur et à l'hôte
généré (`targets/dos/runtime/dos_mz.h`, disposition de deepeel : PSP au segment `0x1000`, image à `0x10100`, donc un
offset de couverture désigne la même adresse des deux côtés). Traduction 16 bits du même émetteur que le LE : décodage
sans préfixes 386, `IP` relatif à `CS`, pile sur `SP`, aiguilleur sur `CS.base + IP` ; une région n'est prise que si
elle tient entière dans `CS`. Services ajoutés pour le mode réel : `INT 20h`, `INT 21h` `00`/`19`/`25`/`35`/`48`/`49`/
`4A`/`4C`, en plus des appels de fichiers partagés. La mémoire libérée (`49h`) n'est pas réutilisée.

Test m0boy `dos_real` (programmes synthétiques COM et MZ avec relogement, pile séparée, appels, `LOOP`, `REP MOVSW`,
immédiat réécrit) : couverture relevée par l'interpréteur, puis natif égal à `--interp` (état, image, RAM) à neuf
budgets de pas ; 52 et 54 instructions traduites, 2 têtes restent interprétées.

**Limites** : aucun jeu réel essayé ; deepeel publie toujours l'hôte interprété `dos_native_host` pour le mode réel,
dont les services DOS sont plus nombreux (FCB, DTA, attributs, répertoire) que ceux de l'hôte traduit. **Prochaine
action** : reprendre ces services dans le runtime DOS de m0boy, puis publier l'hôte traduit en mode réel avec une
comparaison `desync`.

## Publication du natif en mode réel — 31 décembre 2026

La « Prochaine action » de l'étape 4 est faite : les services DOS sont repris dans le runtime de m0boy
(`4f5994eb`) et `deepeel programme.com|.exe` publie l'hôte **traduit** en mode réel comme en LE ; l'hôte interprété
`dos_native_host` ne sert plus qu'en cas d'échec de construction, annoncé. `dos_native_chain` couvre un COM
synthétique (3 instructions traduites depuis la couverture de la campagne) et compare natif et `--interp` avec
`desync`. Le test était resté sur l'ancien format de sortie (`stopped=1`, captures DRP1 non ingérées) : corrigé.
Aucun jeu réel essayé. Restent : les fonctions DOS chaudes en portage (étape 5) et l'étape 3 (port WS).

Banc `dos_com` (31 décembre) : COM réel traduit 29,46 instructions hôte par instruction d’origine, `--interp` 322,77
(boucle synthétique de 6 instructions, couverture `deepeel dos explore`). L’ancien chiffre, 228,15, était l’hôte
interprété de deepeel.

## Timer DOS (1er janvier 2027)

Runtime m0boy `targets/dos/`, programmes réels (MZ/COM) des hôtes `dos_host` et natif généré.

- IRQ0 à la cadence du canal 0 du PIT (18,2 Hz par défaut, reprogrammable par `$43` puis `$40`), comptée en
  instructions invitées sur l'horloge d'une trame VGA. Une nouvelle valeur prend effet à la période suivante.
- `INT 8` et `INT 1Ch` de l'IVT pointent au démarrage sur un stub en `F000:1C00` : le `INT 8` par défaut appelle
  `INT 1Ch` et envoie l'EOI. Un programme peut chaîner vers l'ancien vecteur. Tant qu'aucun des deux n'est détourné,
  aucune interruption n'est livrée.
- Les tranches natives s'arrêtent au tic : natif et `--interp` prennent l'interruption à la même instruction.
- `DosServices` a de nouveaux champs : les états DOS antérieurs ne se rechargent pas.

Test : `dos_real` (programme qui détourne `INT 1Ch` par `INT 21h` et `INT 8` dans l'IVT en chaînant, PIT reprogrammé ;
résumé et RAM égaux entre natif et `--interp` à cinq longueurs), 364 s, réussi.

## Code en RAM des programmes DOS (1er janvier 2027)

L'hôte généré écrit avec `M0_RAMCODE=<fichier>` les têtes interprétées dont les octets ne sont pas ceux du fichier
(code décompressé, copié ou réécrit), avec leurs 15 octets. `m0recomp` accepte ce fichier par `--coverage`, à côté de
la couverture ordinaire, et traduit ce code ; chaque entrée de région compare les octets en RAM, une autre version
retourne à l'interpréteur. La première version relevée d'une adresse l'emporte.

`dos_real` : COM dont la charge utile est chiffrée dans le fichier et déchiffrée 64 Kio plus haut ; 8 têtes
relevées, natif et `--interp` égaux (résumé et RAM) à cinq longueurs, 3 têtes restantes au plus après traduction.
Test réussi en 420 s.

À la publication (`deepeel programme.com`), le pilote de build de m0boy exécute l'hôte une fois (20 000 000 pas), puis
génère une seconde fois si un relevé est écrit. Sur le COM d'essai : 14 instructions traduites au premier passage, 22
au second, code de sortie 0. Au passage, la publication ne se termine plus en erreur pour une console que `deepeel dasm`
ne connaît pas : le listing est alors omis.

## IRQ du timer dans l'exploration MZ/COM (1er janvier 2027)

`dos explore` pose les mêmes gestionnaires par défaut `INT 08h` / `INT 1Ch` que le runtime (F000:1C00). Quand un
programme remplace l'un des deux et laisse les interruptions ouvertes, le noyau fait une fourche avec IRQ0 prise, comme
pour les autres sources d'interruption ; le chemin naturel ne reçoit aucun tick et ne change pas. `core_dos` : un COM
qui détourne `INT 1Ch` et attend un tick, dont le gestionnaire n'est couvert que par cette fourche.

## Étape 1bis, DOS : natif en campagne — 2 janvier 2027

Le profil DOS pose `.native_system = "dos"` et `.scout = DP_SCOUT_EARLY` : la campagne construit le programme
traduit et le fait jouer comme éclaireur. La machine DOS de l’explorateur n’a ni trames ni manette, elle ne garde
donc **aucun instantané** : l’éclaireur repart de la mise sous tension, avec d’autres touches à chaque passage
(1 800 trames, une trame valant une trame VGA en instructions). Les codes clavier envoyés sont Espace, Ctrl, Y,
Entrée et les flèches ; le programme doit avoir détourné `INT 9` (ou lire le clavier par les services). Les têtes
interprétées reviennent en couverture v1, fusionnée dans `<programme>.partial.cov` par la construction suivante.

Test `dos_scout` (`tests/dos_scout.py`, COM synthétique) : 11 têtes retirées de la couverture sont rapportées ; après
reconstruction seule la tête de l’`IRET` (que le traducteur DOS laisse à l’interpréteur) revient. Non mesuré :
l’apport sur un vrai programme.

```sh
ctest --test-dir build -j1 --output-on-failure -R '^dos_scout$'
```

## Étape 2, cas DOS manquants — 2 janvier 2027

`test_dos_real.py` (m0boy) ajoute les deux cas de l’étape 2 que `dos_real_random` (préfixes, alias CS:IP, `REP`,
`LOOP`, code réécrit) n’avait pas : un `REP MOVSW` coupé par IRQ0 (le gestionnaire relève un `CX` non nul au milieu
du transfert) et une exécution qui dépasse la fin d’un segment de 64 Kio, entre deux instructions puis au milieu
d’une. Natif égal à `--interp` (résumé et RAM) à onze budgets de pas ; aucun défaut trouvé.

## Étape 3, attentes `HLT` du portage — 2 janvier 2027

`test_ws_e2e.py` (m0boy) exerce désormais le réveil de `HLT` par le VBlank et le timer VBlank, le DMA général (couleur)
et la reprise d’un état sauvé en pleine attente, sur les deux modèles WS. Image et nombre d’IRQ du timer identiques au
natif fidèle ; un réveil d’écart au plus, constant de 5 à 160 trames (l’amorçage du portage ne compte aucun cycle).
Aucun défaut du portage trouvé. Le coût hôte à travail égal reste celui de `--ws-port` publié dans la doc WS de m0boy
(26,44 instructions hôte par instruction invitée contre 47,30 en fidèle, banc sans attentes).
**Fonctions C plus larges** (même jour) : sur un vrai jeu, les replis interprétés sont négligeables (environ
6 instructions par trame) ; le coût venait des `CALL` proches coupés entre deux régions. Les régions sont désormais
formées d’après les appels et les boucles : 26 % d’entrées de région en moins, 1,5 % d’instructions hôte en moins
(la vidéo fait 60 % du temps de ce jeu), natif fidèle égal à l’interpréteur sur les 78 461 trames du film. Chiffres :
doc WS de m0boy, « Formation des régions ». **Limite :** le film de référence ne se rejoue pas en port, qui ne compte
pas les cycles : les trames en retard disparaissent et les entrées données par trame se décalent. Le rejeu en port
demanderait des entrées calées sur les lectures de la manette, ce qui n’est pas fait.

## EMS, XMS et timer LE — 2 janvier 2027

m0boy sert l’EMS et le XMS des programmes en mode réel (`dos_memext.c`, réserve de 2 Mio) et livre IRQ0 aux
programmes LE. La machine DOS de deepeel les utilise : réserve sauvée avec l’instance et comptée dans l’empreinte
(seulement si l’image porte un appel EMS ou XMS), provenance ROM conservée à travers les copies ; IRQ0 livrée entre
deux instructions.

`tests/dos_desync.py` compare par `deepeel desync` deepeel et le programme traduit : LE aléatoire, COM EMS/XMS et LE
à timer, identiques à toutes les cadences. Deux écarts trouvés et corrigés en l’écrivant : l’hôte traduit capturait un
programme réel avec les registres 32 bits (incomparables), et le PSP de deepeel avait le retour chariot de la ligne de
commande vide en `82h` au lieu de `81h`.

## Essai d’un programme compacté — 2 janvier 2027

COM et EXE écrits pour l’essai puis compactés par UPX 5.2.0, hors dépôt. Traduit égal à interprété jusqu’à la fin, et
`deepeel desync` identique contre deepeel jusqu’au premier tick (1 009 798 instructions, décompression comprise).
Trouvés et corrigés : pas de sortie console (`INT 21h` `02h`, `09h`, `40h`) dans les deux machines ; deepeel sans
`INT 10h` en mode réel ; deepeel sans EMS/XMS pour un programme compacté (une signature UPX, LZEXE, PKLITE ou EXEPACK
réserve désormais la mémoire étendue ; un compacteur inconnu qui l’appellerait ne l’aurait pas) ; `dos_native_host`
comptait un `REP` entier pour un pas, il compte maintenant chaque itération comme l’hôte traduit.

Limite de comparaison : la machine réelle de deepeel ne prend IRQ0 que dans les fourches d’exploration (choix du
1er janvier), jamais sur son chemin naturel. Un programme MZ/COM qui attend des ticks ne se compare donc que jusqu’au
premier.


## Film WonderSwan de référence — 2 janvier 2027, synchrone

Publication TASVideos 3199M (Rockman & Forte, jeu 1776), émulateur selon l’API : BizHawk 1.11.6, 78 461 trames.
ROM hors dépôt (md5 `523004d48e9d606e1557c2c57af6790b`). La référence est le cœur Cygne de la version exacte,
construit par `desync cygne-reference`.

```sh
deepeel desync run --platform ws --rom ROM --movie FILM.bk2 --frames 78461 --screen-every 20 --out SORTIE
```

RAM de travail identique sur les 78 461 trames (mode fidèle, runtime m0boy 683575c7, profil « BizHawk 1. »). Images : 3 923
comparées, aucune à 5 % de pixels différents ou plus (moyenne 0,046 %, maximum 3,43 %).
Causes trouvées et corrigées : [journal WS](ws/JOURNAL.fr.md). Le verdict `OK` trompeur est remplacé par des verdicts
génériques ([journal commun](../JOURNAL.fr.md)). Le portage ne compte pas les cycles : le rejeu de ce film en mode
rapide reste à traiter à part.
