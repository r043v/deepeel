# Recompilation GBA et GP32 — contexte permanent

Lire cette page avant chaque session ARM. Elle donne l'état, les écarts et l'ordre des travaux. Elle est la seule
source de la « prochaine action ». Les plans [GBA](gba/PLAN.fr.md) et [GP32](gp32/PLAN.fr.md) gardent les détails
techniques (dont le [détail des étapes 1 à 8](gp32/PLAN.fr.md#contexte-permanent)), les journaux
[GBA](gba/JOURNAL.fr.md) et [GP32](gp32/JOURNAL.fr.md) les preuves.

Le [modèle fidèle](../RECOMPILATION-MODELE-SATURN.fr.md) est l'oracle par défaut, le
[portage natif](../RECOMPILATION-PORTAGE.fr.md) la cible. Comparer d'abord interpréteur et AOT fidèle pour isoler un
défaut de traduction, puis AOT fidèle et port, mêmes entrées et même état initial. Le port peut changer le nombre de
pas ; un écart d'image ou de son reste à expliquer même sans repli.

## Reprise au 31 décembre 2026

**Étape 10 terminée.** Son et image identiques sur les 400 trames de j59, médias de j58 et des trois ZPK
inchangés. Pendant la transmission IIS, les IRQ/FIQ restent traduites, une instruction à la fois, et le prochain
événement périphérique borne les passages du programme principal. Voir le [journal GP32](gp32/JOURNAL.fr.md)
pour les mesures de memscan `22af1a9b` et m0boy `d1b9a4aa`.

**Étape 14 GP32.** Sur j59 1801–2200, la boucle IRQ sous IIS de m0boy `8571c8ea` ramène le coût médian
de 19,334 à 17,602 milliards d’instructions hôte (−8,96 %). Les 33 506 événements du port restent identiques,
les médias concordent avec l’interpréteur. Témoins j58 et trois ZPK inchangés.

Après optimisation, `s3c2400_run` représente 5,13 à 5,41 % des échantillons et `arm920t_aot_run` 5,73 à 6,24 %.

La table de sauts de `find` concentre 45 à 47 % des échantillons de `arm920t_aot_run` sur les deux profils.

La table dense du port (m0boy `6a867a64`) confirme le gain du prototype sur j59
(−0,83 %, médiane de 17,455 milliards). Les événements restent identiques sur les cinq fenêtres.

Sur j59, la copie de `memory_fast` dans `app.part002.c` regroupe 61,60 à 62,28 % des échantillons de cette fonction.

L’entrée et les vérifications du chemin SDRAM direct regroupent 60,25 à 60,75 % des échantillons de cette copie.

La séparation SDRAM/cache intégrée dans m0boy `3005e678` réduit la médiane de
17,455 à 15,819 milliards d’instructions hôte (−9,37 %). Parité j59 confirmée,
j58 et les trois ZPK inchangés. Les profils de memory_fast ci-dessus précèdent cette intégration.

Après intégration, `gp32_access` arrive en tête par nom de fonction (10,32 à 10,58 %
des échantillons). La copie de `app.part002.c` en regroupe environ les deux tiers.

Sur cette copie, entrée et restauration des registres réunissent 36,7 % des
échantillons. Les contrôles du chemin SDRAM direct en réunissent 27,5 à 28,5 %.

L’appel indirect de 4 octets dans `armv4t_block` représente 74,0 à 74,5 %
des échantillons de cette copie de `gp32_access` sur deux captures avec piles.

Le prototype hors dépôt appelle directement `gp32_access` dans `armv4t_block`
et force son intégration. Sur j59 1801–2200, la médiane passe de 15,818 à
14,934 milliards d’instructions hôte (−5,59 %), à événements et médias identiques.

Intégration m0boy `63d60403` validée. Le port AOT GP32 produit le même
binaire j59 que le prototype, avec −5,58 % d’instructions hôte en médiane
sur la nouvelle série. Parité j59 confirmée, j58 et trois ZPK inchangés.

Après intégration, `armv4t_block` arrive en tête (12,97 à 13,38 % des
échantillons), accès mémoire intégrés compris. Plus de 99 % de ses
échantillons proviennent de la copie de `app.part002.c`.

Sur cette copie, le parcours des 16 registres représente 20,72 à 29,05 %
des échantillons et la préparation et les contrôles SDRAM 22,76 à 26,83 %.
Le classement varie avec la période.

Sur j59 1801–2200, le prototype hors dépôt qui ne parcourt que les bits actifs
réduit la médiane de 14,934 à 14,324 milliards d’instructions hôte (−4,09 %).
Les événements et médias restent identiques sur 12 et 400 trames.

Intégration m0boy `60d11060` validée sur j59, j58 et trois ZPK. Sur les 400 trames
de j59, la médiane passe de 14,942 à 14,324 milliards d’instructions hôte (−4,14 %).

Après intégration, `armv4t_block` reste parmi les deux premières fonctions
aux deux périodes (9,74 et 10,00 %). Le premier rang varie selon la période.

Dans la copie dominante de `armv4t_block`, les contrôles SDRAM regroupent
29,49 et 32,05 % des échantillons, hors préparation de l’accès.

Le prototype hors dépôt valide la plage SDRAM une fois par transfert multiple.
Sur j59 1801–2200, la médiane passe de 14,324 à 13,984 milliards d’instructions
hôte (−2,37 %), à événements et médias identiques.

Intégration m0boy `33f7cd1c` validée sur j59, j58 et trois ZPK. Sur j59
1801–2200, la médiane passe de 14,324 à 14,011 milliards d’instructions
hôte (−2,18 %). Les 420 864 contrôles de limites réussissent.

La conversion LCD groupée de m0boy `ded47ea3` réduit la médiane de 14,011 à 13,765 milliards
d’instructions hôte (−1,75 %). Parité j59 conservée, j58 et trois ZPK inchangés.

La séparation du chemin cache de `near_line` dans m0boy `63b10607` abaisse la médiane
de 13,766 à 13,387 milliards d’instructions hôte (−2,75 %). Parité j59 et témoins conservés.

Dans m0boy `995906fc`, le test IIS en ligne réduit encore la médiane sur j59
1801–2200 de 13,385 à 13,002 milliards d’instructions hôte (−2,86 % à -O1).
Parité audio et vidéo conservée, témoins inchangés.

Dans m0boy `f40752dc`, les plages exclusivement ARM ou Thumb utilisent un pointeur par page.
Sur j59 1801–2200 à -O1, médiane de 13,002 à 12,970 milliards d’instructions hôte (−0,24 %),
1 104 octets de données économisés. Parité et témoins conservés.

Dans m0boy `7bcfa3c4`, la boucle IRQ détecte les changements IIS par le budget périphérique.
Sur j59 1801–2200 à -O1, médiane de 12,971 à 12,668 milliards d’instructions hôte (−2,33 %).
Parité conservée et témoins inchangés.

Dans m0boy `3a8a4e91`, le rendu 8 bits réutilise la palette convertie entre lignes.
Sur j59 1801–2200 à -O1, médiane de 12,668 à 12,108 milliards d’instructions hôte (−4,42 %).
Coût de 2 Kio par fil hors RAM externe. Parité conservée et témoins inchangés.

Reclassement après la palette (31 décembre) : la région `0c21b000` arrivait en tête (11,7 %), le gestionnaire sous
IIS rentrant dans la région à chaque instruction. Il enchaîne désormais sur place : sur j59 1801–2200, de 12,108 à
8,097 milliards d’instructions hôte (−33 %), événements et médias identiques.

Reclassement après enchaînement : le coût est réparti (première région 12,9 %, `stream_step` 10 %). Forcer son
intégration donne −2,6 % d’instructions pour +8,7 % de code : rejeté. L’étape 14 est close.

**Plan clos au 31 décembre 2026 (étapes 9 à 16). Prochaine action : aucune.** Limites consignées : fixture vidéo GBA,
33 pixels à la première trame en port (étape 11) ; trois ZPK, images différentes du fidèle sur quelques trames ;
pilote sonore du BIOS GBA non écrit, appels comptés (étape 15) ; `--polls` propre à la GBA, faute de module commun de
rejeu des commandes ; carte GP32 en répertoire non synchronisée après écriture.

### Historique des contrôles du 28 décembre

- Contrôles : m0boy `317ecda8` (`-j1`, sans LTO, sans son ni fenêtre), 230 tests, 3 ignorés, 4
  échecs hors GP32 non rejoués sur la base : `snes_recompilation_total` et `dos_random` (délai),
  `sg1000_generated_sources_reference` (sources générées changées ; la branche ne touche pas le recompilateur),
  `player_save_states` (délai du lecteur). memscan `ctest -R 'gba|gp32|arm|^core_outputs$'`, 11 sur 11 ; `desync`
  `evdiff` et `syncpoints` ; `tools/gp32_profile` `gp32_direct` et `gp32_waits`. `test_gba_waits.py` non relancé.

## Chaîne ARM : où intervenir

| Sujet | Fichiers | À surveiller |
|---|---|---|
| Sélection du port | m0boy `recompiler/src/main.cpp` (`--gba-port`, `--gp32-port`, `--arm-port`, `M0_ARM_PORT`) | Régénérer les deux variantes après toute modification de l'émetteur. |
| Fonctions ARM et Thumb | m0boy `recompiler/src/cpu/armv4t/`, `system/gba_aot.cpp`, `system/gp32_aot.cpp` | Appels internes, boucles bornées, multiplications et transferts multiples sont formés sous gardes. Indirects, SWI, coprocesseur et `LDM`/`STM` à base réécrite restent à l'aiguilleur. |
| GBA (ARM7TDMI) | m0boy `targets/gba/runtime/` (`gba_bus.c`, `gba_aot_code.h`, `gba_bios.c`) | Accès fixes gardés, repli bus, attentes par évènement, DMA, sauvegardes, code en RAM modifié. |
| GP32 (ARM920T) | m0boy `targets/gp32/runtime/` (`arm920t_v4t.inc`, `s3c2400*.c`, `gp32_hle.c`) | Attentes HLE d'affichage, forfait MMIO de 16 cycles, soupape de 4 096 tours. |
| Tests du C généré | memscan `tools/gp32_profile/` (`test_waits.py`, `test_gba_waits.py`, `port_exits.c`) | Relancer après régénération, en plus de CTest. |

## Écarts ouverts

- **GP32 j59**, trames 1801 à 2200 : son et image identiques. Cinq événements sur 33 506 restent décalés
  de 26 cycles au plus, le premier à 1862. La parité audiovisuelle ne garantit pas celle des registres.
- **GP32, coût du port** : le surcoût ×1,87 mesuré avec les gestionnaires interprétés est historique. Avec IIS actif sur j59, la boucle IRQ économise 8,96 % des instructions hôte du port.
- **GBA port** : même modèle de temps ; la durée des gestionnaires n'y a pas été examinée.
- **GBA**, fixture vidéo : 33 pixels différents à la première trame (ligne 0, colonnes 200–232), images 2 à 24 et
  son identiques ; voir l’étape 11.
- **ZPK** sur la base du 30 décembre, face au fidèle, images différentes aux trames 19–21 pour Dyhard
  et 17, 26, 35 pour Dungeon and Guarder. Aucune différence sur Little Wizard. Médias inchangés par le correctif.
- **Carte GP32 en répertoire** : la synchronisation FAT échoue après les écritures de Little Wizard ; l'étape 8 a
  contourné par une image `.smc` directe.

## Manques relevés à la relecture (28 décembre 2026)

| Manque | Constat (lecture de code) | À faire |
|---|---|---|
| Conventions communes | [CONVENTIONS-PLATEFORMES](../CONVENTIONS-PLATEFORMES.fr.md) suit GBA et GP32 à part : ils lisent les cartes `# deepeel gba\|gp32 code v1`, sans `cov_loop` ; l'export des replis n'est pas prouvé. | `cov_loop_gba` et `cov_loop_gp32` : couverture vide puis partielle, manques restitués, recompilation sans manque, mêmes empreintes. Lever ou justifier (a), (b), (f). |
| Coût (e) | « non mesuré » pour les deux ; `bench_platforms.py` n'a pas de banc ARM. Les rapports actuels viennent de jeux. | `bench_gba` et `bench_gp32` sur fixtures synthétiques, fidèle et port, ARM et Thumb séparés. |
| HLE du BIOS GBA | `gba_bios.c` ne traite pas les services `0x1A` à `0x1E`, `0x25` et `0x28` à `0x2A` : il les note dans `hle_missing` et continue. | Vérifier que le rapport les signale ; les écrire avec une fixture par service, ou justifier. Aucun BIOS ne doit être nécessaire. |
| HLE GP32 | Couverture des services non recensée à cette relecture. | Même recensement, service par service. |
| Rendu GP32 en Vulkan | Le jeu dessine tout au CPU : il ne reste qu'à afficher un tampon. `gp32_sdl.c` le décode déjà sur le GPU en OpenGL (tampon en colonnes tourné, 5551, palettes 1 à 8 bits, courbe de la dalle) à partir de `Gp32LcdFrame` (`s3c2400.c`). Il reste à passer sur le Vulkan commun (`targets/common/video/m0_vk*`). | Porter ce shader, sans étude préalable ; image identique au logiciel à l'échelle 1, fenêtre commune. |
| Films TAS | Le rejeu d'un film GBA en fidèle et en port n'apparaît dans aucune étape. | Vérifier ce que deepeel sait rejouer ; ajouter un film de référence, métadonnées par l'API TASVideos. |

## Plan — une étape par session

| Étape | Travail | Critère de sortie |
|---|---|---|
| **9 · GP32 puis GBA** (faite) | a. Corriger le projet GP32 autonome. b. Fixture SRAM GBA dans `tests/build_fixtures.py` : écrire un motif, fermer, relancer sans état, relire, fichiers séparés par variante. | a. `gp32_native_end_to_end` vert, suite complète lancée. b. Motif relu, fichiers identiques en fidèle et port, et une sauvegarde vide fait échouer le contrôle. |
| 10 · GP32 (faite) | j59 avec `deepeel desync` : échéances, IRQ en attente et servies par source ; correction générique. | Parité son et image sur 1801–1812 puis toute la fenêtre ; j58 et ZPK inchangés. |
| 11 · GBA | Fixture vidéo sur 24 trames : premier écart avec `deepeel desync`, DMA et limites de ligne. | Parité complète, ou première divergence publiée ; ARM/Thumb, sauvegarde et rendu logiciel/Vulkan inchangés. |
| 12 · Conventions | `cov_loop_gba`, `cov_loop_gp32`. | (a), (b), (f) prouvés ou justifiés ; CONVENTIONS mis à jour. |
| 13 · Coût | `bench_gba`, `bench_gp32`. | Instructions hôte par instruction invitée consignées, références enregistrées. |
| 14 · ARM | Profiler les sorties vers l'aiguilleur, traiter la forme résiduelle la plus coûteuse. | Tests de garde réussie et échouée, coût avant et après (étape 13), aucune nouvelle divergence. |
| 15 · HLE | Services manquants GBA, recensement GP32. | Une fixture par service écrit ; les autres justifiés. |
| 16 · Rendu et TAS | Shader d'affichage GP32 porté sur le Vulkan commun ; film de référence. | Image identique au logiciel à l'échelle 1 dans les formats 16 bits et à palette ; film rejoué en fidèle et en port sans le réadapter. |

L'étape 12 précède les optimisations : sans boucle de couverture ni banc, un gain ne se compare pas.

## Contrôles et entretien

```sh
git status --short && git rev-parse --short HEAD
git -C ../m0boy status --short && git -C ../m0boy rev-parse --short HEAD
grep -E '^(M0BOY_DIR|BUILD_GBA_VULKAN):' build/CMakeCache.txt
ctest --test-dir build -R 'gba|gp32|arm|^core_outputs$' --output-on-failure
```

Reconstruire avant de tester après tout changement de code, et lancer la suite complète de m0boy à la fin de chaque
étape. Compiler avec `-j1` sur une machine chargée ; tests sans son ni fenêtre. Toute divergence se traque avec
`deepeel desync` ; une analyse à la main doit ensuite l'enrichir de façon générique. Aucune ROM, BIOS, carte,
sauvegarde ni sortie de jeu dans les dépôts.

À chaque étape, même bloquée : mettre à jour « Reprise » (date, révisions, contrôles réellement lancés, résultats,
écarts, une seule prochaine action), consigner les mesures dans le journal, puis s'arrêter.

## Étape 12 — 29 décembre 2026

`cov_loop_gba` et `cov_loop_gp32` (cartouche et application synthétiques des tests natifs de m0boy) : la carte de
code écrite par deepeel est lue directement ; carte vide puis à une ligne (GBA 0 puis 1 instruction, GP32 40 puis 41 :
les 40 sont les routines du HLE) ; le projet à une instruction restitue ses manques dans le même format (68 lignes GBA,
92 GP32) ; recompilé avec eux, il ne lui manque plus rien ; empreintes égales aux trois passes. (a), (b) et (f) sont
prouvés. L’étape 11 (vidéo GBA) reste à faire : elle demande `desync` sur 24 trames.

## Étape 13 — 29 décembre 2026

`bench_gba` et `bench_gp32` (CTests, références dans `bench_reference.json`) : instructions hôte x86-64 par
instruction ARM invitée, GBA **32,23** natif (393 interprété), GP32 **33,27** (453). Une seule boucle ARM
synthétique, sans Thumb ni accès ROM : point de départ pour l’étape 14, pas une mesure sur jeu.

## Étape 11 — 29 décembre 2026

Première divergence publiée, fidèle contre `--gba-port` sur `fix_gba_video.gba` (en-tête de cartouche temporaire,
24 trames, `m0_gba --picture PREFIX --every 1`) : `desync screens 'f/i%05d.ppm' 'p/i%05d.ppm' --cells 240x160
--tol 0 --pct 0.01 --window 4 --range 0` donne la trame 1, 33 pixels, ligne 0, colonnes 200–232 ; trames 2–24
identiques, son identique. Cause probable, non démontrée : le portage ne compte pas le temps, l’écriture faite
pendant la ligne 0 prend effet avant son tracé. `desync screens` accepte désormais les suites d’images et donne les
lignes et colonnes du premier écart. Le relevé antérieur « 11 pixels » comptait 33 octets comme 11 pixels.

## Étape 15, premier lot — 30 décembre 2026

`MultiBoot` (`0x25`) est écrit : sans câble, le service échoue (`r0 = 1`), sa durée n’est pas modélisée ; fixture dans
`test_gba_parts`. Services GBA restant à écrire, tous du pilote sonore du BIOS : `SoundDriverInit/Mode/Main/VSync`,
`SoundChannelClear` (`0x1A`–`0x1E`), lecteur de musique (`0x20`–`0x24`), `SoundDriverVSyncOff/On` et
`SoundGetJumpList` (`0x28`–`0x2A`). Ils lisent et écrivent une structure d’état en RAM que rien ici ne mesure : il faut
comparer au BIOS exécuté par le même cœur, comme pour les autres services. Un appel à l’un d’eux reste signalé
(`BIOS services missing=`). Le recensement GP32 reste à faire.

## Étape 15, second lot : justification et recensement GP32 — 30 décembre 2026

**GBA.** Le pilote sonore du BIOS (`0x1A`–`0x1E`, `0x20`–`0x24`, `0x28`–`0x2A`) n’est pas écrit. Ces services lisent
et écrivent une structure d’état que nous n’avons ni mesurée ni décrite par une source suffisante, et les écrire à
l’aveugle donnerait un son faux sans le signaler. Tout appel reste compté (`BIOS services missing=`) : ils seront
écrits quand un jeu les appellera, comparés au BIOS exécuté par le même cœur.

**GP32.** Appels `SWI` pris par `gp32_hle.c` : `0x00` (mode), `0x02` et `0x0C` (sans effet), `0x04` (sortie), `0x05`
(enchaînement), `0x08` (LCD), `0x09`/`0x0A` (IRQ), `0x0B` (infos système), `0x0D` (horloge), `0x0E` (tampon de travail),
`0x0F` (chemin), `0x10`, `0x11` (carte présente), `0x13` (timers), `0x14` (PCM), `0x15` (sans effet), `0x16`
(palette), `0x103`–`0x105` (identifiants et EEPROM), semihosting `0x123456`, plus les appels internes (retournement,
routines carte). Tout autre numéro arrête le programme avec `Unhandled GP32 HLE SWI` et l’adresse : aucun manque
silencieux. Aucun nouveau jeu n’a été lancé pour ce relevé.

## Étape 16, premier lot : le shader GP32 — 30 décembre 2026

m0boy : `targets/gp32/video/` (`gp32_lcd.comp`, `gp32_capture.c`) décode un `Gp32LcdFrame` sur le Vulkan commun
(`m0_vk_compositor`), courbe de réponse de la dalle comprise, table entière identique à celle des captures.
`ctest -R gp32_vulkan` : 20 images identiques au décodage logiciel de la même machine (cinq formats, quatre ordres
d’octets, palettes aléatoires), sur une RADV.

**Fenêtre (même jour)** : `gp32_sdl.c` ouvre la fenêtre commune (`pc_frontend`), OpenGL retiré ; la dalle est décodée
et tournée sur le processeur (`gp32_frame.h`, couvert par `gp32_vulkan`). `gp32_native_end_to_end` passe. Pas essayé
à l’écran avec un vrai clavier ni sur un jeu.

**Shader dans la fenêtre (30 décembre 2026)** : `gp32_lcd.comp` écrit l’image redressée (320 × 240) et `gp32_sdl.c`
la présente par `pc_frontend_present_gpu` avec `M0BOY_VIDEO=vulkan` (module commun :
`m0_vk_compositor_picture` pour une image de forme différente du calcul). `gp32_vulkan` passe ; sous Xvfb (llvmpipe),
Pinball Dreams donne la même fenêtre au pixel près qu’en SDL, sur un écran capturé. Menu en Vulkan non essayé.

**Projets générés (30 décembre 2026)** : `m0recomp` copie le backend et ajoute au manifeste un bloc facultatif
(`needs vulkan glslang`) ; sans en-têtes Vulkan ou sans glslang, le lecteur reste logiciel. Vérifié sur Pinball
Dreams (campagne de 20 s, release publiée par deepeel, Xvfb, `M0BOY_VIDEO=vulkan`, llvmpipe) : fenêtre Vulkan
correcte. La construction de référence par CMake reste logicielle.

**Reste** : le film de référence.

## Étape 14 : relevé des sorties GBA — 30 décembre 2026

m0boy : un projet généré compilé avec `-DGBA_EXIT_STATS` rapporte les retours à l’aiguilleur (total, motif, 32
destinations les plus fréquentes). Mesure : Zelda, couverture deepeel existante, 3600 trames sans entrée (donc
démarrage et écran titre seulement). 156 016 850 pas, aucun interprété ; 1 899 013 sorties, soit une pour 82 pas,
dont 103 481 sans région traduite (aucune n’est interprétée, ce sont des adresses traitées par le HLE du BIOS).
`perf` donne 0,5 % du temps à `gba_aot_run`, comptage compris, contre 36 % au tracé (`gba_draw_line`) : sur cette
scène, traiter la forme résiduelle n’apporterait rien de mesurable, aucune optimisation n’est donc écrite. À refaire
sur une scène jouée (film ou entrées) avant de clore l’étape ; le port GP32 n’est pas mesuré.

## Étape 14 : surcoût du port GP32 — 30 décembre 2026

m0boy : gestionnaires IRQ/FIQ traduits et facturés par instruction, attente de drapeau à quatre instructions
reconnue, soupape de boucle au temps des instructions. Sur `Pinball_Dreams.fxe` (1 800 trames) le port passe de
45,0 à 18,4 G instructions hôte, sous le précis (20,1 G), et retrouve ses écrans. Détail au
[journal GP32](gp32/JOURNAL.fr.md). Restent : son et état du port non comparés ; j58, j59 et les ZPK à rejouer ;
relevé des sorties GBA sur une scène jouée.

## Étapes 14 et 16 : scène jouée et film en port — 30 décembre 2026

Film Minish Cap (36 000 trames) rejoué en fidèle sans réadaptation, et en port sur l'horloge des lectures de touches,
après correction d'un DMA perdu en port. Sorties vers l'aiguilleur sur scène jouée : une pour 48 pas en fidèle, une
pour 91 en port, concentrées sur `0x08000ef4` et `0x080af6a8`–`0x080af914`. Mesures au
[journal GBA](gba/JOURNAL.fr.md#film-port-30-decembre). Le film entier (286 444 trames) est [rejoué en port](gba/JOURNAL.fr.md#film-entier-port-30-decembre). Restent : traiter ces
sorties, porter `--polls` au rejeu commun des commandes.

## Étape 14 : profil du port GBA sur scène jouée — 30 décembre 2026

Film Minish Cap, 36 000 trames, `perf record -e instructions:u` : `gba_draw_line` 46 %, composition (`cover`, déjà en
SIMD) 6 %, fonction chaude en IWRAM 8 %, `gba_aot_run` absent du relevé (moins de 0,2 %). Les 18,5 millions de sorties
(514 par trame) ne coûtent rien de mesurable : **aucune optimisation des sorties n'est écrite, l'étape 14 est close
pour la GBA**. Le coût restant est le tracé logiciel, que la fenêtre Vulkan déporte.
