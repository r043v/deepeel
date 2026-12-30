# Recompilation 68000 — journal et historique

Archive du [plan](RECOMPILATION-M68K.fr.md). **Ne pas lire pour reprendre** : le plan se suffit. Ajouter à la fin une
entrée courte par étape. Les « prochaine action » ci-dessous sont périmées.

## Repères et état vérifié dans les sources

Lire la [norme de couverture](../COUVERTURE.fr.md), le [format d’échange](../m0boy-consommation.fr.md), les modèles [fidèle](../RECOMPILATION-MODELE-SATURN.fr.md) et [portage](../RECOMPILATION-PORTAGE.fr.md), puis `../m0boy/docs/M68K.fr.md`. Les fiches [Mega Drive](md/RECOMPILATION.fr.md) et [Neo Geo](neogeo/RECOMPILATION.fr.md) et l’[audit transversal](../RECOMPILATION-AUDIT.fr.md) sont des instantanés plus anciens. Le Z80 sonore de la MD dispose désormais d’une traduction de RAM sur profil. Suivre les deux coprocesseurs Z80 dans le [plan Z80](RECOMPILATION-Z80.fr.md).

Dans deepeel, `src/cpu/m68k/m68k_disasm.c` et `src/mach/m68k_isa.c` alimentent l’analyse du flot. MD et Neo Geo branchent `dp_isa_68000()` sur le noyau commun. L’analyse du disque Saturn suit un chemin distinct. Garder les têtes d’instruction, les sources et la distinction entre exécution naturelle, forcée et découverte statique. Indexer la ROM par `dp_rom_index` et conserver séparément PC logique, vue mémoire et provenance des copies.

Dans m0boy, `targets/m68k/runtime/m68k_{cpu,ops,time,interp,native,wait,trace}.h` portent état, opérations, temps, interprétation, accès compilés, attentes et traces. `recompiler/src/cpu/m68k/emitter.cpp` produit des régions C avec sauts internes, SR local, drapeaux différés et horloge locale vidée aux accès sensibles. Contrôler ensemble les macros de la machine et la structure `Form` pour toute variante de temps. La documentation du cœur signale encore les vecteurs 3 (adresse impaire) et 8 (privilège) comme incomplets. Une parité entre deux chemins partageant ces opérations ne valide pas le matériel.

| Machine | De la couverture au C | Limite à vérifier à chaque reprise |
|---|---|---|
| Mega Drive, CPU principal | `src/mach/{md_machine,mdmach}.c` → `recompiler/src/system/megadrive/generator.cpp` → `emit_m68k`. La couverture v1 fournit les débuts de code pairs en ROM. | Les lignes RAM consommées ici décrivent le Z80 dans 8 Kio. Tester séparément le 68000 copié en WRAM, les écritures VDP, le DMA et les IRQ de ligne. |
| Neo Geo MVS, CPU principal | `src/mach/neogeo_machine.c` → `recompiler/src/system/neogeo/generator.cpp::write_native` → `emit_m68k_banked`. BIOS HLE, exclusion des vecteurs sous `$80`. | Au plus 2 Mio de P-ROM, premier Mio fixe et suivant à `$200000`. Voir `targets/neogeo/runtime/neogeo_m68k.c::run_native` pour la garde de banque. Contrôler aussi les sauts qui restent dans une région. |
| Saturn, son | `src/mach/{saturn_static.cpp,saturn_disc.c}` → pilotes extraits et lignes de session `M` → `recompiler/src/saturn_sound.h` → `emit_m68k_ram` dans `port_sound.c`. | Comparaison des mots avant exécution. Tester le remplacement des extensions, les écritures SH-2 et les réveils SCSP. Le portage SH-2 ne prouve rien à lui seul sur le 68000. |

### Jusqu’où va le portage ?

`--md-port` et `--neogeo-port` spécialisent des accès constants et produisent `port_waits.txt`. L’émetteur traduit en appels C directs les BSR.S, BSR.W et JSR absolus courts, absolus longs ou relatifs au PC dont la cible est traduite dans la même vue mémoire, y compris au sein d’une région. Les fonctions C conservent leurs entrées multiples pour la reprise en milieu de région. L’appel empile le retour invité. Seul un RTS avec PC et A7 attendus peut reprendre directement l’appelant si la tranche reste ouverte et la vue stable. Les suites de calcul sans interaction avec la machine gardent Dn et An en variables locales. Les régions et budgets subsistent. Une attente listée ne prouve pas qu’un événement natif la réveille. Le chemin RAM Saturn reste à évaluer séparément.

## Plan et preuves de sortie

| Étape | Travail | Critère pour passer à la suite |
|---|---|---|
| M0 — référence | Relever bench_md et bench_neogeo68k, puis suivre les coûts à chaque étape. Construire à neuf, rejouer les tests ci-dessous. Séparer échec de génération, compilation, absence de code traduit et divergence. | Constructions reproductibles et résultats archivés avec options et révisions. |
| M1 — chaîne complète | Générer par `tests/build_fixtures.py` une cartouche Neo Geo avec deux banques donnant des effets distincts au même PC. Faire produire la couverture par deepeel, la donner sans retouche à m0recomp et rejouer A → B → A. | Vérifier les offsets exportés, l’effet en RAM et les compteurs par banque. Avant extension, attendre du natif en A et un repli explicable en B. Toute exécution de A en B bloque la suite. Côté MD, tester le même scénario avec le mapper SSF2. Exiger un refus explicite du mapper non pris en charge puis la parité après implémentation. |
| M2 — vues et invalidation | Étendre la génération Neo Geo aux banques observées. Revalider après écriture de banque, même avant un saut interne ou un retour. Sur Saturn changer uniquement un mot d’extension, puis restaurer le pilote. Sur MD copier et modifier du code en WRAM. | Les deux banques connues passent en natif. Une version inconnue sort avant tout effet, puis la couverture réinjectée permet sa traduction. Vérifier la provenance ROM du code copié. |
| M2a — flot aléatoire | Générer des programmes bornés à graine enregistrée avec sauts indirects, pile modifiée, IRQ et code réécrit. Rejouer chaque graine en couverture complète puis amincie. | Même état et mêmes accès que l’interpréteur. Conserver la graine, le profil et le premier écart réduit en fixture. |
| M2bis — campagne native | Brancher les éclaireurs MD puis Neo Geo dans les profils et vérifier leur utilisation dans `src/explore/auto.c`. | À entrées égales, exiger des passages natifs et des empreintes identiques à l’instrumenté. Provoquer un repli, exporter sa tête, reconstruire et prouver son passage en natif. Mesurer le débit avec le coût de reconstruction. |
| M3 — fidélité | Établir la référence TAS et vérifier le démarrage HLE (voir ci-dessous). Étendre les tests de formes à la RAM Saturn. Comparer exceptions, pile, SR, STOP, IRQ, temps variable et accès de bus avec une référence indépendante. Tester les deux issues de Bcc et DBcc aux limites de tranche. | Même premier état observable et même date d’accès. Documenter les écarts des vecteurs 3 et 8 avant de modifier les budgets. |
| M4 — portage commun | Reconstruire fonctions et retours, étendre aux BSR et appels prouvés, garder les registres locaux. Matérialiser l’état aux sorties, IRQ et retours atypiques. Conserver le mode fidèle sélectionnable. | Sur fonctions témoins, vérifier le C et mesurer appels directs, retours à l’aiguilleur et replis. Tester récursion, retour modifié et interruption en cours d’appel. |
| M5 — temps natif | Remplacer le comptage sur les fonctions validées par des attentes prouvées. Saturn en premier (SCSP et commandes SH-2), puis MD (VDP, DMA, Z80) et Neo Geo (raster, banque, commandes son). | Rejouer les films de M3 sans adaptation en fidèle et en portage. Comparer les réveils, l’état, l’image et le PCM aux mêmes entrées. Refuser de sauter une boucle avec effet de bord. Mesurer ensuite le coût hôte par trame et par CPU. |

Toute divergence passe par `deepeel desync` contre une référence. Si un examen manuel est nécessaire, étendre le diagnostic générique, le tester sur la capture et le commiter. Compter séparément attentes, instructions non traduites et gardes refusées. Pour chaque essai conserver profils, commandes, nombre de trames, première divergence et référence. Garder les ROM réelles hors dépôt, les sorties dans `output/` et la fenêtre commune. Pour un film, résoudre les métadonnées via `deepeel tasdb emu ROM TRAMES` ou `tools/tasmeta.py`.

## Manques relevés à la relecture (28 décembre 2026)

Lecture de code sur m0boy `a801a6f2` et deepeel, sans essai.

| Manque | Constat | À faire, et à quelle étape |
|---|---|---|
| Natif en campagne | MD et Neo Geo activent maintenant les éclaireurs sur états. Les travailleurs instrumentés continuent de relever les lectures. | Voir M2bis pour les replis, les empreintes et le coût de reconstruction sur cartouches synthétiques. |
| **Mapper Mega Drive** (fait à M1) | Constat du 28 décembre : `md_full_bus.c` ne traitait en `$A130xx` que la SRAM (`$A130F1`) ; les registres de banque `$A130F3` à `$A130FF` manquent, et `generator.cpp` note que la cartouche n'a pas de mapper. Les cartouches de plus de 4 Mio à banques ne sont donc pas couvertes. | À M1, avec la Neo Geo : même problème de « même PC, autre code ». Fixture à deux banques ; refus explicite tant que ce n'est pas écrit. Recenser aussi EEPROM et SVP, et écrire ce qui reste dehors. |
| ROM Neo Geo chiffrées | `neogeo_rom.c` demande un P-ROM déchiffré et refuse les jeux MAME chiffrés. | Hors du périmètre 68000 : le déclarer dans ce plan, avec le format attendu. |
| HLE du BIOS Neo Geo | Le [journal Neo Geo](neogeo/JOURNAL.fr.md) signale Top Hunter bloqué au titre. La parité sur 2 000 trames depuis un état de jeu dans `../m0boy/docs/NEOGEO-HLE.fr.md` ne tranche pas le cas du démarrage à froid. | À M3 : retester à froid avec `deepeel desync` contre le vrai BIOS, vérifier le mode de démarrage effectif de chaque capture (sélection automatique possible de `neogeo.zip`), puis fixer un test de régression. Aucun BIOS ne doit rester nécessaire. |
| Films TAS | Aucune étape ne rejoue un film. Le film Mega Drive doit se rejouer en fidèle et en portage sans être adapté, et des ruptures sont déjà connues ([émulateurs](../EMULATEURS.fr.md)). | À M3 et M5 : un film de référence par machine, métadonnées par l'API TASVideos ; consigner la première trame de rupture avant et après. |
| Aléatoire sur le flot | Les tests de formes couvrent les instructions une à une ; M2a ajoute des programmes à graine (sauts, `RTS` à pile manipulée, `JMP` indirects, code modifié, IRQ). | Voir le test `m68k_flow` ci-dessous. |
| Mesure de départ | M5 « mesure ensuite ». Les références existent : `bench_md` 30,21 et `bench_neogeo68k` 21,61 instructions hôte par instruction invitée. | Les relever à M0, les reporter à chaque étape, objectif en baisse ; un recul se consigne. |
| Vidéo et fenêtre | Hors CPU : rien à faire ici (`megadrive_vulkan`, `neogeo_vulkan` existent). | Garder ces tests verts à chaque étape. |

Hors périmètre, à dire explicitement : Mega CD, 32X et Neo Geo CD.

**Ordre retenu le 29 décembre.** M0, M1 (avec le mapper MD), M2, M2a, M2bis, M4, M5, M3. Le natif en campagne passe avant la fidélité
fine et le portage : il accélère toute la couverture dont les étapes suivantes dépendent.

## Journal de reprise — 28 décembre 2026

Depuis la racine deepeel, 5/5 sur la construction existante, puis 6/6 sur une construction isolée de m0boy. Aucun essai sur ROM réelle ni mesure de performance pendant cet audit.

```sh
ctest --test-dir build -R 'm68k|md_milestone|neogeo_tables|core_md_dma_copy' --output-on-failure
d=$(mktemp -d "${TMPDIR:?disque de travail, pas /tmp}/m68audit.XXXX")
cmake -S ../m0boy -B "$d" -G Ninja -DBUILD_TESTS=ON -DCMAKE_CXX_SCAN_FOR_MODULES=OFF
cmake --build "$d" -j1 --target m0recomp m68k_illegal_test m68k_runtime_test saturn_sound_cpu_test saturn_sound_test
ctest --test-dir "$d" -j1 -R '^(m68k_(illegal|runtime)|md_port_end_to_end|ng_port_end_to_end|saturn_sound_cpu|saturn_sound)$' --output-on-failure
```

Dans l’ancien build m0boy, le générateur antérieur aux sources échouait à l’édition de liens MD sur `z80_ram_run`, le binaire du test des illégaux manquait et Ninja a rencontré une assertion lors de la reconstruction incrémentale. La construction isolée ci-dessus a levé ces obstacles. Les tests `m68k_forms_md` et `m68k_forms_ng` ont réussi uniquement sur les binaires préexistants lors de cet audit. `neogeo_native_parity` relance la même commande que `m68k_forms_ng`.

**Prochaine action — M1.** Conserver M0 comme contrôle de départ. Ajouter la preuve A → B → A sur Neo Geo puis le témoin de mapper MD avant de modifier l’émetteur. À chaque reprise, inscrire ici les deux révisions, la commande, le résultat, les limites et la prochaine action vérifiable.

### Contrôle après relecture de d256321e

`ctest --test-dir build -V -R '^bench_(md|neogeo68k)$'` donne 30,19 en natif et 273,23 en interprété sur MD. Sur Neo Geo, le générateur du build local produit un `sound.c` incompatible avec `neogeo_z80.h` (`sg_rf_` non déclaré). Avec le générateur isolé de M0, le banc Neo Geo donne 21,61 en natif et 493,82 en interprété. Unité commune aux deux essais synthétiques, instructions hôte par instruction invitée. Les charges diffèrent entre machines. Reconstruire le générateur local avant de relancer les deux bancs ensemble.

```sh
M0BOY_DIR="$PWD/../m0boy" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy python3 tests/bench_platforms.py \
  --m0recomp "$d/bin/m0recomp" --deepeel "$PWD/build/deepeel" --work "$PWD/build/tests/bench/m68audit" \
  --check tests/bench_reference.json neogeo68k
```

## Journal de reprise — 28 décembre 2026, M0 et M1

Branche `ag-m68k-1228` des deux dépôts, parties de m0boy `a801a6f2` et deepeel `ee588229`. Résultat côté m0boy : `02918e5c`. Constructions `-j1`, sans LTO
(`-DM0BOY_LTO=OFF -DDP_LTO=OFF`). Aucune ROM réelle, aucun essai sur matériel.

**M0 (code non modifié).** 9/9 tests m0boy, 3/3 tests deepeel (`md_milestone`, `core_md_dma_copy`, `neogeo_tables`).
`bench_md` 30,19 natif et 273,22 interprété ; `bench_neogeo68k` 21,61 et 493,82 (instructions hôte par instruction invitée).

**M1.** Deux témoins sur fixtures générées : `ng_banks_chain` (cartouche Neo Geo, deux banques au même PC) et
`md_ssf2_chain` (cartouche Mega Drive de 5 Mio, mapper SSF2). Chaîne deepeel, couverture non retouchée, m0recomp, modes
fidèle et portage, mêmes empreintes que l'interpréteur, exactement les 8 instructions de la banque B interprétées.

Défauts trouvés et corrigés :

| Défaut | Correction |
|---|---|
| Neo Geo, portage : un appel direct pouvait mener de A dans le code traduit de la banque A alors que B était sélectionnée (reproduit sur le code d'origine : 63 instructions contre 73, état différent). | Appel direct seulement dans la même vue (`emitter.cpp`). |
| Mega Drive mappée : une lecture à adresse constante dans la fenêtre était repliée en constante avec la banque A. | Pas de repli au-delà de la première fenêtre commutable. |
| Mega Drive : pas de mapper. Plus de 4 Mio était refusé (m0recomp avec un message sur l'en-tête SEGA, deepeel par `bad ROM size`). | Registres `$A130F3` à `$A130FF` dans le runtime, deepeel et le profil PC ; jusqu'à 32 Mio. Le profil compact refuse explicitement. |
| deepeel MD : `STOP` avec masque 7 bouclait sans fin (préexistant, reproduit sur une ROM de 512 Kio). | Le chemin se termine (`mdmach.c`) ; `md_ssf2_chain`, qui finit sur un tel `STOP`, le couvre. |

Après changement : 9/9 tests m0boy ; 27/27 tests deepeel choisis (dont `core`, `coverage`, `md`, `neogeo_*`, les deux
témoins) ; `bench_md` 29,53 natif et 275,32 interprété (+0,8 %, la traduction d'adresse par le mapper) ; `bench_neogeo68k`
inchangé. Commandes :

```sh
ctest --test-dir <build m0boy> -R '^(saturn_sound|saturn_sound_cpu|md_port_end_to_end|ng_port_end_to_end|m68k_(runtime|illegal|forms_md|forms_ng)|neogeo_native_parity)$'
ctest --test-dir <build deepeel> -R '^(ng_banks_chain|md_ssf2_chain)$' --output-on-failure
```

Limites :

- Mapper Mega Drive : seule la vue du reset (offset égal à l'adresse) est traduite, les autres banques sont
  interprétées. Lecture Z80 à travers une fenêtre commutée et état sauvé avec banques non testés. Profil AKA non compilé.
  Les passes statiques de deepeel ne voient que la vue courante.
- Restent hors périmètre et non gérés : EEPROM de sauvegarde, SVP (aucun code à ce jour), Mega CD, 32X, Neo Geo CD, ROM
  Neo Geo chiffrées (P-ROM déchiffrée exigée).
- Sur la cartouche Neo Geo du témoin, l'exploration à fourches clôt la session d'attract avant la fin de l'attente de
  VBlank ; le témoin produit sa couverture avec `--observe`. Cause non cherchée.
- La fermeture statique ne suit pas un changement de banque Neo Geo.
- La divergence Mega Drive a été localisée en lisant le code généré : les hôtes natifs de m0boy n'émettent ni DSY ni
  DRP1, `deepeel desync` ne peut pas la remonter. La règle « desync obligatoire » n'est donc pas satisfaite ici.

**Prochaine action — M2** (après relecture de M0 et M1). Vérifiable : `ng_banks_chain` étendu à une banque B traduite
(zéro instruction interprétée en B). Avant, décider d'une sortie DRP1 pour les hôtes natifs, afin que `desync` compare
natif et interprété.

## Journal de reprise — 28 décembre 2026, trace native et M2

Branche `ag-m68k-1228` des deux dépôts, parties de m0boy `854fbf05` et deepeel `99d974a2`. Constructions `-j1`, sans LTO.
Aucune ROM réelle, aucun essai sur matériel.

### Trace native (règle `desync`)

Les hôtes `md_pc`, `md_host` et `neogeo_host` écrivent une trame DRP1 par trame quand `DEEPEEL_REF_PIPE` est posé, par le
module commun `m0boy/targets/common/runtime/m0_desync.h` (blocs et commandes dans [DESYNC.fr.md](../DESYNC.fr.md)).
Preuves, toutes rejouables :

| Cas | Ce que `deepeel desync` rapporte seul |
|---|---|
| Constante altérée dans le C généré Neo Geo, banque B (`ng_banks_chain`) | trame 3, `wram` +$0003, `$01` contre `$0F` |
| Constante altérée dans le C généré Mega Drive (`md_ssf2_chain`) | trame 1, `wram` +$0001 et +$0005 |
| Défaut 2 de M1, générateur sans la correction (essai manuel ci-dessous) | trame 1, `wram` +$000E-$000F (`$0EE2` contre `$0A42`, le mot lu à adresse constante dans la fenêtre) et le PC de `m68k_regs` (arrêt « échec ») |

Essai du défaut 2 : remplacer dans `recompiler/src/cpu/m68k/emitter.cpp` la condition
`(e.value & 0xffffffu) + size <= switched_` par `true`, reconstruire `m0recomp`, générer le projet SSF2 avec la couverture
de `md_ssf2_chain`, puis comparer natif et `--interp` avec `tests/drp_desync.py` ; la condition est ensuite rétablie.

La localisation est à la trame et à l'octet, pas à l'instruction : une région ne matérialise pas ses registres en cours de
route. Un défaut a été trouvé dans `deepeel desync ingest` et corrigé : un fichier DRP1 ordinaire donné en entrée était
supprimé après lecture.

### M2

| Point du plan | Fait | Preuve |
|---|---|---|
| Neo Geo : traduire les banques observées | une passe par banque nommée par la couverture, tables de pages par banque, choix par `ng68k_bank` ; la limite à 2 Mio de P-ROM tombe côté générateur | `ng_banks_chain` : 93 instructions natives, 0 interprétée, fidèle et portage, mêmes empreintes et `desync` identique à `--interp` |
| Revalider après écriture de banque | la tranche se termine à l'écriture ; en portage, la région revérifie aussi l'échéance au retour d'un appel direct | même test, dont un appel vers le programme fixe qui change la banque et revient dans la fenêtre |
| Version inconnue, puis couverture réinjectée | banque B retirée de la couverture : ses 10 instructions, et elles seules, sont interprétées ; avec les manques exportés : 0 | `ng_banks_chain`, passes `unknown` et `reinjected` |
| Saturn : un seul mot d'extension changé puis pilote rétabli | refusé avant tout effet, puis de nouveau exécuté ; deux versions au même PC traduites, une troisième refusée | `saturn_sound` (m0boy) |
| Mega Drive : code copié puis modifié en WRAM | natif égal à `--interp`, provenance ROM des octets exécutés présente dans la couverture deepeel | `md_wram_chain` |

L'ajout de la revérification au retour d'appel direct ne corrige aucun échec observé : le témoin passe aussi sans elle,
la fonction appelée sortant dès l'écriture du registre de banque. Elle ferme le cas, non reproduit, d'une tranche épuisée
exactement sur le `RTS`.

Limites :

- Mega Drive : le 68000 exécuté en WRAM reste interprété (aucune traduction à une adresse en RAM) et ses instructions ne
  figurent pas dans les manques exportés par le programme recompilé ; seule la vue du reset du mapper SSF2 est traduite.
- Neo Geo : une cartouche d'au plus 1 Mio montre la partie fixe dans la fenêtre ; cette vue reste interprétée. Plus de
  deux banques de fenêtre : générées, non testées. Aucune ROM réelle rejouée avec la traduction multi-banque.
- `explore` de `md_pc` ne trace pas ; la trace du profil compact `md_host` n'est exercée par aucun test.

### Essais

```sh
ctest --test-dir <build m0boy> -j1 -R '^(saturn_sound|saturn_sound_cpu|md_port_end_to_end|ng_port_end_to_end|m68k_(runtime|illegal|forms_md|forms_ng)|neogeo_native_parity)$'
ctest --test-dir <build deepeel> -j1 -R '^(ng_banks_chain|md_ssf2_chain|md_wram_chain)$' --output-on-failure
```

Résultats : les neuf premiers tests m0boy et les trois chaînes passent ; en plus, `neogeo_z80_random`,
`one_translator_per_processor`, `megadrive_z80_native`, `megadrive_m68k_end_to_end`, `megadrive_pc_vdp` (m0boy) et 141
tests deepeel (`core*`, `coverage`, `md*`, `neogeo_*`, `desync_*`, `cov_loop_md`, `cov_loop_neogeo`, les trois chaînes,
`bench_md`, `bench_neogeo68k`). Coûts inchangés depuis M1 : `bench_md` 29,53 natif et 275,32 interprété,
`bench_neogeo68k` 21,61 et 493,82 (instructions hôte par instruction invitée).

## Journal de reprise — 28 décembre 2026, M2a

Base deepeel `50bcfd34`, m0boy `db72c483`. Le test `tests/m68k_flow.py` tire la disposition et l’ordre de douze
blocs ainsi que les mots qu’ils consignent en RAM. Après réveil par interruption, le programme enchaîne des
`JMP (A1)`, des `JSR` dont la routine appelée remplace le retour sur la pile avant `RTS`, et quatre appels à la même
routine en RAM après réécriture de son opérande. Il relit les douze mots dans l’ordre et termine sur un
`STOP` distinct en cas d’erreur. Le démarrage et le conditionnement de la cartouche Neo Geo sont communs
avec `ng_banks_chain` (P-ROM et adresse de succès inchangées après extraction).

```sh
cmake -S . -B build
cmake --build build --target deepeel m0recomp -j6
ctest --test-dir build -R '^m68k_flow$' -V
```

Les graines 68000 et 68001 produisent chacune deux cartouches. Les profils et captures restent dans
`build/tests/m68k_flow/<machine>/<graine>/` jusqu’au prochain essai. Pour rejouer une seule graine,
lancer `python3 tests/m68k_flow.py build/deepeel build/bin/m0recomp build/tests/replay 68000`.

Sur MD, le gestionnaire désactive les demandes VBlank avant le retour. Avec un simple `RTE`, les essais
d’observation à quatre et six trames restaient bloqués. La nouvelle fixture termine aussi avec six trames
demandées. La couverture observée omet la tête à `$700` mais contient le `RTE` à `$708`. Le test complète
explicitement la cible du vecteur avant d’amincir le profil. Cette lacune de l’observation reste à examiner.

Résultat du CTest en 51,47 s. Les huit comparaisons du modèle fidèle avec `--interp` passent par
`tests/drp_desync.py` sans écart. Chaque profil complet interprète les huit instructions en RAM.
Retirer une tête de bloc sur deux porte ce nombre à quatorze sur chaque machine. Le journal en RAM
contrôle les accès du scénario et `desync` compare les états par trame. Les accès transitoires au bus
et leurs dates individuelles ne sont pas observés par DRP1.

**Prochaine action — M2bis.** Vérifier dans `src/explore/auto.c` l’utilisation des éclaireurs natifs MD puis
Neo Geo, mesurer le débit reconstruction comprise et prouver le passage en natif d’une tête réinjectée.

## Journal de reprise — 29 décembre 2026, M2bis

Bases deepeel `1601f07d` et m0boy `13eecefd`, avec les changements locaux des deux dépôts.
Les deux profils demandent `DP_SCOUT_EARLY`. La campagne exporte un profil privé après inférence,
construit le jeu et lance `scout-run` sur une liste d’états. Le programme Neo Geo reçoit le chemin
absolu de la cartouche. La fusion dans `auto.c` conserve le début naturel si la ligne v1 indique
exécution et début et si son index compact correspond au commentaire `# rom`.

```sh
cmake --build build --target deepeel m0recomp -j6
ctest --test-dir build -R '^m68k_scout$' -V
```

Le test retire le début à `$806`, mesure les replis, vérifie la réception d’une image et recharge
un état produit par l’éclaireur dans `explore`. Une campagne de trois secondes sans construction
intègre le rapport. Un marqueur synthétique à `$4900` hors du parcours vérifie la fusion indépendamment
de la redécouverte de `$806` par un travailleur. Les écritures `01 4900` (MD) et `01 0900` (Neo Geo)
désignent le même index. Seule la ligne exportée de `$806` complète ensuite le profil initial.
La reconstruction est déclenchée par le test. Le seuil automatique de croissance reste inchangé.

Les quatre comparaisons par `deepeel desync` portent sur douze trames depuis le même état avec
la même graine et `--interp` comme référence. Elles ne prouvent ni la fidélité au matériel ni
l’égalité avec une capture du noyau instrumenté de deepeel. Les débits sur 300 trames incluent
le lancement du programme. Sur une série aussi courte, la compilation domine le coût.

Mesure du CTest en 64,79 s, avec d’autres compilations en parallèle. Débits en trames/s sur cette machine.

| Machine et profil | Replis | Compilation (s) | Interprété | Natif | Natif avec compilation |
|---|---:|---:|---:|---:|---:|
| MD sans $806 | 21 942 | 8,77 | 2 047 | 3 806 | 33,9 |
| MD complété | 0 | 12,87 | 1 968 | 6 817 | 23,2 |
| Neo Geo sans $806 | 23 575 | 10,50 | 1 002 | 1 953 | 28,2 |
| Neo Geo complété | 0 | 13,21 | 528 | 1 400 | 22,4 |

Contrôle du lancement par l’ordonnanceur sur les cartouches de `tests/m68k_scout.py` dans
`/tmp/mcamp.ScmB`, avec `DEEPEEL_NO_WINDOW=1 DEEPEEL_NO_TAS=1 DEEPEEL_START_WAIT=0 DEEPEEL_SCOUT_AFTER=0`
et `build/deepeel ROM --no-dasm --out SORTIE --time SECONDES`. MD (65 s, trois CPU) a affiché deux
éclaireurs en cours et produit les rapports de repli. Neo Geo (60 s, six CPU) a lancé un éclaireur
et exporté le profil final. Un premier essai Neo Geo de 95 s a perdu l’inférence finale pendant
la réédition de liens de deepeel. La relance à binaire stable a abouti.

Sur la MD de 4 Kio, la première inférence privée avec le seul marqueur à `$900` a échoué
(`free(): invalid next size`). La campagne sans marqueur a abouti. La fixture de 64 Kio
permet de tester la banque 1. La cause de l’échec sur 4 Kio reste ouverte.

Régressions réussies avec `ctest --test-dir build -R '^(m68k_flow|ng_banks_chain|md_ssf2_chain|md_wram_chain)$' --output-on-failure`.
Les trois chaînes ont nécessité une relance après `python3 tests/build_fixtures.py build/tests`
pour générer les cartouches absentes.

### 29 décembre 2026 — complément M2bis, inférence et reprise instrumentée

Bases deepeel `1601f07d`, m0boy `13eecefd`, avec les changements locaux de campagne.
Reproduction sur une copie de `/tmp/mcamp.ScmB/md/data/scout-profile/state` avec
`md explore pad.md --jobs 1 --state-dir COPIE --no-frontier --lean-state --resume --observe --no-start-attract --random 0`
et les sorties de profil. GDB a intercepté l’écriture dans l’en-tête du bloc suivant
(`out->starts + 4104` pour 4 096 octets). Dans `speculative_gaps_page`, chaque
début est déjà relatif à la banque. L’ajouter à l’index de la routine comptait
deux fois son décalage. La correction ajoute uniquement la base de banque et
rejette aussi les instructions qui dépassent l’image. La reprise du même état aboutit.
`tests/m68k_scout.py` recrée le cas avec une seule tête naturelle à `$900`.
Une chaîne spéculative de 22 octets est détectée, sans augmenter la couverture naturelle.

La capture commune accepte `--from-state` avec `--dsy-boot`. Le masque est posé
avant la première instruction, puis renouvelé à chaque frontière après capture.
Pour la graine 7, l’éclaireur maintient `$31` (gauche, droite et A) pendant
17 trames. Les huit premières partent du démarrage, les quatre suivantes de
l’état sauvegardé. Le test compare ces dernières avec les trames 1 à 4 de la reprise.

```sh
cmake --build build --target deepeel m0recomp -j6
ctest --test-dir build -R '^m68k_scout$' -V
DEEPEEL_BOOT_PAD=1-4:1c build/deepeel SYSTEME explore ROM --from-state ETAT --dsy-boot 4 instrumented.dsy
build/deepeel desync instrumented.dsy native.dsy --offset-b 8
```

Les deux profils de chaque machine concordent sur les quatre trames.
Le test exige WRAM, VRAM et ZRAM, plus VSRAM et CRAM sur MD, ou SRAM, palette,
registres des deux processeurs, carte et horloges sur Neo Geo. Les registres et
horloges MD restent hors de cette comparaison. Sur les douze trames du natif,
les replis passent de 21 942 à zéro sur MD et de 23 575 à zéro sur Neo Geo.
Ces contrôles partagent le cœur de m0boy et ne valident pas la fidélité matérielle.

`m68k_scout` passe en 50,90 s. `core_gb_entry` et `core_outputs` passent.
Après une première tentative pendant l’édition de liens de m0recomp (exécutable
indisponible), la relance à binaire stable réussit pour les six tests suivants.

```sh
cmake --build build --target test_core test_coverage -j4
ctest --test-dir build -R '^(core|coverage|m68k_flow|ng_banks_chain|md_ssf2_chain|md_wram_chain)$' -j2 --output-on-failure
```

**Prochaine action — M3.** Reprendre Top Hunter à froid, vérifier explicitement
le BIOS réellement sélectionné pour chaque capture, puis localiser avec
`deepeel desync` la première différence HLE contre BIOS réel. Résoudre tout film
utilisé via TASVideos avant son rejeu.

### 29 décembre 2026 — M3, Top Hunter à froid

Bases de départ deepeel `2a5814a9`, m0boy `d3450d8c`, avec les changements locaux
M2bis. Les révisions ont avancé en parallèle sur PICO-8 uniquement pendant la mesure.
La base locale TASVideos donne 43 666 trames pour la publication 6651, BizHawk 2.9.1.
Le champ facultatif `zip=` de la réponse arcade était absorbé dans l’identifiant
par `tools/tasmeta.py`. Le test vérifie maintenant la résolution avant tout rejeu.

```sh
cmake --build build --target deepeel -j6
build/deepeel tasdb emu ../m0boy/roms/neogeo/tophuntr.zip 43666 --id 6651M
python3 tests/neogeo_cold_boot.py build/deepeel ../m0boy/roms/neogeo output/m68k-m3/check
d=output/m68k-m3/check
build/deepeel desync "$d/real.dsy" "$d/hle.dsy" --from 282 --show 1
ctest --test-dir build -R '^(neogeo_credits|neogeo_tables|ng_banks_chain)$' --output-on-failure
```

Deux essais depuis le démarrage jusqu’à la trame 1 200, RTC 1262304000.
Les journaux confirment la puce euro CRC32 9036d879 et le HLE euro sans image BIOS.
Le premier enregistrement réel est la trame 1, celui du HLE la 282.
À la première frontière commune (282), desync relève 60 octets WRAM différents
(dès +$F2A1, $C1 contre $00), deux octets de PC principal et 2 432 octets VRAM.
Les images concordent de 282 à 284. À 285, 19 246 octets diffèrent dès +$5984.
L’image diffère aussi à 1 200. Le test local de parité sort donc avec le code 1.
Les trois tests CTest passent. Cette mesure compare deux démarrages de m0boy.
Elle ne démontre ni un blocage au titre ni la fidélité à MAME.

**Prochaine action — M3.** Comparer avec desync les événements du passage au jeu
autour de 282 et contrôler le calage de l’attente HLE sur le film avant de modifier
les cycles. Rejouer le test de parité puis confronter le résultat à BizHawk 2.9.1.

### 29 décembre 2026 — M3, demande de démarrage de Top Hunter

Bases locales f1542d5a et m0boy bc113655, correctif desync 1223ea73.
`timeline --extract 0xfd81` lisait l’octet zéro avec atol. La commande accepte
désormais les offsets décimaux et hexadécimaux, rejette les valeurs invalides
et distingue une extraction d’un bilan de comparaison.

```sh
cmake --build build --target deepeel -j6
python3 desync/tests/desync_tracecmp.py build/deepeel
d=output/m68k-m3
r=../m0boy/roms/neogeo
m=$(echo build/tasdb/movies/757/6651M/*.bk2)
build/deepeel tasdb emu "$r/tophuntr.zip" 43666 --id 6651M
DEEPEEL_BIZHAWK_291=$PWD/output/neogeo/bizhawk-2.9.1 python3 tools/neogeo_bizhawk.py --rom "$r/tophuntr.zip" --bios "$r/neogeo.zip" --movie "$m" --first 279 --last 1200 --out "$d/bh1200.dsy"
python3 tests/neogeo_cold_boot.py build/deepeel "$r" "$d/recheck" "$d/bh1200.dsy"
for window in 279:286 568:572; do
  export DEEPEEL_DSY_FROM=${window%:*} DEEPEEL_DSY_FRAMES=${window#*:}
  for b in real hle; do
    args=(--bios "$r/neogeo.zip" --bios-key euro)
    if [ "$b" = hle ]; then args=(--bios-hle euro); fi
    build/deepeel neogeo explore "$r/tophuntr.zip" --tas "$m" --replay-only --dsy "$d/$b-$window.dsy" --dsy-events "${args[@]}"
    build/deepeel desync events "$d/$b-$window.dsy" --summary
    build/deepeel desync events "$d/$b-$window.dsy" --address 0x10fd81
  done
done
unset DEEPEEL_DSY_FROM DEEPEEL_DSY_FRAMES
```

Le test desync passe. BizHawk termine après livraison du flux complet (137 côté
producteur, pilote 0). Le test à froid accepte cette référence en quatrième
argument et vérifie chaque trame. Les 922 valeurs de USER_REQUEST concordent
entre BizHawk et m0boy avec la puce euro 9036d879. Les entrées m0boy réel et
HLE concordent sur 919 trames. La parité reste rouge (code 1).

Le BIOS réel entre en P-ROM à $000E68 à 281 (cycle 56752228), écrit $01
à $10FD81 à 282 (57088424). Aucune exécution P-ROM enregistrée en HLE de
282 à 286, la capture commence après son amorçage. Les motifs $55/$AA du
test mémoire réel à 320/332 ne sont pas des demandes de jeu. Les trois
chemins atteignent $02 à 559. À 570 le BIOS réel écrit $03 (115357622),
comme BizHawk en fin de trame. Le HLE reste à $02 puis conserve $06 de
571 à 1200 contre $03. Ses affectations directes en WRAM ne produisent
pas nécessairement d’événement bus. Aucun cycle modifié.

**Prochaine action — M3.** Comparer les compteurs de crédit et les miroirs
d’entrée à 556–571 avec desync, puis vérifier la branche c118b8 de SYSTEM_IO
qui impose $06 malgré le commentaire MOVE.B D1. Vérifier la valeur de D1
et le chemin de retour du BIOS réel avant de corriger m0boy. Rejouer le test
avec bh1200.dsy.

### 29 décembre 2026 — M3, compteurs du menu euro SP-S2

Bases deepeel 1223ea73 et m0boy abc31b2a, arbres locaux modifiés.
Dans `neogeo_bios_hle.c`, le passage du menu au jeu pour la variante euro
initialise FE88 à 4 et FEE1 à 10. Il recharge FDDA/FDDB depuis la SRAM
D00044/45 comme le service de crédit. Aucun changement de budget CPU.
Le test à froid contrôle six octets WRAM de 559 à 570 avec desync.

```sh
d=output/m68k-m3
cmake --build build --target deepeel -j6
python3 tests/neogeo_cold_boot.py build/deepeel ../m0boy/roms/neogeo "$d/reload" "$d/bh1200.dsy"
ctest --test-dir build -R '^(neogeo_credits|neogeo_tables|cov_loop_neogeo)$' --output-on-failure
for b in recheck clock reload; do
  for a in fe8b fee1 fdda fddb fedd fdb4 fd81; do
    build/deepeel desync timeline "$d/bh1200.dsy" "$d/$b/hle.dsy" --domain wram --extract "0x$a"
  done
done
```

Top Hunter 6651M, BizHawk 2.9.1. De 559 à 569, FE8B, FEE1, FDDA et FDDB
passent de 44 écarts sur 44 comparaisons à zéro. Le seul recalage des
VBlank (clock) laisse FD81 à 06 dès 571. Avec le délai rechargé (reload),
FD81 reste à 02 jusqu’à 1200. Le délai continue donc de décroître au lieu
de s’effacer à 570. La parité reste rouge (code 1), les trois CTest passent.

**Suite M3.** À 570, FEDD vaut 04 partout mais FDB4 vaut 02 dans BizHawk,
03 avec la puce émulée et 00 en HLE. Suivre avec desync les écritures de
FDB4 et l’appel à $128 autour de $C1173A–$C11752. Vérifier la distinction
INT1 / SYSTEM_IO direct et le solde de crédit avant de modifier $C118B8.

### 29 décembre 2026 — M4, appels directs BSR sur MD et Neo Geo

Bases deepeel `373b547c` et m0boy `c075fb5e`, arbres locaux modifiés.
Étape indépendante du rejeu TAS. Dans `recompiler/src/cpu/m68k/emitter.cpp`,
les BSR.b et BSR.w vers l’avant partagent le chemin direct des JSR absolus
longs en portage. Les branches arrière gardent la détection des attentes.
Après empilement du PC invité, une tranche épuisée rend la main avant
d’entrer dans la cible. Au retour, le code vérifie le PC et le budget.
Si l’appelant est en fenêtre commutable ou si la région se termine sur
l’appel, l’aiguilleur reprend la main.

`tests/m68k_flow.py` ajoute deux sous-programmes distincts sur les deux
machines. Il vérifie dans le C les deux appels directs en portage et leur
absence en fidèle. Les profils amincis ont les mêmes têtes dans les deux modes.

```sh
cmake --build build --target m0recomp -j6
ctest --test-dir build -R '^(ng_banks_chain|md_ssf2_chain|m68k_flow)$' -j2 --output-on-failure
```

Les deux tests de banques passent. Sur les graines 68000 et 68001, les
12 exécutions synthétiques de `m68k_flow` concordent avec l’interpréteur
sur les empreintes contrôlées. En couverture amincie, `native_hits` MD
passe de 29 à 25 et de 27 à 23 en portage, avec 14 instructions interprétées
dans chaque cas. Neo Geo compte des instructions, avec 107 compilées et
14 interprétées dans les deux modes. Aucun gain de temps hôte mesuré.

**Suite M4.** Interrompre un BSR à la limite de tranche, puis tester une
récursion mutuelle et borner la profondeur des appels C avant d’étendre
le chemin direct aux déplacements négatifs. M3 reste en suspens.

### 29 décembre 2026 — M4, JSR absolu court et relatif au PC

Bases deepeel `75fd505c` et m0boy `e9017c7d`, arbres locaux modifiés.
Sans rejeu TAS. En portage MD et Neo Geo, l’émetteur commun utilise la
cible constante déjà décodée pour JSR abs.w ($4EB8) et JSR d16(PC)
($4EBA) vers l’avant. Les contrôles de région, de vue, de budget et de
PC au retour sont ceux du BSR. Les JSR absolus longs gardent leur règle.

Dans `tests/m68k_flow.py`, les deux nouvelles routines placent 3 dans D2
puis l’incrémentent. Le programme échoue si D2 ne vaut pas 4 au retour.
Le test vérifie aussi les quatre sites d’appel dans le C généré.

```sh
cmake --build build --target m0recomp -j6
ctest --test-dir build -R '^(ng_banks_chain|md_ssf2_chain|m68k_flow)$' -j3 --output-on-failure
d=$(mktemp -d)
cmake -S ../m0boy -B "$d" -DBUILD_TESTS=ON -DM0BOY_LTO=OFF -DCMAKE_BUILD_TYPE=Debug
cmake --build "$d" --target m68k_forms_md_test m68k_forms_ng_test saturn_sound_test -j6
ctest --test-dir "$d" -R '^(m68k_forms_md|m68k_forms_ng|saturn_sound)$' --output-on-failure
```

Les six tests passent (build m0boy neuf après échec interne de Ninja
dans le build existant). Les 12 exécutions des graines 68000 et 68001
concordent avec l’interpréteur sur les empreintes contrôlées. À couverture
amincie, les quatre appels directs ensemble font passer les entrées MD
par l’aiguilleur de 32 à 24 sur chaque graine. Neo Geo compte 116
instructions natives dans les deux modes. Les deux machines restent à
14 instructions interprétées. Pas de mesure du temps hôte.

**Suite M4.** Tester la fin de tranche juste après l’empilement du PC,
puis la récursion mutuelle et la borne de profondeur C avant d’étendre
les appels arrière. M3 reste en suspens.

### 29 décembre 2026 — M4, récursion mutuelle et appels arrière

Bases deepeel `246c8e2b` et m0boy `45626484`, arbres locaux modifiés.
Aucun film rejoué. Dans `recompiler/src/cpu/m68k/emitter.cpp`, le portage
MD et Neo Geo transmet la profondeur en argument des régions. L’aiguilleur
part de zéro. Après 16 appels C imbriqués, le prochain appel empile son
retour 68000 puis rend la main à l’aiguilleur avec le PC cible, comme en
fin de tranche. Cette borne choisie pour la pile hôte vaut aussi pour
JSR abs.l. Elle ne limite pas la pile invitée. Le mode fidèle et le son
Saturn conservent leurs signatures.

Dans `tests/m68k_flow.py`, les routines $A00 et $B00 alternent JSR d16(PC)
et BSR.w arrière. D3 borne la récursion et D4 doit compter 35 retours.
Le test vérifie les sept sites directs du portage, la garde et la
transmission de la profondeur dans le C généré.

```sh
cmake --build build --target m0recomp -j6
ctest --test-dir build -R '^(ng_banks_chain|md_ssf2_chain|m68k_flow)$' -j3 -V
d=/tmp/m68kj.gFjOWT  # build Debug m0boy de l’étape précédente
cmake --build "$d" --target m68k_forms_md_test m68k_forms_ng_test saturn_sound_test -j6
ctest --test-dir "$d" -R '^(m68k_forms_md|m68k_forms_ng|saturn_sound)$' --output-on-failure
```

Les six tests passent. Les douze exécutions des graines 68000 et 68001
concordent avec l’interpréteur sur les empreintes contrôlées. Les contrôles
de profondeur ont aussi été appliqués séparément aux douze projets générés.
À couverture amincie, MD passe de 105 entrées par l’aiguilleur en fidèle
à 62 en portage sur chaque graine. La comparaison englobe les sept sites.
Neo Geo compte 295 instructions natives dans les deux modes. Les deux
machines gardent 14 instructions interprétées. Aucun chronométrage hôte.

**Suite M4.** Forcer la fin de tranche juste après l’empilement du PC
et vérifier la reprise à la cible sans second empilement. Compter séparément
les sorties par budget et par profondeur. M3 reste en suspens.

### 29 décembre 2026 — M4, reprise après BSR et sorties de région

Bases deepeel `309d1f43` et m0boy `6f2186bd`, arbres locaux modifiés.
Aucun film rejoué. Dans `tests/m68k_flow.py`, le test instrumente le C
du portage MD et Neo Geo. Après le PUSH32 du BSR court, il fixe la
limite locale de la région au cycle courant. L’aiguilleur peut ainsi
reprendre immédiatement dans la même tranche machine. Le test exige
A7 initial moins quatre à la sortie et à l’entrée de la cible, puis
A7 initial au retour. Il vérifie que chaque étape se produit une fois.

Sur MD, même 80 appels avec décrément à chaque niveau ne déclenchaient
pas la garde de profondeur. Le programme teste désormais D3 une fois par
paire de routines et exige 70 retours dans D4. Les compteurs du test
classent les sorties des appels directs par budget (prioritaire si les
deux conditions sont vraies, sortie forcée comprise) et par profondeur.

`ctest --test-dir build -R '^m68k_flow$' -V` passe en 79 s. Les douze
comparaisons avec l’interpréteur via desync concordent sur les empreintes
contrôlées. Pour chacune des graines 68000 et 68001, le portage MD compte
4 sorties par budget et 3 par profondeur, Neo Geo 4 et 2. Les deux
gardent 14 instructions interprétées à couverture amincie.

**Suite M4.** Tester une vraie fin de tranche machine au même point,
avec IRQ en attente avant la première instruction cible. La sonde locale
ne couvre pas encore cette interaction avec l’ordonnanceur. M3 reste en suspens.

### 29 décembre 2026 — M4, IRQ entre BSR et entrée de la cible

Bases deepeel `309d1f43` et m0boy `6f2186bd`, arbres locaux modifiés.
Aucun film rejoué. Dans `tests/m68k_flow.py`, MOVE vers SR laisse les
interruptions démasquées et clôt la tranche précédant le BSR. Le test
ne modifie plus la limite locale du C généré. Il programme une VBlank
synthétique dans la copie de l’ordonnanceur du projet de portage,
commune au natif et à son oracle `--interp`.

- MD utilise la latence par défaut. La demande précède le BSR et la
  machine exécute une instruction avant de prendre l’interruption.
- Neo Geo accorde un cycle à la tranche du BSR puis lève la demande
  avant la prochaine tranche CPU.

Après les VBlank de démarrage, le test exige dans l’ordre A7 initial,
A7−4 à la sortie par budget, A7−10 dans le gestionnaire $700, A7−4
à la cible après RTE et A7 initial après RTS. Les deux modes fidèles
restent sans injection. Les compteurs de ces modes et du portage ne
mesurent donc plus exactement le même programme exécuté.

```sh
python3 tests/m68k_flow.py "$PWD/build/deepeel" "$PWD/build/bin/m0recomp" "$PWD/build/tests/irq_check" 68000 68001
```

Les douze comparaisons des empreintes via desync passent. Sur chaque
graine en portage, MD compte 3 sorties par budget et 3 par profondeur,
Neo Geo 4 et 2. Les deux gardent 14 instructions interprétées.

**Suite M4.** Faire modifier par le gestionnaire le PC de reprise empilé,
puis vérifier que RTE rejoint la nouvelle cible et que RTS retrouve
l’appelant. M3 reste en suspens.

### 29 décembre 2026 — M4, PC de reprise modifié par le gestionnaire

Bases deepeel `309d1f43` et m0boy `6f2186bd`, arbres locaux modifiés.
Aucun film rejoué. Dans `tests/m68k_flow.py`, les graines paires gardent
la reprise normale. Pour les graines impaires, le gestionnaire compare
le PC à 2(A7) à la cible du BSR court. En cas d’égalité, il remplace ce
PC par $720 avant RTE. Les interruptions du démarrage conservent leur PC.

L’observation ne déclenche pas l’IRQ synthétique. Le test ajoute donc
les entrées $712, $720 et $722 aux profils de traduction si elles ne
sont pas déjà marquées exécutées. En portage, les sondes exigent le
passage par la seule cible attendue avec A7−4, puis le retour après
le BSR avec A7 initial.

```sh
python3 tests/m68k_flow.py "$PWD/build/deepeel" "$PWD/build/bin/m0recomp" "$PWD/build/tests/irq_redirect" 68001 68000
```

Les douze comparaisons via desync passent sur les empreintes contrôlées.
En portage, les deux machines conservent 14 instructions interprétées
sur chaque graine. Avec redirection, les sorties par budget et profondeur
sont respectivement de 4 et 3 sur MD, 4 et 2 sur Neo Geo.

**Suite M4.** Retirer $720 et $722 du profil aminci de portage pour
vérifier le retour par l’interpréteur puis la reprise native après le
BSR, avec exactement deux instructions interprétées de plus. M3 reste
en suspens.

### 29 décembre 2026 — M4, reprise interprétée après RTE

Bases deepeel `309d1f43` et m0boy `6f2186bd`, arbres locaux modifiés.
Aucun film rejoué. Sur graine impaire, `tests/m68k_flow.py` conserve le
portage avec cible native et ajoute un second portage sans les entrées
$720 et $722. Une sonde dans la copie générée de l’interpréteur vérifie
que MOVEQ puis RTS passent par ces PC avec A7−4. La sonde native après
le BSR doit ensuite retrouver A7 initial.

```sh
python3 tests/m68k_flow.py "$PWD/build/deepeel" "$PWD/build/bin/m0recomp" "$PWD/build/tests/irq_sparse" 68001 68000
```

Les 14 comparaisons des empreintes via `deepeel desync` passent.
Sur 68001, MD et Neo Geo passent de 14 à 16 instructions interprétées.
Les sorties par budget et profondeur restent à 4 et 3 sur MD, 4 et 2
sur Neo Geo. Le test instrumente uniquement les projets générés.

**Suite M4.** Retirer uniquement $720 pour vérifier que le RTS en $722
reprend en natif après une seule instruction interprétée supplémentaire.
M3 reste en suspens.

### 29 décembre 2026 — M4, reprise mixte après RTE

Bases deepeel `309d1f43` et m0boy `6f2186bd`, arbres locaux modifiés.
Aucun film rejoué. Sur la graine 68001, `tests/m68k_flow.py` retire
aussi chaque entrée séparément. La sonde native en $722 distingue le
RTS traduit du RTS interprété. Les deux instructions doivent conserver
A7−4 à leur entrée, puis l’appelant doit retrouver A7 initial.

`ctest --test-dir build -R '^m68k_flow$' --output-on-failure` passe
en 126 s. Les 18 comparaisons via desync passent. Sur MD et Neo Geo,
les deux parcours mixtes comptent chacun 15 instructions interprétées,
contre 14 quand les deux entrées sont traduites et 16 sans ces entrées.

**Suite M4.** Vérifier D0 dès le retour du BSR, avant sa réutilisation
par le programme témoin (1 en reprise normale, 2 après redirection).
M3 reste en suspens.

### 29 décembre 2026 — M4, D0 au retour du BSR court

Bases deepeel `309d1f43` et m0boy `6f2186bd`, arbres locaux modifiés.
Dans les projets de portage générés par `tests/m68k_flow.py`, deux
sondes lisent D0 avant la première instruction après le BSR court.
Le test exige une seule lecture par exécution, en natif et sous
`--interp`. Sur MD et Neo Geo, D0 vaut 1 en reprise normale et 2 dans
les quatre variantes de redirection, y compris les deux parcours mixtes.

`ctest --test-dir build -R '^m68k_flow$' --output-on-failure` passe
en 124,78 s (18 comparaisons desync, 20 lectures de D0 contrôlées).
Aucun film rejoué.

**Suite M4.** Tester la transmission des drapeaux de MOVEQ à l’appelant
avec un résultat nul ou négatif et une branche conditionnelle au retour.
M3 reste en suspens.

### 29 décembre 2026 — M4, drapeaux N et Z au retour du BSR court

Bases deepeel `309d1f43` et m0boy `6f2186bd`, arbres locaux modifiés.
Aucun film rejoué. Dans `tests/m68k_flow.py`, l’appelant branche vers
l’échec en $900 dès le retour si les drapeaux sont incorrects. La graine
68000 teste MOVEQ #0 avec BNE puis BMI. La graine 68001 teste BPL puis
BEQ avec MOVEQ #-2 en observation et en fidèle, MOVEQ #-1 après
redirection. Les deux valeurs négatives gardent le même chemin observé.
Les sondes de portage exigent désormais D0 = 0 ou $FFFFFFFF.

`ctest --test-dir build -R '^m68k_flow$' --output-on-failure` passe
en 136,91 s (18 comparaisons desync sur MD et Neo Geo). Contrôle
ponctuel MD en fidèle sur copies temporaires recompilées : inverser
séparément chaque condition à BSR+2 ou BSR+6 conduit dans les quatre
cas au PC $904 après STOP, en natif et sous `--interp` via desync.

**Suite M4.** Précharger X, V et C avant le BSR puis contrôler que
MOVEQ conserve X et efface V et C au retour. M3 reste en suspens.

### 29 décembre 2026 — M4, conservation de X et effacement de V et C

Bases deepeel `309d1f43` et m0boy `6f2186bd`, arbres locaux modifiés.
Aucun film rejoué. Dans `tests/m68k_flow.py`, le SR avant BSR vaut
$2003 sur la graine 68000 et $2013 sur 68001. Après les branches
contrôlant N et Z, MOVE SR,D5 capture les drapeaux. Le programme exige
que D5 masqué par $13 vaille respectivement $00 et $10. Une assertion
protège la cible du BSR court contre un débordement du programme témoin.

`ctest --test-dir build -R '^m68k_flow$' --output-on-failure` passe
en 118,61 s (18 comparaisons desync sur MD et Neo Geo). Sur six copies
temporaires MD recompilées en fidèle, inverser dans CMPI.W un seul bit
attendu (X, V ou C sur chaque graine) mène au STOP d’échec, PC $904,
en natif et sous `--interp` avec comparaison via desync.

**Suite M4.** Inverser X dans le SR empilé lors de la redirection et
vérifier que RTE puis MOVEQ transmettent la nouvelle valeur à l’appelant.
M3 reste en suspens.

### 29 décembre 2026 — M4, inversion de X dans le SR empilé

Bases deepeel `309d1f43` et m0boy `6f2186bd`, arbres locaux modifiés.
Aucun film rejoué. Sur la graine 68001, après modification du PC de
reprise, EORI.W #$10,(A7) en $71A inverse X avant RTE. Les interruptions
de démarrage sautent les deux écritures. En portage, le programme
synthétique part de SR=$2003 au lieu de $2013 en observation et en
fidèle. Seul cet octet change dans les deux programmes MD et Neo Geo.

`ctest --test-dir build -R '^m68k_flow$' --output-on-failure` passe
en 123,22 s (18 comparaisons desync). Sur chaque parcours redirigé,
les sondes du natif et de l’oracle exigent CCR=$03 avant BSR et $13
à l’entrée de $720. Après MOVEQ et RTS, le contrôle dans l’appelant
confirme X=1 et V=C=0. La graine 68000 garde X=0 sans redirection.

**Suite M4.** Retirer le RTE en $71E du profil de portage pour tester
le passage du gestionnaire natif à un RTE interprété, puis le retour
à $720 en natif avec le même CCR. Compter séparément les RTE du démarrage.
M3 reste en suspens.

### 29 décembre 2026 — M4, RTE interprété et reprise native

Base deepeel `309d1f43`, émetteur m0boy `e92cc718`. Aucun film rejoué.
Sur la graine 68001, `tests/m68k_flow.py` retire $71E du profil
aminci. À chaque interruption du démarrage, la sonde de l’interpréteur
doit relever le même A7 que le gestionnaire natif. Pour l’IRQ injectée,
elle doit relever A7−10. La reprise native en $720 exige A7−4 et
CCR=$13, puis RTS rend à l’appelant son A7 initial.

`ctest --test-dir build -R '^(m68k_flow|ng_banks_chain)$' --output-on-failure`
lance les tests de flot et de banques. Les 20 comparaisons de flot via
desync passent (143,48 s). Aux 14 instructions interprétées du profil
aminci s’ajoutent le RTE injecté et ceux du démarrage, soit 16 sur MD
(un au démarrage) et 18 sur Neo Geo (trois au démarrage).

**Suite M4.** Retirer ensemble $71E et $720 pour vérifier que deux
instructions interprétées successives traversent la redirection avant
la reprise native au RTS en $722. M3 reste en suspens.

### 29 décembre 2026 — M4, huit parcours de retour d’IRQ

Bases deepeel `84d6c284` et m0boy `e92cc718`. Aucun film rejoué.
Sur la graine 68001, `tests/m68k_flow.py` retire aussi du profil
les couples RTE/MOVEQ et RTE/RTS, puis les trois instructions ensemble.
Les huit combinaisons natif/interpréteur de $71E, $720 et $722 sont
ainsi couvertes sur les deux machines.

`ctest --test-dir build -R '^m68k_flow$' -V` passe en 175,05 s.
Les 26 comparaisons desync passent. Les trois nouveaux parcours donnent
respectivement 17, 17 et 18 replis sur MD, 19, 19 et 20 sur Neo Geo,
dont un et trois RTE de démarrage. La reprise en $720 conserve CCR=$13
et l’appelant retrouve A7 et D0=$FFFFFFFF.

**Suite M4.** Modifier le PC de retour du BSR à 6(A7) dans le gestionnaire
et vérifier que le RTS rejoint la nouvelle adresse sans exécuter la
continuation directe. M3 reste en suspens.

### 29 décembre 2026 — M4, retour du BSR réécrit pendant l’IRQ

Bases deepeel `84d6c284` et m0boy `e92cc718`. Aucun film rejoué.
Sur la graine 68001, le profil `port_rewritten` de `tests/m68k_flow.py`
écrit $740 à 6(A7) avant de modifier X et de revenir par RTE.
Le RTS en $722 dépile cette adresse. En $740, une copie du BPL vérifie
N puis rejoint le BEQ de l’appelant. Les sondes du natif et de
l’interpréteur exigent D0=$FFFFFFFF en $740 et interdisent de passer
par BSR+2. La trace native confirme la restauration de A7.

`ctest --test-dir build -R '^m68k_flow$' -V` passe en 201,63 s.
Les 28 comparaisons desync passent. Le nouveau parcours conserve
14 replis sur MD et Neo Geo, comme le profil aminci de départ.

**Suite M4.** Retirer $740 du profil réécrit pour contrôler le passage
du RTS natif au BPL interprété puis la reprise native au BRA en $744.
M3 reste en suspens.

### 29 décembre 2026 — M4, reprise après le retour réécrit

Bases deepeel `84d6c284` et m0boy `e92cc718`. Aucun film rejoué.
Sur la graine 68001, `tests/m68k_flow.py` retire du profil réécrit
le BPL en $740, le BRA en $744 ou les deux. Après le RTS natif, les
sondes vérifient l’ordre des deux branches et le retour au BEQ natif
en BSR+6 avec A7 restauré à chacune des trois adresses. Le contrôle
du BEQ couvre aussi les parcours sans réécriture.

`ctest --test-dir build -R '^m68k_flow$' -V` passe en 222,32 s.
Les 34 comparaisons desync passent. Sur MD et Neo Geo, les quatre
profils donnent respectivement 14, 15, 15 et 16 replis.

**Suite M4.** Tester la réécriture du retour depuis un sous-programme
appelé directement sans interruption ni fin de tranche, pour vérifier
que le code natif abandonne la continuation prévue. M3 reste en suspens.

### 29 décembre 2026 — M4, retour atypique à l’intérieur d’un appel direct

Bases deepeel `84d6c284` et m0boy `e92cc718`. Aucun film rejoué.
Sur la graine 68000, le profil `port_direct` de `tests/m68k_flow.py`
conserve l’IRQ du BSR court puis teste séparément le BSR.W vers $600.
À profondeur 1, MOVE.L #$760,(A7) modifie le retour avant RTS en $608.
Dans l’appelant, juste avant le contrôle du PC, la sonde exige PC=$760,
A7 restauré et M68K_OVER faux. Le répartiteur reprend à profondeur 0
en $760 puis rejoint le JSR. Les deux modes interdisent le passage
par l’ancienne continuation, conservée dans le profil.

`ctest --test-dir build -R '^m68k_flow$' -V` passe en 234,58 s
(36 comparaisons desync). Après séparation des marqueurs de contrôle
et d’exécution, les deux cas `port_direct` relancés seuls passent
également, avec 14 replis chacun sur MD et Neo Geo.

**Suite M4.** Tester le retour atypique à profondeur 2 pour vérifier
que les deux appelants natifs propagent le PC modifié sans reprendre
leur continuation. M3 reste en suspens.

### 29 décembre 2026 — M4, propagation du retour atypique sur deux appels

Bases deepeel `84d6c284` et m0boy `e92cc718`. Aucun film rejoué.
Sur la graine 68000, `tests/m68k_flow.py` conserve le cas simple sous
`port_direct_1` et ajoute `port_direct_2`. Le BSR.W en $602 appelle
$640 à profondeur 2 avec A7−8. ADDQ.L #4,A7 écarte le retour interne,
puis MOVE.L #$760,(A7) remplace le retour externe avant le RTS en $648.
Les sondes exigent que le contrôle de $606 puis celui de l’appelant
initial voient chacun PC=$760, A7 restauré et du budget restant.
La reprise en $760 se fait à profondeur 0. Le natif et l’interpréteur
ne passent par aucune des deux anciennes continuations.

`ctest --test-dir build -R '^m68k_flow$' -V` passe en 241,04 s.
Les 38 comparaisons desync passent. Les deux profondeurs conservent
14 replis sur MD et Neo Geo.

**Suite M4.** Réécrire uniquement le retour interne pour reprendre dans
le premier sous-programme puis vérifier son RTS vers l’appelant initial.
M3 reste en suspens.

### 29 décembre 2026 — M4, conservation du retour externe

Bases deepeel `b89dd6ad` et m0boy `e92cc718`. Aucun film rejoué.
Sur la graine 68000, `port_inner` remplace ADDQ.L #4,A7 par NOP en
$640. Le RTS en $648 dépile uniquement le retour interne réécrit.
Les deux appelants voient $760 avec A7−4 et du budget restant.
Le répartiteur reprend à profondeur zéro en $760. Le second RTS
rejoint la continuation externe avec A7 restauré. Seul $606 est
interdit dans les deux modes.

Essai ciblé de `tests/m68k_flow.py` sur les trois profils d’appel
direct de la graine 68000, MD et Neo Geo. Les six comparaisons
`deepeel desync` avec `--interp` passent avec 14 replis chacune.

**Suite M4.** Retirer $760 du profil pour vérifier le passage par
le RTS interprété puis la reprise native à la continuation externe.
M3 reste en suspens.

### 29 décembre 2026 — M4, RTS et continuation externe interprétés

Bases deepeel `088dca05` et m0boy `e92cc718`. Aucun film rejoué.
Sur la même ROM synthétique, les profils `port_inner_rts`,
`port_inner_caller` et `port_inner_both` retirent respectivement
le RTS en $760, le MOVEQ de la continuation externe ou les deux.
Les sondes vérifient dans l’ordre le RTS avec A7−4, le MOVEQ avec
A7 restauré et le JSR natif à profondeur zéro.

Essai ciblé de `tests/m68k_flow.py` sur les quatre profils
`port_inner*` de la graine 68000. Les huit comparaisons
`deepeel desync` avec `--interp` passent. Sur MD et Neo Geo,
le témoin et les trois variantes comptent 14, 15, 15 et 16 replis.

**Suite M4.** Retirer le RTS interne en $648 et vérifier la sortie
des deux appels directs avant son exécution interprétée, puis la
reprise en $760 avec A7−4. M3 reste en suspens.

### 29 décembre 2026 — M4, sortie avant le RTS interne

Bases deepeel `fa8634b6` et m0boy `e92cc718`. Aucun film rejoué.
`port_inner_first` retire le RTS en $648. Les deux contrôles de retour
voient PC=$648 et A7−8 avec du budget restant avant le premier repli.
Après ce RTS interprété, le natif reprend en $760 avec A7−4.
`port_inner_chain` fait aussi interpréter le RTS en $760 et le MOVEQ
de la continuation externe. Le JSR reprend en natif avec A7 restauré.

Essai ciblé de `tests/m68k_flow.py`, graine 68000, profils `port_inner`,
`port_inner_first` et `port_inner_chain`. Les six comparaisons
`deepeel desync` avec `--interp` passent sur MD et Neo Geo avec
respectivement 14, 15 et 17 replis par plateforme.

**Suite M4.** Retirer le MOVE.L en $642 pour vérifier que l’interpréteur
réécrit le retour sur la pile avant le RTS natif en $648. M3 reste en suspens.

### 29 décembre 2026 — M4, réécriture interprétée du retour interne

Bases deepeel `3352c3c9` et m0boy `e92cc718`. Aucun film rejoué.
Les profils `port_inner_write` et `port_inner_write_rts` retirent
le MOVE.L en $642, seul ou avec le RTS en $648. Les deux appelants
sortent avec PC=$642, A7−8 et du budget restant. Après l’écriture
interprétée, le RTS natif à profondeur zéro ou interprété rejoint
$760 avec A7−4. Le retour externe restaure A7 avant le MOVEQ natif.

Essai ciblé de `tests/m68k_flow.py`, graine 68000, sur MD et Neo Geo.
Les huit comparaisons `deepeel desync` avec `--interp` passent.
Par plateforme, 14 replis pour `port_inner`, 15 pour `port_inner_first`,
15 pour `port_inner_write` et 16 pour `port_inner_write_rts`.

**Suite M4.** Mesurer les retours au répartiteur sur les profils
existants pour distinguer le coût du retour atypique de celui des
replis vers l’interpréteur. M3 reste en suspens.

### 29 décembre 2026 — M4, appels directs à l’intérieur d’une région

Base deepeel `b475fc17`, m0boy `e92cc718` puis `3723cf66`. Aucun film rejoué.
En portage, l’émetteur commun autorise le rappel de la fonction C de la
région à l’entrée de la cible. La limite de 16 appels, la vue mémoire,
l’échéance et le contrôle du PC de retour restent en vigueur. Le mode
fidèle conserve ses sauts locaux.

Sur la graine 68000, le JSR envoie le processeur en $500, où un BSR.S
appelle $504. Le RTS en $506 revient en $502 et le second RTS rejoint
le JSR relatif au PC. Les sondes de `tests/m68k_flow.py` mesurent les
entrées de région à profondeur zéro et vérifient la pile aux profondeurs
1, 2 puis 1. La graine 68001 conserve le programme IRQ d’origine car
l’ajout du BSR y déplace la fin de tranche.

Comparaison avant/après sur les mêmes ROM synthétiques et profils.
Les reprises comptées ci-dessous vont de la sortie des deux appelants
du retour atypique à l’entrée du JSR relatif incluse, sur MD et Neo Geo.
Les replis couvrent toute l’exécution sur chaque plateforme.

| Profil | Reprises avant | Reprises après | Replis avant et après |
|---|---:|---:|---:|
| `port_inner` | 4 | 2 | 14 |
| `port_inner_write` | 5 | 3 | 15 |
| `port_inner_chain` | 3 | 1 | 17 |

Les deux reprises supprimées sont $502 et la continuation du JSR
absolu court. La mesure porte sur des passages par le répartiteur.
Le gain en temps hôte reste à mesurer.

Vérifications dans les clones, avec `cmake --build build --target m0recomp`
et les cibles de tests m0boy. Les six tests CTest `m68k_calls`,
`m68k_forms_md`, `m68k_forms_ng`, `m68k_runtime`, `m68k_illegal` et
`saturn_sound` passent. Le nouveau test vérifie les cinq formes à cible
constante et JSR (A0), profil complet ou cible absente, dans les deux
modes et sur les deux plateformes. Les quatre couples plateforme/graine
de `tests/m68k_flow.py` exécutés séparément passent, soit 54 comparaisons
`deepeel desync` avec `--interp`.
Les chaînes `md_ssf2_chain.py`, `ng_banks_chain.py` et `md_wram_chain.py`
passent également, y compris les divergences injectées pour tester
la localisation dans les banques.

**Suite M4.** Forcer la fin de tranche juste après l’empilement du BSR
local en $500 et vérifier la reprise en $504 à profondeur zéro, avec
A7−8, puis les deux RTS. M3 reste en suspens.

### 29 décembre 2026 — contrôle préalable à la reprise de M4

Bases deepeel ef926736 et m0boy 8a5c28a6. Contrôle de f202e19e, 18552a47
et d0ee2343 après synchronisation. Aucun changement de runtime.
Ninja a échoué sur une assertion RefreshDyndepDependents dans le build
autonome de m0boy. La construction intégrée a recompilé les sources du
dépôt voisin et fourni les deux exécutables du contrôle.

```sh
cmake --build build --target deepeel m0recomp -j6
TMPDIR="$PWD/build" ctest --test-dir build -R '^(m68k_scout|neogeo_credits|neogeo_tables|cov_loop_neogeo|core_gb_entry|core_outputs)$' -V
python3 tests/neogeo_cold_boot.py build/deepeel ../m0boy/roms/neogeo output/m68k-m3/audit output/m68k-m3/bh1200.dsy
```

Six tests sur six passent en 62,43 s. L’inférence MD retrouve une plage de
22 octets. Les quatre captures depuis un état concordent sur quatre trames
dans les domaines du test M2bis. Après reconstruction, les replis sur douze
trames passent de 21 942 à zéro sur MD et de 23 575 à zéro sur Neo Geo.

Top Hunter 6651M à froid renvoie 1 comme prévu. Les quatre compteurs contrôlés
en HLE concordent avec la référence de 559 à 569. À 570, FD81 vaut 02 en HLE
contre 03 dans la référence et FDB4 vaut respectivement 00 et 02 (03 avec
la puce émulée). La parité reste ouverte en M3. Suite unique en tête du plan, M4.

### 29 décembre 2026 — M4, registres locaux et retours contrôlés

Bases deepeel `e184c1be` et m0boy `8a5c28a6`. Aucun film rejoué.
Les entrées de sous-programmes connues dans une même vue restent des
entrées de fonctions C à plusieurs points de reprise. Le résultat de la
fonction distingue maintenant RTS des autres sorties. Le retour direct
vérifie aussi A7 avant de poursuivre. Le compteur Neo Geo est publié avant
l’appel et le dernier opcode du sous-programme est conservé à la remontée.
Les registres Dn et An des suites de calcul sont locaux. Les entrées
externes les rechargent et les sorties les publient, même en fin de
tranche avec des drapeaux différés. Les accès au bus et les appels
séparent les suites. La RAM sonore Saturn conserve son mode gardé.

```sh
cmake --build build --target m0recomp -j6
cmake -S ../m0boy -B build/m4-unit -DBUILD_TESTS=ON -DBUILD_LTO=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/m4-unit --target m68k_calls_test m68k_forms_md_test m68k_forms_ng_test saturn_sound_cpu_test m68k_runtime_test m68k_illegal_test saturn_sound_test md_vulkan_test neogeo_vulkan_test -j4
ctest --test-dir build/m4-unit -R '^(saturn_sound|saturn_sound_cpu|m68k_calls|m68k_runtime|m68k_illegal|m68k_forms_md|m68k_forms_ng|megadrive_vulkan|neogeo_vulkan)$' --output-on-failure
ctest --test-dir build -R '^m68k_flow$' -V
ctest --test-dir build -R '^(md_ssf2_chain|ng_banks_chain|md_wram_chain|bench_md|bench_neogeo68k)$' --output-on-failure -j2
python3 tests/bench_platforms.py --deepeel build/deepeel --m0recomp build/bin/m0recomp --work build/m4-bench md md_port neogeo68k neogeo68k_port
```

Les neuf tests m0boy et les cinq contrôles des chaînes et bancs passent.
Le test `m68k_calls` vérifie le C produit en fidèle et en portage, notamment
l’écriture partielle de D0, la publication de A0 et le contrôle du retour.
Les tests de formes comparent le mode fidèle à l’interpréteur.

Coût différentiel sur fixtures, en instructions hôte par instruction invitée.
La boucle MD avec BSR et RTS passe de 29,52 à 28,50 (−3,46 %).
La boucle Neo Geo sans appel passe de 21,61 à 21,45 (−0,74 %).
Ces écarts comparent les deux modes complets et ne permettent pas
d’attribuer séparément le gain à chaque modification.

`m68k_flow` passe en 354,04 s avec 54 comparaisons `deepeel desync`
contre `--interp` sur les graines 68000 et 68001. La récursion, la limite
de profondeur, les IRQ, les retours modifiés et les reprises après repli
restent couverts. Révision m0boy publiée pour M4, `e32a0470`.

Temps CPU hôte sur 2 000 trames, médiane de neuf passages par mode sur
le même cœur, ordre inversé à chaque passage. Depuis `build/m4-bench`,
avec `SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy`, répéter pour
`s=""` puis `s="_port"` en alternant l’ordre.

```sh
taskset -c 4 perf stat -x, -e task-clock "md$s/p128/build/md_pc" --frames 2000
taskset -c 4 perf stat -x, -e task-clock "neogeo68k$s/p_compute/build/neogeo_host" "neogeo68k$s/ng_compute.zip" --frames 2000
```

| Fixture | Fidèle | Portage | Variation |
|---|---:|---:|---:|
| MD K=128 | 124,82 ms | 123,93 ms | −0,71 % |
| Neo Geo compute | 239,28 ms | 230,58 ms | −3,64 % |

Sur MD, 296 003 puis 60 002 entrées natives et aucun repli. Les empreintes
d’exécution, d’image et de son coïncident. Sur Neo Geo, même empreinte
d’état et 57 957 322 instructions invitées dans les deux modes. Ces temps
incluent le démarrage et le reste de la machine. Le faible écart MD est à
interpréter avec prudence. Ces mesures sur cet hôte ne prédisent pas le
gain sur un jeu complet.

## 29 décembre 2026 — M5, son Saturn

- memscan 2701e353, m0boy e32a0470 → 2c3c594e. Le cœur reconnaissait déjà les attentes après observation.
- Pour `BRA.S -2` en RAM vive, le PC reste fixe et la branche ne touche aucun registre SCSP.
  La tranche finit au plus tard au prochain échantillon, avec le dépassement de la dernière instruction entière.
- `cmake --build build/m4-unit --target saturn_sound_test saturn_sound_cpu_test -j4`, puis
  `SATURN_WAKE_TRACE=$PWD/build/wait.bin ctest --test-dir build/m4-unit -R '^saturn_sound'` donnent 2/2.
- `SATURN_SND_COUNTED=1 SATURN_WAKE_TRACE=$PWD/build/count.bin build/m4-unit/bin/saturn_sound_cpu_test` passe.
- `python3 tests/saturn_sound_desync.py build/deepeel build/count.bin build/wait.bin` confirme 80/80 points identiques
  (état CPU, SCSP, pile IRQ et PCM non nul). Réveil par IRQ échantillon niveau 1, aucun film rejoué.

## 29 décembre 2026 — M5, Mega Drive

- memscan 92f5e428, m0boy 2c3c594e → 0841335c. Le générateur regroupe les tours de `BRA.S -2` en ROM fixe.
- Aucun accès de données. Le VDP borne la tranche, le DMA et le Z80 interviennent hors tranche.
  La dernière branche de 10 cycles reste exécutée, y compris si une IRQ impose une seule instruction.
- `cmake --build build/m4-unit --target test_megadrive_full_bus -j4` puis
  `MD_M68K_COUNTED=1 MD_WAKE_TRACE=build/mdcount.bin build/m4-unit/bin/test_megadrive_full_bus` et
  `MD_WAKE_TRACE=build/mdwait.bin build/m4-unit/bin/test_megadrive_full_bus` passent sans repli.
- `python3 tests/md_wake_desync.py build/deepeel build/mdcount.bin build/mdwait.bin` confirme 4/4 trames
  identiques (réveils V-int, horloges, empreintes CPU/mémoire, PCM PSG non nul). Aucun film rejoué.

## 29 décembre 2026 — M5, Neo Geo

- memscan bba265ba, m0boy 0841335c → d06c1d85. Après un premier `BRA.S -2` natif en ROM P fixe hors vecteurs,
  la tranche de `main_execute` borne les tours entiers au premier événement, rechargement raster compris.
  Seules les écritures peuvent changer la banque ou envoyer une commande son. Elles terminent la tranche.
- `cmake -S ../m0boy -B build/m4-unit` puis `cmake --build build/m4-unit --target test_ng_wake -j4`.
  Ajout de l’entrée RTE à la fixture après un premier repli. Aucun repli 68000 ensuite.
- `NG_M68K_COUNTED=1 NG_WAKE_TRACE=build/ngcount.bin build/m4-unit/bin/test_ng_wake` et
  `NG_WAKE_TRACE=build/ngwait.bin build/m4-unit/bin/test_ng_wake` passent.
- `python3 tests/ng_wake_desync.py build/deepeel build/ngcount.bin build/ngwait.bin` confirme 4/4 trames
  identiques (4 IRQ raster, 3 V-blank, empreinte machine et PCM SSG non nul). Aucun film rejoué.

## 29 décembre 2026 — M3, localisation sur Top Hunter

- memscan 3f396fa1, m0boy d06c1d85 inchangé. `--dsy-boot` Neo Geo HLE attend Start et conserve
  la numérotation machine après le démarrage synthétique, sauf reprise d’état pour la numérotation.
- `cmake --build build --target deepeel -j8` puis
  `python3 tests/neogeo_boot_desync.py build/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3boot`.
- BIOS euro 9036d879 contre HLE euro, sans TAS. `deepeel desync` confirme les entrées identiques f282–290.
- Dès f282, PC différent et 60 octets de WRAM différents, premier à $10F2A1 (C1 contre 00).
  Image identique f282–284 puis 203664 octets différents f285. Test en échec attendu, cause encore inconnue.

## 29 décembre 2026 — M3, retour de la requête 0

- memscan dc650358, m0boy d06c1d85 inchangé. `cmake --build build --target deepeel -j6`.
- Top Hunter euro sans TAS, `--dsy-events --dsy-boot 282`, début réel f279, HLE f282.
  `deepeel desync` confirme les entrées identiques à la seule frontière commune f282.
- `desync events --with-pc` associe l’EXEC de fin d’instruction au même cycle. Le PC précédent
  désignait à tort la branche $C11416. Vérifié sur output/m3boot/{re,he}.dsy.
- Après $C00444, le BIOS écrit FF à $10FEE1 depuis $C112D2 f281, puis 01 à $10FD81
  depuis $C113D2 f282 (cycle 57088424). H_RETURN gare le HLE à $C1FF00, requête toujours 0.
- Reste à corriger ce chemin et à mesurer son effet sur l’image f285.

## 29 décembre 2026 — M3, sélection de la requête 1

- memscan 247c3f27, m0boy d06c1d85 → 0747f60b. H_RETURN exécute $C112D2 une fois
  pour la requête 0 en mode attente. Échéance initiale conservée et lancement direct inchangé.
- `cmake --build build-nolto --target deepeel -j8`, puis sans TAS
  `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3fix`.
- `desync timeline --domain wram --extract 0xfd81` et entrées identiques f282–290.
  `desync events --with-pc --device main --address 0x10fd81` donne $C113D2 cycle 57088420 contre 57088424.
- Test encore en échec. PC $C1871A contre $C18714 f282, WRAM identique f282–283 puis 115 octets
  différents f284 dès $10F2F4. Image différente f285 (203664 octets). Examiner le logo.

## 29 décembre 2026 — M3, localisation du saut du menu

- memscan 6be0f851, m0boy 0747f60b. Top Hunter sans TAS, euro et HLE dans output/m3logo.
- `DEEPEEL_DSY_FROM=282 DEEPEEL_DSY_STRIDE=1`, `--dsy-events --dsy-boot 285 CAPTURE`.
- `cmake --build build-nolto --target deepeel -j8`, puis `desync events real.dsy --compare-bios hle.dsy --first-frame 283 --max 6`.
- Premier opcode par PC BIOS commun et par trame. 17 comparaisons, retour 1. Référence contre elle-même, 1 004 comparaisons, retour 0.
- $C00438 est le piège H_INT1 attendu. À $C17E66 f284, BIOS $4BF9 cycle 57368586, HLE $4EF9 cycle 57364656.
- `desync events --exec --device main --first-frame 284 --max 50000` confirme le saut vers $000122 au lieu du menu. Correction à suivre.

## 29 décembre 2026 — M3, initialisation du logo

- memscan b66d9d6e, m0boy 0747f60b → ade53f2b. Interception de $C17E66 en attente, requête 1.
- Effacement des palettes, routines invitées FIX et sprites, tables d’animation et première palette. Lancement direct conservé dans le code.
- `cmake --build build-nolto --target deepeel -j8`, puis `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3phase`.
- Premier essai output/m3clear, 46 octets WRAM différents f284. Correction des deux tableaux de 18 mots.
- `desync events output/m3logo/real.dsy --first-frame 284 --write-runs --max 50000` confirme les bornes $10FC90–B3 et $10FCB4–D7.
- Entrées identiques sur 9 trames, PC différent dès f282. WRAM identique jusqu’à f284, 16 octets différents f285.
- Image f285, 624 octets différents contre 203664. Test encore en échec. Temps estimé, motifs et animation à poursuivre.

## 29 décembre 2026 — M3, messages vidéo du logo

- memscan 5662970a, m0boy ade53f2b → e9ab4932. Listes MESS_OUT synthétiques, registres IRQ et premier tick impair.
- `cmake --build build-nolto --target deepeel -j8`, puis `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3blank`.
- Premier essai output/m3msg, 1 776 octets image différents. Tuile vide de la cartouche au lieu de zéro, retour à 624 f285.
- `desync events CAPTURE --video-transfers --first-frame 285` sur output/m3logo/real.dsy et output/m3blank/he.dsy.
- Trois lignes FIX et trois transferts de contrôle des sprites, mêmes adresses, pas, longueurs et sommes. `desync --domain vram` donne 116 octets différents f284 dès +$0104 contre 4 606 avant.
- Entrées identiques f282–290, WRAM identique f282–285 puis 29 octets différents f286. Test en échec, PC différent dès f282.

## 29 décembre 2026 — M3, origine des pixels différents à f285

- memscan 0f8abd7d, m0boy e9ab4932 inchangé. `cmake --build build-nolto --target deepeel -j8`.
- `desync events output/m3logo/real.dsy --first-frame 285 --compare-sprites output/m3blank/he.dsy`, rapport output/m3blank/sprite-report.txt.
- `--sprite-fetches` relie lectures VRAM et plans C, zoom et palette finale. Même indice de palette partagé avec FIX indiscernable, contraste mesuré sur les lignes où le fond est lu.
- 72 cellules lues de chaque côté. BIOS, 43 non vides et 40 contrastées sur 224 lignes analysées. HLE, toutes transparentes.
- 208 pixels différents, tous aux coordonnées contrastées des sprites, retour 1. Référence contre elle-même, 0 écart, retour 0.
- `--compare-bios` retrouve le piège $C00438. Aucun changement de rendu dans cette étape de diagnostic.

### 29 décembre 2026 — M3, sélection des tuiles du logo
- m0boy 3067a25e, deepeel ba1a6921. Desync sur output/m3blank, domaine vram, --show 116.
- Deux bandes en miroir, rangées de 14, 15, 15 et 14 tuiles depuis la page de la cartouche.
- cmake --build build-nolto --target deepeel -j8 puis tests/neogeo_boot_desync.py vers output/m3tiles.
- WRAM f284 et f285 inchangée à zéro écart. VRAM f284 de 116 à 0, image f285 de 624 à 0 octet.
- Premier écart WRAM f286 (29 octets), puis VRAM f287 (20) et image f287 (1 302). Prochain tick pair.

### 29 décembre 2026 — M3, zoom initial
- m0boy d18bfd62. Desync events --exec et --writes --with-pc sur output/m3tick/{re,end}.dsy.
- Tous les deux ticks, 18 colonnes élargies d’un pixel et origine décalée de 9 pixels. Phase 2 à f314.
- Commande sonore conditionnelle au tick 5, sortie audio non vérifiée.
- cmake --build build-nolto --target deepeel -j8 puis tests/neogeo_boot_desync.py vers output/m3phase1.
- Test étendu à la VRAM et à f315. VRAM et image identiques sur 34 trames (f287 auparavant 20 et 1 302 octets).
- WRAM f286 de 29 à 1 octet (+f2fb, PC empilé). PC divergent dès f282, test global en échec.
- Isoler la chronologie de l’IRQ avant la phase 2.

### 29 décembre 2026 — M3, synchronisation IRQ1
- m0boy c821d610. Desync events --exec sur output/m3irq et output/m3early (HLE avec NG_BOOT_NOFRAME=1).
- À $C17E66 f284, retard initial mesuré de 124 cycles, ancienne estimation de 3 930 cycles dépassée.
- MESS_OUT poursuit les transferts contigus. Installation du logo mesurée à 44 210 cycles, 5 223 instructions.
- Entrée euro $122 de 56 756 140 à 56 756 274 cycles. Autres variantes inchangées pour cette entrée.
- cmake --build build-nolto --target deepeel -j8 puis tests/neogeo_boot_desync.py vers output/m3entry.
- PC et WRAM identiques f282–314, VRAM et image f282–315. Échec f315, PC et 3 octets WRAM, phase 2.

### 29 décembre 2026 — M3, maintien du logo en phase 2
- m0boy 41284781. Desync events --exec et --writes --with-pc sur output/m3hold/real.dsy.
- Décompte de 10 à 0, 188 cycles par passage puis 202 à la transition f324. D0 conserve l’index de dispatch.
- cmake --build build-nolto --target deepeel -j8 puis tests/neogeo_boot_desync.py vers output/m3phase2.
- PC et WRAM identiques f282–324. Entrées, VRAM et image identiques sur les 45 trames f282–326.
- Échec dès f325, 2 octets PC et 3 WRAM. Prochaine phase à $C18082.

### 29 décembre 2026 — M3, phase 3
- m0boy a490ed99, réduction verticale tous les deux VBlank et palette différée.
- deepeel desync events --writes --with-pc sur output/m3fade/real.dsy et m3pal/hle.dsy.
- Premier essai f329, 693 octets image différents, gris corrigé. Écritures palette HLE groupées en début de routine.
- python3 tests/neogeo_boot_desync.py avec build-nolto/deepeel et Top Hunter euro, output/m3phase3b.
- Cinq domaines identiques f282–356. À f357 PC 2 octets, WRAM 4 (+fcdd), VRAM et image identiques jusqu’à f358.
- Suite : phase 4 à $C180DC.

### 29 décembre 2026 — M3, phase 4
- m0boy 8b7ba8c7, zoom vertical commun aux deux bandeaux, inversion du contraste.
- deepeel desync events --writes --with-pc et --exec sur output/m3grow/real.dsy.
- python3 tests/neogeo_boot_desync.py avec build-nolto/deepeel et Top Hunter euro, output/m3phase4.
- Cinq domaines identiques f282–388. VRAM identique jusqu’à f390.
- f389 PC 2 octets, WRAM 4 (+fcdd), image 193443 (+0020). Phase 5 à $C1811A, palette 31 à appliquer.

### 29 décembre 2026 — M3, phase 5
- m0boy 4f356a30, palette différée partagée et 32 colonnes de deux tuiles FIX via MESS_OUT.
- deepeel desync events --writes --with-pc et --exec sur output/{m3grow,m3fix,m3fixend,m3fixlast}/real.dsy.
- python3 tests/neogeo_boot_desync.py avec build-nolto/deepeel et Top Hunter euro, output/m3phase5.
- Image f389 de 193443 octets différents à zéro. Cinq domaines identiques f282–516.
- f517 PC 2 octets, WRAM 6 (+fcdd). VRAM et image identiques jusqu’à f518. Suite à $C18194.

### 29 décembre 2026 — M3, phase 6
- m0boy 7e45f8cd, décompte commun aux phases 2 et 6, remise à zéro de l’index de palette à f536.
- deepeel desync events --writes --with-pc et --exec sur output/m3hold6/real.dsy, 234 cycles et 18 instructions à f536.
- python3 tests/neogeo_boot_desync.py avec build-nolto/deepeel et Top Hunter euro, output/m3phase6.
- Cinq domaines identiques f282–536. VRAM et image identiques jusqu’à f538.
- f537 PC 2 octets, WRAM 3 (+fcdd). Suite à $C181AE.

### 29 décembre 2026 — M3, phase 7
- m0boy 89d17e9a, reflet bleu et écriture FIX à f568.
- deepeel desync events --writes --with-pc et --exec sur output/m3color/real.dsy.
- python3 tests/neogeo_boot_desync.py avec build-nolto/deepeel et Top Hunter euro, output/m3phase7 puis m3phase7b.
- Pic rouge corrigé à f557 (3818 octets image puis zéro). Cinq domaines identiques f282–568.
- f569 PC 2 octets, WRAM 4 (+fcdd), image 2004 (+32c00). VRAM identique jusqu’à f570.
- Suite à $C18208, dernière palette à appliquer à f569.

### 29 décembre 2026 — M3, phase 8 du logo Neo Geo
- m0boy 89d17e9a → 42ffb39f. Palette différée commune et décompte de 180 trames, sortie vers SYSTEM_RETURN.
- desync events --exec et --writes --with-pc sur output/m3hold8/real.dsy. Dernier tour f748, 240 cycles et 20 instructions.
- cmake --build build-nolto --target deepeel -j8 puis python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3phase8
- À f569, écarts PC 2 → 0, WRAM 4 → 0, VRAM 0 → 0, image 2004 → 0 octets. Cinq domaines identiques f282–748.
- Contrôle étendu en échec. WRAM f749 15 octets (+f2ec), PC f750 2 et VRAM 239 (+e040). Image et entrées identiques f282–750.
- Prochaine étape, comparer la purge après le logo à partir de $C18462.

### 29 décembre 2026 — publication de la phase 8, table aléatoire

Les commits de M3 restés locaux sont publiés. `neogeo_credits` échouait depuis « Initialise la phase logo du menu
Neo Geo en attente » : le test ne simulait qu’un retour au système, il en faut deux depuis que le premier passe par
le processeur émulé. La table `$C04200` n’est plus celle de SNK (mélange à graine fixe), sauf quand une image de
BIOS est chargée ; `neogeo_tables` le vérifie. Huit tests Neo Geo et `m68k_flow` compris passent.

### 29 décembre 2026 — M6, premier bloc : la purge `$C18462`

`purge_code` est supprimé de l’image HLE ; `$C18462` est servi en C, pour l’appel par la table (`$C004D4`) comme pour
l’appel direct du lancement. `neogeo_boot_desync.py` (Top Hunter) donne la même comparaison avant et après, et les
huit tests Neo Geo et 68000 passent. L’écart de VRAM à la trame 750 (239) n’est pas modifié : il reste à traiter.

### 29 décembre 2026 — M6 : les deux attentes

`wait_code` et `delay_184ec` sont supprimés. `bios_routine` les sert en C, une instruction par appel, avec la même
pile, les mêmes drapeaux et les mêmes temps : les interruptions tombent au même endroit. C’est la méthode à suivre
pour le code appelé par le jeu ou interruptible. `neogeo_boot_desync.py` donne la même comparaison avant et après ;
huit tests Neo Geo et 68000 passent.

### 29 décembre 2026 — M6 : le bloc vidéo

`vram_clear_code`, `fix_clear_code`, `vram_fill_loop`, `vram_fill_code` et `logo_clear` (196 octets) sont supprimés.
`bios_video()` sert `$C13A3C`, FIX_CLEAR `$C1835E`, LSP_1ST `$C1839A`, la boucle `$C18392` et les deux `jsr` du logo
`$C17F62`, une instruction par appel : registres, drapeaux de `addq`/`subq`, pile des `jsr`, port VRAM, cycles.
Deux erreurs corrigées avant le résultat : une adresse suivante à `pc + 2` par défaut (fausse dès qu’un mot
d’extension suit ; `NG_HLE_TRACE=1` la montre, `no hook` à `pc=c13a64`) et un index passé à
`ng_bios_hle_video_write`, qui attend le décalage du registre (0, 2, 4). `neogeo_boot_desync.py` redonne la même
comparaison avant et après (469 trames, écart de M3 inchangé). Entre les deux captures HLE, tous les blocs sont
identiques sauf `opcode` de `m68k_regs` (dernier opcode réellement interprété). Sept tests `neogeo|^ng_|m68k_flow`
passent après un `ninja` complet : un `m0recomp` non relié avait fait échouer `m68k_flow` une première fois.

### 29 décembre 2026 — M6 : le bloc son

`sound_11f94` (126 octets) est supprimé. `bios_sound()` sert `$C11F94` (publication d’une commande : sauvegarde
`$D00108`, verrous `$380021`, `$3A001B`, `$3A0013`) et `$C11FB2` (attente de la réponse `$320000`, boucle de huit,
chien de garde, appel du délai `$C184EC`), une instruction par appel ; `ng_bios_hle_peek` (neogeo.c) lit le bus carte
avec l’observateur silencieux, comme `ng_poke`. Écrit par un agent, arrêté par la limite d’usage avec une divergence à
la trame 282 : le `bsr.w $C184EC` poussait `pc + 6` au lieu de `pc + 4` et le retour tombait dans les zéros de l’image.
Corrigé, avec les deux `move …,sr` qui relisent A7 quand le bit S bascule. Le trace `NG_HLE_TRACE` à 290 trames est
identique cycle par cycle (130 903 lectures du BIOS), `neogeo_boot_desync.py` redonne la même comparaison avant et
après (écart de M3 inchangé), les seize domaines HLE/HLE sont identiques, six tests `neogeo|^ng_` passent.

### 29 décembre 2026 — M6 : l’en-tête de cartouche

`scan_121d6`, `header_122d8` et `header_12322` (412 octets) sont supprimés. `bios_cart_header()` les sert, une
instruction par appel, avec `hle_bus_read`/`hle_bus_write` (WRAM et sauvegarde en direct, le reste par
`ng_bios_hle_peek`/`ng_poke`) et la table d’appel `$C124E6` en constante C. Écrit par un agent (GLM-5.4, raisonnement
faible) : trace à 290 trames identique cycle par cycle (130 903 lectures), `neogeo_boot_desync.py` identique avant et
après (écart de M3 inchangé), quinze domaines HLE/HLE identiques, six tests `neogeo|^ng_` passent. L’analyse de
joignabilité (agent GLM-5.3-Flash) établit que les six tables `credit_*` jamais exécutées sont masquées par des
interceptions en C (jamais lues), et que `menu_111ea` et `handoff_11286` ne sont pas atteintes à cause du trou de M3
(`$C11432`, `$C1149A` absents de l’image : le vrai BIOS y exécute des gestionnaires, la HLE des zéros).

### 29 décembre 2026 — M6 : le lancement (1/2)

`handoff_code`, `dispatch_call`, `dispatch_table` et `dispatch_11396` (336 octets) sont supprimés. `bios_handoff()`
sert `$C112D2` (le hand-off : palette effacée par huit `movem.l` en pré-décrément, purge `$C18462`, appels
`bios_video`), `dispatch_call` (la table de lancement devient `launch_dispatch_table`, les sept entrées du vrai BIOS)
et `$C11396`, une instruction par appel. Écrit par un agent (GLM-5.4, raisonnement faible) ; son trace à 290 trames a
pris un `bmi` codé `vc`. Trace identique cycle par cycle, `neogeo_boot_desync.py` identique avant et après, quinze
domaines HLE/HLE identiques, six tests passent. Observation : l'interpréteur 68000 ne touche que Z sur un `bclr`
statique en mémoire, le vrai processeur met aussi N, V et C à 0 (sans effet ici).

## 29 décembre 2026 — M3, demande de lancement 1

- Reprise du bloc de GLM dans m0boy `1c29444b` sur deepeel `d2f671fb`. `bios_relaunch` sert $C11432, la commande son et la sauvegarde instruction par instruction.
- `ninja -C build-nolto` puis `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3resume/check` : dix domaines identiques de 282 à 800.
- Contrôle complémentaire de 801 à 1500 avant rebase : entrées, PC principal, WRAM, VRAM et image identiques.
- `deepeel desync events --exec --device main` sur les captures BIOS et HLE : trame 749, mêmes cycles à $C11432 (151735512), $C111EA (151743204) et $C11286 (151743324).
- $C1149A absent de cette fenêtre. Les écarts de GLM dès 282 (clocks, lspc, sram, zram, z80_regs) restent hors du test.
- CTest ciblé après reconstruction : six succès, m68k_flow interrompu à la limite globale de 295 s, sans verdict.

## 29 décembre 2026 — M6, lancement 2/2

- m0boy `f1a750b1`, deepeel sur `c23e6924`. `bios_launch_return` remplace quatre blocs et leur table, soit 216 octets retirés de l’image HLE ($C11142, $C11168, $C11174, $C111A0, $C17E26).
- Le tableau de $C11174 omettait le déplacement du branchement $C1119C. La cible $C11286 est confirmée dans le BIOS euro.
- `ninja -C build-nolto` et `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m6launch/after` : sortie identique à before, dix domaines concordent avec le BIOS de 282 à 800.
- `deepeel desync` entre les deux hle.dsy : quinze domaines inchangés, y compris les cinq déjà divergents du BIOS.
- `ctest --test-dir build-nolto -R '^neogeo_launch$'` passe. Trois requêtes, trois valeurs de $114, deux issues du contrôle de slot, liste du menu et pile. Le test s’arrête à l’entrée de $C11612.
- Suite ciblée CTest (neogeo, ^ng_, m68k_flow) lancée avant ajout du nouveau test : six succès, m68k_flow sans verdict après 295 s.

## 29 décembre 2026 — M6, menu et transfert au jeu

- deepeel `f5bb3e85`, m0boy `f1a750b1` → `b97cfc94`. Retrait des 230 octets de `menu_111ea` et `handoff_11286`.
- `bios_launch_return` traite le message, la boucle VBlank et le passage aux vecteurs cartouche instruction par instruction.
- Avant et après `ninja -C build-nolto`, lancement de `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m6`.
- Sorties identiques avec `cmp`, dix domaines concordants sur les 519 trames de 282 à 800. Le scénario ne garantit pas chaque branche du menu.
- `ctest --test-dir build-nolto -R 'neogeo|^ng_|m68k_flow'` : quatre premiers tests réussis, arrêt pendant m68k_flow après cinq minutes. Doublon accidentel également arrêté. Quatre résultats restent à vérifier.

## 29 décembre 2026 — M6, crédits

- deepeel `9ce1f092`, m0boy `290c4d65` → `77fffc42`. Retrait des 166 octets de `credit_apply` et `credit_1183c`.
- SYSTEM_IO traite ces routines en C. Après le rappel $128, le crochet $C11752 restaure la pile externe sans exécuter $C116AE.
- `neogeo_credits` vérifie le retour au jeu avec et sans rappel, dont la trace de $C116B2 sur la pile. Lecture des adresses en deux mots de 16 bits.
- Avant et après `ninja -C build-nolto`, `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m6` donne dix domaines identiques de 282 à 800, sorties comparées par `cmp`.
- Limite préexistante à vérifier avec un oracle dédié : dans `bios_system_io`, le saut depuis le test de $FEE0 vers `c118ae` saute l’initialisation de `bdd` et `c118b8` publie toujours 6, même pour les demandes 4 et 5. Comportement inchangé.
- `ctest --test-dir build-nolto -R 'neogeo|^ng_'` : six succès et `neogeo_credits` réussi à la relance ciblée après correction du test. Les quatre appels de `m68k_flow.check` en parallèle (md et neogeo, graines 68000 et 68001) réussissent sous 290 s. Coût natif mesuré par bench_neogeo68k : 21,50.

## 29 décembre 2026 — M6, blocs masqués des crédits

- deepeel `f6d43365`, m0boy `6920e25b` → `b7915268`. Retrait des six tableaux et de leurs copies dans `synth_rom()`.
- Les tableaux contenaient 274 octets au total, au lieu des 430 indiqués dans le plan.
- Avant et après `ninja -C build-nolto`, exécution de `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m6`.
- `diff -u output/m6-{before,after}.log` vide. Les dix domaines concordent sur 519 trames (282 à 800).
- `ctest --test-dir build-nolto -R "neogeo|^ng_|m68k_flow"` donne sept succès. Arrêt volontaire de `m68k_flow` à 299,80 s sur Neo Geo 68001, verdict incomplet.

## 29 décembre 2026 — M6, garde du BIOS synthétique

- deepeel `c5cbc30e`, m0boy `e57df545` inchangé. Le programme C émet l’image HLE, Python lit le ZIP euro en mémoire.
- `ninja -C build-nolto test_neogeo_bios_bytes` puis `ctest --test-dir build-nolto -R '^neogeo_'` donnent quatre succès.
- Archive absente, code 77. Une injection en mémoire de 16 octets de $C11752 à $C10001 est détectée aux deux adresses.
- Cinq positions synthétiques détectées, dont la dernière fenêtre et trois tables modifiées. Le témoin de 15 octets passe.
- `timeout 299 python3 tests/m68k_flow.py "$PWD/build-nolto/deepeel" "$PWD/build-nolto/bin/m0recomp" "$PWD/build-nolto/tests/m68k_flow" GRAINE` réussit séparément pour 68000 et 68001.

## 29 décembre 2026 — M3, demande 2

- deepeel `f07ecc84`, m0boy `42f1bb83` → `b551dc36`. Top Hunter neutre, BIOS euro, sans film.
- `DEEPEEL_DSY_FROM=4295`, `--dsy-boot 4298`, `--dsy-events` et `desync events --exec` sur `output/m3req/{real,before,fixed}.dsy`.
- À $C00444 le HLE repartait à $C1FF00. Retour à $C112D2 rétabli, demande 2 et recherche du prochain emplacement peuplé en C.
- Trame 4296, $C1149A à $C11142 inclus, 3 919 PC et cycles relatifs identiques sur 44 316 cycles. Retard initial inchangé de 16 cycles.
- Image, palette et board concordent de 4295 à 4298. Écart WRAM antérieur à 3054 (+$5BE0), main_pc et VRAM à 3061, image à 3066.
- `ninja -C build-nolto`, `ctest --test-dir build-nolto -R '^neogeo_|^cov_loop_neogeo$'` (5/5), `tests/neogeo_boot_desync.py` (10 domaines identiques, 282 à 800).

## 29 décembre 2026 — M3, première divergence WRAM à 3054

- memscan `3e67d875`, m0boy `b551dc36`, Top Hunter neutre euro, SDL dummy.
- `DEEPEEL_DSY_FROM=3053`, `--dsy-boot 3054`, `--dsy-events`, sorties `output/m3req/{ref,hle}3054.dsy`.
- `deepeel desync events CAPTURE --writes --with-pc --address 0x105be0` donne $04DEF2 au cycle 619086348 des deux côtés.
- `--all --with-pc --device main --max 100000` montre $002482 lisant $C04200 au cycle 619086260 ($EF contre $36), puis quatre autres indices. Les cinq écritures divergent.
- Le HLE sait déjà reprendre la permutation du BIOS fourni. Avec `--bios-key euro --bios BIOS --bios-hle euro`, les dix domaines concordent de 3053 à 4298 (`output/m3req/shared{ref,hle}.dsy`).
- `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3rng --shared-rng` donne dix domaines identiques sur 4 017 trames. Sans option dans `output/m3rng-short`, dix sur 519 trames.

## 29 décembre 2026 — M3, cycles du retour à table commune

- memscan `0ac25088`, m0boy `b551dc36`. Top Hunter neutre euro, SDL dummy, BIOS fourni aux deux modes.
- `DEEPEEL_DSY_FROM=4295`, `--dsy-boot 4298`, `--dsy-events`, sorties `output/m3req/{ref,hle}4298.dsy`.
- `desync events CAPTURE --exec --address 0xc00444 --address 0xc112d2 --address 0xc11142` donne respectivement 870634586, 870634598 et 870941112 des deux côtés.
- `ninja -C build-nolto -j8 deepeel`. Nouvelle option `--compare-bios-cycles` vérifiée sur les témoins real/fixed (+16 à $C00444) et ref4298 contre lui-même (1 461 concordances).
- ref4298/hle4298 donne 10 écarts sur 340 premiers passages communs, tous à 4296 dans $C184F4–$C1850C. Aucun sur les 12 de 4295 ni les 57 de 4297–4298.
- `--compare-bios --max 1` signale toujours les opcodes différents à $C0044A au même cycle.

## 29 décembre 2026 — M3, sortie du délai à 4296

- memscan `939f9754`, m0boy `b551dc36`, captures Top Hunter euro `output/m3req/{ref,hle}4298.dsy`.
- `desync events CAPTURE --exec --first-frame 4296 --last-frame 4296 --address 0xc00438 --address 0x000f0a --address 0xc184f4` montre deux passages supplémentaires dans SYSTEM_INT1 côté oracle. Le HLE appelle directement service_int1.
- Entrée commune à 870801576, reprise à 870805364. Dernier $C1850C à 870934386 puis $C1200A à 870934402 des deux côtés.
- `ninja -C build-nolto -j8 deepeel`. `desync events A --compare-bios-last-cycles B` valide les 340 derniers passages communs par trame. Les dix écarts de premiers passages restent détectés.
- Témoin négatif real/fixed, code 1, +16 cycles à $C1871A à 4295. Aucun ajustement du délai.
- `desync output/m3rng/{real,hle}.dsy --domain lspc --show 2` isole anim_timer à 282 pour la suite.

## 29 décembre 2026 — M3, phase vidéo à froid

- memscan `6ce9243a`, m0boy `b551dc36` puis `91e2c8cb`, Top Hunter neutre euro, SDL dummy.
- `DEEPEEL_DSY_FROM=1`, `--dsy-boot 282 --dsy-events`, sorties `output/m3req/{ref,hle}282.dsy`. Le HLE commence à 282, impossible de comparer les trames antérieures deux à deux.
- `desync events output/m3req/ref282.dsy --writes --address 0x3c0006 --with-pc` donne $4000 au cycle 64 puis deux fois à 281. Période 65, 280 mises à jour à l’entrée, compteur 45 au lieu de 46. Redémarrage à chaud inchangé.
- `ninja -C build-nolto -j8`, puis `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3anim` valide onze domaines dont lspc sur 519 trames.
- `desync output/m3rng/real.dsy output/m3req/anim4298.dsy --domain lspc` et les dix autres domaines concordent sur 4 017 trames avec table commune.
- `ctest --test-dir build-nolto -R "neogeo|^ng_|m68k_flow"` en cours au point de reprise, cinq tests réussis, m68k_flow sur la seconde graine. Vérifier `output/m3req/anim-ctest.log`.

## 29 décembre 2026 — M3, historique SRAM du port pièces et horloge

- memscan `a0f52635`, m0boy `91e2c8cb` puis `2b336602`. La suite précédente a terminé à 9/9 en 515 s, dont m68k_flow en 391 s.
- `build-nolto/deepeel desync events output/m3req/ref282.dsy --all --first-frame 281 --address 0x320001 --address 0xd00021 --address 0x122 --with-pc` donne $5F au cycle 56753008, $A0 stocké et entrée au cycle 56756274.
- Le démarrage euro à froid échantillonne le port 3266 cycles avant l’entrée. La lecture suivante décale $21 vers $20 et calcule les fronts en $22.
- `ninja -C build-nolto -j8 deepeel test_neogeo_credits test_neogeo_launch`, puis `ctest --test-dir build-nolto -R '^neogeo_(credits|launch)$'` réussit les deux tests.
- `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3sram` valide les douze domaines sur 519 trames.
- `desync output/m3rng/real.dsy output/m3req/sram4298.dsy --domain sram` et les onze autres domaines concordent sur 4 017 trames à table commune. ZRAM à traiter.

## 29 décembre 2026 — M3, son euro à froid

- Avant correction, douze écarts ZRAM et trois octets Z80 à 282 (output/m3sram).
- `build-nolto/deepeel desync events output/m3req/ref282.dsy --writes --address 0x320000` donne 01 à 56036654 et 03 à 56688166. Banques suivies sur $3A000B et $3A001B.
- m0boy `4153277f` exécute le Z80 avec SM1 jusqu’au transfert. Sans SM1, chemin inchangé.
- `ninja -C build-nolto deepeel` puis `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3zlong --shared-rng`.
- Quatorze domaines identiques de 282 à 4298. À 282 restent opcode, m68k_instructions et rtc_serial.command.

## 29 décembre 2026 — M3, RTC série euro à froid

- `build-nolto/deepeel desync events output/m3req/ref282.dsy --writes --address 0x380051 --with-pc` montre le dernier strobe à $C12DB0 au cycle 56023402.
- m0boy `3578f119` conserve la commande 01 après lecture. Autres profils inchangés.
- `ninja -C build-nolto deepeel` puis `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3rtc-short`, puis sortie output/m3rtc-long avec `--shared-rng`.
- 14 domaines identiques sur 519 trames en autonome, 16 sur 4017 avec BIOS partagé, dont rtc et rtc_serial.
- `build-nolto/deepeel desync output/m3rtc-long/{real,hle}.dsy --show 1` à 282 ne relève plus que opcode et m68k_instructions.

## 29 décembre 2026 — M3, opcodes des attentes

- `build-nolto/deepeel desync events output/m3req/ref282.dsy --exec --device main --first-frame 282 --max 100000` et idem hle282. À $C1871A au cycle 57157644, $66F8 contre $4E73.
- m0boy `fe87c4bc` renseigne last_opcode pour les instructions exécutées par bios_routine, sans modifier la ROM synthétique.
- `ninja -C build-nolto deepeel` puis `python3 tests/neogeo_boot_desync.py build-nolto/deepeel ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3op` valide 14 domaines sur 519 trames.
- Même commande avec sortie output/m3opwait et `--wait-only --shared-rng` : 17 domaines dont m68k_regs sur 468 trames. Seul m68k_instructions diffère à 282 avec SM1.
- `desync --domain m68k_regs --from 750` sur les paires output/m3rtc-short et output/m3op confirme le même écart $51C9 contre $4EB9 avant et après.

## 29 décembre 2026 — M3, remplissage vidéo

- `deepeel desync events output/m3fill/real.dsy --exec --device main --first-frame 750 --max 100000` puis hle et fixed. À $C18392 et $C18394, $3080 et $51C9 remplacent $4EB9 aux cycles 152045574 et 152045582.
- m0boy `6be8bc69` renseigne les trois opcodes du remplissage partagé, retour inclus.
- `ninja -C build-nolto deepeel` bloqué par m0boy-tas-compat.patch sur gbl_core.c et gbl_ppu.c. `ninja -C build-nolto m0boy_neogeo_runtime` puis dernière commande de `ninja -t commands deepeel` avec sortie deepeel-m3fill et bibliothèques existantes.
- `python3 tests/neogeo_boot_desync.py build-nolto/deepeel-m3fill ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m3fill/boot` valide 15 domaines sur 519 trames.
- `build-nolto/deepeel-m3fill desync output/m3rtc-long/real.dsy output/m3fill/long.dsy --domain m68k_regs` concorde de 282 à 4297. D7 diffère à 4298 comme avant ($841C côté HLE, mot bas nul côté référence).

## 29 décembre 2026 — M3, D7 du logo
- Base deepeel `d366eb3e`, m0boy `10574603`, correction publiée `e1a1beda`.
- `deepeel desync events output/m3req/ref4298.dsy --exec --device main --first-frame 4298 --max 100000` montre MOVEQ à $C17FF0 puis DBRA à $C17FF4. D7 finit à $0000FFFF.
- `ninja -C build-nolto deepeel` bloqué par m0boy-tas-compat.patch (GB). Cible m0boy_neogeo_runtime reconstruite puis dernière commande de lien Ninja vers deepeel-m3d7 avec les autres bibliothèques existantes.
- Top Hunter euro, table commune, `--dsy-boot 4298` depuis 282. `build-nolto/deepeel-m3d7 desync output/m3rtc-long/real.dsy output/m3d7/hle.dsy --domain m68k_regs --from 282` valide 4 017 trames. Test Python étendu.
- Sans filtre, premier écart à 282 dans clocks+44 (m68k_instructions).

## 29 décembre 2026 — M3, compteur au démarrage
- Bases deepeel `04f78072`, m0boy `e1a1beda`. Correction m0boy `284bd8f3`, euro à froid uniquement.
- `build-nolto/deepeel-m3count desync output/m3rtc-long/real.dsy output/m3d7/hle.dsy --domain clocks --from 282` affiche désormais 6 783 127 − 32 991 = 6 750 136.
- `NG_HLE_TRACE=1 NG_HLE_TRACE_REAL=1 NG_HLE_TRACE_FROM=279 NG_HLE_TRACE_TO=280` confirme 6 750 135 instructions avant le JMP $C112CE à 56 756 264 cycles.
- `ninja -C build-nolto m0boy_neogeo_runtime libdesync` puis lien ciblé comme à l’étape D7. Top Hunter euro, table commune, `--dsy-boot 4298`.
- `build-nolto/deepeel-m3count desync output/m3rtc-long/real.dsy output/m3count/hle.dsy --from 282` sans filtre, 4 017 trames identiques.
- Test clocks ajouté avec BIOS partagé. Sans SM1, zcycle et z80_cycles divergent à 282 (capture auto.dsy).

## 29 décembre 2026 — M3, commande sonore du logo
- Bases deepeel `141b3372`, m0boy `284bd8f3`. `build-nolto/deepeel-m3count desync output/m34500/{real,hle}.dsy` diverge à 4303 (Z80, carte et YM2610).
- `build-nolto/deepeel-m3count desync events output/m34500/events.dsy --writes --address 0x320000 --with-pc` donne $02 à $C1802E au cycle 872229130. Avec `--exec --device main`, entrée $C17E66 au cycle 872228906.
- m0boy `9026627e` rend la main après 224 cycles et 19 instructions avant la commande, puis termine en 64 cycles et 5 instructions.
- `ninja -C build-nolto m0boy_neogeo_runtime` puis lien ciblé vers deepeel-m3sound. `desync output/m34500/{real,fixed}.dsy` valide les 203 trames de 4298 à 4500.
- `python3 tests/neogeo_boot_desync.py build-nolto/deepeel-m3sound ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m34500/boot --shared-rng` valide les 21 domaines sur 4 219 trames.

## 29 décembre 2026 — M3, Top Hunter jusqu’à 5000

Base deepeel `0711cf16`, m0boy `9026627e`. Seule la borne du test avec table commune passe à 5000.
`python3 tests/neogeo_boot_desync.py build-nolto/deepeel-m3sound ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m35000/boot --shared-rng`
Comparaison sans filtre par `deepeel desync`, code 0. Les 21 domaines concordent sur 4 719 trames de 282 à 5000 incluses.
Prochaine comparaison neutre à 5500 avec la même table euro.

## 29 décembre 2026 — M3, Top Hunter jusqu’à 5500

Base deepeel `72df52ee`, m0boy `5c1da5b4`. Borne portée à 5500 avec la table euro commune.
`python3 tests/neogeo_boot_desync.py build-nolto/deepeel-m3sound ../m0boy/roms/neogeo/{tophuntr,neogeo}.zip output/m35500/boot --shared-rng`
`deepeel desync` sans filtre retourne 0. Les 21 domaines concordent sur 5 219 trames de 282 à 5500 incluses.
Prochaine comparaison neutre à 6000.

## 29 décembre 2026 — M3, référence indépendante et exception de privilège

- Bases deepeel `a637d04e`, m0boy `43452e72`. Audit des contrôles 4500 à 5500 : seule la borne du test change.
- Référence : `github.com/SingleStepTests/m68000` (MIT, cœur microcodé de MAME), clonée hors des dépôts.
  `m68k_vectors_test v1` avant correction : 226 190 identiques, 18 293 en autre ordre, 17 411 faux, 55 606 erreurs d'adresse.
- Corrigé dans le cœur commun : vecteur 8, Z au débordement DIVU/DIVS, CHK (drapeaux, 38 ou 40 cycles), BCD,
  `ANDI.L #,Dn` 16, `BTST Dn,#` 10. Profil Gens inchangé. Après : 231 044 identiques, 30 850 en autre ordre, 0 faux.
- `saturn_sound` étendu (utilisateur, tranches 40 et 200) a trouvé l'attente de lecture oubliée sur le privilège en C (38/40).
- Neuf tests 68000 et Saturn son, trois chaînes de bout en bout, `ng_wake`, `megadrive_full_bus`.
  `neogeo_boot_desync.py` identique sur 519 trames et, à table commune, sur 5 219. Aucun film rejoué, aucune ROM MD.
- Construction neuve de deepeel cassée depuis m0boy `6ce2efcf` : `cmake/m0boy-tas-compat.patch` régénéré.

## 29 décembre 2026 — M5, film Mega Drive en natif

- Cœur m0boy `5d50ef65`. Sonic 1 REV00 local. `md_pc --interp --coverage` puis projets fidèle et `--md-port`.
- Attract 3000 trames, puis entrées de 5121M (`deepeel tasdb emu s1.md 60053 --id 5121M` : BizHawk 2.8) converties au
  script `trame masque` de `md_pc --input` (bits Up, Down, Left, Right, A, B, C, Start), 6000 trames.
- `tests/drp_desync.py` : « identical » dans les quatre cas. Entrées natives 4 345 017 et 3 182 708, repli 0.

## 30 décembre 2026 — M3, entrée des interruptions

deepeel `ce038c21`, m0boy `52e2e5b8` → `3ea3515b`. Référence indépendante [Motorola MC68000UM](https://www.nxp.com/docs/en/reference-manual/MC68000UM.pdf), sections 6 et 8.
Dans m0boy, `cc -std=c11 -O2 -Wall -Wextra tests/m68k_runtime_test.c -o build-nolto/m68k_runtime_test && build-nolto/m68k_runtime_test`.
Résultat `m68k runtime: ok`, deux avertissements de signe existants dans ADDX et SUBX.
Les 14 cas vérifient vecteur, SR, piles, six octets empilés, 44 cycles et retour RTE sans écart.
IRQ déjà acceptée, sans contrôle de l’arbitrage ni de l’ordre des accès au bus. Aucun changement du cœur.

## 30 décembre 2026 — M3, classement des écritures

deepeel `d244de3d`, m0boy `3ea3515b` → `82953986`. SingleStepTests/m68000 `64b253116a3de04aaac4346c43680960dc9b67e5`, 127 fichiers v1 lus en mémoire.
Depuis m0boy, `cc -O2 tests/m68k_vectors_test.c -o build-nolto/m68k_vectors_test`, puis `build-nolto/m68k_vectors_test --show 0 DIR_V1`.
317 500 vecteurs, 231 044 identiques, 55 606 erreurs d’adresse à part, 30 850 écarts d’ordre seuls, zéro autre erreur.
21 352 trames (PC bas, SR, PC haut). Le SSP final situe la trame même pour les 45 CHK manqués avec le SSP initial moins six.
9 498 inversions de mots sur ADD, ADDX, AND, CLR, EOR, MOVE, MOVEM, NEG, NEGX, NOT, OR, SUB et SUBX en taille longue.
Aucun autre motif. Le classement vérifie toutes les transactions d’écriture. Le cœur reste inchangé.

## 30 décembre 2026 — M3, trames synchrones

deepeel `1a0a0e99`, m0boy `82953986` → `3260f30e`. Dans `m68k_exception`, PC bas puis SR puis PC haut, arrêt sur faute du bus. Test TRAP des trois adresses. IRQ inchangées.
Après une assertion Ninja, `cmake -S . -B build -DCMAKE_CXX_SCAN_FOR_MODULES=OFF` dans m0boy.
`ninja -C build -j4 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test`.
`build/bin/m68k_vectors_test --show 0 DIR_V1` (même révision SingleStepTests) donne 252 396 identiques, 9 498 inversions, 0 trame en écart, 0 faux, 55 606 erreurs d’adresse à part.
Le premier lancement Neo Geo a chevauché la liaison. Après compilation, `ctest --test-dir build -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` passe 3/3 en 108,84 s.

## 30 décembre 2026 — M3, MOVE.L vers -(An)

deepeel `844605ae`, m0boy `3260f30e` → `fa9d2d63`. Mot faible en premier dans l’interpréteur et le C émis. Test de la source A0 avant décrément et du post-incrément.
Dans m0boy, `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test`.
`build/bin/m68k_vectors_test --show 0 DIR_V1` (SingleStepTests `64b2531`) donne 1 013 MOVE.L identiques hors 1 487 erreurs d’adresse. Les 126 autres fichiers restent inchangés.
Total 252 543 identiques, 9 351 inversions, 0 faux et 55 606 erreurs d’adresse à part.
`ctest --test-dir build -j2 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` passe 3/3 en 59,51 s.

## 30 décembre 2026 — M3, MOVEM.L vers -(An)

deepeel `b1fabf06`, m0boy `c04e8d77` → `31febf10`. Ordre des mots partagé avec MOVE.L. Test de D0/A0 vers -(A0) puis (A1), base initiale incluse.
Dans m0boy, `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test`.
`build/bin/m68k_vectors_test --show 0 DIR_V1` (SingleStepTests `64b2531`) donne 1 304 MOVEM.L identiques hors 1 196 erreurs d’adresse. Les 126 autres fichiers restent inchangés.
Total 252 700 identiques, 9 194 inversions, 0 faux et 55 606 erreurs d’adresse à part.
`ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` passe 3/3 en 55,87 s.

## 30 décembre 2026 — M3, CLR.L en mémoire

Départ deepeel `b0f5b73f`, m0boy `31febf10`. Correctif m0boy `d4061631`. Lecture conservée puis mot bas avant mot haut. Test de (A0)+, des drapeaux et de D0.
Dans m0boy, `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test`.
`build/bin/m68k_vectors_test --show 0 DIR_V1` (SingleStepTests `64b2531`) donne 1 529 CLR.L identiques hors 971 erreurs d’adresse. Les 126 autres fichiers restent inchangés.
Total 253 830 identiques, 8 064 inversions, 0 faux et 55 606 erreurs d’adresse à part.
`ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` passe 3/3 en 55,24 s.

## 30 décembre 2026 — M3, NEG.L, NEGX.L et NOT.L en mémoire

Départ deepeel `fe1ee250`, m0boy `d4061631`. Correctif m0boy `181129f0`. Écriture commune avec CLR.L. Tests du débordement, du zéro cumulatif, de X et du post-incrément.
Dans m0boy, `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test`.
`build/bin/m68k_vectors_test --show 0 DIR_V1` (SingleStepTests `64b2531`) élimine 1 141 écarts NEG.L, 1 152 NEGX.L et 1 066 NOT.L. Les 124 autres fichiers restent inchangés.
Total 257 189 identiques, 4 705 inversions, 0 faux et 55 606 erreurs d’adresse à part.
`ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` passe 3/3 en 55,19 s.

## 30 décembre 2026 — M3, ADD.L, SUB.L, AND.L et OR.L vers la mémoire

Départ deepeel `eec2c4f9`, m0boy `181129f0`. Correctif m0boy `72f62013`. Tests des deux sens, drapeaux et post-incrément.
Dans m0boy, `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test`.
`build/bin/m68k_vectors_test --show 0 DIR_V1` (SingleStepTests `64b2531`) élimine 1 839 écarts avec source Dn puis 906 avec les formes immédiates et rapides. Les 123 autres fichiers restent inchangés.
Total 259 934 identiques, 1 960 inversions (EOR 1 126, ADDX 426, SUBX 408), 0 faux et 55 606 erreurs d’adresse à part.
`ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` passe 3/3 en 55,30 s après le second passage.

## 30 décembre 2026 — M3, EOR.L et EORI.L vers la mémoire

Départ deepeel `cfe5fc20`, m0boy `72f62013`. Correctif m0boy `045916cf`. Tests des deux formes vers (A0)+ et D1, ordre des mots, post-incrément et drapeaux.
Dans m0boy, `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test`.
`build/bin/m68k_vectors_test --show 0 DIR_V1` (SingleStepTests `64b2531`) élimine les 1 126 écarts EOR.L, soit 1 534 identiques hors 966 erreurs d’adresse. Les 126 autres fichiers restent inchangés.
Total 261 060 identiques, 834 inversions (ADDX 426, SUBX 408), 0 faux et 55 606 erreurs d’adresse à part.
`ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` passe 3/3 en 55,07 s.

## 30 décembre 2026 — M3, ADDX.L et SUBX.L en mémoire

Départ deepeel `eab4d2bb`, m0boy `045916cf`. Correctif m0boy `5f97f37f`. Test du double pré-décrément de A0, des drapeaux et de l’ordre des mots.
Dans m0boy, `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test`.
`build/bin/m68k_vectors_test --show 0 DIR_V1` (SingleStepTests `64b2531`) élimine 426 écarts ADDX.L et 408 SUBX.L. Les 125 autres fichiers restent inchangés.
Sur 317 500 vecteurs, 261 894 identiques, 0 inversion, 0 faux et 55 606 erreurs d’adresse à part. Les inversions font désormais échouer le test.
`ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` passe 3/3 en 55,49 s.

### 30 décembre 2026 — M3, premier accès fautif
- Départ deepeel `ec109f3f`, m0boy `5f97f37f`. Test et documentation m0boy `dc95e245`.
- `ninja -C build -j6 m68k_vectors_test` dans m0boy puis `../m0boy/build/bin/m68k_vectors_test --show 0 output/m3-stream`.
- SingleStepTests `64b253116a3de04aaac4346c43680960dc9b67e5`, 127 fichiers en mémoire, bilan dans `output/m3-access.log`.
- Sur 9 064 lectures en espace programme, l’opcode distingue 1 038 opérandes relatifs au PC et 8 026 lectures d’instruction.
- Total du vecteur 3 avec les opérandes inclus dans les 45 134 lectures de données et 2 446 écritures, aucun accès inconnu.
- 0/55 606 conformes pour le vecteur 3 encore à implémenter. Les 261 894 autres concordent, ordre compris.

### 30 décembre 2026 — M3, BRA et Bcc vers une cible impaire
- Départ deepeel `e576a80d`, m0boy `dc95e245`. Changement m0boy `de3221fa`.
- Trame de 14 octets, PC initial + 2, état spécial selon le mode initial, 60 cycles hors attentes.
- `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
- `../m0boy/build/bin/m68k_vectors_test --show 0 output/m3-stream`, SingleStepTests `64b25311`, bilan `output/m3-branch.log`.
- 670/670 erreurs Bcc conformes, ordre compris, 261 894 autres cas hors vecteur 3 inchangés. Restent 54 936 erreurs.
- Le décodeur rejetait les cibles impaires avant émission. Après correction, 1 308 appels à `m68k_branch_error` par fichier C MD et NG.
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` dans m0boy, 3/3 en 55,04 s.

### 30 décembre 2026 — M3, BSR vers une cible impaire
- Départ deepeel `2ebb1396`, m0boy `de3221fa`. Changement m0boy `d190fe2f`.
- BSR empile le retour avant le vecteur 3. La trame contient la cible comme PC, 68 cycles hors attentes.
- `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
- `../m0boy/build/bin/m68k_vectors_test --show 2 output/m3-stream`, SingleStepTests `64b25311`, bilan `output/m3-bsr.log`.
- 1 271/1 271 erreurs BSR conformes, ordre compris. Total vecteur 3 de 1 941/55 606, hors vecteur 3 de 261 894/261 894.
- 87 appels BSR impairs dans chaque fichier C généré. Test des piles utilisateur et superviseur pour les deux déplacements.
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` dans m0boy, 3/3 en 54,98 s.

### 30 décembre 2026 — M3, DBcc vers une cible impaire
- Départ deepeel `5f2f11d8`, m0boy `d190fe2f`. Changement m0boy `81126441`.
- Condition fausse et cible impaire, compteur inchangé, PC empilé après le déplacement, 60 cycles hors attentes.
- `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
- `../m0boy/build/bin/m68k_vectors_test --show 2 output/m3-stream`, SingleStepTests `64b25311`, bilan `output/m3-dbcc.log`.
- 632/632 erreurs DBcc conformes, ordre compris. Total vecteur 3 de 2 573/55 606, hors vecteur 3 de 261 894/261 894.
- Ajout des 16 conditions à cible impaire dans les programmes de test. Chaque fichier C généré contient les 16 appels.
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` dans m0boy, 3/3 en 55,32 s.

### 30 décembre 2026 — M3, JMP vers une cible impaire
- Départ deepeel `d9220899`, m0boy `81126441`. Changement m0boy `df56dbfe`.
- PC initial + 2 et cible sur 32 bits dans la trame. Coût de 58 à 64 cycles hors attentes selon le mode.
- `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
- `../m0boy/build/bin/m68k_vectors_test --show 2 output/m3-stream`, SingleStepTests `64b25311`, bilan `output/m3-jmp.log`.
- 1 228/1 228 erreurs JMP conformes, ordre compris. Total vecteur 3 de 3 801/55 606, hors vecteur 3 de 261 894/261 894.
- Quatre cas ajoutés aux programmes générés, absolus court et long, relatif au PC et déplacement sur A0.
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` dans m0boy, 3/3 en 56,03 s.

### 30 décembre 2026 — M3, JSR vers une cible impaire
- Départ deepeel `21111572`, m0boy `df56dbfe`. Changement m0boy `3c7ad866`.
- JSR détecte la faute avant l’empilement du retour. Le PC de la trame suit les extensions, coût de 58 à 64 cycles hors attentes.
- `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
- `../m0boy/build/bin/m68k_vectors_test --show 2 output/m3-stream`, SingleStepTests `64b25311`, bilan `output/m3-jsr.log`.
- 1 159/1 159 erreurs JSR conformes, ordre compris. Total vecteur 3 de 4 960/55 606, hors vecteur 3 de 261 894/261 894.
- Quatre cas JSR ajoutés aux programmes générés et contrôle de la pile utilisateur en adressage indirect et absolu long.
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` dans m0boy, 3/3 en 55,45 s.

### 30 décembre 2026 — M3, RTS vers une adresse impaire
- Départ deepeel `77e89b00`, m0boy `477df58b`. Correction m0boy `92b07fc8`.
- Interpréteur et C produit dépilent la cible avant le vecteur 3, PC empilé à +2, 66 cycles hors attentes. Le retour direct est réservé aux cibles paires.
- `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
- SingleStepTests `64b25311`, `../m0boy/build/bin/m68k_vectors_test --show 2 output/m3-stream` sur 127 fichiers. RTS passe de 0 à 1 237 exceptions conformes sur 1 237.
- 261 894 cas ordinaires sans écart, 6 197 erreurs d’adresse conformes sur 55 606, ordre compris. Il en reste 49 409.
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` réussit (3/3). Après ajout explicite de RTS absent des formes, les deux tests de formes repassent (2/2). Retour direct du portage non testé séparément.

### 30 décembre 2026 — M3, RTR vers une adresse impaire
- Départ deepeel `11e59030`, m0boy `92b07fc8`. Correction m0boy `da8c138e`.
- Interpréteur et C généré dépilent six octets avant le vecteur 3. La trame conserve le CCR restauré et le PC à +2, pour 70 cycles hors attentes.
- `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy. RTR figure dans les deux fichiers C générés.
- SingleStepTests `64b25311`, `../m0boy/build/bin/m68k_vectors_test --show 2 output/m3-stream` sur 127 fichiers. RTR passe de 0 à 1 215 exceptions conformes sur 1 215.
- 261 894 cas ordinaires sans écart, 7 412 erreurs d’adresse conformes sur 55 606, ordre compris. Il en reste 48 194.
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` réussit (3/3, 55,60 s). Restent les 614 cibles impaires de RTE et les accès de données.

### 30 décembre 2026 — M3, RTE vers une adresse impaire
- Départ deepeel `b8261a98`, m0boy `da8c138e`. Correction m0boy `43180179`.
- Interpréteur et C généré restaurent le SR avant le vecteur 3. La trame sur pile superviseur conserve le mode restauré et le PC à +2, pour 70 cycles hors attentes.
- `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
- SingleStepTests `64b25311`, `../m0boy/build/bin/m68k_vectors_test --show 2 output/m3-stream` sur 127 fichiers. RTE passe de 0 à 614 exceptions conformes sur 614.
- Les 8 026 lectures d’instruction fautives concordent, ordre compris. Le test vérifie désormais toute la catégorie FETCH. Aucun écart sur les 261 894 cas ordinaires.
- Restent 47 580 accès de données fautifs. Prochain groupe proposé pour isoler les lectures sans écriture de résultat, TST.W et TST.L (1 969 cas).
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` réussit (3/3, 58,40 s).

### 30 décembre 2026 — M3, lectures impaires de TST.W et TST.L
- Départ deepeel `fe58054e`, m0boy `43180179`. Correction m0boy `bded3f5e`.
- Trame du vecteur 3 commune aux lectures de données et d’instructions. TST conserve le CCR, le pré-décrément et le post-incrément du mot uniquement.
- Interpréteur et C généré testent l’adresse avant la lecture. Le test unitaire contrôle aussi l’absence de lecture impaire sur le bus.
- `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
- SingleStepTests `64b25311`, `../m0boy/build/bin/m68k_vectors_test --show 4 output/m3-stream` sur 127 fichiers. TST.W passe de 0 à 993 et TST.L de 0 à 976 exceptions conformes, ordre compris.
- 261 894 cas ordinaires et 9 995 exceptions conformes. Restent 45 611 erreurs d’adresse. Prochaine étape, NOT.W/L pour vérifier la lecture avant modification et écriture.
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` réussit (3/3, 56,16 s).

### 30 décembre 2026 — M3, lectures impaires de NOT.W/L
Départ deepeel `38e6f6c7`, m0boy `bded3f5e`. Correction m0boy `d9542420` dans l’interpréteur et le C émis.
Le vecteur 3 précède la lecture et l’écriture. Les cycles excluent les transferts abandonnés.
`ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
`../m0boy/build/bin/m68k_vectors_test --show 4 output/m3-stream` sur SingleStepTests `64b25311` (127 fichiers).
NOT.W 991/991 et NOT.L 1 029/1 029 conformes. Vecteur 3 au total 12 015/55 606, aucun écart sur les 261 894 autres cas.
`ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` dans m0boy, 3/3 réussis.
Suite M3 prévue sur les 1 908 lectures impaires de NEG.W/L.

### 30 décembre 2026 — M3, lectures impaires de NEG.W/L
Départ deepeel `9034d079`, m0boy `d9542420`. Correction m0boy `ac94d0cf` dans l’interpréteur et le C émis.
Le vecteur 3 précède la lecture et l’écriture. Le test contrôle aussi le SR empilé et le post-incrément.
`ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
`../m0boy/build/bin/m68k_vectors_test --show 4 output/m3-stream` sur SingleStepTests `64b25311` (127 fichiers).
NEG.W 957/957 et NEG.L 951/951 conformes. Vecteur 3 au total 13 923/55 606, aucun écart sur les 261 894 autres cas.
`ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` dans m0boy, 3/3 réussis.
Suite M3 prévue sur les 1 920 lectures impaires de NEGX.W/L.

### 30 décembre 2026 — M3, lectures impaires de NEGX.W/L
Départ deepeel `ce1125cc`, m0boy `ac94d0cf`. Correction m0boy `cd790fdc` dans l’interpréteur et le C émis.
Le vecteur 3 précède la lecture et l’écriture. Le test contrôle aussi les bits X et Z du SR empilé et le post-incrément.
`ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
`../m0boy/build/bin/m68k_vectors_test --show 4 output/m3-stream` sur SingleStepTests `64b25311` (127 fichiers).
NEGX.W 963/963 et NEGX.L 957/957 conformes. Vecteur 3 au total 15 843/55 606, aucun écart sur les 261 894 autres cas.
`ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` dans m0boy, 3/3 réussis.
Suite M3 prévue sur les 1 990 lectures impaires de CLR.W/L.

### 30 décembre 2026 — M3, lectures impaires de CLR.W/L
Départ deepeel `0491107e`, m0boy `cd790fdc`. Correction m0boy `1d5ef850` dans l’interpréteur et le C émis.
Le vecteur 3 précède la lecture et l’écriture. Le test contrôle aussi que l’octet à l’adresse fautive reste intact.
`ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
`../m0boy/build/bin/m68k_vectors_test --show 4 output/m3-stream` sur SingleStepTests `64b25311` (127 fichiers).
CLR.W 1 019/1 019 et CLR.L 971/971 conformes. Vecteur 3 au total 17 833/55 606, aucun écart sur les 261 894 autres cas.
`ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` dans m0boy, 3/3 réussis.
Suite M3 prévue sur les 1 883 lectures impaires d’ADD.W/L.

### 30 décembre 2026 — M3, lectures impaires d’ADD.W/L
Départ deepeel `58a1b2fd`, m0boy `f8c40036`. Correction m0boy `e85f0f16` dans l’interpréteur et le C émis.
ADD seul couvre 1 216 cas. ADDQ et ADDI ajoutent 667 cas. Vérification du code de fonction relatif au PC et du PC empilé après l’immédiat.
`ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test` dans m0boy.
`../m0boy/build/bin/m68k_vectors_test --show 4 output/m3-stream` sur SingleStepTests `64b25311` (127 fichiers).
ADD.W 947/947 et ADD.L 936/936 conformes. Vecteur 3 au total 19 716/55 606, aucun écart sur les 261 894 autres cas.
`ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` dans m0boy, 3/3 réussis.
Suite M3 prévue sur les 1 822 lectures impaires de SUB.W/L.

### 30 décembre 2026 — M3, lectures impaires de SUB
- Départ après `git pull --rebase` dans les deux dépôts, deepeel `05899f51`, m0boy `e85f0f16`.
- m0boy `2fd51e4b` déclenche le vecteur 3 pour SUB, SUBQ et SUBI en .W/L dans l’interpréteur et le C produit.
- Dans m0boy, `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test`.
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` réussit (3/3).
- SUBI.L #2,(A0) testé dans l’interpréteur aux 16 384 adresses impaires de $8001 à $FFFF, sans écart.
- `../m0boy/build/bin/m68k_vectors_test --show 4 output/m3-stream` sur SingleStepTests `64b25311` en mémoire, 921/921 SUB.W et 901/901 SUB.L.
- 21 538/55 606 erreurs d’adresse conformes, aucun écart sur les 261 894 autres cas. Suite AND.W/L.

### 30 décembre 2026 — M3, lectures impaires des opérations arithmétiques et logiques
- Départ après `git pull --rebase`, deepeel `191a0cac`, m0boy `2fd51e4b`. Correction m0boy `8ec832d0`.
- Interpréteur et C produit, AND/OR/EOR/CMP et immédiats, ADDA/SUBA/CMPA, MUL/DIV, décalages et rotations en mémoire.
- Coût calculé jusqu’au premier mot fautif, post-incrément selon la taille décodée.
- Dans m0boy, `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test`.
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` réussit (3/3).
- `../m0boy/build/bin/m68k_vectors_test --show 4 output/m3-stream` sur SingleStepTests `64b25311` en mémoire.
- 21 538 → 40 403/55 606 erreurs d’adresse conformes (+18 865), aucun écart sur les 261 894 autres vecteurs.
- Restent 15 203 écarts dont 327 CMPM. Suite CMPM, ADDX et SUBX à deux opérandes mémoire.

### 30 décembre 2026 — M3, fin du vecteur 3 sur SingleStepTests
- Départ après `git pull --rebase`, deepeel `fed0cdf6`, m0boy `8ec832d0`. Correction m0boy `16d81b3a`.
- Les 15 203 écarts restants concernaient CMPM, ADDX, SUBX, UNLK, CHK, MOVE, MOVEA, MOVEM et SR/CCR.
- Interpréteur et C produit vérifient chaque opérande. MOVE conserve les effets déjà acquis à la faute, y compris le préchargement en pré-décrément mot.
- Dans m0boy, `ninja -C build -j6 m68k_runtime_test m68k_vectors_test m68k_forms_md_test m68k_forms_ng_test`.
- `../m0boy/build/bin/m68k_vectors_test --show 4 output/m3-stream` sur SingleStepTests `64b25311` en mémoire, 55 606/55 606 fautes et 261 894/261 894 autres cas conformes, ordre compris.
- `ctest --test-dir build -j3 -R '^m68k_(runtime|forms_md|forms_ng)$' --output-on-failure` réussit (3/3, 64,64 s), 362 040 exécutions par machine.
- `ninja -C build -j6 m68k_runtime_test && build/bin/m68k_runtime_test` réussit aussi avec les contrôles ajoutés pour MOVE.W et ADDX.L.
- Toute faute divergente fait désormais échouer le test. Les doubles fautes ne sont pas garanties par ce corpus.

## 30 décembre 2026 — M3, première rupture des films

- Départ deepeel `7aa4ce6a`, m0boy `16d81b3a`. Aucun rejeu TAS.
- `build-nolto/deepeel tasdb emu ROM TRAMES --id ID --dir build/tasdb` confirme 5121M (60053, BizHawk 2.8) et 9785S (43666, BizHawk 2.9.1).
- `build-lto/deepeel desync output/neogeo/reference-smoke-xvfb/t0-{m0boy,source}.dsy --domain wram --show 1` sur archives DSY3/2 du 5 décembre, trame 1, quatre octets dès +0x3c0e (55/00 en hexadécimal). Ce constat ne qualifie pas le cœur actuel.
- MD 5121M, la matrice historique donne 55 (10 octets, persistant). Aucun couple de captures retrouvé pour le vérifier.
- `desync inspect DOSSIER` et `desync run` distinguent maintenant une première rupture vérifiée d’un premier écart observé après une lacune.
- `ninja -C build-nolto deepeel` puis `ctest --test-dir build-nolto -R "^desync_inspect$" --output-on-failure` réussi (1/1, cinq scénarios supplémentaires sur flux synthétiques).

### 30 décembre 2026 — M3, rejeux demandés (deepeel e9125d0c, m0boy 16d81b3a)
- Métadonnées par `tasdb emu --id`. Sonic 5121M réclame REV01, essai forcé REV00 exclu.
- Top Hunter 9785S, `desync inspect output/m68k-m3/ng9785b` (60 trames, BizHawk 2.9.1) : dès 1, WRAM $368A, 00/55, 1 412 octets.
- Ristar JP, `DEEPEEL_BIZHAWK_291=$PWD/output/neogeo/bizhawk-2.9.1 DEEPEEL_TASDB=$PWD/build/tasdb build-nolto/deepeel desync run --platform md --rom ../m0boy/roms/md/Ristar\ -* --movie build/tasdb/movies/286/5863M/*.bk2 --movie-id 5863M --source-driver tools/md_bizhawk.py --capture wram --domain wram --frames 240 --out output/m68k-m3/ristar3`.
- Mono, monodis, Xvfb et config.ini initialisé requis. Capture WRAM seule, SDL dummy. Même rupture que sur 1 500 trames avec le prototype, à 158, $FDF6, 64/00, cinq octets. Cause ouverte.
- Castle of Illusion 1903M et QuackShot REV00 1009M, `md explore --tas … --tas-emu GENS --replay-only`, DEEPEEL_DSY_FRAMES=1500. Rejeux locaux sans oracle Gens, synchronisation inconnue.

### 30 décembre 2026 — Fin hors TAS, WRAM Mega Drive (m0boy 9be61430)
- Adresses complètes dans l’archive RAM. Profils de deepeel et md_pc lus par le générateur, base $FF0000.
- Comparaison des octets avant chaque instruction. Sur la fixture de copie, modification et restauration, un seul repli sur neuf au lieu de neuf.
- `md_wram_chain` contrôle les deux producteurs de couverture et les deux modes avec `deepeel desync`.
- `ctest --test-dir build-nolto -R '^(core($|_)|coverage$|rtcode_|md_|saturn_sound_byte)'` : 134/134.
- `tests/m68k_flow.py`, contrôles séparés par plateforme et graine (68000, 68001) : 27/27 MD et 27/27 Neo Geo.
- Synchronisation des films M3 et M5 reportée à la demande du propriétaire. Aucun rejeu dans cette étape.

## 30 décembre 2026 — M3, Ristar JP 5863M
- Départ deepeel d8d1397e et m0boy 6c80124b. TASVideos via `tasdb emu` confirme BizHawk 2.9.1 et 101 912 trames.
- `desync --m68k-rom` sur ristar3 distingue les appels $04BC et $04B8 à la trame 158. Profil vidéo et Z80 m0boy 9f34026a.
- Correction A/B/C des deux lecteurs BK2. À 1 100, l’appui B ne diverge plus hors de la page $FD00.
- `deepeel desync output/m68k-m3/ristar5/t0-{m0boy,source}.dsy --ranges` donne le premier écart à 165 ($FDF3, $80 contre $60).
- À 1 600, 21 octets différents entre $FD11 et $FD31. Comparaison intégrale sous Xvfb refusée par la revue automatique (quota).
- Quatre tests CTest ciblés verts après réédition des liens avec les bibliothèques existantes. Ninja bloqué par m0boy-tas-compat.patch côté GB.
- Suite : mesurer l’avance de la boucle d’écriture à 165 avant de reprendre le film entier.

## 30 décembre 2026 — M3, registre sauvegardé à la trame 165
- Départ deepeel 2c30ee83 et m0boy 9f34026a. Captures WRAM existantes de Ristar JP 5863M.
- `deepeel desync output/m68k-m3/ristar5/t0-{m0boy,source}.dsy --m68k-rom ../m0boy/roms/md/Ristar\ -*` retrouve le BSR $46CC vers $4938.
- Le MOVEM.L sauvegarde D3 et A5. D3 à $FDF0 vaut $80 contre $60, un pas de 32 d’avance à 165.
- Avec `--from 166`, WRAM identique jusqu’à 169 inclus puis différence à $FDF7 à 170.
- `ninja -C build-nolto libdesync`, réédition des liens de deepeel et CTest desync_m68k et desync_finder réussis.
- Suite : départager l’avance accumulée avant la boucle et le coût des écritures VDP dans $4938. Aucun délai modifié.

## 30 décembre 2026 — M3, coût de la boucle VDP
- Départ deepeel 71c51bc5, m0boy 9f34026a. TASVideos confirme 5863M, BizHawk 2.9.1.
- `DP_MD_PCLOG=164 DP_MD_PCWATCH=46cc bash output/m68k-m3/checkmd.sh 166` reproduit D3 à $80 contre $60 à 165.
- `build-nolto/deepeel desync cyclediff --md-loop output/m68k-m3/probe.log ../m0boy/roms/md/Ristar\ -* output/m68k-m3/gpgx.elf 1a3eb0 46cc`.
- Appels aux cycles 126413, 126845, 127277 et 127709. Trois tours de 432 cycles, aucun écart à la table ajustée sur le chemin observé.
- Le VBlank court-circuite l’attente FIFO dans vdp_68k_data_w_m5. Avance probablement antérieure, sans trace CPU directe de BizHawk.
- CTest desync_m68k et desync_finder verts, y compris un cycle injecté. Suite : remonter au transfert ZRAM $0C97DE.

## 30 décembre 2026 — M3, attentes ZRAM
- Dépôts deepeel d56f4150 et m0boy a901f0fc. Binaire de rejeu existant, bibliothèque desync reconstruite et liée. TASVideos confirme 5863M.
- Traces DP_MD_PCLOG 163 et 164 concaténées dans output/m68k-m3/phase-both.log. BizHawk 2.9.1 ajoute huit horloges par écriture ZRAM.
- `desync cyclediff --md-loop phase-both.log ROM gpgx.elf 1a3eb0 c97c8 --wait 8 --wrap 128005 --until c97ce` donne 732 écritures, reste de 5 à 2.
- Avec c97de et c97e4, 4 991 écritures en 808 570 horloges, reste de 2 à 2. Aucun horodatage incompatible avec la table ajustée.
- Contrôle négatif à 128006 cycles, résidu +7. CTest desync_m68k et desync_finder verts. Aucun changement de temporisation.
- La trace CPU de BizHawk manque toujours. Suite : vérifier les coûts entre $0C97E4 et $46CC, puis la phase de trame.

## 30 décembre 2026 — M3, du transfert ZRAM au premier appel vidéo
- Deepeel 296cc64f, m0boy a901f0fc. Traces existantes de Ristar JP 5863M, trame 165.
- `desync cyclediff --md-loop probe.log ROM gpgx.elf 1a3eb0 c97e4 --until 46cc --wait 8` avec `--wait-at` pour chacun des neuf sites.
- PC hexadécimaux C9706, C9714, C971A, C9720, C9726, C9732, C9738, C973E et C9744. 68 branches non prises.
- De 113765 à 126413, 12 648 cycles, reste de 2 à 4 horloges. Aucun horodatage incompatible avec la table sur ce chemin.
- CTest desync_m68k et desync_finder verts. Omettre une attente sur la trace synthétique provoque bien un écart.
- Pas de trace CPU directe de BizHawk. La WRAM diverge encore à $FDF3. Suite : vérifier la phase de trame.

## 30 décembre 2026 — M3, report de phase GPGX NTSC
- deepeel bdd793f1, m0boy a901f0fc. Profil de phase-both.log, horloge 3420, mode exact désactivé.
- `build-nolto/deepeel desync output/m68k-m3/ristar5/t0-{source,m0boy}.dsy --show 1` retrouve à 165 le premier écart WRAM +FDF3 (60 contre 80).
- Sonde C locale `output/m68k-m3/check-clock` incluant md_full_cpu.c, état nul avec gpgx_bus=1 et line_master=3420. Atteindre md_line_end(261) puis appeler md_frame_wrap sans dépassement.
- 896 035 cycles sur sept trames au lieu de 896 040. Le budget perd 820 tops maîtres après 164 trames. Le code GPGX local (core/system.c) soustrait directement mcycles_vdp.
- Aucun rejeu. Le lien avec D3 reste à établir. Tester ensuite le report sur sept trames avec dépassement d’instruction.

## 30 décembre 2026 — M3, report des fractions GPGX
- m0boy `73959cca`, deepeel sur `45ee6b53`. Le profil GPGX à 3 420 tops démarre à phase zéro par défaut. DP_MD_CLOCK_OFF reste prioritaire.
- Les échéances de ligne et de V-int tiennent compte du reste modulo sept. La fin de trame conserve aussi les cycles entiers de dépassement.
- Dans m0boy, `ninja -C build-nolto test_megadrive_full_bus` puis `ctest --test-dir build-nolto -R '^megadrive_full_bus$' --output-on-failure` passent.
- Sept trames NTSC sur CPU arrêté, 896 040 cycles sans dépassement. Contrôles de la première ligne, de la V-int et d’une tranche dépassant la dernière ligne.
- Aucun rejeu TAS. Reste à contrôler la phase des lectures HV et du FIFO avant de conclure sur Ristar.

## 30 décembre 2026 — M3, phase du VDP et du FIFO
- m0boy `771184da`, deepeel sur `f8d26ba7`. La compilation Ninja de mdmach.c de l’étape précédente a abouti.
- Les lectures HV et VBlank et les écritures FIFO incluent le reste de l’horloge GPGX à 3 420 tops.
- Sept phases synthétiques en H32. Passage à la ligne zéro au top 3 420, créneaux FIFO à 3 650 et 3 930. La cinquième écriture atteint le cycle 522 ou 561 selon la phase.
- Première attente du test rectifiée (561 × 7 + 3 = 3 930). Dans m0boy, `ninja -C build-nolto test_megadrive_full_bus` et `ctest --test-dir build-nolto -R '^megadrive_full_bus$' --output-on-failure` passent.
- Aucun rejeu TAS. Effet sur Ristar inconnu. Prochain contrôle sur le DMA GPGX.

## 30 décembre 2026 — M3, fractions du DMA GPGX
- m0boy `cc92922c`, deepeel sur `6770f39d`. La référence locale GPGX (vdp_ctrl.c, vdp_dma_update) affecte au CPU la fin du DMA en tops maîtres.
- Le DMA 68000 vers VDP conserve le reste modulo sept. Le cœur réévalue les échéances de ligne et de V-int en cours de tranche.
- Sept phases, deux transferts VRAM H40 de 380 tops chacun et un transfert H32 à la limite de capacité de la ligne. Les tests déclenchent directement les commandes VDP.
- Dans m0boy, `ninja -C build-nolto test_megadrive_full_bus` et `ctest --test-dir build-nolto -R '^megadrive_full_bus$' --output-on-failure` passent.
- Aucun rejeu TAS. Avant de modifier les débits CRAM/VSRAM en blanking, vérifier les valeurs de la version BizHawk 2.9.1.

## 30 décembre 2026 — M3, DMA CRAM et VSRAM en blanking
- deepeel sur `082c2b8b`, m0boy `1fc906d5`. Aucun changement du cœur, aucun rejeu TAS.
- `zstd -dc output/neogeo/bizhawk-2.9.1/dll/gpgx.wbx.zst | cmp - output/m68k-m3/gpgx.elf` confirme l’identité du binaire.
- `objdump -d --disassemble=vdp_dma_update output/m68k-m3/gpgx.elf` et lecture de dma_timing à 0x36f001940f4 (10 12 A6 CC en hexadécimal). Aucune réduction supplémentaire pour CRAM/VSRAM.
- 166 mots par ligne en H32, 204 en H40. Huit cas de 32 mots, deux destinations, deux largeurs, VBlank ou affichage désactivé. Durées de 659 et 536 tops et adresse finale vérifiées.
- Dans m0boy, `ninja -C build-nolto test_megadrive_full_bus` et `ctest --test-dir build-nolto -R '^megadrive_full_bus$' --output-on-failure` passent.
- Prochain contrôle sur l’arrondi de l’attente du FIFO plein.

## 30 décembre 2026 — M3, attente du FIFO plein
- deepeel sur `792892c9`, m0boy `185e4ec0`. Aucun rejeu TAS.
- `objdump -d --disassemble=vdp_68k_data_w_m5 output/m68k-m3/gpgx.elf` montre à 0x36f00018965 que BizHawk 2.9.1 affecte directement le top du créneau au compteur CPU.
- Correction de l’arrondi supérieur et de l’attente du test précédent. FIFO et DMA partagent le calcul de la phase de reprise.
- Sept phases H32, cinquième et sixième écritures VSRAM aux tops 3 650 puis 3 930, ou 3 930 puis 4 230 selon le départ.
- Dans m0boy, `ninja -C build-nolto test_megadrive_full_bus` et `ctest --test-dir build-nolto -R '^megadrive_full_bus$' --output-on-failure` passent.
- Prochain contrôle sur les bits plein et vide du statut VDP. Effet sur Ristar inconnu.

### 30 décembre 2026 — M3, statut FIFO GPGX
Dans BizHawk 2.9.1, `vdp_68k_ctrl_r` efface $0100 à la première sortie et pose $0200 à la dernière.
m0boy `88199fae` déduit ces bits des échéances de la FIFO dans `vdp_status`.
`ninja -C build-nolto test_megadrive_full_bus` puis `ctest --test-dir build-nolto -R '^megadrive_full_bus$' --output-on-failure` réussis.
Sept phases H32 en VSRAM, remplissage, attente et vidage vérifiés aux limites des créneaux.
Aucun rejeu TAS. Effet sur D3 à la trame 165 de Ristar inconnu.

### 30 décembre 2026 — M3, transition FIFO VRAM ↔ CRAM
BizHawk 2.9.1, GPGX ELF, `objdump` sur `vdp_68k_ctrl_w`, `vdp_68k_data_w_m5` et `vdp_68k_ctrl_r`.
La commande courante fixe le nombre de créneaux par mot pour toute la file restante.
m0boy `de9040c5` conserve le créneau partiel VRAM et le compte dès le passage en CRAM.
`ninja -C build-nolto test_megadrive_full_bus` puis `ctest --test-dir build-nolto -R '^megadrive_full_bus$' --output-on-failure` réussis.
Sept phases H32, statut et attentes à la commutation puis retour en VRAM. Aucun rejeu TAS, effet sur D3 inconnu.

### 30 décembre 2026 — M3, FIFO pleine en fin de ligne H40
BizHawk 2.9.1, `objdump -s --start-address=0x36f0019d8e0 --stop-address=0x36f0019d940 output/m68k-m3/gpgx.elf`.
La table H40 se termine à 3380 et se prolonge à 3420 + 352, 820, 948 et 1076.
m0boy `23ecd9c9` teste le statut plein et les attentes des écritures 5 et 6 sur sept phases en CRAM et VRAM.
`ninja -C build-nolto test_megadrive_full_bus` puis `ctest --test-dir build-nolto -R '^megadrive_full_bus$' --output-on-failure` réussis.
Les 14 cas passent sans modification du moteur. Aucun rejeu TAS, effet sur D3 inconnu.

### 30 décembre 2026 — M3, isolation du profil BizHawk
Décision du propriétaire, fidélité matérielle dans m0boy et compatibilité BizHawk réservée au rejeu TAS.
m0boy `fa9c1a61` ignore désormais `DP_MD_GPGX_BUS` au démarrage autonome.
deepeel active le bus sur la machine du film avec le profil MD BizHawk 2.9.1, hors capture alignée.
L’horloge du profil ne modifie plus l’environnement global. Les mécanismes GPGX existants restent compilés dans le runtime.
`ninja -C build-nolto test_megadrive_full_bus` dans m0boy et `ninja -C build-nolto deepeel test_md test_emuprofile` dans deepeel.
CTest réussis pour `megadrive_full_bus`, `md` et `emuprofile`, dont retour à l’état initial et exclusion de BizHawk 2.8.
Aucun film rejoué. Le contrôle FIFO à l’entrée en VBlank reste à faire.

### 30 décembre 2026 — M3, entrée en VBlank du profil TAS BizHawk 2.9.1
Dans `output/m68k-m3/gpgx.elf`, `objdump -d` sur `gpgx_advance`, `vdp_68k_ctrl_r` et `vdp_68k_data_w_m5`.
Le bit VBlank se lève sans vider la FIFO. Les écritures contournent la file et le statut suit les créneaux écoulés.
`tests/test_md.c` vérifie en H32 et H40 quatre mots CRAM en attente, une écriture sans délai et les limites des quatre créneaux.
`ninja -C build-nolto test_md` puis `ctest --test-dir build-nolto -R '^md$' --output-on-failure` réussis.
Aucune modification de m0boy ni conclusion matérielle. Aucun rejeu TAS, effet sur D3 inconnu.

### 30 décembre 2026 — M3, statut VDP et affichage coupé
- `objdump -d --disassemble=vdp_68k_ctrl_r output/m68k-m3/gpgx.elf` confirme le bit $0008 forcé si R1.6 vaut zéro dans BizHawk 2.9.1.
- m0boy `bfa22ebf` expose un filtre facultatif de lecture. Seul deepeel applique la règle en rejeu TAS GPGX.
- `ninja -C build-nolto test_md deepeel` puis CTest `md` réussi. Coupure et réactivation en ligne active, lectures mot et octet, témoin hors profil.
- Dans m0boy, `ninja -C build-nolto test_megadrive_full_bus` puis CTest `megadrive_full_bus` réussi.
- Aucun film rejoué. Effet sur D3 inconnu. Vérifier ensuite les écritures FIFO avec affichage coupé.

### 30 décembre 2026 — M3, FIFO et affichage coupé
- BizHawk 2.9.1, `objdump -d --disassemble=vdp_68k_data_w_m5` confirme le saut vers $36F00018976 quand R1.6 vaut zéro.
- m0boy `86e06446` ajoute une extension facultative. Le profil TAS GPGX de deepeel préserve la FIFO et écrit en CRAM sans attente.
- CTest `megadrive_full_bus` et `md` réussis, FIFO pleine en H32 et H40, coupure puis réactivation.
- `tasdb emu ROM 101912 --id 5863M --dir build/tasdb` confirme BizHawk 2.9.1. Rejeu autorisé, commande du manifeste ristar5 avec DEEPEEL_DSY_FRAMES=200, domaine WRAM.
- `deepeel desync output/m68k-m3/{ristar5/t0-source,ristar6/current}.dsy --show 1` signale cinq octets à 158, premier $FDF6 ($00 contre $64), avant l’ancien écart à 165.
- `deepeel desync output/m68k-m3/ristar6/{no_fifo_patch,current}.dsy` donne 200 trames identiques. Filtre FIFO rétabli et recompilé. Isoler ensuite le filtre de statut.

### 30 décembre 2026 — M3, comparaison du filtre de statut
- deepeel `a78c0f80`, m0boy `86e06446`. TASVideos via `tasmeta.require_movie` confirme 5863M, BizHawk 2.9.1. Empreintes ROM et film vérifiées.
- Deux rejeux WRAM de 200 trames avec la FIFO active, en neutralisant uniquement le bit forcé dans `dp_md_tas_status` puis en rétablissant le code.
- `build-nolto/deepeel desync output/m68k-m3/ristar6/{no_status,status_on}.dsy --show 1` donne 200 trames identiques. Même résultat entre current et status_on.
- Contre `ristar5/t0-source.dsy`, les deux variantes divergent à 158 sur cinq octets, premier $FDF6 ($00 contre $64).
- Code rétabli, `ninja -C build-nolto deepeel test_md` et CTest `md` réussis. Vérifier ensuite l’effet des réglages de capture écran de ristar5.

### 30 décembre 2026 — M3, effet de la capture écran
- deepeel `b7bcda84`, m0boy `86e06446`. Film 5863M résolu par tasmeta (BizHawk 2.9.1), empreintes du manifeste ristar5 vérifiées.
- Commande et paramètres du manifeste ristar5, sorties redirigées, avec et sans DEEPEEL_SCREEN_OUT et DEEPEEL_SCREEN_EVERY=1. Fichier écran non vide vérifié.
- `build-nolto/deepeel desync output/m68k-m3/ristar8/{plain,screen}.dsy --show 1` confirme 1 600 trames WRAM identiques. Même résultat sur 200 trames (ristar7), conformes à ristar6/current.
- Contre ristar5/t0-source et ristar5/t0-m0boy, ristar8/screen diverge à 158, cinq octets dès $FDF6 ($00 contre $64). Les deux captures ristar5 divergent entre elles à 165, $FDF3.
- Ni la capture écran ni la durée ne reproduisent le décalage. Prochain témoin avec DP_MD_GPGX_BUS=0.

### 30 décembre 2026 — M3, contrôle du profil effectif
- deepeel `7af899a3`, binaire local SHA-256 `ffc687712d468c692c0fca5df2375161c26729bf71f5805de55fda098648afeb`. m0boy local `f5cdfe6e`, modifications SNES laissées intactes.
- 5863M confirmé par tasmeta, BizHawk 2.9.1. Manifeste ristar5 sans écran, DP_MD_GPGX_BUS=0 puis 1.
- `build-nolto/deepeel desync output/m68k-m3/ristar9/{bus1,bus0}.dsy --show 1` donne 1 600 trames WRAM identiques, également conformes à ristar8/plain.
- Contre ristar5/t0-source, cinq octets divergent à 158 dès $FDF6 ($00 contre $64).
- GDB au premier appel de md_full_read16, les deux témoins ont gpgx_bus=0, exact_clock=1 et line_master=3419. Le test ne compare donc pas deux horloges distinctes.
- Vérifier la sélection et la conservation du profil au démarrage du rejeu avant de conclure sur les filtres. Documentation seule conservée en local.

### 30 décembre 2026 — M3, sélection du profil au démarrage
- deepeel `7af899a3`, m0boy local `f5cdfe6e`. `--dsy` fixe dsy_aligned dans core_config.c. tasopen.c exclut les réglages réservés au rejeu via emuprofile.c et deepeel.c appelle dp_mdmach_reset.
- Film 5863M confirmé par tasmeta. Reprise de ristar9 avec `--dsy-free`, WRAM sur 1 600 trames, sorties ristar10/bus0 et bus1 selon DP_MD_GPGX_BUS.
- GDB au premier md_full_read16 confirme (gpgx_bus, exact_clock, line_master) = (0, 1, 3419) puis (1, 0, 3420).
- `build-nolto/deepeel desync output/m68k-m3/ristar5/t0-source.dsy output/m68k-m3/ristar10/bus1.dsy --show 1` retrouve 165, $FDF3 ($60 contre $C0, ancien m0boy $80).
- bus1 et bus0 divergent à 158 ($FDF6). bus0 et ristar8/plain divergent à 627 ($FDB4). Garder le même mode pour les comparaisons de filtres.
- Les essais précédents en capture alignée ne permettent pas de conclure sur les filtres. Refaire la comparaison FIFO en rejeu GPGX.

### 30 décembre 2026 — M3, FIFO sous GPGX actif
- deepeel `7af899a3`, m0boy local `1bf26366`. Même binaire initial que ristar10 (SHA-256 ffc68771…), film 5863M confirmé par tasmeta et empreintes des entrées vérifiées.
- Trois rejeux de 1 600 trames sous `--dsy-free`, DP_MD_GPGX_BUS=1, BizHawk 2.9.1. Sorties dans ristar11, sans capture écran.
- Même édition de liens pour on et off, sauf `--wrap=dp_md_tas_fifo_bypass` renvoyant zéro pour off. Appels vérifiés par `objdump -d --disassemble=md_full_write16`.
- `build-nolto/deepeel desync output/m68k-m3/ristar11/{on,off}.dsy --show 1` confirme 1 600 trames WRAM identiques. Même résultat contre original et ristar10/bus1.
- Contre ristar5/t0-source, les deux variantes divergent à 165 sur un octet, $FDF3 ($60 contre $C0). Tester ensuite le statut avec FIFO active.

### 30 décembre 2026 — M3 Ristar JP, statut VDP
- Publication 5863M résolue par tasmeta, BizHawk 2.9.1. ROM et film vérifiés contre le manifeste ristar5.
- Rejeu dans `output/m68k-m3/ristar12` avec `--dsy-free`, `DP_MD_GPGX_BUS=1` et FIFO active.
- `objdump` confirme le saut à 0x54fcaf vers le filtre ou son substitut neutre (`--wrap=dp_md_tas_status`).
- `deepeel desync` donne une WRAM identique sur 1 600 trames entre ristar10/bus1, original, on et off.
- Face à ristar5/t0-source, les deux variantes divergent à la trame 165 en $FDF3 ($60 côté référence, $C0 en rejeu).

### 30 décembre 2026 — M3 Ristar JP, sauvegarde de D3
- `build-nolto/deepeel desync output/m68k-m3/ristar5/t0-source.dsy output/m68k-m3/ristar12/original.dsy --m68k-rom ../m0boy/roms/md/Ristar*JP*.md --show 1`
- À 165, seul $FDF3 diffère. Le retour commun de l’appel $46CC → $4938 suggère MOVEM.L D3 à $FDF0.
- ADD.W à $46CA, pas de 32. D3 vaut probablement $60 côté référence et $C0 en rejeu, soit trois pas d’avance.
- Les instantanés ne prouvent ni l’ordre des écritures ni le nombre de passages dans la boucle.
- Avec `--from 166`, WRAM identique de 166 à 170, puis six octets différents à 171 à partir de $FD66.

### 30 décembre 2026 — M3 Ristar JP, chronologie de la boucle
- `output/m68k-m3/ristar13`, 5863M résolu par tasmeta, BizHawk 2.9.1, `--dsy-free`, `DP_MD_GPGX_BUS=1 DP_MD_PCWATCH=46cc`.
- `DP_MD_PCLOG_V` reste muet dans ce mode. Avec `DP_MD_PCLOG=164` puis 165, `deepeel desync` confirme 172 trames identiques entre essais et retrouve $FDF3 à 165 face à ristar5.
- `deepeel desync cyclediff --md-loop 164.log ROM ../gpgx.elf 1a3eb0 46cc` donne six appels de 125432 à 127592, entrée $4938 après 18 cycles.
- Cinq tours complets à 432 cycles, aucun écart de coût par instruction. Le sixième est coupé par la frontière de trame.
- Dans 165.log, dix appels, premier tour à 967 cycles puis 977 à 978. Surcoûts dès les écritures $4974 à $497E après la capture divergente.
- La table de coûts seule ne modélise pas les attentes de bus. Les passages côté BizHawk restent à vérifier.

### 30 décembre 2026 — M3 Ristar JP, écritures ZRAM
- ristar14, `desync cyclediff --md-loop combined.log ROM gpgx.elf 1a3eb0 c97c8 --until 46cc --wrap 128005 --wait 8` avec `--wait-at` pour $C97C8, $C97DE, $C9706, $C9714 à $C9726 et $C9732 à $C9744 par pas de six.
- 5 732 accès, zéro horodatage incompatible avec ce modèle entier. Le coût de référence reste à mesurer.
- GPGX 2.9.1, `objdump` de z80_write_byte et z80_write_word confirme un seul octet (poids fort du mot) et huit horloges dans les deux cas.
- m0boy `1e35e976` délègue la transaction avant découpage. Le profil de rejeu deepeel applique le délai et la largeur.
- ristar15 avec phase commune ajoute un écart $FDF7 à 170. ristar16 avec phase séparée retrouve les 175 trames initiales de ristar12.
- `ctest -R '^megadrive_full_bus$'` et `ctest -R '^md$'` passent, sept phases ZRAM couvertes. Compilation deepeel réussie.
- ristar17, 5863M BizHawk 2.9.1, `--dsy-free`, `DP_MD_GPGX_BUS=1`. WRAM identique à ristar12 sur 1 600 trames. Face à ristar5, premier écart inchangé à 165, $FDF3 ($60 contre $C0).

### 30 décembre 2026 — Ristar 5863M, registres aux frontières de trame
- Ajout des domaines DSY4 `main_pc` et `m68k_d` (D0 à D7, 32 bits petit-boutistes) au pilote BizHawk et à la machine MD. Horloge maître interne non relevée.
- `ninja -C build-nolto -j6 deepeel test_md` puis `ctest --test-dir build-nolto -R '^md$'` réussis.
- TASVideos 5863M, BizHawk 2.9.1 sous Xvfb et `--dsy-free` avec `DP_MD_GPGX_BUS=1`, domaines wram,main_pc,m68k_d.
- `build-nolto/deepeel desync output/m68k-m3/ristar18/{t0-source,164}.dsy --from N` pour N de 163 à 165.
- À 163, octets bas PC $FA/$EE et D0 $C1/$A8. À 164, seul D0 diffère ($42/$08). WRAM identique sur les deux trames.
- À 165, PC sur 16 bits $4990/$46C4 et D3 $60/$C0 en octet bas comme la WRAM $FDF3. Remonter le décalage de D0 avant 163.

### 30 décembre 2026 — Ristar 5863M, reprise de l’écart de D0
- Capture ristar19, trames 1 à 165, TASVideos 5863M, BizHawk 2.9.1 et deepeel 5c7d1d48, profil TAS en --dsy-free.
- `deepeel desync timeline output/m68k-m3/ristar19/{t0-source,164}.dsy --align wram --max-shift 0 --domain m68k_d --range m68k_d:0:4` donne 164/165 trames WRAM égales.
- D0 concorde de 151 à 160. D1 diffère de 1 à 158–160. D0 (référence moins candidat) donne 24, 24, 25, 58 à 161–164.
- `desync hashdiff --domain m68k_d` indiquait zéro enregistrement de 1 à 155. Comptage corrigé, 155 puis 8 de 158 à 165.
- Test synthétique des trames espacées dans desync_align.py. Prochaine vérification sur les boucles des trames 161 et 164.
- Validation finale réussie avec ninja -C build-nolto desync/desync et desync_align.py. Compilation globale bloquée dans snes.h:768, hors périmètre.

### 30 décembre 2026 — Ristar 5863M, phase intertrame
- Rejeu TASVideos BizHawk 2.9.1 en --dsy-free, DP_MD_PCLOG de 160 à 164, traces concaténées dans ristar20/combined.log.
- `desync cyclediff --md-loop`, table gpgx.elf à 1a3eb0, --wrap-master 896040, --wait 8 aux sites ZRAM. Le calcul suit le chemin du candidat.
- $64EE à $0C97C8, 8 192 écritures à $64F0, résidu −8 horloges. Première phase incompatible après $64F0 à 896 824, après la première frontière.
- $0C97C8 à $46CC, 5 732 écritures, résidu +6. La conformité avec --wrap 128005 dépendait de l’arrondi.
- Ensemble, 4 179 216 horloges observées pour 4 179 218 attendues. Les écarts de phase ne suffisent pas à attribuer l’avance de D0 à la ZRAM.
- En amont, 368 intervalles divergent de la table entre $497C et $64EE. Examiner les attentes vidéo $4970–$497E.
- `ninja -C build-nolto -j6 deepeel` et `ctest --test-dir build-nolto -R '^desync_m68k$'` réussis, deux frontières synthétiques.

### 30 décembre — M3, ordre des écritures VRAM H40
- deepeel 564c5109, capture ristar20/combined.log, trame 161 de 5863M.
- Dans gpgx.elf 2.9.1, m68k_run appelle le gestionnaire avant d’ajouter le coût de table. vdp_68k_data_w_m5 attend le créneau de libération.
- desync cyclediff --md-loop avec table 1a3eb0, entrée 497c, --until 64ee --vram-h40 4970:497e. Troisième écriture longue, après $4970, 153 cycles observés contre 165 calculés.
- --vram-h40-late 4970:497e explique les 370 écritures longues et 47 passages pour les sept phases. FIFO supposée vide à l’entrée.
- ninja -C build-nolto -j6 deepeel et ctest -R '^desync_m68k$' réussis. Effet sur la divergence WRAM à mesurer.

### 30 décembre — M3, rejeu A/B des écritures longues
- Depuis deepeel 99ac4b6d, m0boy 7bf4d92e expose une avance facultative de l’accès FIFO. La règle des 12 cycles reste dans deepeel pour MOVE.L Dn,(An) en rejeu GPGX.
- Ristar JP 5863M, BizHawk 2.9.1 résolu par tasmeta, --dsy-free DP_MD_GPGX_BUS=1. ristar21 avec interception à l’édition de liens, ristar22 intégré, ristar23 option désactivée et activée.
- desync cyclediff --md-loop, entrée 4974 --until 64ee --vram-h40 4970:497e, 374 écritures conformes à 161 avec DP_MD_GPGX_FIFO_LEAD=1.
- desync timeline contre ristar19, D0 à 161 en retard de 16 au lieu de 24. Premier écart WRAM à 165, $FDF3 vaut $A0 au lieu de $C0, référence $60.
- Contre ristar5, 1 076 trames WRAM différentes sur 1 600 contre 1 074 auparavant. Option expérimentale désactivée par défaut.
- desync confirme ristar23/off identique à ristar17 en WRAM et ristar23/on identique à ristar22 sur les trois domaines pendant 1 600 trames.
- Tests ciblés megadrive_full_bus et md réussis, avec contrôle du rejeu et de la remise à zéro ordinaire.

### 30 décembre — coût des contrôles d'adresse impaire
- m0boy e1ec0d54. Les gardes publiaient SR et le temps sur le chemin normal ; elles ne le font plus que dans la branche d'erreur.
- `tests/bench_platforms.py md neogeo68k` : 33,04 → 30,19 et 30,45 → 21,48 ; portages 29,18 et 22,79.
- `m68k_{runtime,illegal,calls,forms_md,forms_ng}`, `megadrive_m68k_end_to_end`, `neogeo_native_parity`, `md_port_end_to_end`
  et `ng_port_end_to_end` réussis (les deux derniers échouaient depuis m0boy 92b07fc8 : commentaire attendu retiré).
- `m68k_vectors` sauté (corpus absent). `saturn_sound` : 68 écarts de cycles, présents aussi sans ce correctif.
- `saturn_sound` : les 68 écarts venaient de l'attente facturée pour les mots d'extension situés après l'opérande en faute
  (`MOVE` à source indexée). Corrigé ; les onze tests 68000 ciblés réussissent.
