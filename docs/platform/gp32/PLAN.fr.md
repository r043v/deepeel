# Plan GP32 et GBA

**Une étape par session, GBA comme GP32.** Après les vérifications,
mettre à jour le journal et la reprise, puis s’arrêter pour le clear.
Vérifier les révisions avant de choisir le jalon. La référence memscan
`dee7d967` contient déjà les validations GP32 58 et 59.

Voir le [plan de reprise GBA](../gba/PLAN.fr.md) pour le cœur, la recompilation et la vidéo.

## Reprise du 31 décembre 2026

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

Reclassement fait à l’étape 14 ([journal](JOURNAL.fr.md)). Prochaine action : aucune ; état courant au [contexte permanent GBA/GP32](../RECOMPILATION-GBA-GP32.fr.md).

<a id="contexte-permanent"></a>
## Contexte permanent — audit GBA/GP32 du 28 décembre 2026

**Détail des étapes 1 à 8.** L'état courant, les écarts et la prochaine action sont désormais dans le
[contexte permanent GBA/GP32](../RECOMPILATION-GBA-GP32.fr.md), à lire en premier. Texte d'origine : Elle donne
l'état vérifié des dépôts, les résultats acquis, les limites et la prochaine
action vérifiable. Les sections plus bas sont conservées comme archive :
leurs anciennes cases `[ ]` ne décrivent pas l'état courant et ne doivent pas
être relues comme des jalons ouverts. À chaque étape, remplacer la date, les
révisions, les résultats, les écarts et la prochaine action dans cette
section, consigner les preuves dans le journal concerné, puis s'arrêter.

### Dépôts et provenance au 28 décembre 2026 (après étape 8)

| Dépôt | Travail local | Référence | État |
|---|---|---|---|
| memscan | `origin/master` `b936857d` (+ ce commit de plan) | `origin/master` `b936857d` | Les travaux GBA/GP32 de l'étape 7 sont dans `origin/master` (commits rebasés `ce91ecac`, `688753a3`) ; le checkout partagé `master` porte en plus des commits et modifications Saturn locaux hors périmètre. Arbre suivi propre pour GBA/GP32. |
| m0boy | `main` `6af54083` | `origin/main` `6af54083` | Poussé et aligné ; commits GBA/GP32 rebasés `ed26b6fd`, `6af54083` sur le socle `origin/main` (travaux Saturn inclus). Arbre suivi propre. |

**Étapes A et B livrées** :

- réconciliation : GBA V28–V35 commité (`a0a457ff`), `origin/master` fusionné
  (`cf1dd374`), `m0boy` avancé à `origin/main`, patches GBA V1–V32 appliqués
  dans m0boy (`59752549`) et correction du compteur `gba_draw_line_calls`
  hors capture (`699d0433`, patch V32 mis à jour `06b184e6`).
- `src/mach/gba_video/` est supprimé : deepeel compile le runtime GBA, la
  capture et le backend Vulkan depuis `../m0boy` (`m0boy_machine` +
  `targets/gba/video/gba_capture.c` + `targets/common/video/`) ; le test
  `gba_regs_parity` lit donc le fichier réellement compilé. `gba_boot.c` et
  `gba_play.c` restent hors de deepeel.
- mode port ARM `M0_ARM_PORT` : `--gba-port`, `--gp32-port` et `--arm-port`
  dans m0recomp (`GbaAotOptions::port`, `Gp32AotOptions::port`), option CMake
  `M0_ARM_PORT` dans les projets générés et le runtime GP32. Le défaut fidèle
  est inchangé ; le port est explicite (`52141f4d`).
- tests du mode port : `tools/gp32_profile/test_waits.py`,
  `test_gba_waits.py` et `port_exits.c` (`940708a8`, complété par
  `be93c3e5`).

**Étape 3 livrée (27 décembre 2026)** :

- GBA (`3becc9b7`) : attentes ARM demi-mot/mot/octet (`arm_poll`) et boucles
  itérées Thumb/ARM portées en C sans fetch ; soupape `gba_port_backedge`
  partagée par bus/temps entre boucles imbriquées ; le C généré contient
  `gba_port_wait`/`gba_port_sample` et plus aucun débit de cycles.
- GP32 (`3becc9b7`, `db4ae7a3`) : `paired_poll` et `poll_loop` itéré portés
  sans débit de budget ; un accès périphérique MMIO coûte 16 cycles prélevés
  sur l'enveloppe du prochain événement par le global `m0_arm_port_run`
  (défini dans `s3c2400_bus.c`, hors état sérialisé pour recharger un état
  fidèle en mode port).
**Étape 4 livrée (27 décembre 2026)** :

- `197205c1` : en mode `M0_ARM_PORT` uniquement, les émetteurs GBA et GP32
  propagent les constantes de registres le long des instructions (opérations
  ALU immédiates, littéraux PC lus dans l'image, décalages, chargements
  littéraux) et spécialisent les chargements/stockages ARM et Thumb à adresse
  constante connue. Chaque accès porte une garde sur le registre de base (et
  d'offset) : si un IRQ, une entrée indirecte ou un littéral réécrit change la
  valeur, le chemin générique fidèle est pris. Le modèle fidèle par défaut
  n'émet aucun chemin direct.
- GBA : `gba_fixed_access` (en-tête généré) aiguille à partir de l'adresse
  constante vers EWRAM/IWRAM directs, `gba_io_access` (registres IO, effets de
  lecture et DMA immédiat/différé/fin/IRQ) et `gba_video_access` (palette,
  VRAM et OAM avec miroirs, trous de bitmap et marques de capture) ; ROM,
  sauvegardes et cas dynamiques retombent sur `gba_memory`/`gba_access`. Les
  tests `gba_fixed` (programme C) et `test_gba_waits.py` (ARM VCOUNT/WAITCNT
  et Thumb IWRAM générés) couvrent largeurs, alignement, miroirs, effets de
  lecture et DMA HBlank/VBlank.
- GP32 : `gp32_direct_bus`, `gp32_fixed_arm` et `gp32_fixed_thumb`
  (`arm920t_v4t.inc`, inclus dans le C généré) atteignent directement la
  SDRAM et les registres MMIO (dont DMA et le forfait port de 16 cycles) quand
  MMU, observateurs, tampon d'écriture et alignement le permettent ; sinon le
  bus fidèle reprend. `test_waits.py`/`port_exits.c` vérifient ARM et Thumb,
  mots/demi-mots/octets, garde en échec et non aligné ; `test_s3c2400.c`
  vérifie aussi un DMA direct complet avec son IRQ.
**Étape 5 livrée (27 décembre 2026)** :

- `c7896789` : en mode `M0_ARM_PORT` uniquement, `recompiler/src/cpu/armv4t/
  functions.h` analyse les cibles directes de `BL` ARM et de paires `BL`
  Thumb comme fonctions feuilles acycliques et les émet en fonctions C dédiées
  (`m0_gba_func_arm/thumb_*`, `m0_gp32_func_arm/thumb_*`) avec registres
  locaux `r[0..15]` et `psr`, matérialisés aux retours, sorties sur événement
  et exceptions. ARM et Thumb prennent en charge ALU, transferts simples,
  branches directes, `BX LR`/`MOV PC,LR` et (Thumb) `PUSH`/`POP` ; toute autre
  forme ou boucle reste sur l'aiguilleur.
- Les sites d'appel émettent un appel C direct avec garde des mots de code
  (SDRAM GP32 ou RAM/ROM GBA) et de l'état (MMU, observateurs, budget de pas) ;
  une garde en échec ou un code modifié retombe sur l'aiguilleur résiduel et
  son interprétation/variante. Les appels indirects, retours imprévus et
  fonctions non feuilles gardent l'aiguilleur.
- `780982d2` : `port_exits.c`/`test_waits.py` vérifient les appels directs ARM
  et Thumb (paires BL), la garde en échec et le repli sur l'aiguilleur avec
  exécution du code modifié ; `test_gba_waits.py` ajoute trois fixtures GBA
  (ARM `BL`, Thumb `BL` pair, fonction IWRAM modifiée dont la garde échoue)
  avec comparaison des IWRAM fidèle/port.
**Étape 6 validée (27 décembre 2026)** :

- **GP32 j58, trames 601–606** (état 600, entrées START+A 12/50, code port
  `emit --port` + `-DM0_ARM_PORT=ON`) : pixels, EEPROM et `media.tsv` (images,
  audio) identiques au fidèle ; 6 frontières VBlank comparées :
  cycles, exceptions, CPSR et r0–r14 identiques, r15 diffère sur les 6 trames
  (point d'arrêt différent), 57 octets de SDRAM diffèrent (pile/état
  transitoire). `executed=8 004 960` fidèle contre `3 786 944` port,
  `fallback=0` et `exceptions=0` des deux côtés. Coût hôte mesuré par
  `perf stat -e instructions:u` avec hachage média : fidèle
  `7 213 293 105` instructions en `0,675 s` (901,1 instr./pas invité) contre
  port `298 863 578` instructions en `0,0656 s` (78,9 instr./pas) ;
  ×24,1 d'instructions hôte et ×10,3 de temps écoulé.
- **GP32 j59, trames 1800–2200** (état 1800, `pinball-hle.txt` complété) :
  `533 664 000` pas fidèle contre `139 525 112` port, zéro repli/exception ;
  cycles par VBlank identiques sur les 400 trames ; EEPROM identique et aucun
  écart de nombre de couples stéréo. Divergence connue du port sans comptage
  de cycles : audio dès la trame 1810 (336 trames), images dès 1811 (383
  trames), CPSR/r0–r14 à partir de 1811–1812, SDRAM différente de 102 353
  octets. Rappel de la cause mesurée à l'étape 3 : même grille matérielle de
  timers (période 67 584 cycles) mais 234 échéances traitées par source dans
  le fidèle contre 237 dans le port sur 12 trames. Coût hôte : fidèle
  `470 741 726 820` instructions en `36,68 s` (882,1 instr./pas) contre port
  `21 606 704 620` instructions en `1,919 s` (154,9 instr./pas) ;
  ×21,8 d'instructions hôte et ×19,1 de temps.
- **GP32 autres jeux ZPK** (extraits hors dépôt dans `/tmp`, état 10 puis
  trames 11–40) :
  - `Dyhard (eng)` : images finales identiques, audio et EEPROM identiques,
    248 fichiers de carte SmartMedia identiques ; images différentes sur les
    seules trames 21–25 (transition), SDRAM différente de 83 298 octets ;
    `20 012 400` pas fidèle contre `13 000 684` port, zéro repli/exception ;
    coût hôte `82 580 121 458` instructions en `13,73 s` contre
    `69 948 836 407` en `6,88 s` (×2,00 de temps).
  - `Dungeon and Guarder (eng)` : images finales, audio, EEPROM et 99 fichiers
    de carte identiques ; images différentes sur les trames 18–21 seulement,
    SDRAM différente de 110 134 octets ; `13 341 600` pas contre `8 230 393`,
    zéro repli/exception ; coût hôte `102 356 366 802` instructions en
    `9,56 s` contre `92 679 847 538` en `8,82 s`.
- **GBA** : `test_waits.py` et `test_gba_waits.py` rc=0 (fixtures ARM, Thumb,
  code modifiable et DMA/HBlank) ; `gba_video_choice.py` : `gba video choice:
  ok` (zéro écart soft/Vulkan/compare). Fixture vidéo `fix_gba_video.gba`
  rendue amorçable par en-tête temporaire et rejouée 24 trames en port : son
  identique (`52 016` octets), trames PPM 2 à 24 identiques, seule la trame 1
  diffère de 33 octets (11 pixels, transitoire d'amorçage) ; `585 299` pas
  port contre `338 202` fidèle, `interpreted=0` ; coût hôte
  `243 234 483` instructions en `0,0218 s` contre `153 176 591` en
  `0,0169 s` (×1,59 d'instructions hôte et ×1,29 de temps).
- **Limites restantes** : un seul jeu GP32 historique de référence (`Pinball
  Dreams`) plus deux ZPK validés en profondeur et un quatrième seulement
  amorcé ; l'archive `Little Wizard` n'a pas été validée (quota `/tmp`) ;
  écarts transitoires d'images sur transitions/amorçage ; SDRAM non identique
  au bord de trame ; divergence j59 par coalescence d'IRQ de timers ; accès
  directs et fonctions feuilles limités comme aux étapes 4–5 ; le coût hôte
  reste élevé sur les ZPK (jusqu'à ~5 400–11 300 instructions hôte par pas
  invité, réduction à poursuivre) ; les fixtures GBA ne testent pas d'écriture
  persistante de sauvegarde.
- Les artefacts Saturn non suivis à la racine et dans `docs/platform/saturn/`
  restent sans rapport : ne pas les toucher ni les commiter.

**Étape 7 livrée (27 décembre 2026)** :

- m0boy `86d78b47` : les fonctions formées ARM/Thumb couvrent désormais les
  appels directs internes, les boucles rétroactives bornées (soupape
  `port_spins`), `MUL`/multiplications longues, `LDM/STM` et les transferts
  simples conditionnels, avec garde code/état/budget et repli sur l'aiguilleur.
  Les formes non prouvées (indirects, SWI/coprocesseur, `LDM/STM` avec base
  dans la liste et writeback, mode utilisateur) restent à l'aiguilleur. En
  mode port GP32, les attentes HLE de flip/palette avancent directement jusqu'à
  l'événement d'affichage au lieu d'exécuter un SWI par cycle simulé ; le
  modèle fidèle reste inchangé.
- memscan `530c41ff` : fixtures GP32 (appels internes, boucles et soupape,
  MUL, LDM/STM, STM avec PC, transferts conditionnels, garde en échec) et GBA
  `multi.gba` (ARM/Thumb avec appels internes, boucles, MUL/LDM/STM,
  comparaison IWRAM/images/son).
- Validation : 21/21 tests m0boy ciblés, 10/10 tests memscan ciblés,
  `test_waits.py` et `test_gba_waits.py` rc=0 ; j58 601–606 identique au fidèle
  (3 790 202 pas port contre 8 004 960), j59 1800–2200 sans repli avec la
  divergence connue de timers (127 515 567 pas contre 533 664 000) ; `Dyhard`
  et `Dungeon and Guarder` gardent images finales, audio, EEPROM et carte
  identiques avec les mêmes écarts transitoires. Les mesures `perf` des ZPK
  de l'étape 6 sont corrigées : elles incluaient le processus Python de
  synchronisation de carte (≈64,3 Md instructions fixes). Sur image `.smc`
  directe et hachage média : `Dyhard` `16 447 322 176` / `1,302 s` fidèle
  contre `1 051 392 151` / `0,2066 s` port (×15,6) ; `Dungeon and Guarder`
  `15 658 171 122` / `1,249 s` contre `1 148 146 995` / `0,2195 s` (×13,6).
- Limites restantes : formes indirectes/SWI/coprocesseur et LDM/STM avec base
  dans la liste et writeback non formées ; j59 diverge par coalescence d'IRQ
  de timers ; écarts transitoires d'images et SDRAM non identique ;
  `Little Wizard` non validé (quota `/tmp`) ; fixture GBA d'écriture
  persistante de sauvegarde absente.

**Étape 8 validée (28 décembre 2026)** :

- `Little Wizard (eng).zpk` (archive extraite hors dépôt, état 10, trames
  11–40, image SmartMedia `.smc` directe car la synchronisation FAT de la
  carte répertoire échoue après les écritures du jeu) : pixels, audio, EEPROM,
  `media.tsv` et `card.hash` identiques sur 30 trames, SDRAM différente de
  19 octets seulement, état final registres/CPSR identique ; cycles et
  exceptions VBlank identiques, 6 lignes VBlank transitoires sur
  CPSR/r0–r14. Fidèle `20 012 400` pas contre port `7 065 935`,
  `fallback=0`/`exceptions=0`. `perf stat -e instructions:u` avec hachage
  média : fidèle `12 447 169 465` instructions en `0,9819 s` contre port
  `1 114 988 402` en `0,2390 s` (×11,2 instructions, ×4,1 temps).
- Limites restantes : synchronisation de carte répertoire FAT à contourner par
  image `.smc` directe pour ce jeu ; formes ARM/Thumb non modélisées ;
  divergence j59 par coalescence d'IRQ de timers ; écarts transitoires
  d'images des autres jeux et SDRAM non identique ; fixture GBA d'écriture
  persistante de sauvegarde absente.

**Architecture actuelle de deepeel** :

- GP32 : `deepeel_gp32` prend le runtime de `../m0boy/targets/gp32/runtime`,
  désormais à jour (audio DMA fidèle par défaut, attente native bornée aux
  tours complets, boucle à cheval sur deux lignes de cache).
- GBA : `deepeel_gba` compile `m0boy_machine` (runtime de `../m0boy`) avec
  `GBA_VIDEO_CAPTURE=1`, et ajoute depuis `../m0boy` `gba_capture.c`,
  `m0_vcapture.c`, `m0_vk.c`, `m0_vk_swapchain.c` et les shaders précompilés
  quand `BUILD_GBA_VULKAN=ON`. Plus aucune copie vendoriée ne diverge.
- Vidéo GBA : `--video soft|vulkan|compare` (`DEEPEEL_GBA_VIDEO` en secours),
  `BUILD_GBA_VULKAN=ON` dans le `build/` courant. `video_machine`,
  `gba_capture_attach_bus` et la capture active sont des singletons ;
  `gba_clone` crée une instance sans `video_setup`. Le mode GPU n'est donc
  validé qu'à `--jobs 1` : les clones multi-travailleurs restent en logiciel.

### État vérifié le 27 décembre 2026

**GBA** :

- Exploration : machine `DpMachine`, pages de 1 Kio, provenance du code copié
  en RAM vers la cartouche, BIOS HLE ou réel, multiboot, TAS VBM/BK2,
  `--ram-profile`, instantanés autonomes, fourches d'IRQ et pavé.
- Natif temporaire : `gba_native.cpp` / `gba_native_emit.cpp` compilent ALU,
  branches ARM/Thumb et blocs à la volée ; `gba_native_check` compare au cœur
  sur programmes aléatoires ; `M1`, `M2`, `A1`–`A4` sont dans le journal. Ce
  n'est pas encore le portage natif : les compteurs et le coût par pas restent
  dans le modèle fidèle.
- Vidéo V1–V35 : commitée (`a0a457ff`), sources du runtime dans m0boy, patches
  historiques dans `tools/gba_profile/`. `soft` est le défaut ; `vulkan`/
  `compare` sont explicites ; V23 reste expérimental et non activé en lecture ;
  le cache de tuiles V30 est rejeté (+27,13 %), les listes actives (−0,048 %)
  et SIMD SSE2 (−0,951 %) restent sous macro. V35 garde SDL par défaut : la
  composition GPU et l'attente de présentation dominent sur les trames lentes.
- Port ARM (`--gba-port`, `M0_ARM_PORT`) : le C généré ne contient plus
  `gba_idle`, `g->now +=`, `gba_rom_run` ni le débit de fetch ; les attentes
  Thumb invariantes (`thumb_poll` stable) et ARM (`arm_poll`, demi-mot, mot
  ou octet) lisent l'échantillon puis avancent directement au prochain
  événement matériel (`gba_port_wait`) ; les boucles itérées Thumb et ARM
  (`thumb_poll`/`arm_poll` non invariants) s'exécutent en C sans fetch avec
  une soupape à 4096 tours et `gba_port_backedge` (4096 retours sans horloge)
  qui fait avancer le prochain événement ; les accès machine restent comptés
  par `gba_memory`/`gba_access`. Un délai logiciel n'est pas exact en mode
  port ; VBlank/HBlank sont atteints par le prochain événement du scheduler.
- Limites GBA : capture GPU mono-machine (`--jobs 1`), fixture synthétique
  `fix_gba_video.gba` en mode 3/HBlank/DMA/pavé (modes 0 à 5 et effets
  couverts par les tests m0boy amont), mesures V5/V28 sur cartouches réelles
  faites avec l'archive `4c71848e` et non rejouées ici ; les attentes en RAM
  restent sur le chemin traduit ordinaire (`arm_poll`/`thumb_poll` portés
  seulement en ROM), et la synchronisation HBlank/VBlank est celle du
  prochain événement matériel, pas un ordonnanceur de ligne dédié.

**GP32** :

- Exploration : ARM920T + S3C2400X01, 170 entrées du registre (test
  `core_gp32` : 170/170), 32 sources d'IRQ, image de SDRAM après sonde, HLE ou
  BIOS réel, carte SmartMedia, instantanés `shots` PNG, références statiques,
  sessions aléatoires/attract. Pas de film TAS pour cette console.
- Référence de portage : j58 et j59 sont dans `origin/master` et
  `m0boy origin/main` (attentes ARM stables invariantes avec phase et tours
  complets, boucle à cheval sur deux lignes de cache, parcours HLE direct
  Pinball Dreams 1800–2200, 400 VBlank, 173 719 couples stéréo, EEPROM et SDRAM
  concordants, audio DMA relu à son échéance). Ces validations sont désormais
  dans l'arbre local après `cf1dd374` et la mise à jour m0boy.
- Port ARM (`--gp32-port`, `M0_ARM_PORT`) : `EXECUTE`, `compact_loop`,
  `run_ready` et `local_run` ne débitent plus `run->budget` ; l'attente ARM
  stable invariante (`poll_loop`) rend `run->wait_span` sans compter de tours
  et le scheduler avance au prochain événement ; les lectures doubles
  (`paired_poll`) rendent aussi leur `wait_span`, et les boucles itérées
  (`poll_loop` non invariant) s'exécutent en C sans fetch avec soupape à 4096
  tours ; un accès périphérique MMIO coûte 16 cycles prélevés sur l'enveloppe
  du prochain événement (`m0_arm_port_run`, `port_device_access` dans
  `arm920t_v4t.inc`, sans entrée dans l'état sérialisé). Le scheduler
  `s3c2400_run` initialise `idle_budget` avant le code porté et continue de
  compter le coût du dernier pas/interpréteur. Les délais logiciels ne sont
  pas exacts en mode port : le modèle fidèle reste la référence.
- Limites GP32 connues : horloges approximatives, USB/MMC/UART/SPI sans pair
  complet, lancement direct avec BIOS réel bloqué sur certains titres,
  écriture carte au démarrage (Her Knights en lecture seule), services HLE
  inconnus listés en fin de rapport. Seul `Pinball_Dreams.fxe` est extrait
  dans `roms/gp32/` (`gdlTest.fxe` est une application de test ; Her Knights
  n'est qu'en archive) : il manque un second parcours jouable direct pour
  l'étape 6. En mode port, les accès périphériques comptent un forfait de
  16 cycles (pas le coût matériel exact), et un délai logiciel n'est pas
  reproduit à sa durée fidèle.

**Commandes et résultats vérifiés** :

```sh
ctest --test-dir build -R '^(arm_isa|core_gp32|core_gba|core_outputs|gba_video_choice|gp32_regs_parity|gba_regs_parity|arm_poll|gba_native_check|gba_live_native)$' --output-on-failure
python3 -B tools/gp32_profile/test_waits.py /tmp/opencode/gp32-audit2/emit /home/m/dev/m0boy/targets/gp32/runtime
python3 -B tools/gp32_profile/test_gba_waits.py /tmp/opencode/m0boy-build/bin/m0recomp
ctest --test-dir /tmp/opencode/m0boy-build -R '^(gba_capture|gba_video|gba_ring|gba_read_resize|gba_mode3_2x|gba_vulkan|gba_lcd|gba_bus|gba_sequence|gba_parts|gba_devices)$' --output-on-failure
```

Résultats : **10/10** tests ciblés memscan (`core_outputs` compris),
**11/11** tests GBA m0boy (dont `gba_vulkan`, `gba_ring`, `gba_capture`,
`gba_mode3_2x`), `test_waits.py` et `test_gba_waits.py` passés avec leurs
variantes port (C généré sans débit de cycles ; images et son identiques au
fidèle sur les fixtures ARM/Thumb ; `port_exits.c` vérifie l'attente
invariante, la boucle sur registres, `paired_poll`, la boucle itérée, le
forfait MMIO de 16 cycles, l'état sérialisé compatible et la soupape).

Sur Pinball Dreams en HLE direct, checkpoint trame 10 puis trames 11–20
(START+A 12 trames sur 50), le port GP32 donne les mêmes pixels et le même
`media.tsv` (images, audio, EEPROM) que le fidèle, avec 170 912 pas au lieu
de 13 341 600. Validations longues de l'étape 3 :

- **j58, trames 601–606** : pixels, EEPROM et `media.tsv` (images, audio)
  identiques au fidèle ; cycles par VBlank identiques (1 334 160) ; 3 786 944
  pas au lieu de 8 004 960, zéro repli et zéro exception ; la SDRAM diffère
  de 53 octets (pile/état transitoire au bord de trame).
- **j59, trames 1800–2200** : 139 525 106 pas au lieu de 533 664 000, zéro
  repli et zéro exception ; cycles par VBlank identiques ; EEPROM identique et
  même nombre de couples stéréo (173 719). Les images restent identiques
  jusqu'à la trame 1810 incluse, mais l'empreinte audio diverge dès la trame
  1810 et les images dès 1811 (383 trames sur 400 diffèrent ensuite), avec
  une SDRAM différente dès la trame 1801. Cause vérifiée : la grille
  matérielle des timers est identique (période 67 584 cycles, mêmes dates
  `set_irq`), mais le fidèle ne traite que 234 interruptions de chacune des
  sources 10 et 11 sur 12 trames (1801–1812) contre 237 pour le port : les
  sections critiques/handlers du fidèle coûtant des cycles, ses bits en
  attente se regroupent, alors que le port, dont le code coûte zéro cycle,
  traite chaque échéance. Les compteurs dérivés des timers prennent 3 unités
  d'avance et le fondu du menu démarre une trame plus tôt. C'est une limite
  du modèle sans comptage de cycles, pas une attente manquée.

Étape 4 : les tests `ctest` ciblés m0boy passent **20/20** (12 GBA dont
`gba_fixed`, 8 cœur/GP32 dont `s3c2400`), les 10 tests ciblés memscan passent,
et `test_waits.py` / `test_gba_waits.py` passent avec leurs assertions sur le
C généré. Le mode fidèle par défaut reste inchangé (spécialisation émise
seulement avec `--gba-port`/`--gp32-port` ou `M0_ARM_PORT`).

Étape 5 : les tests ciblés m0boy restent **20/20**, memscan **10/10**, et
`test_waits.py` / `test_gba_waits.py` passent avec les assertions sur les
fonctions C générées, les appels directs, les gardes et les replis. Rejeu port
GP32 j58 601–606 : pixels, EEPROM et `media.tsv` identiques, 3 786 944 pas,
zéro repli.

**Errata documentaires** : les sections historiques de ce plan gardent des
cases `[ ]` pour j53–j56 et la phrase « les films TAS essayés se
désynchronisent » alors que le journal GBA du 24 décembre documente Minish Cap
6214M rejoué en entier et que la référence GP32 marque j56–j59. Le journal GBA
garde aussi la mention historique « multiboot pas encore accepté » (section
0.612.0) contredite par la section 0.614.0. `HISTORIQUE.fr.md` n'a pas encore
reçu M1/V1–V35 ni GP32 j57–j59. Ne pas s'appuyer sur ces lignes anciennes.

### Prochaine action vérifiable

**Étapes A, B, 3, 4, 5, 6, 7 et 8 terminées dans le périmètre disponible.** Le
portage ARM (`M0_ARM_PORT`) ne compte plus les cycles, porte les attentes
ARM/Thumb et GP32, tarife les accès MMIO GP32, propage les constantes vers les
périphériques directs, forme les fonctions ARM/Thumb avec appels internes,
boucles, MUL, LDM/STM et transferts conditionnels gardés, et avance directement
aux événements d'affichage pour les attentes HLE GP32, tout en conservant
l'aiguilleur résiduel. La validation des étapes 7–8 couvre Pinball Dreams
j58/j59, `Dyhard`, `Dungeon and Guarder` et `Little Wizard`, les fixtures GBA
ARM/Thumb/DMA et la fixture vidéo ; les mesures `perf` des ZPK et de Little
Wizard excluent désormais la synchronisation Python de carte.

**Prochaine étape vérifiable** : ajouter une fixture GBA d'écriture
persistante de sauvegarde (elle manque encore au port) et comparer le fichier
de sauvegarde et les images/sons fidèle/port. Backlog non bloquant : formes
ARM/Thumb encore non modélisées (indirects, SWI/coprocesseur, LDM/STM avec
base dans la liste et writeback), synchronisation FAT de carte répertoire pour
Little Wizard (l'image `.smc` directe est validée), réduction du coût hôte
restant, divergence j59 par coalescence d'IRQ de timers, filtre V23, mode HD
affine et capture GPU multi-travailleurs.

### Rituel de mise à jour

1. Au début : lire ce contexte, comparer les révisions locales aux références
   distantes, vérifier l'absence de travail non commité à préserver, puis lancer
   les contrôles ciblés.
2. Traiter une seule étape par session ; ne pas élargir le périmètre pendant
   une compaction.
3. En fin d'étape : consigner date, révisions exactes, commandes, entrées,
   résultats, premier écart et limites dans le journal concerné (`JOURNAL.fr.md`
   pour GBA/GP32 ou `ARMv4T.fr.md` pour le cœur et le portage), cocher seulement
   les jalons démontrés avec lien vers la preuve, puis réécrire cette section
   (état, prochaine action vérifiable).
4. Commiter par chemins explicites avec signature (`Co-Authored-By: ...`),
   synchroniser `memscan/master` et `m0boy/main` avec `git pull --rebase` avant
   de pousser, puis s'arrêter pour permettre le clear.

---

**GP32 — démarrage direct obligatoire.** Charger le jeu en HLE, sans yAnl,
sans navigation dans un lanceur et sans état hérité d’un firmware.
Les anciens parcours et leurs chiffres sont archivés. Suivre le
[protocole direct](ARMv4T.fr.md#jalon-56) pour toute nouvelle mesure.

## Reprise du 27 décembre 2026

Travailler sur `memscan/master` et `m0boy/main`. Synchroniser les deux dépôts
avec `git pull --rebase` avant de pousser. Claude travaille aussi sur ces branches.
Lire les [méthodes de portage](../../RECOMPILATION-PORTAGE.fr.md), le
[modèle fidèle](../../RECOMPILATION-MODELE-SATURN.fr.md) et le
[journal du jalon 57](ARMv4T.fr.md#jalon-57).

**Consigne du propriétaire, prioritaire sur les anciennes consignes de poursuite**
— traiter une seule étape par session. À la fin de chaque étape, mettre à jour
ce plan et le journal ARMv4T, consigner les commandes, les résultats et les
écarts, commiter par chemins explicites avec signature, synchroniser, pousser
puis **s’arrêter**. Après un clear ou une compaction, repartir de ce dossier.
La compaction en cours d’étape ne change pas le périmètre.

### Ordre de reprise ARM

0. [x] Partager le départ de campagne GBA et GP32 entre processus
   (deepeel `291aa63c`). Pour un essai de campagne, relever la publication
   de `start.state` et le lancement d’un enfant aléatoire avec `--from-state`.
1. [x] Produire dans les projets AOT la liste des branches arrière directes.
   Introduire l’attente événementielle optionnelle sur les formes invariantes
   déjà reconnues. Garder la compilation fidèle par défaut. Voir le jalon 54.
2. [x] Analyser les attentes restantes. Croiser
   `ARM_WAIT` avec les fréquences et les adresses de lecture observées.
   Séparer les boucles de calcul, les temporisations et les lectures répétées
   sans effet de bord. Contrôler le son, les sauvegardes et les images par trame GP32. Vérifier
   les boucles Thumb GP32, ARM GBA et le code en RAM. Ajouter une fixture
   par forme, y compris modification du code et IRQ au bord de l’événement.
   Publier le nombre de sites effectivement pris et les replis par motif.
   Voir le jalon 55. Les deux départs GP32 sont archivés.
3. [ ] **Étape du portage** — retirer le comptage des cycles du
   code traduit sur les chemins prouvés. Le [jalon 57](ARMv4T.fr.md#jalon-57)
   regroupe les décomptes du modèle fidèle et conserve le coût de chaque tour.
   Même activée, l’option `M0_ARM_PORT_CLOCK` laisse cette étape ouverte.
   - [x] [Jalon 58](ARMv4T.fr.md#jalon-58) : les attentes ARM simples
     invariantes GP32 rendent la main à l’ordonnanceur sans décaler la phase
     de boucle ni traverser un événement ; une boucle à cheval sur deux lignes
     de cache est reconnue. Le rejeu direct 601–606 concorde (VBlank, images,
     son, EEPROM, SDRAM).
   - [x] [Jalon 59](ARMv4T.fr.md#jalon-59) : parcours HLE direct
     [pinball-hle.txt](pinball-hle.txt) jusqu’à la table « IGNITION » et
     « launch again ». La comparaison 1800–2200 concorde sur 400 VBlank, les
     images, 173 719 couples stéréo, l’EEPROM et la SDRAM ; le DMA audio relit
     la mémoire à son échéance par défaut. Restent les doubles lectures
     natives, les autres lectures temporelles, la synchronisation HBlank et
     la GBA.
   - Faire avancer le temps aux attentes explicites et aux lectures temporelles.
     Vérifier les IRQ aux attentes et aux retours de boucle. Synchroniser au
     VBlank par défaut et au HBlank pour les effets par ligne.
   - Garder le chemin fidèle pour les délais logiciels. Tester les boucles
     sans événement et les modifications du code en RAM.
   - Vérifier dans le C généré que les chemins portés ne débitent plus de
     cycles. Comparer images aux mêmes trames de jeu, son et sauvegardes
     avec le mode fidèle. Pour la GP32, établir un parcours de jeu HLE
     direct qui exécute effectivement les sites concernés.
4. [x] Propager les adresses constantes et appeler les périphériques
   directement. Vérifier largeur, alignement, miroirs et effets de lecture.
   Traiter les DMA immédiats et différés, leur fin et les IRQ, avec retour
   au bus fidèle pour les cas dynamiques.
5. [x] Former des fonctions depuis les entrées, appels et retours prouvés.
   Garder les registres en variables locales et les matérialiser aux sorties.
   Émettre des appels C directs avec gardes du code modifiable. Garder
   l’aiguilleur pour les destinations inconnues et réinjecter les manques.
   Livré pour les fonctions feuilles ARM/Thumb en mode port ; les appels
   internes, boucles et formes non supportées restent à l’aiguilleur.
6. [x] Valider le portage complet sur les deux parcours et d’autres jeux.
   Comparer les images par trame, le son, les sauvegardes, les IRQ, les
   replis et le coût hôte. Reprendre le chantier vidéo GBA séparé ci-dessous.
   Aucun second CPU de jeu à synchroniser dans ces deux cœurs ARM.
   Validé au 27 décembre 2026 sur j58/j59, deux ZPK et fixtures GBA ; limites
   et coûts consignés dans le contexte permanent et les journaux.

À chaque étape garder le cœur ARMv4T commun original et ses tests. Conserver
les ROMs hors dépôt. Les parcours réels mesurent l’outil sur l’hôte. Vérifier
les références avant de réutiliser un ancien correctif.

### Restes après la reprise du 27 décembre 2026

Les jalons 58 et 59 sont commités dans m0boy et memscan. Les éléments du plan
qui restent ouverts le sont pour les raisons suivantes :

- **Étape 3, retirer le comptage des cycles sur les chemins prouvés** : faite
  (`52141f4d`, `3becc9b7`, `db4ae7a3`, tests `940708a8`, `be93c3e5`) pour le
  mode explicite `M0_ARM_PORT` ; le modèle fidèle reste le défaut. Limites :
  les délais logiciels ne sont pas exacts, la synchronisation VBlank/HBlank
  suit le prochain événement matériel, et la coalescence des IRQ de timers
  diffère du fidèle (j59 diverge à la trame 1810, cf. ci-dessus).
- **Doubles lectures natives et autres lectures temporelles** : `paired_poll`
  et `poll_loop` itéré sont portés dans le mode `M0_ARM_PORT`, mais le saut
  natif événementiel `M0_GP32_NATIVE_WAIT` ne traite que les boucles simples
  stables ; les temporisateurs et autres registres temporels sans lecture LCD
  gardent le chemin fidèle. L’extrait 1800–2200 n’exécute aucun site `paired`.
- **Synchronisation VBlank/HBlank par défaut** : l’hôte reçoit toujours une
  trame au VBlank et le port s’arrête au prochain événement matériel (ligne
  LCD, timer, DMA), mais il n’y a pas encore d’ordonnanceur de ligne dédié
  pour les effets par ligne ; `M0_GP32_NATIVE_WAIT` reste une option.
- **Étape 4 (adresses constantes, périphériques directs, DMA)** : faite
  (`197205c1`, tests `55342087`) en mode `M0_ARM_PORT` ; les transferts simples
  ARM/Thumb à adresse constante atteignent directement mémoire et registres,
  les DMA immédiats/différés, leur fin et leurs IRQ passent par les mêmes
  fonctions périphériques exactes, et tout cas dynamique (MMU, observateurs,
  non aligné, ROM/sauvegarde, tampon d'écriture, garde en échec) retombe sur le
  bus fidèle. Limite : pas encore de propagation inter-blocs au-delà des
  littéraux/ALU, ni de transferts multiples LDM/STM spécialisés.
- **Étape 5 (fonctions C, registres locaux)** : faite (`c7896789`, tests
  `780982d2`) en mode `M0_ARM_PORT` pour les fonctions feuilles acycliques
  ARM/Thumb appelées par `BL`/paire `BL`, avec registres locaux, appels C
  directs gardés et repli sur l'aiguilleur si le code change ou si la forme
  n'est pas supportée. Limites : les fonctions avec appels internes,
  indirects, boucles, `LDM/STM`, multiplication, coprocesseur, SWI ou autre
  forme non modélisée restent entièrement sur l'aiguilleur ; les appels
  indirects et les entrées hors cibles de `BL` ne sont pas dirigés.
- **Étape 6 et autres jeux** : validée au 27 décembre 2026 sur j58/j59,
  `Dyhard (eng)` et `Dungeon and Guarder (eng)` (images/son/EEPROM/carte),
  fixtures GBA ARM/Thumb/DMA et vidéo, avec mesures `perf`. Limites restantes :
  Little Wizard non validé (quota `/tmp`), écarts transitoires d'images sur
  transitions/amorçage, divergence j59 par timers, coût hôte élevé sur les ZPK
  et absence de fixture GBA d'écriture de sauvegarde persistante.
- **Étape 7 (fonctions étendues, attentes HLE, coût hôte)** : en
  `M0_ARM_PORT` (`86d78b47`, tests `530c41ff`), les fonctions ARM/Thumb
  couvrent appels internes, boucles, MUL, LDM/STM et transferts conditionnels
  avec repli aiguilleur ; les attentes HLE GP32 avance directement à
  l'événement d'affichage. Mesures `perf` ZPK corrigées du processus Python de
  carte (image `.smc` directe) : `Dyhard` ×15,6 instructions et ×6,3 temps
  contre le fidèle, `Dungeon and Guarder` ×13,6 et ×5,7 ; tests 21/21 m0boy,
  10/10 memscan, scripts rc=0. Limites : formes non modélisées, j59 par
  timers, écarts transitoires, Little Wizard et sauvegarde GBA à compléter.
- **GBA** : les fixtures `test_gba_waits.py` et `test_gba_native.py` passent ;
  le mode `--no-pixels 1` a été ajouté (origines affines extraites et
  conservées, dates/état/son inchangés) pour le profil. Le plan Vulkan GBA
  demande d’abord des mesures sur les cartouches commerciales listées dans
  `GBA-VIDEO.fr.md`, absentes de `m0boy/roms/gba` dans ce dossier ; le profil
  réel, les captures par ligne et les shaders ne peuvent pas être validés ni
  mesurés sans elles. La réduction ARM restante sur GBA exige aussi ces
  parcours longs.
- **Point au propriétaire** : le choix du parcours et des observateurs pour
  le nombre d’instructions hôte par instruction ARM reste ouvert ; il est
  désormais possible sur le parcours direct du jalon 59, mais aucune consigne
  écrite ne fixe encore ce protocole.

**Repères antérieurs** — lire d’abord [Priorité — une véritable recompilation native](#priorité--une-véritable-recompilation-native),
puis le [bilan des séquences natives](ARMv4T.fr.md#jalon-53-en-cours--séquences-natives-et-échéances-matérielles). Ces consignes remplacent les anciennes listes de reprise.

Écrit le 23 décembre 2026 par Claude à la demande du propriétaire, après lecture du
[journal ARMv4T](ARMv4T.fr.md) (jalons 1 à 38) et du code publié. Ce fichier donne l'**ordre
de travail** ; le journal garde les preuves. L'agent qui avance coche ici et consigne là-bas.
Un point qui se révèle faux se corrige ici, avec la mesure qui le montre.

## Reprise vidéo et performances ARM — 26 décembre 2026

- [x] Doubles attentes GP32, cache des écritures, préchargement groupé GBA
  et réduction des passes du PPU logiciel (m0boy `0a3b054`).
- [ ] Suivre le [plan GBA Vulkan](../gba/PLAN-GBA-VULKAN.fr.md) en commençant par
  le profil AOT et la séparation des événements LCD du calcul des pixels.
- [ ] [Réduire le coût ARM restant](../gba/PLAN-GBA-VULKAN.fr.md#réduction-restante-hors-vidéo)
  sur les deux plateformes et refaire les mesures du journal.

## But et mesure

Une vraie recompilation : le binaire exécute du C issu du programme, sans décoder ni appeler
un pas générique par instruction. Chaque étape de l'AOT publie trois nombres, sur un parcours
fixe (Pinball Dreams, nouveau parcours HLE à établir au-delà du démarrage) :

- instructions hôte par instruction ARM émulée (`perf stat -e instructions:u`) ;
- part des instructions exécutées hors du C spécialisé (repli et gestionnaires génériques) ;
- état final (registres, CPSR, SDRAM, image) identique à celui du cœur commun.

Sans ces nombres, « spécialisé » ne dit rien du gain.

## Priorité — une véritable recompilation native

**Consigne du propriétaire, 26 décembre 2026, après le jalon 52.**

> la priorité est une véritable recompilation native => comme si les auteurs
> originaux avaient porté le jeu depuis les sources ;
> le nombre d'instructions x86 par instruction ARM DOIT être minimal ;
> il ne doit PAS y avoir de repli => du repli, c'est de la couverture découverte
> et à recompiler.

Lecture de l’agent, à corriger ici si elle trahit la consigne :

- Un pas au cœur commun n’est pas un état stable : c’est du code qui vient
  d’être découvert, il est enregistré puis compilé. Rejouer une couverture
  déjà connue ne doit laisser aucun pas interprété.
- Toute l’ISA exécutée doit être émise, pas seulement l’ALU et les branches.
  Les jalons 51 et 52 (une fonction par instruction, appel par pointeur,
  seuil de 64 visites, instructions laissées au cœur, table qui sature) sont
  une étape, pas la cible : [mesure du jalon 52](ARMv4T.fr.md#jalon-52--branches-natives-et-cache-par-machine).
- La mesure reste celle du [But et mesure](#but-et-mesure). Le modèle est la
  région en C du jalon 45 : registres en variables locales, sauts internes
  en `goto`, 58,84 instructions hôte par pas sur GP32.
- Le natif garde ce que le noyau doit observer (les deux issues des
  conditions, IRQ, DMA, événements, accès, copies, budgets : cahier des
  charges du jalon 50). Un bloc s’arrête là où le noyau doit regarder, aux
  événements et aux points de fourche, pas à chaque instruction.
- Point à préciser avec le propriétaire : sur quel parcours se lit le nombre
  d’instructions hôte par instruction ARM dans deepeel, observateurs du noyau
  activés ou non.

## Contrat GP32 actualisé

Le CPU exécute chaque instruction, y compris les attentes. L’hôte reprend
la main au début du VBlank. Les régions et les sauts directs suivent le
modèle Saturn. Le décompte par bloc prévu initialement en A.5 est retiré.
Une comparaison doit désormais vérifier aussi l’égalité des nombres de pas
et l’absence de pas sautés. Voir les [preuves](ARMv4T.fr.md#jalon-39--profil-gp32).

## État initial au jalon 38

- Le cœur commun remplace les anciens interpréteurs (jalons 22 et 23). C'est acquis.
- `recompiler/src/system/gp32_aot.cpp` émet des pages où chaque instruction passe par `STEP`
  ou `COLD`. Une partie de Thumb et de l'ALU est spécialisée. Le reste passe par `gp32_arm` et
  `gp32_thumb`, qui partent encore du mot d'instruction (`arm920t_aot.inc`).
- Deux générateurs (C++ et Python) doivent rester identiques : chaque jalon est écrit deux fois.
- GBA : bus, LCD (compteurs), IRQ et délais Game Pak. Ni image, ni temporisateurs, ni DMA,
  ni son, ni BIOS, ni jeu lancé.

## Ordre de travail

### A. Mesurer, puis finir la recompilation ARM (prioritaire)

1. [x] Mesure de départ avec les trois nombres ci-dessus, et liste des gestionnaires génériques
   triés par nombre d'exécutions. Traiter les suivants dans cet ordre, pas par famille d'encodage.
2. [x] Garder un seul générateur, le C++, et retirer l'émission Python.
   Le lanceur Python compile le pilote C++17 et lui transmet les arguments (jalon 43).
3. [x] Déplacer l'émission des instructions dans `recompiler/src/cpu/armv4t/`, comme
   `recompiler/src/cpu/m68k/` : la GP32 et la GBA doivent partager cet émetteur.
4. [x] Transferts ARM et Thumb simples et multiples, multiplications, BL.
5. [x] Une fonction C par région plutôt qu'un répartiteur par page : registres en variables
   locales, drapeaux calculés seulement s'ils sont lus, sauts internes en `goto`, contrôle du budget après
   chaque instruction. Le découpage s’inspire de `saturn_emit_port`.
   Le jalon 45 garde les résultats en variables locales sur les suites d'opérations entre registres, branchement
   direct final compris, dans une ligne du cache d'instructions : 123,13 instructions hôte par pas sur Pinball Dreams,
   contre 246,30 au jalon 44. Sans MMU ni cache (jeux lancés en HLE), le code est lu directement en RAM : Her Knights
   passe de 28,7 (interprété) à 84,5 millions d'instructions par seconde. Optimisation possible, non faite : étendre les suites aux accès mémoire
   et aux bits NZCV inutilisés, dont l'élimination dépend du compilateur hôte.
6. [x] Accès RAM directs quand la traduction est connue, chemin complet sinon. Les fautes, les
   IRQ et le code modifié doivent garder un repli exact vers le cœur commun.
7. [x] Journal des adresses exécutées hors du C, réinjectable à la génération suivante.

### B. GBA : obtenir une première image

L'ordre vise un jeu visible, pas la perfection au cycle. Au-delà du jalon 38, les délais fins
attendent qu'un programme réel en dépende.

1. [x] Quatre temporisateurs (cascade, IRQ) et quatre canaux DMA (immédiat, VBlank, HBlank).
2. [x] Manette (KEYINPUT, KEYCNT) et HALT.
3. [x] Services BIOS en C (HLE), sans octet du BIOS : attente d'interruption, division, copies,
   décompressions, affines. `--bios FICHIER` garde le vrai BIOS comme témoin.
4. [x] Rendu par ligne : modes 3, 4 et 5, puis fonds texte, objets, fonds affines, fenêtres
   et mélanges.
5. [x] Hôte sans fenêtre (captures PPM, entrées rejouées), puis fenêtre dans la pile de rendu commune.
6. [x] Sauvegardes SRAM, Flash et EEPROM.
7. [x] Son : DMA A/B, puis les quatre canaux hérités de la Game Boy, en réutilisant l'existant.
8. [x] File de prélecture et délai du contrôleur d'IRQ, avec les suites publiques comme témoins.

État au 24 décembre 2026 : scores des suites publiques, aux attendus relevés sur console, et écarts restants dans
`docs/platform/gp32/ARMv4T.fr.md` de m0boy. Limite connue : les films TAS essayés se désynchronisent avant la fin.

### C. GBA dans deepeel et dans m0recomp

1. [x] Machine `gba` dans deepeel : registres, cartouche, fourches et sorties pour la
   recompilation, avec les techniques de [COUVERTURE.fr.md](../../COUVERTURE.fr.md).
2. [x] Projet GBA dans m0recomp sur l'émetteur de A.3.
3. [x] Comparaison interprété / natif sur plusieurs jeux : mêmes pas, état, images et son sur la suite 240p
   (9 000 trames), Super Mario Advance 2 (12 000) et A Link to the Past (19 005, 0,0019 % interprété).

### D. GP32 : jouable sur la console

1. [x] Mesures sur hôte de A, puis binaire AKA : construit et exécuté dans l'émulateur seulement, à 20 % de la
   vitesse réelle. Aucun essai sur la console.
2. [x] Pas de division obligatoire dans le code destiné aux cibles sans division matérielle (`M0_GP32_DIVIDE=0`,
   mêmes états et même coût sur hôte, jalon 45).
3. [x] Un deuxième jeu que Pinball Dreams : Her Knights (GXB), 1,2 milliard d'instructions, même état final en
   natif et en interprété, 0,000 % interprété.

A et B sont indépendants. Commencer par A.1 à A.3, puis alterner. C attend A.3 et B.5.

## Règles de travail en parallèle

- Claude travaille sur la Saturn dans d'autres copies de travail. Ne pas toucher à
  `targets/saturn/`, à `docs/platform/saturn/` ni à `recompiler/src/cpu/m68k/`.
- Avant chaque publication : `git fetch`, rebase sur la branche distante, jamais de push forcé.
- Fichiers communs (`CMakeLists.txt`, projets de console) : petits changements, commit séparé.
- Commits par chemins explicites, signés par l'agent. Aucun BIOS, aucune ROM, aucune sortie
  de jeu dans les dépôts. Les émulateurs tiers servent de témoins, jamais de source de code.
- Un jalon = un changement mesurable. Regrouper les encodages voisins plutôt que publier un
  jalon par famille d'instructions.

### E. Suite ARM et vidéo GBA

1. [x] [Mesure du PPU et estimation Vulkan HD](../gba/GBA-VIDEO.fr.md).
   Garder le logiciel comme référence. Le rendu HD reste à prototyper.
2. [x] Éliminer le redécodage de MRS/MSR, SWI et MCR/MRC, vérifier les deux cibles.
3. [x] Ventiler les replis restants par PC et par cause avant de les traiter.

## Reprise après pause du 26 décembre 2026

Lire les jalons 46 à 48 du [journal](ARMv4T.fr.md). Consigne du propriétaire :
chaque pas interprété indique de la couverture à recompiler. Documenter et
commiter chaque avancée. Pour les arrêts, appliquer la consigne du 27 décembre en tête du plan.

1. Lire `/tmp/profile47.log`, `/tmp/profile47/native/counts`, puis
   `/tmp/profile47/report.txt` et `fallback.txt` quand le comptage est fini.
   Profil lancé avant la pause. Vérifier 850 VBlank, état, pas, taux hors C,
   compteur hôte et noter les résultats. Si nécessaire relancer depuis deepeel
   avec un dossier neuf, tant que les entrées externes sont disponibles :
   ```bash
   d=/tmp/tmp.gb7M8nTwIu
   CC=clang python3 -B tools/gp32_profile/profile_gp32.py "$d/bios" "$d/card" "$d/build/state1600" /tmp/gp39/inputs /tmp/profile47-reprise
   ```
2. Vérifier `/tmp/dp48build.log` et `/tmp/dp48tests.log` (compilation deepeel
   et CTest ciblé lancés). Relancer au besoin `cmake --build build --parallel 2 --target deepeel`
   puis `ctest --test-dir build -R 'gba|gp32' --output-on-failure`. Dans m0boy,
   le dernier m0recomp a été reconstruit. Repasser `CC=clang python3 -B tests/test_gba_native.py "$PWD/build/bin/m0recomp"`
   et `python3 -B tests/test_gp32_native.py "$PWD/build/bin/m0recomp" "$PWD"`.
3. Réinjecter les manques GBA sur parcours longs. Vérifier aussi les cartes
   issues de l'éclaireur et leur fusion. Aucun résultat à zéro sur un parcours
   ne garantit les autres. Ne pas modifier les travaux Saturn en parallèle.

## Reprise après le jalon 49

Le [journal](ARMv4T.fr.md#jalon-49--boucles-natives-jusquau-prochain-événement)
donne les nouvelles références, 58,84 instructions hôte par pas sur Pinball
Dreams et 79,53 sur Super Mario Advance 2. Les profils viennent des parcours
mesurés. Vérifier ensuite les cartes issues de l’exploration autonome et les
parcours longs, en particulier le rejeu complet de 6214M. La prélecture
créditée de BizHawk garde ses délais individuels.

## Reprise prioritaire — natif temporaire pendant l’exploration

**Consigne du propriétaire, 26 décembre 2026.** Dès qu’il dispose d’une
couverture minimale, deepeel **doit générer automatiquement un natif rapide
temporaire et s’en servir pour la suite de la même exploration**. La génération
du projet final et les mesures de rejeu hors ligne ne remplissent pas cette
obligation. La GBA doit à terme fonctionner sans fichier BIOS. Avancer en HLE
par défaut et garder le BIOS local comme témoin facultatif.

**Jalon 51 — première intégration GBA HLE sous Linux.** Voir les
[mesures et limites](ARMv4T.fr.md#jalon-51--natif-temporaire-gba).
Le basculement automatique fonctionne par instruction.

**Jalon 52 — branches natives et cache par machine.** Voir les
[contrôles, mesures et causes de l'absence de gain](ARMv4T.fr.md#jalon-52--branches-natives-et-cache-par-machine).
Parité sur fixture et sur The Minish Cap (HLE, BIOS, rejeu de 6214M) à un
travailleur ; à deux, le témoin lui-même n'est pas reproductible. Le natif
ne gagne rien encore : 10 % des pas en session ininterrompue, table de
16 384 sites saturée. La couverture reste prioritaire sur le temps. Ce
mécanisme est une étape : voir la [priorité](#priorité--une-véritable-recompilation-native).

- [x] Collecte commune aux clones, émission asynchrone des opérations ALU
  ARM et Thumb admissibles, publication et enrichissement en cours de parcours.
- [x] Comparaison sur fixture avec réécriture en RAM, deux travailleurs et
  reprise dans un autre processus.
- [x] Branches ARM (`B`, `BL`, `BX`) et Thumb (`B`, `Bcc`, `BL`, `BX`),
  changements de mode et remplissage du pipeline ; campagnes avec fourches
  et IRQ comparées au témoin.
- [ ] Jalon 53 — tout émettre : accès mémoire `LDR`/`STR` ARM et Thumb par
  l'émetteur commun, puis le reste de l'ISA exécutée (décalages, registres
  hauts, `PUSH`/`POP`, `LDM`/`STM`, produits, `MRS`/`MSR`, `SWI`), avec les
  observateurs, les cycles, le DMA et la détection des copies ROM→RAM du
  runtime. Aucune instruction laissée au cœur.
- [ ] Jalon 54 — zéro repli, coût minimal : un pas au cœur commun est une
  découverte, enregistrée puis compilée ; table des sites sans saturation ;
  blocs avec sorties aux événements et aux points de fourche, registres en
  variables locales ; instructions hôte par instruction ARM mesurées sur
  ROM réelle, compilation comprise, avec et sans natif.
- [ ] Jalon 55 — campagnes et travailleurs : portage des remontées Windows
  (`/run/media/m/Windows/nights/ms-snes/docs/REMONTEE-WORKERS.fr.md`),
  images, instantanés interprocessus et reprise, modules natifs partagés
  entre travailleurs.
- [ ] Jalon 56 — GP32 : le même mécanisme sur le cœur ARM920T commun, en
  gardant le bus GP32 et les versions du code RAM ; puis les autres
  plateformes applicables.

### Cahier des charges du jalon 50

1. Suivre le chemin de `deepeel gba explore` dans `src/deepeel.c`,
   `src/mach/gba_machine.c` (`step_one`, observateurs, clones) et le noyau
   commun. Aujourd’hui `--code` est écrit après `dp_cli_run`. Prélever en cours
   de campagne un premier ensemble de blocs exécutés et réutilisés. Définir,
   mesurer et journaliser le seuil de déclenchement. Inclure les modes ARM et
   Thumb et les versions du code RAM.
2. Réutiliser l’émetteur commun de m0boy (`recompiler/src/system/gba_aot.cpp`,
   `targets/gba/runtime/gba_aot_code.h`). Produire rapidement un module
   temporaire propre à la campagne. Continuer à explorer pendant la compilation
   puis publier le module à un point sûr entre travailleurs. Garder la machine
   courante, ses états, la file, les fourches et les budgets.
3. Le natif doit rester observable par le noyau. Préserver les deux issues
   des conditions, les IRQ, DMA, événements, accès, copies et compteurs par
   instruction. Un rejeu opaque par trame perdrait ces observations. En cas de
   mot modifié ou de trou, reprendre au PC exact avec le cœur commun, relever
   la nouvelle couverture et enrichir le natif. Signaler les échecs de compilation.
4. Prouver sur fixture que le premier module est chargé **avant la fin** du
   parcours, sert aux chemins suivants et accepte les nouveaux mots RAM.
   Comparer à exploration identique sans accélération, puis mesurer le temps
   total compilation comprise, les pas natifs et les replis. Tester le mode
   multi-travailleur et la reprise. Respecter les contrats d’AGENTS.md,
   notamment CTest complet pour une modification de `src/explore/core.c`.

### Calculs du jalon 50 à relever si les fichiers existent encore

Ces mesures hors ligne sont secondaires. Ne pas attendre leur fin pour
commencer le natif temporaire. Commits deepeel `93ff4fc7`, m0boy `96d8e68`.
Les quatre tests deepeel GP32/GBA, les cinq tests C GBA et
`tests/test_gba_native.py` de m0boy passent après reconstruction.

Dans `/tmp/j50`, les commandes déjà lancées comparent deux paires de traces
pour 6214M. Vérifier la présence de **286 444 lignes par trace**, les bilans
finaux et les compteurs avant de conclure. Les fichiers temporaires peuvent
disparaître. Ne pas versionner les cartes ni les images.

```bash
cd /tmp/j50
wc -l ref tr final no finalhle
cat log aot result no.log resulthle
cmp ref tr && cmp ref final
cmp no finalhle
wc -l left lefthle
python3 stats.py
```

`ref` et `tr` sont les témoins avec BIOS, interprété et natif initial.
`merge` compile les cartes autonomes avec la carte initiale et les manques,
puis produit `final`. `no` est le témoin HLE sans BIOS. `mergenobios` utilise
la carte autonome HLE et `no.map` pour produire `finalhle`. Les scripts se
lancent depuis la racine de deepeel, avec `env` et les sources temporaires
du jalon 49. Si la session est perdue, revalider d’abord la publication avec
`tools/tasmeta.py`. Un fichier de trace incomplet ou deux fichiers vides
ne prouvent aucune concordance. Chaque comparaison porte sur un même mode
de démarrage. La synchronisation du film HLE face à BizHawk reste à établir.

## Reprise après le jalon 52

> Archive du point de départ. Le [journal du jalon 53](ARMv4T.fr.md#jalon-53-en-cours--séquences-natives-et-échéances-matérielles) décrit les deux émetteurs actuels et les mesures.

Écrit à la pause du 26 décembre 2026, avant le jalon 53. Le jalon 52 est
commité (`9bae3ed0`, branche `desync-lib`, non poussé) ; m0boy est inchangé
(`96d8e68`). Lire d'abord la [priorité](#priorité--une-véritable-recompilation-native),
puis le [jalon 52](ARMv4T.fr.md#jalon-52--branches-natives-et-cache-par-machine).

**État du code.** `Operation::decode` dans `src/mach/gba_native.cpp` accepte
l'ALU sans décalage par registre et les branches, émises par `LocalAlu` et
`handler` de m0boy ; `native_step` dans `src/mach/gba_machine.c` les appelle
(cache de 256 entrées par machine, puis table commune de 16 384 sites).
`GbaOp` rend un entier, non nul quand le bus remplit le pipeline. Le test
est `gba_live_native` (`tests/gba_native.py`, fixture `fix_gba_native.gba`).
Des fichiers non suivis d'autres sessions traînent à la racine et dans
`docs/platform/saturn/` : ne pas y toucher.

**Le jalon 53 n'a commencé que par la lecture** de
`m0boy/recompiler/src/system/gba_aot.cpp`, qui donne le modèle à suivre :

- `shape()` classe chaque instruction : condition, cycles internes
  (`internal`, expression C évaluée avant le corps), `dynamic` (quitte vers
  r15 : `gba_refill`), `generic` (formes imprévisibles et exceptions),
  `fixed` (branchement direct).
- Une instruction s'émet : `handler(thumb, opcode, "gba_", "A4_NEXT")`, puis
  `gba_idle(g, pc, internal)`, puis `gba_refill(g)` si `dynamic`.
- Le `handler` nomme `gba_cpu_bus`, `gba_full_bus`, `gba_exit`, `gba_alu`,
  `gba_nz`, `gba_swi`, `gba_arm`, `gba_thumb`, `gba_thumb_word`,
  `gba_arm_memory`, `gba_thumb_memory`, `gba_coprocessor`. L'AOT les tient de
  `m0boy/targets/gba/runtime/gba_aot_code.h`, lié au runtime entier. Le
  module temporaire n'a que les en-têtes ARMv4T : il doit appeler le runtime
  de l'hôte, en une seule copie (cycles, périphériques, observateurs
  `trace` et `trace_dma` posés par `bind()`). Point de conception ouvert à
  la pause : fonctions exportées par l'hôte, ou table de pointeurs passée
  au chargement.

**Appris hors code, à ne pas redécouvrir :**

- Construire : `cmake --build build --parallel 4 --target deepeel fixtures`
  (binaire `build/deepeel`, fixtures dans `build/tests/`). Tests :
  `ctest --test-dir build -R 'gba|gp32|arm_isa'` (six tests, 23 s).
- `--code` et `--ram-profile` s'écrivent relativement au répertoire
  courant : lancer depuis un dossier vide, jamais depuis la racine.
- `--input` est retiré en ligne de commande. Un film se rejoue par
  `--tas 6214M` : la base TASVideos locale résout BizHawk 2.9.1 et
  télécharge le film. Réglages du jalon 50 : `GBA_MGBA_PREFETCH=1
  GBA_EEPROM_CYCLES=115000`.
- La parité se compare à un travailleur (`--jobs 1 --random 0`). À deux, le
  témoin sans natif n'est pas reproductible.
- `/usr/bin/time` est absent : `time` interne de bash. La machine est
  partagée avec d'autres sessions (liaisons LTO) : comparer par paires
  alternées et le dire.
- `/tmp/j52/` : `parity.sh`, `timing.sh`, et `emit_check.cpp`, le contrôle
  exhaustif de l'émission (il inclut `gba_native.cpp` pour atteindre
  `Operation`, compile par lots de 2 048 avec `/usr/sbin/cc -O2 -shared
  -fPIC -I m0boy/targets/common/runtime` ; 11 min pour 125 392 opérations).
  `/tmp` peut disparaître : en faire un test du dépôt au jalon 53.
- Les ROMs (Minish Cap Japon, Zelda, Super Mario Advance 2) et le BIOS sont
  dans `m0boy/roms/gba/`, hors dépôt.

Prochaine étape : le jalon 53, selon la priorité ci-dessus.
