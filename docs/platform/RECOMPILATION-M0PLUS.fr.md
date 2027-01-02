# Recompilation Cortex-M0+ — contexte permanent META et Pokitto

## Décision et reprise au 28 décembre 2026

**Sortir gm0 entièrement du parcours META et Pokitto.** Aucun usage comme oracle, bibliothèque,
source à recopier, repli, lanceur ou dépendance de test. Le seul interpréteur de référence sera
`m0_cpu.c` sur la même machine que le code traduit. Cette décision concerne les firmwares
ARMv6-M en entrée de `m0recomp --system meta|pokitto --target pc`. La cible de sortie
`--target meta` d'autres consoles est un sujet distinct.

**État au 28 décembre, après la décision du propriétaire.** Les cartes communes META (`samd21.c`) et
Pokitto (`lpc11u68.c`) ont écran, son, carte SD, mémoire non volatile et DMA, sur la fenêtre PC commune, sans
les sources gm0 ([détail](#cartes-meta-et-pokitto-complétées-28-décembre-2026)). La visionneuse gm0 et les
usages externes restent : voir ce qui manque encore.

**Prochaine action (2 janvier 2027) : étape 5**, suite. Le mode portage META existe et finit le TAS de Celeste
(voir « Mode portage » en fin de page). Le son est comparé et sa dérive corrigée. Le coût des attentes est réduit (ci-dessous).
Le portage existe aussi pour Pokitto (ci-dessous),
non essayé sur un jeu réel. L’AKA est hors cible : le portage vise le PC. Les étapes 1 à 4 sont faites, avec les
réserves notées à chacune. Cette page tient lieu de plan ; actualiser à chaque reprise la prochaine action, les
révisions, commandes, résultats et écarts par carte.

Suivre le [modèle fidèle](../RECOMPILATION-MODELE-SATURN.fr.md), conservé derrière une option,
puis le [portage natif](../RECOMPILATION-PORTAGE.fr.md), cible finale. Respecter la
[norme de couverture](../COUVERTURE.fr.md). Voir aussi les [commandes d'exploration](m0plus/COUVERTURE.fr.md),
[l'historique des mesures](m0plus/RECOMPILATION.fr.md) et
[l'audit des périphériques](../audits/m0plus.fr.md) à revalider avant correction.

## Inventaire des usages de gm0 (28 décembre 2026)

Relevé sur m0boy `4f35dd1e`. « gm0 » désigne deux choses distinctes :

- la **copie intégrée** `m0boy/targets/m0plus/gm0/` (`gm0.c`, `aka.c`, en-têtes ESP8266, licence MIT) ;
- le **dépôt externe** [r043v/gm0](https://github.com/r043v/gm0), utilisé comme exécutable ou comme sources d'un lecteur.

deepeel ne dépend d'aucun des deux (aucune occurrence hors documentation).

| Usage | gm0 | Fichiers m0boy | Remplaçant vérifié ? | Sort |
|---|---|---|---|---|
| Projet PC `--system pokitto` : `m0_firmware_pc` (écran, son, carte SD, EEPROM), `run.py`, banc `m0_board_test`, `gm0_native.inc` | intégré | `recompiler/src/system/m0plus/generator.cpp` | **Partiel.** Le programme recompilé `m0_native_pc` passe par la carte commune ; il n'a ni écran, ni son, ni SD, ni EEPROM. | gm0 **gardé** comme visionneuse séparée, émise seulement si ses sources sont là. |
| Test `gm0_scs` (SysTick, GCLK, PCLKSR de `gm0.c`) | intégré | `tests/test_gm0_scs.c` | Non : il teste gm0 lui-même, encore utilisé ci-dessus. | Gardé. |
| `m0_aka.cpp` + `gm0_embedded.h` (META émulé sur AKA) | intégré | `targets/m0plus/platform/` | `m0_aka_native.cpp` + `samd21.c` (ce que `--target aka` génère). Matériel non vérifié ici. | Référencé nulle part ; **suppression à décider** par le propriétaire. |
| `play.sh` : parties jouées des jeux recompilés (META, Pokitto, **ESPboy**), boutons enregistrés (`m0input`), rejeu, instantanés F2/F4, reprise, carte persistante | externe | `tools/profile/play.sh` | Non. La carte META commune n'a pas de SD, la carte Pokitto ni SD ni écran, et l'ESPboy (Xtensa) n'est pas un Cortex-M0+. | Gardé. |
| Profils de cycles par fonction (`EMU_PROF`, `.cyc`), compteurs en RAM (`--dump-ram`) pour le plan de stockage GG/SMS | externe | `tools/profile/m0profile.py`, `m0romsim.cpp`, `play.sh` | Non. | Gardé. |
| `compile.sh` : `PLAY=1` (`SG_PLAYER`), `firmware.sym` pour les cycles, rejeu des sessions dans le harnais | externe | `compile.sh`, `targets/consoles/*/…_size.py.in` | Non (le rejeu des sessions, lui, n'appelle pas gm0). | Gardé. |
| Lecteur SG-1000 distribuable (frontal gm0, branche `z80`) | externe | `tools/sg1000/package.py` | Non (hors M0+). | Gardé. |
| Essais facultatifs des firmwares AKA et ESPboy (`AKA_GM0`, `ESPBOY_GM0`) | externe | `tests/test_{aka,sega_aka,espboy}_target.py`, `test_sega_espboy.py` | Non. | Gardé. |
| Conversion des sessions gm0 en entrées de harnais (`profile_gm0_sessions`) | aucun binaire | `tests/test_profile_sessions.py` | Sans objet. | Gardé. |
| Mesures et autotests lus dans gm0 (Vectrex, GG/SMS, PICO-8, compilateurs) | externe | notes de `docs/` | Non ; ce sont des estimations. | Gardé. |

**Décisions à demander au propriétaire** : (1) le périmètre « sortir gm0 » reste-t-il limité aux firmwares
d'entrée `--system meta|pokitto`, les parties jouées et les profils de cycles des firmwares produits gardant
le gm0 externe ? (2) la visionneuse Pokitto et la copie intégrée ne partent qu'après l'écran, le son et la SD
de la carte commune (étape 3) : d'accord ? (3) supprimer `m0_aka.cpp` et `gm0_embedded.h`, déjà sans usage ?

## Audit du code (avant l'étape 1)

Sources relues dans memscan `77ca3aee` et m0boy `a801a6f2`. Les chemins m0boy ci-dessous
sont relatifs à `../m0boy`. Les adresses décrivent les modèles logiciels.

| Point | Gamebuino META | Pokitto |
|---|---|---|
| Flash et RAM principale | `0x4000`, `0x20000000` | `0`, `0x10000000` |
| Machine deepeel | SAMD21 partagé avec m0boy | LPC11U68 local dans `src/mach/m0plus_machine.c`, banques SRAM1 et USB distinctes |
| Exécution PC testée | `m0_headless`, budget `samd21_room` | `m0_native_pc`, budget `m0_machine_room`, CPU/SRAM/NVIC sans la carte complète |
| Projet PC généré | autonome, `samd21.c` et `m0_pc.c` | deuxième chemin pour les périphériques, encore dépendant de gm0 |
| Visibilité dans deepeel | `wram`, `cpu_regs`, rendu RGB565 converti | mêmes deux domaines, banques annexes absentes des domaines, `m0_render` renvoie 0 |

- Le CMake de deepeel lie `targets/m0plus/runtime/{m0_cpu,m0_machine,samd21}.c`.
  `src/mach/m0plus_isa.c` décrit le flot Thumb et `src/profiles/m0plus.c` les registres.
  Une entrée de profil ne démontre pas le comportement du périphérique. Par exemple,
  `pk_tick` ne traite que MR0 et déclenche les bits 16 et 17. Vérifier les vecteurs,
  le préscalage et les modes de comparaison avant de faire de ce modèle une référence de carte.
- `recompiler/src/system/m0plus/generator.cpp` émet des chaînes C par page avec budget
  d'évènements et repli interprété. La couverture v1 désigne les têtes en offsets fichier
  (`dp_rom_index`, puis ajout unique de la base flash). `M0_COVERAGE` recueille les têtes
  manquantes. Une tête déjà traduite peut encore être interprétée à une échéance.
  Zéro manque ne prouve donc ni zéro repli ni un portage par fonctions.
- Pour Pokitto, le générateur copie encore `gm0.c` et ses dépendances, produit
  `gm0_native.inc` et crée `m0_firmware_pc` et `m0_board_test` sur cet autre moteur.
  `tests/test_m0plus_e2e.py` vérifie déjà l'absence de `gm0.c` pour META seulement.
  Le banc CPU Pokitto ne valide donc ni l'écran, ni le son, ni la SD du firmware.

## Journal de vérification du 28 décembre

Sur le build existant, sans reconstruction préalable des outils, depuis memscan :

```sh
ctest --test-dir build -R 'm0plus|_(meta|pokitto)$' --output-on-failure
```

**5/5 réussis** en 26,83 s. `vectrex_m0plus_explore`, les deux `cov_loop_*` et les deux
`bench_*`. Pour chaque carte, 2 lignes initiales, 29 têtes manquantes recompilées,
aucun manque résiduel et empreintes identiques entre les deux constructions.
`tests/cov_loop.py` utilise 3 trames META et 40 pas Pokitto. Les deux configurations
désactivent la vérification des jetons de provenance (`no_tokens`).

| Instructions hôte par instruction invitée | AOT par pages | Interpréteur |
|---|---:|---:|
| META | 12,33 | 218,78 |
| Pokitto | 18,67 | 200,67 |

Boucle synthétique Thumb de neuf instructions avec accès RAM, delta de 900 000 instructions
invitées. Observations CPU uniquement. Aucun firmware réel, essai matériel ou rejeu audiovisuel
dans cet audit. Les tests propres à m0boy n'ont pas été relancés.

## Décision du propriétaire (28 décembre 2026) : les cœurs de gm0 entrent dans m0boy

Les cœurs META, Pokitto et ESPboy de gm0 **s'intègrent dans m0boy**. Cela remplace la décision de départ
(« sortir gm0 entièrement », « aucune reprise de source ») et les points (1) et (2) de l'inventaire : rien ne
reste confié au gm0 externe, et son code, écrit par le propriétaire, peut être repris.

Portée, à partir de l'inventaire ci-dessous :

- **META et Pokitto** : écran, son, carte SD, EEPROM/IAP et DMA rejoignent les cartes communes
  (`samd21.c`, `lpc11u68.c`) sur `M0Machine`, sans second cœur ARM ;
- **ESPboy** : cœur Xtensa LX106 et HLE de la ROM et du SDK ESP8266, nouvelle machine de m0boy ;
- **outils** : parties jouées, enregistrées et rejouées, instantanés, profils de cycles par fonction,
  compteurs en RAM, passent sur la fenêtre et les modules communs ;
- la copie `targets/m0plus/gm0/` et la dépendance au dépôt externe disparaissent quand chaque usage a son
  remplaçant vérifié.

La copie intégrée et le dépôt externe ont divergé (dernier commit externe le 28 octobre ; `aka.c` plus long à
l'extérieur) : comparer les deux avant de reprendre quoi que ce soit.

## Copie intégrée et dépôt externe : quelle version fait foi (28 décembre 2026)

Relevé sur `r043v/gm0` (branches `aka` = `dd475c0`, `main` = `152ebe5`, `z80` = `7f68895`) et m0boy
`3933103d`. La copie intégrée part de la révision externe **`4b4e145`** (27 octobre) : `esp8266*.h` et
`aka.h` y sont identiques, `aka.c` à huit lignes près. Depuis, les deux côtés ont évolué seuls.

| Partie | Fait foi | Écart |
|---|---|---|
| `gm0.c`, META et Pokitto | copie intégrée | elle seule a l'exécution native, SysTick `CSR`/`RVR`, `PCLKSR`, GCLK6, `EMU_MMIO`, `GM0_EMBEDDED`. À l'extérieur, seuls en plus : le repli sans `execv` de F4 sous Windows et la section AKA |
| `gm0.c`, AKA (affichage, journal) | externe `aka` | `aka_panel_bgr`, `EMU_AKA_DEBUG` absents de la copie |
| `aka.c`, `aka.h` | externe `aka` | environ 450 lignes absentes de la copie (MADCTL et échange d'octets, arguments des routines ROM, services libc et libgcc, lignes larges asynchrones). La correction « fenêtre des routines ROM » existe des deux côtés, celle de l'extérieur est plus générale |
| `esp8266.h`, `esp8266_xt.h`, `esp8266_rom_syms.h` | les deux | identiques |
| Outils (sessions, instantanés, `EMU_PROF`, carte depuis un répertoire) | les deux (même code) | les essais `tests/` et la cible web `wasm/` ne sont qu'à l'extérieur |
| SG-1000 (branche `z80`) | externe | hors M0+ |

**Provenance et licences.**

| Partie | Origine | Avis à faire suivre |
|---|---|---|
| Cœur et SAMD21 de `gm0.c` | port C d'un fork TypeScript de `gamebuino-emulator` (A. O'Neill, 2017) | MIT, avis dans `gm0/LICENSE` |
| LPC11U68 de `gm0.c` | port C de `PokittoEmu` (F. Manga, 2017) | MIT, avis dans `gm0/LICENSE` |
| Le reste de la copie (FAT, fenêtre, outils, ESPboy, AKA) | r043v et ses agents | relicencié MIT pour m0boy le 27 octobre |
| Dépôt externe | r043v | CC BY-NC-SA 4.0 ; la relicence ne s'y applique pas |

**Repris de plus récent que la copie intégrée, pour META et Pokitto : rien.** GO_IDLE de la carte SD
semble commun avec le commit externe `4ad804d` (28 octobre), mais il était déjà dans m0boy à `832c8550`
(27 octobre, 14 h 04). Les modules communs de l'étape 3 sont écrits d'après la documentation constructeur et
les pilotes m0boy des deux consoles.

**Accord du propriétaire (28 décembre 2026).** À la question « Es-tu d'accord pour que le code repris de ton
dépôt gm0 soit publié sous licence MIT dans m0boy ? », il a répondu « oui ». L'accord est consigné dans
`m0boy/targets/m0plus/gm0/LICENSE` avec son périmètre : ce que m0boy reprend effectivement (à cette date, la
seule copie intégrée). Toute reprise ultérieure du dépôt externe, par exemple `aka.c` pour l'AKA à l'étape 7
(commits `5fd8a25`, `a540e50`, `4ad804d`, `152ebe5`, `dd475c0`), y est ajoutée avec le fichier et le commit.
Les avis MIT de `gamebuino-emulator` et de `PokittoEmu` suivent le code qu'ils couvrent ; la licence du dépôt
gm0 ne change pas.

## Cartes META et Pokitto complétées (28 décembre 2026)

m0boy `e2eb94d1` et `dfe0073b`. Écrit d'après la fiche SAM D21 (DS40001882), UM10732, la norme SD (mode SPI) et les pilotes
`targets/consoles/{meta,pokitto}` de m0boy. Aucun code repris du dépôt gm0 externe.

| Périphérique | META (`samd21.c`) | Pokitto (`lpc11u68.c`) | Test |
|---|---|---|---|
| Écran | ST7735 sur SERCOM4 (déjà là) | ST7775 sur le port 2, 220x176 | `samd21_board`, `lpc11u68_devices` |
| Son | DAC | échelle R2R sur GPIO ; journal et rééchantillonnage communs (`m0_dac.h`) | les mêmes |
| Carte SD | SERCOM4, scrutée et par DMA | SSP0, sélection P0_7 | `m0_sdcard` et les mêmes |
| Mémoire non volatile | NVMCTRL (rangées et pages) | appels IAP : flash et EEPROM de 4 Kio | les mêmes |
| DMA | DMAC (complété) | contrôleur à 16 canaux, déclenchement logiciel ou CT32B MAT0 | les mêmes |

- **RAM des puces.** 32 Kio sur META (40 auparavant, repris de gm0), 32 + 2 + 2 sur Pokitto. Le commentaire
  de `gm0.c` affirme que des jeux à bibliothèque récente reçoivent leurs secteurs SD (SdFat) vers
  `0x20008860`. **Non reproduit** : sept micrologiciels réels locaux (Cats and Coins, Celeste, Lapinou, deux
  SML, Tetris, Solar Striker) n'ont fait aucun accès au-delà de 32 Kio en 600 à 900 trames avec une carte ;
  Cats and Coins monte la carte, lit 9 blocs et en écrit 15. La cause du symptôme de gm0 reste inconnue.
- **Flash réécrite.** Le code traduit ne relit pas la flash : une page que le micrologiciel a effacée ou
  programmée est marquée et rendue à l'interpréteur.
- **Deux blocages trouvés sur des micrologiciels réels**, que les fixtures ne voyaient pas : attente du verrou
  de la PLL USB, puis de la fin d'étalonnage et d'une conversion de l'ADC. Pandemic et `file_gb` affichent
  désormais (jeu, puis écran de volume de PokittoLib).
- **Simplifications.** Transferts DMA et opérations IAP sans durée ; aucune entrée analogique (toute
  conversion rend la mi-échelle) ; l'écran n'est pas relu ; ni I2C (volume), ni USB, ni USART, ni chien de
  garde. Les pixels et le son sont des observations du modèle, pas des mesures de console.
- **Projet Pokitto.** `m0_native_pc` (sans fenêtre : `--frames`, `--ppm`, `--wav`) et `m0_firmware_pc`
  (fenêtre commune). La visionneuse gm0 est conservée sous le nom `m0_gm0_viewer`.

- **Contrôles.** Dix CTest m0boy M0+ et les six de deepeel passent ; un test par périphérique. Coût AOT :
  META 12,44 (inchangé), Pokitto 19,42 (+1 % face aux sources précédentes).

**Ce que la visionneuse gm0 fait encore seule** : carte créée à partir d'un dossier, services du chargeur
Pokitto (`.pop`), volume par I2C. Sur la fenêtre commune, les instantanés (F5) et l'enregistrement des boutons
existent ; le rejeu en couverture et les profils de cycles par fonction restent à porter. `gm0/`,
`m0_aka.cpp` et `gm0_embedded.h` ne sont pas supprimés (non tranché).

## Machines suivantes : ESPboy, puis AKA en plateforme source (découpage, non commencé)

L'AKA est déjà une plateforme **cible** (ESP32-S3, `targets/consoles/aka`, `m0_aka_native.cpp`). Elle
devient aussi une **source** : l'image d'un micrologiciel ESP32-S3 en entrée.

### Ce qui est mutualisé

| Module | Contenu | Origine |
|---|---|---|
| `targets/xtensa/runtime/xt_cpu.{h,c}` | un seul cœur, configuré à la compilation : LX106 (call0, sans fenêtres ni FPU), LX7 (fenêtres de registres, FPU, boucles) ; bus par rappels, comme `M0Machine` | `gm0/esp8266_xt.h`, déjà partagé avec `aka.c` (`XT_WINDOWED`, `XT_EXTERNAL_MEMORY`) |
| Désassemblage et flot Xtensa dans deepeel | une ISA (`src/mach/xtensa_isa.c`), deux machines, les registres nommés par plateforme | à écrire |
| Fenêtre, manettes, états, enregistrement et rejeu | `pc_frontend.c` | existant |
| Parties jouées et rejouées | une ligne « trame masque » commune (`--input`), relue par tous les hôtes et par la couverture | format de `m0_firmware_pc` à étendre |
| Profils de cycles par fonction, compteurs en RAM | `.cyc` produit par le cœur, lu par `tools/profile/m0profile.py` | à porter de `EMU_PROF` et `--dump-ram` |
| Carte SD, sauvegardes, son | `m0_sdcard.c`, `m0_host_files.h`, `m0_dac.h`, sortis de `m0plus` vers `targets/common` au second usage | existant |

Le temps : les coûts en cycles de `esp8266_xt.h` sont des estimations (ceux d'un émulateur de référence
mesurés sur console pour l'ESP8266 ; rien de mesuré pour le cache d'instructions ni pour le LX7). Ils restent
étiquetés ainsi.

### ESPboy (Xtensa LX106)

1. **E1 — cœur.** Sortir le cœur de `gm0` dans `targets/xtensa/runtime`, reprendre `tests/esp` (programmes C
   compilés pour lx106, comparés à l'hôte ; sautés sans le toolchain) et ajouter des fixtures assemblées à
   la main qui passent sans toolchain. Liste dans la notice de licence chaque fichier et commit repris.
2. **E2 — machine et HLE.** ST7735, MCP23017, MCP4725, FRC1, GPIO, SPI1 ; ROM et SDK **au niveau des
   fonctions**, par noms et adresses seulement (`esp8266_rom_syms.h`, généré depuis le script d'édition de
   liens) : aucun octet de ROM Espressif. Un test par périphérique d'après la documentation.
3. **E3 — deepeel et couverture** : ISA, plateforme, desync (domaines complets dès le départ).
4. **E4 — AOT par pages**, égale à l'interpréteur aux échéances, puis **E5 — port par fonctions**.
5. **E6 — outils** : sessions, instantanés, cycles ; alors seulement `gm0` peut quitter le parcours ESPboy.

### AKA source (ESP32-S3, Xtensa LX7)

1. **A1 — cœur LX7** sur le module commun, avec `tests/aka` (débordements de fenêtres, FPU). La copie
   intégrée d'`aka.c` a environ 450 lignes de moins que le dépôt externe, qui fait foi : la reprise se fait
   depuis celui-ci, fichiers et commits ajoutés à la notice de licence.
2. **A2 — chargement et services** : image ESP32-S3, PSRAM, services IDF et Arduino par noms, carte SD,
   écran 320x240, I2S. Les lectures à zéro et écritures ignorées du mode dégradé d'`aka.c` sont comptées et
   signalées, jamais silencieuses.
3. **A3 — double cœur.** `aka.c` n'exécute qu'un cœur et ne modélise pas les tâches FreeRTOS (seulement
   `xTaskGetTickCount`). Le modèle : deux états CPU sur un bus, entrelacés à échéances déterministes, avec
   les verrous (`S32C1I`), les interruptions inter-cœurs et les tâches, files et sémaphores par noms. C'est
   l'étape la plus incertaine ; la borner par les micrologiciels que l'on veut réellement porter.
4. **A4 à A6** — deepeel et desync, AOT, port par fonctions, comme E3 à E5. La cible AKA existante sert au
   retour sur console d'un programme porté depuis une autre source ; reporter un micrologiciel AKA sur AKA
   n'a d'intérêt que comme témoin.

Ordre conseillé : E1, A1 (le cœur commun se prouve sur les deux variantes), E2 à E4, A2, A3, puis E5, E6 et
A4 à A6.

## Manques relevés à la relecture (28 décembre 2026)

Lecture de code sur m0boy `a801a6f2`, sans essai.

| Manque | Constat | À faire, et à quelle étape |
|---|---|---|
| **gm0 sert aussi ailleurs** | `compile.sh` s'en sert pour `play.sh` (parties jouées et enregistrées, META, Pokitto, **ESPboy**) et pour les profils de cycles des firmwares de m0boy ; `gm0/aka.c` porte le chemin AKA. Le retirer « du parcours META et Pokitto » ne dit pas ce que deviennent ces usages. | Avant l'étape 1 : inventaire des usages. Ceux qui restent le gardent explicitement ; les autres passent sur la machine commune **avant** la suppression (enregistrement des boutons, rejeu en couverture, cycles par fonction). Aucun outil ne disparaît sans remplaçant ou accord du propriétaire. |
| Licence et dépôt | `gm0/LICENSE` : composants de r043v, relicenciés MIT pour m0boy. | Reprendre son code dans la machine commune serait permis, mais la décision du plan l'exclut : écrire depuis la documentation. |
| Écarts de l'audit périphériques | [L'audit du 27/12](../audits/m0plus.fr.md) donne des écarts à impact élevé, non contre-vérifiés, que le plan ne liste pas : polarité des boutons Pokitto, PLL jamais verrouillée (base de temps fausse), CT32B limité à MR0 avec de mauvais numéros d'IRQ (l'audio ne se déclenche jamais). | Étape 1 : revérifier chacun en unifiant la machine, avec un test par écart confirmé. Ne pas reproduire ces écarts dans le module commun. |
| Instructions hors ARMv6-M | `m0_cpu.c` exécute `CBZ`/`CBNZ`, absents d'ARMv6-M d'après le manuel cité par l'audit. | Étape 4 : faute comme le matériel, en interprété et en AOT, avec test ; vérifier les autres encodages indéfinis. |
| **Aucun natif en campagne** | Le profil Cortex-M0+ de deepeel ne pose pas `.scout`. | Étape **2bis** faite le 30 décembre (voir plus bas). |
| Parties enregistrées | Les films TAS n'existent pas pour ces consoles ; les sessions d'entrées en tiennent lieu et aucune étape ne les rejoue. | Étape 2 : une session de référence par carte, rejouée sans adaptation en interprété, AOT puis port. |
| Coût | L'étape 5 publie des temps hôte sans objectif. | Références : 12,33 (META) et 18,67 (Pokitto) instructions hôte par instruction invitée ; les relever à chaque étape, un recul se consigne. |
| Rendu | Les deux cartes dessinent au CPU : un tampon à afficher. | Étape 3 : l'envoyer au shader commun (RGB565, et palettes Pokitto), image identique au logiciel à l'échelle 1. |

**Suite donnée à l'étape 1** (détail au journal) : boutons, CT32B et IRQ, PLL, SSP, MPIN, ports et RAM
de 32 Kio du Pokitto corrigés par la carte commune et testés ; GCLK6 et `PCLKSR` de META étaient déjà
corrigés (`e217a24e`), désormais testés ; `CBZ`/`CBNZ` reste pour l'étape 4.

**Ordre conseillé :** inventaire de gm0, 1, 2, 2bis, 3, 4, 5.

## Étapes et critères de sortie

1. **Unifier la machine et retirer gm0.** Déplacer l'état LPC11U68, le bus, les banques,
   les entrées et les horloges dans `targets/m0plus/runtime` sur `M0Machine`. Garder dans
   deepeel les observateurs, domaines et adaptateurs de sauvegarde. Relier les deux CMake
   et le générateur au même module. Faire passer l'hôte Pokitto par ce bus en interprété
   et en AOT. Supprimer la copie des sources, l'émission parallèle, les anciennes recettes,
   lanceurs et mentions générées. Migrer les assertions de `test_m0plus_e2e.py` et les
   contrôles utiles de `gm0_scs` et `profile_gm0_sessions` vers la pile commune.
   Réutiliser la fenêtre PC commune de m0boy. Signaler explicitement les périphériques
   encore absents. **Sortie** — génération en répertoires vides sans les anciennes sources,
   contrôle des dépendances et des projets produits, lecture/écriture GPIO, timer et
   restauration des trois banques Pokitto testées. Rejouer les cinq tests et les CTest
   m0boy `m0plus_cpu_core`, `m0plus_random`, `m0plus_native_end_to_end` migrés.
2. **Rendre les comparaisons reproductibles.** Brancher les captures des deux hôtes sur
   `deepeel desync`. Fixer firmware, état initial, entrées, SD et points d'arrêt identiques.
   Ajouter aux domaines les drapeaux et masques CPU, exceptions, SysTick/NVIC, banques
   annexes et état des périphériques. **Sortie** — deux exécutions identiques puis une
   faute injectée sur fixture dont desync localise le premier écart pour chaque carte.
   Traquer toute divergence avec desync et y intégrer tout diagnostic manuel générique.
3. **Valider les cartes.** Tester d'abord les interruptions, WFI et réveils, puis les
   transferts écran, boutons, son et SD. META — SERCOM, DMAC, TC et DAC.
   Pokitto — CT32B, GPIO, SSP, affichage et audio. Vérifier les comportements contre
   documentation constructeur et traces indépendantes disponibles. Un même bus partagé
   peut masquer une erreur commune. **Sortie** — fixtures avec résultats attendus et
   captures comparables des pixels, échantillons, écritures SD et IRQ sur chaque carte.
4. **Fermer la couverture et qualifier l'AOT fidèle.** Tester branches, IRQ, appels
   indirects, instructions longues à cheval sur deux pages et code copié en RAM.
   Rattacher les copies verbatim aux offsets flash, vérifier les octets avant exécution
   traduite et invalider les blocs modifiés. Compter séparément inconnus, instructions
   non émises, code modifié et replis de budget. **Sortie** — boucle de réinjection stable,
   chaque repli expliqué, égalité interpréteur/AOT aux échéances, cycles compris.
5. **Porter par fonctions.** Commencer par une fonction feuille commune aux fixtures,
   puis appels directs, registres locaux et sorties indirectes contrôlées. Synchroniser
   aux attentes et retours de boucle, traiter les périphériques connus par appels directs.
   Conserver l'AOT fidèle sélectionnable. **Sortie** — comparer fidèle et port par desync
   aux mêmes évènements observables, sans imposer le même nombre de pas. Publier par
   carte les écarts, replis, temps hôte et part réellement portée sur firmware utilisateur.
   Garder les firmwares hors dépôt et générer les fixtures dans le répertoire de build.

## Étape 2, premier lot — 30 décembre 2026

Les domaines `desync` des cartes M0+ comprennent les drapeaux et masques CPU, SysTick/NVIC, les banques SRAM1 et USB, l’état des périphériques et la mémoire non volatile. `m0plus_machine` vérifie deux exécutions identiques sur la fixture Pokitto, puis qu’une faute injectée ne change que `usbsram`. La fixture META vérifie de même une faute dans `wram`. Sur la fixture META, le même test écrit des captures DSY4 puis les compare avec `deepeel desync` : deux exécutions identiques ne diffèrent pas, la faute injectée est localisée dans `wram`. La table des domaines est désormais partagée (`m0boy/targets/m0plus/runtime/m0_domains.h`).
L’hôte natif Pokitto écrit un flux DRP1 (`--capture FICHIER [--capture-every N]`), la référence est
`m0plus_dsy` sur la machine de deepeel, et le test `m0plus_desync` les compare avec `desync` à chaque
instruction puis toutes les 64 (firmware synthétique à interruptions CT32B0) : identiques.
L’hôte META écrit une image par trame (`--capture`) ; faute de référence par instruction, le test
compare son exécution traduite à son exécution interprétée sur 5 trames : identiques. L’étape 2 est close.

## Étape 3, premier lot — 30 décembre 2026

`m0plus_machine` réveille sur les deux cartes une boucle `WFI` par `SysTick` : le gestionnaire compte, rend la main et revient. Fixture synthétique, sans comparaison à une trace matérielle. `WFI` s’exécute comme un `NOP` (le temps passe instruction par instruction). Les timers des cartes réveillent la même boucle à travers le NVIC (CT32B0 sur Pokitto, TC4 sur META), et le bouton A de Pokitto se lit sur P1_9. L’écran Pokitto, piloté broche par broche, rend le pixel écrit. Le DMA Pokitto, déclenché par logiciel, copie quatre mots et lève son interruption une fois. Les huit boutons se lisent ensuite un par un sur les deux cartes (GPIO Pokitto ; manette SPI META), sur les runtimes directement. Sur META, une copie DMA mémoire à mémoire de quatre mots est exacte et une suite de commandes SPI au panneau rend un pixel rouge. Un canal cadencé par SERCOM4 rend le pixel suivant pendant la trame, la carte SD répond à une lecture de secteur et une écriture DAC ressort en échantillon.

## Étape 4, premier lot — 30 décembre 2026

`m0plus_desync` compare aussi une boucle Pokitto avec un `BL` à cheval sur deux pages de 1 Kio, un `BLX`
vers une fonction absente de la couverture et une fonction copiée en RAM puis appelée : identique à chaque
instruction et toutes les 7 (544 des 700 pas en natif). Avec la fixture à interruptions, branches, IRQ,
appels indirects et code en RAM sont couverts. L’hôte Pokitto
compte les replis par cause (`fallback_ram`, `fallback_rewritten`, `fallback_unknown`, `fallback_budget`) ;
le test exige RAM et inconnu non nuls.

**Copies en RAM traduites (30 décembre).** La couverture porte une ligne `#ram adresse offset` par instruction
exécutée en RAM dont les octets viennent d’une copie verbatim de la flash. En campagne, les explorateurs
les déposent dans `<sortie>/<rom>.ram.lines` et la couverture publiée les reprend. Sur Pokitto, `m0recomp`
traduit ces instructions à leur adresse RAM ; chacune compare ses octets avant de s’exécuter, ce qui couvre la
réécriture sans invalidation. La fixture de `m0plus_desync` exige une instruction traduite et une autre
refusée (octets différents) ; une exploration réelle d’une fonction copiée donne 200 pas natifs sur 200.
META est traité de la même façon depuis le même jour (fixture `meta_ram_copy` de `m0plus_native_end_to_end`, et `deepeel meta explore` sur la même fixture produit les lignes `#ram`). La flash réécrite est exercée aussi (cas `rewrite` de `m0plus_desync` : écriture IAP d’une fonction entre deux appels, deux retours à l’interpréteur, état identique) ; `desync` a montré que la référence `m0plus_dsy` répondait « occupé » à l’IAP, sa flash est désormais inscriptible.

`CBZ`/`CBNZ` (ARMv7-M) fautent désormais comme tout encodage réservé d’ARMv6-M, en interprété et en traduit (test `m0plus_cpu_core`).

## Étape 2bis — 30 décembre 2026

Les deux profils deepeel posent `.scout = DP_SCOUT_EARLY`. Les hôtes M0+ générés (`m0_pc.c`, `m0_native_host.c`,
`host/m0_scout.h`) reprennent les instantanés de la campagne, les jouent en natif avec des boutons au hasard
(jamais HOME) et renvoient les lignes de couverture du code interprété et les états qui en ont trouvé. Au passage :
`scout-build` reçoit la console (un firmware `.bin` n'est pas reconnaissable seul), `m0_load` ne garde plus le
pointeur de code d'un autre processus, et le relevé ignore les adresses hors flash (du code en RAM non traduit
n'est donc pas signalé par le scout).

Essai à la main sur une fixture par carte : construction, relevé, instantané renvoyé puis repris. Pas encore
mesuré sur une vraie campagne ; aucun test automatique du scout.

## Étape 3, second lot — 30 décembre 2026

`m0plus_machine` écrit un secteur SD (CMD24) puis le relit sur les deux cartes (SSP0 Pokitto, SERCOM4 META), et le
DAC Pokitto (P1_28..31, P2_20..23) ressort en échantillon. Les deux hôtes présentent leur tampon par la fenêtre
commune (`pc_frontend`, RGB565), qui porte déjà les filtres et le rendu Vulkan ; l'identité d'image à l'échelle 1
entre logiciel et shader n'est pas vérifiée à part pour ces cartes. Restent de l'étape : traces matérielles
indépendantes (aucune disponible) ; les fixtures partagent le même bus, une erreur commune peut y passer.

## Registres en variables locales — 31 décembre 2026

Les pages natives gardent les registres et les drapeaux en variables locales, écrits dans la machine à chaque
sortie (m0boy `b5bf7568`, mode exact inchangé). Instructions hôte par instruction d'origine, banc
`bench_platforms.py` : META 12,44 → 11,67, Pokitto 18,67 → 15,76. Tests M0+ : 13/13 dans m0boy, 7/7 dans deepeel.

Étape 5, mesure préalable : retirer le comptage de cycles et les tests d'échéance des pages (essai non exact,
borne haute) n'ôte que 18 à 21 % des instructions, et un test d'évènement resterait nécessaire. Restent les
appels directs entre pages (ils repassent par le répartiteur) et la traduction par fonctions. Ce n'est pas une
limite technique : ce n'est pas fait.

Essai du 31 décembre, retiré : une fonction native par 4 Kio de code au lieu de 1 Kio, pour que plus de sauts
restent dans la fonction. Les fixtures du banc tiennent dans une page et ne peuvent rien montrer (Pokitto 15,76
inchangé). **2 janvier 2027 : cette étape n'est pas bloquée.** Des firmwares META réels sont sur la machine : ceux que le
portage PICO-8 construit avec PlatformIO (`firmware.elf` et `firmware.bin`, dont Celeste). Le compilateur
`arm-none-eabi` est celui de PlatformIO (`~/.platformio/packages/`), absent du `PATH`.

### Banc réel : Celeste PICO-8 sur META (2 janvier 2027)

`firmware.bin` construit par le portage PICO-8, recompilé avec sa couverture (12 029 entrées). Le code traduit
divergeait de `--interp` à partir de la trame 73. `M0BOY_SYNC_LOG=F M0BOY_SYNC_FRAMES=70-73` sur les deux
exécutions puis `deepeel desync syncpoints` : au `pop {…, pc}` d'un retour d'interruption (`0x5EBE`), la chaîne
traduite continuait et prenait l'IRQ suivante environ 1 650 cycles trop tard. Corrigé dans l'émetteur META.
Après correction, 600 trames identiques (`run_hash=a6200844`), 28,05 G instructions hôte contre 91,9 G
interprétées. Le saut des attentes représente 30,7 M cycles. La prochaine mesure de l'étape 5 se fait sur ce banc.


Performance sur ce banc, 600 trames (10 s de jeu), `perf stat -r 3`, Release sans LTO, machine chargée,
290 459 391 instructions M0 exécutées par `--interp` :

| Mode | Instructions hôte | Par instruction M0 | Durée | Vitesse |
|---|---:|---:|---:|---:|
| `--interp` | 78,32 G | 270 | 6,10 s | 1,6 × le temps réel |
| fidèle (traduit) | 11,10 G | 38 | 1,44 s | 7 × le temps réel |
| portage | 2,56 G | — | 0,32 s | 31 × le temps réel |

La ligne « fidèle » saute les attentes (30,7 M cycles sur 482 M). Avant la correction du 2 janvier (copie de toute
la machine à chaque lecture d'ICSR) : 91,9 G et 28,1 G.

### Mode portage (2 janvier 2027, m0boy `8b39d502`)

Projet META sur PC, cible à part (`m0_port_pc`, `m0_port_headless` ; m0boy `6a04b7ab`) : une fonction C par fonction du firmware, registres en locales, appels C
directs, aucun comptage de cycles ; le temps avance aux accès matériels et aux attentes reconnues. Le code non
couvert passe par l'interpréteur.

```
m0recomp firmware.bin --system meta --target pc --coverage F.cov -o P   # F.cov : m0_headless --interp --profile F
cmake -S P -B B -DM0BOY_LTO=OFF && cmake --build B -j2 --target m0_headless m0_port_headless m0_port_pc
B/m0_port_headless --frames N      # portage ; B/m0_headless : fidèle, ou --interp
```

Preuve : cartouche de test `celeste_tas.p8` (film intégré, hors dépôt), 16 000 trames (267 s), couverture relevée
sur les mêmes 16 000 trames. Fidèle : empreintes identiques à `--interp` (`run_hash=1ba232c7`). Portage : même fin de
partie, sommet en 00:01:34 avec 0 mort (`run_hash=0f7b26ea`, différent par construction : particules et animations
décalées). Machine chargée, durées indicatives :

| Mode | Instructions hôte (16 000 trames) | Durée | Vitesse |
|---|---:|---:|---:|
| fidèle | 266,3 G | 37,6 s | 7 × |
| portage | 76,4 G | 10,6 s | 25 × |

Partie jouée au clavier scripté, 1 800 trames, couverture complète : `--interp` 236,0 G (33,6 s), fidèle 31,0 G
(6,4 s), portage 7,9 G (1,6 s).

Profil du portage sur le TAS : `fnv` (empreintes du banc) 11 %, `m0_micros` (attente de trame) 11 %, lectures
machine lentes ensuite ; aucun interpréteur.

Les chiffres ci-dessus datent d'avant le correctif d'horloge : le firmware passe le processeur à 70 MHz et la carte
émulée comptait 48 MHz. Le jeu tournait donc à 20,7 images/s au lieu de 30, dans les trois modes. Depuis m0boy
`cbe64086`, trame, SPI, TC4/TC5 et son suivent l'horloge réglée (301 images de jeu en 600 trames). Le même TAS sur 16 000
trames (18,75 G cycles) : `--interp` 237,0 s, fidèle 56,5 s (mêmes empreintes, `run_hash=8534fb0d`), portage 14,2 s.

Les deux traductions sont deux cibles : chaque exécutable n'en contient qu'une (`.exe` Windows en portage,
dépouillé : 5,7 Mo contre 9,6 Mo avec les deux).

Son (m0boy `ec261e35`) : la relecture du DAC restait en avance d'environ 116 échantillons (pas réglé à 70 MHz,
première trame courue à 48 MHz), donc chaque trame finissait sur un niveau tenu. Sur 2 400 trames du TAS, la part
figée passe de 22 % à 0,1 % ; les écritures du DAC, elles, étaient continues. La file audio PC reçoit aussi une
marge de silence au départ et après un tarissement. Non comparé à la console à l'oreille.

Comparaison au fidèle (m0boy `f7d76b98`) : `--capture` de `m0_headless` porte maintenant un domaine `audio`,
lu par `deepeel desync audible faithful.dsy port.dsy --layout u8`. Sur 4 000 trames du TAS, le son du portage
glissait de 16 trames alors que l'image restait calée : le temps avançant par sauts, 5 929 interruptions TC4 sur
1 458 267 (0,41 %) se confondaient avec la suivante et le séquenceur ralentissait d'autant. En mode portage une
échéance non servie reste due et se représente à l'acquittement (`keep_ticks`, testé par `test_samd21_board`).
Le décalage est ensuite constant (3 à 4 trames d'avance, la phase de démarrage). `audible` reste hors tolérance
sur ses fenêtres de 4 trames (spectre 0,67 au pire à décalage 3), le portage ne comptant pas les cycles.

Attentes d'horloge : une lecture de SysTick/ICSR vaut 1 024 cycles au lieu de 512 (`M0_PORT_CLOCK`). Sur 4 000
trames du TAS, 19,59 → 18,07 G instructions hôte (−8 %, empreintes du banc comprises) avec le même écart sonore ;
2 048 donnait 17,19 G (−12 %) mais plus de gigue sur le son, écarté. Dans le profil, `fnv` (le banc) reste à 24 %,
puis l'échéancier de la carte (`sync`) à 7 %.

Pokitto : le projet `--system pokitto` a les mêmes cibles `m0_port_headless` et `m0_port_pc` (`m0_port.c`, choix de
carte `M0_PORT_LPC`) ; les échéances CT32 restent dues comme celles des TC. Vérifié par `test_m0plus_random` :
4 firmwares synthétiques qui se terminent, couverture complète et amincie, même `state_hash` (RAM et registres)
que `--interp`. Premier essai sur un vrai firmware Pokitto ci-dessous.

Écarts : un appel direct vers une page de flash réécrite repasse par l'interpréteur (exercé depuis le 2 janvier par
`test_m0plus_e2e.py`, firmware synthétique, fidèle et portage égaux à `--interp`) ; pas de portage pour AKA ni le mode générique de deepeel ; `ctest` M0+/META relancés le 2 janvier :
`meta_pc_target`, en échec à la
compilation d'un projet SG-1000 (`SG_MSX` testé avec `defined`), est corrigé ; les dix passent.

### Premier firmware Pokitto réel (2 janvier 2027)

Un jeu Game Boy recompilé par l'ancien outil en firmware Pokitto (214 Ko, hors dépôt). Sans couverture, rien n'est
traduit ; couverture relevée par `deepeel pokitto explore FW --cov F.cov --time-limit 120 --jobs 4`. 600 trames, PC :

| Mode | Durée | Empreintes |
|---|---:|---|
| `--interp` | 9,43 s | référence |
| fidèle | 3,36 s | identiques (état, image, son) |
| portage | 1,14 s | différentes par construction |

Défaut trouvé et corrigé : la table d'entrées en RAM du portage ne couvrait que `0x20000000` (META) ; le code en RAM
du Pokitto (`0x10000000`, 330 instructions) était traduit mais inatteignable, et le portage allait à la vitesse du
fidèle (3,34 s). Le compteur `fallback_budget` du portage comptait aussi les adresses jamais couvertes.

Écarts : le portage avance plus vite que le fidèle à trame égale (« PRESS START » déjà affiché à la trame 600) ; le
firmware n'est pas calé sur le temps réel. Sur 1 200 trames, 11 M instructions restent interprétées faute de
couverture. Son et jouabilité non essayés.

**Son comparé** (2 janvier 2027, même firmware et mêmes binaires, 2 400 trames, sans entrée, `--wav`, PCM 8 bits à
22 050 Hz) : les niveaux par tranche de 4 s du portage suivent le fidèle à moins de 0,4 près ; les enveloppes par trame
corrèlent à 0,983 avec deux trames d'avance pour le portage. Le son n'a pas été écouté ; jouabilité non essayée.

**Couverture jouée** (2 janvier 2027) : `m0_native_pc --profile F.cov` (interpréteur, comme le banc META) écrit les
instructions de flash exécutées ; `m0recomp … --coverage exploration.cov --coverage F.cov` les réunit. Sur 2 400
trames : instructions inconnues du portage 32 M → 0, durée 4,86 s → 3,45 s ; le fidèle reste identique à `--interp`.
La visionneuse `gm0` du projet généré ne compilait plus (`loop_spin` non défini) : corrigé.
