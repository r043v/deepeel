# Synchronisation Saturn

## Clockwork Knight (USA, 3S), film 4236M

Le crash après la scène de Betsy a été corrigé dans m0boy. La
synchronisation du film reste en cours. Le film ezgames69v3 est
publié avec BizHawk 2.4.2 (50 667 trames, fiche TASVideos). Le
cœur original rejoué sous Wine sert désormais de référence pour
le parcours. Les essais antérieurs sont décrits dans
[SATURN.fr.md](SATURN.fr.md#clockwork-knight).

Plan de travail : reproduire le symptôme en capture DSY3, distinguer un
arrêt de l’hôte d’un blocage du jeu, puis remonter au premier écart causal.
Vérifier ensuite le passage au niveau avec le même film et conserver les
repères de comparaison dans ce journal.

## Reproduction du crash initial

- Le rejeu HLE saute 460 trames BIOS. Les captures locales sont dans
  `output/ck-sync/`. La référence de travail est
  `~/ck-align/saturnus-shift-4400.dsy` (Saturnus, masques décalés de
  240 trames). Les numéros de trame des deux captures ont des origines
  différentes.
- À vitesse CD normale, le rejeu headless s'arrête à la trame physique
  2770. À vitesse ×4, `terminal.dsy3` conserve l'état d'arrêt dans
  l'échantillon 1697. L'instruction `MOV.L @(4,R5),R6` à
  `$0600ECFA`, en slot de délai, lit l'adresse non alignée
  `$F9FB5853`. La pile d'exception contient `$0600ECF8` et le
  vecteur 9 mène au gestionnaire qui exécute `SLEEP` à `$060032EE`.
- À vitesse ×4, le domaine DSY3 `lram` (offset `$FA528`) passe de
  `$002F57E4` (échantillon 37) à `$F9FB584F` (321). La référence
  Saturnus initialise le même emplacement à `$002F57E4` à
  l'échantillon 752 et le conserve jusqu'à la fin de la capture.
  `DEEPEEL_SAT_WATCHW=002fa528:4` attribue les deux écritures au SH-2
  maître, PC `$06031EE4`, aux trames physiques 36 et 320. Les entrées
  voisines sont aussi réécrites. À vitesse normale, la même table
  contient d'autres valeurs invalides au moment de l'arrêt.
- Pour rejouer la sonde, définir `DEEPEEL_TASDB=$PWD/build/tasdb`,
  `DEEPEEL_SAT_CD_SPEED=4` et `DEEPEEL_SAT_WATCHW=002fa528:4`, puis
  lancer `build-lto/deepeel saturn explore CUE --tas BK2 --dsy-run
  output/ck-sync/watch.dsy3 --dsy-frames 2000 --dsy-no-image`.
  La vitesse ×4 sert à raccourcir l'essai. Le passage en jeu devra
  être vérifié à vitesse normale.
## Cause et correction

La deuxième copie par `$06031EBC` lit le port CD `$25818000` et
écrit 1876 octets à partir de `$002FA000`. La signature des octets
adjacents au pointeur permet de retrouver le secteur sur le disque :
FAD `$3CBC` (cinématique) au lieu de `$22FB` (table). Les deux
signatures commencent à l'offset brut `$52C` de leur secteur.

Le journal `cdlog` montre le triplet de commandes `48 11 48`
à l'arrêt de la cinématique. La pause (`11FF FFFF`) ne supprimait
que le temporisateur de fin. La livraison des secteurs de l'ancien
`Play Disc` restait programmée et repeuplait le sélecteur après son
vidage. Saturnus arrête cette livraison et demande un nouveau
`Play Disc` sur `$22D7`, dont le dernier secteur est `$22FB`.

Le correctif se trouve dans `m0boy/targets/saturn/runtime/saturn_cd.c`.
La commande Seek/Pause annule la lecture précédente et conserve les
secteurs déjà tamponnés jusqu'à leur suppression par le jeu.
Le test `saturn_cd` enchaîne la pause et le vidage du sélecteur. Il
contrôle le tampon après plusieurs périodes secteur, l'absence de
signal de fin de lecture et le FAD de la lecture suivante.

À vitesse normale, `desync timeline` à l'échantillon 673 montre
`E6 DA E5 09` avant correction et `00 2F 57 E4` après à l'offset
LRAM `$FA528`. Le nouveau rejeu réécrit la table correcte à la trame
physique 680. Dans la capture vidéo, le niveau « Betsy's Room »
est visible à l'échantillon 2800 et le personnage continue à avancer
jusqu'à 3500. Les images extraites de cette fenêtre sont réunies dans
`output/ck-sync/clockwork-normal.png`. La planche
`output/ck-sync/clockwork-avant.png` montre le fondu de la scène de
Betsy puis le noir jusqu'à l'arrêt du rejeu initial. Une seconde
capture sans vidéo avec le correctif final atteint 3000 trames.
Les sept premières commandes Play Disc après la cinématique ont les
mêmes arguments que chez Saturnus (journal
`output/ck-sync/play-disc-apres.txt`). Le rejeu complet de 50 667
trames reste à comparer pour mesurer la synchronisation à long terme.

```sh
deepeel desync timeline output/ck-sync/no-image.dsy3 /tmp/ck-fixed-1.dsy3 \
  --domain lram --range lram:0xfa528:0xfa52c --frame 673
deepeel desync image /tmp/ck-fixed-1.dsy3 2700-3500:100 '/tmp/ck-f1-%u.ppm'
```

Repères pour une prochaine session. Utiliser le journal CD pour
apparier les transitions plutôt qu'un décalage fixe lorsque les
lectures s'étalent sur des durées différentes. La capture DSY3
terminale permet de lire la pile du SH‑2 après un arrêt. Pour une
analyse au voisinage du VBlank, choisir `DEEPEEL_SAT_CAPTURE_LINE=254`
sur le rejeu m0boy. Cette option produit le même état DSY3 en chemin
rapide et avec la sonde de PC sur les dix premières trames vérifiées.
Les 16 tests Saturn de `build-lto` passent.

## Reprise après le passage en jeu

Un rejeu HLE à vitesse CD normale, sans image, atteint l'échantillon
6000. Capture locale dans `/dev/shm/ck-sync-6000.dsy3`, journal dans
`output/ck-sync/normal-6000.log`. Un premier essai sous `/tmp` a été
interrompu par le quota d'écriture. La référence Saturnus s'arrête à
4400 et limite la comparaison de cette session.

```sh
deepeel desync log /dev/shm/ck-sync-6000.dsy3 ~/ck-align/saturnus-shift-4400.dsy \
  --from-a 1643 --from-b 2344 --skip-op 00 --skip-op 50 --skip-op 51 \
  --ignore-word 4 --ignore-word 5 --ignore-word 6 --ignore-word 7 \
  --prefix --frame-alignment
```

Les 3779 commandes retenues ont les mêmes arguments et le même ordre de
l'échantillon m0boy 1643 / Saturnus 2344 jusqu'à 2748 / 3481. Sur les
1523 premières, le changement de cadence le plus marqué se situe entre
la pause et le vidage du sélecteur (1770 / 2472, écart de 702 trames)
et la sélection suivante, `4401` (2551 / 3284, écart de 733 trames),
qui précède la lecture du FAD `$064F`. Le FAD suivant `$072A` est
demandé à 2649 / 3382. Les réponses et les sondages de statut sont
exclus de cette comparaison. Pour localiser les 31 trames d'écart,
comparer VBlank, fin de dessin et lectures de manette dans la fenêtre
entre les deux commandes, en prenant la pause comme origine locale.
La suite du film reste à comparer avec une référence plus longue.

### Localisation des 31 trames

La nouvelle capture est conservée sur le disque Windows dans
`/run/media/m/Windows/ck-sync/normal-2750.dsy3` (171 Mio, sans image,
vitesse CD normale). Elle s'arrête après la dernière commande utile
pour cette comparaison. `cd-comparison.txt`, `normal.frames` et
`reference.frames` dans le même dossier conservent le résultat de
`desync log` et les relevés DSY de PC, PR et interruptions.

| Repère DSY | m0boy | Saturnus |
| --- | ---: | ---: |
| Pause et vidage du sélecteur | 1770 | 2472 |
| Premier échantillon de la décompression avec PR `$00203382` | 1771 | 2472 |
| Passage au bloc suivant, PR `$00203398` | 1781 | 2497 |
| Activation de l'affichage, TVMD de `$0001` à `$8001` | 1792 | 2524 |
| Retour de la temporisation d'affichage, PR `$0601ED88` | 2545 | 3277 |
| Sélection CD `4401` | 2551 | 3284 |

De la pause à l'activation de l'affichage, il s'écoule 22 trames chez
m0boy et 52 chez Saturnus. Les deux captures ont ensuite 753 trames
entre l'activation et le retour de la temporisation. Elles comptent
chacune 753 interruptions sonores `$4B` pendant cette période, entre
les deux bornes (activation incluse, retour exclu).

Le SH-2 passe les trames supplémentaires dans le décompresseur
`$0601119C–$0601126C`. Les données compressées sont lues en LWRAM et
la copie de références arrière (`$06011226–$06011236`) relit puis
écrit des octets dans la VRAM du VDP2 via la fenêtre non cachée
`$25E00000`. Lors de la réactivation de TVMD, les 158 720 octets du
domaine `vram` entre les offsets `$00000` et `$26C00` exclu sont
identiques. Le reste du domaine présente des écarts. La décompression
explique où le délai apparaît. Le coût exact des accès LWRAM et
VDP2 reste à isoler. À vérifier en priorité, les lectures et
écritures VRAM du SH-2 au niveau du bus B, puis le débit de cette
boucle avant de rejouer le film complet.

## Débit CD en jeu libre

`DEEPEEL_SAT_DRIVE_FAST=1` active le mode de diagnostic déjà présent
dans m0boy. La recherche d'une lecture Play Disc est supprimée, les
secteurs arrivent en rafale jusqu'à remplir le tampon de 200 secteurs
et la pause de fin de lecture est immédiate. Les horloges du jeu et
les autres temporisateurs CD restent actifs. `DEEPEEL_SAT_CD_SPEED`
règle seulement le cadenceur des secteurs, de 1 à 16, avec la
recherche conservée.

Sur 240 trames de démarrage HLE sans film ni entrée, la lecture de
37 secteurs à `$22D7` prend 22 trames physiques en mode normal et
se termine dans sa trame de lancement en mode rapide (53 contre 12).
La lecture de 237 secteurs à `$394C` prend 103 trames en mode normal
et 5 en rapide, avec 200 secteurs encore dans le tampon à la fin de
la livraison rapide. Le jeu doit donc toujours consommer des secteurs
pour libérer des places. Sa boucle d'attente matérielle peut sortir
plus tôt, tandis qu'une attente sur le VBlank ou une cadence de
cinématique peut continuer à imposer son propre délai. Cet essai
s'arrête au début de la cinématique. Le mode rapide reste un réglage
de diagnostic hors synchronisation TAS.

## Latence des lectures CD autour de Betsy

Relevé réalisé à partir des deux captures existantes, à partir de m0boy 1643
et Saturnus 2344. `desync log --saturn-cd` affiche le FAD et le LBA demandés,
le compte de secteurs, les demandes au tampon et le bit de réponse DTREQ.

| FAD initial | Secteurs | Play Disc m0boy / Saturnus | Premier transfert après Play | Dernier transfert après Play m0boy / Saturnus |
| --- | ---: | --- | --- | --- |
| `$0025C9` | 302 | 1643 / 2344 | +7 / +7 | +127 / +128 |
| `$00064F` | 219 | 2551 / 3284 | +9 / +9 | +96 / +96 |
| `$00072A` | 230 | 2649 / 3382 | +7 / +7 | +99 / +99 |

Les 751 commandes `Get Sector Data` acceptées demandent chacune un secteur
à l’offset 0 du sélecteur 0. Le FAD courant renvoyé par le lecteur suit la
même suite dans les deux captures. Une fois chaque `Play Disc` aligné,
495 transferts tombent dans la même trame relative et 256 une trame plus
tard dans Saturnus. Entre le premier et le dernier transfert, la cadence
observée est d’environ 2,5 secteurs par trame. La cadence CD observée
n’explique donc pas les 30 trames prises par la décompression.

Les deux journaux omettent les sondages `$51` dans ces captures. Le
premier DTREQ indique que le secteur est disponible au plus tard dans
cette trame, et le FAD de la réponse est la position courante du lecteur.
Le prochain relevé CD, si une divergence le justifie, peut activer
`DEEPEEL_SAT_CDLOG_SECTOR_COUNT=1` des deux côtés pour observer le tampon
aux sondages du jeu, en surveillant les pertes du journal. Un horodatage
exact du remplissage du tampon demanderait un événement émis au moment
de l’insertion. Relevé décodé sur le disque Windows dans
`/run/media/m/Windows/ck-sync/cd-timing.txt`.

```sh
w=/run/media/m/Windows/ck-sync
deepeel desync log "$w/normal-2750.dsy3" "$HOME/ck-align/saturnus-shift-4400.dsy" \
  --saturn-cd --from-a 1643 --from-b 2344 \
  --only-op 10 --only-op 11 --only-op 61 --list 757 > "$w/cd-timing.txt"
```

## Cycles de la boucle SH-2 de décompression

Deux sondes d’écriture sur la plage VRAM physique `$05E23000–$05E2307F`
ont capturé les mêmes 128 valeurs aux mêmes adresses (m0boy 1779,
Saturnus 2494 en trames du pilote à partir de zéro). Le rejeu suit le
film 4236M résolu par TASVideos avec vitesse CD normale et garde le
décalage de 240 masques de la référence. Les sondes
`DEEPEEL_SAT_WATCHW=05e23000:80` et
`BIZHAWK_SAT_WATCH_WRITE=05e23000:80` consignent respectivement
l’horloge maître de m0boy et l’horloge de bus dans la trame Saturnus.
Les dumps DSY ont été dirigés vers `/dev/null`.

Le PC rapporté pour l’écriture en slot de délai `$06011236` est
`$06011234` chez m0boy et `$06011228` ou `$0601123A` côté Saturnus,
selon l’issue du branchement. Le littéral `$0601124E` est rapporté
comme `$06011252` en PC de pipeline Saturnus. Après normalisation,
`desync trace-cmp` aligne 128 écritures (120 copies et 8 littéraux).
`--cycle-deltas` signale l’écart dès `$05E23000→$05E23001`,
**9 cycles m0boy contre 52 Saturnus**. Sur les 73 passages entre
deux octets du même token de copie, Saturnus donne 52 cycles si la
seconde branche est prise (27 cas) et 51 si elle termine le token
(46 cas). m0boy donne 9 dans les deux cas. Entre la première et la
dernière écriture de cette fenêtre, les horloges avancent de
3 646 et 9 794 cycles.

La sonde isolée m0boy a rejoué les octets du programme autour de
`$06011226`. Les sept instructions `$06011226–$06011232` coûtent
une unité chacune, lecture HWRAM du curseur, écriture HWRAM du
curseur et lecture VRAM `MOV.B @R0+,R1` comprises. La paire
`BT/S` et `MOV.B R1,@R2` coûte deux unités, branche prise ou non.
Les deux relevés m0boy utilisent l’interpréteur (`SATURN_NATIVE_HEADER`
vide).

Dans le code de l’oracle Saturnus, `SCU_FromSH2_BusRW_DB` découpe
même la lecture d’un octet en deux lectures B-bus de 16 bits.
`BBusRW_DB` avance l’horloge de 20 cycles pour chacune, soit 40
cycles de bus pour la lecture `$06011230`. L’écriture de l’octet
`$06011236` avance l’horloge de bus de deux cycles et réserve trois
cycles de plus avant le prochain accès B-bus. Le modèle tient aussi
compte du pipeline, du cache et du SDRAM côté HWRAM. Le relevé
entre écritures mesure l’itération entière. Les coûts CPU séparés
côté Saturnus restent à instrumenter pour distinguer ce qui se
recouvre dans le pipeline. Les valeurs sont celles des émulateurs.

Les traces et la normalisation sont sur le disque Windows dans
`/run/media/m/Windows/ck-sync/` (`cycle-{m0boy,saturnus}.log`,
`cycle-align.py`, `cycle-intervals.txt` et `cycle-*.trace`). La
comparaison horodatée se reproduit ainsi.

```sh
w=/run/media/m/Windows/ck-sync
deepeel desync trace-cmp "$w/cycle-m0boy.trace" "$w/cycle-saturnus.trace" \
  --names m0boy,Saturnus --cycle-deltas
```

### Timing des accès VRAM et comparaison des modèles

- Sega, [SCU Final Specs, précaution 32](https://antime.kapsi.fi/sega/files/ST-210-110194.pdf#page=13). Une lecture SH-2 de 8 ou 16 bits sur le bus A ou B déclenche une transaction externe de 32 bits. Une écriture conserve sa largeur. Sega indique que les lectures d’octets consécutifs prennent donc plus de temps que les écritures.
- Sega, [manuel VDP1, p. 19](https://antime.kapsi.fi/sega/files/ST-013-R3-061694.pdf) et [manuel VDP2, § 3.3, p. 35](https://antime.kapsi.fi/sega/files/ST-058-R2-060194.pdf). Pour VDP1, les accès passent par un arbitrage qui peut entraîner plus de dix cycles d’attente. Pour VDP2, en période d’affichage, la VRAM accorde les accès CPU selon le créneau de la banque et une lecture suspend le CPU jusqu’à sa disponibilité. Ces documents établissent la dissymétrie et les attentes variables. Ils ne donnent pas une latence CPU fixe valable pour la boucle de Clockwork Knight.
- Saturnus, `scu.inc::BBusRW_DB` et `SCU_FromSH2_BusRW_DB`. Les deux phases de lecture de 16 bits coûtent 14 cycles chacune sur VDP1 et 20 chacune sur VDP2. Une écriture CPU avance le bus de 2 cycles et réserve 9 cycles supplémentaires côté VDP1, 3 côté VDP2, avant le prochain accès B-bus. La réservation et la progression CPU se recouvrent.
- [Ymir, `Saturn::ConfigureAccessCycles`, révision 0159aa2](https://github.com/StrikerX3/Ymir/blob/0159aa2/libs/ymir-core/src/ymir/sys/saturn.cpp). La table active modélise 22/2 cycles lecture/écriture en VRAM VDP1 et 20/2 en VDP2. La table commentée qui passe `misctest` affiche 45/45 et 40/40. Le code justifie la table active par les approximations de son cache, de son tampon d'écriture et du contrôleur de bus SH-2. Le pilote headless local a démarré Clockwork Knight et journalisé 2800 trames sans entrées. Ce parcours n'a pas atteint la séquence CD post-Betsy du film et ne donne aucun relevé de cycles comparable sur cette scène.
- Yabause, source locale BizHawk 1.11.4, `sh2int.c::SH2movbl/SH2movbs`, `memory.c::MappedMemoryReadByte`, `vdp2.c::Vdp2RamReadByte`. Les instructions facturent un cycle et l'accès VRAM appelle directement la mémoire, sans latence supplémentaire. Ce modèle est proche de m0boy sur cet accès. Le hook Yabause de desync journalise les accès et leur trame, sans horloge par accès. La comparaison Yabause ici est une lecture du code.

Le premier bloc, PR `$00203382`, se décompresse en VDP2. En
inspectant les registres de la DSY3, les blocs suivants (PR
`$00203398`, `$002033A0`, `$002033A8`, `$002033B0`) utilisent
la VRAM **VDP1**. Le bloc `$00203398` a par exemple ses pointeurs
de lecture et d’écriture vers `$25C1AF60` au début du bloc côté
m0boy, et vers `$25C1B8E2` et `$25C1BC3B` pendant la première
trame du bloc côté Saturnus. Le coût de la copie VDP2 ne peut donc
pas expliquer à lui seul la durée jusqu'à TVMD.

L'essai de compatibilité VDP2 ajoute 40 cycles sur les lectures CPU
de VRAM et 2 sur les écritures. Sur les 128 écritures VDP2 alignées,
les 73 itérations consécutives du même token passent toutes de 9 à
51 cycles. Les mêmes intervalles chez Saturnus coûtent 51 ou 52
cycles. Sur la fenêtre complète, l'essai passe de 3646 à 8660 cycles,
contre 9794. La réactivation TVMD passe de 1792 à 1805, et les
158720 octets du bloc VDP2 concordent encore au moment de la
réactivation. La VRAM hors de ce bloc comporte aussi d'autres
données, qui diffèrent dans la capture.

Les tables de latences des émulateurs servent à la compatibilité du
film. Le modèle matériel de m0boy devra reproduire les phases et
l'arbitrage du bus. Aucun coefficient fixe issu de ces essais ne
constitue une mesure sur console. Pour la reprise, utiliser les fichiers
`saturnus-waits.*`, `trial.regs`, `ref.regs` et `ymir-clockwork-idle.log`
sous `/run/media/m/Windows/ck-sync/`. Les quatre manuels Sega y sont
également conservés en PDF et en texte.

### État vérifié avant reprise

Le coût de `BT/S` et `BF/S` pris est corrigé directement dans
m0boy. La branche consomme deux états au lieu d'un, auxquels
s'ajoute l'instruction exécutée dans le slot. Le test `saturn_native`
vérifie 3 cycles pris, 2 cycles sans branchement, avec le même
résultat pour le slot natif et interprété.
[Manuel Hitachi SH‑1/SH‑2, tableau 5.7](https://bitsavers.trailing-edge.com/components/hitachi/superH/1995_SH1_SH2_Programming_Manual_3rd_Edition.pdf#page=40)

La compatibilité de relecture est une **option de construction valuée**,
désactivée par défaut : `-DDP_SAT_COMPAT=none|saturnus|ymir|yabause`
(`DP_SATURNUS_TAS_COMPAT=ON` reste accepté comme alias de `saturnus`).
Le défaut `none` garde les timings matériels du core SH-2 (table
instruction par instruction de `docs/cpu/SH2.md`). Chaque valeur sélectionne
les coûts par opération de l'émulateur qui a enregistré le film ; `saturnus`
applique en plus `cmake/m0boy-saturnus-tas-compat.patch` sur une copie du
runtime dans le répertoire de build. Les incréments Saturnus sont 28/6 cycles
en lecture/écriture VRAM VDP1 et 40/2 en VDP2, pour les accès CPU. Les six
cycles VDP1 en écriture approchent le coût combiné observé dans le rejeu,
dont une partie dépend du tampon d'écriture dans Saturnus.

| Variante | Pause | TVMD | Durée |
| --- | ---: | ---: | ---: |
| m0boy initial | 1770 | 1792 | 22 |
| Essai VDP2 seul | 1770 | 1805 | 35 |
| Essai VDP1 et VDP2, avant correction du branchement | 1770 | 1821 | 51 |
| Correction SH‑2 et patch Saturnus | 1770 | 1822 | **52** |
| Saturnus | 2472 | 2524 | **52** |

Avec la dernière variante, la scène reste affichée pendant les
mêmes 753 trames entre TVMD et PR `$0601ED88`. Les 158720 octets du
bloc VDP2 concordent. Les 625 transactions CD consécutives comparables
jusqu'à la fin de la capture (m0boy 2640) présentent un décalage
de 702 à 703 trames, contre 701 à 702 avant cette scène. La sonde
VDP1 aligne 128 écritures par PC, adresse et valeur. Le modèle
compatibilité dépense 6315 cycles sur cette fenêtre, contre 6600
chez Saturnus. La concordance à la trame près sur cette scène
laisse des écarts entre instructions et un décalage absolu hérité
du démarrage.

La capture finale `saturnus-final.dsy3` et les relevés
`saturnus-final.{frames,log,trace}` et `saturnus-final-after.cd`
sont dans `/run/media/m/Windows/ck-sync/`. Les mesures du dernier
rejeu s'arrêtent à la trame 2640. À la reprise, utiliser les premiers
écarts CD et les entrées TAS avant Betsy pour réduire l'écart de
phase restant, et mesurer les attentes B-bus sur une console pour
le modèle matériel.

## Reprise après le signalement d’un nouveau gel

Le rejeu 4236M en HLE, à vitesse CD normale, avec le correctif SH‑2
et le patch Saturnus, atteint 12 000 trames avec un code de sortie
nul. Le journal et la capture sans images sont
`post-betsy-12000.{log,dsy3}` sur le disque Windows. Le premier
diagnostic s'arrêtait avant la fin des chargements du niveau. Le
nouveau rejeu compare 3779 commandes CD successives à l'ancienne
référence Saturnus, jusqu'aux trames 2779 et 3481 respectivement.

Le SH‑2 maître exécute la logique du niveau avant la trame 4549.
De 4549 à 6983, les échantillons tombent sur la boucle
`$0600302A–$0600302E`, qui attend que le mot à `$06036204`
devienne non nul. VBlank et les interruptions continuent. Ce mot
vaut 1 à 4548, 0 à 4600, puis 1 à 6984. La reprise du code du
niveau à 6984 coïncide exactement avec la seconde impulsion Start,
après celle de 4549. Avec les 460 trames sautées par le HLE, ces
deux impulsions sont aux trames 5009 et 7444 du BK2. Le rejeu
fait donc apparaître une pause réversible, distincte de l'exception
d'adresse du premier diagnostic. Il reste à déterminer pourquoi
le film envoie Start à ce moment dans le rejeu de publication.

### Start sur l'écran « Betsy's Room »

Le déclencheur signalé est un appui manuel sur Start sur la scène.
Pour l'isoler, `betsy-start1850.pad` reprend les entrées de démarrage,
puis envoie Start seul aux trames de capture 1850–1853 et relâche
la manette. Les deux essais utilisent ce même fichier via
`saturn explore --dsy-window --dsy-pad`, sans lancer le BK2 complet.

- L'ancien `build/deepeel` rend dans une fenêtre Vulkan et s'arrête
  à la trame physique 2770 (échantillon DSY3 2767). Le gestionnaire
  termine sur `SLEEP` à `$060032EE`, le PC empilé vaut `$0600ECF8`
  et le pointeur LWRAM `$002FA528` vaut `$E6DAE509`. Ce sont les
  signatures de l'ancienne corruption CD. Le processus retourne 1
  après avoir écrit sa capture terminale `betsy-window1850.dsy3`.
- Le binaire de contrôle `deepeel-betsy-current`, relié au runtime CD
  corrigé et au SH‑2 actuel, atteint la trame de capture 3150 avec
  code de sortie nul en fenêtre Vulkan. L'option de timing TAS est
  désactivée. Le pointeur est `$002F57E4`. L'image
  `betsy-current-window.png` montre le chevalier, les objets et le
  HUD. À ce point, la DSY3 contient 22 506 mots non nuls dans
  `vdp1display` et 22 511 dans `vdp1draw`.

Le binaire CMake complet `build-betsy/deepeel` sur le disque Windows
répète le même parcours en Vulkan jusqu'à 3150. L'image finale
`betsy-cmake-window.png` est identique à celle du binaire de contrôle.
Le pointeur et les comptages VDP1 concordent dans
`betsy-cmake-window.dsy3`. Les tests `saturn_cd` et `saturn_native`
passent dans ce build.

Dans `betsy-old-vs-current.cd`, la première divergence de commandes
dans la fenêtre ouverte à 666 est à 673/674. Juste avant, la lecture
`61` trouve la tête du lecteur à `$3ED0` du côté qui crashe et à
`$22EA` avec le correctif. La première lecture comparée suivante
atteint `$22EB` côté corrigé. Les commandes de chargement ultérieures
peuvent rester identiques malgré la corruption plus tôt dans le film.

Les nouveaux domaines facultatifs suivent les rôles affichage et
dessin, ce qui permet de distinguer un tampon vide d'un problème de
composition VDP2. Les artefacts de reproduction restent sous
`/run/media/m/Windows/ck-sync/`.

## Comparaison du parcours 4236M après Betsy

La base TASVideos associe la piste 1 au jeu 2052, version 2165, et
le film 4236M à BizHawk 2.4.2. Le BK2 reste intact. Le rejeu local
Saturnus utilise toujours le cœur récent, le BIOS US 1.00a et un
délai fixe de 240 trames sur les deux manettes. Les numéros DSY
rapportés au film valent donc Saturnus moins 240 et HLE plus 460.

La nouvelle capture Saturnus reproduit la pause à sa trame 5249,
soit la trame 5009 du film. Le mot à `$06036204` passe à zéro au
même numéro de trame du film dans les deux noyaux. Dans Saturnus,
l'image situe la pause devant la plateforme suspendue et le bloc K,
dans Betsy's Room. Le BK2 envoie 1 480 trames d'entrées non neutres
entre les deux pressions Start. La pause des deux rejeux locaux
ne suffit donc pas à valider le parcours du film de publication.

La comparaison `desync log` retrouve le même préfixe de 3 779
commandes CD filtrées, jusqu'à la trame 2779 HLE et 3481 Saturnus.
Le décalage entre les deux varie de 701 à 703 trames autour des
chargements. En jeu, un alignement des listes VDP1 sur les numéros
du film (+700 entre captures) retrouve notamment 80 blocs de
commandes identiques sur 200 entre les trames HLE 3300 et 3499
sur la fenêtre VRAM `$20–$FF`. Une liste différente à la même
trame peut être en cours de construction par le SH‑2. Les listes
et les images servent à chercher deux états de jeu durablement
distincts avant de remonter aux entrées et à leur échantillonnage.

La [vidéo de publication](https://tasvideos.org/4236M) montre
le premier niveau terminé vers 75 secondes. Les rejeux à vitesse
normale restent dans la première salle à ce repère. Le premier
écart qui change la route est l'appui Start de la trame BK2 728.
L'octet de manette `OREG2` (`$20100025`) vaut `$F7` aux trames
DSY 268 HLE et 968 Saturnus. Le bit Start actif bas a donc été
présenté par le SMPC. Le jeu ne suspend la lecture de la cinématique
qu'à l'appui suivant, à la trame BK2 1053, dans les deux rejeux.
La vidéo publiée montre une extinction de la première cinématique
vers 14,4 secondes, après le carton de l'encodage.

| Événement CD | HLE normal | Saturnus récent | HLE ×2 | HLE ×4 |
| --- | ---: | ---: | ---: | ---: |
| Play Disc, FAD `$3A3D` | 185 | 883 | 127 | 97 |
| Pause Disc de la cinématique | 593 | 1293 | 268 | 268 |
| Play Disc, FAD `$064F` du premier niveau | 2582 | 3284 | 1615 | 1615 |
| Premier Play Disc après la fin du niveau | absent jusqu'à 12000 | absent jusqu'à 8740 | 4239 | 4239 |

Les deux accélérations conservent les recherches CD et rejouent
les entrées originales, sans décalage d'entrée ajouté. L'avance
prise avant le premier appui Start permet de quitter la cinématique
à la trame du film 728. En ×4, le rejeu atteint le deuxième niveau
et reste en jeu à la trame HLE 5200. Les images du premier niveau
suivent le parcours publié avec des différences visuelles. Les
relevés `film4236-play*.txt`, les captures DSY3 et les planches
`film4236-*-startup.png` et `film4236-cd4-route.png` sont conservés
sur le disque Windows. Les multiplicateurs mesurent la sensibilité
du film aux temps de livraison. Les durées de lecture des secteurs
du tag 2.4.2 sont calculées sur 150 secteurs/s dans la piste de
données. La différence de timing exacte reste à isoler avec ce
cœur et le BIOS US 1.00 du film.

Le rejeu ×2 terminé sur 9 000 trames suit aussi le premier niveau.
Les essais ×2 et ×4 ont la même suite de 46 commandes Play Disc et
Seek/Pause jusqu'au chargement de 1‑2. Les données de cette salle
terminent leur chargement à 4783 en ×2 et 4734 en ×4. Dans l'essai ×2,
le joueur revient au début de la deuxième salle avant la trame du
film 7444, où Start le laisse en pause. La vidéo publiée passe
par la sortie secrète de 1‑2 puis avance jusqu'au boss. Le réglage
×2 résout donc le premier écart de route et laisse une divergence
dans 1‑2. La planche est `film4236-cd2-route.png`. L'essai long ×2
`film4236-native-cd2-full.dsy3` a été interrompu sur demande avec
une capture partielle. Utiliser la capture terminée
`film4236-native-cd2-9000.dsy3` pour reprendre.

La distribution BizHawk 2.4.2 est extraite sous
`/run/media/m/Windows/ck-sync/BizHawk-2.4.2/`. Comparer d'abord la
sortie de la cinématique à 728 et l'entrée de 1‑2 avec ce cœur.
Le BIOS US 1.00 SHA‑1 `faa8ea183a6d7bbe5d4e03bb1332519800d3fbc3`
n'a pas été retrouvé localement. Un essai avec le BIOS US 1.00a
disponible peut isoler les différences entre révisions de Saturnus.

## Référence BizHawk 2.4.2 sous Wine

Le fichier `ss.wbx.gz` de la distribution 2.4.2 tourne sous
Wine avec .NET 8. Le lanceur de diagnostic `sat242.cs` lit les
deux manettes et les commandes de console directement dans
`Input Log.txt`, à partir de la première trame et avec les réglages
Saturnus par défaut de cette version. L'API TASVideos confirme le
choix de la version. L'essai emploie le BIOS US 1.00a disponible.
Le noyau natif est celui de la distribution. Le lanceur réutilise
`BizHawk.BizInvoke` du tag 2.4.2 recompilé avec
`AssemblyBuilder.DefineDynamicAssembly` et un `callvirt` pour
le callback d'interface. Mono natif s'arrête sur le constructeur
Unix de Waterbox, Wine Mono sur le proxy `SetFirmwareCallbacks`.
Les sources de l'adaptation .NET, la DLL d'origine et le lanceur
sont sous `/run/media/m/Windows/ck-sync/`. Ce préfixe Wine
doit présenter Windows 10 à l'hôte `dotnet.exe` du répertoire
`dotnet-win`. Le réglage temporaire utilisé pour cet essai a
été retiré après l'arrêt des captures.

Le rejeu 2.4.2 sans décalage se termine à la borne choisie de
8 500 trames. La cinématique s'arrête au Start de 728, puis le
rejeu traverse 1‑1 et trouve la sortie secrète de 1‑2. Les Start
5009 et 7444 arrivent pendant les cinématiques de transition.
Les planches `film4236-242/opening.jpg` et
`film4236-242/route.jpg` montrent ces repères. La référence
récente avec le décalage de 240 trames ne convient plus pour
valider le parcours du film.

La seconde exécution instrumentée de 2.4.2 intercepte son
callback de lecture disque. `film4236-242-full/sectors-0.dsy3`
contient les LBA en ordre d'appel, trame du film par trame du film,
dans le domaine `cdread` (entiers 32 bits signés little-endian).
`show-sat242-sectors.py` produit `sector-runs.txt`. Le callback
sert aussi à lire le sous-code et peut demander plusieurs fois
le même LBA pendant une pause. Il ne date pas la remise du secteur
au SH-2. L'enregistrement de référence a été arrêté après 11 500
trames pour lancer les essais natifs en séquence.

| Premier accès au FAD | BizHawk 2.4.2, trame du film | HLE normal, trame du film | HLE, recherche 2.4.2 et 150 secteurs/s |
| --- | ---: | ---: | ---: |
| `$394C`, données de la première cinématique | 523 | commande à 519 | secteur à 503 |
| `$3A3D`, flux de la cinématique | 637 | commande à 645 | secteur à 615 |
| `$22D7`, retour au titre | 782 | commande à 1121 | secteur à 792 |
| `$2523`, transition vers Betsy | 1652 | commande à 2035 | commande à 2035 |

Le `cdb.cpp` de 2.4.2 modélise la recherche avec 256 000 unités
d'horloge, puis deux périodes de secteur et un terme de distance.
La fonction `seek_time` de m0boy utilisée ici part de treize
périodes et ajoute des termes de direction et de distance.
L'essai natif `film4236-native-oldseek-9000.dsy3` (interrompu
après l'entrée dans le niveau) remplace seulement ce calcul dans
un binaire de travail. Le lecteur garde le débit normal. Start
728 arrête la première cinématique. Le retour au titre et
l'appui 1053 divergent encore, puis Betsy commence au même
repère tardif qu'en HLE normal. Avancer toutes les entrées de 24
trames avec ce calcul remet le flux initial autour de 639 mais
fait de nouveau manquer Start 728
(`film4236-native-oldseek-shift24-1300.dsy3`).

En 1‑2, la référence commence à lire `$0810` à 5129 et `$08EB`
à 5217, puis atteint `$0A02` à 5334. Le ×2 HLE termine ces blocs
à la trame du film 5243. La fin de lecture arrive environ 90
trames plus tôt.

L'essai `film4236-native-oldseek-from4200-7700.dsy3` conserve le
début en ×2 et reprend les recherches 2.4.2 avec 150 secteurs/s à
la trame physique 4200, avant la transition 1‑1 → 1‑2. Le script
`film4236-cdread-ring.py` convertit les deux traces en journaux DSY3
pour `desync log --domain cdread --entry 4 --header 4 --prefix`.
Après suppression des rappels consécutifs du même LBA, les deux
lecteurs parcourent les 498 mêmes secteurs de 1‑2. Le premier
arrive aux trames du film 5128 HLE et 5129 2.4.2 et le dernier à
5332 HLE et 5333 2.4.2. L'appel 2.4.2 suivant à 5333 vise le
premier secteur hors transfert, `$0A02`.

La sortie secrète manque toujours dans l'essai mixte. Les images
de la trame du film 5800 montrent les deux joueurs devant le lit
et les soldats. À 6000, la référence avance au-delà du lit et
le natif reste sous celui-ci. La planche comparative est
`film4236-mixed/compare.jpg`. Le rapprochement des accès CD
permet de chercher l'écart de simulation ou de phase d'entrée
dans cette fenêtre. Le binaire de travail est produit par
`build-ck242-trial.py`. Le runtime m0boy partagé conserve son
timing.

Le balayage de phase `build-ck242-phase.py` restaure le même
état avant la dernière lecture de 1‑2. Il modifie la durée de
livraison des 279 secteurs à partir de `$08EB`, avec les entrées
originales. Les essais −2 et +2 trames se terminent sans aucune
demande du FAD `$2B7A`, que la référence lit à 7322 après la
sortie secrète. Le balayage a été arrêté après ces deux essais.
Reprendre par une capture des appels d'interrogation de manette
de Saturnus 2.4.2 autour des trames 5500–6000, et les lectures
SMPC côté natif. Tester le rejeu aligné sur la ligne 254
(`DEEPEEL_SAT_CAPTURE_LINE=254`) pour isoler l'effet de la
frontière d'application des entrées. Le journal de l'essai est
`film4236-stage2-phase.log`, sur le disque Windows.

### Entrées et apparition de l'écart en 1‑2

La capture `film4236-242-poll/frames-0.tsv` de BizHawk 2.4.2
compte un appel à `InputCallbacks` par trame du film de 5300 à
6100. Ce callback est déclenché quand le SMPC entame l'acquisition
des périphériques. Il précède les lectures d'OREG par le SH‑2.

Le rejeu mixte avec `DEEPEEL_SAT_CAPTURE_LINE=254` produit
`film4236-native-line254-7100.dsy3` et
`film4236-native-line254-polls.tsv`. Le crochet ciblé du binaire
de travail (`build-ck242-poll.py`) ne relève que les lectures
d'OREG2 et OREG3 avec l'identifiant de manette numérique en OREG1.
De 5412 à 6100, le SH‑2 lit les deux octets une fois par trame,
toujours à la ligne 224, depuis les PC `$06010B9A` (OREG2) et
`$06010B92` (OREG3). La ligne 254 ne change donc pas la trame du
film disponible à ces lectures.

`compare-ck242-poll.py` produit deux DSY3 alignés dans le domaine
`smpc_pad`. La référence contient le nombre de callbacks 2.4.2 et
les deux octets de manette calculés à partir du BK2. Le natif
contient le nombre de lectures d'OREG2 et les octets lus sur le
bus. `desync inspect --domain smpc_pad` trouve 689 trames
identiques de 5412 à 6100. Les appels du SMPC de référence pendant
le chargement et les lectures par le SH‑2 natif mesurent des
événements différents, surtout avant 5412.

Le journal CD de cet essai à la ligne 254 donne les mêmes 4039
livraisons (FAD et trame physique) que l'essai mixte précédent.
Aucune des deux captures ne rejoint la sortie secrète. Les images
rapprochées dans `film4236-mixed/dense/comparison.jpg` avancent le
premier écart visuel au fondu d'entrée de 1‑2. Les deux écrans
sont noirs à 5410. L'image native a déjà davantage éclairci à
5430–5470, et à 5500 les positions à l'écran diffèrent près des
cubes WALK. L'écart sous le lit est manifeste à 5850. La différence
de luminosité doit être recoupée avec un état du jeu ou les
registres de fondu, car les deux rendus ne produisent pas exactement
les mêmes couleurs à la fin du fondu.

Les essais de retard de la fin de livraison de 1‑2 à −5 et
+3 à +8 trames n'atteignent pas `$2B7A` dans le rejeu borné à
7000 trames natives. Les résultats sont dans
`film4236-stage2-phase-wide.log`. Le retard de +5 rapproche le
fondu de la référence à 5450, mais éloigne la trajectoire à 5850
(`film4236-mixed/phase5.jpg`). Il ne suffit donc pas à recaler
le jeu.

### Chronologie du jeu en 1‑1

Les captures mémoire de 2.4.2 normalisent l'ordre des octets par
mot de 16 bits pour comparer les adresses de bus. Les captures
DSY3 `native-score.dsy3` et `ref-score.dsy3`, dans
`film4236-mixed/`, exposent le score HWRAM `$06058CD4` (32 bits
big-endian) dans le domaine `score`. Desync le trouve identique
de 1000 à 3589. Les dix premiers gains tombent aux mêmes trames.
Le gain de 200 points passe de 1540 à 1740 à 3590 en natif et à
3591 dans 2.4.2. Le décompte de fin de niveau crédite le bonus
à 4527 des deux côtés et aboutit à 24 190 en natif et à 24 240
dans la référence. La planche `film4236-mixed/results-4500.jpg`
montre 3:29 et 3:30 au HUD. Le bonus partiel à `$0605C0FC`
vaut 10 450 et 10 500. Il rend compte des 50 points de différence.

Le chronomètre (secondes restantes à `$060587A0`, 16 bits
big-endian) est initialisé à 240 à 2182 en natif et à 2263
dans 2.4.2. Il passe à 239 à 2395 en natif et à 2478 dans la
référence, puis descend toutes les 60 trames environ. Le
décalage de 83 trames précède donc l'écart de score. La dernière
lecture du transfert de 1‑1 dans l'essai mixte est
`$080F` à 2181, alors que le callback 2.4.2 atteint le premier
secteur suivant `$0810` à 2263. Le débit ×2 conservé jusqu'à la
fin de 1‑1 est le premier paramètre à isoler. L'essai suivant
revient dès la trame physique 1600 au calcul de recherche 2.4.2
et à 150 secteurs/s (`film4236-native-cdnormal1600-7100.dsy3`).

Le retour à 150 secteurs/s dès 1600 termine le transfert de 1‑1
à 2261 (`$080F`). Le chronomètre est initialisé à 2262 et passe à
239 à 2475, contre 2263 et 2478 dans 2.4.2. Le bonus final est de
nouveau 24 240 à 4527. Le gain décalé à 3590 reste mesurable.
Les transferts de 1‑2 se terminent toujours à 5332 et le rejeu
n'atteint pas `$2B7A` sur les 7100 trames natives capturées.

Dans les commandes VDP1 de 1‑2, la première commande sprite
marquée `$FF40` fournit des coordonnées comparables de la tête
du personnage. De 5420 à 5444 ses coordonnées et son adresse
de texture coïncident à chaque trame avec la référence avancée
de quatre trames. Le premier appui directionnel de la séquence
est à 5453. Les commandes de sprite mettent ainsi en évidence
le décalage d'animation avant cet appui, indépendamment du fondu.
Les deux rejeux remontent ensuite à 24 740 points avant 5800.
À 5850, la coordonnée Y de la commande est −17 dans la
référence et +30 dans le natif. La référence engrange 500
points de plus avant 6000. Les relevés sont produits par
`compare-ck242-vdp1-player.py` sur les captures clairsemées
`film4236-242-state/state-0.dsy3` et
`film4236-mixed/native-normal1600-state.dsy3`.

La capture dense `film4236-242-jump/state-0.dsy3` et son
équivalent `film4236-mixed/native-jump.dsy3` resserrent la
divergence au niveau du lit. La commande de tête est identique
de 5750 à 5787, diffère de 5788 à 5793, redevient identique de
5794 à 5803, puis diffère jusqu'à la fin de la fenêtre à 5855.
`compare-ck242-jump.py` produit les domaines DSY3 `player`
correspondants. La divergence se retrouve dans les mots HWRAM
`$0605E1BE` et `$0605E1DC`, notamment à 5788 et 5804.
À 5804, Y vaut −4 dans la référence et −17 en natif. Le film
relâche A à 5796 et ne le réactive qu'à 5852. Les deux rejeux
reçoivent donc les mêmes entrées au moment où les coordonnées
divergent de nouveau.

À la reprise, tracer les PC et l'ordre des écritures de ces
deux mots avant 5788 et 5804, et comparer les mises à jour du
personnage et de ses contacts. Le décalage d'animation antérieur
à 5453 et le premier écart de saut sont deux repères mesurés.
Leur lien causal reste à établir. Le débit hybride est un
essai de synchronisation local. Aucun changement de timing CD
n'a été intégré au runtime.

## Test d’horloge audio de R-Type Leo v30

Le programme mesure deux périodes du timer A du SCSP. Il acquitte le bit 6
de MCIPD par MCIRE, puis mesure l’intervalle avec le compteur libre du SH-2
divisé par 128. Les captures DSY3 donnent la valeur calculée par le jeu
à l’adresse `$06082FB8`.

| Capture | Trame du résultat | Valeur calculée |
| --- | ---: | ---: |
| Ymir, BIOS US 1.00a | 831 | 44 145 Hz |
| m0boy, HLE US 1.00a avant correction | 163 | −26 245 Hz |
| m0boy, HLE US 1.00a après correction | 180 | 44 090 Hz |

L’écriture SH-2 dans MCIRE efface désormais les bits demandés dans MCIPD.
La lecture de FRC haut mémorise l’octet bas jusqu’à sa lecture, ce qui
évite de compter un faux tour de compteur lors d’une retenue entre les
deux accès. Le budget 68000/SCSP distingue les horloges maître NTSC des
modes 320 et 352 points. Avec ces corrections, le jeu passe le contrôle
en BIOS HLE. Les valeurs sont des mesures réalisées par le programme
dans les deux émulateurs.

## Chargement de G.BIN dans R-Type Leo v30

Le disque contient `G.BIN` (2 410 120 octets). Le programme le charge à
`$225A8000`, un alias SH-2 de `$025A8000` dans la cartouche RAM de 4 Mio,
puis vérifie sa signature `RTG2`. Sans cartouche, la zone renvoie `$FF`
et les écritures sont ignorées.

Avec `--cart-ram-4m` et le profil HLE US, la surveillance du bus enregistre
`$52544732` à la destination à la trame 713. À la trame 1 100, le jeu a
poursuivi jusqu’à `EFFECTS 98`. Une partie a ensuite été démarrée en mode
`play`. Des défauts graphiques restent à localiser à l’aide du numéro
de trame affiché dans le titre.


## R-Type Leo v30, attract contre Ymir 0.4.1

Captures DSY3 sans entrée, même CUE et cartouche DRAM 4 Mio. m0boy
démarre au HLE US. Ymir exécute le BIOS US 1.00a avec les réglages SMPC
préinitialisés et une horloge déterministe. Le décalage se mesure sur la
scène du jeu. L’entrée de l’attract correspond aux trames 2795 et 3524.
La capture compare la zone 320 × 224 et conserve les états vidéo et SH‑2.

- À l’entrée, 36 331 pixels sur 71 680 diffèrent de plus de 16 niveaux
  sur au moins un canal RGB. NBG2 lit d’abord ses noms de motifs dans la
  banque A0, dont les créneaux excluent cette lecture. Ymir masque cette
  couche. Autoriser artificiellement les accès de NBG2 dans les quatre
  banques fait réapparaître les tuiles parasites dans Ymir.
- À la trame 2821 (3550 côté Ymir), les registres VDP2 utiles au
  rendu hors compteurs de balayage, ainsi que la CRAM, coïncident.
  `SCRCTL=$0606` active les défilements par ligne horizontal et vertical
  de NBG0 et NBG1. En rejouant le même état VDP2 m0boy dans Ymir,
  neutraliser SCRCTL reproduit la disparition du pilier et de la
  partie inférieure du décor.
- Les deux rendus appliquent les tables de défilement par ligne et
  limitent les lectures de noms de motifs aux banques prévues par les
  créneaux configurés. Les captures synthétiques sans table de créneaux
  gardent leur accès par défaut. La temporisation complète des
  lectures de motifs et le défilement vertical par cellule restent à
  modéliser. Sur les états VDP2 des deux trames rejouées, logiciel et
  Vulkan produisent les mêmes pixels. Aucun pixel du décor corrigé
  ne diffère de plus de 16 niveaux par canal de la référence Ymir
  calculée depuis le même état.

## Clockwork Knight : rejeu avec le BIOS US 1.00a réel et en HLE (2026-12-08)

Film 4236M, même disque. Le HLE saute 460 trames de BIOS : le rejeu BIOS
réel s'arrête donc à N + 460 trames pour comparer la même trame de film.
Les images 320 × 224 enregistrées par `--dsy-ppm` sont identiques octet pour
octet aux trames de film 2000 et 5000 (236 559 octets chacune). Ce test
compare l'image seule, pas les domaines DSY3. Les mesures de vitesse
(10,2 ms d'émulation par trame sur les 3 000 premières trames) sont les
mêmes avec les deux BIOS. `deepeel saturn play` accepte désormais `--tas`
et suit la boucle de rejeu, puis rend le pad au clavier à la fin du film.

## CUE à un seul BIN accepté (2026-12-08)

`saturn_image.c` accepte désormais un CUE d'origine à un seul `FILE` (R-Type Leo v30 : 1 BIN, 11 pistes). Les pistes sont placées par
leur `INDEX 01` ; un `PREGAP` (absent du fichier) décale les pistes suivantes, un `POSTGAP` est ignoré. Seule la piste 1 fournit des
données. La TOC diffère du CUE reconstruit par pistes (piste 2 à +150 secteurs, comme sur un vrai disque), d'où une divergence de
capture dès la trame 163 entre les deux ; à utiliser pour toute comparaison Ymir/Yabause du jeu d'origine.

## R-Type Leo, attract : sync depuis le handoff BIOS contre Ymir (2026-12-08)

Méthode : BIOS US 1.00a réel des deux côtés, CUE d'origine, cartouche DRAM 4 Mo. m0boy : `saturn explore --bios-handoff BIOS`
(handoff trame 632, PC `06004000`). Ymir : `ymir-handoff` (variante de `ymir-attract` qui continue de capturer chaque trame après
`YMIR_HANDOFF_PC=6004000`, `YMIR_AFTER=1`), sources dans `ck-sync/r-type-leo/attract/`. Comparaison `deepeel desync mh.dsy3 yh.dsy3`.
Sans handoff, les deux boots BIOS divergent dès la trame 38 (WRAM) : la phase BIOS n'est pas cadencée pareil.

Relevés (aucun classé « fidélité matérielle m0boy » pour l'instant) :
- **Cadence CD** : même séquence de commandes dans `cdlog`, mais m0boy charge le premier bloc de LRAM à la trame 25 après handoff, Ymir à la 10.
  Cause : Ymir fixe le seek à 5 ticks (`kSeekTicks`, commentaire « TODO: calculate realistic seek time ») ; m0boy modélise la mécanique
  Saturnus. Écart de l'oracle, pas un défaut m0boy. Avec `DEEPEEL_SAT_DRIVE_FAST=1` m0boy devient plus lent encore (trame 32) : pas un remède.
- Non classés (état au handoff, Ymir vs m0boy) : RAM son `+30000..3FFFF` non nulle chez Ymir seulement ; VRAM VDP1 avec motifs `55`/`AA`
  chez Ymir seulement (test mémoire BIOS ?) ; WRAM `+024A` `20` contre `80` ; VRAM VDP2 `+0849..` `0D` contre `00` à la trame 2.
- Conséquence : tant que le seek de Ymir n'est pas réaliste, un lockstep trame à trame du jeu est impossible ; piste suivante = Yabause
  (seek plus proche du matériel) ou comparer les cartes mémoire sur des évènements (fin de chargement) plutôt qu'en numéro de trame.

Règle de placement : correctif de fidélité matérielle → m0boy ; le reste → patch de compatibilité séparé.

## Optimisation (R-Type Leo, 0,23×)

`store_bus_byte` ne met plus le `memory_hash` à jour si l'octet ne change pas (bit-identique, capture de 300 trames identique) : gain ≈ 2 %.
Profil : `step_inner` 11,7 %, `saturn_devices_tick` 9,2 %, `store_bus_byte`+`write_bus`+`bus_offset` ≈ 21 %, `swap_side` 4,5 %.
Piste suivante : chemin rapide MMIO/WRAM dans `write_bus` (`bus_offset` résolu par table de pages).

## R-Type Leo, démarrage BIOS : quatre oracles (2026-12-08)

Première trame où WRAM +0x240 est non nul (BIOS US 1.00a réel, CUE d'origine) :

| émulateur | trame |
|---|---|
| m0boy | 38 |
| Ymir | 39 |
| Yabause (libretro patché) | 39 |
| Saturnus (BizHawk Mednafen 1.32.1) | 43 |

- Les quatre ne sont pas alignés : m0boy est en avance d'une trame sur Ymir et Yabause, de cinq sur Saturnus. Observation de l'outil, pas une mesure de matériel.
- Trace des accès (`DP_SATURN_HWTRACE` / `YB_HWTRACE`) : le 2e INTBACK (COMREG $10) est écrit trame 37 chez m0boy, 38 chez Yabause (décalage de numérotation +1 déjà retiré) ; l'avance est donc réelle et se forme avant l'init WRAM.
- Autre écart net : après le démarrage, Yabause relit CR1 du bloc CD en boucle (une seule valeur, $2100) alors que m0boy voit varier le statut CD ; le débit CD diffère entre émulateurs.
- Saturnus : lancer avec `LD_LIBRARY_PATH=~/dev/BizHawk/Assets/dll` (sinon `dlopen` du waterbox échoue) et ne pas tuer le processus par un `head` en tube ; ~15 min pour 1500 trames.
- **Cause isolée** par `deepeel desync spins A.dsy3 B.dsy3` (nouveau : les phases où le PC maître reste dans une fenêtre de 64 octets
  pendant au moins N trames, appariées par adresse de code) : la boucle de délai du BIOS en `$1d3c` (`dt r3` / `bf`, r3 = 3 600 000)
  dure 32 trames (6-37) chez m0boy, 33 chez Ymir et Yabause (6-38). Aucune lecture/écriture de registre n'y a lieu : la trace d'accès
  (`desync hw`) n'avait donc rien à montrer, seule la durée change. L'avance « d'une trame » est entièrement cette boucle.
- **Verdict : m0boy a raison, aucun changement.** `DT` coûte 1 cycle et `BF` pris 3 (Renesas SH-1/SH-2 Software Manual § 6.1.6, repris dans
  `sega.saturn.memory.map/SH2.md`) : 4 cycles par tour, 14 400 000 cycles, trame = 263 x 1716 cycles, soit 31,9 trames, ce que fait m0boy
  (32 trames, 6-37). Le BIOS active le cache (CCR = $01 à `$200003a2`) : la boucle de 4 octets est servie par le cache d'instructions, sans
  accès bus. Ymir ne modélise pas ce cas par défaut (`emulateSH2Cache = false`) : chaque rechargement du pipeline après un `BF` pris relit la
  ROM BIOS (accès 2 cycles), d'où 33 trames. Activé (`ymir-cache`, variante de `ymir-attract`), le cache de Ymir ralentit encore le BIOS
  (nettoyage mémoire 8 trames au lieu de 5, boucle de délai finie après la trame 40) : l'écart est dans le coût d'accès de Ymir, pas dans m0boy.
  Vérifié dans le manuel matériel SH7604 (antime.kapsi.fi/sega/files/sh7604.pdf, copie locale `deepeel-data/sega-docs/`, tableau des instructions) : `DT Rn` = 1 cycle, `BF label` = 3/1 (pris/non pris). Le verdict ne change pas.
- HLE (`--bios-hle us-1.00a`) contre le BIOS réel (handoff) sur R-Type Leo : pas identique à l'entrée du jeu (VRAM/CRAM laissées par le
  BIOS réel absentes, registres SH-2 et pointeurs BIOS en WRAM +$250 différents) ; la première boucle d'attente du jeu (`$0605ddd6`) se termine à
  la même trame 180 des deux côtés, la suivante (`$0605acdc`) sort à la trame 188 en HLE contre 362 avec le BIOS réel (temps CD du BIOS réel).
  HLE n'est donc synchrone que jusqu'à la trame 180 ; ensuite la lecture CD du BIOS réel diverge.
- Les « spins » sans correspondance de `desync spins` sur la fin d'une capture sont la boucle d'attente de VBlank du jeu (PC identique à
  chaque fin de trame) ; Saturnus ne s'apparie pas, il rapporte le PC avec l'autre miroir de cache.

## Rejeu 2026-12-09 : build PGO contre Saturnus

Capture de 3000 trames avec le binaire PGO (`cmake/pgo.cmake`, 10,57 → 8,03 ms par trame,
DSY3 identique au binaire normal sur 1500 trames), comparée à la référence Saturnus :

```sh
deepeel desync cur3000.dsy3 ~/ck-align/saturnus-shift-4400.dsy \
  --offset-a 1643 --offset-b 2346 --domain wram --tolerance 400 --ranges
```

`--search 40` ramène l'alignement à B 2346. Les deux côtés restent à environ 180 octets d'écart
de WRAM (compteurs et timing de bus déjà décrits plus haut) pendant 69 trames comparées. L'écart
dépasse la tolérance à A 1713 / B 2416 : 415 octets, dont 360 octets contigus en
`$01D6F–$01F4B` de la WRAM-H, premier octet A=00 B=1E. C'est le prochain point à expliquer
(tampon ou table écrite par une boucle de copie dont le temps diffère). Observation de l'outil,
pas une mesure de matériel.

Suite du même rejeu. Les 360 octets de `$01D6F–$01F4B` contiennent des mots qui ressemblent à des adresses
`$060Exxxx` : c'est le contenu d'une pile ou d'une table de retours, donc une phase d'exécution différente
au moment de l'échantillon, pas une écriture de logique divergente. Masqué avec `--ignore wram:1d00-1fff`,
l'écart suivant est à A 1793 / B 2496 (1926 octets) : une série de blocs de 13 octets tous les `$40` à
partir de `$363DD` (A=`$20`, B=`$00`), soit des lignes de 64 octets d'un tampon texte ou tuiles rempli
par m0boy avant Saturnus. À expliquer : l'ordre de la boucle de remplissage par rapport à la trame.

Cause de l'écart A 1793 / B 2496 : `DEEPEEL_SAT_WATCHW=060363c0:80` attribue les écritures de `$060363C0…` à une boucle
d'effacement par `MOV.L` (PC `$06003784`, un mot toutes les 8 unités d'horloge), exécutée à la trame 1792 côté m0boy.
L'échantillon A 1793 tombe au milieu de cette boucle (les octets non encore effacés valent encore `$20`) ; côté
Saturnus l'échantillon B 2496 la trouve terminée. C'est donc un décalage de phase de la boucle par rapport à la
limite de trame, de l'ordre de la durée de la boucle, et pas une divergence de logique : les mêmes octets
finissent à `$00` des deux côtés. Même famille que le coût des accès bus déjà mesuré plus haut.

Même rejeu avec `--tolerance 3000 --search 20 --ignore wram:1d00-1fff` : la phase de la scène de la trame 1793
est absorbée et les deux captures restent appariées jusqu'à la trame comparée 1115 (A 2758). Là l'alignement saute
de B 2345 à B 2390 en trois étapes (+20, +10, +15 trames ; écart échantillonné 1089 → 100) : m0boy est 45 trames
logiques en retard sur Saturnus à cet endroit, c'est-à-dire la même zone que le chargement CD décrit plus haut
(trame physique 2770, crash initial). La suite reste appariée jusqu'à A 2851 / B 3596 (3004 octets). Le décalage
de 45 trames est le premier écart de rythme à expliquer (durée d'un transfert CD ou d'une décompression).

Relevé CD autour de ce saut (`desync log --saturn-cd --from-a 2300 --from-b 3050 --only-op 10 --only-op 11`) :
les commandes Play et Pause sont identiques des deux côtés, aux mêmes durées, avec un décalage constant de 732 trames
entre A et B.

| Commande | A | B | Décalage |
|---|---|---|---|
| Play FAD `$064F`, 219 secteurs | 2552 | 3284 | 732 |
| Pause | 2648 | 3380 | 732 |
| Play FAD `$072A`, 230 secteurs | 2650 | 3382 | 732 |
| Pause | 2749 | 3481 | 732 |

Le rythme du CD est donc synchrone à la trame près (96 puis 99 trames de lecture des deux côtés). L'écart de
44 secteurs d'un relevé précédent venait d'un point de départ `--from-b` mal choisi (3350 au lieu de 3332) ; ce n'est
pas un défaut de m0boy. Le saut d'alignement de 45 trames vu par `desync --search` a donc une autre cause que le CD
(rythme de calcul entre deux chargements, à chercher après A 2758).

Avec l'alignement fixé sur le chargement CD (`--offset-a 2552 --offset-b 3284`, décalage 732, mêmes masques
`--ignore wram:1d00-1fff --ignore wram:36000-37fff --tolerance 3000`), les deux captures restent dans la tolérance
jusqu'à A 2759 / B 3491, soit 10 trames après la dernière Pause (A 2749). L'écart est alors de 5229 octets, dont
environ 5000 en `$46960–$47E2x` de la WRAM-H avec A=`$01`, B=`$00` sur des runs réguliers (table de drapeaux ou de
collisions du niveau, que m0boy a déjà écrite au moment de l'échantillon et pas Saturnus). Premier écart causal à
expliquer : qui écrit cette table et à quelle trame logique (`DEEPEEL_SAT_WATCHW=06046960:80`), puis si la phase de
la boucle d'écriture ou une vraie divergence de données la sépare de Saturnus.

Écrivain de la table `$46960…` (`DEEPEEL_SAT_WATCHW=06046960:40`, 2800 trames) : à la trame 2757 le SH-2 écrit 64
octets depuis `$0601B13C` et `$0601B14A`, puis à la trame 2758 63 octets depuis `$06011234` plus un depuis `$0601124E`.
`$06011234` est la boucle de copie du décompresseur déjà identifiée plus haut (9 cycles chez m0boy contre 52 chez
Saturnus pour un passage entre deux octets d'un même token). Le premier écart hors tolérance après le chargement CD
est donc le même défaut de coût que celui de la boucle de décompression : Saturnus avance moins vite dans la table au
même instant, et les runs `$01`/`$00` sont la partie déjà décompressée côté m0boy. Une correction passe par le modèle
de coût de cette boucle (accès bus de la copie), pas par la logique du jeu.

## Coût du bus B (2026-12-09)

m0boy facturait 1 cycle un accès SH-2 au bus B ($05A00000–$05FDFFFF : SCSP, VDP1, VDP2, SCU), alors que Saturnus facture
2 × 20 cycles par lecture et 2 plus 3 par écriture. Essai optionnel (désactivé par défaut) dans m0boy :
`DEEPEEL_SAT_BBUS_READ=N` et `DEEPEEL_SAT_BBUS_WRITE=M` ajoutent N et M cycles à l'instruction qui accède à cette plage.

Mesure sur Clockwork Knight 4236M contre la référence Saturnus (`Play Disc FAD $064F`, trame A, comparée à B 3284) :

| Réglage | Trame A du Play | Écart au décalage initial (703) |
|---|---|---|
| sans coût | 2552 | 29 trames |
| lecture 36 / écriture 4 | 2584 | 3 trames |
| lecture 33 / écriture 4 | 2582 | 1 trame |
| lecture 39 / écriture 4 | 2586 | 5 trames |

Avec lecture 33 et écriture 4, `desync --offset-a 1643 --offset-b 2346 --domain wram --tolerance 400 --search 20
--ignore wram:1d00-1fff --ignore wram:36000-37fff` reste apparié jusqu'à A 2829 / B 3530 (1184 trames comparées)
avec un seul réalignement d'une trame, contre 69 trames comparées sans coût. À tolérance 3000 la capture de 3000 trames
va au bout sans desynchro. Le saut de 45 trames et l'écart de la table `$46960` disparaissent. C'est une observation de
l'outil face à Saturnus, pas une mesure de matériel. Le réglage reste en option tant que les autres captures
(Bomberman, Sonic Jam) n'ont pas été rejouées avec lui.

## Clockwork Knight, Ymir avec manette (2026-12-09)

`tools/ymir_hwtrace` rejoue maintenant une manette : `YMIR_PAD=FICHIER` (2 octets par trame, masque natif deepeel : 1 haut, 2 bas, 4 gauche,
8 droite, 0x10 A, 0x20 B, 0x40 C, 0x80 Start, 0x100 X, 0x200 Y, 0x400 Z, 0x800 L, 0x1000 R). Conversion d'un BK2 : `bk2pad.py` (colonnes BK2
`Up Down Left Right Start A B C X Y Z L R`). Capture de 1200 trames du film 4236M faite (BIOS US 1.00a, CUE d'origine) ; m0boy avec le même
BIOS et `--dsy-pad`. Premier `desync` : divergence dès la trame 1 (cdlog, VDP2) comme pour R-Type Leo : les deux boots BIOS ne sont pas
cadencés pareil ; la suite passe par le handoff BIOS et la comparaison sur évènements (seek CD fixe de Ymir). Non encore dépouillé.
Handoff Clockwork Knight (PC `06004000`) : m0boy à la trame 635, Ymir à la trame 1124 (BIOS US 1.00a, mêmes entrées). L'écart de 489 trames avant le
jeu est trop grand pour un lockstep ; la WRAM basse (zone BIOS, +0000..) diffère dès la première trame comparée. Cause du retard Ymir non isolée
(candidat : lecture CD plus lente côté Ymir ou test de disque BIOS différent). À traiter par `desync spins` sur la phase BIOS.
Correction (`desync spins`, captures complètes sans handoff) : le « handoff trame 1124 » d'Ymir n'est pas le premier passage du jeu. Ymir exécute déjà la
boucle d'attente du jeu `060346d2..060346e8` dès la trame 497, m0boy (handoff 635) y est à la trame ≈ 647 : m0boy est environ 150 trames en retard sur
Ymir au démarrage du jeu, pas en avance. Le PC `06004000` est atteint à nouveau plus tard par Ymir (rechargement) ; pour Clockwork Knight il faut
un handoff sur `060346d2` (boucle d'attente) plutôt que sur `06004000`. En capture complète avec `--bios` (sans handoff), m0boy reste figé de la
trame 76 à 1200 sur `060402e6` : le boot BIOS réel ne démarre pas le jeu dans ce mode (à examiner).
Essai de calage (handoff Ymir sur `060346d2` trame 483, m0boy handoff 635, `--offset-a` 10 à 14, WRAM basse ignorée) : aucune phase ne tient, WRAM
(~1200 octets) et `cdlog` divergent dès la première trame comparée. Le journal CD diffère (seek fixe d'Ymir) ; un calage trame à trame de ce jeu
exige de comparer sur évènements. `desync --search` plantait (libération de trames B non lues dans `drift_search`) : corrigé.
Boot BIOS réel de m0boy sur Clockwork Knight (sans handoff) : à la trame 100 le journal CD de m0boy est plein de commandes (91 octets différents sur
4112 contre un journal vide chez Ymir, déjà dans le jeu), le PC reste dans `060402e6` (zone chargée en `06040000`, pas le jeu). Le BIOS de m0boy tourne
donc encore dans sa séquence de lecture disque / lecteur CD au lieu de lancer le jeu. Piste : comparer la TOC du CUE reconstruit (pistes 2 et 3 audio,
INDEX 01 à `01689C` et `017628` chez Ymir) à celle que m0boy présente au BIOS ; le handoff HLE masque ce défaut.

**Cause du blocage `060402e6` trouvée (2026-12-09)** : sans `--tas`, m0boy démarre avec une SMPC neuve (STE = 0, horloge non réglée), donc le BIOS
réel affiche son écran de langue / horloge (`06040000`) et attend une touche : comportement d'une Saturn à pile vide, pas un défaut. Le premier
INTBACK le montre (OREG0 = `40` chez m0boy, `c0` chez Ymir dont `ymir_hwtrace` charge STE = 1). Avec `--tas FILM` l'horloge initiale du film règle STE
et le BIOS démarre le jeu (boucle `060346e8` à la trame 647). Les captures `--dsy-pad` sans `--tas` ne règlent pas l'horloge : utiliser `--tas`.
Reste l'écart de durée du BIOS : la phase `0601120e..0601125c` (logo) finit à la trame 507 chez m0boy contre 343 chez Ymir (≈ 160 trames).
Logo BIOS (m0boy, `--tas`, trames 100-200) : ≈ 1000 itérations par trame de boucles de division matérielle (`0603a8a4`, `0603a754`, registres DIVU
`FFFFFF00/04/10/14`) ; la trace d'accès d'Ymir (`region()` de `ymir_hwtrace`) n'inclut pas l'on-chip SH-2, donc pas de comparaison possible. Le DIVU de
m0boy est instantané (pas de latence de 39 cycles, `sh2.c` `divu_write`) : un écart de cadence du logo vient plutôt du nombre d'itérations (quotient
dépendant d'une horloge ou d'un compteur FRT) que de la latence. À faire : tracer l'on-chip côté Ymir et comparer les valeurs lues de FRT/DIVU.
`ymir_hwtrace` : `YMIR_COUNT_PC=HEX` imprime sur stderr, par trame, le nombre d'exécutions de ce PC (SH-2 maître). Boucle du logo `0603a8a4` : même
cadence des deux côtés (904 itérations par paire de trames) ; m0boy démarre l'animation à la trame 87 et la termine à 295 (208 trames), Ymir de 95 à 332
(237 trames). Le logo n'explique donc pas l'avance d'Ymir au démarrage du jeu (497 contre 647) : l'écart se forme après l'animation (phases
`06011214..0601125c`, lectures disque), à comparer avec le même compteur sur les PC de ces boucles.

**Premier calage utile, Clockwork Knight (2026-12-09)** : `ymir_hwtrace` avec `YMIR_AFTER=1 YMIR_HANDOFF_PC=60346d2` continue à capturer après le handoff
(Ymir trame 483). Comparaison `deepeel desync ckh_m0.dsy3 ckh3_ymir.dsy3 --offset-a 12 --domain wram --baseline --ignore wram:0x1d00-0x2000`
(m0boy handoff 635 sur `06004000`) : la WRAM reste identique pendant 5 trames (la pile BIOS `+1d00..+2000` exclue : 13 octets de pile différents).
Première divergence à la 6e trame comparée : un bloc de 251 octets à `+5ae02..+5af67` rempli côté m0boy, encore à zéro côté Ymir, donc donnée livrée
par le CD à un instant différent (seek fixe d'Ymir contre mécanique modélisée de m0boy). Le décalage de 12 trames est celui qui aligne le plus
longtemps (11 et 13 divergent plus tôt).
En excluant tour à tour chaque plage divergente (boucle d'exclusion automatique), les écarts suivants restent confinés à `+59a00..+5a700` (état de tâche du jeu : 2 à 15
octets par trame, trames 8-10) puis grandissent : la dérive vient de l'instant de livraison des secteurs, que seule une cadence CD commune des deux
côtés peut supprimer. Ce calage n'est donc pas une preuve de fidélité de m0boy ; il borne l'écart au temps de lecture disque.
