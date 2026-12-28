# Recompilation 68000 — contexte permanent et plan de reprise

Audit du 28 décembre 2026 sur deepeel `cd243ca2` et m0boy `a801a6f2` (dépôt voisin `../m0boy`). Périmètre PC. Trois utilisateurs du cœur commun, deux CPU principaux et un CPU sonore. L’ordre général Saturn, GBA puis GP32 reste en vigueur. Les numéros ci-dessous indiquent les dépendances du chantier 68000.

**Décision de départ.** Conserver l’émetteur commun. Le premier risque à lever est la sélection du bon code quand le même PC désigne plusieurs programmes. Le cas le plus net est la fenêtre Neo Geo à `$200000`. La génération actuelle laisse les banques suivantes à l’interpréteur. Sur Saturn, la version du code dépend du contenu de la RAM sonore.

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

`--md-port` et `--neogeo-port` spécialisent des accès constants et produisent `port_waits.txt`. Dans l’émetteur, l’appel C direct vise un JSR absolu long (`$4EB9`) vers une autre région connue. Il empile encore le retour invité, recharge le temps et vérifie le PC à la sortie. Le marqueur « direct return » du RTS précède le corps ordinaire. Les régions et budgets subsistent. Une attente listée ne prouve pas qu’un événement natif la réveille. Le chemin RAM Saturn reste à évaluer séparément.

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
| **Aucun natif en campagne** | deepeel ne pose `.scout` ni pour la Mega Drive ni pour la Neo Geo : la couverture n'avance qu'en instrumenté. La règle du propriétaire demande un natif dès que possible. | Étape **M2bis** : `.scout` pour MD puis Neo Geo, export des replis réinjecté, empreintes égales à l'instrumenté avant de créditer un apport. |
| **Mapper Mega Drive** | `md_full_bus.c` ne traite en `$A130xx` que la SRAM (`$A130F1`) ; les registres de banque `$A130F3` à `$A130FF` manquent, et `generator.cpp` note que la cartouche n'a pas de mapper. Les cartouches de plus de 4 Mio à banques ne sont donc pas couvertes. | À M1, avec la Neo Geo : même problème de « même PC, autre code ». Fixture à deux banques ; refus explicite tant que ce n'est pas écrit. Recenser aussi EEPROM et SVP, et écrire ce qui reste dehors. |
| ROM Neo Geo chiffrées | `neogeo_rom.c` demande un P-ROM déchiffré et refuse les jeux MAME chiffrés. | Hors du périmètre 68000 : le déclarer dans ce plan, avec le format attendu. |
| HLE du BIOS Neo Geo | Le [journal Neo Geo](neogeo/JOURNAL.fr.md) signale Top Hunter bloqué au titre. La parité sur 2 000 trames depuis un état de jeu dans `../m0boy/docs/NEOGEO-HLE.fr.md` ne tranche pas le cas du démarrage à froid. | À M3 : retester à froid avec `deepeel desync` contre le vrai BIOS, vérifier le mode de démarrage effectif de chaque capture (sélection automatique possible de `neogeo.zip`), puis fixer un test de régression. Aucun BIOS ne doit rester nécessaire. |
| Films TAS | Aucune étape ne rejoue un film. Le film Mega Drive doit se rejouer en fidèle et en portage sans être adapté, et des ruptures sont déjà connues ([émulateurs](../EMULATEURS.fr.md)). | À M3 et M5 : un film de référence par machine, métadonnées par l'API TASVideos ; consigner la première trame de rupture avant et après. |
| Aléatoire sur le flot | Les tests de formes couvrent les instructions une à une ; rien ne tire au hasard des programmes (sauts, `RTS` à pile manipulée, `JMP` indirects, code modifié, IRQ). | À M2a : programmes aléatoires, couverture complète puis amincie, natif = interpréteur, comme pour le Z80 Neo Geo et le Thumb-1. |
| Mesure de départ | M5 « mesure ensuite ». Les références existent : `bench_md` 30,21 et `bench_neogeo68k` 21,61 instructions hôte par instruction invitée. | Les relever à M0, les reporter à chaque étape, objectif en baisse ; un recul se consigne. |
| Vidéo et fenêtre | Hors CPU : rien à faire ici (`megadrive_vulkan`, `neogeo_vulkan` existent). | Garder ces tests verts à chaque étape. |

Hors périmètre, à dire explicitement : Mega CD, 32X et Neo Geo CD.

**Ordre conseillé :** M0, M1 (avec le mapper MD), M2, M2a, M2bis, M3, M4, M5. Le natif en campagne passe avant la fidélité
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

**Prochaine action — M2a** (après relecture). Vérifiable : un générateur de programmes 68000 à graine enregistrée (sauts
indirects, pile modifiée, IRQ, code réécrit), rejoué en couverture complète puis amincie sur Neo Geo et Mega Drive,
natif = `--interp` par `tests/drp_desync.py`.
