# Cortex-M0+ (META, Pokitto) — journal

## 28 décembre 2026 — étape 1 : machine unifiée

Branche `ag-m0p-1228` des deux dépôts, à partir de m0boy `4f35dd1e`. Plan :
[recompilation M0+](../RECOMPILATION-M0PLUS.fr.md).

### Ce qui change

- `m0boy/targets/m0plus/runtime/lpc11u68.c` : carte LPC11U68 sur `M0Machine`, écrite d'après UM10732 (flash,
  SRAM 32 Kio, SRAM1 et RAM USB de 2 Kio, GPIO et IOCON, horloge et PLL, CT32B0/1, SSP sans esclave,
  stockage des autres registres lus par les micrologiciels). deepeel et le programme recompilé lient ce module.
- Programme recompilé Pokitto : `m0_native_pc [--interp] [--steps N] [--input FICHIER]` passe par cette carte.
  Le projet se génère sans `targets/m0plus/gm0` ; quand ces sources sont là, la visionneuse gm0 reste émise à part.
- META : `m0_firmware_pc` ouvre la fenêtre commune de m0boy (`pc_frontend.c`) au lieu de la sienne.
  `--frames N --window` l'ouvre avec une durée bornée. États sauvegardés F5/F7 toujours absents.
- deepeel : `dp_machine_m0plus` n'a plus de modèle Pokitto à lui ; `wram` fait 32 Kio ; la trame Pokitto suit
  l'horloge programmée (1/60 s) au lieu de 800 000 cycles.
- Profils deepeel : IRQ Pokitto CT32B0 18, CT32B1 19, SSP0 20, SSP1 14, USART0 21 ; META SERCOM4 13 ;
  offsets GCLK et DPLL, et `SYSCTRL_PCLKSR` à la place d'un faux `INTFLAG` (DS40001882L 15.7 et 17.8).

Aucune `VERSION` de console n'est incrémentée : le chemin M0+ n'en a pas.

### Écarts de l'audit périphériques

| Écart de [l'audit](../../audits/m0plus.fr.md) | Vérification | État |
|---|---|---|
| 1 boutons Pokitto inversés, tirage ignoré | confirmé dans le code | corrigé ; `lpc11u68_board`, `m0plus_machine` |
| 2 CT32B limité à MR0, IRQ 16/17 | confirmé (UM10732 : 18 et 19) | corrigé ; `lpc11u68_board`, bout en bout |
| 3 PLL jamais verrouillée | confirmé | corrigé ; `lpc11u68_board`. L'effet décrit (« SysTick 4× trop fréquent ») n'est pas établi : le modèle compte des cycles |
| 4 SSP sans `SR` | confirmé | corrigé ; `lpc11u68_board`. Aucune carte SD derrière : une réponse vaut 0xFF |
| 7 RAM de 40 Kio | confirmé | Pokitto ramené à 32 Kio ; **META laissé à 40 Kio** (accepté par gm0 pour SdFat) : à décider |
| 8 GCLK6, 9 `PCLKSR` (`samd21.c`) | déjà corrigés par `e217a24e` | test ajouté : `samd21_clocks` |
| 14 MPIN inversé, port 2 confondu avec le port 0 | confirmé | corrigé ; `lpc11u68_board` |
| 19 à 20, profils | confirmés pour les IRQ et offsets | corrigés, sans test dédié |
| 10 carte SD META absente | confirmé | non fait (étape 3) |
| 11 à 13, 15 à 17 : cœur ARMv6-M (exceptions, alignement, `CBZ`/`CBNZ`, PSP) | non revérifiés ici | étapes 3 et 4 |
| 5, 6, 13, 18 : propres à gm0 | non revérifiés | gm0 gardé en l'état |

Le bouton D du Pokitto est câblé sur P0_1 : broche reprise du modèle précédent, non vérifiée sur un schéma.

### Absent de la carte Pokitto commune

Écran, son, carte SD, EEPROM et IAP, DMA, USB, I2C. UART, ADC (lit 0x800), RTC et SCT ne font que stocker.
Une lecture non modélisée rend 0.

### Vérifications

Construction `-DDP_LTO=OFF -DM0BOY_LTO=OFF`, `-j1`.

- `ctest -R 'm0plus|_(meta|pokitto)$'` (deepeel) : 6/6 (`m0plus_machine` est nouveau).
- CTest m0boy (`-DBUILD_TESTS=ON`) `m0plus_cpu_core`, `lpc11u68_board`, `samd21_clocks`, `gm0_scs`,
  `profile_gm0_sessions` : 5/5.
- `tests/test_m0plus_e2e.py` et `tests/test_m0plus_random.py`, lancés directement : réussis. Le premier génère
  désormais un projet Pokitto depuis un arbre de cibles sans gm0, vérifie qu'aucun fichier ne le mentionne, et
  compare AOT et interpréteur avec interruptions CT32B0, trois banques, GPIO et entrées.
  `test_lpc11u68.c` et `test_samd21_clocks.c` passent aussi sous ASan et UBSan.

| Instructions hôte par instruction invitée | Référence | Après l'étape 1 |
|---|---:|---:|
| META, AOT | 12,11 à 12,33 | 12,44 |
| Pokitto, AOT | 18,67 à 19,00 | 19,02 |

Un premier essai donnait 13,00 sur META : la borne de RAM était devenue variable dans le chemin natif ; elle est
de nouveau constante (`M0_RAM_BYTES`). L'écart restant n'a pas été mesuré contre une construction de la
révision de départ sur cette machine.

Non fait : aucun micrologiciel réel, aucun essai matériel, aucun rejeu audiovisuel, fenêtre vérifiée seulement
avec le pilote SDL `dummy`, projet AKA META non reconstruit, suites complètes non lancées.

### gm0 : ce qui reste et pourquoi

L'[inventaire](../RECOMPILATION-M0PLUS.fr.md#inventaire-des-usages-de-gm0-28-décembre-2026) donne les usages et
les trois décisions demandées. La sortie de l'étape 1 « supprimer la copie des sources et l'émission parallèle »
n'est pas atteinte : la visionneuse est le seul moyen de voir et d'entendre un firmware Pokitto.

## 28 décembre 2026 — écran, son, carte SD, mémoire non volatile et DMA sur les cartes communes

Révisions : m0boy `a96b2649` (accord MIT), `e2eb94d1` (cartes) et `dfe0073b` (hôte) sur `ag-m0p-1228`. Comparaison de la copie
intégrée et du dépôt externe, provenance et licences : voir le [plan](../RECOMPILATION-M0PLUS.fr.md). Le
propriétaire a accepté que le code repris de gm0 soit publié sous MIT dans m0boy.

Construction `-DM0BOY_LTO=OFF`, `-j1`, SDL `dummy`.

- CTest m0boy `m0plus_cpu_core`, `lpc11u68_board`, `samd21_clocks`, `m0_sdcard`, `samd21_board`,
  `lpc11u68_devices`, `m0plus_native_end_to_end`, `m0plus_random`, `profile_gm0_sessions`, `gm0_scs` :
  **10/10**. Le test de bout en bout compare désormais les empreintes d'image et de son de la fenêtre
  Pokitto à celles du programme sans fenêtre.
- Micrologiciels META réels, locaux, hors dépôt (`m0_headless --sd`, 600 à 900 trames) : sept affichent leur
  écran avec 32 Kio de RAM, aucun accès au-delà. Cats and Coins : 9 secteurs lus, 15 écrits.
- Micrologiciels Pokitto réels (`m0_native_pc`, sans couverture, donc interprétés, 900 trames) : Pandemic en
  jeu avec du son (77 valeurs d'échantillon distinctes) ; `file_gb` à l'écran de volume, son muet à ce stade.
  Ils restaient noirs tant que la PLL USB et l'ADC n'étaient pas modélisés (`USBPLLSTAT`, `CALMODE`,
  `SEQA_GDAT`).

Non fait : aucune comparaison avec une console ni avec une référence indépendante (les captures n'ont pas été
passées à `deepeel desync`, étape 2) ; pas de fenêtre réelle ; volume I2C, USB, USART, chien de garde absents ;
projet AKA META non reconstruit.

deepeel lie les mêmes modules (`m0_sdcard.c` ajouté), affiche désormais l'écran du Pokitto, et sert au
programme invité l'entrée IAP de la carte (il n'y écrit ni flash ni carte). `ctest -R 'm0plus|_(meta|pokitto)$'` :
**6/6**, après correction de la liste de sources du banc META.

| Instructions hôte par instruction invitée | Référence | Sources précédentes, même banc | Maintenant |
|---|---:|---:|---:|
| META, AOT | 12,44 | | 12,44 |
| Pokitto, AOT | 19,02 | 19,24 | 19,42 |
| Pokitto, interprété | | 261,9 | 252,3 |

Le banc Pokitto a d'abord donné 23,04 : l'hôte hachait l'image de 77 Ko à chaque trame (13 trames pour ce
programme à 12 MHz). Il ne hache plus que les images changées. Reste +0,2 instruction (1 %) en AOT face aux
sources précédentes compilées sur le même projet.
