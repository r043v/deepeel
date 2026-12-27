# Conventions communes à toutes les plateformes

Relevé du 27 décembre 2026, fait par lecture du code de `memscan` et de `m0boy`, puis vérifié sur
fixtures synthétiques pour la PC Engine et la SNES (boucle couverture, recompilation, exécution, manques
relus, aucun manque restant). Le tableau de coût précise ses propres essais. Une case « à vérifier » est à établir avant de la corriger.

## Les conventions

### Échange entre deepeel et la recompilation

1. deepeel exporte sa couverture dans un seul format : `# deepeel <plateforme> coverage v1`.
2. `m0recomp` la lit directement avec le lecteur commun `m0boy/deepeel_cov.h` : ni convertisseur, ni format parallèle.
3. Le programme recompilé écrit ce qu'il a dû interpréter dans ce même format, relisible par `m0recomp` et deepeel.
4. Le code exécuté en RAM est rattaché à ses octets d'origine.

### Recompilation

Elle suit [le modèle fidèle](RECOMPILATION-MODELE-SATURN.fr.md), puis [le portage natif](RECOMPILATION-PORTAGE.fr.md) :

1. traduction par régions, registres en variables C, drapeaux calculés seulement s'ils sont lus ;
2. temps compté jusqu'au prochain évènement, boucles d'attente sautées ;
3. interpréteur conservé derrière une option comme oracle, mêmes empreintes d'images et d'état ;
4. un seul traducteur par processeur, partagé entre les plateformes ;
5. coût mesuré en instructions hôte par instruction invitée, consigné.

## État : la couverture deepeel

| Plateforme | Comment `m0recomp` la reçoit | À faire |
|---|---|---|
| Game Boy, GBC | lecteur commun, têtes `kStart` seules ; marques statiques de deepeel compilées telles quelles | retour des manques à vérifier sur fixture |
| Neo Geo, Neo Geo Pocket | lecteur commun, têtes `kStart` seules ; Z80 son par le traducteur Z80 commun | retour des manques à vérifier |
| Master System, Game Gear, SG-1000, MSX | lecteur commun, têtes `kStart` seules ; fermeture deepeel (dont Sega) exportée en v1 | retour des manques à vérifier sur fixtures |
| Vectrex | format commun v1 écrit par `deepeel vectrex explore`, relu directement par `m0recomp` ; têtes `kStart` seules, aucune expansion de branches ni de vecteurs dans m0recomp | retours de sous-programme, liens entre régions ; voir [couverture](platform/vectrex/COUVERTURE.fr.md) |
| Cortex-M0+ (META, Pokitto) | format commun v1 écrit par `deepeel meta explore` et `deepeel pokitto explore`, relu directement par `m0recomp` ; têtes `kStart` seules, plus de balayage de vecteurs, de pointeurs ni de tables | code en RAM, périphériques non modélisés ; voir [couverture](platform/m0plus/COUVERTURE.fr.md) |
| DOS | format commun v1 écrit par `deepeel dos explore-hle`, clôture statique comprise (drapeaux 4 et 20) ; relu directement par `m0recomp` ; têtes `kStart` seules, aucun repli statique borné | MZ/COM réels, x87 et ports complets |
| NES | lue directement, têtes `kStart` seules ; profil propre encore accepté pour les anciens relevés ; manques en v1 | marques statiques |
| PC Engine | lue directement (jetons `@adresse` et `~MPR`, boucle complète sur fixture), têtes `kStart` seules ; traducteur 6502/HuC6280 commun | retours de sous-programme, liens entre régions |
| Mega Drive | lue directement, têtes `kStart` seules ; plus de vecteurs d'exception ni de marche 68000 dans m0recomp | instructions Z80 en RAM, encore dans le profil propre |
| SNES | lue directement (jetons `@adresse` et `~contexte`, boucle complète sur fixture), têtes `kStart` seules ; 65C816 séparé du 6502 (justification ci-dessous) | retours de sous-programme, liens entre régions |
| Saturn | couverture commune v1 des sessions (`coverage.sh2`) et de `deepeel saturn static` (`static.sh2` : code de chaque fichier du disque, pilotes son 68000, programmes du DSP d’effets), lues telles quelles | portage natif et validation sur profils |
| GBA, GP32 | cartes de code deepeel et émetteur ARMv4T commun ; aucune découverte de code dans `m0recomp` | portage natif ARM |
| WonderSwan | lecteur commun, têtes `kStart` seules ; plus de départ reset ni d'expansion de flot dans `m0recomp` ; portage `--ws-port` : registres constants natifs, DMA et appels C directs | retour des manques au format commun ; étape 5 sans objet (un seul V30MZ) |

La couverture v1 donne la position dans la ROM, pas l’adresse vue par le processeur. Elle se déduit sur les
cartouches à fenêtres fixes (NES NROM et UxROM). Sur les machines Sega et MSX, dont le mapper est libre, deepeel
ajoute depuis la 0.615.0, en fin de ligne, des jetons `@<adresse CPU hexadécimale>`.

Jetons facultatifs d’une ligne de couverture, après les champs existants, répétables, ignorés des anciens
lecteurs : `@<adresse>` (adresse vue par le processeur) et `~<contexte>` (banque, MPR, drapeaux). La PC Engine
et la SNES les écrivent : `~` porte les huit octets MPR (16 chiffres hexadécimaux) sur PC Engine et
K/DBR/D/M-X-E (10 chiffres) sur SNES. Les manques des programmes recompilés et le fichier `<nom>.ctx.cov`
écrit par deepeel via `M0_COVERAGE` sortent aussi en v1, avec ces jetons. Le build ne repasse plus la carte
PNG en `--coverage-map` : les jetons `@` de la couverture nomment déjà les fenêtres CPU.

Toutes les lectures prennent les marques seulement statiques (drapeaux 4 et 20), comme la compilation Game Boy ;
une donnée prouvée n’est jamais compilée.

Extensions de la v1 pour ce que la position dans la ROM ne dit pas, en fin de ligne et ignorées des anciens
lecteurs : `@adresse` (vue par le processeur) et `~contexte` (banque, MPR ou drapeaux), en hexadécimal.

## État : la recompilation

| Plateforme | État | Manque principal |
|---|---|---|
| Saturn | régions, portage natif commencé | portage |
| Game Boy, NES, PC Engine, SNES | régions | retours de sous-programme, liens entre régions |
| Vectrex | régions 6809, couverture v1, observateurs et registre VIA dans deepeel | retours de sous-programme, liens entre régions |
| Master System, Game Gear, SG-1000, MSX | traducteur Z80 commun | liens avec les autres Z80 |
| Mega Drive | 68000 par régions, Z80 son par le traducteur commun | portage |
| Neo Geo | 68000 par régions, Z80 à part | traducteur Z80 commun |
| Neo Geo Pocket | une fonction par instruction, Z80 interprété | vraie traduction TLCS-900 |
| WonderSwan | régions V30MZ, portage commencé (`--ws-port`), 20,3 instructions hôte par pas invité sur la fixture (259 avant ; mesure de son auteur) | portage |
| Cortex-M0+ (META, Pokitto) | chaînes Thumb-1 par pages (META), entrées C (Pokitto), couverture v1, observateurs et registres des cartes | code en RAM, interruptions et périphériques non modélisés, portage natif |
| DOS | régions x86 plates, repli interpréteur, attentes sautées, couverture v1 par deepeel (LE) | MZ/COM réels, x87 et ports complets, relogements MZ |
| GBA, GP32 | confiées à un autre agent | |

## État : coût mesuré sur fixtures synthétiques

Instructions hôte par instruction invitée, hors boucle d'attente. Relevés par `perf stat -e
instructions:u` : observations d'outil sur cette machine, pas mesures matérielles ; aucun jeu
n'est utilisé dans les fixtures ci-dessous. Les chiffres repris d'un relevé antérieur gardent
leur fixture et leur méthode d'origine.

| Plateforme | Code traduit | Interpréteur du même projet | Méthode et fixture |
|---|---:|---:|---|
| Game Boy, GBC | 9,1 | 84 | audit du 26 décembre 2026, fixture synthétique 600 trames (SM83), boucle d'attente retranchée ; GBC : même traducteur SM83 |
| SG-1000 | 8,6 | 70 | même audit, fixture synthétique 600 trames (Z80), boucle d'attente retranchée |
| Master System | 11 | 69 | même audit, fixture synthétique 600 trames (Z80) |
| Game Gear | 11 | 69 | traducteur Z80 commun ; chiffre du même banc SMS (pas de fixture GG isolée) |
| MSX | 11 | 69 | traducteur Z80 commun ; chiffre du même banc SMS (pas de fixture MSX isolée) |
| NES (6502) | 8,53 | 61,11 | `tests/6502_bench.py nes`, boucle de calcul synthétique sans attente, banc CPU sans vidéo, hash d'état identique |
| PC Engine (HuC6280) | 21,31 | 53,94 | `tests/6502_bench.py pce`, même banc synthétique sans attente, traducteur 6502/HuC6280 commun, hash d'état identique |
| Mega Drive (68000) | 23 | 273 | audit du 26 décembre 2026, fixture synthétique 600 trames, boucle d'attente retranchée, son compris |
| SNES (65C816) | environ 89 | environ 1000 | même audit, fixture synthétique 600 trames, boucle d'attente retranchée (SPC700/DSP et accès bus compris) |
| Vectrex (6809) | 11,1 | 145,1 | 600 trames ; boucle de 11 instructions / 47 cycles (RAM, appel, retour), 4,21 M instructions invitées comptées par les cycles ; coût de la boucle d'attente IFR retranché |
| Neo Geo (Z80 son) | 119,6 | 197,7 | fixture synthétique `docs/NEOGEO.fr.md` (73 487 instructions invitées, 5 trames), coût fixe retranché ; le 68000 partage l'émetteur Mega Drive (23 / 273) |
| Neo Geo Pocket (TLCS-900) | 25,7 | 269,8 | `tests/ngp_stress.py`, boucle synthétique sans attente, coût fixe `HALT` retranché, hash identique |
| WonderSwan (V30MZ) | 41 | 301 | boucle de calcul synthétique sans attente, coût fixe retiré (`docs/platform/ws/RECOMPILATION.fr.md`) ; le chiffre 20,3 précédent incluait l'attente sautée et ne mesure pas la traduction |
| DOS (x86 plat) | 86,3 | 354,0 | hôte généré ; LE de 6 000 050 pas invités (boucle de calcul sans attente), couverture produite par `deepeel dos explore-hle` |
| Cortex-M0+ META | 6,6 (7,5 brut) | 210,7 | 30 trames ; boucle de 9 instructions / 12 cycles, 18,08 M instructions invitées comptées par les cycles ; attente d'événement retranchée |
| Cortex-M0+ Pokitto | 87,4 | 103,6 | harnais `m0_board_test` de gm0 ; même boucle, 30 trames, 18,08 M instructions invitées ; sans attente |
| Saturn (SH-2) | 55 | non isolé | observation HLE sur Burning Rangers, tours d'attente exclus du dénominateur (`docs/platform/saturn/AUDIT-RECOMPILATION.fr.md`) ; 16,7 par instruction 68000 sonore dans le code généré |
| GP32 (ARMv4T) | 35,29 | non isolé | parcours AOT, 850 VBlank et état identiques au témoin (`docs/platform/gp32/ARMv4T.fr.md`, observation hors fixture synthétique) |
| GBA (ARMv4T) | 60,29 | 87,60 (témoin) | parcours AOT 300 trames, état, images et son identiques (`docs/platform/gp32/ARMv4T.fr.md`, observation hors fixture synthétique) |

## L’analyse statique par plateforme

Règle : toute l’analyse statique vit dans `deepeel`, `m0recomp` n’en fait aucune. Deux mécanismes communs :
la **fermeture** du noyau (`core_closure.c`) suit les branches, appels et tables de sauts depuis les transferts
*exécutés* ; les **vecteurs semés** lancent une exploration forcée depuis les vecteurs matériels, même jamais pris.
Relevé de lecture du code (27 décembre 2026) ; « essai » dit ce qui a été vérifié ce jour-là.

| Plateforme (processeur) | Fermeture | Vecteurs semés | Au-delà | Ce qui manque |
|---|---|---|---|---|
| Saturn (SH-2) | oui | non | `saturn static` : tous les fichiers du disque (essai : disque synthétique et NiGHTS) | code hors des fichiers ; SCU DSP |
| Saturn (68000 son, DSP d’effets) | — | vecteurs 1-63 du pilote | `saturn static` (essai : disque synthétique et NiGHTS) | code chargé hors d’un fichier pilote |
| Game Boy, GBC (SM83) | oui | reset, interruptions | — | — |
| NES (6502) | oui | reset, NMI, IRQ | — | — |
| PC Engine HuCard (HuC6280) | oui | reset, interruptions | — | — |
| PC Engine CD | **non** (coupée) | reset, interruptions | — | fermeture et analyse des fichiers du disque |
| SNES (65C816) | oui | **non** | — | vecteurs natifs et émulation |
| Mega Drive (68000) | oui | vecteurs 2-63 | — | analyse du Z80 son chargé en RAM |
| Neo Geo (68000 ; Z80 son) | oui | 68000 seul | — | vecteurs du Z80 son (RST, IM1, NMI) |
| Neo Geo Pocket (TLCS-900 ; Z80) | oui | TLCS-900 | — | Z80 son |
| Master System, Game Gear, SG-1000, MSX (Z80) | oui, plus la fermeture Sega | `--seed-vectors` seulement | entrées `--entry` | vecteurs non semés par défaut |
| WonderSwan (V30MZ) | oui | oui | — | — |
| GBA (ARM7TDMI) | oui | oui | — | export des marques statiques dans la carte de code non vérifié |
| GP32 (ARM920T) | oui | oui | — | idem GBA |
| Vectrex (6809) | oui | reset seul | — | vecteurs IRQ, FIRQ, SWI, NMI ; en-tête de cartouche |
| Cortex-M0+ (META, Pokitto) | oui | table des vecteurs 1-47 (0.618.0, essai sur fixture) | — | tables `mov pc` et balayage des pointeurs impairs vers un `push {…, lr}` |
| DOS (x86) | oui (LE, HLE) | point d’entrée LE | — | MZ/COM réels (fermeture coupée) |
| PICO-8 (Lua) | sans objet | sans objet | tout le Lua est compilé | — |

Retiré de `m0recomp` le 27 décembre (`77c80d19`, `ee577d27`, `462ecb86`) et sans équivalent complet dans
`deepeel` à ce jour : les tables de sauts et le balayage de pointeurs du Cortex-M0+, les vecteurs 6809 autres que
reset. La marche Z80 partait aussi de vecteurs que `deepeel` ne sème pas d’office (colonne de droite).

## Audit du 27 décembre 2026 : analyse statique, traducteurs et parité

### Point (6) — aucune analyse statique dans `m0recomp`

La découverte de code vit dans `deepeel`. Le noyau exporte désormais le drapeau 32 (`kStart`)
pour les têtes de la fermeture statique, des preuves statiques et du désassemblage spéculatif
(`DpCoreResult.starts`, `core_closure.c`) ; la fermeture Sega le fait aussi. `m0recomp` ne lit
que ces têtes :

- `deepeel_cov.h` : `each_cov_head` ne retient que les lignes `kStart` dès qu'un fichier en
  porte (les anciens relevés sans aucun `kStart` restent lus ligne à ligne comme autrefois) ;
- Game Boy : `load_coverage` ne décode plus chaque octet d'une marque statique ;
- Z80 : suppression de la marche depuis `roots()`/`seeds()`, du filtre de padding et des
  entrées devinées dans `translate.cpp` ;
- 68000 : `select()` décode seulement les graines du profil ; plus de marche par branche, plus
  de retour ni de vecteurs d'exception ajoutés par le générateur Mega Drive, plus de graines
  de vecteurs dans `saturn_sound.h` ;
- Vectrex : `select()` ne suit plus les branches, ne balaye plus les vecteurs BIOS ni
  l'en-tête de cartouche ;
- DOS : suppression de `walk()` et du repli statique borné ; seules les lignes `kStart` sont
  émises ;
- WonderSwan : suppression de la marche depuis le pied de page reset et des octets exécutés
  non-têtes ;
- Cortex-M0+ : suppression du balayage des vecteurs, des mots impairs pointant vers un
  prologue, des tables de saut et de la marche récursive ;
- Mega Drive hors PC : suppression de la marche depuis le vecteur reset et des vecteurs
  d'exception ; le profil compact interprète les têtes non prises en charge ;
- SNES : le runtime ne signale plus comme manques les instructions déjà couvertes qu'il
  interprète aux frontières d'évènements (`snes_cpu.c`) ;
- Neo Geo : `read_starts` exige `kStart` sur les profils modernes ;
- Saturn : `m0recomp` n’explore pas le disque ; l’analyse statique, d’abord supprimée par erreur, vit dans
  `deepeel saturn static` (0.618.0, voir plus bas) ; `dp_saturn_write_sh2()` écrit la
  couverture commune v1 (`@PC`, seize octets dans deux jetons `~`) que `saturn_code.h` et
  `saturn_port.h` relisent directement ;
- GBA, GP32 : seules les cartes de code `# deepeel <gba|gp32> code v1` sont lues par
  l'émetteur ARMv4T commun ; aucune découverte de code dans `m0recomp` ;
- `--coverage-map` est retiré (erreur explicite) ; la carte PNG n'est plus une source de
  têtes.

Tests : `tests/test_m0plus_e2e.py` fournit toutes les têtes `kStart` ; `tests/test_dos_e2e.py`
exige zéro instruction traduite sans profil et le même `run_hash` ; `tests/test_ws_e2e.py`
enregistre la couverture depuis l'interpréteur puis compare les empreintes du natif et de
l'interpréteur ; `tests/cov_loop.py` explore chaque fixture synthétique (`gb`, `neogeo`, `ngp`,
`sms`, `gg`, `sg1000`, `msx`, `nes`, `md`, `ws`, `pce`, `snes`), recompile les manques
interprétés puis exige qu'il n'en reste aucun ; `tests/test_dos_e2e.py`, `test_m0plus_e2e.py`,
`test_ws_e2e.py`, `test_vectrex_e2e.py`, `test_saturn_*` et `cov_loop.py` sont verts.

### Point (4) — un seul traducteur par processeur

| Processeur | Traducteur unique | Plateformes |
|---|---|---|
| SM83 | `recompiler/src/codegen/meta_emitter.cpp` | Game Boy, GBC |
| Z80 | `recompiler/src/cpu/z80/translate.cpp` (+ `ram_code.cpp`) | SG-1000, Master System, Game Gear, MSX, Z80 son Neo Geo, Z80 son NGP |
| 6502 / HuC6280 | `recompiler/src/cpu/m6502/translator.cpp` | NES, PC Engine |
| 6809 | `recompiler/src/system/vectrex/emitter.cpp` | Vectrex |
| 68000 | `recompiler/src/cpu/m68k/emitter.cpp` | Mega Drive, Neo Geo, 68000 sonore Saturn |
| 65C816 | `recompiler/src/system/snes/emitter.cpp` | SNES |
| TLCS-900H | `recompiler/src/system/ngp/emitter.cpp` | Neo Geo Pocket |
| V30MZ | `recompiler/src/system/wonderswan/emitter.cpp` (décodeur x86 commun) | WonderSwan |
| x86 32 bits plat | `recompiler/src/system/dos/emitter.cpp` (décodeur x86 commun) | DOS |
| SH-2 | `recompiler/src/saturn_code.h` (fidèle) et `saturn_port.h` (portage), même décodeur `sh2.c` | Saturn (deux cœurs) |
| ARMv4T | `recompiler/src/cpu/armv4t/emitter.h` + `regions.h` | GBA, GP32 |
| Cortex-M0+ | `recompiler/src/system/m0plus/generator.cpp` | META, Pokitto |
| Lua (PICO-8) | `recompiler/src/system/pico8/p8c.c` | PICO-8 |

Justifications écrites : le 65C816 reste hors du traducteur 6502/HuC6280 commun (largeur
d'accumulateur/index, modes 24 bits, changement de banque et échéance par accès : voir
`docs/SNES.fr.md`) ; la Saturn garde deux sorties (modèle fidèle et portage) sur le même
décodeur SH-2, ce sont les deux modèles exigés et non deux traducteurs concurrents ; V30MZ et
x86 32 bits partagent le décodeur `cpu/x86/decoder.cpp` mais sont deux processeurs distincts
(modes 16 bits réels et 32 bits plats) avec un émetteur chacun. PICO-8 est hors du périmètre
`deepeel`/`m0recomp` de ce tableau : sa cartouche est du Lua compilé en C par `p8c`, sans
couverture de ROM ni second interpréteur du même projet.

### Point (3) — tests d'empreintes code traduit / interpréteur

| Plateforme | Test d'empreintes |
|---|---|
| Game Boy, GBC | `tests/test_meta_target_e2e.py`, `test_meta_cgb_e2e.py`, `test_meta_rtc_e2e.py`, `test_meta_stat_e2e.py` : `run_hash` (et WRAM) précis et rapide = `--interp` |
| SG-1000, Master System, Game Gear | `tests/test_sg1000_e2e.py`, `test_gg_e2e.py`, `test_korean150_e2e.py` : `run_hash` et image/son = `--interp` |
| MSX | `tests/test_msx_e2e.py` : `run_hash`, image et son = `--interp` |
| NES | `tests/test_nes_e2e.py` : `run_hash` (NROM et UROM) = `--interp` ; `tests/6502_bench.py nes` : hash d'état |
| PC Engine | `tests/test_pce_e2e.py` : `run_hash` = `--interp` ; `tests/6502_bench.py pce` : hash d'état |
| Vectrex | `tests/test_vectrex_e2e.py` : ligne d'empreinte (hash d'état, image, son) = `--interp` |
| Mega Drive | `tests/test_megadrive_e2e.py` : `run_hash`, `image_hash`, `audio_hash` ; `tests/test_md_z80.py` : trois empreintes |
| SNES | `tests/test_snes_e2e.py` (état et image) et `tests/test_snes_recomp.py` (état complet, 256 opcodes × 8 contextes) |
| Neo Geo | `tests/m68k_forms_ng` (`m68k_forms_test.c` avec `FORMS_NEOGEO`) : état, RAM, cycles et accès comparés à l'interpréteur ; Z80 son : hash d'état `eb9cbce5da11caff` sur fixture synthétique (`docs/NEOGEO.fr.md`) |
| Neo Geo Pocket | `tests/test_ngp_e2e.py` : `run_hash` natif = oracle = `ngp_host` |
| WonderSwan | `tests/test_ws_e2e.py` : `run_hash` et `state_hash` natifs = interpréteur, + image et RAM |
| DOS | `tests/test_dos_e2e.py` : `run_hash`, `state_hash`, image et RAM = interpréteur |
| Cortex-M0+ META | `tests/test_m0plus_e2e.py` : `run_hash` natif = `--interp` ; `m0_board_test` compare l'état final et l'écran |
| Cortex-M0+ Pokitto | `tests/test_m0plus_e2e.py` (harnais `m0_board_test`) : état final et écran identiques |
| Saturn | `tests/saturn_code_test.c` : état complet SH-2 (mémoire, registres, temps) = interpréteur sur fixture ; `tests/saturn_sound_test.c` : état 68000 = interpréteur |
| GBA | `tests/test_gba_native.py` : ligne d'état et `run_hash` natif = interprété |
| GP32 | `tests/test_gp32_native.py` : `state=` natif = interpréteur, pixels identiques ; `gp32_aot_exits.c` |

La boucle complète `tests/cov_loop.py` vérifie en plus, pour les douze plateformes listées
ci-dessus, que la couverture deepeel produit un projet natif, que le premier hôte signale ses
instructions interprétées en v1 (`@` et `~`), que leur recompilation au tour suivant ne
laisse aucun manque et que le second hôte garde le même `run_hash`.

## Ordre

1. Lecture directe de la couverture partout : peu coûteux, et toute la suite en profite.
2. Retour des manques dans le même format.
3. Recompilation des plateformes en retard : Neo Geo Pocket, DOS, Z80 de la Neo Geo.
4. Portage natif.

## Restes Saturn sortis de l'objectif en cours

Workers de couverture sous 10 images par seconde (environ 7,5 à 8,5 sur WipEout), textures sur GPU, chargement de
packs, anticrénelage, et les points 10 à 12 de [PLAN-VDP-MODERNE](platform/saturn/PLAN-VDP-MODERNE.fr.md).
