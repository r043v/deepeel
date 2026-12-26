# Recompilateurs hors SH-2 : audit et plan (26 décembre 2026)

Suite de [l'audit Saturn](platform/saturn/AUDIT-RECOMPILATION.fr.md). Métrique prioritaire : **instructions hôte par
instruction invitée**. Modèles visés : [machine fidèle](RECOMPILATION-MODELE-SATURN.fr.md) puis
[vrai portage](RECOMPILATION-PORTAGE.fr.md). Code lu : m0boy `018d3be` et `375496f`, deepeel `465077c`.
Tous les gains sont des estimations ; aucune mesure sur matériel.

Constats par plateforme : [GB/GBC](platform/gbc/RECOMPILATION.fr.md), [Z80 Sega](platform/sega8/RECOMPILATION.fr.md),
[NES](platform/nes/RECOMPILATION.fr.md), [PC Engine](platform/pce/RECOMPILATION.fr.md), [SNES](platform/snes/RECOMPILATION.fr.md),
[Mega Drive](platform/md/RECOMPILATION.fr.md), [NGP](platform/ngp/RECOMPILATION.fr.md), [Neo Geo](platform/neogeo/RECOMPILATION.fr.md),
[Vectrex](platform/vectrex/RECOMPILATION.fr.md), [ARM GP32 et GBA](platform/gp32/RECOMPILATION.fr.md).

## Méthode et limites

- m0boy `375496f` (avec les améliorations 68000 du jour), construit en Release avec le compilateur choisi par le projet ;
  cibles `pc` (`meta` pour la Game Boy), hôtes sans fenêtre ; `perf stat -e instructions:u`, 600 trames.
- Programmes synthétiques assemblés pour l'occasion : boucle de 10 à 14 instructions (lecture, ALU, écriture en RAM,
  appel et retour, branchement), écran éteint, sans interruption ni accès aux périphériques.
- Coût par instruction invitée = (total − total du même hôte sur une boucle d'attente) / instructions invitées. Le nombre
  d'instructions invitées vient du compteur de l'hôte (GB, Mega Drive) ou des cycles affichés divisés par le coût de la
  boucle (calculé à la main : précision de l'ordre de 5 %, 15 % pour la SNES).
- Ces chiffres mesurent le **chemin CPU le plus favorable**. Un jeu, avec ses accès aux registres, coûtera davantage.
  La part de la vidéo et du son n'est pas représentative. Aucun matériel n'a été mesuré, aucune ROM commerciale utilisée.
- Profil de couverture : 60 trames en `--interp` puis régénération (GB, NES, PCE, SNES, Vectrex) ; SG, SMS et Mega Drive
  ont été traduits statiquement.
- Scripts hors dépôt : `br/ag8build/measure/` (`m.py`, `vec.py`, `ngp2.py`).

## Comparaison (instructions x86 par instruction invitée)

| Plateforme | Code traduit | Interpréteur du même projet | Total 600 trames, natif (M) | Principal coût restant observé |
|---|---:|---:|---:|---|
| SG-1000 (Z80) | 8,6 | 70 | 657 | vidéo |
| Game Boy (SM83) | 9,1 | 84 | 114 | conversion d'image de l'hôte (57 %) |
| NES (6502) | 9,1 | 69 | 795 | conversion de l'hôte et PPU ; **dérive du temps** (P1) |
| Master System (Z80) | 11 | 69 | 277 | VDP (81 %, remplissage pixel par pixel écran éteint) |
| Vectrex (6809) | 13 | 143 | 148 | |
| PC Engine (HuC6280) | 15 | 73 | 314 | aiguilleur au retour (P3) |
| Mega Drive (68000) | 23 | 273 | 669 | son (64 %), puis 68000 |
| SNES (65816) | environ 89 | environ 1000 | 4528 | SPC700/DSP (environ 60 %), accès mémoire du code traduit (P4) |
| NEOGEO Pocket (TLCS-900) | non isolé | non isolé | 2983 | `ngp_tick` et handlers d'interpréteur (P6) |
| Neo Geo | non mesuré | non mesuré | | aucune fixture ; même émetteur 68000 que la Mega Drive |

MSX et Game Gear partagent le traducteur Z80 de la SG-1000 et de la Master System (non mesurés). WonderSwan et DOS sont
interprétés.

## Tableau comparatif

« Locales » : registres invités en variables C dans une région. « Drapeaux » : calculés seulement s'ils sont lus.
« Temps » : où l'on teste l'échéance. « Liens » : passage d'une région à une autre sans l'aiguilleur.

| Traducteur | Unité | Locales | Drapeaux | Temps | Attentes | Mémoire rapide | Liens | Code en RAM |
|---|---|---|---|---|---|---|---|---|
| SM83 (`codegen/meta_emitter.cpp`) | région | non (`gbr` global) | oui | têtes de boucle | 3 formes | WRAM à adresse constante, sinon appel `gbl_rd` | appels C | variantes RAM |
| Z80 SG/GG/SMS/MSX (`system/sg1000`) | région | non (`machine.cpu`) | oui, point fixe global | têtes et `BSYNC` | `JR $`, drapeaux en RAM | intégrée | oui | interpréteur |
| Z80 Neo Geo (`z80_chain_emit.h`) | page de 256 o | ? | ? | `stop` | oui | ? | dans la page | exclu (ROM) |
| Z80 Mega Drive, NGP, replis | interpréteur `z80_fast.h` | — | — | par instruction | boucles | RAM directe | — | — |
| 6502 (`system/nes`) | région | oui | oui, tout vivant aux étiquettes | étiquettes et intervalle | `JMP` sur soi seul | intégrée | **non** | interpréteur |
| HuC6280 (`system/pce`) | région | oui | idem | idem | oui | tables de banques | **non** | interpréteur |
| 65816 (`system/snes`) | région | oui | oui | idem | oui | ? | **non** | interpréteur |
| 6809 (`system/vectrex`) | région | partielle (?) | oui | entrées et intervalle | oui | pages | **non** | interpréteur |
| TLCS-900 (`system/ngp`) | **une instruction** | non | non | chaque instruction | dans le runtime | non (handlers de l'interpréteur) | non | interpréteur |
| ARM GP32 (`gp32_aot.cpp`) | page 1 Kio, pas par instruction | suites ALU d'une ligne | suites ALU | chaque instruction | non | `memory_fast` | dans la région | repli précis |
| ARM GBA m0boy (`gba_aot.cpp`) | page, pas par instruction | non | non | chaque instruction | non (`HALT` seul) | partagée hors ligne | dans la région | garde par mot |
| ARM GBA memscan (`gba_native_emit.cpp`) | bloc droit (64 max) | oui | oui | par bloc | non | RAM intégrée, pas en ROM | non (noyau) | `memcmp` par bloc |
| 68000 (`cpu/m68k`) | région | ? | ? | chaque instruction | adresses constantes | ? | oui | garde par instruction |
| Cortex-M0+ (`system/m0plus`) | chaînes dans une page | ? | — | par chaîne | ? | ? | dans la page | ? |

Sans recompilateur : V30MZ (WonderSwan, copie du décodeur par opcode), x86 DOS (idem), SPC700 (par lots), DSP.
PICO-8 compile du Lua, hors sujet ici.

Aucun des traducteurs lus ne reconnaît les boucles de copie, de remplissage ou de somme.

## Constats communs

### P3. Retour à l'aiguilleur à chaque `RTS` (confirme D1, chiffré)

- Où : `goto dyn` dans les `RTS` émis (`recompiler/src/system/{nes,pce,snes,vectrex}/emitter.cpp`, et `RTS` 68000 :
  `goto dyn_sr` dans `md_full_code.c`), boucle `targets/pce/runtime/huc6280.c:787`.
- Mesuré (PCE) : `huc6280_run` + `pce_gen_lookup` = 27 % du total, soit environ 70 instructions hôte par retour, ou 5 des
  15 par instruction invitée. Les appels directs, eux, restent dans la région (`goto`).
- Faire : à l'`RTS`, comparer l'adresse dépilée aux sites de retour connus de la région et faire un `goto` ; sinon
  aiguilleur. Même passe pour les quatre émetteurs, puis pour le 68000.
- Gain estimé : PCE 15 → 10 à 11 sur ce banc ; moins ailleurs. Risque : faible (tester l'échéance et la banque avant le
  `goto`). Effort : M. Vérifier : empreintes contre `--interp`.

### P5. Son émulé à plein coût même quand il est muet

- Où : `targets/snes/runtime/snes_dsp.c:349` (`snes_dsp_clock`, un appel par horloge), `targets/megadrive/runtime/
  md_full_audio.c:104` (`audio_run`, échantillon par échantillon).
- Mesuré : programmes qui ne touchent jamais au son. SNES : DSP 35 à 38 % (environ 2,6 M par trame). Mega Drive : 64 %
  (environ 0,7 M par trame), alors que `md_ym2612.c:321` saute déjà les opérateurs muets.
- Faire : SNES, un traitement par échantillon (32 horloges d'un bloc) tant qu'aucun registre DSP ni l'écho n'est touché ;
  Mega Drive, émettre les silences par lots (YM mort et PSG à volume 15).
- Gain estimé : SNES 10 à 20 % du total ; Mega Drive fort en silence seulement, faible en jeu. Risque : moyen (écho,
  lectures `ENVX`/`OUTX`). Effort : M (SNES), P (Mega Drive). Vérifier : PCM identique.

### D1. 6502, HuC6280, 65816, 6809 : retour à l'aiguilleur à chaque sortie, même sur PC

- Où : en-têtes de `system/{nes,pce,snes,vectrex}/emitter.cpp` (contrainte « Thumb-1 GCC ne fait jamais d'appel
  terminal »), `targets/nes/runtime/6502.c:537` (boucle d'aiguillage), recherche par hachage `nes/emitter.cpp:818`,
  `pce/emitter.cpp:1256`, `snes/emitter.cpp:1549`.
- Coût : non mesuré. Chaque transfert entre régions fait : sauvegarde des registres, retour, tests IRQ, hachage (ou
  indice suggéré), appel indirect, `switch`, rechargement. Le PC paie une limite des petites cibles. Le commentaire de
  `nes_gen.h` annonce un appel terminal que l'en-tête de l'émetteur dit ne plus faire : à clarifier.
- Faire : sur hôte non Thumb-1, cible connue dans la même banque et le même contexte : `goto` (régions fusionnées) ou
  appel terminal (`musttail` avec clang, frère d'appel avec GCC) après le test d'échéance ; `JSR`/`RTS` en appel C avec
  vérification du retour comme en SM83 et Z80 ; table directe par PC à la place du hachage.
- Gain estimé : 15 à 35 % des instructions du code CPU ; faible sur le total des consoles 8 bits, où la vidéo domine.
- Risque : faible à moyen (profondeur de pile : reprendre la garde `ENTER` de `gbl_gen.h`). Effort : M, commun aux
  quatre.
- Vérifier : mode précis contre interpréteur, `run_hash`, taille et temps de compilation.

## GPU

Seule la Saturn a un rendu Vulkan (`targets/saturn/video`). Le GPU ne change pas le ratio du CPU invité ; il réduit le
total par trame, souvent bien plus gros sur les consoles à sprites.

| Cible | Intérêt | Proposition |
|---|---|---|
| GBA | fort (le gain vidéo logiciel déjà mesuré est de 14,69 instructions par pas) | suivre [le plan Vulkan GBA](platform/gp32/PLAN-GBA-VULKAN.fr.md) |
| SNES | moyen à fort (mode 7, fonds multiples, effets) | même socle que la GBA : état par ligne et blocs de VRAM versionnés |
| Neo Geo | moyen (sprites nombreux, `neogeo.c:1362` peint par 8 pixels) | quads instanciés ; vérifier les jeux qui changent l'état en cours de trame |
| Mega Drive | moyen | après le socle commun |
| GP32, DOS | faible (le jeu écrit un tampon linéaire) | conversion et mise à l'échelle seulement |
| GB, NES, SMS/GG, PCE, NGP, Vectrex, WonderSwan | faible | rester logiciel |

À factoriser avant le deuxième portage : périphérique Vulkan, présentation et file de trames de la Saturn, et la
capture « registres par ligne + blocs modifiés ».

## HLE

| Cible | État | Proposition |
|---|---|---|
| BIOS GBA, GP32, Neo Geo, Saturn | en place | rien de nouveau ici |
| mélangeur sonore du SDK GBA (MP2K) | aucune trace dans `targets/gba/runtime` | **hypothèse** : le reconnaître par ses octets et mixer en C. Il tourne en IWRAM et pèse dans beaucoup de jeux (non mesuré). Risque : tampon audio et cycles observables |
| pilotes sonores Z80 (Mega Drive, Neo Geo), SPC700 du SNES | émulés | **hypothèse**, seulement pour des pilotes communs à plusieurs jeux ; risque élevé sur la synchronisation |
| copie, remplissage, somme, décompression du jeu | non reconnus | idiomes dans la passe commune, avec bornes d'échéance et de recouvrement du code |

## Infrastructure commune à factoriser

| Brique | Dupliquée aujourd'hui dans | Contenu |
|---|---|---|
| analyse des drapeaux vivants | SM83, Z80, NES (`nes/emitter.cpp:403`), PCE (`:596`), 65816, 6809 (`:594`), ARM (deux fois) | point fixe global sur un graphe générique ; chaque ISA fournit lus et écrits |
| régions, entrées, aiguilleur | cinq fonctions `*_gen_lookup` et leurs boucles | découpage, table d'entrées (bancs et contextes), liens directs selon l'hôte |
| échéance | chaque runtime | « prochain évènement » unique ; rien n'est mis à jour avant |
| passe de boucles | meta (3 formes), sg1000, `m0_idle.h`, NGP (runtime), 68000 ; absente en ARM | attente, délai compté, copie, remplissage, somme |
| chemin mémoire | chaque runtime | table par page, accès intégré, lent `cold`, observateurs hors des jeux |
| garde du code en RAM | `CHECK` (GBA), `memcmp` (memscan, 68000), variantes (meta) | par région, invalidée à l'écriture |
| émetteur ARM | `gp32_aot.cpp`, `gba_aot.cpp`, `gba_native_emit.cpp` | un seul, paramétré par le bus |
| mesure | aucune commune | compteur d'instructions invitées dans chaque émetteur, script de répartition versionné |

Règle à garder : les choix faits pour Thumb-1 (globales, `-Os`, aiguilleur) doivent devenir des options de la cible et
ne plus s'imposer au PC.

## Plan par phases

| Phase | Contenu | Sortie attendue |
|---|---|---|
| 0 | mesure : instructions invitées comptées dans chaque émetteur, script unique, un jeu par plateforme, causes de rupture des blocs ARM | ratio et répartition par cœur ; les estimations ci-dessus sont recalées |
| 1 | gains rapides (ci-dessous) | binaires identiques en sortie, moins d'instructions |
| 2 | ARM : A2 (branchements, conditionnelles, déplacements), A3, puis A1 dans m0boy | GBA et GP32 nettement sous leur ratio actuel ; cible GBA 35 (estimation) |
| 3 | infrastructure : drapeaux, aiguilleur avec liens (D1), passe de boucles (A4) | 6502, HuC6280, 65816, 6809 et ARM sur le même socle |
| 4 | NGP par régions (N1), émetteur Z80 unique (Z2, Z1), suppression de F1 | un traducteur par ISA |
| 5 | GPU GBA puis SNES ; HLE MP2K après identification | total par trame |

Arrêter une piste qui donne moins de la moitié de son estimation basse, et le consigner ici.

## Gains rapides indépendants

1. G1 : `-O2` pour le code généré Game Boy sur PC.
2. F1 (première moitié) : cible par défaut `pc` dans `m0recomp`.
3. N1 (première moitié) : `ngp_tick` à échéance.
4. Z1 : diagnostics `DP_MD_*` hors des projets Mega Drive générés.
5. A2 en partie : conditionnelles ARM et déplacements par registre dans les blocs memscan.
6. A3 : `__builtin_*_overflow` dans `armv4t_alu.h` (à vérifier par `objdump`).
7. D1 en partie : table directe PC vers entrée sur PC à la place du hachage.
8. NES : reconnaître l'attente d'un drapeau en RAM et de `$2002`, comme les autres runtimes (gain non mesuré ;
   la lecture de `$2002` a des effets : ne sauter que jusqu'au prochain changement prouvé).

