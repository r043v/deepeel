# Recompilateurs hors SH-2 : audit et plan (26 décembre 2026)

Suite de [l'audit Saturn](platform/saturn/AUDIT-RECOMPILATION.fr.md), qui sert de modèle et n'est pas refait ici.
Métrique prioritaire : **instructions hôte par instruction invitée**.

## Portée, sources et limites

- Code lu : m0boy `018d3be` (`recompiler/src`, `targets`), memscan `desync-lib` `465077c` (`src/mach/gba_native*`,
  lu par `git show`). Rien n'a été construit ni exécuté : aucune mesure nouvelle.
- Les chiffres « mesurés » viennent de la documentation existante. Ce sont des observations des outils sur une machine
  hôte, pas des mesures de matériel.
- Tous les gains sont des **estimations** non vérifiées. Les constats viennent d'une lecture ciblée : une case « ? » du
  tableau n'a pas été vérifiée.
- Le 68000 n'est que résumé (un autre travail est en cours sur son générateur de code).
- Effort : P petit, M moyen, G grand.

### Ce qui est déjà mesuré

| Cœur | Instructions hôte par instruction invitée | Source |
|---|---:|---|
| ARM7TDMI, GBA (un jeu, 300 trames, AOT, périphériques et vidéo compris) | 60,29 | memscan `docs/platform/gp32/ARMv4T.fr.md`, vers la ligne 1620 |
| ARM920T, GP32 (un jeu, AOT, périphériques compris) | 35,29 | idem |
| ARM920T, programme synthétique de calcul pur (LTO et profil) | environ 7 | `targets/gp32/runtime/README.fr.md:227` |
| 68000 (code généré seul, Saturn) | 16,7 | audit Saturn, T10 |
| SM83, Z80, 6502, HuC6280, 65816, 6809, TLCS-900 | **non mesuré** | `docs/PERFORMANCES.fr.md` ne donne que des totaux par banc |

L'écart entre 7 et 35 à 60 montre que, comme sur Saturn, le coût est surtout autour du calcul invité.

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

## Trouvailles, par priorité

### A1. ARM : deux traducteurs « un pas par instruction » alors que le traducteur par blocs existe ailleurs

- Où : `recompiler/src/system/gba_aot.cpp:171` (`BEGIN` par instruction), `targets/gba/runtime/gba_aot_code.h:83` à `:97`
  (`gba_begin`, `gba_fetch_at`, `gba_advance`), `recompiler/src/system/gp32_aot_templates.inc:264` et `:274`
  (`FETCH`, `EXECUTE`) ; en face, memscan `src/mach/gba_native_emit.cpp:423` (`block_text`).
- Coût : 60,29 et 35,29 par instruction (mesurés, tout compris). Chaque instruction paie attention ou interruption,
  lecture du mot, temps de bus, écriture de r15, compteur et budget.
- Faire : porter le traducteur par blocs de memscan dans m0boy (`cpu/armv4t/`), l'utiliser pour la GBA, la GP32 et
  l'exploration de deepeel. Un contrôle « le bloc n'atteint pas l'échéance » à l'entrée, registres et drapeaux en
  locales, temps ajouté à la fin, pas précis en repli. La GP32 ajoute la ligne de cache et la MMU à la garde d'entrée.
- Gain estimé : GBA 60 vers 35 à 45, GP32 35 vers 22 à 28, avec A2.
- Risque : moyen à élevé (dates des IRQ et des DMA, prélecture GBA, fautes GP32). Effort : G.
- Vérifier : `tests/gba_native.py`, parités de registres deepeel, trace de 300 trames, 850 VBlank GP32, état et pixels
  identiques ; `perf stat -e instructions:u`.

### A2. ARM : le traducteur par blocs laisse de côté une grande partie du code

- Où, memscan `src/mach/gba_native_emit.cpp` :
  - `:542` : en ROM, un bloc s'arrête au premier accès mémoire et à toute instruction à cycles internes. Les blocs de
    cartouche, où vit l'essentiel du code, ne contiennent donc que de l'ALU ;
  - `:103` : en ARM, toute instruction conditionnelle arrête le bloc ;
  - `:90` : les accès Thumb à déplacement par registre ne sont pas pris ;
  - `decode` (`:44`) : ni branchements, ni `LDM`/`STM`/`PUSH`/`POP`.
- Coût : chaque rupture repasse par le noyau et `dp_enter` ; part dynamique **non mesurée**.
- Faire : d'abord compter les causes de rupture, pondérées par les exécutions. Puis, dans cet ordre probable :
  branchement direct en fin de bloc et enchaînement bloc à bloc ; conditionnelles ARM (le code `f.cond` existe déjà en
  aval) ; déplacement par registre ; accès en ROM avec l'état de prélecture calculé dans le bloc (cycles constants quand
  `WAITCNT` est inchangé, sinon repli) ; transferts multiples en RAM.
- Gain estimé : 10 à 20 instructions hôte par instruction sur la GBA, recouvre A1.
- Risque : moyen (prélecture et open bus). Effort : M par famille.
- Vérifier : comme A1, plus un test différentiel par famille (`tests/gba_native_check.c`).

### A3. ARM : drapeaux et CPSR coûteux dans le chemin courant

- Où : `targets/common/runtime/armv4t_alu.h:70` à `:100` (somme en 64 bits, NZCV reconstruit dans la position du CPSR),
  `:14` (`armv4t_pass` recalcule n, z, c, v), `targets/gp32/runtime/arm920t_aot.inc:40` (`gp32_alu` lit et réécrit le CPSR).
- Coût : estimé à 6 à 12 instructions x86 par instruction à drapeaux ; à confirmer par `objdump`.
- Faire : dans les blocs, garder N et Z comme dernier résultat, C et V séparés, et ne recomposer le CPSR qu'aux sorties
  (ce que fait déjà l'émetteur NES). Utiliser `__builtin_add_overflow` / `__builtin_sadd_overflow`. Tester la condition
  directement sur ces locales.
- Gain estimé : 2 à 5 instructions hôte par instruction. Risque : faible. Effort : M.
- Vérifier : `test_armv4t_alu.c`, `tests/test_arm_isa.c`, `objdump` d'un bloc témoin.

### A4. ARM : aucune boucle d'attente reconnue

- Où : `gba_aot.cpp`, `gp32_aot.cpp`, `gba_native_emit.cpp` (aucune détection ; la GBA ne saute que `HALT`, la GP32
  regroupe les horloges des périphériques sans sauter les lectures du programme).
- Coût : non mesuré ; dépend du jeu. Les runtimes 8 et 16 bits ont tous cette détection.
- Faire : la passe commune (voir « Infrastructure ») sur le bloc « lire une adresse, tester, reboucler » : avancer
  jusqu'à la prochaine échéance du bus. Puis les attentes à compteur.
- Gain estimé : nul à très fort selon le jeu, sur le total par trame et non sur le ratio.
- Risque : moyen (registres qui changent sans échéance, prélecture). Effort : M.
- Vérifier : sortie de boucle au même cycle, état identique sur rejeu.

### N1. NGP : une fonction C par instruction

- Où : `recompiler/src/system/ngp/emitter.cpp:479` (`r_N` par instruction) et `:526` (table de hachage),
  `targets/ngp/runtime/ngp_cpu.c:1615` (entrée par `ngp_step`), `targets/ngp/runtime/ngp.c:669` à `:694`
  (`ngp_tick` puis test de boucle après chaque instruction), `:313` (`ngp_tick` : ligne, timers, PSG, Z80, IRQ).
- Coût : non mesuré. Par instruction : recherche, appel indirect, handler de l'interpréteur, puis tout `ngp_tick`. Le
  traducteur n'économise que le décodage.
- Faire : d'abord `ngp_tick` à échéance (rien avant le prochain évènement de ligne, timer ou Z80), qui sert aussi à
  l'interpréteur. Puis des régions comme en NES, handlers spécialisés pour les opérations les plus exécutées.
- Gain estimé : 30 à 60 % des instructions du cœur et du tick.
- Risque : moyen (points d'acceptation des IRQ). Effort : P pour le tick, G pour les régions.
- Vérifier : `run_hash` contre l'interpréteur, `tests/ngp_fixture.py`, rejeux.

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

### G1. Game Boy sur PC : le code généré est compilé en `-Os`

- Où : `recompiler/src/codegen/meta_emitter.cpp:2066` (`#pragma GCC optimize("Os")`),
  `targets/meta/runtime/gbl_profile.h:129` et `:223` (défaut à 1), `meta_emitter.cpp:2506` (la configuration PC ne le
  remet pas à 0). Les émetteurs NES, PCE, SNES et Vectrex limitent bien `-Os` à `__arm__`.
- Coût : non mesuré.
- Faire : `#define GBL_GEN_OPTIMIZE_SIZE 0` pour la cible PC (et AKA si la place le permet).
- Gain estimé : 0 à 20 % du code généré (souvent peu sur le total). Risque : faible. Effort : P (une ligne).
- Vérifier : même banc que `docs/PERFORMANCES.fr.md`, avec et sans PGO, empreintes identiques.

### G2. SM83 : registres globaux et mémoire derrière un appel

- Où : `targets/meta/runtime/gbl.h:39` (`gbl_cpu_t gbr`), `meta_emitter.cpp:1519` (`gbl_rd` émis),
  `targets/meta/runtime/gbl_core.c:2010` et `:2044` (`gbl_rd`, `gbl_wr` hors ligne, conflits DMA testés à chaque accès).
- Coût : non mesuré. Un appel opaque force le compilateur à relire et réécrire `gbr`. La disposition a été choisie pour
  Thumb (un accès à déplacement immédiat par registre).
- Faire : sur hôte, chemin rapide intégré (table de pages, un seul drapeau « DMA en cours ») et chemin lent `noinline,
  cold` ; ensuite seulement, essayer les registres en locales comme en NES. Ne pas toucher au chemin des firmwares sans
  mesure de taille.
- Gain estimé : 3 à 6 instructions hôte par instruction. Risque : faible. Effort : P (mémoire), M (locales).
- Vérifier : `meta_register_ir_semantics`, mode `--meta-precise`, empreintes.

### Z1. Mega Drive : Z80 interprété, diagnostics dans le binaire du jeu

- Où : `targets/megadrive/runtime/md_full_audio.c:196` et `:202` (`getenv` et table `DP_MD_ZADJ` par instruction du
  chemin lent), `:230` (`z80_save` teste un drapeau de journal à chaque écriture), `:242` à `:269` (`z80_run`). Le
  fichier est copié tel quel dans les projets générés (`system/megadrive/generator.cpp:166`). `getenv` apparaît aussi
  33 fois dans ce fichier, 13 dans `md_full_bus.c`, 9 dans `md_full_cpu.c`.
- Coût : faible sur le chemin rapide (variables statiques) ; non mesuré.
- Faire : compiler les diagnostics et les modes « comme Gens » hors des projets générés (un seul `M0_DIAG`). Puis
  essayer la traduction du pilote Z80 avec `z80_chain_emit.h` : le code est en RAM, donc gardé par formes observées en
  couverture et invalidé à l'écriture.
- Gain estimé : quelques pour cent pour le nettoyage ; la traduction, 3 à 8 % du total à confirmer (l'audio FM domine).
- Risque : moyen pour la traduction (timing de `/INT` et du bus). Effort : P, puis G.
- Vérifier : PCM et état identiques, films Sonic.

### Z2. Cinq lectures du Z80 à maintenir

- Où : `cpu/z80/decoder.cpp` et `z80.c`, `targets/sg1000/runtime/z80_fast.h` (GG, SG-1000, NGP, Mega Drive),
  `system/sg1000/emitter.cpp` (traducteur complet), `z80_chain_emit.h` (Neo Geo).
- Coût : maintenance ; les gains (drapeaux, attentes) d'un traducteur ne profitent pas à l'autre.
- Faire : un seul émetteur Z80 paramétré (accès mémoire, ports, échéance, garde) tiré de `system/sg1000`, qui remplace
  la chaîne Neo Geo et sert au Z80 sonore de la Mega Drive.
- Gain estimé : indirect. Risque : moyen. Effort : G.

### F1. Ancien chemin SM83 `desktop` (environ 7 000 lignes)

- Où : `recompiler/src/main.cpp:2290` (cible par défaut `desktop`), `:3631` (exige un runtime `gbrt` externe),
  `codegen/c_emitter.cpp` (5 211 lignes), `ir/ir_builder.cpp`, `ir/ir_optimizer.cpp:30` (`FlagElimination` vide),
  `generator.cpp`. Aucun `gbrt.h` dans le dépôt.
- Coût : code à compiler et à maintenir ; d'après la lecture, `m0recomp jeu.gb` sans `--target` échoue (**à confirmer**
  en l'exécutant). `m0boy` passe toujours `--target` (`build.cpp:545`).
- Faire : cible par défaut `pc`, puis supprimer le chemin après accord du propriétaire. Garder `analyzer.cpp`, qui sert
  à la couverture statique du chemin `meta`.
- Gain : aucun à l'exécution ; simplification forte. Risque : faible (usage externe de `--runtime-dir`). Effort : P à M.

### M1. 68000 (résumé seulement)

Émetteur partagé par la Mega Drive, la Neo Geo et la Saturn : un travail profite aux trois. Constats déjà établis :
garde `memcmp` par instruction et test d'échéance après chaque instruction (`cpu/m68k/emitter.cpp:704`, `:731`, `:757`),
16,7 instructions hôte par instruction dans le code généré. Direction : garde par région invalidée à l'écriture, temps
par bloc, échéance aux têtes de boucle (audit Saturn, T10). Travail en cours ailleurs : non approfondi.

## GPU

Seule la Saturn a un rendu Vulkan (`targets/saturn/video`). Le GPU ne change pas le ratio du CPU invité ; il réduit le
total par trame, souvent bien plus gros sur les consoles à sprites.

| Cible | Intérêt | Proposition |
|---|---|---|
| GBA | fort (le gain vidéo logiciel déjà mesuré est de 14,69 instructions par pas) | suivre `PLAN-GBA-VULKAN.fr.md` (memscan) |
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
