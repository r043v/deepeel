# NiGHTS into Dreams… — 3810M

TASVideos (base locale, jeu 2080, soumission 6115S) indique BizHawk 2.2.1,
69 997 trames. La piste 21 du disque USA RE correspond au SHA‑1
056a0ccff111b16c3c3ff92f2962b36367813d4c. Fichiers locaux sous
`output/nights/`. Le BK2 reste intact.

Premier watch sans entrées sur la piste 1 seule, écran noir signalé.
Le CUE original contient une piste 2 MODE2/2352 avec 225 secteurs
avant INDEX 01. Le film utilise le pad 3D en port 1 et le pad numérique en port 2.
Le tag BizHawk 2.2.1 transmet X, Y, Left Shoulder, Right Shoulder dans cet ordre
à waterbox/ss/input/3dpad.cpp. Conserver cette particularité dans le lecteur BK2.

## Reprise après comparaison de la WRAM basse

**Synchronisation non établie.** La référence locale 2.2.1 hors Waterbox
atteint 2 300 trames. Les dates ci-dessous commencent à 1, comme dans
DSY. Le BK2 reste inchangé. Le témoin modifie uniquement le flux de
manette extrait en supprimant Start à la trame 706.

| Événement | Référence avec film | Témoin sans Start à 706 | deepeel avec film |
| --- | ---: | ---: | ---: |
| Première lecture au FAD 0x0B16 | 644 | 644 | 630 |
| Lecture suivante | 679, 0x0253 | 679, 0x0253 | 1312, 0x12C7 |
| Première commande de lecture au FAD 0x4DDF | 706 | 706 | 1466 |
| BIN 225 à lram+00000 | absent de 705 à 753 | 709 | 1475 |
| BIN 227 à lram+DE000 | absent de 705 à 753 | 710 | 1476 |

Avec Start, le jeu envoie `1080 4DDF FF80 0113` à 708 puis une pause
à 710. Le rappel disque touche BIN 225 à 710, le lecteur relit le FAD
0x4DDF dès 711 et le jeu demande 0x1D8F à 752. Le rappel sert aussi
au sous-canal Q. Seule la recherche en mémoire confirme la présence
des 2 048 octets en fin de trame. Aucun passage du SH-2 maître au point
de contrôle Cinepak 060C7484 (PC interne 060C7488) sur les 2 300 trames.
Sans cet appui, les deux premiers passages surviennent à 714 et 717,
avec R13 égal à 002007D0 puis 00204364.

Depuis `output/nights`, les scripts locaux vérifient la publication via
tasdb avant chaque rejeu. Les sources instrumentées et captures restent
hors dépôt.

```sh
dp=../../build-nolto/deepeel
bash compile-xa.sh && bash runxa.sh 2300 && bash witness.sh 850
grep -E '^(cmd|data|decode)' xa-ref.log | head -15
grep '^decode' witness.log | head -2
"$dp" desync sectors xa-ref.dsy *02*.bin 705 753 --domain lram
"$dp" desync sectors witness.dsy *02*.bin 705 720 --domain lram
"$dp" desync sectors routed-long.dsy *02*.bin 1465 1481 --domain lram
"$dp" desync log routed-long.dsy routed-long.dsy --saturn-cd --only-op 10 --list 16
```

### Points de contrôle avant la lecture de 0x0253

Sur la référence locale, après vérification de 3810M par tasdb, le script
local `bash check.sh 680` produit `check.log`. Le relevé du SH-2 maître
avant instruction utilise le PC interne moins 4, masqué à 27 bits.
Les adresses de retour sont celles identifiées dans la voie HLE plus bas.

| Trame DSY | PC | R0 | SP |
| ---: | --- | --- | --- |
| 669 | 06004BDE | 25FE00A0 | 06001F5C |
| 669 | 060056E0 après SetDate | 00F0C6C0 | 06001F9C |
| 670 | 0600572C après Write | 00000000 | 06001F9C |
| 673 | 06004BDE | 25FE00A0 | 06001F5C |
| 673 | 060056E0 après SetDate | 00F0C6C0 | 06001F9C |

La référence passe donc aussi par 06004BDE. À la trame 650 de deepeel,
SP vaut 06001FBC, soit 0x60 de plus que lors des deux passages relevés.
Le PC seul ne permet pas de reconnaître le même appel. Prochaine étape,
relever les adresses de retour sur la pile et les deux retours BUP côté
deepeel avec BIOS, en commençant avant la trame 650.

Dans `routed-long.log`, le PC échantillonné
à 650, 706, 986 et 1298 reste dans 06004BDE–06004BE2 avant la relecture
de 0x12C7. Le motif de cette attente reste à établir.

## Reprise après routage XA

**Le rejeu atteint les 1 700 trames demandées. Synchronisation non établie.**
Le BIOS US 1.00a, le CUE complet et le BK2 sans décalage sont conservés.
La correction de m0boy (`62e66a2`) se trouve dans `../m0boy/targets/saturn/runtime/saturn.h`
et `saturn_cd.c`. Recompiler deepeel et ses tests ensemble car la taille de
`SaturnCd` change. Les champs sont reportés dans
`../sega.saturn.memory.map/cdblock.h` (`3e2ecb4`).

À f1465 (DSY 1466), NiGHTS configure le mode 0x41 sur deux filtres.
Le filtre 0 accepte le fichier XA 1 sur 315 secteurs depuis 0x4DDF.
Le filtre 1 accepte le fichier 2 sur 273 secteurs depuis 0x4DE1.
La commande `4603 0001 0000 0000` relie la sortie négative du premier
au second. Les partitions 0 et 1 partagent 200 blocs. Les commandes de
comptage, de calcul de taille, de consultation, de transfert et de
suppression utilisent maintenant la partition indiquée dans CR3.
Le test `saturn_cd` entrelace deux fichiers et vérifie aussi le rejet
hors plage et la suppression indépendante. Le transfert reste limité
à 2 048 octets par secteur.

Depuis `output/nights`, avec la base locale TASVideos à jour, les commandes
suivantes reproduisent la capture et le diagnostic.

```sh
export DEEPEEL_TASDB=$PWD/../../build/tasdb
dp=../../build-nolto/deepeel
"$dp" tasdb emu *cue 69997 --id 3810M | grep 'BizHawk 2.2.1 kind=publication id=3810' || exit 1
DEEPEEL_SAT_PC=1 SATURN_CD_TRACE2=1 "$dp" saturn explore *cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*bk2 \
  --dsy-run routed-long.dsy --dsy-frames 1700 --dsy-no-image 2>routed-long.log
"$dp" desync log routed-long.dsy routed-long.dsy --saturn-cd \
  --only-op 40 --only-op 42 --only-op 44 --only-op 46 --only-op 30 \
  --from-a 1465 --from-b 1465 --list 16
"$dp" desync routed-long.dsy xa.dsy --domain wram --from 1465 --show 1
"$dp" desync routed-long.dsy ref.dsy --domain wram --from 1700 --show 1
```

Les deux captures locales `firstxa-long.dsy` et `routed-long.dsy` sont
identiques octet pour octet sur les 1 700 trames.

Par rapport à l’ancienne capture `xa.dsy`, la WRAM haute diverge à
f1476 dans la fenêtre commençant à f1465. Le lecteur termine les 315
secteurs à f1600, FAD suivant 0x4F1A. À f1700, le PC vaut 060BF894 et
270 253 octets de WRAM haute diffèrent de `ref.dsy`. Prochaine vérification,
dater les premières lectures XA et les premiers décodages dans la référence
locale 2.2.1. La seule comparaison de la WRAM haute ne donne pas les dates
de livraison en WRAM basse. Ne pas en déduire un décalage du film.

## Historique après correction de la piste 2, avant routage XA

**Synchronisation non établie.** Avec le BIOS US 1.00a, le CUE complet et
le film sans décalage, le jeu lit maintenant la seconde piste. Le SH-2
s’arrête après 1 478 trames terminées. La trame DSY 1479 contient l’état
terminal. L’ancienne capture `real2000.dsy` dépassait cet arrêt parce que
le lecteur ne livrait aucun secteur de la seconde piste.

Depuis `output/nights`, après compilation de deepeel avec m0boy `dfd54ba`
ou ultérieur, reproduire avec les commandes suivantes.

```sh
export DEEPEEL_TASDB=$PWD/../../build/tasdb
dp=../../build-nolto/deepeel
"$dp" tasdb emu *cue 69997 --id 3810M
DEEPEEL_SAT_PC=1 SATURN_CD_TRACE2=1 "$dp" saturn explore *cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*bk2 \
  --dsy-run xa.dsy --dsy-frames 1700 --dsy-no-image 2>xa.log
"$dp" desync xa.dsy xa.dsy --from 1478 --offset-b 1 --show 1
```

La piste 1 contient 19 560 secteurs. Avec les 225 secteurs précédant
INDEX 01 de la piste 2, son premier secteur utile commence au FAD
19 935 (0x4DDF). Le lecteur omettait la longueur du premier BIN dans
les adresses des pistes suivantes et limitait les lectures à ce BIN.
Le transfert MODE2 XA Form 1 prend désormais 2 048 octets à partir de
l’octet 24. Le premier secteur commence par `FILM`. Le test
`saturn_mode2` vérifie les adresses et chaque octet pour un BIN commun
et deux BIN distincts. Le cache de démarrage tient compte du second BIN.
La lecture des fichiers séparés utilise mmap sous Unix. La prise en
charge des transferts Form 2 de 2 324 octets reste à faire.

À f1465, m0boy lance la lecture de 315 secteurs au FAD 0x4DDF.
À f1478, il en reste 306. Les deux rejeux locaux `mode2-long.dsy` et
`xa.dsy` donnent une WRAM identique sur les 1 479 états enregistrés.
Le SH-2 s’arrête sur instruction illégale à PC 00000002, PR 060C7142.
Avec les domaines `sh2` et `wram`, `desync` signale un appel nul possible
à 060C713E (`JSR @R3`, R3 nul, instruction de délai 04EE).

### Origine de l’appel nul à la trame 1479

La trace locale du SH-2 à 060C7484 donne deux lectures du nombre de
bandes Cinepak à R13+8. Pour R13 = 002007D0, R0 vaut 2. Pour R13 =
00204364, R0 vaut 0. Le code range ce nombre à SP+36 puis le transmet
dans R4 par l’appel à 060C7716. À 060C7198, R10 prend R4−1. La boucle
à 060C71B0 parcourt 060C9DF0 + indice × 128 jusqu’à égalité avec R10.
Avec zéro bande, R10 vaut FFFFFFFF. À l’indice 3, le jeu atteint
060C9F70. Le mot à +0x40 vaut 72740000 (fin de `cpkd_sys_start`).
`desync` retrouve le chargement à 060C712E du pointeur nul à 060C9FB4.
Aucun appel neutralisé.

La capture locale `low.dsy` contient la WRAM basse au deuxième passage
à 060C7484, enregistrée comme domaine `wram` dans une capture séparée.
Depuis `output/nights`, le binaire de diagnostic local permet de vérifier
les correspondances exactes de 2 048 octets.

```sh
./diag desync sectors low.dsy *02*.bin 1479 1479
```

Les indices BIN sont relatifs au fichier, préintervalle compris.
Les secteurs 227 et 230 du fichier XA 2 apparaissent aux offsets 0x1000
et 0x2000 du tampon vidéo. En concaténant seulement les données des
secteurs XA 1 (octets 24 à 2071 des 315 secteurs depuis l’indice 225),
on obtient à 0x4364 `0100030c014000b800020000`, soit deux bandes.
La RAM observée contient des zéros à cet endroit.

Avant la correction, les commandes de filtre levaient ESEL sans
configurer le routage et tous les secteurs rejoignaient la même file.

### Essai de délai CD avant la correction de la piste 2

Une variante locale `seekplay-long.dsy` remplace le délai initial des flux
par 256 000 unités, quatre périodes de secteur (positionnement et mise en
tampon) et un terme de distance inspiré de BizHawk 2.2.1. Le LBA 4657
apparaît à f526 contre f527 dans la référence et f542 auparavant. Le LBA
16 arrive quatre trames trop tôt. À f1700, il reste 236 700 octets
différents contre 236 708 auparavant. Ce réglage expérimental n’a pas
été retenu. `desync timeline` accepte désormais les journaux vides
non sélectionnés lors de la comparaison de la WRAM.

## Historique du 12 décembre 2026 avant correction de la piste 2

**Privilégier le BIOS US 1.00a pour comparer avec la référence.** La capture
`real2000.dsy` atteint 2 000 trames sans arrêt. La synchronisation du film
reste à établir. Depuis `output/nights`, sans forcer l’émulateur ni décaler
le film, reproduire avec les commandes suivantes.

```sh
export DEEPEEL_TASDB=$PWD/../../build/tasdb
dp=../../build-nolto/deepeel
"$dp" tasdb emu *cue 69997 --id 3810M
"$dp" saturn explore *cue --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*bk2 \
  --dsy-run real2000.dsy --dsy-frames 2000 --dsy-no-image
"$dp" desync real2000.dsy ref.dsy --from 500 --domain wram
```

Le CUE suffit désormais pour résoudre 3810M via la piste 21. Le repli
sur les autres fichiers requiert un identifiant explicite, ici déduit du
répertoire du film. Le vieux script `run.sh` force encore la source.

| Trame commune | Octets différents en WRAM haute sur 1 Mio |
| ---: | ---: |
| 461 | 92 |
| 500 | 19 |
| 501 | 3 085 |
| 600 | 8 356 |
| 1 700 | 236 708 |

### Transferts CD aux trames 490 à 550

Depuis `output/nights`, avec les variables ci-dessus, comparer les fins de
trame sans décalage. La plage est inclusive.

```sh
for f in real2000 ref; do
  "$dp" desync sectors "$f.dsy" *01*.bin 490 550
done
SATURN_CD_TRACE2=1 "$dp" saturn explore *cue \
  --bios ../../../m0boy/roms/saturn/*BIOS*US*bin \
  --tas ../../build/tasdb/movies/2080/3810M/*bk2 \
  --dsy-run cd550.dsy --dsy-frames 550 --dsy-no-image 2>cd550.log
```

`desync sectors` cherche à chaque position de `wram` les 2 048 octets
utiles d’un secteur MODE1/2352 de la première piste (1 Gio maximum).
Il ignore les secteurs entièrement nuls et les contenus déjà présents au
même endroit à la trame précédente. Les LBA sont relatifs au début du
fichier, avec FAD = LBA + 150. Plusieurs secteurs peuvent correspondre.

| LBA | Décalage WRAM | Référence | deepeel | Retard en trames |
| ---: | ---: | ---: | ---: | ---: |
| 16 | 0x66618 | 497 | 497 | 0 |
| 24 | 0x66618 | 503 | 507 | 4 |
| 4657 | 0x02000 | 527 | 542 | 15 |
| 4658 | 0x02800 | 527 | 542 | 15 |

Une correspondance ne prouve pas une lecture. Par exemple, le LBA 18350
contient 2 047 zéros et correspond à la WRAM à +0xff012 en trame 511
de la référence, sans lecture de ce secteur dans la fenêtre. Un tampon
réécrit plusieurs fois pendant une trame masque aussi des lectures.

Sur les 61 trames de 490 à 550, `desync --domain wram` retrouve à l’identique
la WRAM de chaque capture initiale dans son propre rejeu instrumenté
(`real2000.dsy` contre `cd550.dsy`, `ref.dsy` contre `trace.dsy`).

Dans la référence locale, `trace.cpp` journalise le numéro de trame avant
`FrameAdvance` et le LBA de chaque appel du lecteur dans `SetCDCallbacks`.
Le journal `trace.log` montre les requêtes des LBA 20 à 24 aux trames
500 à 502, puis 4645 à 4656 entre 506 et 511. Ces appels incluent les
demandes de sous-canal. Côté m0boy, `cd550.log` montre les flux FAD
0xaa (5 secteurs) de f498 à f506, 0x12bb (12 secteurs) de f508 à f520,
puis 0x12c7 (171 secteurs) dès f534. Le compteur interne du lecteur et
la capture en fin de trame ont des points de mesure différents.

Hypothèse initiale, isoler le délai de positionnement de BizHawk 2.2.1.
Dans le tag local, `waterbox/ss/cdb.cpp` initialise le compteur à 256 000
puis ajoute deux périodes de secteur et un terme de distance dans
`DRIVEPHASE_SEEK_START`. Le modèle courant de `saturn_cd.c` utilise
treize périodes dans `seek_time`. Comparer aussi les phases suivantes
et le démarrage BIOS avant de modifier le profil de rejeu. Aucun décalage
global du film ne rend compte des trois retards observés.

### Voie HLE sans BIOS

Les tests `saturn_dmac`, `saturn_pad` et `saturn_hle` passent, y compris le
29 février et le 1er mars 1980. La capture `film.dsy` franchit `SetDate`
puis s’arrête pendant la même trame dans `BUP_Write`. La trame DSY 1425
est l’état terminal après 1 424 trames terminées. PC = 0007D708,
PR = 0600572C, R4 = 0, R5 = 06001FA8, R6 = 002FF100, R7 = 0.
Le descripteur indique `NIGHTS___01`, 1 856 octets. Il reste à gérer
l’écriture et la relecture cohérente de la sauvegarde.

```sh
"$dp" desync film.dsy film.dsy --from 1424 --offset-b 1 --show 1
```

Le diagnostic CHCR1 a été reproduit sur les 570 comparaisons de `base.dsy`.
Journal de version et reports dans SH2.md, BIOS.md et smpc.h effectués.
L’ordre physique des gâchettes reste à vérifier.

## Historique avant la reprise

Aucune synchronisation complète établie. Modifications locales non commitées.
Ne pas embarquer les modifications concurrentes GB/VBA ni saturn_nvram.c.

- m0boy, saturn_image.c accepte la piste 2 MODE2 dans la TOC. Seule la
  première piste fournit des données. saturn.h et saturn_devices.c exposent
  INTBACK 0x16, X Y R L puis le pad numérique. Le lecteur de deepeel
  transporte les axes par une table indexée par trame. Vérifier les
  gâchettes et les documents Sega locaux avant de généraliser.
- Le premier blocage est une attente de CHCR1 à 0602B538. NiGHTS arme
  le canal avant DMAOR.DME. Dans m0boy/sh2.c, une écriture longue de
  DMAOR avec DME relance l'examen des deux canaux. Le jeu dépasse
  maintenant ce point. Depuis output/nights, reproduire le diagnostic
  sur la capture initiale avec
  `../../build-nolto/deepeel desync base.dsy base.dsy --from 30 --offset-b 1`.
  La nouvelle détection retrouve le PC et FFFFFF9C sur les 570 trames
  identiques. Ajouter la note de version au journal GB.
- Le deuxième watch, CUE et film sans décalage, s'arrête à 1424,
  PC 0007D714, PR 060056E0 (watch.log). Entrée 10 de la table BUP,
  BUP_SetDate, ajoutée dans m0boy/sh2.c **après** la compilation des
  trois tests verts saturn_dmac, saturn_pad, saturn_hle. À tester et
  recompiler. Ajouter le cas calendrier à tests/test_saturn_hle.c et
  le diagnostic des entrées HLE BUP non traitées à desync sur état terminal.
  À 06004BDE, le drapeau 060FFC03 est réveillé à chaque trame (w.log).
- Depuis output/nights, `bash run.sh --dsy-run film.dsy --dsy-frames 2000 --dsy-no-image`.
  Le script résout la publication via tasdb emu sur la piste 21. La
  résolution automatique sur la piste 1 échoue. Intégrer le repli CUE.
- Référence expérimentale sous output/nights, scripts compile-ref.sh et
  runref.sh, ref.cpp, sources locales du tag 2.2.1 recompilées sous Linux
  hors Waterbox, BIOS US 1.00a, sous-canal Q synthétisé. ref.dsy contient
  1700 trames de WRAM haute. scan.py repère le chargement du code aux
  trames 242, 372 et 374. À l'offset 460, desync trouve 2483 octets
  différents entre dma.dsy trame 1 et ref.dsy trame 461. Le décalage
  BIOS et la fidélité de la référence restent à vérifier.
- Consigne permanente du propriétaire, reporter aussi chaque correctif
  applicable dans ../sega.saturn.memory.map (SH2.md, smpc.h, BIOS.md et
  bitfields associés). Aucun report encore effectué. Garder les particularités
  BizHawk séparées du matériel. Tout diagnostic manuel doit enrichir desync.
