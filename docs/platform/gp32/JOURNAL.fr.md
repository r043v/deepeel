# GP32 : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## GP32 — exécution ARMv4T (23 décembre 2026)

L’exploration GP32 exécute désormais les instructions ARM et Thumb avec
le nouveau cœur partagé de m0boy. La MMU et les caches restent propres à la GP32.

## GP32 — analyse ARM 32 bits (23 décembre 2026)

Les branches et les appels indirects utilisent le décodeur ARMv4T commun.
Une paire MOV LR, PC suivie d’un transfert ne forme un appel que si les
deux conditions concordent. Les encodages ARMv5 de BLX sont écartés.
La propagation des constantes suit aussi les décalages par registre et les
opérations logiques et multiplications Thumb à opérandes connus.

## GP32 — analyse Thumb ARMv4T (23 décembre 2026)

L’analyse de flux utilise le décodeur commun de m0boy. Elle écarte désormais
les 112 variantes de BX dont les trois bits bas ne sont pas tous nuls.

## Les longues sessions se voient avancer (0.614.3, 24 décembre 2026)

- Les pas des sessions « attract » et des films ont leur propre budget. La ligne de progression ne les comptait pas :
  pendant les dernières minutes, elle répétait le même nombre et la commande semblait figée (GP32, Her Knights). Elle
  affiche maintenant `session steps` à part, et la vitesse compte les deux.

## Audit GBA/GP32 et contexte permanent (27 décembre 2026)

Audit demandé avant reprise : état des dépôts, code, tests et limites. Le
résultat et la prochaine action sont dans le
[contexte permanent GBA/GP32](PLAN.fr.md#contexte-permanent).

- memscan local : `master` `6679269b`, 8 commits d'avance et 102 de retard
  sur `origin/master` `83103eea` (base `6b6bf015`). Les travaux GBA V28–V35
  sont non commités dans l'arbre de travail, avec `src/mach/gba_video/`,
  `tools/gba_profile/`, `tests/gba_video_choice.py`, les fixtures et les docs
  GBA. `src/mach/ws_machine.c`, `tools/gp32_profile/replay.c` et
  `test_direct.py` sont déjà identiques à `origin/master` (doublons locaux).
- m0boy local : `main` `b4c4baf2`, 202 commits de retard sur `origin/main`
  `e217a24e` ; la branche `gba-plan` `4c71848e` est 108 commits derrière.
  Le checkout local n'a pas les corrections amont GP32 `c9a23f91` (audio DMA
  fidèle par défaut), `5becd840` (boucle à cheval sur deux lignes de cache)
  et `fdc03456` (saut natif borné aux tours complets avant événement), ni la
  vidéo GBA amont V1–V5, le backend Vulkan commun ou `--no-pixels`.
- Contrôles exécutés depuis memscan avec le `build/` existant
  (`M0BOY_DIR=../m0boy`, `BUILD_GBA_VULKAN=ON`) :
  `ctest --test-dir build -R '^(arm_isa|core_gp32|core_gba|gba_video_choice|gp32_regs_parity|gba_regs_parity|arm_poll|gba_native_check|gba_live_native)$' --output-on-failure`
  donne 9/9 ; `core_outputs` passe ; `gba_regs_parity` vérifie 40 offsets
  sans manque ; `gp32_regs_parity` vérifie 12 bases sans manque ; la
  construction neuve de `tools/gp32_profile` passe `gp32_direct` et
  `gp32_waits` (2/2) contre `m0boy b4c4baf2`.
- Limites relevées : la capture vidéo GBA est un singleton et `gba_clone`
  n'appelle pas `video_setup`, donc `--video vulkan|compare` n'est validé
  qu'à `--jobs 1` ; `gba_regs_parity` lit encore le `gba_bus.c` de m0boy et
  non la copie vendoriée compilée par deepeel ; les fixtures GP32
  d'`origin/master` (cache line, arrondi, `--no-pixels`) n'ont pas tourné ici.
- Prochaine action : étape A du contexte permanent (réconcilier `memscan` et
  `m0boy` sans perdre V28–V35, puis revalider), avant l'étape 3 du portage
  ARM (retirer le comptage des cycles sur les chemins prouvés).

## Étapes A et B — réconciliation et premier mode port ARM (27 décembre 2026)

- **Étape A** : travaux GBA V28–V35 commités (`a0a457ff`) puis fusion de
  `origin/master` `83103eea` (`cf1dd374`, conflit de journal Saturn résolu en
  conservant les deux jeux d'entrées). m0boy `main` avancé de `b4c4baf2` à
  `origin/main` `c4716c7e` ; patches GBA V1–V32 appliqués (`59752549`,
  correction du compteur `gba_draw_line_calls` `699d0433` et patch V32
  `06b184e6`). Le runtime GBA vendorié `src/mach/gba_video/` est supprimé
  (`f82b56de`) et deepeel compile désormais m0boy ; `gba_regs_parity` lit le
  vrai `gba_bus.c`.
- **Étape B (socle)** : option `M0_ARM_PORT` (`--gba-port`, `--gp32-port`,
  `--arm-port`, m0boy `52141f4d`) ; le C généré ne débite plus de cycles
  (`run->budget`/`g->now`), les attentes invariantes avancent au prochain
  événement, les accès machine GBA restent comptés, une soupape de 4096
  retours fait avancer un événement pour les boucles sans attente reconnue.
  Le modèle fidèle reste le défaut et `M0_ARM_PORT_CLOCK` reste le témoin du
  modèle fidèle. Tests ajoutés dans `tools/gp32_profile/` (`940708a8`) :
  `port_exits.c`, `test_waits.py` et `test_gba_waits.py` vérifient l'absence
  de débit de cycles dans le C porté, les attentes invariantes, la soupape et
  l'égalité images/son avec le fidèle.
- **Résultats** : memscan 10/10 tests ciblés (dont `core_outputs`,
  `gba_video_choice`) ; m0boy 11/11 tests GBA ; `tools/gp32_profile` :
  `gp32_direct`, `gp32_waits` et `test_gba_waits.py` passés (modes fidèle,
  événementiel, horloge et port). Sur Pinball Dreams en HLE direct, trames
  11–20 depuis le checkpoint 10, le port GP32 reproduit les pixels et le
  `media.tsv` du fidèle (images, audio, EEPROM) avec 170 912 pas au lieu de
  13 341 600 ; la SDRAM finale diffère (état non garanti).
- **Limites restantes** : attentes ARM/itérées GBA et doubles/itérées GP32
  non encore portées en attente explicite ; accès périphériques GP32 non
  comptés hors soupape ; synchronisation HBlank/VBlank par défaut à porter ;
  validation longue j58 601–606 / j59 1800–2200 en mode port non encore faite.
  Prochaine action dans le [contexte permanent](PLAN.fr.md#contexte-permanent).

## Étape 3 — attentes portées et validations longues (27 décembre 2026)

- **m0boy `3becc9b7`** : GBA reconnaît les attentes ARM (`arm_poll`, demi-mot,
  mot, octet) et exécute les boucles itérées Thumb/ARM en C sans fetch ; la
  soupape `gba_port_backedge` (4096 retours sans horloge) est partagée par
  bus/temps entre boucles imbriquées. GP32 porte `paired_poll` et `poll_loop`
  itéré sans débit de budget, et compte 16 cycles par accès périphérique MMIO
  prélevés sur l'enveloppe du prochain événement (`port_device_access`,
  `m0_arm_port_run`).
- **m0boy `db4ae7a3`** : `m0_arm_port_run` est un global défini par
  `s3c2400_bus.c` et non un membre d'`Arm920tConfig` ; un état fidèle
  (j58/j59) se recharge donc en mode port sans changer le format sérialisé.
- **memscan `be93c3e5`** : `test_gba_waits.py` vérifie les attentes ARM et
  Thumb portées et l'absence de débit de cycles ; `test_waits.py` couvre
  `paired_poll`, `poll_loop` itéré et le forfait MMIO ; `port_exits.c` vérifie
  l'état compatible et la soupape.
- **Commandes** : les quatre commandes du contexte permanent
  (`ctest` ciblé memscan, `test_waits.py`, `test_gba_waits.py`, `ctest` GBA
  m0boy) donnent **10/10** memscan, **11/11** m0boy et rc=0 pour les deux
  scripts. Rejeu j58 depuis le checkpoint 600 (`inputs` START+A 12/50) et j59
  depuis le checkpoint 1800 (`pinball-hle.txt` complété à 2200) avec un
  projet généré par `emit --port` et `-DM0_ARM_PORT=ON`.
- **j58, trames 601–606** : pixels, EEPROM et `media.tsv` identiques au
  fidèle ; cycles par VBlank identiques (1 334 160) ; 3 786 944 pas au lieu
  de 8 004 960, zéro repli et zéro exception ; SDRAM différente de 53 octets.
- **j59, trames 1800–2200** : 139 525 106 pas au lieu de 533 664 000, zéro
  repli et zéro exception ; cycles par VBlank identiques ; EEPROM identique,
  173 719 couples stéréo des deux côtés. Images identiques jusqu'à la trame
  1810 incluse ; l'empreinte audio diverge à la trame 1810 et les images à
  partir de 1811 (383 trames sur 400 diffèrent), la SDRAM différant dès 1801.
  **Cause vérifiée** : la grille matérielle des timers 10 et 11 est identique
  (période 67 584 cycles, mêmes dates `set_irq`), mais sur 12 trames
  (1801–1812) le fidèle ne traite que 234 échéances de chaque source contre
  237 pour le port : dans le fidèle, les sections critiques/handlers coûtent
  des cycles et les bits en attente se regroupent ; dans le port, le code
  coûtant zéro cycle, chaque échéance est traitée. Trois compteurs dérivés
  des timers prennent 3 unités d'avance à la trame 1810 et le fondu du menu
  démarre une trame plus tôt.
- **Limites** : coalescence d'IRQ de timers différente du fidèle (limite du
  modèle sans comptage de cycles, pas une attente manquée) ; délais logiciels
  non exacts ; synchronisation HBlank/VBlank par le prochain événement
  matériel, sans ordonnanceur de ligne dédié ; attentes GBA en RAM toujours
  sur le chemin traduit ordinaire. Prochaine action : étape 4 (adresses
  constantes, périphériques et DMA directs) dans le
  [contexte permanent](PLAN.fr.md#contexte-permanent).


## Étape 4 — adresses constantes, périphériques directs et DMA (27 décembre 2026)

- **m0boy `197205c1`** : en mode `M0_ARM_PORT` uniquement, `emitter.h` porte
  une propagation de constantes (`Constants`, `track_arm`, `track_thumb`) le
  long des instructions (ALU immédiates, décalages, littéraux PC sur l'image)
  et `gba_aot.cpp`/`gp32_aot.cpp` spécialisent les chargements/stockages ARM
  et Thumb à adresse constante, avec garde sur le registre de base et repli
  générique. GBA ajoute `gba_fixed_access` (`gba_aot_code.h`), `gba_io_access`
  et `gba_video_access` (`gba_bus.c`, extraits de `gba_access` sans changer
  son comportement) ; GP32 ajoute `gp32_direct_bus`, `gp32_fixed_arm` et
  `gp32_fixed_thumb` (`arm920t_v4t.inc`) pour SDRAM et MMIO (dont le forfait
  port de 16 cycles), avec repli sur le bus fidèle si MMU, observateur,
  tampon d'écriture, alignement ou garde échoue. Le modèle fidèle par défaut
  n'émet aucun chemin direct.
- **DMA** : les écritures directes aux registres DMA GBA passent par
  `gba_io_write` (DMA immédiat, HBlank/VBlank différés, fin et IRQ) ; GP32
  passe par `s3c2400_bus_write` (DMA immédiat/différé, IRQ) sans modifier ces
  chemins. `gba_fixed` (nouveau test m0boy) couvre mémoire/miroirs/trous,
  IO/effets de lecture et DMA immédiat + HBlank + VBlank + IRQ ; `test_s3c2400`
  ajoute un DMA GP32 lancé par accès direct et vérifie copie + IRQ + acquittement.
- **memscan `55342087`** : `test_waits.py`/`port_exits.c` exercent le C généré
  GP32 (ARM et Thumb, SDRAM, MMIO, mot/demi-mot/octet, garde en échec, non
  aligné) ; `test_gba_waits.py` vérifie le C généré GBA (ARM VCOUNT/WAITCNT,
  Thumb IWRAM) et compare images/son au fidèle.
- **Résultats** : `ctest` ciblé m0boy **20/20** (12 GBA dont `gba_fixed`,
  8 cœur/GP32 dont `s3c2400`), `ctest` ciblé memscan **10/10**,
  `test_waits.py` et `test_gba_waits.py` rc=0. Rejeu port GP32 j58 601–606
  après étape 4 : pixels, EEPROM et `media.tsv` identiques au fidèle,
  3 786 944 pas, zéro repli/exception.
- **Limites** : propagation linéaire (pas inter-blocs au-delà des littéraux
  et de l'ALU) ; transferts multiples LDM/STM non spécialisés ; accès directs
  limités au mode port, aux adresses alignées et aux régions prises en charge,
  tout le reste revenant au chemin fidèle. Prochaine action : étape 5
  (fonctions C, registres locaux, appels directs) dans le
  [contexte permanent](PLAN.fr.md#contexte-permanent).


## Étape 5 — fonctions C, registres locaux et appels directs (27 décembre 2026)

- **m0boy `c7896789`** : en `M0_ARM_PORT`, `functions.h` analyse les cibles de
  `BL` ARM et de paires `BL` Thumb comme fonctions feuilles acycliques
  (jusqu'à 256 instructions, sans appel interne, indirect, boucle ni forme non
  prise en charge) et émet des fonctions C dédiées avec `uint32_t r[16]` et
  `psr` locaux, matérialisés dans `cpu->r`/`cpu->cpsr` aux retours, sorties
  d'événement (`gba_wanted`/`interrupted`/`run->wait_span`) et exceptions.
  ARM et Thumb couvrent ALU, transferts simples, branches directes,
  `BX LR`/`MOV PC,LR` et `PUSH`/`POP` Thumb. Les appels directs sont gardés
  par les mots de code (SDRAM GP32 ou RAM/ROM GBA) et l'état (MMU,
  observateurs, budget) ; une garde en échec ou un code modifié revient à
  l'aiguilleur résiduel et à son interprétation/variante.
- **memscan `780982d2`** : `test_waits.py`/`port_exits.c` vérifient les
  fonctions ARM et Thumb GP32 appelées directement, la garde en échec et le
  repli sur l'aiguilleur avec exécution du code modifié (`mov r0,#7`, une
  instruction interprétée) ; `test_gba_waits.py` ajoute les fixtures `func`
  (BL ARM), `tfunc` (paire BL Thumb) et `guard` (fonction copiée en IWRAM,
  premier appel direct puis mot modifié, garde en échec, variante exécutée par
  l'aiguilleur) avec comparaison des IWRAM fidèle/port.
- **Résultats** : `ctest` ciblé m0boy **20/20**, memscan **10/10**,
  `test_waits.py` et `test_gba_waits.py` rc=0 ; les dumps IWRAM GBA des trois
  fixtures sont identiques au fidèle. Rejeu port GP32 j58 601–606 après
  étape 5 : pixels, EEPROM et `media.tsv` identiques au fidèle, 3 786 944 pas,
  zéro repli et zéro exception.
- **Limites** : fonctions feuilles uniquement (pas d'appels internes, indirects,
  boucles, `LDM/STM`, multiplication, SWI/coprocesseur) ; entrées hors cibles
  `BL` et retours imprévus restent sur l'aiguilleur. Prochaine action : étape 6
  (validation élargie et mesures) dans le
  [contexte permanent](PLAN.fr.md#contexte-permanent).


## Étape 6 — validation complète et coût hôte (27 décembre 2026)

- **GP32 j58 601–606** (Pinball Dreams HLE direct, état 600, entrées START+A
  12/50) : pixels, EEPROM et `media.tsv` identiques ; VBlank : cycles,
  exceptions, CPSR et r0–r14 identiques, r15 différent aux 6 trames, 57 octets
  de SDRAM différents ; `8 004 960` pas fidèle contre `3 786 944` port,
  `fallback=0`/`exceptions=0`. `perf stat -e instructions:u` avec
  `GP32_VERIFY_MEDIA=1` : fidèle `7 213 293 105` instructions en `0,675 s`
  (901,1 host/pas) contre port `298 863 578` en `0,0656 s` (78,9 host/pas).
- **GP32 j59 1800–2200** (état 1800, `pinball-hle.txt` complété) :
  `533 664 000` pas contre `139 525 112`, zéro repli/exception, cycles VBlank
  identiques sur 400 trames, EEPROM et nombre de couples stéréo identiques ;
  divergence connue audio trame 1810 (336 trames), images trame 1811 (383),
  CPSR/r0–r14 1811–1812, SDRAM 102 353 octets différents. Coût : fidèle
  `470 741 726 820` instructions en `36,68 s` (882,1 host/pas) contre port
  `21 606 704 620` en `1,919 s` (154,9 host/pas), soit ×21,8 instructions et
  ×19,1 temps.
- **Autres jeux GP32 ZPK** (extraits hors dépôt, état 10, trames 11–40) :
  `Dyhard (eng)` : images finales/audio/EEPROM/248 fichiers carte identiques,
  seules les trames 21–25 diffèrent en image annoncée, SDRAM 83 298 octets ;
  `20 012 400`→`13 000 684` pas, hôte `82 580 121 458`→`69 948 836 407`
  instructions (`13,73 s`→`6,88 s`). `Dungeon and Guarder (eng)` : images
  finales/audio/EEPROM/99 fichiers carte identiques, trames 18–21 différentes,
  SDRAM 110 134 octets ; `13 341 600`→`8 230 393` pas, hôte
  `102 356 366 802`→`92 679 847 538` instructions (`9,56 s`→`8,82 s`).
  `Little Wizard` non validé (quota d'espace `/tmp`).
- **GBA** : `test_waits.py`/`test_gba_waits.py` rc=0, `gba_video_choice` ok,
  fixtures vidéo 24 trames en port : son identique, trames 2–24 identiques,
  trame 1 différente de 33 octets, `interpreted=0`, coût hôte
  `243 234 483`→`153 176 591` instructions (`0,0218 s`→`0,0169 s`).
- **Limites consignées** : écarts transitoires d'images, SDRAM non identique,
  divergence j59 par coalescence d'IRQ de timers, portée limitée des accès
  directs/fonctions feuilles, coût hôte encore élevé sur ZPK, pas de fixture
  GBA d'écriture persistante de sauvegarde, Little Wizard à reprendre.


## Étape 7 — fonctions étendues, attentes HLE et coût hôte (27 décembre 2026)

- **m0boy `86d78b47`** : en mode `M0_ARM_PORT`, `functions.h` étend
  l'analyse et l'émission des fonctions ARM/Thumb aux appels directs internes
  (`BL`/paires `BL`), aux boucles rétroactives (soupape `port_spins` à 4096
  retours), à `MUL`/`MLA`/multiplications longues, aux `LDM/STM` et aux
  transferts simples conditionnels. Les appels internes sont gardés par les
  mots de code, la MMU, les observateurs et le budget ; un échec de garde ou de
  budget rend la main à l'aiguilleur. Les formes non prouvées (SWI,
  coprocesseur, branches indirectes, `LDM/STM` avec base dans la liste et
  writeback, mode utilisateur) restent sur l'aiguilleur. La correction d'un
  défaut détecté par j59 (les chargements/stockages ARM conditionnels étaient
  émis sans prédicat) est couverte par le fixture GP32 (`streq`/`ldrne`) et
  par le `STM` stockant `PC`.
- **m0boy `86d78b47` (runtime GP32)** : en mode port, une attente HLE de flip
  ou de palette (`hle_waiting`) avance directement à l'événement d'affichage
  au lieu d'exécuter un SWI par cycle simulé. Les étapes restent inchangées
  sur le modèle fidèle (code sous `M0_ARM_PORT`). Sur les jeux ZPK, le coût
  était dominé par la boucle de flip du SDK (2,99 millions de SWI flip,
  3,12 millions d'appels `sdk_call`, 12 millions de lectures d'octets pour
  `Dyhard` sur 30 trames) ; l'attente directe supprime cette boucle.
- **memscan `530c41ff`** : `test_waits.py`/`port_exits.c` couvrent les appels
  internes, les boucles et leur soupape, `MUL` et `LDM/STM`, `STM` avec `PC`,
  les transferts conditionnels, la garde en échec dans une fonction non feuille
  et le repli interprété. `test_gba_waits.py` ajoute `multi.gba` (fonctions
  ARM et Thumb avec appels internes, boucles, `MUL`/`LDM/STM`, `POP PC`) ;
  les dumps IWRAM, images et son port concordent avec le fidèle.
- **Commandes** : `ctest --test-dir /tmp/opencode/m0boy-build -R
  '^(gba_|s3c2400|arm)'` (**21/21**), `ctest --test-dir build -R
  '^(arm_isa|core_gp32|core_gba|core_outputs|gba_video_choice|gp32_regs_parity|gba_regs_parity|arm_poll|gba_native_check|gba_live_native)'`
  (**10/10**), `test_waits.py` et `test_gba_waits.py` rc=0.

### Validation GP32 après l'étape 7

- **j58 601–606** (Pinball Dreams HLE direct) : pixels, EEPROM et `media.tsv`
  identiques ; cycles, exceptions, CPSR et r0–r14 identiques aux 6 VBlank,
  r15 différent aux 6 trames, 53 octets de SDRAM différents. Fidèle
  `8 004 960` pas contre port `3 790 202` pas, `fallback=0`/`exceptions=0`.
  Script `perf` avec hachage média : `7 213 288 213` instructions en
  `0,5457 s` contre `299 031 318` en `0,06135 s`.
- **j59 1800–2200** (état 1800) : cycles et exceptions identiques sur 400
  trames VBlank, EEPROM et nombre de couples stéréo identiques,
  `533 664 000` pas fidèle contre `127 515 567` port, `fallback=0` et zéro
  exception. Divergence connue inchangée : audio dès 1810 (336 trames), images
  dès 1811 (383 trames), CPSR/r0–r14 à partir de 1811–1812, SDRAM différente
  de 102 353 octets ; cause identique de coalescence d'IRQ de timers. Script
  `perf` avec hachage média : `470 741 727 242` instructions en `32,36 s`
  contre `9 194 609 793` en `0,875 s`.
- **ZPK, trames 11–40 depuis l'état 10** (extraits hors dépôt) :
  - `Dyhard (eng)` : pixels finaux et audio/EEPROM identiques, 248 fichiers de
    carte identiques, seules les trames 21–25 diffèrent en image (5 trames),
    SDRAM différente de 83 302 octets ; `20 012 400` pas fidèle contre
    `9 881 319` port, zéro repli/exception.
  - `Dungeon and Guarder (eng)` : pixels finaux, audio, EEPROM et 99 fichiers
    de carte identiques, images différentes sur les trames 18–21 (7 trames),
    SDRAM différente de 107 795 octets ; `20 012 400` pas contre `11 748 229`,
    zéro repli/exception.
- **Correction de la mesure `perf` des ZPK** : les chiffres de l'étape 6
  incluaient le processus `python3 sync_card.py` lancé par la carte
  répertoire (≈64,3 milliards d'instructions et ≈6 s fixes par invocation) ;
  ils mesuraient donc surtout la synchronisation Python, pas le runtime ARM.
  Les mesures de cette étape utilisent une image SmartMedia directe générée
  une fois par `sync_card.py`, puis `GP32_VERIFY_MEDIA=1 perf stat -e
  instructions:u` sur le même état et la même entrée :
  - `Dyhard` : fidèle `16 447 322 176` instructions en `1,302 s` contre port
    `1 051 392 151` en `0,2066 s` (×15,6 instructions, ×6,3 temps). À
    l'intérieur du port, l'attente HLE fait passer la mesure directe de
    `3 874 170 430` instructions / `0,454 s` (13,0 M pas) à
    `1 051 392 151` / `0,2066 s` (9,88 M pas), soit ×3,7 instructions.
  - `Dungeon and Guarder` : fidèle `15 658 171 122` instructions en `1,249 s`
    contre port `1 148 146 995` en `0,2195 s` (×13,6 instructions, ×5,7 temps).
- **Limites restantes** : `Little Wizard` non validé (quota `/tmp`) ; formes
  ARM/Thumb non encore formées (indirects, SWI/coprocesseur, `LDM/STM` avec
  base dans la liste et writeback) ; divergence j59 par coalescence d'IRQ de
  timers ; écarts transitoires d'images et SDRAM non identique ; fixture GBA
  d'écriture persistante de sauvegarde absente. Les mesures hôte restent des
  observations de l'outil (avec hachage média), pas des mesures matérielles.


## Étape 8 — validation de Little Wizard (28 décembre 2026)

- **Extraction et carte** : archive `Little Wizard (eng).rar` extraite hors dépôt
  (`Little Wizard (eng).zpk`, 10 767 253 octets). La synchronisation de carte
  répertoire échoue à la fermeture après écriture du jeu (`mcopy` :
  `Fat problem while decoding 6340 0`, `Streamcache allocation problem:: 4`,
  image conservée par l'hôte) ; la validation et les mesures utilisent donc une
  image SmartMedia `.smc` directe construite une fois avec `sync_card.py build`
  depuis l'état de carte au checkpoint 10, avec une copie identique pour le
  fidèle et le port.
- **Validation** (état 10, trames 11–40, entrées nulles, `GP32_VERIFY_MEDIA=1`) :
  les 30 trames ont des pixels, un audio (nombre et hachage), une EEPROM,
  `media.tsv` et un `card.hash` identiques ; la SDRAM ne diffère que de
  **19 octets** ; l'état final `regs`/`cpsr` est identique. Les cycles et
  exceptions des 30 VBlank sont identiques ; 6 lignes VBlank diffèrent
  transitoirement sur CPSR/r0–r14 (première trame 11). Fidèle
  `executed=20 012 400`, port `7 065 935`, `fallback=0` et `exceptions=0` des
  deux côtés.
- **Coût hôte** (`perf stat -e instructions:u`, image `.smc` directe, hachage
  média actif) : fidèle `12 447 169 465` instructions en `0,9819 s` contre port
  `1 114 988 402` en `0,2390 s`, soit ×11,2 instructions et ×4,1 de temps. Le
  port n'a aucun repli ; l'écart de 19 octets de SDRAM et les 6 VBlank
  transitoires restent les seules différences observées.
- **Limites** : la synchronisation de carte par répertoire reste sensible aux
  écritures FAT de Little Wizard (l'image `.smc` directe contourne le problème,
  sans changer l'émulation) ; les formes ARM/Thumb non modélisées, la
  divergence j59 par timers, les écarts transitoires d'images des autres jeux
  et l'absence de fixture GBA de sauvegarde persistante restent ouvertes.


## Étape 9 — projet GP32 autonome (28 décembre 2026)

- **Cause** : `gp32_aot.cpp` inclut `cpu/armv4t/functions.h`, absent de la copie (`main.cpp`), du paquet embarqué
  (`embed_targets.cmake`), des `DEPENDS` et des `inputs` du projet natif. Les projets générés ne compilaient plus.
- **Correction** (m0boy `a359195c`) : liste unique `recompiler/cmake/gp32_sources.cmake` pour la copie, le paquet et
  les dépendances ; le projet natif suit `cpu/armv4t/*.h` par motif.
- **Garde** : la construction de m0boy échoue si une source de la liste inclut un fichier du recompilateur absent de
  la liste (vérifié en retirant `functions.h` : message nommant le fichier).
- **Résultats** (m0boy `a359195c`, `-j1`, sans LTO) : `gp32_native_end_to_end` et `gba_native_end_to_end` verts.
  Suite complète : 223 tests, 2 ignorés (`meta_register_ir_native`, `meta_register_ir_clang`), 3 échecs reproduits à
  l'identique sur la base `b54d0a91` : `saturn_code` (cas 12, état rapide différent de la référence pas à pas,
  corrigé en aval par `9c55d9a9`), `saturn_port_audit` (corrigé en aval par `a801a6f2`) et
  `snes_recompilation_total` (délai de 300 s).
- memscan `b0adb2dd` : `ctest -R 'gba|gp32|arm|^core_outputs$'`, 11 sur 11 (voir le
  [journal GBA](../gba/JOURNAL.fr.md#etape-9-sram) pour la sauvegarde SRAM).

<a id="etape-10-j59"></a>
## Étape 10 — j59 avec `deepeel desync` (28 décembre 2026)

Base memscan `755c5da4`, m0boy `03098fba`. Parcours du [jalon 59](ARMv4T.fr.md#jalon-59), état 1800, trames
1801–2200, port généré par `emit --port` (8 497 sites ARM), construit en `-O1`, `-DM0_ARM_PORT=ON`,
`-DM0_GP32_NATIVE_WAIT=ON`, sans LTO.

```sh
# replay writes its interrupt and frame log when DEEPEEL_EVLOG is set
GP32_VERIFY_MEDIA=1 DEEPEEL_EVLOG=irq.ev replay game.fxe - checkpoint.state inputs 2200
deepeel desync evdiff ref/irq.ev port/irq.ev --counts                # per source, first frame where counts differ
deepeel desync evdiff ref/irq.ev port/irq.ev --no-pc --no-value      # cycle of each request and entry
```

- **Reproduction** : image dès 1811 (383 trames), son dès 1810 (336), comme à l'étape 8.
- **Cause des IRQ, confirmée** : sur 400 trames, le fidèle fusionne 39 échéances de chacun des timers 10 et 11, le
  port aucune (7 857 + 39 = 7 896). Les fusions tombent pendant le gestionnaire du timer 4, une fois par trame : il
  attend une ligne d'écran puis calcule, 85 800 cycles contre 38 700 dans le port, plus qu'une période des timers
  (67 584).
- **Essai rejeté** : facturer après coup les instructions d'un passage entré IRQ masquées. L'attente de ligne du C
  porté est calculée sur l'horloge du début de passage ; la charge ajoutée fait dépasser la ligne et le
  gestionnaire ne se termine plus (7 695 fusions).
- **Correction** : en modes IRQ et FIQ, `s3c2400_run` prend le pas fidèle. Rien n'est propre au jeu. Une section
  critique hors de ces modes reste gratuite, ainsi qu'un gestionnaire qui repasse en mode système pour
  s'imbriquer.
- **Après correction** : demandes et fusions par source identiques jusqu'à la trame 1908, dates au cycle près
  jusqu'à 1861 (26 cycles à 1862), son identique jusqu'à 1863. 138 119 272 pas au lieu de 127 515 567, dont
  30 683 933 de gestionnaires (comptés dans `interpreted_steps`, affichés `fallback`).
- **Image, non atteinte** : toujours 383 trames différentes dès 1811, comme avant. L'événement `frame.lcd` montre
  la bascule de tampon une trame plus tôt dans le port. La trame 1811 y exécute 1 607 991 instructions pour
  1 334 160 cycles : c'est le temps du programme principal, pas celui des IRQ.
- **Coût** (`perf stat -e instructions:u`, hachage média, sans journal) : port 13 227 242 599 instructions en
  1,13 s avant, 24 685 398 912 en 1,87 s après ; fidèle 470 740 119 857 en 33,7 s.
- **j58 601–606** : image, son, EEPROM et cycles par VBlank identiques ; SDRAM différente de 2 octets (53 avant),
  CPSR et r0–r14 identiques aux six VBlank, r15 différent.
- **ZPK, trames 11–40**, carte `.smc` directe, port avant et après sur la même carte : `Dyhard` images 21–26 dans
  les deux cas (21–25 notées aux étapes 7 et 8, écart présent sans la correction), SDRAM 89 970 puis 89 969
  octets ; `Dungeon and Guarder` images 18, 19, 27, 28, 35, 36, 37 dans les deux cas, SDRAM 107 777 puis 106 707.
  Son, EEPROM et pixels finaux identiques au fidèle.
- **Contrôles** : test `s3c2400_port` (m0boy `317ecda8`), qui échoue sur la boucle d'origine ; suite m0boy et tests
  deepeel détaillés dans le [contexte permanent](../RECOMPILATION-GBA-GP32.fr.md).
- **Non fait** : `Little Wizard` non rejoué ; aucune mesure sur console.


<a id="mesures-communes-30-decembre"></a>
## Mesures communes avec les autres plateformes (30 décembre 2026)

- m0boy `921ce1c5` : `m0_gp32_bench` accepte `--frames`, `--interp 1` et `--coverage` (alias de `--found`) ; avec
  `--frames`, aucune touche aléatoire. `dba761ec` corrige la taille de `LDRSB` à adresse constante en port.
- Carte : `deepeel gp32 explore ... --code carte`, puis génération précise et `--port`.
- Observation (`perf stat -e instructions:u`, `Pinball_Dreams.fxe`, 1 800 trames, outil seulement) : interprété
  609 144 274 280, précis 19 279 166 146 (même hachage d'état que l'interprété, 0,42 % interprété), port
  44 285 704 622 (11,08 % interprété : les gestionnaires IRQ/FIQ passent par le pas fidèle, étape 14).
- Écart ouvert : sur cette ROM le port coûte 2,3 fois plus que le précis et progresse moins vite par trame.

## Étape 14 : surcoût du port sur Pinball Dreams — 30 décembre 2026

Trois causes, mesurées sur `Pinball_Dreams.fxe`, HLE, 1 800 trames (`perf stat -e instructions:u`, outil
seulement). La carte de couverture est celle de l'entrée précédente.

1. **Gestionnaires IRQ/FIQ au pas fidèle** (11,08 % des instructions interprétées, l'essentiel du temps hôte). Ils
   passent maintenant par le code traduit, en passages d'au plus 256 instructions, chacune facturée un budget
   d'horloge. Un gestionnaire plus long qu'une période de timer perd toujours des échéances.
2. **Attente de drapeau** `LDR ; CMP ; Bcc sortie ; B retour` non reconnue : le port tournait dessus. Elle devient
   une attente matérielle, comme `LDR ; CMP ; Bcc retour`.
3. **Soupape de boucle** : tous les 4 096 retours, le port sautait à l'évènement suivant, donc une boucle de calcul
   brûlait du temps émulé. L'écran restait noir à la trame 900, alors que le fidèle y est à l'écran titre. La
   soupape avance maintenant l'horloge d'environ le nombre d'instructions exécutées.

| Port | Instructions hôte | Interprété |
|---|---|---|
| avant | 45,0 G | 11,08 % |
| causes 1 et 2 | 11,0 G | 3,76 % |
| causes 1 à 3 | 18,4 G | 2,52 % |
| précis (référence) | 20,1 G | 0,42 % |

La cause 3 coûte des instructions hôte mais rend au jeu sa vitesse. Images du port et du fidèle identiques au pixel
près aux trames 300, 600 et 900 ; 1 541 pixels différents à la trame 1800 (écran titre). Image seulement : son et
état non comparés. j58, j59 et les ZPK n'ont pas été rejoués.

Seconde ROM, `gdlTest.fxe` (banc d'affichage qui règle sa charge sur le temps mesuré ; carte `deepeel gp32
explore`, HLE) :

| Trame 1800 | État affiché | Instructions invitées | Instructions hôte |
|---|---|---|---|
| précis | 100 images/s, `maxBlt 240` | 304,6 M | 28,7 G |
| port avant | 12 images/s, `maxBlt 3111`, encore « please wait » à la trame 900 | 115,0 M | 12,1 G |
| port après | 83 images/s, `maxBlt 2048` | 455,2 M | 41,8 G |

Le port est nettement plus proche du fidèle qu'avant, mais pas identique : à durée émulée égale il exécute 1,5 fois
plus d'instructions invitées, la soupape comptant environ 4 instructions par retour de boucle. Le coût hôte par
instruction invitée est le même qu'en précis (environ 92) ; les totaux ne sont pas comparables sur ce banc, dont la
charge dépend du temps.

## Étape 10 — reprise du 30 décembre 2026, son sur douze trames

memscan `7e106798`, m0boy `origin/main e22014d6` en arbre séparé
`/tmp/gp10-main` (modifications locales sur main). Parcours du jalon 59 dans
`/tmp/j59`, état 1800 HLE, référence jusqu’à 2200, `emit --port` (8 497 sites ARM),
options de l’étape 10, `-j2`, pilotes SDL factices. Comparaison courte avec
`GP32_VERIFY_MEDIA=1 DEEPEEL_EVLOG=irq.ev replay "$J" - ../checkpoint.state ../inputs 1812`
et `deepeel desync evdiff short/irq.ev port/irq.ev --counts` puis `--no-pc --no-value`.

Sur 978 événements, 46 décalés (maximum 237 cycles, première prise de la source 11
en avance de 235), son différent dès 1810, image dès 1811. Limiter les passages
IRQ/FIQ traduits à une instruction laisse 68 cycles d’écart maximal. Retirer aussi
le forfait MMIO dans ces modes ramène cet écart à zéro. Colonnes 1, 3 et 4 de
`media.tsv` identiques par `cmp`, aucun repli. Images 1811 et 1812 différentes,
premier écart de tampon `frame.lcd` à 1812. Test ciblé `test_s3c2400_port` réussi
avec `-DBUILD_TESTS=ON` après ajout du substitut de `m0_gp32_missed` pour la cible PC.
Fenêtre longue et témoins à vérifier après correction de l’image.

### Étape 10 — parité courte du 30 décembre 2026

Même base et mêmes commandes. Avec `GP32_VERIFY_MEDIA=1`, le journal de
`replay` fournit désormais les empreintes des pixels et du son sur 64 bits
ainsi que le nombre d’échantillons. Sur le port initial régénéré,
`deepeel desync evdiff short/irq.ev before.ev --no-pc --kinds frame.audio`
situe le premier écart à 1810, puis `--kinds frame.pixels` à 1811, avant le
changement d’adresse LCD observé à 1812.

En plus du correctif IRQ/FIQ, le prochain événement périphérique borne la
longueur d’un passage ininterrompu. Seul l’épuisement de cette limite fait
avancer le programme principal jusqu’à cet événement. Sur 1801–1812,
`--no-pc --kinds frame.audio,frame.pixels` donne 24 événements identiques,
`--no-pc --no-value` donne 1 002 dates identiques. Le CPSR diffère à 1801
sur une demande d’IRQ. `cmp` confirme les fichiers media.tsv et pixels.
Port 2 512 252 pas, référence 16 009 920, aucun repli ni exception.
Test ciblé test_s3c2400_port réussi. Fenêtre longue et témoins encore à vérifier.

### Étape 10 — parité j59 sur 400 trames, 30 décembre 2026

memscan `22af1a9b`, m0boy `e22014d6` avec les deux corrections locales
décrites ci-dessus. Même état et mêmes entrées, pilotes SDL factices.
Dans deux répertoires séparés, pour la référence interprétée et le port,
`GP32_VERIFY_MEDIA=1 DEEPEEL_EVLOG=irq.ev replay "$J" - ../checkpoint.state ../inputs 2200`.
Avec `deepeel desync evdiff longref/irq.ev longport/irq.ev --no-pc --kinds`
puis successivement `frame.audio`, `frame.pixels` et `frame.lcd`, 400 événements
identiques par catégorie, dates comprises. `cmp` confirme media.tsv, pixels
et eeprom. Référence 533 664 000 pas, port 100 971 817, sans repli ni exception.

Avec `--counts`, 7 857 prises et 39 fusions pour chacune des sources 10 et 11
dans les deux modes. Avec `--no-pc --no-value`, 5 dates différentes sur 33 506,
écart maximal de 26 cycles, première prise décalée à 1862 (source 10).
Le test ciblé `test_s3c2400_port` passe aussi avec le nouveau contrôle d’un
passage sans accès périphérique qui atteint l’échéance. Témoins à rejouer.

### Étape 10 — témoins du 30 décembre 2026

Même base m0boy `e22014d6`, outils memscan `22af1a9b`. Essai écarté :
limiter tous les passages changeait notamment la trame 19 de Dyhard et
la trame 17 de Dungeon and Guarder. La correction s’applique désormais
pendant la transmission IIS, qui impose des échéances audio. IIS inactif,
le port garde ses passages IRQ/FIQ de 256 instructions et son horloge antérieure.

Commandes dans `/tmp/j59` : `bash prep`, `bash check j58`, `bash check dy du lw`,
`bash validate`. Pour reproduire, reprendre les entrées du jalon 58 (320 pendant
12 trames sur 50) et `replay "$J" - --checkpoint inputs 600`, fin 606. Pour chaque
ZPK extrait hors dépôt, entrées nulles, `M0_GP32_CARDS="$PWD/cards" replay game.zpk - --checkpoint inputs 10`,
`python3 sync_card.py build cards/game base.smc`, copie par essai et
`GP32_VERIFY_MEDIA=1 DEEPEEL_EVLOG=irq.ev replay game.zpk test.smc checkpoint.state inputs 40`.
Même C de `emit --port` pour les deux versions du runtime, mêmes options que j59.
Comparaison `deepeel desync evdiff orig/irq.ev gate/irq.ev --no-pc --kinds frame.audio,frame.pixels`
et `cmp` des fichiers media.tsv, pixels, eeprom et card.hash si présent.

- j58 : 12 événements média identiques, SDRAM, registres finaux et CPSR inchangés.
  Les pas passent de 471 907 à 633 877. Avec `--no-pc --no-value` face au fidèle,
  499 dates identiques, contre 21 décalages auparavant (145 cycles au plus).
- Dyhard, Dungeon and Guarder et Little Wizard : 60 événements média identiques
  chacun avant/après, journaux complets et SDRAM identiques par `cmp`. Face au fidèle,
  images différentes à 19–21, puis 17, 26, 35, puis aucune respectivement.
  Ces écarts mesurés sur la base actuelle diffèrent de ceux du 28 décembre.
  Replis inchangés (3 932, 206, 0), aucune exception.
- j59 rejoué avec la condition IIS : mêmes résultats sur 12 et 400 trames.
  `cmake --build build --target test_s3c2400_port -j2` et
  `build/runtime/test_s3c2400_port` réussis, IIS actif et inactif.

**Clôture de l’étape 10.** Outils memscan `22af1a9b`, correctif et test m0boy
`d1b9a4aa` sur `3f8d7e51`. Entre la base des mesures et cette publication,
`git diff --name-only e22014d6 3f8d7e51 -- targets/gp32 recompiler/src/system/gp32_aot.cpp`
ne liste aucun changement. Aucun essai de coût ni suite complète à cette étape.

## Étape 14 — coût du port corrigé j59, 30 décembre 2026

memscan `e8f83b66`, m0boy `d1b9a4aa` dans /tmp/gp10-main à jour avec origin/main.
Arbre principal m0boy modifié laissé en place. Même port -O1, état 1800 et
entrées qu’à l’étape 10, SDL factice. Depuis /tmp/j59/window14 après création
des tubes par `mkfifo control ack`, trois exécutions séparées sans journal événementiel.

```sh
GP32_PERF=1 GP32_VERIFY_MEDIA=1 perf stat --control=fifo:control,ack -D -1 -e instructions:u ../port/replay "$J" - ../checkpoint.state ../inputs 2200
cmp media.tsv ../longref/media.tsv
```

19 336 176 807, 19 333 967 665 et 19 334 480 658 instructions utilisateur
entre activation et désactivation, hachage inclus. Médiane 48,34 millions par
trame, 191,48 par pas du port (100 971 817 pas, aucun repli ni exception).
Avec `DEEPEEL_EVLOG=irq.ev`, `deepeel desync evdiff ../longref/irq.ev irq.ev --no-pc --kinds frame.audio,frame.pixels`
confirme 800 événements identiques. Les quatre comparaisons media.tsv passent.

À part, interpréteur sur processus entier avec hachage et sans journal
(`perf stat -e instructions:u`, même commande sans tubes ni GP32_PERF,
construction de replay -j2) en -O1 539 229 700 558 instructions, en -O3
470 740 144 886 (moyenne de trois). Le relevé de couverture de l’interpréteur
et les bornes différentes empêchent d’en déduire un facteur de gain précis.
Série port sur processus entier écartée après troncature de media.tsv et
épuisement du quota temporaire. Sur la capture partielle, desync confirme
658 événements appariés identiques avant le rejeu complet ci-dessus.

### Étape 14 — profil des instructions du port, 30 décembre 2026

memscan `5e65dfa6`, m0boy `d1b9a4aa` à jour dans l’arbre séparé. Même exécutable
et environnement que la mesure bornée précédente, depuis /tmp/j59/window14.
Répéter avec 500009 et gp14b.data pour le second profil.

```sh
GP32_PERF=1 GP32_VERIFY_MEDIA=1 perf record --no-buildid-cache --control=fifo:control,ack -D -1 -e instructions:u -c 1000003 -o gp14.data ../port/replay "$J" - ../checkpoint.state ../inputs 2200
cmp media.tsv ../longref/media.tsv
perf report --stdio -i gp14.data --no-children
perf script -i gp14.data -F ip,sym | awk '{print $2}' | sort | uniq -c | sort -rn
```

| Symbole, coût propre | 19 327 échantillons | 38 661 échantillons |
|---|---:|---:|
| `arm920t_aot_run` | 594 (3,07 %) | 1 620 (4,19 %) |
| `s3c2400_run` | 3 134 (16,22 %) | 5 500 (14,23 %) |
| `memory_fast`, toutes copies | 1 974 (10,21 %) | 3 984 (10,30 %) |
| `gp32_access`, toutes copies | 1 685 (8,72 %) | 3 262 (8,44 %) |

L’aiguilleur généré cherche la page, appelle la région et recommence sur
`AGAIN`. Les échantillons dans les régions restent séparés. La boucle
`s3c2400_run` gère aussi les échéances et la comptabilité des pas. Ces profils
ne permettent donc pas d’isoler le coût des passages IRQ/FIQ à une instruction.
Les pourcentages varient avec la période d’échantillonnage. Les deux rejeux
donnent 100 971 817 pas, zéro repli, zéro exception et un fichier media.tsv
identique à la référence sur 400 trames. Aucun changement de runtime.

### Étape 14 — retours AOT du port, 30 décembre 2026

Bases memscan `83d1b572`, m0boy `d1b9a4aa` à jour en arbre séparé.
Nouvelle option de profilage désactivée par défaut, éditeur de liens compatible
GNU, sans modifier le C généré. Depuis /tmp/j59 avec l’environnement précédent
et le port -O1 de l’étape 10, pilotes SDL factices.

```sh
cmake -S "$P" -B port -DGP32_PROFILE_RETURNS=ON
cmake --build port --target replay -j2
cd window14
GP32_VERIFY_MEDIA=1 DEEPEEL_EVLOG=count.ev ../port/replay "$J" - ../checkpoint.state ../inputs 2200
cmp media.tsv ../longref/media.tsv
"$DP" desync evdiff ../longport/irq.ev count.ev
"$DP" desync evdiff ../longref/irq.ev count.ev --no-pc --kinds frame.audio,frame.pixels
```

Le mode est celui de l’entrée. Les indicateurs regroupent les conditions
observables au retour, qui peuvent coïncider. Le dernier pas est compté par
l’appelant. Sur 31 028 003 appels et 100 971 817 pas, aucun repli.

- IRQ (0x12) — 30 461 749 appels et autant de pas, tous avec un seul pas
  accordé. Aucun appel en FIQ. La fréquence des retours ne mesure pas leur coût.
- Superviseur (0x13) — 566 254 appels, dont 493 528 avec attente demandée
  (137 869 aussi en limite de budget), 51 265 en limite sans attente,
  16 114 résultats ARM920T_EXCEPTION tous avec passage en IRQ et 5 347
  sans indicateur (motif interne indéterminé). Le rejeu signale zéro exception
  non traitée.

Les 33 506 événements du port sont inchangés. Les 800 événements média et
media.tsv concordent avec l’interpréteur. Port reconstruit avec l’option OFF
après mesure pour les prochains profils.

### Étape 14 — boucle IRQ sous IIS, 31 décembre 2026

memscan `256349e6`, m0boy `d1b9a4aa` puis `8571c8ea` dans /tmp/gp10-main.
Le port réutilise le contexte AOT d’une instruction tant que le mode IRQ ou FIQ
reste stable et que le budget dépasse le coût du pas. Les attentes, exceptions,
changements de mode, arrêts et échéances repassent par le chemin commun.
Le nombre d’appels au code traduit reste inchangé par construction.

Dans /tmp/j59, mêmes options -O1, compteurs désactivés et SDL factice.
`cmake --build port --target replay -j2`, puis dans window14
`GP32_VERIFY_MEDIA=1 DEEPEEL_EVLOG=after12.ev ../port/replay "$J" - ../checkpoint.state ../inputs 1812`.
Même commande à 2200 vers after.ev. Avec `deepeel desync evdiff` contre
before12.ev puis ../longport/irq.ev, 1 002 puis 33 506 événements identiques,
vblanks identiques par cmp. Contre short et longref avec
`--no-pc --kinds frame.audio,frame.pixels`, 24 puis 800 événements identiques.
2 512 252 puis 100 971 817 pas, zéro repli, zéro exception.

Trois mesures bornées à 2200 par la commande perf stat du 30 décembre,
media.tsv identique à chaque fois. 17 601 774 290, 17 601 654 219 et
17 601 792 371 instructions hôte. Médiane réduite de 8,96 % sur cette fenêtre.

`cmake --build build --target test_s3c2400_port -j2` et
`build/runtime/test_s3c2400_port` réussis, avec sortie IRQ vers superviseur.
Témoins de l’étape 10 reconstruits par `cmake --build native --target replay -j2`
et rejoués dans loopcheck contre gate. Exécutable partagé build/deepeel
temporairement indisponible, appel direct à la même fonction dp_desync_evdiff
liée aux bibliothèques de build/desync. 499 événements inchangés sur j58,
1 460 chacun pour Dyhard, Dungeon and Guarder et Little Wizard. Médias, SDRAM,
vblanks, EEPROM et empreintes de carte présentes identiques par cmp.

### Étape 14 — profil après la boucle IRQ, 31 décembre 2026

memscan `90389bed`, m0boy `8571c8ea` à jour en arbre séparé. Même port -O1,
GP32_PROFILE_RETURNS désactivé, SDL factice. Depuis /tmp/j59/window14,
pour n valant 1000003 puis 500009, avec les tubes de la mesure précédente.

```sh
GP32_PERF=1 GP32_VERIFY_MEDIA=1 perf record --no-buildid-cache --control=fifo:control,ack -D -1 -e instructions:u -c "$n" -o "irq-$n.data" ../port/replay "$J" - ../checkpoint.state ../inputs 2200
cmp media.tsv ../longref/media.tsv
cmp vblanks ../longport/vblanks
perf script -i "irq-$n.data" -F ip,sym | awk '{print $2}' | sort | uniq -c | sort -rn
perf report --stdio -i "irq-$n.data" --percent-limit 99
```

| Coût propre | Période 1 000 003, avant → après | Période 500 009, avant → après |
|---|---:|---:|
| `s3c2400_run` | 16,22 → 5,13 % | 14,23 → 5,41 % |
| `arm920t_aot_run` | 3,07 → 5,73 % | 4,19 → 6,24 % |
| `memory_fast`, toutes copies | 10,21 → 11,07 % | 10,30 → 11,18 % |

17 595 et 35 199 échantillons, aucune perte. Dans les deux cas, 100 971 817
pas sans repli ni exception, médias identiques à la référence et vblanks
identiques au port antérieur sur 1801–2200. La part de l’aiguilleur augmente
dans les deux profils. L’échantillonnage seul ne permet pas de déterminer
quelle opération explique ce changement. Aucun changement de code.

### Étape 14 — sélection de page AOT, 31 décembre 2026

memscan `772db39a`, m0boy `8571c8ea` après mise à jour. Réutilisation des
deux profils j59 1801–2200, sans nouveau rejeu ni changement du port.

```sh
cd /tmp/j59/window14
for n in 1000003 500009; do
  perf annotate --stdio -i irq-$n.data -s arm920t_aot_run > ann$n
  grep -B10 -A4 'e50aa:' ann$n
done
sed -n '128900,129050p' ../ref/app.c
```

Le décalage de 10 bits du PC et la soustraction de 0x30855 correspondent
au switch de `find` sur les pages de 1 Kio. Sur 1 009 puis 2 196 échantillons
locaux, le chargement du déplacement (e50a5), l’addition de la base (e50aa)
et le saut indirect (e50ad) réunissent 470 puis 995 échantillons, soit
46,58 % et 45,31 %. L’addition seule en reçoit 33,40 % et 34,43 %.
Le décalage possible entre événement et interruption interdit d’attribuer
ce coût à l’addition seule ou d’en déduire un gain attendu.

### Étape 14 — prototype de table ARM/Thumb, 31 décembre 2026

memscan `e7722d86`, m0boy `8571c8ea` à jour. Prototype dans /tmp/j59/dense
uniquement. Dans une copie de ref/app.c, gen.py remplace les 97 premiers
cas de find (jusqu’au premier écart supérieur à 16 pages) par une table
constante de paires de pointeurs indexée par page moins la première page,
puis par is_thumb. Les trous valent zéro, les quatre autres pages conservent
le switch. build.sh compile cette unité avec les options -O1 du port et
lie son objet avant la bibliothèque ARM. Aucun changement de générateur.

```sh
source /tmp/j59/env
bash dense/build.sh
cd window14
GP32_VERIFY_MEDIA=1 DEEPEEL_EVLOG=dense.ev ../dense/replay "$J" - ../checkpoint.state ../inputs 2200
"$DP" desync evdiff after.ev dense.ev
"$DP" desync evdiff ../longref/irq.ev dense.ev --no-pc --kinds frame.audio,frame.pixels
cmp vblanks ../longport/vblanks
for p in port dense dense port port dense; do
  GP32_PERF=1 GP32_VERIFY_MEDIA=1 perf stat --control=fifo:control,ack -D -1 -e instructions:u ../$p/replay "$J" - ../checkpoint.state ../inputs 2200
  cmp media.tsv ../longref/media.tsv
done
```

| Instructions hôte sur 1801–2200 | Passage 1 | Passage 2 | Passage 3 | Médiane |
|---|---:|---:|---:|---:|
| Port | 17 603 172 331 | 17 601 800 404 | 17 601 978 729 | 17 601 978 729 |
| Table | 17 455 971 319 | 17 458 583 873 | 17 454 652 287 | 17 455 971 319 |

Baisse médiane de 0,83 %. À chaque passage, 100 971 817 pas, zéro repli
et zéro exception. Les 33 506 événements du port et les 800 événements
média de référence concordent sans décalage. Comparaisons binaires réussies.
j58 et les ZPK non rejoués pour ce prototype externe limité à j59.

### Étape 14 — table dense intégrée, 31 décembre 2026

memscan `83bee018`, m0boy `8571c8ea` puis `6a867a64`. Le générateur du port
choisit le groupe le plus peuplé parmi ceux d’au moins huit pages, de densité
au moins 50 %, avec un écart maximal de 16 entre pages successives. Les autres
pages gardent le switch. Aucun changement de l’AOT fidèle.

Depuis /tmp/j59 avec SDL factice, `cmake --build build --target emit -j2`,
puis `../../build/emit --port` dans table sous ref, j58, dy, du et lw avec
les mêmes trace.code et image.bin. Vérification des app.part*.c par cmp,
remplacement du seul app.c, `cmake --build port --target replay -j2` pour
j59 et même commande sur native pour les témoins. Rejeux de l’étape 10
avec GP32_VERIFY_MEDIA=1 et DEEPEEL_EVLOG=irq.ev, cartes réinitialisées.
Après correction des chemins des états et témoins dans le script temporaire,
`deepeel desync evdiff` contre window14/after.ev puis gate/irq.ev confirme
33 506 événements j59, 499 j58 et 1 460 par ZPK sans écart. Contre longref
avec `--no-pc --kinds frame.audio,frame.pixels`, 800 événements identiques.
Médias et vblanks identiques par cmp, ainsi que SDRAM, EEPROM et empreintes
de carte disponibles des témoins. Zéro exception. Replis Dyhard 3 932,
Dungeon and Guarder 206, autres zéro. Little Wizard conserve le switch.

Traces ARM uniquement. Test local `python3 dense/test.py && cc -O1 dense/test.c -o dense/test && dense/test`
réussi sur les fonctions find extraites avec identifiants entiers substitués
aux pointeurs. Comparaison avant/après des 2²² pages dans les deux modes,
puis sélection d’une entrée Thumb synthétique.

Même commande perf stat et ordre que le prototype avec dense/baseline et
port/replay. Avant 17 601 639 946, 17 602 430 187, 17 601 664 729 instructions.
Après 17 455 334 060, 17 457 082 366, 17 454 803 000. Médiane −0,83 %,
100 971 817 pas et media.tsv identique à chaque passage.

### Étape 14 — copies de memory_fast, 31 décembre 2026

memscan `2d7f46fe`, m0boy `6a867a64` à jour. Port -O1 inchangé, SDL factice.
Depuis /tmp/j59/window14 avec les tubes de contrôle existants, pour n égal
à 1000003 puis 500009 sur les trames 1801–2200 de j59.

```sh
GP32_PERF=1 GP32_VERIFY_MEDIA=1 perf record --no-buildid-cache --control=fifo:control,ack -D -1 -e instructions:u -c "$n" -o "table-$n.data" ../port/replay "$J" - ../checkpoint.state ../inputs 2200
cmp media.tsv ../longref/media.tsv
cmp vblanks ../longport/vblanks
perf script -i table-$n.data -F ip,sym,symoff > table-$n.txt
perf script --show-mmap-events -i table-$n.data | grep MMAP.*replay
perf report --stdio -i table-$n.data --percent-limit 99
readelf -Ws ../port/replay | grep -E 'FILE .* app.*\.c$| memory_fast$'
```

Regroupement par adresse de début (IP moins déplacement dans le symbole).
Pour retrouver l’adresse ELF, soustraire la base de la projection exécutable
MMAP2 et ajouter son décalage fichier 0x3000. Les pourcentages par copie
ont pour dénominateur les seuls échantillons de memory_fast.

| Unité | Adresse ELF | Période 1 000 003 | Période 500 009 |
|---|---:|---:|---:|
| app.c | 0x11948 | 3 (0,15 %) | 2 (0,05 %) |
| app.part000.c | 0xe9869 | 465 (22,49 %) | 1 009 (24,74 %) |
| app.part001.c | 0x272920 | 306 (14,80 %) | 545 (13,36 %) |
| app.part002.c | 0x4014df | 1 288 (62,28 %) | 2 512 (61,60 %) |
| app.part003.c | 0x55ac66 | 6 (0,29 %) | 10 (0,25 %) |

Toutes copies réunies, 2 068 sur 17 454 (11,85 %) puis 4 078 sur 34 906
(11,68 %), aucune perte. La copie de part002 représente à elle seule
7,38 % puis 7,20 % du total. Ces proportions ne mesurent pas le coût par appel.
Deux fois 100 971 817 pas, zéro repli et zéro exception, médias et vblanks
identiques aux témoins. Aucun changement de code ni rejeu de j58 ou des ZPK.

### Étape 14 — chemins de memory_fast, 31 décembre 2026

memscan `4f6e9d6f`, m0boy `6a867a64` à jour. Réutilisation des captures
table-1000003 et table-500009 de j59, sans modification du port ni rejeu.

```sh
cd /tmp/j59/window14
objdump -d --no-show-raw-insn --start-address=0x4014df --stop-address=0x4019e1 ../port/replay > mf.asm
python3 mf.py > mf
sort -k2nr mf | head -20
sed -n '323,373p' /tmp/gp10-main/targets/gp32/runtime/arm920t.c
```

Le script temporaire compte les lignes de perf script où IP moins déplacement
vaut 0x55f24e8724df puis 0x55650eb834df. Il associe chaque déplacement à
l’instruction ELF 0x4014df + déplacement. Plages de début inclus, fin exclue.

| Plage ELF | Rôle | 1 000 003 | 500 009 |
|---|---|---:|---:|
| 4014df–401541 | Entrée, alignement, contrôle CPU et banque | 418 | 779 |
| 401572–401601 | Taille RAM, écritures en attente, observateurs, pointeur et alignement | 358 | 747 |
| 401601–401611 | Adresse physique et choix lecture/écriture | 64 | 141 |
| 401611–401632 et 40168e–4016a7 | Lecture directe | 133 | 261 |
| 40163f–40168e | Écriture directe | 196 | 311 |
| Autres | Retours, refus et chemin de cache | 119 | 273 |
| Total | app.part002.c | 1 288 | 2 512 |

Les deux premières plages réunissent 60,25 % et 60,75 % des échantillons.
Le branchement après comparaison à ram_size (40158b) en reçoit 124 et 284.
Le décalage d’échantillonnage et l’absence de trace des branches empêchent
d’en déduire le nombre de refus ou le coût de cette comparaison. L’essai
proposé vise à permettre au compilateur de spécialiser les contrôles selon
le type et la largeur d’accès connus à l’appel, sans en supprimer.

### Étape 14 — prototype SDRAM direct, 31 décembre 2026

memscan `02ed4416`, m0boy `6a867a64` à jour. Prototype externe dans
/tmp/j59/ram. Sur une copie de arm920t.c, gen.py extrait la seconde partie
de memory_fast (lecture sur page déjà traduite) dans memory_cached avec
noinline. memory et memory_fast reçoivent always_inline. Les conditions
d’accès SDRAM et le recours final à memory_full sont conservés.

```sh
source /tmp/j59/env
bash ram/build
bash ram/check
cd window14
for p in port ram ram port port ram; do
  GP32_PERF=1 GP32_VERIFY_MEDIA=1 perf stat --control=fifo:control,ack -D -1 -e instructions:u ../$p/replay "$J" - ../checkpoint.state ../inputs 2200
  cmp media.tsv ../longref/media.tsv
done
```

Compilation des cinq unités app*.c avec -Iram avant les options du port
-O1, xargs -P2, même édition de liens avec l’archive ARM remplacée.
nm confirme cinq copies de memory_cached et aucune de memory_fast.
La colonne text de size passe de 5 855 785 à 5 857 705 octets.

SDL factice, GP32_VERIFY_MEDIA=1, DEEPEEL_EVLOG activé pour ram/check.
`deepeel desync evdiff` contre window14/before12.ev puis ref/table/irq.ev
donne 1 002 puis 33 506 événements identiques. Avec
`--no-pc --kinds frame.audio,frame.pixels` contre short puis longref,
24 puis 800 événements identiques. media.tsv et vblanks identiques par cmp.
2 512 252 puis 100 971 817 pas, zéro repli, zéro exception.

| Instructions hôte 1801–2200 | Passage 1 | Passage 2 | Passage 3 |
|---|---:|---:|---:|
| Port | 17 457 006 034 | 17 454 985 559 | 17 457 221 795 |
| Prototype | 15 817 657 287 | 15 819 189 968 | 15 818 295 112 |

Médiane −9,39 %, media.tsv identique aux six passages. Cette mesure porte
sur l’ensemble des changements du prototype. Aucun changement de code dans
les dépôts. Témoins j58 et ZPK réservés à l’intégration.

### Étape 14 — intégration SDRAM directe, 31 décembre 2026

memscan `d351a554`, m0boy `6a867a64` puis `3005e678`. Dans arm920t.c,
la lecture par page déjà traduite passe dans memory_cached. Les attributs
always_inline sur memory et memory_fast et noinline sur memory_cached
sont réservés au port AOT avec __GNUC__. Les autres configurations gardent
inline sans contrainte. Contrôles SDRAM et recours à memory_full conservés.

Depuis /tmp/j59 avec SDL factice, copie préalable du port dans integrated/baseline.
`bash integrated/run` reconstruit par `cmake --build port --target replay -j2`
puis idem dans native pour chaque témoin. `cmp ram/replay port/replay` réussi,
colonne text de size en hausse de 1 920 octets. Vérifications avec
GP32_VERIFY_MEDIA=1, DEEPEEL_EVLOG et `deepeel desync evdiff`.

- j59 1801–1812 puis 1801–2200 contre window14/before12.ev et ref/table/irq.ev,
  1 002 puis 33 506 événements identiques. Contre short puis longref avec
  `--no-pc --kinds frame.audio,frame.pixels`, 24 puis 800 identiques.
  2 512 252 puis 100 971 817 pas, zéro repli, zéro exception.
- Contre table/irq.ev, j58 499 événements identiques, Dyhard, Dungeon and
  Guarder et Little Wizard 1 460 chacun. Replis respectifs 0, 3 932, 206 et 0,
  aucune exception. Médias et vblanks identiques par cmp, ainsi que SDRAM,
  EEPROM et empreintes de carte disponibles des témoins.
- `cmake --build build --target test_arm920t test_s3c2400_port -j2` puis
  `build/runtime/test_arm920t` et `build/runtime/test_s3c2400_port` réussis.

Même perf stat borné et même ordre que le prototype avec integrated/baseline
et port/replay. Avant 17 454 791 984, 17 454 694 612, 17 454 670 329 instructions.
Après 15 817 663 561, 15 821 173 964, 15 818 903 207. Médiane −9,37 %,
media.tsv identique à longref aux six passages.

### Étape 14 — profil après intégration SDRAM, 31 décembre 2026

memscan `9174b3aa`, m0boy `3005e678` à jour. Port -O1 identique par cmp à
integrated/replay. SDL factice, j59 1801–2200 depuis /tmp/j59/window14,
pour n égal à 1000003 puis 500009.

```sh
GP32_PERF=1 GP32_VERIFY_MEDIA=1 perf record --no-buildid-cache --control=fifo:control,ack -D -1 -e instructions:u -c "$n" -o "sdram-$n.data" ../port/replay "$J" - ../checkpoint.state ../inputs 2200
cmp media.tsv ../longref/media.tsv
cmp vblanks ../longport/vblanks
perf script -i sdram-$n.data -F ip,sym,symoff > sdram-$n.txt
perf report --stdio -i sdram-$n.data --percent-limit 99
perf script --show-mmap-events -i sdram-$n.data | grep MMAP.*replay
readelf -Ws ../port/replay | grep -E 'FILE .* app.*\.c$| gp32_access$'
```

| Échantillons par nom de fonction | Période 1 000 003 | Période 500 009 |
|---|---:|---:|
| gp32_access | 1 672 (10,58 %) | 3 265 (10,32 %) |
| armv4t_block | 1 479 (9,35 %) | 2 906 (9,19 %) |
| region_arm_0c21b000 | 1 455 (9,20 %) | 2 867 (9,06 %) |
| arm920t_aot_run | 1 163 (7,36 %) | 2 181 (6,90 %) |
| near_line | 953 (6,03 %) | 1 996 (6,31 %) |
| s3c2400_run | 935 (5,91 %) | 1 776 (5,62 %) |

15 810 puis 31 629 échantillons sans perte. Les régions ARM réunies
représentent 26,84 puis 26,69 %. Le classement par nom agrège les copies
et inclut le code intégré aux appelants. Après regroupement par IP moins
déplacement comme pour memory_fast, la copie de gp32_access de app.part002.c
(ELF 0x40c639, 552 octets) reçoit 1 103 puis 2 177 échantillons, soit
65,97 puis 66,68 % de ce nom. Deux fois 100 971 817 pas, zéro repli et
zéro exception. Médias et vblanks identiques. Aucun code modifié, j58 et
les ZPK non rejoués pour ce profil.

### 31 décembre 2026 — Étape 14, répartition interne de gp32_access

memscan `f2817c0b`, m0boy `3005e678`, déjà à jour après les deux
`git pull --ff-only`. Réutilisation des deux captures j59 1801–2200.
Aucun rejeu ni changement du moteur, j58 et ZPK inchangés.

```sh
cd /tmp/j59/window14
objdump -d --no-show-raw-insn --start-address=0x40c639 --stop-address=0x40c861 ../port/replay >access.asm
python3 access.py
```

Filtrer les lignes gp32_access de sdram-$n.txt par IP moins déplacement
(0x5600ecadc639 puis 0x5557a0425639), puis additionner par plage ELF
de app.part002.c. Bornes finales exclues, préfixe 0x40c omis.

| Plage | Chemin | 1 000 003 | 500 009 |
|---|---|---:|---:|
| 639–67b | Entrée et préparation | 296 | 558 |
| 67b–6b9 | Premiers contrôles SDRAM | 219 | 431 |
| 6b9–70c | Appels hors chemin direct, hors corps appelés | 9 | 6 |
| 70c–742 | Test des périphériques et succès | 124 | 240 |
| 742–761 | Restauration et retour | 109 | 240 |
| 761–788 | Autres contrôles SDRAM | 85 | 190 |
| 788–861 | Transferts et branches restantes | 261 | 512 |
| Total | | 1 103 | 2 177 |

Entrée et retour représentent 405/1 103 et 798/2 177 (36,7 %).
Les sauts suivant la lecture et l’écriture 32 bits recueillent respectivement
109/221 et 65/115 échantillons aux adresses 0x40c7fa et 0x40c7eb.
Le décalage possible de l’IP échantillonnée interdit d’en déduire le coût
des sauts ou un nombre d’accès. Les piles permettront de cibler les appels.

### 31 décembre 2026 — Étape 14, appelants de gp32_access

memscan `1d8510cb`, m0boy `3005e678` à jour après pull --ff-only.
Binaire identique à integrated/replay. Depuis /tmp/j59/window14, SDL
factice, couples (n, f) = (1000003, stacks) puis (500009, stacks2).

```sh
GP32_PERF=1 GP32_VERIFY_MEDIA=1 perf record --call-graph dwarf,2048 --no-buildid-cache --control=fifo:control,ack -D -1 -e instructions:u -c "$n" -o "$f.data" ../port/replay "$J" - ../checkpoint.state ../inputs 2200
cmp media.tsv ../longref/media.tsv
cmp vblanks ../longport/vblanks
perf script --show-mmap-events -i "$f.data" | grep -m1 'MMAP.*replay'
perf evlist -v -i "$f.data"
python3 returns.py
python3 returns2.py
objdump -d --start-address=0x406427 --stop-address=0x406440 ../port/replay
```

perf script ne déroule pas cette fonction. Dans les deux fichiers perf.data,
soustraire la base du premier mapping (0x565473f75000 puis 0x563389984000)
et retenir les IP ELF de 0x40c639 inclus à 0x40c861 exclu. Les scripts
temporaires lisent le retour dans STACK_USER à RSP+0x58, sauf à l’entrée
et au ret (+0), en ajoutant 8 par push encore actif (0x40c6e0/e1 et
0x40c811/12, jusqu’aux add de 0x40c6fb et 0x40c836 inclus). Résolution
par addr2line -fe ../port/replay à l’adresse de retour ELF moins un.

Sur 57 puis 82 adresses distinctes, le retour 0x406436 domine avec
949/1 273 puis 1 822/2 463 échantillons (74,5 puis 74,0 %). Le désassemblage
confirme l’appel indirect de largeur 4 à 0x406432 dans armv4t_block.
Le deuxième retour, 0x41513e, en reçoit 25 puis 52. Ces proportions portent
sur les instructions échantillonnées dans cette copie, pas sur les nombres
d’appels. Deux fois 100 971 817 pas, zéro repli et zéro exception, médias et
vblanks identiques. Aucun code modifié, j58 et ZPK non rejoués.

### 31 décembre 2026 — Étape 14, prototype de transfert multiple

Après les deux pull --ff-only, memscan `9b15e283`, m0boy `1d2424ca`.
Dans /tmp/j59/block uniquement, copies des runtime common et gp32.
Dans armv4t_bus.h, remplacer l’appel indirect de largeur 4 de armv4t_block
par gp32_access avec les mêmes arguments. Dans arm920t_v4t.inc, déclarer
cette fonction avant l’inclusion du bus et la définir en static inline
avec always_inline. Cette liaison directe expérimentale devra rester
optionnelle dans le cœur partagé. Aucun changement de code dans les dépôts.

Depuis /tmp/j59, SDL factice, compilation séquentielle. `bash block/build`
recompile ref/app*.c avec les définitions et options de port/runtime/CMakeFiles/m0_arm920t.dir/flags.make
(-O1), inclut block/gp32/runtime et substitue block/arm.a à libm0_arm920t.a
dans la commande de lien du replay. `size port/replay block/replay` donne
5 857 705 puis 5 563 753 octets de text. La mesure porte sur tout le binaire,
y compris les autres décisions d’intégration du compilateur.

`bash block/check` avec /tmp/opencode/r6502-build-dp/deepeel car build/deepeel
était vide. GP32_VERIFY_MEDIA=1 et DEEPEEL_EVLOG, puis desync evdiff contre
window14/before12.ev et ref/table/irq.ev, 1 002 puis 33 506 événements identiques.
Contre short et longref avec --no-pc --kinds frame.audio,frame.pixels, 24 puis
800 identiques. Trames 1801–1812 puis 1801–2200, 2 512 252 puis 100 971 817 pas.

`bash block/bench` se place dans window14 pour p = port, block, block, port, port, block.

```sh
GP32_PERF=1 GP32_VERIFY_MEDIA=1 perf stat --control=fifo:control,ack -D -1 -e instructions:u ../$p/replay "$J" - ../checkpoint.state ../inputs 2200
cmp media.tsv ../longref/media.tsv
cmp vblanks ../longport/vblanks
```

Port 15 817 816 969, 15 817 666 074, 15 819 606 807 instructions.
Prototype 14 933 861 185, 14 933 616 045, 14 936 084 145. Médiane −5,59 %.
Tous les passages sans repli ni exception, médias et vblanks identiques.
j58 et les trois ZPK inchangés, non rejoués pour ce prototype.

### 31 décembre 2026 — Étape 14, intégration des transferts multiples

memscan `2e12157c`, m0boy `f8eda70e` après actualisation, puis `63d60403`.
Le cœur partagé conserve bus->access par défaut. Le port GP32 sous
M0_ARM_PORT, M0_GP32_AOT et __GNUC__ lie les transferts de mots de
armv4t_block à gp32_access intégré. Les contrôles mémoire restent communs.

Depuis /tmp/j59 avec SDL factice, `bash multi/run` reconstruit uniquement
replay (-j2) dans port puis les quatre native. `cmp block/replay multi/replay`
réussit. Text de size de 5 857 705 à 5 563 753 octets. build/deepeel vide,
même secours que pour le prototype (/tmp/opencode/r6502-build-dp/deepeel).
GP32_VERIFY_MEDIA=1, DEEPEEL_EVLOG et desync evdiff.

- j59 1801–1812 puis 1801–2200 contre window14/before12.ev et ref/table/irq.ev,
  1 002 puis 33 506 événements identiques. Contre short et longref avec
  --no-pc --kinds frame.audio,frame.pixels, 24 puis 800 identiques.
  2 512 252 puis 100 971 817 pas, zéro repli, zéro exception.
- Contre table/irq.ev, j58 499 événements, Dyhard, Dungeon and Guarder
  et Little Wizard 1 460 chacun, tous identiques. Replis respectifs
  0, 3 932, 206 et 0, aucune exception. cmp confirme médias, vblanks,
  SDRAM, EEPROM et empreintes de carte disponibles des témoins.
- `cmake --build build --target test_armv4t_exec test_arm920t test_s3c2400_port -j2`
  puis exécution des trois tests de build/runtime réussie.

`bash multi/bench` reprend le perf stat borné du prototype avec prevmulti
puis multi dans le même ordre alterné. Avant 15 818 000 023, 15 817 653 701,
15 817 447 210 instructions. Après 14 934 273 231, 14 933 578 650,
14 934 956 428. Médiane −5,58 %. Médias et vblanks identiques aux six passages.

### 31 décembre 2026 — Étape 14, profil après spécialisation des transferts multiples

memscan `0cc87213` et m0boy `63d60403` à jour après pull --ff-only.
Depuis /tmp/j59/window14, SDL factice, j59 1801–2200, n = 1000003 puis 500009.

```sh
cmp ../port/replay ../multi/replay
GP32_PERF=1 GP32_VERIFY_MEDIA=1 perf record --no-buildid-cache --control=fifo:control,ack -D -1 -e instructions:u -c "$n" -o "multi-$n.data" ../port/replay "$J" - ../checkpoint.state ../inputs 2200
cmp media.tsv ../longref/media.tsv
cmp vblanks ../longport/vblanks
perf script -i multi-$n.data -F ip,sym,symoff >multi-$n.txt
perf report --stdio -i multi-$n.data --percent-limit 99
perf script --show-mmap-events -i multi-$n.data | grep -m1 'MMAP.*replay'
readelf -Ws ../port/replay | grep -E 'FILE .* app.*\.c$| armv4t_block$'
python3 multi-count.py
```

| Fonction, copies réunies | Période 1 000 003 | Période 500 009 |
|---|---:|---:|
| armv4t_block | 1 998 (13,38 %) | 3 875 (12,97 %) |
| region_arm_0c21b000 | 1 216 (8,14 %) | 2 554 (8,55 %) |
| arm920t_aot_run | 1 043 (6,99 %) | 2 093 (7,01 %) |
| s3c2400_run | 1 039 (6,96 %) | 1 764 (5,91 %) |
| near_line | 1 026 (6,87 %) | 2 344 (7,85 %) |
| main | 748 (5,01 %) | 1 493 (5,00 %) |
| color | 673 (4,51 %) | 1 634 (5,47 %) |

14 931 puis 29 868 échantillons sans perte, dont 266 puis 856 sans symbole,
inclus dans les totaux. Les régions ARM réunies représentent 25,39 et 25,47 %.
En soustrayant de chaque IP le déplacement dans le symbole et la base ELF
(0x55935b3c4000 puis 0x557417946000), la copie de armv4t_block de app.part002.c
(0x3c54f0, 1 960 octets) reçoit 1 986 puis 3 846 échantillons. Ces chiffres
incluent les accès mémoire désormais intégrés dans la boucle. Aucun échantillon
attribué séparément à gp32_access. Deux fois 100 971 817 pas, zéro repli et
zéro exception, médias et vblanks identiques. Aucun code modifié, j58 et
les ZPK non rejoués pour ce profil.

### 31 décembre 2026 — Étape 14, boucle de sélection des registres

memscan `b3ad4b58`, m0boy `63d60403` à jour après pull --ff-only.
Réutilisation des deux captures multi de j59 1801–2200 dans /tmp/j59/window14.

```sh
cmp ../port/replay ../multi/replay
objdump -d --no-show-raw-insn --start-address=0x3c54f0 --stop-address=0x3c5c98 ../multi/replay >multi.asm
python3 multi-ip.py >multi.hot
python3 multi-ranges.py
```

Soustraire la base ELF indiquée au jalon précédent des IP de armv4t_block
dans multi-$n.txt. Restreindre à la copie de app.part002.c, puis sommer
les plages ci-dessous (préfixe 0x3c5 omis, fin exclue). Sélection de plages
sur 1 986 et 3 846 échantillons, sans additionner la sous-plage du masque.

| Plage | Opération | 1 000 003 | 500 009 |
|---|---|---:|---:|
| 7b7–7d4 | Avancement, fin de boucle et sélection | 577 (29,05 %) | 797 (20,72 %) |
| dont 7c7–7d4 | Test du bit de registre | 401 (20,19 %) | 524 (13,62 %) |
| 6de–73c et 861–888 | Préparation et contrôles SDRAM | 452 (22,76 %) | 1 032 (26,83 %) |
| 888–8d4 | Transfert direct et boutisme | 153 (7,70 %) | 425 (11,05 %) |
| 73c–773 | Site d’appel du chemin lent | 0 | 0 |

Les deux premières grandes plages changent de rang. Le décalage possible
de l’IP et la sensibilité à la période ne permettent ni de prédire un gain
ni de conclure que le chemin lent ne sert jamais. Le parcours des 16 indices
dans armv4t_bus.h peut être testé isolément en conservant le traitement
du masque vide, l’ordre des registres et les règles d’abandon.
Aucun changement moteur, aucun rejeu de j59, j58 ou des ZPK.

### 31 décembre 2026 — Étape 14, prototype de parcours des bits actifs

Après pull --ff-only, memscan `58f963d8`, m0boy `77ca6124` (worktree
/tmp/gp10-main). Sous /tmp/j59/bits uniquement, copie des runtime common
et gp32. Dans armv4t_block, après traitement du masque vide, initialiser
bits à list & 0xffffu, prendre __builtin_ctz(bits) tant que bits est non nul
et effacer le bit bas par bits &= bits - 1. Ordre identique à la boucle
initiale pour les 65 536 masques dans le contrôle isolé.

```sh
source /tmp/j59/env
(cd bits && cc -O1 masks.c -o masks && ./masks)
bash bits/build
bash bits/bench
```

Compilation séquentielle -O1, SDL factice. Sur 1801–1812 puis 1801–2200,
deepeel desync evdiff retrouve les 1 002 puis 33 506 événements du port
et les 24 puis 800 événements audio et image de l’interpréteur, écart
maximal nul. cmp media.tsv et vblanks identiques. Respectivement 2 512 252
et 100 971 817 pas, zéro repli et zéro exception.

perf stat instructions:u sur 400 trames, ordre A B B A A B, mêmes médias
et vblanks à chaque passe. A (port) 14 933 654 122, 14 933 943 690,
14 935 579 426. B (prototype) 14 323 640 092, 14 323 718 441,
14 325 721 053. Médiane en baisse de 4,09 %, section text en hausse
de 384 octets. Aucun changement moteur publié, j58 et ZPK non rejoués.

### 31 décembre 2026 — Étape 14, intégration du parcours des bits actifs

Après pull --ff-only, memscan `1e3a7979`, m0boy `77ca6124` puis `60d11060`.
M0_ARMV4T_SPARSE_LIST active le parcours uniquement sous M0_ARM_PORT,
M0_GP32_AOT et __GNUC__. Les autres configurations gardent la boucle initiale.

Sous /tmp/j59, SDL factice, `bash active/run` reconstruit les cinq replay
avec -j2 et lance GP32_VERIFY_MEDIA=1, DEEPEEL_EVLOG et build/deepeel
desync evdiff. `cmp active/replay bits/replay` confirme le binaire du prototype.

- j59 1801–1812 et 1801–2200, 1 002 et 33 506 événements identiques au
  port précédent, 24 et 800 événements frame.audio,frame.pixels identiques
  à l’interpréteur avec --no-pc. Aucun décalage. Médias et vblanks identiques.
  2 512 252 et 100 971 817 pas, zéro repli, zéro exception.
- j58 499 événements, Dyhard, Dungeon and Guarder et Little Wizard 1 460
  chacun, identiques à table/irq.ev. Replis inchangés (0, 3 932, 206, 0),
  aucune exception. cmp valide médias, pixels, SDRAM, vblanks, EEPROM et
  empreintes de carte disponibles.
- `cmake --build build --target test_armv4t_exec test_arm920t test_s3c2400_port -j2`
  puis exécution des trois tests de build/runtime réussie.
- `bash active/bench`, perf stat instructions:u, ordre A B B A A B.
  A avant 14 934 882 302, 14 944 986 936, 14 942 124 431.
  B après 14 323 507 064, 14 323 653 179, 14 323 400 271.
  Médiane en baisse de 4,14 %, médias et vblanks identiques à chaque passe.

### 31 décembre 2026 — Étape 14, profil après parcours des bits actifs

memscan `fc9364bb`, m0boy `60d11060` à jour après pull --ff-only.
Sous /tmp/j59/window14, j59 1801–2200, SDL factice, sans reconstruction
après vérification du binaire intégré.

```sh
source /tmp/j59/env
cd window14
cmp ../port/replay ../active/replay
for n in 1000003 500009; do
  GP32_PERF=1 GP32_VERIFY_MEDIA=1 perf record --no-buildid-cache --control=fifo:control,ack -D -1 -e instructions:u -c "$n" -o "active-$n.data" ../port/replay "$J" - ../checkpoint.state ../inputs 2200
  cmp media.tsv ../longref/media.tsv
  cmp vblanks ../longport/vblanks
  perf script -i active-$n.data -F ip,sym,symoff >active-$n.txt
  perf script --show-mmap-events -i active-$n.data | grep -m1 'MMAP.*replay'
done
readelf -Ws ../port/replay | grep -E 'FILE .* app.*\.c$| armv4t_block$'
python3 active-count.py
```

| Fonction, copies réunies | 1 000 003 | 500 009 |
|---|---:|---:|
| armv4t_block | 1 394 (9,74 %) | 2 865 (10,00 %) |
| arm920t_aot_run | 1 529 (10,68 %) | 2 263 (7,90 %) |
| region_arm_0c21b000 | 1 050 (7,33 %) | 2 550 (8,90 %) |
| near_line | 1 009 (7,05 %) | 2 367 (8,26 %) |
| s3c2400_run | 1 096 (7,66 %) | 1 788 (6,24 %) |
| Total des échantillons | 14 317 | 28 643 |

Le premier rang change avec la période. Seul armv4t_block reste dans les
deux premiers aux deux périodes. Après soustraction des bases ELF
0x55f507b65000 et 0x55e40ea33000 et du déplacement dans le symbole,
1 387 puis 2 839 de ses échantillons viennent de app.part002.c
(0x3c55b0, 2 036 octets). Les deux rejeux donnent 100 971 817 pas,
zéro repli, zéro exception, médias et vblanks identiques. Aucun changement
moteur, j58 et ZPK non rejoués pour ce profil.

### 31 décembre 2026 — Étape 14, contrôles SDRAM des transferts multiples

memscan `e4afc6ee`, m0boy `60d11060` à jour après pull --ff-only.
Réutilisation des profils active de j59 1801–2200 dans /tmp/j59/window14.
Binaire identique à celui des captures (identifiant ELF
714511afe68e0bd31be9a98c759761e91f5dc4dd).

```sh
cmp ../port/replay ../active/replay
readelf -n ../active/replay
objdump -d --no-show-raw-insn --start-address=0x3c55b0 --stop-address=0x3c5da4 ../active/replay > active.asm
python3 active-ip.py
python3 active-ranges.py
```

Soustraire les bases ELF du jalon précédent aux IP des deux active-*.txt.
Limiter à la copie de app.part002.c (1 387 et 2 839 échantillons).
Plages sélectionnées, préfixe 0x3c5 omis, fin exclue.

| Plage | Opération | 1 000 003 | 500 009 |
|---|---|---:|---:|
| 7c5–7e2 | Préparation de l’accès | 47 (3,39 %) | 107 (3,77 %) |
| 7e2–825 et 928–94f | Alignement et contrôles SDRAM | 409 (29,49 %) | 910 (32,05 %) |
| 94f–99b | Transfert direct et boutisme | 240 (17,30 %) | 474 (16,70 %) |
| 825–85c | Appel du chemin lent | 0 | 0 |
| 898–8b2 | Avancement et sélection du bit | 43 (3,10 %) | 68 (2,40 %) |

La préparation et les contrôles réunis représentent 32,88 et 35,82 %.
Le décalage possible de l’IP interdit d’attribuer ce coût à un branchement
précis ou d’en déduire le gain réalisable. Garder les contrôles par mot
si la plage complète ne peut être validée, y compris en cas de débordement.
Pour un masque vide, distinguer le seul mot transféré des 64 octets de
mise à jour de la base. Aucun changement moteur ni nouveau rejeu.

### 31 décembre 2026 — Étape 14, prototype de validation de plage SDRAM

Après pull --ff-only, memscan `f36fd451`, m0boy `60d11060`.
Prototype dans /tmp/j59/span uniquement. Dans arm920t_v4t.inc,
gp32_direct_span vérifie la banque par soustraction de la longueur avant
addition, la RAM disponible, le contrôle MMU et l’alignement, les écritures
en attente et les observateurs. Dans armv4t_bus.h, calculer la longueur
avant expansion du masque vide (4 octets transférés, 64 pour la base).
Si la plage est admissible, garder GP32_RAM et le boutisme par mot.
Sinon conserver gp32_access par mot, y compris les abandons.

```sh
source /tmp/j59/env
(cd span && cc -O1 -Igp32/runtime bounds.c -o bounds && ./bounds)
bash span/build
bash span/bench
```

420 864 comparaisons du prédicat avec les contrôles par mot réussies
(tailles de RAM, limites de banque, débordement, alignement, MMU et
écritures en attente, sans observateurs). Construction séquentielle -O1,
SDL factice. Sur j59 1801–1812 puis 1801–2200, deepeel desync evdiff
retrouve 1 002 puis 33 506 événements du port et 24 puis 800 événements
audio et vidéo de l’interpréteur, sans décalage. Médias et vblanks
identiques par cmp. 2 512 252 puis 100 971 817 pas, zéro repli et exception.

Sur 400 trames, perf stat instructions:u, ordre A B B A A B.
A (port) 14 323 640 388, 14 324 844 848, 14 323 626 295.
B (prototype) 13 984 006 404, 13 983 945 036, 13 984 479 449.
Médiane −2,37 %, section text +1 728 octets. Médias et vblanks identiques
sur les six passes. Aucun code moteur publié. j58 et ZPK non rejoués.

### 31 décembre 2026 — Étape 14, intégration de la validation de plage SDRAM

Après pull --ff-only, memscan `c747a0f1`, m0boy `60d11060` puis `33f7cd1c`.
Le cœur commun propose deux opérations facultatives, validation de plage
et transfert direct d’un mot. Le port AOT GP32 fournit les deux dans
arm920t_v4t.inc. Si la plage échoue, chaque mot suit le chemin initial.
La section text de j59 passe de 5 564 137 à 5 565 545 octets, soit
320 octets de moins que le prototype dont le code était directement
dans la boucle du cœur commun.

Sous /tmp/j59 avec SDL factice, `bash ranged/run` reconstruit uniquement
les cinq replay (-j2), puis GP32_VERIFY_MEDIA=1, DEEPEEL_EVLOG et
build/deepeel desync evdiff donnent les résultats suivants.

- j59 1801–1812 puis 1801–2200, 1 002 puis 33 506 événements identiques
  au port précédent, 24 puis 800 événements audio et image identiques
  à l’interpréteur (--no-pc), sans décalage. Médias et vblanks identiques.
  2 512 252 puis 100 971 817 pas, zéro repli, zéro exception.
- j58 499 événements, Dyhard, Dungeon and Guarder et Little Wizard
  1 460 chacun, tous identiques. Replis inchangés (0, 3 932, 206, 0),
  aucune exception. cmp valide médias, pixels, SDRAM, vblanks, EEPROM
  et empreintes de carte disponibles.
- `cc -O1 -I"$M/targets/gp32/runtime" ranged/bounds.c -o ranged/bounds && ranged/bounds`
  avec gp32_direct_span extrait du code intégré, 420 864 cas réussis.
  `cmake --build build --target test_armv4t_exec test_arm920t test_s3c2400_port -j2`
  puis exécution des trois tests de build/runtime réussie.
- `bash ranged/bench`, perf stat instructions:u, ordre A B B A A B.
  A avant 14 324 012 252, 14 323 405 688, 14 323 511 239.
  B après 14 011 120 048, 14 013 047 784, 14 011 221 735.
  Médiane −2,18 %, médias et vblanks identiques sur les six passes.

### 31 décembre 2026 — Étape 14, conversion LCD groupée

Après pull --ff-only, memscan `892e5e85`, m0boy `33f7cd1c` puis `ded47ea3`.
Sous /tmp/j59 avec SDL factice, j59 1801–2200, GP32_PERF=1 GP32_VERIFY_MEDIA=1,
`perf record --no-buildid-cache --control=fifo:control,ack -D -1 -e instructions:u -c "$n"`
sur port/replay puis `perf script -F ip,sym,symoff` et window14/ranged-count.py.
Aux périodes 1 000 003 et 500 009, 14 006 et 28 020 échantillons.
near_line pèse 8,00 et 8,28 %, color 5,82 et 5,67 %. Médias et vblanks identiques.
Les profils ranged précèdent la modification du LCD.

La conversion RGB555 place les composantes dans trois octets et réplique
ensemble le bit d’intensité et les deux bits de poids fort par canal.
`cc -O1 rgb/colors.c -o rgb/colors && rgb/colors` compare les deux fonctions
sur les 65 536 entrées sans écart. Section text +128 octets.
`cmake --build build --target test_s3c2400 test_s3c2400_port -j2` puis
exécution des deux tests de build/runtime réussie.

`bash rgb/run` (-j2, GP32_VERIFY_MEDIA=1, DEEPEEL_EVLOG, deepeel desync evdiff)
valide 1 002 puis 33 506 événements du port sur 1801–1812 puis 1801–2200,
24 puis 800 événements audio et image de l’interpréteur (--no-pc), sans décalage.
Aucun repli ni exception sur j59. Témoins identiques, j58 499 événements,
Dyhard, Dungeon and Guarder et Little Wizard 1 460 chacun, replis 0, 3 932,
206 et 0 respectivement. cmp valide médias, vblanks et états témoins disponibles.

`bash rgb/bench`, perf stat instructions:u, ordre A B B A A B, 400 trames.
A avant 14 011 359 547, 14 011 298 921, 14 011 211 377.
B après 13 765 470 897, 13 767 824 596, 13 765 352 846.
Médiane −1,75 %, médias et vblanks identiques sur les six passes.

### 31 décembre 2026 — Étape 14, accès direct aux lignes d’instructions

Après pull --ff-only, memscan `d7520398`, m0boy `ded47ea3`. Correctif publié
sous `63b10607` après rebase sur `f40a55f7` (changements distants SNES seuls).
Dans /tmp/j59, objdump -d de ranged/replay et profils window14/ranged-*.txt.
Répartition de near_line aux périodes 1 000 003 et 500 009, bornes en hexadécimal
relatives au symbole, seconde série pour la copie à 0x251806.

| Plage | Autres copies | Copie 0x251806 | 1 000 003 | 500 009 |
|---|---|---|---:|---:|
| Entrée et mode | 00–2c | 00–33 | 418 | 869 |
| Adresse et limites SDRAM | 2d–4c | 34–5b | 442 | 939 |
| Pointeur et observateur | 4d–64 | 5c–77 | 158 | 315 |
| Reste | dès 65 | dès 78 | 102 | 197 |

Le générateur isole la recherche de cache dans near_cached, groupe les bits
de contrôle et calcule la fin de ligne sur 32 bits après contrôle de banque.
`python line/test.py` puis compilation -O1 et exécution de line/test comparent
les pointeurs avant et après sur 10 488 320 cas synthétiques sans écart.
`bash line/gen` reconstruit emit et les cinq replay à -j2, SDL factice,
emit --port avec les mêmes traces et images, app.c identiques par cmp.
Section text de j59 réduite de 42 176 octets.

GP32_VERIFY_MEDIA=1, DEEPEEL_EVLOG et deepeel desync evdiff sur j59
1801–1812 puis 1801–2200 donnent 1 002 puis 33 506 événements identiques,
24 puis 800 événements audio et vidéo identiques à l’interpréteur (--no-pc).
Aucun décalage, repli ou exception. j58 499 événements, Dyhard, Dungeon and
Guarder et Little Wizard 1 460 chacun, tous identiques. Replis 0, 3 932, 206,
0 respectivement. Médias, vblanks et états témoins disponibles identiques par cmp.

`bash line/bench`, perf stat instructions:u, 400 trames, ordre A B B A A B.
A avant 13 765 616 738, 13 765 501 767, 13 765 213 603.
B après 13 386 988 546, 13 385 276 003, 13 387 559 154.
Médiane −2,75 %, médias et vblanks identiques sur les six passes.

## 31 décembre 2026 — Étape 14, test IIS en ligne

Départ memscan 0ebd8ff6 et m0boy 63b10607, résultat m0boy 995906fc.
Sous /tmp/j59 avec SDL factice, perf record -e instructions:u -c 1000003
puis 500009 sur 1801–2200, perf script -F ip,sym,symoff et line-count.py.
audio_running représente 569/13 381 puis 962/26 769 échantillons.
arm920t_aot_run en représente 8,36 puis 8,11 %. Le simple inline supprime
l’appel à audio_running à -O1 (nm), pour 128 octets de texte en plus.

bash iishot/run, compilation -j2 et GP32_VERIFY_MEDIA=1, DEEPEEL_EVLOG,
deepeel desync evdiff. Sur 1801–1812 puis 1801–2200, 1 002 puis 33 506
événements identiques, dont contrôle séparé de 24 puis 800 événements
frame.audio et frame.pixels contre l’interpréteur avec --no-pc.
Aucun décalage, repli ou exception sur j59. j58 499 événements, Dyhard,
Dungeon and Guarder et Little Wizard 1 460 chacun, tous identiques.
Replis respectifs 0, 3 932, 206 et 0. Médias, vblanks et états témoins
disponibles identiques par cmp. test_s3c2400 et test_s3c2400_port passent.

bash iishot/bench, perf stat -e instructions:u sur 400 trames, A B B A A B.
A avant 13 384 535 488, 13 385 120 105, 13 386 638 222.
B après 13 002 391 137, 13 001 788 240, 13 002 047 933.
Médiane −2,86 %, médias et vblanks identiques aux six passages.

## 31 décembre 2026 — Étape 14, table des pages ARM ou Thumb

Départ memscan a88e6eb9, m0boy 995906fc, intégration f40752dc.
Sous /tmp/j59, SDL factice, perf record -e instructions:u -c 1000003
puis 500009, perf script -F ip,sym,symoff et objdump -d.
arm920t_aot_run recueille 1 366/12 998 puis 2 646/26 003 échantillons,
dont 440 et 968 à +0x22 juste après la lecture de table.
Un seul pointeur par page suffit si toute la plage dense utilise le même
mode. Les pages isolées gardent leur sélection indépendante.

bash oneisa/gen, emit --port, parties app.part*.c identiques par cmp.
Après saturation du quota temporaire, déduplication de copies identiques
et compression de témoins temporaires sous /tmp, puis bash oneisa/run à -j2.
python3 oneisa/pages.py et gcc -O1 comparent les deux sélections sur les
2^22 pages et les deux modes des cinq programmes, aucun écart.
oneisa/synth/test.py vérifie les plages ARM, Thumb et mixtes avec page isolée.

GP32_VERIFY_MEDIA=1, DEEPEEL_EVLOG et deepeel desync evdiff sur j59
1801–1812 puis 1801–2200, 1 002 puis 33 506 événements identiques,
24 puis 800 événements audio et vidéo identiques à l’interpréteur (--no-pc).
Aucun décalage, repli ou exception. j58 499 événements, Dyhard, Dungeon and
Guarder et Little Wizard 1 460 chacun, tous identiques. Replis respectifs
0, 3 932, 206, 0. Médias, vblanks et états témoins disponibles identiques par cmp.

bash oneisa/bench, perf stat -e instructions:u sur 400 trames, A B B A A B.
A avant 13 002 048 349, 13 001 673 530, 13 005 651 925.
B après 12 970 436 714, 12 970 431 171, 12 970 610 876.
Médiane −0,24 %, médias et vblanks identiques aux six passages.
size indique 3 668 puis 2 564 octets de données, texte inchangé en taille.

## 31 décembre 2026 — Étape 14, sortie IRQ sur écriture IIS

Départ memscan 919d458d et m0boy 4b140267, intégration 7bcfa3c4.
Sous /tmp/j59, SDL factice, perf record -e instructions:u -c 1000003
puis 500009, perf script -F ip,sym,symoff et objdump -d. La zone
+0x3b0 à +0x47f de s3c2400_run concentre 897/979 puis 1 779/1 970
échantillons de la fonction. Les écritures de contrôle et de mode IIS
passent par s3c2400_sync qui annule idle_budget. Le test du budget suffit
donc à sortir de la boucle avant de réévaluer le flux.

cmake --build build --target test_s3c2400 test_s3c2400_port -j2 et les
deux exécutables passent, y compris le nouvel arrêt IIS en pleine IRQ.
Après saturation du quota temporaire, compression de copies de travail
sous /tmp puis bash iisguard/run à -j2. GP32_VERIFY_MEDIA=1, DEEPEEL_EVLOG
et deepeel desync evdiff sur j59 1801–1812 puis 1801–2200 donnent
1 002 puis 33 506 événements identiques, 24 puis 800 événements audio et
vidéo identiques à l’interpréteur (--no-pc). Aucun décalage, repli ou
exception. j58 499 événements, Dyhard, Dungeon and Guarder et Little
Wizard 1 460 chacun, tous identiques. Replis respectifs 0, 3 932, 206, 0.
Médias, vblanks et états témoins disponibles identiques par cmp.

bash iisguard/bench, perf stat -e instructions:u sur 400 trames, A B B A A B.
A avant 12 970 694 311, 12 970 498 482, 12 970 609 291.
B après 12 667 791 006, 12 673 273 605, 12 667 879 631.
Médiane −2,33 %, médias et vblanks identiques aux six passages.

## 31 décembre 2026 — Étape 14, palette LCD 8 bits

Départ memscan 7079f8fc et m0boy 7bcfa3c4, intégration 3a8a4e91.
Sous /tmp/j59, SDL factice, perf record -e instructions:u -c 1000003
puis 500009, perf script -F ip,sym,symoff et objdump -d. La boucle
8 bits (+0x1a0 à +0x1ff) concentre 817/824 et 1 640/1 666 échantillons
de lcd_scanline. Chaque ligne copiée compare les 256 entrées brutes
avant de réutiliser les couleurs ARGB. Les lectures observées et la RAM
externe gardent leur chemin. size donne +192 octets de texte et +2 048
octets de BSS (cache par fil, global en mode machine unique).

cmake --build build --target test_s3c2400 -j2 et build/runtime/test_s3c2400
passent avec le test noir, blanc, noir sur la même image indexée.
bash lcdpal/run à -j2, GP32_VERIFY_MEDIA=1, DEEPEEL_EVLOG et deepeel
desync evdiff sur j59 1801–1812 puis 1801–2200 donnent 1 002 puis 33 506
événements identiques, 24 puis 800 événements audio et vidéo identiques
à l’interpréteur (--no-pc). Aucun décalage, repli ou exception. j58 499
événements, Dyhard, Dungeon and Guarder et Little Wizard 1 460 chacun,
tous identiques. Replis respectifs 0, 3 932, 206, 0. Médias, vblanks et
états témoins disponibles identiques par cmp.

bash lcdpal/bench, perf stat -e instructions:u sur 400 trames, A B B A A B.
A avant 12 667 810 072, 12 668 045 891, 12 667 792 378.
B après 12 107 704 011, 12 107 351 440, 12 107 539 854.
Médiane −4,42 %, médias et vblanks identiques aux six passages.

## 31 décembre 2026 — Étape 14, gestionnaire sous IIS enchaîné dans la région

Départ m0boy 3a8a4e91. perf record -e instructions:u -c 1000003 puis 500009 sur
j59 1801–2200 : region_arm_0c21b000 en tête (11,72 et 11,93 %), devant
armv4t_block. Une copie instrumentée hors dépôt montre la boucle
0c21b6f0–0c21b754 entrant dans la région à chaque instruction (984 000 entrées
par adresse) : pendant la transmission IIS, le port donnait au gestionnaire un
budget d'une instruction, soit le dispatch et le cadre de pile de la région à
chaque fois.

stream_step() accorde l'instruction suivante sur place, avec les contrôles et le
débit d'horloge de la boucle de s3c2400_run ; left reste à 1, donc les blocs
fusionnés et les fonctions formées restent fermés. L'AOT fidèle est inchangé.

Projets régénérés (emit --port), deepeel desync evdiff : j59 33 506 événements,
j58 499, les trois ZPK 1 460 chacun, tous identiques ; médias, vblanks, SDRAM,
EEPROM et cartes identiques par cmp. ctest -R 'gp32|arm|s3c|smc' de m0boy, 12
sur 12. perf stat -e instructions:u, A B B A A B :
A avant 12 111 446 248, 12 107 469 642, 12 109 793 598.
B après 8 096 661 235, 8 096 874 202, 8 096 618 505.
Médiane −33,1 %.

Après intégration, perf record aux deux périodes : region_arm_0c21b000 12,9 %,
stream_step 10,0 à 10,3 %, puis une traîne. stream_step forcée en ligne
(prototype hors dépôt) : 8,097 à 7,885 milliards d’instructions (−2,6 %),
texte +674 Ko (+8,7 %). Rejeté. Étape 14 close.
